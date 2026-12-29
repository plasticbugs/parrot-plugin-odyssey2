#!/bin/sh
# SPDX-License-Identifier: MIT
# test/voice/compare.sh NAME GAME SECONDS "SCRIPT" -- a game that talks, in
# MAME with The Voice and in the plugin's machine (test/voice/host.c), with
# the same keys. NAME is for its output; for the game with a speech ROM of
# its own, name it sidspell (MAME's name).
#
#   O2_BIOS    your o2rom.bin
#   O2_VOICE   MAME's o2_voice.zip
#   O2_ROMS    MAME's rompath: odyssey2.zip, i8244.zip, and the software
#              list's videopac/voice.zip and videopac/sidspell.zip
#   MAME_HASH  MAME's hash folder (videopac.xml)
#   OUT        where it all goes (default $TMPDIR/o2voice)
#
# What a game says can hang on a number it takes from the clock, so the
# writes can part after a while. The samples are checked from MAME's own
# writes, and have to be the same.
set -e
here=$(cd "$(dirname "$0")" && pwd)
abs() { echo "$(cd "$(dirname "$1")" && pwd)/$(basename "$1")"; }
name=$1 game=$(abs "$2") secs=$3 script=$4
out=${OUT:-${TMPDIR:-/tmp}/o2voice}
mkdir -p "$out/$name"
out=$(abs "$out")
[ -x "$out/host" ] || "$here/build.sh" "$out/host"
"$here/roms.py" "$O2_VOICE" "$out/$name/voice.rom" "$game"
rompath=$(abs "$O2_ROMS") hash=$(abs "$MAME_HASH") cart=$game
[ "$name" = sidspell ] && cart=sidspell
(cd "$out/$name" && OUT=. KEYS=$script SDL_VIDEODRIVER=dummy mame odyssey2 -rompath "$rompath" -hashpath "$hash" \
    -video none -videodriver dummy -window -nomaximize -sound none -nothrottle -skip_gameinfo -seconds_to_run "$secs" \
    -cfg_directory cfg -nvram_directory nvram -autoboot_delay 0 -autoboot_script "$here/tap.lua" \
    -cart1 voice -cart2 "$cart" > mame.out 2>&1) || { cat "$out/$name/mame.out"; exit 1; }
echo "$name"
"$out/host" "$O2_BIOS" "$game" "$out/$name/voice.rom" $((secs * 5913 / 100)) "$script" "$out/$name" | sed 's/^/  /'
"$out/host" replay "$out/$name/voice.rom" "$out/$name/mame.log" $(($(wc -c < "$out/$name/mame.f32") / 4)) "$out/$name/replay.s16"
python3 "$here/compare.py" "$out/$name"
