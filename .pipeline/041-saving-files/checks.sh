#!/usr/bin/env bash
# Checks for ticket 041 (saving files). Run inside the lanes container with ps3dev-opt at /opt and devkitPro's volume at
# /opt/devkitpro:  PRIVATE_WORDS=<word list> bash .pipeline/041-saving-files/checks.sh
set -u
cd "$(git rev-parse --show-toplevel)" || exit 2
T=.pipeline/041-saving-files
BASE=$(awk '/^base_sha:/ {print $2; exit}' "$T/01-plan.md")
WORDS=${PRIVATE_WORDS:-}
L=$(mktemp -d /var/tmp/checks041.XXXXXX)
export TMPDIR="$L/tmp" PYTHONDONTWRITEBYTECODE=1
mkdir -p "$TMPDIR"
fail=0
bad() { echo "FAIL: $*"; fail=1; }

before=$(git status --porcelain --untracked-files=all --ignored apps ports third_party tests translator tools engine)

# 1. Files, lists and docs
for f in translator/runtime/files.c apps/sdlrender/source/saves.h \
  tests/host/{files_test,saves_test}.{c,expected} tests/big-endian/files_test.{c,expected} \
  tests/ps3-emulator/saves_disk/{Makefile,source/main.c} tests/ps3-emulator/saves_disk.expected \
  tests/switch/sdlsave/{Makefile,source/main.c} tests/switch-host/xlat_sdlsave/{generate.sh,main.c,processes.h} \
  tests/switch-host/xlat_sdlsave.expected tests/switch-ps3-emulator/sdlsave_frames{/Makefile,.expected}; do
  test -s "$f" || bad "missing or empty: $f"
done
cmp -s tests/{host,big-endian}/files_test.expected || bad "files_test: the host and big-endian expected files differ"
cmp -s tests/host/saves_test.expected tests/ps3-emulator/saves_disk.expected || bad "saves_test: the host and PS3 expected files differ"
cmp -s tests/{switch-host/xlat_sdlsave,switch-ps3-emulator/sdlsave_frames}.expected || bad "sdlsave: the switch-host and PS3 expected files differ"
cmp -s tests/{host,big-endian}/sdl_files_test.expected || bad "sdl_files_test: the host and big-endian expected files differ"
for l in vector-list lib-list nx-list sdl-list; do
  python3 translator/recomp.py --$l > "$L/$l.txt" 2>&1 || bad "recomp.py --$l failed"
  awk -v a="<!-- $l -->" -v b="<!-- /$l -->" '$0 == b {on=0} on && !/^```/ {print} $0 == a {on=1}' docs/translator.md | cmp -s - "$L/$l.txt" \
    || bad "docs/translator.md does not hold --$l's output"
done
NEW="fopen fclose fread fgets fgetc getc putc fseek ftell rewind remove __getreent"
for nm in $NEW fwrite fputs fputc fprintf fflush; do grep -qx "$nm" "$L/lib-list.txt" || bad "$nm is not on --lib-list"; done
grep -q '^## Files (041)$' docs/translator.md || bad "docs/translator.md has no section on files"
grep -q '^## Saved files$' docs/sdlrender.md || bad "docs/sdlrender.md has no section on saved files"
grep -q HSDL00041 apps/sdlrender/Makefile || bad "apps/sdlrender/Makefile has no HSDL00041"
grep -q highscore ports/starfall/starfall.patch && bad "the patch still touches the high score"
git diff --quiet "$BASE" -- third_party || bad "third_party/ changed"
grep -rlE 'BLUE_DANUBE|DANUBE_(MELODY|ACCOMP)' --exclude-dir=.git --exclude-dir=.pipeline . | grep -q . && bad "the title tune's tables are named somewhere"
grep -qE 'MusicNote|NOTE_[A-G]' ports/starfall/starfall.patch && bad "the patch has note data"
gcc -fpreprocessed -dD -E -P apps/sdlrender/source/saves.h 2> /dev/null | grep -nE '\bremove *\(' && bad "saves.h calls remove"
gcc -fpreprocessed -dD -E -P translator/runtime/files.c 2> /dev/null | grep -nE '\batexit *\(' && bad "files.c saves in an atexit handler"

