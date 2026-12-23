/*
 * icons.h -- the pictures and the big temperature's digits (icons.c, made
 * by osic1p/tools/mkart_osi.py from osic1p/art/weather.art).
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

/* The big pictures also have the night's clear, mainly clear and partly
   cloudy (the moon), at K_NIGHT + K_CLEAR, + K_MAINLY, + K_PARTLY */
#define ICON_PICS   12
#define K_NIGHT     9

/* Each picture: its glyphs row by row, then its colour nibbles two a byte,
   the first in the high nibble (bit 0 inverts the cell) */
#if OSI_LAYOUT == 48
#define BIG_W   12
#define BIG_H   4
#define SMALL_W 9
#define SMALL_H 3
#define DIGIT_H 3
#else
#define BIG_W   7
#define BIG_H   9
#define SMALL_W 4
#define SMALL_H 4
#define DIGIT_H 4
#endif

extern const uint8_t *const icon_big[ICON_PICS];
extern const uint8_t *const icon_small[ICON_KINDS];

/* The big temperature, "0123456789-.o" ('o' the degree mark): each one's
   first cell in digit_glyphs and its width in cells, DIGIT_H rows, glyphs
   only (white on black). In 48 x 12 a digit's last column is the gap
   before the next. */
#define DIGIT_ORDER "0123456789-.o"
extern const uint8_t  digit_at[13];
extern const uint8_t  digit_w[13];
extern const uint8_t *const digit_glyphs;

#endif
