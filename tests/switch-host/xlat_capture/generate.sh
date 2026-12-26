#!/usr/bin/env bash
# Generates xlat_capture's C (ticket 053; run by tools/host-lane.sh, by the generate.sh of xlat_capture_match and
# xlat_capture_replays, and by apps/capture through apps/sdlrender's Makefile): copies Capture the Flag
# (third_party/capture, MIT and others) into <out dir>/src, applies ports/capture/capture.patch with git apply, makes the
# sheets and sounds with its Python tools (Pillow's place is taken by ports/capture/PIL) and the tunes with
# ports/capture/make-music.sh, stops when the tunes are not those of ports/capture/romfs.sha256 (056), builds the game with
# ports/capture/Makefile, devkitA64 and devkitPro's SDL2 portlib, checks that recomp.py --stats reports 'unsupported: 0',
# and translates it with recomp.py --nx-map into <out dir>/capture.c, which main.c includes.
# The game's files go to <out dir>/romfs, and <out dir>/romfs_root.h says where that is.
# With --replays it builds the replay test instead (../xlat_capture_replays/program), into <out dir>/replays.c, without
# sheets, sounds and tunes. With --count the C counts what runs (docs/capture.md, "Cost").
# Needs devkitPro at $DEVKITPRO (default /opt/devkitpro, the devkitpro-opt volume; see docs/switch-toolchain.md). Nothing is
# written in the repo: the patched copy, the ELF, its map and the C live in <out dir> (they carry library data and paths).
#   bash tests/switch-host/xlat_capture/generate.sh [--replays] [--count] <out dir>
set -eu
name=capture count=()
while test "$#" -gt 1; do
  case "$1" in
    --replays) name=replays ;;
    --count) count=(--count) ;;
    *) break ;;
  esac
  shift
done
test "$#" = 1 || { echo "usage: bash generate.sh [--replays] [--count] <out dir>" >&2; exit 2; }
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
port=$repo/ports/capture
src=$out/src
rm -rf "$src" "$out/romfs"
mkdir "$src"
cp -R "$repo/third_party/capture/." "$src/"
(cd "$src" && git apply -p1 "$port/capture.patch") || {
  echo "generate: ports/capture/capture.patch does not apply to third_party/capture" >&2
  exit 1
}
if cmp -s "$src/core/game.c" "$repo/third_party/capture/core/game.c"; then
  echo "generate: git apply changed nothing, as it does in a git repo: use an <out dir> outside" >&2
  exit 1
fi
cp "$port/Makefile" "$src/"
export PYTHONDONTWRITEBYTECODE=1
# MAKEFLAGS= below: under a make -j (tools/package.sh) this make would warn about its own -j, and a warning ends the build.
if test "$name" = replays; then
  program=$repo/tests/switch-host/xlat_capture_replays/program
  cp "$program/replays.c" "$src/"
  python3 "$program/replays.py" "$port/levels" "$src/tests/replays" "$src/core/replays.h"
  MAKEFLAGS= make -C "$src" -j3 CAPTURE_REPLAYS=1 > "$out/make.log" 2>&1 || { cat "$out/make.log" >&2; exit 1; }
else
  cp "$port/main.c" "$port/adpcm.h" "$src/"
  cp "$port/tools/controls.py" "$src/tools/"
  mkdir -p "$out/romfs/music"
  export PYTHONPATH=$port FONT8X8=$repo/engine/src/font8x8.c
  # build_sprites.py also writes the headers that scene.c includes.
  (cd "$src" && python3 tools/make_audio.py "$out/romfs/audio") > "$out/audio.log" 2>&1 &
  audio=$!
  bash "$port/make-music.sh" "$out/romfs/music" > "$out/music.log" 2>&1 &
  music=$!
  (cd "$src" && python3 tools/build_sprites.py "$out/romfs") > "$out/sprites.log" 2>&1 || { cat "$out/sprites.log" >&2; exit 1; }
  MAKEFLAGS= make -C "$src" -j3 > "$out/make.log" 2>&1 || { cat "$out/make.log" >&2; exit 1; }
  wait "$audio" || { cat "$out/audio.log" >&2; exit 1; }
  wait "$music" || { cat "$out/music.log" >&2; exit 1; }
  (cd "$out/romfs" && grep ' music/' "$port/romfs.sha256" | sha256sum -c --quiet) > "$out/music.log" 2>&1 || {
    cat "$out/music.log" >&2
    echo "generate: these tunes are not those of ports/capture/romfs.sha256: another compiler or C library may do that." >&2
    echo "generate: listen to them, then make the list again (ports/capture/README.md)" >&2
    exit 1
  }
  cp -R "$port/levels" "$out/romfs/levels"
  cp "$port/CREDITS.txt" "$out/romfs/"
  printf '#define ROMFS_ROOT "%s/romfs"\n' "$out" > "$out/romfs_root.h"
fi
if grep -n 'warning:' "$out/make.log"; then
  echo "generate: the compiler warns" >&2
  exit 1
fi
elf=$src/$name.elf
map=$src/build/$name.map
python3 "$repo/translator/recomp.py" --stats "$elf" --nx-map "$map" > "$out/stats.txt" &
stats=$!
python3 "$repo/translator/recomp.py" ${count[@]+"${count[@]}"} "$elf" "$out/$name.c" --nx-map "$map" || rm -f "$out/$name.c"
wait "$stats" && tail -n 1 "$out/stats.txt" | grep -qx 'unsupported: 0' || {
  echo "generate: recomp.py --stats does not report 'unsupported: 0':" >&2
  cat "$out/stats.txt" >&2
  exit 1
}
test -f "$out/$name.c"
