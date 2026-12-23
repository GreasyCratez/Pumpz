"""bent_spec.py - Pumpz's BENT page: the rack compressor's main board after a circuit bender got to it (drawn by
tools/bent_board.py, the family's shared board; this file only says what is on this board).

The board: a dual VCA (U1), a dual RMS detector (U2), the op-amps that turn threshold and ratio into a control voltage
(U3), the gate's comparator (U4), the detector's timing cap C43, the regulators at the 9 V AC inlet. The bends:
  SAG      a dying adapter: the rails droop when the unit works hard
  FLIP     the control lead moved to the VCA's other port: loud gets louder
  CROSS    the detector outputs swapped: each side is ducked by the other
  MOTOR    a lead from the output back into the threshold amp: the control voltage motorboats
  CHATTER  the gate's hold cap and hysteresis resistor lifted: it stutters open and shut
  FINGER   a finger on the control node: mains hum rides the gain
  C43 CAP  22u (stock), .22u (what one print of the schematic says), 220u (slow and heavy)
  BEND     the toggle that switches all of it in (down = the stock unit)
Mulberry solder mask, a bicycle floor pump in the copper, REV GC-102.

The page sits under the rack, so the two Q-Link columns start below it (the Quad Dreamz layout): left Sag, Flip, Cross,
Motor; right Chatter, Finger, C43 Cap, BEND. Layout, mask and mascot are registered here at import, so bent_board.py
stays identical to the master.
"""
import bent_board as bb

bb.MASKS.setdefault("mulberry", dict(sub=(34, 12, 30), pour=(82, 34, 70), hi=(98, 44, 84), hi2=(128, 66, 112),
                                     hatch=(120, 60, 104), panel=(26, 12, 24), line=(236, 214, 230),
                                     dim=(222, 194, 214), edge=(24, 8, 21), bevel=(112, 56, 98)))

_mascot_mask = bb.mascot_mask


def _pump_mask(kind, x, y, s=1.0):
    """A bicycle floor pump: T-handle, rod, barrel with a gauge at its foot, a hose looping out to the valve head."""
    if kind != "floor pump":
        return _mascot_mask(kind, x, y, s)
    from PIL import Image, ImageDraw
    m = Image.new("L", (bb.W * bb.K, bb.H * bb.K), 0)
    d = ImageDraw.Draw(m)
    extras, dots = [], []

    def T(px, py):
        return (x + px * s, y + py * s)

    def box(x0, y0, x1, y1, r, fill=255):
        (a, b), (c, e) = T(x0, y0), T(x1, y1)
        d.rounded_rectangle([bb.P(a), bb.P(b), bb.P(c), bb.P(e)], radius=bb.P(r * s), fill=fill)

    def ell(cx, cy, r, fill=255):
        a, b = T(cx, cy)
        bb._ell(d, a, b, r * s, r * s, fill)

    hose = bb.bezier(T(112, 196), T(190, 206), T(196, 90), T(150, 70), 60) + bb.bezier(T(150, 70), T(122, 58), T(124, 110), T(146, 126), 40)
    d.line(bb.pts(hose), fill=255, width=bb.PW(7 * s), joint="curve")
    box(36, 0, 124, 15, 7)                                                      # the handle and its two grips
    box(54, 3, 57, 12, 1, 0)
    box(103, 3, 106, 12, 1, 0)
    box(76, 14, 84, 62, 1)                                                      # the rod
    box(66, 58, 94, 70, 3)                                                      # the collar
    box(69, 74, 91, 178, 3)                                                     # the barrel
    ell(80, 194, 24)                                                            # the gauge
    ell(80, 194, 18, 0)
    for k in range(7):                                                          # gauge marks and needle
        import math
        an = math.radians(150 + 40 * k)
        dots.append((T(80 + 13.5 * math.cos(an), 194 + 13.5 * math.sin(an))[0], T(80 + 13.5 * math.cos(an), 194 + 13.5 * math.sin(an))[1], 1.5 * s))
    extras.append(([T(80, 194), T(90, 184)], 2.2))
    box(28, 220, 132, 232, 5)                                                   # the foot plate
    box(70, 214, 90, 224, 2)
    box(136, 122, 168, 138, 4)                                                  # the valve head
    box(166, 126, 178, 134, 2)
    extras.append(([T(75, 80), T(75, 172)], 1.8))                               # a light down the barrel
    return m, extras, dots


