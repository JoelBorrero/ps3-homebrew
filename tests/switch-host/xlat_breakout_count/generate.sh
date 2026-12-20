#!/usr/bin/env bash
# Generates xlat_breakout_count's C (ticket 027; run by tools/host-lane.sh): runs 026's
# tests/switch-host/xlat_breakout/generate.sh into <out dir> (the patched switch-breakout built with devkitA64 and
# translated), then translates the same ELF again with recomp.py --count into <out dir>/breakout.c, which main.c
# includes. Nothing is written in the repo (the C carries newlib's build paths). Needs devkitPro as 026's does.
#   bash tests/switch-host/xlat_breakout_count/generate.sh <out dir>
set -eu
test "$#" = 1 || { echo "usage: bash generate.sh <out dir>" >&2; exit 2; }
repo=$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd -P)
out=$(cd "$1" && pwd -P)
bash "$repo/tests/switch-host/xlat_breakout/generate.sh" "$out"
python3 "$repo/translator/recomp.py" --count "$out/src/switch-breakout.elf" "$out/breakout.c" \
  --nx-map "$out/src/build/switch-breakout.map"
