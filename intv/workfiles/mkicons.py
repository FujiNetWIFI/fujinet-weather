#!/usr/bin/env python3
"""Generate icons.bas (IntyBASIC GRAM data) from the Adam port's sprites.

Usage: python3 workfiles/mkicons.py icons.bas workfiles/preview.png

The Adam port (adam/src/sprite.c) draws each weather condition by layering
1-4 single-color 16x16 TMS9918 sprites (cloud over sun over rain, etc.).
Its spritedata[] patterns are embedded below verbatim: 32 bytes each,
bytes 0-15 the left 8x16 column top to bottom, bytes 16-31 the right
column, bit 7 leftmost -- the same bit order as STIC GRAM cards, so the
conversion is pure re-blocking, no bit shuffling.

Two data sets come out, both packed png2map.py-style (4 DATA words per
8x8 card, earlier row in the LOW byte):

  mob_layers   the 11 patterns the day/night recipes use, 4 cards each in
               MOB order [left rows 0-7][left 8-15][right 0-7][right 8-15]
               -- an 8x16 DOUBLEY MOB pair per column.  The today screen
               DEFINEs up to 4 of these (16 cards) and layers them as 8
               MOBs, reproducing the Adam compositing in color.
  icon_merged  the 9 day-recipe compositions OR'd flat, 4 cards each in
               BACKTAB order [TL][TR][BL][BR], for the forecast screen's
               single-color 2x2-card icons.

Plus the recipe table the today screen resolves at runtime (see the
LAYER COLOR CODES comment in the emitted file) and the forecast per-icon
color table.  Layer order is front to back, matching both TMS9918 and
STIC priority (lower sprite number wins).

Changes vs the Adam recipes, deliberate:
  - Adam's BLACK back-cloud layers become white/grey (black vanishes on
    the night screen's black background).
  - SHOWER_RAIN uses the day cloud stack at night too (Adam swaps in
    cloud+moon; keeping one stack saves a layer and reads the same).
  - The Adam SNOW case falls through into MIST (missing break) -- a bug,
    not replicated.
  - Night substitutes the moon for any sun layer at runtime (code 0);
    rain layers take the scheme's rain color (code 3).
"""

import sys

