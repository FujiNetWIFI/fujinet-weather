/*
 * disp.c -- Weather's screens on the Challenger 1P: the weather now and the
 * eight days, in the build's layout (osi.h's OSI_LAYOUT).
 *
 *   24 x 24   now: the place on a bar, the time, the picture with the big
 *             temperature, the sky and the feel beside it, then the
 *             details in three groups, status, two rows of keys.
 *             days: four a page, a 4 x 4 picture and four rows each.
 *   48 x 12   now: the place and time on a bar, the picture, the big
 *             temperature and the sky, four details beside them and five
 *             below, status, keys.
 *             days: four a page in 12-column blocks.
 *
 * Text is white on black (the 630's colour 0); colour is for the pictures,
 * the place's bar (dark on cyan), the keys' bar (black on white, each key
 * white on black) and the progress bar. Values are shown as the servers
 * send them, rounded: the temperatures to tenths, the wind and the
 * pressure to whole numbers. The ROM has no degree sign: "21.7F" in text,
 * a mark of its own in the big temperature.
 */

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "disp.h"
#include "icons.h"
#include "scr.h"
#include "wx.h"

#define C_BAR       (C_CYAN | C_INVERT)    /* the place's bar: dark on cyan */
#define C_KEYBAR    C_INVERT    /* the keys' bar: black on white */
#define C_LINE      C_CYAN      /* the progress bar */

#if OSI_LAYOUT == 48
#define STATUS_ROW  10
#define KEYS_ROW    11
#define KEY_GAP     2
#else
#define STATUS_ROW  21
#define KEYS_ROW    22
#define KEY_GAP     1
#endif

static char buf[49];

static const char day_name[7][4] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
static const char mon_name[12][4] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                      "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };

/* ---------------------------------------------------------------- values */

/* "-12.345" as a whole number of 10^-dec units, rounded half away. 16
   bits: every value shown but the visibility (seen) fits, and the 6502
   does 16-bit sums many times faster than 32-bit ones. */
static int16_t fixed(const char *str, uint8_t dec)
{
    int16_t val = 0;
    uint8_t neg = 0, seen_dot = 0, frac = 0;

    if (*str == '-') {
        neg = 1;
        ++str;
    }
    for (; *str; ++str) {
        if (*str == '.') {
            seen_dot = 1;
            continue;
        }
        if (*str < '0' || *str > '9')
            break;
        if (seen_dot && frac == dec) {
            if (*str >= '5')
                ++val;
            break;
        }
        val = val * 10 + (*str - '0');
        if (seen_dot)
            ++frac;
    }
    while (frac < dec) {
        val *= 10;
        ++frac;
    }
    return neg ? -val : val;
}

/* v (in 10^-dec units) with dec decimals, at dst; returns dst */
static char *num(char *dst, int16_t val, uint8_t dec)
{
    char    digits[8];
    char   *ptr = dst;
    uint8_t len, idx;

    osi_poll();
    if (val < 0) {
        *ptr++ = '-';
        val = -val;
    }
    utoa((uint16_t) val, digits, 10);
    len = (uint8_t) strlen(digits);
    while (len <= dec) {
        memmove(digits + 1, digits, len + 1);
        digits[0] = '0';
        ++len;
    }
    for (idx = 0; idx < len; ++idx) {
        if (dec && idx == len - dec)
            *ptr++ = '.';
        *ptr++ = digits[idx];
    }
    *ptr = 0;
    return dst;
}

static char *temp(char *dst, const char *str)
{
    if (!*str)
        return strcpy(dst, "--");
    num(dst, fixed(str, 1), 1);
    strcat(dst, wx_units ? "F" : "C");
    return dst;
}

static char *whole(char *dst, const char *str)
{
    if (!*str)
        return strcpy(dst, "--");
    return num(dst, fixed(str, 0), 0);
}

static const char *const speed_unit[2] = { " km/h", " mph" };

/* "N", "NE"... of degrees, rounded to the nearest */
static const char *dir8(int16_t deg)
{
    static const char names[8][3] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };

    deg %= 360;
    if (deg < 0)
        deg += 360;
    return names[(uint8_t) (((uint16_t) deg * 2 + 45) / 90 % 8)];
}

static char *wind(char *dst, const char *speed, int16_t deg)
{
    whole(dst, speed);
    strcat(dst, speed_unit[wx_units]);
    strcat(dst, " ");
    strcat(dst, dir8(deg));
    return dst;
}

