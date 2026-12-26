#!/usr/bin/env bash
# Makes Capture the Flag's two tunes (ticket 056), menu.adp and match.adp, with music.c, libxm and the host's gcc (or $HOST_CC), into
# an empty folder. Both are "Napping on a cloud"; the match's is faster. About 6 s. generate.sh of
# tests/switch-host/xlat_capture runs this and compares the files with romfs.sha256.
#   bash ports/capture/make-music.sh <empty folder>
set -eu
test "$#" = 1 && test -d "$1" && test -z "$(ls -A "$1")" || { echo "usage: bash make-music.sh <empty folder>" >&2; exit 2; }
match_bpm=122   # the tune's own is 81
port=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
out=$(cd "$1" && pwd -P)
upstream=$port/../../third_party/capture
libxm=$upstream/platform/host/external/libxm
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
sed 's/@XM_SAMPLE_TYPE@/int16_t/' "$libxm/xm.h.in" > "$work/xm.h"
# These options decide the tunes' bytes. The XM_ ones are upstream's, but for XM_LOOPING_TYPE=2, which counts the loops.
# HOST_CC and not CC: the package's make gives CC as the PS3's compiler.
# -ffp-contract=off must stay: with a*b+c in one step, on processors that have it, the bytes differ.
options=(-std=c2x -O2 -ffp-contract=off -w
  -DXM_VERBOSE=0 -DXM_LINEAR_INTERPOLATION=1 -DXM_RAMPING=1 -DXM_LIBXM_DELTA_SAMPLES=1 -DXM_STRINGS=1
  -DXM_TIMING_FUNCTIONS=0 -DXM_MUTING_FUNCTIONS=0 -DXM_SAMPLE_RATE=0 -DXM_MICROSTEP_BITS=12 -DXM_PANNING_TYPE=8
  -DXM_LOOPING_TYPE=2 -DXM_DISABLED_EFFECTS=0ULL -DXM_DISABLED_VOLUME_EFFECTS=0ULL -DXM_DISABLED_FEATURES=0ULL)
"${HOST_CC:-gcc}" "${options[@]}" -I"$work" -I"$port" -idirafter "$port/compat" -o "$work/music" \
  "$port/music.c" "$libxm/xm.c" "$libxm/load.c" "$libxm/play.c" -lm
tune=$upstream/new-assets/music/napping_on_a_cloud.xm
"$work/music" "$tune" 0 "$out/menu.adp" &
menu=$!
"$work/music" "$tune" "$match_bpm" "$out/match.adp"
wait "$menu"
