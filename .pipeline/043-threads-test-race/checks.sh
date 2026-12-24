#!/usr/bin/env bash
# Checks for ticket 043 (the lost count in the threads test). Run inside the lanes container with ps3dev-opt at /opt:
#   PRIVATE_WORDS=<word list> bash .pipeline/043-threads-test-race/checks.sh
# It needs a memory disk at /memdisk: start the container with --tmpfs /memdisk:size=512m (see part 2).
set -u
cd "$(git rev-parse --show-toplevel)" || exit 2
T=.pipeline/043-threads-test-race
BASE=$(awk '/^base_sha:/ {print $2; exit}' "$T/01-plan.md")
# Without a working git the checks below would pass on empty output (in a worktree, mount the shared .git at its own path).
HEAD_SHA=$(git rev-parse --verify HEAD) && git cat-file -e "$BASE^{commit}" && FILES=$(git ls-files | wc -l) && test "$FILES" -gt 0 \
  || { echo "checks: git does not work here, or the base commit '$BASE' is missing" >&2; exit 2; }
echo "git works: HEAD $HEAD_SHA, base $BASE, $FILES files"
# saves_disk's temporary folder. The test saves files, and RPCS3 syncs each one to the disk. On a disk that other work keeps busy the
# test spends its 300 s waiting for those syncs. On a memory disk a sync costs nothing. The limit and the test are the same.
MEM=/memdisk
test "$(stat -f -c %T "$MEM" 2> /dev/null)" = tmpfs && test "$(df -Pm "$MEM" | awk 'NR == 2 {print $4}')" -ge 400 \
  || { echo "checks: no memory disk with 400 MB free at $MEM; start the container with --tmpfs $MEM:size=512m" >&2; exit 2; }
WORDS=${PRIVATE_WORDS:-}
L=$(mktemp -d /var/tmp/checks043.XXXXXX)
export TMPDIR="$L/tmp" PYTHONDONTWRITEBYTECODE=1
mkdir -p "$TMPDIR"
fail=0
bad() { echo "FAIL: $*"; fail=1; }

before=$(git status --porcelain --untracked-files=all --ignored apps ports third_party tests translator tools engine)

# 1. The source: a count for each mutex, no shared one
C=tests/translator/libsrc/cthreads.c
grep -qw rec_count "$C" && bad "$C still has the shared count"
grep -q 'recurse(&rec_static, &rec_static_count, 3);' "$C" && grep -q 'recurse(&rec_init, &rec_init_count, 2);' "$C" \
  || bad "$C does not give each mutex its own count"
test "$(grep -A2 -x '  n = \*count;' "$C" | tr -d '\n')" = '  n = *count;  sched_yield();  *count = n + 1;' || bad "$C does not yield between the read and the write of the count"

# 2. The lanes, in three groups side by side (more at once and RPCS3 meets its time limit on a busy machine)
run() { local n=$1 t=$SECONDS rc=0; shift; "$@" > "$L/$n.log" 2>&1 || rc=$?; echo "$rc" > "$L/$n.rc"; echo "$n: exit $rc after $((SECONDS - t)) s"; }
P=tests/ps3-emulator
ps3() { local n=$1; shift; run "$n" env PS3_TIMEOUT=300 bash tools/ps3-emulator-lane.sh "$@"; }
( run host bash tools/host-lane.sh; ps3 ps3a $P/basics3d_frames $P/hello_frames $P/input_frames $P/kart_frames ) &
run be bash tools/big-endian-lane.sh &
( ps3 ps3b $P/kart_packs_frames $P/lane_selftest $P/split_frames
  TMPDIR=$MEM ps3 ps3d $P/saves_disk
  ps3 ps3c $P/sprites_frames $P/triangle_frames $P/xlat_cthreads $P/xlat_cthreads_lse ) &

# 3. No expected output changed; the committed test files are what regenerate.sh makes
changed=$(git diff --name-only "$BASE" -- 'tests/*.expected' tests/translator/expected | tr '\n' ' ')
test -z "$changed" || bad "expected files changed: $changed"
mkdir -p "$L/regen"
{ git ls-files; git ls-files --others --exclude-standard; } | sort -u | while IFS= read -r f; do test ! -e "$f" || printf '%s\n' "$f"; done \
  | tar -cf - -T - | tar -xf - -C "$L/regen"
( cd "$L/regen" && bash tests/translator/regenerate.sh ) > "$L/regen.log" 2>&1 || bad "regenerate.sh failed (log: $L/regen.log)"
d=$(diff -rq tests "$L/regen/tests" 2>&1 | tr '\n' ' ')
test -z "$d" || bad "committed test files differ from regenerate.sh's output: $d"

# 4. The lanes' results
wait
tests_in() { { find "$1" -mindepth 1 -maxdepth 1 -type f -name '*.c'; find "$1" -mindepth 1 -maxdepth 1 -type d; } | wc -l | tr -d ' '; }
for t in host:53:host:host be:38:big-endian:big-endian; do
  IFS=: read -r n want dir name <<< "$t"
  test "$(tests_in "tests/$dir")" = "$want" || bad "tests/$dir does not have $want tests"
  tail -n 1 "$L/$n.log" | grep -qx "$name lane: $want passed, 0 failed" || bad "the $name lane did not pass whole (log: $L/$n.log)"
done
for t in a:4 b:3 c:4 d:1; do
  n=${t%:*}
  tail -n 1 "$L/ps3$n.log" | grep -qx "ps3-emulator lane: ${t#*:} passed, 0 failed" || bad "a part of the ps3-emulator lane failed (log: $L/ps3$n.log)"
done
test "$(tests_in $P)" = 12 && test "$(cat "$L"/ps3{a,b,c,d}.log | grep "^PASS $P/" | sort -u | wc -l | tr -d ' ')" = 12 \
  || bad "the ps3-emulator lane did not pass all 12 tests"
for n in host be ps3a ps3b ps3c ps3d; do test "$(cat "$L/$n.rc")" = 0 || bad "$n failed (log: $L/$n.log)"; done
test "$(git status --porcelain --untracked-files=all --ignored apps ports third_party tests translator tools engine)" = "$before" || bad "a build or a test wrote files in the repo"

# 5. No personal data; scope
if test -n "$WORDS" && test -s "$WORDS"; then
  # Only the top-level .git is left out: in a worktree it is a file, git's own and never committed, that holds a path of this machine.
  hits=$(find . -mindepth 1 -maxdepth 1 ! -name .git -exec grep -rliEf "$WORDS" {} + | tr '\n' ' ')
  test -z "$hits" || bad "personal data in: $hits"
else
  bad "PRIVATE_WORDS is unset, empty or not a file"
fi
allowed='^(tests/translator/(libsrc/cthreads|generated/cthreads(_lse)?)\.c|docs/plan\.md|\.pipeline/(backlog\.md|summaries/043-threads-test-race\.md))$'
out=$( { git diff --name-only "$BASE" -- . ":(exclude)$T"; git ls-files --others --exclude-standard -- . ":(exclude)$T"; } | sort -u | grep -vE "$allowed" | tr '\n' ' ')
test -z "$out" || bad "files outside scope: $out"

for n in host be ps3a ps3b ps3c ps3d; do
  grep -hE "lane: [0-9]+ passed" "$L/$n.log"
  test "$(cat "$L/$n.rc")" = 0 || grep -hA12 '^FAIL' "$L/$n.log"
done
if test "$fail" = 0; then echo "ALL CHECKS PASSED"; rm -rf "$L"; else echo "CHECKS FAILED (logs in $L)"; exit 1; fi
