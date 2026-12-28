// character.h - EMBER, the CHARACTER pedal: five ways to push the signal.
// SPDX-License-Identifier: MIT
//
//   DRIVE  two soft stages with a mid push; cleans up when you play softly
//   SILK   gentle levelling, second-harmonic warmth, a lifted top
//   FUZZ   starved, asymmetric fuzz; sputters when Sens is low, octave when cranked
//   WAIL   drive into a resonator that follows your playing and starts to howl
//   SWELL  every note fades in, like riding a volume pedal
//
// Main control = Tilt (dark - flat - bright). Behaviour control = Sens: how
// hard the input hits the circuit, or how easily it is triggered.
#ifndef PR2_CHARACTER_H
#define PR2_CHARACTER_H
#include "fx/effect.h"

namespace pr2 {

inline float sensGain(float s) { return db((s - 0.5f) * 30.0f); }     // -15 .. +15 dB

// Makes the output about as loud as the input whatever the gain: tracks both
// levels slowly and applies the ratio (limited, so silence is never pumped up).
struct LevelMatch
{
    float in = 1e-4f, out = 1e-4f, g = 1.0f, c = 0.0003f, target = 1.0f;
    void prepare(float sr) { c = onePole(180.0f, sr / (float)kBlock); }
    void reset() { in = out = 1e-4f; g = 1.0f; }
    void block(float inPow, float outPow, float lo, float hi)
    {
        const float k = inPow > in ? std::min(1.0f, c * 6.0f) : c;
        in += k * (inPow - in); out += k * (outPow - out);
        target = clampv(std::sqrt((in + 1e-7f) / (out + 1e-7f)), lo, hi);
    }
};

// ---------------------------------------------------------------------------
class Drive : public Effect
{
public:
    void prepare(float sr) override { sr_ = sr; lm_.prepare(sr); }
    int latency() const override { return Over2::kLatency; }
    void reset() override { for (auto& c : c_) c = Ch(); lm_.reset(); mk_ = 0.3f; }
    void control(float a, float tilt, float sens, const FxEnv&, int) override
    {
        g1_ = db(2.0f + 34.0f * a) * sensGain(sens);
        push_ = 0.6f + 2.2f * a;
        bias_ = 0.10f + 0.22f * a;
        for (auto& c : c_)
        {
            c.hp.hz(70.0f + 230.0f * a, sr_);
            c.mid.set(720.0f, 0.7f, sr_);
            c.lpA.hz(9000.0f - 3500.0f * a, 2.0f * sr_);
            c.lpB.hz(11000.0f - 5200.0f * a, sr_);
            c.tl.set(tilt * 2.0f - 1.0f, sr_);
        }
        off_ = sat(bias_);
    }
    void process(float* L, float* R, int n) override
    {
        float* io[2] = {L, R};
        float pi = 0, po = 0;
        for (int k = 0; k < 2; ++k)
        {
            Held<Ch> keep(c_[k]); Ch& c = keep.v; float* x = io[k];
            float mk = mk_;
            for (int i = 0; i < n; ++i)
            {
                pi += x[i] * x[i];
                const float low = x[i] - c.hp.process(x[i]);             // lows pass round the clipper
                float v = x[i] - low;
                v = (v + push_ * c.mid.bp(v)) * g1_;
                float p, q; c.os.up(v, p, q);
                p = c.s2.process(1.5f * c.lpA.process(c.s1.process(p + bias_) - off_));
                q = c.s2.process(1.5f * c.lpA.process(c.s1.process(q + bias_) - off_));
                float y = c.dc.process(c.os.down(p, q)) + low * 1.1f;
                y = c.tl.process(c.lpB.process(y));
                po += y * y;
                mk += 0.002f * (lm_.g - mk);
                x[i] = y * mk;
            }
            if (k) mk_ = mk;
        }
        lm_.block(pi / (float)(2 * n), po / (float)(2 * n), 0.08f, 1.6f); lm_.g = lm_.target * 0.92f;
    }
private:
    struct Ch { HP1 hp; Svf mid; LP1 lpA, lpB; SatAA s1, s2; Over2 os; DcBlock dc; Tilt tl; };
    Ch c_[2]; LevelMatch lm_;
    float g1_ = 1, push_ = 1, bias_ = 0, off_ = 0, mk_ = 0.3f;
};

// ---------------------------------------------------------------------------
class Silk : public Effect
{
public:
    void prepare(float sr) override { sr_ = sr; lm_.prepare(sr); }
    int latency() const override { return Over2::kLatency; }
    void reset() override { for (auto& c : c_) c = Ch(); lm_.reset(); mk_ = 1; gr_ = 0; }
    void control(float a, float tilt, float sens, const FxEnv&, int) override
    {
        amt_ = a; in_ = sensGain(sens) * db(9.0f * a);
        bias_ = 0.28f + 0.2f * a; off_ = sat(bias_);
        att_ = onePole(12.0f, sr_); rel_ = onePole(160.0f, sr_);
        for (auto& c : c_) { c.body.set(95.0f, 0.8f, sr_); c.air.hz(4200.0f, sr_); c.tl.set(tilt * 2 - 1, sr_, 8.0f); }
    }
    void process(float* L, float* R, int n) override
    {
        float* io[2] = {L, R};
        float pi = 0, po = 0;
        for (int i = 0; i < n; ++i)
        {
            pi += L[i] * L[i] + R[i] * R[i];
            const float pk = std::max(std::fabs(L[i]), std::fabs(R[i])) * in_;
            const float over = 6.0206f * fastLog2(pk + 1e-6f) + 26.0f;   // threshold -26 dB after the input gain
            const float want = over > 0 ? over * 0.62f * amt_ : 0.0f;
            gr_ += (want > gr_ ? att_ : rel_) * (want - gr_);
            const float g = in_ * fastExp2(-gr_ * 0.16610f);
            mk_ += 0.002f * (lm_.g - mk_);
            for (int k = 0; k < 2; ++k)
            {
                Ch& c = c_[k];
                const float v = io[k][i] * g * 1.3f;
                float p, q; c.os.up(v, p, q);
                p = c.s.process(p + bias_) - off_; q = c.s.process(q + bias_) - off_;
                float y = c.dc.process(c.os.down(p, q));
                y = c.tl.process(y + amt_ * (0.45f * c.body.bp(y) + 0.55f * c.air.process(y)));
                po += y * y;
                io[k][i] = y * mk_;
            }
        }
        lm_.block(pi / (float)(2 * n), po / (float)(2 * n), 0.12f, 2.2f); lm_.g = lm_.target;
    }
private:
    struct Ch { SatAA s; Over2 os; DcBlock dc; Svf body; HP1 air; Tilt tl; };
    Ch c_[2]; LevelMatch lm_;
    float amt_ = 0, in_ = 1, bias_ = 0, off_ = 0, att_ = 0, rel_ = 0, gr_ = 0, mk_ = 1;
};

// ---------------------------------------------------------------------------
class Fuzz : public Effect
{
public:
    void prepare(float sr) override { sr_ = sr; for (auto& c : c_) c.env.set(1.5f, 70.0f, sr); lm_.prepare(sr); }
    int latency() const override { return Over2::kLatency; }
    void reset() override { for (auto& c : c_) { c = Ch(); c.env.set(1.5f, 70.0f, sr_); } lm_.reset(); mk_ = 0.25f; }
    void control(float a, float tilt, float sens, const FxEnv&, int) override
    {
        g_ = db(22.0f + 34.0f * a) * sensGain(sens);
        starve_ = 1.0f - smooth01(sens * 1.35f);                 // low Sens starves the bias: it sputters and gates
        oct_ = smooth01((a - 0.62f) / 0.38f) * 0.85f;
        for (auto& c : c_) { c.hp.hz(55.0f, sr_); c.ac.hz(70.0f, sr_); c.lp.hz(5200.0f, sr_); c.lp2.hz(8200.0f, sr_); c.scoop.set(620.0f, 0.6f, sr_); c.tl.set(tilt * 2 - 1, sr_, 12.0f); }
        slew_ = onePole(lerp(9.0f, 1.2f, tilt), sr_); lean_ = 0.45f * (tilt - 0.5f);   // Tilt also moves the bias and how fast it reacts
    }
    void process(float* L, float* R, int n) override
    {
        float* io[2] = {L, R};
        float pi = 0, po = 0;
        const float mk0 = mk_;
        for (int k = 0; k < 2; ++k)
        {
            Held<Ch> keep(c_[k]); Ch& c = keep.v; float* x = io[k]; float mk = mk0;
            for (int i = 0; i < n; ++i)
            {
                pi += x[i] * x[i];
                float v = c.hp.process(x[i]);
                v = c.ac.process(v + oct_ * (1.9f * std::fabs(v) - 0.75f * v));      // full-wave rectifier: octave up
                const float e = c.env.process(v) * g_;
                // the bias point sags as the note gets louder and collapses as it dies
                const float want = -0.30f - 0.55f * e / (1.0f + 1.4f * e) - starve_ * 1.15f / (1.0f + 0.22f * e) - lean_;
                c.bias += slew_ * (want - c.bias);
                const float gate = clampv((e - 0.03f - 0.22f * starve_) * 3.0f, 0.0f, 1.0f);
                c.gate += slew_ * (gate - c.gate);
                float p, q; c.os.up(v * g_, p, q);
                p = shape(c, p); q = shape(c, q);
                float y = c.dc.process(c.os.down(p, q)) * c.gate;
                y -= 0.42f * c.scoop.bp(y);
                y = c.tl.process(c.lp2.process(c.lp.process(y)));
                po += y * y;
                mk += 0.002f * (lm_.g - mk);
                x[i] = y * mk;
            }
            if (k) mk_ = mk;
        }
        lm_.block(pi / (float)(2 * n), po / (float)(2 * n), 0.05f, 1.1f); lm_.g = lm_.target * 0.9f;
    }
private:
    struct Ch { HP1 hp, ac; Env env; LP1 lp, lp2; Svf scoop; SatAA s1, s2; Over2 os; DcBlock dc; Tilt tl; float bias = -0.3f, gate = 0; };
    float shape(Ch& c, float u) const
    {
        const float a = c.s1.process(u + c.bias);                // first transistor, off-centre
        return c.s2.process(3.2f * (a + 0.25f)) * 0.8f;          // second one squares it off
    }
    Ch c_[2]; LevelMatch lm_;
    float lean_ = 0, g_ = 10, starve_ = 0, oct_ = 0, slew_ = 0.01f, mk_ = 0.25f;
};

// ---------------------------------------------------------------------------
class Wail : public Effect
{
public:
    void prepare(float sr) override { sr_ = sr; env_.set(4.0f, 180.0f, sr); lm_.prepare(sr); }
    int latency() const override { return Over2::kLatency; }
    bool tails() const override { return true; }
    void reset() override { for (auto& c : c_) c = Ch(); env_.reset(); env_.set(4.0f, 180.0f, sr_); lm_.reset(); f_ = 300; mk_ = 0.4f; }
    void control(float a, float tilt, float sens, const FxEnv&, int) override
    {
        amt_ = a; sens_ = sens;
        g_ = db(6.0f + 22.0f * a) * sensGain(sens);
        for (auto& c : c_) { c.tl.set(tilt * 2 - 1, sr_); c.lp.hz(7800.0f, sr_); c.hp.hz(80, sr_); }
        base_ = 105.0f * exp2f_(tilt * 3.4f);                       // Tilt: round and singing at the bottom, stabbing at the top
    }
    void process(float* L, float* R, int n) override
    {
        float* io[2] = {L, R};
        float pi = 0, po = 0, e = 0;
        for (int i = 0; i < n; ++i) e = env_.process(0.5f * (L[i] + R[i]) * sensGain(sens_));
        // louder playing pulls the resonance up; it falls back as the note dies
        const float oct = 3.4f * e * 3.0f / (1.0f + e * 3.0f);
        const float target = clampv(base_ * exp2f_(oct), 60.0f, 5200.0f);
        f_ += 0.18f * (target - f_);
        const float w = std::tan(kPi * f_ / (2.0f * sr_));
        // damping goes slightly negative when cranked: it howls, held by the saturator,
        // but only while something keeps feeding it
        const float alive = clampv(e * 40.0f, 0.0f, 1.0f);
        const float k = lerp(0.9f, 0.05f - 0.13f * alive * smooth01((amt_ - 0.55f) / 0.45f), std::pow(amt_, 0.6f));
        const float a1 = 1.0f / (1.0f + w * (w + k)), a2 = w * a1, a3 = w * a2;
        const float dirty = 0.55f - 0.25f * amt_, mk0 = mk_;
        for (int c1 = 0; c1 < 2; ++c1)
        {
            Ch& c = c_[c1]; float* x = io[c1]; float mk = mk0;
            for (int i = 0; i < n; ++i)
            {
                pi += x[i] * x[i];
                float v = c.hp.process(x[i]) * g_, p, q, d[2];
                c.os.up(v, p, q); d[0] = p; d[1] = q;
                for (float& u : d)
                {
                    const float s = c.s1.process(u + 0.15f) - 0.148f;
                    const float v3 = s * 0.7f - c.z2, b = a1 * c.z1 + a2 * v3, l = c.z2 + a2 * c.z1 + a3 * v3;
                    c.z1 = sat((2.0f * b - c.z1) * 0.55f) * 1.818f;      // the loop itself saturates
                    c.z2 = 2.0f * l - c.z2;
                    c.z2 = clampv(c.z2, -4.0f, 4.0f);
                    u = c.s2.process(1.5f * (dirty * s + (0.7f + amt_) * b));
                }
                const float y = c.tl.process(c.lp.process(c.dc.process(c.os.down(d[0], d[1]))));
                po += y * y;
                mk += 0.002f * (lm_.g - mk);
                x[i] = y * mk;
            }
            if (c1) mk_ = mk;
        }
        lm_.block(pi / (float)(2 * n), po / (float)(2 * n), 0.08f, 1.0f); lm_.g = lm_.target * 0.95f;
    }
private:
    struct Ch { HP1 hp; SatAA s1, s2; Over2 os; DcBlock dc; LP1 lp; Tilt tl; float z1 = 0, z2 = 0; };
    Ch c_[2]; Env env_; LevelMatch lm_;
    float amt_ = 0, sens_ = 0.5f, g_ = 1, base_ = 300, f_ = 300, mk_ = 0.4f;
};

// ---------------------------------------------------------------------------
class Swell : public Effect
{
public:
    void prepare(float sr) override { sr_ = sr; fast_.set(0.8f, 30.0f, sr); slow_.set(25.0f, 110.0f, sr); }
    void reset() override { fast_.reset(); slow_.reset(); g_ = 0; hold_ = 0; fall_ = 0; for (auto& t : tl_) t.reset(); }
    static float attack(float a) { return expMap(a, 0.03f, 1.6f); }
    void control(float a, float tilt, float sens, const FxEnv&, int) override
    {
        inc_ = 1.0f / (attack(a) * sr_); dec_ = onePole(120.0f + 500.0f * a, sr_);
        thr_ = 0.03f * exp2f_((0.5f - sens) * 7.0f);
        ratio_ = 2.6f - 1.3f * sens;
        for (auto& t : tl_) t.set(tilt * 2 - 1, sr_);
    }
    void process(float* L, float* R, int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            const float m = 0.5f * (std::fabs(L[i]) + std::fabs(R[i]));
            const float f = fast_.process(m), s = slow_.process(m);
            if (hold_ > 0) --hold_;
            else if (f > thr_ && f > s * ratio_) { hold_ = (int)(0.07f * sr_); fall_ = (int)(0.004f * sr_); }   // new note
            if (f < thr_ * 0.5f) g_ -= g_ * dec_;                                                                // the note is over: let it close
            if (fall_ > 0) { --fall_; g_ -= g_ * (1.0f / (float)(fall_ + 1)); }                                  // 4 ms down, no click
            else g_ = std::min(1.0f, g_ + inc_);
            const float y = g_ * g_ * (1.5f - 0.5f * g_) * 1.35f;                                                // curved, a little louder at the top
            L[i] = tl_[0].process(sat(L[i] * y * 0.9f) * 1.111f);
            R[i] = tl_[1].process(sat(R[i] * y * 0.9f) * 1.111f);
        }
    }
    void amountText(float v, char* o, size_t n) const override { fmtTime(o, n, attack(v)); }
private:
    Env fast_, slow_; Tilt tl_[2];
    float dec_ = 0.001f, g_ = 0, inc_ = 0.001f, thr_ = 0.02f, ratio_ = 1.8f; int hold_ = 0, fall_ = 0;
};

} // namespace pr2
#endif
