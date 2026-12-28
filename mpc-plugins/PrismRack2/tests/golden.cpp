// golden.cpp - records every effect and a few full chains, or compares against an earlier recording.
// Use it before and after an optimisation: the sound must not move.   SPDX-License-Identifier: MIT
//   golden save <file> | golden compare <file>
#define main test_main
#include "test_all.cpp"
#undef main
int main(int argc, char** argv)
{
    if (argc < 3) return 2;
    const bool save = std::string(argv[1]) == "save"; FILE* f = fopen(argv[2], save ? "wb" : "rb"); if (!f) return 2; int bad = 0;
    auto one = [&](const char* name, Rig& r)
    {
        std::vector<float> o, g; r.rec = &o; r.run(1.2f);
        if (save) { fwrite(o.data(), 4, o.size(), f); return; }
        g.resize(o.size()); if (fread(g.data(), 4, g.size(), f) != g.size()) { std::printf("short file\n"); ++bad; return; }
        double d = 0, s = 0; for (size_t i = 0; i < o.size(); ++i) { d += sq((double)o[i] - g[i]); s += sq((double)g[i]); }
        const double e = 10 * std::log10((d + 1e-20) / (s + 1e-12)); if (e > -50) { ++bad; std::printf("moved %6.1f dB  %s\n", e, name); }
    };
    for (int m = 0; m < 4; ++m) for (int k = 0; k < 5; ++k) for (float a : {30.0f, 75.0f}) { Rig r; r.only(m, k, a, 40, 45, 65); one(kN[m][k], r); }
    for (int i : {1, 7, 19, 33, 44, 51}) { Rig r; r.p.setProgram(i); r.p.reset(); one(r.p.programName(i), r); }
    fclose(f); if (!save) std::printf("%d of 46 recordings moved\n", bad); return bad != 0;
}
