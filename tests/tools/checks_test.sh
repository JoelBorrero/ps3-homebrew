#!/usr/bin/env bash
# Tests of tools/checks.sh in a small repo with fake lanes and planted faults, and one of tools/lanes-container.sh with
# a stand-in for docker. Needs bash 5, git and make (the lanes container):
#   bash tests/tools/checks_test.sh [case ...]
# Faults that do not touch each other share one run, and the list of failures of that run must be exactly the expected
# one, so each fault is still proved. The cases run side by side, TEST_JOBS at once (default 3); each run of the script
# is stopped after RUN_LIMIT seconds (default 300).
set -u
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
W=$(mktemp -d) || exit 2
trap 'rm -rf "$W"' EXIT
# The cases put stand-ins for programs in it. A memory disk is fine, but docker's --tmpfs is mounted noexec by default.
printf '#!/bin/sh\n' > "$W/runs" && chmod +x "$W/runs" && "$W/runs" 2> /dev/null \
  || { echo "checks_test: programs cannot run in $W (mounted noexec?); set TMPDIR to a folder where they can" >&2; exit 2; }
export W RUN_LIMIT=${RUN_LIMIT:-300}
unset PRIVATE_WORDS CHECKS_LOGS CHECKS_MEMORY JOBS
export GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_SYSTEM=/dev/null
git() { command git -c user.name=test -c user.email=test -c commit.gpgsign=false "$@"; }

# --- The fake repo. A test's file says what the lane does with it.
F=$W/fake
mkdir -p "$F"/{tools,translator,docs,engine,apps/pack,tests/{host,big-endian,switch-host,ps3-emulator,switch-ps3-emulator,tools,translator/{expected,generated}},.pipeline/900-fake} && cd "$F" || exit 2
cp "$here/../../tools/checks.sh" "$here/../../tools/lanes-container.sh" tools/
cat > tools/host-lane.sh <<'X'
name=${0##*/}; name=${name%-lane.sh}
if test -d "$1"; then how=$(< "$1/how"); else how=$(< "$1"); fi
up() { local w p; while read -r w p; do if test "$w" = PPid:; then echo "$p"; fi; done < "/proc/$1/status"; } # <process>: its parent
end() { echo "$name lane: $1 passed, $2 failed"; }
# What the caller's shell had set must not reach a lane.
for v in $(compgen -e); do
  case $v in HOST_CC|HOST_TESTS_DIR|BE_*|PS3_TESTS_DIR|RPCS3*|LANES_REPO|made|WORK|L|JOBS|CHECKS_LOGS|CHECKS_MEMORY|PRIVATE_WORDS) echo "$v is still set"; exit 9 ;; esac
