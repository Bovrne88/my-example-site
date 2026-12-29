// test_all.cpp - stress tests for Prism Rack 2.  SPDX-License-Identifier: MIT
//   clang++ -std=c++17 -O2 -I<sdk>/framework -Isrc tests/test_all.cpp -o /tmp/pr2test
//   /tmp/pr2test fx0|fx1|fx2|fx3|clicks|features|silence|accuracy|presets|fuzz   (each part is independent)
#include "PrismRack2.cpp"
#include <chrono>
#include <cstdlib>
#include <functional>

static const float SR = 44100.0f;
static int fails = 0;
static void check(bool ok, const char* what) { std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what); if (!ok) ++fails; }
static float dbf(float x) { return 20 * std::log10(x + 1e-9f); }

// decaying chords + noise hits: roughly a loop with keys and a snare, about -14 dBFS RMS
struct Src
{
    Rng r; long t = 0;
    void next(float& L, float& R)
    {
        const float e1 = std::exp(-(float)(t % 22050) / 9000.0f), e2 = std::exp(-(float)((t + 11025) % 22050) / 1500.0f);
        const double a = 2 * 3.14159265358979 * (double)t / SR; const float n = r.bi();
        const float c = (float)(std::sin(a * 110) + 0.6 * std::sin(a * 220.5) + 0.5 * std::sin(a * 277.2) + 0.4 * std::sin(a * 329.6));
        L = 0.17f * c * e1 + 0.28f * n * e2; R = 0.15f * c * e1 + 0.26f * r.bi() * e2; ++t;
    }
};
struct Stat { float pk = 0, d2 = 0; double sum = 0, isum = 0, ms = 0; long n = 0; bool bad = false; float rms() const { return (float)std::sqrt(sum / std::max(1L, n)); } float irms() const { return (float)std::sqrt(isum / std::max(1L, n)); } };

struct Rig
{
    PrismRack2 p; Src s; long clock = 0; float a = 0, b = 0; bool playing = true; int block = 128; float bpm = 120;
    int kind = 0;                       // 0 programme, 1 silence, 2 sine 110 Hz
    std::vector<float>* rec = nullptr;
    Rig() { p.prepare(SR, 512); }
    Stat run(float sec)
    {
        Stat st; std::vector<float> L((size_t)block), R((size_t)block); float* io[2] = {L.data(), R.data()};
        for (long left = (long)(sec * SR); left > 0; left -= block)
        {
            for (int i = 0; i < block; ++i)
            {
                float l = 0, r = 0;
                if (kind == 0) s.next(l, r); else if (kind == 2) l = r = 0.3f * (float)std::sin(2 * 3.14159265358979 * 110.0 * (double)(clock + i) / SR);
                L[(size_t)i] = l; R[(size_t)i] = r; st.isum += 0.5 * (l * l + r * r);
            }
            mpc::ProcessContext c; c.inputs = io; c.outputs = io; c.numInputs = c.numOutputs = 2; c.numFrames = block; c.sampleRate = SR;
            c.transport.valid = c.transport.tempoValid = c.transport.ppqValid = true; c.transport.playing = playing; c.transport.bpm = bpm; c.transport.ppqPos = clock / SR * bpm / 60.0;
            const auto t0 = std::chrono::steady_clock::now(); p.process(c);
            st.ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            for (int i = 0; i < block; ++i)
            {
                const float l = L[(size_t)i], r = R[(size_t)i];
                if (!std::isfinite(l) || !std::isfinite(r)) st.bad = true;
                st.pk = std::max(st.pk, std::max(std::fabs(l), std::fabs(r))); st.sum += 0.5 * (l * l + r * r);
                st.d2 = std::max(st.d2, std::fabs(l - 2 * a + b)); b = a; a = l;
                if (rec) { rec->push_back(l); rec->push_back(r); }
            }
            clock += block; st.n += block;
        }
        return st;
    }
    void only(int m, int f, float a_, float t, float d, float x = 100) { for (int k = 0; k < 4; ++k) p.set(pp(k, kOn), k == m); p.set(pp(m, kFx), (float)f); p.set(pp(m, kAmt), a_); p.set(pp(m, kMain), t); p.set(pp(m, kDrift), d); p.set(pp(m, kPMix), x); p.reset(); }
};
static void wav(const std::string& f, const std::vector<float>& d)
{
    FILE* o = fopen(f.c_str(), "wb"); if (!o) return; const uint32_t n = (uint32_t)d.size() * 2;
    auto u4 = [&](uint32_t v) { fwrite(&v, 4, 1, o); }; auto u2 = [&](uint16_t v) { fwrite(&v, 2, 1, o); };
    fwrite("RIFF", 1, 4, o); u4(36 + n); fwrite("WAVEfmt ", 1, 8, o); u4(16); u2(1); u2(2); u4(44100); u4(176400); u2(4); u2(16); fwrite("data", 1, 4, o); u4(n);
    for (float x : d) u2((uint16_t)(int16_t)std::lround(clampv(x, -1.0f, 1.0f) * 32767)); fclose(o);
}
static const char* kN[4][5] = {{"DRIVE", "SILK", "FUZZ", "WAIL", "SWELL"}, {"DOUBLE", "VIBRATO", "PHASER", "TREMOLO", "PITCH"}, {"BUCKET", "TAPE", "HALL", "LAYERS", "REVERSE"}, {"FILTER", "PRESS", "FOURTRACK", "FAULTY", "STATIC"}};

