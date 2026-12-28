// effect.h - what every effect in a pedal implements.
// SPDX-License-Identifier: MIT
//
// An effect turns a stereo block into its WET sound, in place. The pedal around
// it adds Mix, Level, the foot switch, trails and latency alignment.
//   amount  how much, from barely there to extreme
//   main    the pedal's main control: Tilt, Rate, Time or Tone
//   drift   the pedal's behaviour control: Sens on CHARACTER, Drift elsewhere
#ifndef PR2_EFFECT_H
#define PR2_EFFECT_H
#include "core/dsp.h"

namespace pr2 {

struct FxEnv
{
    float sr = 44100.0f, bpm = 120.0f;
    bool sync = false;            // Rate and Time knobs step through note values
    bool locked = false;          // a clock is running: ppq is valid
    double ppq = 0.0;
    float glide = 0.15f;          // seconds for delay times to settle after a change
    bool on = true;               // false while only the tail is ringing: no new hiss, and runaway repeats wind down
};

struct Div { const char* name; float beats; };
static const Div kTimeDivs[] = {
    {"1/32", 0.125f}, {"1/16T", 1.0f / 6}, {"1/16", 0.25f}, {"1/8T", 1.0f / 3}, {"1/16D", 0.375f}, {"1/8", 0.5f}, {"1/4T", 2.0f / 3},
    {"1/8D", 0.75f}, {"1/4", 1.0f}, {"1/2T", 4.0f / 3}, {"1/4D", 1.5f}, {"1/2", 2.0f}, {"1/2D", 3.0f}, {"1 BAR", 4.0f}};
static const Div kRateDivs[] = {
    {"4 BAR", 16.0f}, {"2 BAR", 8.0f}, {"1 BAR", 4.0f}, {"1/2", 2.0f}, {"1/4D", 1.5f}, {"1/4", 1.0f}, {"1/4T", 2.0f / 3},
    {"1/8", 0.5f}, {"1/8T", 1.0f / 3}, {"1/16", 0.25f}, {"1/16T", 1.0f / 6}, {"1/32", 0.125f}};
constexpr int kNumTimeDivs = 14, kNumRateDivs = 12;
constexpr float kTimeLo = 0.02f, kTimeHi = 1.5f, kRateLo = 0.05f, kRateHi = 12.0f, kMaxTime = 2.9f;

inline int stepOf(float t, int n) { return clampv((int)(clampv(t, 0.0f, 1.0f) * (float)n), 0, n - 1); }
inline float timeOf(float t, const FxEnv& e)
{
    if (!e.sync) return expMap(t, kTimeLo, kTimeHi);
    float s = kTimeDivs[stepOf(t, kNumTimeDivs)].beats * 60.0f / e.bpm;
    while (s > kMaxTime) s *= 0.5f;                // stay on the grid when the tempo is very slow
    return s;
}
inline float rateOf(float t, const FxEnv& e)
{
    return e.sync ? e.bpm / 60.0f / kRateDivs[stepOf(t, kNumRateDivs)].beats : expMap(t, kRateLo, kRateHi);
}
inline bool lockPhase(float t, const FxEnv& e, float& ph)
{
    if (!e.sync || !e.locked) return false;
    const double c = e.ppq / (double)kRateDivs[stepOf(t, kNumRateDivs)].beats;
    ph = (float)(c - std::floor(c));
    return true;
}
inline void fmtTime(char* o, size_t n, float s) { if (s < 0.9995f) std::snprintf(o, n, "%d ms", (int)std::lround(s * 1000)); else std::snprintf(o, n, "%.2f s", (double)s); }
inline void fmtHz(char* o, size_t n, float f)
{
    if (f >= 1000) std::snprintf(o, n, "%.1f kHz", (double)f * 0.001); else std::snprintf(o, n, f < 10 ? "%.2f Hz" : "%.0f Hz", (double)f);
}

inline void rateText(float v, const FxEnv& e, char* o, size_t n) { if (e.sync) std::snprintf(o, n, "%s", kRateDivs[stepOf(v, kNumRateDivs)].name); else fmtHz(o, n, rateOf(v, e)); }
inline void timeText(float v, const FxEnv& e, char* o, size_t n) { if (e.sync) std::snprintf(o, n, "%s", kTimeDivs[stepOf(v, kNumTimeDivs)].name); else fmtTime(o, n, timeOf(v, e)); }

class Effect
{
public:
    virtual ~Effect() {}
    virtual float memory(float /*sr*/) const { return 0; }       // floats needed, already rounded up
    virtual void bind(Arena&) {}
    virtual void prepare(float sr) { sr_ = sr; }
    virtual void reset() = 0;
    virtual void control(float amount, float main, float drift, const FxEnv& e, int n) = 0;
    virtual void process(float* L, float* R, int n) = 0;
    virtual int latency() const { return 0; }
    virtual bool tails() const { return false; }                 // keeps sounding after the input stops
    virtual bool additive() const { return false; }              // Mix at noon = full dry + full wet
    // How much effect and how much of you is in the effect's own output (before Mix)
    virtual void blend(float /*amount*/, float& wet, float& dry) const { wet = 1.0f; dry = additive() ? 1.0f : 0.0f; }
    // The main knob's read-out, where it is not simply per cent
    virtual bool mainText(float /*v*/, const FxEnv&, char*, size_t) const { return false; }
    virtual void amountText(float v, char* o, size_t n) const { std::snprintf(o, n, "%d%%", (int)std::lround(v * 100)); }
protected:
    float sr_ = 44100.0f;
};

} // namespace pr2
#endif
