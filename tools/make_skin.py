#!/usr/bin/env python3
"""Pumpz skin: writes skins/ (TUI.json, Q-Links.json, every PNG) from code, plus page previews.

THE RACK (top of every tab) is a 1U two-channel dynamics unit: slate face, black ears, seven small black knobs and five
push switches per channel, LED rows for gain reduction and level, a gate lamp pair. Everything on it is live (film
strips, not touch targets: the knobs are 40 px). It carries PUMPZ and the Greasy.wtf mark (tools/gc_mark.py), no maker
or product name.

THE DISPLAY (below) is one smoked dot-matrix LED panel. Along its top runs the scope: 20 columns of dots, red hanging
down for what the compressor takes away, green / yellow / red standing up for what came in. Under it sixteen cells in
four Q-Link columns (read top to bottom): title, LED bar, value. Titles and values are the same 5 x 7 dot-matrix font;
the values are film strips with one frame per knob position, from the plugin's own text (build/display.json).

Tabs: COMP (channel A or both, plus link, side chain, level), CH B, REAR (side chain jack, ghost kick, circuit), BENT.

Usage:  make_skin.py [<build/params.json> [<out skins dir>]] [--preview <dir>]
"""
import argparse
import hashlib
import json
import math
import os
import shutil
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
PROJ = os.path.dirname(HERE)
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(os.environ.get("MPC_SDK") or os.path.join(HERE, "..", "..", ".."), "tools"))
from gen_ui import (Obj, obj, dump_json, entry, component_definition, action, knob_filmstrip_data,  # noqa: E402
                    button_data, knob_overlay_data, overlay_component)
import gc_mark  # noqa: E402  the Greasy.wtf mark
import bent_board  # noqa: E402
import bent_spec  # noqa: E402
from rack_art import (S, SS, F_ARCH, F_BCBI, GLYPHS, blur_shadow, dm_draw, ear_slot, fit_text, linear, mix,  # noqa: E402
                      panel_paint, paste_mask, printed, rgba, argb, strip_of, font, F_SEMI)

NAME = "Pumpz"
W, HT = 1280, 628
PINFO, P, DISPLAY = {}, {}, {}

# ---- palette ------------------------------------------------------------------------------------------------------
FACE_HI, FACE_LO = (64, 66, 80), (44, 46, 57)             # the slate face
EAR = (25, 25, 30)
LEGEND = (228, 228, 232)
BOX, BOX_INK = (146, 146, 163), (24, 23, 36)
RULE = (142, 142, 152)
RED, YEL, GRN = (240, 62, 50), (236, 202, 64), (140, 214, 84)
S_RED, S_YEL, S_GRN = (212, 62, 52), (206, 172, 64), (104, 164, 78)   # the scope and the bars: a step softer than the lamps
OFF = (47, 49, 54)                                        # an unlit dot on the glass
GLASS_HI, GLASS_LO = (25, 26, 30), (17, 18, 21)
TITLE_COL = (170, 172, 184)
VALUE_COL = (246, 244, 236)
CELL_LINE = (56, 58, 66)
BEZEL = (12, 13, 15)

# ---- the rack: rack-local pixels. Millimetres of a 482.6 x 44.45 mm face, a little taller for the screen ----------
RX, RY, RW, RH = 6, 6, 1268, 140
MX, MY = RW / 482.6, RH / 44.45
CH_B = 210.3
KNOB_MM = [57.66, 81.71, 105.74, 129.7, 153.71, 204.86, 228.88]
KNOB_LEG = ["THRESHOLD", "RATIO", "ATTACK", "RELEASE", "OUTPUT", "THRESHOLD", "RATE"]
BOX_MM = [(45.76, 69.56), (69.56, 93.86), (93.86, 117.61), (117.61, 141.8), (141.8, 165.63), (192.82, 216.9), (216.9, 240.87)]
TICKS = [7, 6, 5, 5, 5, 7, 5]
KNOB_Y = 63.0
KNOB_F, KNOB_FRAMES = 40, 65
SW_MM = [(173.0, 0), (187.03, 0), (173.0, 1), (187.03, 1)]
SW_Y = (62.0, 108.0)
SW_W, SW_H = 24, 12
SW_TXT = [("PEAK", "RMS"), ("HARD", "SOFT"), ("INPUT", "OUTPUT"), ("BYPASS", "COMP")]
SW_PARAM = ["Detector", "Knee", "Meter", "Bypass"]
LINK_MM = 248.63
LED_Y = 108.0
LED_PITCH = 11.8
LED_H = 16
GR_X, IO_X, GATE_X = 129.0, 284.0, 524.0                  # first lamp of each row, channel A
GR_NUM = {0: "30", 4: "12", 7: "5", 11: "1"}
IO_NUM = {0: "-30", 5: "-6", 8: "0", 11: "+6"}
IO_COL = [GRN] * 6 + [YEL] * 3 + [RED] * 3


def mm(x):
    return x * MX


# ---- the display --------------------------------------------------------------------------------------------------
MOD = (6, 152, 1274, 622)
GLASS = (16, 174, 1264, 614)
CELL_W, CELL_H = 288, 76
COL_X = [28, 340, 652, 964]
ROW_Y = [288, 369, 450, 531]
SC_X, SC_Y, SC_W, SC_H, SC_COLS = 40, 182, 60, 96, 20     # the scope: 20 columns of 10 x 16 dots, 6 px pitch
CUT_ROWS, LEVEL_ROWS = 7, 9
TX, T_Y, BAR_Y, V_Y = 10, 7, 34, 48
BAR_SEG, BAR_FRAMES = 34, 35
CP = 17                                                   # character pitch: 5 dots of 3 px and a gap
VAL_H = 21

TITLES = {"Gate": "GATE", "Low Cut": "SIDE CHAIN CUT", "Side Chain": "SIDE CHAIN", "Op Level": "REAR LEVEL", "VCA": "VCA CHIP",
          "Listen": "LISTEN TO IT", "Thump": "VCA THUMP", "Hiss": "NOISE FLOOR", "Input": "INPUT TRIM", "Level": "FINAL LEVEL",
          "Kick Rate": "GHOST KICK", "Mix": "DRY / WET", "Meter": "LEVEL LAMPS", "Gate Rate": "GATE RATE", "Knee": "KNEE"}
