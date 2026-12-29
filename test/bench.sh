#!/bin/sh
# test/bench.sh BIOS GAME [armcount.py options] -- how long the plugin's
# work takes a list on the cart's M33 (test/bench.c, the kit's
# tools/armcount). BIOS and GAME are your own files; they go into a
# scratch file for the bench and nowhere else. ARM_PY is a Python with
# armcount's requirements (docs/testing.md, "Fast enough on the cart").
#
#   test/bench.sh ~/o2/o2rom.bin "~/o2/K.C. Munchkin! (NA).bin" --lists 1800 --from 300 --mhz 150,200
#
# VOICE=FILE: with The Voice, FILE its ROMs as test/voice/roms.py puts them
# together (they go in the PSRAM, as on the cart).
set -e
kit=$(cd "$(dirname "$0")/.." && pwd)
bios=${1:?usage: test/bench.sh BIOS GAME [armcount.py options]}
game=${2:?usage: test/bench.sh BIOS GAME [armcount.py options]}
shift 2
py=${ARM_PY:-$HOME/armcount-venv/bin/python3}
tmp=$(mktemp -d "${TMPDIR:-/tmp}/o2bench.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
python3 -c 'import os, struct, sys; g = open(sys.argv[2], "rb").read(); open(sys.argv[3], "wb").write(struct.pack("<I", len(g)) + open(sys.argv[1], "rb").read()[:1024] + g)' \
    "$bios" "$game" "$tmp/data.bin"
"$kit/tools/armcount/build.sh" "$tmp/bench.elf" "$kit/test/bench.c" "$kit/src/o2glue.c" "$kit/src/o2pic.c" "$kit/src/o2spr.c" \
    "$kit/src/o2snd.c" "$kit/src/o2voice.c" "$kit/lib/sp0256/sp0256.c" "$kit"/lib/arcade/arclist.c "$kit"/lib/arcade/arcdac.c "$kit"/lib/arcade/arcscreen.c \
    "$kit/lib/scalen/scalen.c" --hot "$kit"/vendor/o2em/*.c -- -I"$kit/src" -I"$kit/vendor/o2em" -D__O2EM_PICO__ \
    -DPICO_RP2350=1 -w
if [ -n "$VOICE" ]; then
    printf '\001' > "$tmp/one"
    set -- --load bench_voice="$tmp/one" --load 0x11000000="$VOICE" "$@"
fi
"$py" "$kit/tools/armcount/armcount.py" "$tmp/bench.elf" --load bench_data="$tmp/data.bin" "$@"
