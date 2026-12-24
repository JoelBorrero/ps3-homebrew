---
verdict: CHANGES_REQUESTED
round: 1
---
# Code review

## Lanes run again
**`checks.sh` has not been run whole in this review, so there is still no complete run that ended `ALL CHECKS PASSED`.** The reviewer waited
an hour (11:41 to 12:41) for the shared lock, a load below 25 and no other lanes container. That never came: other tickets held the
lock or ran containers. What ran instead, as small runs in 3 CPUs:
- host: `bash tools/host-lane.sh tests/host/xlat_cthreads tests/host/xlat_cthreads_lse` - `host lane: 2 passed, 0 failed`
- big-endian: `bash tools/big-endian-lane.sh` with the same two tests - `big-endian lane: 2 passed, 0 failed`
- ps3-emulator: `PS3_TIMEOUT=300 bash tools/ps3-emulator-lane.sh` with the same two tests - `ps3-emulator lane: 2 passed, 0 failed`
- ps3-emulator, `saves_disk`: timed out at 300 s in 2 of 2 runs on the container's disk; passed in 157 s on a memory disk (finding 2).
- `checks.sh` without its lanes and its `regenerate.sh` part: passes. Those are not a whole run.

## Plan conformance
- Met: a count for each mutex; the lost count is gone; the good runtime never failed (300 host runs of each program); the committed files are
  what `regenerate.sh` makes; no `.expected` file changed.
- Missed: "The test still finds a recursive mutex that lets two threads in" (finding 1).
- Out-of-scope changes: none.
- Owner's checks: none.

What was checked:
- **The cause and the fix are right.** ThreadSanitizer on the C source, built for the Mac with a small shim for semaphores, ran 5 times on
  each version. The old source has a data race in `recurse` in 5 of 5 runs. The new one has none there, nor at the last `printf`, which
  reads both counts after the joins.
- **The same mistake elsewhere:** none found. ThreadSanitizer's only other reports are on the `volatile` flags of the spin test, which are
  meant to be plain loads with fences. No other test source starts a guest thread.
- **Generated files:** made again in a copy whose `generated` and `expected` folders were emptied first. `tests` was identical.
- **`checks.sh`:** not weakened. With no git it stops with exit 2. The `.git` exception covers the top level only: a planted word in
  `docs/.git` and in `sub/x.txt` was found.

## Findings
### [major] 1. The committed test does not find a recursive mutex that never locks
- Where: `tests/translator/libsrc/cthreads.c:177`
- Failing scenario: in a copy of `translator/runtime/pthread.c`, a recursive mutex skips `rt_th_lock` and `rt_th_unlock`. The committed
  programs still print `recursive 28`: 0 of 700 host runs failed (`cthreads` 400, `cthreads_lse` 300). Such a fault would pass the lanes.
  The report's 40 of 40 is for a scratch copy with a yield, not for the committed test. So the plan's reason for a plain add over an
  atomic one does not hold in practice. This is not a regression: the old source failed 1 of 100 runs with the same fault, and that one
  could be its own race.
- Suggested fix: put the yield in the committed test, between the read and the write of the count (`n = *count; sched_yield();
  *count = n + 1;`), and run `regenerate.sh`. `worker` already calls `sched_yield`. Tried in a scratch copy: with the fault 36 of 40 runs
  failed, and with the good runtime 0 of 60 did. The output stays the same.

### [minor] 2. `saves_disk` waits for disk syncs, so it meets its limit when the disk is busy
- Where: `tools/ps3-emulator-lane.sh:43` (the work folder), used by `.pipeline/043-threads-test-race/checks.sh:33`
- Failing scenario: run the test while other containers use the disk: it times out at 300 s. This ticket did not cause it.
- Numbers, first run (load 132 falling to about 20): 134 s of processor time in 299 s. Side by side, in one container with 3 CPUs, at a load
  of 19 to 38:

  | Work folder | Result | Whole test | RPCS3's processor time |
  |---|---|---|---|
  | container's disk | timeout at 300 s | 329 s | 119 s in 297 s |
  | memory disk (`--tmpfs`) | PASS | 157 s | 82 s in the last sample, at 108 s |

  Up to about 110 s both runs are alike: RPCS3 starts and uses the processor. Then the test's file calls begin. On the disk, one thread is
  nearly always in state D, in `write_all_supers`, `wait_log_commit` or `folio_wait_bit_common`: the file system's sync. The processor
  time grows by only about 32 s in the last 174 s, while 195 MB are written. The CPU limit is not the cause (16 of 6,023 periods throttled).
- Suggested fix: give this test a `TMPDIR` on a memory disk in the container. The limit and the test stay as they are. It may belong to
  another ticket, but it makes a complete green run much more likely.

### [nit] 3. The report's table does not say that the committed test misses the fault
- Where: `.pipeline/043-threads-test-race/02-impl-report.md`, "Done" and "Runs"
- The box "A recursive mutex that lets two threads in is still found" is ticked. "Known gaps" says it is found "only now and then".
  Add a row for the committed source with the planted fault.

## Before the merge
After the fix for finding 1 the files change, so one complete run of `checks.sh` on the final files is still needed.
