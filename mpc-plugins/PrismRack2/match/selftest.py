#!/usr/bin/env python3
"""selftest.py <sdk> <folder> <effect numbers...> - runs the plugin through the test as if it were the pedal, with a
delay, a level change, noise and hum added, and leaves WAV files the analyser can read.   SPDX-License-Identifier: MIT"""
import os
import subprocess
import sys
import wave
import numpy as np
import plan
import probe


def render(exe, num, tmp):
    m, s, _, _ = plan.EFFECTS[num - 1]; k = plan.kind(m); inp, out = "%s/in%s%d.f32" % (tmp, k, num), "%s/o%d.f32" % (tmp, num); probe.clip(k).astype("<f4").tofile(inp)
    rows = "-1 0 0 0\n" + "\n".join("%d %d %d %d" % r for r in plan.settings(m, s)) + "\n"
    subprocess.run([exe, str(m), str(s), inp, out], input=rows.encode(), check=True); os.remove(inp)
    y = np.fromfile(out, "<f4").reshape(-1, 2).astype(np.float64); os.remove(out); return y


def disguise(y, seed=5):
    r = np.random.RandomState(seed); lag = 1873; t = np.arange(len(y) + lag) / plan.SR
    z = np.vstack([np.zeros((lag, 2)), y]) * 10 ** (-7.3 / 20)
    return z + r.normal(0, 10 ** (-78 / 20), z.shape) + 10 ** (-80 / 20) * np.sin(2 * np.pi * 60 * t)[:, None]


def save(path, y):
    with wave.open(path, "wb") as w:
        w.setnchannels(2); w.setsampwidth(2); w.setframerate(plan.SR); w.writeframes(np.clip(np.round(y * 32767), -32768, 32767).astype("<i2").tobytes())


if __name__ == "__main__":
    sdk, tmp, here = sys.argv[1], sys.argv[2], os.path.dirname(os.path.abspath(__file__)); os.makedirs(tmp, exist_ok=True); exe = tmp + "/render"
    subprocess.run(["clang++", "-std=c++17", "-O2", "-I" + sdk + "/framework", "-I" + here + "/../src", here + "/render.cpp", "-o", exe], check=True)
    for n in map(int, sys.argv[3:]):
        save("%s/%02d.wav" % (tmp, n), disguise(render(exe, n, tmp)))
