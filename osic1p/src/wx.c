/*
 * wx.c -- the weather and where it is: ip-api.com for the FujiNet's place,
 * open-meteo.com for the weather and the places a name finds (the Apple II
 * port's openmeteo.c and ipapi.c, with the Adam's changes: URLs under 251
 * bytes, the time zone from open-meteo's timezone=auto).
 *
 * Every query is about 0.2 s on the card, so few are asked: one of an
 * object brings all its values, as name, value, name, value, each ended by
 * the parser's line ending (kv_take sorts them out), and one of a daily
 * array all eight days. The weather is four requests, two for now and two
 * for the days, as one URL for each would be longer than OPEN takes (256
 * bytes). Times come as the place's local ISO 8601 ("2026-12-23T09:45"):
 * nothing here works out a time zone.
 */

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "wx.h"
#include "net.h"
#include "osi.h"

wx_place wx_ip;
wx_place wx_here;
wx_cur   wx_now;
wx_day   wx_days[DAYS];
uint8_t  wx_units;
uint8_t  wx_have_days;

#define ANS     255
static char ans[ANS];           /* the last query's answer */

/* WX_FAKE: osic1p/rig/fakeom.py, in the rig's own network */
#ifdef WX_FAKE
#define IP_URL      "N:http://127.0.0.1:8099/json/?fields=status,city,countryCode,lon,lat"
#define GEO_HEAD    "N:http://127.0.0.1:8099/v1/search?count=1&language=en&format=json&name="
#define OM_HEAD     "N:http://127.0.0.1:8099/v1/forecast?latitude="
#else
#define IP_URL      "N:http://ip-api.com/json/?fields=status,city,countryCode,lon,lat"
#define GEO_HEAD    "N:https://geocoding-api.open-meteo.com/v1/search?count=1&language=en&format=json&name="
#define OM_HEAD     "N:https://api.open-meteo.com/v1/forecast?latitude="
#endif

static const char *const temp_unit[2] = { "", "&temperature_unit=fahrenheit" };
static const char *const wind_unit[2] = { "", "&wind_speed_unit=mph" };
static const char *const rain_unit[2] = { "", "&precipitation_unit=inch" };

/* One name and where its value goes */
typedef struct {
    const char *name;
    char       *dst;
    uint8_t     size;
} kv_t;

/* The answer of an object's query (name EOL value EOL ...): each value
   whose name is in tab into its place. */
static void kv_take(const kv_t *tab, uint8_t cnt)
{
    char   *ptr = ans;
    char   *name, *val;
    uint8_t idx;

    while (*ptr) {
        osi_poll();             /* (the keyboard: this takes a while) */
        name = ptr;
        while (*ptr && (uint8_t) *ptr != NET_EOL)
            ++ptr;
        if (!*ptr)
            break;
        *ptr++ = 0;
        val = ptr;
        while (*ptr && (uint8_t) *ptr != NET_EOL)
            ++ptr;
        if (*ptr)
            *ptr++ = 0;
        for (idx = 0; idx < cnt; ++idx)
            if (!strcmp(name, tab[idx].name)) {
                strncpy(tab[idx].dst, val, tab[idx].size - 1);
                tab[idx].dst[tab[idx].size - 1] = 0;
            }
    }
}

/* Each of a daily array's values (the answer) into its day's field at
   offset off, size bytes. Returns how many came. */
static uint8_t days_take(uint8_t off, uint8_t size)
{
    char   *ptr = ans;
    char   *dst;
    uint8_t day, len;

    for (day = 0; day < DAYS && *ptr; ++day) {
        osi_poll();             /* (the keyboard: this takes a while) */
        dst = (char *) &wx_days[day] + off;
        len = 0;
        while (*ptr && (uint8_t) *ptr != NET_EOL) {
            if (len < size - 1)
                dst[len++] = *ptr;
            ++ptr;
        }
        dst[len] = 0;
        if (*ptr)
            ++ptr;
    }
    return day;
}

/* A number cut to 4 decimals (about 10 m): the URLs stay short */
static void coord(char *dst, const char *src, uint8_t size)
{
    char   *dot;

    strncpy(dst, src, size - 1);
    dst[size - 1] = 0;
    dot = strchr(dst, '.');
    if (dot && strlen(dot) > 5)
        dot[5] = 0;
}

