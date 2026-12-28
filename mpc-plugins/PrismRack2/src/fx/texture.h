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
    void reset() override { for (auto& c : c_) c = Ch(); lfo_.seed(173); lf_ = 14.2f; hf_ = 4.0f; lpOn_ = hpOn_ = 0; }
    static int style(float tone) { return tone < 0.30f ? 0 : (tone > 0.80f ? 2 : 1); }        // low pass, tilt, high pass
    static float place(float a, int st) { return st == 0 ? a - 1.0f : (st == 2 ? a : 2.0f * a - 1.0f); }   // -1 closed from above .. 0 open .. 1 closed from below
    static float lpHz(float t) { return expMap(1.0f - clampv((-t - 0.04f) / 0.96f, 0.0f, 1.0f), 90.0f, 19000.0f); }
    static float hpHz(float t) { return expMap(clampv((t - 0.04f) / 0.96f, 0.0f, 1.0f), 16.0f, 6500.0f); }
    void control(float a, float tone, float drift, const FxEnv& e, int n) override
    {
        lfo_.control(e.sync ? e.bpm / 60.0f / 8.0f : 0.23f, 0.8f, sr_, n, false, 0);
        lfo_.phase += lfo_.inc * (float)n; lfo_.phase -= flr(lfo_.phase);
        const float t = place(a, style(tone)) + 0.55f * drift * sin01(lfo_.phase) * lfo_.depth;
        lf_ += 0.12f * (fastLog2(lpHz(t)) - lf_); hf_ += 0.12f * (fastLog2(hpHz(t)) - hf_);
        const float lh = exp2f_(lf_), hh = exp2f_(hf_);
        c_[0].a.set(lh, 1.15f, sr_); c_[0].b.set(lh * 1.02f, 0.60f, sr_); c_[0].h.set(hh, 1.05f, sr_); c_[0].g.set(hh * 0.98f, 0.60f, sr_);
        c_[1].a.like(c_[0].a); c_[1].b.like(c_[0].b); c_[1].h.like(c_[0].h); c_[1].g.like(c_[0].g);
        lpOn_ += 0.10f * ((lf_ < 14.15f ? 1.0f : 0.0f) - lpOn_); hpOn_ += 0.10f * ((hf_ > 4.05f ? 1.0f : 0.0f) - hpOn_);
    }
    void process(float* L, float* R, int n) override
    {
        float* io[2] = {L, R}; const bool lo = lpOn_ > 1e-4f, hi = hpOn_ > 1e-4f;
        for (int k = 0; k < 2; ++k)
        {
            Held<Ch> keep(c_[k]); Ch& c = keep.v; float* x = io[k];
            for (int i = 0; i < n; ++i)
            {
                float v = x[i];
                if (lo) v += lpOn_ * (c.b.lp(c.a.lp(v)) - v);
                if (hi) v += hpOn_ * (c.g.hp(c.h.hp(v)) - v);
                x[i] = std::fabs(v) > 0.8f ? 1.35f * sat(v * 0.82f) * 0.98f : v;
            }
        }
    }
    void amountText(float v, char* o, size_t n) const override { std::snprintf(o, n, "%d%%", (int)std::lround(v * 100)); }
    bool mainText(float v, const FxEnv&, char* o, size_t n) const override { static const char* const z[3] = {"LOW PASS", "TILT", "HIGH PASS"}; std::snprintf(o, n, "%s", z[style(v)]); return true; }
