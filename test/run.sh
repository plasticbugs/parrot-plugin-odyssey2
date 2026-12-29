#!/bin/sh
# test/run.sh -- everything about the kit that a Mac can check.
#
#   test/run.sh [example ...]      default: the template's plugin and every example
#
# For each plugin:
#   1. its own main.c is built for the Mac and run against models of the
#      console, the card, the pads and the PSRAM (test/host/host.c), with a
#      script of inputs; what it showed, played, sent and wrote is checked
#   2. the lists it sent the console are played to the SDK's real Z80
#      kernel in headless MAME (tools/mame-replay.sh), and MAME's picture
#      must be the model's, pixel for pixel
# and for the card examples, on FAT16, FAT32 and exFAT images made by
# tools/mkcard.sh (hdiutil on a Mac), macOS's own fsck and a mount afterwards.
# On Linux, with dosfstools and mtools, the FAT16 and FAT32 cards in an MBR
# (the ones tools/new-plugin.py's tests make) work too: fsck.fat checks
# them and mtools reads the save. exFAT and GPT images need a Mac, and are
# skipped elsewhere. NO_HDIUTIL=1 takes the Linux way on a Mac.
#
# Output in $TMPDIR/parrotcart-test (pictures: */screen.png).
# NO_MAME=1 skips step 2. Step 2 needs mame, sjasmplus and the ColecoVision
# BIOS, coleco.zip (MAME's name for it), which the kit doesn't have. Put
# coleco.zip in a folder of your own and name that folder in MAME_ROMPATH:
#   MAME_ROMPATH=$HOME/mame/roms test/run.sh
# or put it where MAME already looks: the rompath in its mame.ini, or with
# no mame.ini, a roms folder in the folder you run this from. Without it,
# step 2 is skipped and the script says why.
# What this can't check is the cart itself: USB, the real card, the PSRAM
# chip, timing on the bus. docs/testing.md has the console test plan.
set -e
kit=$(cd "$(dirname "$0")/.." && pwd)
out=${TMPDIR:-/tmp}/parrotcart-test
mkdir -p "$out"
# a name that isn't a test here would run nothing and pass: say so instead
names=$(sed -n 's/^if wanted \([A-Za-z0-9_-]*\);.*/\1/p' "$0" | sort -u)
for want in "$@"; do
    printf '%s\n' "$names" | grep -qx -- "$want" || {
        echo "test/run.sh: no test called \"$want\". The tests:" $names >&2
        exit 2
    }
done
nl='
'
status=0
have_mame=1
[ -n "$NO_MAME" ] && have_mame=0
command -v mame >/dev/null 2>&1 && command -v sjasmplus >/dev/null 2>&1 || have_mame=0
[ $have_mame = 1 ] || echo "(no MAME step: NO_MAME is set, or mame or sjasmplus isn't installed)"
# is the BIOS where MAME looks? (asked headless, as tools/mame-replay.sh runs MAME)
. "$kit/tools/mame/bios.sh"
if [ $have_mame = 1 ] && ! bios_check; then
    have_mame=0
    echo "(no MAME step, so the lists aren't played to the real kernel:"
    printf '%s\n' "$bios_why" | sed 's/^/  /'
    echo "  docs/testing.md has more.)"
fi

