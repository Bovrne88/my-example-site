// render.cpp - plays a test sound through Prism Rack 2 with the settings the pedal gets.
//   render <module 0-3> <slot 0-4> <in.f32 mono> <out.f32 stereo> < rows    (rows: amount main behaviour style, 0..127; -1 = off)
// SPDX-License-Identifier: MIT
#include "PrismRack2.cpp"
#include <cstdlib>
int main(int argc, char** argv)
{
    if (argc < 5) return 2;
    const int m = std::atoi(argv[1]), s = std::atoi(argv[2]); std::vector<float> x; { FILE* f = fopen(argv[3], "rb"); if (!f) return 2; float b[4096]; size_t n; while ((n = fread(b, 4, 4096, f)) > 0) x.insert(x.end(), b, b + n); fclose(f); }
    std::vector<std::vector<float>> rows; { float a, b, c, d; while (std::scanf("%f %f %f %f", &a, &b, &c, &d) == 4) rows.push_back({a, b, c, d}); }
    PrismRack2 p; p.prepare(44100, 512); const auto pc = [](float v) { return v * 100.0f / 127.0f; };
    for (int k = 0; k < 4; ++k) p.set(pp(k, kOn), 0);
    p.set(pp(m, kFx), (float)s); p.set(pp(m, kPMix), m == 2 ? 50.0f : 100.0f); p.reset();
    FILE* o = fopen(argv[4], "wb"); size_t next = 0; float L[64], R[64], *io[2] = {L, R};
    for (size_t t = 0; t + 64 <= x.size(); t += 64)
    {
        if (next < rows.size() && (double)t / 44100.0 >= (next ? 4.0 + 12.0 * (double)next - 0.6 : 0.25))
        {
            const auto& r = rows[next++]; p.set(pp(m, kOn), r[0] >= 0);
            if (r[0] >= 0) { p.set(pp(m, kAmt), pc(r[0])); if (m < 3) { p.set(pp(m, kMain), pc(r[1])); p.set(pp(m, kDrift), pc(r[2])); } else if (s == 0) p.set(pp(m, kMain), r[3] < 43 ? 10.0f : (r[3] < 88 ? 50.0f : 95.0f)); }
        }
        for (int i = 0; i < 64; ++i) L[i] = R[i] = x[t + (size_t)i];
        mpc::ProcessContext c; c.inputs = io; c.outputs = io; c.numInputs = c.numOutputs = 2; c.numFrames = 64; c.sampleRate = 44100; c.transport.valid = c.transport.tempoValid = true; c.transport.bpm = 120; p.process(c);
        for (int i = 0; i < 64; ++i) { fwrite(L + i, 4, 1, o); fwrite(R + i, 4, 1, o); }
    }
    fclose(o); return 0;
}