# what the bar means: red = it takes away, green = level, white = neither
WARM = {"Threshold", "Ratio", "Attack", "Release", "Gate", "Gate Rate"}
COOL = {"Output", "Input", "Level", "Mix", "Kick Level"}

TABS = [
    dict(id="comp", name="COMP", fk=0, cap="CHANNEL A  (BOTH CHANNELS WHILE LINKED)",
         cols=[["Threshold", "Ratio", "Attack", "Release"], ["Output", "Detector", "Knee", "Bypass"],
               ["Gate", "Gate Rate", "Input", "Mix"], ["Stereo Link", "Side Chain", "Meter", "Level"]]),
    dict(id="chb", name="CH B", fk=1, cap="CHANNEL B  (THE RIGHT SIDE, IN DUAL MONO)",
         cols=[["B Threshold", "B Ratio", "B Attack", "B Release"], ["B Output", "B Detector", "B Knee", "B Bypass"],
               ["B Gate", "B Gate Rate", "B Meter", "Stereo Link"]]),
    dict(id="rear", name="REAR", fk=2, cap="SIDE CHAIN JACK   \u00b7   GHOST KICK   \u00b7   CIRCUIT",
         cols=[["Side Chain", "Low Cut", "Listen", "Op Level"], ["Kick Rate", "Kick Level", "Kick Length", "Kick Shift"],
               ["VCA", "Hiss", "Thump"]],
         notes=[(3, ["SIDE CHAIN", "", "CLOCK: A KICK YOU", "NEVER HEAR DUCKS", "THE SOUND IN TIME", "WITH THE MPC.", "",
                     "SC 1-4: YOUR REAL", "KICK. PUT DUALBANK", "SC SEND ON ITS", "TRACK AND PICK THE", "SAME SC ON BOTH."])]),
]
BENT = dict(id="bent", name="BENT", fk=3)
CHB_NOTE = {1: ["LINKED", "", "CHANNEL A SETS", "BOTH SIDES NOW,", "SO THE DIMMED", "KNOBS REST.", "", "TURN STEREO LINK", "OFF TO RUN THE", "TWO SIDES APART."],
            0: ["DUAL MONO", "", "LEFT GOES THROUGH", "CHANNEL A, RIGHT", "THROUGH CHANNEL", "B, EACH WITH ITS", "OWN SETTINGS."]}


def H(p):
    return "Parameter %d" % P[p]


