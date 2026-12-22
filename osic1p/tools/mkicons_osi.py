#!/usr/bin/env python3
"""
mkicons_osi.py -- Weather's pictures for the Challenger 1P:
osic1p/src/icons.c (both layouts: OSI_LAYOUT picks), and preview sheets,
build/osic1p/icons-24.png and icons-48.png (Pillow, and the character ROM:
FujiNet Go OSI's tools/roms/chgsup2.u41, or OSI_CHARGEN). The build uses
the committed icons.c: run this by hand after changing a picture.

The C1P's screen is its character ROM's glyphs, a nibble of the 630 board's
colour a cell: bit 0 inverts the cell, bits 3-1 are red, green and blue. The
630 draws a lit dot in the full colour and an unlit one in a dim version of
it (colour 0 is white on black): a cell holds one hue at two levels.

A picture is drawn here as shapes on a square, fitted to the cells it is
shown in at the shape of the layout's cells (a TV shows 24 x 24 and 48 x 12
cells on the same 4:3: a cell is 4/3 as wide as tall in the one, 1/3 in the
other). Each cell is sampled at the ROM's own 8 x 8 dots and given the
glyph nearest its picture: the blocks, lines, triangles and arcs, no
letters. Rain and snow are the ROM's own marks ('/' and '*') put on cells.

Each cell takes the hue with the most dots in it (ties: white), and only
that hue's dots are lit. White shapes are colour 0 (no dim box around
them); the others glow in their dim hue (the look chosen at Checkpoint 1).
The 24 x 24 forecast pictures are 4 x 4 cells, the 48 x 12 ones 9 x 3.

The kinds (Apple II port's icon_code): 0 clear, 1 mainly clear, 2 partly
cloudy, 3 cloudy, 4 showers, 5 rain, 6 thunderstorm, 7 snow, 8 fog. Also
the big temperature's digits (24 x 24 only: 2 x 3 cells each).
"""

import os
import sys

from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
OUT_C = os.path.join(ROOT, "osic1p", "src", "icons.c")
OUT_PNG = os.path.join(ROOT, "build", "osic1p")
CHARGEN = os.environ.get("OSI_CHARGEN", os.path.expanduser(
    "~/Workspace/fujinet-go-osi-desktop/tools/roms/chgsup2.u41"))

KINDS = ["clear", "mainly clear", "partly cloudy", "cloudy", "showers",
         "rain", "thunderstorm", "snow", "fog"]

# hue letter -> nibble (bits 3-1); W is colour 0, white on black
HUE = {"W": 0x00, "R": 0x02, "G": 0x04, "Y": 0x06, "B": 0x08, "M": 0x0A, "C": 0x0C}
RGB = {"W": (255, 255, 255), "R": (255, 0, 0), "G": (0, 255, 0), "Y": (255, 255, 0),
       "B": (0, 0, 255), "M": (255, 0, 255), "C": (0, 255, 255)}
DIM = 118 / 254

# The ROM's quarter blocks: (upper left, upper right, lower left, lower
# right) -> code; a 3/4's colour form (the missing quarter, inverted) and
# its black-and-white stand-in, the nearest triangle (fujinet-rss-ticker's
# tools/osimast.py)
QUARTERS = {
    (0, 0, 0, 0): 0x20, (0, 0, 0, 1): 0xA5, (0, 0, 1, 0): 0xA7, (0, 0, 1, 1): 0x9A,
    (0, 1, 0, 0): 0xA6, (0, 1, 0, 1): 0x9D, (0, 1, 1, 0): 0xAA, (1, 0, 0, 0): 0xA8,
    (1, 0, 0, 1): 0xA9, (1, 0, 1, 0): 0x9C, (1, 1, 0, 0): 0x9B, (1, 1, 1, 1): 0xA1,
}
THREE = {(0, 1, 1, 1): 0xB0, (1, 0, 1, 1): 0xB2, (1, 1, 0, 1): 0xB1, (1, 1, 1, 0): 0xAF}

def load_rom():
    try:
        return open(CHARGEN, "rb").read()
    except OSError:
        sys.exit("mkicons_osi: no character ROM %s (OSI_CHARGEN)" % CHARGEN)


