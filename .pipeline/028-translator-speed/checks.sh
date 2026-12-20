#!/usr/bin/env bash
# Checks for ticket 028 (Translator speed). Run inside the lanes container with ps3dev-opt at /opt and devkitPro's
# volume at /opt/devkitpro:  PRIVATE_WORDS=<word list> bash .pipeline/028-translator-speed/checks.sh
set -u
cd "$(git rev-parse --show-toplevel)" || exit 2
T=.pipeline/028-translator-speed
BASE=$(awk '/^base_sha:/ {print $2; exit}' "$T/01-plan.md")
WORDS=${PRIVATE_WORDS:-}
L=$(mktemp -d /var/tmp/checks028.XXXXXX)
export TMPDIR="$L/tmp" PYTHONDONTWRITEBYTECODE=1
mkdir -p "$TMPDIR"
fail=0
bad() { echo "FAIL: $*"; fail=1; }

# 1. Files
for f in tools/expansion.py tests/host/xlat_entry.expected; do test -s "$f" || bad "missing or empty: $f"; done
test -d tests/host/xlat_entry || bad "missing tests/host/xlat_entry"
grep -q -- "words" translator/recomp.py || bad "recomp.py has no --count=words mode"
grep -qiE "^#+ .*After 028" docs/assessment.md || bad "docs/assessment.md has no 'After 028' section"

# 2. Every existing .expected file is unchanged from base_sha
changed=$(git diff --name-only --diff-filter=a "$BASE" -- 'tests/translator/expected' 'tests/host/*.expected' 'tests/switch-host/*.expected' 'tests/switch-ps3-emulator/*.expected' 'tests/big-endian' | tr '\n' ' ')
test -z "$changed" || bad "expected outputs or big-endian tests changed: $changed"

# 2b. The committed translator test C is what regenerate.sh makes now
mkdir -p "$L/regen"
{ git ls-files; git ls-files --others --exclude-standard; } | sort -u | tar -cf - -T - | tar -xf - -C "$L/regen"
( cd "$L/regen" && bash tests/translator/regenerate.sh ) > "$L/regen.log" 2>&1 || bad "regenerate.sh failed (log: $L/regen.log)"
d=$(diff -rq tests "$L/regen/tests" 2>&1 | tr '\n' ' ')
test -z "$d" || bad "committed test files differ from regenerate.sh's output: $d"

# 3. Lanes, one at a time
n=$( { find tests/host -mindepth 1 -maxdepth 1 -type f -name '*.c'; find tests/host -mindepth 1 -maxdepth 1 -type d; } | wc -l | tr -d ' ')
bash tools/host-lane.sh > "$L/host.log" 2>&1
tail -n 1 "$L/host.log" | grep -qx "host lane: $n passed, 0 failed" || bad "the host lane does not end 'host lane: $n passed, 0 failed' (log: $L/host.log)"
grep -qE '^PASS .*xlat_entry' "$L/host.log" || bad "the host lane did not pass xlat_entry"
ns=$( { find tests/switch-host -mindepth 1 -maxdepth 1 -type f -name '*.c'; find tests/switch-host -mindepth 1 -maxdepth 1 -type d; } | wc -l | tr -d ' ')
HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh > "$L/swhost.log" 2>&1
tail -n 1 "$L/swhost.log" | grep -qx "host lane: $ns passed, 0 failed" || bad "the switch-host lane does not end 'host lane: $ns passed, 0 failed' (log: $L/swhost.log)"
bash tools/big-endian-lane.sh > "$L/be.log" 2>&1 || bad "the big-endian lane failed (log: $L/be.log)"
PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh > "$L/swps3.log" 2>&1 || bad "the switch-ps3-emulator lane failed (log: $L/swps3.log)"
for t in nxhello_frames breakout_frames; do grep -qE "^PASS .*$t\$" "$L/swps3.log" || bad "the switch-ps3-emulator lane did not pass $t"; done

# 4. The expansion ratio on Breakout: at most 4.2 now; base_sha's generator about 11.4 (method agrees with 027)
python3 tools/expansion.py --breakout "$L/exp-new" > "$L/exp-new.log" 2>&1 || bad "tools/expansion.py failed (log: $L/exp-new.log)"
new=$(awk '/^ratio:/ {print $2; exit}' "$L/exp-new.log")
python3 -c "import sys; sys.exit(0 if 0 < float('${new:-0}') <= 4.2 else 1)" || bad "expansion ratio '${new:-none}' is not at most 4.2 (log: $L/exp-new.log)"
mkdir -p "$L/base" && git archive "$BASE" translator | tar -x -C "$L/base"
python3 tools/expansion.py --breakout "$L/exp-old" --recomp "$L/base/translator/recomp.py" > "$L/exp-old.log" 2>&1 || bad "tools/expansion.py with base_sha's recompiler failed (log: $L/exp-old.log)"
old=$(awk '/^ratio:/ {print $2; exit}' "$L/exp-old.log")
python3 -c "import sys; sys.exit(0 if 10.0 <= float('${old:-0}') <= 13.0 else 1)" || bad "base_sha's ratio '${old:-none}' is not near 027's 11.4 (log: $L/exp-old.log)"
echo "expansion: base $old, now $new"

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
allowed='^(translator/recomp\.py|translator/runtime/[a-z_]+\.[ch]|tools/expansion\.py|tests/translator/generated/[a-z0-9_]+\.c|tests/host/xlat_entry(/[A-Za-z0-9_.-]+|\.expected)|docs/(translator|assessment|plan)\.md|\.pipeline/(backlog\.md|summaries/028-translator-speed\.md))$'
changed=$( { git diff --name-only "$BASE" -- . ":(exclude)$T"; git ls-files --others --exclude-standard -- . ":(exclude)$T"; } | sort -u)
out=$(printf '%s\n' "$changed" | grep -vE "$allowed" | tr '\n' ' ' | sed 's/ *$//')
test -z "$out" || bad "files outside scope: $out"

if test "$fail" = 0; then echo "ALL CHECKS PASSED"; rm -rf "$L"; else echo "CHECKS FAILED (logs in $L)"; exit 1; fi