done
case $how in
  pass) echo "PASS $1"; end 1 0 ;;
  fail) echo "FAIL $1 (output)"; echo 'the reason'; end 0 1; exit 1 ;;
  memory) # says where it is, and goes on as "kill", so that its files are left
    case $TMPDIR in /dev/shm/*/checks.*) echo "on the memory disk"; touch "$TMPDIR/file" ;; *) echo "not on the memory disk"; exit 7 ;; esac
    how=kill ;;&
  kill | memory | stop-queue) # the job's own shell, two below xargs, or xargs
    p=$$ below=$$ job=$$
    until test "$(< "/proc/$p/comm")" = xargs; do job=$below below=$p p=$(up "$p"); done
    if test "$how" = kill; then kill -9 "$job"; else kill -9 "$p"; fi
    sleep 1 ;;
  255) echo "PASS $1"; end 1 0; exit 255 ;;
  pass-exit-1) echo "PASS $1"; end 1 0; exit 1 ;;
  no-pass) end 1 0 ;;
  no-count) echo "PASS $1" ;;
  empty-code) ln -s /dev/null ../logs/checks/big-endian.a.c.rc; echo "PASS $1"; end 1 0 ;;
  limit | limit-once | limit-wrong) # the time runs out; in the second try it does so again, or the test passes, or its output is wrong
    f=../tries.${1//\//.}
    echo "$name ${HOST_TIMEOUT:-} ${PS3_TIMEOUT:-}" >> "$f"
    if test "$(wc -l < "$f")" -gt 1; then
      # Alone: all other jobs have ended.
      ended=(../logs/checks/*.rc) jobs=("$TMPDIR"/../../commands/*)
      test "$((${#ended[@]} + 1))" = "${#jobs[@]}" || { echo "not alone: ${#ended[@]} of ${#jobs[@]} jobs have ended"; exit 9; }
      case $how in
        limit-once) echo 'time: 7 s of 300 s'; echo "PASS $1"; end 1 0; exit ;;
        limit-wrong) echo "FAIL $1 (output)"; end 0 1; exit 1 ;;
      esac
    fi
    if test "$name" = ps3-emulator; then echo "FAIL $1 (timeout)"; echo 'time limit: RPCS3 300 s, 1 of 2 lines'
    else echo "FAIL $1 (generate)"; echo 'time limit: generate.sh 120 s'; fi
    end 0 1; exit 1 ;;
  # Logs that look nearly like it
  limit-below) echo "FAIL $1 (generate)"; echo '    the program says:'; echo 'time limit: generate.sh 120 s'; end 0 1; exit 1 ;;
  limit-program) echo "FAIL $1 (timeout)"; echo 'time limit: generate.sh 120 s'; end 0 1; exit 1 ;;
  limit-exit-0) echo "FAIL $1 (generate)"; echo 'time limit: generate.sh 120 s'; end 0 1 ;;
  limit-exit-2) echo "FAIL $1 (generate)"; echo 'time limit: generate.sh 120 s'; end 0 1; exit 2 ;;
  limit-no-end) echo "FAIL $1 (generate)"; echo 'time limit: generate.sh 120 s'; exit 1 ;;
  write) echo x > engine/written; echo "PASS $1"; end 1 0 ;;
  change) echo x >> engine/video.c; echo "PASS $1"; end 1 0 ;;
esac
X
cp tools/host-lane.sh tools/big-endian-lane.sh
cp tools/host-lane.sh tools/ps3-emulator-lane.sh
echo '# nothing to set' > tools/ps3dev-env.sh
echo 'echo "list $1"' > translator/recomp.py
for l in vector lib nx sdl; do printf '<!-- %s-list -->\n```\nlist --%s-list\n```\n<!-- /%s-list -->\n' $l $l $l; done > docs/translator.md
echo other > docs/other.md
echo 'int video;' > engine/video.c
echo 'echo made > tests/translator/generated/one.c' > tests/translator/regenerate.sh
echo made > tests/translator/generated/one.c
echo out > tests/translator/expected/one.txt
cp "$here/run.sh" tests/tools/
echo 'echo "fake test: 1 passed, 0 failed"' | tee tests/tools/one_test.sh > tests/tools/two_test.sh
# In the place of the real script, which needs the SDK (package_test.sh tests that one): the same arguments, and a make that runs side by side.
cat > tools/package.sh <<'X'
test "$1 $2 $5" = '--build --keep 01.00' && test "$#" = 8 && test ! -e "$3" && test -d "$4" || { echo "bad arguments: $*"; exit 9; }
echo "asked for $6 $7 $8"
dir=$(mktemp -d) && printf 'include %s/apps/%s/Makefile\n' "$PWD" "$7" > "$dir/Makefile" && make -j3 -C "$dir" pkg || exit 1
mv "$dir" "$3"
X
for t in host/a host/b big-endian/a; do echo pass > tests/$t.c; echo out > tests/$t.expected; done
echo pass > tests/host/bare.c
for t in switch-host/xlat_x switch-host/xlat_nxhello switch-ps3-emulator/x_frames switch-ps3-emulator/nxhello_frames ps3-emulator/p ps3-emulator/q; do
  mkdir tests/$t && echo pass > tests/$t/how && echo out > tests/$t.expected
done
echo 'another frame' > tests/switch-ps3-emulator/nxhello_frames.expected
cat > apps/pack/Makefile <<'X'
pkg:
	mkdir -p build/pkg build/gen
	echo self > pack.self
	echo UP0001-PACK00001_00-0000000000000000 > pack.pkg
	echo UP0001-PACK00001_00-0000000000000000 > pack.gnpdrm.pkg
	printf 'TITLE\0Pack it\0\0\0' > build/pkg/PARAM.SFO
	echo 'int main;' > build/gen/pack.c
	echo 'unsupported: 0' > build/gen/stats.txt
X
echo '*.self' > .gitignore
export P=.pipeline/900-fake/01-plan.md C=.pipeline/900-fake/checks.sh
echo x > "$P"
git init -q . && git add -A && git commit -qm base && base=$(git rev-parse HEAD) && git update-ref refs/remotes/origin/main "$base" || exit 2
printf -- '---\nstatus: approved\nbase_sha: %s\nlanes: host, switch-host, big-endian, ps3-emulator, switch-ps3-emulator, real-ps3\n---\n' "$base" > "$P"
cat > "$C" <<'X'
SCOPE=('engine/*' 'tests/*')
PACKAGES=()
ticket_before() { return 0; }
ticket_after() { return 0; }
X
git add -A && git commit -qm ticket || exit 2
echo 'zebra[ -]word' > "$W/words"
# Python takes half a second to start under emulation, four times a run. The fake recomp.py is a shell script.
mkdir "$W/python" && printf '#!/bin/sh\nexec sh "$@"\n' > "$W/python/python3" && chmod +x "$W/python/python3" && PATH=$W/python:$PATH || exit 2

# --- Helpers of the cases
# check <expected exit> <text of the output> ...: runs the checks in this copy, after the faults were planted. The caller's
# shell has a value for the script's own names, among them a folder that must survive.
check() {
  local want=$1 rc=0 text last out keep=$PWD/../keep
  shift
  test -d ../logs || mkdir ../logs
  test -d "$keep" || mkdir "$keep"
  echo mine > "$keep/file"
  made="$keep" made_memory="$keep" WORK="$keep" L="$keep" HOST_CC=x HOST_TESTS_DIR=x BE_CC=x BE_QEMU=x BE_CFLAGS=x BE_LDLIBS=x BE_TESTS_DIR=x BE_TIMEOUT=x \
    PS3_TESTS_DIR=x RPCS3=x RPCS3_KEEP=x LANES_REPO=x PRIVATE_WORDS="${WORDS-$W/words}" CHECKS_LOGS="${LOGS-$PWD/../logs}" JOBS="${CHECK_JOBS:-2}" \
    timeout -k 5 "$RUN_LIMIT" bash tools/checks.sh ${SLUG-900-fake} > ../out 2>&1 || rc=$?
  out=$(< ../out)
  last=${out##*$'\n'}
  test "$rc" = "$want" || { echo "exit $rc, not $want"; return 1; }
  test -f "$keep/file" || { echo "the caller's folder is gone"; return 1; }
  if test "$want" = 0; then test "$last" = 'ALL CHECKS PASSED'; else [[ $last == 'CHECKS FAILED'* ]] && [[ $out != *'ALL CHECKS PASSED'* ]]; fi || { echo "the last line is: $last"; return 1; }
  for text; do [[ $out == *"$text"* ]] || { echo "the output does not say: $text"; return 1; }; done
}
# fails <reason> ...: the last run's failures are exactly these
fails() { printf '%s\n' "$@" | sort | diff - <(sort ../logs/checks/failures) || { echo "< a planted fault that was not reported, > one that was not planted"; return 1; }; }
# dies <text>: the run ends before its start; then the copy has its plan and checks.sh as new, for the next fault of the same case
dies() {
  check 2 "$1" || { echo "in the fault: $1"; return 1; }
  [[ $(< ../out) != *'jobs at once'* ]] || { echo "it did start: $1"; return 1; }
  rm -rf ../logs && cp "$W/fake/$P" "$W/fake/$C" .pipeline/900-fake/
}
lanes() { sed -i "s/^lanes: .*/lanes: $1/" "$P"; }
after() { sed -i '/^ticket_after/d' "$C" && printf 'ticket_after() { %s; }\n' "$1" >> "$C"; } # <body>
git_without() { # <a word of the git command that fails>
  mkdir -p ../bin && printf '#!/bin/sh\ncase " $* " in *" %s "*) echo "planted" >&2; exit 128 ;; esac\nexec %s "$@"\n' "$1" "$(type -P git)" > ../bin/git && chmod +x ../bin/git && PATH=$PWD/../bin:$PATH
}
address() { printf 'some%sexample.org\n' @; }