# run NAME DIR [build options] [patterns] -- with PC_* in the environment;
# then the log must match each pattern (grep -E). The build options come
# first, as test/host/build.sh and sim/run.sh take them, for a plugin with
# sources outside DIR: --src PATTERN, --vendor PATTERN (someone else's
# code: no UBSan, no warnings), --include DIR, --define NAME[=V]. (sh keeps
# a function's PC_*=... after it returns: they are cleared, so one run's
# script isn't the next's.)
# A frame plugin whose lists run back to back says so in its CMakeLists.txt
# (parrotcart_frames(TARGET BACK_TO_BACK)), or PC_BACK_TO_BACK=1 here: the
# model and the MAME step then check that the console goes straight from
# one list into the next, instead of failing lists longer than a frame.
run() {
    run_one "$@"
    unset PC_SCRIPT PC_END PC_CARD PC_OPEN PC_ID PC_NO_PSRAM PC_NO_LAUNCH PC_BACK_TO_BACK PC_B2B_T PC_B2B_PSG
}
run_one() {
    name=$1; dir=$2; shift 2
    o=$out/$name
    rm -rf "$o"; mkdir -p "$o"
    printf '%s\n' "$name"
    # the build's options, a line each (so a value keeps its spaces), and no globbing until build.sh
    bopts=
    while [ $# -gt 1 ]; do
        case "$1" in --src|--vendor|--include|--define) bopts="$bopts$1$nl$2$nl"; shift 2 ;; *) break ;; esac
    done
    [ -d "$dir" ] || { echo "  (not here: $dir)"; return 0; }
    set -f; IFS=$nl
    # shellcheck disable=SC2086
    if ! "$kit/test/host/build.sh" "$dir" "$o/run" $bopts 2>"$o/build.log"; then built=0; else built=1; fi
    set +f; IFS=' 	'"$nl"
    if [ $built = 0 ]; then
        echo "  the Mac build FAILED:"; sed 's/^/    /' "$o/build.log" | head -20; status=1
        unset PC_SCRIPT PC_OPEN PC_CARD PC_NO_PSRAM PC_END PC_BACK_TO_BACK PC_B2B_T PC_B2B_PSG; return 0
    fi
    if grep -v '^ld: warning' "$o/build.log" | grep -q 'warning:'; then echo "  FAIL: warnings:"; grep 'warning:' "$o/build.log" | sed 's/^/    /' | head; status=1; fi
    PC_OUT=$o "$o/run" || status=1
    # (sh keeps a function's VAR=value prefixes set after it: not into the next run)
    unset PC_SCRIPT PC_OPEN PC_CARD PC_NO_PSRAM PC_END PC_BACK_TO_BACK PC_B2B_T PC_B2B_PSG
    for want in "$@"; do
        grep -Eq -- "$want" "$o/log.txt" || { echo "  FAIL: nothing in $o/log.txt matches: $want"; status=1; }
    done
    python3 -I "$kit/tools/png256.py" check "$o/screen.png" >/dev/null || { echo "  FAIL: screen.png isn't a 256x192 screenshot"; status=1; }
    if [ $have_mame = 1 ]; then
        if "$kit/tools/mame-replay.sh" "$o/lists.bin" "$o" 120 >"$o/mame.log" 2>&1 &&
           python3 -I "$kit/tools/png256.py" same "$o/screen.png" "$o/mame-256x192.png" >>"$o/mame.log" 2>&1; then
            echo "  MAME: the real kernel shows the same picture ($(grep -o '[0-9]* of [0-9]* lists run' "$o/mame.log"))"
            if grep -q 'longer than their TV frame' "$o/mame.log" && ! grep -q 'replay: 0 lists took longer' "$o/mame.log"; then
                echo "  FAIL in MAME: $(grep 'longer than' "$o/mame.log")"; status=1
            fi
            if grep -q 'lists back to back' "$o/mame.log"; then
                if grep -q ' 0 of them followed by a wait' "$o/mame.log"; then
                    echo "  MAME: $(grep -o '[0-9]* lists back to back' "$o/mame.log"), none followed by a wait"
                else echo "  FAIL in MAME: $(grep 'back to back' "$o/mame.log" | sed 's/^replay: //')"; status=1; fi
            fi
        else
            echo "  FAIL in MAME:"; tail -3 "$o/mame.log" | sed 's/^/    /'; status=1
        fi
    fi
}

wanted() { [ -z "$ONLY" ] && return 0; case " $ONLY " in *" $1 "*) return 0 ;; esac; return 1; }
ONLY="$*"

# The card helpers leave the caller's variables alone: each runs in a
# subshell, ( ... ), so the names it uses are its own, and a check that
# fails sets status=1 through its exit code.

