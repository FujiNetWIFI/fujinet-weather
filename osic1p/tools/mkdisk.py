#!/usr/bin/env python3
"""mkdisk.py -- Weather's .65d disk for the Challenger 1P (fujinet-rss-ticker's
tools/osi/mkdisk.py, after fujinet-fujiblast's).

    mkdisk.py BOOT.BIN T24.BIN T48.BIN OUT.65d [--load ADDR]

Track 0 is BOOT.BIN (boot.s, which the ROM loads at $0E00); the 24x24 program
follows from track 1 and the 48x12 one after it, each in OS-65D sectors of up
to 8 pages a track, so the disk also boots in osiemu. The loader's "FN65" block
is filled in with where each program goes and starts: boot.s picks the one the
card's saved layout names.

A .65d holds the bytes the 610's ACIA reads of each track, 2304 to a track, from
the index on, with no gaps (see pico/osic1p/tools/mk65d.py in fujinet-firmware,
which this takes the format from).
"""
import argparse
import sys

TRACK = 2304
PAGE = 256
SECTOR_PAGES = 8
BOOT_AT = 0x0E00
MAX_TRACKS = 40


def bcd(value):
    return (value // 10) << 4 | value % 10


def sector_track(track, data):
    """An OS-65D track: header, then sector 1 holding data (whole pages)."""
    pages = len(data) // PAGE
    body = bytes([0x43, 0x57, bcd(track), 0x58, 0x76, 0x01, pages]) + data + b"\x47\x53"
    return body + bytes(TRACK - len(body))


def pad(program):
    pages = (len(program) + PAGE - 1) // PAGE
    return program + bytes(pages * PAGE - len(program)), pages


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("boot")
    parser.add_argument("prog24")
    parser.add_argument("prog48")
    parser.add_argument("out")
    parser.add_argument("--load", type=lambda text: int(text, 0), default=0x1000)
    args = parser.parse_args()

    loader = bytearray(open(args.boot, "rb").read())
    info = loader.find(b"FN65")
    if info < 0:
        sys.exit("mkdisk: the loader has no FN65 block")

    image_tracks = []
    first = 1
    second = 1
    pos = info + 4
    for path in (args.prog24, args.prog48):
        program, pages = pad(open(path, "rb").read())
        if pages > 255 or args.load + pages * PAGE > 0x8000:
            sys.exit("mkdisk: %s doesn't fit at %04X" % (path, args.load))
        loader[pos:pos + 2] = args.load.to_bytes(2, "little")
        loader[pos + 2:pos + 4] = args.load.to_bytes(2, "little")
        loader[pos + 4] = pages
        loader[pos + 5] = first
        pos += 6
        chunk = SECTOR_PAGES * PAGE
        for start in range(0, len(program), chunk):
            image_tracks.append(program[start:start + chunk])
        first = len(image_tracks) + 1
        if path == args.prog24:
            second = first

    boot_pages = (len(loader) + PAGE - 1) // PAGE
    track0 = bytes([BOOT_AT >> 8, BOOT_AT & 0xFF, boot_pages]) + bytes(loader)
    image = track0 + bytes(TRACK - len(track0))
    for number, data in enumerate(image_tracks, start=1):
        image += sector_track(number, data)
    tracks = len(image) // TRACK
    if tracks > MAX_TRACKS:
        sys.exit("mkdisk: %d tracks, a disk has %d" % (tracks, MAX_TRACKS))
    open(args.out, "wb").write(image)
    print("mkdisk: %s: %d tracks (24x24 from track 1, 48x12 from track %d)"
          % (args.out, tracks, second))


if __name__ == "__main__":
    main()
