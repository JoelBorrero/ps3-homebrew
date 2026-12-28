# The checks of ticket 058 (easier rivals in the kart racer), read by tools/checks.sh, which runs the lanes and the common checks.
#   PRIVATE_WORDS=<word list> bash tools/lanes-container.sh --whole 'bash tools/checks.sh 058-easier-rivals'

SCOPE=(game/kart/src/bot.c game/kart/src/lineup.c game/kart/include/kart/lineup.h apps/kart/source/main.c
  'tests/host/kart_bot*_test.expected' 'tests/host/kart_levels*_test.*' 'tests/host/kart_lineup_test.*' tests/host/kart_sound_test.expected
  tests/kart/models.h 'tests/big-endian/kart_*.expected' tests/ps3-emulator/kart_rivals_frames/Makefile
  tests/ps3-emulator/kart_rivals_frames.expected docs/kart.md)
REMOVED_TESTS=()
NO_EXPECTED=()
# All of them hold races or sounds of rivals on easy or normal, whose table changes, or the new checks.
CHANGED_EXPECTED=(tests/host/kart_bot_test.expected tests/host/kart_bot_track2_test.expected tests/host/kart_levels_test.expected
  tests/host/kart_levels_track2_test.expected tests/host/kart_lineup_test.expected tests/host/kart_sound_test.expected
  tests/big-endian/kart_bot.expected tests/big-endian/kart_bot_track2.expected tests/big-endian/kart_sound.expected
  tests/ps3-emulator/kart_rivals_frames.expected)
# The longest first.
PACKAGES=('kart:HBKR00017:Kart Racer')
PS3_TESTS=(kart_rivals_frames kart_frames kart_packs_frames)

ticket_before() {
  local t n main=apps/kart/source/main.c rivals=tests/ps3-emulator/kart_rivals_frames.expected

  # The race itself, its replay and the hard level are the base's.
  git diff --quiet "$BASE" -- game/kart/src/race.c game/kart/src/kart.c game/kart/src/track.c game/kart/src/replay.c game/kart/src/sound.c \
    tests/kart/replay1.h tests/kart/replay1_hash.h tests/ps3-emulator/kart_frames.expected || bad "the race, the replay or its output changed"
  for t in kart_levels_test kart_levels_track2_test; do
    cmp -s <(git show "$BASE:tests/host/$t.expected" | grep '^hard:') <(grep '^hard:' "tests/host/$t.expected") || bad "the hard level changed in $t"
  done

  # Every lane has the same races: three on the first track, then the second one on the second track.
  cmp -s <(sed -n 's/^kart: hash //p' "$rivals") \
    <(sed -n 's/^hash //p' tests/host/kart_bot_test.expected; sed -n 's/^hash //p' tests/host/kart_bot_track2_test.expected | sed -n 2p) ||
    bad "the hashes of $rivals are not the host's"
  for t in bot bot_track2; do
    cmp -s <(grep '^hash ' "tests/host/kart_${t}_test.expected") <(grep '^hash ' "tests/big-endian/kart_$t.expected") || bad "kart_$t has other hashes on big-endian"
  done
  n=$(sed -n 's/^kart: done after \([0-9]*\) frames$/\1/p' "$rivals")
  test "${n:-999}" -le 418 || bad "kart_rivals_frames draws ${n:-no} frames, the base 418"

  # What no lane can see.
  grep -qE '^static int level = BOTS_EASY;' "$main" || bad "the first level of $main is not easy"
  grep -qE '\blevel = lineup_next_level\(' "$main" || bad "$main does not use lineup_next_level"
  grep -qxF '      if (rivals_text) add_centred(t, rivals_text, cx, cy + 12, 2, white);' "$main" || bad "$main does not show the level in the countdown"
  grep -qxF '      if (rivals_text) add_centred(t, rivals_text, cx, cy - 12, 2, white);' "$main" || bad "$main does not show the level in the results"
  grep -qF 'add_centred(t, "START: RACE AGAIN", cx, cy + 8, 2, white);' "$main" || bad "$main does not make room for the level in the results"
  grep -qF '"%s\nRIVALS\n%s", ready[p] ? "" : "UP/DN", level_names[level]' "$main" &&
    grep -qxF '      add_text(t, line, cx + SELECT_PORTRAIT / 2 + 8, y + 74, 2, white);' "$main" || bad "$main does not show the level in low views of the select"
  grep -qF '"%sRIVALS %s", ready[p] ? "" : "UP DOWN: ", level_names[level]' "$main" &&
    grep -qxF '      add_centred(t, line, cx, y + 40 + SELECT_PORTRAIT + 156, 2, white);' "$main" || bad "$main does not show the level in high views of the select"
  grep -qxF '    harder[p] = press[p] == LINEUP_UP ? 1 : press[p] == LINEUP_DOWN ? -1 : 0;' "$main" || bad "up is not harder and down not easier in $main"
  # A second call for a pad in one frame returns the centre: one call, in the loop that fills the array.
  test "$(grep -cF 'direction_press(' "$main")" -eq 2 || bad "$main reads a pad's direction more than once a frame"
  return 0
}

ticket_after() {
  local t
  for t in host/kart_bot_test.c host/kart_bot_track2_test.c host/kart_levels_test.c host/kart_levels_track2_test.c host/kart_lineup_test.c \
    host/kart_sound_test.c big-endian/kart_bot.c big-endian/kart_bot_track2.c big-endian/kart_sound.c \
    ps3-emulator/kart_rivals_frames ps3-emulator/kart_frames ps3-emulator/kart_packs_frames; do
    grep -qx "PASS tests/$t" "$LOGS/${t//\//.}.log" || bad "the ticket's test did not pass: tests/$t"
  done
  echo "seconds of the emulator jobs:"
  cat "$LOGS"/ps3-emulator.*.seconds || bad "a job has no seconds"
  return 0
}