static void om_url(const char *tail)
{
    osi_poll();
    strcpy(net_url, OM_HEAD);
    strcat(net_url, wx_here.lat);
    strcat(net_url, "&longitude=");
    strcat(net_url, wx_here.lon);
    strcat(net_url, "&timezone=auto");
    strcat(net_url, tail);
}

uint8_t wx_locate(void)
{
    char    status[10];
    char    lat[16], lon[16];
    uint8_t err;

    strcpy(net_url, IP_URL);
    err = net_open();
    if (err)
        return err;
    net_get("/status", status, sizeof(status));
    net_get("/city", wx_ip.city, sizeof(wx_ip.city));
    net_get("/countryCode", wx_ip.country, sizeof(wx_ip.country));
    net_get("/lat", lat, sizeof(lat));
    net_get("/lon", lon, sizeof(lon));
    net_close();
    if (strcmp(status, "success") || !lat[0] || !lon[0])
        return NE_DATA;
    coord(wx_ip.lat, lat, sizeof(wx_ip.lat));
    coord(wx_ip.lon, lon, sizeof(wx_ip.lon));
    return NE_OK;
}

uint8_t wx_find(const char *name)
{
    static const char hex[] = "0123456789ABCDEF";
    char    lat[16], lon[16];
    char   *out;
    uint8_t chr, err;

    strcpy(net_url, GEO_HEAD);
    out = net_url + strlen(net_url);
    while ((chr = (uint8_t) *name++) != 0 && out < net_url + 240) {
        if ((chr >= 'A' && chr <= 'Z') || (chr >= 'a' && chr <= 'z') || (chr >= '0' && chr <= '9') ||
            chr == '-' || chr == '.')
            *out++ = chr;
        else if (chr == ' ')
            *out++ = '+';
        else {
            *out++ = '%';
            *out++ = hex[chr >> 4];
            *out++ = hex[chr & 15];
        }
    }
    *out = 0;
    err = net_open();
    if (err)
        return err;
    net_get("/results/0/name", ans, sizeof(wx_here.city));
    if (!ans[0]) {
        net_close();
        return NE_DATA;
    }
    strcpy(wx_here.city, ans);
    net_get("/results/0/country_code", wx_here.country, sizeof(wx_here.country));
    net_get("/results/0/latitude", lat, sizeof(lat));
    net_get("/results/0/longitude", lon, sizeof(lon));
    net_close();
    if (!lat[0] || !lon[0])
        return NE_DATA;
    coord(wx_here.lat, lat, sizeof(wx_here.lat));
    coord(wx_here.lon, lon, sizeof(wx_here.lon));
    return NE_OK;
}

