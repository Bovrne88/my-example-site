#!/usr/bin/env python3
"""analyse.py <recording> <effect number 1-20> [--json out.json]
Finds the test sound in a recording, removes the wiring's level and delay, and measures every block.
Reads anything ffmpeg can read.   SPDX-License-Identifier: MIT"""
import json
import subprocess
import sys
import numpy as np
from scipy.signal import fftconvolve, find_peaks, hilbert, butter, sosfiltfilt
import plan
import probe

SR = plan.SR
BANDS = [63, 125, 250, 500, 1000, 2000, 4000, 8000, 14000]
dB = lambda x: 20 * np.log10(np.abs(x) + 1e-9)


def load(path):
    r = subprocess.run(["ffmpeg", "-v", "error", "-i", path, "-f", "f32le", "-ac", "2", "-ar", str(SR), "-"], capture_output=True)
    if r.returncode or not r.stdout:
        raise SystemExit("cannot read %s: %s" % (path, r.stderr.decode()[:300]))
    return np.frombuffer(r.stdout, "<f4").reshape(-1, 2).astype(np.float64)


def align(y, k):
    """Where the first (dry) block starts, how loud the wiring is, and how sure we are."""
    ref = probe.block(k); seg = probe.SEG[k]["sweep"]; a, n = int(seg[0] * SR), int(seg[1] * SR)
    s = ref[a:a + n]; m = y[: int(45 * SR)].mean(1)
    c = fftconvolve(m, s[::-1], "valid"); e = np.sqrt(np.maximum(fftconvolve(m ** 2, np.ones(n), "valid"), 1e-12) * (s @ s))
    q = c / e; i = int(np.argmax(np.abs(c) * (np.abs(q) > 0.5 * np.abs(q).max())))
    return i - a, c[i] / (s @ s), float(abs(q[i]))


def tone_track(x, f0):
    """Pitch in cents and level against time for a held tone, wherever it was shifted to."""
    w = np.hanning(x.size); X = np.abs(np.fft.rfft(x * w, 4 * x.size)); f = np.fft.rfftfreq(4 * x.size, 1 / SR)
    sel = (f > f0 * 0.42) & (f < f0 * 2.4); pk = f[sel][np.argmax(X[sel])]
    sos = butter(4, [max(20, pk * 0.62), min(20000, pk * 1.6)], "bandpass", fs=SR, output="sos"); z = hilbert(sosfiltfilt(sos, x))
    cut = int(0.12 * SR); a = np.abs(z)[cut:-cut]; ph = np.unwrap(np.angle(z))[cut:-cut]
    fr = np.gradient(ph) * SR / 2 / np.pi; h = np.hanning(442); h /= h.sum()
    fr = np.convolve(fr, h, "valid")[::44]; a = np.convolve(a, h, "valid")[::44]
    return 1200 * np.log2(np.maximum(fr, 1) / f0), a, SR / 44


def wobble(v, rate):
    """Size (half of peak to peak, ignoring outliers) and speed of a modulation."""
    v = v - np.polyval(np.polyfit(np.arange(v.size), v, 1), np.arange(v.size)) if v.size > 10 else v
    d = (np.percentile(v, 97) - np.percentile(v, 3)) / 2
    X = np.abs(np.fft.rfft(v * np.hanning(v.size), 8 * v.size)); f = np.fft.rfftfreq(8 * v.size, 1 / rate); s = (f > 0.25) & (f < 30)
    return float(d), float(f[s][np.argmax(X[s])])


def harmonics(x, f):
    n = int(int(x.size * f / SR) * SR / f); x = x[:n] * np.hanning(n); t = np.arange(n) / SR
    return [abs(np.sum(x * np.exp(-2j * np.pi * f * (h + 1) * t))) * 4 / n for h in range(8)]


