---
status: done
base_sha: fb9c35b
rounds: 2 of 3
---
# 064: Complete runs that survive a busy Mac

**Goal:** a complete run is no longer lost because other work on the Mac made one test too slow, and a test of our tools no longer fails by chance.

## Why
Five of six complete runs of 061 and 062 failed, nearly always on time limits alone: 29 in all, 18 the 120 s of `generate.sh` and 11 the 300 s of RPCS3. Each failed job passed alone afterwards.

## What changed
- **`tools/checks.sh`:** a job that only ran out of time gets one second try, alone, at the end of the run, with the same command and the same limit. A line near the end names it, passed or not. At most 8, none when anything
  else failed, and none after the first that fails again.
- **Only two limits count:** `generate.sh`, and RPCS3 in `switch-ps3-emulator`. A program that does not end in `host`, `switch-host`, `big-endian` or `ps3-emulator` stays red: tests with threads are there.
- **The lanes know a limit for sure:** `timeout -v` says itself that it sent the signal. Output that is wrong so far, a crash, and a program that printed everything and did not end are no time limits.
- **`tools/rpcs3-run.sh`:** a guest that crashed is now `rpcs3: crashed` (4). Its trap at the exit works only in its own process.

## Decisions
- No limit got longer, no test is skipped, and a wrong result is never tried again.
- Left out: waiting for a quiet Mac (the load told nothing: a green run went through 687, others failed at 20), limits in processor time, fewer jobs, runs that go on later, `docker pause` (the limit's clock goes on).
- **The flaky case was not what the plan assumed.** Bash starts a program in a copy of itself. A TERM that found the copy early made it run the trap at the exit: it printed "No record of process" and removed the run's folder a second
  time. Old script: 30 of 401 runs; new: 0 of 398. No test fails for certain without the repair, because the moment cannot be hit on purpose.

## Deferred (backlog, "From 064")
- One run in 423 that waited until its limit after a TERM; the same copy of bash in `tools/lanes-container.sh`.

## Lanes and results
- `tools/checks.sh 064-busy-mac`, complete, ended ALL CHECKS PASSED in 916 s on a19e693, on the first try and beside four test processes of another project: host 72 passed, ps3-emulator 1 (14 left out by `PS3_TESTS`), tools' tests 4 of 4,
  0 failed. switch-host, switch-ps3-emulator and big-endian were not in the plan's lanes; one test of each passed by hand.
- It needed no second try. So a second try of a real job has not been seen yet, only those of the tests.
- The review found that a wrong line which differed by its last newline would have had a second try. It is repaired, with tests.

## Owner's checks and results
None.

## Plan doc update
The online doc gets the same changes as `docs/plan.md`: this ticket's row and "Where we are".
