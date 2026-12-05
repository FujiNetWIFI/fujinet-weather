#!/bin/sh
# run.sh -- build (if needed) and launch the FujiNet weather client in the
# FujiNet-patched jzIntv, connected to a fujinet-firmware instance over BoIP.
#
# Override any of these on the command line, e.g.:
#   JZINTV=/path/to/jzintv FUJINET_TARGET=localhost:9995 ./run.sh
#   ./run.sh --fujinet-debug        # extra flags are passed straight to jzintv

set -e

cd "$(dirname "$0")"
SDL_AUDIODRIVER=pulseaudio
JZINTV_DIR=${JZINTV_DIR:-$HOME/Workspace/jzintv-20200712-src}
JZINTV=${JZINTV:-$JZINTV_DIR/bin/jzintv}
EXEC_BIN=${EXEC_BIN:-$JZINTV_DIR/rom/exec.bin}
GROM_BIN=${GROM_BIN:-$JZINTV_DIR/rom/grom.bin}
FUJINET_TARGET=${FUJINET_TARGET:-localhost:9995}

if [ ! -x "$JZINTV" ]; then
    echo "jzIntv not found or not executable at: $JZINTV" >&2
    echo "Set JZINTV_DIR or JZINTV to point at your FujiNet-patched jzIntv build." >&2
    exit 1
fi
if [ ! -f "$EXEC_BIN" ] || [ ! -f "$GROM_BIN" ]; then
    echo "Missing EXEC/GROM BIOS images:" >&2
    echo "  EXEC_BIN=$EXEC_BIN" >&2
    echo "  GROM_BIN=$GROM_BIN" >&2
    exit 1
fi

# Rebuild only if the ROM is missing or a source file changed since it was
# last built.
if [ ! -f weather.rom ] || [ -n "$(find . -maxdepth 1 -name '*.bas' -newer weather.rom)" ]; then
    echo "Building weather.rom..."
    make
fi

echo "Launching jzIntv against FujiNet at $FUJINET_TARGET ..."
exec "$JZINTV" \
    -z 4 \
    -e "$EXEC_BIN" \
    -g "$GROM_BIN" \
    --fujinet="$FUJINET_TARGET" \
    "$@" \
    weather.rom
