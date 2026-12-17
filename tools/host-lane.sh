#!/usr/bin/env bash
# The host lane: builds C tests with the host's compiler and runs them.
#   bash tools/host-lane.sh            every test in tests/host
#   bash tools/host-lane.sh <test> ... only these tests
# A test is a .c file, or a folder whose .c files are linked together. A test includes the engine .c files it tests
# (with #include) and finds engine headers through -I engine/include. <test>.expected (or <folder>.expected), when
# present, must equal the program's output. Every test is linked with the C maths library (-lm, after the sources),
# which sinf, cosf and tanf need on glibc. Environment: HOST_CC (default gcc), HOST_TESTS_DIR (default
# tests/host beside tools/), HOST_TIMEOUT (seconds per run, default 10).
set -u

here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
repo=$(cd "$here/.." && pwd -P)
CC=${HOST_CC:-gcc}
TESTS_DIR=${HOST_TESTS_DIR:-$repo/tests/host}
TIMEOUT=${HOST_TIMEOUT:-10}

command -v "$CC" > /dev/null 2>&1 || {
  echo "host-lane: $CC not found" >&2
  exit 2
}
case "$TIMEOUT" in '' | *[!0-9]*) echo "host-lane: HOST_TIMEOUT must be a whole number of 1 or more, not '$TIMEOUT'" >&2; exit 2 ;; esac
[ "$TIMEOUT" -ge 1 ] || { echo "host-lane: HOST_TIMEOUT must be 1 or more" >&2; exit 2; }

if [ "$#" -gt 0 ]; then
  tests=("$@")
else
  tests=()
  if [ -d "$TESTS_DIR" ]; then
    while IFS= read -r t; do tests+=("$t"); done < <(
      { find "$TESTS_DIR" -mindepth 1 -maxdepth 1 -type f -name '*.c'
        find "$TESTS_DIR" -mindepth 1 -maxdepth 1 -type d; } | LC_ALL=C sort)
  fi
  if [ "${#tests[@]}" = 0 ]; then
    echo "host-lane: no tests found in $TESTS_DIR" >&2
    exit 2
  fi
fi

W=$(mktemp -d) || { echo "host-lane: cannot make a temporary folder" >&2; exit 2; }
trap 'rm -rf "$W"' EXIT

passed=0
failed=0
run_test() { # <test> -> prints PASS or FAIL
  local t=${1%/} srcs=() exp rc
  if [ -d "$t" ]; then
    while IFS= read -r f; do srcs+=("$f"); done < <(find "$t" -maxdepth 1 -type f -name '*.c' | LC_ALL=C sort)
    exp=$t.expected
  elif [ -f "$t" ]; then
    srcs=("$t")
    exp=${t%.c}.expected
  else
    echo "FAIL $1 (missing)"; return 1
  fi
  if [ "${#srcs[@]}" = 0 ]; then echo "FAIL $1 (missing)"; return 1; fi
  if ! "$CC" -std=c11 -O2 -Wall -Wextra -Werror -I "$repo/engine/include" "${srcs[@]}" -lm -o "$W/prog" \
    > "$W/build.log" 2>&1; then
    echo "FAIL $1 (build)"
    sed 's/^/    /' "$W/build.log"
    return 1
  fi
  rc=0
  timeout -k 5 "$TIMEOUT" "$W/prog" < /dev/null > "$W/out" 2>&1 || rc=$?
  if [ "$rc" = 124 ] || [ "$rc" = 137 ]; then echo "FAIL $1 (timeout)"; return 1; fi
  if [ "$rc" != 0 ]; then
    echo "FAIL $1 (exit $rc)"
    sed 's/^/    /' "$W/out"
    return 1
  fi
  if [ -f "$exp" ] && ! cmp -s "$exp" "$W/out"; then
    echo "FAIL $1 (output)"
    diff -u "$exp" "$W/out"
    return 1
  fi
  echo "PASS $1"
}
for t in "${tests[@]}"; do
  if run_test "$t"; then passed=$((passed + 1)); else failed=$((failed + 1)); fi
  rm -f "$W/prog" "$W/out" "$W/build.log"
done
echo "host lane: $passed passed, $failed failed"
[ "$failed" = 0 ] && [ "$passed" -gt 0 ]
