// presets.inc - Prism Rack 2 factory presets.  SPDX-License-Identifier: MIT
//
// P(pedal, effect, amount, main, drift, mix) switches a pedal on.
//   EMBER 0: 0 Drive 1 Silk 2 Fuzz 3 Wail 4 Swell            main = Tilt (50 flat), drift = Sens
//   SWAY  1: 0 Double 1 Vibrato 2 Phaser 3 Tremolo 4 Pitch   main = Rate (Pitch: 0 -12, 50 unison, 100 +12 semitones)
//   HALO  2: 0 Bucket 1 Tape 2 Hall 3 Layers 4 Reverse       main = Time (Hall: 0 chamber .. 100 cloud, Reverse: speed); Mix 50 = full dry + full wet
//   GRAIN 3: 0 Filter 1 Press 2 Fourtrack 3 Faulty 4 Static  main = Tone (Filter: 50 = tilt style)
// Orders: 0 ABCD  1 ABDC  6 BACD  12 CABD  14 CBAD  16 CDAB  18 DABC  19 DACB
#define P(m, f, a, t, d, x) V{pp(m, kFx), f}, V{pp(m, kAmt), a}, V{pp(m, kMain), t}, V{pp(m, kDrift), d}, V{pp(m, kPMix), x}, V{pp(m, kOn), 1}
#define S(i, v) V{i, v}
void PrismRack2::presets()
{
    preset("INIT Four Pedals", {P(0, 0, 24, 50, 50, 100), P(1, 1, 22, 40, 25, 100), P(2, 1, 38, 66, 25, 26), P(3, 2, 28, 72, 25, 100)});
    preset("INIT Clean Rack", {});
    preset("DRM Glue And Air", {P(0, 1, 40, 56, 50, 100), P(3, 1, 34, 52, 10, 60)});
    preset("DRM Tape Smash", {P(0, 0, 46, 46, 60, 100), P(3, 2, 62, 58, 20, 100), S(kOrder, 0)});
    preset("DRM Dust Break", {P(0, 1, 60, 42, 60, 100), P(2, 2, 17, 18, 10, 50), P(3, 2, 50, 48, 30, 100), S(kOrder, 0)});
    preset("DRM Crushed Room", {P(2, 2, 41, 33, 10, 50), P(3, 1, 88, 46, 30, 80), S(kOrder, 0)});
    preset("DRM Faulty Beat", {P(0, 0, 30, 52, 50, 100), P(3, 3, 48, 80, 45, 100)});
    preset("DRM Radio Kit", {P(0, 0, 40, 50, 60, 100), P(3, 4, 45, 55, 20, 100)});
    preset("DRM Dub Throw", {P(2, 0, 62, 54, 20, 34), P(3, 0, 62, 50, 10, 100), S(kSync, 1), S(kOrder, 0)});
    preset("DRM Reverse Ghost", {P(2, 4, 34, 50, 10, 50), S(kSync, 1)});
    preset("DRM Fuzz Bus", {P(0, 2, 40, 46, 70, 55), P(3, 1, 40, 50, 10, 100)});
    preset("SYN Seasick Keys", {P(0, 1, 35, 52, 50, 100), P(1, 1, 45, 38, 60, 100), P(3, 2, 45, 60, 65, 100)});
    preset("SYN Wide Stack", {P(1, 0, 75, 44, 35, 100), P(2, 2, 28, 42, 30, 50)});
    preset("SYN Slow Phase", {P(1, 2, 62, 18, 20, 100), P(2, 1, 42, 70, 30, 28)});
    preset("SYN Octave Glass", {P(1, 4, 100, 100, 15, 45), P(2, 2, 46, 70, 45, 50)});
    preset("SYN Fifth Ladder", {P(1, 4, 100, 79, 10, 60), P(2, 0, 48, 55, 20, 30), S(kSync, 1)});
    preset("SYN Pulse Chop", {P(1, 3, 88, 78, 5, 100), P(2, 1, 40, 50, 15, 26), S(kSync, 1)});
    preset("SYN Swell Choir", {P(0, 4, 62, 48, 60, 100), P(1, 0, 65, 39, 40, 100), P(2, 2, 50, 83, 50, 50)});
    preset("SYN Layer Garden", {P(0, 1, 30, 54, 50, 100), P(2, 3, 62, 70, 45, 50), P(3, 2, 25, 70, 30, 100)});
    preset("BAS Warm Box", {P(0, 1, 55, 45, 55, 100), P(3, 1, 28, 48, 5, 70)});
    preset("BAS Growl", {P(0, 0, 58, 44, 60, 80), P(3, 0, 42, 50, 0, 100)});
    preset("BAS Octave Fuzz", {P(0, 2, 82, 40, 70, 70), P(1, 4, 100, 0, 0, 40), S(kOrder, 6)});
    preset("BAS Wail Lead", {P(0, 3, 64, 52, 60, 70)});
    preset("GTR Edge", {P(0, 0, 34, 54, 55, 100), P(2, 2, 24, 36, 20, 50), S(kInputCal, 0)});
    preset("GTR Stacked Drive", {P(0, 0, 72, 52, 60, 100), P(2, 1, 28, 62, 20, 20), S(kInputCal, 0)});
    preset("GTR Dying Battery", {P(0, 2, 60, 50, 8, 100), P(2, 0, 30, 45, 25, 18), S(kInputCal, 0)});
    preset("GTR Surf Wobble", {P(1, 3, 42, 62, 15, 100), P(2, 2, 38, 46, 20, 50), S(kInputCal, 0)});
    preset("GTR Tape Slap", {P(0, 0, 22, 56, 50, 100), P(2, 1, 14, 40, 20, 34), S(kInputCal, 0)});
    preset("GTR Bow", {P(0, 4, 48, 52, 65, 100), P(2, 0, 55, 72, 30, 42), S(kInputCal, 0)});
    preset("VOX Double Take", {P(0, 1, 32, 56, 50, 100), P(1, 0, 39, 27, 25, 100), P(2, 2, 20, 36, 15, 50)});
    preset("VOX Phone Call", {P(0, 0, 40, 50, 60, 100), P(3, 4, 30, 42, 5, 100)});
    preset("VOX Tape Throw", {P(2, 1, 58, 72, 25, 28), P(3, 2, 22, 70, 20, 100), S(kSync, 1)});
    preset("VOX Haunted", {P(1, 4, 100, 0, 25, 38), P(2, 4, 44, 0, 45, 50)});
    preset("MIX Silk Bus", {P(0, 1, 26, 53, 45, 70), S(kInputCal, 3), S(kOutput, 6)});
    preset("MIX Fourtrack Bounce", {P(3, 2, 34, 82, 22, 100), S(kInputCal, 3), S(kOutput, 8)});
    preset("MIX Low Pass Drop", {S(kFMode, 2), S(kFFreq, 700), S(kFReso, 45), S(kInputCal, 3), S(kOutput, 8)});
    preset("MIX High Pass Build", {P(2, 0, 45, 62, 10, 20), S(kFMode, 3), S(kFFreq, 480), S(kFReso, 40), S(kSync, 1), S(kInputCal, 3), S(kOutput, 8)});
    preset("LOFI Thrift Store", {P(0, 1, 45, 44, 55, 100), P(3, 2, 74, 40, 55, 100)});
    preset("LOFI Dead Motor", {P(1, 1, 30, 22, 80, 100), P(3, 3, 62, 55, 80, 100)});
    preset("LOFI Night Station", {P(2, 2, 34, 52, 30, 50), P(3, 4, 62, 48, 40, 100), S(kOrder, 0)});
    preset("LOFI Pressed Loop", {P(0, 0, 36, 44, 55, 100), P(3, 1, 92, 40, 60, 100)});
    preset("AMB Endless Cloud", {P(1, 0, 60, 37, 40, 100), P(2, 2, 51, 100, 60, 50)});
    preset("AMB Bucket Cloud", {P(0, 4, 45, 48, 60, 100), P(2, 0, 86, 78, 55, 55), P(3, 2, 30, 60, 45, 100)});
    preset("AMB Backwards Sky", {P(1, 1, 24, 30, 50, 100), P(2, 4, 57, 100, 55, 50)});
    preset("AMB Layered Dust", {P(2, 3, 84, 80, 80, 58), P(3, 2, 48, 55, 50, 100)});
    preset("GLT Stuck Machine", {P(2, 3, 50, 38, 90, 60), P(3, 3, 88, 78, 70, 100), S(kSync, 1)});
    preset("GLT Lost Signal", {P(0, 2, 45, 52, 40, 60), P(3, 4, 90, 58, 75, 100)});
    preset("GLT Howl Round", {P(0, 3, 92, 50, 70, 80), P(2, 1, 60, 48, 60, 36)});
    preset("PRF Freeze Pad", {P(1, 0, 55, 34, 35, 100), P(2, 2, 47, 80, 45, 50), S(kCapMode, 1), S(kCapFade, 350), S(kCapPoint, 1)});
    preset("PRF Bar Looper", {P(0, 1, 30, 52, 50, 100), S(kCapLen, 3), S(kCapFade, 12), S(kSync, 1)});
    preset("PRF Fading Echo Loop", {P(2, 1, 40, 60, 20, 24), S(kCapLen, 2), S(kCapDecay, 28), S(kCapLive, 60), S(kSync, 1)});
    preset("PRF Filter Hands", {P(0, 0, 26, 50, 50, 100), S(kFMode, 2), S(kFFreq, 2500), S(kFReso, 55), S(kGSync, 1)});
}
#undef P
#undef S