# ---------------------------------------------------------------- shapes
# A picture: a list of (hue, draw), drawn in order (later on top) on a
# square of side SIDE; each draw(drw, scl) draws in white on drw (a Mapper:
# coordinates 0-100, fitted to the cells; scl is unused, 1), or is a marks()
# tuple. K is black: it clears what is under it (an outline).

SIDE = 100


def sun(ctr_x, ctr_y, rad, rays=True):
    import math

    def draw(drw, scl):
        drw.ellipse([ctr_x - rad, ctr_y - rad, ctr_x + rad, ctr_y + rad], fill=255)
        if rays:
            for idx in range(8):
                ang = idx * math.pi / 4
                x_lo, y_lo = ctr_x + math.cos(ang) * rad * 1.35, ctr_y + math.sin(ang) * rad * 1.35
                x_hi, y_hi = ctr_x + math.cos(ang) * rad * 1.95, ctr_y + math.sin(ang) * rad * 1.95
                drw.line([x_lo, y_lo, x_hi, y_hi], fill=255, width=rad * 0.38)
    return draw


def cloud(xpos, ypos, wid, pad=0.0):
    """A cloud wid wide, its base at ypos, its left at xpos; pad grows it (an
    outline drawn in black behind a shape in front)."""
    hgt = wid * 0.55

    def draw(drw, scl):
        drw.rounded_rectangle([xpos - pad, ypos - hgt * 0.45 - pad, xpos + wid + pad, ypos + pad],
                            radius=hgt * 0.22 + pad, fill=255)
        for ctr_x, ctr_y, rad in ((0.30, 0.55, 0.24), (0.58, 0.42, 0.30), (0.82, 0.62, 0.17)):
            pos_x, pos_y, pos_r = xpos + ctr_x * wid, ypos - ctr_y * hgt - hgt * 0.05, rad * wid + pad
            drw.ellipse([pos_x - pos_r, pos_y - pos_r, pos_x + pos_r, pos_y + pos_r], fill=255)
    return draw


def streaks(x_lo, x_hi, y_lo, y_hi, num, width=5.0, slant=7.0):
    """Rain: num slanted streaks in two staggered rows."""
    def draw(drw, scl):
        hgt = (y_hi - y_lo) / 2
        for idx in range(num):
            xpos = x_lo + (x_hi - x_lo) * (idx + 0.5) / num
            for jdx in range(2):
                y_top = y_lo + jdx * hgt + (idx % 2) * hgt * 0.35
                y_end = min(y_top + hgt * 0.6, y_hi)
                drw.line([xpos + slant / 2 + (jdx - 0.5) * 6, y_top, xpos - slant / 2 + (jdx - 0.5) * 6, y_end],
                       fill=255, width=width)
    return draw


def flakes(pts, rad=6.0, width=3.0):
    """Snow: six-armed stars at pts."""
    import math

    def draw(drw, scl):
        for ctr_x, ctr_y in pts:
            for ang in (0, math.pi / 3, 2 * math.pi / 3):
                dot_x, dot_y = math.cos(ang) * rad, math.sin(ang) * rad
                drw.line([ctr_x - dot_x, ctr_y - dot_y, ctr_x + dot_x, ctr_y + dot_y], fill=255, width=width)
    return draw


def bolt(xpos, ypos, hgt, pad=0.0):
    def draw(drw, scl):
        wid = hgt * 0.55
        pts = [(xpos + wid * 0.45, ypos), (xpos + wid, ypos), (xpos + wid * 0.62, ypos + hgt * 0.40), (xpos + wid * 0.95, ypos + hgt * 0.40),
               (xpos + wid * 0.20, ypos + hgt), (xpos + wid * 0.38, ypos + hgt * 0.52), (xpos + wid * 0.05, ypos + hgt * 0.52)]
        if pad:
            ctr_x = sum(pnt[0] for pnt in pts) / len(pts)
            ctr_y = sum(pnt[1] for pnt in pts) / len(pts)
            pts = [(ctr_x + (pos_x - ctr_x) * (1 + pad / 20), ctr_y + (pos_y - ctr_y) * (1 + pad / 20)) for pos_x, pos_y in pts]
        drw.polygon(pts, fill=255)
    return draw


def marks(pts, code):
    """The ROM's own glyph code in the cells at pts (rain, snow): put on
    the cells after the shapes are sampled."""
    return ("mark", pts, code)


