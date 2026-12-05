/**
 * Weather
 *
 * Based on @bocianu's code
 *
 * @author Thomas Cherryhomes
 * @email thom dot cherryhomes at gmail dot com
 *
 */
#include <stdbool.h>
#include <conio.h>
#include <string.h>
#include <stdbool.h>
#include "constants.h"
#include "options.h"
#include "screen.h"
#include "io.h"
#include "screen.h"

OptionsData optData;

void options_print()
{
    cprintf("Options print\n");
    cprintf("refresh: %d\n", (int) optData.refreshIntervalMinutes);
    cprintf("units:%d\n", (int) optData.units);
    cprintf("theme:%s\n", optData.theme);
    cprintf("maxPrecision:%d\n", (int) optData.maxPrecision);
    csleep(DEBUG_DELAY);
}

bool options_load(OptionsData *o)
{
    int num_found = 0;
    bool ret = false;
    char *p;
    int units;

    if (io_appkey_read(APPKEY_CONFIG_KEY, response))
    {
        p = io_get_next_string(response, o->version, sizeof(o->version));

        if (strncmp(o->version, OPTIONS_VERSION, sizeof(o->version)) == 0)
        {
            p = io_get_next_long(p, &o->refreshIntervalMinutes);
            p = io_get_next_int(p, &units);
            o->units = units;
            p = io_get_next_bool(p, &o->showRegion);
            p = io_get_next_string(p, o->theme, sizeof(o->theme));
            p = io_get_next_int(p, &o->maxPrecision);
            ret = (p != NULL);
        }
    }

    return ret;
}

bool options_save(OptionsData *o)
{
    screen_options_saving();

    strncpy2(o->version, OPTIONS_VERSION, sizeof(o->version));

    snprintf(response,  sizeof(response), "%s|%ld|%d|%d|%s|%d\n",
        o->version,
        o->refreshIntervalMinutes,
        o->units,
        o->showRegion,
        o->theme,
        o->maxPrecision);

    return io_appkey_write(APPKEY_CONFIG_KEY, response);
}



void options_defaults(void)
{
    strncpy2(optData.version, OPTIONS_VERSION, sizeof(optData.version));
    optData.refreshIntervalMinutes = DEFAULT_REFRESH;
    optData.units = UNKNOWN;
    optData.showRegion = false;
    optData.maxPrecision = 1;
    strncpy2(optData.theme, "DEFAULT.THM", sizeof(optData.theme));

    if (! options_save(optData))
        screen_options_could_not_save();
}

void options_init(void)
{
    screen_options_init();

    if (!options_load(optData))
    {
        screen_options_load_failed();
        options_defaults();
    } 
        
}

void options(void) { 
    options_init(); 
}
