#!/usr/bin/env python3
"""fakeom.py -- ip-api.com, open-meteo's geocoding and its forecast, made up,
for Weather's C1P rig (osic1p/rig/rig.sh runs it in the rig's network
namespace; a WX_DEFS=-DWX_FAKE build asks http://127.0.0.1:8099/).

    fakeom.py [--port 8099] [--log FILE] [--codes 0,1,2,...] [--city NAME]
              [--cc CC] [--fail N:WHAT ...] [--noplace]

The weather: each request for "now" takes the next of --codes (default
every kind: 0 1 2 3 61 80 95 71 45, then 0n 1n 2n: an "n" is the night,
is_day 0), with a temperature that goes with it (from 103.5F down to
-12.3F); the eight days carry codes 0 1 2 3 45 61 80
95 in turn (the second page has the other kinds). Units follow the query
(temperature_unit, wind_speed_unit, precipitation_unit), as open-meteo's.

Places: ip-api answers --city/--cc; the geocoding knows "Zurich" (sent back
as UTF-8 "Zürich"), "Llanfair" (a 24-letter name) and "Springfield", and
finds nothing for any other name. --noplace: ip-api fails ("fail").

--fail N:WHAT makes the Nth request (from 1, any path) fail: WHAT is an HTTP
status (403, 429, 503) or "html" (a 200 with a web page).
"""

import argparse
import json
import sys
import urllib.parse
from http.server import BaseHTTPRequestHandler, HTTPServer

DAY_CODES = [0, 1, 2, 3, 45, 61, 80, 95]
TEMPS_F = {0: 103.5, 1: 88.2, 2: 71.0, 3: 55.6, 61: 48.3, 80: 60.4, 95: 79.9, 71: -12.3, 45: 33.8}
PLACES = {
    "zurich": ("Zürich", "CH", 47.36667, 8.55),
    "llanfair": ("Llanfairpwllgwyngyllgogo", "GB", 53.2228, -4.2097),
    "springfield": ("Springfield", "US", 39.80172, -89.64371),
}


def f_to_c(deg):
    return round((deg - 32) * 5 / 9, 1)


class State:
    codes = []
    now = 0
    requests = 0
    fails = {}
    log = None
    args = None


def weather(query):
    fahr = query.get("temperature_unit", [""])[0] == "fahrenheit"
    mph = query.get("wind_speed_unit", [""])[0] == "mph"
    inch = query.get("precipitation_unit", [""])[0] == "inch"
    out = {"latitude": float(query.get("latitude", ["0"])[0]), "longitude": float(query.get("longitude", ["0"])[0]),
           "generationtime_ms": 0.1, "utc_offset_seconds": -21600, "timezone": "America/Chicago",
           "timezone_abbreviation": "GMT-6", "elevation": 180.0}

    def temp(deg):
        return round(deg, 1) if fahr else f_to_c(deg)

    def speed(kmh):
        return round(kmh / 1.609, 1) if mph else round(kmh, 1)

    if "current" in query:
        fields = query["current"][0].split(",")
        if "weather_code" in fields:
            State.now += 1
        code, is_day = State.codes[(State.now - 1) % len(State.codes)]
        temp_f = TEMPS_F.get(code, 50.0) - (0 if is_day else 30.0)
        vals = {"temperature_2m": temp(temp_f), "apparent_temperature": temp(temp_f - 3.4),
                "relative_humidity_2m": 64, "dew_point_2m": temp(temp_f - 12.5), "weather_code": code,
                "cloud_cover": 75, "pressure_msl": 1013.2, "surface_pressure": 990.0,
                "wind_speed_10m": speed(23.6), "wind_direction_10m": 293, "visibility": 16090.00,
                "is_day": is_day}
        out["current_units"] = {"time": "iso8601", "interval": "seconds"}
        out["current"] = {"time": "2026-12-22T15:00", "interval": 900}
        for field in fields:
            if field in vals:
                out["current"][field] = vals[field]
    if "daily" in query:
        fields = query["daily"][0].split(",")
        days = int(query.get("forecast_days", ["7"])[0])
        dates = ["2026-12-%02d" % (22 + idx) if 22 + idx <= 31 else "2027-01-%02d" % (22 + idx - 31)
                 for idx in range(days)]
        page2 = [71, 73, 75, 85, 86, 96, 48, 55]
        codes = (DAY_CODES[:4] + page2[:4]) if State.args.page2 else DAY_CODES
        daily = {"time": dates}
        for field in fields:
            if field == "weather_code":
                daily[field] = [codes[idx % 8] for idx in range(days)]
            elif field == "temperature_2m_max":
                daily[field] = [temp(70.9 - idx * 9.5) for idx in range(days)]
            elif field == "temperature_2m_min":
                daily[field] = [temp(54.2 - idx * 9.5) for idx in range(days)]
            elif field == "precipitation_sum":
                daily[field] = [round((idx * 3.81) / (25.4 if inch else 1), 3 if inch else 1) for idx in range(days)]
            elif field == "uv_index_max":
                daily[field] = [round(idx * 1.45, 2) for idx in range(days)]
            elif field == "wind_speed_10m_max":
                daily[field] = [speed(10 + idx * 15.3) for idx in range(days)]
            elif field == "wind_direction_10m_dominant":
                daily[field] = [idx * 45 + 10 for idx in range(days)]
            elif field == "sunrise":
                daily[field] = ["%sT07:28" % day for day in dates]
            elif field == "sunset":
                daily[field] = ["%sT17:26" % day for day in dates]
        out["daily"] = daily
    return out