/* metres: km, or miles, to tenths under 10 (the one 32-bit value) */
static char *seen(char *dst, const char *text)
{
    long    metres = 0;
    int16_t tenths;

    if (!*text)
        return strcpy(dst, "--");
    for (; *text >= '0' && *text <= '9'; ++text)
        metres = metres * 10 + (*text - '0');
    osi_poll();                 /* (32-bit sums: ~20 ms in all) */
    tenths = (int16_t) (wx_units ? (metres * 10 + 804) / 1609 : (metres + 50) / 100);
    if (tenths >= 100)
        num(dst, (tenths + 5) / 10, 0);
    else
        num(dst, tenths, 1);
    strcat(dst, wx_units ? " mi" : " km");
    return dst;
}

static char *rain(char *dst, const char *str)
{
    if (!*str)
        return strcpy(dst, "--");
    num(dst, fixed(str, wx_units ? 2 : 1), wx_units ? 2 : 1);
    strcat(dst, wx_units ? "in" : "mm");
    return dst;
}

/* 0 Sunday, of "2026-12-23" (Sakamoto's) */
static uint8_t weekday(const char *date)
{
    static const uint8_t offs[12] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
    int     year = atoi(date);
    uint8_t mon = (uint8_t) atoi(date + 5);
    uint8_t mday = (uint8_t) atoi(date + 8);

    if (mon < 1 || mon > 12)
        return 0;
    if (mon < 3)
        --year;
    return (uint8_t) ((year + year / 4 - year / 100 + year / 400 + offs[mon - 1] + mday) % 7);
}

/* "Tue 23 Dec" of "2026-12-23" */
static char *day(char *dst, const char *date)
{
    uint8_t mon = (uint8_t) atoi(date + 5);

    if (strlen(date) < 10 || mon < 1 || mon > 12)
        return strcpy(dst, "--");
    strcpy(dst, day_name[weekday(date)]);
    strcat(dst, " ");
    dst[4] = date[8] == '0' ? ' ' : date[8];
    dst[5] = date[9];
    dst[6] = ' ';
    strcpy(dst + 7, mon_name[mon - 1]);
    if (dst[4] == ' ')
        memmove(dst + 4, dst + 5, 6);
    return dst;
}

/* ---------------------------------------------------------------- kinds */

static const struct {
    uint8_t code;
    uint8_t kind;
    char    text[17];
} wmo[] = {
    {  0, K_CLEAR,   "Clear sky" },
    {  1, K_MAINLY,  "Mainly clear" },
    {  2, K_PARTLY,  "Partly cloudy" },
    {  3, K_CLOUDY,  "Overcast" },
    { 45, K_FOG,     "Fog" },
    { 48, K_FOG,     "Rime fog" },
    { 51, K_RAIN,    "Light drizzle" },
    { 53, K_RAIN,    "Drizzle" },
    { 55, K_RAIN,    "Dense drizzle" },
    { 56, K_RAIN,    "Freezing drizzle" },
    { 57, K_RAIN,    "Freezing drizzle" },
    { 61, K_RAIN,    "Light rain" },
    { 63, K_RAIN,    "Rain" },
    { 65, K_RAIN,    "Heavy rain" },
    { 66, K_RAIN,    "Freezing rain" },
    { 67, K_RAIN,    "Freezing rain" },
    { 71, K_SNOW,    "Light snow" },
    { 73, K_SNOW,    "Snow" },
    { 75, K_SNOW,    "Heavy snow" },
    { 77, K_SNOW,    "Snow grains" },
    { 80, K_SHOWERS, "Light showers" },
    { 81, K_SHOWERS, "Showers" },
    { 82, K_SHOWERS, "Heavy showers" },
    { 85, K_SNOW,    "Snow showers" },
    { 86, K_SNOW,    "Snow showers" },
    { 95, K_THUNDER, "Thunderstorm" },
    { 96, K_THUNDER, "Storm and hail" },
    { 99, K_THUNDER, "Storm and hail" },
};

#define WMO_N   (sizeof(wmo) / sizeof(wmo[0]))

static uint8_t find(uint8_t code)
{
    uint8_t idx;

    for (idx = 0; idx < WMO_N; ++idx)
        if (wmo[idx].code == code)
            return idx;
    return 0xFF;
}

static uint8_t kind(uint8_t code)
{
    uint8_t idx = find(code);

    return idx == 0xFF ? K_CLOUDY : wmo[idx].kind;
}

static const char *describe(uint8_t code)
{
    uint8_t idx = find(code);

    return idx == 0xFF ? "" : wmo[idx].text;
}