# --- The cases, those with the most jobs first
# Every way a job can fail; the jobs after it still run.
case_jobs() {
  echo 'exit 1' > tests/tools/run.sh
  echo 'exit 3' >> tests/translator/regenerate.sh
  echo 255 > tests/ps3-emulator/p/how; echo kill > tests/ps3-emulator/q/how
  echo no-pass > tests/switch-ps3-emulator/x_frames/how; echo no-count > tests/switch-ps3-emulator/nxhello_frames/how
  echo pass-exit-1 > tests/switch-host/xlat_x/how; echo empty-code > tests/big-endian/a.c; echo fail > tests/host/a.c
  check 1 'regenerate.sh failed' 'host: 2 passed (3 + 0), 1 by exit code only' 'switch-host: 1 passed (2 + 0)' 'big-endian: 0 passed' \
    '--- to run it alone: HOST_TIMEOUT=60 bash tools/host-lane.sh tests/host/a.c' \
    '--- to run it alone: PS3_TIMEOUT=300 bash tools/ps3-emulator-lane.sh tests/ps3-emulator/p' || return 1
  grep -qx 'the reason' ../out && grep -qx 'the reason' ../logs/checks/host.a.c.log || { echo "the job's log is not shown or kept"; return 1; }
  fails tests-tools/{one,two}_test.sh': exit 1' 'regenerate: exit 1' 'ps3-emulator/p: exit 255' 'ps3-emulator/q: no exit code: it was killed or never ran' \
    'switch-ps3-emulator/x_frames: exit 0, but no PASS line' "switch-ps3-emulator/nxhello_frames: the lane does not end '1 passed, 0 failed'" \
    'switch-host/xlat_x: exit 1' 'big-endian/a.c: no exit code: it was killed or never ran' 'host/a.c: exit 1'
}
# --- The second tries
line() { grep -qxE -- "$1" ../out || { echo "no line: $1"; return 1; }; } # <pattern of a whole line of the output>
tried() { # <test> <times>: it ran so often, each time with the same limit
  local f=../tries.tests.${1//\//.}
  test "$(wc -l < "$f")" = "$2" && test "$(sort -u "$f" | wc -l)" = 1 || { echo "$1 did not run $2 times with one limit"; return 1; }
}
case_second_try_passes() {
  echo limit-once | tee tests/switch-host/xlat_x/how tests/switch-ps3-emulator/x_frames/how > tests/host/bare.c
  check 0 'switch-host: 2 passed (2 + 0)' 'switch-ps3-emulator: 2 passed (2 + 0)' || return 1
  line 'passed on the second try, alone: switch-ps3-emulator/x_frames \(ran out: RPCS3 300 s, 1 of 2 lines; alone: [0-9]+ s in all, 7 s of 300 s\)' \
    && line 'passed on the second try, alone: switch-host/xlat_x \(ran out: generate.sh 120 s; alone: .*\)' && line 'passed on the second try, alone: host/bare.c .*' || return 1
  tried switch-host/xlat_x 2 && tried switch-ps3-emulator/x_frames 2 && tried host/bare.c 2 || return 1
  grep -qx 'time limit: generate.sh 120 s' ../logs/checks/first/switch-host.xlat_x.log && grep -qx 1 ../logs/checks/first/switch-host.xlat_x.rc \
    && grep -qx 0 ../logs/checks/switch-host.xlat_x.rc || { echo "the first try was not kept"; return 1; }
}
second_try_fails() { # <how>: then the next one is not tried
  lanes 'switch-host, switch-ps3-emulator'
  echo "$1" > tests/switch-ps3-emulator/x_frames/how; echo limit-once > tests/switch-host/xlat_x/how
  check 1 && fails 'switch-ps3-emulator/x_frames: exit 1' 'switch-host/xlat_x: exit 1' || return 1
  line 'failed on the second try, alone: switch-ps3-emulator/x_frames \(ran out: RPCS3 300 s, 1 of 2 lines; alone: exit 1\)' \
    && line 'not tried again: switch-host/xlat_x \(ran out: generate.sh 120 s\): a second try has failed' && tried switch-ps3-emulator/x_frames 2 && tried switch-host/xlat_x 1
}
case_second_try_runs_out() { second_try_fails limit; }
case_second_try_wrong() { second_try_fails limit-wrong; }
case_second_try_after_failure() {
  lanes 'host, switch-host'
  echo fail > tests/host/a.c; echo limit-once > tests/switch-host/xlat_x/how
  check 1 && fails 'host/a.c: exit 1' 'switch-host/xlat_x: exit 1' && tried switch-host/xlat_x 1 && line 'not tried again: switch-host/xlat_x .*: something else has failed'
}
many_limits() { # <how many> <exit>
  lanes host
  local i
  for i in $(seq "$1"); do echo limit-once > "tests/host/z$i.c"; done
  echo 'NO_EXPECTED=(tests/host/z*.c)' >> "$C"
  check "$2"
}
case_eight_limits() { many_limits 8 0 && test "$(grep -c '^passed on the second try, alone: ' ../out)" = 8; }
case_nine_limits() { many_limits 9 1 && test "$(grep -c '^not tried again: .*: more than 8 jobs ran out of time$' ../out)" = 9 && test ! -e ../logs/checks/first; }
# No second try: each alone in its run, since nothing is tried again beside another failure.
red() { # <lane> <file that says how> <how> <failure>
  git checkout -q . && rm -rf ../logs ../tries.* && lanes "$1" && echo "$3" > "$2" || return 1
  check 1 && fails "$4" && ! grep -q 'second try\|tried again' ../out || { echo "in the fault: $1, $3"; return 1; }
}
case_no_second_try_lanes() {
  red ps3-emulator tests/ps3-emulator/p/how limit-once 'ps3-emulator/p: exit 1' && red big-endian tests/big-endian/a.c limit-once 'big-endian/a.c: exit 1' \
    && red host tests/host/bare.c limit-program 'host/bare.c: exit 1'
}
case_no_second_try_logs() {
  red switch-host tests/switch-host/xlat_x/how limit-below 'switch-host/xlat_x: exit 1' && red switch-host tests/switch-host/xlat_x/how limit-exit-2 'switch-host/xlat_x: exit 2' \
    && red switch-host tests/switch-host/xlat_x/how limit-exit-0 'switch-host/xlat_x: exit 0, but no PASS line' && red switch-host tests/switch-host/xlat_x/how limit-no-end 'switch-host/xlat_x: exit 1'
}
case_no_second_try_tools() {
  red none tests/tools/two_test.sh 'echo "FAIL tests/tests-tools/two_test.sh (generate)"; echo "time limit: generate.sh 120 s"; echo "host lane: 0 passed, 1 failed"; exit 1' 'tests-tools/two_test.sh: exit 1'
}
# Tests that are gone, new, not compared or not run
case_tests() {
  lanes 'host, switch-host, big-endian, ps3-emulator'
  echo 'PS3_TESTS=(p z) CHANGED_EXPECTED=(tests/big-endian/a.expected)' >> "$C"
  rm -r tests/host/b.{c,expected} tests/ps3-emulator/q{,.expected} tests/tools/two_test.sh tests/big-endian/a.expected
  echo out | tee tests/host/B.expected tests/host/z.expected > tests/switch-ps3-emulator/y.expected
  echo pass | tee tests/host/new.c > tests/ps3-emulator/stray.c
  mkdir tests/host/z.c tests/ps3-emulator/n && echo pass > tests/host/z.c/how
  echo fail > tests/ps3-emulator/n/how; echo out > tests/ps3-emulator/n.expected
  echo fail > tests/switch-ps3-emulator/x_frames/how; echo new >> tests/switch-ps3-emulator/nxhello_frames.expected
  echo 'echo other > tests/translator/generated/one.c' > tests/translator/regenerate.sh
  check 1 "differ from regenerate.sh's output" 'host: 4 passed (2 + 2), 3 by exit code only' 'ps3-emulator: 1 passed (1 + 1); left out by PS3_TESTS: n' \
    "switch-ps3-emulator: NOT RUN, the plan's lanes: line does not name it (2 tests)" || return 1
  local gone='a test of the base is gone, and is not in REMOVED_TESTS:' bare='a test without an expected file, not in NO_EXPECTED:' \
    alone='an expected file without a test:' idle="a new or changed test does not run, by the plan's lanes: line or PS3_TESTS:" \
    other='an expected or generated file changed, and is not in CHANGED_EXPECTED:'
  fails "$gone tests/host/b.c" "$gone tests/ps3-emulator/q" "$gone tests/tools/two_test.sh" "$bare tests/host/new.c" "$bare tests/host/z.c" "$bare tests/big-endian/a.c" \
    "$alone tests/host/B.expected" "$alone tests/host/z.expected" "$alone tests/switch-ps3-emulator/y.expected" 'neither a test nor its expected file: tests/ps3-emulator/stray.c' \
    "$idle tests/ps3-emulator/n" "$idle tests/switch-ps3-emulator/x_frames" "$idle tests/switch-ps3-emulator/nxhello_frames" 'PS3_TESTS names no test: z' \
    "$other tests/host/b.expected" "$other tests/ps3-emulator/q.expected" "$other tests/switch-ps3-emulator/nxhello_frames.expected" 'regenerate: exit 1'
}
# Runs that pass
case_green() {
  local line
  sed -i "s/^PACKAGES=.*/PACKAGES=('pack:PACK00001:Pack it')/; s/^ticket_before.*/ticket_before() { echo 'before runs'; }/" "$C"
  after 'test -s "$LOGS/host.a.c.log" \&\& test -s "$PACKAGE_DIR/pack/pack.pkg" || bad "no logs or package"'
  sed -i 's/\\&/\&/g' "$C"
  CHECK_JOBS=9 check 0 'before runs' ' 6 jobs at once' 'real-ps3: for the owner' 'scope: engine/* tests/* (2 files changed)' 'slowest: ' || return 1
  # Whole lines: the name of one lane can be the end of another's.
  for line in 'host: 3 passed (3 + 0), 1 by exit code only' 'switch-host: 2 passed (2 + 0)' 'big-endian: 1 passed (1 + 0)' 'ps3-emulator: 2 passed (2 + 0)' \
    'switch-ps3-emulator: 2 passed (2 + 0)' 'tools tests: 2 passed (2 on the disk)'; do grep -qxF "$line" ../out || { echo "no line: $line"; return 1; }; done
}
# Changes that the ticket names, files that every ticket may change, a link, and a PS3 test left out
case_named_changes() {
  lanes 'host, big-endian, ps3-emulator'
  rm tests/host/b.* tests/tools/two_test.sh; echo pass | tee tests/host/new.c > 'tests/host/new two.c'; echo out > 'tests/host/new two.expected'
  echo other | tee tests/host/a.expected > tests/big-endian/a.expected
  ln -s nowhere engine/link; ln -s ../host tests/translator/link
  mkdir -p .pipeline/summaries; echo x | tee docs/plan.md .pipeline/backlog.md .pipeline/summaries/900-fake.md > apps/versions.txt
  echo 'REMOVED_TESTS=(tests/host/b.c tests/tools/two_test.sh) NO_EXPECTED=(tests/host/new.c) CHANGED_EXPECTED=(tests/{host,big-endian}/a.expected) PS3_TESTS=(p)' >> "$C"
  check 0 'host: 4 passed (2 + 2), 2 by exit code only' 'ps3-emulator: 1 passed (2 + 0); left out by PS3_TESTS: q' 'switch-host: NOT RUN'
}
# Expected files, in every lane
case_expected() {
  local f all=(tests/{host/a,big-endian/a,switch-host/xlat_x,switch-host/xlat_nxhello,ps3-emulator/p,switch-ps3-emulator/x_frames}.expected tests/translator/{expected/one.txt,generated/one.c})
  for f in "${all[@]}"; do echo "$f" > "$f"; done
  echo true > tests/translator/regenerate.sh
  check 1 && fails "${all[@]/#/an expected or generated file changed, and is not in CHANGED_EXPECTED: }" \
    'two lanes expect different output: tests/host/a.expected and tests/big-endian/a.expected' \
    'two lanes expect different output: tests/switch-host/xlat_x.expected and tests/switch-ps3-emulator/x_frames.expected'
}
# The repo's files
case_repo() {
  lanes host
  echo "SCOPE+=('third_party/*' docs/translator.md translator/recomp.py)" >> "$C"
  echo x > tools/new.sh; mv docs/other.md engine/
  echo x > engine/video.c; echo change > tests/host/a.c; echo write > tests/host/b.c
  echo 'a Zebra word' > engine/new.c; echo x > engine/zebra-word.c; ln -s 'my zebra word/x' engine/to-word
  address > engine/address.c; echo x > "engine/$(address)"; ln -s "$(address)" engine/to-address
  mkdir -p third_party/{other,starfall} engine/gen; address | tee third_party/other/a > third_party/starfall/a
  echo x | tee engine/a.elf engine/gen/x > engine/a.self; git add -f engine/a.self
  sed -i 's/^list --nx-list/list of old/' docs/translator.md
  echo 'test "$1" = --lib-list || echo "list $1"; test "$1" != --vector-list' > translator/recomp.py
  check 1 '< engine/video.c' '> engine/written' || return 1
  ! grep -qiE 'zebra.word' ../out || { echo "a private word was printed"; return 1; }
  fails 'a file outside the scope: tools/new.sh' 'a file outside the scope: docs/other.md' \
    'a file in the repo was written or changed during the run (its .pipeline folder is not looked at)' \
    'a private word in engine/new.c' 'a private word in the name of engine/***.c' 'a private word in the target of the link engine/to-word' \
    'an email address in engine/address.c' "an email address in the name of engine/$(address)" 'an email address in the target of the link engine/to-address' \
    'an email address in third_party/starfall/a' \
    'a build output is in the repo: engine/a.elf' 'a build output is in the repo: engine/a.self' 'a build output is in the repo: engine/gen/x' \
    'docs/translator.md does not hold the output of recomp.py --nx-list' 'docs/translator.md does not hold the output of recomp.py --lib-list' \
    'recomp.py --lib-list prints nothing' 'recomp.py --vector-list failed'
}
# Packages: a program for each fault, one that is right and keeps no stats.txt, and one with a title that a shell could misread
case_packages() {
  local list='' n change
  lanes none
  while read -r n change; do
    mkdir "apps/$n" && sed "s/pack\\b/$n/g; s/build\\/$n/build\\/pkg/g; $change" apps/pack/Makefile > "apps/$n/Makefile"
    list+=" '$n:PACK00001:Pack it'"
  done <<'X'
right /stats.txt/d
title s/Pack it/Pack it 2/
ids s/PACK00001/PACK00002/
gid /gnpdrm/s/PACK00001/PACK00002/
noself /echo self/d
nopkg /[^m].pkg$/{/gnpdrm/!d}
nognp /gnpdrm/d
stats s/unsupported: 0/unsupported: 2/
inc s/int main;/rt_unsupported(UINT64_C(0x10), 0x1u);/; /stats.txt/d
noc /int main/d
broken s/echo self.*/false/
jonly s/^\tmkdir/\t@case "$(MAKEFLAGS)" in *j*) exit 1 ;; esac\n&/
X
  mkdir apps/odd && sed "s/pack\\b/odd/g; s/printf 'TITLE.0Pack it\(.*\)' >/printf \"TITLE\\\\0It's; it\1\" >/" apps/pack/Makefile > apps/odd/Makefile
  list+=" \"odd:PACK00001:It's; it\""
  sed -i "s/^PACKAGES=.*/PACKAGES=($list )/" "$C"; echo "SCOPE+=('apps/*')" >> "$C"
  check 1 && fails "package title: the title is not 'Pack it'" \
    'package ids: ids.pkg does not have the content id of PACK00001' 'package ids: ids.gnpdrm.pkg does not have the content id of PACK00001' \
    'package gid: gid.gnpdrm.pkg does not have the content id of PACK00001' 'package noself: the build made no noself.self' \
    'package nopkg: the build made no nopkg.pkg' 'package nopkg: nopkg.pkg does not have the content id of PACK00001' \
    'package nognp: the build made no nognp.gnpdrm.pkg' 'package nognp: nognp.gnpdrm.pkg does not have the content id of PACK00001' \
    "package stats: stats.txt does not say 'unsupported: 0'" 'package inc: unsupported instructions in its C' 'package noc: no translated C' 'package/broken: exit 1' 'package/jonly: exit 1' || return 1
  grep -qxF "asked for PACK00001 odd It's; it" ../logs/checks/package.odd.log || { echo "the odd title did not arrive"; return 1; }
  # The printed command works by itself, when the folders of the run are gone.
  sed -n 's/^--- to run it alone: \(.*jonly.*\)/\1/p' ../out > ../alone; sed -i '/@case/d' apps/jonly/Makefile
  mkdir ../alone.d && PACKAGE_DIR=$PWD/../alone.d bash ../alone > /dev/null && test -s ../alone.d/jonly/jonly.pkg || { echo "the printed command does not work: $(cat ../alone)"; return 1; }
}
# New tests in a lane that the plan does not name, also with names that git puts in quotes; a test of the base with such a
# name that is gone; and a lane whose tests are all gone
case_lanes_left_out() {
  local n gone='tests/host/old"\q.c' new=(tests/host/new{,\",\\,$'\t'}.c)
  echo pass > "$gone"; git add -A && git commit -qm base2 && git update-ref refs/remotes/origin/main HEAD && rm "$gone" || return 1
  sed -i "s/^base_sha: .*/base_sha: $(git rev-parse HEAD)/" "$P"
  lanes 'big-endian, switch-host'
  for n in "${new[@]}"; do echo fail > "$n"; done
  rm -r tests/switch-host
  echo 'NO_EXPECTED=(tests/host/new*.c) REMOVED_TESTS=(tests/switch-host/xlat_{x,nxhello})' >> "$C"
  check 1 "host: NOT RUN, the plan's lanes: line does not name it (7 tests)" && fails 'no tests in tests/switch-host' \
    "a test of the base is gone, and is not in REMOVED_TESTS: $gone" "${new[@]/#/a new or changed test does not run, by the plan\'s lanes: line or PS3_TESTS: }"
}
# saves_disk, and only it, gets a folder on the memory disk (/dev/shm is one), and the folder is removed, also when the job was killed.
case_memory_disk() {
  lanes ps3-emulator
  mkdir tests/ps3-emulator/saves_disk; echo memory > tests/ps3-emulator/saves_disk/how; echo out > tests/ps3-emulator/saves_disk.expected
  local missing='names no folder on a memory disk'
  check 2 "$missing" && rm -rf ../logs && CHECKS_MEMORY=/proc check 2 "$missing" && rm -rf ../logs || return 1
  echo memory > tests/ps3-emulator/p/how
  mkdir "/dev/shm/$$.$RANDOM" && CHECKS_MEMORY=$_ && export CHECKS_MEMORY || return 1
  check 1 && grep -qx 'on the memory disk' ../logs/checks/ps3-emulator.saves_disk.log && rmdir "$CHECKS_MEMORY" || return 1
  fails 'ps3-emulator/p: exit 7' 'ps3-emulator/saves_disk: no exit code: it was killed or never ran'
}
case_queue_stops() { echo stop-queue > tests/ps3-emulator/p/how; check 1 'the queue stopped before its end' 'host/bare.c: no exit code: it was killed or never ran'; }
# A job that starts checks.sh itself, as the tools' own tests do, leaves this run alone.
case_nested_run() {
  lanes host
  { echo 'env | grep -E "^(made|made_memory|WORK|L|JOBS|CHECKS_LOGS|CHECKS_MEMORY|PRIVATE_WORDS)=" && exit 9'
    echo 'for a in "" 900-fake; do bash tools/checks.sh $a; test "$?" = 2 || exit 8; done'
    echo 'bash "$PWD/tests/tools/run_all.sh" "$@"'; } > run
  mv tests/tools/run.sh tests/tools/run_all.sh; mv run tests/tools/run.sh
  check 0 'host: 3 passed'
}
case_tools_tests() { # each way a file can fail, and a run.sh that takes another file or none
  lanes none
  local ok='echo "fake test: 1 passed, 0 failed"' end="run.sh does not end 'tools tests: 1 passed, 0 failed'" no="it does not end '<name> test: <n> passed, 0 failed'"
  cd tests/tools || return 1
  echo "$ok" > 'a b_test.sh'; : > empty_test.sh; echo 'echo "fake test: 0 passed, 0 failed"' > nothing_test.sh; echo "$ok; exit 3" > three_test.sh
  echo 'echo "fake test: 1 passed, 1 failed"' > mixed_test.sh
  # The job's own shell is killed, by the fake lane.
  echo 'echo kill > "$TMPDIR/how"; bash ../../tools/host-lane.sh "$TMPDIR/how"' > kill_test.sh
  # run.sh takes another file for two_test.sh and none for four_test.sh: only its lines say so.
  echo "$ok" > four_test.sh
  sed -i '/^cd /a case $1 in two*) set -- one_test.sh ;; four*) echo "=== $1"; echo "tools tests: 0 passed, 0 failed"; exit 0 ;; esac' run.sh
  cd ../..
  check 1 'tools tests: 2 passed (9 on the disk)' '--- to run it alone: TEST_JOBS=1 bash tests/tools/run.sh three_test.sh' || return 1
  fails 'tests-tools/two_test.sh: run.sh did not run it' "tests-tools/four_test.sh: $end" "tests-tools/empty_test.sh: $no" "tests-tools/nothing_test.sh: $no" "tests-tools/mixed_test.sh: $no" \
    'tests-tools/three_test.sh: exit 1' 'tests-tools/kill_test.sh: no exit code: it was killed or never ran'
}
case_no_tools_tests() {
  lanes none; rm tests/tools/*_test.sh; echo 'REMOVED_TESTS=(tests/tools/{one,two}_test.sh)' >> "$C"
  check 1 'tools tests: 0 passed (0 on the disk)' && fails 'no tests in tests/tools'
}
# Jobs that never get into the queue: the end asks the disk and the ticket, not the queue.
case_not_in_the_queue() {
  sed -i "s/^PACKAGES=.*/PACKAGES=('pack:PACK00001:Pack it')/" "$C"; echo 'SCOPE+=(tools/checks.sh) PS3_TESTS=(p)' >> "$C"
  sed -i 's|^folders=(|queue=(tests-tools/one_test.sh host/a.c switch-host/xlat_nxhello switch-ps3-emulator/nxhello_frames); &|' tools/checks.sh
  check 1 'tools tests: 1 passed (2 on the disk)' 'ps3-emulator: 0 passed (2 + 0); left out by PS3_TESTS: q' || return 1
  fails {tests-tools/two_test.sh,regenerate,package/pack,host/b.c,host/bare.c,switch-host/xlat_x,big-endian/a.c,ps3-emulator/p,switch-ps3-emulator/x_frames}': no job of this run passed it'
}
case_no_command() { # for one job
  lanes none; echo 'SCOPE+=(tools/checks.sh)' >> "$C"; sed -i 's/^printf .*xargs -0 -I{} -P/: > "$WORK\/commands\/tests-tools.two_test.sh"\n&/' tools/checks.sh
  check 1 && fails 'tests-tools/two_test.sh: exit 1'
}
case_run_sh() { # the names that run.sh takes
  local n
  echo 'echo two; exit 1' > tests/tools/two_test.sh
  test "$(bash tests/tools/run.sh one_test.sh)" = $'=== one_test.sh\nfake test: 1 passed, 0 failed\ntools tests: 1 passed, 0 failed' || { echo "one name"; return 1; }
  bash tests/tools/run.sh > ../out && { echo "a failed file passed"; return 1; }
  test "$(tail -n 1 ../out)" = 'tools tests: 1 passed, 1 failed' || return 1
  for n in none_test.sh run.sh ../tools/one_test.sh ''; do
    bash tests/tools/run.sh one_test.sh "$n" > ../out && { echo "the name '$n' passed"; return 1; }
    test "$(tail -n 1 ../out)" = 'tools tests: 1 passed, 1 failed' || return 1
  done
}
case_word_list_broken() { # a pattern that grep refuses
  lanes none; printf 'zebra\n[\n' > ../broken
  WORDS=$PWD/../broken check 1 && fails 'a private word: grep could not search every file'
}
# checks.sh itself ends too early
case_exit_too_early() { lanes none; sed -i 's/^# --- The common checks$/exit 0/' tools/checks.sh; check 1 && ! grep -q '^scope:' ../out; }
case_git_fails_later() { lanes none; git_without --diff-filter=a; check 2 'git diff failed: planted' 'regenerate: exit 0'; }
# The ticket's file cannot take a failure back, and a function that does not come to its end is one.
# Both functions go through the same code, so each run has a fault in both.
ticket_plant() { # <body of ticket_before> <body of ticket_after>
  lanes none
  echo 'exit 1' > tests/tools/run.sh
  sed -i '/^ticket_/d' "$C" && printf 'ticket_before() { %s; }\nticket_after() { %s; }\n' "$1" "$2" >> "$C"
}
ticket_fault() { ticket_plant "$1" "$2"; shift 2; check 1 && fails "$@"; } # <the two bodies> <failure> ...
case_ticket_sets_fail() { ticket_fault 'bad "one reason"; bad "two reasons"; true' 'fail=0; failures=0; failed_jobs=(); true' tests-tools/{one,two}_test.sh': exit 1' 'ticket_before: one reason' 'ticket_before: two reasons'; }
case_ticket_exits() { ticket_fault 'echo "$NOT_SET"; true' 'exit 0' tests-tools/{one,two}_test.sh': exit 1' ticket_{before,after}' did not come to its end: it called exit, or a variable is not set'; }
case_ticket_returns_1() { ticket_fault 'kill -9 $$' 'return 1' tests-tools/{one,two}_test.sh': exit 1' 'ticket_before did not come to its end: it called exit, or a variable is not set' 'ticket_after returned 1'; }
# After this only the count in checks.sh itself still knows of the first two.
case_ticket_empties_failures() { ticket_plant false ': > "$LOGS/failures"'; check 1 'FAIL: tests-tools/one_test.sh: exit 1' 'FAIL: ticket_before returned 1' && test ! -s ../logs/checks/failures; }
# Before the run: one short run for each fault
case_start_git() {
  (git_without rev-parse; dies 'git rev-parse failed: planted') || return 1
  sed -i 's/^base_sha: .*/base_sha: 1234567890123456789012345678901234567890/' "$P"; dies 'git does not know base_sha' || return 1
  sed -i 's/^base_sha: .*/base_sha:/' "$P"; dies 'is not a commit' || return 1
  sed -i "s/^base_sha: .*/base_sha: $(git commit-tree -m other 'HEAD^{tree}')/" "$P"; dies 'is not an ancestor of HEAD' || return 1
  sed -i "s/^base_sha: .*/base_sha: $(git rev-parse HEAD)/" "$P"; dies 'is not a commit of origin/main' || return 1
  git update-ref -d refs/remotes/origin/main; dies 'git has no origin/main' || return 1
  mv .git ../.git; check 2 'git does not work here'
}
case_start_words_and_logs() {
  WORDS= dies 'PRIVATE_WORDS names no word list' || return 1
  printf ' \n\n' > ../blank; WORDS=$PWD/../blank dies 'PRIVATE_WORDS names no word list' || return 1
  printf 'zebra\r\n' > ../windows; WORDS=$PWD/../windows dies 'the word list has Windows line ends' || return 1
  LOGS=$PWD/../nowhere dies 'no log folder' || return 1
  mkdir -p ../logs/checks; dies 'or it holds an older run' || return 1
  mkdir engine/logs; LOGS=$PWD/engine/logs dies 'is inside the repo' || return 1
  rmdir engine/logs
  SLUG= dies 'usage: bash tools/checks.sh' || return 1
  SLUG=901-none dies 'no plan at'
}
case_start_file() {
  sed -i '/^SCOPE/d' "$C"; dies 'sets no SCOPE' || return 1
  echo 'NO_EXPECTD=(x)' >> "$C"; dies 'unknown setting: NO_EXPECTD' || return 1
  sed -i 's/^ticket_after/ticket_aftr/' "$C"; (ticket_after() { :; }; export -f ticket_after; dies 'no function ticket_after') || return 1
  echo 'if' >> "$C"; dies 'does not load' || return 1
  echo 'exit 0' >> "$C"; dies 'does not load: it ends the shell'
}
case_start_settings() {
  echo 'PACKAGES=(pack)' >> "$C"; dies 'a package is <program>:<APPID>:<title>' || return 1
  echo 'PACKAGES=(pack:PACK00001:One pack:PACK00002:Two)' >> "$C"; dies 'the package pack is named twice' || return 1
  lanes 'hots, host'; dies "unknown lane in $P: 'hots'" || return 1
  lanes 'host, big-endian, host'; dies "the lane host is named twice in $P" || return 1
  lanes host; echo 'PS3_TESTS=(p)' >> "$C"; dies 'PS3_TESTS is set, but the plan has no ps3-emulator lane'
}
# tools/lanes-container.sh when docker's client is killed and its container goes on
case_container_client_killed() {
  local rc=0
  mkdir ../bin ../state
  cat > ../bin/docker <<'X'
#!/bin/bash
state=$(dirname "$0")/../state
case $1 in
  run) while test "$1" != --cidfile; do shift; done; echo the-id > "$2"; touch "$state/the-id"; kill -9 $$ ;;
  inspect) test -f "$state/$2" ;;
  rm) rm "$state/$3" ;;