private:
    struct Ch { Svf a, b, h, g; };
    Ch c_[2]; DriftLfo lfo_; float lf_ = 14.2f, hf_ = 4, lpOn_ = 0, hpOn_ = 0;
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
        k_ = 0.8f + 1.3f * a + 3.2f * sq(clampv((a - 0.7f) / 0.3f, 0.0f, 1.0f));   // the last third overdrives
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
        const float d = std::min(1.2f, 0.06f + 0.46f * a + 0.80f * drift);    // Amount wears the machine, Drift loosens it further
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
    void reset() override { for (auto& d : d_) d.clear(); rng_.seed(0xBADF00D); w_.seed(211); motor_.seed(213); ev_ = 0; ti_ = 0; x_ = 0; ex_ = 0; g_ = 1; wait_ = 2000; am_ = 1; back_ = 0; for (auto& l : lp_) l.reset(); }
    void control(float a, float tone, float drift, const FxEnv&, int n) override
    {
        a_ = a; dr_ = drift;
        const float und = w_.step(0.9f, sr_, n);
        for (auto& l : lp_) l.set(expMap(tone, 900.0f, 15000.0f) * (1.0f - 0.3f * a * std::fabs(und)), 0.7f, sr_);
        // an out-of-round capstan: level and pitch flutter together, faster as it gets worse
        motor_.control(3.1f + 6.5f * a, 0.35f + 0.5f * drift, sr_, n, false, 0);
        motor_.phase += motor_.inc * (float)n; motor_.phase -= flr(motor_.phase);
        const float m = sin01(motor_.phase), am = 1.0f - 0.45f * a * a * (0.5f - 0.5f * m) * motor_.depth;
        dam_ = (am - am_) / (float)n;
        wb_ = und * 0.0032f * a * (0.3f + drift) * sr_ + 0.00042f * a * (0.4f + drift) * m * sr_;
        gn_ = 1.0f + 2.0f * a; ign_ = (1.0f + 0.4f * a) / gn_;
    }
    void process(float* L, float* R, int n) override
    {
        const float base = (float)latency() + 0.0042f * sr_;
        for (int i = 0; i < n; ++i)
        {
            d_[0].write(L[i]); d_[1].write(R[i]);
            if (ev_ == 0 && --wait_ <= 0) begin();
            float tg = 1.0f;
            if (ev_)
            {
                const float t = ti_ / tl_; ti_ += 1.0f;
                if (ev_ == 1) tg = deep_;                                                   // the tape lifts off
                else if (ev_ == 2)                                                          // the head sticks: same grain again and again
                {
                    x_ += 1.0f; if (x_ >= gr_) x_ = 0.0f;
                    tg = clampv(std::min(x_, gr_ - x_) / (0.0025f * sr_), 0.0f, 1.0f);
                    ex_ = ti_ - x_;
                }
                else { const float s = t < 0.6f ? t / 0.6f : (1.0f - t) / 0.4f; ex_ = smooth01(s) * sag_; tg = 1.0f - 0.35f * smooth01(s); }   // the motor gives way: the pitch drops, then rushes back
                if (ti_ >= tl_) { ev_ = 0; wait_ = (int)(gap() * sr_); if (ex_ > 4.0f) { back_ = 1.0f; from_ = ex_; } ex_ = 0; }
            }
            sm_ += 0.004f * (wb_ - sm_); am_ += dam_;
            g_ += 0.008f * (tg - g_);
            const float at = base + sm_ + ex_;
            float l = d_[0].cub(at), r = d_[1].cub(at);
            if (back_ > 0.0f)                                                               // crossfade home after a stuck grain
            {
                const float w = back_; back_ -= 1.0f / (0.006f * sr_);
                l = lerp(l, d_[0].cub(base + sm_ + from_), w); r = lerp(r, d_[1].cub(base + sm_ + from_), w);
            }
            const float g = g_ * am_;
            L[i] = lp_[0].lp(sat(l * gn_) * ign_) * g; R[i] = lp_[1].lp(sat(r * gn_) * ign_) * g;
        }
    }
private:
    float gap() { return lerp(2.2f, 0.10f, std::pow(a_, 0.6f)) * (0.75f + (0.4f + 0.8f * dr_) * rng_.uni()); }     // roughly periodic; Drift scatters it
    void begin()
    {
        if (a_ < 0.02f) { wait_ = 4000; return; }
        ti_ = 0; x_ = 0;
        const float r = rng_.uni();
        if (r < 0.62f) { ev_ = 3; tl_ = (0.22f + 0.50f * rng_.uni()) * sr_; sag_ = tl_ * (0.06f + 0.30f * a_) * (0.6f + 0.4f * rng_.uni()); }
        else if (r < 0.86f) { ev_ = 1; tl_ = (0.03f + 0.20f * a_ * rng_.uni()) * sr_; deep_ = 1.0f - (0.4f + 0.6f * a_) * (0.6f + 0.4f * rng_.uni()); }
        else { ev_ = 2; gr_ = (0.022f + 0.11f * rng_.uni()) * sr_; tl_ = std::min(gr_ * (float)(2 + (int)(rng_.uni() * (1.0f + 5.0f * a_))), 1.1f * sr_); }
    }
    Delay d_[2]; Rng rng_; Wander w_; DriftLfo motor_; Svf lp_[2];
    int ev_ = 0, wait_ = 0; float ti_ = 0, tl_ = 1, x_ = 0, gr_ = 1000, ex_ = 0, g_ = 1, a_ = 0, dr_ = 0, wb_ = 0, sm_ = 0, deep_ = 0, sag_ = 0, back_ = 0, from_ = 0, gn_ = 1, ign_ = 1, am_ = 1, dam_ = 0;
};