/* ---------------------------------------------------------------- drawing */

static void picture(uint8_t xpos, uint8_t ypos, const uint8_t *ptr, uint8_t wid, uint8_t hgt)
{
    const uint8_t *nib = ptr + (uint16_t) wid * hgt;
    uint8_t        row, col, idx = 0, nyb;

    for (row = 0; row < hgt; ++row)
        for (col = 0; col < wid; ++col, ++idx) {
            nyb = nib[idx >> 1];
            nyb = idx & 1 ? nyb & 0x0F : nyb >> 4;
            scr_put(xpos + col, ypos + row, ptr[idx], nyb);
        }
}

/* The picture of the weather now: the moon's at night */
static uint8_t now_picture(void)
{
    uint8_t pic = kind(wx_now.code);

    if (!wx_now.day && pic <= K_PARTLY)
        pic += K_NIGHT;
    return pic;
}

static void bar(uint8_t ypos, uint8_t colour)
{
    scr_fill(0, ypos, SCR_W, ' ', colour);
}

/* label at xpos, value ending at column right - 1 */
static void item(uint8_t xpos, uint8_t ypos, const char *label, const char *value, uint8_t right)
{
    uint8_t wid = scr_width(value);

    scr_text(xpos, ypos, label, C_PLAIN);
    scr_text(right > wid ? right - wid : 0, ypos, value, C_PLAIN);
}

static void centre(uint8_t ypos, const char *str)
{
    uint8_t wid = scr_width(str);

    scr_fill(0, ypos, SCR_W, ' ', C_PLAIN);
    scr_text(wid < SCR_W ? (SCR_W - wid) / 2 : 0, ypos, str, C_PLAIN);
}

static char *place(char *dst)
{
    strcpy(dst, wx_here.city[0] ? wx_here.city : "Here");
    if (wx_here.country[0]) {
        strcat(dst, ", ");
        strcat(dst, wx_here.country);
    }
    return dst;
}

/* "Tue 22 Dec 14:45 GMT-6" of wx_now.time and wx_now.zone */
static char *when(char *dst)
{
    day(dst, wx_now.time);
    if (strlen(wx_now.time) >= 16) {
        strcat(dst, " ");
        strncat(dst, wx_now.time + 11, 5);
    }
    if (wx_now.zone[0]) {
        strcat(dst, " ");
        strcat(dst, wx_now.zone);
    }
    return dst;
}

/* The place on its bar, from column 1, at most wid characters */
static void place_bar(uint8_t wid)
{
    bar(0, C_BAR);
    scr_textn(1, 0, place(buf), C_BAR, wid);
}

/* A key on the keys' bar: its letter white on black, then its word */
static uint8_t key(uint8_t xpos, uint8_t ypos, char chr, const char *label)
{
    scr_put(xpos, ypos, (uint8_t) chr, C_PLAIN);
    return scr_text(xpos + 2, ypos, label, C_KEYBAR) + KEY_GAP;
}

void disp_keys(uint8_t days)
{
    uint8_t xpos;

#if OSI_LAYOUT == 48
    bar(KEYS_ROW, C_KEYBAR);
    if (days) {
        xpos = key(1, KEYS_ROW, 'N', "Next");
        xpos = key(xpos, KEYS_ROW, 'B', "Back");
        xpos = key(xpos, KEYS_ROW, 'W', "Weather");
    } else {
        xpos = key(1, KEYS_ROW, 'F', "Forecast");
    }
    xpos = key(xpos, KEYS_ROW, 'R', "Refresh");
    if (!days) {
        xpos = key(xpos, KEYS_ROW, 'U', "Units");
        xpos = key(xpos, KEYS_ROW, 'L', "Place");
    }
    key(xpos, KEYS_ROW, 'Q', "Quit");
#else
    bar(KEYS_ROW, C_KEYBAR);
    bar(KEYS_ROW + 1, C_KEYBAR);
    if (days) {
        xpos = key(0, KEYS_ROW, 'N', "Next");
        xpos = key(xpos, KEYS_ROW, 'B', "Back");
        key(xpos, KEYS_ROW, 'W', "Now");
    } else {
        xpos = key(0, KEYS_ROW, 'F', "Days");
        xpos = key(xpos, KEYS_ROW, 'U', "Units");
        key(xpos, KEYS_ROW, 'L', "Place");
    }
    xpos = key(0, KEYS_ROW + 1, 'R', "Refresh");
    key(xpos, KEYS_ROW + 1, 'Q', "Quit");
#endif
}

