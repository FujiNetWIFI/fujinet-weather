/*
 * keys.h -- the place and the options in the FujiNet's app keys (keys.c).
 */
#ifndef KEYS_H
#define KEYS_H

#include <stdint.h>
#include "wx.h"

#define UNITS_UNSET 2

/* The saved place, and whether it is the FujiNet's own (looked up again
   at each start); 0 when there is none */
uint8_t keys_place(wx_place *place, uint8_t *by_ip);
void    keys_save_place(const wx_place *place, uint8_t by_ip);

/* The saved units (UNITS_UNSET: not chosen) and minutes between
   refreshes; 0 when there are none (both left as they were) */
uint8_t keys_opts(uint8_t *units, uint8_t *refresh);
void    keys_save_opts(uint8_t units, uint8_t refresh);

#endif
