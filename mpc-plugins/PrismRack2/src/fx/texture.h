// texture.h - GRAIN, the TEXTURE pedal.
// SPDX-License-Identifier: MIT
//
//   FILTER    Tone sweeps low-pass <- open -> high-pass; Amount adds resonance and bite
//   SQUASH    slams everything to one level and drags the room noise up with it
//   CASSETTE  worn tape: wow, flutter, saturation, lost treble, hiss
//   BROKEN    a machine that is failing: dropouts, stuck grains, dying motor
//   STATIC    a station you cannot quite tune in
//
// Main control = Tone. Behaviour control = Drift: how unstable it all is.
#ifndef PR2_TEXTURE_H
#define PR2_TEXTURE_H
#include "fx/effect.h"

namespace pr2 {

class Filter : public Effect
{
public:
    void reset() override { for (auto& c : c_) c = Ch(); lfo_.seed(173); lf_ = 14.0f; hf_ = 4.0f; }
    void control(float a, float tone, float drift, const FxEnv& e, int n) override
    {
        lfo_.control(e.sync ? e.bpm / 60.0f / 8.0f : 0.23f, 0.8f, sr_, n, false, 0);
        const float t = tone * 2.0f - 1.0f + 0.55f * drift * sin01(lfo_.phase) * lfo_.depth;
        for (int i = 0; i < n; ++i) lfo_.tick();
        const float dead = 0.04f;
        const float lpT = std::log2(expMap(1.0f - clampv((-t - dead) / (1.0f - dead), 0.0f, 1.0f), 90.0f, 19000.0f));
        const float hpT = std::log2(expMap(clampv((t - dead) / (1.0f - dead), 0.0f, 1.0f), 16.0f, 6500.0f));
        lf_ += 0.12f * (lpT - lf_); hf_ += 0.12f * (hpT - hf_);
        const float q = 0.62f + 10.0f * a * a * a + 1.4f * a;
        for (auto& c : c_)
        {
            c.a.set(exp2f_(lf_), q, sr_); c.b.set(exp2f_(lf_) * 1.02f, 0.60f, sr_);
            c.h.set(exp2f_(hf_), q, sr_); c.g.set(exp2f_(hf_) * 0.98f, 0.60f, sr_);
        }
        dr_ = 1.0f + 2.6f * a; mk_ = 1.0f / (0.55f + 0.45f * dr_) * (1.0f + 0.25f * a);
        lpOn_ += 0.10f * ((lf_ < 14.15f ? 1.0f : 0.0f) - lpOn_); hpOn_ += 0.10f * ((hf_ > 4.05f ? 1.0f : 0.0f) - hpOn_);
    }
    void process(float* L, float* R, int n) override
    {
        float* io[2] = {L, R};
        for (int k = 0; k < 2; ++k)
        {
            Held<Ch> keep(c_[k]); Ch& c = keep.v; float* x = io[k];
            for (int i = 0; i < n; ++i)
            {
                float v = lerp(x[i], sat(x[i] * dr_) * mk_ * 1.0f, std::min(1.0f, (dr_ - 1.0f) * 1.2f));
                const float l = c.b.lp(c.a.lp(v)); v += lpOn_ * (l - v);
                const float h = c.g.hp(c.h.hp(v)); v += hpOn_ * (h - v);
                x[i] = std::fabs(v) > 0.8f ? 1.35f * sat(v * 0.82f) * 0.98f : v;
            }
        }
    }
private:
    struct Ch { Svf a, b, h, g; };
    Ch c_[2]; DriftLfo lfo_; float lf_ = 14, hf_ = 4, dr_ = 1, mk_ = 1, lpOn_ = 0, hpOn_ = 0;
};

class Squash : public Effect
{
public:
    void reset() override { det_ = 0; gr_ = 0; for (auto& t : tl_) t.reset(); w_.seed(181); nl_.reset(); nh_.reset(); }
    void control(float a, float tone, float drift, const FxEnv&, int n) override
    {
        th_ = -8.0f - 36.0f * a; sl_ = 1.0f - 1.0f / (2.5f + 17.0f * a);
        const float un = 1.0f + 0.9f * drift * w_.step(2.2f, sr_, n);
        at_ = onePole(lerp(9.0f, 0.6f, a) * clampv(un, 0.4f, 2.5f), sr_);
        rl_ = onePole(lerp(190.0f, 85.0f, a) * clampv(un, 0.3f, 2.5f), sr_);
        // make-up aims a -14 dB signal back at -10
        mk_ = std::max(0.0f, (-14.0f - th_) * sl_) * 0.86f;
        dc_ = onePole(1.4f, sr_);
        k_ = 0.8f + 1.6f * a;
        noise_ = 0.00016f * a * a * (1.0f + 3.0f * drift);
        tm_ = db(-5.0f * clampv(1 - 2 * tone, 0.0f, 1.0f));               // dark settings would otherwise be louder
        for (auto& t : tl_) t.set(tone * 2 - 1, sr_, 9.0f);
        nl_.hz(4200, sr_); nh_.hz(300, sr_);
    }
    void process(float* L, float* R, int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            const float ns = nh_.process(nl_.process(rng_.bi())) * noise_;
            const float l = L[i] + ns, r = R[i] + ns * 0.9f;
            det_ += dc_ * (std::max(l * l, r * r) - det_);
            const float over = 3.0103f * fastLog2(det_ + 1e-10f) - th_;
            const float red = over > 4 ? over * sl_ : (over > -4 ? sl_ * sq(over + 4) * 0.0625f : 0.0f);
            gr_ += (red > gr_ ? at_ : rl_) * (red - gr_);
            const float g = fastExp2((mk_ - gr_) * 0.166096f);
            const float o = tm_ / (0.72f + 0.42f * k_);
            L[i] = tl_[0].process(sat(l * g * k_)) * o; R[i] = tl_[1].process(sat(r * g * k_)) * o;
        }
    }
private:
    Tilt tl_[2]; Wander w_; Rng rng_; LP1 nl_; HP1 nh_;
    float det_ = 0, gr_ = 0, th_ = 0, sl_ = 0, at_ = 0, rl_ = 0, mk_ = 0, dc_ = 0, k_ = 1, noise_ = 0, tm_ = 1;
};

