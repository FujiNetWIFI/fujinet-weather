/**
 * Weather
 *
 * Based on @bocianu's code
 *
 * @author Thomas Cherryhomes
 * @email thom dot cherryhomes at gmail dot com
 *
 */

#ifndef WEATHER_H
#define WEATHER_H

#include <stdbool.h>

void weather(void);
void weather_hpa_to_inhg(char *p);
extern char timezone[48];

#endif /* WEATHER_H */
