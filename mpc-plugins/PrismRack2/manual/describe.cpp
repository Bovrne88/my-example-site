// describe.cpp - prints what the MPC shows for a set of knob positions, and how loud the result is.
// SPDX-License-Identifier: MIT
#define main test_main
#include "../tests/test_all.cpp"
#undef main
int main()
{
    int m, f, sync; float a, t, d, x;
    while (std::scanf("%d %d %f %f %f %f %d", &m, &f, &a, &t, &d, &x, &sync) == 7)
    {
        Rig r; r.p.set(kSync, (float)sync); r.only(m, f, a, t, d, x); r.run(0.6f); const Stat s = r.run(3.0f); std::string o;
        for (int k : {kAmt, kMain, kDrift, kPMix}) { std::string v; r.p.formatValue(pp(m, k), r.p.get(pp(m, k)), v); o += v + "|"; }
        std::printf("%s%.1f|%.1f\n", o.c_str(), (double)(dbf(s.rms()) - dbf(s.irms())), (double)dbf(s.pk));
    }
}
