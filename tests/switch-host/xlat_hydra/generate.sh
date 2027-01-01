#!/usr/bin/env bash
# Generates xlat_hydra's C (ticket 060; run by tools/host-lane.sh, and by apps/hydra through apps/sdlrender's Makefile): copies Hydra
# Harmonics (third_party/hydra, MIT) into <out dir>/src, applies ports/hydra/hydra.patch with git apply, puts the port's files, the
# shared drawing part (ports/libdragon) and the font beside it, builds that with ports/hydra/Makefile, devkitA64 and devkitPro's SDL2
# portlib, checks that recomp.py --stats reports 'unsupported: 0', and translates it with recomp.py --nx-map into <out dir>/hydra.c,
# which main.c includes. The sprites, tunes and sounds are made by ports/hydra/make-files.sh; it stops when they are not those of
# ports/hydra/romfs.sha256. The game's files go to <out dir>/romfs, and <out dir>/romfs_root.h says where that is.
# With --count the C counts what runs (docs/hydra.md, "Cost").
# Needs devkitPro at $DEVKITPRO (default /opt/devkitpro, the devkitpro-opt volume; see docs/switch-toolchain.md). Nothing is
# written in the repo: the patched copy, the ELF, its map and the C live in <out dir> (they carry library data and paths).
#   bash tests/switch-host/xlat_hydra/generate.sh [--count] <out dir>
set -eu
count=()
if test "${1:-}" = --count; then
  count=(--count)
  shift
fi
test "$#" = 1 || { echo "usage: bash generate.sh [--count] <out dir>" >&2; exit 2; }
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
port=$repo/ports/hydra
src=$out/src
rm -rf "$src" "$out/romfs"
mkdir "$src" "$out/romfs"
cp -R "$repo/third_party/hydra/code" "$src/"
(cd "$src" && git apply -p1 "$port/hydra.patch") || {
  echo "generate: ports/hydra/hydra.patch does not apply to third_party/hydra" >&2
  exit 1
}
if cmp -s "$src/code/hydraharmonics/logic.c" "$repo/third_party/hydra/code/hydraharmonics/logic.c"; then
  echo "generate: git apply changed nothing, as it does in a git repo: use an <out dir> outside" >&2
  exit 1
fi
mv "$src/code/hydraharmonics/"* "$src/"
rm -r "$src/code"
cp "$port/Makefile" "$port"/*.h "$port"/{main,match,round,bot,floor}.c "$repo/ports/libdragon/"*.[ch] "$repo/engine/src/font8x8.c" "$src/"
mkdir "$src/engine"
cp "$repo/engine/include/engine/font8x8.h" "$src/engine/"
bash "$port/make-files.sh" "$out/romfs" > "$out/files.log" 2>&1 &
files=$!
# MAKEFLAGS= : under a make -j (tools/package.sh) this make would warn about its own -j, and a warning ends the build.
MAKEFLAGS= make -C "$src" -j3 > "$out/make.log" 2>&1 || { cat "$out/make.log" >&2; exit 1; }
wait "$files" || { cat "$out/files.log" >&2; exit 1; }
(cd "$out/romfs" && sha256sum -c --quiet "$port/romfs.sha256") > "$out/files.log" 2>&1 || {
  cat "$out/files.log" >&2
  echo "generate: these files are not those of ports/hydra/romfs.sha256. After a change of the tune, a sound or a picture:" >&2
  echo "generate: bash ports/hydra/make-files.sh --list (ports/hydra/README.md, \"Another tune\")" >&2
  exit 1
}
cp "$port/CREDITS.txt" "$out/romfs/"
printf '#define ROMFS_ROOT "%s/romfs"\n' "$out" > "$out/romfs_root.h"
if grep -n 'warning:' "$out/make.log"; then
  echo "generate: the compiler warns" >&2
  exit 1
fi
elf=$src/hydra.elf
map=$src/build/hydra.map
python3 "$repo/translator/recomp.py" --stats "$elf" --nx-map "$map" > "$out/stats.txt" &
stats=$!
python3 "$repo/translator/recomp.py" ${count[@]+"${count[@]}"} "$elf" "$out/hydra.c" --nx-map "$map" || rm -f "$out/hydra.c"
wait "$stats" && tail -n 1 "$out/stats.txt" | grep -qx 'unsupported: 0' || {
  echo "generate: recomp.py --stats does not report 'unsupported: 0':" >&2
  cat "$out/stats.txt" >&2
  exit 1
}
test -f "$out/hydra.c"
