/*
 * icons.h -- the pictures (icons.c, made by osic1p/tools/mkicons_osi.py).
 */
#ifndef ICONS_H
#define ICONS_H

#include <stdint.h>

/* The kinds: wmo_kind() of a WMO weather code */
#define ICON_KINDS  9
#define K_CLEAR     0
#define K_MAINLY    1
#define K_PARTLY    2
#define K_CLOUDY    3
#define K_SHOWERS   4
#define K_RAIN      5
#define K_THUNDER   6
#define K_SNOW      7
#define K_FOG       8

/* Each picture: its glyphs row by row, then its colour nibbles two a byte,
   the first in the high nibble (bit 0 inverts the cell) */
#if OSI_LAYOUT == 48
#define BIG_W   12
#define BIG_H   4
#define SMALL_W 9
#define SMALL_H 3
#else
#define BIG_W   6
#define BIG_H   8
#define SMALL_W 4
#define SMALL_H 4
/* The big temperature's digits, "0123456789-.": each one's first cell in
   digit_glyphs and its width in cells, 3 rows */
extern const uint8_t  digit_at[12];
extern const uint8_t  digit_w[12];
extern const uint8_t *const digit_glyphs;
#endif

extern const uint8_t *const icon_big[ICON_KINDS];
extern const uint8_t *const icon_small[ICON_KINDS];

#endif