void disp_status(const char *msg, uint8_t done, uint8_t steps)
{
    uint8_t xpos = 0, wid;

    scr_fill(0, STATUS_ROW, SCR_W, ' ', C_PLAIN);
    if (msg)
        xpos = scr_text(0, STATUS_ROW, msg, C_PLAIN) + 1;
    if (steps && xpos < SCR_W) {
        wid = SCR_W - xpos;
        if (wid > 12)
            wid = 12;
        scr_fill(xpos, STATUS_ROW, wid, 0x84, C_LINE);
        scr_fill(xpos, STATUS_ROW, (uint8_t) ((uint16_t) wid * done / steps), 0xA1, C_LINE);
    }
}

void disp_next(uint16_t secs)
{
    uint16_t min = (secs + 59) / 60;

    strcpy(buf, "Refresh in ");
    utoa(min, buf + strlen(buf), 10);
    strcat(buf, min == 1 ? " minute" : " minutes");
    disp_status(buf, 0, 0);
}

void disp_input(const char *prompt, const char *text)
{
    uint8_t xpos;

    scr_fill(0, STATUS_ROW, SCR_W, ' ', C_PLAIN);
    xpos = scr_text(0, STATUS_ROW, prompt, C_PLAIN);
    xpos = scr_text(xpos, STATUS_ROW, text, C_PLAIN);
    scr_put(xpos, STATUS_ROW, 0xA1, C_PLAIN);
}

void disp_title(void)
{
    scr_clear();
#if OSI_LAYOUT == 48
    picture(18, 2, icon_big[K_PARTLY], BIG_W, BIG_H);
    centre(7, "FujiNet Weather");
    centre(9, "open-meteo.com  ip-api.com");
#else
    picture(8, 4, icon_big[K_PARTLY], BIG_W, BIG_H);
    centre(15, "FujiNet Weather");
    centre(17, "open-meteo.com");
    centre(18, "ip-api.com");
#endif
}

/* str in the big digits at xpos, ypos; returns the column after it */
static uint8_t big_text(uint8_t xpos, uint8_t ypos, const char *str)
{
    static const char order[] = DIGIT_ORDER;
    const char *pos;
    uint8_t     dnum, wid, row, col, first;

    for (; *str; ++str) {
        pos = strchr(order, *str);
        if (!pos)
            continue;
        dnum = (uint8_t) (pos - order);
        first = digit_at[dnum];
        wid = digit_w[dnum];
        for (row = 0; row < DIGIT_H; ++row)
            for (col = 0; col < wid; ++col)
                scr_put(xpos + col, ypos + row, digit_glyphs[first + row * wid + col], C_PLAIN);
        xpos += wid;
    }
    return xpos;
}

/* The temperature now, big, its degree mark and unit after it */
static void big_temp(uint8_t xpos, uint8_t ypos)
{
    char val[12];

    if (wx_now.temp[0]) {
        temp(val, wx_now.temp);
        val[strlen(val) - 1] = 0;                   /* the unit, apart */
    } else
        strcpy(val, "--");
    xpos = big_text(xpos, ypos, val);
#if OSI_LAYOUT == 48
    --xpos;                     /* the last one's gap: the mark goes there */
#endif
    xpos = big_text(xpos, ypos, "o");
    scr_put(xpos, ypos, wx_units ? 'F' : 'C', C_PLAIN);
}