static void fx(int m)
{
    const float set[7][3] = {{0, 50, 0}, {25, 50, 30}, {50, 50, 50}, {75, 40, 60}, {100, 60, 100}, {100, 0, 0}, {50, 100, 100}};
    for (int f = 0; f < 5; ++f)
    {
        std::string lv; float pk = 0, tail = 0; double ms = 0; bool bad = false; std::vector<float> rec;
        for (int s = 0; s < 7; ++s) for (int sy = 0; sy < 2; ++sy)
        {
            if (sy && (m == 0 || s % 2)) continue;
            Rig r; r.p.set(kSync, (float)sy); r.only(m, f, set[s][0], set[s][1], set[s][2]);
            if (!sy && (s == 1 || s == 2 || s == 4)) r.rec = &rec;
            r.run(0.4f); const Stat a = r.run(2.6f); r.kind = 1; r.run(3.0f); const Stat t = r.run(0.3f);
            pk = std::max(pk, a.pk); ms = std::max(ms, a.ms / 26.0); bad |= a.bad || t.bad; if (set[s][0] < 80) tail = std::max(tail, t.pk);
            if (!sy) { char b[16]; std::snprintf(b, sizeof b, "%+6.1f", (double)(dbf(a.rms()) - dbf(a.irms()))); lv += b; }
        }
        char b[256]; std::snprintf(b, sizeof b, "%-9s level vs input, dB [%s ]  peak %5.1f  after 3 s silence %6.1f  cpu %.2f%%", kN[m][f], lv.c_str(), (double)dbf(pk), (double)dbf(tail), ms);
        check(!bad && pk <= 1.0001f, b);
        if (const char* d = std::getenv("WAVDIR")) wav(std::string(d) + "/" + kN[m][f] + ".wav", rec);
    }
}
static void clicks()
{
    // second difference of a pure 110 Hz tone: a click stands far above a plain 1 kHz tone (0.006)
    auto t = [](const char* what, auto&& setup, auto&& act, float lim = 0.006f)
    {
        Rig r; r.kind = 2; r.block = 64; r.playing = false; for (int k = 0; k < 4; ++k) r.p.set(pp(k, kOn), 0); setup(r.p); r.p.reset(); r.run(1.5f); const float base = r.run(1.0f).d2; float w = 0;
        for (int k = 0; k < 10; ++k) { act(r.p, k); w = std::max(w, r.run(0.02f).d2); w = std::max(w, r.run(0.35f).d2); }
        char b[160]; std::snprintf(b, sizeof b, "%-34s steady %.4f  while switching %.4f", what, (double)base, (double)w); check(w < std::max(lim, base * 1.6f), b);
    };
    auto soft = [](PrismRack2& p) { p.set(pp(0, kOn), 1); p.set(pp(0, kFx), 1); p.set(pp(0, kAmt), 15); p.set(pp(2, kOn), 1); p.set(pp(2, kFx), 2); p.set(pp(2, kPMix), 25); };
    t("foot switch, SILK", soft, [](PrismRack2& p, int k) { p.set(pp(0, kOn), (float)(k & 1)); });
    t("foot switch, HALL trails", soft, [](PrismRack2& p, int k) { p.set(pp(2, kOn), (float)(k & 1)); });
    t("EMBER effect (Drive/Silk)", [](PrismRack2& p) { p.set(pp(0, kOn), 1); p.set(pp(0, kFx), 1); p.set(pp(0, kAmt), 10); }, [](PrismRack2& p, int k) { p.set(pp(0, kFx), (float)(k & 1)); });
    t("SWAY effect (all but tremolo)", [](PrismRack2& p) { p.set(pp(1, kOn), 1); p.set(pp(1, kAmt), 30); p.set(pp(1, kMain), 20); }, [](PrismRack2& p, int k) { static const float f[4] = {0, 1, 2, 4}; p.set(pp(1, kFx), f[k & 3]); });
    t("HALO effect", [](PrismRack2& p) { p.set(pp(2, kOn), 1); p.set(pp(2, kPMix), 40); p.set(pp(2, kMain), 50); p.set(pp(2, kDrift), 0); }, [](PrismRack2& p, int k) { static const float f[3] = {2, 4, 2}; p.set(pp(2, kFx), f[k % 3]); });
    t("order", soft, [](PrismRack2& p, int k) { p.set(kOrder, (float)((k * 7) % 24)); });
    t("bypass, trails", soft, [](PrismRack2& p, int k) { p.set(kBypMode, 0); p.set(kBypass, (float)(k & 1)); });
    t("bypass, buffered", soft, [](PrismRack2& p, int k) { p.set(kBypMode, 1); p.set(kBypass, (float)(k & 1)); });
    t("bypass, true", soft, [](PrismRack2& p, int k) { p.set(kBypMode, 2); p.set(kBypass, (float)(k & 1)); });
    t("filter mode", [](PrismRack2& p) { p.set(kFFreq, 3000); }, [](PrismRack2& p, int k) { p.set(kFMode, (float)(k % 4)); });
    t("filter frequency jumps", [](PrismRack2& p) { p.set(kFMode, 2); }, [](PrismRack2& p, int k) { p.set(kFFreq, k & 1 ? 200.0f : 8000.0f); });
    t("input, output, width, low cut", [](PrismRack2&) {}, [](PrismRack2& p, int k) { p.set(k & 1 ? kOutput : kInput, (float)(k % 5) - 4); p.set(kWidth, (float)(k * 20)); p.set(kLowCut, k & 1 ? 20.0f : 90.0f); });
    t("capture loop on/off", [](PrismRack2& p) { p.set(kCapLen, 2); }, [](PrismRack2& p, int k) { p.set(kCap, (float)(k & 1)); });
    t("capture reverse on/off", [](PrismRack2& p) { p.set(kCapLen, 2); p.set(kCapMode, 2); }, [](PrismRack2& p, int k) { p.set(kCap, (float)(k & 1)); });
    t("HALO time sweep, bucket", [](PrismRack2& p) { p.set(pp(2, kOn), 1); p.set(pp(2, kFx), 0); p.set(pp(2, kPMix), 30); p.set(pp(2, kDrift), 0); }, [](PrismRack2& p, int k) { p.set(pp(2, kMain), (float)(20 + (k * 37) % 70)); }, 0.02f);   // the echo is pitch-bent while the time moves, so it curves more
}
static void features()
{
    char b[200];
    { Rig r; r.p.setProgram(0); r.p.set(kBypMode, 2); r.p.set(kBypass, 1); r.p.reset(); std::vector<float> o; r.rec = &o; r.run(0.5f); Src s; bool same = true; for (size_t i = 0; i + 1 < o.size(); i += 2) { float l, q; s.next(l, q); if (l != o[i] || q != o[i + 1]) same = false; } check(same, "true bypass is bit-exact"); }
    { Rig r; for (int k = 0; k < 4; ++k) r.p.set(pp(k, kOn), 0); r.p.reset(); std::vector<float> o; r.rec = &o; r.run(0.5f); Src s; float d = 0; for (size_t i = 0; i + 1 < o.size(); i += 2) { float l, q; s.next(l, q); d = std::max(d, std::fabs(l - o[i])); } std::snprintf(b, sizeof b, "all pedals off is transparent (largest error %.7f)", (double)d); check(d < 1e-4f, b); }
    { Rig r; r.only(2, 2, 60, 60, 20, 60); r.run(1); r.kind = 1; r.p.set(kBypass, 1); r.run(0.05f); float t = r.run(0.3f).pk; std::snprintf(b, sizeof b, "bypass with trails lets the hall ring (%.1f dB)", (double)dbf(t)); check(t > 0.003f, b); }
    { Rig r; r.only(2, 2, 60, 60, 20, 60); r.run(1); r.kind = 1; r.p.set(kBypMode, 1); r.p.set(kBypass, 1); r.run(0.05f); check(r.run(0.3f).pk < 1e-6f, "buffered bypass is silent at once"); }
    static const char* cm[4] = {"LOOP", "FREEZE", "REVERSE", "HALF"};
    for (int m = 0; m < 4; ++m) { Rig r; for (int k = 0; k < 4; ++k) r.p.set(pp(k, kOn), 0); r.p.set(kCapMode, (float)m); r.p.set(kCapLen, 2); r.p.reset(); r.run(2); r.p.set(kCap, 1); r.run(0.2f); r.kind = 1; Stat h = r.run(4); r.p.set(kCap, 0); r.run(0.3f); Stat z = r.run(0.3f); std::snprintf(b, sizeof b, "capture %-7s holds %.1f dB RMS on silence, clean after release", cm[m], (double)dbf(h.rms())); check(h.rms() > 0.02f && !h.bad && z.pk < 1e-5f, b); }
    { Rig r; for (int k = 0; k < 4; ++k) r.p.set(pp(k, kOn), 0); r.p.set(kCapLen, 1); r.p.set(kCapDecay, 50); r.p.reset(); r.run(2); r.p.set(kCap, 1); r.run(0.2f); r.kind = 1; float x = r.run(1).rms(), y = r.run(4).rms(); check(y < x * 0.3f, "capture decay fades the loop out"); }
    {
        Rig r; r.p.setProgram(0); r.p.reset(); r.run(0.2f); r.p.set(kGRec, 1);
        for (int k = 0; k <= 40; ++k) { r.p.set(pp(2, kPMix), (float)(k % 21) * 5); r.run(0.025f); }
        r.p.set(kGRec, 0); r.run(0.05f); const bool au = r.p.getBool(kGPlay); float lo = 1e9f, hi = -1e9f;
        for (int k = 0; k < 60; ++k) { r.run(0.025f); lo = std::min(lo, r.p.get(pp(2, kPMix))); hi = std::max(hi, r.p.get(pp(2, kPMix))); }
        std::snprintf(b, sizeof b, "gesture plays by itself after REC (%s) and turns Halo Mix %.0f..%.0f", au ? "yes" : "no", (double)lo, (double)hi); check(au && hi - lo > 80, b);
        std::vector<uint8_t> st; r.p.saveExtraState(st); Rig q; q.p.loadExtraState(st.data(), st.size()); q.p.reset(); q.p.set(kGPlay, 1); q.run(0.1f); std::snprintf(b, sizeof b, "gesture survives saving (%zu bytes)", st.size()); check(q.p.getInt(kGState) == 3 || (q.run(0.2f), q.p.getInt(kGState) == 3), b);
        for (size_t c = 0; c < st.size(); c += 97) { Rig* z = nullptr; (void)z; PrismRack2* t = &q.p; t->loadExtraState(st.data(), c); } check(true, "cut-off saved data does not crash");
        r.p.set(kGClear, 1); r.run(0.1f); r.run(0.1f); check(r.p.getInt(kGState) == 0, "gesture CLEAR empties the slot");
        r.p.set(kGPlay, 0); r.p.set(kGSync, 1); r.p.set(kGRec, 1); for (int k = 0; k < 90; ++k) { r.p.set(pp(0, kAmt), (float)(k * 3 % 100)); r.run(0.025f); } check(!r.p.getBool(kGRec) && r.p.getBool(kGPlay), "one-bar gesture stops itself, releases REC and plays");
    }
    for (int latch = 0; latch < 2; ++latch) { Rig r; r.playing = false; float v = 0; for (int k = 0; k < 6; ++k) { if (latch) { v = 1 - v; r.p.set(kTap, v); r.run(0.6f); } else { r.p.set(kTap, 1); r.run(0.06f); r.p.set(kTap, 0); r.run(0.54f); } } std::snprintf(b, sizeof b, "tap tempo, %s button: %.1f BPM (100), source %d (1)", latch ? "latching" : "momentary", (double)r.p.get(kTempo), r.p.getInt(kTSrc)); check(std::fabs(r.p.get(kTempo) - 100) < 1.5f && r.p.getInt(kTSrc) == 1, b); }
    {
        Rig r; r.p.reset(); r.run(0.2f); bool ok = true;
        for (int i = 0; i < 20; ++i) { r.p.set(kMenu + 1 + i / 5, 1); r.run(0.01f); ok &= r.p.getBool(kMenu + 1 + i / 5); r.p.set(kFxPick + i, 1); r.run(0.01f); ok &= r.p.getInt(pp(i / 5, kFx)) == i % 5 && !r.p.getBool(kFxPick + i) && !r.p.getBool(kMenu + 1 + i / 5); } check(ok, "effect lists: open, pick, close");
        ok = true; for (int i = 0; i < 24; ++i) { r.p.set(kMenu, 1); r.run(0.01f); r.p.set(kOrderPick + i, 1); r.run(0.01f); ok &= r.p.getInt(kOrder) == i && !r.p.getBool(kMenu); } check(ok, "order list: open, pick, close");
        r.p.set(kOrder, 23); r.run(0.2f); check(r.p.getInt(kSlot) == 3 && r.p.getInt(kSlot + 3) == 0, "order windows show D > C > B > A");
        r.p.set(kMenu + 1, 1); r.run(0.01f); r.p.set(kMenu + 3, 1); r.run(0.01f); check(!r.p.getBool(kMenu + 1) && r.p.getBool(kMenu + 3), "only one list is open at a time");
        ok = true; for (int i = 0; i < 12; ++i) { const int pa = kSteppers[i], n = (int)r.p.param(pa).choices.size(), v = r.p.getInt(pa); r.p.set(kStep + 2 * i + 1, 1); r.run(0.01f); ok &= r.p.getInt(pa) == (v + 1) % n; r.p.set(kStep + 2 * i, 1); r.run(0.01f); r.p.set(kStep + 2 * i, 1); r.run(0.01f); ok &= r.p.getInt(pa) == (v + n - 1) % n; } check(ok, "steppers: + and - on all 12 settings, wrapping");
        r.p.set(kFinish, 5); r.p.setProgram(7); r.p.reset(); r.run(0.1f); check(r.p.getInt(kFinish) == 5, "a factory preset keeps the finish");
    }
    { Rig r; r.p.reset(); r.run(0.5f); int ch = 0; float last = -1; for (int k = 0; k < 40; ++k) { r.run(0.04f); const float v = r.p.getNormalised(kCapWave); ch += v != last; last = v; } std::snprintf(b, sizeof b, "scope moves with sound (%d of 40 looks)", ch); check(ch > 30, b); }
    { bool ok = true; std::string all; Rig r; for (int i = 0; i < r.p.numParams(); ++i) for (int k = 0; k <= 10; ++k) { std::string s; const float v = r.p.param(i).toPlain((float)k / 10); if (!r.p.formatValue(i, v, s)) s = r.p.param(i).display(v); if (s.empty() || s.size() > 13) { ok = false; all += r.p.param(i).name + "=" + s + " "; } } check(ok, ("every value text fits its window " + all).c_str()); }
}
// Off means off, and a reset forgets what was played.
static void silence()
{
    char b[160]; int loud = 0;
    for (int m = 0; m < 4; ++m) for (int f = 0; f < 5; ++f)
    {
        Rig r; r.only(m, f, 100, 50, 60); r.run(1.0f); r.p.set(pp(m, kOn), 0); r.kind = 1; r.run(14.0f); const Stat s = r.run(0.3f);
        if (s.pk > 1e-5f) { ++loud; std::snprintf(b, sizeof b, "%s switched off is still sounding: %.0f dB", kN[m][f], (double)dbf(s.pk)); check(false, b); }
    }
    check(loud == 0, "every pedal goes silent within 14 s of being switched off, even from full feedback");
    Rig r; for (int m = 0; m < 4; ++m) r.p.set(pp(m, kOn), 0); r.p.reset(); r.run(3.0f); r.p.reset(); r.kind = 1; r.run(0.01f); r.p.set(kCap, 1); const Stat s = r.run(1.0f);
    std::snprintf(b, sizeof b, "Capture right after a reset holds silence, not old audio: %.0f dB", (double)dbf(s.pk)); check(s.pk < 1e-4f, b);
}
// The numbers on screen have to be true.
static float tone(const std::vector<float>& d, size_t from, size_t n, double hz) { double c = 0, s = 0; for (size_t i = 0; i < n; ++i) { const double w = 0.5 - 0.5 * std::cos(6.283185307 * i / n), a = 6.283185307179586 * hz * i / SR; c += d[(from + i) * 2] * w * std::cos(a); s += d[(from + i) * 2] * w * std::sin(a); } return (float)(4 * std::sqrt(c * c + s * s) / n); }
static std::vector<float> play(Rig& r, float sec, const std::function<float(long)>& f)
{
    std::vector<float> o; std::vector<float> L(64), R(64); float* io[2] = {L.data(), R.data()};
    for (long t = 0; t < (long)(sec * SR); t += 64) { for (int i = 0; i < 64; ++i) L[(size_t)i] = R[(size_t)i] = f(t + i); mpc::ProcessContext c; c.inputs = io; c.outputs = io; c.numInputs = c.numOutputs = 2; c.numFrames = 64; c.sampleRate = SR; r.p.process(c); for (int i = 0; i < 64; ++i) { o.push_back(L[(size_t)i]); o.push_back(R[(size_t)i]); } }
    return o;
}
static void accuracy()
{
    char b[200]; auto sine = [](double hz, float a) { return [=](long t) { return a * (float)std::sin(6.283185307179586 * hz * (double)t / SR); }; };
    auto click = [](long at) { return [=](long t) { return t >= at && t < at + 8 ? 0.5f : 0.0f; }; };
    for (int st : {-12, -5, 7, 12})
    {
        Rig r; r.only(1, 4, 100, 50 + st * 100.0f / 24, 0); const auto o = play(r, 2.0f, sine(440, 0.3f)); const double want = 440 * std::pow(2, st / 12.0); double best = 0, bv = 0;
        for (double c = -40; c <= 40; c += 2) { const float v = tone(o, 30000, 44100, want * std::pow(2, c / 1200)); if (v > bv) { bv = v; best = c; } }
        std::snprintf(b, sizeof b, "PITCH %+d ST lands %+.0f cents off", st, best); check(std::fabs(best) <= 20, b);
    }
    for (int f : {0, 1, 3}) for (float knob : {45.0f, 70.0f})
    {
        Rig r; r.p.set(kOutput, 0); r.only(2, f, 0, knob, 0); FxEnv e; const float want = timeOf(knob * 0.01f, e); const auto o = play(r, 2.0f, click(8000)); size_t at = 0; float m = 0; for (size_t i = 8000; i < o.size() / 2; ++i) if (std::fabs(o[i * 2]) > m) { m = std::fabs(o[i * 2]); at = i; }
        const float got = (float)(at - 8000) / SR; std::snprintf(b, sizeof b, "%s time says %.0f ms, first echo at %.0f ms", kN[2][f], (double)want * 1000, (double)got * 1000); check(std::fabs(got - want) < 0.012f, b);
    }
    for (float knob : {0.0f, 50.0f, 100.0f})
    {
        Rig r; r.only(1, 0, 40, knob, 0); const auto o = play(r, 1.0f, click(8000)); size_t at = 0; float m = 0; for (size_t i = 8200; i < o.size() / 2; ++i) if (std::fabs(o[i * 2]) > m) { m = std::fabs(o[i * 2]); at = i; }
        const float got = (float)(at - 8000) / SR, want = Double::late(knob * 0.01f); std::snprintf(b, sizeof b, "DOUBLE says %.0f ms late, measured %.0f ms", (double)want * 1000, (double)got * 1000); check(std::fabs(got - want) < 0.007f, b);
    }
    for (float t : {0.0f, 25.0f, 50.0f, 75.0f})
    {
        Rig r; r.only(2, 2, 100, t, 0, 50); Rng g; const auto o = play(r, 9.0f, [&](long k) { return k < 22050 ? 0.3f * g.bi() : 0.0f; }); std::vector<float> e; for (size_t w = 23500; w + 1102 < o.size() / 2; w += 1102) { double s = 0; for (size_t i = 0; i < 1102; ++i) s += sq(o[(w + i) * 2]); e.push_back(10 * std::log10((float)s / 1102 + 1e-14f)); }
        size_t i0 = 1, i1 = i0; while (i1 + 1 < e.size() && e[i1] > e[i0] - 25) ++i1; const float t60 = 60.0f / (e[i0] - e[i1]) * (float)(i1 - i0) * 0.025f, want = Hall::decay(t * 0.01f); std::snprintf(b, sizeof b, "HALL at %.0f%%: designed for %.1f s, measured %.1f s", (double)t, (double)want, (double)t60); check(t60 > want * 0.5f && t60 < want * 1.4f, b);
    }
    for (float t : {0.0f, 50.0f, 100.0f})                                    // backwards at half, normal and double speed: a tone lands an octave down, level, up
    {
        Rig r; r.only(2, 4, 100, t, 0, 50); const auto o = play(r, 3.0f, sine(880, 0.3f)); const double want = 880 * (double)Reverse::speed(t * 0.01f); const float on = tone(o, 60000, 16384, want), off = tone(o, 60000, 16384, want * 1.3); std::snprintf(b, sizeof b, "REVERSE at %.0f%%: 880 Hz comes back at %.0f Hz (%.0f dB clear)", (double)t, want, (double)(dbf(on) - dbf(off))); check(on > 0.05f && on > off * 8, b);
    }
    for (float knob : {55.0f, 75.0f})                                        // count the sweeps of a held tone, compare with the display
    {
        Rig r; r.only(1, 2, 0, knob, 0); r.p.set(kSync, 0); const auto o = play(r, 21.0f, sine(700, 0.3f)); std::vector<float> lv; for (size_t w = 44100; w + 441 < o.size() / 2; w += 441) { float m = 0; for (size_t i = 0; i < 441; ++i) m = std::max(m, std::fabs(o[(w + i) * 2])); lv.push_back(m); }
        double best = 0, bv = 0, mean = 0; for (float v : lv) mean += v; mean /= (double)lv.size();
        for (double f = 0.05; f < 6; f += 0.005) { double c = 0, q = 0; for (int h = 1; h <= 2; ++h) { double x = 0, y = 0; for (size_t i = 0; i < lv.size(); ++i) { const double w = 6.283185307 * f * h * (double)i * 0.01; x += (lv[i] - mean) * std::cos(w); y += (lv[i] - mean) * std::sin(w); } (h == 1 ? c : q) = std::sqrt(x * x + y * y); } if (c + 0.5 * q > bv) { bv = c + 0.5 * q; best = f; } }
        std::string t; r.p.formatValue(pp(1, kMain), knob, t); const double shown = std::atof(t.c_str()); std::snprintf(b, sizeof b, "PHASER shows %s, sweeps %.2f times a second", t.c_str(), best); check(std::min(std::fabs(best / shown - 1), std::fabs(best / shown / 2 - 1)) < 0.08, b);
    }
    for (float a : {0.0f, 50.0f, 100.0f})                                    // a phaser has one notch per two stages
    {
        Rig r; r.only(1, 2, a, 0, 0); const auto o = play(r, 2.2f, [&](long k) { return k == 44100 ? 0.9f : 0.0f; }); int notches = 0; std::vector<float> h; for (double f = 60; f < 16000; f *= 1.02) { double c = 0, s = 0; for (size_t i = 0; i < 6000; ++i) { const double w = 6.283185307 * f * (double)i / SR, e = std::exp(-(double)i / 700.0) * o[(44100 + i) * 2]; c += e * std::cos(w); s += e * std::sin(w); } h.push_back((float)std::sqrt(c * c + s * s)); }
        for (size_t i = 3; i + 3 < h.size(); ++i) if (h[i] < h[i - 1] && h[i] <= h[i + 1]) { float hi = 0; for (size_t k = i > 40 ? i - 40 : 0; k < std::min(h.size(), i + 40); ++k) hi = std::max(hi, h[k]); if (h[i] < 0.62f * hi) ++notches; }
        const int want = (int)(Phaser::stages(a * 0.01f) * 0.5f + 0.5f); std::snprintf(b, sizeof b, "PHASER at %.0f%%: %d stages, %d notches", (double)a, 2 * want, notches); check(std::abs(notches - want) <= 1, b);
    }
    {
        Rig r; r.only(1, 1, 60, 60, 0); const auto o = play(r, 3.0f, sine(1000, 0.3f)); float lo = 1e9f, hi = 0; double prev = -1; for (size_t i = 60000; i + 1 < o.size() / 2; ++i) { const float x = o[i * 2], y = o[i * 2 + 2]; if (x <= 0 && y > 0) { const double t = i + x / (x - y); if (prev > 0) { const float hz = (float)(SR / (t - prev)); lo = std::min(lo, hz); hi = std::max(hi, hz); } prev = t; } }
        const float c = 600 * std::log2(hi / lo), want = Vibrato::cents(0.6f); std::snprintf(b, sizeof b, "VIBRATO says +-%.0f cents, measured +-%.0f", (double)want, (double)c); check(c > want * 0.75f && c < want * 1.35f, b);
    }
    for (int m : {2, 3}) { float g[2]; for (int k = 0; k < 2; ++k) { Rig r; for (int j = 0; j < 4; ++j) r.p.set(pp(j, kOn), 0); r.p.set(kFMode, (float)m); r.p.set(kFFreq, 1000); r.p.set(kFReso, 0); r.p.reset(); const float hz = k ? (m == 2 ? 8000.0f : 125.0f) : (m == 2 ? 100.0f : 9000.0f); g[k] = dbf(tone(play(r, 1.0f, sine(hz, 0.3f)), 20000, 20000, hz) / 0.3f); } std::snprintf(b, sizeof b, "filter %s 1 kHz: passes %+.1f dB, stops %+.1f dB three octaves away", m == 2 ? "low pass" : "high pass", (double)g[0], (double)g[1]); check(std::fabs(g[0]) < 1.5f && g[1] < -50, b); }
    for (int f : {0, 2})                                                    // aliasing: energy at frequencies no harmonic can reach
    {
        Rig r; r.only(0, f, f ? 50 : 80, 50, 60); const double hz = 2637.0; const auto o = play(r, 1.5f, sine(hz, 0.2f)); float worst = 0; for (int k = 3; k < 24; ++k) { double a = std::fmod(k * hz, (double)SR); if (k * hz < SR / 2) continue; if (a > SR / 2) a = SR - a; if (a < 60) continue; worst = std::max(worst, tone(o, 20000, 32768, a)); }
        const float fund = tone(o, 20000, 32768, hz); std::snprintf(b, sizeof b, "%s aliasing %.0f dB below the note", kN[0][f], (double)(dbf(fund) - dbf(worst))); check(dbf(fund) - dbf(worst) > (f ? 38 : 50), b);
    }
}
static void gestureTempo()
{
    Rig r; r.playing = false; r.run(0.1f); r.p.set(kGRec, 1); for (int i = 0; i <= 50; ++i) { r.p.set(pp(2, kPMix), (float)(i * 2)); r.run(0.02f); } r.p.set(kGRec, 0); r.run(0.05f);
    int wraps[2] = {}; for (int k = 0; k < 2; ++k) { r.bpm = k ? 240.0f : 120.0f; r.run(0.2f); float last = r.p.get(pp(2, kPMix)); for (int i = 0; i < 400; ++i) { r.run(0.02f); const float v = r.p.get(pp(2, kPMix)); if (v < last - 40) ++wraps[k]; last = v; } }
    char b[140]; std::snprintf(b, sizeof b, "a gesture follows the song: %d loops in 8 s at 120 BPM, %d at 240 BPM", wraps[0], wraps[1]); check(wraps[0] >= 6 && std::abs(wraps[1] - 2 * wraps[0]) <= 2, b);
}
static void presets()
{
    Rig r; float lo = 99, hi = -99; bool bad = false; double cpu = 0; std::string w;
    for (int i = 0; i < r.p.numPrograms(); ++i)
    {
        r.p.setProgram(i); r.p.reset(); r.run(0.5f); const Stat s = r.run(1.6f); const float d = dbf(s.rms()) - dbf(s.irms()); bad |= s.bad || s.pk > 1.0001f; cpu = std::max(cpu, s.ms / 16.0);
        lo = std::min(lo, d); hi = std::max(hi, d); std::printf("      %2d %-24s %+5.1f dB vs input  peak %5.1f  cpu %.2f%%\n", i, r.p.programName(i), (double)d, (double)dbf(s.pk), s.ms / 16.0);
    }
    char b[160]; std::snprintf(b, sizeof b, "%d presets, loudness %+.1f .. %+.1f dB, heaviest %.2f%% cpu", r.p.numPrograms(), (double)lo, (double)hi, cpu); check(!bad, b);
}
static void fuzz()
{
    Rng g; g.seed(12345); bool bad = false; float pk = 0;
    for (int run = 0; run < 14; ++run)
    {
        Rig r; const int blocks[6] = {32, 64, 96, 128, 512, 33};
        for (int k = 0; k < 220; ++k)
        {
            r.block = blocks[g.next() % 6]; r.playing = g.uni() > 0.3f; r.bpm = 40 + 200 * g.uni(); r.kind = g.uni() < 0.2f;
            for (int j = 0; j < 12; ++j) { const int i = (int)(g.next() % (uint32_t)r.p.numParams()); r.p.setNormalised(i, g.uni() < 0.3f ? (float)(g.next() & 1) : g.uni()); }
            if (g.uni() < 0.03f) r.p.setProgram((int)(g.next() % (uint32_t)r.p.numPrograms())), r.p.reset();
            const Stat s = r.run(0.03f); bad |= s.bad; if (r.p.getInt(kBypMode) == 1 || !r.p.getBool(kBypass)) pk = std::max(pk, s.pk);
        }
    }
    char b[120]; std::snprintf(b, sizeof b, "3000 random parameter storms: no bad numbers, highest peak %.2f", (double)pk); check(!bad && pk < 2.1f, b);
}
int main(int c, char** v)
{
    const std::string a = c > 1 ? v[1] : "all";
    for (int m = 0; m < 4; ++m) if (a == "all" || a == "fx" + std::to_string(m)) fx(m);
    if (a == "all" || a == "clicks") clicks();
    if (a == "all" || a == "features") { features(); gestureTempo(); }
    if (a == "all" || a == "silence") silence();
    if (a == "all" || a == "accuracy") accuracy();
    if (a == "all" || a == "presets") presets();
    if (a == "all" || a == "fuzz") fuzz();
    std::printf("%s: %d failure(s)\n", a.c_str(), fails); return fails != 0;
}
