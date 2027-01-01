#!/usr/bin/env bash
# Puts what hydra_match needs into <out dir> (ticket 061; run by tools/host-lane.sh): upstream's files from third_party/hydra with
# ports/hydra/hydra.patch, the port's own files, the shared drawing part, the font, the game's files in romfs/, and in plain/ the
# sprites without the marks.
#   bash tests/host/hydra_match/generate.sh <out dir>
set -eu
test "$#" = 1 || { echo "usage: bash generate.sh <out dir>" >&2; exit 2; }
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
repo=$(cd "$here/../../.." && pwd -P)
out=$(cd "$1" && pwd -P)
rm -rf "$out/src" "$out/romfs" "$out/plain" "$out/engine"
mkdir "$out/src" "$out/romfs" "$out/plain" "$out/engine"
cp -R "$repo/third_party/hydra/code" "$out/src/"
(cd "$out/src" && git apply -p1 "$repo/ports/hydra/hydra.patch") || {
  echo "generate: ports/hydra/hydra.patch does not apply to third_party/hydra" >&2
  exit 1
}
if cmp -s "$out/src/code/hydraharmonics/logic.c" "$repo/third_party/hydra/code/hydraharmonics/logic.c"; then
  echo "generate: git apply changed nothing, as it does in a git repo: use an <out dir> outside" >&2
  exit 1
fi
cp "$out/src/code/hydraharmonics/"*.[ch] "$out/"
# The game's main.c has the name of the test's own.
cp "$repo/ports/hydra/main.c" "$out/game.c"
cp "$repo/ports/hydra/"*.h "$repo/ports/hydra/"{match,round,bot,floor}.c "$repo/ports/libdragon/"*.[ch] "$here/SDL.h" "$out/"
cp "$repo/engine/include/engine/font8x8.h" "$out/engine/"
cp "$repo/engine/src/font8x8.c" "$out/"
bash "$repo/ports/hydra/make-files.sh" "$out/romfs"
PYTHONDONTWRITEBYTECODE=1 PYTHONPATH="$repo/ports/hydra" python3 -c '
import sys, sheets
sheets.draw_mark = lambda *_: None
sheets.main(*sys.argv[1:])' "$repo/third_party/hydra/assets/hydraharmonics" "$out/plain"
printf '#define FILES "%s"\n' "$out" > "$out/files.h"
