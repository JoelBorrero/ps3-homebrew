#!/usr/bin/env bash
# Checks for ticket 033 (PS3 thread backend). Run inside the lanes container with ps3dev-opt at /opt and devkitPro's
# volume at /opt/devkitpro:  PRIVATE_WORDS=<word list> [SB_PKG_OUT=<folder>] bash .pipeline/033-ps3-threads/checks.sh
# SB_PKG_OUT (default /scratch if it exists) receives the owner's store-buffering package.
set -u
cd "$(git rev-parse --show-toplevel)" || exit 2
T=.pipeline/033-ps3-threads
BASE=$(awk '/^base_sha:/ {print $2; exit}' "$T/01-plan.md")
WORDS=${PRIVATE_WORDS:-}
L=$(mktemp -d /var/tmp/checks033.XXXXXX)
export TMPDIR="$L/tmp" PYTHONDONTWRITEBYTECODE=1
mkdir -p "$TMPDIR"
fail=0
bad() { echo "FAIL: $*"; fail=1; }

# 1. Files
for f in translator/runtime/thread_ps3.c tests/ps3-emulator/xlat_cthreads/Makefile tests/ps3-emulator/xlat_cthreads_lse/Makefile \
  tests/ps3-emulator/xlat_cthreads.expected tests/ps3-emulator/xlat_cthreads_lse.expected; do
  test -s "$f" || bad "missing or empty: $f"
done
cmp -s tests/ps3-emulator/xlat_cthreads.expected tests/translator/expected/cthreads.txt || bad "xlat_cthreads.expected is not QEMU's output"
cmp -s tests/ps3-emulator/xlat_cthreads_lse.expected tests/translator/expected/cthreads_lse.txt || bad "xlat_cthreads_lse.expected is not QEMU's output"
grep -qE '#include *<pthread\.h>|-lpthread' translator/runtime/thread_ps3.c && bad "thread_ps3.c uses pthread"
grep -rqE -- '-lpthread' tests/ps3-emulator/xlat_cthreads tests/ps3-emulator/xlat_cthreads_lse && bad "a PS3 test links libpthread"
grep -q '033' docs/translator.md || bad "docs/translator.md does not describe the PS3 backend (033)"

# 2. Nothing generated or expected changes (added files allowed); committed test files are what regenerate.sh makes
changed=$(git diff --name-only --diff-filter=a "$BASE" -- 'tests/translator/expected' 'tests/translator/generated' 'tests/host/*.expected' \
  'tests/big-endian/*.expected' 'tests/switch-host/*.expected' 'tests/switch-ps3-emulator/*.expected' 'tests/ps3-emulator/*.expected' | tr '\n' ' ')
test -z "$changed" || bad "generated or expected files changed: $changed"
mkdir -p "$L/regen"
{ git ls-files; git ls-files --others --exclude-standard; } | sort -u | tar -cf - -T - | tar -xf - -C "$L/regen"
( cd "$L/regen" && bash tests/translator/regenerate.sh ) > "$L/regen.log" 2>&1 || bad "regenerate.sh failed (log: $L/regen.log)"
d=$(diff -rq tests "$L/regen/tests" 2>&1 | tr '\n' ' ')
test -z "$d" || bad "committed test files differ from regenerate.sh's output: $d"

# 3. Host lanes, one at a time, as at base_sha
n=$( { find tests/host -mindepth 1 -maxdepth 1 -type f -name '*.c'; find tests/host -mindepth 1 -maxdepth 1 -type d; } | wc -l | tr -d ' ')
bash tools/host-lane.sh > "$L/host.log" 2>&1
tail -n 1 "$L/host.log" | grep -qx "host lane: $n passed, 0 failed" || bad "the host lane does not end 'host lane: $n passed, 0 failed' (log: $L/host.log)"
bash tools/big-endian-lane.sh > "$L/be.log" 2>&1 || bad "the big-endian lane failed (log: $L/be.log)"
for t in xlat_cthreads xlat_cthreads_lse; do grep -qE "^PASS .*$t\$" "$L/be.log" || bad "the big-endian lane did not pass $t"; done
ns=$( { find tests/switch-host -mindepth 1 -maxdepth 1 -type f -name '*.c'; find tests/switch-host -mindepth 1 -maxdepth 1 -type d; } | wc -l | tr -d ' ')
HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh > "$L/swhost.log" 2>&1
tail -n 1 "$L/swhost.log" | grep -qx "host lane: $ns passed, 0 failed" || bad "the switch-host lane does not end 'host lane: $ns passed, 0 failed' (log: $L/swhost.log)"

