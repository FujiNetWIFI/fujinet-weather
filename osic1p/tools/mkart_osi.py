#!/usr/bin/env python3
"""
mkart_osi.py -- Weather's pictures for the Challenger 1P, placed by hand:
osic1p/art/weather.art (the cells, glyph and colour each) makes
osic1p/src/icons.c, and preview sheets in build/osic1p/art/ drawn with the
character ROM (FujiNet Go OSI's tools/roms/chgsup2.u41, or OSI_CHARGEN) and
the 630's colour as FujiNet Go OSI draws it. The build uses the committed
icons.c: run this by hand after changing the art.

The C1P's screen is its character ROM's glyphs, a nibble of the 630 board's
colour a cell: bit 0 inverts the cell, bits 1-3 are red, green and blue. A
lit dot is the colour at full, an unlit one a dim version of it, and colour
0 is white on black: so only colour 0 has black in it, and a coloured cell
is a box. The pictures keep colour to cells inside a shape.

A TV shows 24 x 24 cells or 48 x 12 on the same 4:3: a dot is 4/3 as wide
as tall in the one, 1/3 in the other.

weather.art:
  # a comment
  size NAME LAYOUT COLS ROWS        the cells of each picture of a size
  part NAME LAYOUT COLS ROWS        a piece, its rows next
  pic SIZE LAYOUT KIND              a picture, its rows next, or:
  + PART COL ROW                    a piece laid on it (its '..' let the
                                    picture's cells through)
  digits LAYOUT COLS ROWS           the big temperature's digits, one
  glyph CHR                         after another, each a glyph CHR line
                                    and its rows ('-', '.', 'o' degree)
A cell: '..' none (a blank under a piece), '__' a blank, or two hex digits,
the glyph, then a colour letter: none or k colour 0, i colour 0 inverted, r
g y b m c w (red green yellow blue magenta cyan white on grey), capital to
invert.

Usage: mkart_osi.py [--no-c] [--strict]   (--no-c: sheets only; --strict: fail on a warning)
"""

import os
import random
import sys

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
ART = os.path.join(ROOT, "osic1p", "art", "weather.art")
OUT_C = os.path.join(ROOT, "osic1p", "src", "icons.c")
OUT_PNG = os.path.join(ROOT, "build", "osic1p", "art")
CHARGEN = os.environ.get("OSI_CHARGEN", os.path.expanduser(
    "~/Workspace/fujinet-go-osi-desktop/tools/roms/chgsup2.u41"))

KINDS = ["clear", "mainly", "partly", "cloudy", "showers", "rain", "thunder", "snow", "fog",
         "clear-night", "mainly-night", "partly-night"]
DAY_KINDS = 9

LETTER = {"k": 0x00, "i": 0x01, "r": 0x02, "g": 0x04, "y": 0x06, "b": 0x08, "m": 0x0A,
          "c": 0x0C, "w": 0x0E}
for _key, _val in list(LETTER.items()):
    if _key not in "ki":
        LETTER[_key.upper()] = _val | 1

# The 630's levels (FujiNet Go OSI's core/osi/video.c, after osiemu)
BRIGHT, DIM = 254, 118
MONO = (0xF0, 0xF0, 0xF0)

# A dot's size in the sheets' pixels: 24 x 24 and 48 x 12 on one 768 x 576
DOT = {24: (4, 3), 48: (2, 6)}
TRANSPARENT = None


def load_rom():
    try:
        return open(CHARGEN, "rb").read()
    except OSError:
        sys.exit("mkart_osi: no character ROM %s (OSI_CHARGEN)" % CHARGEN)


# ---------------------------------------------------------------- the art

class Art:
    def __init__(self):
        self.sizes = {}          # (name, layout) -> (cols, rows)
        self.parts = {}          # (name, layout) -> ("cells"|"pixels", cols, rows, data)
        self.pics = {}           # (size, layout, kind) -> cells
        self.digits = {}         # layout -> (rows, {chr: (wid, cells)})
        self.warnings = []


def cell(tok, where):
    if tok == "..":
        return TRANSPARENT
    if tok == "__":
        return (0x20, 0x00)
    try:
        gly = int(tok[:2], 16)
    except ValueError:
        sys.exit("mkart_osi: %s: bad cell %r" % (where, tok))
    if len(tok) == 2:
        return (gly, 0x00)
    if len(tok) != 3 or tok[2] not in LETTER:
        sys.exit("mkart_osi: %s: bad colour in %r" % (where, tok))
    return (gly, LETTER[tok[2]])


