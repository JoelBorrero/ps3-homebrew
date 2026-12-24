#!/usr/bin/env bash
# Runs the tests of tools/: every tests/tools/*_test.sh, in the lanes container (tools/lanes-container.sh).
#   bash tests/tools/run.sh
# A test exits 0 when it passes and writes nothing in the repo. TEST_JOBS: how many cases a test may run at once.
set -u
cd "$(dirname "${BASH_SOURCE[0]}")" || exit 2
passed=0
failed=0
for t in *_test.sh; do
  test -f "$t" || continue
  echo "=== $t"
  if bash "$t"; then passed=$((passed + 1)); else failed=$((failed + 1)); echo "FAIL $t"; fi
done
echo "tools tests: $passed passed, $failed failed"
test "$failed" = 0 && test "$passed" -gt 0
