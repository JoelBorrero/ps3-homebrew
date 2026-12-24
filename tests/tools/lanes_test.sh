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

run_case() { # <case>: never returns non-zero, which would stop xargs
  mkdir "$W/$1"
  if (cd "$W/$1" && "case_$1") > "$W/$1.log" 2>&1; then echo ok > "$W/$1.ok"; echo "PASS $1"; else echo "FAIL $1"; fi
  return 0
}
export -f no mirror planted signal_twice run_case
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