def measure(y, k):
    """y: one block, stereo, wiring removed."""
    S, ref, r = probe.SEG[k], probe.block(k), {}
    cut = lambda name, pre=0.0, post=0.0, src=None: (y.mean(1) if src is None else src)[int((S[name][0] - pre) * SR):int((S[name][0] + S[name][1] + post) * SR)]
    L, R = y[:, 0], y[:, 1]
    r["music_db"] = float(dB(np.sqrt(np.mean(y[int(9.4 * SR):int(11 * SR)] ** 2))) - dB(np.sqrt(np.mean(ref[int(9.4 * SR):int(11 * SR)] ** 2))))
    m = slice(int(9.4 * SR), int(11 * SR)); r["stereo"] = float(np.corrcoef(L[m], R[m])[0, 1]) if L[m].std() > 1e-6 and R[m].std() > 1e-6 else 1.0
    # tone colour, from the sweep
    out, src = cut("sweep", 0, 0.45), cut("sweep", 0, 0.45, ref); N = out.size; f = np.fft.rfftfreq(N, 1 / SR); P, Q = np.abs(np.fft.rfft(out)) ** 2, np.abs(np.fft.rfft(src)) ** 2
    r["eq_db"] = [round(float(10 * np.log10(P[(f > b / 1.33) & (f < b * 1.33)].sum() / Q[(f > b / 1.33) & (f < b * 1.33)].sum() + 1e-9)), 1) for b in BANDS]
    if "steps" in S:                                                      # level in, level out, harmonics
        n = S["steps"][1] / len(probe.STEPS); g, thd, h2, h3 = [], [], [], []
        for i, d in enumerate(probe.STEPS):
            h = harmonics(y.mean(1)[int((S["steps"][0] + i * n + 0.06) * SR):int((S["steps"][0] + (i + 1) * n - 0.01) * SR)], probe.STEP_HZ)
            g.append(round(float(dB(h[0]) - d), 1)); thd.append(round(float(dB(np.sqrt(np.sum(np.square(h[1:])))) - dB(h[0])), 1)); h2.append(round(float(dB(h[1]) - dB(h[0])), 1)); h3.append(round(float(dB(h[2]) - dB(h[0])), 1))
        r.update(step_gain_db=g, step_thd_db=thd, step_h2_db=h2, step_h3_db=h3)
    c, a, rate = tone_track(cut("tone"), probe.TONE_HZ)
    r["pitch_cents"] = float(np.median(c)); r["pitch_wobble_cents"], r["pitch_rate_hz"] = wobble(c, rate)
    r["level_wobble_db"], r["level_rate_hz"] = wobble(dB(a), rate); r["tone_db"] = float(dB(np.sqrt(np.mean(a ** 2))) + 18)
    t0, t1 = S["click"]; e = np.abs(y[int((t0 - 0.03) * SR):int((t0 + t1 - 0.02) * SR)]).max(1); h = np.hanning(89); e = np.convolve(e, h / h.sum(), "same")
    p, _ = find_peaks(e, height=max(e.max() * 0.03, 2e-4), distance=int(0.004 * SR)); p = p[np.argsort(-e[p])][:8]; p.sort()
    r["echoes"] = [(round(float(i / SR - 0.03) * 1000, 1), round(float(dB(e[i]) - dB(np.convolve(np.r_[np.zeros(200), np.full(12, 0.45), np.zeros(200)], h / h.sum(), "same").max())), 1)) for i in p]
    if "decay" in S:
        x = y[int((S["decay"][0] + 0.02) * SR):int((S["decay"][0] + S["decay"][1]) * SR)]; w = int(0.02 * SR); e = np.array([10 * np.log10(np.mean(x[i:i + w] ** 2) + 1e-12) for i in range(0, len(x) - w, w)])
        fl = np.percentile(e, 5) + 3; j = np.argmax(e < fl) if np.any(e < fl) else e.size; j = min(max(j, 5), e.size); q = np.polyfit(np.arange(j) * 0.02, e[:j], 1)
        r["decay_s"] = float(min(99, 60 / max(1e-3, -q[0]))); r["decay_start_db"] = float(q[1] + 20)
    r["floor_db"] = float(min(10 * np.log10(np.mean(y[i:i + 2205] ** 2) + 1e-12) for i in range(int(11.0 * SR), int(11.35 * SR), 1102)))
    return r


def analyse(y, num):
    mod, slot, pedal, ours = plan.EFFECTS[num - 1]; k = plan.kind(mod); at, gain, sure = align(y, k); n = int(plan.BLOCK * SR); out = []
    for b in range(plan.NB):
        x = y[max(0, at + b * n):at + (b + 1) * n]
        if len(x) < n * 0.95:
            break
        out.append(dict(row=(None if b == 0 else plan.settings(mod, slot)[b - 1]), **measure(np.pad(x, ((0, n - len(x)), (0, 0))) / gain, k)))
    return dict(effect=pedal, ours=ours, starts_at_s=at / SR, wiring_gain_db=float(dB(gain)), confidence=sure, clipped=int(np.sum(np.abs(y) > 0.999)), blocks=out)


def show(a):
    print("%s: starts at %.3f s, wiring %+.1f dB, match %.2f, clipped samples %d, blocks %d" % (a["effect"], a["starts_at_s"], a["wiring_gain_db"], a["confidence"], a["clipped"], len(a["blocks"])))
    for b in a["blocks"]:
        r = b["row"]; print(" %-15s" % ("dry" if r is None else "%3d %3d %3d" % tuple(r[:3])), "music %+5.1f" % b["music_db"], "eq", " ".join("%+3.0f" % v for v in b["eq_db"]), "| pitch %+6.0f ±%.0f @%.1fHz" % (b["pitch_cents"], b["pitch_wobble_cents"], b["pitch_rate_hz"]), "level ±%.1f @%.1fHz" % (b["level_wobble_db"], b["level_rate_hz"]),
              "| thd " + " ".join("%.0f" % v for v in b["step_thd_db"]) if "step_thd_db" in b else "", "| T60 %.1f" % b["decay_s"] if "decay_s" in b else "", "| echo", " ".join("%.0f(%.0f)" % e for e in b["echoes"][:4]), "| floor %.0f" % b["floor_db"])


if __name__ == "__main__":
    A = analyse(load(sys.argv[1]), int(sys.argv[2])); show(A)
    if "--json" in sys.argv:
        json.dump(A, open(sys.argv[sys.argv.index("--json") + 1], "w"), indent=1)
