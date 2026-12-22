/*
 * net.h -- one JSON document at a time on the FujiNet's N1: (net.c).
 */
#ifndef NET_H
#define NET_H

#include <stdint.h>

/* What went wrong (net_open, net_get) */
#define NE_OK       0
#define NE_NET      1           /* no answer, or the FujiNet's own error */
#define NE_HTTP     2           /* the server's: net_err 212-215 */
#define NE_PARSE    3           /* not JSON */
#define NE_DATA     4           /* a value that should be there is not */

/* The parser's line ending: after every value, an array's too */
#define NET_EOL     0xFF

#define NET_URL     256         /* NET_OPEN sends this many bytes */

extern char    net_url[NET_URL];
extern uint8_t net_err;         /* the FujiNet's error for the last failure */

/* Open net_url (filled in by the caller, under 251 bytes) and parse it. */
uint8_t  net_open(void);
void     net_close(void);

/* The value at path (a JSON pointer) into dst, at most max - 1 bytes and a
   NUL, the line ending dropped. An array's values come one after another,
   each ended by NET_EOL. Returns the length kept: 0 when nothing matched. */
uint8_t  net_get(const char *path, char *dst, uint8_t max);

/* For the rig: the queries asked and how long the last open took (ms) */
extern uint16_t net_queries;
extern uint16_t net_open_ms;

#endif
