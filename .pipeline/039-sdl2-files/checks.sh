#!/usr/bin/env bash
# Checks for ticket 039 (SDL2 files and images). Run inside the lanes container with ps3dev-opt at /opt and
# devkitPro's volume at /opt/devkitpro:  PRIVATE_WORDS=<word list> bash .pipeline/039-sdl2-files/checks.sh
set -u
cd "$(git rev-parse --show-toplevel)" || exit 2
T=.pipeline/039-sdl2-files
BASE=$(awk '/^base_sha:/ {print $2; exit}' "$T/01-plan.md")
WORDS=${PRIVATE_WORDS:-}
L=$(mktemp -d /var/tmp/checks039.XXXXXX)
export TMPDIR="$L/tmp" PYTHONDONTWRITEBYTECODE=1
mkdir -p "$TMPDIR"
fail=0
bad() { echo "FAIL: $*"; fail=1; }

before=$(git status --porcelain --untracked-files=all --ignored apps ports third_party tests translator tools engine)

# 1. Files
for f in tests/switch/sdlfiles/Makefile tests/switch/sdlfiles/source/main.c tests/switch/sdlfiles/assets.py \
  tests/switch-host/xlat_sdlfiles/generate.sh tests/switch-host/xlat_sdlfiles/main.c tests/switch-host/xlat_sdlfiles.expected \
  tests/switch-ps3-emulator/sdlfiles_frames/Makefile tests/switch-ps3-emulator/sdlfiles_frames.expected \
  apps/sdlrender/source/romfs.h tests/host/romfs_test.{c,expected} tests/{host,big-endian}/sdl_files_test.{c,expected}; do
  test -s "$f" || bad "missing or empty: $f"
done
cmp -s tests/switch-host/xlat_sdlfiles.expected tests/switch-ps3-emulator/sdlfiles_frames.expected || bad "the switch-host and PS3 expected files differ"
cmp -s tests/{host,big-endian}/sdl_files_test.expected || bad "sdl_files_test: the host and big-endian expected files differ"
python3 translator/recomp.py --sdl-list > "$L/sdllist.txt" 2>&1 || bad "recomp.py --sdl-list failed"
python3 translator/recomp.py --nx-list > "$L/nxlist.txt" 2>&1 || bad "recomp.py --nx-list failed"
test "$(wc -l < "$L/sdllist.txt" | tr -d ' ')" = 140 || bad "--sdl-list does not have 140 names (109 + 31)"
test "$(wc -l < "$L/nxlist.txt" | tr -d ' ')" = 15 || bad "--nx-list does not have 15 names (13 + 2)"
awk '/^## New functions/ {on=1; next} /^## / {on=0} on' "$T/01-plan.md" | grep -oE '`SDL_[A-Za-z0-9_]+`' | tr -d '`' | sort -u > "$L/new.txt"
test "$(wc -l < "$L/new.txt" | tr -d ' ')" = 31 || bad "the plan does not name 31 new functions"
for nm in $(cat "$L/new.txt"); do grep -qx "$nm" "$L/sdllist.txt" || bad "$nm is not on --sdl-list"; done
for nm in romfsMountSelf romfsUnmount; do
  grep -qx "$nm" "$L/nxlist.txt" || bad "$nm is not on --nx-list"
  grep -q "\`$nm\`" docs/translator.md || bad "$nm is not in docs/translator.md"
done
gcc -fpreprocessed -dD -E -P translator/runtime/sdl.c 2> /dev/null \
  | grep -nE '\b(__builtin_)?(sin|cos|tan|sincos|floor|ceil|trunc|round|lround|llround|rint|lrint|nearbyint|fmod|remainder|sqrt|fma|pow)[fl]? *\(' && bad "sdl.c calls libm"
test -z "$(find third_party -iname '*sdl*' 2>/dev/null)" || bad "SDL source is in third_party"
test -z "$( { git ls-files; git ls-files --others --exclude-standard; } | grep -iE '\.(bmp|wav)$')" || bad "a .bmp or .wav file is in the repo"
mkdir -p "$L/files1" "$L/files2"
python3 tests/switch/sdlfiles/assets.py "$L/files1" && python3 tests/switch/sdlfiles/assets.py "$L/files2" || bad "assets.py failed"
diff -r "$L/files1" "$L/files2" > /dev/null || bad "assets.py gives different files each run"
test "$(find "$L/files1" -type f | wc -l | tr -d ' ')" -ge 9 || bad "assets.py gives fewer than 9 files"

