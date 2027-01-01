#!/usr/bin/env bash
# Makes the game's files (ticket 063): the pictures (draw.py), and the tunes and sounds (synth.c, with the host's gcc or $HOST_CC).
# About 2 s. generate.sh of tests/switch-host/xlat_mallard runs this and compares the files with romfs.sha256.
#   bash ports/mallard/make-files.sh <empty folder>    makes audio/ and sheets/ there
#   bash ports/mallard/make-files.sh --list            makes them in a temporary folder and writes romfs.sha256 again: after a change
#                                                      of draw.py or synth.c, or of Hydra Harmonics' synth.c or sheets.py
set -eu
test "$#" = 1 || { echo "usage: bash make-files.sh <empty folder> | --list" >&2; exit 2; }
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
mkdir "$out/audio" "$out/sheets"
export PYTHONDONTWRITEBYTECODE=1
python3 "$port/draw.py" "$out/sheets" &
sheets=$!
# HOST_CC and not CC: the package's make gives CC as the PS3's compiler.
"${HOST_CC:-gcc}" -std=c11 -O2 -Wall -Wextra -Werror -o "$work/synth" "$port/synth.c"
"$work/synth" "$out/audio"
wait "$sheets"
if test "$1" = --list; then
  (cd "$out" && find audio sheets -type f | LC_ALL=C sort | xargs shasum -a 256) > "$port/romfs.sha256"
fi
