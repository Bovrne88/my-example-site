# Prism Rack 2

Four pedals in a rack for Akai MPC standalone hardware, by **Brito Worx**.

Twenty effects in four pedals, in any order, with a looper you never have to arm
(**Capture**), knob movements that play themselves back (**Gesture**), and a master
filter. It is an independent design in the spirit of boutique four-part multi-effect
pedals. All sound code was written from scratch for this plugin. It is not made or
approved by any pedal company, and it does not claim to sound identical to any product.

## Needs

- MPC OS **3.10.1 or later**
- **Preferences → Enhancements**: *Enable Enhancements* and *External Plugin Support* on

Works on 32-bit and 64-bit MPCs. It installs beside the first Prism Rack: both can be
on the MPC at once, and old projects keep using the old one.

## Install

Copy the folder `Brito Worx - VST - Prism Rack 2` into `VST2 Plugins` on your drive
(create that folder at the top level if needed) and restart the MPC. Load it as an
insert effect.

## The pedals

Every pedal works the same way:

- **Display**: tap it and pick an effect from the list.
- **Amount**: from barely there to extreme.
- **Main knob**: Tilt, Rate, Time or Tone.
- **Behaviour knob**: *Sens* on Ember (how hard the input hits the circuit), *Drift* on the others (how unsteady it is).
- **Mix**: clean to effect. On Halo, and on Sway's Double, noon is full clean plus full effect.
- **Foot switch**: tap the foot of the pedal. The left LED shows it is on; the right jewel follows the sound.

| Pedal | Effect | What it does | Amount |
|---|---|---|---|
| **Ember** (character) | Drive | Two soft stages with a mid push; cleans up when you play softly | gain |
| | Silk | Gentle levelling, warmth, a lifted top | more of all three |
| | Fuzz | Gated, uneven fuzz. Low Sens starves it until it sputters | gain, then an octave up |
| | Wail | Drive into a resonance that follows your playing | resonance, then howling |
| | Swell | Every note fades in | fade time |
| **Sway** (movement) | Double | A second take beside you, never quite in time | looser and wider |
| | Vibrato | Pitch bend | depth in cents |
| | Phaser | Six stages | depth, then feedback |
| | Tremolo | Level pulsing | depth, then hard chopping |
| | Pitch | Interval from −12 to +12; Rate makes it jump between the interval and you | interval |
| **Halo** (space) | Bucket | Dark analogue-style echo, rougher at long times | repeats; the last few % run away |
| | Tape | Three-head tape echo | repeats; the last few % run away |
| | Hall | Reverb. Time is the room size | decay, 0.5 s to endless |
| | Layers | Grabs phrases and piles them up. Drift adds reversed and octave layers | repeats per layer |
| | Reverse | Plays you backwards | repeats |
| **Grain** (texture) | Filter | Tone: low pass ← open → high pass. Drift sweeps it | resonance and bite |
| | Squash | Heavy compression that pulls up the room noise | how hard |
| | Cassette | Worn tape: wobble, hiss, lost treble | wear |
| | Broken | Dropouts, stuck grains, a sagging motor | how often |
| | Static | A radio station drifting out of reach | distance |

**Pedal order**: tap the order in the top display and pick one of 24. E, S, H, G are the
pedals' initials. The window on each pedal shows its place in the chain.

## Top unit

- **Capture**: holds what you *just* played. Press again to let go.
- **Gest Rec / Gest Play**: press REC, turn any knobs, press REC again. The movement loops at once and the knobs on screen turn. PLAY stops and restarts it. Recorded: Amount, main knob, behaviour knob and Mix of each pedal, Filter Freq and Reso, and master Mix.
- **Tap**: tap in time. It switches the tempo source to Tap, and the button then flashes with the beat.
- **Bypass**: the ACTIVE lamp is lit while the rack is on.

## PERFORM page

| Capture | Gesture | Filter | Master |
|---|---|---|---|
| Mode: loop, freeze, reverse, half speed | Slot 1–4 | Mode: off, tilt, low pass, high pass | Input |
| Length: 1/8 to 2 bars, or free | Speed ¼× to 4× | Freq | Output |
| Level | Length: free, or exactly 1, 2 or 4 bars locked to the beat | Reso | Mix |
| Live: how much of you stays under the loop | Clear | Envelope: your playing moves the filter, up or down | Bypass mode: trails, buffered, true |

## SETUP page

| Pedal levels | Capture setup | Tempo | System |
|---|---|---|---|
| Output level of each pedal, −24 to +12 dB | Record before or after the pedals | Source: MPC, tap, manual | Input type: guitar +12 dB, line 0, hot −6, full mix −10 |
| | Free time 50 ms – 7 s | Manual tempo | Rack finish |
| | Fade in and out | Knob sync: Rate and Time step through note values | Width 0–200 % |
| | Decay: the loop gets quieter each pass | Time glide: how slowly echo times move | Low cut, off to 500 Hz |

**Finishes**: Boutique, Blackout, Bare Metal, Vintage, Candy, Copper, Midnight. Only the
looks change, and factory presets leave your choice alone.

On every page the 16 Q-Links follow the four columns. Double-tap a knob for the large editor.

## Presets

52 built in, by kind: INIT, DRM, SYN, BAS, GTR, VOX, MIX, LOFI, AMB, GLT, PRF. GTR presets
expect a guitar straight into the MPC (input type Guitar) and are hot on line-level sounds.
Save your own with the MPC's preset browser; gestures and finish are saved too.

## Good to know

- The MPC gives effects no MIDI, so there is no MIDI clock or MIDI control inside the plugin. Tempo comes from the MPC, Tap or Manual; every control can be automated by the MPC.
- Ember's effects delay the sound by 0.3 ms, Cassette by 8 ms, Broken by about 10 ms, Pitch by up to 50 ms, Vibrato by as much as its depth needs.
- Switching a pedal off lets its echoes fade; runaway repeats and the endless hall wind down instead of ringing for ever.
- CPU: a preset uses 0.7 % of a 2.1 GHz server core on average, the heaviest four pedals 1.7 %. By the SDK's rule of thumb that is roughly 10–17 % and 25–40 % of one core on a 32-bit MPC (MPC One, Live, X). If one ever crackles, switch off a pedal you are not using: a pedal that is off costs nothing.
- True bypass is a bit-exact copy of the input. It is software, not a relay.
- On an MPC Sample (effects run there without a screen): knobs are Ember, Sway and Halo Amount; with SHIFT, Grain Amount, Halo Mix and master Mix.

## For developers

```
python <sdk>/tools/build.py <this folder> --target native      # parameter list
python tools/make_skin.py                                       # renders + layout -> skins/
python <sdk>/tools/build.py <this folder>                       # both MPC builds
sh tests/run.sh <sdk>                                           # every test
sh tests/cost.sh <sdk>                                          # work per effect, needs valgrind
sh tools/render_all.sh                                          # 3D artwork, about an hour (pip install bpy numpy pillow)
sh tools/preview.sh <sdk> /tmp/preview                          # draw the pages on a computer
```

`tests/golden.cpp` records every effect so an optimisation can be proved not to change the sound.

`src/fx` effects · `src/core` pedal, capture, gesture, DSP blocks · `tools/layout.py` every
position on screen, shared by the renderer and the touch zones.

MIT licence. Lettering: Shrikhand, Righteous, Bungee, Barlow Condensed and Saira Condensed (SIL Open
Font License), Yellowtail (Apache 2.0); licences in `tools/fonts`.
