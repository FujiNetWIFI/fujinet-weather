/**
 * Weather
 *
 * Based on @bocianu's code
 *
 * @author Thomas Cherryhomes
 * @email thom dot cherryhomes at gmail dot com
 *
 */

#ifndef IO_H
#define IO_H

#include <stdbool.h>
#include <stddef.h>

#define DISPLAY_DEBUG 1

/* An AdamNet read is a whole packet, up to 1024 bytes, and fujinet-lib's
   JSON query NUL-terminates after it. */
extern unsigned char response[1025];

typedef struct
{
     unsigned char century, // Century
         year,              // Year
         month,             // Month
         day,               // Day
         hour,              // Hour
         minute,            // Minute
         second;            // Second
} FUJI_TIME;

char *strncpy2(char *dest, char *src, size_t size);
void print_time(FUJI_TIME *ft);

/*
io_time 
- This function gets the time from the fujinet device
Parameters
wait_until: FUJI_TIME representing the time to wait for.

Returns
    0: Success
    1: Could not open website
    3: Could not get result
*/
int io_time(FUJI_TIME *time);

void add_time (FUJI_TIME *result, FUJI_TIME *time1, FUJI_TIME *add_time);

/*
time_reached 
- This function will return true if the supplied time has exceeded
Parameters
wait_until: FUJI_TIME representing the time to wait for.

Returns
 true: current time is equal or exceeded 'wait_util'
*/
bool time_reached(FUJI_TIME *wait_until);

/*
io_json_open 
- This function will open the website and have FujiNet parse it as json
  After calling this function you may use io_json_query
  On failure the channel is closed again.

Parameters
  url: website to request the json information

Returns
    0: Success
    1: Could not open website
    3: Could not parse the json
*/
 int io_json_open(char *url);

/*
io_json_use
- Send the following io_json_query and io_json_close calls to another
  channel, e.g. "N2:" while "N1:" stays open. io_json_open picks the
  channel of its url.
*/
 void io_json_use(char *devicespec);

/*
io_json_query 
- After performing a io_json_open, request the json element

Parameters
- element:          the json element to collect
- data:             the data within the element as a string
                    if unsuccessful, data buffer will be an empty string
- max_buffer_size:  the maximum size of the string including the null terminator

Returns
    0: Success
    1: Did not receive acknowledgment of the query command
    2: Could not find the element
 
*/
 int io_json_query(char *element, char *data, int max_buffer_size);



/*
io_json_close 
- Close the website used by the last io_json_open.  No check is performed.

Returns
    0: Success
 
*/ 
 int io_json_close(void);

/*
io_decimals 
- This function modifies the contents of the string buffer number
  by placing a null character two places after a ',' is found,
  otherwise the contents remain unchanged.

Parameters
  number: the string representing the floating point number

*/
 void io_decimals(char *number, int decimals);

/*
io_coord
- Copy a latitude or longitude, cut to 4 decimals (about 10 m), to keep
  URLs short: FujiNet keeps only 256 bytes of one.
*/
 void io_coord(char *dst, char *src, int size);

/*
io_appkey_read / io_appkey_write
- Read or write one of this program's app keys (APPKEY_CREATOR_ID,
  APPKEY_APP_ID). FujiNet keeps at most MAX_APPKEY_LEN bytes of a key.

io_appkey_read puts the key in buf, NUL terminated (buf holds at least
MAX_APPKEY_LEN + 1 bytes), and returns its length: 0 if there is none.
io_appkey_write returns true if the key was written.
*/
 unsigned short io_appkey_read(unsigned char key, char *buf);
 bool io_appkey_write(unsigned char key, const char *buf);
 void debug_print(char *s);
 char *io_get_next_string(char *start, char *result, int max_size);
 char *io_get_next_int(char *start, int *result);
 char *io_get_next_long(char *start, long *result);
 char *io_get_next_bool(char *start, bool *result);

    #endif /* IO_H */
