#!/usr/bin/env bash
# Generates xlat_fjordrally's C (ticket 062; run by tools/host-lane.sh, and by apps/fjordrally through apps/sdlrender's Makefile): puts
# Fjordrally's source together in <out dir>/src with ports/fjordrally/source.sh (third_party/fjordrally, MIT, the port's patch and its
# headers), builds that with ports/fjordrally/Makefile, devkitA64 and devkitPro's SDL2 portlib, checks that recomp.py --stats reports
# 'unsupported: 0', and translates it with recomp.py --nx-map into <out dir>/fjordrally.c, which main.c includes. The pictures, tracks
# and tunes are made by ports/fjordrally/make-files.sh; it stops when they are not those of ports/fjordrally/romfs.sha256. The game's
# files go to <out dir>/romfs, and <out dir>/romfs_root.h says where that is.
# With --count the C counts what runs; with --drive too, the computer steers for the people (docs/fjordrally.md, "Speed").
# Needs devkitPro at $DEVKITPRO (default /opt/devkitpro, the devkitpro-opt volume; see docs/switch-toolchain.md). Nothing is
# written in the repo: the source, the ELF, its map and the C live in <out dir> (they carry library data and paths).
#   bash tests/switch-host/xlat_fjordrally/generate.sh [--count [--drive]] <out dir>
set -eu
count=()
drive=
if test "${1:-}" = --count; then
  count=(--count)
  shift
fi
if test "${1:-}" = --drive; then
  drive=-DFJ_DRIVE
  shift
fi
test "$#" = 1 || { echo "usage: bash generate.sh [--count [--drive]] <out dir>" >&2; exit 2; }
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
port=$repo/ports/fjordrally
src=$out/src
rm -rf "$src" "$out/romfs"
mkdir "$src" "$out/romfs"
bash "$port/source.sh" "$src"
cp "$port/Makefile" "$src/"
bash "$port/make-files.sh" "$out/romfs" "$src" > "$out/files.log" 2>&1 &
files=$!
# MAKEFLAGS= : under a make -j (tools/package.sh) this make would warn about its own -j, and a warning ends the build.
MAKEFLAGS= make -C "$src" DRIVE="$drive" > "$out/make.log" 2>&1 || { cat "$out/make.log" >&2; exit 1; }
if grep -n 'warning:' "$out/make.log"; then
  echo "generate: the compiler warns" >&2
  exit 1
fi
elf=$src/fjordrally.elf
map=$src/build/fjordrally.map
python3 "$repo/translator/recomp.py" --stats "$elf" --nx-map "$map" > "$out/stats.txt" &
stats=$!
python3 "$repo/translator/recomp.py" ${count[@]+"${count[@]}"} "$elf" "$out/fjordrally.c" --nx-map "$map" || rm -f "$out/fjordrally.c"
wait "$stats" && tail -n 1 "$out/stats.txt" | grep -qx 'unsupported: 0' || {
  echo "generate: recomp.py --stats does not report 'unsupported: 0':" >&2
  cat "$out/stats.txt" >&2
  exit 1
}
wait "$files" || { cat "$out/files.log" >&2; exit 1; }
(cd "$out/romfs" && sha256sum -c --quiet "$port/romfs.sha256") > "$out/files.log" 2>&1 || {
  cat "$out/files.log" >&2
  echo "generate: these files are not those of ports/fjordrally/romfs.sha256. After a change of a picture, a track or a tune:" >&2
  echo "generate: bash ports/fjordrally/make-files.sh --list" >&2
  exit 1
}
cp "$port/CREDITS.txt" "$out/romfs/"
printf '#define ROMFS_ROOT "%s/romfs"\n' "$out" > "$out/romfs_root.h"
test -f "$out/fjordrally.c"
