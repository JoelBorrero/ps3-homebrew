#!/usr/bin/env bash
# The host lane: builds C tests with the host's compiler and runs them.
#   bash tools/host-lane.sh            every test in tests/host
#   bash tools/host-lane.sh <test> ... only these tests
# A test is a .c file, or a folder whose .c files are linked together. A test includes the engine .c files it tests
# (with #include) and finds engine headers through -I engine/include. <test>.expected (or <folder>.expected), when
# present, must equal the program's output. Every test is linked with the C maths library (-lm, after the sources),
# which sinf, cosf and tanf need on glibc. A test folder that holds generate.sh has it run first, from the repo root,
# as bash <folder>/generate.sh <out dir>, under a 120-second timeout; <out dir> is a fresh empty folder in the lane's
# temporary space. A failure or the timeout fails the test '(generate)'; otherwise <out dir> is added to the include
# path (-I), so the test can include C it generates without anything being written in the repo. Environment:
# HOST_CC (default gcc), HOST_TESTS_DIR (default tests/host beside tools/), HOST_TIMEOUT (seconds per run, default 10).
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
  local t=${1%/} srcs=() exp rc inc=() tabs
  if [ -d "$t" ]; then
    while IFS= read -r f; do srcs+=("$f"); done < <(find "$t" -maxdepth 1 -type f -name '*.c' | LC_ALL=C sort)
    exp=$t.expected
    if [ -f "$t/generate.sh" ]; then
      tabs=$(cd "$t" && pwd -P)
      rm -rf "$W/gen" && mkdir "$W/gen" || { echo "FAIL $1 (generate)"; return 1; }
      grc=0
      # timeout -v says on its stderr that it sent the signal. That goes to a file of its own: only timeout can write there.
      # It says so in English; generate.sh gets the caller's LC_ALL back.
      (cd "$repo" && LC_ALL=C timeout -vk 5 120 bash -c 'if [ -n "$1" ]; then LC_ALL=$2; else unset LC_ALL; fi; shift 2; exec bash "$@" 2>&3 3>&-' \
        _ "${LC_ALL+set}" "${LC_ALL-}" "$tabs/generate.sh" "$W/gen") 3> "$W/gen.log" >&3 2> "$W/gen.limit" || grc=$?
      if [ "$grc" != 0 ]; then
        echo "FAIL $1 (generate)"
        # tools/checks.sh looks for this line here, right after FAIL.
        if { [ "$grc" = 124 ] || [ "$grc" = 137 ]; } && grep -q 'sending signal' "$W/gen.limit"; then echo "time limit: generate.sh 120 s"; fi
        sed 's/^/    /' "$W/gen.log"
        return 1
      fi
      inc=(-I "$W/gen")
    fi
  elif [ -f "$t" ]; then
    srcs=("$t")
    exp=${t%.c}.expected
  else
    echo "FAIL $1 (missing)"; return 1
  fi
  if [ "${#srcs[@]}" = 0 ]; then echo "FAIL $1 (missing)"; return 1; fi
  if ! "$CC" -std=c11 -O2 -Wall -Wextra -Werror -I "$repo/engine/include" ${inc[@]+"${inc[@]}"} "${srcs[@]}" -lm \
    -o "$W/prog" > "$W/build.log" 2>&1; then
    echo "FAIL $1 (build)"
    sed 's/^/    /' "$W/build.log"
    return 1
  fi
  rc=0
  # The outer 2> drops bash's own message about a signal, which holds a process number.
  { timeout -k 5 "$TIMEOUT" "$W/prog" < /dev/null > "$W/out" 2>&1 || rc=$?; } 2> /dev/null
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
  rm -rf "$W/prog" "$W/out" "$W/build.log" "$W/gen" "$W/gen.log" "$W/gen.limit"
done
echo "host lane: $passed passed, $failed failed"
[ "$failed" = 0 ] && [ "$passed" -gt 0 ]
