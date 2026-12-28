// Prism Rack 2 - four pedals in a rack, for Akai MPC standalone hardware.
// by Brito Worx
//
// SPDX-License-Identifier: MIT
//
// An independent design. Every algorithm here was written for this plugin; it
// contains no code or measurements from any commercial pedal.
//
//  in -> Input Type x Input -> Low Cut -> [Capture, if "Before"] ->
//        EMBER / SWAY / HALO / GRAIN in any of 24 orders -> Filter ->
//        [Capture, if "After"] -> Mix -> Width -> Output -> soft limiter -> Bypass -> out
//
// The parameter list has four parts:
//   1. controls        (saved, automatable, in presets); units are part of the value text
//   2. displays        written by the audio engine for meters, lamps and read-outs
//   3. screen buttons  a tap sets one to On; the engine acts on it and turns it off
//   4. Finish          the colour of the rack; last, so factory presets never touch it
//
// Effects on the MPC get no MIDI: tempo comes from the MPC's transport, Tap or Manual.

#include "mpc_plugin.h"

#include "core/capture.h"
#include "core/gesture.h"
#include "core/pedal.h"
#include "fx/character.h"
#include "fx/movement.h"
#include "fx/space.h"
#include "fx/texture.h"

#include <atomic>
#include <initializer_list>

using namespace pr2;

namespace {

enum PIdx
{
    kOutput = 0, kInput, kInputCal, kMix, kBypass, kBypMode, kOrder,
    kPed,                                             // 4 pedals x 7
    kFMode = kPed + 28, kFFreq, kFReso, kFEnv,
    kCap, kCapMode, kCapLen, kCapTime, kCapLevel, kCapLive, kCapFade, kCapDecay, kCapPoint,
    kGRec, kGPlay, kGSlot, kGSpeed, kGSync, kGClear,
    kTSrc, kBpm, kTap, kSync, kGlide, kWidth, kLowCut,
    // displays
    kInL, kInR, kOutL, kOutR, kClip, kCapWave, kCapPos, kGWave, kGPos, kTempo, kBeat, kCapState, kGState,
    kAct, kSlot = kAct + 4, kDispEnd = kSlot + 4,
    // screen buttons
    kMenu = kDispEnd,                                 // order list, then one effect list per pedal
    kOrderPick = kMenu + 5,
    kFxPick = kOrderPick + 24,
    kStep = kFxPick + 20,                             // - and + for each stepper
    kFinish = kStep + 24,
    kNum
};
enum { kFx = 0, kAmt, kMain, kDrift, kPMix, kLevel, kOn };
inline int pp(int m, int k) { return kPed + 7 * m + k; }

constexpr int kSteppers[12] = {kCapMode, kCapLen, kGSlot, kGSpeed, kGSync, kFMode, kBypMode, kCapPoint, kTSrc, kSync, kInputCal, kFinish};
constexpr float kCapBeats[5] = {0.5f, 1, 2, 4, 8}, kSpeeds[5] = {0.25f, 0.5f, 1, 2, 4}, kBars[4] = {0, 1, 2, 4}, kCalDb[4] = {12, 0, -6, -10};

int laneParam(int l) { return l < 16 ? pp(l / 4, kAmt + l % 4) : (l == 16 ? (int)kFFreq : (l == 17 ? (int)kFReso : (int)kMix)); }
float meter(float p) { return p < 1e-5f ? 0.0f : clampv((20.0f * std::log10(p) + 54.0f) / 60.0f, 0.0f, 1.0f); }      // -54 .. +6 dBFS
float limit(float x) { const float a = std::fabs(x), k = 0.85f; if (a <= k) return x; const float y = k + (1 - k) * std::tanh((a - k) / (1 - k)); return x < 0 ? -y : y; }

// One count per physical press, whether the MPC treats the button as momentary or latching.
struct Press
{
    bool last = false; int64_t up = -(int64_t(1) << 40);
    bool operator()(bool now, int64_t t, float sr)
    {
        bool f = false;
        if (now && !last) { f = true; up = t; }
        else if (!now && last && (double)(t - up) > 0.2 * sr) f = true;
        last = now; return f;
    }
};

} // namespace