# The expected output of the new program and of the boss's game
E=tests/switch-host/xlat_sdlsave.expected
test "$(grep -c '^saved ' "$E")" = 5 && test "$(grep -c '^found ' "$E")" = 0 && test "$(grep -c '^frame ' "$E")" = 5 || bad "$E is not a first run with 5 files and 5 frames"
B=tests/switch-host/xlat_starfall_boss.expected
grep -qx 'highscore.dat: 35 30 30 0a, 500' "$B" || bad "$B does not have highscore.dat's bytes"
grep -qE "^the title of a second process: frame 60 hash [0-9a-f]{16}, only the high score's line differs from a title without a file$" "$B" \
  || bad "$B does not have the second process's title"

# A glibc program's fopen still stops the translation
aarch64-linux-gnu-gcc -std=c11 -O2 -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 -fno-stack-protector -mbranch-protection=none -fno-pic \
  -fno-tree-vectorize -c -o "$L/err_lib.o" tests/translator/libsrc/err_lib.c && ( cd "$L" && aarch64-linux-gnu-gcc -static -no-pie \
  -Wl,--build-id=none -Wl,-Map=err_lib.map -o err_lib.elf err_lib.o ) || bad "err_lib does not build"
rc=0
python3 translator/recomp.py "$L/err_lib.elf" "$L/err_lib_out.c" --map "$L/err_lib.map" > "$L/err_lib.txt" 2>&1 || rc=$?
test "$rc" = 2 && grep -q 'library function fopen called at 0x[0-9a-f]* is not replaced' "$L/err_lib.txt" || bad "a --map program's fopen does not stop the translation (log: $L/err_lib.txt)"

# The slow parts, side by side, each with its own temporary folders and log. Their results are asserted in 4 to 6.
run() { local n=$1 t=$SECONDS rc=0; shift; "$@" > "$L/$n.log" 2>&1 || rc=$?; echo "$rc" > "$L/$n.rc"; echo "$n: exit $rc after $((SECONDS - t)) s"; }
S=tests/switch-ps3-emulator
R=$PWD
mkdir -p "$L/starfall" "$L/save" "$L/twice" && printf 'include %s/apps/starfall/Makefile\n' "$(printf '%s' "$PWD" | sed 's/ /\\ /g')" > "$L/starfall/Makefile"
printf 'SDLRENDER_PROGRAM := sdlsave\ninclude %s/apps/sdlrender/Makefile\n' "$(printf '%s' "$PWD" | sed 's/ /\\ /g')" > "$L/save/Makefile"
package() { source tools/ps3dev-env.sh > /dev/null 2>&1; cd "$1" && make pkg; }
# sdlsave_frames, built in a temporary folder and run twice in RPCS3
twice() {
  source tools/ps3dev-env.sh > /dev/null 2>&1
  cp "$S/sdlsave_frames/Makefile" "$L/twice/" && cd "$L/twice" && PS3_REPO=$R make || return 1
  local i
  for i in 1 2; do
    bash "$R/tools/rpcs3-run.sh" twice.self 300 > "$L/twice.$i" || return 1
    sed -n '/^--- TTY ---$/,/^--- end TTY ---$/p' "$L/twice.$i" | sed '1d;$d' > "$L/tty.$i"
  done
}
( run swhost env HOST_TIMEOUT=60 HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh; run host bash tools/host-lane.sh ) &
( run be bash tools/big-endian-lane.sh; run ps3x env PS3_TIMEOUT=300 bash tools/ps3-emulator-lane.sh \
  tests/ps3-emulator/xlat_cthreads tests/ps3-emulator/xlat_cthreads_lse tests/ps3-emulator/saves_disk ) &
