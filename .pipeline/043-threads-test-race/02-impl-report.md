---
status: ready-for-review
round: 2
---
# Implementation report

Round 2 has its own section below. Where it differs from the text of round 1, round 2 is right.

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
- [x] A recursive mutex that lets two threads in is still found. In round 1 only the scratch copy with a yield found it; the committed test did
  not (0 of 700 runs in the review). From round 2 on the committed test does.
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
These are round 1's runs. Round 2 below has the complete run that passed.

**In round 1 no single run of `checks.sh` ended `ALL CHECKS PASSED`.** Run 2 passed all lanes whole and failed on one check, which was wrong about this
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
- On the container's disk, `saves_disk` passes on a quiet machine and timed out three times on a busy one. It uses none of the changed files, but its limit is close
  when agents share the Mac.
- Without the yield the fault is rare, so 800 clean runs alone prove little. The proof is the cause and the runs with a yield.
- In a Git worktree, `checks.sh` needs the main checkout's `.git` folder mounted at its own path in the container (read-only is enough).

## Round 2
**Finding 1, the committed test missed a recursive mutex that never locks: fixed.** `recurse` now reads the count, calls `sched_yield()`
and writes the count plus 1, all under the mutex. `count` is a pointer to `volatile`, so the compiler cannot move the read past the
yield. The files were made again by `regenerate.sh`; no `.expected` file changed.

The committed programs on the host, the runtime as it is and with the planted fault (a recursive mutex never locks):

| Program | Runtime | Runs | Failed |
|---|---|---|---|
| `cthreads` | planted fault | 100 | 87 |
| `cthreads_lse` | planted fault | 100 | 89 |
| `cthreads` | as it is | 100 | 0 |
| `cthreads_lse` | as it is | 100 | 0 |

So one run of both programs can still miss such a fault, by chance: about 1 time in 70 if the two are independent.

Time against the limits. The build is not under the limit.

| Lane | Program | Before | Now | Limit |
|---|---|---|---|---|
| big-endian, 5 runs each | `cthreads` | 3.9 to 4.8 s (round 1) | 3.2 to 5.2 s | 60 s |
| big-endian, 5 runs each | `cthreads_lse` | 3.6 to 4.6 s (round 1) | 3.1 to 4.0 s | 60 s |
| ps3-emulator, 2 runs each, side by side | `cthreads_lse` | 86 and 66 s (before 043) | 88 and 67 s | 300 s |

On a busier machine `cthreads_lse` took 142 s in RPCS3. The lane's own default limit is 60 s, and the program took longer than that before
this ticket too, so it needs `PS3_TIMEOUT=300`, as in `checks.sh`.

**Finding 2, `saves_disk` waits for disk syncs: fixed in `checks.sh`.** That test alone gets `TMPDIR=/memdisk`, a memory disk the container
is started with (`--tmpfs /memdisk:size=512m`). A comment says why. Without a memory disk with 400 MB free `checks.sh` stops with exit 2
and says what to add. The limit is still 300 s. Tried alone: passed in 156 s with its build, with a load of up to 113.

**Finding 3, the table: fixed**, by the box above and the table here.

`checks.sh` also checks that the yield is between the read and the write.

**The complete run ended `ALL CHECKS PASSED`**, exit 0, after 1,709 s: one run on the final source, generated files and `checks.sh`, under the
lock, with 6 CPUs, the shared `.git` mounted read-only (it printed HEAD, the base commit and 692 files) and the memory disk.
- host: `host lane: 53 passed, 0 failed`
- big-endian: `big-endian lane: 38 passed, 0 failed`
- ps3-emulator, in four parts: 4, 3, 4 and 1 passed, 0 failed, all 12 tests. RPCS3 ran `saves_disk` for about 55 s, `xlat_cthreads` for 67 s and
  `xlat_cthreads_lse` for 68 s, of 300 s each.

Only this report changed after that run; the private-word and scope checks were then repeated and pass.

## For the close: 042's owner checks
The owner checked `sdlcolours`, `starfall` and `breakout` from 042 in RPCS3 on 2026-12-24. All three passed.

## Owner's checklist and results
none
