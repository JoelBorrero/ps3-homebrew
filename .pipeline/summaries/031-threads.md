---
status: done
base_sha: 9d4b9c7
rounds: 2 of 3
---
# 031: Threads

**Goal:** translated C library programs can start threads and synchronise them, matching QEMU on x86-64 and
big-endian PowerPC. First of the two threads tickets (D21); the PS3 backend comes later.

## What changed
- `translator/recomp.py`: exclusives (`LDXR`/`STXR`, acquire/release forms, all sizes), LSE (`CAS`, `SWP`, `LDADD`,
  `LDCLR`, `LDEOR`, `LDSET`, all sizes and variants), `DMB`, `MRS`/`MSR TPIDR_EL0`, `PT_TLS` images; for threaded
  programs only: `LDAR`/`STLR` as seq_cst and a compiler barrier at every backward-branch target.
- Memory orders: `LDAR`, `STLR`, `LDAXR`, `STLXR` and release (`L`/`AL`) LSE forms are seq_cst (ARM's RCsc), acquire-
  only forms acquire.
- Runtime: `thread.h`/`thread.c` (POSIX host layer), `pthread.c` (28 wrappers: threads, mutexes, condition
  variables, keys, once, semaphores, `sched_yield`); per-thread CPU, stack from the guest heap, errno and TLS block
  (variant 1); heap and every output wrapper locked; all only under `RT_THREADS`, so non-threaded programs and the
  PS3 apps build unchanged. libnx programs exclude the thread wrappers and refuse `TPIDR_EL0`.
- Tests: `cthreads` and `cthreads_lse` (QEMU-checked) in the host and big-endian lanes.
- Docs: `docs/translator.md` "Threads (031)" with the survey, memory-order table and limits.

## Decisions
- D21: threads split in two; this ticket is host and big-endian only.
- Round 2: memory orders strengthened to seq_cst after review showed C acquire/release is weaker than ARM's.

## Deferred
- PS3 backend and hardware ordering check, libnx thread calls, untested paths, documented limits (`backlog.md`).

## Lanes and results
- host 37, big-endian (cthreads included), switch-host 3, 5 repeats of the threaded tests, a ppu-gcc build of
  `apps/breakout`: checks.sh ALL CHECKS PASSED in both rounds.

## Owner's checks and results
- None.

## Plan doc update
The Claude Docs connector cannot be reached from this session, so the doc was not updated. Make these changes there
(the same ones are in `docs/plan.md`): 26 tickets; D21; Status board: 031 Done. "Where we are": 031's sentence;
"Done": 031 closed after two rounds; "In progress": nothing. The changes listed in 005's, 013's, 016's to 019's and
020's to 030's summaries are also still to make.