# a card image: FILESYSTEM:LAYOUT:NAME -> $out/card-NAME.cdr, from a small
# tree, with more folders if asked (card SPEC /FOLDER ...). FILESYSTEM and
# LAYOUT are hdiutil's names; tools/mkcard.sh makes it (a plugin's own
# cards too: it gives the volume a name, which hdiutil needs when the
# folder's name is longer than 11 characters)
card() (
    fsname=${1%%:*}; rest=${1#*:}; layout=${rest%%:*}; cname=${rest#*:}
    shift
    tree=$out/tree
    rm -rf "$tree" "$out/card-$cname.cdr"
    mkdir -p "$tree/NOTES" "$tree/PLUGINS"
    for d in "$@"; do mkdir -p "$tree$d"; done
    printf 'Hello from the card.\nThis is the first file.\n' > "$tree/A first file.txt"
    i=1; : > "$tree/NOTES/Long story.txt"
    while [ $i -le 60 ]; do echo "Line $i of a story long enough to scroll, and to wrap around the screen's 30 columns." >> "$tree/NOTES/Long story.txt"; i=$((i + 1)); done
    case $fsname in "MS-DOS FAT16") fs=fat16 ;; "MS-DOS FAT32") fs=fat32 ;; *) fs=exfat ;; esac
    case $layout in GPT*) lay=gpt ;; *) lay=mbr ;; esac
    "$kit/tools/mkcard.sh" "$tree" "$out/card-$cname.cdr" $fs $lay
)

# hdiutil detach, again with -force if the disk is busy (Spotlight, or
# another test's attach at the same moment)
detach() { hdiutil detach -quiet "$1" 2>/dev/null || { sleep 1; hdiutil detach -quiet -force "$1"; }; }

# without hdiutil (Linux): the first partition's byte offset in an MBR image
part_offset() { python3 -I -c 'import struct,sys; d=open(sys.argv[1],"rb").read(512); print(struct.unpack_from("<I", d, 454)[0] * 512 if d[510:512] == b"\x55\xaa" else 0)' "$1"; }
# (NO_HDIUTIL=1: the Linux way on a Mac too, with Homebrew's dosfstools
# and mtools)
have_hdiutil=0
[ -n "${NO_HDIUTIL:-}" ] || ! command -v hdiutil >/dev/null 2>&1 || have_hdiutil=1
# a card spec only a Mac can make (exFAT, or GPT): say so, and skip it
mac_only() {
    [ $have_hdiutil = 0 ] || return 1
    case $1 in ExFAT:*|*:GPT*) echo "  (skipped on this computer: $1 needs a Mac's hdiutil)"; return 0 ;; esac
    return 1
}

# macOS's opinion of an image the plugin wrote to: fsck (card_fsck NAME FS,
# FS as hdiutil names it: "MS-DOS FAT32", ExFAT)
card_fsck() { fsck_card "$@" || status=1; }
fsck_card() (
    cname=$1; fs=$2
    img=$out/card-$cname.cdr
    if [ $have_hdiutil = 0 ]; then
        # (Linux: fsck.fat on a copy of the partition, as it takes no offset)
        case $fs in ExFAT) echo "  FAIL: an exFAT card needs a Mac's hdiutil"; exit 1 ;; esac
        command -v fsck.fat >/dev/null 2>&1 || { echo "  FAIL: no fsck.fat: install dosfstools (and mtools)"; exit 1; }
        off=$(part_offset "$img")
        dd if="$img" of="$out/fsck-$cname.part" bs=512 skip=$((off / 512)) 2>/dev/null
        fsck_ok=1
        fsck.fat -n "$out/fsck-$cname.part" >"$out/fsck-$cname.log" 2>&1 || { echo "  FAIL: fsck.fat"; fsck_ok=0; }
        rm -f "$out/fsck-$cname.part"
        [ $fsck_ok = 1 ] && [ $# = 2 ] && echo "  fsck.fat: clean"
        [ $fsck_ok = 1 ]
        exit
    fi
    dev=$(hdiutil attach -nomount -readonly "$img" | awk '$1 ~ /s[0-9]+$/ {d = $1} END {print d}')
    whole=${dev%s*}
    fsck_ok=1
    case $fs in ExFAT) fsck_exfat -n "$dev" >"$out/fsck-$cname.log" 2>&1 || { echo "  FAIL: fsck_exfat"; fsck_ok=0; } ;;
                *) fsck_msdos -n "$dev" >"$out/fsck-$cname.log" 2>&1 || { echo "  FAIL: fsck_msdos"; fsck_ok=0; } ;; esac
    detach "$whole"
    [ $fsck_ok = 1 ] && [ $# = 2 ] && echo "  macOS: fsck clean"
    [ $fsck_ok = 1 ]
)

