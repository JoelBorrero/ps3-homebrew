#!/usr/bin/env bash
# Checks for ticket 013 (Input, sound, timing). Run from anywhere in the repo, on Linux x86-64 (on the owner's Mac:
# inside the lanes container, see 01-plan.md):
#   PRIVATE_WORDS=<word list> bash .pipeline/013-input-sound-timing/checks.sh
# Prints one FAIL line per problem, then ALL CHECKS PASSED or CHECKS FAILED.
# Needs the PS3 SDK (tools/ps3dev-setup.sh), RPCS3 (tools/rpcs3-setup.sh)
# and python3. Takes several minutes.
# Check 6 greps a private word list kept outside the repo, because it names what it looks for. Unset or missing is a
# failure, never a pass. It prints file names only, never the matching text.
set -u
cd "$(git rev-parse --show-toplevel)" || exit 2
REPO=$PWD
T=.pipeline/013-input-sound-timing
BASE=$(awk '/^base_sha:/ {print $2; exit}' "$T/01-plan.md")
WORDS=${PRIVATE_WORDS:-}
L=$(mktemp -d /var/tmp/checks013.XXXXXX)
export TMPDIR="$L/tmp"
fail=0
bad() { echo "FAIL: $*"; fail=1; }
mkdir -p "$TMPDIR"

# 1. New files exist and are not empty; the portable modules include only standard headers and engine/
A=apps/input
for f in engine/src/input.c engine/include/engine/input.h engine/src/fixedstep.c engine/include/engine/fixedstep.h \
  engine/src/mixer.c engine/include/engine/mixer.h engine/ps3/extra/pad.c engine/ps3/extra/pad.h engine/ps3/extra/audio.c engine/ps3/extra/audio.h \
  tests/host/input_test.c tests/host/fixedstep_test.c tests/host/mixer_test.c tests/big-endian/mixer_bytes.c \
  $A/Makefile $A/source/main.c tests/ps3-emulator/input_frames/Makefile tests/ps3-emulator/input_frames.expected docs/input.md; do
  test -s "$f" || bad "missing or empty: $f"
