#!/usr/bin/env bash
# Tests of the five lanes themselves, with the real compilers and emulators. Run in the lanes container with ps3dev-opt
# at /opt and devkitPro's volume at /opt/devkitpro:   bash tests/tools/lanes_test.sh [case ...]
# In each lane a copy of a small test passes, and the same copy with a wrong expected file fails and shows the
# difference; the two copies run at the same time. The other cases are faults the lanes had before ticket 046. TEST_JOBS
# cases run side by side (default 1). LANES_REPO is the repo whose tools/ are tested (default: this one).
set -u
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
REPO=$(cd "${LANES_REPO:-$here/../..}" && pwd -P) || exit 2
W=$(mktemp -d) || exit 2
trap 'rm -rf "$W"' EXIT
export REPO W

no() { echo "    $*"; return 1; }

# A folder that looks like the repo, where a test can be changed: all but the test's own folder are links.
mirror() { # <folder> <tests folder> <test>
  mkdir -p "$1/tests/$2" || return 1
  local d
  for d in "$REPO"/*; do test "${d##*/}" = tests || ln -s "$d" "$1/"; done
  for d in "$REPO"/tests/*; do test "${d##*/}" = "$2" || ln -s "$d" "$1/tests/"; done
  cp -R "$REPO/tests/$2/$3" "$REPO/tests/$2/${3%.c}.expected" "$1/tests/$2/"
}

planted() { # <lane script> <tests folder> <test>: the unchanged copy and the one with the fault, at the same time
  local t=tests/$2/$3 rc=0 good=0 other
  mirror "$PWD/good" "$2" "$3" && mirror "$PWD/bad" "$2" "$3" || { no "cannot copy the test"; return 1; }
  { echo 'a planted line'; cat "good/${t%.c}.expected"; } > "bad/${t%.c}.expected"
  bash "$REPO/tools/$1" "$PWD/good/$t" > good.log 2>&1 &
  other=$!
  bash "$REPO/tools/$1" "$PWD/bad/$t" > bad.log 2>&1 || rc=$?
  wait "$other" || good=$?
  test "$good" = 0 && tail -n 1 good.log | grep -q 'lane: 1 passed, 0 failed$' || { cat good.log; no "the unchanged copy does not pass"; return 1; }
  test "$rc" = 1 || { cat bad.log; no "a wrong expected file gives exit $rc"; return 1; }
  grep -qxF "FAIL $PWD/bad/$t (output)" bad.log && tail -n 1 bad.log | grep -q 'lane: 0 passed, 1 failed$' || { cat bad.log; no "the failure is not named"; return 1; }
  grep -qx -- '-a planted line' bad.log || { cat bad.log; no "the difference is not shown"; return 1; }
}
case_host() { planted host-lane.sh host xlat_calls; }
case_switch_host() { HOST_TIMEOUT=60 planted host-lane.sh switch-host xlat_nxhello; }
case_big_endian() { planted big-endian-lane.sh big-endian xlat_calls; }
case_ps3_emulator() { PS3_TIMEOUT=300 planted ps3-emulator-lane.sh ps3-emulator lane_selftest; }
case_switch_ps3_emulator() { PS3_TIMEOUT=300 planted ps3-emulator-lane.sh switch-ps3-emulator nxhello_frames; }

# A test that a signal ends gives the same text every time: no process number.
signal_twice() { # <lane script>
  printf '#include <stdlib.h>\nint main(void) { abort(); }\n' > sig.c
  bash "$REPO/tools/$1" sig.c > one 2>&1
  bash "$REPO/tools/$1" sig.c > two 2>&1
  grep -qx 'FAIL sig.c (exit 134)' one || { cat one; no "the signal is not reported"; return 1; }
  cmp -s one two || { diff one two; no "two runs print different text"; return 1; }
}
case_host_signal() { signal_twice host-lane.sh; }
case_big_endian_signal() { signal_twice big-endian-lane.sh; }

