"""layout.py - every position on the Prism Rack 2 screens, in MPC pixels.

Shared by render_scene.py (the 3D renders) and make_skin.py (touch zones and
live text), so the picture and the controls can never drift apart.

A page is 1280 x 628. SPDX-License-Identifier: MIT
"""
W, H = 1280, 628

# ---- PEDALS page ---------------------------------------------------------------------------
EAR_W = 27                                   # rack ears, left and right
TOP = (30, 5, 1250, 97)                      # the 1U master unit (x0, y0, x1, y1)
PED_X = [34, 342, 650, 958]
PED_Y, PED_W, PED_H = 105, 288, 518
# inside a pedal (local pixels)
LCD = (14, 57, 274, 111)
SLOT = (236, 14, 274, 48)                    # order digit window
KNOB_CX = [78, 210]
KNOB_CY = [188, 338]
KNOB_D = 92                                  # knob skirt diameter
KNOB_BOX = 128                               # film strip frame (knob + its shadow)
KNOB_S_D, KNOB_S_BOX = 74, 104               # the smaller knob on the unit pages
CAP_DY = -62                                 # caption centre above the knob centre
VAL_W, VAL_H, VAL_DY = 112, 27, 64           # value window, centre below the knob centre
FOOT = (144, 465)
FOOT_D = 72
LED = (52, 465)
ACT = (236, 465)                             # activity jewel

PEDALS = [
    dict(code="A", name="Ember", role="CHARACTER", font="shrikhand", size=36, caps=("AMOUNT", "TILT", "SENS", "MIX")),
    dict(code="B", name="Sway", role="MOVEMENT", font="yellowtail", size=48, caps=("AMOUNT", "RATE", "DRIFT", "MIX")),
    dict(code="C", name="Halo", role="SPACE", font="righteous", size=39, caps=("AMOUNT", "TIME", "DRIFT", "MIX")),
    dict(code="D", name="GRAIN", role="TEXTURE", font="bungee", size=30, caps=("AMOUNT", "TONE", "DRIFT", "MIX")),
]

# master unit (page pixels)
M_LCD = (170, 14, 612, 88)                   # chain drop-down + status
M_BTN_Y = 51                                 # centre of the round buttons
M_BTN = {"capture": 662, "rec": 738, "play": 814, "tap": 890}
M_BTN_D = 54
M_METER = (936, 14, 1064, 88)
M_BYPASS = (1112, 51)
M_BYPASS_D = 62
M_BYPLED = 1186

# ---- UNITS pages (PERFORM, SETUP): four half-rack modules, a display and four slots each -----
UNIT_X = [34, 342, 650, 958]
UNIT_W, UNIT_Y, UNIT_H = 288, 5, 618
DISP = (14, 40, 274, 138)                    # display window, local to the unit
SLOT_Y = [146, 262, 378, 494]                # top of each slot, local to the unit
SLOT_H = 116
# knob slot
SK_C = (64, 60)                              # knob centre, local to the slot
SK_CAP = (124, 32)                           # caption, left aligned
SK_WIN = (120, 48, 274, 86)
# stepper slot: minus, value window, plus
ST_CAP = (144, 20)
ST_MINUS, ST_PLUS, ST_D = (42, 70), (246, 70), 54
ST_WIN = (78, 50, 210, 90)
# single button slot
SB_C, SB_D = (144, 70), 58

UNITS = {
    "perform": [
        ("CAPTURE", [("step", "Cap Mode", "MODE"), ("step", "Cap Length", "LENGTH"), ("knob", "Cap Level", "LEVEL"), ("knob", "Cap Live", "LIVE")]),
        ("GESTURE", [("step", "Gest Slot", "SLOT"), ("step", "Gest Speed", "SPEED"), ("step", "Gest Sync", "LENGTH"), ("button", "Gest Clear", "CLEAR")]),
        ("FILTER", [("step", "Filter", "MODE"), ("knob", "Filter Freq", "FREQ"), ("knob", "Filter Reso", "RESO"), ("knob", "Filter Env", "ENVELOPE")]),
        ("MASTER", [("knob", "Input", "INPUT"), ("knob", "Output", "OUTPUT"), ("knob", "Mix", "MIX"), ("step", "Bypass Mode", "BYPASS MODE")]),
    ],
    "setup": [
        ("PEDAL LEVELS", [("knob", "Ember Level", "EMBER"), ("knob", "Sway Level", "SWAY"), ("knob", "Halo Level", "HALO"), ("knob", "Grain Level", "GRAIN")]),
        ("CAPTURE SETUP", [("step", "Cap Point", "RECORD FROM"), ("knob", "Cap Time", "FREE TIME"), ("knob", "Cap Fade", "FADE"), ("knob", "Cap Decay", "DECAY")]),
        ("TEMPO", [("step", "Tempo Src", "SOURCE"), ("knob", "Manual BPM", "MANUAL"), ("step", "Sync", "KNOB SYNC"), ("knob", "Glide", "TIME GLIDE")]),
        ("SYSTEM", [("step", "Input Cal", "INPUT TYPE"), ("step", "Finish", "FINISH"), ("knob", "Width", "WIDTH"), ("knob", "Low Cut", "LOW CUT")]),
    ],
}