# Pixels: a picture drawn on blocks of a cell's dots, the glyph found from
# the ROM: 24 x 24, 4 x 4 dots a pixel (2 x 2 a cell: the ROM's quarters,
# its triangles standing in for three quarters); 48 x 12, 4 x 1 (2 x 8 a
# cell: the ROM's bars and halves). A pixel's letter: '-' none (a layer
# below shows), '.' black, W white (colour 0), G white on g grey (colour
# 14), Y/y yellow, C/c cyan, B/b blue, R/r red, M/m magenta, V/v green:
# the capital lit, the small the dim of a cell of that colour. A cell is
# colour 0 (W and black) or one colour (its two letters): black in a
# coloured cell goes dim, a colour meeting white keeps the cell if it has
# the most of it (else its pixels go black), and two colours in one cell
# are warned of.
BLOCK = {24: (4, 4), 48: (4, 1)}
PIX_HUE = {"G": 0x0E, "Y": 0x06, "C": 0x0C, "B": 0x08, "R": 0x02, "M": 0x0A, "V": 0x04}


def block_table(rom, layout):
    """pattern (tuple of 0/1, row by row) -> glyph, from the ROM"""
    blk_w, blk_h = BLOCK[layout]
    per_x, per_y = 8 // blk_w, 8 // blk_h
    table = {}
    for gly in [0x20] + list(range(0x80, 0x100)):
        dots = [[(rom[gly * 8 + ypos] >> (7 - xpos)) & 1 for xpos in range(8)] for ypos in range(8)]
        pat = []
        for byy in range(per_y):
            for bxx in range(per_x):
                vals = {dots[byy * blk_h + ypos][bxx * blk_w + xpos] for ypos in range(blk_h) for xpos in range(blk_w)}
                if len(vals) != 1:
                    break
                pat.append(vals.pop())
            else:
                continue
            break
        else:
            table.setdefault(tuple(pat), gly)
    if layout == 24:        # three quarters: the triangles
        for pat, gly in (((0, 1, 1, 1), 0xB0), ((1, 0, 1, 1), 0xB2), ((1, 1, 0, 1), 0xB1), ((1, 1, 1, 0), 0xAF)):
            table.setdefault(pat, gly)
    return table


def pixels_to_cells(pix, cols, rows, layout, table, where, warn):
    blk_w, blk_h = BLOCK[layout]
    per_x, per_y = 8 // blk_w, 8 // blk_h
    cells = []
    for row in range(rows):
        for col in range(cols):
            lets = [pix[row * per_y + byy][col * per_x + bxx] for byy in range(per_y) for bxx in range(per_x)]
            lets = ["." if let == "-" else let for let in lets]
            hues = {let.upper() for let in lets if let not in ".W"}
            if "G" in hues and "W" in lets:
                lets = ["G" if let == "W" else let for let in lets]
            if hues and len(hues) == 1 and ("." in lets or "W" in lets):
                # a colour meets white or black in one cell: the more of
                # it wins; the other's pixels go black
                mine = sum(1 for let in lets if let.upper() in hues)
                if "W" in lets and mine * 2 <= len(lets):
                    lets = ["." if let.upper() in hues else let for let in lets]
                    hues = set()
                else:
                    lets = [sorted(hues)[0].lower() if let in ".W" else let for let in lets]
            if not hues:
                nib, lit = 0x00, [1 if let == "W" else 0 for let in lets]
            else:
                if len(hues) > 1:
                    warn("%s: cell %d,%d mixes %s" % (where, col, row, "".join(sorted(set(lets)))))
                hue = sorted(hues)[0]
                nib, lit = PIX_HUE[hue], [1 if let.isupper() and let != "." else 0 for let in lets]
            pat = tuple(lit)
            gly = table.get(pat)
            if gly is None:
                best = min(table, key=lambda cand: sum(mine != want for mine, want in zip(cand, pat)))
                gly = table[best]
                warn("%s: cell %d,%d: no glyph for %s, %02X" % (where, col, row, "".join(map(str, pat)), gly))
            cells.append((gly, nib if gly != 0x20 or hues else 0x00))
    return cells