# adam/src/sprite.c spritedata[], patterns 0-17.
SPRITEDATA = {
    "sun_all_rays": [  # 0 Sunny
        0x04, 0x44, 0x20, 0x07, 0x0F, 0x1F, 0x1F, 0x1F, 0xDF, 0x1F, 0x1F, 0x0F, 0x07, 0x20, 0x44, 0x04,
        0x20, 0x22, 0x04, 0xE0, 0xF0, 0xF8, 0xF8, 0xF8, 0xFB, 0xF8, 0xF8, 0xF0, 0xE0, 0x04, 0x22, 0x20],
    "sun_rays_above": [  # 1 Half Sunny
        0x04, 0x44, 0x20, 0x07, 0x0F, 0x9F, 0x5F, 0x1F, 0x1F, 0x1F, 0x1F, 0x0F, 0x07, 0x00, 0x00, 0x00,
        0x20, 0x22, 0x04, 0xE0, 0xF1, 0xFA, 0xF8, 0xF8, 0xF8, 0xF8, 0xF8, 0xF0, 0xE0, 0x00, 0x00, 0x00],
    "cloud": [  # 2 Cloud 1
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x03, 0x07, 0x6F, 0xFF, 0xFF, 0xFF, 0x7F, 0x1F, 0x0F,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0xCC, 0xFE, 0xFF, 0xFF, 0xFF, 0xFE, 0xF8, 0xF0],
    "cloud_high_r": [  # 4 Cloud 3
        0x00, 0x00, 0x03, 0x07, 0x6F, 0xFF, 0xFF, 0xFF, 0x7F, 0x1F, 0x0F, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x80, 0xCC, 0xFE, 0xFF, 0xFF, 0xFF, 0xFE, 0xF8, 0xF0, 0x00, 0x00, 0x00, 0x00, 0x00],
    "cloud_higher_r": [  # 5 Cloud 4
        0x03, 0x07, 0x6F, 0xFF, 0xFF, 0xFF, 0x7F, 0x1F, 0x0F, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x80, 0xCC, 0xFE, 0xFF, 0xFF, 0xFF, 0xFE, 0xF8, 0xF0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00],
    "dotted_cloud": [  # 6 Mist 1
        0x05, 0x00, 0x20, 0x00, 0x40, 0x00, 0x80, 0x00, 0x20, 0x00, 0x40, 0x00, 0x10, 0x00, 0x0B, 0x00,
        0xB4, 0x00, 0x08, 0x00, 0x02, 0x00, 0x01, 0x00, 0x02, 0x00, 0x01, 0x00, 0x02, 0x00, 0x68, 0x00],
    "mist": [  # 7 Mist 2
        0x00, 0x00, 0x0D, 0x00, 0x1B, 0x00, 0x37, 0x00, 0x2F, 0x00, 0x1B, 0x00, 0x06, 0x00, 0x00, 0x00,
        0x00, 0x00, 0xE0, 0x00, 0xD8, 0x00, 0xEC, 0x00, 0xD8, 0x00, 0xEC, 0x00, 0xD0, 0x00, 0x00, 0x00],
    "moon": [  # 8 Moon
        0x03, 0x0F, 0x1F, 0x3F, 0x3E, 0x7E, 0x7C, 0x7C, 0x7C, 0x7C, 0x7E, 0x3E, 0x3F, 0x1F, 0x0F, 0x03,
        0xE0, 0xF0, 0xFC, 0x84, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x84, 0xFC, 0xF0, 0xE0],
    "lightning_r": [  # C Lightning 2
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x03, 0x07, 0x00, 0x00, 0x00, 0x03, 0x01, 0x01,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x60, 0xC0, 0x80, 0x00, 0xF8, 0x30, 0x60, 0xC0, 0xE0, 0xC0, 0x00],
    "rain_long": [  # D Rain 1 (dense, streaks start higher)
        0x00, 0x00, 0x00, 0x00, 0x08, 0x0A, 0x02, 0x10, 0x14, 0x05, 0x21, 0x28, 0x0A, 0x42, 0x50, 0x14,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x04, 0x84, 0xA0, 0x2A, 0x0A, 0x40, 0x54, 0x14, 0x80, 0xA8, 0x20],
    "rain_short": [  # E Rain 2
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x05, 0x21, 0x28, 0x0A, 0x42, 0x50, 0x14,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x08, 0x41, 0x55, 0x14, 0x80, 0xAA, 0x22],
    "snow": [  # F Snow 1
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x24, 0x0A, 0x04, 0x20, 0x51, 0x20, 0x00, 0x44, 0xE0, 0x40,
        0x00, 0x00, 0x00, 0x80, 0x00, 0x20, 0x50, 0x22, 0x05, 0x92, 0x40, 0x90, 0x00, 0x4A, 0xE0, 0x44],
    "snow_short": [  # 10 Snow 2 (sparse, lower half)
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x04, 0x00, 0x00, 0x24, 0x80, 0x15, 0x4A, 0xA4, 0x49,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x20, 0x00, 0x02, 0x00, 0x84, 0x01, 0x12, 0x45, 0xA2, 0x48],
}

# mob_layers slot order; weather.bas indexes this via the recipe table and
# PAT_MOON (the night stand-in for either sun pattern).
PATTERNS = ["sun_all_rays", "sun_rays_above", "cloud", "cloud_high_r",
            "cloud_higher_r", "dotted_cloud", "mist", "moon",
            "lightning_r", "rain_long", "rain_short", "snow", "snow_short"]

# Layer color codes, resolved by weather.bas at draw time.
SUN, WHITE, GREY, RAIN, YELLOW = 0, 1, 2, 3, 4
CODE_NAMES = {SUN: "SUN", WHITE: "WHITE", GREY: "GREY", RAIN: "RAIN",
              YELLOW: "YELLOW"}

