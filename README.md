# fujinet-weather
Weather application for FujiNet on Atari, ADAM, Apple II, C64, CoCo, MS-DOS, OSI Challenger 1P, PMD 85, Amiga and VIC-20.

# Building

`make <platform>` builds one platform into `r2r/<platform>/`; `make all` builds every platform in `PLATFORMS`. fujinet-lib is fetched automatically.

### Atari
- Mad-Pascal: https://mads.atari8.info/doc/en/index.html
- `make atari`

### ADAM
- z88dk: https://github.com/z88dk/z88dk/wiki
- `make adam`

### Apple II
- cc65:
  - git clone https://github.com/cc65/cc65.git
  - make clean && make PREFIX=/usr/local && sudo make install PREFIX=/usr/local
- `make apple2`

### C64
- cc65 (see Apple II)
- `make c64`

### CoCo
- CMOC and lwtools: http://perso.b2b2c.ca/~sarrazip/dev/cmoc.html, http://www.lwtools.ca/
- `make coco` (CoCo 1/2), `make coco3`, or `make coco-dist` for one disk with both and a loader that picks by model.
- The CoCo 3 icon header is checked in, so the build does not require the source PNGs. To regenerate it, run `make coco3-icons` (needs the Pillow Python package) with `MM_ICONS_DIR` set to the directory containing the Meteomatics `wsymbol_*.png` files.

### MS-DOS
- Open Watcom 2
- `make msdos`

### OSI Challenger 1P
- cc65, and a fujinet-lib checkout with the `osic1p` target (`FNLIB_OSI`,
  default `~/Workspace/fnlib-osic1p`): it builds on the host and is not in
  `make all`.
- `make osic1p-dist` makes `r2r/osic1p/weather.65d`: both screen layouts
  (24x24 and 48x12) on one disk; its boot track loads the one CONFIG is set
  to. It needs the FujiNet card's RAM.
- Keys: F the 8-day forecast (N and B its pages, W back), R refresh, U metric
  or imperial, L a place (RETURN alone: where the FujiNet is), Q or ESC back
  to CONFIG (card firmware with FujiNetWIFI/fujinet-firmware#2839).
- The place and the units are kept in app keys as the Adam keeps them
  (creator $B0C1); the weather refreshes every 15 minutes.
- The pictures and the big digits are placed by hand, glyph by glyph, in
  `osic1p/art/weather.art`; `osic1p/tools/mkart_osi.py` makes
  `osic1p/src/icons.c` from it and preview sheets in `build/osic1p/art/`
  (Pillow and the character ROM; the build uses the committed file). At
  night the weather now shows the moon (open-meteo's `is_day`).
- Testing: `osic1p/rig/rig.sh` runs a disk in FujiNet Go OSI's headless
  runner against `osic1p/rig/fakeom.py` (a disk built with
  `WX_DEFS=-DWX_FAKE osic1p/tools/build.sh fake`) or the real servers
  (`LIVE=1`); `osic1p/rig/sheets.sh` makes contact sheets of every screen.

### PMD 85
- z88dk (see ADAM)
- `make pmd85`

### Amiga
- Workbench 1.3 and later, over FujiNet NIO; m68k-amigaos-gcc (bebbo) and a
  fujinet-nio-workspace checkout. See [amiga/README.md](amiga/README.md).

### VIC-20
- cc65 (see Apple II)
- Not part of the main build; `make -C vic20-rom`