def bars(x_lo, x_hi, y_list, tile):
    def draw(drw, scl):
        for idx, ypos in enumerate(y_list):
            off = 8 if idx % 2 else 0
            drw.rectangle([x_lo + off, ypos - tile / 2, x_hi - 8 + off, ypos + tile / 2], fill=255)
    return draw


PAD = 5.0
# Where rain and snow go (the cells at these points)
RAIN = [(18, 76), (46, 76), (74, 76), (32, 94), (60, 94), (88, 94)]
RAIN_FEW = [(40, 78), (68, 78), (54, 96), (82, 96)]
SNOW = [(18, 76), (50, 78), (82, 76), (34, 94), (66, 94)]


def big(kind):
    """The big pictures: the weather screen's."""
    if kind == 0:
        return [("Y", sun(50, 50, 22))]
    if kind == 1:
        return [("Y", sun(42, 40, 21)), ("K", cloud(46, 92, 48, PAD)), ("W", cloud(46, 92, 48))]
    if kind == 2:
        return [("Y", sun(34, 32, 19)), ("K", cloud(22, 90, 74, PAD)), ("W", cloud(22, 90, 74))]
    if kind == 3:
        return [("W", cloud(4, 80, 92))]
    if kind == 4:
        return [("Y", sun(30, 28, 16)), ("K", cloud(18, 66, 76, PAD)), ("W", cloud(18, 66, 76)),
                ("C", marks(RAIN_FEW, 0xC9))]
    if kind == 5:
        return [("W", cloud(8, 62, 84)), ("C", marks(RAIN, 0xC9))]
    if kind == 6:
        return [("W", cloud(8, 58, 84)), ("K", bolt(38, 44, 54, PAD)), ("Y", bolt(38, 44, 54)),
                ("C", marks([(16, 76), (12, 94)], 0xC9))]
    if kind == 7:
        return [("W", cloud(8, 60, 84)), ("W", marks(SNOW, 0x2A))]
    return [("W", cloud(14, 48, 72)), ("K", bars(4, 100, (62, 78, 94), 10)),
            ("W", bars(4, 92, (62, 78, 94), 6))]


def small(kind):
    """The forecast's pictures: fewer, bolder shapes."""
    if kind == 0:
        return [("Y", sun(50, 50, 34, rays=False))]
    if kind == 1:
        return [("Y", sun(40, 40, 24, rays=False)), ("K", cloud(44, 96, 54, PAD)), ("W", cloud(44, 96, 54))]
    if kind == 2:
        return [("Y", sun(32, 32, 24, rays=False)), ("K", cloud(14, 94, 84, PAD)), ("W", cloud(14, 94, 84))]
    if kind == 3:
        return [("W", cloud(2, 84, 96))]
    if kind == 4:
        return [("Y", sun(28, 24, 20, rays=False)), ("K", cloud(14, 66, 84, PAD)), ("W", cloud(14, 66, 84)),
                ("C", marks([(44, 84), (76, 84)], 0xC9))]
    if kind == 5:
        return [("W", cloud(4, 64, 92)), ("C", marks([(16, 84), (50, 84), (84, 84)], 0xC9))]
    if kind == 6:
        return [("W", cloud(4, 46, 92)), ("K", bolt(34, 36, 64, PAD)), ("Y", bolt(34, 36, 64))]
    if kind == 7:
        return [("W", cloud(4, 64, 92)), ("W", marks([(16, 84), (50, 84), (84, 84)], 0x2A))]
    return [("W", bars(4, 104, (24, 50, 76), 10))]


# ---------------------------------------------------------------- sampling
# Each cell is sampled at the ROM's own 8 x 8 dots, and given the glyph
# nearest its picture (squared error over the dots' coverage) of these:
# the blocks, lines, triangles, arcs and a few marks; no letters or
# pictures of things.
SKYLINE = set(range(0xB3, 0xB7)) | set(range(0xD3, 0xD7))     # spiky, not shapes
CANDIDATES = ([0x20, 0x27, 0x2A, 0x2C, 0x2E, 0x2F, 0x2D, 0x3D, 0x5F] +
              [gly for gly in range(0x80, 0xE5) if gly not in SKYLINE])


