/*
 * wx.h -- the weather and where it is (wx.c): ip-api.com for the place,
 * open-meteo.com for its weather and the places a name finds. Values are
 * kept as the servers send them.
 */
#ifndef WX_H
#define WX_H

#include <stdint.h>

#define V_LEN   9               /* a value: "-12.3", "1013.2", "38180.00" */
#define DAYS    8

typedef struct {
    char city[25];
    char country[4];                 /* its country's code */
    char lat[12];               /* 4 decimals at most */
    char lon[12];
} wx_place;

typedef struct {
    char    time[17];           /* local, "2026-12-23T09:45" */
    char    zone[12];           /* "GMT-6", "CET" */
    char    temp[V_LEN];
    char    feels[V_LEN];
    char    hum[V_LEN];         /* % */
    char    dew[V_LEN];
    char    press[V_LEN];       /* hPa, at sea level */
    char    cloud[V_LEN];       /* % */
    char    wind[V_LEN];
    char    vis[V_LEN];         /* metres, whatever the units */
    int16_t wdir;               /* degrees */
    uint8_t code;               /* WMO weather code */
    uint8_t day;                /* 1 day, 0 night (open-meteo's is_day) */
    char    rise[6];            /* local "07:15" */
    char    set[6];
} wx_cur;

typedef struct {
    char    date[11];           /* "2026-12-23" */
    uint8_t code;
    char    high[V_LEN];
    char    low[V_LEN];
    char    rain[V_LEN];        /* mm or inches */
    char    uv_max[V_LEN];
    char    wind[V_LEN];        /* the day's highest */
    int16_t wdir;               /* the day's main direction */
} wx_day;

#define U_METRIC    0
#define U_IMPERIAL  1

extern wx_place wx_ip;          /* where ip-api puts the FujiNet */
extern wx_place wx_here;        /* the place shown */
extern wx_cur   wx_now;
extern wx_day   wx_days[DAYS];
extern uint8_t  wx_units;
extern uint8_t  wx_have_days;   /* wx_days is for wx_here, in wx_units */

/* main.c's: after each request (a progress bar) */
void    wx_progress(void);

/* Each returns net.h's NE_OK or what went wrong */
uint8_t wx_locate(void);                /* wx_ip; its units for the US */
uint8_t wx_find(const char *name);      /* wx_here; NE_DATA: no such place */
uint8_t wx_current(void);               /* wx_now */
uint8_t wx_forecast(void);              /* wx_days */

#endif
