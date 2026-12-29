#!/bin/sh
# test/voice/build.sh OUT [KIT [cc options]] -- test/voice/host.c for this
# computer, with KIT's sources (default: this copy's). For a version from
# before The Voice: build.sh OUT ITS_FOLDER -DOLD
set -e
here=$(cd "$(dirname "$0")" && pwd)
out=${1:?usage: test/voice/build.sh OUT [KIT [cc options]]}
kit=${2:-$here/../..}
[ $# -ge 2 ] && shift 2 || shift
voice="$kit/src/o2voice.c $kit/lib/sp0256/sp0256.c"
case " $* " in *" -DOLD "*) voice= ;; esac
# shellcheck disable=SC2086
${CC:-cc} -O2 -g -w -std=gnu11 -DO2VOICE_LOG -D__O2EM_PICO__ -DPICO_RP2350=1 "$@" \
    -I"$kit/src" -I"$kit/vendor/o2em" -I"$kit/lib" -I"$kit/sdk/firmware/revc/sdk" -o "$out" "$here/host.c" \
    "$kit/src/o2glue.c" "$kit/src/o2pic.c" "$kit/src/o2spr.c" "$kit/src/o2snd.c" $voice "$kit"/vendor/o2em/*.c \
    "$kit/lib/arcade/arclist.c" "$kit/lib/arcade/arcdac.c" "$kit/lib/arcade/arcscreen.c" "$kit/lib/scalen/scalen.c" -lm
