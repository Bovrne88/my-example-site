// movement.h - SWAY, the MOVEMENT pedal.
// SPDX-License-Identifier: MIT
//
//   DOUBLE   overdubs of yourself. Rate = how late they come, up to a slap-back; Amount adds them;
//            Drift = sudden small slips in pitch
//   VIBRATO  Rate, depth in cents; Drift turns the sine into a random, stereo tape warble
//   PHASER   Amount adds depth and stages, from 2 to 12; Drift unsettles the sweep
//   TREMOLO  Amount goes from a flutter to a hard chop; Drift makes it uneven
//   PITCH    Rate = -1 to +1 octave, gliding; Amount = how much; Drift = grit and instability
#ifndef PR2_MOVEMENT_H
#define PR2_MOVEMENT_H
#include "fx/effect.h"

namespace pr2 {

class Double : public Effect
{
public:
    float memory(float sr) const override { return 2.0f * (float)Delay::need(0.22f * sr); }
    void bind(Arena& a) override { for (auto& d : d_) d.bind(a, 0.22f * sr_); }
    void reset() override { for (auto& d : d_) d.clear(); for (int i = 0; i < 4; ++i) { w_[i].seed(101u + 77u * (uint32_t)i); at_[i] = 0; sl_[i] = Slip(); } rng_.seed(0xD0B1E); lp_[0].reset(); lp_[1].reset(); first_ = true; }
    static float late(float rate) { return expMap(rate, 0.010f, 0.110f); }
    void blend(float a, float& wet, float& dry) const override { wet = 1.05f * smooth01(a * 1.05f); dry = 1.0f - 0.15f * a; }
    void control(float a, float rate, float drift, const FxEnv&, int n) override
    {
        static const float at[4] = {1.0f, 1.31f, 0.62f, 1.58f};       // two takes, then two more behind them
        const float base = late(rate);
        for (int i = 0; i < 4; ++i)
        {
            Slip& s = sl_[i];                                          // Drift: a take slides for a moment, then comes back
            if ((s.wait -= n) <= 0)
            {
                s.from = s.now; s.to = std::fabs(s.now) > 0.0005f ? 0.0f : rng_.bi() * 0.0065f * drift;
                s.len = (int)((0.10f + 0.30f * rng_.uni()) * sr_); s.at = 0;
                s.wait = s.len + (int)(lerp(2.6f, 0.15f, drift) * (0.4f + rng_.uni()) * sr_);
            }
            if (s.at < s.len) { s.at += n; s.now = lerp(s.from, s.to, smooth01((float)s.at / (float)s.len)); }
            const float t = std::min(0.2f, base * at[i] + 0.004f + 0.0011f * w_[i].step(0.5f + 0.1f * (float)i, sr_, n) + s.now + 0.0066f * drift) * sr_;
            if (first_) at_[i] = t;
            step_[i] = clampv((t - at_[i]) / (float)n, -0.4f, 0.4f);   // turning Rate slides the takes, it never jumps
        }
        first_ = false;
        v2_ = smooth01((a - 0.45f) / 0.55f) * 0.8f; g_ = 1.0f / std::sqrt(1.0f + v2_ * v2_);
        for (auto& l : lp_) l.hz(9500.0f, sr_);
    }
    void process(float* L, float* R, int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            d_[0].write(L[i]); d_[1].write(R[i]);
            for (int k = 0; k < 4; ++k) at_[k] += step_[k];
            const float l = d_[0].cub(at_[0]) + v2_ * d_[1].cub(at_[3]);
            const float r = d_[1].cub(at_[1]) + v2_ * d_[0].cub(at_[2]);
            L[i] = lp_[0].process(l) * g_; R[i] = lp_[1].process(r) * g_;
        }
    }
    bool mainText(float v, const FxEnv&, char* o, size_t n) const override { fmtTime(o, n, late(v)); return true; }
private:
    struct Slip { float now = 0, from = 0, to = 0; int at = 0, len = 0, wait = 4000; };
    Delay d_[2]; Wander w_[4]; Slip sl_[4]; Rng rng_; LP1 lp_[2];
    float at_[4] = {}, step_[4] = {}, v2_ = 0, g_ = 1; bool first_ = true;
};

