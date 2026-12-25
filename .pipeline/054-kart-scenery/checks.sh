# The checks of ticket 054 (things beside the road in the kart racer), read by tools/checks.sh, which runs the lanes and the common checks.
#   PRIVATE_WORDS=<word list> bash tools/lanes-container.sh --whole 'bash tools/checks.sh 054-kart-scenery'

SCOPE=('apps/kart/source/props.h' 'apps/kart/source/props.c' 'apps/kart/source/main.c' 'engine/ps3/extra/audio.c' 'engine/ps3/extra/audio.h'
  'tests/host/kart_props_test.*' 'tests/ps3-emulator/kart_frames.expected' 'docs/kart.md' 'docs/input.md')
REMOVED_TESTS=()
NO_EXPECTED=()
# The replay build prints one more line for each track.
CHANGED_EXPECTED=('tests/ps3-emulator/kart_frames.expected')
# Input and Sound compiles audio.c too.
PACKAGES=('kart:HBKR00017:Kart Racer' 'input:HBKR00013:Input and Sound')
PS3_TESTS=('kart_frames' 'kart_rivals_frames' 'kart_packs_frames' 'input_frames')

ticket_before() {
  local f w main=apps/kart/source/main.c frames=tests/ps3-emulator/kart_frames.expected host=tests/host/kart_props_test.expected
  local line='^kart: things [0-9]+ vertices [0-9]+ places [0-9a-f]{8}$'
  w=$(mktemp -d) || { bad "cannot make a temporary folder"; return 0; }

  # Only the picture changed: the race, the sounds, the tracks' geometry, the packs and the shaders are the base's.
  git diff --quiet "$BASE" -- game/kart tests/kart assets/packs apps/kart/source/scene.c apps/kart/source/scene.h apps/kart/source/packs.c \
    apps/kart/source/packs.h apps/kart/shaders apps/split/shaders apps/input \
    || bad "the race, the sounds, the tracks, the packs or the shaders changed"
  git diff --quiet "$BASE" -- tests/host/kart_scene_test.c tests/host/kart_sound_test.expected tests/host/kart_bot_test.expected \
    tests/ps3-emulator/kart_rivals_frames.expected tests/ps3-emulator/kart_packs_frames.expected tests/ps3-emulator/input_frames.expected \
    || bad "an older test or its output changed"

  # The replay's output is the base's and the two new lines, which are the host's: the PS3 has the same objects in the same places.
  cmp -s <(git show "$BASE:$frames") <(grep -vE "$line" "$frames") || bad "$frames changed more than its lines about things beside the road"
  grep -E "$line" "$frames" > "$w/ps3"
  { test "$(wc -l < "$w/ps3")" = 2 && cmp -s "$w/ps3" "$host"; } || bad "the two lines about things beside the road are not the same in $host and $frames"

  # What no lane can see: every view draws the chosen track's things, before the karts, without those between its camera and its kart.
  grep -qxF '  const int n = props_runs(props[track].list, props[track].count, kart->x, kart->z, cosf(kart->heading), sinf(kart->heading), runs);' "$main" \
    || bad "$main does not ask props_runs for the chosen track and the view's kart"
  grep -qxF '  for (int i = 0; i < n; i++) rsxDrawVertexArray(context, GCM_TYPE_TRIANGLES, (u32)runs[i].first, (u32)runs[i].count);' "$main" \
    || bad "$main does not draw every run"
  grep -qxF '  bind_mesh(context, props[track].vertex_offset);' "$main" || bad "$main does not draw the chosen track's things"
  grep -qF ' props[track].palette.offset, ' "$main" || bad "$main does not take the chosen track's colours"
  awk '$0 == "    draw_props(context, &view_proj, &identity, &poses[p]);" { props = NR } /^ +draw_kart\(context, / { kart = NR } END { exit !(props && kart > props) }' "$main" \
    || bad "$main does not draw the things of each view before its karts"
  ! grep -rnE 'input: error audio' engine apps/input apps/kart docs/input.md docs/kart.md > "$w/old" || bad "audio.c's errors still have another name: $(head -n 1 "$w/old")"
  grep -qF 'audio: error %s %08x' engine/ps3/extra/audio.c || bad "audio.c does not print audio: error"

  # No undefined behaviour and nothing read or written outside its place.
  for f in undefined address; do
    { gcc -std=c11 -O2 -I engine/include -fsanitize=$f -fno-sanitize-recover=all tests/host/kart_props_test.c -lm -o "$w/$f" && "$w/$f" > "$w/out" 2>&1; } \
      || bad "kart_props_test fails with -fsanitize=$f: $(tail -n 1 "$w/out")"
  done
  rm -rf "$w"
  return 0
}

ticket_after() {
  local t
  for t in host/kart_props_test.c host/kart_scene_test.c host/kart_replay_test.c host/kart_bot_test.c host/kart_sound_test.c \
    ps3-emulator/kart_frames ps3-emulator/kart_rivals_frames ps3-emulator/kart_packs_frames ps3-emulator/input_frames; do
    grep -qx "PASS tests/$t" "$LOGS/${t//\//.}.log" || bad "the ticket's test did not pass: tests/$t"
  done
  return 0
}
