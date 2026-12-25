# The checks of ticket 049 (a second track, and a choice of track), read by tools/checks.sh, which runs the lanes and the common checks.
#   PRIVATE_WORDS=<word list> bash tools/lanes-container.sh --whole 'bash tools/checks.sh 049-second-track'

SCOPE=('game/kart/src/track.c' 'game/kart/include/kart/track.h' 'game/kart/src/lineup.c' 'game/kart/include/kart/lineup.h'
  'apps/kart/source/main.c' 'apps/kart/source/scene.c' 'apps/kart/source/scene.h' 'apps/kart/Makefile' 'docs/kart.md'
  'tests/kart/autopilot.c' 'tests/kart/levels.c' 'tests/host/kart_replay_test.c' 'tests/host/kart_track_test.c' 'tests/host/kart_laps_test.c'
  'tests/host/kart_bot_test.c' 'tests/host/kart_levels_test.c' 'tests/host/kart_lineup_test.*' 'tests/host/kart_bot_track2_test.*'
  'tests/host/kart_levels_track2_test.*' 'tests/host/kart_cuts_test.c' 'tests/host/kart_scene_test.c' 'tests/big-endian/kart_bot_track2.*'
  'tests/ps3-emulator/kart_rivals_frames/Makefile' 'tests/ps3-emulator/kart_rivals_frames.expected')
REMOVED_TESTS=()
NO_EXPECTED=('tests/host/kart_cuts_test.c' 'tests/host/kart_scene_test.c')
# The rivals' test gets a fourth race, on the new track. The line-up test prints its number of checks, which grew.
CHANGED_EXPECTED=('tests/ps3-emulator/kart_rivals_frames.expected' 'tests/host/kart_lineup_test.expected')
PACKAGES=('kart:HBKR00017:Kart Racer')
PS3_TESTS=('kart_frames' 'kart_packs_frames' 'kart_rivals_frames')

ticket_before() {
  local f w keep rivals=tests/ps3-emulator/kart_rivals_frames.expected
  w=$(mktemp -d) || { bad "cannot make a temporary folder"; return 0; }

  # The race, the rivals, the replay and the older tests' outputs are the base's.
  git diff --quiet "$BASE" -- game/kart/src/{kart,race,bot,replay,trig_table}.c game/kart/include/kart/{kart,race,bot,replay,trig,fixed}.h \
    tests/kart/models.h tests/kart/replay1.h tests/kart/replay1_hash.h tests/host/kart_bot_test.expected tests/host/kart_levels_test.expected \
    tests/big-endian/kart_bot.expected tests/ps3-emulator/kart_frames.expected tests/ps3-emulator/kart_packs_frames.expected \
    || bad "the race, the rivals, the replay or an older expected output changed"

  # The rivals' test keeps every line of its first three races: all but the last two, which count sounds and frames.
  git show "$BASE:$rivals" > "$w/old" || bad "the base has no $rivals"
  keep=$(($(wc -l < "$w/old") - 2))
  { test "$keep" -gt 40 && cmp -s <(head -n "$keep" "$w/old") <(head -n "$keep" "$rivals"); } || bad "$rivals does not keep the lines of its three old races"

  # The new track's hashes: the same three on host and big-endian, and the second one in the emulator's fourth race.
  for f in host/kart_bot_track2_test big-endian/kart_bot_track2; do
    grep -oE 'hash [0-9a-f]{16}$' "tests/$f.expected" > "$w/$(basename "$f")"
    test "$(wc -l < "$w/$(basename "$f")")" = 3 || bad "tests/$f.expected does not hold 3 hashes"
  done
  cmp -s "$w/kart_bot_track2_test" "$w/kart_bot_track2" || bad "the new track's hashes differ between host and big-endian"
  grep -oE 'hash [0-9a-f]{16}$' "$rivals" > "$w/rivals"
  test "$(wc -l < "$w/rivals")" = 4 || bad "$rivals does not hold 4 hashes"
  test "$(sed -n 4p "$w/rivals")" = "$(sed -n 2p "$w/kart_bot_track2_test")" || bad "the emulator's fourth race has another hash than the host's"

  # The program asks the tested rule who may change the track, and nothing else writes it but the rivals' test.
  test "$(grep -cE '^ *track = ' apps/kart/source/main.c)" = 2 || bad "main.c sets the track in other places than the select and the rivals' test"
  grep -q '  track = lineup_next_track(track, TRACKS, lineup.players, ready, triangle);' apps/kart/source/main.c || bad "the select does not ask lineup_next_track"

  # No float in the race, and no undefined behaviour.
  for f in game/kart/src/*.c; do
    gcc -std=c11 -O2 -Wall -Wextra -Werror -mgeneral-regs-only -I engine/include -c "$f" -o "$w/o" || bad "$f does not build without float registers"
  done
  for f in kart_track kart_laps kart_lineup kart_bot_track2 kart_levels_track2 kart_cuts kart_scene; do
    gcc -std=c11 -O2 -I engine/include -fsanitize=undefined -fno-sanitize-recover=all "tests/host/${f}_test.c" -lm -o "$w/ub" && "$w/ub" > "$w/out" 2>&1 \
      || bad "${f}_test fails with UBSan: $(tail -n 1 "$w/out")"
  done
  gcc -std=c11 -O2 -Wall -Wextra -Werror tests/kart/levels.c -o "$w/levels" || bad "tests/kart/levels.c does not build"
  gcc -std=c11 -O2 -Wall -Wextra -Werror tests/kart/autopilot.c -o "$w/autopilot" || bad "tests/kart/autopilot.c does not build"
  "$w/autopilot" | grep -qi "$(sed -n 's/.*KART_REPLAY1_HASH 0x\([0-9a-fA-F]*\)ULL.*/\1/p' tests/kart/replay1_hash.h)" || bad "the autopilot does not give the committed replay's hash"
  rm -rf "$w"
  return 0
}

ticket_after() {
  local t
  for t in host/kart_track_test.c host/kart_laps_test.c host/kart_cuts_test.c host/kart_scene_test.c host/kart_lineup_test.c host/kart_replay_test.c \
    host/kart_bot_test.c host/kart_bot_track2_test.c host/kart_levels_test.c host/kart_levels_track2_test.c big-endian/kart_bot.c \
    big-endian/kart_bot_track2.c big-endian/kart_replay.c ps3-emulator/kart_rivals_frames ps3-emulator/kart_frames ps3-emulator/kart_packs_frames; do
    grep -qx "PASS tests/$t" "$LOGS/${t//\//.}.log" || bad "the ticket's test did not pass: tests/$t"
  done
  return 0
}