# BE_CFLAGS and BE_LDLIBS are split on spaces, and a file name that matches one does not replace it.
case_big_endian_flags() {
  local flags
  printf '#!/bin/sh\nfor a in "$@"; do echo "arg $a"; done >&2\nexit 1\n' > cc && chmod +x cc && touch -- -DGLOB=1 -lxy t.c || return 1
  BE_CC=$PWD/cc BE_CFLAGS='-DGLO* -DB' BE_LDLIBS='-lx* -lm' bash "$REPO/tools/big-endian-lane.sh" t.c > out 2>&1
  flags=$(sed -n 's/^    arg //p' out | grep -E '^-(DGLO|DB|lx|lm)' | tr '\n' ' ')
  test "$flags" = '-DGLO* -DB -lx* -lm ' || no "the compiler got: $flags"
}

# With only ppu-gcc on PATH the lane still finds the rest of the SDK. RPCS3 is not needed to see that.
case_ps3_environment() {
  mkdir bin && ln -s "${PS3DEV_PREFIX:-/opt}/ps3dev/ppu/bin/ppu-gcc" bin/ppu-gcc && printf '#!/bin/sh\nexit 9\n' > rpcs3 && chmod +x rpcs3 || return 1
  env -u PS3DEV -u PSL1GHT -u LD_LIBRARY_PATH PATH="$PWD/bin:/usr/bin:/bin" RPCS3="$PWD/rpcs3" \
    bash "$REPO/tools/ps3-emulator-lane.sh" "$REPO/tests/ps3-emulator/lane_selftest" > out 2>&1
  grep -q 'lane_selftest (exit 9)$' out || { cat out; no "the program was not built"; }
}

# Limits that run out, without a wait: this timeout is the real one, and gets the signal of its own clock (ALRM) when the
# program has made the file $READY. Nothing depends on how fast the machine is.
ready_timeout() {
  mkdir bin || return 1
  cat > bin/timeout << 'X'
#!/bin/bash
# -vk 5 <seconds> <command>
case ${LC_ALL-} in C*) ;; *) echo "timeout would not speak English" >&2; exit 9 ;; esac
/usr/bin/timeout "$1" 1 2000 "${@:4}" &
until test -e "$READY" || ! kill -0 "$!" 2> /dev/null; do sleep 0.05; done
kill -ALRM "$!" 2> /dev/null
wait "$!"
X
  chmod +x bin/timeout
}
says() { # <log> <line> ...: the log is these lines; a * stands for any text
  local i=0 log=$1 line got
  shift
  mapfile -t got < "$log"
  for line; do [[ ${got[i]:-} == ${line//[()]/?} ]] || { cat "$log"; no "line $((i + 1)) is not: $line"; return 1; }; i=$((i + 1)); done
  test "${#got[@]}" = "$i" || { cat "$log"; no "more than $i lines"; }
}

# The limit of generate.sh is named only when it ran out, whatever generate.sh prints and however it ends.
case_generate_limit() {
  local end='host lane: 0 passed, 1 failed' mark='time limit: generate.sh 120 s' t
  ready_timeout || return 1
  for t in slow stubborn prints ends language; do mkdir $t && echo 'int main(void) { return 0; }' > $t/main.c; done
  echo 'echo started; touch "$READY"; while :; do sleep 1; done' > slow/generate.sh
  echo "trap '' TERM; $(cat slow/generate.sh)" > stubborn/generate.sh
  echo "echo '$mark'; exit 1" > prints/generate.sh
  echo 'echo "timeout: sending signal TERM to command bash" >&2; exit 124' > ends/generate.sh
  echo 'echo "LC_ALL ${LC_ALL-is not set}"; exit 1' > language/generate.sh
  for t in slow stubborn; do READY=$PWD/$t.ready PATH=$PWD/bin:$PATH bash "$REPO/tools/host-lane.sh" $t > $t.log 2>&1; done
  for t in prints ends; do bash "$REPO/tools/host-lane.sh" $t > $t.log 2>&1; done
  says slow.log 'FAIL slow (generate)' "$mark" '    started' "$end" && says stubborn.log 'FAIL stubborn (generate)' "$mark" '    started' "$end" \
    && says prints.log 'FAIL prints (generate)' "    $mark" "$end" && says ends.log 'FAIL ends (generate)' '    timeout: sending signal TERM to command bash' "$end" || return 1
  # generate.sh has the caller's language.
  (unset LC_ALL; bash "$REPO/tools/host-lane.sh" language > none.log 2>&1); LC_ALL=C.UTF-8 bash "$REPO/tools/host-lane.sh" language > utf8.log 2>&1
  says none.log 'FAIL language (generate)' '    LC_ALL is not set' "$end" && says utf8.log 'FAIL language (generate)' '    LC_ALL C.UTF-8' "$end"
}

# What the emulator had printed when its limit ran out decides what the lane calls it. RPCS3 and the program are stand-ins.
case_emulator_limit() {
  local end='ps3-emulator lane: 0 passed, 1 failed' mark='time limit: RPCS3 300 s' t path
  ready_timeout || return 1
  cat > rpcs3 << 'X'
#!/bin/bash
t=${2##*/}; t=${t%.self}
cd "$XDG_CACHE_HOME" && mkdir -p rpcs3 && cd rpcs3 || exit 1
echo '·A 0:00:00.1 SYS: Missing Firmware' > RPCS3.log
case $t in
  start) printf 'one\ntw' > TTY.log ;;
  line) printf 'one\n' > TTY.log ;;
  wrong) printf 'one\ntoo\n' > TTY.log ;;
  more) printf 'one\ntwo\nthree\n' > TTY.log ;;
  short) printf 'one\ntw\n' > TTY.log ;;
  empty) printf '\n' > TTY.log ;;
  extra) printf 'one\ntwo\n\n' > TTY.log ;;
  whole | good) printf 'one\ntwo\n' > TTY.log ;;
  crash) printf 'one\n' > TTY.log; echo '·F 0:00:01.2 {PPU} VM: Access violation' >> RPCS3.log ;;
  ends) echo 'timeout: sending signal TERM to command x'; exit 124 ;;
