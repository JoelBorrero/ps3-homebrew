#!/usr/bin/env bash
# Runs the tests of tools/: every tests/tools/*_test.sh, in the lanes container (tools/lanes-container.sh).
#   bash tests/tools/run.sh                    all of them
#   bash tests/tools/run.sh <name>_test.sh ... only these files
# A test exits 0 when it passes and writes nothing in the repo. Its last line is "<name> test: <n> passed, <m> failed", which
# tools/checks.sh looks for. TEST_JOBS: how many cases a test may run at once.
set -u
cd "$(dirname "${BASH_SOURCE[0]}")" || exit 2
passed=0
failed=0
names=("$@")
test "$#" -gt 0 || names=(*_test.sh)
for t in "${names[@]}"; do
  if [[ $t != *_test.sh || $t == */* || ! -f $t ]]; then
    test "$#" -gt 0 || continue
    echo "FAIL $t (no such test)"
    failed=$((failed + 1))
    continue
  fi
  echo "=== $t"
  if bash "$t"; then passed=$((passed + 1)); else failed=$((failed + 1)); echo "FAIL $t"; fi
done
echo "tools tests: $passed passed, $failed failed"
test "$failed" = 0 && test "$passed" -gt 0
