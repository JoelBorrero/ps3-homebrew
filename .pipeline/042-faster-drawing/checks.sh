#!/usr/bin/env bash
# Checks for ticket 042 (faster drawing). Run inside the lanes container with ps3dev-opt at /opt and devkitPro's volume at
# /opt/devkitpro:  PRIVATE_WORDS=<word list> bash .pipeline/042-faster-drawing/checks.sh
set -u
cd "$(git rev-parse --show-toplevel)" || exit 2
T=.pipeline/042-faster-drawing
BASE=$(awk '/^base_sha:/ {print $2; exit}' "$T/01-plan.md")
WORDS=${PRIVATE_WORDS:-}
L=$(mktemp -d /var/tmp/checks042.XXXXXX)
export TMPDIR="$L/tmp" PYTHONDONTWRITEBYTECODE=1
mkdir -p "$TMPDIR"
fail=0
bad() { echo "FAIL: $*"; fail=1; }

before=$(git status --porcelain --untracked-files=all --ignored apps ports third_party tests translator tools engine)

# 1. Files, lists and docs
S=tests/switch-ps3-emulator
for f in apps/sdlrender/source/picture.{c,h} tests/{host,big-endian}/picture_test.{c,expected} tests/switch/sdlcolours/{Makefile,source/main.c} \
  tests/switch-host/xlat_sdlcolours/{generate.sh,main.c,script.h} tests/switch-host/xlat_sdlcolours.expected $S/sdlcolours_frames{/Makefile,.expected}; do
  test -s "$f" || bad "missing or empty: $f"
done
test ! -e apps/breakout/source/rgba.c && test ! -e apps/breakout/source/rgba.h || bad "rgba.c or rgba.h is still there"
hits=$(grep -rlE 'rgba_to_argb|frame_convert|rgba\.[ch]\b' --exclude-dir=.git --exclude-dir=.pipeline . | grep -vx ./docs/assessment.md | tr '\n' ' ')
test -z "$hits" || bad "the conversion is still named in: $hits"
cmp -s tests/{host,big-endian}/picture_test.expected || bad "picture_test: the host and big-endian expected files differ"
cmp -s tests/switch-host/xlat_sdlcolours.expected $S/sdlcolours_frames.expected || bad "sdlcolours: the switch-host and PS3 expected files differ"
E=tests/switch-host/xlat_sdlcolours.expected
test "$(grep -cE '^frame [0-9]+ hash [0-9a-f]{16}$' "$E")" = 9 && test "$(sort -u -k4 "$E" | grep -c hash)" = 9 && test "$(tail -n 1 "$E")" = 'frames 400' \
  || bad "$E is not 9 different hashes and 400 frames"
P=tests/host/picture_test.expected
grep -q '^FAIL' "$P" && bad "$P has a failed check"
grep -qE '^     [0-9]+ frames: [0-9]+ through the picture hook, [0-9]+ with a picture drawn late, [0-9]+ with none noted; hash [0-9a-f]{16}$' "$P" \
  && grep -qx 'ok   many of each' "$P" || bad "$P does not have the counts of the random calls"
for l in vector-list lib-list nx-list sdl-list; do
  python3 translator/recomp.py --$l > "$L/$l.txt" 2>&1 || bad "recomp.py --$l failed"
  awk -v a="<!-- $l -->" -v b="<!-- /$l -->" '$0 == b {on=0} on && !/^```/ {print} $0 == a {on=1}' docs/translator.md | cmp -s - "$L/$l.txt" \
    || bad "docs/translator.md does not hold --$l's output"
done
grep -q '^## The picture hook (042)$' docs/translator.md || bad "docs/translator.md has no section on the picture hook"
for s in nothing 'clear noted' 'picture noted' 'picture kept'; do grep -q "^| $s |" docs/translator.md || bad "docs/translator.md's table has no state '$s'"; done
grep -q '^## The colour test program$' docs/sdlrender.md && grep -q '^## How a frame reaches the screen$' docs/sdlrender.md || bad "docs/sdlrender.md has no section on the colours or the frame"
grep -q 'only a screen confirms it' docs/breakout.md || bad "docs/breakout.md does not say that only a screen confirms the remap"
grep -q '^### After 042$' docs/starfall.md || bad "docs/starfall.md has no cost after 042"
grep -q '^## After 042' docs/assessment.md || bad "docs/assessment.md does not say that 029 is done here"
grep -q HSDL00042 apps/sdlrender/Makefile || bad "apps/sdlrender/Makefile has no HSDL00042"
test "$(grep -rl 'define RT_SDL_HOST_PICTURE' apps tests translator | sort | tr '\n' ' ')" = 'apps/sdlrender/source/guest.c tests/host/picture_test.c ' \
  || bad "RT_SDL_HOST_PICTURE is not defined in guest.c and picture_test.c alone"