class Vibrato : public Effect
{
public:
    float memory(float sr) const override { return 2.0f * (float)Delay::need(0.12f * sr); }
    void bind(Arena& a) override { for (auto& d : d_) d.bind(a, 0.12f * sr_); }
    void reset() override { for (auto& d : d_) d.clear(); lfo_.seed(31); r_[0].seed(33); r_[1].seed(37); amp_ = -1; at_[0] = at_[1] = 0; }
    static float cents(float a) { return 4.0f + 216.0f * a * a; }
    void control(float a, float rate, float drift, const FxEnv& e, int n) override
    {
        const float hz = rateOf(rate, e); float ph = 0; const bool lk = lockPhase(rate, e, ph);
        lfo_.control(hz, 0.5f * drift, sr_, n, lk, ph);
        // constant musical depth at any speed: sweep time = deviation / (2 pi f)
        const float dev = cents(a) / 1200.0f * 0.6931f, want = std::min(0.036f, dev / (kTwoPi * std::max(hz, 0.05f))) * sr_;
        const bool first = amp_ < 0;
        if (first) { amp_ = want; mid_ = want; }
        const float s = std::min(1.0f, onePole(60.0f, sr_) * (float)n);
        amp_ += s * (want - amp_); mid_ += s * (amp_ - mid_);
        const float p = lfo_.phase + lfo_.inc * (float)n; lfo_.phase = p - flr(p);
        for (int k = 0; k < 2; ++k)
        {
            // a slightly pointed sine; Drift swaps it for a random curve, different on each side
            const float q = lfo_.phase + (k ? 0.22f * drift : 0.0f), sn = 0.94f * sin01(q) + 0.06f * sin01(3.0f * q);
            const float t = 3.0f + 1.25f * std::max(amp_, mid_) + amp_ * lerp(sn, 1.25f * r_[k].step(1.5f * hz, sr_, n), drift);
            if (first) at_[k] = t;
            step_[k] = (t - at_[k]) / (float)n;
        }
    }
    void process(float* L, float* R, int n) override
    {
        float* io[2] = {L, R};
        for (int k = 0; k < 2; ++k)
        {
            float t = at_[k]; const float st = step_[k]; float* x = io[k];
            for (int i = 0; i < n; ++i) { t += st; d_[k].write(x[i]); x[i] = d_[k].cub(t); }
            at_[k] = t;
        }
    }
    void amountText(float v, char* o, size_t n) const override { std::snprintf(o, n, "%d CENT", (int)std::lround(cents(v))); }
    bool mainText(float v, const FxEnv& e, char* o, size_t n) const override { rateText(v, e, o, n); return true; }
private:
    Delay d_[2]; DriftLfo lfo_; Wander r_[2]; float amp_ = -1, mid_ = 0, at_[2] = {}, step_[2] = {};
};

class Phaser : public Effect
{
public:
    void reset() override { for (auto& c : c_) c = Ch(); lfo_.seed(47); }
    static float speed(float rate, const FxEnv& e) { return rateOf(rate, e) * (e.sync ? 1.0f : 0.6f); }      // sweeps per second, also what the display shows
    static float stages(float a) { return 2.0f + 10.0f * clampv(a, 0.0f, 1.0f); }
    void control(float a, float rate, float drift, const FxEnv& e, int n) override
    {
        const float hz = speed(rate, e); float ph = 0; const bool lk = lockPhase(rate, e, ph);
        lfo_.control(hz, drift, sr_, n, lk, ph);
        depth_ = (0.40f + 0.60f * smooth01(a * 1.5f)) * lfo_.depth;
        fb_ = 0.80f * smooth01((a - 0.20f) / 0.80f);
        wet_ = 0.55f + 0.45f * smooth01(a * 3.0f);
        // between two even stage counts both are heard, so the knob has no steps
        const float s = 0.5f * (stages(a) - 2.0f); lo_ = std::min(4, (int)s); mixUp_ = s - (float)lo_; lo_ = 2 * lo_ + 1;
        base_ = lerp(260.0f, 130.0f, a); span_ = lerp(4.2f, 5.0f, a);
    }
    void process(float* L, float* R, int n) override
    {
        float* io[2] = {L, R};
        // staggered like mismatched parts
        static const float off[12] = {0.0f, 0.03f, -0.025f, 0.04f, -0.035f, 0.015f, 0.05f, -0.045f, 0.02f, -0.01f, 0.035f, -0.03f};
        for (int s = 0; s < n; s += 16)
        {
            const int e = std::min(n, s + 16);
            const float p = lfo_.phase + lfo_.inc * (float)(e - s); lfo_.phase = p - flr(p);
            for (int k = 0; k < 2; ++k)
            {
                Ch& c = c_[k];
                float q = lfo_.phase + (k ? 0.17f : 0.0f); q -= flr(q);
                const float tri = 1.0f - 4.0f * std::fabs(q - 0.5f), sw = 0.5f + 0.5f * depth_ * (0.8f * tri + 0.2f * sin01(q));
                const float w = kPi * std::min(base_ * exp2f_(span_ * clampv(sw, 0.0f, 1.0f)), 0.3f * sr_) / sr_, t = w * (1.0f + w * w * (0.33333f + 0.13333f * w * w));
                const float g1 = (t - 1.0f) / (t + 1.0f), dg = (g1 - c.g) / (float)(e - s);
                const int last = lo_ + 2; float g[12], z[12];
                for (int m = 0; m < 12; ++m) z[m] = c.z[m];
                for (int i = s; i < e; ++i)
                {
                    c.g += dg;
                    const float x = io[k][i], d = 1.0f - c.g * c.g; float y = x + fb_ * sat(c.fb), a = 0;
                    for (int m = 0; m <= last; ++m)
                    {
                        g[m] = clampv(c.g + off[m] * d, -0.999f, 0.999f);
                        const float o = g[m] * y + z[m]; z[m] = y - g[m] * o; y = o;
                        if (m == lo_) a = y;
                    }
                    y = a + mixUp_ * (y - a);
                    c.fb = y;
                    io[k][i] = (x + wet_ * y) * (0.72f - 0.10f * fb_);
                }
                for (int m = 0; m < 12; ++m) c.z[m] = m <= last ? z[m] : 0.0f;
            }
        }
    }
    void amountText(float v, char* o, size_t n) const override { std::snprintf(o, n, "%d STAGES", 2 * (int)std::lround(0.5f * stages(v))); }
    bool mainText(float v, const FxEnv& e, char* o, size_t n) const override { if (e.sync) rateText(v, e, o, n); else fmtHz(o, n, speed(v, e)); return true; }
private:
    struct Ch { float z[12] = {}, fb = 0, g = -0.9f; };
    Ch c_[2]; DriftLfo lfo_; float depth_ = 0.5f, fb_ = 0, wet_ = 1, mixUp_ = 0, base_ = 200, span_ = 4.5f; int lo_ = 1;
};

