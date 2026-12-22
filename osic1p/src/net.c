/*
 * net.c -- one JSON document at a time on the FujiNet's N1:, over the
 * Challenger 1P card's FujiBus (after fujinet-rss-ticker's src/feed.c).
 *
 * OPEN sends the URL as a fixed 256-byte frame (fujinet-lib's
 * NETWORK_OPEN_LEN), so net_url is cleared past the URL. The first STATUS
 * runs the request and carries the HTTP status, mapped: 401-403 give 212,
 * 429 and most other 4xx 214, 5xx 215.
 *
 * A query goes out as its own bytes, not padded: the firmware's FujiBus
 * network device takes every byte of the frame as the query, NULs too,
 * and a padded one matches nothing (fujinet-lib's network_json_query pads
 * it to 256). The answer is read to its end, or the next query's comes
 * back empty.
 *
 * The parser's line ending is set to NET_EOL ($FF, a byte UTF-8 never
 * uses): it ends every value, and each of an array's values, so one query
 * of a daily array brings all eight days.
 */

#include <stdint.h>
#include <string.h>

#include <fujinet-network.h>
#include <fujinet-bus.h>

#include "net.h"
#include "osi.h"

#define UNIT        1
#define DEVSPEC     "N1:"
#define DEVICE      (FUJI_DEVICEID_NETWORK + UNIT - 1)
#define END_OF_FILE 136
#define ERR_HTTP_LO 212
#define ERR_HTTP_HI 215
#define CHUNK       64

char     net_url[NET_URL];
uint8_t  net_err;
uint16_t net_queries;
uint16_t net_open_ms;

static uint8_t is_open;
static char    chunk[CHUNK];

static uint8_t status_err(void)
{
    return network_unit_status(UNIT, &nw_status) ? 0 : nw_status.errcode;
}

void net_close(void)
{
    if (is_open)
        network_close(DEVSPEC);
    is_open = 0;
}

uint8_t net_open(void)
{
    uint16_t start;
    uint8_t  len;

    net_close();
    len = (uint8_t) strlen(net_url);
    memset(net_url + len, 0, NET_URL - len);
    osi_poll();             /* (the lib's checksum of the frame comes next) */
    start = port_ticks();
    if (network_open(net_url, OPEN_MODE_HTTP_GET, OPEN_TRANS_NONE) != FN_ERR_OK) {
        net_err = status_err();
        return NE_NET;
    }
    if (network_unit_status(UNIT, &nw_status)) {
        net_err = 0;
        network_close(DEVSPEC);
        return NE_NET;
    }
    if (nw_status.errcode >= 128 && nw_status.errcode != END_OF_FILE) {
        net_err = nw_status.errcode;
        network_close(DEVSPEC);
        return net_err >= ERR_HTTP_LO && net_err <= ERR_HTTP_HI ? NE_HTTP : NE_NET;
    }
    if (network_json_parse(DEVSPEC) != FN_ERR_OK) {
        net_err = status_err();
        network_close(DEVSPEC);
        return NE_PARSE;
    }
    network_set_line_ending(DEVSPEC, NET_EOL);
    net_open_ms = port_ticks() - start;
    is_open = 1;
    return NE_OK;
}

uint8_t net_get(const char *path, char *dst, uint8_t max)
{
    uint16_t avail, n, i;
    uint8_t  len = 0;

    *dst = 0;
    ++net_queries;
    osi_poll();
    if (!NETCALL_D(NETCMD_QUERY, UNIT, path, strlen(path))) {
        net_err = status_err();
        return 0;
    }
    for (;;) {
        if (network_unit_status(UNIT, &nw_status))
            break;
        avail = nw_status.avail;
        if (!avail)
            break;
        n = avail > CHUNK ? CHUNK : avail;
        n = (uint16_t) network_bus_read(DEVICE, chunk, n);
        if (!n)
            break;
        for (i = 0; i < n; ++i)
            if (len < max - 1)
                dst[len++] = chunk[i];
    }
    /* the value's own line ending goes; an array's inner ones stay */
    if (len && (uint8_t) dst[len - 1] == NET_EOL)
        --len;
    dst[len] = 0;
    return len;
}