# The slow parts, side by side, each with its own temporary folders and log. Their results are asserted in 3 and 4.
run() { local n=$1 t=$SECONDS rc=0; shift; "$@" > "$L/$n.log" 2>&1 || rc=$?; echo "$rc" > "$L/$n.rc"; echo "$n: exit $rc after $((SECONDS - t)) s"; }
R=$(printf '%s' "$PWD" | sed 's/ /\\ /g')
mkdir -p "$L/starfall" "$L/breakout" "$L/sdlcolours"
printf 'include %s/apps/starfall/Makefile\n' "$R" > "$L/starfall/Makefile"
printf 'include %s/apps/breakout/Makefile\n' "$R" > "$L/breakout/Makefile"
printf 'SDLRENDER_PROGRAM := sdlcolours\ninclude %s/apps/sdlrender/Makefile\n' "$R" > "$L/sdlcolours/Makefile"
package() ( source tools/ps3dev-env.sh > /dev/null 2>&1; cd "$1" && make pkg )
ps3() { local n=$1; shift; run "$n" env PS3_TESTS_DIR=$S PS3_TIMEOUT=300 bash tools/ps3-emulator-lane.sh "$@"; }
( run swhost env HOST_TIMEOUT=60 HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh; run host bash tools/host-lane.sh ) &
( run be bash tools/big-endian-lane.sh; run ps3x env PS3_TIMEOUT=300 bash tools/ps3-emulator-lane.sh \
  tests/ps3-emulator/xlat_cthreads tests/ps3-emulator/xlat_cthreads_lse tests/ps3-emulator/saves_disk ) &
( run starfall package "$L/starfall"; ps3 ps3a $S/nxhello_frames $S/breakout_frames $S/starfall_frames ) &
( run sdlcolours package "$L/sdlcolours"; ps3 ps3b $S/sdlcolours_frames $S/sdlaudio_frames $S/sdlinput_frames ) &
( ps3 ps3c $S/sdlsurface_frames $S/sdlrender_frames $S/sdlview_frames $S/sdlfiles_frames $S/sdlsave_frames; run breakout package "$L/breakout" ) &

# 2. Expected outputs unchanged (added files allowed); committed test files are what regenerate.sh makes
changed=$(git diff --name-only --diff-filter=a "$BASE" -- 'tests/translator/expected' 'tests/translator/generated' 'tests/host/*.expected' \
  'tests/big-endian/*.expected' 'tests/switch-host/*.expected' 'tests/switch-ps3-emulator/*.expected' 'tests/ps3-emulator/*.expected' | tr '\n' ' ')
test -z "$changed" || bad "generated or expected files changed: $changed"
mkdir -p "$L/regen"
{ git ls-files; git ls-files --others --exclude-standard; } | sort -u | while IFS= read -r f; do test ! -e "$f" || printf '%s\n' "$f"; done \
  | tar -cf - -T - | tar -xf - -C "$L/regen"
( cd "$L/regen" && bash tests/translator/regenerate.sh ) > "$L/regen.log" 2>&1 || bad "regenerate.sh failed (log: $L/regen.log)"
d=$(diff -rq tests "$L/regen/tests" 2>&1 | tr '\n' ' ')
test -z "$d" || bad "committed test files differ from regenerate.sh's output: $d"

# 3. The lanes, started above
wait
tests_in() { { find "$1" -mindepth 1 -maxdepth 1 -type f -name '*.c'; find "$1" -mindepth 1 -maxdepth 1 -type d; } | wc -l | tr -d ' '; }
n=$(tests_in tests/host)
test "$n" = 53 || bad "tests/host does not have 53 tests (52 + 1)"
tail -n 1 "$L/host.log" | grep -qx "host lane: $n passed, 0 failed" || bad "the host lane does not end 'host lane: $n passed, 0 failed' (log: $L/host.log)"
n=$(tests_in tests/big-endian)
test "$n" = 38 || bad "tests/big-endian does not have 38 tests (37 + 1)"
tail -n 1 "$L/be.log" | grep -qx "big-endian lane: $n passed, 0 failed" || bad "the big-endian lane does not end 'big-endian lane: $n passed, 0 failed' (log: $L/be.log)"
n=$(tests_in tests/switch-host)
test "$n" = 13 || bad "tests/switch-host does not have 13 tests (12 + 1)"
tail -n 1 "$L/swhost.log" | grep -qx "host lane: $n passed, 0 failed" || bad "the switch-host lane does not end 'host lane: $n passed, 0 failed' (log: $L/swhost.log)"
for h in host be swhost ps3x ps3a ps3b ps3c; do test "$(cat "$L/$h.rc")" = 0 || bad "$h failed (log: $L/$h.log)"; done
for t in ps3x:3 ps3a:3 ps3b:3 ps3c:5; do
  tail -n 1 "$L/${t%:*}.log" | grep -qx "ps3-emulator lane: ${t#*:} passed, 0 failed" || bad "a PS3 emulator lane failed (log: $L/${t%:*}.log)"