E=tests/switch-host/xlat_sdlfiles.expected
test "$(grep -cx 'frames 120' "$E")" = 1 || bad "$E does not have one line 'frames 120'"
test "$(grep -cE '^frame [0-9]+ hash [0-9a-f]{16}$' "$E")" = 5 || bad "$E does not have 5 frame hashes"
test "$(sed -nE 's/^frame [0-9]+ hash //p' "$E" | sort -u | wc -l | tr -d ' ')" = 5 || bad "$E: the 5 frame hashes are not all different"
test "$(grep -cE '^audio [0-9]+ frames [1-9][0-9]* loud [1-9][0-9]* hash [0-9a-f]{16}$' "$E")" = 1 || bad "$E does not have 1 audio line"
grep -q HSDL00039 apps/sdlrender/Makefile || bad "apps/sdlrender has no HSDL00039"

# The slow parts, four at a time, each with its own temporary folders and log. Their results are asserted in 4 and 5.
run() { local n=$1 t=$SECONDS rc=0; shift; "$@" > "$L/$n.log" 2>&1 || rc=$?; echo "$rc" > "$L/$n.rc"; echo "$n: exit $rc after $((SECONDS - t)) s"; }
mkdir -p "$L/app" && printf 'include %s/apps/sdlrender/Makefile\n' "$(printf '%s' "$PWD" | sed 's/ /\\ /g')" > "$L/app/Makefile"
package() { source tools/ps3dev-env.sh > /dev/null 2>&1; cd "$L/app" && make pkg SDLRENDER_PROGRAM=sdlfiles; }
S=tests/switch-ps3-emulator
( run host bash tools/host-lane.sh; ( run app package ) ) &
( run be bash tools/big-endian-lane.sh; run swhost env HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh ) &
( run ps3 env PS3_TESTS_DIR=$S PS3_TIMEOUT=300 bash tools/ps3-emulator-lane.sh \
  $S/sdlfiles_frames $S/sdlaudio_frames $S/sdlinput_frames ) &
( run ps3b env PS3_TESTS_DIR=$S PS3_TIMEOUT=300 bash tools/ps3-emulator-lane.sh \
  $S/sdlsurface_frames $S/sdlrender_frames $S/sdlview_frames ) &

# 2. Expected outputs unchanged (added files allowed); committed test files are what regenerate.sh makes
changed=$(git diff --name-only --diff-filter=a "$BASE" -- 'tests/translator/expected' 'tests/translator/generated' 'tests/host/*.expected' \
  'tests/big-endian/*.expected' 'tests/switch-host/*.expected' 'tests/switch-ps3-emulator/*.expected' 'tests/ps3-emulator/*.expected' | tr '\n' ' ')
test -z "$changed" || bad "generated or expected files changed: $changed"
mkdir -p "$L/regen"
{ git ls-files; git ls-files --others --exclude-standard; } | sort -u | tar -cf - -T - | tar -xf - -C "$L/regen"
( cd "$L/regen" && bash tests/translator/regenerate.sh ) > "$L/regen.log" 2>&1 || bad "regenerate.sh failed (log: $L/regen.log)"
d=$(diff -rq tests "$L/regen/tests" 2>&1 | tr '\n' ' ')
test -z "$d" || bad "committed test files differ from regenerate.sh's output: $d"

