/**
 * Weather / io.c
 *
 * Based on @bocianu's code
 *
 * @author Norman Davie
 *
 */

#include <stdbool.h>
#include <string.h>
#include <conio.h>
#include <fujinet-network.h>
#include <fujinet-fuji.h>
#include <fujinet-clock.h>
#include "constants.h"
#include "io.h"
#include "ftime.h"
#include "utils.h"
#include "weather.h"

/* The channel io_json_query and io_json_close use: the unit of the last
   io_json_open, or the one io_json_use picked. fujinet-lib takes only the
   unit from it. */
static char net[] = "N1:";

unsigned char response[1025];

char *strncpy2(char *dest, char *src, size_t dest_size)
{
    char *p;

    p = strncpy(dest, src, dest_size-1);
    dest[dest_size-1] = '\0';
    return p;
}

char *io_get_next_string(char *start, char *result, int max_size)
{
    char *end;
    char *p;
    int i = 0;

    *result = '\0';

    if (start == NULL)
        return NULL;

    end = start;
    if ((*end == '\0') || (*end == '\n'))
        return NULL;

    // A CR ends the value: keys saved while io_json_query sent QUERY twice
    // hold "Corinth\rCorinth". What is cut is skipped, not read as the
    // next field.
    while (! ((*end == '|') || (*end == '\n') || (*end == '\0')))
    {
        if (*end == '\r')
            i = max_size;

        if (i < max_size-1)
        {
            *result = *end;
            result++;
            i++;
        }
        end++;
    }
    *result = '\0';
    
    if ((*end == '|') || (*end == '\n'))
        end++;

    return end;
}

char *io_get_next_bool(char *start, bool *result)
{
    char temp[10];

    if (start == NULL)
        return NULL;

    char *p = io_get_next_string(start, temp, sizeof(temp));
    *result = (bool) (atoi(temp) != 0);
    return p;
}

char *io_get_next_int(char *start, int *result)
{
    char temp[10];

    if (start == NULL)
    {
        *result = 0;
        return NULL;
    }
    char *p = io_get_next_string(start, temp, sizeof(temp));
    *result = atoi(temp);
    return p;
}

char *io_get_next_long(char *start, long *result)
{
    char temp[10];

    if (start == NULL)
    {
        *result = 0L;
        return NULL;
    }   
    char *p = io_get_next_string(start, temp, sizeof(temp));
    *result = atol(temp);
    return p;
}


void debug_print(char *s)
{
    if (s == NULL)
        cprintf("NULL\n");
    else
        cprintf("%s\n",s);
    csleep(DEBUG_DELAY);
}

/*** CLOCK ****/

int io_time(FUJI_TIME *time)
{
    // SIMPLE_BINARY is century, year, month, day, hour, minute, second;
    // clock_get_time() NUL-terminates it, so it needs a byte more.
    uint8_t buf[sizeof(FUJI_TIME) + 1];

    if (clock_get_time(buf, SIMPLE_BINARY))
        return 3; // did not get result

    memcpy(time, buf, sizeof(FUJI_TIME));
    return 0;
}

void add_time (FUJI_TIME *result, FUJI_TIME *time1, FUJI_TIME *add_time)
{
    memcpy(result, time1, sizeof(FUJI_TIME));

    result->hour   += add_time->hour;
    result->minute += add_time->minute;
    result->second += add_time->second;

    if (result->second > 59)
    {
        result->minute += (result->second / 60);
        result->second %= 60;
    }

    if (result->minute > 59)
    {
        result->hour += (result->minute / 60);
        result->minute %= 60;
    }

    if (result->hour > 23)
    {
        result->hour %= 24;  // we're not going into days.
    }

}

unsigned long time_in_seconds(FUJI_TIME *time) 
{ 
    return       time->second + 
          60   * time->minute + 
          3600 * time->hour; 
}

bool time_reached(FUJI_TIME *wait_until)
{
    FUJI_TIME  current;
    bool past_time = false;
    unsigned long   seconds_current;
    unsigned long   seconds_waiting;


    io_time(&current);

    // dealing with the case where the
    // future time has rolled to the
    // next day
    //    00:01               23:51
    if (wait_until->hour < current.hour)
        return false;

    seconds_current = time_in_seconds(&current);
    seconds_waiting = time_in_seconds(wait_until);

    return seconds_current >= seconds_waiting;

}



/*** JSON ****/


void io_json_use(char *devicespec)
{
    net[1] = '0' + network_unit(devicespec);
}

int io_json_open(char *url)
{
    io_json_use(url);

    if (network_open(url, OPEN_MODE_HTTP_GET, OPEN_TRANS_NONE) != FN_ERR_OK)
    {
        network_close(net);
        return 1; // could not open
    }

    if (network_json_parse(url) != FN_ERR_OK)
    {
        network_close(net);
        return 3; // could not parse
    }

    return 0;
}

/*
 * FujiNet sends nothing for an empty result, so fujinet-lib's read of one
 * waits out all its retries: about 100 s under adamcore (FujiNet Go Adam).
 * Set the query and read only if STATUS has bytes waiting. That covers a
 * missing key, an HTTP error page and a failed parse.
 *
 * Read it here, not with network_json_query, which sends QUERY again:
 * firmware between 10e7f561a and #2549 (FujiNet Go Adam) adds each result
 * to the last, and every value came out as "11.4\r11.4".
 */
int io_json_query(char *element, char *data, int max_buffer_size)
{
    uint16_t bw;
    uint8_t c, err;
    int16_t n;

    response[0] = '\0';
    *data = '\0';

    if (!NETCALL_D(NETCMD_QUERY, network_unit(net), element, strlen(element)))
        return 1; // did not ack query command

    if (network_status(net, &bw, &c, &err) != FN_ERR_OK || !bw)
        return 2; // could not find the element

    if (bw > sizeof(response) - 1)
        bw = sizeof(response) - 1;

    n = network_read(net, response, bw);
    if (n <= 0)
        return 2;

    network_json_strip_newlines((char *)response, n);

    strncpy2(data, (char *)response, max_buffer_size);

    return 0;
}

int io_json_close(void)
{
    network_close(net);
    return 0;
}

/*** APP KEYS ****/

unsigned short io_appkey_read(unsigned char key, char *buf)
{
    uint16_t len = 0;

    fuji_set_appkey_details(APPKEY_CREATOR_ID, APPKEY_APP_ID, DEFAULT);
    if (!fuji_read_appkey(key, &len, (uint8_t *)buf) || len > MAX_APPKEY_LEN)
        len = 0;

    buf[len] = '\0';
    return len;
}

bool io_appkey_write(unsigned char key, const char *buf)
{
    fuji_set_appkey_details(APPKEY_CREATOR_ID, APPKEY_APP_ID, DEFAULT);
    return fuji_write_appkey(key, strlen(buf), (uint8_t *)buf);
}

void io_coord(char *dst, char *src, int size)
{
    strncpy2(dst, src, size);
    io_decimals(dst, 4);
}

void io_decimals(char *d, int decimals)
{
    char *p = strchr(d, '.');
    if (p)
    {
        if (strlen(p) > decimals)
        {
            p += (decimals + 1);
            *p = '\0';
        }
    }
}
