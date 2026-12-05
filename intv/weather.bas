    ' ------------------------------------------------------------------------
    ' FujiNet Weather for Intellivision + FujiNet
    '
    ' Current conditions and a 3-day forecast from open-meteo.com (no API
    ' key), located by IP via ip-api.com, over the FujiNet network device's
    ' JSON channel mode (fujinet.bas -- the shared mailbox library from the
    ' other IntyBASIC clients; the JSON is parsed FujiNet-side and queried
    ' one field at a time, so the Intellivision never holds the document).
    '
    ' Screens: today (keypad 1 / disc left) and forecast (2 / disc right).
    ' 9 toggles Fahrenheit/Celsius -- conversion is server-side via URL
    ' params, so a toggle refetches. 0 or any action button refetches on
    ' demand; the today screen also auto-refreshes every 10 minutes.
    ' Background/border colors follow the local time of day (morning /
    ' afternoon / evening / night) from the fetched timestamp; open-meteo's
    ' is_day flag forces the night scheme through polar edge cases, and at
    ' night the icons swap their sun for a moon, Adam-port style.
    '
    ' Weather icons are the Adam port's 16x16 layered sprites, converted by
    ' workfiles/mkicons.py into GRAM cards (icons.bas): the today screen
    ' layers up to 4 patterns as 8 doubled MOBs (32x32, multicolor), the
    ' forecast screen uses the compositions flattened into single-color
    ' 2x2-card BACKTAB icons. GROM has no degree symbol; '*' stands in.
    ' ------------------------------------------------------------------------

    INCLUDE "constants.bas"

    ' App scratch RAM (8-bit cart RAM; fujinet.bas owns $9100-$917F and its
    ' MEMATTR ends at $9BFF). All fetched values stay ASCII strings,
    ' NUL-terminated, uppercased by wx_query (GROM has no lowercase).
    CONST SC_STATUS = $9200 ' ip-api /status ("SUCCESS"), 8 bytes
    CONST SC_CITY   = $9208 ' city, 20 bytes (displayed clamped to 16)
    CONST SC_CC     = $921C ' country code, 4 bytes
    CONST SC_LAT    = $9220 ' latitude ASCII, 12 bytes
    CONST SC_LON    = $922C ' longitude ASCII, 12 bytes
    CONST SC_TIME   = $9240 ' "YYYY-MM-DDTHH:MM" (T folded to space), 20
    CONST SC_TEMP   = $9254 ' current temperature, 8 bytes
    CONST SC_FEELS  = $925C ' apparent temperature, 8 bytes
    CONST SC_WCODE  = $9264 ' WMO weather code, 4 bytes
    CONST SC_ISDAY  = $9268 ' "1" day / "0" night, 4 bytes
    CONST SC_HUM    = $926C ' relative humidity %, 4 bytes
    CONST SC_WSPD   = $9270 ' wind speed, 8 bytes
    CONST SC_WDIR   = $9278 ' wind direction degrees, 4 bytes
    CONST SC_DDATE  = $9280 ' 3 x "YYYY-MM-DD", stride 12
    CONST SC_DCODE  = $92A4 ' 3 x daily WMO code, stride 4
    CONST SC_DMAX   = $92B0 ' 3 x daily max temp, stride 8
    CONST SC_DMIN   = $92C8 ' 3 x daily min temp, stride 8
    CONST SC_TMAX0  = $92E0 ' today's high (/daily/temperature_2m_max/0), 8
    CONST SC_TMIN0  = $92E8 ' today's low, 8 bytes
    CONST SC_STR    = $92F0 ' compose scratch ("CITY, CC", temp+unit), 32
    CONST SC_FCI    = $9310 ' 3 x forecast icon index (binary, not ASCII)

    ' Status-row positions (draw_status): today row 7, forecast row 10.
    CONST ST_ROW_TODAY    = 7
    CONST ST_ROW_FORECAST = 10

    ' mob_layers slot of the moon pattern (night stand-in for a sun
    ' layer). Must match workfiles/mkicons.py's PATTERNS order -- the
    ' script asserts it. Defined HERE, not in icons.bas: that file is
    ' included after icon_show_today, and a CONST first seen after its
    ' use silently binds as a zero-initialized variable instead.
    CONST PAT_MOON = 7

    ' Shared across procedures (DIM must precede first use in file order).
    ' #tmp catches every PEEK result -- IntyBASIC v1.4.2 silently drops the
    ' AND 255 mask when the destination is 8-bit (see fujinet.bas), so
    ' PEEKs always land in a 16-bit variable.
    DIM fetch_ok, unit_imp, day_flag, scheme, wx_hour
    DIM q_cap, q_idx, cp_i, st_row, st_msg
    DIM icon_idx, txt_idx, wm_icon, wm_txt, wc_idx
    DIM di, fd, fcol, lay, nlay, pat, ccode
    DIM zi, zm, zd, zk, zj, dw_idx
    DIM cc_i, tp_unit, hl_ch, wmn, wm_max
    DIM #tmp, #wt, #t, #dtot
    DIM #q_src, #q_dst, #dt_src, #td_src, #rp, #mp, #zy, #lcol
    DIM #col_hdr, #col_lbl, #col_val, #col_temp, #col_lo, #rain_col
    DIM #day_col(3)
    DIM #p_i, #p_val, #fm_val, #sa_src, #sa_dst

' Execution is sequential in IntyBASIC, and INCLUDE pastes files in
' verbatim -- falling into a PROCEDURE or DATA body by straight-line
' execution corrupts the return stack. So every INCLUDE happens here,
' ahead of a GOTO that jumps clear of all of them before real code starts
' (same structure as the news and ISS clients).
    GOTO wx_start

    INCLUDE "fujinet.bas"
    INCLUDE "input.bas"
    INCLUDE "screen.bas"

' --- Network layer ----------------------------------------------------------

