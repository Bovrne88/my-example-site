// space.h - HALO, the SPACE pedal. Every effect here outputs echoes only (no dry).
// SPDX-License-Identifier: MIT
//
//   BUCKET   dark analogue-style echo; the last of Amount runs away
//   TAPE     bright, worn echo; Drift makes the repeats fall apart
//   HALL     Time blends through five spaces, chamber to cloud; Amount = dry to wet; Drift bends it
//   LAYERS   a loop you can scratch: turning Time plays it at double or half speed while it settles,
//            and what you hear is written back into it. Drift throws in double-speed repeats
//   REVERSE  Time = speed, half to double, normal in the middle; Amount = dry to wet
//
// Main control = Time. Behaviour control = Drift.
#ifndef PR2_SPACE_H
#define PR2_SPACE_H
#include "fx/effect.h"

namespace pr2 {

constexpr float kEchoMem = 3.1f;     // seconds per channel

class Bucket : public Effect
{
public:
    float memory(float sr) const override { return 2.0f * (float)Delay::need(kEchoMem * sr); }
    void bind(Arena& a) override { for (auto& d : d_) d.bind(a, kEchoMem * sr_); }
    bool tails() const override { return true; }
    bool additive() const override { return true; }
    void reset() override { for (auto& d : d_) d.clear(); for (auto& c : c_) c = Ch(); lfo_.seed(83); t_ = -1; }
    void control(float a, float time, float drift, const FxEnv& e, int n) override
    {
        const float s = timeOf(time, e);
        want_ = s * sr_; if (t_ < 0) t_ = want_;
        gl_ = onePole(std::max(4.0f, e.glide * 400.0f), sr_);
        fb_ = a < 0.93f ? a * 1.03f : 0.958f + (a - 0.93f) * 1.6f;
        // more stages of clock = less treble per second of delay
        const float fc = clampv(3000.0f * std::pow(0.25f / s, 0.42f) * (1.0f - 0.35f * drift), 900.0f, 7200.0f);
        for (auto& c : c_) { c.in.set(fc * 1.25f, 0.62f, sr_); c.out.set(fc, 0.8f, sr_); c.hp.hz(75.0f, sr_); }
        lfo_.control(0.55f, 0.6f, sr_, n, false, 0);
        wob_ = drift * drift * 0.0042f * sr_ * lfo_.depth;
        hiss_ = e.on ? 0.00010f + 0.00035f * std::min(1.0f, s) : 0.0f; if (!e.on) fb_ = std::min(fb_, 0.88f);
    }
    void process(float* L, float* R, int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            t_ += gl_ * (want_ - t_);
            const float m = wob_ * sin01(lfo_.tick());
            const float rl = d_[0].cub(t_ + wob_ + m), rr = d_[1].cub(t_ + wob_ - 0.8f * m);
            const float l = c_[0].out.lp(expand(c_[0], rl)), r = c_[1].out.lp(expand(c_[1], rr));
            const float fl = c_[0].hp.process(0.72f * l + 0.28f * r), fr = c_[1].hp.process(0.72f * r + 0.28f * l);
            write(0, L[i] + fl * fb_); write(1, R[i] + fr * fb_);
            L[i] = l; R[i] = r;
        }
    }
    bool mainText(float v, const FxEnv& e, char* o, size_t n) const override { timeText(v, e, o, n); return true; }
private:
    struct Ch { Svf in, out; HP1 hp; Env ec, ee; Ch() { ec.a = ee.a = 0.02f; ec.r = ee.r = 0.0009f; } };
    // 2:1 compander around the noisy line, tracked separately on each side like the real thing
    void write(int k, float x)
    {
        Ch& c = c_[k];
        const float v = c.in.lp(x), g = 1.0f / std::sqrt(c.ec.process(v) + 0.02f);
        d_[k].write(sat(v * g * 1.15f) + rng_.bi() * hiss_ * 6.0f);
    }
    static float expand(Ch& c, float y) { const float e = c.ee.process(y * 0.87f); return y * 0.87f * std::max(e, 0.004f); }
    Delay d_[2]; Ch c_[2]; DriftLfo lfo_; Rng rng_;
    float t_ = -1, want_ = 10000, gl_ = 0.001f, fb_ = 0, wob_ = 0, hiss_ = 0;
};