def coverage(layers, cols, rows, layout):
    """For each dot of the cells (cols x 8 by rows x 8): the hue of the
    shape on top there and how much it covers (0-1)."""
    cell_w, cell_h = (4.0, 3.0) if layout == 24 else (1.0, 3.0)
    area_w, area_h = cols * cell_w, rows * cell_h
    side = min(area_w, area_h)
    dots_w, dots_h = cols * 8, rows * 8
    sup = 4                                       # supersampling
    # the square, in supersampled dots, fitted in the middle of the area
    wid = dots_w * sup * side / area_w
    hgt = dots_h * sup * side / area_h
    off_x = (dots_w * sup - wid) / 2
    off_y = (dots_h * sup - hgt) / 2
    hues = [[None] * dots_w for _unused in range(dots_h)]
    amount = [[0.0] * dots_w for _unused in range(dots_h)]
    for hue, draw in layers:
        if isinstance(draw, tuple):
            continue
        img = Image.new("L", (dots_w * sup, dots_h * sup), 0)
        drw = ImageDraw.Draw(img)
        draw(Mapper(drw, off_x, off_y, wid / SIDE, hgt / SIDE), 1.0)
        small = img.resize((dots_w, dots_h), Image.BOX)
        for ypos in range(dots_h):
            for xpos in range(dots_w):
                val = small.getpixel((xpos, ypos)) / 255.0
                if hue == "K":
                    if val >= 0.5:
                        hues[ypos][xpos] = None
                        amount[ypos][xpos] = 0.0
                elif val >= 0.35:
                    hues[ypos][xpos] = hue
                    amount[ypos][xpos] = val
    return hues, amount


class Mapper:
    """Shapes drawn in the square's 0-100 coordinates, onto the area."""
    def __init__(self, drw, off_x, off_y, scale_x, scale_y):
        self.d, self.ox, self.oy, self.sx, self.sy = drw, off_x, off_y, scale_x, scale_y

    def _x(self, val):
        return self.ox + val * self.sx

    def _y(self, val):
        return self.oy + val * self.sy

    def _box(self, bit):
        return [self._x(bit[0]), self._y(bit[1]), self._x(bit[2]), self._y(bit[3])]

    def ellipse(self, box, fill):
        self.d.ellipse(self._box(box), fill=fill)

    def rectangle(self, box, fill):
        self.d.rectangle(self._box(box), fill=fill)

    def rounded_rectangle(self, box, radius, fill):
        self.d.rounded_rectangle(self._box(box), radius=radius * min(self.sx, self.sy), fill=fill)

    def line(self, pts, fill, width):
        coords = [(self._x(pts[idx]), self._y(pts[idx + 1])) for idx in range(0, len(pts), 2)]
        self.d.line(coords, fill=fill, width=max(1, int(round(width * min(self.sx, self.sy)))))

    def polygon(self, pts, fill):
        self.d.polygon([(self._x(pos_x), self._y(pos_y)) for pos_x, pos_y in pts], fill=fill)


def put_marks(cells, layers, cols, rows, layout):
    cell_w, cell_h = (4.0, 3.0) if layout == 24 else (1.0, 3.0)
    side = min(cols * cell_w, rows * cell_h)
    sq_c, sq_r = side / cell_w, side / cell_h
    off_col, orow = (cols - sq_c) / 2, (rows - sq_r) / 2
    for hue, draw in layers:
        if not isinstance(draw, tuple):
            continue
        _unused, pts, code = draw
        for xpos, ypos in pts:
            col = min(cols - 1, int(off_col + xpos / SIDE * sq_c))
            row = min(rows - 1, int(orow + ypos / SIDE * sq_r))
            cells[row * cols + col] = (code, HUE[hue])


def glyph_bits(rom):
    return {gly: [(rom[gly * 8 + ypos] >> (7 - xpos)) & 1 for ypos in range(8) for xpos in range(8)]
            for gly in CANDIDATES}


def encode(hues, amount, cols, rows, gbits):
    cells = []
    for row in range(rows):
        for col in range(cols):
            dots = [(hues[row * 8 + ypos][col * 8 + xpos], amount[row * 8 + ypos][col * 8 + xpos])
                    for ypos in range(8) for xpos in range(8)]
            weight = {}
            for dhue, amt in dots:
                if dhue:
                    weight[dhue] = weight.get(dhue, 0) + amt
            if not weight or max(weight.values()) < 3:
                cells.append((0x20, 0x00))
                continue
            hue = max(weight, key=lambda dhue: (weight[dhue], dhue == "W"))
            target = [amt if dhue == hue else 0.0 for dhue, amt in dots]
            best_g, best_e = 0x20, None
            for gly, bits in gbits.items():
                err = sum((want - have) * (want - have) for want, have in zip(target, bits))
                if best_e is None or err < best_e - 1e-9:
                    best_g, best_e = gly, err
            cells.append((best_g, HUE[hue] if best_g != 0x20 else 0x00))
    return cells