# card_fsck, then the save file's bytes: 512 of them, starting with MAGIC,
# a run count at byte 8 (card_check NAME FS RUNS [/PATH/OF.SAV MAGIC]:
# /SDCARD.SAV and PCSAVE1)
card_check() { check_card "$@" || status=1; }
check_card() (
    cname=$1; fs=$2; runs=$3; save=${4:-/SDCARD.SAV}; magic=${5:-PCSAVE1}
    ok=1
    fsck_card "$cname" "$fs" quiet || ok=0
    img=$out/card-$cname.cdr
    mnt=$out/mnt-$cname
    mkdir -p "$mnt"
    if [ $have_hdiutil = 1 ]; then
        hdiutil attach -quiet -readonly -nobrowse -mountpoint "$mnt" "$img"
        file=$mnt$save
    else
        # (Linux: mtools copies the save out, the partition at its byte offset)
        file=$out/save-$cname.bin
        rm -f "$file"
        MTOOLS_SKIP_CHECK=1 mcopy -n -i "$img@@$(part_offset "$img")" "::$save" "$file" 2>/dev/null || true
    fi
    got=$(python3 -I -c 'import struct,sys; d=open(sys.argv[1],"rb").read(); print(len(d), d[:len(sys.argv[2])].decode(), struct.unpack_from("<I", d, 8)[0])' "$file" "$magic" 2>&1) || true
    [ $have_hdiutil = 0 ] || detach "$mnt"
    if [ "$got" = "512 $magic $runs" ]; then echo "  $([ $have_hdiutil = 1 ] && echo macOS || echo fsck.fat): fsck clean, $save is 512 bytes, run $runs"
    else echo "  FAIL: $save on the card: $got (wanted run $runs)"; ok=0; fi
    [ $ok = 1 ]
)

# test/b2b, made wrong on purpose: the model must fail it with PATTERN
# (b2b_fails NAME LIST_T BLANK_WRITES PATTERN [K]: K, its sound as 100
# writes of K bytes), and MAME see the gaps
b2b_fails() {
    o=$out/$1
    rm -rf "$o"; mkdir -p "$o"
    printf '%s\n' "$1"
    "$kit/test/host/build.sh" "$kit/test/b2b" "$o/run" 2>"$o/build.log" || { echo "  the Mac build FAILED"; status=1; return 0; }
    if PC_OUT=$o PC_END=500 PC_BACK_TO_BACK=1 PC_B2B_T=$2 PC_B2B_VB=$3 PC_B2B_PSG=${5:-0} "$o/run" >"$o/out.txt"; then
        echo "  FAIL: the model passed it"; status=1
    elif grep -q "$4" "$o/out.txt"; then
        echo "  the model fails it, as it should: $(grep -o "$4" "$o/out.txt" | head -1)"
    else
        echo "  FAIL: the model failed it for something else:"; head -3 "$o/out.txt" | sed 's/^/    /'; status=1
    fi
    if [ $have_mame = 1 ] && [ "$3" = 0 ]; then
        "$kit/tools/mame-replay.sh" "$o/lists.bin" "$o" 60 >"$o/mame.log" 2>&1 || true
        if grep -q ' [1-9][0-9]* of them followed by a wait' "$o/mame.log"; then
            echo "  MAME: $(grep -o '[0-9]* of them followed by a wait' "$o/mame.log")"
        else echo "  FAIL in MAME: no wait seen"; tail -3 "$o/mame.log" | sed 's/^/    /'; status=1; fi
    fi
}

# ---- the plugin in src/ (tools/new-plugin.py rewrites this part) ----
# Each run fails on any rule the models see (test/host/host.c). After a
# run's folder, add what your plugin's log must show, as grep -E patterns:
# its note ('note "Saved"'), PSG bytes ('psg 9F'), MIDI ('midi 90 3C').
# The Odyssey 2's core and the kit's parts it uses, as CMakeLists.txt builds them
o2() {
    name=$1; shift
    run "$name" "$kit/src" --vendor '../vendor/o2em/*.c' --include ../vendor/o2em --define __O2EM_PICO__ \
        --define PICO_RP2350=1 --src '../lib/arcade/arc*.c' --src ../lib/scalen/scalen.c --src ../lib/sp0256/sp0256.c "$@"
}
# a card with an /Odyssey2 folder: o2card NAME, then files into $out/tree-NAME/Odyssey2, then o2card_make NAME
o2card() { rm -rf "$out/tree-$1" "$out/card-$1.cdr"; mkdir -p "$out/tree-$1/Odyssey2" "$out/tree-$1/PLUGINS"; }
o2card_make() { "$kit/tools/mkcard.sh" "$out/tree-$1" "$out/card-$1.cdr" fat32 mbr >/dev/null; }

