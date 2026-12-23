"""rack_art.py - the drawing helpers Pumpz's rack shares with Formantz's (copied from Formantz/tools/make_skin.py): paint,
ear slots, printed legends, the 5 x 7 dot-matrix font."""
import math
import os

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

FONTS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "fonts")
F_MONT = os.path.join(FONTS, "Montserrat-VF.ttf")
F_ARCH = os.path.join(FONTS, "ArchivoBlack-Regular.ttf")
F_BCBI = os.path.join(FONTS, "BarlowCondensed-BoldItalic.ttf")
F_SEMI = os.path.join(FONTS, "BarlowSemiCondensed-SemiBold.ttf")
SS = 4
PAINT_HI, PAINT_LO = (62, 72, 88), (33, 40, 53)
WHITE = (232, 236, 240)

GLYPHS = {
    "A": ".###.#...##...##...#######...##...#", "B": "####.#...##...#####.#...##...#####.",
    "C": ".###.#...##....#....#....#...#.###.", "D": "###..#..#.#...##...##...##..#.###..",
    "E": "######....#....####.#....#....#####", "F": "######....#....####.#....#....#....",
    "G": ".###.#...##....#.####...##...#.####", "H": "#...##...##...#######...##...##...#",
    "I": ".###...#....#....#....#....#...###.", "J": "..###...#....#....#....#.#..#..##..",
    "K": "#...##..#.#.#..##...#.#..#..#.#...#", "L": "#....#....#....#....#....#....#####",
    "M": "#...###.###.#.##.#.##...##...##...#", "N": "#...##...###..##.#.##..###...##...#",
    "O": ".###.#...##...##...##...##...#.###.", "P": "####.#...##...#####.#....#....#....",
    "Q": ".###.#...##...##...##.#.##..#..##.#", "R": "####.#...##...#####.#.#..#..#.#...#",
    "S": ".#####....#.....###.....#....#####.", "T": "#####..#....#....#....#....#....#..",
    "U": "#...##...##...##...##...##...#.###.", "V": "#...##...##...##...##...#.#.#...#..",
    "W": "#...##...##...##.#.##.#.##.#.#.#.#.", "X": "#...##...#.#.#...#...#.#.#...##...#",
    "Y": "#...##...##...#.#.#...#....#....#..", "Z": "#####....#...#...#...#...#....#####",
    "0": ".###.#...##..###.#.###..##...#.###.", "1": "..#...##....#....#....#....#...###.",
    "2": ".###.#...#....#...#...#...#...#####", "3": "#####...#...#.....#.....##...#.###.",
    "4": "...#...##..#.#.#..#.#####...#....#.", "5": "######....####.....#....##...#.###.",
    "6": "..##..#...#....####.#...##...#.###.", "7": "#####....#...#...#...#....#....#...",
    "8": ".###.#...##...#.###.#...##...#.###.", "9": ".###.#...##...#.####....#...#..##..",
    " ": "." * 35, ":": "......##...##........##...##.......", "-": "...............#####...............",
    "<": "...#...#...#...#.....#.....#.....#.", ">": ".#.....#.....#.....#...#...#...#...",
    "+": ".......#....#..#####..#....#.......", "%": "##...##..#...#...#...#...#..##...##",
    ".": "..........................##...##..", "/": ".........#...#...#...#...#.........",
    "'": ".##....#...#.......................", "~": "...........#...#.#.#...#...........",
    "#": ".#.#..#.#.#####.#.#.#####.#.#..#.#.", "=": "..........#####.....#####..........",
    "!": "..#....#....#....#.........#....#..", "?": ".###.#...#....#...#...#.........#..",
    ",": ".....................##....#...#...", "(": "...#...#...#....#....#.....#.....#.",
    ")": ".#.....#.....#....#....#...#...#...", "*": ".......#..#.#.#.###.#.#.#..#.......",
    "a": "...........###.....#.#####...#.####", "b": "#....#....#.##.##..##...##...#####.",
    "c": "...........###.#....#....#...#.###.", "d": "....#....#.##.##..###...##...#.####",
    "e": "...........###.#...#######.....###.", "f": "..##..#..#.#...###...#....#....#...",
    "g": ".....####.#...##...#.####....#.###.", "h": "#....#....#.##.##..##...##...##...#",
    "i": "..#........##....#....#....#...###.", "j": "...#........##....#....#.#..#..##..",
    "k": "#....#....#..#.#.#..##...#.#..#..#.", "l": ".##....#....#....#....#....#...###.",
    "m": "..........##.#.#.#.##.#.##...##...#", "n": "..........#.##.##..##...##...##...#",
    "o": "...........###.#...##...##...#.###.", "p": "..........####.#...#####.#....#....",
    "q": "...........##.##..##.####....#....#", "r": "..........#.##.##..##....#....#....",
    "s": "...........###.#.....###.....#####.", "t": ".#....#...###...#....#....#..#..##.",
    "u": "..........#...##...##...##..##.##.#", "v": "..........#...##...##...#.#.#...#..",
    "w": "..........#...##...##.#.##.#.#.#.#.", "x": "..........#...#.#.#...#...#.#.#...#",
    "y": "..........#...##...#.####....#.###.", "z": "..........#####...#...#...#...#####",
}


