#!/usr/bin/env python3
"""make_skin.py - turns the 3D renders into the MPC touch screens.

    python3 tools/make_skin.py [--renders renders] [--params build/params.json]

Writes skins/: TUI.json, Q-Links.json and every picture. Positions come from
layout.py, the same file the renderer uses. Rules learnt from real hardware and
from SDK 1.2:
  * a Label needs a valid handle; fixed words are drawn into pictures here
  * every Label and Image catches taps, and later entries are on top, so the
    invisible tap areas always come last
  * lists are pictures plus plain on/off buttons that the plugin acts on

SPDX-License-Identifier: MIT
"""
import argparse
import itertools
import json
import math
import os
import shutil
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import layout as L  # noqa: E402

OUT = os.path.join(ROOT, "skins")
SS = 4
ACC = [(255, 176, 84), (201, 166, 255), (112, 222, 252), (255, 138, 158)]      # one LCD colour per pedal
ICE, WARM, RED, GREEN, DIM = (150, 226, 255), (255, 206, 120), (255, 74, 66), (92, 236, 128), (138, 152, 162)
hexc = lambda c, a=255: "%02x%02x%02x%02x" % ((a,) + tuple(c))
FX = [
    [("DRIVE", "cleans up when you play soft"), ("SILK", "warmth, level and air"), ("FUZZ", "sputter to octave"), ("WAIL", "singing or stabbing filter"), ("SWELL", "every note fades in")],
    [("DOUBLE", "overdubs, tight to slap-back"), ("VIBRATO", "sine wave to tape warble"), ("PHASER", "two to twelve stages"), ("TREMOLO", "flutter to hard chop"), ("PITCH", "one octave down to one up")],
    [("BUCKET", "dark analogue echo"), ("TAPE", "bright, worn, wonky echo"), ("HALL", "chamber to endless cloud"), ("LAYERS", "a loop you can scratch"), ("REVERSE", "backwards, half to double speed")],
    [("FILTER", "tilt, low pass or high pass"), ("PRESS", "squeeze, then overdrive"), ("FOURTRACK", "worn-out cassette recorder"), ("FAULTY", "a motor that is giving up"), ("STATIC", "crackle, lost calls, buzz")],
]


# ---- JSON with ordered, repeatable keys --------------------------------------------------------
class Obj(list):
    pass


def obj(*p):
    return Obj(p)


def dump(v, i=0):
    a, b = " " * i, " " * (i + 1)
    if isinstance(v, Obj):
        return "{\n" + ",\n".join(b + json.dumps(k) + ": " + dump(x, i + 1) for k, x in v) + "\n" + a + "}"
    if isinstance(v, (list, tuple)):
        return "[\n" + ",\n".join(b + dump(x, i + 1) for x in v) + "\n" + a + "]" if v else "[]"
    return json.dumps(v)


P = {}


def H(n):
    return "Parameter %d" % P[n]["index"]


def rc(x, y, w, h):
    return "%g %g %g %g" % (x, y, w, h)


def act(on, what, handle="Data", extra=""):
    return obj(("version", 1), ("onAction", on), ("handler", what), ("handleName", handle), ("additionalData", extra))


def bg(col="0"):
    s = lambda: obj(("version", 1), ("colour", col), ("image", ""))
    return obj(("version", 1), ("focussed", s()), ("unfocussed", s()))


def comp(actions, kids, col="0", ignore=False):
    return obj(("version", 2), ("actions", actions), ("backgroundData", bg(col)), ("ignoreMousePresses", ignore), ("disableCoarseDataWheel", False), ("componentsData", kids))


def entry(name, typ, data, bounds, focus="No", when="Always", remap=(), only=None, show="Show"):
    b = [("version", 2 if only else 1), ("acceptsHWFocus", focus), ("showWhenDataModelInvalid", show), ("whenVisible", when), ("boundsType", "Absolute"), ("bounds", bounds)]
    if only:
        b.append(("additionalInvalidatingHandles", list(only)))
    return obj(("version", 2), ("componentData", obj(("version", 1), ("name", name), ("type", typ), ("data", data))),
               ("handle remapping", obj(("version", 1), ("map", [obj(("key", k), ("value", v)) for k, v in remap]))), ("bounds", Obj(b)))


def use(c, handle, bounds, only=None):
    return entry(c, c, obj(("version", 1), ("handleName", "Data")), bounds, "Yes", remap=[("Data", handle)], only=only, show="Hide")


def style(col, size, just, weight="SemiBold"):
    return obj(("version", 1), ("font", obj(("version", 1), ("name", "Titillium Web"), ("style", weight), ("height", float(size)))), ("colour", col), ("justification", just + " verticallyCentred"), ("case", "Original"))