esac
test "$t" != good || exit 0
touch "$READY"
while :; do sleep 1; done
X
  chmod +x rpcs3
  for t in none start line wrong more short empty extra whole crash good ends; do
    mkdir $t && printf "all:\n\ttouch $t.self\n" > $t/Makefile && printf 'one\ntwo\n' > $t.expected || return 1
    case $t in good | ends) path=$PATH ;; *) path=$PWD/bin:$PATH ;; esac
    READY=$PWD/$t.ready PATH=$path RPCS3=$PWD/rpcs3 PS3_TIMEOUT=300 bash "$REPO/tools/ps3-emulator-lane.sh" $t > $t.log 2>&1
  done
  says none.log 'FAIL none (timeout)' "$mark, 0 of 2 lines" "$end" && says start.log 'FAIL start (timeout)' "$mark, 1 of 2 lines" "$end" \
    && says line.log 'FAIL line (timeout)' "$mark, 1 of 2 lines" "$end" \
    && says whole.log 'FAIL whole (timeout)' '    the whole expected output is there, and the program did not end' "$end" \
    && says good.log 'time: * s of 300 s' 'PASS good' 'ps3-emulator lane: 1 passed, 0 failed' || return 1
  for t in 'wrong (output)' 'more (output)' 'short (output)' 'empty (output)' 'extra (output)' 'crash (exit 4)' 'ends (exit 124)'; do
    test "$(head -n 1 "${t%% *}.log")" = "FAIL $t" && ! grep -q '^time limit' "${t%% *}.log" || { cat "${t%% *}.log"; no "not: $t"; return 1; }
  done
  grep -q 'Access violation' crash.log && ! grep -q 'Missing Firmware' crash.log || { cat crash.log; no "the fatal line is not shown"; }
}

run_case() { # <case>: never returns non-zero, which would stop xargs
  mkdir "$W/$1"
  if (cd "$W/$1" && "case_$1") > "$W/$1.log" 2>&1; then echo ok > "$W/$1.ok"; echo "PASS $1"; else echo "FAIL $1"; fi
  return 0
}
export -f no mirror planted signal_twice ready_timeout says run_case
all=$(declare -F | sed -n 's/^declare -f case_//p')
for c in $all; do export -f "case_$c"; done
# The slowest first.
cases=${*:-$(printf '%s\n' switch_ps3_emulator switch_host $all | awk '!seen[$0]++')}
printf '%s\n' $cases | xargs -P "${TEST_JOBS:-1}" -I{} bash -c 'run_case {}'

passed=0
failed=0
for c in $cases; do
  if test -s "$W/$c.ok"; then passed=$((passed + 1)); continue; fi
  failed=$((failed + 1))
  echo "--- $c"
  cat "$W/$c.log"
done
echo "lanes test: $passed passed, $failed failed"
test "$failed" = 0 && test "$passed" -gt 0
