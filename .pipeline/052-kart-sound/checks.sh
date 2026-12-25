# The checks of ticket 052 (engine sound and music in the kart racer), read by tools/checks.sh, which runs the lanes and the common checks.
#   PRIVATE_WORDS=<word list> bash tools/lanes-container.sh --whole 'bash tools/checks.sh 052-kart-sound'

SCOPE=('engine/include/engine/mixer.h' 'engine/src/mixer.c' 'engine/ps3/extra/ticker.h' 'engine/ps3/extra/ticker.c'
  'engine/ps3/extra/audio.h' 'engine/ps3/extra/audio.c' 'engine/ps3/extra/pad.h'
  'game/kart/include/kart/sound.h' 'game/kart/src/sound.c' 'game/kart/src/music.c' 'apps/kart/source/main.c' 'apps/kart/Makefile'
  'tests/host/mixer_test.c' 'tests/big-endian/mixer_bytes.c' 'tests/host/kart_sound_test.*' 'tests/big-endian/kart_sound.*'
  'tests/ps3-emulator/ticker_thread*' 'tests/ps3-emulator/kart_frames.expected' 'tests/ps3-emulator/kart_rivals_frames.expected'
  'docs/kart.md' 'docs/input.md')
REMOVED_TESTS=()
NO_EXPECTED=()
# Both count the sounds that finished. The replay also prints the hash of its samples.
CHANGED_EXPECTED=('tests/ps3-emulator/kart_frames.expected' 'tests/ps3-emulator/kart_rivals_frames.expected')
# Input and Sound compiles ticker.c too.
PACKAGES=('kart:HBKR00017:Kart Racer' 'input:HBKR00013:Input and Sound')
PS3_TESTS=('kart_frames' 'kart_rivals_frames' 'kart_packs_frames' 'input_frames' 'ticker_thread')

ticket_before() {
  local f w sum main=apps/kart/source/main.c frames=tests/ps3-emulator/kart_frames.expected rivals=tests/ps3-emulator/kart_rivals_frames.expected
  w=$(mktemp -d) || { bad "cannot make a temporary folder"; return 0; }

  # The race, the rivals, the replay, the tracks and what other programs play are the base's.
  git diff --quiet "$BASE" -- game/kart/src/{kart,race,bot,replay,track,lineup,trig_table}.c \
    game/kart/include/kart/{kart,race,bot,replay,track,lineup,trig,fixed}.h tests/kart apps/input tests/host/kart_bot_test.expected \
    tests/ps3-emulator/input_frames.expected tests/ps3-emulator/kart_packs_frames.expected \
    || bad "the race, the rivals, the replay, the tracks or Input and Sound changed"
  for f in tests/host/mixer_test.c tests/big-endian/mixer_bytes.c; do # every old checksum is still there
    git show "$BASE:$f" | grep -oE '0x[0-9a-f]{8}u?' | sort -u > "$w/sums"
    test -s "$w/sums" || bad "the base's $f holds no checksum"
    while IFS= read -r sum; do grep -q "$sum" "$f" || bad "$f lost the checksum $sum"; done < "$w/sums"
  done

  # In the two changed outputs only the sounds' lines differ.
  for f in "$frames" "$rivals"; do
    cmp -s <(git show "$BASE:$f" | grep -vE '^kart: sounds? ') <(grep -vE '^kart: sounds? ' "$f") || bad "$f changed more than its lines about sounds"
  done

  # The same samples on host, big-endian and in the emulator.
  grep -E '^(engine|ground|thump|finish|tune of|race on|replay)[^%]* [0-9a-f]{16}' tests/host/kart_sound_test.expected > "$w/host"
  grep -E '^(engine|ground|thump|finish|tune of|race on|replay)[^%]* [0-9a-f]{16}' tests/big-endian/kart_sound.expected > "$w/big"
  { test "$(wc -l < "$w/host")" = 9 && cmp -s "$w/host" "$w/big"; } || bad "the samples' hashes are not the same nine on host and big-endian"
  f=$(sed -n 's/^kart: sound hash \([0-9a-f]\{16\}\)$/\1/p' "$frames")
  { test -n "$f" && grep -q "^replay: $f, " "$w/host"; } || bad "the replay's sound hash in $frames is not the host's"

  # What no lane can see: main.c calls the sounds only with the lock, prints nothing under it, and asks the tested rule about Square.
  awk '
    function wrong(what) { print what ", line " NR; found = 1; exit }
    /^ *ticker_lock\(\);$/ { if (held) wrong("a lock in a lock"); held = 1; next }
    /^ *ticker_unlock\(\);$/ { if (!held) wrong("an unlock too many"); held = 0; next }
    /^}/ && held { wrong("a lock that stays") }
    held && !/^ *kart_sound_[a-z]+\(.*\);$/ { wrong("more than calls of sound.c under the lock") }
    /^[^*]*kart_sound_(race|tick|select|pause|music)\(/ { if (!held) wrong("a call without the lock"); calls++ }
    END { if (!found && calls != 5) print calls + 0 " calls under the lock, not 5" }' "$main" > "$w/locks"
  ! grep -nE 'mixer_(play|loop_start|loop_set) *\(' "$main" > "$w/direct" || bad "$main changes the mixer itself, not through sound.c: $(head -n 1 "$w/direct")"
  test ! -s "$w/locks" || bad "$main: $(cat "$w/locks")"
  grep -qxF '  kart_sound_music(&sound, kart_sound_press(sound.music_on, lineup.players, square));' "$main" || bad "the select does not ask kart_sound_press"
  grep -qxF '    square[p] = (pads[lineup.pad[p]].pressed & INPUT_SQUARE) != 0;' "$main" || bad "the select does not read Square"
  test "$(grep -n 'ticker_stop();' "$main" | cut -d: -f1)" -lt "$(grep -n 'audio_close();' "$main" | cut -d: -f1)" || bad "the thread does not stop before the port closes"

  # No float in the game, and no undefined behaviour.
  for f in game/kart/src/*.c; do
    gcc -std=c11 -O2 -Wall -Wextra -Werror -mgeneral-regs-only -I engine/include -c "$f" -o "$w/o" || bad "$f does not build without float registers"
  done
  for f in mixer kart_sound; do
    { gcc -std=c11 -O2 -I engine/include -fsanitize=undefined -fno-sanitize-recover=all "tests/host/${f}_test.c" -lm -o "$w/ub" && "$w/ub" > "$w/out" 2>&1; } \
      || bad "${f}_test fails with UBSan: $(tail -n 1 "$w/out")"
  done
  rm -rf "$w"
  return 0
}

ticket_after() {
  local t
  for t in host/mixer_test.c host/kart_sound_test.c host/kart_replay_test.c host/kart_bot_test.c host/kart_lineup_test.c big-endian/mixer_bytes.c \
    big-endian/kart_sound.c big-endian/kart_replay.c ps3-emulator/kart_frames ps3-emulator/kart_rivals_frames ps3-emulator/kart_packs_frames \
    ps3-emulator/input_frames ps3-emulator/ticker_thread; do
    grep -qx "PASS tests/$t" "$LOGS/${t//\//.}.log" || bad "the ticket's test did not pass: tests/$t"
  done
  return 0
}
