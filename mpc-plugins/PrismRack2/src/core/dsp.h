// dsp.h - building blocks shared by every Prism Rack 2 effect.
// SPDX-License-Identifier: MIT
//
// Nothing here allocates after prepare(). Delay memory comes from an Arena
// owned by each pedal, sized for its hungriest effect.
#ifndef PR2_DSP_H
#define PR2_DSP_H

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace pr2 {

constexpr int kBlock = 32;                 // control block: knobs are read every 32 frames
constexpr float kPi = 3.14159265358979f, kTwoPi = 6.28318530717959f;

template <typename T> inline T clampv(T v, T lo, T hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float flr(float x) { const int i = (int)x; return (float)(i - (x < (float)i)); }     // floor() is a library call on 32-bit MPCs
inline float lerp(float a, float b, float t) { return a + (b - a) * t; }
// 2^x to 7 digits without calling the maths library: the control code needs dozens per block,
// and on a 32-bit MPC each library call costs about as much as a hundred multiplies.
inline float exp2f_(float x)
{
    x = clampv(x, -40.0f, 40.0f);
    const float fi = flr(x), f = x - fi;
    union { float f; uint32_t i; } u; u.i = (uint32_t)((int)fi + 127) << 23;
    return u.f * (1.0f + f * (0.6931472f + f * (0.2402265f + f * (0.0555041f + f * (0.0096181f + f * (0.0013334f + f * 0.0001707f))))));
}
inline float db(float d) { return exp2f_(d * 0.16609640f); }
inline float expMap(float t, float lo, float hi) { return lo * exp2f_(std::log2(hi / lo) * clampv(t, 0.0f, 1.0f)); }
inline float rise(float y)                                                // 1 - e^-y, exact for tiny y too
{
    return y < 0.2f ? y * (1.0f - y * (0.5f - y * (0.1666667f - y * 0.0416667f))) : 1.0f - exp2f_(-1.4426950f * y);
}
inline float onePole(float ms, float sr) { return ms <= 0.0f ? 1.0f : rise(1000.0f / (ms * sr)); }

// Four floats at once. Written out by hand because compilers do not use the vector unit of a
// 32-bit MPC for float code on their own.
typedef float V4 __attribute__((vector_size(16)));
inline V4 load4(const float* p) { V4 v; std::memcpy(&v, p, 16); return v; }

// Works on a copy that lives in registers and puts it back at the end of the block.
template <typename T> struct Held { T v; T& home; explicit Held(T& t) : v(t), home(t) {} ~Held() { home = v; } Held(const Held&) = delete; };
inline float sq(float x) { return x * x; }
inline float smooth01(float t) { t = clampv(t, 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }

// sin(2 pi p), p in turns; 5th-order fit, error < 0.0002.
inline float sin01(float p)
{
    p -= flr(p + 0.5f);                       // -0.5 .. 0.5
    const float x = p < -0.25f ? -0.5f - p : (p > 0.25f ? 0.5f - p : p);
    const float y = x * kTwoPi, y2 = y * y;
    return y * (1.0f + y2 * (-0.16665835f + y2 * (0.00831450f + y2 * -0.000185587f)));
}

// Cheap log2 / 2^x for per-sample gain computers (errors well under 0.05 dB).
inline float fastLog2(float x)
{
    union { float f; uint32_t i; } u; u.f = x < 1e-20f ? 1e-20f : x;
    const float e = (float)((int)(u.i >> 23) - 127);
    u.i = (u.i & 0x7FFFFFu) | 0x3F800000u;
    const float t = u.f - 1.0f;                       // quintic, exact at every octave
    return e + t * (1.4417403f + t * (-0.7077702f + t * (0.4123442f + t * (-0.1903190f + t * 0.0440047f))));
}
inline float fastExp2(float x)
{
    x = clampv(x, -60.0f, 60.0f);
    const float fi = flr(x), f = x - fi;
    union { float f; uint32_t i; } u; u.i = (uint32_t)((int)fi + 127) << 23;
    return u.f * (1.0f + f * (0.69315f + f * (0.24015f + f * (0.05580f + f * 0.01090f))));
}

// The house saturator: s(x) = x / sqrt(1 + x^2). Its first-order antiderivative
// anti-aliased form needs no special case: (x + x1) / (S(x) + S(x1)), S = sqrt(1 + x^2).
inline float sat(float x) { return x / std::sqrt(1.0f + x * x); }
struct SatAA
{
    float x1 = 0.0f, s1 = 1.0f;
    float process(float x) { const float s = std::sqrt(1.0f + x * x), y = (x + x1) / (s + s1); x1 = x; s1 = s; return y; }
    void reset() { x1 = 0.0f; s1 = 1.0f; }
};

struct Rng
{
    uint32_t s = 0x9E3779B9u;
    void seed(uint32_t v) { s = v ? v : 1u; }
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float uni() { return (float)(next() >> 8) * (1.0f / 16777216.0f); }
    float bi() { return uni() * 2.0f - 1.0f; }
};

// ---- memory ----------------------------------------------------------------
class Arena
{
public:
    void allocate(size_t n) { mem_.assign(n, 0.0f); used_ = 0; }
    void rewind() { used_ = 0; }
    float* take(size_t n) { if (used_ + n > mem_.size()) return nullptr; float* p = mem_.data() + used_; used_ += n; return p; }
private:
    std::vector<float> mem_;
    size_t used_ = 0;
};

class Delay
{
public:
    static size_t need(float samples) { size_t n = 16; while (n < (size_t)samples + 8) n <<= 1; return n; }
    void bind(Arena& a, float samples) { size_ = (int)need(samples); float* p = a.take((size_t)size_); if (!p) { p = none_; size_ = 16; } buf_ = p; mask_ = size_ - 1; clear(); }
    void clear() { std::memset(buf_, 0, sizeof(float) * (size_t)size_); pos_ = 0; }
    float maxDelay() const { return (float)(size_ - 6); }
    void write(float x) { buf_[pos_] = x; pos_ = (pos_ + 1) & mask_; }
    void write(const float* x, int n)
    {
        const int a = std::min(n, size_ - pos_);
        std::memcpy(buf_ + pos_, x, sizeof(float) * (size_t)a); std::memcpy(buf_, x + a, sizeof(float) * (size_t)(n - a));
        pos_ = (pos_ + n) & mask_;
    }
    // n samples in one go, before they are written: only for delays longer than n
    void read(float d, float step, float* o, int n, bool cubic) const
    {
        const float* const b = buf_; const int M = mask_, P = pos_;
        d = clampv(d, (float)n + 3.0f, maxDelay() - (float)n);
        for (int s = 0; s < n; ++s)
        {
            d += step;
            const int i = (int)d, k = P + s - i; const float f = d - (float)i, y1 = b[k & M], y2 = b[(k - 1) & M];
            if (!cubic) { o[s] = y1 + f * (y2 - y1); continue; }
            const float y0 = b[(k + 1) & M], y3 = b[(k - 2) & M];
            const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
            o[s] = ((c3 * f + c2) * f + c1) * f + y1;
        }
    }
    float tap(int d) const { return buf_[(pos_ - d) & mask_]; }      // d >= 1
    float lin(float d) const
    {
        d = clampv(d, 1.0f, maxDelay());
        const int i = (int)d; const float f = d - (float)i;
        const float a = buf_[(pos_ - i) & mask_], b = buf_[(pos_ - i - 1) & mask_];
        return a + f * (b - a);
    }
    float cub(float d) const                                                        // 4-point Hermite
    {
        d = clampv(d, 2.0f, maxDelay());
        const int i = (int)d; const float f = d - (float)i;
        const float a = buf_[(pos_ - i + 1) & mask_], b = buf_[(pos_ - i) & mask_];
        const float c = buf_[(pos_ - i - 1) & mask_], e = buf_[(pos_ - i - 2) & mask_];
        const float c1 = 0.5f * (c - a), c2 = a - 2.5f * b + 2.0f * c - 0.5f * e, c3 = 0.5f * (e - a) + 1.5f * (b - c);
        return ((c3 * f + c2) * f + c1) * f + b;
    }
private:
    float none_[16] = {}; float* buf_ = none_;         // never null, so reading needs no check
    int size_ = 16, mask_ = 15, pos_ = 0;
public:
    Delay() {}
    Delay(const Delay&) = delete; Delay& operator=(const Delay&) = delete;
};

// ---- filters ---------------------------------------------------------------
struct LP1
{
    float z = 0.0f, a = 1.0f;
    void hz(float f, float sr) { a = rise(kTwoPi * clampv(f, 1.0f, 0.45f * sr) / sr); }
    float process(float x) { z += a * (x - z); return z; }
    void reset() { z = 0.0f; }
};
struct HP1
{
    LP1 l;
    void hz(float f, float sr) { l.hz(f, sr); }
    float process(float x) { return x - l.process(x); }
    void reset() { l.reset(); }
};
struct Svf                                        // trapezoidal state-variable filter
{
    float a1 = 1, a2 = 0, a3 = 0, k = 1.4f, ic1 = 0, ic2 = 0;
    void set(float hz, float q, float sr)
    {
        const float w = kPi * clampv(hz, 12.0f, 0.46f * sr) / sr, w2 = w * w;
        const float g = w * (10395.0f + w2 * (-1260.0f + w2 * 21.0f)) / (10395.0f + w2 * (-4725.0f + w2 * (210.0f - w2)));   // tan(w)
        k = 1.0f / clampv(q, 0.3f, 60.0f);
        a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2;
    }
    void run(float x, float& lp, float& bp, float& hp)
    {
        const float v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1; ic2 = 2.0f * v2 - ic2;
        lp = v2; bp = v1; hp = x - k * v1 - v2;
    }
    float lp(float x) { float l, b, h; run(x, l, b, h); return l; }
    float bp(float x) { float l, b, h; run(x, l, b, h); return b; }
    float hp(float x) { float l, b, h; run(x, l, b, h); return h; }
    void reset() { ic1 = ic2 = 0.0f; }
    void like(const Svf& o) { a1 = o.a1; a2 = o.a2; a3 = o.a3; k = o.k; }     // the other channel: same settings, own memory
};
struct Tilt                                       // one-knob tone: dark <- flat -> bright
{
    LP1 l; float lo = 1.0f, hi = 1.0f;
    void set(float t, float sr, float range = 10.0f, float pivot = 750.0f)
    { l.hz(pivot, sr); t = clampv(t, -1.0f, 1.0f); hi = db(range * t); lo = db(-range * 0.7f * t); }
    float process(float x) { const float b = l.process(x); return lo * b + hi * (x - b); }
    void reset() { l.reset(); }
};
struct DcBlock
{
    float x1 = 0, y1 = 0;
    float process(float x) { const float y = x - x1 + 0.9985f * y1; x1 = x; y1 = y; return y; }
    void reset() { x1 = y1 = 0; }
};
struct Env                                        // peak follower
{
    float e = 0, a = 0.1f, r = 0.001f;
    void set(float am, float rm, float sr) { a = onePole(am, sr); r = onePole(rm, sr); }
    float process(float x) { x = std::fabs(x); e += (x > e ? a : r) * (x - e); return e; }
    void reset() { e = 0; }
};

// ---- slow modulation -------------------------------------------------------
// Smooth random walk: cosine-eased between random points, advanced per control block.
struct Wander
{
    Rng rng; float a = 0, b = 0, p = 0;
    void seed(uint32_t s) { rng.seed(s); a = 0; b = rng.bi(); p = 0; }
    float step(float hz, float sr, int n)
    {
        p += hz * (float)n / sr;
        while (p >= 1.0f) { p -= 1.0f; a = b; b = rng.bi(); }
        return a + (b - a) * smooth01(p);
    }
};
// LFO whose speed and depth can wander like an ageing analogue circuit.
struct DriftLfo
{
    float phase = 0, inc = 0, depth = 1.0f;       // depth: 1 +- drift
    Wander w1, w2;
    void seed(uint32_t s) { w1.seed(s); w2.seed(s * 7919u + 13u); phase = 0; }
    void control(float hz, float drift, float sr, int n, bool lock, float lockPhase)
    {
        const float n1 = w1.step(0.35f + hz * 0.35f, sr, n), n2 = w2.step(0.25f + hz * 0.25f, sr, n);
        inc = hz * exp2f_(1.1f * drift * n1) / sr;
        depth = clampv(1.0f - drift * (0.35f + 0.65f * n2) * 0.75f, 0.0f, 1.3f);
        if (lock)                                  // follow the beat, pulled gently so nothing jumps
        {
            float d = lockPhase + 0.12f * drift * n1 - phase;
            d -= flr(d + 0.5f);
            inc += d * 0.12f / (float)n;
        }
    }
    float tick() { phase += inc; phase -= flr(phase); return phase; }
};

// ---- 2x oversampler: 31-tap half-band, only 8 multiplies each way ----------
class Over2
{
public:
    static constexpr int kLatency = 15;           // base-rate samples, up + down
    Over2()
    {
        float s = 0;
        for (int j = 0; j < 8; ++j)               // taps at odd distances 15, 13, ... 1 from the centre
        {
            const int n = 15 - 2 * j;
            const float w = 0.42f + 0.5f * std::cos(kPi * (float)n / 16.0f) + 0.08f * std::cos(kTwoPi * (float)n / 16.0f);
            h_[j] = std::sin(kPi * 0.5f * (float)n) / (kPi * (float)n) * w;
            s += 2.0f * h_[j];
        }
        for (float& v : h_) v *= 0.5f / s;        // odd taps sum to exactly 0.5
        for (int j = 0; j < 8; ++j) t_[j] = t_[15 - j] = h_[j];
        reset();
    }
    void reset() { std::memset(u_, 0, sizeof u_); std::memset(e_, 0, sizeof e_); std::memset(o_, 0, sizeof o_); p_ = q_ = 0; }
    void up(float x, float& a, float& b)
    {
        p_ = (p_ + 15) & 15; u_[p_] = u_[p_ + 16] = x;
        const float* z = u_ + p_;                 // z[0] newest
        a = 2.0f * fir(z); b = z[7];
    }
    float down(float a, float b)
    {
        q_ = (q_ + 15) & 15;
        e_[q_] = e_[q_ + 16] = a;
        const float y = fir(e_ + q_) + 0.5f * o_[(q_ + 8) & 15];   // odd-phase sample 8 frames ago
        o_[q_] = b;
        return y;
    }
private:
    float fir(const float* z) const
    {
        const V4 s = load4(t_) * load4(z) + load4(t_ + 4) * load4(z + 4) + load4(t_ + 8) * load4(z + 8) + load4(t_ + 12) * load4(z + 12);
        return (s[0] + s[1]) + (s[2] + s[3]);
    }
    float t_[16], h_[8], u_[32], e_[32], o_[16];
    int p_ = 0, q_ = 0;
};

} // namespace pr2
#endif
