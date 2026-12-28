"""probe.py - the test sound: 12 s, made to answer specific questions about an effect.
A (most effects): click, sweep, stepped tone, held tone, noise burst, music.
B (movement):     click, short sweep, long held tone, music.   SPDX-License-Identifier: MIT"""
import numpy as np
from plan import BLOCK, LEAD, NB, SR

# name: (start, length) in seconds inside a block
SEG = {"A": dict(click=(0.05, 0.95), sweep=(1.0, 2.0), steps=(3.6, 1.5), tone=(5.3, 2.2), noise=(7.6, 0.25), decay=(7.85, 1.5), music=(9.4, 1.6)),
       "B": dict(click=(0.05, 0.45), sweep=(0.5, 1.5), tone=(2.2, 7.0), music=(9.4, 1.6))}
STEPS = (-36, -30, -24, -18, -12)
F0, F1, STEP_HZ, TONE_HZ = 30.0, 18000.0, 220.0, 440.0


def fade(x, ms=5.0):
    n = int(ms * SR / 1000)
    w = 0.5 - 0.5 * np.cos(np.pi * np.arange(n) / n)
    x = x.copy(); x[:n] *= w; x[-n:] *= w[::-1]
    return x


def db(d):
    return 10 ** (d / 20)


def sweep(sec):
    t = np.arange(int(sec * SR)) / SR; k = np.log(F1 / F0)
    return np.sin(2 * np.pi * F0 * sec / k * (np.exp(t * k / sec) - 1))


def music(sec):
    n = int(sec * SR); out = np.zeros(n); rng = np.random.RandomState(7)
    for i, f in enumerate((110.0, 164.8, 220.0, 277.2)):         # plucked chord (Karplus-Strong), then a stab
        for at, g in ((0.02 * i, 0.20), (0.80 + 0.004 * i, 0.16)):
            p = int(round(SR / f)); b = rng.uniform(-1, 1, p); b = (b + np.roll(b, 1)) / 2
            m = n - int(at * SR); y = np.zeros(m); y[:p] = b
            for k in range(p, m, p):
                e = min(k + p, m); prev = y[k - p:k]; y[k:e] = (0.996 * 0.5 * (prev + np.roll(prev, 1)))[:e - k]
            out[-m:] += g * y
    t = np.arange(int(0.25 * SR)) / SR
    kick = np.sin(2 * np.pi * (52 * t + 12 * (1 - np.exp(-t * 34)) / 3.4)) * np.exp(-t * 14)
    snare = rng.uniform(-1, 1, t.size) * np.exp(-t * 22)
    for at, d, g in ((0.4, kick, 0.34), (1.2, snare, 0.20)):
        i = int(at * SR); out[i:i + t.size] += g * d
    return fade(out)


def block(k):
    x = np.zeros(int(BLOCK * SR)); s = SEG[k]
    put = lambda at, y: x.__setitem__(slice(int(at * SR), int(at * SR) + len(y)), x[int(at * SR):int(at * SR) + len(y)] + y)
    put(s["click"][0], np.full(12, 0.45))
    put(s["sweep"][0], fade(sweep(s["sweep"][1]), 12) * db(-18))
    if "steps" in s:
        n = s["steps"][1] / len(STEPS)
        for i, d in enumerate(STEPS):
            put(s["steps"][0] + i * n, fade(np.sin(2 * np.pi * STEP_HZ * np.arange(int(n * SR)) / SR)) * db(d))
    put(s["tone"][0], fade(np.sin(2 * np.pi * TONE_HZ * np.arange(int(s["tone"][1] * SR)) / SR)) * db(-18))
    if "noise" in s:
        put(s["noise"][0], fade(np.random.RandomState(3).normal(0, 1, int(s["noise"][1] * SR)), 2) * db(-20))
    put(s["music"][0], music(s["music"][1]))
    return np.clip(x, -0.9, 0.9)


def clip(k):
    return np.concatenate([np.zeros(int(LEAD * SR))] + [block(k)] * NB + [np.zeros(SR)])
