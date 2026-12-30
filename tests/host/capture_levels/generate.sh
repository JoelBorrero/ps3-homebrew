#!/usr/bin/env bash
# Plays Capture the Flag's computer players (ticket 059) and writes what they did to <out dir>/matches.inc, for main.c. Upstream's
# files are C23, which the lane's C11 does not build, so they are built and run here, from a patched copy in <out dir>.
# HARD must be upstream's computer: a second program has upstream's own bot.c, bot.h and cpu.c and must print the same lines.
#   bash tests/host/capture_levels/generate.sh [--build] <out dir>       --build: only the two programs, matches and upstream
set -eu
build=
if test "${1:-}" = --build; then build=1; shift; fi
test "$#" = 1 && test -d "$1" || { echo "usage: bash generate.sh [--build] <out dir>" >&2; exit 2; }
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
repo=$(cd "$here/../../.." && pwd -P)
out=$(cd "$1" && pwd -P)
up=$repo/third_party/capture
mkdir "$out/src"
cp -R "$up/core" "$up/platform" "$out/src/"
(cd "$out/src" && git apply -p1 --include='core/*' --include='platform/common/*' "$repo/ports/capture/capture.patch")
if cmp -s "$out/src/core/bot.c" "$up/core/bot.c"; then
  echo "generate: git apply changed nothing, as it does in a git repo: use an <out dir> outside" >&2
  exit 1
fi
cp -R "$out/src" "$out/up"
cp "$up/core/bot.c" "$up/core/bot.h" "$out/up/core/"
cp "$up/platform/common/cpu.c" "$out/up/platform/common/"
program() { # <sources> <program>
  local c=$1/core
  ${LEVELS_CC:-gcc} -O2 -std=gnu2x -Wall -Wextra -Werror -I"$c" -I"$1/platform/common" -o "$out/$2" "$here/program/matches.c" \
    "$1/platform/common/cpu.c" "$c/bot.c" "$c/game.c" "$c/level.c" "$c/player.c" "$c/body.c"
}
program "$out/src" matches &
program "$out/up" upstream
wait "$!"
test -z "$build" || exit 0
# Forest has Arena's routes, so only the runs against nobody play it.
play() { STAGES=$2 "$out/$1" "$repo/ports/capture/levels" 2 1 "${@:3}"; }
{ play matches 6 E3 EN EX; play matches 7 E-; } > "$out/easy.txt" &
easy=$!
{ play matches 6 N3 NH; play matches 7 N-; } > "$out/normal.txt"
wait "$easy"
play upstream 6 H3 HX > "$out/upstream.txt" &
hard=$!
play matches 6 H3 HX > "$out/hard.txt"
wait "$hard"
diff "$out/upstream.txt" "$out/hard.txt" || { echo "generate: HARD is not upstream's computer" >&2; exit 1; }
cat "$out/easy.txt" "$out/normal.txt" "$out/hard.txt" | sed 's/.*/"&\\n"/' > "$out/matches.inc"