class TapeEcho : public Effect
{
public:
    float memory(float sr) const override { return 2.0f * (float)Delay::need(kEchoMem * sr); }
    void bind(Arena& a) override { for (auto& d : d_) d.bind(a, kEchoMem * sr_); }
    bool tails() const override { return true; }
    bool additive() const override { return true; }
    void reset() override { for (auto& d : d_) d.clear(); for (auto& c : c_) c = Ch(); wow_.seed(97); flut_.seed(98); w_.seed(99); wear_.seed(100); lift_ = liftT_ = 1; t_ = -1; mod_ = 0; }
    void control(float a, float time, float drift, const FxEnv& e, int n) override
    {
        want_ = std::min(timeOf(time, e), 2.95f) * sr_; if (t_ < 0) t_ = want_;
        gl_ = onePole(std::max(30.0f, e.glide * 900.0f), sr_);          // a motor changes speed slowly
        fb_ = a < 0.93f ? a * 1.05f : 0.977f + (a - 0.93f) * 1.6f;
        if (!e.on) fb_ = std::min(fb_, 0.80f);
        const float d = 0.12f + 0.88f * drift;
        wow_.control(0.7f, 0.5f, sr_, n, false, 0); flut_.control(7.3f, 0.7f, sr_, n, false, 0);
        wa_ = 0.0016f * d * d * sr_; fa_ = 0.00009f * d * sr_;
        rnd_ = w_.step(1.3f, sr_, n) * 0.0014f * d * d * sr_;
        for (auto& c : c_) { c.lp.set(7600.0f - 4300.0f * drift * (0.75f + 0.25f * wear_.step(1.9f, sr_, n)), 0.70f, sr_); c.bump.set(105.0f, 0.9f, sr_); c.hp.hz(85.0f, sr_); }
        sm_ = onePole(8.0f, sr_);
        liftT_ = 1.0f - 0.75f * drift * clampv(wear_.a * 1.6f - 0.35f, 0.0f, 1.0f);   // patches where the oxide has gone
    }
    void process(float* L, float* R, int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            t_ += gl_ * (want_ - t_);
            mod_ += sm_ * (rnd_ - mod_);
            const float m = 2.0f + 2.2f * wa_ + wa_ * sin01(wow_.tick()) + fa_ * sin01(flut_.tick()) + mod_;
            const float l = d_[0].cub(t_ + m), r = d_[1].cub(t_ * 1.0015f + m);      // the head sits a hair crooked
            lift_ += sm_ * 4.0f * (liftT_ - lift_);
            write(0, L[i] + fb_ * l * lift_, c_[0]); write(1, R[i] + fb_ * r * lift_, c_[1]);
            L[i] = l * 0.95f; R[i] = r * 0.95f;
        }
    }
    bool mainText(float v, const FxEnv& e, char* o, size_t n) const override { timeText(v, e, o, n); return true; }
private:
    struct Ch { Svf lp, bump; HP1 hp; };
    void write(int k, float x, Ch& c)
    {
        float v = c.hp.process(x);
        v += 0.35f * c.bump.bp(v);
        d_[k].write(c.lp.lp((sat(v * 1.25f + 0.05f) - 0.0499376169f) * 0.82f));   // minus sat(0.05): silence in, silence out
    }
    Delay d_[2]; Ch c_[2]; DriftLfo wow_, flut_; Wander w_, wear_;
    float lift_ = 1, liftT_ = 1, t_ = -1, want_ = 10000, gl_ = 0.0001f, fb_ = 0, wa_ = 0, fa_ = 0, rnd_ = 0, mod_ = 0, sm_ = 0.01f;
};

