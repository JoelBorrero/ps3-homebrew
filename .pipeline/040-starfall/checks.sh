#!/usr/bin/env bash
# Checks for ticket 040 (Starfall, a first SDL2 game). Run inside the lanes container with ps3dev-opt at /opt and
# devkitPro's volume at /opt/devkitpro:  PRIVATE_WORDS=<word list> bash .pipeline/040-starfall/checks.sh
set -u
cd "$(git rev-parse --show-toplevel)" || exit 2
T=.pipeline/040-starfall
BASE=$(awk '/^base_sha:/ {print $2; exit}' "$T/01-plan.md")
WORDS=${PRIVATE_WORDS:-}
L=$(mktemp -d /var/tmp/checks040.XXXXXX)
export TMPDIR="$L/tmp" PYTHONDONTWRITEBYTECODE=1
mkdir -p "$TMPDIR"
fail=0
bad() { echo "FAIL: $*"; fail=1; }

before=$(git status --porcelain --untracked-files=all --ignored apps ports third_party tests translator tools engine)

# 1. Files, lists and docs
V=third_party/starfall
for f in $V/{LICENSE,UPSTREAM.md,main.c,src/soundtrack.c,src/dev_tools.c,include/soundtrack.h} \
  ports/starfall/{starfall.patch,Makefile,README.md} apps/starfall/Makefile translator/runtime/rt_math.h docs/starfall.md \
  tests/switch-host/xlat_starfall/{generate.sh,main.c,script.h,picture.h} tests/switch-host/xlat_starfall.expected \
  tests/switch-host/xlat_starfall_boss/{generate.sh,main.c,script.h} tests/switch-host/xlat_starfall_boss.expected \
  tests/switch-ps3-emulator/starfall_frames/Makefile tests/switch-ps3-emulator/starfall_frames.expected \
  tests/translator/src/simd3.S tests/translator/expected/simd3.txt tests/translator/generated/simd3.c \
  tests/{host,big-endian}/{xlat_simd3/main.c,xlat_simd3.expected,libm_test.c,libm_test.expected}; do
  test -s "$f" || bad "missing or empty: $f"
done
cmp -s tests/switch-host/xlat_starfall.expected tests/switch-ps3-emulator/starfall_frames.expected || bad "the switch-host and PS3 expected files differ"
cmp -s tests/{host,big-endian}/libm_test.expected || bad "libm_test: the host and big-endian expected files differ"
cmp -s tests/{host,big-endian}/xlat_simd3.expected || bad "xlat_simd3: the host and big-endian expected files differ"
test -z "$(find translator apps -name math.h)" || bad "a file named math.h would shadow the C library's"
for l in vector-list lib-list sdl-list; do
  python3 translator/recomp.py --$l > "$L/$l.txt" 2>&1 || bad "recomp.py --$l failed"
  awk -v a="<!-- $l -->" -v b="<!-- /$l -->" '$0 == b {on=0} on && !/^```/ {print} $0 == a {on=1}' docs/translator.md | cmp -s - "$L/$l.txt" \
    || bad "docs/translator.md does not hold --$l's output"
done
test "$(wc -l < "$L/sdl-list.txt" | tr -d ' ')" = 142 || bad "--sdl-list does not have 142 names (140 + 2)"
for nm in rand sin sinf cosf; do grep -qx "$nm" "$L/lib-list.txt" || bad "$nm is not on --lib-list"; done
grep -qx 'SSHR 2S imm' "$L/vector-list.txt" || bad "SSHR 2S imm is not on --vector-list"
grep -q 'f4f8f10175bcb095703e0ff30ce984ff3542a077' $V/UPSTREAM.md && grep -q 'f4f8f10175bcb095703e0ff30ce984ff3542a077' docs/third-party.md \
  || bad "the upstream commit is not in UPSTREAM.md and docs/third-party.md"