class Tremolo : public Effect
{
public:
    void reset() override { lfo_.seed(59); for (auto& g : g_) g = 1; for (auto& l : lp_) l.reset(); }
    void control(float a, float rate, float drift, const FxEnv& e, int n) override
    {
        const float hz = rateOf(rate, e); float ph = 0; const bool lk = lockPhase(rate, e, ph);
        lfo_.control(hz, drift, sr_, n, lk, ph);
        depth_ = clampv(a / 0.55f, 0.0f, 1.0f) * std::min(1.0f, lfo_.depth);
        hard_ = 1.0f + 14.0f * sq(clampv((a - 0.5f) / 0.5f, 0.0f, 1.0f));
        norm_ = 1.0f / sat(hard_);
        harm_ = 0.35f * (1.0f - clampv((a - 0.4f) / 0.3f, 0.0f, 1.0f));  // low and high swing apart at gentle settings
        wide_ = 0.09f * drift;
        for (auto& l : lp_) l.hz(650.0f, sr_);
        sl_ = onePole(1.1f, sr_);
    }
    void process(float* L, float* R, int n) override
    {
        float* io[2] = {L, R};
        for (int i = 0; i < n; ++i)
        {
            const float p = lfo_.tick();
            for (int k = 0; k < 2; ++k)
            {
                const float s = sat(hard_ * sin01(p + (k ? wide_ : 0.0f))) * norm_;
                const float gh = 1.0f - depth_ * (0.5f - 0.5f * s);
                g_[k] += sl_ * (gh - g_[k]);
                const float x = io[k][i], lo = lp_[k].process(x), swing = harm_ * depth_ * s * 0.5f;
                io[k][i] = (x * g_[k] - lo * swing * 1.4f) * (1.0f + 0.28f * depth_);
            }
        }
    }
    bool mainText(float v, const FxEnv& e, char* o, size_t n) const override { rateText(v, e, o, n); return true; }
private:
    DriftLfo lfo_; LP1 lp_[2]; float g_[2] = {1, 1}, depth_ = 0, hard_ = 1, norm_ = 1, harm_ = 0, wide_ = 0, sl_ = 0.02f;
};