( ( run app package "$L/starfall" ); run ps3c env PS3_TESTS_DIR=$S PS3_TIMEOUT=300 bash tools/ps3-emulator-lane.sh \
  $S/nxhello_frames $S/breakout_frames $S/starfall_frames ) &
( ( run twice twice ); run ps3 env PS3_TESTS_DIR=$S PS3_TIMEOUT=300 bash tools/ps3-emulator-lane.sh \
  $S/sdlsave_frames $S/sdlaudio_frames $S/sdlinput_frames ) &
( run ps3b env PS3_TESTS_DIR=$S PS3_TIMEOUT=300 bash tools/ps3-emulator-lane.sh \
  $S/sdlsurface_frames $S/sdlrender_frames $S/sdlview_frames $S/sdlfiles_frames; ( run apps package "$L/save" ) ) &

# 2. Expected outputs unchanged (added files allowed), but for the two the plan names; committed test files are what
# regenerate.sh makes
changed=$(git diff --name-only --diff-filter=a "$BASE" -- 'tests/translator/expected' 'tests/translator/generated' 'tests/host/*.expected' \
  'tests/big-endian/*.expected' 'tests/switch-host/*.expected' 'tests/switch-ps3-emulator/*.expected' 'tests/ps3-emulator/*.expected' \
  | grep -vxE 'tests/(host|big-endian)/sdl_files_test\.expected|tests/switch-host/xlat_starfall_boss\.expected' | tr '\n' ' ')
test -z "$changed" || bad "generated or expected files changed: $changed"
git show "$BASE:$B" > "$L/boss.old"
head -n "$(wc -l < "$L/boss.old")" "$B" | cmp -s - "$L/boss.old" && test "$(wc -l < "$B")" = "$(($(wc -l < "$L/boss.old") + 2))" || bad "$B did not only gain 2 lines"
for h in host big-endian; do
  f=tests/$h/sdl_files_test.expected
  git show "$BASE:$f" | sed '46,47d' > "$L/sdl_files.old"
  sed '46,47d' "$f" | cmp -s - "$L/sdl_files.old" || bad "$f changed outside lines 46 and 47"
  test "$(sed -n '46,47p' "$f" | grep -c '^ok   a write mode opens: ')" = 2 || bad "lines 46 and 47 of $f are not the write modes'"
done
mkdir -p "$L/regen"
{ git ls-files; git ls-files --others --exclude-standard; } | sort -u | tar -cf - -T - | tar -xf - -C "$L/regen"
( cd "$L/regen" && bash tests/translator/regenerate.sh ) > "$L/regen.log" 2>&1 || bad "regenerate.sh failed (log: $L/regen.log)"
d=$(diff -rq tests "$L/regen/tests" 2>&1 | tr '\n' ' ')
test -z "$d" || bad "committed test files differ from regenerate.sh's output: $d"

# 3. The lanes, started above
wait
n=$( { find tests/host -mindepth 1 -maxdepth 1 -type f -name '*.c'; find tests/host -mindepth 1 -maxdepth 1 -type d; } | wc -l | tr -d ' ')
test "$n" = 52 || bad "tests/host does not have 52 tests (50 + 2)"
tail -n 1 "$L/host.log" | grep -qx "host lane: $n passed, 0 failed" || bad "the host lane does not end 'host lane: $n passed, 0 failed' (log: $L/host.log)"
nb=$( { find tests/big-endian -mindepth 1 -maxdepth 1 -type f -name '*.c'; find tests/big-endian -mindepth 1 -maxdepth 1 -type d; } | wc -l | tr -d ' ')
test "$nb" = 37 || bad "tests/big-endian does not have 37 tests (36 + 1)"
tail -n 1 "$L/be.log" | grep -qx "big-endian lane: $nb passed, 0 failed" || bad "the big-endian lane does not end 'big-endian lane: $nb passed, 0 failed' (log: $L/be.log)"
ns=$( { find tests/switch-host -mindepth 1 -maxdepth 1 -type f -name '*.c'; find tests/switch-host -mindepth 1 -maxdepth 1 -type d; } | wc -l | tr -d ' ')
test "$ns" = 12 || bad "tests/switch-host does not have 12 tests (11 + 1)"
tail -n 1 "$L/swhost.log" | grep -qx "host lane: $ns passed, 0 failed" || bad "the switch-host lane does not end 'host lane: $ns passed, 0 failed' (log: $L/swhost.log)"
for h in host be swhost ps3x ps3 ps3b ps3c; do test "$(cat "$L/$h.rc")" = 0 || bad "$h failed (log: $L/$h.log)"; done
for t in ps3x:3 ps3:3 ps3c:3 ps3b:4; do
  tail -n 1 "$L/${t%:*}.log" | grep -qx "ps3-emulator lane: ${t#*:} passed, 0 failed" || bad "a PS3 emulator lane failed (log: $L/${t%:*}.log)"