# 3. The test program's library calls are all on the lists
mkdir -p "$L/gen"
bash tests/switch-host/xlat_sdlfiles/generate.sh "$L/gen" > "$L/gen.log" 2>&1 || bad "xlat_sdlfiles/generate.sh failed (log: $L/gen.log)"
elf=$L/gen/sdlfiles.elf; map=$L/gen/sdlfiles.map
if test -s "$elf" && test -s "$map"; then
  python3 translator/recomp.py --lib-calls "$elf" --nx-map "$map" > "$L/libcalls.txt" 2>&1 || bad "recomp.py --lib-calls failed (log: $L/libcalls.txt)"
  grep -q 'SDL_RenderPresent' "$L/libcalls.txt" || bad "--lib-calls shows no SDL_RenderPresent (log: $L/libcalls.txt)"
  for nm in $(grep -oE 'SDL_[A-Za-z0-9_]+' "$L/libcalls.txt" | sort -u); do grep -qx "$nm" "$L/sdllist.txt" || bad "$nm is called but not on --sdl-list"; done
  for nm in $(cat "$L/new.txt"); do grep -qw "$nm" "$L/libcalls.txt" || bad "the test program does not call $nm"; done
  for nm in romfsMountSelf romfsUnmount; do grep -qw "$nm" "$L/libcalls.txt" || bad "the test program does not call $nm"; done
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
for t in sdl_wrappers_test sdl_view_test sdl_surface_test sdl_input_test sdl_padmap_test sdl_audio_test sdl_audioblocks_test sdl_files_test romfs_test; do grep -qE "^PASS .*$t(\.c)?\$" "$L/host.log" || bad "the host lane did not pass $t"; done
test "$(cat "$L/be.rc")" = 0 || bad "the big-endian lane failed (log: $L/be.log)"
for t in sdl_surface_test sdl_input_test sdl_audio_test sdl_audioblocks_test sdl_files_test; do grep -qE "^PASS .*$t(\.c)?\$" "$L/be.log" || bad "the big-endian lane did not pass $t"; done
ns=$( { find tests/switch-host -mindepth 1 -maxdepth 1 -type f -name '*.c'; find tests/switch-host -mindepth 1 -maxdepth 1 -type d; } | wc -l | tr -d ' ')
tail -n 1 "$L/swhost.log" | grep -qx "host lane: $ns passed, 0 failed" || bad "the switch-host lane does not end 'host lane: $ns passed, 0 failed' (log: $L/swhost.log)"
for t in xlat_sdlrender xlat_sdlview xlat_sdlsurface xlat_sdlinput xlat_sdlaudio xlat_sdlfiles; do grep -qE "^PASS .*$t\$" "$L/swhost.log" || bad "the switch-host lane did not pass $t"; done
for h in ps3 ps3b; do tail -n 1 "$L/$h.log" | grep -qx "ps3-emulator lane: 3 passed, 0 failed" || bad "the switch-ps3-emulator lane failed (log: $L/$h.log)"; done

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
  grep -qE " U \.?rt_sdl_host_file\$" "$L/guest.nm" && grep -qE " [TD] \.?rt_sdl_host_file\$" "$L/main.nm" || { echo "main.o does not give rt_sdl_host_file to guest.o"; exit 1; }
  for h in ioPadGetData ioPadInit; do grep -qE " U \.?$h\$" "$L/main.nm" || { echo "main.o does not call $h"; exit 1; }; done
) || bad "the normal build does not link the real pad, clock, audio and file hooks"
diff -r "$L/files1" "$L/app/build/pkg/USRDIR/romfs" > /dev/null 2>&1 || bad "the package's USRDIR/romfs is not what assets.py gives"
pkg=$(find "$L/app" -maxdepth 1 -name '*.pkg' ! -name '*.gnpdrm.pkg' | head -n 1)
test -s "$pkg" || bad "no package was built"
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
allowed='^(\.gitignore|translator/recomp\.py|translator/runtime/(sdl\.c|nx\.c|libc\.c|guest\.h)|tests/switch/sdlfiles/.+|tests/switch-host/xlat_sdlfiles(/.+|\.expected)|tests/switch-ps3-emulator/sdlfiles_frames(/.+|\.expected)|tests/(host|big-endian)/sdl_files_test\.(c|expected)|tests/host/romfs_test\.(c|expected)|apps/sdlrender/.+|docs/(translator|sdlrender|plan)\.md|\.pipeline/(backlog\.md|summaries/039-sdl2-files\.md))$'
changed=$( { git diff --name-only "$BASE" -- . ":(exclude)$T"; git ls-files --others --exclude-standard -- . ":(exclude)$T"; } | sort -u)
out=$(printf '%s\n' "$changed" | grep -vE "$allowed" | tr '\n' ' ' | sed 's/ *$//')
test -z "$out" || bad "files outside scope: $out"

grep -hE "lane: [0-9]+ passed" "$L"/{host,be,swhost,ps3,ps3b}.log
if test "$fail" = 0; then echo "ALL CHECKS PASSED"; rm -rf "$L"; else echo "CHECKS FAILED (logs in $L)"; exit 1; fi