# Started from Apps, with no game: it says to pick one
if wanted odyssey2; then
    PC_END=2000 o2 odyssey2 'note "Odyssey 2: no game"' 'back to the menu'
fi
# A game and no BIOS on the card; a game too big
if wanted odyssey2-nobios; then
    o2card nobios
    head -c 2048 /dev/zero > "$out/tree-nobios/Odyssey2/Blank.bin"
    head -c 20480 /dev/zero > "$out/tree-nobios/Odyssey2/Too big.bin"
    o2card_make nobios
    PC_CARD=$out/card-nobios.cdr PC_OPEN=/Odyssey2/Blank.bin PC_END=2500 \
        o2 odyssey2-nobios 'note "Odyssey 2: no BIOS in /BIOS"' 'back to the menu'
    PC_CARD=$out/card-nobios.cdr PC_OPEN="/Odyssey2/Too big.bin" PC_END=2500 \
        o2 odyssey2-big 'note "Odyssey 2: game too big"' 'back to the menu'
fi
# The BIOS and a game of your own (they never go in the repository):
#   O2_BIOS=~/o2/o2rom.bin O2_GAME="$HOME/o2/K.C. Munchkin! (NA).bin" test/run.sh odyssey2-game
# The game runs at 60 pictures a second with no late lists (on the Mac),
# through its keys, the joysticks, the on-screen keyboard and a USB
# keyboard; the BIOS is found by its CRC under another name, in a zip in
# /Odyssey2, in /BIOS (the game in a folder below /Odyssey2), and in the
# folder's old name, /ODYSSEY2.
if wanted odyssey2-game; then
    if [ -f "${O2_BIOS:-}" ] && [ -f "${O2_GAME:-}" ]; then
        o2card game
        cp "$O2_BIOS" "$out/tree-game/Odyssey2/bios.rom"
        cp "$O2_GAME" "$out/tree-game/Odyssey2/Game.bin"
        head -c 3000 /dev/zero > "$out/tree-game/Odyssey2/Odd size.bin"
        o2card_make game
        PC_CARD=$out/card-game.cdr PC_OPEN=/Odyssey2/Game.bin PC_END=9000 \
            PC_SCRIPT="1500:snap=title 2000:key=1 2200:key= 2400:key=# 2600:key= 3000:joy=left+fire 3400:joy=right 3800:joy= 4000:joy2=up+fire 4400:joy2= 5000:key=* 5300:key= 5500:joy=right 5700:joy= 5800:joy=fire 6000:joy= 6200:snap=keyboard 6400:key=* 6600:key= 7000:keydown=1E 7100:keyup=1E 7200:keydown=28 7300:keyup=28 8500:snap=play" \
            o2 odyssey2-game 'note "O2 [0-9A-F]{8} [0-9]+/s 0 late"' 'usb: the port is a host' 'back to the menu'
        PC_CARD=$out/card-game.cdr PC_OPEN=/Odyssey2/bios.rom PC_END=2500 \
            o2 odyssey2-isbios 'note "Odyssey 2: that.s the BIOS"' 'back to the menu'
        PC_CARD=$out/card-game.cdr PC_OPEN="/Odyssey2/Odd size.bin" PC_END=2500 \
            o2 odyssey2-notgame 'note "Odyssey 2: not a game"' 'back to the menu'
        o2card zip
        cp "$O2_GAME" "$out/tree-zip/Odyssey2/Game.bin"
        python3 -I -c 'import sys, zipfile; z = zipfile.ZipFile(sys.argv[2], "w", zipfile.ZIP_DEFLATED); z.write(sys.argv[1], "o2rom.bin"); z.close()' \
            "$O2_BIOS" "$out/tree-zip/Odyssey2/odyssey2.zip"
        o2card_make zip
        PC_CARD=$out/card-zip.cdr PC_OPEN=/Odyssey2/Game.bin PC_END=3000 \
            o2 odyssey2-zip 'note "O2 [0-9A-F]{8} [0-9]+/s 0 late"' 'back to the menu'
        o2card bios
        mkdir -p "$out/tree-bios/BIOS" "$out/tree-bios/Odyssey2/Some games"
        cp "$O2_BIOS" "$out/tree-bios/BIOS/o2rom.bin"
        cp "$O2_GAME" "$out/tree-bios/Odyssey2/Some games/A game.bin"
        o2card_make bios
        PC_CARD=$out/card-bios.cdr PC_OPEN="/Odyssey2/Some games/A game.bin" PC_END=3000 \
            o2 odyssey2-bios 'note "O2 [0-9A-F]{8} [0-9]+/s 0 late"' 'back to the menu'
        rm -rf "$out/tree-old" "$out/card-old.cdr"; mkdir -p "$out/tree-old/ODYSSEY2"
        cp "$O2_BIOS" "$out/tree-old/ODYSSEY2/o2rom.bin"
        cp "$O2_GAME" "$out/tree-old/ODYSSEY2/Game.bin"
        o2card_make old
        PC_CARD=$out/card-old.cdr PC_OPEN=/ODYSSEY2/Game.bin PC_END=3000 \
            o2 odyssey2-old 'note "O2 [0-9A-F]{8} [0-9]+/s 0 late"' 'back to the menu'
    else
        echo "odyssey2-game: skipped (O2_BIOS and O2_GAME name your BIOS and a game)"
    fi
