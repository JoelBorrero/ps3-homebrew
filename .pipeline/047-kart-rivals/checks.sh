# The checks of ticket 047 (computer rivals in the kart racer), read by tools/checks.sh, which runs the lanes and the common checks.
#   PRIVATE_WORDS=<word list> bash tools/lanes-container.sh --whole 'bash tools/checks.sh 047-kart-rivals'

SCOPE=('game/kart/src/bot.c' 'game/kart/include/kart/bot.h' 'game/kart/src/lineup.c' 'game/kart/include/kart/lineup.h'
  'apps/kart/source/main.c' 'apps/kart/Makefile' 'docs/kart.md' 'tests/kart/models.h' 'tests/kart/levels.c'
  'tests/host/kart_bot_test.*' 'tests/host/kart_levels_test.*' 'tests/host/kart_lineup_test.*' 'tests/big-endian/kart_bot.*'
  'tests/ps3-emulator/kart_rivals_frames/Makefile' 'tests/ps3-emulator/kart_rivals_frames.expected')
REMOVED_TESTS=()
NO_EXPECTED=()
CHANGED_EXPECTED=()
PACKAGES=()
PS3_TESTS=()

ticket_before() {
  local f w n base with
  w=$(mktemp -d) || { bad "cannot make a temporary folder"; return 0; }

  # The race, its replay and the older tests' outputs are the base's.
  git diff --quiet "$BASE" -- game/kart/src/{kart,race,track,replay,trig_table}.c game/kart/include/kart/{kart,race,track,replay,trig,fixed}.h \
    tests/kart/autopilot.c tests/kart/replay1.h tests/kart/replay1_hash.h tests/ps3-emulator/kart_frames.expected \
    tests/ps3-emulator/kart_packs_frames.expected || bad "the race, its replay or an older expected output changed"

  # Every build drives the rivals in one place.
  test "$(grep -c 'bots_drive(&rivals' apps/kart/source/main.c)" = 1 || bad "main.c does not drive the rivals in exactly one place"
  grep -q 'bots_drive(&rivals, &race, lineup.players, inputs);' apps/kart/source/main.c || bad "main.c does not start the rivals after the players"

  # The same three hashes in all lanes.
  for f in tests/host/kart_bot_test.expected tests/big-endian/kart_bot.expected tests/ps3-emulator/kart_rivals_frames.expected; do
    grep -oE 'hash [0-9a-f]{16}$' "$f" > "$w/$(basename "$f")"
    test "$(wc -l < "$w/$(basename "$f")")" = 3 || bad "$f does not hold 3 hashes"
    cmp -s "$w/kart_bot_test.expected" "$w/$(basename "$f")" || bad "$f has other hashes than the host's"
  done

  # No float at all, and no undefined behaviour.
  for f in game/kart/src/*.c; do
    gcc -std=c11 -O2 -Wall -Wextra -Werror -mgeneral-regs-only -I engine/include -c "$f" -o "$w/o" || bad "$f does not build without float registers"
  done
  for f in kart_bot_test kart_levels_test kart_lineup_test; do
    gcc -std=c11 -O2 -fsanitize=undefined -fno-sanitize-recover=all "tests/host/$f.c" -lm -o "$w/ub" && "$w/ub" > "$w/out" 2>&1 \
      && cmp -s "$w/out" "tests/host/$f.expected" || bad "$f fails with UBSan: $(tail -n 1 "$w/out")"
  done
  gcc -std=c11 -O2 -Wall -Wextra -Werror tests/kart/levels.c -o "$w/levels" || bad "tests/kart/levels.c does not build"

  # What three rivals cost on the PS3's kind of processor: the same 600 ticks with bots_drive called once and twice a tick (a second call
  # decides the same again), so that only its cost differs.
  cat > "$w/cost.c" <<END
#include <stdlib.h>
#include "$PWD/game/kart/src/bot.c"
#include "$PWD/game/kart/src/kart.c"
#include "$PWD/game/kart/src/race.c"
#include "$PWD/game/kart/src/track.c"
#include "$PWD/game/kart/src/trig_table.c"
int main(int argc, char **argv) {
  static struct track t;
  static struct race r;
  static struct bots b;
  struct kart_input in[RACE_MAX_KARTS] = {{1, 0, 0}, {1, 0, 0}, {1, 0, 0}, {1, 0, 0}};
  const int calls = argc > 1 ? atoi(argv[1]) : 0;
  track_init(&t);
  race_init(&r, &t, RACE_MAX_KARTS);
  bots_init(&b, &t, BOTS_NORMAL, 1);
  r.state = RACE_RACING;
  for (int n = 0; n < 600; n++) {
    for (int c = 0; c < calls; c++) bots_drive(&b, &r, 1, in);
    race_step(&r, in);
  }
  return r.tick == 600 ? 0 : 1;
}
END
  count() { qemu-ppc64 -one-insn-per-tb -d exec -D /dev/stderr "$w/cost" "$@" 2>&1 > /dev/null | grep -c '^Trace'; }
  if powerpc64-linux-gnu-gcc -std=c11 -O2 -mcpu=cell -static "$w/cost.c" -o "$w/cost"; then
    with=$(count 2)
    base=$(count 1)
    n=$(((with - base) / 600))
    echo "three rivals: $n PowerPC instructions a tick"
    { test "$n" -gt 0 && test "$n" -le 2000; } || bad "three rivals take $n instructions a tick (at most 2,000)"
  else
    bad "the cost program does not build"
  fi
  rm -rf "$w"
  return 0
}

ticket_after() {
  local t
  for t in host/kart_bot_test.c host/kart_levels_test.c host/kart_lineup_test.c host/kart_replay_test.c host/kart_laps_test.c \
    big-endian/kart_bot.c big-endian/kart_replay.c ps3-emulator/kart_rivals_frames ps3-emulator/kart_frames ps3-emulator/kart_packs_frames; do
    grep -qx "PASS tests/$t" "$LOGS/${t//\//.}.log" || bad "the ticket's test did not pass: tests/$t"
  done
  return 0
}
