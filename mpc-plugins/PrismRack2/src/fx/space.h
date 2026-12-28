// space.h - HALO, the SPACE pedal. Every effect here outputs echoes only (no dry).
// SPDX-License-Identifier: MIT
//
//   BUCKET   bucket-brigade echo: darker and rougher the longer the time
//   TAPE     three-head tape echo with head bump, saturation and a lazy motor
//   HALL     modulated 8-line reverb, half a second to endless
//   LAYERS   grabs what you play and stacks repeating layers of it
//   REVERSE  plays you backwards
//
// Main control = Time (or room size). Behaviour control = Drift: how far pitch
// and timing wander. Amount = feedback / decay / number of layers; the last few
// percent run away on purpose, held by the saturators.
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
        const float fc = clampv(3000.0f * std::pow(0.25f / s, 0.42f), 1100.0f, 7200.0f);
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
    void reset() override { for (auto& d : d_) d.clear(); for (auto& c : c_) c = Ch(); wow_.seed(97); flut_.seed(98); w_.seed(99); t_ = -1; mod_ = 0; }
    void control(float a, float time, float drift, const FxEnv& e, int n) override
    {
        want_ = std::min(timeOf(time, e), 2.95f) * sr_; if (t_ < 0) t_ = want_;
        gl_ = onePole(std::max(30.0f, e.glide * 900.0f), sr_);          // a motor changes speed slowly
        fb_ = a < 0.93f ? a * 1.02f : 0.95f + (a - 0.93f) * 1.5f;
        if (!e.on) fb_ = std::min(fb_, 0.60f);               // three heads add up
        const float d = 0.12f + 0.88f * drift;
        wow_.control(0.7f, 0.5f, sr_, n, false, 0); flut_.control(7.3f, 0.7f, sr_, n, false, 0);
        wa_ = 0.0016f * d * d * sr_; fa_ = 0.00009f * d * sr_;
        rnd_ = w_.step(1.3f, sr_, n) * 0.0014f * d * d * sr_;
        for (auto& c : c_) { c.lp.set(5200.0f - 2300.0f * drift, 0.68f, sr_); c.bump.set(105.0f, 0.9f, sr_); c.hp.hz(85.0f, sr_); }
        sm_ = onePole(8.0f, sr_);
    }
    void process(float* L, float* R, int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            t_ += gl_ * (want_ - t_);
            mod_ += sm_ * (rnd_ - mod_);
            const float m = 2.0f + 2.2f * wa_ + wa_ * sin01(wow_.tick()) + fa_ * sin01(flut_.tick()) + mod_;
            // the last head is the set time; the earlier ones fill in the rhythm and widen the picture
            const float h3l = d_[0].cub(t_ + m), h3r = d_[1].cub(t_ + m);
            const float h2 = d_[0].lin(t_ * 0.6667f + m), h1 = d_[1].lin(t_ * 0.3333f + m);
            const float l = h3l + 0.30f * h2, r = h3r + 0.24f * h1;
            write(0, L[i] + fb_ * h3l, c_[0]); write(1, R[i] + fb_ * h3r, c_[1]);
            L[i] = l * 0.95f; R[i] = r * 0.95f;
        }
    }