fi
# The Voice: your BIOS, its ROMs (MAME's o2_voice.zip) and a game that talks:
#   O2_BIOS=... O2_VOICE=~/o2/o2_voice.zip O2_VOICE_GAME="..." test/run.sh odyssey2-voice
# It's there with the zip in /BIOS or /Odyssey2, or two of its files alone
# under any names. It isn't with one of them missing, and the game plays.
if wanted odyssey2-voice; then
    if [ -f "${O2_BIOS:-}" ] && [ -f "${O2_VOICE:-}" ] && [ -f "${O2_VOICE_GAME:-}" ]; then
        for t in zip home files part; do
            o2card "v$t"
            mkdir -p "$out/tree-v$t/BIOS"
            cp "$O2_BIOS" "$out/tree-v$t/BIOS/o2rom.bin"
            cp "$O2_VOICE_GAME" "$out/tree-v$t/Odyssey2/Game.bin"
            voice=' voice'
            case $t in
                zip) cp "$O2_VOICE" "$out/tree-v$t/BIOS/O2_VOICE.ZIP" ;;
                home) cp "$O2_VOICE" "$out/tree-v$t/Odyssey2/o2_voice.zip" ;;
                *) python3 -I -c 'import sys, zipfile; z = zipfile.ZipFile(sys.argv[1]); [open(sys.argv[2] + "/speech%d.rom" % n, "wb").write(z.read(i)) for n, i in enumerate(z.infolist()) if i.CRC in (0x4BB43724, 0x509367B5)]' \
                       "$O2_VOICE" "$out/tree-v$t/BIOS" ;;
            esac
            [ "$t" = part ] && { find "$out/tree-v$t/BIOS" -name 'speech*' -size +4k -delete; voice=; }
            o2card_make "v$t"
            PC_CARD=$out/card-v$t.cdr PC_OPEN=/Odyssey2/Game.bin PC_END=9000 \
                PC_SCRIPT="2000:key=1 2200:key= 4000:joy=right 6000:joy=up+fire 8000:joy=" \
                o2 "odyssey2-voice-$t" "note \"O2 [0-9A-F]{8} [0-9]+/s 0 late$voice\"" 'back to the menu'
        done
    else
        echo "odyssey2-voice: skipped (O2_BIOS, O2_VOICE and O2_VOICE_GAME name your BIOS, The Voice's ROMs and a game that talks)"
    fi
fi
# ---- the examples ----
# (left out with examples/: tools/new-plugin.py --examples keeps them)

[ $status = 0 ] && if [ $have_mame = 1 ]; then echo "all checks passed (pictures: $out/*/screen.png)"
else echo "all checks passed on the models, with no MAME step (above: why) (pictures: $out/*/screen.png)"; fi
exit $status
