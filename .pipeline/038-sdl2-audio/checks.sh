#!/usr/bin/env bash
# Checks for ticket 038 (SDL2 audio). Run inside the lanes container with ps3dev-opt at /opt and
# devkitPro's volume at /opt/devkitpro:  PRIVATE_WORDS=<word list> bash .pipeline/038-sdl2-audio/checks.sh
set -u
cd "$(git rev-parse --show-toplevel)" || exit 2
T=.pipeline/038-sdl2-audio
BASE=$(awk '/^base_sha:/ {print $2; exit}' "$T/01-plan.md")
WORDS=${PRIVATE_WORDS:-}
L=$(mktemp -d /var/tmp/checks038.XXXXXX)
export TMPDIR="$L/tmp" PYTHONDONTWRITEBYTECODE=1
mkdir -p "$TMPDIR"
fail=0
bad() { echo "FAIL: $*"; fail=1; }

before=$(git status --porcelain --untracked-files=all --ignored apps ports third_party tests translator tools engine)

# 1. Files
for f in tests/switch/sdlaudio/Makefile tests/switch/sdlaudio/source/main.c \
  tests/switch-host/xlat_sdlaudio/generate.sh tests/switch-host/xlat_sdlaudio/main.c tests/switch-host/xlat_sdlaudio.expected \
  tests/switch-host/xlat_sdlaudio/audio.h \
  tests/switch-ps3-emulator/sdlaudio_frames/Makefile tests/switch-ps3-emulator/sdlaudio_frames.expected \
  apps/sdlrender/source/audioport.c apps/sdlrender/source/audioblocks.h \
  tests/{host,big-endian}/sdl_audio{,blocks}_test.{c,expected}; do
  test -s "$f" || bad "missing or empty: $f"
done
cmp -s tests/switch-host/xlat_sdlaudio.expected tests/switch-ps3-emulator/sdlaudio_frames.expected || bad "the switch-host and PS3 expected files differ"
for t in sdl_audio_test sdl_audioblocks_test sdl_input_test; do
  cmp -s tests/host/$t.expected tests/big-endian/$t.expected || bad "$t: the host and big-endian expected files differ"
done
python3 translator/recomp.py --sdl-list > "$L/sdllist.txt" 2>&1 || bad "recomp.py --sdl-list failed"
test "$(wc -l < "$L/sdllist.txt" | tr -d ' ')" = 109 || bad "--sdl-list does not have 109 names (87 + 22)"
awk '/^## New functions/ {on=1; next} /^## / {on=0} on' "$T/01-plan.md" | grep -oE '`SDL_[A-Za-z0-9]+`' | tr -d '`' | sort -u > "$L/new.txt"
test "$(wc -l < "$L/new.txt" | tr -d ' ')" = 22 || bad "the plan does not name 22 new functions"
for nm in $(cat "$L/new.txt"); do grep -qx "$nm" "$L/sdllist.txt" || bad "$nm is not on --sdl-list"; done
gcc -fpreprocessed -dD -E -P translator/runtime/sdl.c 2> /dev/null \
  | grep -nE '\b(__builtin_)?(sin|cos|tan|sincos|floor|ceil|trunc|round|lround|llround|rint|lrint|nearbyint|fmod|remainder|sqrt|fma|pow)[fl]? *\(' && bad "sdl.c calls libm"
test -z "$(find third_party -iname '*sdl*' 2>/dev/null)" || bad "SDL source is in third_party"

E=tests/switch-host/xlat_sdlaudio.expected
test "$(grep -cx 'frames 120' "$E")" = 1 || bad "$E does not have one line 'frames 120'"
test "$(grep -cE '^frame [0-9]+ hash [0-9a-f]{16}$' "$E")" = 5 || bad "$E does not have 5 frame hashes"
test "$(sed -nE 's/^frame [0-9]+ hash //p' "$E" | sort -u | wc -l | tr -d ' ')" = 5 || bad "$E: the 5 frame hashes are not all different"
test "$(grep -cE '^audio [0-9]+ frames [1-9][0-9]* loud [1-9][0-9]* hash [0-9a-f]{16}$' "$E")" = 3 || bad "$E does not have 3 audio lines"
test "$(sed -nE 's/^audio [0-9]+ frames [0-9]+ loud [0-9]+ hash //p' "$E" | sort -u | wc -l | tr -d ' ')" = 3 || bad "$E: the 3 audio hashes are not all different"
grep -q HSDL00038 apps/sdlrender/Makefile || bad "apps/sdlrender has no HSDL00038"

