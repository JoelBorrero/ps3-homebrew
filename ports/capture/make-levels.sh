#!/usr/bin/env bash
# Makes Capture the Flag's levels and the computer players' routes (ticket 053) with upstream's tools and the host's gcc, into
# an empty folder: ports/capture/levels holds the result, and the ticket's checks compare. About 25 s.
#   bash ports/capture/make-levels.sh <empty folder>
set -eu
test "$#" = 1 && test -d "$1" && test -z "$(ls -A "$1")" || { echo "usage: bash make-levels.sh <empty folder>" >&2; exit 2; }
port=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
out=$(cd "$1" && pwd -P)
src=$(mktemp -d)
trap 'rm -rf "$src"' EXIT
cp -R "$port/../../third_party/capture/." "$src/"
cd "$src"
git apply -p1 "$port/capture.patch"
PYTHONDONTWRITEBYTECODE=1 PYTHONPATH=$port python3 tools/ldtk_import.py assets/src/levels/arena.ldtk "$out" > levels.log ||
  { cat levels.log >&2; exit 1; }
rm core/selftest.c
"${CC:-gcc}" -O2 -std=gnu2x -Icore tools/navbuild.c core/*.c -o navbuild
printf '%s\0' "$out"/*.lvl | xargs -0 -P "${JOBS:-3}" -n 1 ./navbuild > nav.log || { cat nav.log >&2; exit 1; }
