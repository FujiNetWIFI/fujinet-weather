/*
 * keys.c -- the place and the options, kept in the FujiNet's app keys, as
 * the Adam port keeps them (adam/src/location.c, options.c): creator
 * $B0C1, app 1, each key a line of fields split by '|'.
 *
 *   $10  place     1.0|city|region|country|lat|lon|forceIP|forceManual|found
 *   $C0  options   1.0|refresh minutes|units|showRegion|theme|maxPrecision
 *
 * units: 0 metric, 1 imperial, 2 not chosen yet. forceIP: the place is
 * looked up again from the FujiNet's address at each start.
 */

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <fujinet-fuji.h>

#include "keys.h"

#define CREATOR     0xB0C1
#define APP         1
#define KEY_PLACE   0x10
#define KEY_OPTS    0xC0
#define VERSION     "1.0"

/* '|' and the end of a line: as numbers, as cc65's osic1p charmap would
   turn a '|' literal into $7D, the ROM's '|' */
#define BAR         ((char) 124)
#define EOL         ((char) 10)

static char key[MAX_APPKEY_LEN + 2];
static char *field[10];
static uint8_t fields;

static void details(void)
{
    fuji_set_appkey_details(CREATOR, APP, DEFAULT);
}

/* Read a key and split it at its bars: fields, field[] */
static uint8_t read_key(uint8_t key_id)
{
    uint16_t len = 0;
    char    *ptr;

    details();
    fields = 0;
    if (!fuji_read_appkey(key_id, &len, (uint8_t *) key) || !len || len > MAX_APPKEY_LEN)
        return 0;
    key[len] = 0;
    ptr = key;
    field[fields++] = ptr;
    for (; *ptr && *ptr != EOL; ++ptr)
        if (*ptr == BAR && fields < 10) {
            *ptr = 0;
            field[fields++] = ptr + 1;
        }
    *ptr = 0;
    return !strcmp(field[0], VERSION);
}

/* s and a bar after it (the caller keeps the key under MAX_APPKEY_LEN) */
static void put(const char *str)
{
    uint8_t len = (uint8_t) strlen(key);

    strcpy(key + len, str);
    len += (uint8_t) strlen(str);
    key[len] = BAR;
    key[len + 1] = 0;
}

static void write_key(uint8_t key_id)
{
    uint8_t len = (uint8_t) strlen(key);

    key[len - 1] = EOL;                 /* the last bar */
    details();
    fuji_write_appkey(key_id, len, (uint8_t *) key);
}

uint8_t keys_place(wx_place *place, uint8_t *by_ip)
{
    if (!read_key(KEY_PLACE) || fields < 9 || field[8][0] != '1' || !field[4][0])
        return 0;
    memset(place, 0, sizeof(*place));
    strncpy(place->city, field[1], sizeof(place->city) - 1);
    strncpy(place->country, field[3], sizeof(place->country) - 1);
    strncpy(place->lat, field[4], sizeof(place->lat) - 1);
    strncpy(place->lon, field[5], sizeof(place->lon) - 1);
    *by_ip = field[6][0] == '1';
    return 1;
}

void keys_save_place(const wx_place *place, uint8_t by_ip)
{
    char    city[sizeof(place->city)];
    uint8_t room;

    /* the city, which is only shown, is cut to fit: the other fields and
       the nine separators take the rest */
    room = MAX_APPKEY_LEN - 15 - (uint8_t) (strlen(place->country) + strlen(place->lat) + strlen(place->lon));
    strncpy(city, place->city, sizeof(city) - 1);
    city[sizeof(city) - 1] = 0;
    if (strlen(city) > room)
        city[room] = 0;
    key[0] = 0;
    put(VERSION);
    put(city);
    put("");
    put(place->country);
    put(place->lat);
    put(place->lon);
    put(by_ip ? "1" : "0");
    put(by_ip ? "0" : "1");
    put("1");
    write_key(KEY_PLACE);
}

uint8_t keys_opts(uint8_t *units, uint8_t *refresh)
{
    int16_t num;

    if (!read_key(KEY_OPTS) || fields < 3)
        return 0;
    num = atoi(field[1]);
    if (num > 0 && num < 240)
        *refresh = (uint8_t) num;
    num = atoi(field[2]);
    *units = num == 0 || num == 1 ? (uint8_t) num : 2;
    return 1;
}

void keys_save_opts(uint8_t units, uint8_t refresh)
{
    char num[6];

    key[0] = 0;
    put(VERSION);
    put(utoa(refresh, num, 10));
    put(units ? "1" : "0");
    put("0");
    put("DEFAULT.THM");
    put("1");
    write_key(KEY_OPTS);
}
