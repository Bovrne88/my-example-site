#!/usr/bin/env python3
"""make_manual.py <folder with previews a b c d fin0..fin6> <out.html> - builds the user manual.   SPDX-License-Identifier: MIT"""
import base64
import html
import io
import os
import re
import subprocess
import sys

from PIL import Image

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(HERE); sys.path[:0] = [HERE, os.path.join(ROOT, "tools")]
import layout as L  # noqa: E402
from content import PEDALS  # noqa: E402

SRC, OUT = sys.argv[1], sys.argv[2]
E = html.escape


def img(path, box=None, w=None, up=1.6, q=90, alt=""):
    im = Image.open(os.path.join(SRC, path)).convert("RGB")
    if box:
        im = im.crop(box)
    if up != 1:
        im = im.resize((int(im.width * up), int(im.height * up)), Image.LANCZOS)
    b = io.BytesIO(); im.save(b, "JPEG", quality=q, subsampling=0)
    return '<img alt="%s" src="data:image/jpeg;base64,%s"%s>' % (E(alt), base64.b64encode(b.getvalue()).decode(), ' style="width:%s"' % w if w else "")


def numbered(picture, marks, W=1280, H=628):
    """marks: (x, y) in picture pixels, numbered from 1."""
    return '<div class="pic">%s%s</div>' % (picture, "".join('<b class="mark" style="left:%.2f%%;top:%.2f%%">%d</b>' % (100 * x / W, 100 * y / H, i) for i, (x, y) in enumerate(marks, 1)))


def items(rows, start=1):
    return '<ol class="keys" start="%d">%s</ol>' % (start, "".join("<li><b>%s</b> %s</li>" % r for r in rows))


def table(head, rows, cls=""):
    return '<table class="%s"><thead><tr>%s</tr></thead><tbody>%s</tbody></table>' % (cls, "".join("<th>%s</th>" % h for h in head), "".join("<tr>%s</tr>" % "".join("<td>%s</td>" % c for c in r) for r in rows))


def shown():
    """The words the MPC shows for every starting point."""
    rows = [(m, f, s) for m, p in enumerate(PEDALS) for f, e in enumerate(p["fx"]) for s in e[5]]
    o = subprocess.run(["/tmp/describe"], input="\n".join("%d %d %g %g %g %g %d" % (m, f, *s[1:]) for m, f, s in rows) + "\n", capture_output=True, text=True, check=True).stdout.splitlines()
    return {(m, f, s[0]): l.split("|")[:4] for (m, f, s), l in zip(rows, o)}


def presets():
    t = open(os.path.join(ROOT, "src", "presets.inc")).read(); names = [[e[0].capitalize() for e in p["fx"]] for p in PEDALS]; out = []
    for m in re.finditer(r'preset\("(\w+) ([^"]+)", \{(.*)\}\);', t):
        used = [names[int(a)][int(b)] for a, b in re.findall(r"P\((\d), (\d),", m[3])]
        if "kFMode, 2" in m[3]: used.append("Low-pass filter")
        if "kFMode, 3" in m[3]: used.append("High-pass filter")
        out.append((m[1], m[2], ", ".join(used) or "Everything off", "kCapLen" in m[3] or "kCapMode" in m[3]))
    return out