# Front-to-back layer stacks; 0-8 are from adam/src/sprite.c save_sprite()
# (see module docstring for the deliberate differences), 9-14 are new
# compositions from the same pattern set so every WMO code family gets a
# distinct icon (open-meteo/open-meteo#789: most icon sets collapse them).
# Icon indices are what wmo_map in weather.bas hands out.
RECIPES = [
    ("clear",        [("sun_all_rays", SUN)]),
    ("few_clouds",   [("cloud", WHITE), ("sun_rays_above", SUN)]),
    ("scattered",    [("cloud_high_r", WHITE)]),
    ("broken",       [("cloud_high_r", GREY), ("cloud_higher_r", WHITE)]),
    ("shower",       [("rain_short", RAIN), ("cloud_high_r", GREY),
                      ("cloud_higher_r", WHITE)]),
    ("rain",         [("rain_long", RAIN), ("cloud", WHITE),
                      ("sun_rays_above", SUN)]),
    ("thunder",      [("lightning_r", YELLOW), ("cloud_high_r", GREY),
                      ("cloud_higher_r", WHITE), ("rain_short", RAIN)]),
    ("snow",         [("snow", WHITE), ("cloud_high_r", GREY),
                      ("cloud_higher_r", GREY)]),
    ("mist",         [("mist", WHITE), ("dotted_cloud", GREY)]),
    ("drizzle",      [("rain_short", RAIN), ("cloud", WHITE)]),
    ("frz_drizzle",  [("rain_short", RAIN), ("snow_short", WHITE),
                      ("cloud", WHITE)]),
    ("frz_rain",     [("rain_long", RAIN), ("snow_short", WHITE),
                      ("cloud_high_r", GREY), ("cloud_higher_r", WHITE)]),
    ("snow_grains",  [("snow_short", WHITE), ("cloud", GREY)]),
    ("snow_showers", [("snow_short", WHITE), ("cloud_high_r", GREY),
                      ("cloud_higher_r", WHITE)]),
    ("thunder_hail", [("lightning_r", YELLOW), ("cloud_high_r", GREY),
                      ("cloud_higher_r", WHITE), ("snow_short", WHITE)]),
]

# Forecast 2x2-card icon foreground (BACKTAB color word: 0-7, +$1000
# pastel). Must never equal a scheme background -- black(0), cyan(9),
# lightblue(13), orange(10) -- or the icon draws invisibly (rain was
# $1005 lightblue once, vanishing on the afternoon screen).
FC_COLORS = [0x0006, 0x0007, 0x0007, 0x1000, 0x0001, 0x0001, 0x0006,
             0x0007, 0x1000, 0x0001, 0x0007, 0x0007, 0x0007, 0x0007,
             0x0006]

MAX_LAYERS = 4


def card_words(rows):
    """Pack 8 row bytes into 4 DATA words; earlier row = LOW byte."""
    return [rows[i] | (rows[i + 1] << 8) for i in range(0, 8, 2)]


def mob_cards(data):
    """32 TMS bytes -> 4 cards: left top/bottom, right top/bottom."""
    return [data[0:8], data[8:16], data[16:24], data[24:32]]


def merged_cards(names):
    """OR the named patterns flat; cards in BACKTAB order TL TR BL BR."""
    acc = [0] * 32
    for n in names:
        acc = [a | b for a, b in zip(acc, SPRITEDATA[n])]
    return [acc[0:8], acc[16:24], acc[8:16], acc[24:32]]