# The slow parts, three at a time, each with its own temporary folders and log. Their results are asserted in 4 and 5.
run() { local n=$1 t=$SECONDS rc=0; shift; "$@" > "$L/$n.log" 2>&1 || rc=$?; echo "$rc" > "$L/$n.rc"; echo "$n: exit $rc after $((SECONDS - t)) s"; }
mkdir -p "$L/app" && printf 'include %s/apps/sdlrender/Makefile\n' "$(printf '%s' "$PWD" | sed 's/ /\\ /g')" > "$L/app/Makefile"
package() { source tools/ps3dev-env.sh > /dev/null 2>&1; cd "$L/app" && make pkg SDLRENDER_PROGRAM=sdlaudio; }
S=tests/switch-ps3-emulator
( run host bash tools/host-lane.sh; ( run app package ) ) &
( run be bash tools/big-endian-lane.sh; run swhost env HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh ) &
( run ps3 env PS3_TESTS_DIR=$S PS3_TIMEOUT=180 bash tools/ps3-emulator-lane.sh \
  $S/sdlaudio_frames $S/sdlinput_frames $S/sdlsurface_frames $S/sdlrender_frames $S/sdlview_frames ) &

# 2. Expected outputs unchanged (added files allowed); committed test files are what regenerate.sh makes
changed=$(git diff --name-only --diff-filter=a "$BASE" -- 'tests/translator/expected' 'tests/translator/generated' 'tests/host/*.expected' \
  'tests/big-endian/*.expected' 'tests/switch-host/*.expected' 'tests/switch-ps3-emulator/*.expected' 'tests/ps3-emulator/*.expected' ':(exclude)tests/host/sdl_input_test.expected' ':(exclude)tests/big-endian/sdl_input_test.expected' | tr '\n' ' ')
test -z "$changed" || bad "generated or expected files changed: $changed"
for f in tests/host/sdl_input_test.expected tests/big-endian/sdl_input_test.expected; do
  gone=$(git diff -U0 "$BASE" -- "$f" | grep -E '^-[^-]' | grep -vE 'AUDIO|HAPTIC|SENSOR|EVERYTHING')
  test -z "$gone" || bad "$f lost lines that are not about audio, haptic or sensor: $gone"
done
mkdir -p "$L/regen"
{ git ls-files; git ls-files --others --exclude-standard; } | sort -u | tar -cf - -T - | tar -xf - -C "$L/regen"
( cd "$L/regen" && bash tests/translator/regenerate.sh ) > "$L/regen.log" 2>&1 || bad "regenerate.sh failed (log: $L/regen.log)"
d=$(diff -rq tests "$L/regen/tests" 2>&1 | tr '\n' ' ')
test -z "$d" || bad "committed test files differ from regenerate.sh's output: $d"

# 3. The test program's library calls are all on the lists
mkdir -p "$L/gen"
bash tests/switch-host/xlat_sdlaudio/generate.sh "$L/gen" > "$L/gen.log" 2>&1 || bad "xlat_sdlaudio/generate.sh failed (log: $L/gen.log)"
elf=$L/gen/sdlaudio.elf; map=$L/gen/sdlaudio.map
if test -s "$elf" && test -s "$map"; then
  python3 translator/recomp.py --lib-calls "$elf" --nx-map "$map" > "$L/libcalls.txt" 2>&1 || bad "recomp.py --lib-calls failed (log: $L/libcalls.txt)"
  grep -q 'SDL_RenderPresent' "$L/libcalls.txt" || bad "--lib-calls shows no SDL_RenderPresent (log: $L/libcalls.txt)"
  for nm in $(grep -oE 'SDL_[A-Za-z0-9_]+' "$L/libcalls.txt" | sort -u); do grep -qx "$nm" "$L/sdllist.txt" || bad "$nm is called but not on --sdl-list"; done
  for nm in $(cat "$L/new.txt"); do grep -qw "$nm" "$L/libcalls.txt" || bad "the test program does not call $nm"; done
  for nm in $(cat "$L/sdllist.txt"); do grep -q "\`$nm\`" docs/translator.md || bad "$nm is on --sdl-list but not in docs/translator.md"; done
  python3 translator/recomp.py --stats "$elf" --nx-map "$map" > "$L/stats.txt" 2>&1
  grep -qx 'unsupported: 0' "$L/stats.txt" || bad "the test program has unsupported instructions (log: $L/stats.txt)"
else
  bad "generate.sh left no ELF and map in its out dir"
fi

# 4. Lanes, started above
wait
n=$( { find tests/host -mindepth 1 -maxdepth 1 -type f -name '*.c'; find tests/host -mindepth 1 -maxdepth 1 -type d; } | wc -l | tr -d ' ')
tail -n 1 "$L/host.log" | grep -qx "host lane: $n passed, 0 failed" || bad "the host lane does not end 'host lane: $n passed, 0 failed' (log: $L/host.log)"
for t in sdl_wrappers_test sdl_view_test sdl_surface_test sdl_input_test sdl_padmap_test sdl_audio_test sdl_audioblocks_test; do grep -qE "^PASS .*$t(\.c)?\$" "$L/host.log" || bad "the host lane did not pass $t"; done
test "$(cat "$L/be.rc")" = 0 || bad "the big-endian lane failed (log: $L/be.log)"
for t in sdl_input_test sdl_audio_test sdl_audioblocks_test; do grep -qE "^PASS .*$t(\.c)?\$" "$L/be.log" || bad "the big-endian lane did not pass $t"; done
ns=$( { find tests/switch-host -mindepth 1 -maxdepth 1 -type f -name '*.c'; find tests/switch-host -mindepth 1 -maxdepth 1 -type d; } | wc -l | tr -d ' ')
tail -n 1 "$L/swhost.log" | grep -qx "host lane: $ns passed, 0 failed" || bad "the switch-host lane does not end 'host lane: $ns passed, 0 failed' (log: $L/swhost.log)"
for t in xlat_sdlrender xlat_sdlview xlat_sdlsurface xlat_sdlinput xlat_sdlaudio; do grep -qE "^PASS .*$t\$" "$L/swhost.log" || bad "the switch-host lane did not pass $t"; done
tail -n 1 "$L/ps3.log" | grep -qx "ps3-emulator lane: 5 passed, 0 failed" || bad "the switch-ps3-emulator lane failed (log: $L/ps3.log)"

