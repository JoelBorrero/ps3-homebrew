#!/usr/bin/env bash
# Checks for ticket 027 (Assessment). Run inside the lanes container with ps3dev-opt at /opt and devkitPro's volume
# at /opt/devkitpro:  PRIVATE_WORDS=<word list> bash .pipeline/027-assessment/checks.sh
set -u
cd "$(git rev-parse --show-toplevel)" || exit 2
REPO=$PWD
T=.pipeline/027-assessment
BASE=$(awk '/^base_sha:/ {print $2; exit}' "$T/01-plan.md")
WORDS=${PRIVATE_WORDS:-}
L=$(mktemp -d /var/tmp/checks027.XXXXXX)
export TMPDIR="$L/tmp" PYTHONDONTWRITEBYTECODE=1
mkdir -p "$TMPDIR"
fail=0
bad() { echo "FAIL: $*"; fail=1; }

# 1. Files
for f in docs/assessment.md tests/switch-host/xlat_breakout_count/main.c tests/switch-host/xlat_breakout_count/generate.sh \
  tests/switch-host/xlat_breakout_count.expected; do test -s "$f" || bad "missing or empty: $f"; done
grep -q -- "--count" translator/recomp.py || bad "recomp.py has no --count option"

# 2. Without --count, generated C is unchanged from base_sha's recompiler
for t in xlat_nxhello xlat_breakout; do
  mkdir -p "$L/new/$t" "$L/old/$t"
  bash tests/switch-host/$t/generate.sh "$L/new/$t" > "$L/new-$t.log" 2>&1 || bad "$t generate.sh failed (log: $L/new-$t.log)"
done
git worktree add -q "$L/base" "$BASE" > /dev/null 2>&1 || bad "cannot check out base_sha"
for t in xlat_nxhello xlat_breakout; do
  ( cd "$L/base" && bash tests/switch-host/$t/generate.sh "$L/old/$t" ) > "$L/old-$t.log" 2>&1 || bad "base $t generate.sh failed (log: $L/old-$t.log)"
  for c in "$L/old/$t"/*.c; do
    test -f "$c" || continue
    cmp -s "$c" "$L/new/$t/$(basename "$c")" || bad "$t: $(basename "$c") differs from base_sha's without --count"
  done
done
git worktree remove --force "$L/base" > /dev/null 2>&1

# 3. Lanes
n=$( { find tests/host -mindepth 1 -maxdepth 1 -type f -name '*.c'; find tests/host -mindepth 1 -maxdepth 1 -type d; } | wc -l | tr -d ' ')
bash tools/host-lane.sh > "$L/host.log" 2>&1
tail -n 1 "$L/host.log" | grep -qx "host lane: $n passed, 0 failed" || bad "the host lane does not end 'host lane: $n passed, 0 failed' (log: $L/host.log)"
ns=$( { find tests/switch-host -mindepth 1 -maxdepth 1 -type f -name '*.c'; find tests/switch-host -mindepth 1 -maxdepth 1 -type d; } | wc -l | tr -d ' ')
HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh > "$L/swhost.log" 2>&1
tail -n 1 "$L/swhost.log" | grep -qx "host lane: $ns passed, 0 failed" || bad "the switch-host lane does not end 'host lane: $ns passed, 0 failed' (log: $L/swhost.log)"
grep -qE '^PASS .*xlat_breakout_count' "$L/swhost.log" || bad "the switch-host lane did not pass xlat_breakout_count"

# 4. apps/breakout builds with and without the profile, writing nothing in the repo
before=$(git status --porcelain --untracked-files=all --ignored apps ports third_party tests translator tools)
for p in 0 1; do
  mkdir -p "$L/app$p" && printf 'include %s/apps/breakout/Makefile\n' "$REPO" > "$L/app$p/Makefile"
  ( source tools/ps3dev-env.sh > /dev/null 2>&1; cd "$L/app$p" && BREAKOUT_PROFILE=$p make > "$L/app$p.log" 2>&1 ) || bad "apps/breakout with BREAKOUT_PROFILE=$p failed (log: $L/app$p.log)"
done
test "$(git status --porcelain --untracked-files=all --ignored apps ports third_party tests translator tools)" = "$before" || bad "building apps/breakout wrote files in the repo"

# 5. The report
for h in 'Measurements' 'PS3 estimate' 'Completeness' 'SDL2' 'Verdict' 'Owner'; do
  grep -qiE "^#+ .*$h" docs/assessment.md || bad "docs/assessment.md has no section heading containing '$h'"
done
grep -qiE '\b(go|no-go)\b' docs/assessment.md || bad "docs/assessment.md states no go or no-go"

# 6. No personal data; nothing built in the repo
if test -n "$WORDS" && test -f "$WORDS"; then
  hits=$(grep -rliEf "$WORDS" --exclude-dir=.git . | tr '\n' ' ')
  test -z "$hits" || bad "personal data in: $hits"
else
  bad "PRIVATE_WORDS is unset or not a file"
fi
hits=$(grep -rlE '[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[a-z]{2,}' --exclude-dir=.git --exclude-dir=third_party . | tr '\n' ' ')
test -z "$hits" || bad "email address in: $hits"
test -z "$( { git ls-files; git ls-files --others --exclude-standard; } | grep -E '\.(elf|self|pkg|o|nro|nso|map)$|/gen/')" || bad "a build output is in the repo"

# 7. Scope
allowed='^(translator/recomp\.py|translator/runtime/[a-z_]+\.[ch]|tests/switch-host/xlat_breakout_count(/(main\.c|generate\.sh)|\.expected)|apps/breakout/(Makefile|source/[a-z0-9_]+\.[ch])|docs/(assessment|translator|breakout|plan)\.md|\.pipeline/(backlog\.md|summaries/027-assessment\.md))$'
changed=$( { git diff --name-only "$BASE" -- . ":(exclude)$T"; git ls-files --others --exclude-standard -- . ":(exclude)$T"; } | sort -u)
out=$(printf '%s\n' "$changed" | grep -vE "$allowed" | tr '\n' ' ' | sed 's/ *$//')
test -z "$out" || bad "files outside scope: $out"

if test "$fail" = 0; then echo "ALL CHECKS PASSED"; rm -rf "$L"; else echo "CHECKS FAILED (logs in $L)"; exit 1; fi