' wx_settle_json: the channel is open; let the deferred HTTP GET settle,
' then switch to JSON mode and parse. The settle poll MUST precede the
' mode switch: in JSON mode STATUS reports the query-result length (zero
' until a query is set, with an error byte net_status treats as failure),
' not the protocol byte count. Two consecutive equal nonzero #net_avail
' readings = settled (api_call's idiom), with news_fetch's ~5s budget for
' a real internet fetch rather than api_call's ~0.33s. Clears fetch_ok on
' failure; caller still owns net_close.
wx_settle_json: PROCEDURE
    #ac_prev = 0
    FOR #wt = 0 TO 299
        WAIT
        GOSUB net_status
        IF fn_ok = 0 THEN fetch_ok = 0 : RETURN
        IF (#net_avail > 0) AND (#net_avail = #ac_prev) THEN EXIT FOR
        #ac_prev = #net_avail
    NEXT #wt
    cm_mode = CHANMODE_JSON
    GOSUB net_chanmode
    IF fn_ok = 0 THEN fetch_ok = 0 : RETURN
    GOSUB net_parse
    IF fn_ok = 0 THEN fetch_ok = 0
END

' wx_query: run one JSON query against the open channel. In: #q_src (a
' NUL-terminated slash path in ROM), q_idx (0-9 appends that digit for
' /daily/... array queries, 255 for none), #q_dst / q_cap (destination
' scratch field, zeroed first so a failed query reads as empty). The
' value lands NUL-terminated at #q_dst, a-z folded to A-Z (GROM has no
' lowercase), truncated at the first control byte. Clears fetch_ok on
' failure.
wx_query: PROCEDURE
    FOR cp_i = 0 TO q_cap - 1
        POKE #q_dst + cp_i, 0
    NEXT cp_i
    #fn_txlen = 0
    #fn_src = #q_src : ls_max = 40 : GOSUB fn_strlen : GOSUB fn_putstr
    IF q_idx < 10 THEN POKE FN_TX + #fn_txlen, 48 + q_idx : #fn_txlen = #fn_txlen + 1
    ' Explicit NUL terminator: the firmware's rs232_set_json_query()
    ' copies the payload into an uninitialized stack buffer and reads it
    ' as a C string, so without this the query inherits tail garbage from
    ' the previous (longer) query and silently matches nothing.
    POKE FN_TX + #fn_txlen, 0
    #fn_txlen = #fn_txlen + 1
    GOSUB net_query
    IF fn_ok = 0 THEN fetch_ok = 0 : RETURN
    GOSUB net_status
    IF fn_ok = 0 THEN fetch_ok = 0 : RETURN
    IF #net_avail = 0 THEN fetch_ok = 0 : RETURN
    ' Read the WHOLE result, not just q_cap: every value arrives with a
    ' trailing line ending (FNJSON getValue appends it), and any unread
    ' tail stays in the firmware's receive buffer, shifting every later
    ' query's read by the leftover -- which starts with a control byte,
    ' so the copy below would bail instantly and the field comes back
    ' empty. Drain it all; keep only what fits the destination.
    #net_readlen = #net_avail
    IF #net_readlen > 511 THEN #net_readlen = 511
    GOSUB net_read
    IF fn_ok = 0 THEN fetch_ok = 0 : RETURN
    cp_i = 0
wq_copy:
    IF cp_i >= #net_gotlen THEN RETURN
    IF cp_i >= (q_cap - 1) THEN RETURN
    #tmp = PEEK(FN_RX + cp_i) AND 255
    IF #tmp < 32 THEN RETURN
    IF (#tmp >= 97) AND (#tmp <= 122) THEN #tmp = #tmp - 32
    POKE #q_dst + cp_i, #tmp
    cp_i = cp_i + 1
    GOTO wq_copy
END

' url_om_begin: start a fresh open-meteo URL in FN_TX:
' head + latitude + "&longitude=" + longitude. Callers append the
' request-specific tail and unit params; worst-case totals are counted in
' the lit_* comments and every request stays under the 256-byte FN_TX
' window.
url_om_begin: PROCEDURE
    #fn_txlen = 0
    #fn_src = VARPTR lit_om_head(0) : ls_max = 60 : GOSUB fn_strlen : GOSUB fn_putstr
    #fn_src = SC_LAT : ls_max = 12 : GOSUB fn_strlen : GOSUB fn_putstr
    #fn_src = VARPTR lit_lon(0) : ls_max = 12 : GOSUB fn_strlen : GOSUB fn_putstr
    #fn_src = SC_LON : ls_max = 12 : GOSUB fn_strlen : GOSUB fn_putstr
END

' url_units: append the imperial unit params (+48 bytes worst case).
' Metric appends nothing -- Celsius and km/h are open-meteo's defaults.
' Both params go on every request; the extra one is harmless and keeps
' the three fetches uniform.
url_units: PROCEDURE
    IF unit_imp = 0 THEN RETURN
    #fn_src = VARPTR lit_unit_f(0) : ls_max = 30 : GOSUB fn_strlen : GOSUB fn_putstr
    #fn_src = VARPTR lit_unit_w(0) : ls_max = 22 : GOSUB fn_strlen : GOSUB fn_putstr
END

' fetch_location: boot-time IP geolocation via ip-api.com. Not refetched
' on refresh -- the console doesn't move. fetch_ok = 1 on success with
' SC_CITY/SC_CC/SC_LAT/SC_LON populated.
fetch_location: PROCEDURE
    fetch_ok = 1
    #fn_txlen = 0
    #fn_src = VARPTR lit_ip(0) : ls_max = 80 : GOSUB fn_strlen : GOSUB fn_putstr
    GOSUB net_open
    IF fn_ok = 0 THEN fetch_ok = 0 : RETURN
    GOSUB wx_settle_json
    IF fetch_ok = 0 THEN GOTO fl_done
    q_idx = 255
    #q_src = VARPTR lit_q_status(0) : #q_dst = SC_STATUS : q_cap = 8 : GOSUB wx_query
    #q_src = VARPTR lit_q_city(0) : #q_dst = SC_CITY : q_cap = 20 : GOSUB wx_query
    #q_src = VARPTR lit_q_cc(0) : #q_dst = SC_CC : q_cap = 4 : GOSUB wx_query
    #q_src = VARPTR lit_q_lat(0) : #q_dst = SC_LAT : q_cap = 12 : GOSUB wx_query
    #q_src = VARPTR lit_q_lon(0) : #q_dst = SC_LON : q_cap = 12 : GOSUB wx_query
    ' ip-api /status must be "success" ("SUCCESS" after the fold), and
    ' the coordinates must actually be there -- an empty latitude would
    ' otherwise sail into every weather URL and fail each fetch.
    #tmp = PEEK(SC_STATUS) AND 255
    IF #tmp <> 83 THEN fetch_ok = 0
    #tmp = PEEK(SC_LAT) AND 255
    IF #tmp = 0 THEN fetch_ok = 0
    #tmp = PEEK(SC_LON) AND 255
    IF #tmp = 0 THEN fetch_ok = 0
fl_done:
    GOSUB net_close
END

' fetch_current_a: current temperature block + timestamp + condition.
fetch_current_a: PROCEDURE
    fetch_ok = 1
    GOSUB url_om_begin
    #fn_src = VARPTR lit_cur_a(0) : ls_max = 90 : GOSUB fn_strlen : GOSUB fn_putstr
    GOSUB url_units
    GOSUB net_open
    IF fn_ok = 0 THEN fetch_ok = 0 : RETURN
    GOSUB wx_settle_json
    IF fetch_ok = 0 THEN GOTO fca_done
    q_idx = 255
    #q_src = VARPTR lit_q_time(0) : #q_dst = SC_TIME : q_cap = 20 : GOSUB wx_query
    #q_src = VARPTR lit_q_temp(0) : #q_dst = SC_TEMP : q_cap = 8 : GOSUB wx_query
    #q_src = VARPTR lit_q_feels(0) : #q_dst = SC_FEELS : q_cap = 8 : GOSUB wx_query
    #q_src = VARPTR lit_q_wcode(0) : #q_dst = SC_WCODE : q_cap = 4 : GOSUB wx_query
    #q_src = VARPTR lit_q_isday(0) : #q_dst = SC_ISDAY : q_cap = 4 : GOSUB wx_query
fca_done:
    GOSUB net_close
END

' fetch_current_b: humidity + wind (split from A to keep each URL and
' JSON document small, following the CoCo port's lead).
fetch_current_b: PROCEDURE
    fetch_ok = 1
    GOSUB url_om_begin
    #fn_src = VARPTR lit_cur_b(0) : ls_max = 70 : GOSUB fn_strlen : GOSUB fn_putstr
    GOSUB url_units
    GOSUB net_open
    IF fn_ok = 0 THEN fetch_ok = 0 : RETURN
    GOSUB wx_settle_json
    IF fetch_ok = 0 THEN GOTO fcb_done
    q_idx = 255
    #q_src = VARPTR lit_q_hum(0) : #q_dst = SC_HUM : q_cap = 4 : GOSUB wx_query
    #q_src = VARPTR lit_q_wspd(0) : #q_dst = SC_WSPD : q_cap = 8 : GOSUB wx_query
    #q_src = VARPTR lit_q_wdir(0) : #q_dst = SC_WDIR : q_cap = 4 : GOSUB wx_query
fcb_done:
    GOSUB net_close
END

' fetch_daily: 4 forecast days -- index 0 feeds today's HI/LO on the main
' screen, 1-3 are the forecast columns.
fetch_daily: PROCEDURE
    fetch_ok = 1
    GOSUB url_om_begin
    #fn_src = VARPTR lit_daily(0) : ls_max = 90 : GOSUB fn_strlen : GOSUB fn_putstr
    GOSUB url_units
    GOSUB net_open
    IF fn_ok = 0 THEN fetch_ok = 0 : RETURN
    GOSUB wx_settle_json
    IF fetch_ok = 0 THEN GOTO fdy_done
    FOR di = 1 TO 3
        q_idx = di
        #q_src = VARPTR lit_q_dtime(0) : #q_dst = SC_DDATE + (di - 1) * 12 : q_cap = 12 : GOSUB wx_query
        #q_src = VARPTR lit_q_dcode(0) : #q_dst = SC_DCODE + (di - 1) * 4 : q_cap = 4 : GOSUB wx_query
        #q_src = VARPTR lit_q_dmax(0) : #q_dst = SC_DMAX + (di - 1) * 8 : q_cap = 8 : GOSUB wx_query
        #q_src = VARPTR lit_q_dmin(0) : #q_dst = SC_DMIN + (di - 1) * 8 : q_cap = 8 : GOSUB wx_query
    NEXT di
    q_idx = 0
    #q_src = VARPTR lit_q_dmax(0) : #q_dst = SC_TMAX0 : q_cap = 8 : GOSUB wx_query
    #q_src = VARPTR lit_q_dmin(0) : #q_dst = SC_TMIN0 : q_cap = 8 : GOSUB wx_query
fdy_done:
    GOSUB net_close
END

' fetch_all: one full refresh -- three open-meteo requests, then derive
' everything display-side (post_fetch). fetch_ok = 1 only if all three
' succeeded; on failure the previous data stays on screen.
fetch_all: PROCEDURE
    GOSUB fetch_current_a
    IF fetch_ok = 0 THEN RETURN
    GOSUB fetch_current_b
    IF fetch_ok = 0 THEN RETURN
    GOSUB fetch_daily
    IF fetch_ok = 0 THEN RETURN
    GOSUB post_fetch
END

' --- Parse helpers ----------------------------------------------------------

' parse_u16: read decimal digits at #p_i into #p_val, advancing #p_i past
' them. Stops at the first non-digit. (From the news client.)
parse_u16: PROCEDURE
    #p_val = 0
pu_loop:
    #fm_val = PEEK(#p_i) AND 255
    IF #fm_val < 48 THEN RETURN
    IF #fm_val > 57 THEN RETURN
    #p_val = #p_val * 10 + (#fm_val - 48)
    #p_i = #p_i + 1
    GOTO pu_loop
END

' sa_append: copy the NUL-terminated string at #sa_src to #sa_dst, leaving
' #sa_dst on the (written) trailing NUL so calls chain. (From the news
' client.)
sa_append: PROCEDURE
    WHILE (PEEK(#sa_src) AND 255) <> 0
        POKE #sa_dst, PEEK(#sa_src) AND 255
        #sa_src = #sa_src + 1
        #sa_dst = #sa_dst + 1
    WEND
    POKE #sa_dst, 0
END

' wmo_lookup: WMO code in #p_val -> wm_icon (icons.bas index 0-8) +
' wm_txt (lit_cond index), via the wmo_map triplet scan. Unknown codes
' fall back to few-clouds / "PARTLY CLOUDY" like the other ports.
wmo_lookup: PROCEDURE
    wm_icon = 1
    wm_txt = 2
    #mp = VARPTR wmo_map(0)
wm_scan:
    #tmp = PEEK(#mp)
    IF #tmp = 255 THEN RETURN
    IF #tmp = #p_val THEN wm_icon = PEEK(#mp + 1) : wm_txt = PEEK(#mp + 2) : RETURN
    #mp = #mp + 3
    GOTO wm_scan
END

' post_fetch: derive display state from the fetched strings -- fold the
' ISO 'T', resolve icons/condition text, compass index, day flag, and the
' time-of-day color scheme.
post_fetch: PROCEDURE
    #tmp = PEEK(SC_TIME + 10) AND 255
    IF #tmp = 84 THEN POKE SC_TIME + 10, 32
    day_flag = 1
    #tmp = PEEK(SC_ISDAY) AND 255
    IF #tmp = 48 THEN day_flag = 0
    #p_i = SC_WCODE : GOSUB parse_u16
    GOSUB wmo_lookup
    icon_idx = wm_icon
    txt_idx = wm_txt
    FOR di = 0 TO 2
        #p_i = SC_DCODE + di * 4 : GOSUB parse_u16
        GOSUB wmo_lookup
        POKE SC_FCI + di, wm_icon
    NEXT di
    #p_i = SC_WDIR : GOSUB parse_u16
    wc_idx = (#p_val % 360) / 45
    GOSUB apply_scheme
END

' --- Boot and main loop -----------------------------------------------------

wx_start:
    MODE 0, STACK_BLACK, STACK_BLACK, STACK_BLACK, STACK_BLACK
    BORDER STACK_BLACK
    WAIT
    CLS
    GOSUB icon_hide
    PRINT AT screenpos(2, 3) COLOR CS_YELLOW, "FUJINET WEATHER"
    PRINT AT screenpos(0, 5) COLOR CS_WHITE, "WAITING FOR FUJINET"
    GOSUB fn_wait_mailbox
    IF fn_ok = 1 THEN GOTO wx_locate
    PRINT AT screenpos(0, 7) COLOR CS_RED, "FUJINET NOT FOUND"
    PRINT AT screenpos(0, 8) COLOR CS_WHITE, "ANY KEY RETRIES"
wx_retry_wait:
    WAIT
    GOSUB in_poll
    IF in_btn = 1 THEN GOTO wx_start
    IF in_key <> KEYPAD_NONE THEN GOTO wx_start
    IF in_disc <> 0 THEN GOTO wx_start
    GOTO wx_retry_wait

wx_locate:
    PRINT AT screenpos(0, 7) COLOR CS_WHITE, "LOCATING...        "
    GOSUB fetch_location
    IF fetch_ok = 1 THEN GOTO wx_first
    PRINT AT screenpos(0, 7) COLOR CS_RED, "LOCATION FAILED    "
    PRINT AT screenpos(0, 8) COLOR CS_WHITE, "ANY KEY RETRIES"
wx_loc_wait:
    WAIT
    GOSUB in_poll
    IF in_btn = 1 THEN GOTO wx_locate
    IF in_key <> KEYPAD_NONE THEN GOTO wx_locate
    IF in_disc <> 0 THEN GOTO wx_locate
    GOTO wx_loc_wait

wx_first:
    unit_imp = 1
wx_first_fetch:
    PRINT AT screenpos(0, 7) COLOR CS_WHITE, "FETCHING WEATHER..."
    GOSUB fetch_all
    IF fetch_ok = 1 THEN GOTO wx_today
    ' First fetch failed: auto-retry in ~5s, any key retries immediately.
    PRINT AT screenpos(0, 7) COLOR CS_RED, "FETCH FAILED       "
    FOR #t = 1 TO 300
        WAIT
        GOSUB in_poll
        IF in_btn = 1 THEN EXIT FOR
        IF in_key <> KEYPAD_NONE THEN EXIT FOR
    NEXT #t
    GOTO wx_first_fetch

wx_today:
    GOSUB draw_today

' Auto-refresh countdown: 10 blocks of 60s = 10 minutes, counted WAITs
' (FRAME wraps at 65535, and 10 minutes of frames doesn't fit a single
' 16-bit FOR anyway). After a failed refresh, one short ~15s block
' instead so stale data doesn't linger a whole cycle.
today_loop:
    wm_max = 9
    IF fetch_ok = 0 THEN wm_max = 0
    FOR wmn = 0 TO wm_max
        IF NTSC THEN #dtot = 3600 ELSE #dtot = 3000
        IF fetch_ok = 0 THEN #dtot = 900
        FOR #t = 1 TO #dtot
            WAIT
            GOSUB in_poll
            IF in_key = 2 THEN GOTO wx_forecast
            IF in_disc = DISC_RIGHT THEN GOTO wx_forecast
            IF in_key = 9 THEN unit_imp = 1 - unit_imp : GOTO today_refetch
            IF in_key = 0 THEN GOTO today_refetch
            IF in_btn = 1 THEN GOTO today_refetch
        NEXT #t
    NEXT wmn
today_refetch:
    st_row = ST_ROW_TODAY : st_msg = 1 : GOSUB draw_status
    GOSUB fetch_all
    IF fetch_ok = 1 THEN
        GOSUB draw_today
    ELSE
        st_msg = 2 : GOSUB draw_status
    END IF
    GOTO today_loop

wx_forecast:
    GOSUB draw_forecast
fc_loop:
    WAIT
    GOSUB in_poll
    IF in_key = 1 THEN GOTO wx_today
    IF in_disc = DISC_LEFT THEN GOTO wx_today
    IF in_key = 9 THEN unit_imp = 1 - unit_imp : GOTO fc_refetch
    IF in_key = 0 THEN GOTO fc_refetch
    IF in_btn = 1 THEN GOTO fc_refetch
    GOTO fc_loop
fc_refetch:
    st_row = ST_ROW_FORECAST : st_msg = 1 : GOSUB draw_status
    GOSUB fetch_all
    IF fetch_ok = 1 THEN
        GOSUB draw_forecast
    ELSE
        st_msg = 2 : GOSUB draw_status
    END IF
    GOTO fc_loop

    ' The default $5000-$6FFF segment cannot hold everything, and letting
    ' the compiler auto-continue into $7000 produces a cart that fails
    ' EXEC's boot detection (the news client documents the same move).
    ' Park the display layer and all data in the $C100-$FFFF range.
    ASM ORG $D000

' --- Color schemes ----------------------------------------------------------

' apply_scheme: pick the time-of-day scheme from the fetched local hour
' (SC_TIME chars 11-12; timezone=auto makes it local) -- morning 5-11,
' afternoon 12-16, evening 17-20, night 21-4 -- with open-meteo's is_day
' overriding to night so polar/seasonal edge cases go dark. Sets the
' per-role colors; wx_mode applies the matching background/border.
apply_scheme: PROCEDURE
    wx_hour = 12
    #tmp = PEEK(SC_TIME + 11) AND 255
    IF (#tmp >= 48) AND (#tmp <= 57) THEN
        wx_hour = (#tmp - 48) * 10
        #tmp = PEEK(SC_TIME + 12) AND 255
        wx_hour = wx_hour + #tmp - 48
    END IF
    scheme = 0
    IF (wx_hour >= 5) AND (wx_hour <= 11) THEN scheme = 1
    IF (wx_hour >= 12) AND (wx_hour <= 16) THEN scheme = 2
    IF (wx_hour >= 17) AND (wx_hour <= 20) THEN scheme = 3
    IF day_flag = 0 THEN scheme = 0
    IF scheme = 0 THEN #col_hdr = CS_LIGHTBLUE : #col_lbl = CS_YELLOW : #col_val = CS_WHITE : #col_temp = CS_WHITE : #col_lo = CS_LIGHTBLUE : #rain_col = SPR_LIGHTBLUE
    IF scheme = 1 THEN #col_hdr = CS_BLUE : #col_lbl = CS_BLACK : #col_val = CS_WHITE : #col_temp = CS_RED : #col_lo = CS_BLUE : #rain_col = SPR_BLUE
    IF scheme = 2 THEN #col_hdr = CS_BLUE : #col_lbl = CS_BLACK : #col_val = CS_WHITE : #col_temp = CS_RED : #col_lo = CS_BLUE : #rain_col = SPR_BLUE
    IF scheme = 3 THEN #col_hdr = CS_WHITE : #col_lbl = CS_BLACK : #col_val = CS_WHITE : #col_temp = CS_BLUE : #col_lo = CS_BLUE : #rain_col = SPR_BLUE
    ' Forecast weekday colors: three distinct hues, each picked against
    ' the scheme's background (black / cyan / light blue / orange).
    IF scheme = 0 THEN #day_col(0) = CS_YELLOW : #day_col(1) = CS_WHITE : #day_col(2) = CS_CYAN
    IF scheme = 1 THEN #day_col(0) = CS_BLUE : #day_col(1) = CS_RED : #day_col(2) = CS_BLACK
    IF scheme = 2 THEN #day_col(0) = CS_BLUE : #day_col(1) = CS_RED : #day_col(2) = CS_BLACK
    IF scheme = 3 THEN #day_col(0) = CS_BLUE : #day_col(1) = CS_BLACK : #day_col(2) = CS_WHITE
END

' wx_mode: apply the scheme's background + border and clear the screen.
' MODE latches at the next vblank, so MODE : BORDER : WAIT : CLS in that
' exact order, every time (the news client's rule). One flat background
' per screen -- no color-stack advance bits anywhere, so draw order never
' matters.
wx_mode: PROCEDURE
    IF scheme = 0 THEN MODE 0, STACK_BLACK, STACK_BLACK, STACK_BLACK, STACK_BLACK : BORDER STACK_GREY
    IF scheme = 1 THEN MODE 0, STACK_CYAN, STACK_CYAN, STACK_CYAN, STACK_CYAN : BORDER STACK_BLUE
    IF scheme = 2 THEN MODE 0, STACK_LIGHTBLUE, STACK_LIGHTBLUE, STACK_LIGHTBLUE, STACK_LIGHTBLUE : BORDER STACK_CYAN
    IF scheme = 3 THEN MODE 0, STACK_ORANGE, STACK_ORANGE, STACK_ORANGE, STACK_ORANGE : BORDER STACK_BROWN
    WAIT
    CLS
END

' draw_status: the transient fetch state on st_row (7 today, 10
' forecast): 0 clears it, 1 "FETCHING...", 2 "FETCH FAILED".
draw_status: PROCEDURE
    s_row = st_row
    GOSUB scr_row_clear
    IF st_msg = 1 THEN PRINT AT (st_row * 20 + 4) COLOR #col_val, "FETCHING..."
    IF st_msg = 2 THEN PRINT AT (st_row * 20 + 4) COLOR CS_RED, "FETCH FAILED"
END

' --- String composition (SC_STR) --------------------------------------------

' compose_city: SC_STR = city (clamped to 16 chars) + ", " + country code.
compose_city: PROCEDURE
    #sa_dst = SC_STR
    cc_i = 0
cw_copy:
    #tmp = PEEK(SC_CITY + cc_i) AND 255
    IF (#tmp <> 0) AND (cc_i < 16) THEN POKE #sa_dst, #tmp : #sa_dst = #sa_dst + 1 : cc_i = cc_i + 1 : GOTO cw_copy
    POKE #sa_dst, 44
    POKE #sa_dst + 1, 32
    #sa_dst = #sa_dst + 2
    #sa_src = SC_CC
    GOSUB sa_append
END

' compose_temp: SC_STR = string at #sa_src + '*' degree mark, plus the
' F/C unit letter when tp_unit = 1.
compose_temp: PROCEDURE
    #sa_dst = SC_STR
    GOSUB sa_append
    POKE #sa_dst, 42
    #sa_dst = #sa_dst + 1
    IF tp_unit = 1 THEN
        IF unit_imp = 1 THEN
            POKE #sa_dst, 70
        ELSE
            POKE #sa_dst, 67
        END IF
        #sa_dst = #sa_dst + 1
    END IF
    POKE #sa_dst, 0
END

' compose_pct: SC_STR = humidity + '%'.
compose_pct: PROCEDURE
    #sa_dst = SC_STR
    #sa_src = SC_HUM
    GOSUB sa_append
    POKE #sa_dst, 37
    POKE #sa_dst + 1, 0
END

' compose_wind: SC_STR = speed + "MPH"/"KMH" + ' ' + compass point, e.g.
' "12.5MPH NW" (worst "123.4KMH NW" = 11 chars, field is 15).
compose_wind: PROCEDURE
    #sa_dst = SC_STR
    #sa_src = SC_WSPD
    GOSUB sa_append
    IF unit_imp = 1 THEN #sa_src = VARPTR lit_mph(0) ELSE #sa_src = VARPTR lit_kmh(0)
    GOSUB sa_append
    POKE #sa_dst, 32
    #sa_dst = #sa_dst + 1
    #tmp = PEEK(VARPTR lit_compass(0) + wc_idx * 2)
    POKE #sa_dst, #tmp
    #sa_dst = #sa_dst + 1
    #tmp = PEEK(VARPTR lit_compass(0) + wc_idx * 2 + 1)
    IF #tmp <> 32 THEN POKE #sa_dst, #tmp : #sa_dst = #sa_dst + 1
    POKE #sa_dst, 0
END

' compose_fc_temp: SC_STR = hl_ch ('H'/'L') + ' ' + the integer part of
' the temperature at #td_src (truncated at the '.') + '*' -- "H 78*",
' worst "H -12*" = 6 chars, the forecast column width.
compose_fc_temp: PROCEDURE
    POKE SC_STR, hl_ch
    POKE SC_STR + 1, 32
    #sa_dst = SC_STR + 2
ft_copy:
    #tmp = PEEK(#td_src) AND 255
    IF (#tmp <> 0) AND (#tmp <> 46) THEN POKE #sa_dst, #tmp : #sa_dst = #sa_dst + 1 : #td_src = #td_src + 1 : GOTO ft_copy
    POKE #sa_dst, 42
    POKE #sa_dst + 1, 0
END

' day_of_week: "YYYY-MM-DD" at #dt_src -> dw_idx 0-6 (0 = Sunday), via
' Zeller's congruence (cf. the CoCo port's dayOfWeek). Every term is
' non-negative and the sum stays under 300, so IntyBASIC's unsigned
' 16-bit arithmetic is safe throughout.
day_of_week: PROCEDURE
    #zy = 0
    FOR zi = 0 TO 3
        #tmp = PEEK(#dt_src + zi) AND 255
        #zy = #zy * 10 + #tmp - 48
    NEXT zi
    #tmp = PEEK(#dt_src + 5) AND 255
    zm = (#tmp - 48) * 10
    #tmp = PEEK(#dt_src + 6) AND 255
    zm = zm + #tmp - 48
    #tmp = PEEK(#dt_src + 8) AND 255
    zd = (#tmp - 48) * 10
    #tmp = PEEK(#dt_src + 9) AND 255
    zd = zd + #tmp - 48
    IF zm < 3 THEN zm = zm + 12 : #zy = #zy - 1
    zk = #zy % 100
    zj = #zy / 100
    #tmp = zd + (13 * (zm + 1)) / 5 + zk + zk / 4 + zj / 4 + 5 * zj
    dw_idx = (#tmp + 6) % 7
END

' --- Icons ------------------------------------------------------------------

' icon_hide: all 8 MOBs off (leaving the today screen, and boot).
icon_hide: PROCEDURE
    FOR lay = 0 TO 7
        SPRITE lay, 0, 0, 0
    NEXT lay
END

' icon_show_today: the 32x32 layered icon at rows 2-5, cols 0-3. Each
' recipe layer is one 16x16 pattern = 4 GRAM cards (two even-aligned
' 8x16 pairs, as DOUBLEY requires) shown as two MOBs, doubled in both
' axes. Front layer first = lowest MOB numbers = highest STIC priority,
' matching the Adam compositing. Worst case (thunderstorm) is 4 layers =
' 8 MOBs + 16 GRAM cards, exactly the hardware budget. Color codes: 0
' sun (night: moon pattern, white), 1 white, 2 grey, 3 the scheme's rain
' color, 4 yellow. Cards land via one 4-card DEFINE per layer, WAIT
' after each (one DEFINE per frame).
icon_show_today: PROCEDURE
    #rp = VARPTR icon_recipe(icon_idx * 9)
    nlay = PEEK(#rp)
    FOR lay = 0 TO 3
        IF lay >= nlay THEN
            SPRITE lay * 2, 0, 0, 0
            SPRITE lay * 2 + 1, 0, 0, 0
        ELSE
            pat = PEEK(#rp + 1 + lay * 2)
            ccode = PEEK(#rp + 2 + lay * 2)
            #lcol = SPR_WHITE
            IF ccode = 0 THEN
                IF day_flag = 1 THEN
                    #lcol = SPR_YELLOW
                ELSE
                    pat = PAT_MOON
                END IF
            END IF
            IF ccode = 2 THEN #lcol = SPR_GREY
            IF ccode = 3 THEN #lcol = #rain_col
            IF ccode = 4 THEN #lcol = SPR_YELLOW
            DEFINE lay * 4, 4, VARPTR mob_layers(pat * 16)
            WAIT
            SPRITE lay * 2, 8 + VISIBLE + ZOOMX2, 24 + DOUBLEY + ZOOMY2, SPR00 + lay * 32 + #lcol
            SPRITE lay * 2 + 1, 24 + VISIBLE + ZOOMX2, 24 + DOUBLEY + ZOOMY2, SPR00 + lay * 32 + 16 + #lcol
        END IF
    NEXT lay
END

' --- Screens ----------------------------------------------------------------

' draw_today: full redraw of the main screen (scheme colors included).
draw_today: PROCEDURE
    GOSUB wx_mode
    GOSUB compose_city
    s_row = 0 : s_col = 0 : s_max = 20 : s_col_color = #col_hdr : #s_src = SC_STR
    GOSUB scr_puts
    s_row = 1 : s_max = 16 : #s_src = SC_TIME
    GOSUB scr_puts
    #sa_src = SC_TEMP : tp_unit = 1
    GOSUB compose_temp
    s_row = 3 : s_col = 7 : s_max = 8 : s_col_color = #col_temp : #s_src = SC_STR
    GOSUB scr_puts
    PRINT AT screenpos(7, 4) COLOR #col_lbl, "FEELS"
    #sa_src = SC_FEELS : tp_unit = 0
    GOSUB compose_temp
    s_row = 4 : s_col = 13 : s_max = 7 : s_col_color = #col_val : #s_src = SC_STR
    GOSUB scr_puts
    ' Condition text, centered.
    #fn_src = VARPTR lit_cond(0) + txt_idx * 17
    ls_max = 16
    GOSUB fn_strlen
    s_row = 6 : s_col = (20 - fn_len) / 2 : s_max = fn_len : s_col_color = #col_temp : #s_src = #fn_src
    GOSUB scr_puts
    PRINT AT screenpos(0, 8) COLOR #col_lbl, "HUMIDITY"
    GOSUB compose_pct
    s_row = 8 : s_col = 9 : s_max = 5 : s_col_color = #col_val : #s_src = SC_STR
    GOSUB scr_puts
    PRINT AT screenpos(0, 9) COLOR #col_lbl, "WIND"
    GOSUB compose_wind
    s_row = 9 : s_col = 5 : s_max = 15 : s_col_color = #col_val : #s_src = SC_STR
    GOSUB scr_puts
    PRINT AT screenpos(0, 10) COLOR #col_lbl, "HI"
    #sa_src = SC_TMAX0 : tp_unit = 0
    GOSUB compose_temp
    s_row = 10 : s_col = 3 : s_max = 6 : s_col_color = #col_val : #s_src = SC_STR
    GOSUB scr_puts
    PRINT AT screenpos(10, 10) COLOR #col_lbl, "LO"
    #sa_src = SC_TMIN0 : tp_unit = 0
    GOSUB compose_temp
    s_row = 10 : s_col = 13 : s_max = 6 : s_col_color = #col_val : #s_src = SC_STR
    GOSUB scr_puts
    PRINT AT screenpos(0, 11) COLOR #col_lbl, "2:FCST 9:C/F 0:RFRSH"
    GOSUB icon_show_today
END

' draw_forecast: three 6-column day panels at columns 0/7/14 -- weekday,
' 2x2-card icon, high, low, MM-DD -- for daily indices 1-3 (tomorrow
' plus two).
draw_forecast: PROCEDURE
    GOSUB icon_hide
    GOSUB wx_mode
    PRINT AT screenpos(3, 0) COLOR #col_hdr, "3 DAY FORECAST"
    FOR fd = 0 TO 2
        fcol = fd * 7
        #dt_src = SC_DDATE + fd * 12
        GOSUB day_of_week
        s_row = 1 : s_col = fcol + 1 : s_max = 3 : s_col_color = #day_col(fd)
        #s_src = VARPTR lit_days(0) + dw_idx * 3
        GOSUB scr_puts
        hl_ch = 72
        #td_src = SC_DMAX + fd * 8
        GOSUB compose_fc_temp
        s_row = 5 : s_col = fcol : s_max = 6 : s_col_color = CS_RED : #s_src = SC_STR
        GOSUB scr_puts
        hl_ch = 76
        #td_src = SC_DMIN + fd * 8
        GOSUB compose_fc_temp
        s_row = 6 : s_col = fcol : s_max = 6 : s_col_color = #col_lo : #s_src = SC_STR
        GOSUB scr_puts
        s_row = 7 : s_col = fcol : s_max = 5 : s_col_color = #col_val : #s_src = SC_DDATE + fd * 12 + 5
        GOSUB scr_puts
    NEXT fd
    ' Icons: 4 GRAM cards per day (cards 0-11), then the 2x2 BACKTAB
    ' block at rows 2-3 in the flattened icon's color.
    FOR fd = 0 TO 2
        #tmp = PEEK(SC_FCI + fd) AND 255
        DEFINE fd * 4, 4, VARPTR icon_merged(#tmp * 16)
        WAIT
        #lcol = PEEK(VARPTR fc_icon_col(0) + #tmp)
        fcol = fd * 7 + 2
        #BACKTAB(2 * 20 + fcol) = $0800 + (fd * 4) * 8 + #lcol
        #BACKTAB(2 * 20 + fcol + 1) = $0800 + (fd * 4 + 1) * 8 + #lcol
        #BACKTAB(3 * 20 + fcol) = $0800 + (fd * 4 + 2) * 8 + #lcol
        #BACKTAB(3 * 20 + fcol + 1) = $0800 + (fd * 4 + 3) * 8 + #lcol
    NEXT fd
    PRINT AT screenpos(0, 11) COLOR #col_lbl, "1:NOW 9:C/F 0:RFRSH"
END

    INCLUDE "icons.bas"

' --- ROM literals -----------------------------------------------------------
' Raw ASCII bytes, NUL-terminated: DATA "strings" store GROM card codes,
' not ASCII, and the wire (URLs, query paths) and the PEEK-driven
' composers need true ASCII. Generated from the quoted strings in the
' comments. Worst-case URL byte counts (12-char lat + lon, imperial):
'   current A: 50+12+11+12+78+48 = 211   current B: 195   daily: 220
' -- all under the 256-byte FN_TX window.
    ' "N:http://ip-api.com/json/?fields=status,city,countryCode,lon,lat" (64 bytes)
lit_ip:
	DATA 78,58,104,116,116,112,58,47,47,105,112,45,97,112
	DATA 105,46,99,111,109,47,106,115,111,110,47,63,102,105
	DATA 101,108,100,115,61,115,116,97,116,117,115,44,99,105
	DATA 116,121,44,99,111,117,110,116,114,121,67,111,100,101
	DATA 44,108,111,110,44,108,97,116,0
    ' "N:https://api.open-meteo.com/v1/forecast?latitude=" (50 bytes)
lit_om_head:
	DATA 78,58,104,116,116,112,115,58,47,47,97,112,105,46
	DATA 111,112,101,110,45,109,101,116,101,111,46,99,111,109
	DATA 47,118,49,47,102,111,114,101,99,97,115,116,63,108
	DATA 97,116,105,116,117,100,101,61,0
    ' "&longitude=" (11 bytes)
lit_lon:
	DATA 38,108,111,110,103,105,116,117,100,101,61,0
    ' "&timezone=auto&current=temperature_2m,apparent_temperature,weather_code,is_day" (78 bytes)
lit_cur_a:
	DATA 38,116,105,109,101,122,111,110,101,61,97,117,116,111
	DATA 38,99,117,114,114,101,110,116,61,116,101,109,112,101
	DATA 114,97,116,117,114,101,95,50,109,44,97,112,112,97
	DATA 114,101,110,116,95,116,101,109,112,101,114,97,116,117
	DATA 114,101,44,119,101,97,116,104,101,114,95,99,111,100
	DATA 101,44,105,115,95,100,97,121,0
    ' "&current=relative_humidity_2m,wind_speed_10m,wind_direction_10m" (63 bytes)
lit_cur_b:
	DATA 38,99,117,114,114,101,110,116,61,114,101,108,97,116
	DATA 105,118,101,95,104,117,109,105,100,105,116,121,95,50
	DATA 109,44,119,105,110,100,95,115,112,101,101,100,95,49
	DATA 48,109,44,119,105,110,100,95,100,105,114,101,99,116
	DATA 105,111,110,95,49,48,109,0
    ' "&timezone=auto&forecast_days=4&daily=weather_code,temperature_2m_max,temperature_2m_min" (87 bytes)
lit_daily:
	DATA 38,116,105,109,101,122,111,110,101,61,97,117,116,111
	DATA 38,102,111,114,101,99,97,115,116,95,100,97,121,115
	DATA 61,52,38,100,97,105,108,121,61,119,101,97,116,104
	DATA 101,114,95,99,111,100,101,44,116,101,109,112,101,114
	DATA 97,116,117,114,101,95,50,109,95,109,97,120,44,116
	DATA 101,109,112,101,114,97,116,117,114,101,95,50,109,95
	DATA 109,105,110,0
    ' "&temperature_unit=fahrenheit" (28 bytes)
lit_unit_f:
	DATA 38,116,101,109,112,101,114,97,116,117,114,101,95,117
	DATA 110,105,116,61,102,97,104,114,101,110,104,101,105,116
	DATA 0
    ' "&wind_speed_unit=mph" (20 bytes)
lit_unit_w:
	DATA 38,119,105,110,100,95,115,112,101,101,100,95,117,110
	DATA 105,116,61,109,112,104,0
    ' "/status" (7 bytes)
lit_q_status:
	DATA 47,115,116,97,116,117,115,0
    ' "/city" (5 bytes)
lit_q_city:
	DATA 47,99,105,116,121,0
    ' "/countryCode" (12 bytes)
lit_q_cc:
	DATA 47,99,111,117,110,116,114,121,67,111,100,101,0
    ' "/lat" (4 bytes)
lit_q_lat:
	DATA 47,108,97,116,0
    ' "/lon" (4 bytes)
lit_q_lon:
	DATA 47,108,111,110,0
    ' "/current/time" (13 bytes)
lit_q_time:
	DATA 47,99,117,114,114,101,110,116,47,116,105,109,101,0
    ' "/current/temperature_2m" (23 bytes)
lit_q_temp:
	DATA 47,99,117,114,114,101,110,116,47,116,101,109,112,101
	DATA 114,97,116,117,114,101,95,50,109,0
    ' "/current/apparent_temperature" (29 bytes)
lit_q_feels:
	DATA 47,99,117,114,114,101,110,116,47,97,112,112,97,114
	DATA 101,110,116,95,116,101,109,112,101,114,97,116,117,114
	DATA 101,0
    ' "/current/weather_code" (21 bytes)
lit_q_wcode:
	DATA 47,99,117,114,114,101,110,116,47,119,101,97,116,104
	DATA 101,114,95,99,111,100,101,0
    ' "/current/is_day" (15 bytes)
lit_q_isday:
	DATA 47,99,117,114,114,101,110,116,47,105,115,95,100,97
	DATA 121,0
    ' "/current/relative_humidity_2m" (29 bytes)
lit_q_hum:
	DATA 47,99,117,114,114,101,110,116,47,114,101,108,97,116
	DATA 105,118,101,95,104,117,109,105,100,105,116,121,95,50
	DATA 109,0
    ' "/current/wind_speed_10m" (23 bytes)
lit_q_wspd:
	DATA 47,99,117,114,114,101,110,116,47,119,105,110,100,95
	DATA 115,112,101,101,100,95,49,48,109,0
    ' "/current/wind_direction_10m" (27 bytes)
lit_q_wdir:
	DATA 47,99,117,114,114,101,110,116,47,119,105,110,100,95
	DATA 100,105,114,101,99,116,105,111,110,95,49,48,109,0
    ' "/daily/time/" (12 bytes)
lit_q_dtime:
	DATA 47,100,97,105,108,121,47,116,105,109,101,47,0
    ' "/daily/weather_code/" (20 bytes)
lit_q_dcode:
	DATA 47,100,97,105,108,121,47,119,101,97,116,104,101,114
	DATA 95,99,111,100,101,47,0
    ' "/daily/temperature_2m_max/" (26 bytes)
lit_q_dmax:
	DATA 47,100,97,105,108,121,47,116,101,109,112,101,114,97
	DATA 116,117,114,101,95,50,109,95,109,97,120,47,0
    ' "/daily/temperature_2m_min/" (26 bytes)
lit_q_dmin:
	DATA 47,100,97,105,108,121,47,116,101,109,112,101,114,97
	DATA 116,117,114,101,95,50,109,95,109,105,110,47,0
    ' "MPH" (3 bytes)
lit_mph:
	DATA 77,80,72,0
    ' "KMH" (3 bytes)
lit_kmh:
	DATA 75,77,72,0
    ' Condition text, stride 17, NUL-padded, indexed by wmo_map txt.
lit_cond:
	DATA 67,76,69,65,82,32,83,75,89,0,0,0,0,0,0,0,0  ' 0 CLEAR SKY
	DATA 77,65,73,78,76,89,32,67,76,69,65,82,0,0,0,0,0  ' 1 MAINLY CLEAR
	DATA 80,65,82,84,76,89,32,67,76,79,85,68,89,0,0,0,0  ' 2 PARTLY CLOUDY
	DATA 79,86,69,82,67,65,83,84,0,0,0,0,0,0,0,0,0  ' 3 OVERCAST
	DATA 70,79,71,0,0,0,0,0,0,0,0,0,0,0,0,0,0  ' 4 FOG
	DATA 82,73,77,69,32,70,79,71,0,0,0,0,0,0,0,0,0  ' 5 RIME FOG
	DATA 76,73,71,72,84,32,68,82,73,90,90,76,69,0,0,0,0  ' 6 LIGHT DRIZZLE
	DATA 68,82,73,90,90,76,69,0,0,0,0,0,0,0,0,0,0  ' 7 DRIZZLE
	DATA 68,69,78,83,69,32,68,82,73,90,90,76,69,0,0,0,0  ' 8 DENSE DRIZZLE
	DATA 70,82,69,69,90,73,78,71,32,68,82,73,90,90,76,69,0  ' 9 FREEZING DRIZZLE
	DATA 76,73,71,72,84,32,82,65,73,78,0,0,0,0,0,0,0  ' 10 LIGHT RAIN
	DATA 82,65,73,78,0,0,0,0,0,0,0,0,0,0,0,0,0  ' 11 RAIN
	DATA 72,69,65,86,89,32,82,65,73,78,0,0,0,0,0,0,0  ' 12 HEAVY RAIN
	DATA 70,82,69,69,90,73,78,71,32,82,65,73,78,0,0,0,0  ' 13 FREEZING RAIN
	DATA 76,73,71,72,84,32,83,78,79,87,0,0,0,0,0,0,0  ' 14 LIGHT SNOW
	DATA 83,78,79,87,0,0,0,0,0,0,0,0,0,0,0,0,0  ' 15 SNOW
	DATA 72,69,65,86,89,32,83,78,79,87,0,0,0,0,0,0,0  ' 16 HEAVY SNOW
	DATA 83,78,79,87,32,71,82,65,73,78,83,0,0,0,0,0,0  ' 17 SNOW GRAINS
	DATA 82,65,73,78,32,83,72,79,87,69,82,83,0,0,0,0,0  ' 18 RAIN SHOWERS
	DATA 72,69,65,86,89,32,83,72,79,87,69,82,83,0,0,0,0  ' 19 HEAVY SHOWERS
	DATA 83,78,79,87,32,83,72,79,87,69,82,83,0,0,0,0,0  ' 20 SNOW SHOWERS
	DATA 84,72,85,78,68,69,82,83,84,79,82,77,0,0,0,0,0  ' 21 THUNDERSTORM
	DATA 84,45,83,84,79,82,77,32,87,47,32,72,65,73,76,0,0  ' 22 T-STORM W/ HAIL
    ' WMO code -> (icon, condition text) triplets, 255-terminated.
wmo_map:
	DATA 0,0,0,1,1,1,2,2,2,3,3,3,45,8,4
	DATA 48,8,5,51,9,6,53,9,7,55,9,8,56,10,9
	DATA 57,10,9,61,5,10,63,5,11,65,5,12,66,11,13
	DATA 67,11,13,71,7,14,73,7,15,75,7,16,77,12,17
	DATA 80,4,18,81,4,18,82,4,19,85,13,20,86,13,20
	DATA 95,6,21,96,14,22,99,14,22,255
    ' 8-point compass, stride 2 (space-padded).
lit_compass:
	DATA 78,32,78,69,69,32,83,69,83,32,83,87,87,32,78,87
    ' Weekday names, stride 3, index 0 = Sunday.
lit_days:
	DATA 83,85,78,77,79,78,84,85,69,87,69,68,84,72,85,70,82,73,83,65,84
