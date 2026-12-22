/*
 * plat.c -- the Challenger 1P's clock, keys and the way back to CONFIG
 * (after fujinet-rss-ticker's src/osic1p/plat.c).
 *
 * Nothing on a C1P interrupts, so the clock is the card's TICK, a
 * free-running millisecond count (portio.c's port_ticks), counted here in
 * seconds for the refresh. osi_poll runs it: from osi_key, which the
 * program calls all through its waits, and from portio.c's byte wait, every
 * millisecond, while the FujiNet works.
 *
 * The keyboard is a matrix only the program scans: osi_poll runs cc65's
 * kbhit() once a millisecond, which keeps a key it finds for the next
 * cgetc(), so a tap during a fetch is not lost.
 *
 * At start-up: the 630 board (its colour memory keeps a nibble), and
 * CONFIG's screen setting from the card's INFO: colour only when it asks
 * for colour and the board is there.
 */

#include <stdint.h>
#include <string.h>
#include <conio.h>

#include <fujinet-fuji.h>

#include "osi.h"

#define INFO_LEN    6
#define INFO_WAIT   300         /* ms for each byte of the card's INFO */

uint8_t  osi_color;
uint16_t osi_secs;

static uint16_t ms_last;
#ifdef WX_FAKE
uint16_t poll_gap;              /* for the rig: the longest ms between polls */
#endif
static uint16_t ms_part;        /* toward the next second */

/* A 630 board's colour memory keeps 4 bits; with none, nothing is there. */
static uint8_t probe_630(void)
{
    uint8_t old, low, high;

    old = OSI_CRAM[0];
    OSI_CRAM[0] = 0x05;
    low = OSI_CRAM[0] & 0x0F;
    OSI_CRAM[0] = 0x0A;
    high = OSI_CRAM[0] & 0x0F;
    OSI_CRAM[0] = old;
    return low == 0x05 && high == 0x0A;
}

/* CONFIG's screen setting, from the card's INFO ('C' '1', then four
   settings, the last the screen); 0 when no card answers. */
static uint8_t card_prefs(void)
{
    static uint8_t info[INFO_LEN];
    uint8_t  idx, last;
    uint16_t waited;

    PIPE_CONTROL = CTL_FLUSH;
    PIPE_CONTROL = CTL_INFO;
    for (idx = 0; idx < INFO_LEN; ++idx) {
        for (waited = 0; !(PIPE_STATUS & ST_AVAIL); ) {
            last = PIPE_TICK;
            while (PIPE_TICK == last && !(PIPE_STATUS & ST_AVAIL))
                ;
            if (++waited > INFO_WAIT)
                return 0;
        }
        info[idx] = PIPE_GETC;
    }
    if (info[0] != 'C' || info[1] != '1')
        return 0;
    return info[5];
}

/* LOWBSS ($0200-$0FFF, below the program: weather.cfg) is not in the file
   and not cleared by cc65's start-up: the variables there (the Makefile's
   --bss-name) start at 0 as BSS's do. */
extern uint8_t _LOWBSS_RUN__[], _LOWBSS_SIZE__[];

void osi_init(void)
{
    memset(_LOWBSS_RUN__, 0, (uint16_t) _LOWBSS_SIZE__);
    osi_color = probe_630() && (card_prefs() & PREF_COLOR);
    TONE_CONTROL = 0;
    OSI_VCTRL = VCTRL_LAYOUT | (osi_color ? VCTRL_CLR : 0);
    PIPE_CONTROL = CTL_FLUSH;
    ms_last = port_ticks();
}

#ifdef WX_FAKE
static uint16_t poll_end;
#endif

void osi_poll(void)
{
    uint16_t now, d;

    now = port_ticks();
#ifdef WX_FAKE
    if ((uint16_t) (now - poll_end) > poll_gap)
        poll_gap = now - poll_end;
    poll_end = now;
#endif
    d = now - ms_last;
    if (!d)
        return;
    ms_last = now;
    ms_part += d;
    while (ms_part >= 1000) {
        ms_part -= 1000;
        ++osi_secs;
    }
    kbhit();
#ifdef WX_FAKE
    poll_end = port_ticks();
#endif
}

/* For the rig: the last 16 keys taken, and how many */
uint8_t key_log[16];
uint8_t key_count;

uint8_t osi_key(void)
{
    uint8_t chr;

    osi_poll();
    if (!kbhit())
        return 0;
    chr = cgetc();
    if (chr >= 'a' && chr <= 'z')
        chr -= 'a' - 'A';
    key_log[key_count++ & 15] = chr;
    return chr;
}

/* Back to CONFIG: the card boots it at the ROM's next D (fw #2839; before
   it a track-cache card boots this disk again). The ROM's reset, $FF00,
   starts over at its D/C/W/M prompt. */
void osi_config(void)
{
    if (!fuji_set_boot_mode(FUJI_BOOT_MODE_CONFIG))
        return;
    OSI_VCTRL = 0;
    memset(OSI_VRAM, ' ', 0x400);
    __asm__("jmp $FF00");
}