bb.mascot_mask = _pump_mask

COL_X = (40, 962)
ROW_Y = (160, 274, 388, 502)
SLOT_HH = 104


def _slot_box(row, col):
    return COL_X[row], ROW_Y[col], bb.SLOT_W, SLOT_HH


def _qlink_rects():
    return ["%d %d %d %d" % (x - 6, ROW_Y[0] - 6, bb.SLOT_W + 12, ROW_Y[3] + SLOT_HH - ROW_Y[0] + 14) for x in COL_X]


bb.slot_box = _slot_box
bb.qlink_rects = _qlink_rects
bb.SLOT_X = list(COL_X)


def qlink_columns(spec):
    return [[c["param"] for c in spec["top"]], [c["param"] for c in spec["bottom"]]]


LPAD, RPAD = bb.SLOT_W + 14, -14


def lpad(k):
    return (COL_X[0] + LPAD, ROW_Y[k] + SLOT_HH - 18)


def rpad(k):
    return (COL_X[1] + RPAD, ROW_Y[k] + 18)


REG = (404, 196)         # the regulators at the 9 V inlet (SAG)
U1 = (450, 316)          # the dual VCA (FLIP)
U2 = (450, 432)          # the dual RMS detector (CROSS)
U3 = (420, 540)          # threshold / ratio op-amp (MOTOR)
U4 = (850, 200)          # the gate comparator (CHATTER)
NODE = (884, 318)        # the control node (FINGER)
C43 = (846, 412)         # the detector's timing cap


def parts(d, lyr):
    _ = lyr
    bb.electrolytic(d, REG[0] - 26, REG[1] - 4, 16, "470u")
    bb.electrolytic(d, REG[0] + 18, REG[1] - 4, 16, "470u")
    bb.dip(d, REG[0] + 104, REG[1] - 2, 8, 76, 32, ["9V IN"], print_size=12)
    bb.silk_text(d, (REG[0] + 66, REG[1] - 38), "PSU", 13)
    bb.dip(d, U1[0], U1[1], 16, 150, 44, ["DUAL", "VCA"], print_size=14)
    bb.silk_text(d, (U1[0] - 75, U1[1] - 42), "U1", 13)
    bb.dip(d, U2[0], U2[1], 16, 150, 44, ["DUAL RMS", "DETECTOR"], print_size=14)
    bb.silk_text(d, (U2[0] - 75, U2[1] - 42), "U2", 13)
    bb.dip(d, U3[0], U3[1], 8, 90, 34, ["THR +", "RATIO"], print_size=12)
    bb.silk_text(d, (U3[0] + 52, U3[1] - 8), "U3", 13)
    bb.dip(d, U4[0], U4[1], 8, 96, 36, ["GATE", "COMP."], print_size=12)
    bb.silk_text(d, (U4[0] - 48, U4[1] - 38), "U4", 13)
    bb.film_box(d, U4[0] - 90, U4[1] + 4, 36, 20, "C45")
    bb.body_contact(d, NODE[0], NODE[1], 11)
    bb.resistor(d, NODE[0] - 96, NODE[0] - 24, NODE[1])
    bb.silk_text(d, (NODE[0] - 78, NODE[1] - 28), "R 33", 13)
    bb.glass_diode(d, 588, 432, (190, 120, 60), (30, 30, 30), 40, 13)
    bb.silk_text(d, (572, 404), "KNEE", 13)


def on_tape(d, lyr):
    _ = lyr
    for x, r, label in ((C43[0] - 64, 11, "22u"), (C43[0] - 14, 7, ".22"), (C43[0] + 40, 17, "220u")):
        bb.electrolytic(d, x, C43[1], r, "")
        bb.silk_text(d, (x, C43[1] + 34), label, 13, anchor="ma")


