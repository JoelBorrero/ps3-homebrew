---
status: done
base_sha: 2b2cea5
rounds: 1 of 3
---
# 057: Faster complete runs, and packages checked as they are made

**Goal:** a complete run with few lanes ends sooner and checks as much as before, and the packages it checks are built by the same code as the owner's.

## What changed
- **`tools/checks.sh`:** each file of `tests/tools` is a job of its own, so the end no longer waits for all of them in a row. `tests/tools/run.sh` takes the names of files.
- **Packages** are built with `tools/package.sh --build --keep <folder>`, which has the owner's `-j3`. A build that fails only there now fails the run: 053's fault, put back, is found.
- **At the end the files on the disk are the truth, not the queue.** A tools' test, a lane's test, a package or `regenerate` that no job passed fails the run, by name.

## Decisions
- One job for each file, not for each case. The six jobs, `TEST_JOBS=1`, the limits and the order of the other jobs stay.
- Runs that touch all lanes gain nothing: their six jobs are busy to the end already.

## Deferred (backlog, "From 057")
- A long package first in `PACKAGES`, `starfall_frames` beside two packages, a setting like `PS3_TESTS` for switch-ps3-emulator.

## Lanes and results
- `tools/checks.sh 057-faster-checks`, complete, ended ALL CHECKS PASSED in 702 s on e0b2b94: host 69 passed, ps3-emulator 3 (12 left out by `PS3_TESTS`), tools' tests 4 of 4, 0 failed.
  switch-host, switch-ps3-emulator and big-endian were not in the plan's lanes.
- **The gain is smaller than planned.** Measured: 702 s against 852 s for 054, the most similar run. Like for like, in a simulation: about 210 s for 054 (planned 300) and 265 s for 055 (planned 315).
  Beside other jobs the tools' tests take longer than expected.
- 17 planted faults were caught, and 8 more after the review, which had found two that no test caught.
- The emulator's own time in this run was not measured. The whole jobs took 223 to 260 s with their builds; alone the emulator took 38 to 52 s of 300 in a trial beside two package builds.

## Owner's checks and results
None.

## Plan doc update
The online doc gets the same changes as `docs/plan.md`: this ticket's row and "Where we are".
