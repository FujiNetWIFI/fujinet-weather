/*
 * scr.c -- the Challenger 1P's character screen at $D000 in the layout of
 * the build (osi.h's OSI_LAYOUT), the character ROM's own glyphs, and the
 * 630 board's colour when CONFIG asks for it (after fujinet-rss-ticker's
 * src/osic1p/scr.c). Drawing scans the keyboard every 8 cells and each
 * line of text (osi_poll), as a screen takes longer than a tap
 * (fujinet-battleship's vid_put).
 */

#include <stdint.h>
#include <string.h>

#include "scr.h"

/* Each row's first cell a TV shows, in the screen and in colour memory */
static uint8_t *row_v[SCR_H];
static uint8_t *row_c[SCR_H];

/* UTF-8's C3 80-BF (Latin-1's C0-FF) as plain letters */
static const char latin[64] =
    "AAAAAAACEEEEIIII"
    "DNOOOOOxOUUUUYTs"
    "aaaaaaaceeeeiiii"
    "dnooooo/ouuuuyty";

/* A page at a time, the keyboard scanned between */
void scr_clear(void)
{
    uint8_t idx;

    for (idx = 0; idx < 4; ++idx) {
        memset(OSI_VRAM + (uint16_t) idx * 0x100, ' ', 0x100);
        memset(OSI_CRAM + (uint16_t) idx * 0x100, C_PLAIN, 0x100);
        osi_poll();
    }
}

void scr_init(void)
{
    uint8_t row;

    for (row = 0; row < SCR_H; ++row) {
        row_v[row] = OSI_VRAM + VFIRST + (uint16_t) row * VSTRIDE;
        row_c[row] = OSI_CRAM + VFIRST + (uint16_t) row * VSTRIDE;
    }
    osi_init();
    scr_clear();
}

/* The keyboard, while a screen is drawn: a screen takes longer than a tap */
static uint8_t puts;

#define POLL()  do { if (!(++puts & 7)) osi_poll(); } while (0)

void scr_put(uint8_t xpos, uint8_t ypos, uint8_t gly, uint8_t colour)
{
    POLL();
    if (xpos >= SCR_W || ypos >= SCR_H)
        return;
    row_v[ypos][xpos] = gly;
    if (osi_color)
        row_c[ypos][xpos] = colour;
}

void scr_fill(uint8_t xpos, uint8_t ypos, uint8_t width, uint8_t gly, uint8_t colour)
{
    osi_poll();
    if (xpos >= SCR_W || ypos >= SCR_H)
        return;
    if (width > SCR_W - xpos)
        width = SCR_W - xpos;
    memset(row_v[ypos] + xpos, gly, width);
    if (osi_color)
        memset(row_c[ypos] + xpos, colour, width);
}

/* The character at str as a ROM glyph, in *gly; returns how many bytes it
   takes. ASCII $20-$7E is the ROM's own but for | } ~ and the backtick
   (cc65's osic1p charmap swaps the same ones in literals: the program
   writes none of them), UTF-8 C3 80-BF (Latin-1 C0-FF) are plain letters,
   and any other character is a question mark. */
static uint8_t glyph(const uint8_t *str, uint8_t *gly)
{
    uint8_t chr = *str, num;

    if (chr >= 0x80) {
        if (chr == 0xC3 && str[1] >= 0x80 && str[1] < 0xC0) {
            *gly = latin[str[1] - 0x80];
            return 2;
        }
        for (num = 1; str[num] >= 0x80 && str[num] < 0xC0; ++num)
            ;
        *gly = '?';
        return num;
    }
    switch (chr) {
    case '|': *gly = 0x7D; break;
    case '}': *gly = 0x7C; break;
    case '~': *gly = 0x7F; break;
    case '`': *gly = '\''; break;
    default:  *gly = chr < ' ' ? '?' : chr;
    }
    return 1;
}

uint8_t scr_textn(uint8_t xpos, uint8_t ypos, const char *str, uint8_t colour, uint8_t width)
{
    const uint8_t *ptr = (const uint8_t *) str;
    uint8_t       *vrow, *crow;
    uint8_t        gly;

    osi_poll();
    if (xpos >= SCR_W || ypos >= SCR_H)
        return xpos;
    if (width > SCR_W - xpos)
        width = SCR_W - xpos;
    vrow = row_v[ypos];
    crow = row_c[ypos];
    while (*ptr && width) {
        ptr += glyph(ptr, &gly);
        vrow[xpos] = gly;
        if (osi_color)
            crow[xpos] = colour;
        ++xpos;
        --width;
    }
    return xpos;
}

uint8_t scr_text(uint8_t xpos, uint8_t ypos, const char *str, uint8_t colour)
{
    return scr_textn(xpos, ypos, str, colour, SCR_W);
}

uint8_t scr_width(const char *str)
{
    const uint8_t *ptr = (const uint8_t *) str;
    uint8_t        gly, num = 0;

    while (*ptr) {
        ptr += glyph(ptr, &gly);
        ++num;
    }
    return num;
}
