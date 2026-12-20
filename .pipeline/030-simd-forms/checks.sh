#!/usr/bin/env bash
# Checks for ticket 030 (SIMD forms). Run inside the lanes container with ps3dev-opt at /opt and devkitPro's volume
# at /opt/devkitpro:  PRIVATE_WORDS=<word list> bash .pipeline/030-simd-forms/checks.sh
set -u
cd "$(git rev-parse --show-toplevel)" || exit 2
T=.pipeline/030-simd-forms
BASE=$(awk '/^base_sha:/ {print $2; exit}' "$T/01-plan.md")
WORDS=${PRIVATE_WORDS:-}
L=$(mktemp -d /var/tmp/checks030.XXXXXX)
export TMPDIR="$L/tmp" PYTHONDONTWRITEBYTECODE=1
mkdir -p "$TMPDIR"
fail=0
bad() { echo "FAIL: $*"; fail=1; }

# 1. Files and flags
for f in tests/translator/src/simd2.S tests/translator/expected/simd2.txt tests/host/xlat_simd2.expected tests/big-endian/xlat_simd2.expected; do
  test -s "$f" || bad "missing or empty: $f"
done
grep -q 'simd2' tests/translator/regenerate.sh || bad "regenerate.sh does not build simd2"
for f in tests/switch-host/xlat_breakout/generate.sh apps/breakout/Makefile; do
  grep -q -- '-fno-tree-vectorize' "$f" && bad "$f still builds Breakout with -fno-tree-vectorize"
done

# 2. Expected outputs unchanged except the count test; the committed test C is what regenerate.sh makes
changed=$(git diff --name-only --diff-filter=a "$BASE" -- 'tests/translator/expected' 'tests/host/*.expected' 'tests/big-endian/*.expected' \
  'tests/switch-host/*.expected' 'tests/switch-ps3-emulator/*.expected' | grep -v '^tests/switch-host/xlat_breakout_count\.expected$' | tr '\n' ' ')
test -z "$changed" || bad "expected outputs changed: $changed"
mkdir -p "$L/regen"
{ git ls-files; git ls-files --others --exclude-standard; } | sort -u | tar -cf - -T - | tar -xf - -C "$L/regen"
( cd "$L/regen" && bash tests/translator/regenerate.sh ) > "$L/regen.log" 2>&1 || bad "regenerate.sh failed (log: $L/regen.log)"
d=$(diff -rq tests "$L/regen/tests" 2>&1 | tr '\n' ' ')
test -z "$d" || bad "committed test files differ from regenerate.sh's output: $d"

# 3. Lanes, one at a time
n=$( { find tests/host -mindepth 1 -maxdepth 1 -type f -name '*.c'; find tests/host -mindepth 1 -maxdepth 1 -type d; } | wc -l | tr -d ' ')
bash tools/host-lane.sh > "$L/host.log" 2>&1
tail -n 1 "$L/host.log" | grep -qx "host lane: $n passed, 0 failed" || bad "the host lane does not end 'host lane: $n passed, 0 failed' (log: $L/host.log)"
grep -qE '^PASS .*xlat_simd2' "$L/host.log" || bad "the host lane did not pass xlat_simd2"
ns=$( { find tests/switch-host -mindepth 1 -maxdepth 1 -type f -name '*.c'; find tests/switch-host -mindepth 1 -maxdepth 1 -type d; } | wc -l | tr -d ' ')
HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh > "$L/swhost.log" 2>&1
tail -n 1 "$L/swhost.log" | grep -qx "host lane: $ns passed, 0 failed" || bad "the switch-host lane does not end 'host lane: $ns passed, 0 failed' (log: $L/swhost.log)"
bash tools/big-endian-lane.sh > "$L/be.log" 2>&1 || bad "the big-endian lane failed (log: $L/be.log)"
grep -qE '^PASS .*xlat_simd2' "$L/be.log" || bad "the big-endian lane did not pass xlat_simd2"
PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh > "$L/swps3.log" 2>&1 || bad "the switch-ps3-emulator lane failed (log: $L/swps3.log)"
for t in nxhello_frames breakout_frames; do grep -qE "^PASS .*$t\$" "$L/swps3.log" || bad "the switch-ps3-emulator lane did not pass $t"; done

# 4. Breakout with upstream's flags translates with nothing unsupported (the switch-host run above built it)
mkdir -p "$L/bk" && bash tests/switch-host/xlat_breakout/generate.sh "$L/bk" > "$L/bk.log" 2>&1 || bad "xlat_breakout generate.sh failed (log: $L/bk.log)"
tail -n 1 "$L/bk/stats.txt" 2> /dev/null | grep -qx 'unsupported: 0' || bad "Breakout's --stats does not end 'unsupported: 0'"

# 5. No personal data; nothing built in the repo
if test -n "$WORDS" && test -f "$WORDS"; then
  hits=$(grep -rliEf "$WORDS" --exclude-dir=.git . | tr '\n' ' ')
  test -z "$hits" || bad "personal data in: $hits"
else
  bad "PRIVATE_WORDS is unset or not a file"
fi
hits=$(grep -rlE '[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[a-z]{2,}' --exclude-dir=.git --exclude-dir=third_party . | tr '\n' ' ')
test -z "$hits" || bad "email address in: $hits"
test -z "$( { git ls-files; git ls-files --others --exclude-standard; } | grep -E '\.(elf|self|pkg|o|nro|nso|map)$|/gen/')" || bad "a build output is in the repo"

# 6. Scope
allowed='^(translator/recomp\.py|translator/runtime/[a-z_]+\.[ch]|tests/translator/(src/simd2\.S|regenerate\.sh|generated/[a-z0-9_]+\.c|expected/simd2\.txt)|tests/(host|big-endian)/xlat_simd2(/main\.c|\.expected)|tests/switch-host/xlat_breakout(_count)?/generate\.sh|tests/switch-host/xlat_breakout_count\.expected|tests/switch-ps3-emulator/breakout_frames/[A-Za-z0-9_.-]+|apps/breakout/Makefile|docs/(translator|breakout|plan)\.md|\.pipeline/(backlog\.md|summaries/030-simd-forms\.md))$'
changed=$( { git diff --name-only "$BASE" -- . ":(exclude)$T"; git ls-files --others --exclude-standard -- . ":(exclude)$T"; } | sort -u)
out=$(printf '%s\n' "$changed" | grep -vE "$allowed" | tr '\n' ' ' | sed 's/ *$//')
test -z "$out" || bad "files outside scope: $out"

if test "$fail" = 0; then echo "ALL CHECKS PASSED"; rm -rf "$L"; else echo "CHECKS FAILED (logs in $L)"; exit 1; fi
