#!/usr/bin/env bash
# Puts Fjordrally's source together (ticket 062): upstream's files (third_party/fjordrally) with fjordrally.patch, and the port's
# headers beside them. Then every colour 0xffRRGGBB becomes 0xffBBGGRR, so that a pixel's bytes are R, G, B, A, as the RSX takes them;
# upstream's arithmetic with colours is the same for red and blue. The outline's mark 0xff000001u is a number, not a colour.
#   bash ports/fjordrally/source.sh <empty folder outside the repo>
set -eu
test "$#" = 1 && test -d "$1" && test -z "$(ls -A "$1")" || { echo "usage: bash source.sh <empty folder>" >&2; exit 2; }
port=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
upstream=$port/../../third_party/fjordrally
cd "$1"
cp "$upstream"/{main.c,gfx.h,track.h,sprites.h,audio.h} .
git apply -p1 "$port/fjordrally.patch" || { echo "source: ports/fjordrally/fjordrally.patch does not apply to third_party/fjordrally" >&2; exit 1; }
if cmp -s main.c "$upstream/main.c"; then
  echo "source: git apply changed nothing, as it does in a git repo: use a folder outside" >&2
  exit 1
fi
cp "$port"/*.h .
for f in *.h main.c; do
  sed -E '/0xff000001u/!s/0xff([0-9a-f]{2})([0-9a-f]{2})([0-9a-f]{2})/0xff\3\2\1/g' "$f" > swapped
  mv swapped "$f"
done
