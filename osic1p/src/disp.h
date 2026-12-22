/*
 * disp.h -- Weather's screens on the Challenger 1P (disp.c).
 */
#ifndef DISP_H
#define DISP_H

#include <stdint.h>

void disp_title(void);                  /* the start-up screen */
void disp_now(void);                    /* wx_now and wx_here */
void disp_days(uint8_t page);           /* wx_days: page 0 or 1, 4 days each */

/* The status line: a message (NULL: none), and a bar of steps done of
   steps (steps 0: none) */
void disp_status(const char *msg, uint8_t done, uint8_t steps);

/* The next refresh, in the status line: secs from now */
void disp_next(uint16_t secs);

/* A line typed in the status line: prompt, then the text so far */
void disp_input(const char *prompt, const char *text);

/* The key row(s) of the screen shown: 0 the weather, 1 the forecast */
void disp_keys(uint8_t days);

#endif
