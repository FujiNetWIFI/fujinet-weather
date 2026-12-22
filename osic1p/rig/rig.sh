#!/usr/bin/env bash
# rig.sh OUT STEPS [fakeom args...] -- Weather on the Challenger 1P with the
# FujiNet card, in FujiNet Go OSI's headless runner (osic1p/rig/mkprobe.py:
# the emulated C1P, the card and the in-process FujiNet, with steps to hold
# keys and read memory), against osic1p/rig/fakeom.py in a network
# namespace of their own, or the real servers (LIVE=1). In real time (the
# runner's pace). (fujinet-rss-ticker's emu/osic1p/rig.sh.)
#
# The runner boots CONFIG from the card, which mounts the disk from the SD
# folder (boot.inc); then STEPS, a steps file: "@/" in it is OUT/, "@sym@"
# a symbol's address (from the layout's map). Screenshots go to OUT as PNG.
#
# Env:
#   DISK    the disk (default build/osic1p/weather.65d: osic1p/tools/build.sh,
#           with WX_DEFS=-DWX_FAKE for fakeom, without for LIVE)
#   PREFS   CONFIG's saved screen: 0 24x24 (default), 1 48x12, 2 24x24 in
#           colour, 3 48x12 in colour (the 630 board is always there)
#   SECS    the run's limit (default 300)
#   LIVE    1: no namespace and no fakeom: the real network
#   NOSERVER 1: no fakeom (no server answers at all)
#   KEYS    a directory of appkey files to start with (SD/FujiNet)
#   OSI     the desktop's tree (default ~/Workspace/fujinet-go-osi-desktop,
#           built in build-gnome)
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
REPO=$(cd "$HERE/../.." && pwd)
OUT=$(realpath -m "${1:?usage: osic1p/rig/rig.sh OUT STEPS [fakeom args...]}")
STEPS=$(realpath "${2:?usage: osic1p/rig/rig.sh OUT STEPS [fakeom args...]}")
shift 2
DISK=$(realpath -m "${DISK:-$REPO/build/osic1p/weather.65d}")
OSI=${OSI:-$HOME/Workspace/fujinet-go-osi-desktop}
PREFS=${PREFS:-0}
SECS=${SECS:-300}
PROBE=$REPO/build/osirig/osiprobe
if [ ! -x "$PROBE" ] || [ "$HERE/mkprobe.py" -nt "$PROBE" ]; then
    mkdir -p "$(dirname "$PROBE")"
    python3 -I "$HERE/mkprobe.py" "$OSI" "$PROBE.tmp$$" && mv -f "$PROBE.tmp$$" "$PROBE"
fi
[ -f "$DISK" ] || { echo "rig.sh: no $DISK (osic1p/tools/build.sh)" >&2; exit 2; }
if grep -aq "127.0.0.1:8099" "$DISK"; then
    [ -z "${LIVE:-}" ] || { echo "rig.sh: $DISK reads fakeom, not the real servers" >&2; exit 2; }
else
    [ -n "${LIVE:-}" ] || { echo "rig.sh: $DISK reads the real servers (WX_DEFS=-DWX_FAKE, or LIVE=1)" >&2; exit 2; }
fi
LAYOUT=$(( PREFS % 2 ? 48 : 24 ))
MAP=${DISK%.65d}-$LAYOUT.map                    # (osic1p/tools/build.sh's)
[ -f "$MAP" ] || MAP=$REPO/build/weather-osic1p-$LAYOUT.map
rm -rf "$OUT"
mkdir -p "$OUT/data/fujinet/SD/FujiNet"
[ -n "${KEYS:-}" ] && cp -r "$KEYS"/. "$OUT/data/fujinet/SD/FujiNet/"
cp "$DISK" "$OUT/weather.65d"

{
    cat "$HERE/boot.inc"
    cat "$STEPS"
} | sed "s|@/|$OUT/|g" > "$OUT/steps.in"
python3 -I - "$MAP" "$OUT/steps.in" "$OUT/steps" <<'PY'
import re, sys
syms = {}
for line in open(sys.argv[1]):
    for name, addr in re.findall(r"(\S+)\s+([0-9A-F]{6})\s+[A-Z]+", line):
        syms[name] = int(addr, 16)
text = open(sys.argv[2]).read()
def sub(m):
    if m.group(1) not in syms:
        sys.exit("rig.sh: no symbol %s in the map" % m.group(1))
    return "%04X" % (syms[m.group(1)] + int(m.group(2) or 0))
open(sys.argv[3], "w").write(re.sub(r"@([A-Za-z_][A-Za-z0-9_]*)(?:\+(\d+))?@", sub, text))
PY

FNLIB=$OSI/tools/fujinet/work/out/libfujinet.so
TMO=$(( SECS + 120 ))
export OUT PROBE FNLIB PREFS TMO HERE NOSERVER
run() {
    if [ -z "${LIVE:-}" ]; then
        ip link set lo up
    fi
    if [ -z "${LIVE:-}" ] && [ -z "${NOSERVER:-}" ]; then
        python3 -I "$HERE/fakeom.py" --port 8099 --log "$OUT/fakeom.log" "$@" \
            > "$OUT/fakeom.out" 2>&1 &
        for i in $(seq 40); do ss -ltn | grep -q ":8099 " && break; sleep 0.25; done
    fi
    SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout -s KILL "$TMO" \
        "$PROBE" --data "$OUT/data" --fujinet-lib "$FNLIB" --set card_prefs="$PREFS" \
        --set enable_gamepad=0 --set enable_audio=0 --import "$OUT/weather.65d" \
        --steps "$OUT/steps" > "$OUT/stdout.txt" 2>&1 || true
    echo "exit" >> "$OUT/stdout.txt"
    kill -9 $(jobs -p) 2>/dev/null || true
}
export -f run
if [ -n "${LIVE:-}" ]; then
    bash -c 'run "$@"' run "$@"
else
    unshare -rn bash -c 'run "$@"' run "$@"
fi
for f in "$OUT"/*.ppm; do
    [ -e "$f" ] || continue
    magick "$f" -filter point -resize 768x576! "${f%.ppm}.png" && rm -f "$f"
done
grep -E "^(PASS|FAIL)" "$OUT/stdout.txt" | tail -n 5
