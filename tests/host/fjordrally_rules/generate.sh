#!/usr/bin/env bash
# Puts what fjordrally_rules' main.c includes into <out dir> (ticket 062; run by tools/host-lane.sh): Fjordrally's source as the game has
# it (ports/fjordrally/source.sh), the host's SDL.h and maths.h, and the game's files in romfs/, which must be those of romfs.sha256.
#   bash tests/host/fjordrally_rules/generate.sh <out dir>
set -eu
test "$#" = 1 || { echo "usage: bash generate.sh <out dir>" >&2; exit 2; }
port=$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../ports/fjordrally" && pwd -P)
out=$(cd "$1" && pwd -P)
bash "$port/source.sh" "$out"
cp "$port/host/"*.h "$out/"
mkdir "$out/romfs"
bash "$port/make-files.sh" "$out/romfs" "$out"
(cd "$out/romfs" && sha256sum -c --quiet "$port/romfs.sha256") || {
  echo "generate: these files are not those of ports/fjordrally/romfs.sha256 (bash ports/fjordrally/make-files.sh --list)" >&2
  exit 1
}
printf '#define ROMFS_ROOT "%s/romfs"\n' "$out" > "$out/romfs_root.h"
