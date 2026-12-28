"""plan.py - what the pedal is asked to do, shared by the kit, the analyser and the plugin renderer.

Every recording is 12 blocks of 12 s after a 4 s count-in, at 120 BPM:
block 0 has every module off (level, delay and noise of the wiring), blocks 1-11 step through settings.
The controller numbers are the ones printed in the pedal's manual, firmware 1.04.
SPDX-License-Identifier: MIT
"""
SR, LEAD, BLOCK, SETTLE, NB = 44100, 4.0, 12.0, 0.6, 12     # settings change SETTLE seconds before a block starts
CC = dict(tilt=64, amt0=65, rate=66, amt1=67, time=68, amt2=69, mix=70, amt3=71, sens=72, vol0=73, drift1=74, vol1=75, drift2=76, vol2=77, out=78, vol3=79)
MODULES = ["character", "movement", "diffusion", "texture"]
OFF = 119
EFFECTS = [  # module, slot, pedal's name in the manual, our name
    (0, 0, "DRIVE", "Drive"), (0, 1, "SWEETEN", "Silk"), (0, 2, "FUZZ", "Fuzz"), (0, 3, "HOWL", "Wail"), (0, 4, "SWELL", "Swell"),
    (1, 0, "DOUBLER", "Double"), (1, 1, "VIBRATO", "Vibrato"), (1, 2, "PHASER", "Phaser"), (1, 3, "TREMOLO", "Tremolo"), (1, 4, "PITCH", "Pitch"),
    (2, 0, "CASCADE", "Bucket"), (2, 1, "REELS", "Tape"), (2, 2, "SPACE", "Hall"), (2, 3, "COLLAGE", "Layers"), (2, 4, "REVERSE", "Reverse"),
    (3, 0, "FILTER", "Filter"), (3, 1, "SQUASH", "Press"), (3, 2, "CASSETTE", "Fourtrack"), (3, 3, "BROKEN", "Faulty"), (3, 4, "INTERFERENCE", "Static")]
TILT, LOW, HIGH = 64, 20, 110                                 # filter style values


def settings(module, slot):
    """11 rows of (amount, main, behaviour, filter style). Values 0..127, 64 is the middle."""
    T = TILT
    if module == 0:
        return [(0, 64, 64, T), (32, 64, 64, T), (64, 64, 64, T), (96, 64, 64, T), (127, 64, 64, T), (64, 0, 64, T), (64, 32, 64, T), (64, 96, 64, T), (64, 127, 64, T), (64, 64, 0, T), (64, 64, 127, T)]
    if module == 1:
        if slot == 4:    # Pitch: Rate is the interval, Amount the blend
            return [(127, 0, 0, T), (127, 32, 0, T), (127, 64, 0, T), (127, 85, 0, T), (127, 96, 0, T), (127, 127, 0, T), (64, 127, 0, T), (32, 127, 0, T), (127, 64, 64, T), (127, 64, 127, T), (127, 127, 127, T)]
        return [(0, 64, 0, T), (32, 64, 0, T), (64, 64, 0, T), (96, 64, 0, T), (127, 64, 0, T), (64, 0, 0, T), (64, 32, 0, T), (64, 96, 0, T), (64, 127, 0, T), (64, 64, 64, T), (64, 64, 127, T)]
    if module == 2:
        if slot in (2, 4):  # Space, Reverse: Amount is dry to wet
            return [(127, 0, 0, T), (127, 32, 0, T), (127, 48, 0, T), (127, 64, 0, T), (127, 80, 0, T), (127, 96, 0, T), (127, 127, 0, T), (32, 64, 0, T), (64, 64, 0, T), (127, 64, 64, T), (127, 64, 127, T)]
        return [(0, 64, 0, T), (32, 64, 0, T), (64, 64, 0, T), (96, 64, 0, T), (64, 0, 0, T), (64, 32, 0, T), (64, 96, 0, T), (64, 127, 0, T), (64, 64, 64, T), (64, 64, 127, T), (120, 64, 0, T)]
    if slot == 0:
        return [(0, 0, 0, T), (32, 0, 0, T), (64, 0, 0, T), (96, 0, 0, T), (127, 0, 0, T), (32, 0, 0, LOW), (64, 0, 0, LOW), (96, 0, 0, LOW), (32, 0, 0, HIGH), (64, 0, 0, HIGH), (96, 0, 0, HIGH)]
    return [(a, 0, 0, T) for a in (0, 13, 26, 38, 51, 64, 76, 89, 102, 115, 127)]


def controls(module, slot, row):
    """The controller messages that put the pedal in one state. row None = every module off."""
    m = [(16 + k, OFF) for k in range(4) if row is None or k != module]
    if row is not None:
        a, main, beh, style = row
        m += [(16 + module, 22 * slot + 10), (103 + module, 127), (CC["amt%d" % module], a), (84, style)]
        if module < 3:
            m += [(CC[("tilt", "rate", "time")[module]], main), (CC[("sens", "drift1", "drift2")[module]], beh)]
    return m


# Everything neutral: Mix fully wet, volumes and output in the middle, line-level headroom, not bypassed
NEUTRAL = [(91, 127), (CC["mix"], 127), (CC["out"], 64)] + [(CC["vol%d" % k], 64) for k in range(4)] + [(CC["tilt"], 64), (CC["sens"], 64), (CC["rate"], 64), (CC["time"], 64), (CC["drift1"], 0), (CC["drift2"], 0), (94, 80)]


def kind(module):
    return "B" if module == 1 else "A"