private:
    struct Ch { Svf lp, bump; HP1 hp; };
    void write(int k, float x, Ch& c)
    {
        float v = c.hp.process(x);
        v += 0.35f * c.bump.bp(v);
        d_[k].write(c.lp.lp((sat(v * 1.25f + 0.05f) - 0.0499376169f) * 0.82f));   // minus sat(0.05): silence in, silence out
    }
    Delay d_[2]; Ch c_[2]; DriftLfo wow_, flut_; Wander w_;
    float t_ = -1, want_ = 10000, gl_ = 0.0001f, fb_ = 0, wa_ = 0, fa_ = 0, rnd_ = 0, mod_ = 0, sm_ = 0.01f;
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
    static float decay(float a) { return a > 0.985f ? 120.0f : expMap(a, 0.5f, 24.0f); }
    void control(float a, float time, float drift, const FxEnv& e, int n) override
    {
        const float size = 0.42f + 1.25f * time, t60 = e.on ? decay(a) : std::min(decay(a), 7.0f);   // an endless hall ends when you switch it off
        preD_ = (0.004f + 0.11f * time * time) * sr_;
        for (int i = 0; i < N; ++i)
        {
            const float t = len(i) * size * sr_;
            if (at_[i] < 0) at_[i] = t;
            step_[i] = clampv((t - at_[i]) / (float)n, -0.25f, 0.25f);   // turning Time bends the tail instead of cutting it
            g_[i] = db(-60.0f * t / (t60 * sr_));
            hi_[i].hz(clampv(6800.0f - 2600.0f * time, 2500.0f, 9000.0f), sr_);
            lo_[i].hz(140.0f, sr_);
        }
        for (int i = 0; i < 4; ++i) lfo_[i].control(0.33f + 0.19f * (float)i, 0.5f, sr_, n, false, 0);
        mod_ = (0.00012f + 0.0011f * drift * drift + 0.0002f * drift) * sr_;
        in_.hz(8500.0f, sr_); hp_.hz(110.0f, sr_);
        out_ = 0.62f / std::sqrt(0.6f + 0.18f * std::min(t60, 12.0f));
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
    void amountText(float v, char* o, size_t n) const override { const float t = decay(v); if (t > 100) std::snprintf(o, n, "ENDLESS"); else std::snprintf(o, n, t < 10 ? "%.1f s" : "%.0f s", (double)t); }
private:
    static float len(int i) { static const float t[N] = {0.0331f, 0.0373f, 0.0419f, 0.0467f, 0.0523f, 0.0571f, 0.0619f, 0.0677f}; return t[i]; }
    static float ap(int i) { static const float t[4] = {0.0047f, 0.0036f, 0.0127f, 0.0093f}; return t[i]; }
    Delay pre_, l_[N], d_[4]; LP1 hi_[N], lo_[N], in_; HP1 hp_; DriftLfo lfo_[4];
    float at_[N] = {}, step_[N] = {}, g_[N] = {}, preD_ = 100, mod_ = 4, out_ = 0.5f;
};

// Three players read chunks of the recent past. Each takes a fresh chunk only when its
// repeats have run out, so phrases pile up and dissolve into one another.
class Layers : public Effect
{
public:
    float memory(float sr) const override { return 2.0f * (float)Delay::need(kEchoMem * 2.0f * sr); }
    void bind(Arena& a) override { for (auto& d : d_) d.bind(a, kEchoMem * 2.0f * sr_); }
    bool tails() const override { return true; }
    bool additive() const override { return true; }
    void reset() override { for (auto& d : d_) d.clear(); rng_.seed(0xC0117A9E); w_.seed(131); for (int i = 0; i < kP; ++i) { p_[i] = Pl(); } since_ = 0; next_ = 0; wob_ = 0; for (auto& l : lp_) l.reset(); energy_ = 0; }
    void control(float a, float time, float drift, const FxEnv& e, int n) override
    {
        len_ = clampv(timeOf(time, e), 0.05f, 1.45f) * sr_;
        reps_ = 1.0f + 11.0f * a * a;
        decay_ = std::pow(0.12f, 1.0f / (reps_ + 0.6f));
        drift_ = drift;
        wob_ = drift * drift * 0.0035f * sr_ * w_.step(0.6f, sr_, n);
        for (auto& l : lp_) l.hz(6500.0f, sr_);
    }
    void process(float* L, float* R, int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            d_[0].write(L[i]); d_[1].write(R[i]);
            energy_ += 0.0004f * (std::fabs(L[i]) + std::fabs(R[i]) - energy_);
            sm_ += 0.002f * (wob_ - sm_);
            if (++since_ >= (int)(len_ * (1.0f / 3.0f) * (float)(kP - 1)))      // stagger the players
            {
                since_ = 0;
                Pl& q = p_[next_];
                if (!q.on && energy_ > 0.0006f) { start(q); next_ = (next_ + 1) % kP; }
                else for (int k = 0; k < kP; ++k) if (!p_[k].on && energy_ > 0.0006f) { start(p_[k]); next_ = (k + 1) % kP; break; }
            }
            float l = 0, r = 0;
            for (Pl& q : p_)
            {
                if (!q.on) continue;
                const float t = q.pos / q.len;                                  // 0..1 through this repeat
                const float ed = std::min(1.0f, std::min(q.pos, q.len - q.pos) / (0.012f * sr_));
                // the write head keeps moving; `age` holds the chunk still under it
                const float where = q.rate > 0 ? q.pos * q.rate : q.len * -q.rate - q.pos * -q.rate;
                const float at = q.age + q.span - where + 3.0f + sm_ + std::fabs(wob_);
                const float g = q.g * smooth01(ed);
                const float a = d_[0].cub(at) * g, b = d_[1].cub(at) * g;
                l += a * q.pl + b * (1 - q.pr) * 0.4f; r += b * q.pr + a * (1 - q.pl) * 0.4f;
                (void)t;
                q.age += 1.0f; q.pos += 1.0f;
                if (q.pos >= q.len)
                {
                    q.pos = 0; q.g *= decay_;
                    if (q.g < 0.11f || q.age + q.span > d_[0].maxDelay() - 2000.0f) q.on = false;
                }
            }
            L[i] = lp_[0].process(l) * 1.05f; R[i] = lp_[1].process(r) * 1.05f;
        }
    }
    void amountText(float v, char* o, size_t n) const override { std::snprintf(o, n, "%.0f REPS", (double)(1.0f + 11.0f * v * v)); }