def emit_cards(lines, cards):
    for c in cards:
        lines.append("\tDATA " + ",".join(f"${w:04X}" for w in card_words(c)))


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    dst, preview = sys.argv[1:3]

    # weather.bas hardcodes CONST PAT_MOON (icons.bas is included after
    # the code that reads it, and IntyBASIC binds a CONST first seen
    # after its use as a plain variable) -- keep the slot pinned.
    assert PATTERNS.index("moon") == 7, "update CONST PAT_MOON in weather.bas"

    lines = [
        "\t' GENERATED by workfiles/mkicons.py -- do not edit.",
        "\t' Source patterns: fujinet-weather adam/src/sprite.c spritedata[].",
        "\t' The moon's slot (7) is pinned: weather.bas CONST PAT_MOON.",
        "",
        "\t' LAYER COLOR CODES (icon_recipe): 0 sun (day: yellow; night: moon,",
        "\t' white), 1 white, 2 grey, 3 rain (scheme rain color), 4 yellow.",
        "",
        "\t' Today-screen MOB layer patterns, 16 words each: 4 GRAM cards in",
        "\t' MOB order [left rows 0-7][left 8-15][right 0-7][right 8-15].",
        "mob_layers:",
    ]
    for name in PATTERNS:
        lines.append(f"\t' {PATTERNS.index(name)} {name}")
        emit_cards(lines, mob_cards(SPRITEDATA[name]))
    lines += [
        "",
        "\t' icon_recipe, stride 9 per icon: layer count, then 4 x (mob_layers",
        "\t' index, color code), front layer first, unused slots zero.",
        "icon_recipe:",
    ]
    for i, (name, layers) in enumerate(RECIPES):
        row = [len(layers)]
        for pname, code in layers:
            row += [PATTERNS.index(pname), code]
        row += [0, 0] * (MAX_LAYERS - len(layers))
        desc = ", ".join(f"{p}/{CODE_NAMES[c]}" for p, c in layers)
        lines.append(f"\t' {i} {name}: {desc}")
        lines.append("\tDATA " + ",".join(str(v) for v in row))
    lines += [
        "",
        "\t' Forecast 2x2-card icons (day recipes OR'd flat), 16 words each:",
        "\t' 4 GRAM cards in BACKTAB order [TL][TR][BL][BR].",
        "icon_merged:",
    ]
    merged = []
    for i, (name, layers) in enumerate(RECIPES):
        cards = merged_cards([p for p, _ in layers])
        merged.append(cards)
        lines.append(f"\t' {i} {name}")
        emit_cards(lines, cards)
    lines += [
        "",
        "\t' Forecast per-icon BACKTAB foreground color, indexed by icon.",
        "fc_icon_col:",
        "\tDATA " + ",".join(f"${c:04X}" for c in FC_COLORS),
        "",
    ]

    with open(dst, "w") as f:
        f.write("\n".join(lines))
    print(f"wrote {dst} ({len(PATTERNS)} layer patterns, {len(RECIPES)} icons)")

    try:
        from PIL import Image
    except ImportError:
        print(f"Pillow not available; skipped {preview}")
        return

    # Preview: top row the 9 merged icons, bottom row the 11 layer patterns.
    scale = 4
    cols = max(len(RECIPES), len(PATTERNS))
    im = Image.new("RGB", (cols * 20 * scale, 2 * 20 * scale), (0, 0, 64))
    px = im.load()

    def blot(data, ox, oy, color):
        for col, base in ((0, 0), (1, 16)):
            for r in range(16):
                b = data[base + r]
                for bit in range(8):
                    if b & (0x80 >> bit):
                        x0 = (ox + col * 8 + bit) * scale
                        y0 = (oy + r) * scale
                        for dy in range(scale):
                            for dx in range(scale):
                                px[x0 + dx, y0 + dy] = color

    palette = {SUN: (255, 220, 0), YELLOW: (255, 220, 0),
               WHITE: (255, 255, 255), GREY: (160, 160, 160),
               RAIN: (60, 120, 255)}
    for i, (name, layers) in enumerate(RECIPES):
        for pname, code in reversed(layers):  # back to front
            blot(SPRITEDATA[pname], i * 20 + 2, 2, palette[code])
    for i, name in enumerate(PATTERNS):
        blot(SPRITEDATA[name], i * 20 + 2, 22, (255, 255, 255))
    im.save(preview)
    print(f"wrote {preview}")


if __name__ == "__main__":
    main()
