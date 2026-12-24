---
status: ready-for-review
round: 1
---
# Implementation report

**Cause.** `recurse` added 1 to `rec_count` under the mutex it was given. Each of the 4 threads calls it with `rec_static` (4 levels) and
then with `rec_init` (3 levels), 28 adds in all. A thread in `rec_static` and a thread in `rec_init` hold different mutexes, so nothing
keeps their adds apart: both read the same value and one add is lost. The compiled code is a plain load, add and store. The same
program fails natively under `qemu-aarch64` too, without our runtime, so the runtime is not at fault.

**Fix.** Each mutex has its own count, `rec_static_count` and `rec_init_count`, changed only while that mutex is held. `recurse` gets a
pointer to the count. The program prints the sum, still 28.

**Why not an atomic add.** It is right even when the mutex does not work, so the test would no longer show that a recursive mutex keeps
other threads out. The last two rows of the table show the difference.

## Done (map to acceptance criteria)
- [x] A count for each mutex, and the sum printed.
- [x] With a yield, the old source fails and the fixed one does not.
- [x] A recursive mutex that lets two threads in is still found.
- [x] Several hundred runs in a row pass.
- [x] The generated files come from `regenerate.sh`; no `.expected` file changed.

### Runs
"Yield" is a scratch copy with `sched_yield()` between the read and the write of the count. The planted fault is in a scratch copy of the
runtime: a recursive mutex never locks.

| Program | Source | Runs | Failed |
|---|---|---|---|
| `cthreads`, host | old, as committed | 300 | 1 (`recursive 27`) |
| `cthreads_lse`, host | old, as committed | 300 | 0 |
| `cthreads`, host | old, yield | 100 | 86 |
| `cthreads_lse`, host | old, yield | 100 | 73 |
| `cthreads`, `qemu-aarch64` (not translated) | old, yield | 60 | 60 |
| `cthreads`, host | fixed, yield | 100 | 0 |
| `cthreads_lse`, host | fixed, yield | 100 | 0 |
| `cthreads`, `qemu-aarch64` (not translated) | fixed, yield | 60 | 0 |
| `cthreads`, host | fixed, as committed | 400 | 0 |
| `cthreads_lse`, host | fixed, as committed | 400 | 0 |
| `cthreads`, big-endian | fixed, as committed | 40 | 0 |
| `cthreads_lse`, big-endian | fixed, as committed | 40 | 0 |
| `cthreads`, host, planted fault | fixed, yield | 40 | 40 |
| `cthreads`, host, planted fault | atomic add, yield after it | 40 | 0 |

The old source ran one program at a time; the fixed one ran two at a time in the same 2 CPUs.

### The same mistake elsewhere
None found.
- The rest of `cthreads.c`: every other shared value is atomic, is under one mutex, is handed over by the semaphores or a volatile flag
  with fences, or is written before the threads start or read after they are joined.
- `cthreads.c` is the only test program that starts guest threads. The SDL audio tests lock their device, but their callbacks run on the
  main thread. The other host tests that need a second process use `fork`, and share no memory with it.

## Files changed
- `tests/translator/libsrc/cthreads.c`
- `tests/translator/generated/cthreads.c` and `cthreads_lse.c`: made again. The diff is large because code addresses moved.
- The ticket folder. No docs describe the count, so none changed.

## Deviations from plan (and why)
- `checks.sh` runs the ps3-emulator lane in three parts with `PS3_TIMEOUT=300`, as 042's did.

## Lanes run
**No single run of `checks.sh` ended `ALL CHECKS PASSED`.** Run 2 passed all lanes whole and failed on one check, which was wrong about this
worktree; that check was fixed and repeated, and passes. The test source and the generated files were the same in all three runs.

| Run | CPUs | Result |
|---|---|---|
| 1 | 4 | Stopped. `saves_disk` timed out at its 300 s, with a load of 109 on 8 cores. Alone, at a load of 126, it timed out again. |
| 2 | 6 | All lanes passed, below. One failure: `personal data in: ./.git`. |
| 3 | 6 | Stopped. `saves_disk` timed out, with a load of about 80 to 100. The host lane had passed (53), the others had not ended. |

Run 2, whole lanes:
- host: `bash tools/host-lane.sh` - `host lane: 53 passed, 0 failed`
- big-endian: `bash tools/big-endian-lane.sh` - `big-endian lane: 38 passed, 0 failed`
- ps3-emulator: `PS3_TIMEOUT=300 bash tools/ps3-emulator-lane.sh`, in three parts - 4 passed, 0 failed in each, all 12 tests
- `regenerate.sh` in a copy made the committed files; no `.expected` file changed; nothing was written in the repo; scope is right.

After run 2, two changes to `checks.sh`:
- It stops with exit 2 if `git rev-parse HEAD` or the base commit fails, or if git lists no files. Tried without the `.git` mount: it stops.
- The private-word check leaves out the top-level `.git`, and nothing else. In a worktree that is a small file with a folder path in it. A
  planted word in a `.git` file one folder down is still found.

These parts, with the source and scope checks, were repeated with the final script and pass. Git's list of files changed since the base,
printed in the same repeat, has the three test sources only and no `.expected` file. The lanes were not run again to the end.

**How we know git worked in run 2.** It had the shared `.git` mounted read-only, by the same script that had just printed this ticket's
changed files with `git status`. The copy for `regenerate.sh` is made from `git ls-files`, so with no git it would have been empty and
failed. The repeat printed the HEAD commit, the base commit and 687 files.

After run 1, `checks.sh` starts three groups of lanes at once, not five. The tests and time limits are the same.

## Known gaps / doubts
- `saves_disk` passes on a quiet machine and timed out three times on a busy one. It uses none of the changed files, but its limit is close
  when agents share the Mac.
- Without the yield the fault is rare, so 800 clean runs alone prove little. The proof is the cause and the runs with a yield.
- Without the yield, the committed test would find a mutex that does not exclude only now and then, as before this ticket.
- In a Git worktree, `checks.sh` needs the main checkout's `.git` folder mounted at its own path in the container (read-only is enough).

## For the close: 042's owner checks
The owner checked `sdlcolours`, `starfall` and `breakout` from 042 in RPCS3 on 2026-12-24. All three passed.

## Owner's checklist and results
none
