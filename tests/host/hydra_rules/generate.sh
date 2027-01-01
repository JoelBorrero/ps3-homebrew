#!/usr/bin/env bash
# Puts the files that hydra_rules' main.c includes into <out dir> (ticket 060; run by tools/host-lane.sh): upstream's rules from
# third_party/hydra with ports/hydra/hydra.patch, the port's own files, and the shared drawing part's header.
#   bash tests/host/hydra_rules/generate.sh <out dir>
set -eu
test "$#" = 1 || { echo "usage: bash generate.sh <out dir>" >&2; exit 2; }
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
repo=$(cd "$here/../../.." && pwd -P)
out=$(cd "$1" && pwd -P)
rm -rf "$out/src"
mkdir "$out/src"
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
cp "$repo/ports/hydra/"{port.h,audio.h,score.h,round.h,round.c,bot.c,match.h,match.c} "$repo/ports/libdragon/libdragon.h" "$here/SDL.h" "$out/"
