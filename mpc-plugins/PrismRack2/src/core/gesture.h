// gesture.h - GESTURE: record knob moves and loop them. The plugin writes the
// loop back to the real parameters, so the knobs on screen turn by themselves.
// SPDX-License-Identifier: MIT
#ifndef PR2_GESTURE_H
#define PR2_GESTURE_H
#include "core/dsp.h"
#include <atomic>
#include <memory>

namespace pr2 {

class Gesture
{
public:
    static constexpr int kLanes = 19, kSlots = 4, kTick = 256, kMax = 6000;      // 32 s at 48 kHz
    struct In
    {
        bool rec = false, play = false, clear = false; int slot = 0;
        float speed = 1, bars = 0, beatsPerBar = 4, bpm = 120, sr = 44100; bool clock = false; double ppq = 0;
        const float* v = nullptr;
    };
    Gesture() : live_(new Bank), load_(new Bank) {}
    void reset() { if (ready_.exchange(false)) std::swap(live_, load_); rec_ = false; tick_ = 0; pos_ = 0; playing_ = false; }

    void process(const In& in, int n)
    {
        if (in.slot != slot_) { if (rec_) finish(); slot_ = clampv(in.slot, 0, kSlots - 1); pos_ = 0; }
        Slot& s = live_->s[slot_];
        if (in.clear) { s.len = 0; s.mask = 0; rec_ = false; }
        if (in.rec && !last_)
        {
            rec_ = true; s.len = 0; s.mask = 0; tick_ = kTick;
            for (int l = 0; l < kLanes; ++l) { lo_[l] = 2; hi_[l] = -1; }
            s.beats = in.bars * in.beatsPerBar; s.at = in.bpm; max_ = kMax;      // no bars: remember the tempo it was played at
            if (s.beats > 0) { const double b = in.ppq / s.beats; s.at = (float)((b - std::floor(b)) * s.beats); max_ = clampv((int)(s.beats * 60.0f / in.bpm * in.sr / (float)kTick + 0.5f), 4, kMax); }
        }
        if (!in.rec && last_ && rec_) finish();
        last_ = in.rec;
        if (rec_)
        {
            playing_ = false;
            for (tick_ += n; tick_ >= kTick && rec_; tick_ -= kTick)
            {
                float* p = &s.d[(size_t)s.len * kLanes];
                float mv = -1; int m = 0;
                for (int l = 0; l < kLanes; ++l) { p[l] = in.v[l]; lo_[l] = std::min(lo_[l], p[l]); hi_[l] = std::max(hi_[l], p[l]); if (hi_[l] - lo_[l] > mv) { mv = hi_[l] - lo_[l]; m = l; } }
                show_ = p[m];
                if (++s.len >= max_) finish();
            }
            return;
        }
        playing_ = in.play && s.len >= 4 && s.mask;
        if (!playing_) return;
        if (s.beats > 0 && in.clock) { double p = (in.ppq - s.at) * in.speed / s.beats; p -= std::floor(p); pos_ = p * s.len; }
        else { pos_ += (double)in.speed * n / kTick * (s.beats <= 0 && s.at > 0 ? in.bpm / s.at : 1.0f); /* a faster song turns the knobs faster */ while (pos_ >= s.len) pos_ -= s.len; }
        const int i = std::min((int)pos_, s.len - 1), j = (i + 1) % s.len; const float f = (float)(pos_ - i);
        bool first = true;
        for (int l = 0; l < kLanes; ++l)
        {
            out_[l] = lerp(s.d[(size_t)(i * kLanes + l)], s.d[(size_t)(j * kLanes + l)], f);
            if (first && (s.mask >> l & 1u)) { show_ = out_[l]; first = false; }
        }
    }
    bool drives(int l) const { return playing_ && (live_->s[slot_].mask >> l & 1u); }
    float value(int l) const { return out_[l]; }
    bool recording() const { return rec_; }
    bool playing() const { return playing_; }
    bool hasData() const { return live_->s[slot_].len >= 4 && live_->s[slot_].mask; }
    float show() const { return show_; }
    float position() const { const Slot& s = live_->s[slot_]; return rec_ ? (float)s.len / (float)max_ : (playing_ ? (float)(pos_ / s.len) : 0.0f); }

    void save(std::vector<uint8_t>& o) const
    {
        put(o, 0x33475250u); put(o, (uint32_t)kLanes);
        for (const Slot& s : live_->s) { put(o, (uint32_t)s.len); put(o, s.mask); putf(o, s.beats); putf(o, s.at); for (int i = 0; i < s.len * kLanes; ++i) { const uint32_t v = (uint32_t)(s.d[(size_t)i] * 65535.0f + 0.5f); o.push_back((uint8_t)v); o.push_back((uint8_t)(v >> 8)); } }
    }
    size_t load(const uint8_t* p, size_t n)                       // UI thread: fills the spare bank, swapped in by reset()
    {
        size_t a = 0; uint32_t m, lanes;
        if (!get(p, n, a, m) || m != 0x33475250u || !get(p, n, a, lanes) || lanes != (uint32_t)kLanes) return 0;
        for (Slot& s : load_->s)
        {
            uint32_t len; if (!get(p, n, a, len) || len > (uint32_t)kMax || !get(p, n, a, s.mask) || !getf(p, n, a, s.beats) || !getf(p, n, a, s.at) || a + len * kLanes * 2 > n) return 0;
            s.len = (int)len;
            for (int i = 0; i < s.len * kLanes; ++i, a += 2) s.d[(size_t)i] = (float)(p[a] | p[a + 1] << 8) / 65535.0f;
        }
        ready_ = true; return a;
    }
private:
    struct Slot { int len = 0; uint32_t mask = 0; float beats = 0, at = 0; std::vector<float> d = std::vector<float>((size_t)kMax * kLanes, 0.0f); };
    struct Bank { Slot s[kSlots]; };
    void finish() { rec_ = false; Slot& s = live_->s[slot_]; s.mask = 0; for (int l = 0; l < kLanes; ++l) if (hi_[l] - lo_[l] > 0.01f) s.mask |= 1u << l; if (s.len < 4 || !s.mask) { s.len = 0; s.mask = 0; } pos_ = 0; }
    static void put(std::vector<uint8_t>& o, uint32_t v) { for (int i = 0; i < 4; ++i) o.push_back((uint8_t)(v >> (8 * i))); }
    static void putf(std::vector<uint8_t>& o, float f) { uint32_t v; std::memcpy(&v, &f, 4); put(o, v); }
    static bool get(const uint8_t* p, size_t n, size_t& a, uint32_t& v) { if (a + 4 > n) return false; v = (uint32_t)p[a] | (uint32_t)p[a + 1] << 8 | (uint32_t)p[a + 2] << 16 | (uint32_t)p[a + 3] << 24; a += 4; return true; }
    static bool getf(const uint8_t* p, size_t n, size_t& a, float& f) { uint32_t v; if (!get(p, n, a, v)) return false; std::memcpy(&f, &v, 4); return std::isfinite(f); }
    std::unique_ptr<Bank> live_, load_; std::atomic<bool> ready_{false};
    float lo_[kLanes] = {}, hi_[kLanes] = {}, out_[kLanes] = {}, show_ = 0; double pos_ = 0;
    int slot_ = 0, tick_ = 0, max_ = kMax; bool rec_ = false, last_ = false, playing_ = false;
};

} // namespace pr2
#endif
