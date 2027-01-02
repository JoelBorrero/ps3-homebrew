#!/usr/bin/env bash
# Puts the files that mallard_rules' main.c includes into <out dir> (ticket 063; run by tools/host-lane.sh): upstream's rules from
# third_party/mallard with ports/mallard/mallard.patch, the port's round.c, and the shared drawing part's header.
#   bash tests/host/mallard_rules/generate.sh <out dir>
set -eu
test "$#" = 1 || { echo "usage: bash generate.sh <out dir>" >&2; exit 2; }
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
repo=$(cd "$here/../../.." && pwd -P)
out=$(cd "$1" && pwd -P)
rm -rf "$out/src"
mkdir "$out/src"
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
cp "$repo/ports/mallard/"{port.h,round.h,round.c} "$repo/ports/libdragon/libdragon.h" "$here/SDL.h" "$out/"
