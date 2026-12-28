// pedal.h - one pedal: five effects, a foot switch, Mix, Level.
// SPDX-License-Identifier: MIT
//
//  * changing effect: fade to the clean input, swap, let the new one fill up, fade in
//  * foot switch: 10 ms crossfade. With trails, echoes keep ringing after switching off
//  * effects with built-in delay are lined up with the dry path, so Mix never hollows the sound
//  * a pedal that is off and silent costs nothing
#ifndef PR2_PEDAL_H
#define PR2_PEDAL_H
#include "fx/effect.h"
#include <memory>

namespace pr2 {

class Pedal
{
public:
    static constexpr int kFx = 5, kDry = 1024;
    void add(int i, Effect* e) { fx_[i].reset(e); }
    const Effect* fx(int i) const { return fx_[clampv(i, 0, kFx - 1)].get(); }

    void prepare(float sr)
    {
        sr_ = sr;
        float need = 0;
        for (auto& f : fx_) { f->prepare(sr); need = std::max(need, f->memory(sr)); }
        arena_.allocate((size_t)need + 64);
        dl_.assign(kDry, 0.0f); dr_.assign(kDry, 0.0f);
        sw_ = 1.0f / (0.010f * sr); fs_ = 1.0f / (0.006f * sr);
        kc_ = 1.0f - std::exp(-(float)kBlock / (0.018f * sr));
        load(cur_); fresh_ = true;
    }
    void reset() { fx_[cur_]->reset(); std::fill(dl_.begin(), dl_.end(), 0.0f); std::fill(dr_.begin(), dr_.end(), 0.0f); idle_ = false; quiet_ = 0; fresh_ = true; }

    void control(int type, float amount, float main, float drift, float mix, float levelDb, bool on, bool trails, const FxEnv& e, int n)
    {
        want_ = clampv(type, 0, kFx - 1);
        const float lv = db(levelDb); const bool snap = fresh_;
        if (fresh_)
        {
            if (want_ != cur_) load(want_);
            a_ = amount; m_ = main; d_ = drift; mix_ = mixT_ = mix; lv_ = lvT_ = lv;
            on_ = on ? 1.0f : 0.0f; fresh_ = false;
            const int l = fx_[cur_]->latency();                 // start from the clean signal and fade the effect in
            fade_ = 0.0f; ramp_ = 0.0f; prime_ = l ? l + 32 : 0;
            if (!on) { idle_ = true; fade_ = 1.0f; }
        }
        a_ += kc_ * (amount - a_); m_ += kc_ * (main - m_); d_ += kc_ * (drift - d_);
        fx_[cur_]->blend(a_, bwT_, bdT_);
        if (snap) { bw_ = bwT_; bd_ = bdT_; }
        mixT_ = mix; lvT_ = lv; onT_ = on ? 1.0f : 0.0f;
        trails_ = trails && fx_[cur_]->tails();
        env_ = e; env_.on = on;
        if (!idle_) fx_[cur_]->control(a_, m_, d_, env_, n);
    }

