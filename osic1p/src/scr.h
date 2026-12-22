/*
 * scr.h -- the Challenger 1P's character screen (scr.c): cells of the
 * character ROM's glyphs, and the 630 board's colour nibble a cell when
 * CONFIG asks for colour.
 */
#ifndef OSI_SCR_H
#define OSI_SCR_H

#include <stdint.h>
#include "osi.h"

void    scr_init(void);
void    scr_clear(void);

/* One cell: a glyph and its colour nibble (no colour: the glyph alone) */
void    scr_put(uint8_t xpos, uint8_t ypos, uint8_t gly, uint8_t colour);

/* w cells of glyph g in colour c */
void    scr_fill(uint8_t xpos, uint8_t ypos, uint8_t width, uint8_t gly, uint8_t colour);

/* Text from the network or the program, clipped at the right edge: ASCII
   as the ROM's letters, UTF-8's Latin-1 letters as their plain ones, other
   characters '?'. Returns the column after it. */
uint8_t scr_text(uint8_t xpos, uint8_t ypos, const char *str, uint8_t colour);

/* The same, at most w characters of it */
uint8_t scr_textn(uint8_t xpos, uint8_t ypos, const char *str, uint8_t colour, uint8_t width);

/* Its width as scr_text draws it */
uint8_t scr_width(const char *str);

#endif