class Static : public Effect
{
public:
    float memory(float sr) const override { return 2.0f * (float)Delay::need(0.4f * sr); }
    void bind(Arena& a) override { for (auto& d : d_) d.bind(a, 0.4f * sr_); }
    void reset() override { for (auto& d : d_) d.clear(); call_.seed(233); bz_ = bg_ = bgT_ = 0; pk_ = 0; wait_ = 9000; for (auto& c : c_) c = Ch(); sig_.seed(223); hum_.seed(227); fade_.seed(229); ph_ = 0; s_ = 1; hold_ = 0; crack_ = 0; }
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
        // further along: packets go missing and the last one is repeated, then a phone looks for its network
        loss_ = clampv(1.0f - std::fabs(a - 0.62f) / 0.42f, 0.0f, 1.0f);
        const float ring = call_.step(1.4f + 2.0f * drift, sr_, n);
        bgT_ = 0.10f * clampv((a - 0.50f) / 0.5f, 0.0f, 1.0f) * clampv(ring * 3.0f - 0.3f, 0.0f, 1.0f); bzi_ = 217.0f / sr_;
    }
    void process(float* L, float* R, int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            s_ += 0.0025f * (sg_ - s_);
            d_[0].write(L[i]); d_[1].write(R[i]);
            if (pk_ > 0)                                                    // repeating the last good packet
            {
                const float e = std::min(1.0f, std::min((float)px_, (float)(pl_ - px_)) * 0.03f);
                L[i] = d_[0].tap(pa_ - px_ + 1) * e; R[i] = d_[1].tap(pa_ - px_ + 1) * e;
                ++pa_; if (++px_ >= pl_) { px_ = 0; --pk_; }
            }
            else if (--wait_ <= 0)
            {
                wait_ = (int)((0.06f + 1.1f * rng_.uni() * (1.3f - loss_)) * sr_);
                if (rng_.uni() < loss_) { pl_ = (int)((0.012f + 0.045f * rng_.uni()) * sr_); pk_ = 2 + (int)(rng_.uni() * 4.0f); px_ = 0; pa_ = pl_; if ((pk_ + 1) * pl_ > (int)(0.35f * sr_)) pk_ = 2; }
            }
            bg_ += 0.01f * (bgT_ - bg_); bz_ += bzi_; if (bz_ >= 1.0f) { bz_ -= 1.0f; if (++fr_ >= 26) fr_ = 0; }
            const float buzz = bg_ * (fr_ < 25 ? (bz_ < 0.125f ? 1.0f : -0.143f) : 0.0f);
            hold_ += step_;
            if (hold_ >= 1.0f) { hold_ -= 1.0f; hl_ = flr(L[i] * q_ + 0.5f) * iq_; hr_ = flr(R[i] * q_ + 0.5f) * iq_; }
            if (rng_.uni() < pc_) crack_ = rng_.bi() * 0.18f;
            crack_ *= 0.86f;
            ph_ += whInc_; ph_ -= flr(ph_);
            const float junk = rng_.bi() * nz_ + crack_ * (1.0f - s_) + sin01(ph_) * wh_ + buzz;
            const float mono = 0.5f * (hl_ + hr_) * (1.0f - s_);                        // weak signals collapse to mono
            L[i] = c_[0].run((hl_ * s_ + mono) * lerp(0.5f, 1.0f, s_) + junk, gn_, ign_);
            R[i] = c_[1].run((hr_ * s_ + mono) * lerp(0.5f, 1.0f, s_) + junk * 0.92f, gn_, ign_);
        }
    }
private:
    struct Ch { Svf hp, lp; float run(float x, float g, float ig) { return lp.lp(sat(hp.hp(x) * g) * ig); } };
    Delay d_[2]; Ch c_[2]; Wander sig_, hum_, fade_, call_; Rng rng_; int pk_ = 0, px_ = 0, pl_ = 1, pa_ = 0, wait_ = 9000, fr_ = 0; float loss_ = 0, bz_ = 0, bzi_ = 0, bg_ = 0, bgT_ = 0;
    float s_ = 1, sg_ = 1, step_ = 1, hold_ = 0, hl_ = 0, hr_ = 0, q_ = 32768, iq_ = 1, nz_ = 0, wh_ = 0, whInc_ = 0, ph_ = 0, gn_ = 1, ign_ = 1, crack_ = 0, pc_ = 0;
};

} // namespace pr2
#endif
