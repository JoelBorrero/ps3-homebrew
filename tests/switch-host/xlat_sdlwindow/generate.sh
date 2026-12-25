#!/usr/bin/env bash
# Generates xlat_sdlwindow's C (ticket 048; run by tools/host-lane.sh, and by apps/sdlrender's Makefile): copies
# tests/switch/sdlwindow into <out dir>/src, builds it there with devkitA64 and devkitPro's SDL2 portlib, copies the
# ELF and its linker map to <out dir>/sdlwindow.elf and <out dir>/sdlwindow.map, checks that recomp.py --stats reports
# 'unsupported: 0', and translates it with recomp.py --nx-map into <out dir>/sdlwindow.c, which main.c includes.
# Needs devkitPro at $DEVKITPRO (default /opt/devkitpro, the devkitpro-opt volume; see docs/switch-toolchain.md).
# Nothing is written in the repo: the ELF, its map and the C carry library data and build paths (docs/sdlrender.md).
#   bash tests/switch-host/xlat_sdlwindow/generate.sh <out dir>
set -eu
test "$#" = 1 || { echo "usage: bash generate.sh <out dir>" >&2; exit 2; }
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
# Only the sources: a stale build/ or ELF would be tested instead.
rm -rf "$out/src"
mkdir "$out/src"
cp -R "$repo/tests/switch/sdlwindow/Makefile" "$repo/tests/switch/sdlwindow/source" "$out/src/"
make -C "$out/src" > "$out/make.log" 2>&1 || { cat "$out/make.log" >&2; exit 1; }
cp "$out/src/sdlwindow.elf" "$out/sdlwindow.elf"
cp "$out/src/build/sdlwindow.map" "$out/sdlwindow.map"
elf=$out/sdlwindow.elf
map=$out/sdlwindow.map
python3 "$repo/translator/recomp.py" --stats "$elf" --nx-map "$map" > "$out/stats.txt"
tail -n 1 "$out/stats.txt" | grep -qx 'unsupported: 0' || {
  echo "generate: recomp.py --stats does not report 'unsupported: 0':" >&2
  cat "$out/stats.txt" >&2
  exit 1
}
python3 "$repo/translator/recomp.py" "$elf" "$out/sdlwindow.c" --nx-map "$map"
