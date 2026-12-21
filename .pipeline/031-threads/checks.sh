#!/usr/bin/env bash
# Checks for ticket 031 (Threads). Run inside the lanes container with ps3dev-opt at /opt and devkitPro's volume at
# /opt/devkitpro:  PRIVATE_WORDS=<word list> bash .pipeline/031-threads/checks.sh
set -u
cd "$(git rev-parse --show-toplevel)" || exit 2
T=.pipeline/031-threads
BASE=$(awk '/^base_sha:/ {print $2; exit}' "$T/01-plan.md")
WORDS=${PRIVATE_WORDS:-}
L=$(mktemp -d /var/tmp/checks031.XXXXXX)
export TMPDIR="$L/tmp" PYTHONDONTWRITEBYTECODE=1
mkdir -p "$TMPDIR"
fail=0
bad() { echo "FAIL: $*"; fail=1; }

# 1. Files
for f in tests/translator/libsrc/cthreads.c tests/translator/expected/cthreads.txt tests/translator/expected/cthreads_lse.txt \
  tests/host/xlat_cthreads.expected tests/host/xlat_cthreads_lse.expected \
  tests/big-endian/xlat_cthreads.expected tests/big-endian/xlat_cthreads_lse.expected; do
  test -s "$f" || bad "missing or empty: $f"
done
grep -q 'cthreads' tests/translator/regenerate.sh || bad "regenerate.sh does not build cthreads"
grep -qiE '^#+ .*thread' docs/translator.md || bad "docs/translator.md has no section on threads"

# 2. Expected outputs unchanged (added files allowed); committed test files are what regenerate.sh makes
changed=$(git diff --name-only --diff-filter=a "$BASE" -- 'tests/translator/expected' 'tests/host/*.expected' 'tests/big-endian/*.expected' \
  'tests/switch-host/*.expected' 'tests/switch-ps3-emulator/*.expected' | tr '\n' ' ')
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
for t in xlat_cthreads xlat_cthreads_lse; do grep -qE "^PASS .*$t\$" "$L/host.log" || bad "the host lane did not pass $t"; done
bash tools/big-endian-lane.sh > "$L/be.log" 2>&1 || bad "the big-endian lane failed (log: $L/be.log)"
for t in xlat_cthreads xlat_cthreads_lse; do grep -qE "^PASS .*$t\$" "$L/be.log" || bad "the big-endian lane did not pass $t"; done
ns=$( { find tests/switch-host -mindepth 1 -maxdepth 1 -type f -name '*.c'; find tests/switch-host -mindepth 1 -maxdepth 1 -type d; } | wc -l | tr -d ' ')
HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh > "$L/swhost.log" 2>&1
tail -n 1 "$L/swhost.log" | grep -qx "host lane: $ns passed, 0 failed" || bad "the switch-host lane does not end 'host lane: $ns passed, 0 failed' (log: $L/swhost.log)"

# 4. Repeatability: the threaded tests pass 5 more times on the host lane (scheduling must not change the output)
for i in 1 2 3 4 5; do
  bash tools/host-lane.sh tests/host/xlat_cthreads tests/host/xlat_cthreads_lse > "$L/rep$i.log" 2>&1
  tail -n 1 "$L/rep$i.log" | grep -qx "host lane: 2 passed, 0 failed" || bad "repeat $i of the threaded host tests failed (log: $L/rep$i.log)"
done

# 4b. The PS3 build of the runtime is unchanged for programs without threads: build apps/breakout with ppu-gcc
before=$(git status --porcelain --untracked-files=all --ignored apps ports third_party tests translator tools)
mkdir -p "$L/app" && printf 'include %s/apps/breakout/Makefile\n' "$PWD" > "$L/app/Makefile"
( source tools/ps3dev-env.sh > /dev/null 2>&1; cd "$L/app" && env -u BREAKOUT_PROFILE make > "$L/app.log" 2>&1 ) || bad "apps/breakout does not build with ppu-gcc (log: $L/app.log)"
test "$(git status --porcelain --untracked-files=all --ignored apps ports third_party tests translator tools)" = "$before" || bad "building apps/breakout wrote files in the repo"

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
allowed='^(translator/recomp\.py|translator/runtime/[a-z_]+\.[ch]|tests/translator/(libsrc/cthreads\.c|regenerate\.sh|generated/[a-z0-9_]+\.c|expected/cthreads(_lse)?\.txt)|tests/(host|big-endian)/xlat_cthreads(_lse)?(/main\.c|\.expected)|tools/(host|big-endian)-lane\.sh|docs/(translator|plan)\.md|\.pipeline/(backlog\.md|summaries/031-threads\.md))$'
changed=$( { git diff --name-only "$BASE" -- . ":(exclude)$T"; git ls-files --others --exclude-standard -- . ":(exclude)$T"; } | sort -u)
out=$(printf '%s\n' "$changed" | grep -vE "$allowed" | tr '\n' ' ' | sed 's/ *$//')
test -z "$out" || bad "files outside scope: $out"

if test "$fail" = 0; then echo "ALL CHECKS PASSED"; rm -rf "$L"; else echo "CHECKS FAILED (logs in $L)"; exit 1; fi