PRODUCT = "Pumpz"
DEMO = {"Sag": (0.4, "40 %"), "Flip": (0.0, "Off"), "Cross": (0.6, "60 %"), "Motor": (0.25, "25 %"), "Chatter": (0.0, "Off"),
        "Finger": (0.15, "15 %"), "C43 Cap": (1, ""), "Bend": (1, "")}


def _k(name, pad, to, dx):
    return dict(kind="knob", param=name, name=name, pad_dx=dx, to=to, path=bb.route_hv(pad, to))


SPEC = dict(
    mask="mulberry", title="PUMPZ", rev="REV GC-102", mascot=("floor pump", 582, 186, 1.36), seed=102,
    top=[_k("Sag", lpad(0), (REG[0] - 26, REG[1] + 16), LPAD), _k("Flip", lpad(1), (U1[0] - 56, U1[1] + 26), LPAD),
         _k("Cross", lpad(2), (U2[0] - 56, U2[1] + 26), LPAD), _k("Motor", lpad(3), (U3[0] - 40, U3[1] + 22), LPAD)],
    bottom=[_k("Chatter", rpad(0), (U4[0] + 50, U4[1] - 8), RPAD), _k("Finger", rpad(1), (NODE[0] + 12, NODE[1]), RPAD),
            dict(kind="seg", param="C43 Cap", name="C43 Cap", options=["22u", ".22u", "220u"]),
            dict(kind="toggle", param="Bend", name="BEND")],
    traces=[
        [(REG[0] + 104, REG[1] + 18), (REG[0] + 104, 250), (U1[0] + 20, 250), (U1[0] + 20, U1[1] - 24)],
        [(U1[0], U1[1] + 24), (U1[0], U2[1] - 24)],
        [(U2[0] + 76, U2[1]), (568, U2[1])],
        [(U2[0] + 20, U2[1] + 24), (U2[0] + 20, 500), (U3[0] + 10, 500), (U3[0] + 10, U3[1] - 18)],
        [(U4[0], U4[1] + 20), (U4[0], 280), (NODE[0], 280), (NODE[0], NODE[1] - 12)],
        [(C43[0] + 40, C43[1] - 20), (C43[0] + 40, 360), (NODE[0], 360), (NODE[0], NODE[1] + 12)],
    ],
    parts=parts,
    tape=[(C43[0] - 12, C43[1] + 2, 176, 46, 0.8, 41)],
    on_tape=on_tape,
    wires=[
        ((U2[0] - 40, U2[1] - 20), (400, 372), (520, 376), (U2[0] + 56, U2[1] - 20), (240, 200, 40)),     # CROSS
        ((U1[0] + 56, U1[1] - 20), (560, 262), (590, 330), (U1[0] + 56, U1[1] + 22), (60, 160, 236)),     # FLIP
        ((U3[0] + 34, U3[1] - 14), (520, 500), (560, 500), (588, 442), (226, 60, 60)),                    # MOTOR
        ((U4[0] - 90, U4[1] + 16), (770, 262), (810, 262), (U4[0] - 30, U4[1] + 16), (240, 240, 236)),    # CHATTER
    ],
    leads=[],
    glue=[(REG[0] - 4, REG[1] + 16, 24, 10)],
    kapton=[(U1[0] - 20, U1[1] + 42, 60, 13, 3, 23)],
    notes=[
        (348, 232, "9V brick is dying", 17, -2),
        (346, 356, "wrong port", 17, 2),
        (346, 470, "L listens to R", 17, -2),
        (486, 542, "feeds itself", 17, -3),
        (728, 262, "no hold cap", 17, 2),
        (800, 336, "finger here", 17, -3),
        (772, 474, "pick a C43", 17, 2, bb.PAINT_RED),
        (884, 552, "flip it", 19, -4),
    ],
    arrows=[[(928, 576), (940, 575), (954, 568)]],
    skulls=[(944, 470, 9)],
    stars=[(600, 174), (752, 540)],
    tag=(800, 514),
    legend=(590, 578),
)