done
ls $A/shaders/*.vcg > /dev/null 2>&1 && ls $A/shaders/*.fcg > /dev/null 2>&1 || bad "$A/shaders has no .vcg and .fcg shaders"
for m in input fixedstep mixer; do
  grep -hE '^[[:space:]]*#[[:space:]]*include' engine/src/$m.c engine/include/engine/$m.h 2> /dev/null \
    | grep -vE '#[[:space:]]*include[[:space:]]*(<(stdint|stddef|string|limits)\.h>|"engine/[a-z0-9_]+\.h")' \
    | grep -q . && bad "$m includes headers other than stdint, stddef, string, limits and engine/"
done
nocomments() { gcc -fpreprocessed -dD -E -P "$1" 2> /dev/null; }
for f in engine/src/fixedstep.c engine/src/input.c; do
  nocomments "$f" | grep -qwE 'float|double' && bad "$f uses floating point"
done
nocomments engine/src/mixer.c > "$L/mixer.nc"
awk '/^[a-z].*[^a-z_]synth_blip *\(/ && !/; *$/ {f=1} f {print} f && /^}/ {exit}' "$L/mixer.nc" > "$L/blip.c"
test -s "$L/blip.c" || bad "engine/src/mixer.c does not define synth_blip"
grep -qwE 'float|double|sinf?|cosf?' "$L/blip.c" && bad "synth_blip uses floating point"
grep -qE 'std=gnu' tools/host-lane.sh tools/big-endian-lane.sh apps/input/Makefile && bad "a build of the mixer uses -std=gnu*"

# 2. Lanes
lane() { # <script> <log> <expected last line>
  if bash "tools/$1" > "$L/$2" 2>&1; then
    tail -n 1 "$L/$2" | grep -qx "$3" || bad "tools/$1 does not end '$3' (log: $L/$2)"
  else
    bad "tools/$1 failed (log: $L/$2)"
  fi
}
lane host-lane.sh host.log 'host lane: 25 passed, 0 failed'
for t in input_test fixedstep_test mixer_test; do
  grep -qE "^PASS .*$t" "$L/host.log" || bad "the host lane did not pass $t"
done
lane big-endian-lane.sh be.log 'big-endian lane: 21 passed, 0 failed'
grep -qE '^PASS .*mixer_bytes' "$L/be.log" || bad "the big-endian lane did not pass mixer_bytes"
lane ps3-emulator-lane.sh emu.log 'ps3-emulator lane: 7 passed, 0 failed'
for t in hello_frames triangle_frames sprites_frames basics3d_frames split_frames input_frames; do
  grep -qE "^PASS .*$t\$" "$L/emu.log" || bad "the emulator lane did not pass $t"
done
printf 'input: start\ninput: audio simulated\ninput: sound played\ninput: frame 60\ninput: frame 120\ninput: frame 180\ninput: frame 240\ninput: frame 300\ninput: done after 300 frames, sound finished\n' \
  | cmp -s - tests/ps3-emulator/input_frames.expected || bad "tests/ps3-emulator/input_frames.expected is not the planned output"
grep -qE 'INPUT_TEST_FRAMES[[:space:]]*:=[[:space:]]*300' tests/ps3-emulator/input_frames/Makefile \
  || bad "input_frames/Makefile does not set INPUT_TEST_FRAMES := 300"

# 3. The apps: normal and package builds in a copy, and a normal run of Input and Sound until the timeout
mkdir -p "$L/copy"
cp -r apps engine tools "$L/copy/"
find "$L/copy" -name build -type d -prune -exec rm -rf {} +
for app in hello triangle sprites basics3d split input; do
  if ( unset PS3DEV PSL1GHT HELLO_TEST_FRAMES TRIANGLE_TEST_FRAMES SPRITES_TEST_FRAMES SPRITES_TIME_WINDOW BASICS3D_TEST_FRAMES SPLIT_TEST_FRAMES SPLIT_TEST_VIEWPORTS INPUT_TEST_FRAMES; \
    source tools/ps3dev-env.sh && make -C "$L/copy/apps/$app" && make -C "$L/copy/apps/$app" pkg ) > "$L/app-$app.log" 2>&1; then
    for f in "$app.self" "$app.pkg" "$app.gnpdrm.pkg"; do test -s "$L/copy/apps/$app/$f" || bad "the $app build made no $f"; done
  else
    bad "make or make pkg failed in a copy of apps/$app (log: $L/app-$app.log)"
  fi
done
grep -q -- '-Werror' apps/input/Makefile || bad "apps/input/Makefile does not build with -Werror"
if test -s "$L/copy/apps/input/input.self"; then
  bash tools/rpcs3-run.sh "$L/copy/apps/input/input.self" 20 > "$L/run.log" 2>&1
  test "$(tail -n 1 "$L/run.log")" = 'rpcs3: timeout' || bad "the normal input.self does not run until the timeout (log: $L/run.log)"
  awk '/^--- TTY ---$/ {s=1; next} /^--- end TTY ---$/ {s=0} s' "$L/run.log" > "$L/run.tty"
  for l in 'input: start' 'input: frame 60' 'input: error audio audioInit 80010002'; do
    grep -qx "$l" "$L/run.tty" || bad "the normal build does not print '$l'"
  done
  grep 'input: error' "$L/run.tty" | grep -vqx 'input: error audio audioInit 80010002' \
    && bad "the normal build prints another error: $(grep 'input: error' "$L/run.tty" | grep -vx 'input: error audio audioInit 80010002' | head -1)"
fi
src="apps/input/source/*.c engine/ps3/extra/pad.c engine/ps3/extra/audio.c"
for p in sysUtilRegisterCallback ioPadInit ioPadGetInfo ioPadGetData ioPadEnd audioInit audioPortOpen audioPortStart \
  audioGetPortConfig audioPortStop audioPortClose audioQuit AUDIO_PORT_2CH AUDIO_BLOCK_16 audio_ring_due input_update \
  input_take input_from_pad ANA_L_H fixedstep_advance mixer_render mixer_play synth_blip viewport_layout text_layout \
  sysGetTimebaseFrequency INPUT_SELECT INPUT_START; do
  grep -q "$p" $src || bad "the input source has no $p"
done
grep -qE 'sysProcessExit\( *0 *\)' apps/input/source/*.c || bad "the app does not call sysProcessExit(0)"
for v in 'TITLE[[:space:]]*:=[[:space:]]*Input and Sound' 'APPID[[:space:]]*:=[[:space:]]*HBKR00013' \
  'CONTENTID[[:space:]]*:=[[:space:]]*UP0001-HBKR00013_00-0000000000000000'; do
  grep -qE "$v" apps/input/Makefile || bad "apps/input/Makefile lacks '$v'"
done
for f in apps/hello apps/triangle apps/sprites apps/basics3d apps/split engine/ps3/video.c engine/ps3/video.h; do
  git diff --quiet "$BASE" -- "$f" || bad "$f changed"
done

# 4. Docs and licence row
for h in Build 'What it shows' Controls Sound Timing Checklist; do
  grep -qx "## $h" docs/input.md 2> /dev/null || bad "docs/input.md has no '## $h'"
done
grep -qiE 'audio' docs/rpcs3.md || bad "docs/rpcs3.md does not mention the audio limit"
grep -E '^\|' docs/third-party.md | grep -i psl1ght | grep -q '013' || bad "docs/third-party.md: the PSL1GHT row does not name 013"

# 5. No personal data or email address (file names only); no audio files; no build output; the only binaries are the reference PNGs and 014's test inputs
if test -n "$WORDS" && test -f "$WORDS"; then
  hits=$(grep -rliEf "$WORDS" --exclude-dir=.git . | tr '\n' ' ')
  test -z "$hits" || bad "personal data in: $hits"
else
  bad "PRIVATE_WORDS is unset or not a file"
fi
hits=$(grep -rlE '[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[a-z]{2,}' --exclude-dir=.git . | tr '\n' ' ')
test -z "$hits" || bad "email address in: $hits"
out=""
while IFS= read -r f; do
  test -f "$f" || continue
  case "$f" in
    docs/images/triangle-reference.png | docs/images/sprites-reference.png | docs/images/basics3d-reference.png | docs/images/split-reference.png) continue ;;
    tests/assets/*.png | tests/assets/*.glb) continue ;;
    *.o | *.a | *.so | *.elf | *.self | *.pkg | *.vpo | *.fpo | *.gz | *.tgz | *.AppImage | *.PUP | *.pup | *.png | *.PNG | *.wav | *.WAV | *.ogg | *.mp3 | *.raw | */build/* | build/*)
      out="$out $f"; continue ;;
  esac
  test "$(head -c 4 "$f" | od -An -tx1 | tr -d ' \n')" = 7f454c46 && out="$out $f"
done < <( { git ls-files; git ls-files --others --exclude-standard; } | sort -u)
test -z "$out" || bad "binaries or build output in the repo:$out"
test -z "$(find apps tests engine -name build -type d 2> /dev/null)" || bad "build folders left in the repo"
test -z "$(find . -name __pycache__ -not -path './.git/*' 2> /dev/null)" || bad "__pycache__ left in the repo"
test -z "$(find apps tests engine \( -name '*.self' -o -name '*.elf' -o -name '*.pkg' -o -name '*.vpo' -o -name '*.fpo' \) 2> /dev/null)" \
  || bad "build outputs left in the repo folder"

# 6. Only files in scope changed since base_sha (this ticket's folder excluded)
allowed='^(engine/src/(input|fixedstep|mixer)\.c|engine/include/engine/(input|fixedstep|mixer)\.h|engine/ps3/extra/(pad|audio)\.[ch]|apps/input/(Makefile|source/[a-z0-9_]+\.[ch]|shaders/[a-z0-9_]+\.(vcg|fcg))|tests/host/(input|fixedstep|mixer)_test\.c|tests/big-endian/mixer_bytes\.c|tests/ps3-emulator/(input_frames/Makefile|input_frames\.expected)|docs/(input|rpcs3|third-party)\.md)$'
if test -n "$BASE" && git rev-parse -q --verify "$BASE^{commit}" > /dev/null; then
  changed=$( { git diff --name-only "$BASE" -- . ":(exclude)$T"; git ls-files --others --exclude-standard -- . ":(exclude)$T"; } | sort -u)
  out=$(printf '%s\n' "$changed" | grep -vE "$allowed" | tr '\n' ' ' | sed 's/ *$//')
  test -z "$out" || bad "files outside scope: $out"
else
  bad "base_sha in $T/01-plan.md is not a commit"
fi

cd "$REPO" || true
if test "$fail" = 0; then echo "ALL CHECKS PASSED"; rm -rf "$L"; else echo "CHECKS FAILED (logs in $L)"; exit 1; fi