grep -q 'Mutopia Project music ID 1888' docs/third-party.md || bad "docs/third-party.md does not name the tunes' sources"
grep -q HSTF00040 apps/sdlrender/Makefile || bad "apps/sdlrender/Makefile has no HSTF00040"
# No notes of the title tune: soundtrack.c has the note tables of the two others only, and the patch has none
test "$(cat $V/src/*.c $V/include/*.h $V/main.c | grep -cE '^[a-z ]*MusicNote [A-Za-z_]+\[\]')" = 4 || bad "$V does not have 4 note tables"
cat $V/src/*.c $V/include/*.h $V/main.c | grep -E 'MusicNote [A-Za-z_]+\[\]' | grep -vqE 'MOUNTAIN_KING|FUNERAL_MARCH' && bad "$V has another tune's notes"
grep -rlE 'BLUE_DANUBE|DANUBE_(MELODY|ACCOMP)' --exclude-dir=.git --exclude-dir=.pipeline . | grep -q . && bad "the title tune's tables are named somewhere"
grep -qE 'MusicNote|NOTE_[A-G]' ports/starfall/starfall.patch && bad "the patch has note data"
grep -q 'STARFALL_DEV_TOOLS=1' apps/starfall/Makefile apps/sdlrender/Makefile && bad "the PS3 build turns the developer tools on"
gcc -fpreprocessed -dD -E -P translator/runtime/libc.c translator/runtime/rt_math.h 2> /dev/null \
  | grep -nE '\b(__builtin_)?(sin|cos|tan|sincos|floor|ceil|trunc|round|rint|nearbyint|fmod|fma|pow)[fl]? *\(' && bad "the runtime's C library calls libm"

# The game's expected output
E=tests/switch-host/xlat_starfall.expected
B=tests/switch-host/xlat_starfall_boss.expected
test "$(awk '$1 == "frames" {print ($2 <= 900)}' "$E")" = 1 || bad "$E: no 'frames' line of 900 or less"
for f in "$E" "$B"; do
  n=$(grep -cE '^frame [0-9]+ hash [0-9a-f]{16}, bars black, both halves drawn$' "$f")
  test "$n" -ge 10 && test "$n" = "$(grep -c '^frame ' "$f")" || bad "$f: a hashed frame fails the picture's check"
  test "$(awk '$1 == "frame" {print $4}' "$f" | sort -u | wc -l | tr -d ' ')" = "$n" || bad "$f: frame hashes repeat"
  test "$(grep -cE '^audio 1 frames [1-9][0-9]* loud [1-9][0-9]* hash [0-9a-f]{16}$' "$f")" = 1 || bad "$f does not have 1 audio line"
done
grep -qx 'Player hit! Lives remaining: 2' "$E" || bad "$E: the ship is not hit"
grep -qx 'Wave 5 begins!' "$B" && grep -qx 'Wave 6 begins!' "$B" && grep -qx 'Player hit! Lives remaining: 0' "$B" || bad "$B: the boss wave, the next one or the death is missing"
test "$(awk '$1 == "frames" {print ($2 < 3000)}' "$B")" = 1 || bad "$B: the game did not end with SELECT"

# Words of the new instruction classes: the supported ones, and their neighbours
python3 - > "$L/decode.txt" 2>&1 <<'P' || bad "the decoder checks failed (log: $L/decode.txt)"
import sys
sys.path.insert(0, 'translator')
import recomp
ok = {0x5e21d800: 'SCVTF S', 0x5e61d800: 'SCVTF D', 0x7e21d800: 'UCVTF S', 0x7e61d800: 'UCVTF D', 0x5ea1b800: 'FCVTZS S',
      0x5ee1b800: 'FCVTZS D', 0x7ea1b800: 'FCVTZU S', 0x7ee1b800: 'FCVTZU D', 0x0f3f0400: 'SSHR 2S', 0x0f200400: 'SSHR 2S',
      0x4f3f0400: 'SSHR 4S', 0x4f200400: 'SSHR 4S'}
no = [0x5e79d800, 0x5ef9b800, 0x7e79d800, 0x7ef9b800, 0x5ea1d800, 0x5e21b800, 0x0e21d800, 0x4e21d800, 0x4e61d800, 0x0ea1b800,
      0x2e21d800, 0x2f3f0400, 0x5f5f0400, 0x4f410400, 0x0f1f0400, 0x0f0f0400]
bad = 0
for w, name in ok.items():
    i = recomp.decode(w, 0x10000000)
    if i is None or not ('%s %s' % (i.name, i.width)).startswith(name):
        print('0x%08x is not %s' % (w, name)); bad = 1
for w in no:
    if recomp.decode(w, 0x10000000) is not None:
        print('0x%08x is supported' % w); bad = 1
sys.exit(bad)
P
# The sine's test tables are what its own script makes
sed -n '/^#if 0/,/^#endif/p' tests/host/libm_test.c | sed '1d;$d' > "$L/libm_gen.py"
python3 "$L/libm_gen.py" > "$L/libm_tables.txt" || bad "libm_test's generator failed"
python3 - "$L/libm_tables.txt" <<'P' || bad "libm_test's tables are not its generator's"
import sys
g = [l.strip() for l in open(sys.argv[1]) if l.strip()]
s = open('tests/host/libm_test.c').read()
sys.exit(0 if len(g) > 100 and all(l in s for l in g) else 1)
P

# The slow parts, side by side, each with its own temporary folders and log. Their results are asserted in 4 and 5.
run() { local n=$1 t=$SECONDS rc=0; shift; "$@" > "$L/$n.log" 2>&1 || rc=$?; echo "$rc" > "$L/$n.rc"; echo "$n: exit $rc after $((SECONDS - t)) s"; }
mkdir -p "$L/starfall" && printf 'include %s/apps/starfall/Makefile\n' "$(printf '%s' "$PWD" | sed 's/ /\\ /g')" > "$L/starfall/Makefile"
package() { source tools/ps3dev-env.sh > /dev/null 2>&1; cd "$L/starfall" && make pkg; }
S=tests/switch-ps3-emulator
( run swhost env HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh; run host bash tools/host-lane.sh ) &
( run be bash tools/big-endian-lane.sh; run ps3x env PS3_TIMEOUT=300 bash tools/ps3-emulator-lane.sh \
  tests/ps3-emulator/xlat_cthreads tests/ps3-emulator/xlat_cthreads_lse ) &
( ( run app package ); run ps3c env PS3_TESTS_DIR=$S PS3_TIMEOUT=300 bash tools/ps3-emulator-lane.sh \
  $S/nxhello_frames $S/breakout_frames $S/starfall_frames ) &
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

# 3. The released game's library calls are all on the lists; it has no developer tools
mkdir -p "$L/gen"
bash tests/switch-host/xlat_starfall/generate.sh "$L/gen" > "$L/gen.log" 2>&1 || bad "xlat_starfall/generate.sh failed (log: $L/gen.log)"
elf=$L/gen/src/starfall.elf; map=$L/gen/src/build/starfall.map
if test -s "$elf" && test -s "$map"; then
  grep -qx 'unsupported: 0' "$L/gen/stats.txt" || bad "the game has unsupported instructions (log: $L/gen/stats.txt)"
  python3 translator/recomp.py --lib-calls "$elf" --nx-map "$map" > "$L/libcalls.txt" 2>&1 || bad "recomp.py --lib-calls failed (log: $L/libcalls.txt)"
  for nm in rand sin sinf cosf SDL_GetRenderDrawBlendMode SDL_memset SDL_RenderPresent; do grep -qw "$nm" "$L/libcalls.txt" || bad "the game does not call $nm"; done
  grep -qwE 'fopen|sincosf|SDL_GetKeyboardState|SDL_RenderSetLogicalSize' "$L/libcalls.txt" && bad "the game calls something the port took away (log: $L/libcalls.txt)"
  test ! -e "$L/gen/src/build/dev_tools.o" || bad "the released game has the developer tools"
else
  bad "generate.sh left no ELF and map in its out dir"
fi

# 4. Lanes, started above
wait
n=$( { find tests/host -mindepth 1 -maxdepth 1 -type f -name '*.c'; find tests/host -mindepth 1 -maxdepth 1 -type d; } | wc -l | tr -d ' ')
test "$n" = 50 || bad "tests/host does not have 50 tests (48 + 2)"
tail -n 1 "$L/host.log" | grep -qx "host lane: $n passed, 0 failed" || bad "the host lane does not end 'host lane: $n passed, 0 failed' (log: $L/host.log)"
for h in host be; do
  test "$(cat "$L/$h.rc")" = 0 || bad "the $h lane failed (log: $L/$h.log)"
  for t in xlat_simd3 libm_test sdl_view_test sdl_files_test; do
    test "$h$t" = besdl_view_test && continue # a host test only
    grep -qE "^PASS .*$t(\.c)?\$" "$L/$h.log" || bad "the $h lane did not pass $t"
  done
done
ns=$( { find tests/switch-host -mindepth 1 -maxdepth 1 -type f -name '*.c'; find tests/switch-host -mindepth 1 -maxdepth 1 -type d; } | wc -l | tr -d ' ')
test "$ns" = 11 || bad "tests/switch-host does not have 11 tests (9 + 2)"
tail -n 1 "$L/swhost.log" | grep -qx "host lane: $ns passed, 0 failed" || bad "the switch-host lane does not end 'host lane: $ns passed, 0 failed' (log: $L/swhost.log)"
for h in ps3 ps3b ps3c; do tail -n 1 "$L/$h.log" | grep -qx "ps3-emulator lane: 3 passed, 0 failed" || bad "the switch-ps3-emulator lane failed (log: $L/$h.log)"; done
grep -qx "PASS $S/starfall_frames" "$L/ps3c.log" || bad "the switch-ps3-emulator lane did not pass starfall_frames"
test "$(cat "$L/ps3x.rc")" = 0 && tail -n 1 "$L/ps3x.log" | grep -qx "ps3-emulator lane: 2 passed, 0 failed" || bad "the ps3-emulator lane's xlat tests failed (log: $L/ps3x.log)"

# 5. The game's package; nothing built in the repo
git diff --quiet "$BASE" -- engine apps/breakout tools || bad "engine/, apps/breakout or tools/ changed"
test "$(cat "$L/app.rc")" = 0 || bad "apps/starfall does not build its package (log: $L/app.log)"
for f in self pkg gnpdrm.pkg; do test -s "$L/starfall/starfall.$f" || bad "apps/starfall made no starfall.$f"; done
grep -aq 'UP0001-HSTF00040_00-0000000000000000' "$L/starfall/starfall.pkg" || bad "starfall.pkg does not have its content id"
grep -aq 'Starfall' "$L/starfall/build/pkg/PARAM.SFO" || bad "the package's title is not Starfall"
grep -aq 'over 16.7 ms' "$L/starfall/starfall.elf" || bad "starfall.elf does not have the time lines"
(
  source tools/ps3dev-env.sh > /dev/null 2>&1
  powerpc64-ps3-elf-nm "$L/starfall/build/main.o" > "$L/main.nm" || exit 1
  for h in ioPadGetData sysUtilCheckCallback; do grep -qE " U \.?$h\$" "$L/main.nm" || { echo "main.o does not call $h"; exit 1; }; done
) || bad "the normal build does not read the real pads"
test "$(git status --porcelain --untracked-files=all --ignored apps ports third_party tests translator tools engine)" = "$before" || bad "a build wrote files in the repo"

# 6. No personal data; nothing built in the repo
if test -n "$WORDS" && test -s "$WORDS"; then
  hits=$(grep -rliEf "$WORDS" --exclude-dir=.git . | tr '\n' ' ')
  test -z "$hits" || bad "personal data in: $hits"
else
  bad "PRIVATE_WORDS is unset, empty or not a file"
fi
hits=$( { grep -rlE '[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[a-z]{2,}' --exclude-dir=.git --exclude-dir=third_party .
  grep -rlE '[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[a-z]{2,}' $V; } | tr '\n' ' ')
test -z "$hits" || bad "email address in: $hits"
test -z "$( { git ls-files; git ls-files --others --exclude-standard; } | grep -E '\.(elf|self|pkg|o|nro|nso|map|nacp)$|/gen/')" || bad "a build output is in the repo"

# 7. Scope (translator/runtime/runtime.c is a deviation: the helper of SSHR .2S; see 02-impl-report.md)
allowed='^(third_party/starfall/.+|ports/starfall/.+|apps/starfall/Makefile|apps/sdlrender/(Makefile|source/(main|guest)\.c)|translator/recomp\.py|translator/runtime/(guest\.h|libc\.c|sdl\.c|rt_math\.h|runtime\.c)|tests/translator/(src/simd3\.S|generated/simd3\.c|expected/simd3\.txt|regenerate\.sh)|tests/(host|big-endian)/(xlat_simd3(/main\.c|\.expected)|libm_test\.(c|expected))|tests/host/sdl_(view|files)_test\.c|tests/switch-host/xlat_starfall(_boss)?(/.+|\.expected)|tests/switch-ps3-emulator/starfall_frames(/Makefile|\.expected)|docs/(starfall|translator|sdlrender|third-party|plan)\.md|\.pipeline/(backlog\.md|summaries/040-starfall\.md))$'
changed=$( { git diff --name-only "$BASE" -- . ":(exclude)$T"; git ls-files --others --exclude-standard -- . ":(exclude)$T"; } | sort -u)
out=$(printf '%s\n' "$changed" | grep -vE "$allowed" | tr '\n' ' ' | sed 's/ *$//')
test -z "$out" || bad "files outside scope: $out"

grep -hE "lane: [0-9]+ passed" "$L"/{host,be,swhost,ps3x,ps3,ps3b,ps3c}.log
if test "$fail" = 0; then echo "ALL CHECKS PASSED"; rm -rf "$L"; else echo "CHECKS FAILED (logs in $L)"; exit 1; fi