    void process(float* L, float* R, int n)
    {
        Effect* f = fx_[cur_].get();
        if (onT_ == 0.0f && on_ <= 0.0f)                          // off: asleep, or ringing out
        {
            if (want_ != cur_) { load(want_); idle_ = true; fade_ = 1.0f; }
            else if (fade_ >= 1.0f && !trails_ && !idle_) { f->reset(); idle_ = true; }
            if (idle_) { act_ = 0; return; }
        }
        if (idle_) { idle_ = false; quiet_ = 0; f->reset(); f->control(a_, m_, d_, env_, n); ramp_ = 0.0f; prime_ = f->latency() ? f->latency() + 32 : 0; if (prime_) fade_ = 0.0f; }

        const int lat = std::min(f->latency(), kDry - 1);
        const bool add = f->additive();
        const float dm = (mixT_ - mix_) / (float)n, dv = (lvT_ - lv_) / (float)n;
        float yl[kBlock], yr[kBlock], wl[kBlock], wr[kBlock], pk = 0;
        // Nearly always nothing is switching: just the effect, Mix and Level.
        if (on_ == 1.0f && onT_ == 1.0f && ramp_ >= 1.0f && fade_ >= 1.0f && want_ == cur_)
        {
            if (lat) for (int i = 0; i < n; ++i)
            {
                dl_[(size_t)dp_] = L[i]; dr_[(size_t)dp_] = R[i];
                const int rp = (dp_ - lat) & (kDry - 1); yl[i] = dl_[(size_t)rp]; yr[i] = dr_[(size_t)rp]; dp_ = (dp_ + 1) & (kDry - 1);
            }
            else { std::memcpy(yl, L, sizeof(float) * (size_t)n); std::memcpy(yr, R, sizeof(float) * (size_t)n); }
            std::memcpy(wl, L, sizeof(float) * (size_t)n); std::memcpy(wr, R, sizeof(float) * (size_t)n);
            f->process(wl, wr, n);
            float w = wetOf(add, mix_, bw_) * lv_, d = dryOf(add, mix_, bd_) * lv_;
            const float w1 = wetOf(add, mixT_, bwT_) * lvT_, d1 = dryOf(add, mixT_, bdT_) * lvT_, dw = (w1 - w) / (float)n, dd = (d1 - d) / (float)n;
            for (int i = 0; i < n; ++i)
            {
                w += dw; d += dd;
                pk = std::max(pk, std::fabs(wl[i]) + std::fabs(wr[i]));
                L[i] = yl[i] * d + wl[i] * w; R[i] = yr[i] * d + wr[i] * w;
            }
            mix_ = mixT_; lv_ = lvT_; bw_ = bwT_; bd_ = bdT_; act_ = pk; return;
        }

        float o = on_;
        for (int i = 0; i < n; ++i)
        {
            dl_[(size_t)dp_] = L[i]; dr_[(size_t)dp_] = R[i];
            const int rp = (dp_ - lat) & (kDry - 1);
            yl[i] = dl_[(size_t)rp]; yr[i] = dr_[(size_t)rp];
            dp_ = (dp_ + 1) & (kDry - 1);
            o += clampv(onT_ - o, -sw_, sw_);
            ramp_ = std::min(1.0f, ramp_ + fs_);              // a new effect hears the input fade in: no hard edge in its delay line
            const float g = (trails_ ? o : 1.0f) * ramp_;
            wl[i] = L[i] * g; wr[i] = R[i] * g;
        }
        f->process(wl, wr, n);

        o = on_;
        const float dbw = (bwT_ - bw_) / (float)n, dbd = (bdT_ - bd_) / (float)n;
        for (int i = 0; i < n; ++i)
        {
            mix_ += dm; lv_ += dv;
            o += clampv(onT_ - o, -sw_, sw_);
            bw_ += dbw; bd_ += dbd;
            const float w = wetOf(add, mix_, bw_), d = dryOf(add, mix_, bd_);
            const float el = lv_ * (yl[i] * d + wl[i] * w), er = lv_ * (yr[i] * d + wr[i] * w);
            const float t = trails_ ? lv_ * w : 0.0f;
            float ol = o * el + (1 - o) * (L[i] + wl[i] * t), orr = o * er + (1 - o) * (R[i] + wr[i] * t);
            if (want_ != cur_) fade_ = std::max(0.0f, fade_ - fs_);
            else if (prime_ > 0) --prime_;
            else fade_ = std::min(1.0f, fade_ + fs_);
            pk = std::max(pk, std::fabs(wl[i]) + std::fabs(wr[i]));
            L[i] += (ol - L[i]) * fade_; R[i] += (orr - R[i]) * fade_;
        }
        mix_ = mixT_; lv_ = lvT_; bw_ = bwT_; bd_ = bdT_; on_ = o; act_ = pk;
        if (want_ != cur_ && fade_ <= 0.0f) { load(want_); fx_[cur_]->control(a_, m_, d_, env_, n); fx_[cur_]->blend(a_, bw_, bd_); bwT_ = bw_; bdT_ = bd_; }
        if (onT_ == 0.0f && on_ <= 0.0f && trails_)
        {
            quiet_ = pk < 2e-5f ? quiet_ + n : 0;
            if (quiet_ > (int)(0.6f * sr_)) { f->reset(); idle_ = true; }
        }
    }
    float activity() const { return act_; }

private:
    // Halo: Mix at noon = full dry and full wet. The others: Mix fades from dry to the effect, which
    // may itself keep some dry (a doubler adds to you, it does not replace you).
    static float wetOf(bool add, float m, float bw) { return (add ? std::min(1.0f, 2.0f * m) : m) * bw; }
    static float dryOf(bool add, float m, float bd) { return add ? std::min(1.0f, 2.0f - 2.0f * m) * bd : 1.0f - m + m * bd; }
    void load(int t) { cur_ = t; arena_.rewind(); fx_[cur_]->bind(arena_); fx_[cur_]->reset(); const int l = fx_[cur_]->latency(); prime_ = l ? l + 32 : 0; ramp_ = 0; }
    std::unique_ptr<Effect> fx_[kFx];
    Arena arena_; std::vector<float> dl_, dr_; FxEnv env_;
    float sr_ = 44100, a_ = 0, m_ = 0, d_ = 0, mix_ = 1, mixT_ = 1, bw_ = 1, bd_ = 0, bwT_ = 1, bdT_ = 0, lv_ = 1, lvT_ = 1, on_ = 0, onT_ = 0, fade_ = 1, ramp_ = 1, sw_ = 0.002f, fs_ = 0.004f, kc_ = 0.05f, act_ = 0;
    int cur_ = 0, want_ = 0, dp_ = 0, prime_ = 0, quiet_ = 0;
    bool trails_ = false, idle_ = false, fresh_ = true;
};

} // namespace pr2
#endif