done
ne=$(find $S -mindepth 1 -maxdepth 1 -type d | wc -l | tr -d ' ')
test "$ne" = 10 && test "$(cat "$L"/{ps3,ps3b,ps3c}.log | grep "^PASS $S/" | sort -u | wc -l | tr -d ' ')" = 10 || bad "the switch-ps3-emulator lane did not pass all 10 tests"

# 4. The program finds in RPCS3 what an earlier run saved
if test "$(cat "$L/twice.rc")" = 0; then
  cmp -s "$L/tty.1" "$E" || bad "the first RPCS3 run of sdlsave does not print the expected output (log: $L/twice.1)"
  test "$(grep -c '^found ' "$L/tty.2")" = 5 && test "$(grep -c '^saved ' "$L/tty.2")" = 0 || bad "the second RPCS3 run does not find 5 files (log: $L/twice.2)"
  sed -n 's/^found //p; /^frame/p' "$L/tty.2" > "$L/found.txt"
  sed -n 's/^saved //p; /^frame/p' "$L/tty.1" | cmp -s - "$L/found.txt" || bad "the second RPCS3 run does not find what the first one saved (log: $L/twice.2)"
  printf 'ANA 12450\nBEN 9000\nCOM -7\n' | cmp -s - "$L/twice/save/scores.txt" || bad "scores.txt on the disk is wrong"
  test -z "$(find "$L/twice/save" -name '*.ps3*')" || bad "a save left .ps3new or .ps3old"
else
  bad "sdlsave_frames did not build or run twice (log: $L/twice.log, $L/twice.1, $L/twice.2)"
fi

# 5. The packages; the game's own code saves; nothing built in the repo
git diff --quiet "$BASE" -- engine apps/breakout apps/nxhello apps/starfall tools || bad "engine/, apps/{breakout,nxhello,starfall} or tools/ changed"
test "$(cat "$L/app.rc")" = 0 || bad "apps/starfall does not build its package (log: $L/app.log)"
for f in self pkg gnpdrm.pkg; do test -s "$L/starfall/starfall.$f" || bad "apps/starfall made no starfall.$f"; done
grep -aq 'UP0001-HSTF00040_00-0000000000000000' "$L/starfall/starfall.pkg" || bad "starfall.pkg does not have its content id"
grep -aq 'Starfall' "$L/starfall/build/pkg/PARAM.SFO" || bad "the package's title is not Starfall"
for s in 'was not saved' 'saves' '/USRDIR/save'; do grep -aq "$s" "$L/starfall/starfall.elf" || bad "starfall.elf does not have '$s'"; done
test "$(cat "$L/apps.rc")" = 0 && test -s "$L/save/save.pkg" || bad "apps/sdlrender does not build sdlsave's package (log: $L/apps.log)"
grep -aq 'SDL2 save test' "$L/save/build/pkg/PARAM.SFO" || bad "sdlsave's title is not SDL2 save test"
elf=$L/starfall/build/gen/src/starfall.elf; map=$L/starfall/build/gen/src/build/starfall.map
if test -s "$elf" && test -s "$map"; then
  cmp -s "$L/starfall/build/gen/src/src/highscore.c" third_party/starfall/src/highscore.c || bad "the built game's highscore.c is not upstream's"
  grep -qx 'unsupported: 0' "$L/starfall/build/gen/stats.txt" || bad "the game has unsupported instructions"
  python3 translator/recomp.py --lib-calls "$elf" --nx-map "$map" > "$L/libcalls.txt" 2>&1 || bad "recomp.py --lib-calls failed (log: $L/libcalls.txt)"
  for nm in fopen fgets fclose fprintf strtol __getreent; do grep -qw "$nm" "$L/libcalls.txt" || bad "the game does not call $nm"; done
  test ! -e "$L/starfall/build/gen/src/build/dev_tools.o" || bad "the released game has the developer tools"