# ------------------------------------------------------------------------------------------------------------------
# dot-matrix text
# ------------------------------------------------------------------------------------------------------------------
def dm_text(im, x, y, text, col, pitch=3, dot=2.6):
    """5 x 7 dot-matrix text, drawn at 4x so a dot can be a fraction of a pixel."""
    K = 4
    for ch in text:
        if ch not in GLYPHS:
            sys.exit('make_skin: no glyph for "%s" in "%s"' % (ch, text))
    cp = CP if pitch == 3 else 6 * pitch
    big = Image.new("RGBA", (int(len(text) * cp + 5) * K, int(7 * pitch + 5) * K), tuple(col) + (0,))
    dm_draw(ImageDraw.Draw(big), K, K, text, rgba(col), pitch=pitch * K, dot=dot * K, cp=cp * K)
    im.alpha_composite(big.resize((big.width // K, big.height // K), Image.BOX), (int(x) - 1, int(y) - 1))


def key_of(texts, pre):
    return "%s_%s.png" % (pre, hashlib.md5("|".join(texts).encode()).hexdigest()[:8])


def value_width(texts):
    return max(len(t) for t in texts) * CP


def value_strip(texts):
    w = value_width(texts)
    fr = []
    for t in texts:
        im = Image.new("RGBA", (w, VAL_H), VALUE_COL + (0,))
        dm_text(im, 1, 0, t, VALUE_COL, dot=2.9)
        fr.append(im)
    return strip_of(fr)


def base_name(p):
    return p[2:] if p.startswith("B ") else p


def texts_of(p):
    i = PINFO[p]
    if str(P[p]) in DISPLAY:
        return [t.upper() for t in DISPLAY[str(P[p])]]
    return ["OFF", "ON"] if i["kind"] == "bool" else [str(c).upper() for c in i["choices"]]


def title_of(p):
    b = base_name(p)
    return TITLES.get(b, b.upper())


def bar_of(p):
    b = base_name(p)
    if PINFO[p]["kind"] in ("bool", "choice"):
        return "pick%d" % len(texts_of(p))
    if b in ("Output", "Kick Shift"):
        return "bi_" + ("grn" if b == "Output" else "wht")
    return "uni_" + ("red" if b in WARM else "grn" if b in COOL else "wht")


BAR_COL = {"red": S_RED, "grn": S_GRN, "wht": (206, 206, 214)}


def bar_strip(kind):
    """The LED bar: 34 segments, lit from the left or out from the centre; for a list, one lit block per choice."""
    fr = []
    if kind.startswith("pick"):
        n = int(kind[4:])
        for f in range(n):
            im = Image.new("RGBA", (CELL_W, 8), (0, 0, 0, 0))
            d = ImageDraw.Draw(im)
            w = (BAR_SEG * 8 - 2 - (n - 1) * 6) / n
            for k in range(n):
                x = TX + k * (w + 6)
                d.rectangle([int(x), 1, int(x + w) - 1, 6], fill=rgba(S_YEL if k == f else OFF))
            fr.append(im)
        return strip_of(fr), n
    mode, col = kind.split("_")
    mid = BAR_SEG // 2
    for f in range(BAR_FRAMES):
        im = Image.new("RGBA", (CELL_W, 8), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        for s in range(BAR_SEG):
            on = s < f if mode == "uni" else (mid <= s < f or f <= s < mid or (f == mid and s in (mid - 1, mid)))
            x = TX + s * 8
            d.rectangle([x, 1, x + 5, 6], fill=rgba(BAR_COL[col] if on else OFF))
        fr.append(im)
    return strip_of(fr), BAR_FRAMES


def scope_strip(cut):
    """One scope column: cut = the red rows hanging from the top, else the level rows standing on the bottom."""
    rows = CUT_ROWS if cut else LEVEL_ROWS
    fr = []
    for f in range(rows + 1):
        K = 4
        im = Image.new("RGBA", (SC_W * K, rows * 6 * K), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        for r in range(rows):
            k = r if cut else rows - 1 - r               # 0 = the row at the root
            on = k < f
            col = S_RED if cut else (S_GRN if k < 6 else S_YEL if k < 8 else S_RED)
            c = col if on else OFF
            for x in range(10):
                cx, cy = (x * 6 + 3) * K, (r * 6 + 3) * K
                rr = (2.35 if on else 1.7) * K
                d.ellipse([cx - rr, cy - rr, cx + rr, cy + rr], fill=rgba(c))
        fr.append(im.resize((SC_W, rows * 6), Image.LANCZOS))
    return strip_of(fr), rows + 1


# ------------------------------------------------------------------------------------------------------------------
# the rack
# ------------------------------------------------------------------------------------------------------------------
def rack_knob():
    """A small black knob: matte cap with a soft top light and one white line. The light stays put, the line turns."""
    K = 6
    n = KNOB_F * K
    c, R = n / 2, 14.6 * K
    sh = Image.new("L", (n, n), 0)
    ImageDraw.Draw(sh).ellipse([c - R + K, c - R + 2.2 * K, c + R + 1.6 * K, c + R + 3.4 * K], fill=255)
    shadow = blur_shadow(sh, 1.8 * K, 0.85)
    yy, xx = np.mgrid[0:n, 0:n].astype(np.float32)
    dx, dy = (xx - c) / R, (yy - c) / R
    r = np.sqrt(dx * dx + dy * dy)
    val = 17 + 26 * np.exp(-(((dx + 0.35) / 0.55) ** 2 + ((dy + 0.5) / 0.45) ** 2))
    val = np.where(r > 0.80, val * 0.55 + 30 * np.clip(-dy * 0.8 - dx * 0.4, 0, 1), val)       # the skirt's lit edge
    val = np.where((r > 0.78) & (r < 0.83), 8, val)
    a = np.clip((1 - r) * R / K + 0.5, 0, 1) * 255
    body = Image.fromarray(np.dstack([val, val, val * 1.08, a]).clip(0, 255).astype(np.uint8), "RGBA")
    fr = []
    for f in range(KNOB_FRAMES):
        im = shadow.copy()
        im.alpha_composite(body)
        t = math.radians(-90 - 150 + 300 * f / (KNOB_FRAMES - 1))
        ux, uy = math.cos(t), math.sin(t)
        ImageDraw.Draw(im).line([c + ux * R * 0.30, c + uy * R * 0.30, c + ux * R * 0.94, c + uy * R * 0.94], fill=(244, 244, 246, 255), width=int(2.1 * K))
        fr.append(im.resize((KNOB_F, KNOB_F), Image.LANCZOS))
    return strip_of(fr)


def rack_switch(down):
    """A push switch cap on a clear patch: up (out) it is taller and lit, pressed in it is lower and darker."""
    w, h = SW_W + 8, SW_H + 10
    im = Image.new("RGBA", (S(w), S(h)), (0, 0, 0, 0))
    x0, y0 = 4, 3 + (1.6 if down else 0)
    sh = Image.new("L", im.size, 0)
    off = 0.8 if down else 2.6
    ImageDraw.Draw(sh).rounded_rectangle([S(x0), S(y0 + off), S(x0 + SW_W + 1), S(y0 + SW_H + off)], radius=S(1.5), fill=255)
    im.alpha_composite(blur_shadow(sh, S(0.9), 0.9))
    hi, lo = ((74, 75, 82), (46, 47, 53)) if down else ((172, 174, 184), (118, 120, 131))
    g = linear(S(SW_W), S(SW_H), hi, lo).convert("RGBA")
    m = Image.new("L", g.size, 0)
    ImageDraw.Draw(m).rounded_rectangle([0, 0, g.width - 1, g.height - 1], radius=S(1.5), fill=255)
    im.paste(g, (S(x0), int(S(y0))), m)
    d = ImageDraw.Draw(im)
    d.line([S(x0 + 2), S(y0 + 0.6), S(x0 + SW_W - 2), S(y0 + 0.6)], fill=(255, 255, 255, 50 if down else 130), width=S(1) // 2)
    d.rounded_rectangle([S(x0), S(y0), S(x0 + SW_W), S(y0 + SW_H)], radius=S(1.5), outline=(10, 10, 12, 220), width=SS // 2)
    return im.resize((w, h), Image.LANCZOS)


def lamp(big, cx, cy, col, lit, r=3.9):
    d = ImageDraw.Draw(big)
    if lit:
        g = Image.new("RGBA", big.size, tuple(col) + (0,))
        ImageDraw.Draw(g).ellipse([S(cx - r * 1.5), S(cy - r * 1.5), S(cx + r * 1.5), S(cy + r * 1.5)], fill=rgba(col, 95))
        big.alpha_composite(g.filter(ImageFilter.GaussianBlur(S(1.6))))
        d = ImageDraw.Draw(big)
    c = col if lit else mix((16, 16, 18), col, 0.17)
    d.ellipse([S(cx - r), S(cy - r), S(cx + r), S(cy + r)], fill=rgba(c))
    hl = mix(c, (255, 255, 255), 0.55 if lit else 0.12)
    d.ellipse([S(cx - r * 0.55), S(cy - r * 0.62), S(cx + r * 0.1), S(cy - r * 0.05)], fill=rgba(hl))


def lamp_row(cols, frames, first_right):
    """All lamps of a row; frame f has f of them lit, from the right for gain reduction."""
    n = len(cols)
    w = int(math.ceil(n * LED_PITCH))
    out = []
    for f in range(frames):
        im = Image.new("RGBA", (S(w), S(LED_H)), (0, 0, 0, 0))
        for k, c in enumerate(cols):
            lamp(im, (k + 0.5) * LED_PITCH, LED_H / 2, c, (n - 1 - k if first_right else k) < f)
        out.append(im.resize((w, LED_H), Image.LANCZOS))
    return strip_of(out)


def gate_lamps():
    out = []
    for f in range(2):
        im = Image.new("RGBA", (S(48), S(LED_H)), (0, 0, 0, 0))
        lamp(im, 12, LED_H / 2, GRN, f == 0)
        lamp(im, 36, LED_H / 2, RED, f == 1)
        out.append(im.resize((48, LED_H), Image.LANCZOS))
    return strip_of(out)


def rack_base():
    big = Image.new("RGBA", (S(RW), S(RH)), (0, 0, 0, 0))
    face = panel_paint(S(RW), S(RH))
    a = np.asarray(face.convert("RGB"), np.float32)
    grain = a - np.asarray(face.convert("RGB").filter(ImageFilter.GaussianBlur(SS * 2)), np.float32)
    slate = np.asarray(linear(S(RW), S(RH), FACE_HI, FACE_LO), np.float32) + grain * 0.8
    pm = Image.new("L", big.size, 0)
    ImageDraw.Draw(pm).rounded_rectangle([0, 0, S(RW) - 1, S(RH) - 1], radius=S(3), fill=255)
    big.paste(Image.fromarray(slate.clip(0, 255).astype(np.uint8), "RGB"), (0, 0), pm)
    ears = Image.new("RGBA", big.size, (0, 0, 0, 0))
    d = ImageDraw.Draw(ears)
    for x0, x1 in ((0, 62), (RW - 62, RW)):
        d.rectangle([S(x0), 0, S(x1), S(RH)], fill=rgba(EAR))
    ears.putalpha(Image.composite(ears.getchannel("A"), Image.new("L", big.size, 0), pm))
    big.alpha_composite(ears)
    d = ImageDraw.Draw(big, "RGBA")
    d.line([S(3), S(0.5), S(RW - 3), S(0.5)], fill=(190, 192, 206, 120), width=SS)
    d.line([S(3), S(RH - 0.5), S(RW - 3), S(RH - 0.5)], fill=(0, 0, 0, 190), width=SS)
    for x, lo in ((62, 1), (RW - 62, -1)):
        d.line([S(x), S(1), S(x), S(RH - 1)], fill=(6, 6, 8, 230), width=SS)
        d.line([S(x + lo), S(1), S(x + lo), S(RH - 1)], fill=(120, 122, 136, 70), width=SS // 2)
    for x in (27, RW - 27):
        for y in (25, RH - 25):
            ear_slot(big, x, y, 36, 17)
    # brand line
    gc_mark.stamp(big, S(74), S(2.5), S(44), LEGEND)
    wm = fit_text("PUMPZ", F_ARCH, S(10.5), shear=0.16, track=SS * 0.6)
    paste_mask(big, wm, (S(128), S(5.2)), LEGEND)
    tag = fit_text("RMS / PEAK DUAL CHANNEL COMPRESSOR LIMITER WITH GATE", F_BCBI, S(7.0), track=SS * 0.35)
    paste_mask(big, tag, (S(128) + wm.width + S(14), S(7.4)), mix(LEGEND, FACE_HI, 0.18))
    # power rocker, always on
    d = ImageDraw.Draw(big, "RGBA")
    printed(big, "POWER", 91, 36, cap=5)
    d.rounded_rectangle([S(82), S(47), S(100), S(96)], radius=S(2), fill=(8, 8, 10, 255))
    big.paste(linear(S(14), S(22), (22, 22, 26), (52, 53, 60)), (S(84), S(49)))
    big.paste(linear(S(14), S(22), (40, 41, 47), (24, 24, 28)), (S(84), S(72)))
    d.line([S(91), S(54), S(91), S(62)], fill=rgba(LEGEND, 220), width=int(SS * 1.2))
    lay = Image.new("RGBA", big.size, (0, 0, 0, 0))
    lamp(lay, 91, 110, RED, True, 3.2)
    big.alpha_composite(lay)
    for c, off in ((0, 0.0), (1, CH_B)):
        d = ImageDraw.Draw(big, "RGBA")
        for (x0, x1), leg in zip(BOX_MM, KNOB_LEG):       # legend boxes and the rules under them
            a_, b_ = mm(x0 + off), mm(x1 + off)
            d.rectangle([S(a_ + 0.8), S(22), S(b_ - 0.8), S(33)], fill=rgba(BOX))
            m = fit_text(leg, os.path.join(HERE, "fonts", "Montserrat-VF.ttf"), S(5.6), weight=800)
            paste_mask(big, m, (S((a_ + b_) / 2) - m.width / 2, S(27.5) - m.height / 2), BOX_INK)
            d = ImageDraw.Draw(big, "RGBA")
        for x in sorted({v for b in BOX_MM for v in b}):
            d.line([S(mm(x + off)), S(35), S(mm(x + off)), S(90)], fill=rgba(RULE, 90), width=SS // 2)
        for k, x in enumerate(KNOB_MM):
            for t in range(TICKS[k]):
                an = math.radians(-90 - 150 + 300 * t / (TICKS[k] - 1))
                r0, r1 = 17.6, 21.6
                cx, cy = mm(x + off), KNOB_Y
                d.line([S(cx + math.cos(an) * r0), S(cy + math.sin(an) * r0), S(cx + math.cos(an) * r1), S(cy + math.sin(an) * r1)],
                       fill=rgba(LEGEND, 235), width=int(SS * 1.1))
        cxs = mm(180.0 + off)
        printed(big, "CHANNEL " + "AB"[c], cxs, 27.5, cap=6.2, weight=820)
        for (x, r), (hi, lo) in zip(SW_MM, SW_TXT):
            printed(big, hi, mm(x + off), SW_Y[r] - 20.5, cap=4.6, weight=760, col=LEGEND)
            printed(big, lo, mm(x + off), SW_Y[r] - 12.5, cap=4.6, weight=760, col=mix(LEGEND, FACE_LO, 0.35))
        # smoked windows behind the lamps, and their numbers
        o = mm(off)
        for x0, n, nums, name in ((GR_X, 12, GR_NUM, "GAIN REDUCTION dB"), (IO_X, 12, IO_NUM, "INPUT / OUTPUT dB")):
            d = ImageDraw.Draw(big, "RGBA")
            w = n * LED_PITCH
            d.rounded_rectangle([S(o + x0 - 3), S(LED_Y - 9), S(o + x0 + w + 3), S(LED_Y + 9)], radius=S(2.5), fill=(21, 22, 26, 255), outline=(8, 8, 10, 255), width=SS)
            for k, t in nums.items():
                printed(big, t, o + x0 + (k + 0.5) * LED_PITCH, 122.5, cap=4.6, weight=760)
            printed(big, name, o + x0 + w / 2, 131.5, cap=4.4, weight=700, col=mix(LEGEND, FACE_LO, 0.3))
        d = ImageDraw.Draw(big, "RGBA")
        d.rounded_rectangle([S(o + GATE_X - 1), S(LED_Y - 9), S(o + GATE_X + 49), S(LED_Y + 9)], radius=S(2.5), fill=(21, 22, 26, 255), outline=(8, 8, 10, 255), width=SS)
        printed(big, "OPEN", o + GATE_X + 11, 122.5, cap=4.4, weight=760)
        printed(big, "CLOSE", o + GATE_X + 37, 122.5, cap=4.4, weight=760)
        printed(big, "GATE", o + GATE_X + 24, 131.5, cap=4.4, weight=700, col=mix(LEGEND, FACE_LO, 0.3))
    x = mm(LINK_MM)
    printed(big, "STEREO", x, SW_Y[0] - 29, cap=4.6, weight=760)
    printed(big, "LINK", x, SW_Y[0] - 21, cap=4.6, weight=760)
    printed(big, "A = MASTER", x, SW_Y[0] - 13, cap=3.8, weight=700, col=mix(LEGEND, FACE_LO, 0.3))
    printed(big, "OUT: DUAL", x, SW_Y[0] + 15, cap=4.2, weight=700, col=mix(LEGEND, FACE_LO, 0.35))
    printed(big, "MONO", x, SW_Y[0] + 22.5, cap=4.2, weight=700, col=mix(LEGEND, FACE_LO, 0.35))
    return big.resize((RW, RH), Image.LANCZOS)


def rack_widgets():
    """The live pictures on the rack (page pixels): (strip, frames, parameter, x, y, w, h)."""
    out = []
    names = ["Threshold", "Ratio", "Attack", "Release", "Output", "Gate", "Gate Rate"]
    for c, (off, pre) in enumerate(((0.0, ""), (CH_B, "B "))):
        for x, n in zip(KNOB_MM, names):
            out.append(("knob_rack.png", KNOB_FRAMES, pre + n, RX + mm(x + off) - KNOB_F / 2, RY + KNOB_Y - KNOB_F / 2, KNOB_F, KNOB_F))
        for (x, r), n in zip(SW_MM, SW_PARAM):
            out.append(("switch_rack.png", 2, pre + n, RX + mm(x + off) - SW_W / 2 - 4, RY + SW_Y[r] - SW_H / 2 - 3, SW_W + 8, SW_H + 10))
        o = mm(off)
        w = int(math.ceil(12 * LED_PITCH))
        out.append(("lamps_gr.png", 13, "GR Lamps " + "AB"[c], RX + o + GR_X, RY + LED_Y - LED_H / 2, w, LED_H))
        out.append(("lamps_io.png", 13, "IO Lamps " + "AB"[c], RX + o + IO_X, RY + LED_Y - LED_H / 2, w, LED_H))
        out.append(("lamps_gate.png", 2, "Gate Lamp " + "AB"[c], RX + o + GATE_X, RY + LED_Y - LED_H / 2, 48, LED_H))
    out.append(("switch_rack.png", 2, "Stereo Link", RX + mm(LINK_MM) - SW_W / 2 - 4, RY + SW_Y[0] - SW_H / 2 - 3, SW_W + 8, SW_H + 10))
    return [(s, n, p, int(round(x)), int(round(y)), w, h) for s, n, p, x, y, w, h in out]


# ------------------------------------------------------------------------------------------------------------------
# page backgrounds
# ------------------------------------------------------------------------------------------------------------------
def put_rack(im, rack):
    sh = Image.new("L", im.size, 0)
    ImageDraw.Draw(sh).rectangle([RX + 2, RY + 6, RX + RW, RY + RH + 4], fill=255)
    im.alpha_composite(blur_shadow(sh, 5, 0.85))
    im.alpha_composite(rack, (RX, RY))


def note(im, lines):
    x, y = COL_X[3] + TX, ROW_Y[0] + T_Y
    dm_text(im, x, y, lines[0], TITLE_COL)
    for k, t in enumerate(lines[2:]):
        dm_text(im, x, y + 40 + k * 24, t, mix(TITLE_COL, VALUE_COL, 0.35), pitch=2.4, dot=2.1)


def tab_background(tab):
    im = linear(W, HT, (30, 31, 36), (12, 12, 15)).convert("RGBA")
    x0, y0, x1, y1 = MOD
    d = ImageDraw.Draw(im)
    d.rounded_rectangle([x0, y0, x1, y1], radius=8, fill=rgba(BEZEL), outline=(58, 60, 68, 255))
    gx0, gy0, gx1, gy1 = GLASS
    im.paste(linear(gx1 - gx0, gy1 - gy0, GLASS_HI, GLASS_LO), (gx0, gy0))
    d.rectangle([gx0 - 1, gy0 - 1, gx1, gy1], outline=(4, 4, 5, 255))
    f = font(F_SEMI, 16)
    d.text((gx0 + 14, y0 + 11), tab["cap"], font=f, fill=(196, 198, 208, 255), anchor="lm")
    x = gx1 - 14
    for t, c in (("COMING IN", S_GRN), ("TAKEN AWAY", S_RED)):
        d.text((x, y0 + 11), t, font=f, fill=(196, 198, 208, 255), anchor="rm")
        x -= d.textlength(t, font=f) + 8
        d.ellipse([x - 9, y0 + 7, x, y0 + 16], fill=rgba(c))
        x -= 30
    for c, cells in enumerate(tab["cols"]):
        for r, p in enumerate(cells):
            x, y = COL_X[c], ROW_Y[r]
            d.rounded_rectangle([x, y, x + CELL_W - 1, y + CELL_H - 1], radius=6, outline=rgba(CELL_LINE), fill=(27, 28, 33, 255))
            dm_text(im, x + TX, y + T_Y, title_of(p), TITLE_COL)
    for _c, lines in tab.get("notes", []):
        note(im, lines)
    return im


# ------------------------------------------------------------------------------------------------------------------
# TUI
# ------------------------------------------------------------------------------------------------------------------
def film(strip, n):
    return obj(("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", strip), ("numFrames", n), ("handleName", "Data"))


def picture(name, strip, n, p, box, cond=None):
    return entry(name, "Image", film(strip, n), "%d %d %d %d" % tuple(box), "No", "Hide", "Always", remap=[("Data", H(p))],
                 invalidating=["IndexedEnabling/%d/%d/%s" % (cond[0], cond[1], H(cond[2]))] if cond else None)


def cell_strips(p):
    tx = texts_of(p)
    return "bar_%s.png" % bar_of(p), key_of(tx, "v"), tx


def cell_def(p, frames):
    bar, val, tx = cell_strips(p)
    switch = PINFO[p]["kind"] == "bool"
    kids = [entry("focus", "Focus", obj(("version", 1), ("backgroundColour", "14ffffff"), ("outlineColour", "fff4f4ec"), ("backgroundInset", 2.0),
                                        ("outlineThickness", 1.0)), "0 0 %d %d" % (CELL_W, CELL_H), "No", "Show", "WhenFocussed")]
    acts = [action("Mouse Down", "Q-Link", "Data", "")]
    if switch:
        kids.append(entry("toggle", "Button", button_data("cell_on.png", "cell_off.png", 1, 1), "0 0 %d %d" % (CELL_W, CELL_H), "No", "Show", "Always"))
    else:
        # the whole cell drags (a clear Knob); the bar is a thin picture under it, so its strip stays small on the MPC
        kids.append(entry("bar", "Image", film(bar, frames[bar]), "0 %d %d 8" % (BAR_Y, CELL_W), "No", "Show", "Always"))
        kids.append(entry("touch", "Knob", knob_filmstrip_data("touch.png", 2, drag="Horizontal"), "0 0 %d %d" % (CELL_W, CELL_H), "No", "Show", "Always"))
        kids.append(entry("value", "Image", film(val, len(tx)), "%d %d %d %d" % (TX, V_Y, value_width(tx), VAL_H), "No", "Show", "Always"))
        acts.append(action("Double Click", "Show Overlay", "Data", "knob overlay"))
    acts.append(action("Enter Pressed", "Show Overlay", "Data", "knob overlay"))
    return component_definition(acts, kids, "00000000")


def scope_boxes():
    for i in range(SC_COLS):
        x = SC_X + i * SC_W
        yield "Scope Cut %d" % (i + 1), "scope_cut.png", CUT_ROWS + 1, (x, SC_Y, SC_W, CUT_ROWS * 6)
        yield "Scope In %d" % (i + 1), "scope_in.png", LEVEL_ROWS + 1, (x, SC_Y + CUT_ROWS * 6, SC_W, LEVEL_ROWS * 6)


# CH B while linked: channel A is the master, so everything but its lamps switch and STEREO LINK is dimmed
VEILS = [(COL_X[0], ROW_Y[0], CELL_W, ROW_Y[3] + CELL_H - ROW_Y[0]), (COL_X[1], ROW_Y[0], CELL_W, ROW_Y[3] + CELL_H - ROW_Y[0]),
         (COL_X[2], ROW_Y[0], CELL_W, ROW_Y[1] + CELL_H - ROW_Y[0])]


def rms_tags(tab):
    """'RMS' at the right of ATTACK and RELEASE while the detector is on RMS: the unit takes both out of the circuit."""
    pre = "B " if tab["id"] == "chb" else ""
    if tab["id"] == "rear":
        return []
    return [(pre + n, (0, 2, pre + "Detector"), (COL_X[0] + CELL_W - 132, ROW_Y[r] + V_Y, 124, VAL_H)) for n, r in (("Attack", 2), ("Release", 3))]


def tab_children(tab, defs, frames):
    ch = [picture("rack %d" % k, s, n, p, (x, y, w, h)) for k, (s, n, p, x, y, w, h) in enumerate(rack_widgets())]
    if tab["id"] == "bent":
        return ch
    ch += [picture(p, s, n, p, box) for p, s, n, box in scope_boxes()]
    for c, cells in enumerate(tab["cols"]):
        for r, p in enumerate(cells):
            bar, val, _t = cell_strips(p)
            dn = "cell_" + (("bool") if PINFO[p]["kind"] == "bool" else bar[4:-4] + "_" + val[2:-4])
            defs.setdefault(dn, cell_def(p, frames))
            ch.append(entry(p, dn, obj(("version", 1), ("handleName", "Data")), "%d %d %d %d" % (COL_X[c], ROW_Y[r], CELL_W, CELL_H), "Yes", "Hide", "Always",
                            remap=[("Data", H(p))]))
    for p, cond, box in rms_tags(tab):
        ch.append(picture(p + " rms", "tag_rms.png", 1, p, box, cond))
    if tab["id"] == "chb":
        for k, box in enumerate(VEILS):
            ch.append(picture("veil %d" % k, "veil_%d.png" % k, 1, "Stereo Link", box, (1, 2, "Stereo Link")))
        # the veil would take B Bypass's taps: a clear button on top keeps the switch working
        ch.append(entry("bypass under veil", "Button", button_data("hit_area.png", "hit_area.png", 1, 1),
                        "%d %d %d %d" % (COL_X[1], ROW_Y[3], CELL_W, CELL_H), "No", "Hide", "Always", remap=[("Data", H("B Bypass"))],
                        invalidating=["IndexedEnabling/1/2/%s" % H("Stereo Link")]))
        for v in (0, 1):
            ch.append(picture("note %d" % v, "note_link%d.png" % v, 1, "Stereo Link", (COL_X[3], ROW_Y[0], CELL_W, ROW_Y[3] + CELL_H - ROW_Y[0]), (v, 2, "Stereo Link")))
    return ch


def qrects(tab):
    return ["%d %d %d %d" % (COL_X[c] - 6, ROW_Y[0] - 6, CELL_W + 12, ROW_Y[len(cells) - 1] + CELL_H - ROW_Y[0] + 12) for c, cells in enumerate(tab["cols"])]


def build_tui(frames):
    defs, tabs, bgc = {}, [], "ff141518"
    for tab in TABS:
        tabs.append(obj(("version", 1), ("tabName", tab["name"]), ("fnKeyIndex", tab["fk"]), ("fnKeySubIndex", 0),
                        ("componentDefinition", component_definition([], tab_children(tab, defs, frames), bgc, bg_image="bg_%s.png" % tab["id"])),
                        ("qlinkBoundsData", qrects(tab))))
    bdefs, bch, brects = bent_board.tui_page(bent_spec.SPEC, H)
    defs.update(bdefs)
    tabs.append(obj(("version", 1), ("tabName", "BENT"), ("fnKeyIndex", BENT["fk"]), ("fnKeySubIndex", 0),
                    ("componentDefinition", component_definition([], tab_children(BENT, defs, frames) + bch, bgc, bg_image="bg_bent.png")),
                    ("qlinkBoundsData", brects)))
    defs["knob overlay"] = overlay_component("KnobOverlay", knob_overlay_data(False), bgc)
    repl = [obj(("key", H(p)), ("value", [str(c) for c in i["choices"]])) for p, i in PINFO.items() if i["kind"] in ("choice", "bool") and i["choices"]]
    page = obj(("version", 1),
               ("componentDefinitions", obj(("version", 2), ("importFiles", []),
                                            ("localComponentDefinitions", [obj(("key", k), ("value", v)) for k, v in defs.items()]))),
               ("replacementStrings", repl), ("info", obj(("version", 1), ("type", "CompleteDescription"))), ("tabs", tabs))
    return obj(("pageData", page))


def qmap(groups):
    m = {13 + c - 4 * r: P[p] for c, ps in enumerate(groups) for r, p in enumerate(ps)}
    return Obj(("Q-Link %d" % q, m.get(q, -1)) for q in range(1, 17))


def build_qlinks():
    groups = [t["cols"] for t in TABS] + [bent_spec.qlink_columns(bent_spec.SPEC)]
    entries = [obj(("Tab", k + 1), ("SubTab", 1), ("Bank Direction", "Column"), ("Q-Links", qmap(g))) for k, g in enumerate(groups)]
    return obj(("version", 4), ("info", obj(("version", 1), ("type", "CompleteDescription"))),
               ("Screen Mode Q-Links", obj(("version", 4), ("map", entries))), ("Program Mode Q-Links", qmap(TABS[0]["cols"])))


# ------------------------------------------------------------------------------------------------------------------
# previews: the page as the MPC draws it, in the middle of a pumping beat
# ------------------------------------------------------------------------------------------------------------------
def demo_norm(p, link=1):
    if p == "Stereo Link":
        return float(link)
    if p == "B Detector" and not link:
        return 0.0                                        # the dual-mono preview: B on RMS, so its two time knobs are out
    if p.startswith("Scope"):
        k = int(p.split()[-1]) - 1
        ph = (k % 7) / 7.0
        return round((0.95 - 0.55 * ph) * LEVEL_ROWS) / LEVEL_ROWS if "In" in p else round(max(0.0, 0.85 - 1.25 * ph) * CUT_ROWS) / CUT_ROWS
    if p.startswith("GR Lamps"):
        return (7 if p[-1] == "A" else 6) / 12.0
    if p.startswith("IO Lamps"):
        return (9 if p[-1] == "A" else 8) / 12.0
    if p.startswith("Gate Lamp"):
        return 0.0
    return float(PINFO[p]["default"])


def cut_frame(img, k, n):
    h = img.height // n
    return img.crop((0, k * h, img.width, (k + 1) * h))


def render(bg, tab, assets, frames, rects=False, link=1):
    im = bg.copy().convert("RGBA")

    def put(s, n, v, x, y):
        im.alpha_composite(cut_frame(assets[s], int(v * (n - 1) + 0.5), n), (x, y))

    for s, n, p, x, y, _w, _h in rack_widgets():
        put(s, n, demo_norm(p, link), x, y)
    if tab["id"] == "bent":
        return im
    for p, s, n, box in scope_boxes():
        put(s, n, demo_norm(p), box[0], box[1])
    for c, cells in enumerate(tab["cols"]):
        for r, p in enumerate(cells):
            v, x, y = demo_norm(p, link), COL_X[c], ROW_Y[r]
            if PINFO[p]["kind"] == "bool":
                im.alpha_composite(assets["cell_on.png" if v >= 0.5 else "cell_off.png"], (x, y))
                continue
            bar, val, tx = cell_strips(p)
            put(bar, frames[bar], v, x, y + BAR_Y)
            put(val, len(tx), v, x + TX, y + V_Y)
    for _p, (v, _n, det), box in rms_tags(tab):
        if round(demo_norm(det, link)) == v:
            im.alpha_composite(assets["tag_rms.png"], box[:2])
    if tab["id"] == "chb":
        for k, box in enumerate(VEILS if link else []):
            im.alpha_composite(assets["veil_%d.png" % k], box[:2])
        im.alpha_composite(assets["note_link%d.png" % link], (COL_X[3], ROW_Y[0]))
    if rects:
        d = ImageDraw.Draw(im)
        for q in qrects(tab):
            x, y, w, h = map(int, q.split())
            d.rounded_rectangle([x, y, x + w, y + h], radius=9, outline=(255, 162, 26, 255), width=3)
    return im


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("params", nargs="?", default=os.path.join(PROJ, "build", "params.json"))
    ap.add_argument("out", nargs="?", default=os.path.join(PROJ, "skins"))
    ap.add_argument("--preview", default=os.path.join(PROJ, "docs", "skin-preview"))
    a = ap.parse_args()
    with open(a.params, encoding="utf-8") as f:
        for p in json.load(f)["params"]:
            P[p["name"]] = p["index"]
            PINFO[p["name"]] = p
    with open(os.path.join(os.path.dirname(a.params), "display.json"), encoding="utf-8") as f:
        DISPLAY.update(json.load(f))
    shown = [p for t in TABS for c in t["cols"] for p in c] + [p for c in bent_spec.qlink_columns(bent_spec.SPEC) for p in c]
    missing = [p for p in shown if p not in P]
    left = [p for p in P if p not in shown and "Lamp" not in p and "Scope" not in p]
    if missing or left:
        sys.exit("make_skin: not in the plugin: %s; on no page: %s" % (missing, left))
    shutil.rmtree(a.out, ignore_errors=True)
    os.makedirs(a.out)
    os.makedirs(a.preview, exist_ok=True)
    assets, frames = {}, {}

    def save(name, im, n=1):
        if im.height % n or im.height > 16383:
            sys.exit("make_skin: %s is %d px tall, %d frames" % (name, im.height, n))
        assets[name], frames[name] = im, n
        im.save(os.path.join(a.out, name), optimize=True)

    save("knob_rack.png", rack_knob(), KNOB_FRAMES)
    save("hit_area.png", Image.new("RGBA", (CELL_W, CELL_H), (0, 0, 0, 0)))
    save("touch.png", Image.new("RGBA", (CELL_W, CELL_H * 2), (0, 0, 0, 0)), 2)
    save("switch_rack.png", strip_of([rack_switch(False), rack_switch(True)]), 2)
    save("lamps_gr.png", lamp_row([RED] * 12, 13, True), 13)
    save("lamps_io.png", lamp_row(IO_COL, 13, False), 13)
    save("lamps_gate.png", gate_lamps(), 2)
    for cut, n in ((True, "scope_cut.png"), (False, "scope_in.png")):
        s, k = scope_strip(cut)
        save(n, s, k)
    for on in (0, 1):                                       # a switch cell: its bar (lit = on) and its word in one picture
        im = Image.new("RGBA", (CELL_W, CELL_H), (0, 0, 0, 0))
        ImageDraw.Draw(im).rectangle([TX, BAR_Y + 1, TX + BAR_SEG * 8 - 3, BAR_Y + 6], fill=rgba(S_YEL if on else OFF))
        dm_text(im, TX + 1, V_Y, ("OFF", "ON")[on], VALUE_COL, dot=2.9)
        save("cell_on.png" if on else "cell_off.png", im)
    tag = Image.new("RGBA", (124, VAL_H), (0, 0, 0, 0))
    dm_text(tag, 1, 5, "OFF IN RMS", YEL, pitch=2, dot=1.8)
    save("tag_rms.png", tag)
    for k, box in enumerate(VEILS):
        save("veil_%d.png" % k, Image.new("RGBA", box[2:], (20, 21, 25, 185)))
    for v, lines in CHB_NOTE.items():
        im = Image.new("RGBA", (CELL_W, ROW_Y[3] + CELL_H - ROW_Y[0]), (0, 0, 0, 0))
        big = Image.new("RGBA", (W, HT), (0, 0, 0, 0))
        note(big, lines)
        im.alpha_composite(big.crop((COL_X[3], ROW_Y[0], COL_X[3] + CELL_W, ROW_Y[3] + CELL_H)))
        save("note_link%d.png" % v, im)
    for tab in TABS:
        for p in (p for c in tab["cols"] for p in c):
            if PINFO[p]["kind"] == "bool":
                continue
            bar, val, tx = cell_strips(p)
            if len("".join(tx)) == 0 or value_width(tx) > CELL_W - TX - 4:
                sys.exit("make_skin: the values of %s do not fit" % p)
            if bar not in frames:
                s, k = bar_strip(bar[4:-4])
                save(bar, s, k)
            if val not in assets:
                save(val, value_strip(tx), len(tx))
    rack = rack_base()
    for tab in TABS:
        bg = tab_background(tab)
        put_rack(bg, rack)
        bg.convert("RGB").save(os.path.join(a.out, "bg_%s.png" % tab["id"]), optimize=True)
        render(bg, tab, assets, frames).convert("RGB").save(os.path.join(a.preview, "%s - %s.png" % (NAME, tab["name"])))
        if tab["id"] == "comp":
            render(bg, tab, assets, frames, True).convert("RGB").save(os.path.join(a.preview, "%s - COMP (Q-Links).png" % NAME))
        if tab["id"] == "chb":
            render(bg, tab, assets, frames, link=0).convert("RGB").save(os.path.join(a.preview, "%s - CH B (dual mono).png" % NAME))
    board = bent_board.render_page(bent_spec.SPEC).convert("RGBA")
    put_rack(board, rack)
    board.convert("RGB").save(os.path.join(a.out, "bg_bent.png"), optimize=True)
    for n, im in bent_board.make_assets(bent_spec.SPEC).items():
        save(n, im, 127 if n == "knob_bend.png" else 1)
    pg = bent_board.page_with_widgets(board, bent_spec.SPEC, assets, bent_spec.DEMO)
    render(pg, BENT, assets, frames).convert("RGB").save(os.path.join(a.preview, "%s - BENT.png" % NAME))
    for name, data in (("TUI.json", build_tui(frames)), ("Q-Links.json", build_qlinks())):
        with open(os.path.join(a.out, name), "w", encoding="utf-8", newline="\n") as f:
            f.write(dump_json(data) + "\n")
    px = sum(im.width * im.height * 4 for im in assets.values()) / 1e6 + 4 * W * HT * 4 / 1e6
    disk = sum(os.path.getsize(os.path.join(a.out, n)) for n in os.listdir(a.out)) / 1e6
    print("make_skin: 4 tabs, %d files, %.1f MB on disk, %.1f MB unpacked" % (len(os.listdir(a.out)), disk, px))


if __name__ == "__main__":
    main()