class PrismRack2 : public mpc::Plugin
{
public:
    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo i;
        i.name = "Prism Rack 2"; i.vendor = "Brito Worx";
        i.uniqueId = MPC_FOURCC('B', 'f', 'y', 'S');              // == "uid" in plugin.json
        i.version = 2000; i.isInstrument = false; i.numInputs = 2; i.numOutputs = 2; i.tailSamples = 0;
        return i;
    }

    PrismRack2() : mpc::Plugin(makeInfo())
    {
        using namespace mpc;
        std::vector<std::string> orders;
        int q[4] = {0, 1, 2, 3}, k = 0;
        static const char kI[5] = "ESHG";                          // Ember, Sway, Halo, Grain
        do { char b[24]; std::snprintf(b, sizeof b, "%c > %c > %c > %c", kI[q[0]], kI[q[1]], kI[q[2]], kI[q[3]]); orders.push_back(b); for (int i = 0; i < 4; ++i) ord_[k][i] = q[i]; ++k; }
        while (std::next_permutation(q, q + 4));

        addParam(floatParam("out", "Output", -24, 12, 0, "", 1));
        addParam(floatParam("in", "Input", -24, 24, 0, "", 1));
        addParam(choiceParam("incal", "Input Cal", {"GUITAR", "LINE", "HOT", "FULL MIX"}, 1));
        addParam(floatParam("mix", "Mix", 0, 100, 100, "", 0));
        addParam(boolParam("bypass", "Bypass", false));
        addParam(choiceParam("bypmode", "Bypass Mode", {"TRAILS", "BUFFERED", "TRUE"}, 0));
        addParam(choiceParam("order", "Order", orders, 0));
        const std::vector<std::string> fx[4] = {{"DRIVE", "SILK", "FUZZ", "WAIL", "SWELL"}, {"DOUBLE", "VIBRATO", "PHASER", "TREMOLO", "PITCH"},
                                                {"BUCKET", "TAPE", "HALL", "LAYERS", "REVERSE"}, {"FILTER", "SQUASH", "CASSETTE", "BROKEN", "STATIC"}};
        const char* ped[4] = {"Ember", "Sway", "Halo", "Grain"};
        const char* names[4][2] = {{"Tilt", "Sens"}, {"Rate", "Drift"}, {"Time", "Drift"}, {"Tone", "Drift"}};
        const float defs[4][4] = {{30, 50, 50, 100}, {40, 45, 20, 100}, {40, 62, 20, 30}, {30, 60, 25, 100}};
        for (int m = 0; m < 4; ++m)
        {
            char id[24], nm[24];
            auto N = [&](const char* s, const char* n) { std::snprintf(id, sizeof id, "%c_%s", 'a' + m, s); std::snprintf(nm, sizeof nm, "%s %s", ped[m], n); };
            N("fx", "Effect");      addParam(choiceParam(id, nm, fx[m], 0));
            N("amt", "Amount");     addParam(floatParam(id, nm, 0, 100, defs[m][0], "", 0));
            N("main", names[m][0]); addParam(floatParam(id, nm, 0, 100, defs[m][1], "", 0));
            N("drift", names[m][1]); addParam(floatParam(id, nm, 0, 100, defs[m][2], "", 0));
            N("mix", "Mix");        addParam(floatParam(id, nm, 0, 100, defs[m][3], "", 0));
            N("lvl", "Level");      addParam(floatParam(id, nm, -24, 12, 0, "", 1));
            N("on", "On");          addParam(boolParam(id, nm, m == 0 || m == 2));
        }
        addParam(choiceParam("fmode", "Filter", {"OFF", "TILT", "LOW PASS", "HIGH PASS"}, 0));
        addParam(logParam("ffreq", "Filter Freq", 20, 20000, 1000, "", 0));
        addParam(floatParam("freso", "Filter Reso", 0, 100, 20, "", 0));
        addParam(floatParam("fenv", "Filter Env", -100, 100, 0, "", 0));
        addParam(boolParam("cap", "Capture", false));
        addParam(choiceParam("capmode", "Cap Mode", {"LOOP", "FREEZE", "REVERSE", "HALF"}, 0));
        addParam(choiceParam("caplen", "Cap Length", {"1/8", "1/4", "1/2", "1 BAR", "2 BARS", "FREE"}, 3));
        addParam(logParam("captime", "Cap Time", 50, 7000, 1000, "", 0));
        addParam(floatParam("caplvl", "Cap Level", 0, 100, 100, "", 0));
        addParam(floatParam("caplive", "Cap Live", 0, 100, 0, "", 0));
        addParam(logParam("capfade", "Cap Fade", 5, 1000, 30, "", 0));
        addParam(floatParam("capdec", "Cap Decay", 0, 100, 0, "", 0));
        addParam(choiceParam("cappt", "Cap Point", {"AFTER", "BEFORE"}, 0));
        addParam(boolParam("grec", "Gest Rec", false));
        addParam(boolParam("gplay", "Gest Play", false));
        addParam(choiceParam("gslot", "Gest Slot", {"1", "2", "3", "4"}, 0));
        addParam(choiceParam("gspeed", "Gest Speed", {"1/4 x", "1/2 x", "1 x", "2 x", "4 x"}, 2));
        addParam(choiceParam("gsync", "Gest Sync", {"FREE", "1 BAR", "2 BARS", "4 BARS"}, 0));
        addParam(boolParam("gclear", "Gest Clear", false));
        addParam(choiceParam("tsrc", "Tempo Src", {"HOST", "TAP", "MANUAL"}, 0));
        addParam(floatParam("bpm", "Manual BPM", 40, 240, 120, "", 1));
        addParam(boolParam("tap", "Tap", false));
        addParam(choiceParam("sync", "Sync", {"FREE", "TEMPO"}, 0));
        addParam(floatParam("glide", "Glide", 0, 100, 25, "", 0));
        addParam(floatParam("width", "Width", 0, 200, 100, "", 0));
        addParam(logParam("lowcut", "Low Cut", 20, 500, 20, "", 0));

        auto hid = [this](Param p) { p.automatable = false; addParam(p); };
        for (const char* n : {"In L", "In R", "Out L", "Out R"}) hid(floatParam(tag(n).c_str(), n, 0, 1, 0));
        hid(boolParam("d_clip", "Clip", false));
        for (const char* n : {"Cap Wave", "Cap Pos", "Gest Wave", "Gest Pos"}) hid(floatParam(tag(n).c_str(), n, 0, 1, 0));
        hid(floatParam("d_tempo", "Tempo", 20, 300, 120, "", 1));
        hid(boolParam("d_beat", "Beat", false));
        hid(choiceParam("d_capst", "Cap State", {"LIVE", "HELD"}, 0));
        hid(choiceParam("d_gst", "Gest State", {"EMPTY", "READY", "REC", "PLAY"}, 0));
        for (const char* n : {"A Act", "B Act", "C Act", "D Act"}) hid(floatParam(tag(n).c_str(), n, 0, 1, 0));
        for (int m = 0; m < 4; ++m) { char n[8] = {(char)('A' + m), ' ', 'S', 'l', 'o', 't', 0}; hid(choiceParam(tag(n).c_str(), n, {"1", "2", "3", "4"}, m)); }
        for (const char* n : {"Order Menu", "A Menu", "B Menu", "C Menu", "D Menu"}) hid(boolParam(tag(n).c_str(), n, false));
        for (int i = 0; i < 24; ++i) btn("Order Pick %d", i + 1);
        for (int i = 0; i < 20; ++i) { char n[16]; std::snprintf(n, sizeof n, "%c Pick %d", 'A' + i / 5, i % 5 + 1); hid(boolParam(tag(n).c_str(), n, false)); }
        for (int i = 0; i < 24; ++i) btn(i & 1 ? "Step %d +" : "Step %d -", i / 2 + 1);
        addParam(choiceParam("finish", "Finish", {"BOUTIQUE", "BLACKOUT", "BARE METAL", "VINTAGE", "CANDY", "COPPER", "MIDNIGHT"}, 0));
        if (numParams() != kNum) mpc::log("PrismRack2: parameter count mismatch (%d != %d)", numParams(), (int)kNum);

        Effect* e[4][5] = {{new Drive, new Silk, new Fuzz, new Wail, new Swell}, {new Double, new Vibrato, new Phaser, new Tremolo, new Pitch},
                           {new Bucket, new TapeEcho, new Hall, new Layers, new Reverse}, {new Filter, new Squash, new Cassette, new Broken, new Static}};
        for (int m = 0; m < 4; ++m) for (int i = 0; i < 5; ++i) ped_[m].add(i, e[m][i]);
        presets();
    }

    void prepare(double sampleRate, int) override
    {
        sr_ = (float)sampleRate;
        for (auto& p : ped_) p.prepare(sr_);
        cap_.prepare(sr_);
        fade_ = 1.0f / (0.006f * sr_);
        fenv_.set(3.0f, 160.0f, sr_);
    }
    void reset() override
    {
        for (auto& p : ped_) p.reset();
        cap_.reset(); gest_.reset(); fenv_.reset(); fenv_.set(3.0f, 160.0f, sr_);
        for (auto& f : flt_) f.reset();
        for (auto& f : flt2_) f.reset();
        for (auto& f : lc_) f.reset();
        for (auto& t : tilt_) t.reset();
        byp_ = getBool(kBypass) ? 1.0f : 0.0f; order_ = getInt(kOrder); ofade_ = 1; fmode_ = getInt(kFMode); ffade_ = 1;
        ig_ = inGain(); og_ = db(get(kOutput)); mx_ = get(kMix) * 0.01f; wd_ = get(kWidth) * 0.01f;
        ffreq_ = std::log2(get(kFFreq)); lcOn_ = lcNow_ = get(kLowCut) > 20.5f ? 1.0f : 0.0f; lcHz_ = std::log2(get(kLowCut)); idle_ = false;
        for (int i = 0; i < 5; ++i) { set(kMenu + i, 0); menu_[i] = false; }
        hold_ = (int)(0.1f * sr_); refresh_ = true;               // displays rest briefly so the host reads back what it loaded
    }

    void process(mpc::ProcessContext& c) override
    {
        float* oL = c.outputs[0]; float* oR = c.numOutputs > 1 ? c.outputs[1] : oL;
        const float* iL = c.inputs ? c.inputs[0] : nullptr; const float* iR = c.inputs && c.numInputs > 1 ? c.inputs[1] : iL;
        tempo(c.transport);
        float pk[4] = {}; bool clip = false;
        for (int at = 0; at < c.numFrames; at += kBlock)
        {
            const int n = std::min(kBlock, c.numFrames - at);
            tick(n);
            float rl[kBlock], rr[kBlock], xl[kBlock], xr[kBlock], dl[kBlock], dr[kBlock], y0[kBlock], y1[kBlock];
            for (int i = 0; i < n; ++i) { rl[i] = iL ? iL[at + i] : 0; rr[i] = iR ? iR[at + i] : 0; }
            const int mode = getInt(kBypMode); const float bt = getBool(kBypass) ? 1.0f : 0.0f, bs = 1.0f / ((mode == 2 ? 0.004f : 0.010f) * sr_);
            const float g1 = ig_ + 0.12f * (inGain() - ig_), dg = (g1 - ig_) / (float)n;
            for (int i = 0; i < n; ++i)
            {
                ig_ += dg; xl[i] = rl[i] * ig_; xr[i] = rr[i] * ig_;
                pk[0] = std::max(pk[0], std::fabs(xl[i])); pk[1] = std::max(pk[1], std::fabs(xr[i]));
            }
            ig_ = g1;
            const float o1 = og_ + 0.12f * (db(get(kOutput)) - og_);
            if (mode != 0 && byp_ >= 1.0f && bt == 1.0f)           // off, no trails: pass through, use no CPU
            {
                if (!idle_) { for (auto& p : ped_) p.reset(); cap_.reset(); idle_ = true; }
                for (int i = 0; i < n; ++i)
                {
                    const float l = mode == 1 ? limit(rl[i] * o1) : rl[i], r = mode == 1 ? limit(rr[i] * o1) : rr[i];
                    oL[at + i] = l; oR[at + i] = r; pk[2] = std::max(pk[2], std::fabs(l)); pk[3] = std::max(pk[3], std::fabs(r));
                }
                og_ = o1; continue;
            }
            idle_ = false;
            float b = byp_;
            const bool moving = b != 0.0f || bt != 0.0f;            // bypass is on or crossfading
            if (mode == 0 && moving) for (int i = 0; i < n; ++i) { b += clampv(bt - b, -bs, bs); xl[i] *= 1 - b; xr[i] *= 1 - b; }
            if (lcOn_ != 0.0f || lcNow_ > 1e-5f) for (int i = 0; i < n; ++i)
            {
                const float hl = lc_[0].hp(xl[i]), hr = lc_[1].hp(xr[i]);
                lcNow_ += 0.004f * (lcOn_ - lcNow_);
                xl[i] += lcNow_ * (hl - xl[i]); xr[i] += lcNow_ * (hr - xr[i]);
            }
            else { lcNow_ = 0; lc_[0].reset(); lc_[1].reset(); }
            std::memcpy(dl, xl, sizeof(float) * (size_t)n); std::memcpy(dr, xr, sizeof(float) * (size_t)n);
            if (fmode_ | fmodeT_) for (int i = 0; i < n; ++i) envNow_ = fenv_.process(0.5f * (xl[i] + xr[i]));
            const bool pre = getInt(kCapPoint) == 1;
            if (pre) cap_.process(xl, xr, n, cs_);
            std::memcpy(y0, xl, sizeof(float) * (size_t)n); std::memcpy(y1, xr, sizeof(float) * (size_t)n);
            for (int k = 0; k < 4; ++k) ped_[ord_[order_][k]].process(y0, y1, n);
            if (ofade_ < 1.0f || orderT_ != order_) for (int i = 0; i < n; ++i)   // new order: fade to clean, swap, fade back
            {
                ofade_ = clampv(ofade_ + (orderT_ != order_ ? -fade_ : fade_), 0.0f, 1.0f);
                y0[i] = lerp(xl[i], y0[i], ofade_); y1[i] = lerp(xr[i], y1[i], ofade_);
            }
            if (ofade_ <= 0) order_ = orderT_;
            filter(y0, y1, n);
            if (!pre) cap_.process(y0, y1, n, cs_);
            const float m1 = mx_ + 0.15f * (get(kMix) * 0.01f - mx_), w1 = wd_ + 0.15f * (get(kWidth) * 0.01f - wd_), u = 1.0f / (float)n;
            const float dm = (m1 - mx_) * u, dw = (w1 - wd_) * u, dog = (o1 - og_) * u;
            b = byp_; float ok = 0;
            for (int i = 0; i < n; ++i)
            {
                mx_ += dm; wd_ += dw; og_ += dog;
                float l = lerp(dl[i], y0[i], mx_), r = lerp(dr[i], y1[i], mx_);
                const float mid = 0.5f * (l + r), sd = 0.5f * (l - r) * wd_;
                l = (mid + sd) * og_; r = (mid - sd) * og_;
                if (std::fabs(l) > 1 || std::fabs(r) > 1) clip = true;
                l = limit(l); r = limit(r);
                if (moving) b += clampv(bt - b, -bs, bs);
                if (!moving) {}
                else if (mode == 0) { l += b * rl[i]; r += b * rr[i]; }
                else { const float pl = mode == 1 ? limit(rl[i] * og_) : rl[i], pr = mode == 1 ? limit(rr[i] * og_) : rr[i]; l = lerp(l, pl, b); r = lerp(r, pr, b); }
                ok += l * 0.0f + r * 0.0f;                          // stays 0 unless something is not a number
                oL[at + i] = l; oR[at + i] = r;
                pk[2] = std::max(pk[2], std::fabs(l)); pk[3] = std::max(pk[3], std::fabs(r));
            }
            if (!(ok == 0.0f)) { for (int i = 0; i < n; ++i) oL[at + i] = oR[at + i] = 0; for (float& p : pk) if (!std::isfinite(p)) p = 0; panic_ = true; }
            byp_ = b; mx_ = m1; wd_ = w1; og_ = o1;
            if (panic_) { panic_ = false; for (auto& p : ped_) p.reset(); cap_.reset(); for (auto& f : flt_) f.reset(); for (auto& f : flt2_) f.reset(); for (auto& f : lc_) f.reset(); }
        }
        show(c.numFrames, pk, clip);
    }

    bool formatValue(int i, float v, std::string& out) override
    {
        char b[40]; const size_t N = sizeof b;
        if (i >= kPed && i < kFMode)
        {
            const int m = (i - kPed) / 7, k = (i - kPed) % 7; const float t = v * 0.01f;
            FxEnv e; e.bpm = bpmShow_.load(); e.sync = getInt(kSync) == 1;
            if (k == kFx || k == kOn) return false;
            if (k == kAmt) ped_[m].fx(getInt(pp(m, kFx)))->amountText(t, b, N);
            else if (k == kLevel) std::snprintf(b, N, "%+.1f dB", (double)v);
            else if (k == kMain && m == 1) { if (getInt(pp(1, kFx)) == 4 && t <= 0.03f) std::snprintf(b, N, "HOLD"); else if (e.sync) std::snprintf(b, N, "%s", kRateDivs[stepOf(t, kNumRateDivs)].name); else fmtHz(b, N, rateOf(t, e)); }
            else if (k == kMain && m == 2) { if (getInt(pp(2, kFx)) == 2) std::snprintf(b, N, "%s", t < 0.2f ? "ROOM" : (t < 0.45f ? "CHAMBER" : (t < 0.75f ? "HALL" : "VAST"))); else if (e.sync) std::snprintf(b, N, "%s", kTimeDivs[stepOf(t, kNumTimeDivs)].name); else fmtTime(b, N, timeOf(t, e)); }
            else if (k == kMain && (m == 0 || getInt(pp(3, kFx)) == 1)) tone(b, N, v * 2 - 100, "DARK", "BRIGHT");
            else if (k == kMain && getInt(pp(3, kFx)) == 0) tone(b, N, v * 2 - 100, "LOW", "HIGH");
            else std::snprintf(b, N, "%d%%", (int)std::lround(v));
            out = b; return true;
        }
        switch (i)
        {
            case kOutput: case kInput: std::snprintf(b, N, "%+.1f dB", (double)v); break;
            case kMix: case kFReso: case kCapLevel: case kCapLive: case kCapDecay: case kWidth: std::snprintf(b, N, "%d%%", (int)std::lround(v)); break;
            case kFEnv: std::snprintf(b, N, "%+d%%", (int)std::lround(v)); break;
            case kGlide: fmtTime(b, N, glide(v)); break;
            case kTempo: case kBpm: std::snprintf(b, N, "%.1f", (double)v); break;
            case kCapTime: case kCapFade: fmtTime(b, N, v * 0.001f); break;
            case kLowCut: if (v <= 20.5f) std::snprintf(b, N, "OFF"); else fmtHz(b, N, v); break;
            case kFFreq: if (getInt(kFMode) == 1) tone(b, N, 100 * tiltOf(std::log2(v)), "DARK", "BRIGHT"); else fmtHz(b, N, v); break;
            default: return false;
        }
        out = b; return true;
    }
    void saveExtraState(std::vector<uint8_t>& o) override { gest_.save(o); uint32_t v; float t = tapBpm_; std::memcpy(&v, &t, 4); for (int i = 0; i < 4; ++i) o.push_back((uint8_t)(v >> (8 * i))); }
    void loadExtraState(const uint8_t* d, size_t n) override
    {
        const size_t a = gest_.load(d, n);
        if (a && a + 4 <= n) { uint32_t v = 0; for (int i = 0; i < 4; ++i) v |= (uint32_t)d[a + (size_t)i] << (8 * i); float t; std::memcpy(&t, &v, 4); if (t >= 30 && t <= 300) tapBpm_ = t; }
    }