done
ne=$(find $S -mindepth 1 -maxdepth 1 -type d | wc -l | tr -d ' ')
test "$ne" = 11 && test "$(cat "$L"/ps3{a,b,c}.log | grep "^PASS $S/" | sort -u | wc -l | tr -d ' ')" = 11 || bad "the switch-ps3-emulator lane did not pass all 11 tests"

# 4. The packages; nothing built in the repo
git diff --quiet "$BASE" -- engine apps/nxhello apps/starfall ports third_party tools translator/recomp.py || bad "engine/, apps/{nxhello,starfall}, ports/, third_party/, tools/ or recomp.py changed"
for p in starfall:HSTF00040:Starfall breakout:HBKR00026:'Switch Breakout' sdlcolours:HSDL00042:'SDL2 colour test'; do
  IFS=: read -r name id title <<< "$p"
  test "$(cat "$L/$name.rc")" = 0 || bad "$name does not build its package (log: $L/$name.log)"
  for f in self pkg gnpdrm.pkg; do test -s "$L/$name/$name.$f" || bad "the build made no $name.$f"; done
  grep -aq "UP0001-${id}_00-0000000000000000" "$L/$name/$name.pkg" || bad "$name.pkg does not have its content id"
  grep -aq "$title" "$L/$name/build/pkg/PARAM.SFO" || bad "$name's title is not $title"
  grep -qx 'unsupported: 0' "$L/$name/build/gen/stats.txt" || bad "$name has unsupported instructions"
done
for name in starfall sdlcolours; do
  grep -q 'rt_sdl_host_picture' "$L/$name/build/$name.elf.map" || bad "the normal build of $name has no picture hook"
done
test "$(git status --porcelain --untracked-files=all --ignored apps ports third_party tests translator tools engine)" = "$before" || bad "a build or a test wrote files in the repo"

# 5. No personal data; nothing built in the repo
if test -n "$WORDS" && test -s "$WORDS"; then
  hits=$(grep -rliEf "$WORDS" --exclude-dir=.git . | tr '\n' ' ')
  test -z "$hits" || bad "personal data in: $hits"
else
  bad "PRIVATE_WORDS is unset, empty or not a file"
fi
hits=$( { grep -rlE '[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[a-z]{2,}' --exclude-dir=.git --exclude-dir=third_party .
  grep -rlE '[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[a-z]{2,}' third_party/starfall; } | tr '\n' ' ')
test -z "$hits" || bad "email address in: $hits"
test -z "$( { git ls-files; git ls-files --others --exclude-standard; } | grep -E '\.(elf|self|pkg|o|nro|nso|map|nacp|rgba)$|/gen/|/save/')" || bad "a build output is in the repo"

# 6. Scope. The summaries of 040 and 041 and the backlog hold the owner's results, committed before this ticket's code.
allowed='^(translator/runtime/(sdl\.c|guest\.h)|apps/breakout/(Makefile|source/(frame\.[ch]|rgba\.[ch]|main\.c))|apps/sdlrender/(Makefile|source/(main\.c|guest\.c|picture\.[ch]))|tests/host/nx_framebuffer_test\.c|tests/big-endian/nx_framebuffer\.c|tests/switch-host/xlat_breakout_count/main\.c|tests/(host|big-endian)/picture_test\.(c|expected)|tests/switch/sdlcolours/(Makefile|source/main\.c)|tests/switch-host/xlat_sdlcolours(/.+|\.expected)|tests/switch-ps3-emulator/sdlcolours_frames(/Makefile|\.expected)|docs/(translator|sdlrender|starfall|breakout|assessment|plan)\.md|\.pipeline/(backlog\.md|summaries/(040-starfall|041-saving-files|042-faster-drawing)\.md))$'
changed=$( { git diff --name-only "$BASE" -- . ":(exclude)$T"; git ls-files --others --exclude-standard -- . ":(exclude)$T"; } | sort -u)
out=$(printf '%s\n' "$changed" | grep -vE "$allowed" | tr '\n' ' ' | sed 's/ *$//')
test -z "$out" || bad "files outside scope: $out"

grep -hE "lane: [0-9]+ passed" "$L"/{host,be,swhost,ps3x,ps3a,ps3b,ps3c}.log
if test "$fail" = 0; then echo "ALL CHECKS PASSED"; rm -rf "$L"; else echo "CHECKS FAILED (logs in $L)"; exit 1; fi