class Pitch : public Effect
{
public:
    float memory(float sr) const override { return 2.0f * (float)Delay::need(0.16f * sr); }
    void bind(Arena& a) override { for (auto& d : d_) d.bind(a, 0.16f * sr_); }
    void reset() override { for (auto& d : d_) d.clear(); w_.seed(71); at_ = 0.006f * sr_; old_ = 0; xf_ = 0; semi_ = 99; ph_ = 0; for (auto& l : lp_) l.reset(); }
    static float semis(float rate)                                          // glides, but rests a little on every semitone
    {
        const float x = (clampv(rate, 0.0f, 1.0f) - 0.5f) * 24.0f, k = flr(x + 0.5f), f = x - k;
        return k + (f < 0 ? -1.0f : 1.0f) * std::max(0.0f, std::fabs(f) - 0.14f) * (0.5f / 0.36f);
    }
    void blend(float a, float& wet, float& dry) const override { wet = std::pow(a, 0.8f); dry = std::pow(1.0f - a, 0.8f); }
    void control(float, float rate, float drift, const FxEnv&, int n) override
    {
        const float st = semis(rate), to = st + drift * drift * 0.8f * w_.step(1.3f, sr_, n);
        if (semi_ > 50) semi_ = to;
        semi_ += 0.22f * (to - semi_);                                   // about 3 ms: a jump, not a click
        inc_ = std::fabs(semi_) < 0.004f ? 0.0f : 1.0f - exp2f_(semi_ / 12.0f);
        len_ = (int)(0.0075f * sr_);
        lo_ = 4.0f + (float)len_ * std::max(0.0f, -inc_) * 1.05f;
        for (auto& l : lp_) l.hz(lerp(11000.0f, 5200.0f, drift), sr_);
        hold_ = lerp(1.0f, 0.16f, std::sqrt(drift)); q_ = exp2f_(15.0f - 9.5f * drift); iq_ = 1.0f / q_; lofi_ = std::min(1.0f, drift * 6.0f);
    }
    // One read head glides through the last few milliseconds. When it runs out of room it
    // jumps to where the waveform looks most like what it was about to play.
    void process(float* L, float* R, int n) override
    {
        const float hi = 0.052f * sr_;
        for (int i = 0; i < n; ++i)
        {
            d_[0].write(L[i]); d_[1].write(R[i]);
            if (xf_ == 0) { if (inc_ < 0 && at_ < lo_) splice(1); else if (inc_ > 0 && at_ > hi) splice(-1); }
            at_ += inc_; old_ += inc_;
            float l = d_[0].cub(at_), r = d_[1].cub(at_);
            if (xf_ > 0)
            {
                const float w = smooth01((float)xf_ / (float)xl_); --xf_;
                l = lerp(l, d_[0].cub(old_), w); r = lerp(r, d_[1].cub(old_), w);
            }
            if (lofi_ > 0.0f)                                              // Drift: an old sampler's idea of your sound
            {
                ph_ += hold_;
                if (ph_ >= 1.0f) { ph_ -= 1.0f; hl_ = flr(l * q_ + 0.5f) * iq_; hr_ = flr(r * q_ + 0.5f) * iq_; }
                l += lofi_ * (hl_ - l); r += lofi_ * (hr_ - r);
            }
            L[i] = lp_[0].process(l); R[i] = lp_[1].process(r);
        }
    }
    bool mainText(float v, const FxEnv&, char* o, size_t n) const override { const float x = semis(v); if (std::fabs(x) < 0.05f) std::snprintf(o, n, "UNISON"); else if (std::fabs(x - flr(x + 0.5f)) < 0.05f) std::snprintf(o, n, "%+.0f ST", (double)x); else std::snprintf(o, n, "%+.1f ST", (double)x); return true; }
private:
    void splice(int dir)
    {
        const int a = (int)at_, jump = (int)(0.024f * sr_), span = (int)(0.020f * sr_), step = 3, N = 150;
        float best = -1e9f; int pick = 0;
        float ref[150]; for (int k = 0; k < N; ++k) ref[k] = mid(a + 1 + k * step);
        for (int lag = 0; lag < span; lag += step)
        {
            const float c = score(ref, a + dir * (jump + lag), N, step); if (c > best) { best = c; pick = lag; }
        }
        const int c0 = pick;                                               // then to the sample
        for (int lag = std::max(0, c0 - step + 1); lag < c0 + step; ++lag) { const float c = score(ref, a + dir * (jump + lag), N, step); if (c > best) { best = c; pick = lag; } }
        old_ = at_; at_ = std::max(4.0f, at_ + (float)(dir * (jump + pick))); xl_ = xf_ = len_;
    }
    float mid(int d) const { return d_[0].tap(d) + d_[1].tap(d); }
    float score(const float* ref, int at, int N, int step) const
    {
        if (at < 3) return -1e9f;
        float c = 0, e = 1e-9f; for (int k = 0; k < N; ++k) { const float v = mid(at + 1 + k * step); c += ref[k] * v; e += v * v; }
        return c / std::sqrt(e);
    }
    Delay d_[2]; Wander w_; LP1 lp_[2]; float at_ = 200, old_ = 0, inc_ = 0, semi_ = 99, ph_ = 0, hold_ = 1, q_ = 32768, iq_ = 1, lofi_ = 0, hl_ = 0, hr_ = 0, lo_ = 10; int xf_ = 0, xl_ = 1, len_ = 300;
};

} // namespace pr2
#endif