class Hall : public Effect
{
public:
    static constexpr int N = 8;
    float memory(float sr) const override
    {
        float m = (float)Delay::need(0.2f * sr);
        for (int i = 0; i < N; ++i) m += (float)Delay::need(len(i) * 1.75f * sr + 80);
        for (int i = 0; i < 4; ++i) m += (float)Delay::need(ap(i) * sr);
        return m;
    }
    void bind(Arena& a) override
    {
        pre_.bind(a, 0.2f * sr_);
        for (int i = 0; i < N; ++i) l_[i].bind(a, len(i) * 1.75f * sr_ + 80);
        for (int i = 0; i < 4; ++i) d_[i].bind(a, ap(i) * sr_);
    }
    bool tails() const override { return true; }
    bool additive() const override { return true; }
    void reset() override
    {
        pre_.clear(); for (auto& d : l_) d.clear(); for (auto& d : d_) d.clear();
        for (int i = 0; i < N; ++i) { hi_[i].reset(); lo_[i].reset(); at_[i] = -1; }
        for (int i = 0; i < 4; ++i) lfo_[i].seed(113u + 5u * (uint32_t)i);
        in_.reset(); hp_.reset();
    }
    struct Room { float size, t60, damp, pre, low; };
    static Room room(float t)                                          // five spaces, and everything between them
    {
        static const Room z[5] = {{0.30f, 0.38f, 4600.0f, 2.0f, 230.0f}, {0.50f, 0.95f, 6800.0f, 7.0f, 150.0f}, {0.82f, 2.3f, 8800.0f, 16.0f, 110.0f},
                                  {1.20f, 5.5f, 6400.0f, 30.0f, 90.0f}, {1.68f, 24.0f, 4300.0f, 48.0f, 80.0f}};
        const float x = clampv(t, 0.0f, 1.0f) * 4.0f; const int k = std::min(3, (int)x); const float f = smooth01(x - (float)k);
        const Room &a = z[k], &b = z[k + 1];
        return {lerp(a.size, b.size, f), a.t60 * exp2f_(fastLog2(b.t60 / a.t60) * f), lerp(a.damp, b.damp, f), lerp(a.pre, b.pre, f), lerp(a.low, b.low, f)};
    }
    static float decay(float t) { return room(t).t60; }
    void blend(float a, float& wet, float& dry) const override { wet = sin01(0.25f * a); dry = sin01(0.25f + 0.25f * a); }
    void control(float, float time, float drift, const FxEnv& e, int n) override
    {
        const Room q = room(time);
        const float t60 = e.on ? q.t60 : std::min(q.t60, 7.0f);        // a cloud drifts off when you switch it off
        preD_ = q.pre * 0.001f * sr_;
        hi_[0].hz(q.damp, sr_); lo_[0].hz(120.0f, sr_);
        for (int i = 0; i < N; ++i)
        {
            const float t = len(i) * q.size * sr_;
            if (at_[i] < 0) at_[i] = t;
            step_[i] = clampv((t - at_[i]) / (float)n, -0.25f, 0.25f);   // turning Time bends the tail instead of cutting it
            g_[i] = db(-60.0f * t / (t60 * sr_));
            hi_[i].a = hi_[0].a; lo_[i].a = lo_[0].a;
        }
        for (int i = 0; i < 4; ++i) lfo_[i].control(0.33f + 0.19f * (float)i + 0.5f * drift, 0.5f, sr_, n, false, 0);
        mod_ = (0.00012f + 0.0021f * drift * drift + 0.0003f * drift) * sr_;
        in_.hz(9500.0f, sr_); hp_.hz(q.low, sr_);
        out_ = 0.62f / std::sqrt(0.42f + 0.18f * std::min(t60, 12.0f));
    }
    // Every line is longer than a block, so a whole block can be read, mixed and written line by line.
    void process(float* L, float* R, int n) override
    {
        float x[kBlock], side[kBlock], o[N][kBlock], sum[kBlock];
        const float pd = std::max(1.0f, preD_);
        for (int s = 0; s < n; ++s)
        {
            pre_.write(hp_.process(in_.process(0.5f * (L[s] + R[s])))); x[s] = pre_.lin(pd);
            side[s] = 0.175f * (L[s] - R[s]); sum[s] = 0.0f;
        }
        for (int i = 0; i < 4; ++i)                                      // input diffusion
        {
            const int k = (int)(ap(i) * sr_) - 2; const float g = i < 2 ? 0.75f : 0.62f; float w[kBlock];
            float t[kBlock]; d_[i].read((float)k, 0.0f, t, n, false);
            for (int s = 0; s < n; ++s) { const float y = t[s]; w[s] = x[s] + g * y; x[s] = y - g * w[s]; }
            d_[i].write(w, n);
        }
        for (int i = 0; i < N; ++i)
        {
            float m = 0, dm = 0, z = hi_[i].z; const float a = hi_[i].a, g = g_[i], st = step_[i]; float* const y = o[i];
            if (i < 4)                                                   // slow movement: a straight line per block is exact enough
            {
                m = mod_ + mod_ * sin01(lfo_[i].phase); lfo_[i].phase += lfo_[i].inc * (float)n; lfo_[i].phase -= flr(lfo_[i].phase);
                dm = (mod_ + mod_ * sin01(lfo_[i].phase) - m) / (float)n;
            }
            l_[i].read(at_[i] + m, st + dm, y, n, i < 4);
            at_[i] += st * (float)n;
            for (int s = 0; s < n; ++s) { z += a * (y[s] - z); y[s] = z * g; sum[s] += y[s] * (2.0f / (float)N); }
            hi_[i].z = z;
        }
        for (int i = 0; i < N; ++i)
        {
            float w[kBlock], z = lo_[i].z; const float a = lo_[i].a, sg = i & 1 ? 1.0f : -1.0f;
            for (int s = 0; s < n; ++s)
            {
                float v = o[i][s] - sum[s] + 0.5f * x[s] + sg * side[s];
                z += a * (v - z); v -= 0.06f * z;                        // keeps very long tails from booming
                w[s] = std::fabs(v) > 1.0f ? 1.6f * sat(v * 0.8f) : v;
            }
            lo_[i].z = z; l_[i].write(w, n);
        }
        const float u = out_ * 1.35f;
        for (int s = 0; s < n; ++s)
        {
            L[s] = (o[0][s] + o[2][s] * 0.8f - o[5][s] * 0.6f + o[6][s] * 0.9f) * u;
            R[s] = (o[1][s] + o[3][s] * 0.8f - o[4][s] * 0.6f + o[7][s] * 0.9f) * u;
        }
    }
    bool mainText(float v, const FxEnv&, char* o, size_t n) const override
    {
        static const char* const z[5] = {"CHAMBER", "ROOM", "PLATE", "HALL", "CLOUD"};
        std::snprintf(o, n, "%s", z[clampv((int)(v * 4.0f + 0.5f), 0, 4)]); return true;
    }
private:
    static float len(int i) { static const float t[N] = {0.0331f, 0.0373f, 0.0419f, 0.0467f, 0.0523f, 0.0571f, 0.0619f, 0.0677f}; return t[i]; }
    static float ap(int i) { static const float t[4] = {0.0047f, 0.0036f, 0.0127f, 0.0093f}; return t[i]; }
    Delay pre_, l_[N], d_[4]; LP1 hi_[N], lo_[N], in_; HP1 hp_; DriftLfo lfo_[4];
    float at_[N] = {}, step_[N] = {}, g_[N] = {}, preD_ = 100, mod_ = 4, out_ = 0.5f;
};

