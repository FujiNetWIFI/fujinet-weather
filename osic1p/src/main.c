/*
 * main.c -- Weather on the Challenger 1P with the FujiNet card: the weather
 * where the FujiNet is (ip-api.com), or at a place typed in (open-meteo's
 * geocoding), now and for eight days, from open-meteo.com. Refreshed every
 * 15 minutes (the options key can say otherwise) and at R.
 *
 * Keys: F the forecast, W back to now, N and B its pages, R refresh, U
 * metric or imperial, L a place (RETURN alone: the FujiNet's own), Q or ESC
 * back to CONFIG. The place and the units are kept in app keys (keys.c).
 */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "disp.h"
#include "keys.h"
#include "net.h"
#include "scr.h"
#include "wx.h"

#define K_RETURN    0x0D
#define K_ESC       0x1B
#define K_RUBOUT    0x7F
#define K_BACK      0x08
#define K_UNDER     0x5F        /* the C1P's shifted O, back a character */

#define STEPS       4           /* requests in a refresh */
#define RETRY_SECS  60          /* after a failed refresh */
#if OSI_LAYOUT == 48
#define NAME_MAX    23          /* wx_place's city */
#else
#define NAME_MAX    16          /* the status line, after "Place? " */
#endif

static uint8_t  refresh_min = 15;
static uint8_t  by_ip;          /* the place is the FujiNet's own */
static uint8_t  have_place;
static uint8_t  units_unset;    /* chosen with the first place */
static uint8_t  have_data;
static uint8_t  showing;        /* 0 now, 1 the days */
static uint8_t  page;
static uint8_t  step;
static uint8_t  keep_status;    /* a message stays on the status line */
static uint16_t next_at;        /* osi_secs of the next refresh */
static uint16_t shown_min;

#ifdef WX_FAKE
extern uint16_t poll_gap;
uint16_t draw_ms, draw_gap;     /* for the rig: the last screen's */
uint16_t fetch_ms, fetch_gap;   /* and the last refresh's */
#endif

/* The weather shown, while a refresh fetches the next (LOWBSS) */
#pragma bss-name (push, "LOWBSS")
static wx_cur   was_now;
static wx_day   was_days[DAYS];
#pragma bss-name (pop)

void wx_progress(void)
{
    ++step;
    disp_status("Getting the weather", step, STEPS);
}

static void problem(const char *what, uint8_t err)
{
    static char msg[49];
    char        numbuf[4];

    strcpy(msg, what);
    switch (err) {
    case NE_NET:
        strcat(msg, ": no network");
        break;
    case NE_HTTP:
        strcat(msg, net_err == 215 ? ": server down" :
                    net_err == 212 ? ": refused" : ": too busy");
        break;
    case NE_PARSE:
    case NE_DATA:
        strcat(msg, ": bad reply");
        break;
    }
#if OSI_LAYOUT == 48
    if (net_err && err != NE_DATA) {
        strcat(msg, " (");
        strcat(msg, utoa(net_err, numbuf, 10));
        strcat(msg, ")");
    }
#else
    (void) numbuf;
#endif
    disp_status(msg, 0, 0);
    keep_status = 1;
}

/* A place found: the first one chooses the units (imperial for the US) */
static void placed(uint8_t from_ip)
{
    by_ip = from_ip;
    have_place = 1;
    keys_save_place(&wx_here, from_ip);
    if (units_unset) {
        units_unset = 0;
        wx_units = strcmp(wx_here.country, "US") ? U_METRIC : U_IMPERIAL;
        keys_save_opts(wx_units, refresh_min);
    }
}

static void show(void)
{
#ifdef WX_FAKE
    uint16_t start = port_ticks();

    osi_poll();
    poll_gap = 0;
#endif
    if (!have_data) {
        disp_title();
        disp_keys(0);
        return;
    }
    if (showing)
        disp_days(page);
    else
        disp_now();
    shown_min = 0xFFFF;
#ifdef WX_FAKE
    osi_poll();
    draw_ms = port_ticks() - start;
    draw_gap = poll_gap;
#endif
}

