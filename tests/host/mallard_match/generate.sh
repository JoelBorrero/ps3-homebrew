#!/usr/bin/env bash
# Puts what mallard_match needs into <out dir> (ticket 063; run by tools/host-lane.sh): upstream's files from third_party/mallard with
# ports/mallard/mallard.patch, the port's own files, the shared drawing part, the font, and the game's files in romfs/.
#   bash tests/host/mallard_match/generate.sh <out dir>
set -eu
test "$#" = 1 || { echo "usage: bash generate.sh <out dir>" >&2; exit 2; }
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
repo=$(cd "$here/../../.." && pwd -P)
out=$(cd "$1" && pwd -P)
rm -rf "$out/src" "$out/romfs" "$out/engine"
mkdir "$out/src" "$out/romfs" "$out/engine"
cp -R "$repo/third_party/mallard/code" "$out/src/"
(cd "$out/src" && git apply -p1 "$repo/ports/mallard/mallard.patch") || {
  echo "generate: ports/mallard/mallard.patch does not apply to third_party/mallard" >&2
  exit 1
}
if cmp -s "$out/src/code/mallard/game/sequence_game_duck.c" "$repo/third_party/mallard/code/mallard/game/sequence_game_duck.c"; then
  echo "generate: git apply changed nothing, as it does in a git repo: use an <out dir> outside" >&2
  exit 1
fi
cp "$out/src/code/mallard/game/"*.[ch] "$out/"
# The game's main.c has the name of the test's own.
cp "$repo/ports/mallard/main.c" "$out/game.c"
cp "$repo/ports/mallard/"*.h "$repo/ports/mallard/"{match,pads,round,sound,text}.c "$repo/ports/libdragon/"*.[ch] "$here/SDL.h" "$out/"
cp "$repo/engine/include/engine/font8x8.h" "$out/engine/"
cp "$repo/engine/src/font8x8.c" "$out/"
bash "$repo/ports/mallard/make-files.sh" "$out/romfs"
printf '#define FILES "%s"\n' "$out" > "$out/files.h"