def _glyph(ch):
    g = GLYPHS.get(ch)
    if g is None:
        g = GLYPHS.get(ch.upper(), GLYPHS["?"])
    g = (g + "." * 35)[:35]
    return [[g[r * 5 + c] == "#" for c in range(5)] for r in range(7)]


def dm_draw(d, x, y, text, fill, pitch=3, dot=2, cp=None):
    """Dot-matrix text: top-left at (x, y). pitch = dot pitch, dot = dot size, cp = character pitch."""
    cp = cp if cp is not None else (6 * pitch)
    for i, ch in enumerate(text):
        if ch == " ":
            continue
        g = _glyph(ch)
        for r in range(7):
            for c in range(5):
                if g[r][c]:
                    x0 = x + i * cp + c * pitch
                    y0 = y + r * pitch
                    d.rectangle([x0, y0, x0 + dot - 1, y0 + dot - 1] if isinstance(x0, int) and dot == int(dot)
                                else [x0, y0, x0 + dot, y0 + dot], fill=fill)


def rgba(rgb, a=255):
    return tuple(rgb) + (a,)


def argb(rgb, a=255):
    return "%02x%02x%02x%02x" % (a, rgb[0], rgb[1], rgb[2])


def mix(c1, c2, t):
    return tuple(int(round(c1[i] + (c2[i] - c1[i]) * t)) for i in range(3))


def linear(w, h, c1, c2, angle_deg=90):
    a = math.radians(angle_deg)
    dx, dy = math.cos(a), math.sin(a)
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    proj = xx * dx + yy * dy
    corners = [0.0, w * dx, h * dy, w * dx + h * dy]
    lo, hi = min(corners), max(corners)
    t = ((proj - lo) / (hi - lo + 1e-6))[..., None]
    c1a, c2a = np.array(c1, np.float32), np.array(c2, np.float32)
    return Image.fromarray(np.clip(c1a + (c2a - c1a) * t, 0, 255).astype(np.uint8), "RGB")


def font(path, size, weight=None):
    f = ImageFont.truetype(path, max(1, int(round(size))))
    if weight is not None:
        try:
            f.set_variation_by_axes([weight])
        except Exception:
            pass
    return f


def text_mask(text, fnt, stretch=1.0, shear=0.0, track=0.0):
    """Text as an L mask (at the font's own scale), stretched horizontally and sheared (italic, + leans right).
    Returns (mask, cap_top, cap_bottom) where the cap rows are measured on the result."""
    asc, desc = fnt.getmetrics()
    widths = [fnt.getlength(ch) for ch in text]
    tw = int(sum(widths) + track * max(0, len(text) - 1) + asc)
    h = asc + desc + 4
    m = Image.new("L", (tw + 8, h), 0)
    d = ImageDraw.Draw(m)
    x = 4
    for ch, w_ in zip(text, widths):
        d.text((x, 2), ch, font=fnt, fill=255)
        x += w_ + track
    bbox = m.getbbox() or (0, 0, 1, 1)
    m = m.crop((bbox[0], bbox[1], bbox[2], bbox[3]))
    w0, h0 = m.size
    nw = int(math.ceil(w0 * stretch + abs(shear) * h0)) + 2
    # output (x, y) -> input ((x - shear * (h0 - y)) / stretch, y)
    a, b, c = 1.0 / stretch, shear / stretch, -shear * h0 / stretch
    out = m.transform((nw, h0), Image.AFFINE, (a, b, c, 0, 1, 0), resample=Image.BICUBIC)
    return out


