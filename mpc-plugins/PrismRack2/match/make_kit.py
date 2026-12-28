#!/usr/bin/env python3
"""make_kit.py <folder> - writes the two test sounds and 20 MIDI files.   SPDX-License-Identifier: MIT"""
import os
import struct
import sys
import wave
import numpy as np
import plan
import probe


def write_wav(path, x):
    d = np.random.RandomState(1).triangular(-1, 0, 1, x.size)
    with wave.open(path, "wb") as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(plan.SR)
        w.writeframes(np.clip(np.round(x * 32767 + d * (x != 0)), -32768, 32767).astype("<i2").tobytes())


def vlq(n):
    b = [n & 127]
    while n > 127:
        n >>= 7; b.insert(0, n & 127 | 128)
    return bytes(b)


def write_midi(path, name, events, bars):
    """events: (seconds, controller, value) on channel 1, 120 BPM, 480 ticks a beat."""
    t = b"\x00\xff\x03" + vlq(len(name)) + name.encode() + b"\x00\xff\x51\x03\x07\xa1\x20" + b"\x00\xff\x58\x04\x04\x02\x18\x08"
    last = 0
    for s, c, v in sorted(events, key=lambda e: e[0]):
        k = int(round(s * 960)); t += vlq(k - last) + bytes((0xB0, c, v)); last = k
    t += vlq(bars * 1920 - last) + b"\xff\x2f\x00"
    open(path, "wb").write(b"MThd" + struct.pack(">IHHH", 6, 0, 1, 480) + b"MTrk" + struct.pack(">I", len(t)) + t)


def main():
    out = sys.argv[1]; os.makedirs(out, exist_ok=True)
    for k in "AB":
        write_wav(os.path.join(out, "TEST SOUND %s.wav" % k), probe.clip(k))
    bars = int((plan.LEAD + plan.NB * plan.BLOCK) / 2) + 1
    for n, (m, s, pedal, _) in enumerate(plan.EFFECTS, 1):
        ev = [(0.25 + 0.01 * i, c, v) for i, (c, v) in enumerate(plan.NEUTRAL + plan.controls(m, s, None))]
        for b, row in enumerate(plan.settings(m, s), 1):
            at = plan.LEAD + b * plan.BLOCK - plan.SETTLE
            ev += [(at + 0.01 * i, c, v) for i, (c, v) in enumerate(plan.controls(m, s, row))]
        write_midi(os.path.join(out, "%02d %s - sound %s.mid" % (n, pedal, plan.kind(m))), pedal, ev, bars)
    print("kit:", len(os.listdir(out)), "files,", bars, "bars")


if __name__ == "__main__":
    main()
