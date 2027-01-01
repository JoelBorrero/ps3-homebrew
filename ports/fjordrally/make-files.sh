#!/usr/bin/env bash
# Makes the game's files (ticket 062) with make-files.c: the pictures, the tracks and the tunes, 37 MB, with the host's gcc
# or $HOST_CC. tests/switch-host/xlat_fjordrally/generate.sh runs this and compares the files with romfs.sha256.
#   bash ports/fjordrally/make-files.sh <empty folder> [<source>]   makes them there; <source> is a folder that source.sh has filled
#   bash ports/fjordrally/make-files.sh --list                      makes them in a temporary folder and writes romfs.sha256 again:
#                                                                   after a change of upstream's formulas, a picture, a track or a tune
set -eu
test "$#" = 1 || { test "$#" = 2 && test "$1" != --list; } || { echo "usage: bash make-files.sh <empty folder> [<source>] | --list" >&2; exit 2; }
port=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
if test "$1" = --list; then
  out=$work/romfs
  mkdir "$out"
else
  test -d "$1" && test -z "$(ls -A "$1")" || { echo "make-files: $1 is not an empty folder" >&2; exit 2; }
  out=$(cd "$1" && pwd -P)
fi
src=${2:-$work/src}
if test "$#" = 1; then
  mkdir "$src"
  bash "$port/source.sh" "$src"
fi
# The nine tunes are most of the work, and a container that is emulated is slow at it: these take a fifth off it and change no result.
fast=(-O3 -fno-math-errno -fno-trapping-math)
test "$(uname -m)" != x86_64 || fast+=(-msse4.1)
# HOST_CC and not CC: the package's make gives CC as the PS3's compiler. -ffp-contract=off: no a*b+c in one step, on any machine.
"${HOST_CC:-gcc}" -std=c11 "${fast[@]}" -ffp-contract=off -Wall -Wextra -Wno-unused-function -Wno-sign-compare -Wno-missing-field-initializers -I"$port/host" -I"$src" -o "$work/make-files" "$port/make-files.c" -lm
printf '%s\n' 'sprites' 'track 0' 'track 1' 'track 2' 'track 3' 'song 0' 'song 1' 'song 2' 'song 3' 'song 4' 'fast 1' 'fast 2' 'fast 3' 'fast 4' |
  xargs -P 3 -L 1 "$work/make-files" "$out"
if test "$1" = --list; then
  (cd "$out" && LC_ALL=C ls | xargs shasum -a 256) > "$port/romfs.sha256"
fi