# ---------------------------------------------------------------- digits
# The big temperature, 24 x 24: 4 x 6 dots (2 x 3 cells) a digit, the
# point and minus narrower.
DIGITS = {
    "0": [".##.", "#..#", "#..#", "#..#", "#..#", ".##."],
    "1": [".#..", "##..", ".#..", ".#..", ".#..", "###."],
    "2": [".##.", "#..#", "..#.", ".#..", "#...", "####"],
    "3": ["###.", "...#", ".##.", "...#", "...#", "###."],
    "4": ["#..#", "#..#", "#..#", "####", "...#", "...#"],
    "5": ["####", "#...", "###.", "...#", "...#", "###."],
    "6": [".##.", "#...", "###.", "#..#", "#..#", ".##."],
    "7": ["####", "...#", "..#.", ".#..", ".#..", ".#.."],
    "8": [".##.", "#..#", ".##.", "#..#", "#..#", ".##."],
    "9": [".##.", "#..#", "#..#", ".###", "...#", ".##."],
    "-": ["....", "....", "###.", "....", "....", "...."],
    ".": ["..", "..", "..", "..", "..", "#."],
}
DIGIT_ORDER = "0123456789-."


def digit_cells(cell_ht):
    rows = DIGITS[cell_ht]
    wid = len(rows[0]) // 2
    cells = []
    for row in range(3):
        for col in range(wid):
            quad = tuple(1 if rows[row * 2 + ypos][col * 2 + xpos] == "#" else 0 for ypos in range(2) for xpos in range(2))
            if quad in QUARTERS:
                cells.append(QUARTERS[quad])
            else:
                cells.append(THREE[quad])     # (the digits use none: checked)
    return wid, cells


# ---------------------------------------------------------------- output

def c_array(name, cells, per_line=12):
    lines = ["static const uint8_t %s[] = {" % name]
    for idx in range(0, len(cells), per_line):
        lines.append("    " + ", ".join("0x%02X" % val for val in cells[idx:idx + per_line]) + ",")
    lines.append("};")
    return lines


def pack(cells):
    """glyphs, then nibbles two a byte (the first in the high nibble)"""
    gly = [col[0] for col in cells]
    num = [col[1] for col in cells]
    if len(num) % 2:
        num.append(0)
    return gly + [(num[idx] << 4) | num[idx + 1] for idx in range(0, len(num), 2)]


SIZES = {24: dict(big=(6, 8), small=(4, 4)), 48: dict(big=(12, 4), small=(9, 3))}


def build(rom):
    gbits = glyph_bits(rom)
    out = {}
    for layout, size in SIZES.items():
        res = {}
        for name, maker, (cols, rows) in (("big", big, size["big"]), ("small", small, size["small"])):
            res[name] = []
            for kind in range(len(KINDS)):
                layers = maker(kind)
                hues, amount = coverage(layers, cols, rows, layout)
                cells = encode(hues, amount, cols, rows, gbits)
                put_marks(cells, layers, cols, rows, layout)
                res[name].append(cells)
        out[layout] = res
    return out


