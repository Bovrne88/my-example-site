"""render_units.py - the PERFORM and SETUP pages: four rack modules each.
SPDX-License-Identifier: MIT"""
import math
import os

import layout as L
import render_scene as R


def unit_print(page, i, ink):
    title, slots = L.UNITS[page][i]
    im, d = R.new_print(L.UNIT_W, L.UNIT_H)
    R.ptext(d, (144, 21), title, "saira-condensed", 23, ink, track=2.2)
    for k, (kind, _, cap) in enumerate(slots):
        y = L.SLOT_Y[k]
        if kind == "knob":
            R.ptext(d, (L.SK_CAP[0], y + L.SK_CAP[1]), cap, "barlow-condensed", 24, ink, "lm", track=1.2)
            R.tick_ring(d, L.SK_C[0], y + L.SK_C[1], L.KNOB_S_D / 2 + 3, L.KNOB_S_D / 2 + 7, ink, w=1.6)
        else:
            R.ptext(d, (144, y + L.ST_CAP[1]), cap, "barlow-condensed", 24, ink, track=1.2)
        if k:
            d.line((14 * R.PS, y * R.PS, 274 * R.PS, y * R.PS), fill=ink + (90,), width=int(1.2 * R.PS))
    f = os.path.join(R.TMP, "unit_%s_%d_%02x%02x%02x.png" % ((page, i) + ink))
    R.flood(im, ink).save(f)
    return f


def symbol_print(sym, d_px):
    im, d = R.new_print(d_px, d_px)
    c, a, w = d_px / 2, d_px * 0.17, 4.2
    ink = (238, 238, 236)
    P = R.PS
    if sym in "-+":
        d.rounded_rectangle(((c - a) * P, (c - w / 2) * P, (c + a) * P, (c + w / 2) * P), P, fill=ink + (255,))
    if sym == "+":
        d.rounded_rectangle(((c - w / 2) * P, (c - a) * P, (c + w / 2) * P, (c + a) * P), P, fill=ink + (255,))
    if sym == "x":
        for s in (-1, 1):
            d.line(((c - a) * P, (c - s * a) * P, (c + a) * P, (c + s * a) * P), fill=ink + (255,), width=int(w * P))
    f = os.path.join(R.TMP, "sym_%s_%d.png" % ({"-": "minus", "+": "plus", "x": "x"}[sym], d_px))
    R.flood(im, ink).save(f)
    return f


def key(cx, cy, z, d, sym, rgb=(30, 31, 34)):
    """Moulded push button in a steel ring, with its symbol."""
    r = d / 2
    R.lathe(cx, cy, [(r, z), (r, z + 0.055), (r * 0.95, z + 0.09), (r * 0.84, z + 0.09), (r * 0.81, z + 0.05), (r * 0.81, z)], R.std("steel"), 96, "ring")
    rr = r * 0.78
    m = R.paint("powder", rgb, "key", symbol_print(sym, int(d)), (cx - int(d) / 2, cy - int(d) / 2, cx + int(d) / 2, cy + int(d) / 2))
    R.lathe(cx, cy, [(rr, z), (rr, z + 0.13), (rr * 0.96, z + 0.16), (rr * 0.84, z + 0.172), (0.01, z + 0.150)], m, 96, "cap")


def scene_units(page, th):
    R.rack_frame(th)
    z = R.UZ
    for i in range(4):
        x, y = L.UNIT_X[i], L.UNIT_Y
        ox = lambda r, dy=0: (x + r[0], y + dy + r[1], x + r[2], y + dy + r[3])
        slots = L.UNITS[page][i][1]
        pockets = [ox(L.DISP) + (7,)]
        for k, (kind, _, _) in enumerate(slots):
            if kind == "knob":
                pockets.append(ox(L.SK_WIN, L.SLOT_Y[k]) + (5,))
            elif kind == "step":
                pockets.append(ox(L.ST_WIN, L.SLOT_Y[k]) + (5,))
        R.unit_plate((x, y, x + L.UNIT_W, y + L.UNIT_H), th, unit_print(page, i, th["unit_ink"]), pockets, "unit%d" % i)
        for k, (kind, _, _) in enumerate(slots):
            sy = y + L.SLOT_Y[k]
            if kind == "step":
                key(x + L.ST_MINUS[0], sy + L.ST_MINUS[1], z, L.ST_D, "-")
                key(x + L.ST_PLUS[0], sy + L.ST_PLUS[1], z, L.ST_D, "+")
            elif kind == "button":
                key(x + L.SB_C[0], sy + L.SB_C[1], z, L.SB_D, "x", (120, 24, 22))
        for sx in (x + 13, x + L.UNIT_W - 13):
            for yy in (y + 15, y + L.UNIT_H - 13):
                R.screw(sx, yy, z, 6.2, R.std("steel"), kind="hex")