class Layers : public Effect
{
public:
    float memory(float sr) const override { return 2.0f * (float)Delay::need(kEchoMem * sr); }
    void bind(Arena& a) override { for (auto& d : d_) d.bind(a, kEchoMem * sr_); }
    bool tails() const override { return true; }
    bool additive() const override { return true; }
    void reset() override { for (auto& d : d_) d.clear(); rng_.seed(0xC0117A9E); w_.seed(131); for (auto& l : lp_) l.reset(); for (auto& h : hp_) h.reset(); t_ = -1; v_ = 0; sm_ = wob_ = 0; dbl_ = false; left_ = 0; xf_ = 0; }
    void control(float a, float time, float drift, const FxEnv& e, int n) override
    {
        want_ = clampv(timeOf(time, e), 0.03f, 1.9f) * sr_; if (t_ < 0) t_ = want_;
        fb_ = a < 0.92f ? a * 1.05f : 0.966f + (a - 0.92f) * 1.5f; if (!e.on) fb_ = std::min(fb_, 0.80f);
        wob_ = (0.0002f + 0.0042f * drift * drift) * sr_ * (1.0f + w_.step(0.55f + drift, sr_, n));
        odd_ = 0.7f * drift;
        for (auto& l : lp_) l.hz(8200.0f - 2600.0f * drift, sr_);
        for (auto& h : hp_) h.hz(70.0f, sr_);
        k_ = 1.0f / (0.008f * sr_); sv_ = onePole(3.0f, sr_); xl_ = (int)(0.006f * sr_);
    }
    void process(float* L, float* R, int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            sm_ += 0.002f * (wob_ - sm_);
            if (--left_ <= 0)                                              // the loop comes round
            {
                left_ = std::max(64, (int)t_); at_ = 0; len_ = t_;
                dbl_ = rng_.uni() < odd_ && std::fabs(t_ - want_) < 2.0f && t_ > 0.04f * sr_;
            }
            float age = t_, old = 0;
            if (dbl_)                                                      // the last phrase twice at double speed; it ends exactly where the loop goes on
            {
                const float s = (float)at_; const int half = (int)(0.5f * len_);
                if (at_ == half) xf_ = xl_;
                age = at_ < half ? len_ - s : 2.0f * len_ - s; old = std::max(2.0f, len_ - s);
                if (++at_ >= (int)len_) { dbl_ = false; left_ = 0; }
            }
            else
            {
                // Time was turned: the head runs at up to double or down to half speed until the loop fits
                v_ += sv_ * (clampv((t_ - want_) * k_, -0.5f, 1.0f) - v_); t_ -= v_;
            }
            float l = d_[0].cub(age + sm_ + 3.0f), r = d_[1].cub(age + sm_ + 3.0f);
            if (xf_ > 0) { const float w = smooth01((float)xf_ / (float)xl_); --xf_; l = lerp(l, d_[0].cub(old + sm_ + 3.0f), w); r = lerp(r, d_[1].cub(old + sm_ + 3.0f), w); }
            const float fl = lp_[0].process(hp_[0].process(l)), fr = lp_[1].process(hp_[1].process(r));
            d_[0].write(L[i] + sat(fb_ * (0.75f * fl + 0.25f * fr))); d_[1].write(R[i] + sat(fb_ * (0.75f * fr + 0.25f * fl)));
            L[i] = l; R[i] = r;
        }
    }
    bool mainText(float v, const FxEnv& e, char* o, size_t n) const override { timeText(v, e, o, n); return true; }