uint8_t wx_current(void)
{
    static char rise[17], set[17];
    char    code[6], wdir[6], day[4];
    uint8_t err;
    kv_t    kvs[7];

    memset(&wx_now, 0, sizeof(wx_now));
    wx_have_days = 0;

    /* the temperatures, the humidity, the sky */
    om_url("&forecast_days=1&current=temperature_2m,apparent_temperature,"
           "relative_humidity_2m,dew_point_2m,weather_code,is_day");
    strcat(net_url, temp_unit[wx_units]);
    err = net_open();
    if (err)
        return err;
    code[0] = 0;
    day[0] = 0;
    kvs[0].name = "time";                 kvs[0].dst = wx_now.time;  kvs[0].size = sizeof(wx_now.time);
    kvs[1].name = "temperature_2m";       kvs[1].dst = wx_now.temp;  kvs[1].size = V_LEN;
    kvs[2].name = "apparent_temperature"; kvs[2].dst = wx_now.feels; kvs[2].size = V_LEN;
    kvs[3].name = "relative_humidity_2m"; kvs[3].dst = wx_now.hum;   kvs[3].size = V_LEN;
    kvs[4].name = "dew_point_2m";         kvs[4].dst = wx_now.dew;   kvs[4].size = V_LEN;
    kvs[5].name = "weather_code";         kvs[5].dst = code;     kvs[5].size = sizeof(code);
    kvs[6].name = "is_day";               kvs[6].dst = day;      kvs[6].size = sizeof(day);
    net_get("/current", ans, ANS);
    kv_take(kvs, 7);
    net_get("/timezone_abbreviation", wx_now.zone, sizeof(wx_now.zone));
    net_close();
    wx_progress();
    if (!wx_now.time[0] || !wx_now.temp[0])
        return NE_DATA;
    wx_now.code = (uint8_t) atoi(code);
    wx_now.day = day[0] != '0';                 /* day if it isn't said */

    /* the air, the wind, the sun */
    om_url("&forecast_days=1&current=cloud_cover,pressure_msl,wind_speed_10m,"
           "wind_direction_10m,visibility&daily=sunrise,sunset");
    strcat(net_url, wind_unit[wx_units]);
    err = net_open();
    if (err)
        return err;
    wdir[0] = 0;
    kvs[0].name = "cloud_cover";        kvs[0].dst = wx_now.cloud; kvs[0].size = V_LEN;
    kvs[1].name = "pressure_msl";       kvs[1].dst = wx_now.press; kvs[1].size = V_LEN;
    kvs[2].name = "wind_speed_10m";     kvs[2].dst = wx_now.wind;  kvs[2].size = V_LEN;
    kvs[3].name = "wind_direction_10m"; kvs[3].dst = wdir;     kvs[3].size = sizeof(wdir);
    kvs[4].name = "visibility";         kvs[4].dst = wx_now.vis;   kvs[4].size = V_LEN;
    net_get("/current", ans, ANS);
    kv_take(kvs, 5);
    /* sunrise and sunset: "2026-12-23T07:15", one day's each */
    rise[0] = set[0] = 0;
    kvs[0].name = "sunrise"; kvs[0].dst = rise; kvs[0].size = sizeof(rise);
    kvs[1].name = "sunset";  kvs[1].dst = set;  kvs[1].size = sizeof(set);
    net_get("/daily", ans, ANS);
    kv_take(kvs, 2);
    net_close();
    wx_progress();
    if (strlen(rise) == 16)
        strcpy(wx_now.rise, rise + 11);
    if (strlen(set) == 16)
        strcpy(wx_now.set, set + 11);
    wx_now.wdir = atoi(wdir);
    return NE_OK;
}

#define DAY_FIELD(fld)    (uint8_t) offsetof(wx_day, fld), (uint8_t) sizeof(((wx_day *) 0)->fld)

uint8_t wx_forecast(void)
{
    uint8_t err, day;
    char   *ptr;

    memset(wx_days, 0, sizeof(wx_days));
    wx_have_days = 0;

    om_url("&forecast_days=8&daily=weather_code,temperature_2m_max,temperature_2m_min");
    strcat(net_url, temp_unit[wx_units]);
    err = net_open();
    if (err)
        return err;
    net_get("/daily/time", ans, ANS);
    if (days_take(DAY_FIELD(date)) < DAYS) {
        net_close();
        return NE_DATA;
    }
    /* the codes pass through hi, which comes next */
    net_get("/daily/weather_code", ans, ANS);
    days_take(DAY_FIELD(high));
    for (day = 0; day < DAYS; ++day)
        wx_days[day].code = (uint8_t) atoi(wx_days[day].high);
    net_get("/daily/temperature_2m_max", ans, ANS);
    days_take(DAY_FIELD(high));
    net_get("/daily/temperature_2m_min", ans, ANS);
    days_take(DAY_FIELD(low));
    net_close();
    wx_progress();

    om_url("&forecast_days=8&daily=precipitation_sum,uv_index_max,wind_speed_10m_max,"
           "wind_direction_10m_dominant");
    strcat(net_url, wind_unit[wx_units]);
    strcat(net_url, rain_unit[wx_units]);
    err = net_open();
    if (err)
        return err;
    net_get("/daily/precipitation_sum", ans, ANS);
    days_take(DAY_FIELD(rain));
    net_get("/daily/uv_index_max", ans, ANS);
    days_take(DAY_FIELD(uv_max));
    net_get("/daily/wind_speed_10m_max", ans, ANS);
    days_take(DAY_FIELD(wind));
    net_get("/daily/wind_direction_10m_dominant", ans, ANS);
    for (ptr = ans, day = 0; day < DAYS && *ptr; ++day) {
        wx_days[day].wdir = atoi(ptr);
        while (*ptr && (uint8_t) *ptr != NET_EOL)
            ++ptr;
        if (*ptr)
            ++ptr;
    }
    net_close();
    wx_progress();
    wx_have_days = 1;
    return NE_OK;
}