class Cassette : public Effect
{
public:
    float memory(float sr) const override { return 2.0f * (float)Delay::need(0.05f * sr); }
    void bind(Arena& a) override { for (auto& d : d_) d.bind(a, 0.05f * sr_); }
    int latency() const override { return (int)(0.008f * sr_); }
    void reset() override { for (auto& d : d_) d.clear(); for (auto& c : c_) c = Ch(); wow_.seed(191); fl_.seed(192); sc_.seed(193); az_.seed(194); drop_.seed(195); m_ = 0; lv_ = 1; nl_.reset(); nh_.reset(); }
    void control(float a, float tone, float drift, const FxEnv&, int n) override
    {
        wow_.control(0.55f, 0.6f, sr_, n, false, 0); fl_.control(8.7f, 0.8f, sr_, n, false, 0);
        const float d = 0.10f + 0.90f * drift;
        wa_ = (0.0003f + 0.0036f * d * d) * sr_; fa_ = (0.000015f + 0.00016f * d) * sr_;
        rn_ = sc_.step(2.6f, sr_, n) * 0.0011f * d * d * sr_;
        // tape loses highs in patches as it lifts from the head
        const float lift = clampv(drop_.step(1.7f, sr_, n) * 1.7f - 0.75f + 0.25f * a, 0.0f, 1.0f) * a;
        lt_ = 1.0f - 0.5f * lift;
        const float fc = expMap(tone, 1500.0f, 15000.0f) * (1.0f - 0.45f * a) * (1.0f - 0.5f * lift);
        const float az = 1.0f + 0.25f * a * az_.step(0.4f, sr_, n);
        c_[0].lp.set(fc, 0.62f, sr_); c_[1].lp.set(fc * az, 0.62f, sr_);
        for (auto& c : c_) { c.bump.set(82.0f, 1.0f, sr_); c.hp.hz(38.0f + 70.0f * a, sr_); }
        g_ = 1.0f + 3.4f * a; ig_ = (1.0f + 0.55f * a) / g_; bp_ = 0.25f + 0.5f * a;
        hs_ = 0.0002f + 0.0052f * a * a;
        nl_.hz(9000, sr_); nh_.hz(1200, sr_);
    }
    void process(float* L, float* R, int n) override
    {
        const float base = (float)latency();
        for (int i = 0; i < n; ++i)
        {
            m_ += 0.003f * (rn_ - m_); lv_ += 0.002f * (lt_ - lv_);
            const float t = base + wa_ * sin01(wow_.tick()) + fa_ * sin01(fl_.tick()) + m_;
            d_[0].write(L[i]); d_[1].write(R[i]);
            const float h = nh_.process(nl_.process(rng_.bi())) * hs_;
            L[i] = c_[0].run(d_[0].cub(std::max(2.0f, t)), g_, ig_, bp_) * lv_ + h;
            R[i] = c_[1].run(d_[1].cub(std::max(2.0f, t * 1.004f)), g_, ig_, bp_) * lv_ + h * 0.8f;
        }
    }
private:
    struct Ch { Svf lp, bump; HP1 hp; float run(float x, float g, float ig, float b) { x = hp.process(x); x = sat(x * g) * ig; x += b * bump.bp(x); return lp.lp(x); } };
    Delay d_[2]; Ch c_[2]; DriftLfo wow_, fl_; Wander sc_, az_, drop_; Rng rng_; LP1 nl_; HP1 nh_;
    float wa_ = 0, fa_ = 0, rn_ = 0, m_ = 0, lt_ = 1, lv_ = 1, g_ = 1, ig_ = 1, bp_ = 0, hs_ = 0;
};

