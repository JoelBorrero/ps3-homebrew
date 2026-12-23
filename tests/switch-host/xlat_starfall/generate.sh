#!/usr/bin/env bash
# Generates xlat_starfall's C (ticket 040; run by tools/host-lane.sh, by xlat_starfall_boss/generate.sh, and by
# apps/starfall through apps/sdlrender's Makefile): copies Starfall (third_party/starfall, MIT) into <out dir>/src,
# applies ports/starfall/starfall.patch with git apply, builds it with ports/starfall/Makefile, devkitA64 and
# devkitPro's SDL2 portlib, checks that recomp.py --stats reports 'unsupported: 0', and translates it with
# recomp.py --nx-map into <out dir>/starfall.c, which main.c includes. Needs devkitPro at $DEVKITPRO (default
# /opt/devkitpro, the devkitpro-opt volume; see docs/switch-toolchain.md). Nothing is written in the repo: the patched
# copy, the ELF, its map and the C live in <out dir> (they carry library data and build paths).
# With --dev-tools the game has upstream's developer tools (never the released build); with --count the C counts what
# runs (docs/starfall.md, "Cost").
#   bash tests/switch-host/xlat_starfall/generate.sh [--dev-tools] [--count] <out dir>
set -eu
dev=() count=()
while test "$#" -gt 1; do
  case "$1" in
    --dev-tools) dev=(STARFALL_DEV_TOOLS=1) ;;
    --count) count=(--count) ;;
    *) break ;;
  esac
  shift
done
test "$#" = 1 || { echo "usage: bash generate.sh [--dev-tools] [--count] <out dir>" >&2; exit 2; }
repo=$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd -P)
out=$(cd "$1" && pwd -P)
export DEVKITPRO=${DEVKITPRO:-/opt/devkitpro}
test -x "$DEVKITPRO/devkitA64/bin/aarch64-none-elf-gcc" || {
  echo "generate: no devkitA64 at $DEVKITPRO (mount the devkitpro-opt volume; see docs/switch-toolchain.md)" >&2
  exit 1
}
test -f "$DEVKITPRO/portlibs/switch/lib/libSDL2.a" || {
  echo "generate: no SDL2 portlib at $DEVKITPRO/portlibs/switch (see docs/sdlrender.md)" >&2
  exit 1
}
rm -rf "$out/src"
mkdir "$out/src"
cp -R "$repo/third_party/starfall/." "$out/src/"
(cd "$out/src" && git apply -p1 "$repo/ports/starfall/starfall.patch") || {
  echo "generate: ports/starfall/starfall.patch does not apply to third_party/starfall" >&2
  exit 1
}
cp "$repo/ports/starfall/Makefile" "$out/src/"
make -C "$out/src" -j4 ${dev[@]+"${dev[@]}"} > "$out/make.log" 2>&1 || { cat "$out/make.log" >&2; exit 1; }
elf=$out/src/starfall.elf
map=$out/src/build/starfall.map
python3 "$repo/translator/recomp.py" --stats "$elf" --nx-map "$map" > "$out/stats.txt"
tail -n 1 "$out/stats.txt" | grep -qx 'unsupported: 0' || {
  echo "generate: recomp.py --stats does not report 'unsupported: 0':" >&2
  cat "$out/stats.txt" >&2
  exit 1
}
python3 "$repo/translator/recomp.py" ${count[@]+"${count[@]}"} "$elf" "$out/starfall.c" --nx-map "$map"
