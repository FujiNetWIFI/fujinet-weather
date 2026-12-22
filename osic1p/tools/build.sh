#!/usr/bin/env bash
# build.sh [NAME] -- Weather's Challenger 1P disk: both layouts of the
# program and the boot track, build/osic1p/NAME.65d (default weather, which
# is also copied to r2r/osic1p/weather.65d).
#
# The layouts are separate programs of one source (OSI_LAYOUT), each built
# from scratch (build/osic1p/w24.bin, w48.bin); boot.s picks one at boot
# from the layout CONFIG saved on the card. Each layout's map goes beside
# the disk (NAME-24.map, NAME-48.map: osic1p/rig/rig.sh reads it). WX_DEFS
# goes to the compiler (-DWX_FAKE: the rig's fake servers, osic1p/rig/
# fakeom.py). FNLIB_OSI is the fujinet-lib with the osic1p target
# (default ~/Workspace/fnlib-osic1p). Needs cc65 (cl65, ca65, ld65).
# (fujinet-rss-ticker's tools/osi/build.sh, after fujinet-fujiblast's.)
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
REPO=$(cd "$HERE/../.." && pwd)
NAME=${1:-weather}
FNLIB_OSI=${FNLIB_OSI:-$HOME/Workspace/fnlib-osic1p}
cd "$REPO"
mkdir -p build/osic1p
for layout in 24 48; do
    # The objects don't depend on OSI_LAYOUT: start each layout from nothing
    rm -rf build/osic1p/osic1p r2r/osic1p/weather.bin
    make FNLIB_OSI="$FNLIB_OSI" PLATFORMS=osic1p OSI_LAYOUT=$layout WX_DEFS="${WX_DEFS:-}" \
        osic1p > build/osic1p/make-$layout.log 2>&1 ||
        { tail -30 build/osic1p/make-$layout.log; exit 1; }
    cp r2r/osic1p/weather.bin build/osic1p/w$layout.bin
    cp build/weather-osic1p-$layout.map build/osic1p/$NAME-$layout.map
    awk -v l=$layout '$1 == "BSS" && $3 ~ /^[0-9A-F]+$/ { print "layout " l ": ends at $" $3 }' \
        build/weather-osic1p-$layout.map | head -1
done

ca65 -I osic1p/tools -o build/osic1p/boot.o osic1p/tools/boot.s
ld65 -C osic1p/tools/boot.cfg -S 0x0E00 -o build/osic1p/boot.bin build/osic1p/boot.o
python3 -I osic1p/tools/mkdisk.py build/osic1p/boot.bin build/osic1p/w24.bin \
    build/osic1p/w48.bin build/osic1p/$NAME.65d
# the plain build's disk is the release: r2r/osic1p/weather.65d (the last
# layout's program, left there by make, is half of it)
rm -f r2r/osic1p/weather.bin
[ "$NAME" = weather ] && [ -z "${WX_DEFS:-}" ] && cp build/osic1p/$NAME.65d r2r/osic1p/weather.65d
true
