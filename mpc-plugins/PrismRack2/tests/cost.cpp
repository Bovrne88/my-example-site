// cost.cpp - how much work each effect is, counted in instructions per stereo sample, so the
// answer does not depend on what else the computer is doing.   SPDX-License-Identifier: MIT
//   sh tests/cost.sh <sdk>
#define main test_main
#include "test_all.cpp"
#undef main
#include <valgrind/callgrind.h>
static void count(Rig& r, const char* name, int n = 8192)
{
    std::vector<float> L(128), R(128); float* io[2] = {L.data(), R.data()}; CALLGRIND_ZERO_STATS;
    for (int t = 0; t < n; t += 128)
    {
        for (int i = 0; i < 128; ++i) r.s.next(L[(size_t)i], R[(size_t)i]);
        mpc::ProcessContext c; c.inputs = io; c.outputs = io; c.numInputs = c.numOutputs = 2; c.numFrames = 128; c.sampleRate = SR; c.transport.valid = c.transport.tempoValid = c.transport.ppqValid = true; c.transport.playing = true; c.transport.bpm = 120; c.transport.ppqPos = r.clock / SR * 2.0; r.clock += 128;
        CALLGRIND_TOGGLE_COLLECT; r.p.process(c); CALLGRIND_TOGGLE_COLLECT;
    }
    CALLGRIND_DUMP_STATS_AT(name);
}
int main(int argc, char** argv)
{
    const std::string a = argc > 1 ? argv[1] : "0";
    if (a == "chain") { Rig r; for (int m = 0; m < 4; ++m) r.p.set(pp(m, kOn), 0); r.p.reset(); count(r, "all off"); }
    if (a == "chain") { const int f[3][4] = {{0, 1, 1, 2}, {0, 0, 0, 4}, {0, 0, 2, 0}}; for (auto& c : f) { Rig r; std::string n; for (int m = 0; m < 4; ++m) { r.p.set(pp(m, kOn), 1); r.p.set(pp(m, kFx), (float)c[m]); r.p.set(pp(m, kPMix), 60); n += std::string(m ? "+" : "") + kN[m][c[m]]; } r.p.set(kFMode, 2); r.p.reset(); r.run(0.05f); count(r, n.c_str()); } }
    else { const int m = std::atoi(a.c_str()); for (int f = 0; f < 5; ++f) { Rig r; r.only(m, f, 60, 50, 50, 60); r.run(0.05f); count(r, kN[m][f]); } }
    return 0;
}
