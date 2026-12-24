---
status: done
base_sha: 6655516
rounds: 2 of 3
---
# 043: The threads test counts right

**Goal:** `xlat_cthreads` and `xlat_cthreads_lse` no longer fail by chance, and they notice a recursive mutex that does not lock.

## What changed
- `tests/translator/libsrc/cthreads.c`: each of the two recursive mutexes has its own count, changed only under it. Before, two threads could add to
  one count under different mutexes, and one was lost now and then (`recursive 27` in place of 28).
- Between the read and the write of a count the thread yields, so a mutex that lets two threads in loses counts nearly every time.
- Both generated files are made again. No expected output changed.

## Decisions
- Not an atomic add: it would hide a recursive mutex that never locks.
- `saves_disk` mostly waits for disk syncs, and met its 300 s limit on a busy machine. The ticket's `checks.sh` gave it, alone, a work folder on a memory
  disk. The limit did not change.

## Lanes and results
- One complete run of checks.sh on the final code ended ALL CHECKS PASSED: host 53 passed, big-endian 38, ps3-emulator 12, 0 failed. Earlier runs were stopped
  or failed: on `saves_disk`'s limit, and on a private-word check that hit a worktree's own `.git` file.
- With a planted recursive mutex that never locks, the committed host programs failed 87 and 89 of 100 runs; with the real runtime 0 of 100 each.
- Not tested: a real PS3.

## Owner's checks and results
none

## Plan doc update
The online doc gets the same changes as `docs/plan.md`: this ticket's row and "Where we are".
