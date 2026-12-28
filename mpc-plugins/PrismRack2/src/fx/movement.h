// movement.h - SWAY, the MOVEMENT pedal.
// SPDX-License-Identifier: MIT
//
//   DOUBLE   a second take beside you, never quite in time or tune
//   VIBRATO  pitch bend from a shimmer to seasick
//   PHASER   six stages; Amount adds depth, then feedback
//   TREMOLO  Amount goes from a pulse to hard chopping
//   PITCH    Amount picks the interval (-12 .. +12); Rate jumps between it and you
//
// Main control = Rate. Behaviour control = Drift: speed and depth wander, as if
// the oscillator were old and warm.
#ifndef PR2_MOVEMENT_H
#define PR2_MOVEMENT_H
#include "fx/effect.h"

namespace pr2 {

class Double : public Effect
{
public:
    float memory(float sr) const override { return 2.0f * (float)Delay::need(0.08f * sr); }
    void bind(Arena& a) override { for (auto& d : d_) d.bind(a, 0.08f * sr_); }
    bool additive() const override { return true; }
    void reset() override { for (auto& d : d_) d.clear(); for (int i = 0; i < 4; ++i) { w_[i].seed(101u + 77u * (uint32_t)i); at_[i] = 0; } lp_[0].reset(); lp_[1].reset(); first_ = true; }
    void control(float a, float rate, float drift, const FxEnv& e, int n) override
    {
        const float hz = rateOf(rate, e);
        static const float base[4] = {17.0f, 26.0f, 9.0f, 34.0f};      // ms
        const float spread = 0.6f + 1.0f * a;
        for (int i = 0; i < 4; ++i)
        {
            // each voice wanders by itself; the deviation is set in cents, so fast rates do not go out of tune
            const float dev = lerp(0.0015f, 0.011f, a) * (1.0f + 1.6f * drift);
            const float ms = std::min(6.0f, 1000.0f * dev / (2.0f * std::max(0.08f, hz)));
            const float t = (base[i] * spread + ms * w_[i].step(hz * (0.8f + 0.17f * (float)i), sr_, n)) * 0.001f * sr_;
            step_[i] = first_ ? 0.0f : (t - at_[i]) / (float)n;
            if (first_) at_[i] = t;
        }
        first_ = false;
        v2_ = smooth01((a - 0.35f) / 0.65f);
        g_ = 0.75f / std::sqrt(1.0f + v2_ * v2_) * (0.8f + 0.45f * a);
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
            L[i] = lp_[0].process(l) * g_ * 1.25f; R[i] = lp_[1].process(r) * g_ * 1.25f;
        }
    }
private:
    Delay d_[2]; Wander w_[4]; LP1 lp_[2];
    float at_[4] = {}, step_[4] = {}, v2_ = 0, g_ = 1; bool first_ = true;
};

class Vibrato : public Effect
{
public:
    float memory(float sr) const override { return 2.0f * (float)Delay::need(0.09f * sr); }
    void bind(Arena& a) override { for (auto& d : d_) d.bind(a, 0.09f * sr_); }
    void reset() override { for (auto& d : d_) d.clear(); lfo_.seed(31); amp_ = -1; }
    static float cents(float a) { return 4.0f + 216.0f * a * a; }
    void control(float a, float rate, float drift, const FxEnv& e, int n) override
    {
        const float hz = rateOf(rate, e); float ph = 0; const bool lk = lockPhase(rate, e, ph);
        lfo_.control(hz, drift, sr_, n, lk, ph);
        // constant musical depth at any speed: sweep time = deviation / (2 pi f)
        const float dev = cents(a) / 1200.0f * 0.6931f;
        const float want = std::min(0.036f, dev / (kTwoPi * std::max(hz, 0.05f))) * sr_ * lfo_.depth;
        if (amp_ < 0) { amp_ = want; mid_ = want; }
        target_ = want;
        slow_ = onePole(60.0f, sr_);
    }
    void process(float* L, float* R, int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            amp_ += slow_ * (target_ - amp_); mid_ += slow_ * (amp_ - mid_);
            const float p = lfo_.tick();
            // a slightly pointed sine, the way a scanner or tape-vibrato moves
            const float s = 0.94f * sin01(p) + 0.06f * sin01(3.0f * p);
            const float t = 3.0f + std::max(amp_, mid_) + amp_ * s;
            d_[0].write(L[i]); d_[1].write(R[i]);
            L[i] = d_[0].cub(t); R[i] = d_[1].cub(t);
        }
    }
    void amountText(float v, char* o, size_t n) const override { std::snprintf(o, n, "%d CENT", (int)std::lround(cents(v))); }
private:
    Delay d_[2]; DriftLfo lfo_; float amp_ = -1, mid_ = 0, target_ = 0, slow_ = 0.001f;
};