def value(name, bounds, col, size, just="horizontallyCentred", only=None, handle=None, weight="SemiBold"):
    return entry("v " + name, "Label", obj(("version", 1), ("textStyle", style(col, size, just, weight)), ("type", "Value"), ("handleName", handle or H(name))), bounds, only=only)


def pic(f, x, y, only=None):
    w, h = Image.open(os.path.join(OUT, f)).size
    return entry(f, "Image", obj(("version", 2), ("imageType", "Regular"), ("colour", "0"), ("image", f)), rc(x, y, w, h), only=only)


def strip(f, frames, name, x, y, only=None):
    w, h = Image.open(os.path.join(OUT, f)).size
    return entry("s " + name, "Image", obj(("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", f), ("numFrames", frames), ("handleName", H(name))), rc(x, y, w, h // frames), only=only)


def button(name, x, y, w, h, on="hit_area.png", off="hit_area.png", only=None):
    return entry("b " + name, "Button", obj(("version", 2), ("onImage", on), ("offImage", off), ("buttonId", 1), ("numButtonsInGroup", 1), ("handleName", H(name)), ("gestureBehaviour", "Instant")), rc(x, y, w, h), "Yes", only=only)


def when(name, i, n):
    return "IndexedEnabling/%d/%d/%s" % (i, n, H(name))


# ---- pictures ------------------------------------------------------------------------------------
def fnt(name, size):
    return ImageFont.truetype(os.path.join(HERE, "fonts", name + ".ttf"), int(round(size * SS)))


def canvas(w, h):
    im = Image.new("RGBA", (int(w * SS), int(h * SS)), (0, 0, 0, 0))
    return im, ImageDraw.Draw(im)


def save(im, f, w, h):
    # premultiplied resize: no dark fringes round glows and letters
    a = np.asarray(im).astype(np.float32)
    a[..., :3] *= a[..., 3:] / 255
    chans = [np.asarray(Image.fromarray(a[..., k]).resize((int(w), int(h)), Image.BOX if k < 0 else Image.LANCZOS)) for k in range(4)]
    o = np.stack(chans, -1)
    al = np.clip(o[..., 3:], 0, 255)
    o[..., :3] = np.where(al > 0.5, o[..., :3] * 255 / np.maximum(al, 0.5), 0)
    o[..., 3:] = al
    Image.fromarray(np.clip(o + 0.5, 0, 255).astype(np.uint8), "RGBA").save(os.path.join(OUT, f), optimize=True)
    return f


def words(f, txt, size, col, font="barlow-condensed", pad=2, track=0.0):
    fo = fnt(font, size)
    tmp = ImageDraw.Draw(Image.new("L", (8, 8)))
    ws = [tmp.textlength(c, font=fo) for c in txt]
    w = math.ceil((sum(ws) + track * SS * (len(txt) - 1)) / SS) + 2 * pad
    h = math.ceil(size * 1.25)
    im, d = canvas(w, h)
    x = pad * SS
    for c, cw in zip(txt, ws):
        d.text((x, h * SS / 2), c, font=fo, fill=tuple(col) + (255,), anchor="lm")
        x += cw + track * SS
    return save(im, f, w, h)


def glow_disc(w, h, cx, cy, r, col, power=1.0, halo=2.6):
    """Light coming out of a lamp: white-hot core, coloured body, soft halo."""
    yy, xx = np.mgrid[0:int(h * SS), 0:int(w * SS)].astype(np.float32) / SS
    d = np.hypot(xx - cx, yy - cy) / r
    body = 1 / (1 + np.exp((d - 0.94) * 22))
    core = np.exp(-((np.hypot(xx - cx + r * 0.10, yy - cy + r * 0.10) / r) ** 2) * 2.6)
    ha = np.exp(-(np.maximum(0, d - 0.6) / (halo * 0.42)) ** 2) * 0.60
    a = np.clip(np.maximum(body * 0.94, ha) * power, 0, 1)
    c = np.array(col, np.float32)[None, None]
    rgb = c + (255 - c) * (core * body * 0.85)[..., None]
    return Image.fromarray(np.dstack([rgb, a * 255]).clip(0, 255).astype(np.uint8), "RGBA")


def grade(im):
    """A gentle S-curve and a little more colour, as a photographer would do."""
    x = np.asarray(im).astype(np.float32) / 255
    x = x + 0.55 * (x * x * (3 - 2 * x) - x)
    g = x.mean(-1, keepdims=True)
    return Image.fromarray((np.clip(g + (x - g) * 1.10, 0, 1) * 255 + 0.5).astype(np.uint8))


def art(renders):
    if os.path.isdir(OUT):
        shutil.rmtree(OUT)
    os.makedirs(OUT)
    Image.new("RGBA", (8, 8), (0, 0, 0, 0)).save(os.path.join(OUT, "hit_area.png"))
    for pg in ("pedals", "perform", "setup"):
        for t in range(7):
            f = os.path.join(renders, "%s_%d.png" % (pg, t))
            im = Image.open(f).convert("RGB") if os.path.exists(f) else Image.new("RGB", (L.W, L.H), (40 + 8 * t, 42, 46))
            im = im.resize((L.W, L.H), Image.LANCZOS) if im.size != (L.W, L.H) else im
            grade(im).save(os.path.join(OUT, "%s_%d.jpg" % (pg, t)), quality=93, subsampling=0)
    for k in ("0", "1", "2", "3", "0s"):
        f = os.path.join(renders, "knob_%s.png" % k)
        b = L.KNOB_S_BOX if k.endswith("s") else L.KNOB_BOX
        if os.path.exists(f):
            Image.open(f).save(os.path.join(OUT, "knob_%s.png" % k), optimize=True)
        else:
            Image.new("RGBA", (b, b * 101), (0, 0, 0, 60)).save(os.path.join(OUT, "knob_%s.png" % k))

    # foot switches: the whole foot of the pedal is the button, the picture is its LED
    fw, fh = 272, 92
    for m in range(4):
        save(glow_disc(fw, fh, L.LED[0] - 8, 46, 11, ACC[m] if m != 0 else (255, 120, 40)), "led_%d.png" % m, fw, fh)
    save(glow_disc(168, 86, L.M_BYPLED + 8 - 1072, 43, 11, GREEN), "led_active.png", 168, 86)
    # round buttons lit
    for n, c in (("capture", ICE), ("rec", RED), ("play", GREEN)):
        save(glow_disc(76, 78, 38, 39, 20, c, 0.92, 1.5), "btn_%s.png" % n, 76, 78)
    im = Image.new("RGBA", (76, 156), (0, 0, 0, 0))
    save(glow_disc(76, 78, 38, 39, 20, WARM, 0.80, 1.3), "_t.png", 76, 78)
    im.paste(Image.open(os.path.join(OUT, "_t.png")), (0, 78))
    im.save(os.path.join(OUT, "btn_tap.png"))
    os.remove(os.path.join(OUT, "_t.png"))
    # activity jewels, 8 brightness steps
    im = Image.new("RGBA", (56, 56 * 8), (0, 0, 0, 0))
    for k in range(1, 8):
        save(glow_disc(56, 56, 28, 28, 8.4, (255, 226, 150), (k / 7) ** 1.2), "_t.png", 56, 56)
        im.paste(Image.open(os.path.join(OUT, "_t.png")), (0, 56 * k))
    im.save(os.path.join(OUT, "jewel.png"), optimize=True)
    os.remove(os.path.join(OUT, "_t.png"))
    # beat lamp on the LCD
    im, d = canvas(20, 40)
    for k, c in enumerate(((44, 40, 30), WARM)):
        d.ellipse((4 * SS, (20 * k + 4) * SS, 16 * SS, (20 * k + 16) * SS), fill=c + (255,))
    save(im, "beat.png", 20, 40)

    def bars(f, w, h, n, col=None, frames=33):
        im, d = canvas(w, h * frames)
        gap, sw = 1.6, w / n
        for k in range(frames):
            lit = round(n * k / (frames - 1))
            for i in range(n):
                t = i / (n - 1)
                c = col or ((96, 226, 128) if t < 0.74 else ((248, 206, 74) if t < 0.90 else (250, 76, 64)))
                if i >= lit:
                    c = tuple(int(v * 0.15 + 7) for v in c)
                d.rounded_rectangle(((i * sw) * SS, (k * h) * SS, (i * sw + sw - gap) * SS, (k * h + h) * SS - 1), 1 * SS, fill=c + (255,))
        save(im, f, w, h * frames)
    bars("meter.png", 86, 9, 20)
    bars("meter_big.png", 180, 14, 36)
    bars("pos.png", 236, 8, 48, ICE, 49)
    bars("pos_g.png", 236, 8, 48, RED, 49)
    for m in range(4):
        bars("lev_%d.png" % m, 160, 13, 32, ACC[m])
    im = Image.new("RGBA", (34, 36), (0, 0, 0, 0))
    for k, c in enumerate(((58, 26, 26), RED)):
        words("_t.png", "CLIP", 15, c)
        t = Image.open(os.path.join(OUT, "_t.png"))
        im.paste(t, (0, 18 * k))
    os.remove(os.path.join(OUT, "_t.png"))
    im.save(os.path.join(OUT, "clip.png"))

    def scope(f, w, h, col, levels, phases, idle):
        n = levels * phases + (1 if idle else 0)
        im, d = canvas(w, h)
        full = Image.new("RGBA", (w, h * n), (0, 0, 0, 0))
        k = 0
        for lv in ([None] if idle else []) + list(range(levels)):
            for ph in range(1 if lv is None else phases):
                im, d = canvas(w, h)
                for gx in range(1, 6):
                    d.line((gx * w / 6 * SS, 0, gx * w / 6 * SS, h * SS), fill=tuple(col) + (26,), width=SS)
                d.line((0, h / 2 * SS, w * SS, h / 2 * SS), fill=tuple(col) + (44,), width=SS)
                amp = 0 if lv is None or (not idle and lv == 0) else (0.10 + 0.88 * lv / (levels - 1)) * h * 0.46
                x = np.arange(0, w * SS + 1, SS / 2)
                t = x / (w * SS)
                p = 2 * math.pi * ph / phases
                y = (np.sin(2 * math.pi * t * 4 + p) * 0.62 + 0.26 * np.sin(2 * math.pi * t * 9 - 2 * p + 1) + 0.16 * np.sin(2 * math.pi * t * 17 + 3 * p)) * (0.55 + 0.45 * np.sin(math.pi * t) ** 0.7) * amp
                pts = list(zip(x.tolist(), (h / 2 * SS - y * SS).tolist()))
                g = Image.new("RGBA", im.size, tuple(col) + (0,))
                ImageDraw.Draw(g).line(pts, fill=tuple(col) + (190,), width=5 * SS, joint="curve")
                im.alpha_composite(g.filter(ImageFilter.GaussianBlur(3 * SS)))
                ImageDraw.Draw(im).line(pts, fill=tuple(min(255, c + 60) for c in col) + (255,), width=int(2 * SS), joint="curve")
                save(im, "_t.png", w, h)
                full.paste(Image.open(os.path.join(OUT, "_t.png")), (0, h * k))
                k += 1
        os.remove(os.path.join(OUT, "_t.png"))
        full.save(os.path.join(OUT, f), optimize=True)
    global SSS
    scope("scope_c.png", 236, 54, ICE, 8, 8, False)
    scope("scope_g.png", 236, 54, (255, 116, 108), 16, 4, True)

    # filter curves: 3 modes x 48 positions of the FREQ knob, as the plugin computes them
    w, h, n = 236, 82, 48
    for mode in ("tilt", "low", "high"):
        full = Image.new("RGBA", (w, h * n), (0, 0, 0, 0))
        for k in range(n):
            fc = 20 * 1000 ** (k / (n - 1))
            im, d = canvas(w, h)
            for g in (100, 1000, 10000):
                x = math.log(g / 20) / math.log(1000) * w * SS
                d.line((x, 0, x, h * SS), fill=ICE + (34,), width=SS)
            zero = 0.36
            d.line((0, h * zero * SS, w * SS, h * zero * SS), fill=ICE + (52,), width=SS)
            fr = 20 * 1000 ** (np.arange(0, w * 2 + 1) / (w * 2))
            if mode == "tilt":
                t = np.clip((math.log2(fc) - 9.3049) / 4.983, -1, 1)
                lo, hi = 10 ** (-8.4 * t / 20), 10 ** (12 * t / 20)
                s = 1j * fr / 700
                mag = np.abs(lo / (1 + s) + hi * s / (1 + s))
            else:
                s = 1j * fr / fc
                q1, q2 = 0.60 + 9 * 0.008 + 0.24, 0.58
                top = 1 if mode == "low" else s * s
                mag = np.abs(top / (s * s + s / q1 + 1) * top / (s * s + s / q2 + 1))
            y = np.clip(h * zero - 20 * np.log10(np.maximum(mag, 1e-6)) * h / 44, 1, h + 4) * SS
            pts = list(zip((np.arange(len(fr)) * SS / 2).tolist(), y.tolist()))
            f = Image.new("RGBA", im.size, ICE + (0,))
            ImageDraw.Draw(f).polygon(pts + [(w * SS, h * SS), (0, h * SS)], fill=ICE + (46,))
            im.alpha_composite(f)
            ImageDraw.Draw(im).line(pts, fill=(214, 244, 255, 255), width=int(2.2 * SS), joint="curve")
            save(im, "_t.png", w, h)
            full.paste(Image.open(os.path.join(OUT, "_t.png")), (0, h * k))
        full.save(os.path.join(OUT, "curve_%s.png" % mode), optimize=True)
    os.remove(os.path.join(OUT, "_t.png"))

    # chevrons, LCD words
    for k, c in enumerate(ACC + [ICE]):
        im, d = canvas(22, 14)
        d.line([(3 * SS, 3 * SS), (11 * SS, 11 * SS), (19 * SS, 3 * SS)], fill=c + (255,), width=3 * SS, joint="curve")
        save(im, "chev_%d.png" % k, 22, 14)
    for f, t, s, c in (("w_order", "PEDAL ORDER", 16, DIM), ("w_bpm", "BPM", 16, DIM), ("w_gest", "GESTURE", 16, DIM), ("w_in", "IN", 15, DIM), ("w_out", "OUT", 15, DIM),
                       ("w_off", "FILTER OFF", 26, DIM), ("w_in2", "IN", 20, DIM), ("w_out2", "OUT", 20, DIM), ("w_finish", "RACK FINISH", 17, DIM), ("w_from", "CAPTURE", 17, DIM), ("w_tempo", "TEMPO", 17, DIM)):
        words(f + ".png", t, s, c, track=0.6)
    for m, p in enumerate(L.PEDALS):
        words("w_p%d.png" % m, p["name"].upper(), 18, ACC[m], track=0.6)

    # panels
    def panel(f, w, h, col, draw):
        im, d = canvas(w + 24, h + 24)
        sh = Image.new("RGBA", im.size, (0, 0, 0, 0))
        ImageDraw.Draw(sh).rounded_rectangle((12 * SS, 16 * SS, (w + 12) * SS, (h + 16) * SS), 12 * SS, fill=(0, 0, 0, 215))
        im.alpha_composite(sh.filter(ImageFilter.GaussianBlur(6 * SS)))
        d = ImageDraw.Draw(im)
        d.rounded_rectangle((12 * SS, 12 * SS, (w + 12) * SS, (h + 12) * SS), 11 * SS, fill=(10, 14, 19, 255), outline=tuple(col) + (255,), width=int(2.2 * SS))
        draw(im, d)
        save(im, f, w + 24, h + 24)
    for m in range(4):
        def rows(im, d, m=m):
            for i, (n, s) in enumerate(FX[m]):
                y = 12 + 8 + i * 62
                if i:
                    d.line(((12 + 14) * SS, y * SS, (12 + 246) * SS, y * SS), fill=tuple(int(c * 0.25 + 9) for c in ACC[m]) + (255,), width=SS)
                d.text(((12 + 20) * SS, (y + 22) * SS), n, font=fnt("saira-condensed", 27), fill=(240, 246, 250, 255), anchor="lm")
                d.text(((12 + 20) * SS, (y + 46) * SS), s, font=fnt("barlow-condensed", 18.5), fill=tuple(int(c * 0.62 + 60) for c in ACC[m]) + (255,), anchor="lm")
        panel("list_%d.png" % m, 260, 326, ACC[m], rows)
        im, d = canvas(248, 58)
        d.rounded_rectangle((0, 0, 248 * SS - 1, 58 * SS - 1), 7 * SS, fill=ACC[m] + (38,), outline=ACC[m] + (255,), width=2 * SS)
        save(im, "pick_%d.png" % m, 248, 58)
    perms = list(itertools.permutations(range(4)))

    def orders(im, d):
        for k, perm in enumerate(perms):
            x, y = 12 + 10 + (k // 8) * 274, 12 + 10 + (k % 8) * 58
            for i, m in enumerate(perm):
                cx = x + 14 + i * 64
                d.rounded_rectangle((cx * SS, (y + 7) * SS, (cx + 46) * SS, (y + 47) * SS), 6 * SS, fill=tuple(int(c * 0.20 + 6) for c in ACC[m]) + (255,), outline=ACC[m] + (255,), width=int(1.6 * SS))
                d.text(((cx + 23) * SS, (y + 27) * SS), "ESHG"[m], font=fnt("saira-condensed", 27), fill=tuple(min(255, c + 30) for c in ACC[m]) + (255,), anchor="mm")
                if i < 3:
                    d.line([((cx + 52) * SS, (y + 22) * SS), ((cx + 57) * SS, (y + 27) * SS), ((cx + 52) * SS, (y + 32) * SS)], fill=DIM + (255,), width=2 * SS)
    panel("list_order.png", 838, 484, ICE, orders)
    im, d = canvas(266, 54)
    d.rounded_rectangle((0, 0, 266 * SS - 1, 54 * SS - 1), 8 * SS, fill=ICE + (30,), outline=ICE + (255,), width=2 * SS)
    save(im, "pick_o.png", 266, 54)


# ---- pages ---------------------------------------------------------------------------------------
KNOB_ACTS = lambda: [act("Mouse Down", "Q-Link"), act("Double Click", "Show Overlay", extra="knob overlay"), act("Enter Pressed", "Show Overlay", extra="knob overlay")]


def focus(x, y, w, h, col):
    return entry("focus", "Focus", obj(("version", 1), ("backgroundColour", "10ffffff"), ("outlineColour", col), ("backgroundInset", 1.0), ("outlineThickness", 2.0)), rc(x, y, w, h), when="WhenFocussed")


def knob(f):
    return obj(("version", 3), ("knobType", "FilmStrip"), ("filmStrip", f), ("numFrames", 101), ("invert", False), ("dragOrientation", "Vertical"), ("handleName", "Data"))


def defs():
    d = []
    ov = obj(("version", 2), ("version", 1), ("actions", [act("Focus Lost", "Focus Lost", "Focus Lost")]), ("overlayType", "Knob With Header"), ("scaleType", "Linear"), ("polarityType", "Unipolar"), ("showMinusSign", True), ("handleName", "Data"))
    d.append(("knob overlay", comp([], [entry("overlay", "KnobOverlay", ov, "0 0 1280 800", "Yes")], ignore=True)))
    b = L.KNOB_BOX
    for m in range(4):
        d.append(("pedalKnob%d" % m, comp(KNOB_ACTS(), [focus(5, 5, b - 10, b - 10, hexc(ACC[m])), entry("knob", "Knob", knob("knob_%d.png" % m), rc(0, 0, b, b))])))
    b = L.KNOB_S_BOX
    d.append(("unitKnob", comp(KNOB_ACTS(), [focus(4, 4, b - 8, b - 8, hexc(ICE)), entry("knob", "Knob", knob("knob_0s.png"), rc(0, 0, b, b))])))
    x0, y0, x1, y1 = L.ST_WIN
    w, h = x1 - x0, y1 - y0
    d.append(("stepValue", comp(KNOB_ACTS(), [focus(0, 0, w, h, hexc(ICE)), entry("value", "Label", obj(("version", 1), ("textStyle", style(hexc(ICE), 25, "horizontallyCentred")), ("type", "Value"), ("handleName", "Data")), rc(0, 0, w, h))])))
    return d


def backs(pg):
    return [pic("%s_%d.jpg" % (pg, t), 0, 0, [when("Finish", t, 7)]) for t in range(7)]


CTL = [("Tilt", "Sens"), ("Rate", "Drift"), ("Time", "Drift"), ("Tone", "Drift")]


def page_pedals():
    e, top = backs("pedals"), []
    q = {}
    for m in range(4):
        x, y, c, pn = L.PED_X[m], L.PED_Y, "ABCD"[m], ["Ember", "Sway", "Halo", "Grain"][m]     # c: the hidden screen parameters
        names = ["%s Amount" % pn, "%s %s" % (pn, CTL[m][0]), "%s %s" % (pn, CTL[m][1]), "%s Mix" % pn]
        l = L.LCD
        e.append(value("%s Effect" % pn, rc(x + l[0] + 14, y + l[1], 200, l[3] - l[1]), hexc(ACC[m]), 34, "left"))
        e.append(pic("chev_%d.png" % m, x + l[2] - 38, y + (l[1] + l[3]) // 2 - 6))
        s = L.SLOT
        e.append(value("%s Slot" % c, rc(x + s[0], y + s[1], s[2] - s[0], s[3] - s[1]), hexc(ACC[m]), 28))
        e.append(strip("jewel.png", 8, "%s Act" % c, x + L.ACT[0] - 28, y + L.ACT[1] - 28))
        for k, n in enumerate(names):
            cx, cy = x + L.KNOB_CX[k % 2], y + L.KNOB_CY[k // 2]
            e.append(value(n, rc(cx - L.VAL_W / 2, cy + L.VAL_DY - L.VAL_H / 2 - 1, L.VAL_W, L.VAL_H), "ffeaf2f6", 23))
            # hidden while this pedal's effect list covers it, so no tap can reach through
            e.append(use("pedalKnob%d" % m, H(n), rc(cx - L.KNOB_BOX / 2, cy - L.KNOB_BOX / 2, L.KNOB_BOX, L.KNOB_BOX), only=[when("%s Menu" % c, 0, 2)]))
            q[13 + m - 4 * k] = P[n]["index"]
        e.append(button("%s Menu" % c, x + l[0], y + l[1] - 2, l[2] - l[0], l[3] - l[1] + 4))
        e.append(button("%s On" % pn, x + 8, y + L.FOOT[1] - 46, 272, 92, "led_%d.png" % m))
        # the effect list drops over the knobs
        op = when("%s Menu" % c, 1, 2)
        px, py = x + 14, y + l[3] + 5
        top.append(pic("list_%d.png" % m, px - 12, py - 12, [op]))
        for i in range(5):
            top.append(pic("pick_%d.png" % m, px + 6, py + 10 + i * 62, [op, when("%s Effect" % pn, i, 5)]))
        for i in range(5):
            top.append(button("%s Pick %d" % (c, i + 1), px + 4, py + 8 + i * 62, 252, 62, only=[op]))
    # master unit
    x0, y0, x1, y1 = L.M_LCD
    e += [pic("w_order.png", x0 + 14, y0 + 6), value("Order", rc(x0 + 14, y0 + 24, 200, 46), hexc(ICE), 36, "left"), pic("chev_4.png", x0 + 218, y0 + 41)]
    im = Image.new("RGBA", (1, 54), ICE + (70,))
    im.save(os.path.join(OUT, "rule.png"))
    e += [pic("rule.png", x0 + 256, y0 + 10), value("Tempo", rc(x0 + 268, y0 + 4, 84, 36), hexc(WARM), 31, "left"), pic("w_bpm.png", x0 + 356, y0 + 15), strip("beat.png", 2, "Beat", x0 + 402, y0 + 13),
          pic("w_gest.png", x0 + 268, y0 + 47), value("Gest State", rc(x0 + 328, y0 + 40, 104, 32), hexc((255, 136, 128)), 24, "left")]
    x0, y0, x1, y1 = L.M_METER
    for k, n in enumerate(("In L", "In R", "Out L", "Out R")):
        yy = y0 + 6 + k * 11 + (3 if k > 1 else 0)
        e.append(strip("meter.png", 33, n, x0 + 34, yy))
    e += [pic("w_in.png", x0 + 9, y0 + 6), pic("w_out.png", x0 + 5, y0 + 31), strip("clip.png", 2, "Clip", x1 - 41, y1 - 20)]
    e.append(strip("btn_tap.png", 2, "Beat", L.M_BTN["tap"] - 38, 13))
    for n, k in (("Capture", "capture"), ("Gest Rec", "rec"), ("Gest Play", "play")):
        e.append(button(n, L.M_BTN[k] - 38, 13, 76, 78, "btn_%s.png" % k))
    e.append(button("Tap", L.M_BTN["tap"] - 38, 13, 76, 78))
    e.append(button("Bypass", 1072, 9, 168, 86, "hit_area.png", "led_active.png"))
    e.append(button("Order Menu", L.M_LCD[0], L.M_LCD[1] - 2, 256, L.M_LCD[3] - L.M_LCD[1] + 4))
    op = when("Order Menu", 1, 2)
    ox, oy = 170, 98
    top.append(pic("list_order.png", ox - 12, oy - 12, [op]))
    for k in range(24):
        top.append(pic("pick_o.png", ox + 10 + (k // 8) * 274, oy + 10 + (k % 8) * 58, [op, when("Order", k, 24)]))
    for k in range(24):
        top.append(button("Order Pick %d" % (k + 1), ox + 8 + (k // 8) * 274, oy + 8 + (k % 8) * 58, 270, 58, only=[op]))
    groups = [rc(L.PED_X[m] + 6, L.PED_Y + 113, 276, 306) for m in range(4)]
    return e + top, q, groups


STEPPERS = ["Cap Mode", "Cap Length", "Gest Slot", "Gest Speed", "Gest Sync", "Filter", "Bypass Mode", "Cap Point", "Tempo Src", "Sync", "Input Cal", "Finish"]   # = kSteppers


def page_units(pg):
    e = backs(pg)
    q = {}
    for i, (title, slots) in enumerate(L.UNITS[pg]):
        x, y = L.UNIT_X[i], L.UNIT_Y
        dx, dy = x + L.DISP[0], y + L.DISP[1]
        if title == "CAPTURE":
            e += [value("Cap State", rc(dx + 12, dy + 4, 120, 26), hexc(ICE), 22, "left"), value("Cap Length", rc(dx + 128, dy + 4, 120, 26), hexc(ICE), 22, "right"), strip("scope_c.png", 64, "Cap Wave", dx + 12, dy + 30), strip("pos.png", 49, "Cap Pos", dx + 12, dy + 86)]
        elif title == "GESTURE":
            c = (255, 136, 128)
            e += [value("Gest State", rc(dx + 12, dy + 4, 120, 26), hexc(c), 22, "left"), value("Gest Sync", rc(dx + 128, dy + 4, 120, 26), hexc(c), 22, "right"), strip("scope_g.png", 65, "Gest Wave", dx + 12, dy + 30), strip("pos_g.png", 49, "Gest Pos", dx + 12, dy + 86)]
        elif title == "FILTER":
            w = Image.open(os.path.join(OUT, "w_off.png")).size
            e.append(pic("w_off.png", dx + 130 - w[0] // 2, dy + 49 - w[1] // 2, [when("Filter", 0, 4)]))
            for k, md in enumerate(("tilt", "low", "high")):
                e.append(strip("curve_%s.png" % md, 48, "Filter Freq", dx + 12, dy + 8, [when("Filter", k + 1, 4)]))
        elif title == "MASTER":
            for k, n in enumerate(("In L", "In R", "Out L", "Out R")):
                e.append(strip("meter_big.png", 33, n, dx + 58, dy + 12 + k * 18 + (6 if k > 1 else 0)))
            e += [pic("w_in2.png", dx + 14, dy + 14), pic("w_out2.png", dx + 14, dy + 56)]
        elif title == "PEDAL LEVELS":
            for m in range(4):
                e += [pic("w_p%d.png" % m, dx + 12, dy + 6 + m * 22), strip("lev_%d.png" % m, 33, "%s Act" % "ABCD"[m], dx + 84, dy + 11 + m * 22)]
        elif title == "CAPTURE SETUP":
            e += [pic("w_from.png", dx + 12, dy + 8), value("Cap State", rc(dx + 128, dy + 4, 120, 28), hexc(ICE), 24, "right"), strip("scope_c.png", 64, "Cap Wave", dx + 12, dy + 32), strip("pos.png", 49, "Cap Pos", dx + 12, dy + 86)]
        elif title == "TEMPO":
            e += [pic("w_tempo.png", dx + 12, dy + 8), strip("beat.png", 2, "Beat", dx + 228, dy + 9), value("Tempo", rc(dx + 12, dy + 26, 170, 66), hexc(WARM), 62, "left"), pic("w_bpm.png", dx + 196, dy + 62)]
        else:
            e += [pic("w_finish.png", dx + 12, dy + 8), value("Finish", rc(dx + 12, dy + 32, 236, 54), hexc(WARM), 40, "left")]
        for k, (kind, n, _) in enumerate(slots):
            sy = y + L.SLOT_Y[k]
            if kind == "knob":
                a = L.SK_WIN
                e.append(value(n, rc(x + a[0], sy + a[1], a[2] - a[0], a[3] - a[1]), "ffeaf2f6", 27))
                b = L.KNOB_S_BOX
                e.append(use("unitKnob", H(n), rc(x + L.SK_C[0] - b / 2, sy + L.SK_C[1] - b / 2, b, b)))
                q[13 + i - 4 * k] = P[n]["index"]
            elif kind == "step":
                a = L.ST_WIN
                e.append(use("stepValue", H(n), rc(x + a[0], sy + a[1], a[2] - a[0], a[3] - a[1])))
                j = STEPPERS.index(n) + 1
                for sgn, c in (("-", L.ST_MINUS), ("+", L.ST_PLUS)):
                    e.append(button("Step %d %s" % (j, sgn), x + c[0] - 34, sy + c[1] - 34, 68, 68))
                q[13 + i - 4 * k] = P[n]["index"]
            else:
                e.append(button(n, x + L.SB_C[0] - 38, sy + L.SB_C[1] - 38, 76, 76))
    groups = [rc(L.UNIT_X[i] + 6, L.UNIT_Y + L.SLOT_Y[0] + 4, 276, 4 * L.SLOT_H - 4) for i in range(4)]
    return e, q, groups


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--renders", default=os.path.join(ROOT, "renders"))
    ap.add_argument("--params", default=os.path.join(ROOT, "build", "params.json"))
    ap.add_argument("--keep-art", action="store_true", help="only rewrite the JSON")
    a = ap.parse_args()
    for p in json.load(open(a.params))["params"]:
        P[p["name"]] = p
        if p["name"].endswith(" Slot"):
            p["choices"] = ["1", "2", "3", "4"]      # host_sim takes these for whole numbers
    if not a.keep_art:
        art(a.renders)
    tabs, qs = [], []
    for t, (name, (kids, q, groups)) in enumerate((("PEDALS", page_pedals()), ("PERFORM", page_units("perform")), ("SETUP", page_units("setup")))):
        tabs.append(obj(("version", 1), ("tabName", name), ("fnKeyIndex", t), ("fnKeySubIndex", 0), ("componentDefinition", comp([], kids, "ff101012")), ("qlinkBoundsData", groups)))
        qs.append(obj(("Tab", t + 1), ("SubTab", 1), ("Bank Direction", "Column"), ("Q-Links", Obj(("Q-Link %d" % k, q.get(k, -1)) for k in range(1, 17)))))
        first = q if t == 0 else first
    rep = [obj(("key", "Parameter %d" % p["index"]), ("value", list(p["choices"]) if p["choices"] else ["Off", "On"])) for p in sorted(P.values(), key=lambda p: p["index"]) if p["choices"] or p["kind"] == "bool"]
    tui = obj(("pageData", obj(("version", 1), ("componentDefinitions", obj(("version", 2), ("importFiles", []), ("localComponentDefinitions", [obj(("key", k), ("value", v)) for k, v in defs()]))),
                               ("replacementStrings", rep), ("info", obj(("version", 1), ("type", "CompleteDescription"))), ("tabs", tabs))))
    open(os.path.join(OUT, "TUI.json"), "w").write(dump(tui) + "\n")
    ql = obj(("version", 4), ("info", obj(("version", 1), ("type", "CompleteDescription"))), ("Screen Mode Q-Links", obj(("version", 4), ("map", qs))),
             ("Program Mode Q-Links", Obj(("Q-Link %d" % k, first.get(k, -1)) for k in range(1, 17))))
    open(os.path.join(OUT, "Q-Links.json"), "w").write(dump(ql) + "\n")
    n = os.listdir(OUT)
    print("skins: %d files, %.1f MB" % (len(n), sum(os.path.getsize(os.path.join(OUT, f)) for f in n) / 1e6))


if __name__ == "__main__":
    main()