private:
    static std::string tag(const char* n) { std::string s = "d_"; for (; *n; ++n) s += *n == ' ' ? '_' : (char)std::tolower(*n); return s; }
    void btn(const char* f, int k) { char n[24]; std::snprintf(n, sizeof n, f, k); auto p = mpc::boolParam(tag(n).c_str(), n, false); p.automatable = false; addParam(p); }
    static void tone(char* b, size_t n, float t, const char* lo, const char* hi) { const int k = (int)std::lround(t); if (std::abs(k) < 2) std::snprintf(b, n, "FLAT"); else std::snprintf(b, n, "%s %d", k < 0 ? lo : hi, std::abs(k)); }
    static float tiltOf(float lg) { return clampv((lg - 9.3049f) / 4.983f, -1.0f, 1.0f); }
    static float glide(float v) { return expMap(v * 0.01f, 0.01f, 2.0f); }
    float inGain() const { return db(get(kInput) + kCalDb[clampv(getInt(kInputCal), 0, 3)]); }
    void put(int i, float v) { set(i, v); tell_[i] = true; }          // change a control from the engine and let the MPC know

    void tempo(const mpc::Transport& t)
    {
        const int s = getInt(kTSrc);
        bpm_ = clampv(s == 0 ? (t.valid && t.tempoValid ? (float)t.bpm : get(kBpm)) : (s == 1 ? tapBpm_ : get(kBpm)), 20.0f, 300.0f);
        bar_ = t.valid && t.timeSigNumerator > 0 ? (float)t.timeSigNumerator * 4.0f / (float)std::max(1, t.timeSigDenominator) : 4.0f;
        run_ = s == 0 && t.valid && t.playing && t.ppqValid;
        if (run_) ppq_ = t.ppqPos;
        bpmShow_ = bpm_;
    }

    void tick(int n)
    {
        now_ += n;
        if (tapB_(getBool(kTap), now_, sr_))
        {
            const double d = (double)(now_ - tapAt_) / sr_;
            if (d > 0.2 && d < 2.2)
            {
                tapH_[tapN_++ % 4] = (float)d; const int k = std::min(tapN_, 4); float s = 0; for (int i = 0; i < k; ++i) s += tapH_[i];
                tapBpm_ = clampv(60.0f * (float)k / s, 30.0f, 300.0f);
                if (getInt(kTSrc) != 1) put(kTSrc, 1);
                bpm_ = tapBpm_; bpmShow_ = bpm_; run_ = false; ppq_ = std::floor(ppq_ + 0.5);
            }
            else tapN_ = 0;
            tapAt_ = now_;
        }
        const double q = ppq_; ppq_ += (double)n * bpm_ / 60.0 / sr_;
        beat_ = (float)(q - std::floor(q));
        FxEnv e; e.sr = sr_; e.bpm = bpm_; e.sync = getInt(kSync) == 1; e.locked = run_ || getInt(kTSrc) != 0; e.ppq = q; e.glide = glide(get(kGlide));

        if ((scan_ -= n) <= 0) { scan_ = 256; buttons(); }            // 170 times a second is plenty for fingers

        Gesture::In g; g.rec = getBool(kGRec); g.play = getBool(kGPlay);
        float v[Gesture::kLanes] = {};
        if (g.rec || g.play || gest_.recording()) for (int l = 0; l < Gesture::kLanes; ++l) v[l] = getNormalised(laneParam(l)); g.clear = clrB_(getBool(kGClear), now_, sr_); g.slot = getInt(kGSlot);
        g.speed = kSpeeds[clampv(getInt(kGSpeed), 0, 4)]; g.bars = kBars[clampv(getInt(kGSync), 0, 3)]; g.beatsPerBar = bar_; g.bpm = bpm_; g.sr = sr_; g.clock = e.locked; g.ppq = q; g.v = v;
        const bool was = gest_.recording();
        gest_.process(g, n);
        if (was && !gest_.recording()) { if (g.rec) put(kGRec, 0); if (gest_.hasData() && !g.play && !g.clear) put(kGPlay, 1); }   // loops as soon as it is recorded
        if (gest_.playing()) for (int l = 0; l < Gesture::kLanes; ++l)
            if (gest_.drives(l) && std::fabs(gest_.value(l) - v[l]) > 1e-4f) { setNormalised(laneParam(l), gest_.value(l)); tell_[laneParam(l)] = true; }

        const bool trails = getInt(kBypMode) == 0;
        for (int m = 0; m < 4; ++m)
            ped_[m].control(getInt(pp(m, kFx)), get(pp(m, kAmt)) * 0.01f, get(pp(m, kMain)) * 0.01f, get(pp(m, kDrift)) * 0.01f, get(pp(m, kPMix)) * 0.01f, get(pp(m, kLevel)), getBool(pp(m, kOn)), trails, e, n);
        orderT_ = clampv(getInt(kOrder), 0, 23);

        // filter: frequency smoothed in octaves, pushed by the input envelope
        fmodeT_ = clampv(getInt(kFMode), 0, 3);
        if (fmode_ | fmodeT_) {
        const float en = get(kFEnv) * 0.01f * 5.0f * envNow_ * 2.5f / (1.0f + envNow_ * 2.5f);
        ffreq_ += 0.06f * (std::log2(get(kFFreq)) - ffreq_);
        const float hz = exp2f_(clampv(ffreq_ + en, 4.3f, 14.3f)), r = get(kFReso) * 0.01f;
        flt_[0].set(hz, 0.60f + 9.0f * r * r * r + 1.2f * r, sr_); flt_[1].like(flt_[0]);
        flt2_[0].set(hz, 0.58f, sr_); flt2_[1].like(flt2_[0]);
        for (auto& t : tilt_) t.set(tiltOf(ffreq_ + en), sr_, 12.0f, 700.0f);
        }
        else if (scan_ == 256) ffreq_ = std::log2(get(kFFreq));            // off: just remember where the knob is
        const float lc = get(kLowCut);
        lcOn_ = lc > 20.5f ? 1.0f : 0.0f;
        if (lcOn_ != 0.0f || lcNow_ > 0.0f) { lcHz_ += 0.08f * (std::log2(lc) - lcHz_); lc_[0].set(exp2f_(lcHz_), 0.707f, sr_); lc_[1].like(lc_[0]); }

        cs_.hold = getBool(kCap); cs_.mode = getInt(kCapMode);
        const int L = getInt(kCapLen);
        cs_.len = std::min(L < 5 ? kCapBeats[L] * (L >= 3 ? bar_ / 4.0f : 1.0f) * 60.0f / bpm_ * sr_ : get(kCapTime) * 0.001f * sr_, 7.2f * sr_);
        cs_.level = get(kCapLevel) * 0.01f; cs_.live = get(kCapLive) * 0.01f; cs_.fade = get(kCapFade) * 0.001f * sr_; cs_.decay = get(kCapDecay) * 0.01f;
    }

    // The screen's lists and steppers.
    void buttons()
    {
        for (int i = 0; i < 5; ++i)                                  // one list open at a time
        {
            const bool o = getBool(kMenu + i);
            if (o && !menu_[i]) for (int j = 0; j < 5; ++j) if (j != i && getBool(kMenu + j)) { put(kMenu + j, 0); menu_[j] = false; }
            menu_[i] = getBool(kMenu + i);
        }
        for (int i = 0; i < 24; ++i) if (getBool(kOrderPick + i)) { put(kOrderPick + i, 0); if (getInt(kOrder) != i) put(kOrder, (float)i); put(kMenu, 0); }
        for (int i = 0; i < 20; ++i) if (getBool(kFxPick + i)) { put(kFxPick + i, 0); if (getInt(pp(i / 5, kFx)) != i % 5) put(pp(i / 5, kFx), (float)(i % 5)); put(kMenu + 1 + i / 5, 0); }
        for (int i = 0; i < 24; ++i) if (getBool(kStep + i))
        {
            put(kStep + i, 0);
            const int p = kSteppers[i / 2], n = (int)param(p).choices.size();
            put(p, (float)((getInt(p) + (i & 1 ? 1 : n - 1)) % n));
        }
    }

    void filter(float* L, float* R, int n)
    {
        if (fmode_ == 0 && fmodeT_ == 0) return;
        float* io[2] = {L, R};
        for (int i = 0; i < n; ++i)
        {
            ffade_ = clampv(ffade_ + (fmodeT_ != fmode_ ? -fade_ : fade_), 0.0f, 1.0f);
            if (ffade_ <= 0) { fmode_ = fmodeT_; for (int k = 0; k < 2; ++k) { flt_[k].reset(); flt2_[k].reset(); tilt_[k].reset(); } }
            if (!fmode_) continue;
            for (int k = 0; k < 2; ++k)
            {
                const float x = io[k][i]; float y;
                if (fmode_ == 1) y = tilt_[k].process(x);
                else if (fmode_ == 2) y = flt2_[k].lp(flt_[k].lp(x));
                else y = flt2_[k].hp(flt_[k].hp(x));
                if (std::fabs(y) > 0.9f) y = 1.35f * sat(y * 0.8906f);
                io[k][i] = lerp(x, y, ffade_);
            }
        }
    }

    void show(int n, const float* pk, bool clip)
    {
        const float fall = std::pow(10.0f, -(float)n / sr_);         // 20 dB a second
        for (int i = 0; i < 4; ++i) m_[i] = std::max(pk[i], m_[i] * fall);
        clipT_ = clip ? (int)sr_ : std::max(0, clipT_ - n);
        for (int m = 0; m < 4; ++m) act_[m] = std::max(getBool(pp(m, kOn)) ? ped_[m].activity() * 0.5f : 0.0f, act_[m] * fall);
        if (refresh_)                                                 // a preset or project was loaded: move every control on screen
        {
            refresh_ = false;
            for (int i = 0; i < kInL; ++i) notifyHostParameterChanged(i);
            for (int i = 0; i < 5; ++i) notifyHostParameterChanged(kMenu + i);
            notifyHostParameterChanged(kFinish);
            requestDisplayUpdate();
        }
        if (hold_ > 0) { hold_ -= n; return; }
        next_ -= n;
        if (next_ > 0) return;
        next_ += (int)(0.04f * sr_); if (next_ < 0) next_ = 0;
        const int st = (int)(++frame_ & 7);                           // 25 pictures a second
        for (int i = 0; i < 4; ++i) disp(kInL + i, meter(m_[i]));
        disp(kClip, clipT_ > 0);
        const int lv = std::min(7, (int)(std::sqrt(clampv(cap_.level() * 2.5f, 0.0f, 1.0f)) * 8.0f));
        disp(kCapWave, (float)(lv * 8 + (lv ? st : 0)) / 63.0f);
        disp(kCapPos, cap_.position());
        const bool ga = gest_.playing() || gest_.recording();
        disp(kGWave, ga ? (float)(1 + std::min(15, (int)(gest_.show() * 16)) * 4 + (st & 3)) / 64.0f : 0.0f);
        disp(kGPos, gest_.position());
        disp(kTempo, param(kTempo).toNormalised(bpm_));
        disp(kBeat, beat_ < 0.16f);
        disp(kCapState, cap_.held());
        disp(kGState, (float)(gest_.recording() ? 2 : (gest_.playing() ? 3 : (gest_.hasData() ? 1 : 0))) / 3.0f);
        for (int m = 0; m < 4; ++m) disp(kAct + m, meter(act_[m]));
        for (int k = 0; k < 4; ++k) disp(kSlot + ord_[orderT_][k], (float)k / 3.0f);
        for (int i = 0; i < kNum; ++i) if (tell_[i]) { tell_[i] = false; notifyHostParameterChanged(i); }
    }
    void disp(int i, float v)
    {
        setNormalised(i, v);
        float& o = seen_[i - kInL];
        if (std::fabs(o - v) > 0.004f) { o = v; notifyHostParameterChanged(i); }
    }

    // ---- factory presets: values stop at the first display, so Finish never changes ----
    struct V { int i; float v; };
    void preset(const char* name, std::initializer_list<V> vs)
    {
        std::vector<float> v((size_t)kInL); for (int i = 0; i < kInL; ++i) v[(size_t)i] = param(i).def;
        for (int m = 0; m < 4; ++m) v[(size_t)pp(m, kOn)] = 0;
        for (const V& x : vs) if (x.i >= 0 && x.i < kInL) v[(size_t)x.i] = x.v;
        addProgram(name, std::move(v));
    }
    void presets();

    Pedal ped_[4]; Capture cap_; Capture::Set cs_; Gesture gest_;
    Svf flt_[2], flt2_[2], lc_[2]; Tilt tilt_[2]; Env fenv_;
    int ord_[24][4] = {}, order_ = 0, orderT_ = 0, fmode_ = 0, fmodeT_ = 0;
    float sr_ = 44100, fade_ = 0.004f, ofade_ = 1, ffade_ = 1, ffreq_ = 10, envNow_ = 0, lcOn_ = 0, lcNow_ = 0, lcHz_ = 4.32f, byp_ = 0, ig_ = 1, og_ = 1, mx_ = 1, wd_ = 1;
    float bpm_ = 120, tapBpm_ = 120, bar_ = 4, beat_ = 0, tapH_[4] = {}; std::atomic<float> bpmShow_{120.0f};
    double ppq_ = 0; int64_t now_ = 0, tapAt_ = -(int64_t(1) << 40); int tapN_ = 0; bool run_ = false, idle_ = false, panic_ = false, refresh_ = false;
    int scan_ = 0; Press tapB_, clrB_; bool menu_[5] = {}, tell_[kNum] = {};
    float m_[4] = {}, act_[4] = {}, seen_[kDispEnd - kInL] = {}; int clipT_ = 0, hold_ = 0, next_ = 0; uint32_t frame_ = 0;
};

#include "presets.inc"

MPC_PLUGIN_ENTRY(PrismRack2)