def fit_text(text, path, cap_px, width=None, stretch=1.0, shear=0.0, weight=None, track=0.0):
    """Renders text so its cap height is cap_px (at the caller's scale) and, if width is given, it is exactly that
    wide (by setting the horizontal stretch). track is extra letter spacing in output pixels. Returns an L mask."""
    big = 200
    hm = text_mask("H", font(path, big, weight))
    k = cap_px / hm.size[1]
    fnt = font(path, big * k, weight)
    if width is not None:
        m = text_mask(text, fnt, 1.0, 0.0, track)
        stretch = (width - abs(shear) * m.size[1]) / m.size[0]
    return text_mask(text, fnt, stretch, shear, track)


def paste_mask(dst, mask, xy, fill):
    lay = Image.new("RGBA", mask.size, rgba(fill))
    lay.putalpha(mask)
    dst.alpha_composite(lay, (int(round(xy[0])), int(round(xy[1]))))


def blur_shadow(mask, radius, alpha):
    a = mask.filter(ImageFilter.GaussianBlur(radius)).point(lambda v: int(v * alpha))
    sh = Image.new("RGBA", mask.size, (0, 0, 0, 255))
    sh.putalpha(a)
    return sh


def S(v):
    return v * SS


def ear_slot(big, cx, cy, w=31, h=15):
    x0, y0, x1, y1 = cx - w / 2, cy - h / 2, cx + w / 2, cy + h / 2
    d = ImageDraw.Draw(big, "RGBA")
    d.rounded_rectangle([S(x0), S(y0), S(x1), S(y1)], radius=S(h / 2), fill=(5, 5, 6, 255))
    # the rack rail seen through the slot (dark metal, a faint lit edge)
    d.rounded_rectangle([S(x0 + 2), S(y0 + 3), S(x1 - 2), S(y1 - 1.5)], radius=S(h / 2 - 2), fill=(16, 16, 18, 255))
    # the slot's walls: top wall in shadow, bottom lip catches the light
    d.arc([S(x0), S(y0), S(x0 + h), S(y1)], 90, 270, fill=(70, 72, 74, 160), width=SS)
    d.line([S(x0 + h / 2), S(y1 - 0.2), S(x1 - h / 2), S(y1 - 0.2)], fill=(96, 98, 100, 170), width=SS)
    d.arc([S(x1 - h), S(y0), S(x1), S(y1)], -90, 90, fill=(70, 72, 74, 110), width=SS)


def panel_paint(w, h, seed=7):
    """Matte charcoal paint: a soft vertical falloff, a broad sheen where the room light hits, a fine grain."""
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    v = yy / h
    u = xx / w
    base = np.array(PAINT_HI, np.float32) * (1 - v[..., None]) + np.array(PAINT_LO, np.float32) * v[..., None]
    sheen = 9.0 * np.exp(-(((u - 0.60) / 0.20) ** 2)) * (1.0 - 0.6 * v) + 4.0 * np.exp(-(((u - 0.12) / 0.10) ** 2))
    rng = np.random.default_rng(seed)
    n = Image.fromarray(np.clip(rng.normal(128, 40, (h // 2, w // 2)), 0, 255).astype(np.uint8), "L").resize((w, h), Image.BILINEAR)
    grain = (np.asarray(n, np.float32) - 128) / 40.0 * 1.6
    col = base + (sheen + grain)[..., None]
    return Image.fromarray(np.clip(col, 0, 255).astype(np.uint8), "RGB").convert("RGBA")


def strip_of(frames_):
    s = Image.new("RGBA", (frames_[0].width, frames_[0].height * len(frames_)), (0, 0, 0, 0))
    for i, f in enumerate(frames_):
        s.paste(f, (0, i * f.height))
    return s


def printed(big, text, cx, cy, cap=5.2, weight=780, col=WHITE, anchor="m", path=None, shear=0.0, width=None):
    m = fit_text(text, path or F_MONT, S(cap), weight=weight if (path or F_MONT) == F_MONT else None, shear=shear, width=width)
    x = S(cx) - (m.size[0] / 2 if anchor == "m" else (m.size[0] if anchor == "r" else 0))
    y = S(cy) - m.size[1] / 2
    big.alpha_composite(blur_shadow(m, SS * 0.4, 0.5), (int(x + SS * 0.3), int(y + SS * 0.5)))
    paste_mask(big, m, (x, y), col)
    return m.size[0] / SS
