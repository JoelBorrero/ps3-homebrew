#!/usr/bin/env bash
# The big-endian lane: builds C tests for the PS3's CPU (64-bit big-endian PowerPC, Cell) and runs them under QEMU.
#   bash tools/big-endian-lane.sh            every test in tests/big-endian
#   bash tools/big-endian-lane.sh <test> ... only these tests
# A test is a .c file, or a folder whose .c files are linked together. <test>.expected, when present, must equal
# the program's output. Environment: BE_TESTS_DIR, BE_CC, BE_QEMU, BE_CFLAGS (after the default flags), BE_LDLIBS
# (after the sources), BE_TIMEOUT (seconds, default 60). See docs/cross-toolchains.md.
# A test may include engine .c files (with #include) and finds engine headers through -I <repo>/engine/include, the
# repo being the folder above this script's own, as in the host lane.
set -u

here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
repo=$(cd "$here/.." && pwd -P)

CC=${BE_CC:-powerpc64-linux-gnu-gcc}
QEMU=${BE_QEMU:-qemu-ppc64}
TESTS_DIR=${BE_TESTS_DIR:-tests/big-endian}
TIMEOUT=${BE_TIMEOUT:-60}

for tool in "$CC" "$QEMU"; do
  command -v "$tool" > /dev/null 2>&1 || {
    echo "big-endian lane: $tool not found; run: bash tools/cross-setup.sh" >&2
    exit 2
  }
done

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
    echo "big-endian lane: no tests found in $TESTS_DIR" >&2
    exit 2
  fi
fi

W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT

# Split on blanks and line ends, as before, but never expanded as file names.
read -r -d '' -a cflags <<< "${BE_CFLAGS:-}"
read -r -d '' -a ldlibs <<< "${BE_LDLIBS:-}"

passed=0
failed=0
run_test() { # <test> -> prints PASS or FAIL, sets reason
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
  if ! "$CC" -std=c11 -O2 -mcpu=cell -Wall -Wextra -Werror -static -I "$repo/engine/include" ${cflags[@]+"${cflags[@]}"} \
    "${srcs[@]}" ${ldlibs[@]+"${ldlibs[@]}"} -o "$W/prog" > "$W/build.log" 2>&1; then
    echo "FAIL $1 (build)"
    sed 's/^/    /' "$W/build.log"
    return 1
  fi
  rc=0
  # The outer 2> drops bash's own message about a signal, which holds a process number.
  { timeout -k 5 "$TIMEOUT" "$QEMU" "$W/prog" < /dev/null > "$W/out" 2>&1 || rc=$?; } 2> /dev/null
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
echo "big-endian lane: $passed passed, $failed failed"
[ "$failed" = 0 ]