def parse(path, rom):
    art = Art()
    lines = open(path).read().split("\n")
    idx = 0
    tables = {layout: block_table(rom, layout) for layout in BLOCK}

    def rows_of(num_rows, num_cols, where):
        nonlocal idx
        out = []
        while len(out) < num_rows * num_cols:
            if idx >= len(lines):
                sys.exit("mkart_osi: %s: %d rows, want %d" % (where, len(out) // num_cols, num_rows))
            line = lines[idx].split("#")[0].split()
            idx += 1
            if not line:
                continue
            if len(line) != num_cols:
                sys.exit("mkart_osi: %s line %d: %d cells, want %d" % (where, idx, len(line), num_cols))
            out += [cell(tok, "%s line %d" % (where, idx)) for tok in line]
        return out

    def pix_of(layout, num_rows, num_cols, where):
        nonlocal idx
        blk_w, blk_h = BLOCK[layout]
        want_w, want_h = num_cols * 8 // blk_w, num_rows * 8 // blk_h
        out = []
        while len(out) < want_h:
            if idx >= len(lines):
                sys.exit("mkart_osi: %s: %d pixel rows, want %d" % (where, len(out), want_h))
            line = lines[idx].split("#")[0].strip()
            idx += 1
            if not line:
                continue
            if len(line) != want_w or any(let not in "-.WGgYyCcBbRrMmVv" for let in line):
                sys.exit("mkart_osi: %s line %d: %r, want %d pixels" % (where, idx, line, want_w))
            out.append(line)
        return out

    while idx < len(lines):
        words = lines[idx].split("#")[0].split()
        idx += 1
        if not words:
            continue
        where = "%s:%d" % (os.path.basename(path), idx)
        if words[0] == "size":
            art.sizes[(words[1], int(words[2]))] = (int(words[3]), int(words[4]))
        elif words[0] == "part":
            layout, cols, rows = int(words[2]), int(words[3]), int(words[4])
            art.parts[(words[1], layout)] = ("cells", cols, rows, rows_of(rows, cols, where))
        elif words[0] == "pixels":
            layout, cols, rows = int(words[2]), int(words[3]), int(words[4])
            art.parts[(words[1], layout)] = ("pixels", cols, rows, pix_of(layout, rows, cols, where))
        elif words[0] == "pic":
            size, layout, kind = words[1], int(words[2]), words[3]
            if kind not in KINDS:
                sys.exit("mkart_osi: %s: no kind %s" % (where, kind))
            cols, rows = art.sizes[(size, layout)]
            blk_w, blk_h = BLOCK[layout]
            per_x, per_y = 8 // blk_w, 8 // blk_h
            canvas = [["-"] * (cols * per_x) for _unused in range(rows * per_y)]
            layers = []
            while idx < len(lines):
                peek = lines[idx].split("#")[0].split()
                if not peek:
                    idx += 1
                    continue
                if peek[0] == "+":
                    if (peek[1], layout) not in art.parts:
                        sys.exit("mkart_osi: %s: no part %s" % (where, peek[1]))
                    layers.append((art.parts[(peek[1], layout)], int(peek[2]), int(peek[3])))
                    idx += 1
                    continue
                if peek[0] in ("size", "part", "pixels", "pic", "digits", "glyph"):
                    break
                layers.append((("cells", cols, rows, rows_of(rows, cols, where)), 0, 0))
            # In order, later on top: a piece of pixels owns each cell it
            # touches (what was drawn there before goes black, a glyph laid
            # there goes); a piece of glyphs replaces its cells.
            over = {}

            for (kind_of, pcols, prows, data), at_c, at_r in layers:
                if kind_of == "cells":
                    for row in range(prows):
                        for col in range(pcols):
                            val = data[row * pcols + col]
                            if val is not TRANSPARENT and 0 <= at_c + col < cols and 0 <= at_r + row < rows:
                                over[(at_c + col, at_r + row)] = val
                    continue
                touched = {}
                for pyy, line in enumerate(data):
                    for pxx, let in enumerate(line):
                        cyy, cxx = at_r * per_y + pyy, at_c * per_x + pxx
                        if let != "-" and 0 <= cyy < len(canvas) and 0 <= cxx < len(canvas[0]):
                            touched[(cxx // per_x, cyy // per_y)] = True
                for (ccx, ccy) in touched:
                    over.pop((ccx, ccy), None)
                    for pyy in range(ccy * per_y, ccy * per_y + per_y):
                        for pxx in range(ccx * per_x, ccx * per_x + per_x):
                            if canvas[pyy][pxx] != "-":
                                canvas[pyy][pxx] = "."
                for pyy, line in enumerate(data):
                    for pxx, let in enumerate(line):
                        cyy, cxx = at_r * per_y + pyy, at_c * per_x + pxx
                        if let != "-" and 0 <= cyy < len(canvas) and 0 <= cxx < len(canvas[0]):
                            canvas[cyy][cxx] = let
            cells = pixels_to_cells(canvas, cols, rows, layout, tables[layout], "%s %s %d" % (kind, size, layout),
                                    art.warnings.append)
            for (ccx, ccy), val in over.items():
                cells[ccy * cols + ccx] = val
            art.pics[(size, layout, kind)] = cells
        elif words[0] == "digits":
            art.digits[int(words[1])] = (int(words[2]), {})
        elif words[0] == "glyph":
            layout = list(art.digits)[-1]
            rows, table = art.digits[layout]
            wid = int(words[2])
            if len(words) > 3 and words[3] == "cells":
                cells = [val or (0x20, 0) for val in rows_of(rows, wid, where)]
            else:
                cells = pixels_to_cells(pix_of(layout, rows, wid, where), wid, rows, layout, tables[layout],
                                        "digit %s" % words[1], art.warnings.append)
            table[words[1]] = (wid, cells)
        else:
            sys.exit("mkart_osi: %s: what is %r" % (where, words[0]))
    return art


# ---------------------------------------------------------------- drawing

def colours(nib, colour):
    """(lit, unlit) RGB of a cell's colour nibble"""
    if not colour:
        return MONO, (0, 0, 0)
    inv, rgb = nib & 1, (nib >> 1) & 7
    if rgb == 0:
        lit, unlit = (BRIGHT,) * 3, (0, 0, 0)
    else:
        lit = tuple(BRIGHT if rgb & (1 << bit) else 0 for bit in range(3))
        unlit = tuple(DIM if rgb & (1 << bit) else 0 for bit in range(3))
    return (unlit, lit) if inv else (lit, unlit)


def render(rom, cells, cols, rows, layout, colour, scale=1):
    dot_w, dot_h = DOT[layout]
    dot_w, dot_h = dot_w * scale, dot_h * scale
    img = Image.new("RGB", (cols * 8 * dot_w, rows * 8 * dot_h), (0, 0, 0))
    drw = ImageDraw.Draw(img)
    for idx, (gly, nib) in enumerate(cells):
        col, row = idx % cols, idx // cols
        lit, unlit = colours(nib, colour)
        base_x, base_y = col * 8 * dot_w, row * 8 * dot_h
        drw.rectangle([base_x, base_y, base_x + 8 * dot_w - 1, base_y + 8 * dot_h - 1], fill=unlit)
        for ypos in range(8):
            bits = rom[gly * 8 + ypos]
            for xpos in range(8):
                if bits & (0x80 >> xpos):
                    pos_x, pos_y = base_x + xpos * dot_w, base_y + ypos * dot_h
                    drw.rectangle([pos_x, pos_y, pos_x + dot_w - 1, pos_y + dot_h - 1], fill=lit)
    return img


def font(size=14):
    for name in ("DejaVuSans.ttf", "/usr/share/fonts/TTF/DejaVuSans.ttf"):
        try:
            return ImageFont.truetype(name, size)
        except OSError:
            pass
    return ImageFont.load_default()


def sheet(tiles, path, cols, labels=None, gap=14, back=(64, 64, 64)):
    """tiles: images, laid cols to a row, a label under each if given"""
    fnt = font()
    lab_h = 20 if labels else 0
    cell_w = max(tile.width for tile in tiles)
    cell_h = max(tile.height for tile in tiles) + lab_h
    rows = (len(tiles) + cols - 1) // cols
    img = Image.new("RGB", (gap + cols * (cell_w + gap), gap + rows * (cell_h + gap)), back)
    drw = ImageDraw.Draw(img)
    for idx, tile in enumerate(tiles):
        pos_x = gap + (idx % cols) * (cell_w + gap)
        pos_y = gap + (idx // cols) * (cell_h + gap)
        img.paste(tile, (pos_x + (cell_w - tile.width) // 2, pos_y))
        if labels:
            drw.text((pos_x, pos_y + cell_h - lab_h + 3), labels[idx], fill=(230, 230, 230), font=fnt)
    img.save(path)
    print("mkart_osi: %s" % path)


# ---------------------------------------------------------------- icons.c

def pack(cells):
    """glyphs, then nibbles two a byte (the first in the high nibble)"""
    gly = [val[0] for val in cells]
    num = [val[1] for val in cells]
    if len(num) % 2:
        num.append(0)
    return gly + [(num[idx] << 4) | num[idx + 1] for idx in range(0, len(num), 2)]


def c_array(name, vals, per_line=12, static=True):
    out = ["%sconst uint8_t %s[] = {" % ("static " if static else "", name)]
    for idx in range(0, len(vals), per_line):
        out.append("    " + ", ".join("0x%02X" % val for val in vals[idx:idx + per_line]) + ",")
    out.append("};")
    return out


DIGIT_ORDER = "0123456789-.o"


def write_c(art):
    lines = [
        "/*",
        " * icons.c -- made by osic1p/tools/mkart_osi.py from osic1p/art/weather.art:",
        " * don't edit. The pictures for each kind of weather (icons.h) and the big",
        " * temperature's digits, in the layout's cells: each picture's glyphs row by",
        " * row, then its colour nibbles two a byte.",
        " */",
        "",
        "#include <stdint.h>",
        "#include \"icons.h\"",
        "",
    ]
    for layout, cond in ((48, "#if OSI_LAYOUT == 48"), (24, "#else")):
        lines.append(cond)
        lines.append("")
        for size, kinds in (("big", KINDS), ("small", KINDS[:DAY_KINDS])):
            flat = []
            for kind in kinds:
                flat += pack(art.pics[(size, layout, kind)])
            lines += c_array("icon_%s_%d" % (size, layout), flat)
            lines.append("")
        for size, kinds, num_name in (("big", KINDS, "ICON_PICS"), ("small", KINDS[:DAY_KINDS], "ICON_KINDS")):
            num = len(pack(art.pics[(size, layout, kinds[0])]))
            lines.append("const uint8_t *const icon_%s[%s] = {" % (size, num_name))
            refs = ["icon_%s_%d + %d" % (size, layout, idx * num) for idx in range(len(kinds))]
            for idx in range(0, len(refs), 4):
                lines.append("    " + ", ".join(refs[idx:idx + 4]) + ",")
            lines.append("};")
        lines.append("")
        rows, table = art.digits[layout]
        glyphs, index, widths = [], [], []
        for chr_ in DIGIT_ORDER:
            wid, cells = table[chr_]
            index.append(len(glyphs))
            widths.append(wid)
            glyphs += [val[0] for val in cells]
        lines += c_array("digit_cells", glyphs)
        lines.append("")
        lines.append("/* each one's first cell and width, \"%s\" */" % DIGIT_ORDER)
        lines += c_array("digit_at", index, static=False)
        lines += c_array("digit_w", widths, static=False)
        lines.append("const uint8_t *const digit_glyphs = digit_cells;")
        lines.append("")
    lines.append("#endif")
    open(OUT_C, "w").write("\n".join(lines) + "\n")
    print("mkart_osi: %s" % OUT_C)


# ---------------------------------------------------------------- sheets

def frame(img, pad=8):
    out = Image.new("RGB", (img.width + 2 * pad, img.height + 2 * pad), (0, 0, 0))
    out.paste(img, (pad, pad))
    return out


def sheets(rom, art):
    os.makedirs(OUT_PNG, exist_ok=True)
    for layout in (24, 48):
        for size in ("big", "small"):
            kinds = [kind for kind in KINDS if (size, layout, kind) in art.pics]
            if not kinds:
                continue
            cols, rows = art.sizes[(size, layout)]
            scale = 2 if size == "small" else 1
            for colour in (True, False):
                tiles = [frame(render(rom, art.pics[(size, layout, kind)], cols, rows, layout, colour, scale))
                         for kind in kinds]
                name = "%s-%d-%s" % (size, layout, "colour" if colour else "mono")
                sheet(tiles, os.path.join(OUT_PNG, name + ".png"), 6, kinds)
                # the test: shuffled, no names, real size
                order = list(range(len(kinds)))
                random.Random(layout * 7 + len(size) + colour).shuffle(order)
                tiles = [frame(render(rom, art.pics[(size, layout, kinds[idx])], cols, rows, layout, colour))
                         for idx in order]
                sheet(tiles, os.path.join(OUT_PNG, "test-" + name + ".png"), 6,
                      ["%c" % (65 + num) for num in range(len(order))])
                with open(os.path.join(OUT_PNG, "test-" + name + ".key"), "w") as key:
                    for num, idx in enumerate(order):
                        key.write("%c %s\n" % (65 + num, kinds[idx]))


def main():
    rom = load_rom()
    art = parse(ART, rom)
    for line in art.warnings:
        print("mkart_osi: warning: %s" % line)
    if "--no-c" not in sys.argv:
        write_c(art)
    if "--strict" in sys.argv and art.warnings:
        sys.exit("mkart_osi: %d warnings" % len(art.warnings))
    sheets(rom, art)


if __name__ == "__main__":
    main()
