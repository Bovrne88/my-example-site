// capture.h - CAPTURE: hold, loop or freeze what was just played.
// SPDX-License-Identifier: MIT
//
// The last 8 seconds are always being kept. Pressing CAPTURE holds the part you
// just played: LOOP, FREEZE (a smooth drone), REVERSE or HALF speed. The buffer
// stops recording while something is held, so the loop can never be overwritten.
#ifndef PR2_CAPTURE_H
#define PR2_CAPTURE_H
#include "core/dsp.h"

namespace pr2 {

class Capture
{
public:
    static constexpr float kSeconds = 8.0f;
    struct Set { bool hold = false; int mode = 0; float len = 44100, level = 1, live = 0, fade = 2000, decay = 0; };
    void prepare(float sr)
    {
        sr_ = sr; size_ = (int)(kSeconds * sr);
        l_.assign((size_t)size_, 0.0f); r_.assign((size_t)size_, 0.0f);
        w_.resize(1025); for (int i = 0; i <= 1024; ++i) w_[(size_t)i] = sq(std::sin(kPi * (float)i / 1024.0f));
        ec_ = onePole(45.0f, sr);
        reset();
    }
    void reset() { wp_ = fill_ = len_ = join_ = 0; held_ = false; x_ = env_ = 0; g_ = 1; }
    void process(float* L, float* R, int n, const Set& s)
    {
        if (s.hold && !held_ && x_ <= 0.0f) grab(s);
        else if (s.hold && !held_) held_ = true;                       // pressed again while fading out: pick it back up
        if (!s.hold) held_ = false;
        if (held_) mode_ = s.mode;
        if (!held_ && x_ <= 0.0f && join_ == 0)                        // only listening
        {
            float e = 0;
            for (int i = 0; i < n; ++i) e += std::fabs(L[i]) + std::fabs(R[i]);
            env_ += std::min(1.0f, ec_ * (float)n) * (0.5f * e / (float)n - env_);
            for (int a = 0; a < n;)
            {
                const int m = std::min(n - a, size_ - wp_);
                std::memcpy(&l_[(size_t)wp_], L + a, sizeof(float) * (size_t)m); std::memcpy(&r_[(size_t)wp_], R + a, sizeof(float) * (size_t)m);
                a += m; wp_ += m; if (wp_ >= size_) wp_ = 0;
            }
            fill_ = std::min(size_, fill_ + n);
            return;
        }
        const float st = 1.0f / std::max(32.0f, s.fade);
        for (int i = 0; i < n; ++i)
        {
            if (!held_ && x_ <= 0.0f)
            {
                const float j = 1.0f - (float)join_ / (float)kJoin;    // see join()
                l_[(size_t)wp_] = L[i] * j; r_[(size_t)wp_] = R[i] * j;
                if (++wp_ >= size_) wp_ = 0;
                if (fill_ < size_) ++fill_;
            }
            const float was = x_;
            x_ = clampv(x_ + (held_ ? st : -st), 0.0f, 1.0f);
            if (was > 0.0f && x_ <= 0.0f) join();
            if (join_ > 0) --join_;
            if (x_ > 0.0f)
            {
                float a = 0, b = 0; play(a, b, s.decay);
                const float e = smooth01(x_), k = 1.0f - e * (1.0f - s.live), c = e * s.level * g_;
                L[i] = L[i] * k + a * c; R[i] = R[i] * k + b * c;
            }
            env_ += ec_ * (0.5f * (std::fabs(L[i]) + std::fabs(R[i])) - env_);
        }
    }
    bool held() const { return held_; }
    float position() const { return x_ > 0 && len_ ? clampv((float)(pos_ / (double)len_), 0.0f, 1.0f) : 0.0f; }
    float level() const { return env_; }
private:
    // Recording resumes after a hold: the old and new audio do not belong together, so
    // both ends are faded at the splice. A later loop may contain it, without a click.
    static constexpr int kJoin = 384;
    void join()
    {
        for (int i = 0; i < kJoin && i < fill_; ++i) { const int k = wrap(wp_ - 1 - i); const float g = (float)i / (float)kJoin; l_[(size_t)k] *= g; r_[(size_t)k] *= g; }
        join_ = kJoin;
    }
    int wrap(int i) const { i %= size_; return i < 0 ? i + size_ : i; }
    void grab(const Set& s)
    {
        held_ = true; mode_ = s.mode; g_ = 1;
        seam_ = clampv((int)std::min(s.fade, 0.25f * s.len), 48, (int)(0.4f * sr_));
        // reset() only forgets how much was recorded (wiping megabytes would stall the audio), so
        // when Capture is pressed right after it, silence the little that is about to be read
        for (int k = fill_; k < seam_ + 1200; ++k) { const int j = wrap(wp_ - 1 - k); l_[(size_t)j] = r_[(size_t)j] = 0.0f; }
        const int room = std::max(512, fill_ - seam_ - 64);
        len_ = clampv((int)s.len, 512, room);
        start_ = wrap(wp_ - len_);
        pos_ = mode_ == 2 ? len_ - 1 : 0;
        for (int i = 0; i < 4; ++i) gr_[i] = {-(float)i * grain() * 0.25f - 1.0f, 0.0f};
    }
    float grain() const { return std::min(0.17f * sr_, (float)len_ * 0.5f); }
    void at(double p, float& a, float& b) const
    {
        const double f = std::floor(p); const float t = (float)(p - f);
        const int i = wrap(start_ + (int)f), j = i + 1 >= size_ ? 0 : i + 1;
        a = lerp(l_[(size_t)i], l_[(size_t)j], t); b = lerp(r_[(size_t)i], r_[(size_t)j], t);
    }
    void play(float& a, float& b, float decay)
    {
        if (mode_ == 1)                                                // four overlapped grains from the end of the phrase
        {
            const float gl = grain(), reg = std::min((float)len_, 0.42f * sr_);
            for (auto& q : gr_)
            {
                const bool was = q.age >= 0.0f; q.age += 1.0f;
                if (q.age < 0.0f) continue;
                if (!was || q.age >= gl) { q.age = 0.0f; q.from = (float)len_ - reg + rng_.uni() * std::max(1.0f, reg - gl); }
                const float w = w_[(size_t)clampv((int)(q.age / gl * 1024.0f), 0, 1024)];
                float c, d; at((double)(q.from + q.age), c, d); a += c * w; b += d * w;
            }
            a *= 0.62f; b *= 0.62f;
            pos_ += 1.0; if (pos_ >= len_) pos_ -= len_;
            if (decay > 0) g_ *= 1.0f - decay * decay * 0.00008f;
            return;
        }
        const double rate = mode_ == 2 ? -1.0 : (mode_ == 3 ? 0.5 : 1.0), T = len_, S = seam_;
        at(pos_, a, b);
        if (pos_ > T - S)                                              // blend with the audio just before the phrase: no seam
        {
            const float w = smooth01((float)((pos_ - (T - S)) / S)); float c, d; at(pos_ - T, c, d);
            a = lerp(a, c, w); b = lerp(b, d, w);
        }
        pos_ += rate;
        if (pos_ >= T || pos_ < 0.0) { pos_ += rate > 0 ? -T : T; g_ *= 1.0f - decay; }
    }
    struct Gr { float age, from; };
    std::vector<float> l_, r_, w_; Rng rng_; Gr gr_[4] = {};
    float sr_ = 44100, x_ = 0, env_ = 0, ec_ = 0.001f, g_ = 1; double pos_ = 0;
    int size_ = 1, wp_ = 0, fill_ = 0, len_ = 0, start_ = 0, seam_ = 64, mode_ = 0, join_ = 0; bool held_ = false;
};

} // namespace pr2
#endif