esac
X
  chmod +x ../bin/docker
  PATH=$PWD/../bin:$PATH timeout -k 5 "$RUN_LIMIT" bash tools/lanes-container.sh --logs "$PWD/../logs" true > ../out 2>&1 || rc=$?
  test "$rc" = 137 || { echo "exit $rc, not 137"; return 1; }
  test -s ../logs/last/cid && test ! -e ../state/the-id || { echo "the container is still there"; return 1; }
}

run_case() { # <case>
  local t=$SECONDS
  mkdir "$W/$1" && cp -R "$W/fake" "$W/$1/repo"
  if (cd "$W/$1/repo" && "case_$1") > "$W/$1/why" 2>&1; then echo ok > "$W/$1/ok"; echo "PASS $1 ($((SECONDS - t)) s)"; else echo "FAIL $1"; fi
  rm -rf "$W/$1/repo"
}
cd "$W" || exit 2
# The order below, but the cases of many short runs first: they are the longest.
all=$(sed -n 's/^case_\([a-z0-9_]*\)().*/\1/p' "$here/checks_test.sh")
all=$(printf '%s\n' start_{git,words_and_logs,file,settings} $all | awk '!seen[$0]++')
cases=${*:-$all}
running=0
for c in $cases; do
  if test "$running" -ge "${TEST_JOBS:-3}"; then wait -n; running=$((running - 1)); fi
  run_case "$c" &
  running=$((running + 1))
done
wait

passed=0
failed=0
for c in $cases; do
  if test -s "$W/$c/ok"; then passed=$((passed + 1)); continue; fi
  failed=$((failed + 1))
  echo "--- $c: $(cat "$W/$c/why" 2> /dev/null)"
  sed 's/^/    /' "$W/$c/out" 2> /dev/null
done
echo "checks test: $passed passed, $failed failed"
test "$failed" = 0 && test "$passed" -gt 0