void disp_now(void)
{
    char    val[32];
#if OSI_LAYOUT == 48
    uint8_t xpos;
#endif

    scr_clear();
#if OSI_LAYOUT == 48
    when(val);
    xpos = SCR_W - 1 - scr_width(val);
    place_bar(xpos - 3);
    scr_text(xpos, 0, val, C_BAR);
    picture(0, 1, icon_big[now_picture()], BIG_W, BIG_H);
    big_temp(13, 1);
    scr_text(13, 4, describe(wx_now.code), C_PLAIN);
    item(32, 1, "Feels", temp(val, wx_now.feels), 48);
    item(32, 2, "Wind", wind(val, wx_now.wind, wx_now.wdir), 48);
    item(32, 3, "Humidity", strcat(whole(val, wx_now.hum), "%"), 48);
    item(32, 4, "Dew point", temp(val, wx_now.dew), 48);
    item(0, 6, "Pressure", strcat(whole(val, wx_now.press), " hPa"), 17);
    item(0, 7, "Visibility", seen(val, wx_now.vis), 17);
    item(19, 6, "Clouds", strcat(whole(val, wx_now.cloud), "%"), 31);
    item(33, 6, "Sunrise", wx_now.rise[0] ? wx_now.rise : "--", 48);
    item(33, 7, "Sunset", wx_now.set[0] ? wx_now.set : "--", 48);
#else
    place_bar(SCR_W - 1);
    scr_text(0, 1, when(buf), C_PLAIN);
    picture(0, 2, icon_big[now_picture()], BIG_W, BIG_H);
    big_temp(8, 3);
    scr_text(8, 8, describe(wx_now.code), C_PLAIN);
    strcpy(buf, "Feels ");
    scr_text(8, 9, strcat(buf, temp(val, wx_now.feels)), C_PLAIN);
    item(1, 11, "Wind", wind(val, wx_now.wind, wx_now.wdir), 23);
    item(1, 12, "Humidity", strcat(whole(val, wx_now.hum), "%"), 23);
    item(1, 13, "Dew point", temp(val, wx_now.dew), 23);
    item(1, 15, "Pressure", strcat(whole(val, wx_now.press), " hPa"), 23);
    item(1, 16, "Clouds", strcat(whole(val, wx_now.cloud), "%"), 23);
    item(1, 17, "Visibility", seen(val, wx_now.vis), 23);
    item(1, 19, "Sunrise", wx_now.rise[0] ? wx_now.rise : "--", 23);
    item(1, 20, "Sunset", wx_now.set[0] ? wx_now.set : "--", 23);
#endif
    disp_keys(0);
}

void disp_days(uint8_t page)
{
    char    val[16];
    uint8_t idx, dnum;
#if OSI_LAYOUT == 48
    uint8_t xpos;
#else
    uint8_t ypos;
#endif
    wx_day *day_p;

    scr_clear();
#if OSI_LAYOUT == 48
    place_bar(SCR_W - 22);
    strcpy(buf, "8-day forecast ");
    buf[15] = (char) ('1' + page);
    strcpy(buf + 16, "/2");
    scr_text(SCR_W - 1 - scr_width(buf), 0, buf, C_BAR);
    for (idx = 0; idx < 4; ++idx) {
        dnum = page * 4 + idx;
        day_p = &wx_days[dnum];
        xpos = idx * 12 + 1;
        osi_poll();
        scr_text(xpos, 1, day(val, day_p->date), C_PLAIN);
        picture(xpos, 2, icon_small[kind(day_p->code)], SMALL_W, SMALL_H);
        strcpy(buf, "Hi ");
        scr_text(xpos, 5, strcat(buf, temp(val, day_p->high)), C_PLAIN);
        strcpy(buf, "Lo ");
        scr_text(xpos, 6, strcat(buf, temp(val, day_p->low)), C_PLAIN);
        strcpy(buf, "Rain ");
        scr_text(xpos, 7, strcat(buf, rain(val, day_p->rain)), C_PLAIN);
        scr_text(xpos, 8, wind(val, day_p->wind, day_p->wdir), C_PLAIN);
        strcpy(buf, "UV ");
        scr_text(xpos, 9, strcat(buf, whole(val, day_p->uv_max)), C_PLAIN);
    }
#else
    place_bar(SCR_W - 1);
    scr_text(0, 1, "8-day forecast", C_PLAIN);
    val[0] = (char) ('1' + page);
    strcpy(val + 1, "/2");
    scr_text(SCR_W - 3, 1, val, C_PLAIN);
    for (idx = 0; idx < 4; ++idx) {
        dnum = page * 4 + idx;
        day_p = &wx_days[dnum];
        ypos = 2 + idx * 5;
        osi_poll();
        picture(0, ypos, icon_small[kind(day_p->code)], SMALL_W, SMALL_H);
        scr_text(5, ypos, day(val, day_p->date), C_PLAIN);
        strcpy(buf, "Hi ");
        scr_text(5, ypos + 1, strcat(buf, temp(val, day_p->high)), C_PLAIN);
        strcpy(buf, "Lo ");
        scr_text(15, ypos + 1, strcat(buf, temp(val, day_p->low)), C_PLAIN);
        strcpy(buf, "Rain ");
        scr_text(5, ypos + 2, strcat(buf, rain(val, day_p->rain)), C_PLAIN);
        strcpy(buf, "UV ");
        scr_text(18, ypos + 2, strcat(buf, whole(val, day_p->uv_max)), C_PLAIN);
        strcpy(buf, "Wind ");
        scr_text(5, ypos + 3, strcat(buf, wind(val, day_p->wind, day_p->wdir)), C_PLAIN);
    }
#endif
    disp_keys(1);
}