# 4. ps3-emulator: the two threaded tests, 3 times (RPCS3 headless in this container only)
for i in 1 2 3; do
  s=$(date +%s); PS3_TIMEOUT=180 bash tools/ps3-emulator-lane.sh tests/ps3-emulator/xlat_cthreads tests/ps3-emulator/xlat_cthreads_lse > "$L/ps3-$i.log" 2>&1
  echo "ps3-emulator run $i: $(( $(date +%s) - s )) s"
  tail -n 1 "$L/ps3-$i.log" | grep -qx "ps3-emulator lane: 2 passed, 0 failed" || bad "ps3-emulator run $i failed (log: $L/ps3-$i.log)"
done

# 5. The non-threaded PS3 build still works; the owner's store-buffering package builds
before=$(git status --porcelain --untracked-files=all --ignored apps ports third_party tests translator tools)
mkdir -p "$L/app" && printf 'include %s/apps/breakout/Makefile\n' "$(printf '%s' "$PWD" | sed 's/ /\\ /g')" > "$L/app/Makefile"
( source tools/ps3dev-env.sh > /dev/null 2>&1; cd "$L/app" && env -u BREAKOUT_PROFILE make > "$L/app.log" 2>&1 ) || bad "apps/breakout does not build with ppu-gcc (log: $L/app.log)"
mkdir -p "$L/sb" && cp -R tests/ps3-emulator/xlat_cthreads "$L/sb/"
( source tools/ps3dev-env.sh > /dev/null 2>&1; export PS3_REPO="$(pwd -P)"; cd "$L/sb/xlat_cthreads" && make pkg CTHREADS_SB_REPORT=1 > "$L/sb.log" 2>&1 ) \
  || bad "the store-buffering package does not build (log: $L/sb.log)"
if test -s "$L/sb/xlat_cthreads/xlat_cthreads.pkg"; then
  g=$(find "$L/sb/xlat_cthreads/build/gen" -name '*.c' | head -n 1)
  { test -n "$g" && ! cmp -s "$g" tests/translator/generated/cthreads.c; } || bad "the store-buffering package was not translated from its own SB_REPORT build"
  out=${SB_PKG_OUT:-/scratch}
  if test -d "$out"; then mkdir -p "$out/sb033" && cp "$L/sb/xlat_cthreads/xlat_cthreads.pkg" "$out/sb033/" && echo "SB package: $out/sb033/xlat_cthreads.pkg"
  else bad "no folder to keep the SB package in (set SB_PKG_OUT)"; fi
else
  bad "no xlat_cthreads.pkg was built"
fi
test "$(git status --porcelain --untracked-files=all --ignored apps ports third_party tests translator tools)" = "$before" || bad "a PS3 build wrote files in the repo"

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
allowed='^(translator/runtime/(thread\.h|thread_ps3\.c|runtime\.c|pthread\.c)|tests/ps3-emulator/xlat_cthreads(_lse)?(/[A-Za-z0-9_./-]+|\.expected)|tests/translator/([a-z0-9_-]+\.sh|libsrc/cthreads\.c)|docs/(translator|rpcs3|plan)\.md|\.pipeline/(backlog\.md|summaries/033-ps3-threads\.md))$'
changed=$( { git diff --name-only "$BASE" -- . ":(exclude)$T"; git ls-files --others --exclude-standard -- . ":(exclude)$T"; } | sort -u)
out=$(printf '%s\n' "$changed" | grep -vE "$allowed" | tr '\n' ' ' | sed 's/ *$//')
test -z "$out" || bad "files outside scope: $out"
git diff "$BASE" -- translator/runtime/thread.c | grep -q . && bad "thread.c (the POSIX layer) changed"
grep -q "Wclobbered" translator/runtime/runtime.c && bad "runtime.c still turns off -Wclobbered"
test "$(git diff --numstat "$BASE" -- translator/runtime/pthread.c | awk '{print $1+$2}')" -le 4 2>/dev/null || test -z "$(git diff "$BASE" -- translator/runtime/pthread.c)" || bad "pthread.c changed beyond one declaration"

if test "$fail" = 0; then echo "ALL CHECKS PASSED"; rm -rf "$L"; else echo "CHECKS FAILED (logs in $L)"; exit 1; fi
