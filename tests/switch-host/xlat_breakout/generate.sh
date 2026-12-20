#!/usr/bin/env bash
# Generates xlat_breakout's C (ticket 026; run by tools/host-lane.sh, and by apps/breakout's Makefile): copies
# switch-breakout (third_party/switch-breakout, MIT) into <out dir>/src, applies ports/breakout/breakout.patch with
# git apply, builds it with devkitA64 and make DEFINES=-fno-tree-vectorize (GCC's vectoriser would make SIMD forms
# the recompiler lacks), checks that recomp.py --stats reports 'unsupported: 0', and translates it with
# recomp.py --nx-map into <out dir>/breakout.c, which main.c includes. Needs devkitPro at $DEVKITPRO (default
# /opt/devkitpro, the devkitpro-opt volume; see docs/switch-toolchain.md). Nothing is written in the repo: the
# patched copy, the ELF, its map and the C live in <out dir> (the C carries newlib's build paths).
#   bash tests/switch-host/xlat_breakout/generate.sh <out dir>
set -eu
test "$#" = 1 || { echo "usage: bash generate.sh <out dir>" >&2; exit 2; }
repo=$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd -P)
out=$(cd "$1" && pwd -P)
export DEVKITPRO=${DEVKITPRO:-/opt/devkitpro}
test -x "$DEVKITPRO/devkitA64/bin/aarch64-none-elf-gcc" || {
  echo "generate: no devkitA64 at $DEVKITPRO (mount the devkitpro-opt volume; see docs/switch-toolchain.md)" >&2
  exit 1
}
rm -rf "$out/src"
mkdir "$out/src"
cp -R "$repo/third_party/switch-breakout/." "$out/src/"
(cd "$out/src" && git apply -p1 "$repo/ports/breakout/breakout.patch") || {
  echo "generate: ports/breakout/breakout.patch does not apply to third_party/switch-breakout" >&2
  exit 1
}
make -C "$out/src" DEFINES=-fno-tree-vectorize > "$out/make.log" 2>&1 || { cat "$out/make.log" >&2; exit 1; }
elf=$out/src/switch-breakout.elf
map=$out/src/build/switch-breakout.map
python3 "$repo/translator/recomp.py" --stats "$elf" --nx-map "$map" > "$out/stats.txt"
tail -n 1 "$out/stats.txt" | grep -qx 'unsupported: 0' || {
  echo "generate: recomp.py --stats does not report 'unsupported: 0':" >&2
  cat "$out/stats.txt" >&2
  exit 1
}
python3 "$repo/translator/recomp.py" "$elf" "$out/breakout.c" --nx-map "$map"