class Broken : public Effect
{
public:
    float memory(float sr) const override { return 2.0f * (float)Delay::need(1.3f * sr); }
    void bind(Arena& a) override { for (auto& d : d_) d.bind(a, 1.3f * sr_); }
    int latency() const override { return (int)(0.006f * sr_); }
    void reset() override { for (auto& d : d_) d.clear(); rng_.seed(0xBADF00D); w_.seed(211); ev_ = 0; ti_ = 0; x_ = 0; ex_ = 0; g_ = 1; wait_ = 2000; for (auto& l : lp_) l.reset(); }
    void control(float a, float tone, float drift, const FxEnv&, int n) override
    {
        a_ = a; dr_ = drift;
        const float und = w_.step(0.9f, sr_, n);
        tone_ = expMap(tone, 900.0f, 15000.0f);
        for (auto& l : lp_) l.set(tone_ * (1.0f - 0.3f * a * std::fabs(und)), 0.7f, sr_);
        wb_ = und * 0.0032f * a * (0.3f + drift) * sr_;
        gn_ = 1.0f + 2.0f * a; ign_ = (1.0f + 0.4f * a) / gn_;
    }
    void process(float* L, float* R, int n) override
    {
        const float base = (float)latency() + 0.0035f * sr_;
        for (int i = 0; i < n; ++i)
        {
            d_[0].write(L[i]); d_[1].write(R[i]);
            if (ev_ == 0 && --wait_ <= 0) begin();
            float tg = 1.0f, goal = 0.0f;
            if (ev_)
            {
                const float t = ti_ / tl_; ti_ += 1.0f;
                if (ev_ == 1) tg = deep_;                                                   // the tape lifts off
                else if (ev_ == 2)                                                          // the head sticks: same grain again and again
                {
                    x_ += 1.0f; if (x_ >= gr_) x_ = 0.0f;
                    goal = ti_ - x_;
                    const float e = std::min(x_, gr_ - x_) / (0.0025f * sr_); tg = clampv(e, 0.0f, 1.0f);
                    ex_ = goal;
                }
                else { const float s = t < 0.45f ? t / 0.45f : (1.0f - t) / 0.55f; ex_ = smooth01(s) * sag_; tg = 1.0f - 0.4f * smooth01(s); }   // the motor sags and catches up
                if (ti_ >= tl_) { ev_ = 0; wait_ = (int)(gap() * sr_); if (ex_ > 4.0f) { back_ = 1.0f; from_ = ex_; } ex_ = 0; }
            }
            sm_ += 0.002f * (wb_ - sm_);
            g_ += 0.008f * (tg - g_);
            const float at = base + sm_ + ex_;
            float l = d_[0].cub(at), r = d_[1].cub(at);
            if (back_ > 0.0f)                                                               // crossfade home after a stuck grain
            {
                const float w = back_; back_ -= 1.0f / (0.006f * sr_);
                l = lerp(l, d_[0].cub(base + sm_ + from_), w); r = lerp(r, d_[1].cub(base + sm_ + from_), w);
            }
            L[i] = lp_[0].lp(sat(l * gn_) * ign_) * g_; R[i] = lp_[1].lp(sat(r * gn_) * ign_) * g_;
        }
    }
private:
    float gap() { return lerp(1.9f, 0.05f, std::pow(a_, 0.7f)) * (0.35f + 1.3f * rng_.uni()); }
    void begin()
    {
        if (a_ < 0.02f) { wait_ = 4000; return; }
        ti_ = 0; x_ = 0;
        const float r = rng_.uni();
        if (r < 0.34f) { ev_ = 1; tl_ = (0.03f + 0.20f * a_ * rng_.uni()) * sr_; deep_ = 1.0f - (0.4f + 0.6f * a_) * (0.6f + 0.4f * rng_.uni()); }
        else if (r < 0.34f + 0.36f * a_) { ev_ = 2; gr_ = (0.022f + 0.11f * rng_.uni()) * sr_; tl_ = gr_ * (float)(2 + (int)(rng_.uni() * (2.0f + 5.0f * a_))); tl_ = std::min(tl_, 1.1f * sr_); }
        else { ev_ = 3; tl_ = (0.12f + 0.55f * rng_.uni()) * sr_; sag_ = (0.004f + 0.05f * a_ * (0.3f + 0.7f * dr_) * rng_.uni()) * sr_; }
    }
    Delay d_[2]; Rng rng_; Wander w_; Svf lp_[2];
    int ev_ = 0, wait_ = 0; float ti_ = 0, tl_ = 1, x_ = 0, gr_ = 1000, ex_ = 0, g_ = 1, a_ = 0, dr_ = 0, tone_ = 9000, wb_ = 0, sm_ = 0, deep_ = 0, sag_ = 0, back_ = 0, from_ = 0, gn_ = 1, ign_ = 1;
};