class Handler(BaseHTTPRequestHandler):
    def log_message(self, fmt, *rest):
        pass

    def send(self, status, body, ctype="application/json"):
        data = body.encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        State.requests += 1
        num = State.requests
        url = urllib.parse.urlparse(self.path)
        query = urllib.parse.parse_qs(url.query)
        if State.log:
            State.log.write("%d %s\n" % (num, self.path))
            State.log.flush()
        if num in State.fails:
            what = State.fails[num]
            if what == "html":
                return self.send(200, "<html><body>Just a moment...</body></html>", "text/html")
            return self.send(int(what), '{"error":true,"reason":"made up"}')
        if url.path.startswith("/json"):
            if State.args.noplace:
                return self.send(200, json.dumps({"status": "fail", "message": "reserved range"}))
            return self.send(200, json.dumps({"status": "success", "city": State.args.city,
                                              "countryCode": State.args.cc,
                                              "lat": 32.9343, "lon": -97.0781}))
        if url.path.startswith("/v1/search"):
            name = query.get("name", [""])[0].lower()
            if name in PLACES:
                place = PLACES[name]
                res = {"id": 1, "name": place[0], "latitude": place[2], "longitude": place[3], "elevation": 1.0,
                       "feature_code": "PPL", "country_code": place[1]}
                return self.send(200, json.dumps({"results": [res], "generationtime_ms": 0.5}, ensure_ascii=False))
            return self.send(200, json.dumps({"generationtime_ms": 0.5}))
        if url.path.startswith("/v1/forecast"):
            return self.send(200, json.dumps(weather(query)))
        self.send(404, "{}")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--port", type=int, default=8099)
    parser.add_argument("--log")
    parser.add_argument("--codes", default="0,1,2,3,61,80,95,71,45,0n,1n,2n")
    parser.add_argument("--city", default="Springfield")
    parser.add_argument("--cc", default="US")
    parser.add_argument("--fail", action="append", default=[])
    parser.add_argument("--noplace", action="store_true")
    parser.add_argument("--page2", action="store_true", help="the days' second page: the other kinds")
    args = parser.parse_args()
    State.args = args
    State.codes = [(int(item.rstrip("n")), 0 if item.endswith("n") else 1) for item in args.codes.split(",")]
    for field in args.fail:
        num, what = field.split(":")
        State.fails[int(num)] = what
    if args.log:
        State.log = open(args.log, "w")
    HTTPServer(("127.0.0.1", args.port), Handler).serve_forever()


if __name__ == "__main__":
    sys.exit(main())