class Phaser : public Effect
{
public:
    void reset() override { for (auto& c : c_) c = Ch(); lfo_.seed(47); }
    void control(float a, float rate, float drift, const FxEnv& e, int n) override
    {
        const float hz = rateOf(rate, e) * (e.sync ? 1.0f : 0.6f); float ph = 0; const bool lk = lockPhase(rate, e, ph);
        lfo_.control(hz, drift, sr_, n, lk, ph);
        depth_ = (0.35f + 0.65f * smooth01(a * 1.6f)) * lfo_.depth;
        fb_ = 0.86f * smooth01((a - 0.25f) / 0.75f);
        wet_ = 0.35f + 0.65f * smooth01(a * 2.2f);
    }
    void process(float* L, float* R, int n) override
    {
        float* io[2] = {L, R};
        for (int s = 0; s < n; s += 8)
        {
            const int e = std::min(n, s + 8);
            float p = lfo_.phase; for (int i = s; i < e; ++i) p = lfo_.tick();
            for (int k = 0; k < 2; ++k)
            {
                Ch& c = c_[k];
                float q = p + (k ? 0.17f : 0.0f); q -= std::floor(q);
                const float tri = 1.0f - 4.0f * std::fabs(q - 0.5f), sw = 0.5f + 0.5f * depth_ * (0.8f * tri + 0.2f * sin01(q));
                const float f = 180.0f * exp2f_(4.7f * clampv(sw, 0.0f, 1.0f));
                const float w = std::tan(kPi * std::min(f, 0.4f * sr_) / sr_), g1 = (w - 1.0f) / (w + 1.0f), dg = (g1 - c.g) / (float)(e - s);
                for (int i = s; i < e; ++i)
                {
                    c.g += dg;
                    const float x = io[k][i];
                    float y = x + fb_ * sat(c.fb);
                    for (int m = 0; m < 6; ++m)
                    {
                        // staggered like mismatched parts
                        static const float off[6] = {0.0f, 0.03f, -0.025f, 0.04f, -0.035f, 0.015f};
                        const float g = clampv(c.g + off[m] * (1.0f - c.g * c.g), -0.999f, 0.999f);
                        const float o = g * y + c.z[m]; c.z[m] = y - g * o; y = o;
                    }
                    c.fb = y;
                    io[k][i] = (x + wet_ * y) * (0.72f - 0.10f * fb_);
                }
            }
        }
    }
private:
    struct Ch { float z[6] = {}, fb = 0, g = -0.9f; };
    Ch c_[2]; DriftLfo lfo_; float depth_ = 0.5f, fb_ = 0, wet_ = 1;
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
private:
    DriftLfo lfo_; LP1 lp_[2]; float g_[2] = {1, 1}, depth_ = 0, hard_ = 1, norm_ = 1, harm_ = 0, wide_ = 0, sl_ = 0.02f;
};

class Pitch : public Effect
{
public:
    float memory(float sr) const override { return 2.0f * (float)Delay::need(0.16f * sr); }
    void bind(Arena& a) override { for (auto& d : d_) d.bind(a, 0.16f * sr_); }
    void reset() override { for (auto& d : d_) d.clear(); w_.seed(71); at_ = 0.006f * sr_; old_ = 0; xf_ = 0; semi_ = 99; ph_ = 0; for (auto& l : lp_) l.reset(); }
    static int semis(float a) { return clampv((int)std::lround((a - 0.5f) * 24.0f), -12, 12); }
    void control(float a, float rate, float drift, const FxEnv& e, int n) override
    {
        const int st = semis(a);
        float to = (float)st;
        // Rate at minimum = steady interval. Above it the pedal jumps between the interval and your own pitch.
        if (rate > 0.03f)
        {
            const float hz = rateOf(rate, e); float lk = 0;
            if (lockPhase(rate, e, lk)) ph_ = lk; else { ph_ += hz * (float)n / sr_; ph_ -= std::floor(ph_); }
            if (ph_ >= 0.5f) to = 0.0f;
        }
        to += drift * drift * 0.9f * w_.step(1.1f, sr_, n);
        if (semi_ > 50) semi_ = to;
        semi_ += 0.22f * (to - semi_);                                   // about 3 ms: a jump, not a click
        inc_ = std::fabs(semi_) < 0.004f ? 0.0f : 1.0f - exp2f_(semi_ / 12.0f);
        len_ = (int)(0.0075f * sr_);
        lo_ = 4.0f + (float)len_ * std::max(0.0f, -inc_) * 1.05f;
        for (auto& l : lp_) l.hz(st > 0 ? 11000.0f : 9000.0f, sr_);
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
            L[i] = lp_[0].process(l); R[i] = lp_[1].process(r);
        }
    }
    void amountText(float v, char* o, size_t n) const override { const int s = semis(v); if (s) std::snprintf(o, n, "%+d ST", s); else std::snprintf(o, n, "UNISON"); }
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
    Delay d_[2]; Wander w_; LP1 lp_[2]; float at_ = 200, old_ = 0, inc_ = 0, semi_ = 99, ph_ = 0, lo_ = 10; int xf_ = 0, xl_ = 1, len_ = 300;
};

} // namespace pr2
#endif