# 5. The PS3 program builds a package; nothing built in the repo
git diff --quiet "$BASE" -- engine || bad "engine/ changed"
test "$(cat "$L/app.rc")" = 0 || bad "apps/sdlrender does not build its package (log: $L/app.log)"
(
  source tools/ps3dev-env.sh > /dev/null 2>&1
  g=$L/app/build/guest.o; m=$L/app/build/main.o # not build/gen/src/build/main.o, the Switch program's own
  powerpc64-ps3-elf-nm "$g" > "$L/guest.nm" && powerpc64-ps3-elf-nm "$m" > "$L/main.nm" || exit 1
  for h in rt_sdl_host_pad rt_sdl_host_ns rt_sdl_host_delay rt_nx_host_running; do
    grep -qE " U \.?$h\$" "$L/guest.nm" || { echo "guest.o does not leave $h to main.c"; exit 1; }
    grep -qE " [TD] \.?$h\$" "$L/main.nm" || { echo "main.o does not define $h"; exit 1; }
  done
  o=$L/app/build/audioport.o
  powerpc64-ps3-elf-nm "$o" > "$L/port.nm" || exit 1
  for h in open wanted write close; do
    grep -qE " U \.?rt_sdl_host_audio_$h\$" "$L/guest.nm" || { echo "guest.o does not leave rt_sdl_host_audio_$h to audioport.c"; exit 1; }
    grep -qE " [TD] \.?rt_sdl_host_audio_$h\$" "$L/port.nm" || { echo "audioport.o does not define rt_sdl_host_audio_$h"; exit 1; }
  done
  for h in audioInit audioPortOpen audioPortStart audioPortStop audio_ring_due; do grep -qE " U \.?$h\$" "$L/port.nm" || { echo "audioport.o does not call $h"; exit 1; }; done
  for h in ioPadGetData ioPadInit; do grep -qE " U \.?$h\$" "$L/main.nm" || { echo "main.o does not call $h"; exit 1; }; done
) || bad "the normal build does not link the real pad, clock and audio hooks"
test "$(git status --porcelain --untracked-files=all --ignored apps ports third_party tests translator tools engine)" = "$before" || bad "a build wrote files in the repo"

# 6. No personal data; nothing built in the repo
if test -n "$WORDS" && test -s "$WORDS"; then
  hits=$(grep -rliEf "$WORDS" --exclude-dir=.git . | tr '\n' ' ')
  test -z "$hits" || bad "personal data in: $hits"
else
  bad "PRIVATE_WORDS is unset, empty or not a file"
fi
hits=$(grep -rlE '[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[a-z]{2,}' --exclude-dir=.git --exclude-dir=third_party . | tr '\n' ' ')
test -z "$hits" || bad "email address in: $hits"
test -z "$( { git ls-files; git ls-files --others --exclude-standard; } | grep -E '\.(elf|self|pkg|o|nro|nso|map|nacp)$|/gen/')" || bad "a build output is in the repo"

# 7. Scope
allowed='^(translator/recomp\.py|translator/runtime/(sdl\.c|guest\.h)|tests/switch/sdlaudio/.+|tests/switch-host/xlat_sdlaudio(/.+|\.expected)|tests/switch-ps3-emulator/sdlaudio_frames(/.+|\.expected)|tests/(host|big-endian)/sdl_(input|audio|audioblocks)_test\.(c|expected)|apps/sdlrender/.+|docs/(translator|sdlrender|plan)\.md|\.pipeline/(backlog\.md|summaries/038-sdl2-audio\.md))$'
changed=$( { git diff --name-only "$BASE" -- . ":(exclude)$T"; git ls-files --others --exclude-standard -- . ":(exclude)$T"; } | sort -u)
out=$(printf '%s\n' "$changed" | grep -vE "$allowed" | tr '\n' ' ' | sed 's/ *$//')
test -z "$out" || bad "files outside scope: $out"

grep -hE "lane: [0-9]+ passed" "$L"/{host,be,swhost,ps3}.log
if test "$fail" = 0; then echo "ALL CHECKS PASSED"; rm -rf "$L"; else echo "CHECKS FAILED (logs in $L)"; exit 1; fi