def write_c(icons):
    lines = [
        "/*",
        " * icons.c -- made by osic1p/tools/mkicons_osi.py: don't edit. The",
        " * pictures for each kind of weather (icons.h), in the layout's cells:",
        " * each picture's glyphs row by row, then its colour nibbles two a byte.",
        " */",
        "",
        "#include <stdint.h>",
        "#include \"icons.h\"",
        "",
    ]
    for layout, cond in ((48, "#if OSI_LAYOUT == 48"), (24, "#else")):
        lines.append(cond)
        lines.append("")
        for name in ("big", "small"):
            flat = []
            for cells in icons[layout][name]:
                flat += pack(cells)
            lines += c_array("icon_%s_%d" % (name, layout), flat)
            lines.append("")
        lines.append("const uint8_t *const icon_big[ICON_KINDS] = {")
        num = len(pack(icons[layout]["big"][0]))
        lines.append("    " + ", ".join("icon_big_%d + %d" % (layout, idx * num) for idx in range(len(KINDS))) + ",")
        lines.append("};")
        lines.append("const uint8_t *const icon_small[ICON_KINDS] = {")
        num = len(pack(icons[layout]["small"][0]))
        lines.append("    " + ", ".join("icon_small_%d + %d" % (layout, idx * num) for idx in range(len(KINDS))) + ",")
        lines.append("};")
        lines.append("")
        if layout == 24:
            glyphs, index, widths = [], [], []
            for cell_ht in DIGIT_ORDER:
                wid, cells = digit_cells(cell_ht)
                index.append(len(glyphs))
                widths.append(wid)
                glyphs += cells
            lines += c_array("digit_cells", glyphs)
            lines.append("")
            lines.append("/* each digit's first cell and width, \"%s\" */" % DIGIT_ORDER)
            lines += [line.replace("static const", "const") for line in c_array("digit_at", index)]
            lines += [line.replace("static const", "const") for line in c_array("digit_w", widths)]
            lines.append("const uint8_t *const digit_glyphs = digit_cells;")
            lines.append("")
    lines.append("#endif")
    open(OUT_C, "w").write("\n".join(lines) + "\n")


# ---------------------------------------------------------------- sheets

def solid(cells):
    """Colour on whole cells only: a hued cell not wholly lit is white."""
    return [(gly, num if gly == 0xA1 else 0x00) for gly, num in cells]


def render(rom, cells, cols, rows, layout, colour, scale=3):
    cell_wd, cell_ht = (8 * 4, 8 * 3) if layout == 24 else (8, 8 * 3)    # the cell's shape, 4:3 or 1:3
    img = Image.new("RGB", (cols * cell_wd, rows * cell_ht), (0, 0, 0))
    pos_x = img.load()
    for idx, (gly, nib) in enumerate(cells):
        col, row = idx % cols, idx // cols
        inv = nib & 1 and colour
        hue = [kind for kind, val in HUE.items() if val == nib & 0x0E]
        rgb = RGB[hue[0]] if hue and colour else (255, 255, 255)
        dim = tuple(int(val * DIM) for val in rgb) if (colour and nib & 0x0E) else (0, 0, 0)
        if not colour and nib & 1:
            bits = [kind for kind, val in QUARTERS.items() if val == gly]
            gly = THREE[tuple(1 - bit for bit in bits[0])] if bits else gly
        for ypos in range(cell_ht):
            for xpos in range(cell_wd):
                bit = (rom[gly * 8 + ypos * 8 // cell_ht] >> (7 - xpos * 8 // cell_wd)) & 1
                if inv:
                    bit ^= 1
                pos_x[col * cell_wd + xpos, row * cell_ht + ypos] = rgb if bit else dim
    return img.resize((img.width * scale // 2, img.height * scale // 2), Image.NEAREST)


def sheets(rom, icons):
    os.makedirs(OUT_PNG, exist_ok=True)
    for layout in (24, 48):
        tiles = []
        for name in ("big", "small"):
            cols, rows = SIZES[layout][name]
            for colour, fix in ((True, lambda col: col), (True, solid), (False, lambda col: col)):
                tiles.append([render(rom, fix(cells), cols, rows, layout, colour)
                              for cells in icons[layout][name]])
        gap = 12
        width = max(sum(tile.width + gap for tile in row) for row in tiles) + gap
        height = sum(max(tile.height for tile in row) + gap for row in tiles) + gap
        sheet = Image.new("RGB", (width, height), (60, 60, 60))
        ypos = gap
        for row in tiles:
            xpos = gap
            for tile in row:
                sheet.paste(tile, (xpos, ypos))
                xpos += tile.width + gap
            ypos += max(tile.height for tile in row) + gap
        path = os.path.join(OUT_PNG, "icons-%d.png" % layout)
        sheet.save(path)
        print("mkicons_osi: %s" % path)


def main():
    rom = load_rom()
    icons = build(rom)
    write_c(icons)
    print("mkicons_osi: %s" % OUT_C)
    sheets(rom, icons)


if __name__ == "__main__":
    main()
