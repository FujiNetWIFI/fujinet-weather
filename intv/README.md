# FujiNet Weather for Intellivision

Current conditions and a 3-day forecast on a stock Intellivision with a
FujiNet. Weather comes from [open-meteo.com](https://open-meteo.com) (no
API key), located automatically by IP via ip-api.com, fetched over the
FujiNet network device's JSON channel mode — the JSON is parsed on the
FujiNet and queried one field at a time, so the Intellivision never holds
the document.

The screen's background and border follow the local time of day (morning,
afternoon, evening, night — with open-meteo's `is_day` flag forcing night
through polar edge cases), and at night the weather icons swap their sun
for a moon. The icons are the Adam port's layered 16×16 sprites,
recomposed into 15 distinct icons so every WMO weather-code family gets
its own graphic (clear, mainly clear, partly cloudy, overcast, fog,
drizzle, freezing drizzle, rain, freezing rain, snow, snow grains, rain
showers, snow showers, thunderstorm, thunderstorm with hail — cf.
open-meteo/open-meteo#789): the today screen composites up to four
single-color layers as doubled MOBs (32×32, multicolor), the forecast
screen shows them flattened into single-color 2×2-card BACKTAB icons.
GROM has no degree symbol, so `*` stands in.

## Controls

| Input | Action |
|---|---|
| `1` / disc left | Today screen |
| `2` / disc right | Forecast screen (tomorrow + 2 days) |
| `9` | Toggle Fahrenheit / Celsius (refetches — conversion is server-side) |
| `0` / any action button | Refresh now |

The today screen also auto-refreshes every 10 minutes (sooner after a
failed fetch, which keeps the previous data on screen and reports
`FETCH FAILED` on the status row).

## Building

Needs the [IntyBASIC](https://github.com/nanochess/IntyBASIC) compiler
(v1.4.2) and `as1600` from the jzIntv SDK:

    make            # -> weather.bin (+ .cfg) and weather.rom

Override tool locations as needed:

    make INTYBASIC=/path/to/intybasic LIBDIR=/path/to/IntyBASIC/intybasic

`weather.bin`/`.cfg` load from SD via the cartridge menu; `weather.rom`
(Intellicart) is for jzIntv and network boot.

## Running under emulation

    ./run.sh

launches a FujiNet-patched jzIntv against a fujinet-firmware instance
over BoIP (default `localhost:9995`; override with `FUJINET_TARGET`,
`JZINTV_DIR` etc. — see the script). Extra arguments pass through to
jzIntv.

## Files

- `weather.bas` — main program (fetch orchestration, both screens, color
  schemes, input, main loop, ROM literals)
- `fujinet.bas` — FujiNet mailbox transport + network + JSON commands
  (shared library, from fujinet-iss-tracker/intv)
- `input.bas` — edge-detected disc/keypad/button polling (from
  fujinet-news/clients/intv, minus constants that collide with
  constants.bas)
- `screen.bas` — string blitter for BACKTAB text (from fujinet-news)
- `constants.bas` — IntyBASIC standard constants (colors, MOB attributes)
- `icons.bas` — generated GRAM data: icon layer patterns, flattened
  forecast icons, recipe/color tables
- `workfiles/mkicons.py` — regenerates `icons.bas` (and a preview PNG)
  from the Adam port's sprite patterns: `make regen-icons`
