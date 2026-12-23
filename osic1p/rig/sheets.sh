#!/usr/bin/env bash
# sheets.sh [OUT] -- the screens as contact sheets, for a look over them:
# osic1p/rig/sheet.steps in all four of CONFIG's screens (PREFS 0-3, at
# once: each rig has its own network), against fakeom, tiled 5 x 3 into
# OUT/screens-{24,48}-{colour,mono}.png, beside the pictures' own sheets
# (osic1p/tools/mkicons_osi.py's). OUT defaults to build/osic1p/checkpoint.
# Builds build/osic1p/fake.65d (WX_DEFS=-DWX_FAKE) first.
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
REPO=$(cd "$HERE/../.." && pwd)
OUT=$(realpath -m "${1:-$REPO/build/osic1p/checkpoint}")
cd "$REPO"
WX_DEFS=-DWX_FAKE osic1p/tools/build.sh fake
python3 osic1p/tools/mkart_osi.py > /dev/null
mkdir -p "$OUT"
cp build/osic1p/art/big-24-colour.png build/osic1p/art/big-48-colour.png "$OUT/"
for p in 0 1 2 3; do
    DISK=build/osic1p/fake.65d PREFS=$p SECS=400 "$HERE/rig.sh" "$OUT/run$p" "$HERE/sheet.steps" \
        > "$OUT/run$p.log" 2>&1 &
done
wait
names=(24-mono 48-mono 24-colour 48-colour)
for p in 0 1 2 3; do
    echo "PREFS $p: $(grep -E '^(PASS|FAIL)' "$OUT/run$p/stdout.txt" | tr '\n' ' ')"
    (cd "$OUT/run$p" && magick montage now1.png now2.png now3.png now4.png now5.png now6.png \
        now7.png now8.png now9.png days1.png days2.png ask.png zurich.png llanfair.png metric.png \
        -tile 5x3 -geometry 384x288+6+6 -background '#404040' "$OUT/screens-${names[$p]}.png")
done
