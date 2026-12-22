/*
 * portio.c -- the Challenger 1P card's pipe: fujinet-lib's bus/osic1p/
 * portio.c with one change. While it waits for the card's answer it calls
 * osi_poll (plat.c) every millisecond, whether a byte is waiting or not, so
 * the clock keeps counting and the keyboard is scanned while the FujiNet
 * fetches the weather (a PARSE can take seconds). The program's module
 * stands in for the lib's whole one (the lib's is never linked), so it has
 * all of its functions (fujinet-rss-ticker's src/osic1p/portio.c, after
 * fujinet-fujitzee's).
 *
 * STATUS carries a signature, AVAIL for a byte to read and TXFULL while the
 * card's queue is full. Each register is a constant address, so cc65 reads
 * and writes it with plain LDA and STA: an NMOS 6502's indexed or
 * read-modify-write access would also read GETC and lose a byte.
 */

#include <stdint.h>
#include "osi.h"

#define PIPE_PUTC    (*(volatile uint8_t *) 0xC200)
#define ST_TXFULL    0x01

/* TXFULL is advisory: after this many looks the byte goes anyway. */
#define TXFULL_WAIT 256

static uint8_t  tick_last;
static uint16_t tick_total;

/* The card's millisecond count, widened from TICK's 8 bits: called at
   least every quarter second, or a lap is lost. */
uint16_t port_ticks(void)
{
    uint8_t now = PIPE_TICK;

    tick_total += (uint8_t) (now - tick_last);
    tick_last = now;
    return tick_total;
}

void port_init(void)
{
    tick_last = PIPE_TICK;
    PIPE_CONTROL = CTL_FLUSH;
}

void port_drain(void)
{
    PIPE_CONTROL = CTL_FLUSH;
}

int port_getc_timeout(uint16_t timeout)
{
    uint16_t start = port_ticks();
    uint16_t seen = start;
    uint16_t now;

    /* The poll first: a reply of a few hundred bytes comes in a burst that
       keeps a byte waiting at every look, longer than a tap lasts
       (fujinet-fujitzee's src/osic1p/portio.c) */
    do {
        now = port_ticks();
        if (now != seen) {
            seen = now;
            osi_poll();
        }
        if (PIPE_STATUS & ST_AVAIL)
            return PIPE_GETC;
    } while ((uint16_t) (now - start) < timeout);
    return -1;
}

/* A frame (an OPEN is 256 bytes and more) takes longer than a tap: the
   keyboard is scanned every 16 bytes */
static uint8_t sent;

void port_putc(uint8_t value)
{
    uint16_t look;

    if (!(++sent & 15))
        osi_poll();
    for (look = 0; look < TXFULL_WAIT && (PIPE_STATUS & ST_TXFULL); look++)
        ;
    PIPE_PUTC = value;
}
