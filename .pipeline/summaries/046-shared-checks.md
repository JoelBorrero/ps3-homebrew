---
status: done
base_sha: c9bb193
rounds: 2 of 3
---
# 046: One shared check script

**Goal:** One committed script runs a ticket's lanes and common checks from any worktree, and a tool's mistake never ends in `ALL CHECKS PASSED`.

## What changed
- **`tools/checks.sh <NNN-slug>`** runs every test of the plan's lanes in one queue, then the common checks (expected and generated files, scope, private words,
  build outputs). A deleted test, a new test that did not run, an `.expected` file without a test or a failing `git` is now a failure or exit 2.
- **`tools/lanes-container.sh [--whole] <command>`** starts the container on the Mac. It mounts a worktree's shared `.git` read-only, so the checks that ask `git` work there.
  Only one `--whole` run goes at a time; a second one says who holds the place and waits.
- **A ticket's own `checks.sh`** holds only settings and two functions (`.pipeline/templates/checks.sh`). It cannot turn a failure into a pass.
- **The lanes:** the big-endian lane shows the difference and no longer expands `BE_CFLAGS` as file names; it and the host lane print no process number; the PS3
  emulator lane always loads its environment.
- **`tests/tools/run.sh`** runs the tests of the tools: 24 cases with planted faults for the check script, and 9 for the lanes.

## Decisions
- `saves_disk`, alone, gets its work folder on a memory disk, since it mostly waits for disk syncs. Its 300 s limit did not change.
- Nobody may edit the worktree during a run, except in `.pipeline/`: the script compares contents to find files that a test wrote.
- `tools/checks.sh` never calls 045's package script; it builds with plain `make pkg` in a temporary folder.

## Deferred
- Running only the failed jobs again, and a compile cache: both can hide a failure. See the backlog, with the known gaps.

## Lanes and results
- `bash tools/lanes-container.sh --whole 'bash tools/checks.sh 046-shared-checks'` on b486869: ALL CHECKS PASSED in 2497 s. host 53 passed, switch-host 13, big-endian 38,
  ps3-emulator 12, switch-ps3-emulator 11, 0 failed.
- With the old lanes, the five new lane cases that ask for a fix all fail.
- The Mac script's cases were run by hand, because the container has no docker.

## Owner's checks and results
none

## Plan doc update
The online doc gets the same changes as `docs/plan.md`: this ticket's row and "Where we are".