else
  bad "the package's build left no ELF and map"
fi
test "$(git status --porcelain --untracked-files=all --ignored apps ports third_party tests translator tools engine)" = "$before" || bad "a build or a test wrote files in the repo"
test -z "$(ls "$TMPDIR" | grep '^xlat_saves')" || bad "a test left its save folder"

# 6. No personal data; nothing built in the repo
if test -n "$WORDS" && test -s "$WORDS"; then
  hits=$(grep -rliEf "$WORDS" --exclude-dir=.git . | tr '\n' ' ')
  test -z "$hits" || bad "personal data in: $hits"
else
  bad "PRIVATE_WORDS is unset, empty or not a file"
fi
V=third_party/starfall
hits=$( { grep -rlE '[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[a-z]{2,}' --exclude-dir=.git --exclude-dir=third_party .
  grep -rlE '[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[a-z]{2,}' $V; } | tr '\n' ' ')
test -z "$hits" || bad "email address in: $hits"
test -z "$( { git ls-files; git ls-files --others --exclude-standard; } | grep -E '\.(elf|self|pkg|o|nro|nso|map|nacp)$|/gen/|/save/')" || bad "a build output is in the repo"

# 7. Scope
allowed='^(\.gitignore|translator/recomp\.py|translator/runtime/(guest\.h|runtime\.c|libc\.c|nx\.c|sdl\.c|files\.c)|apps/sdlrender/(Makefile|source/(main\.c|guest\.c|saves\.h))|ports/starfall/(starfall\.patch|README\.md)|tests/host/(saves_test|files_test|sdl_files_test)\.(c|expected)|tests/big-endian/(files_test\.(c|expected)|sdl_files_test\.expected)|tests/ps3-emulator/saves_disk(/Makefile|/source/main\.c|\.expected)|tests/switch/sdlsave/(Makefile|source/main\.c)|tests/switch-host/xlat_sdlsave(/.+|\.expected)|tests/switch-host/xlat_starfall_boss(/.+|\.expected)|tests/switch-host/xlat_starfall/main\.c|tests/switch-ps3-emulator/sdlsave_frames(/Makefile|\.expected)|docs/(translator|sdlrender|starfall|plan)\.md|\.pipeline/(backlog\.md|summaries/041-saving-files\.md))$'
changed=$( { git diff --name-only "$BASE" -- . ":(exclude)$T"; git ls-files --others --exclude-standard -- . ":(exclude)$T"; } | sort -u)
out=$(printf '%s\n' "$changed" | grep -vE "$allowed" | tr '\n' ' ' | sed 's/ *$//')
test -z "$out" || bad "files outside scope: $out"

grep -hE "lane: [0-9]+ passed" "$L"/{host,be,swhost,ps3x,ps3,ps3b,ps3c}.log
if test "$fail" = 0; then echo "ALL CHECKS PASSED"; rm -rf "$L"; else echo "CHECKS FAILED (logs in $L)"; exit 1; fi