class Static : public Effect
{
public:
    void reset() override { for (auto& c : c_) c = Ch(); sig_.seed(223); hum_.seed(227); fade_.seed(229); ph_ = 0; s_ = 1; hold_ = 0; crack_ = 0; }
    void control(float a, float tone, float drift, const FxEnv&, int n) override
    {
        const float hz = 0.25f + 5.0f * drift;
        const float raw = 0.5f + 0.5f * sig_.step(hz, sr_, n) + 0.22f * fade_.step(hz * 3.1f, sr_, n);
        // Amount pulls you away from the station: reception holds, then breaks up
        sg_ = 1.0f - a * smooth01(1.25f * a + 0.25f - 0.75f * raw);
        const float lost = 1.0f - sg_;
        const float mid = expMap(tone, 420.0f, 3600.0f), wd = lerp(3.2f, 1.25f, std::sqrt(a));
        for (auto& c : c_) { c.hp.set(std::max(30.0f, mid / wd * (0.15f + 0.85f * a)), 0.8f, sr_); c.lp.set(std::min(15000.0f, mid * wd * (1.0f + 3.0f * (1.0f - a))), 0.9f, sr_); }
        step_ = clampv(expMap(1.0f - 0.85f * lost * a, 1400.0f, 40000.0f) / sr_, 0.02f, 1.0f);   // digital-sounding smear as it breaks up
        q_ = exp2f_(15.0f - 10.5f * a * lost); iq_ = 1.0f / q_;
        nz_ = 0.030f * a * lost * lost + 0.0012f * a;
        wh_ = 0.012f * a * lost * drift; whInc_ = (mid * 1.7f + 900.0f * hum_.step(0.7f, sr_, n)) / sr_;
        gn_ = 1.0f + 3.0f * a; ign_ = (1.0f + 1.7f * a) / gn_;
        pc_ = 0.0009f * a * lost;
    }
    void process(float* L, float* R, int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            s_ += 0.0025f * (sg_ - s_);
            hold_ += step_;
            if (hold_ >= 1.0f) { hold_ -= 1.0f; hl_ = flr(L[i] * q_ + 0.5f) * iq_; hr_ = flr(R[i] * q_ + 0.5f) * iq_; }
            if (rng_.uni() < pc_) crack_ = rng_.bi() * 0.18f;
            crack_ *= 0.86f;
            ph_ += whInc_; ph_ -= flr(ph_);
            const float junk = rng_.bi() * nz_ + crack_ * (1.0f - s_) + sin01(ph_) * wh_;
            const float mono = 0.5f * (hl_ + hr_) * (1.0f - s_);                        // weak signals collapse to mono
            L[i] = c_[0].run((hl_ * s_ + mono) * lerp(0.5f, 1.0f, s_) + junk, gn_, ign_);
            R[i] = c_[1].run((hr_ * s_ + mono) * lerp(0.5f, 1.0f, s_) + junk * 0.92f, gn_, ign_);
        }
    }
private:
    struct Ch { Svf hp, lp; float run(float x, float g, float ig) { return lp.lp(sat(hp.hp(x) * g) * ig); } };
    Ch c_[2]; Wander sig_, hum_, fade_; Rng rng_;
    float s_ = 1, sg_ = 1, step_ = 1, hold_ = 0, hl_ = 0, hr_ = 0, q_ = 32768, iq_ = 1, nz_ = 0, wh_ = 0, whInc_ = 0, ph_ = 0, gn_ = 1, ign_ = 1, crack_ = 0, pc_ = 0;
};

} // namespace pr2
#endif