private:
    Delay d_[2]; Rng rng_; Wander w_; LP1 lp_[2]; HP1 hp_[2];
    float want_ = 20000, t_ = -1, v_ = 0, k_ = 0.003f, sv_ = 0.01f, fb_ = 0, wob_ = 0, sm_ = 0, odd_ = 0, len_ = 1; int left_ = 0, at_ = 0, xf_ = 0, xl_ = 264; bool dbl_ = false;
};

class Reverse : public Effect
{
public:
    float memory(float sr) const override { return 2.0f * (float)Delay::need(3.0f * kMaxLen * sr + 2000.0f); }
    void bind(Arena& a) override { for (auto& d : d_) d.bind(a, 3.0f * kMaxLen * sr_ + 2000.0f); }
    bool tails() const override { return true; }
    bool additive() const override { return true; }
    void reset() override { for (auto& d : d_) d.clear(); w_.seed(151); at_ = 0; len_ = 0; fl_ = fr_ = 0; for (auto& l : lp_) l.reset(); sm_ = 0; wob_ = 0; r_ = -1; }
    static float speed(float t) { const float x = clampv(t, 0.0f, 1.0f) * 2.0f - 1.0f; return exp2f_((x < 0 ? -1.0f : 1.0f) * std::max(0.0f, std::fabs(x) - 0.06f) / 0.94f); }
    void blend(float a, float& wet, float& dry) const override { wet = sin01(0.25f * a); dry = sin01(0.25f + 0.25f * a); }
    void control(float, float time, float drift, const FxEnv& e, int n) override
    {
        float b = 60.0f / e.bpm; while (b > kMaxLen) b *= 0.5f;            // phrases one beat long: Tap sets them
        want_ = ((int)(b * sr_)) & ~1; if (!len_) len_ = want_;
        const float r = speed(time); if (r_ < 0) r_ = r;
        dr_ = clampv((r - r_) / (float)n, -0.00002f, 0.00002f);
        fb_ = 0.28f;
        wob_ = (drift * drift) * 0.007f * sr_ * w_.step(0.9f, sr_, n);
        for (auto& l : lp_) l.hz(7000.0f, sr_);
    }
    void process(float* L, float* R, int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            sm_ += 0.0015f * (wob_ - sm_); r_ += dr_;
            const float T = (float)len_, a = (float)at_, k = 1.0f + r_;    // age grows by one for the clock and by the speed for the tape
            float b = a + 0.5f * T; if (b >= T) b -= T;
            const float s = sin01(0.5f * a / T), g = s * s, w = 0.008f * sr_ + sm_;
            const float l = g * d_[0].cub(k * a + 2 + w) + (1 - g) * d_[0].cub(k * b + 2 + w);
            const float r = g * d_[1].cub(k * a + 2 + w) + (1 - g) * d_[1].cub(k * b + 2 + w);
            d_[0].write(L[i] + sat(fl_ * fb_)); d_[1].write(R[i] + sat(fr_ * fb_));
            fl_ = lp_[0].process(l); fr_ = lp_[1].process(r);
            L[i] = l * 1.15f; R[i] = r * 1.15f;
            if (++at_ >= len_) at_ = 0;
            // a new length is only taken while this head is silent and the other is resynchronised
            if (at_ == 0 && len_ != want_) { len_ = want_; }
        }
    }
    bool mainText(float v, const FxEnv&, char* o, size_t n) const override { const float x = speed(v); if (std::fabs(x - 1.0f) < 0.005f) std::snprintf(o, n, "NORMAL"); else std::snprintf(o, n, "x %.2f", (double)x); return true; }
private:
    static constexpr float kMaxLen = 1.2f;
    Delay d_[2]; Wander w_; LP1 lp_[2]; int at_ = 0, len_ = 0, want_ = 20000; float fb_ = 0, fl_ = 0, fr_ = 0, wob_ = 0, sm_ = 0, r_ = -1, dr_ = 0;
};

} // namespace pr2
#endif