static void refresh(void)
{
    uint8_t err;

#ifdef WX_FAKE
    uint16_t start = port_ticks();

    osi_poll();
    poll_gap = 0;
#endif
    step = 0;
    keep_status = 0;
    memcpy(&was_now, &wx_now, sizeof(wx_now));
    memcpy(was_days, wx_days, sizeof(wx_days));
    disp_status("Getting the weather", 0, STEPS);
    err = wx_current();
    if (!err)
        err = wx_forecast();
#ifdef WX_FAKE
    osi_poll();
    fetch_ms = port_ticks() - start;
    fetch_gap = poll_gap;
#endif
    if (err) {
        /* what was shown stays */
        memcpy(&wx_now, &was_now, sizeof(wx_now));
        memcpy(wx_days, was_days, sizeof(wx_days));
        if (have_data)
            show();
        problem("Weather", err);
        next_at = osi_secs + RETRY_SECS;
        return;
    }
    have_data = 1;
    next_at = osi_secs + (uint16_t) refresh_min * 60;
    show();
}

/* The FujiNet's own place, from its address */
static uint8_t locate(void)
{
    uint8_t err;

    keep_status = 0;
    disp_status("Finding the FujiNet", 0, 0);
    err = wx_locate();
    if (err == NE_DATA) {
        /* ip-api doesn't know the address: a place can be typed in */
        disp_status("Place unknown: L", 0, 0);
        keep_status = 1;
        return 0;
    }
    if (err) {
        problem("Place", err);
        return 0;
    }
    wx_here = wx_ip;
    placed(1);
    return 1;
}

/* L: a place typed in, or RETURN alone for the FujiNet's own */
static void ask_place(void)
{
    static char name[24];
    uint8_t     len = 0, pressed, err;
    wx_place    was;

    name[0] = 0;
    disp_input("Place? ", name);
    for (;;) {
        pressed = osi_key();
        if (!pressed)
            continue;
        if (pressed == K_RETURN)
            break;
        if (pressed == K_ESC) {
            keep_status = 0;
            shown_min = 0xFFFF;
            disp_status(NULL, 0, 0);
            return;
        }
        if (pressed == K_RUBOUT || pressed == K_BACK || pressed == K_UNDER) {
            if (len)
                name[--len] = 0;
        } else if (pressed >= 0x20 && pressed <= 0x7E && len < NAME_MAX) {
            name[len++] = (char) pressed;
            name[len] = 0;
        }
        disp_input("Place? ", name);
    }
    if (!len) {
        if (locate())
            refresh();
        return;
    }
    was = wx_here;
    keep_status = 0;
    disp_status("Looking it up", 0, 0);
    err = wx_find(name);
    if (err) {
        wx_here = was;
        if (err == NE_DATA) {
            disp_status("No such place", 0, 0);
            keep_status = 1;
        } else
            problem("Place", err);
        return;
    }
    placed(0);
    refresh();
}

static void quit(void)
{
    osi_config();
    disp_status("No answer from the FujiNet", 0, 0);
    keep_status = 1;
}

void main(void)
{
    uint8_t  units = UNITS_UNSET;
    uint8_t  pressed;
    uint16_t left, min;

    scr_init();
    disp_title();
    keys_opts(&units, &refresh_min);
    units_unset = units == UNITS_UNSET;
    wx_units = units_unset ? U_METRIC : units;
    have_place = keys_place(&wx_here, &by_ip);
    if (!have_place || by_ip) {
        if (!locate() && have_place)
            keep_status = 0;            /* the saved one will do */
    }
    if (have_place)
        refresh();
    else
        disp_keys(0);

    for (;;) {
        pressed = osi_key();
        switch (pressed) {
        case 'F':
            if (have_data && !showing) {
                showing = 1;
                page = 0;
                show();
            }
            break;
        case 'W':
            if (have_data && showing) {
                showing = 0;
                show();
            }
            break;
        case 'N':
        case 'B':
            if (have_data && showing && page != (pressed == 'N')) {
                page = pressed == 'N';
                show();
            }
            break;
        case 'R':
            if (have_place || locate())
                refresh();
            break;
        case 'U':
            wx_units ^= 1;
            units_unset = 0;
            keys_save_opts(wx_units, refresh_min);
            if (have_place)
                refresh();
            break;
        case 'L':
            ask_place();
            break;
        case 'Q':
        case K_ESC:
            quit();
            break;
        }

        /* the refresh, and the minutes to it on the weather screen */
        if (!have_place)
            continue;
        if ((int16_t) (osi_secs - next_at) >= 0) {
            refresh();
            continue;
        }
        left = next_at - osi_secs;
        min = (left + 59) / 60;
        if (have_data && !showing && !keep_status && min != shown_min) {
            shown_min = min;
            disp_next(left);
        }
    }
}