def main():
    S = shown(); P = []
    page = lambda body, cls="", foot="": P.append('<section class="%s">%s</section>' % (cls, body))

    page('<div class="hero">%s</div><h1>Prism Rack 2</h1><p class="sub">User manual</p><p class="by">Four pedals in a rack for Akai MPC, by Brito Worx<br>Version 2.1.0</p>' % img("a/TUI-1-PEDALS.png", up=1.8, alt="The PEDALS page of Prism Rack 2"), "cover")

    page('''<h2>Contents</h2><ol class="toc">
<li><a href="#start">Quick start</a></li><li><a href="#pedals">The PEDALS page</a></li><li><a href="#ember">Ember: character</a></li><li><a href="#sway">Sway: movement</a></li><li><a href="#halo">Halo: space</a></li><li><a href="#grain">Grain: texture</a></li>
<li><a href="#order">Pedal order</a></li><li><a href="#capture">Capture</a></li><li><a href="#gesture">Gesture</a></li><li><a href="#perform">The PERFORM page: filter and master</a></li><li><a href="#setup">The SETUP page: levels, tempo, system</a></li>
<li><a href="#best">Best uses, by job</a></li><li><a href="#presets">Presets</a></li><li><a href="#finishes">Rack finishes</a></li><li><a href="#help">If something seems wrong</a></li></ol>
<h3>What it is</h3><p>Prism Rack 2 is an insert effect. Your sound runs through four pedals, one after another, in any order you like. Each pedal holds five effects and plays one at a time, so there are twenty in all.</p>
<p>Around the pedals there are three more tools: <b>Capture</b>, which holds what you just played, <b>Gesture</b>, which remembers how you moved the knobs, and a <b>filter</b> for the whole rack.</p>
<h3>What you need</h3><p>A standalone MPC with MPC OS 3.10.1 or later. In <b>Preferences &gt; Enhancements (Beta)</b>, turn on <b>Enable Enhancements</b> and <b>External Plugin Support</b>.</p>''')

    page('''<h2 id="start">Quick start</h2><ol class="steps">
<li><b>Load it.</b> Add an insert effect to a track, and choose <b>Prism Rack 2</b> under External Plugins.</li>
<li><b>Play something.</b> All four pedals are on, set gently.</li>
<li><b>Tap a foot switch</b> at the bottom of a pedal to turn that pedal off and on. Its light shows whether it's on.</li>
<li><b>Tap a pedal's display</b> and pick another effect from the list.</li>
<li><b>Turn Amount.</b> It always goes from barely there to extreme.</li>
<li><b>Try a preset.</b> There are 52, sorted by what they're for.</li></ol>
<div class="two"><div>%s<p class="cap">Tap a display and the list opens over the knobs. Tap an effect to choose it, or the display to close the list.</p></div>
<div><h3>Three habits that help</h3><p><b>Set the input type first.</b> On the SETUP page, under System, tell the rack what's plugged in: GUITAR, LINE, HOT or FULL MIX. The dirty effects then react the way they should.</p>
<p><b>Change one pedal at a time.</b> Turn the others off with their foot switches while you listen.</p><p><b>Compare with BYPASS.</b> Louder always sounds better, so check that yours is really better. Use the pedal's Level, on the SETUP page, to even it out.</p></div></div>''' % img("c/TUI-1-PEDALS.png", (640, 100, 950, 628), up=2, alt="The effect list open on the Halo pedal"))

    marks = [(412, 30), (606, 26), (600, 80), (662, 88), (776, 88), (890, 88), (1000, 100), (1152, 82), (178, 208), (316, 102), (60, 300), (244, 252), (60, 440), (244, 402), (178, 600), (268, 590)]
    page('<h2 id="pedals">The PEDALS page</h2><p>This is where you\'ll spend most of your time. Tap displays and buttons, and drag the knobs.</p>' + numbered(img("a/TUI-1-PEDALS.png", up=1.8, alt="PEDALS page with numbered parts"), marks) +
         '<div class="cols">' + items([("Pedal order.", "Tap to choose one of 24."), ("Tempo", "and a lamp that flashes on the beat."), ("Gesture", "status: EMPTY, READY, REC or PLAY."), ("CAPTURE", "holds what you just played."), ("GEST REC and GEST PLAY", "record and replay knob movements."), ("TAP", "sets the tempo."), ("Meters", "for input and output. CLIP lights when the output was held back from overloading."),
                                         ("BYPASS", "for the whole rack. ACTIVE is lit while the rack is on.")]) +
         items([("Effect display.", "Tap to choose an effect."), ("Place in the chain,", "1 to 4."), ("Amount.", "Barely there to extreme."), ("Main knob.", "Tilt, Rate, Time or Tone, depending on the pedal."), ("Behaviour knob.", "Sens on Ember, Drift on the others."), ("Mix.", "Clean to effect."), ("Foot switch.", "The whole bottom of the pedal turns it on and off."), ("Jewel.", "It glows with the sound coming out.")], 9) + "</div>" +
         '<h3>Turning the knobs</h3><p>Drag a knob up or down, or double-tap it for a large editor. Touch any knob on a pedal and the Q-Link knobs follow that pedal: Amount, the main knob, the behaviour knob and Mix.</p>')

    for m, p in enumerate(PEDALS):
        x = L.PED_X[m]; crop = img("a/TUI-1-PEDALS.png", (x - 6, 98, x + 294, 628), up=2.2, alt=p["name"] + " pedal")
        page('<h2 id="%s" style="color:%s">%s <small>%s</small></h2><div class="two ped"><div>%s</div><div><p class="lead">%s</p><h3>%s</h3><p>%s</p><h3>%s</h3><p>%s</p><h3>Mix</h3><p>%s</p></div></div>' % (
            p["name"].lower(), p["colour"], p["name"], p["role"], crop, p["intro"], p["main"], p["mainwhat"], p["beh"], p["behwhat"],
            "At the middle, all of you and all of the effect. That's the place for Hall and Reverse. Echoes usually sit best a little below it." if m == 2 else "All the way up is only the effect. Turn it down to blend your clean sound back in.")
            + '<h3>The five effects</h3>' + table(["Effect", "What it does", "Best for"], [("<b>%s</b>" % e[0], E(e[1]), E(e[4])) for e in p["fx"]], "fxs"))
        body = '<h2 class="cont" style="color:%s">%s <small>settings to start from</small></h2>' % (p["colour"], p["name"])
        for f, e in enumerate(p["fx"]):
            rows = [("<b>%s</b>%s" % (E(s[0]), " <i>Knob Sync on</i>" if s[6 - 1] else ""), *S[(m, f, s[0])]) for s in e[5]]
            body += '<div class="fx" style="border-color:%s"><h3>%s</h3><p><b>Amount:</b> %s%s</p>%s</div>' % (p["colour"], e[0], E(e[2]), " " + E(e[3]) if e[3] else "", table(["Try this", "Amount", p["main"], p["beh"], "Mix"], rows, "try"))
        page(body)

    page('''<h2 id="order">Pedal order</h2><p>Tap the order in the top display and pick one of the 24. The letters are the pedals: <b>E</b>mber, <b>S</b>way, <b>H</b>alo, <b>G</b>rain. The sound runs from left to right. You can change the order while music plays: the rack fades for a moment so nothing clicks.</p>%s
<h3>Why it matters</h3>%s''' % (img("d/TUI-1-PEDALS.png", (160, 0, 1015, 590), up=1.8, w="5.6in", alt="The order list"), table(["Order", "What you get", "Good for"], [
        ("<b>E &gt; S &gt; H &gt; G</b>", "Grit first, then movement and echo, and age on top of everything.", "The natural starting point. The echoes sound like part of an old recording."),
        ("<b>E &gt; S &gt; G &gt; H</b>", "The echo and reverb stay clean and wide, because they come last.", "Vocals, leads, anything that needs clear space."),
        ("<b>H &gt; E &gt; S &gt; G</b>", "The reverb or echo runs into the drive.", "Huge, smeared drums. Fuzz after Hall turns single hits into walls."),
        ("<b>S &gt; E &gt; H &gt; G</b>", "Pitch or phaser before the drive.", "Thick octave fuzz bass. The drive glues the added notes together."),
        ("<b>G &gt; E &gt; S &gt; H</b>", "The sound is aged before anything else.", "Samples that should sound found, but sit in a modern space.")])))

    unit = lambda pg, i, d="b": img("%s/TUI-%d-%s.png" % (d, 2 if pg == "PERFORM" else 3, pg), (L.UNIT_X[i] - 5, 0, L.UNIT_X[i] + 293, 628), up=2, alt=pg)
    page('''<h2 id="capture">Capture</h2><div class="two unit"><div>%s</div><div><p class="lead">The rack is always listening. Press CAPTURE and it holds what you <b>just</b> played.</p><p>You never have to start a recording. When something good happens, press the button. Press it again to let go.</p>
<h3>Mode</h3><p><b>LOOP</b> repeats the phrase. <b>FREEZE</b> turns its last moment into a steady pad. <b>REVERSE</b> plays it backwards. <b>HALF</b> plays it at half speed, an octave down.</p>
<h3>Length</h3><p>From 1/8 note to 2 bars, at the song's tempo. FREE uses Free Time on the SETUP page, from 50 ms to 7 seconds.</p><h3>Level and Live</h3><p>Level is the volume of the loop. Live is how much of what you play now stays on top. At 0%% you hear only the loop. Turn it up to play over it.</p></div></div>
<h3>More on the SETUP page</h3>%s<h3>Best uses</h3><ul><li><b>Instant break:</b> LOOP, 1/4 or 1/8, pressed on the last beat before the drop.</li><li><b>Pad from nothing:</b> FREEZE, with Fade around 350 ms. Play a chord, press Capture, then turn Live up and play over it. Preset: <i>PRF Freeze Pad</i>.</li><li><b>A loop that leaves by itself:</b> set Decay to about 30%%. Preset: <i>PRF Fading Echo Loop</i>.</li></ul>
<p class="note">Captures aren't saved with the project. They're for the moment.</p>''' % (unit("PERFORM", 0), table(["Control", "What it does"], [
        ("<b>Record from</b>", "AFTER holds the finished sound. BEFORE holds the clean sound, so you can keep turning the pedals' knobs while it loops."), ("<b>Free time</b>", "The length when Length is set to FREE."), ("<b>Fade</b>", "How gently the loop comes in and goes out, from 5 ms to 1 second."), ("<b>Decay</b>", "The loop gets quieter each time round. At 0% it never fades.")])))

    page('''<h2 id="gesture">Gesture</h2><div class="two unit"><div>%s</div><div><p class="lead">Record your hands. The knobs then turn by themselves.</p><ol class="steps"><li>Press <b>GEST REC</b>.</li><li>Turn any knobs, as many as you like.</li><li>Press <b>GEST REC</b> again. The movement starts looping at once.</li><li><b>GEST PLAY</b> stops it and starts it again.</li></ol>
<p>It records Amount, the main knob, the behaviour knob and Mix on every pedal, plus Filter Freq, Filter Reso and the master Mix: 19 knobs in all, for up to half a minute.</p>
<h3>Slot</h3><p>Four movements can wait side by side.</p><h3>Speed</h3><p>A quarter of the speed to four times as fast.</p><h3>Length</h3><p>FREE loops exactly what you did, and follows the song if its tempo changes. 1, 2 or 4 BARS stops recording by itself and stays locked to the beat.</p><h3>Clear</h3><p>Empties the current slot.</p></div></div>
<h3>Best uses</h3><ul><li><b>Build-up:</b> Length 4 BARS. Sweep Filter Freq up while you raise Halo's Mix.</li><li><b>Tape stop:</b> Pitch on Sway. Pull Rate from UNISON down to -12 ST in one quick move.</li><li><b>Echo throw on one word:</b> flick Halo's Amount up and straight back.</li><li><b>Scratched loop:</b> Layers on Halo. Move Time in jumps, then set Speed to 2 x.</li></ul>
<p class="note">Gestures are saved with your project and presets. If knobs move by themselves, GEST PLAY is on.</p>''' % unit("PERFORM", 1))

    page('''<h2 id="perform">The PERFORM page</h2>%s<p class="cap">Capture, Gesture, Filter and Master, side by side. The minus and plus buttons step through choices.</p>
<div class="cols"><div><h3>Filter</h3><p>One filter for the whole rack, after the pedals.</p><p><b>Mode:</b> OFF, TILT (darker or brighter), LOW PASS or HIGH PASS.<br><b>Freq:</b> where it works.<br><b>Reso:</b> a peak at that point, for sweeps that speak.<br><b>Envelope:</b> your playing moves the filter, up to the right and down to the left.</p>
<p><b>Best uses:</b> LOW PASS with Reso around 45%% for drops. HIGH PASS for build-ups. For an auto-wah on bass, use LOW PASS with Freq around 200 Hz and Envelope at +40%%.</p></div>
<div><h3>Master</h3><p><b>Input:</b> level into the rack. More input means more drive.<br><b>Output:</b> level out. It doesn't change the sound.<br><b>Mix:</b> your clean sound against the whole rack. Try 30 to 50%% on a drum bus.</p>
<p><b>Bypass mode:</b><br>TRAILS lets echoes ring out after you bypass.<br>BUFFERED stops them at once.<br>TRUE passes your sound through untouched, bit for bit.</p></div></div>''' % img("b/TUI-2-PERFORM.png", up=1.7, alt="PERFORM page"))

    page('''<h2 id="setup">The SETUP page</h2>%s<div class="cols"><div><h3>Pedal levels</h3><p>The volume of each pedal, from -24 to +12 dB. Use it to keep a pedal equally loud when it's on and off, or to push the next one harder.</p>
<h3>Capture setup</h3><p>See <a href="#capture">Capture</a>.</p><h3>Tempo</h3><p><b>Source:</b> HOST follows the MPC, TAP follows the TAP button, MANUAL uses the knob. Pressing TAP switches to TAP for you.<br><b>Knob Sync:</b> TEMPO makes Rate and Time step through note values, such as 1/8 or 1/4T. FREE lets them move smoothly.<br><b>Time Glide:</b> how slowly echo times slide to a new value. Longer gives bigger pitch swoops.</p></div>
<div><h3>System</h3><p><b>Input type:</b></p>%s<p><b>Finish:</b> seven looks. They don't change the sound.<br><b>Width:</b> mono at 0%%, normal at 100%%, extra wide at 200%%.<br><b>Low cut:</b> removes rumble before the pedals, up to 500 Hz. It works on everything going in, so use it when the rack is on a reverb or echo send: about 150 Hz keeps the low end clean.</p></div></div>''' % (img("b/TUI-3-SETUP.png", up=1.7, alt="SETUP page"),
        table(["Setting", "For", "Level"], [("GUITAR", "A guitar or bass straight into the MPC", "+12 dB"), ("LINE", "Synths, samples, most tracks", "0 dB"), ("HOT", "Loud synths and samples", "-6 dB"), ("FULL MIX", "A finished beat or master", "-10 dB")])))

    job = lambda t, ps, tips: "<div class='job'><h3>%s</h3><p><b>Start with:</b> %s</p><ul>%s</ul></div>" % (t, ", ".join("<i>%s</i>" % x for x in ps), "".join("<li>%s</li>" % x for x in tips))
    page('<h2 id="best">Best uses, by job</h2>' + "".join([
        job("Drums and breaks", ["DRM Glue And Air", "DRM Tape Smash", "DRM Crushed Room"], ["Put Press last with Mix near the middle. You keep the punch and gain the size.", "For a room that breathes, use order H &gt; E &gt; S &gt; G: Hall at ROOM, then a little Drive.", "Leave Low Cut off on a whole drum bus. It works on everything going in, so it thins the kick as well."]),
        job("Bass and 808s", ["BAS Warm Box", "BAS Growl", "BAS Octave Fuzz"], ["Keep Ember's Mix between 40 and 70% so the low end stays solid under the grit.", "Drive at DARK 10 makes a bass heard on a phone without getting thin."]),
        job("Samples and lo-fi", ["LOFI Thrift Store", "LOFI Dead Motor", "LOFI Night Station"], ["Fourtrack at about 50%, then the PERFORM page's filter on LOW PASS to take off more top. It's the fastest way to make a clean sample sound found.", "Vibrato with Drift above 60% is warped vinyl. Keep Amount near 20 cents."]),
        job("Vocals", ["VOX Double Take", "VOX Tape Throw", "VOX Phone Call"], ["Silk at about 30%, then Double at about 20 ms late, then a PLATE at 20 to 25% Amount.", "For a throw, leave Tape on with Mix low and use Gesture to push Amount on the last word."])]))
    page("".join([
        job("Keys, synths and pads", ["SYN Seasick Keys", "SYN Slow Phase", "AMB Endless Cloud"], ["Phaser at 10 stages with a slow Rate turns a static pad into a moving one.", "Swell into a CLOUD makes any chord a string section.", "Turn Knob Sync on and chop with Tremolo at 1/16."]),
        job("Guitar", ["GTR Edge", "GTR Tape Slap", "GTR Bow"], ["Set the input type to GUITAR first. These presets do it for you, so they're loud on anything else.", "Use Sens as your guitar's volume knob: lower to clean up, higher to break up."]),
        job("Full mix", ["MIX Silk Bus", "MIX Fourtrack Bounce", "MIX Low Pass Drop"], ["Set the input type to FULL MIX, and bring Output back up by 6 to 8 dB.", "Small moves only: Silk under 30%, Fourtrack under 40%.", "Leave Width at 100% if the track will be played in a club."]),
        job("Playing live", ["PRF Freeze Pad", "PRF Bar Looper", "PRF Filter Hands"], ["Set Gesture and Capture lengths in bars, so everything lands on the beat.", "Leave Bypass mode on TRAILS. Echoes ring out instead of stopping dead.", "Prepare four gestures, one in each slot, and switch between them."])]) +
        '<h3>Two rules of thumb</h3><p>If a sound gets smaller when you add an effect, turn that pedal\'s Mix down before you touch anything else. If it gets messy, turn the pedals off one at a time and leave off any you don\'t miss.</p>')

    kinds = [("INIT", "Starting points"), ("DRM", "Drums"), ("SYN", "Synths and keys"), ("BAS", "Bass"), ("GTR", "Guitar"), ("VOX", "Vocals"), ("MIX", "Full mix"), ("LOFI", "Lo-fi"), ("AMB", "Ambient"), ("GLT", "Glitch"), ("PRF", "Performance")]
    ps = presets(); cell = lambda k: '<div class="kind"><h4>%s <span>%s</span></h4>%s</div>' % (k[0], k[1], "".join("<p><b>%s</b> %s</p>" % (E(n), E(u) + (". Press Capture" if c else "")) for a, n, u, c in ps if a == k[0]))
    page('<h2 id="presets">Presets</h2><p>%d presets come with the rack. The first letters say what they\'re for. Save your own with the MPC\'s preset browser. Your gestures and your finish are saved too.</p><div class="kinds">%s</div>' % (len(ps), "".join(cell(k) for k in kinds)), "presets")

    names = ["Boutique", "Blackout", "Bare Metal", "Vintage", "Candy", "Copper", "Midnight"]
    page('<h2 id="finishes">Rack finishes</h2><p>Choose one on the SETUP page, under System. Factory presets never change your choice.</p><div class="fin">%s</div>' % "".join("<figure>%s<figcaption>%s</figcaption></figure>" % (img("fin%d/TUI-1-PEDALS.png" % i, up=0.62, alt=n), n) for i, n in enumerate(names)))

    page('<h2 id="help">If something seems wrong</h2>' + table(["What happens", "What to do"], [
        ("Prism Rack 2 isn't in the list", "Check MPC OS 3.10.1 or later, and both switches in Preferences &gt; Enhancements (Beta). The plugin's folder belongs in VST2 Plugins at the top of the drive. Then restart the MPC."),
        ("Knobs move by themselves", "GEST PLAY is on. Press it to stop."),
        ("I hear a loop, but not what I'm playing", "CAPTURE is on and Live is at 0%. Press CAPTURE again, or turn Live up."),
        ("An echo keeps growing", "Amount is at the very top, where Bucket, Tape and Layers run away on purpose. Turn it down, or tap the pedal's foot switch: the echo then dies away."),
        ("A quiet hiss when nothing plays", "That's Fourtrack, Static or a high setting of Press. Turn that pedal off, or lower its Amount."),
        ("A preset is far too loud", "GTR presets expect a guitar. On the SETUP page, set the input type back to LINE."),
        ("Rate and Time move in steps", "Knob Sync is set to TEMPO. Set it to FREE on the SETUP page."),
        ("The tempo is wrong", "Tempo Source is TAP or MANUAL. Set it back to HOST."),
        ("The sound feels late", "Fourtrack, Faulty and Vibrato delay it by about 10 ms or more, and Pitch by up to 50 ms. Turn them off while you record."),
        ("Crackles or dropouts", "Turn off pedals you aren't using. A pedal that's off uses almost no processing power.")], "help") +
        '''<h3>Good to know</h3><ul><li>The MPC doesn't pass MIDI to effects, so the rack can't be played or clocked by MIDI directly. It follows the MPC's own tempo, and the MPC can automate every control.</li><li>Prism Rack 2 and the first Prism Rack can be on the same MPC. Old projects keep using the old one.</li><li>Sounds saved in version 2.0.0 will change in 2.1.0, because several knobs now do something else.</li></ul>
<p class="legal">Prism Rack 2 is an independent design by Brito Worx, in the spirit of boutique four-part effect pedals. It isn't made or approved by any pedal company, and doesn't claim to sound identical to any product. Akai and MPC are trademarks of their owner.</p>''')

    for k, body in enumerate(P, 1):                                   # page numbers in the contents
        for i in re.findall(r'<h2 id="(\w+)"', body):
            P[1] = P[1].replace('<a href="#%s">' % i, '<i>%d</i><a href="#%s">' % (k, i))
    font = lambda n, f, w=400: "@font-face{font-family:'%s';font-weight:%d;src:url(data:font/ttf;base64,%s)}" % (n, w, base64.b64encode(open(os.path.join(ROOT, "tools", "fonts", f), "rb").read()).decode())
    css = font("Head", "saira-condensed.ttf") + font("Logo", "righteous.ttf") + '''
@page{size:Letter;margin:0}*{box-sizing:border-box}body{margin:0;font:10.2pt/1.46 Inter,sans-serif;color:#22252a;-webkit-print-color-adjust:exact}
section{width:8.5in;height:11in;padding:.62in .7in .55in;page-break-after:always;position:relative;overflow:hidden;counter-increment:p}section:not(.cover)::after{content:"Prism Rack 2   " counter(p);position:absolute;right:.7in;bottom:.3in;font-size:8pt;color:#8a8f97;white-space:pre}
h1,h2,h3,h4{font-family:Head;font-weight:400;line-height:1.1;margin:0}h2{font-size:27pt;margin-bottom:.13in}h2 small{font-size:14pt;color:#777d86;margin-left:.06in}h2.cont{font-size:20pt}h3{font-size:14pt;margin:.15in 0 .04in}h4{font-size:12pt;margin:0 0 .03in}h4 span{color:#777d86}
p{margin:0 0 .08in}ul,ol{margin:0 0 .08in;padding-left:.22in}li{margin-bottom:.045in}a{color:inherit}img{display:block;width:100%;border-radius:5px}
.cover{background:#121317;color:#f3f1ec;padding:1.5in .7in}.cover h1{font:400 58pt/1 Logo;margin:.65in 0 .08in}.cover .sub{font:400 24pt Head;color:#e9b25c}.cover .by{margin-top:.5in;color:#a9adb5;font-size:11.5pt}.hero img{border-radius:8px}
.toc{columns:2;column-gap:.4in;font-size:11.5pt;margin-bottom:.25in}.toc a{text-decoration:none}.toc li{margin-bottom:.07in}.steps li{margin-bottom:.07in}.lead{font-size:12.5pt;line-height:1.4}
.pic{position:relative;margin:.08in 0 .12in}.mark{position:absolute;transform:translate(-50%,-50%);min-width:.2in;height:.2in;border-radius:.1in;background:#ffd34d;color:#17181b;font:700 8.5pt/.2in Inter;text-align:center;box-shadow:0 0 0 1.5px #17181b}
.cols{display:grid;grid-template-columns:1fr 1fr;gap:0 .35in}.keys{font-size:9.6pt;padding-left:.27in}.two{display:grid;grid-template-columns:2.55in 1fr;gap:.32in;margin-top:.08in}.two.unit{grid-template-columns:2.35in 1fr}.two.ped{grid-template-columns:2.3in 1fr}.two h3:first-child{margin-top:0}
.cap{font-size:8.8pt;color:#666c75;margin-top:.06in}table{width:100%;border-collapse:collapse;margin:.04in 0 .1in;font-size:9.3pt;line-height:1.36}th{font:400 10pt Head;text-align:left;color:#777d86;border-bottom:1.5px solid #cfd2d7;padding:.02in .08in .03in 0}td{vertical-align:top;border-bottom:1px solid #e4e6e9;padding:.045in .1in .045in 0}
.fxs td:first-child{width:.95in}.fxs td:last-child{width:2.35in}.fx{border-left:4px solid;padding-left:.16in;margin-bottom:.17in}.fx h3{margin:0 0 .03in}.fx p{margin-bottom:.03in}.try{margin-bottom:0}.try td:first-child{width:2.5in}.try i{color:#777d86;font-size:8.6pt}
.job{margin-bottom:.12in}.job h3{color:#a34a1c}.note{background:#f4f1ea;border-radius:5px;padding:.08in .12in}.kinds{columns:2;column-gap:.35in}.kind{break-inside:avoid;margin-bottom:.12in}.kind p{margin:0 0 .022in;font-size:8.8pt;line-height:1.34;color:#5b6069}.kind p b{color:#22252a}
.fin{display:grid;grid-template-columns:1fr 1fr;gap:.12in .25in}figure{margin:0}figcaption{font:400 11.5pt Head;margin-top:.02in}.help td:first-child{width:2.1in;font-weight:600}td b{white-space:nowrap}.cols td:last-child,.cols td:first-child{white-space:nowrap}.toc li{padding-right:.35in;position:relative}.toc i{position:absolute;right:.1in;font-style:normal;color:#777d86}.legal{font-size:8.3pt;color:#777d86;margin-top:.2in}'''
    open(OUT, "w").write('<!doctype html><html lang="en"><meta charset="utf-8"><title>Prism Rack 2 User Manual</title><style>%s</style><body>%s</body></html>' % (css, "".join(P)))
    print(len(P), "pages,", len(ps), "presets")


if __name__ == "__main__":
    main()
