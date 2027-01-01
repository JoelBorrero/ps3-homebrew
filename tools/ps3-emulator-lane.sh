#!/usr/bin/env bash
# The PS3 emulator lane: builds PSL1GHT test programs, runs each in RPCS3 without a screen and compares its TTY
# output with an expected file.
#   bash tools/ps3-emulator-lane.sh            every test in tests/ps3-emulator
#   bash tools/ps3-emulator-lane.sh <test> ... only these test folders
# A test is any PSL1GHT project folder with a Makefile, and <folder>.expected beside it. The Makefile names its
# target after its folder (TARGET := $(notdir $(CURDIR))), so the build makes <folder>.self. The lane builds a copy
# of the folder and gives make PS3_REPO, the repo's absolute path, so a test's Makefile can include a program or
# library from the repo (tests/ps3-emulator/hello_frames includes apps/hello/Makefile). The program prints what
# it checks and ends with sysProcessExit(0). Environment: PS3_TESTS_DIR (default tests/ps3-emulator), PS3_TIMEOUT
# (seconds per run, default 60); RPCS3 and RPCS3_PREFIX as for tools/rpcs3-run.sh. Needs tools/ps3dev-setup.sh and
# tools/rpcs3-setup.sh to have run. See docs/rpcs3.md.
set -u

here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
PS3_REPO=$(cd "$here/.." && pwd -P)
export PS3_REPO
TESTS_DIR=${PS3_TESTS_DIR:-$(cd "$here/.." && pwd -P)/tests/ps3-emulator}
TIMEOUT=${PS3_TIMEOUT:-60}

# Always, since ppu-gcc on PATH does not mean that the rest of the SDK's environment is set.
# shellcheck source=tools/ps3dev-env.sh
source "$here/ps3dev-env.sh"
command -v ppu-gcc > /dev/null 2>&1 || {
  echo "ps3-emulator-lane: ppu-gcc not found; run: bash tools/ps3dev-setup.sh" >&2
  exit 2
}

if [ "$#" -gt 0 ]; then
  tests=("$@")
else
  tests=()
  if [ -d "$TESTS_DIR" ]; then
    while IFS= read -r t; do tests+=("$t"); done < <(find "$TESTS_DIR" -mindepth 1 -maxdepth 1 -type d | LC_ALL=C sort)
  fi
  if [ "${#tests[@]}" = 0 ]; then
    echo "ps3-emulator-lane: no tests found in $TESTS_DIR" >&2
    exit 2
  fi
fi

W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT

run_test() { # <test> -> prints PASS or FAIL; returns 1 on FAIL
  local t=${1%/} name exp work rc began limit=
  name=$(basename "$t")
  exp=$t.expected
  if [ ! -f "$t/Makefile" ]; then echo "FAIL $1 (missing)"; return 1; fi
  if [ ! -f "$exp" ]; then echo "FAIL $1 (no expected file)"; return 1; fi
  work=$W/$name
  rm -rf "$work"
  mkdir -p "$work"
  cp -R "$t/." "$work/"
  if ! make -C "$work" > "$W/build.log" 2>&1 || [ ! -f "$work/$name.self" ]; then
    echo "FAIL $1 (build)"
    sed 's/^/    /' "$W/build.log"
    return 1
  fi
  rc=0
  began=$SECONDS
  bash "$here/rpcs3-run.sh" "$work/$name.self" "$TIMEOUT" > "$W/run.log" 2>&1 || rc=$?
  # The result is the run script's last line, not its exit code (RPCS3's own exit codes can collide with ours).
  case "$(tail -n 1 "$W/run.log")" in
    'rpcs3: ok') ;;
    'rpcs3: timeout') limit=1 ;;
    'rpcs3: firmware missing') echo "FAIL $1 (firmware)"; return 1 ;;
    *) echo "FAIL $1 (exit $rc)"; sed 's/^/    /' "$W/run.log"; return 1 ;;
  esac
  # The TTY is the lines between the first "--- TTY ---" and the last "--- end TTY ---".
  awk '/^--- TTY ---$/ && !s {s=1; next} s {l[++n]=$0} /^--- end TTY ---$/ && s {e=n} END {for (i=1; i<e; i++) print l[i]}' \
    "$W/run.log" > "$W/actual"
  if [ -n "$limit" ] && cmp -s "$exp" "$W/actual"; then
    echo "FAIL $1 (timeout)"
    echo "    the whole expected output is there, and the program did not end"
    return 1
  fi
  # The output so far, without the newline that the run script added, if it says so right after the end marker.
  # tools/checks.sh looks for the time limit's line here, right after FAIL.
  if awk '{after = last; last = ($0 == "--- end TTY ---")} after {added = ($0 == "--- the last newline was added ---")} END {exit !added}' "$W/run.log"; then
    head -c -1 "$W/actual" > "$W/begin"
  else
    cp "$W/actual" "$W/begin"
  fi
  if [ -n "$limit" ] && head -c "$(wc -c < "$W/begin")" "$exp" | cmp -s - "$W/begin"; then
    echo "FAIL $1 (timeout)"
    echo "time limit: RPCS3 $TIMEOUT s, $(wc -l < "$W/begin") of $(wc -l < "$exp") lines"
    return 1
  fi
  if ! cmp -s "$exp" "$W/actual"; then
    echo "FAIL $1 (output)"
    [ -z "$limit" ] || echo "    RPCS3 was stopped after $TIMEOUT s; the output so far is wrong:"
    diff -u "$exp" "$W/actual"
    return 1
  fi
  echo "time: $((SECONDS - began)) s of $TIMEOUT s"
  echo "PASS $1"
}

passed=0
failed=0
for t in "${tests[@]}"; do
  if run_test "$t"; then passed=$((passed + 1)); else failed=$((failed + 1)); fi
  rm -f "$W/build.log" "$W/run.log" "$W/actual" "$W/begin"
done
echo "ps3-emulator lane: $passed passed, $failed failed"
[ "$failed" = 0 ] && [ "$passed" -gt 0 ]