private:
    static constexpr int kP = 3;
    struct Pl { bool on = false; float pos = 0, len = 1, span = 1, age = 0, g = 0, rate = 1, pl = 1, pr = 1; };
    void start(Pl& q)
    {
        q.on = true; q.pos = 0; q.age = 0; q.g = 1.0f; q.len = len_;
        const float r = rng_.uni(), odd = 0.62f * drift_;                       // Drift invites reversed and octave layers
        q.rate = r < odd * 0.40f ? -1.0f : (r < odd * 0.72f ? 2.0f : (r < odd ? 0.5f : 1.0f));
        if (q.rate == 2.0f && len_ * 2.0f > d_[0].maxDelay() * 0.45f) q.rate = 1.0f;
        q.span = q.len * std::fabs(q.rate);
        const float pan = rng_.bi() * 0.8f; q.pl = std::min(1.0f, 1.0f - pan); q.pr = std::min(1.0f, 1.0f + pan);
    }
    Delay d_[2]; Pl p_[kP]; Rng rng_; Wander w_; LP1 lp_[2];
    float len_ = 20000, reps_ = 1, decay_ = 0.5f, drift_ = 0, wob_ = 0, sm_ = 0, energy_ = 0; int since_ = 0, next_ = 0;
};

class Reverse : public Effect
{
public:
    float memory(float sr) const override { return 2.0f * (float)Delay::need(2.0f * kEchoMem * sr); }
    void bind(Arena& a) override { for (auto& d : d_) d.bind(a, 2.0f * kEchoMem * sr_); }
    bool tails() const override { return true; }
    bool additive() const override { return true; }
    void reset() override { for (auto& d : d_) d.clear(); w_.seed(151); at_ = 0; len_ = 0; fl_ = fr_ = 0; for (auto& l : lp_) l.reset(); sm_ = 0; wob_ = 0; }
    void control(float a, float time, float drift, const FxEnv& e, int n) override
    {
        want_ = ((int)(clampv(timeOf(time, e), 0.05f, 2.8f) * sr_)) & ~1;
        if (!len_) len_ = want_;
        fb_ = e.on ? 0.94f * a : std::min(0.94f * a, 0.75f);
        wob_ = (drift * drift) * 0.006f * sr_ * w_.step(0.8f, sr_, n);
        for (auto& l : lp_) l.hz(7000.0f, sr_);
    }
    void process(float* L, float* R, int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            sm_ += 0.0015f * (wob_ - sm_);
            const float T = (float)len_, a = (float)at_;
            float b = a + 0.5f * T; if (b >= T) b -= T;
            const float s = sin01(0.5f * a / T), g = s * s, w = 0.006f * sr_ + sm_;
            const float l = g * d_[0].cub(2 * a + 2 + w) + (1 - g) * d_[0].cub(2 * b + 2 + w);
            const float r = g * d_[1].cub(2 * a + 2 + w) + (1 - g) * d_[1].cub(2 * b + 2 + w);
            d_[0].write(L[i] + sat(fl_ * fb_)); d_[1].write(R[i] + sat(fr_ * fb_));
            fl_ = lp_[0].process(l); fr_ = lp_[1].process(r);
            L[i] = l * 1.1f; R[i] = r * 1.1f;
            if (++at_ >= len_) at_ = 0;
            // a new length is only taken while this head is silent and the other is resynchronised
            if (at_ == 0 && len_ != want_) { len_ = want_; }
        }
    }
private:
    Delay d_[2]; Wander w_; LP1 lp_[2]; int at_ = 0, len_ = 0, want_ = 20000; float fb_ = 0, fl_ = 0, fr_ = 0, wob_ = 0, sm_ = 0;
};

} // namespace pr2
#endif
