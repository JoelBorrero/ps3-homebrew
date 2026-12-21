---
status: ready-for-review
round: 1
---
# Implementation report

The plan has no "Checks for the owner", so the status is `ready-for-review`. The work was not split: it was all done
in one round, with nothing deferred to a 031b.

## Survey (Decision 6)
`tests/translator/libsrc/cthreads.c` was built with `CFLAGS_LIBC -pthread -mno-outline-atomics`, and again with
`-march=armv8.1-a` added. The survey then ran `recomp.py --stats --map`, `objdump -d` of the object, and the object's
`CALL26`/`JUMP26` relocations for the library calls. The full list is in `docs/translator.md`, "Threads (031)".
- **Exclusives build:** `LDXR` W/X, `LDAXR` W/X/B/H, `STXR` W/X, `STLXR` W/B/H, `LDARB`, `DMB ISH`, `DMB ISHLD`,
  `MRS TPIDR_EL0`.
- **LSE build:** `CASAL`, `CASALB`, `LDADD` W/X, `LDADDALH`, `LDCLRA`, `LDEORAL`, `LDSETL`, `SWPAL` X, `LDARB`, the
  same `DMB`s, and `MRS TPIDR_EL0`.
- **Library calls:** 28 thread functions, all from Decision 2's list:
  - `pthread_create`, `join`, `exit`, `self`, `once`
  - `pthread_mutex_init`, `lock`, `unlock`, `destroy`, and `pthread_mutexattr_init`, `settype`, `destroy`
  - `pthread_cond_init`, `wait`, `signal`, `broadcast`, `destroy`
  - `pthread_key_create`, `delete`, `pthread_getspecific`, `setspecific`
  - `sem_init`, `wait`, `post`, `getvalue`, `destroy`, and `sched_yield`

  The program also calls 023's `malloc`, `free`, `printf` and `__errno_location`.
- **Nothing outside the plan.** One early finding was handled in the test instead: with `_GNU_SOURCE`, glibc 2.39
  renames `strtol` to `__isoc23_strtol`. So the per-thread errno check uses a failed `malloc` instead of `strtol`.
  `pthread_equal` is inline in glibc's header, so it is not a call and not a wrapper.
- **Fences:** I added `__atomic_thread_fence` calls to the spin-wait part of the test, so the survey also contains
  `DMB` and the test covers it.

## Done (map to acceptance criteria)
- [x] **Survey list:** in `docs/translator.md`, and every form and symbol on it is supported. `--stats` reports
  `unsupported: 0` for both builds.
- [x] **The new tests pass:** `xlat_cthreads` and `xlat_cthreads_lse` pass in the host and big-endian lanes. Their
  expected outputs come from `qemu-aarch64` through `regenerate.sh`.
- [x] **Existing outputs unchanged:** no existing `.expected` file, `tests/translator/expected/*.txt` or generated
  C changed (`git status` shows only additions there). The committed generated C is what `regenerate.sh` makes
  (checks.sh §2).
- [x] **Lanes:** host, big-endian and switch-host pass (checks.sh §3).
- [x] **Docs:** `docs/translator.md` has a new "Threads (031)" section covering threads, atomics, TLS, the
  memory-order table and the limits. The Instructions, C library, Tests and Limits sections are updated.
- [x] **Privacy and build outputs:** no personal data, nothing built from libnx, no build outputs in the repo.
- [x] **checks.sh:** `.pipeline/031-threads/checks.sh` ends `ALL CHECKS PASSED`.

What was built:
- **`translator/recomp.py`:**
  - Decodes the exclusives (every size), `CAS*`, the LSE ops `LDADD`/`LDCLR`/`LDEOR`/`LDSET`/`SWP` (all sizes and
    A/L variants), `DMB` (LD option → acquire fence, ST option → release fence, others → seq_cst), and `MRS`/`MSR
    TPIDR_EL0`.
  - Reads `PT_TLS`. When the program's code uses `TPIDR_EL0`, it emits an `rt_tls` image and calls `rt_set_tls`
    before `rt_start`.
  - Adds `LIB_THREADS` to the wrapper list.
  - A threaded program is one that calls a thread wrapper. For such a program, recomp:
    - starts the generated C with `#if !defined(RT_THREADS) #error`;
    - makes `LDAR`/`STLR` acquire and release accesses;
    - puts `__atomic_signal_fence(__ATOMIC_SEQ_CST)` at every backward-branch target inside a chunk.
  - Any other program is translated exactly as before: the thread wrappers' indirect-branch stubs are left out,
    because glibc's own code has them.
- **`translator/runtime/guest.h`:**
  - `guest_cpu` gains `tpidr` and an exclusive monitor (`g_monitor excl`).
  - New `RT_RET_THREAD`, `rt_tls`/`rt_set_tls`, the wrapper prototypes and `rt_bad_atomic`.
  - Inline atomic helpers, one set per size. They work on raw guest bytes through `may_alias` types and check
    alignment. `LDADD` uses a compare-and-swap loop only on a big-endian host; AND, OR and XOR need none.
- **`translator/runtime/runtime.c`:** with `RT_THREADS` only, it defines `_XOPEN_SOURCE 700` before its includes
  and includes `thread.h`, `thread.c` and `pthread.c`. It also defines `rt_bad_atomic`.
- **`thread.h` / `thread.c` (new):** the host layer on POSIX threads. It provides mutexes, condition variables,
  start, join and yield, and one current-thread pointer per host thread (a pthread key).
- **`pthread.c` (new):** the wrappers.
  - Each guest thread has its own CPU and runs on its own host thread. Its 256 KiB stack comes from the guest heap
    (`EAGAIN` when the heap is full), and its errno word sits at the stack top.
  - The TLS block uses variant 1, from the heap. TP is aligned to max(16, p_align). The main thread gets one too,
    in `rt_start`.
  - `pthread_exit` unwinds with `longjmp`. Key destructors run as nested runs, up to 4 rounds.
  - Host objects are kept by guest address and made on first use under a lock. The mutex kind is read from glibc's
    `__kind` at offset 16. The mapping is removed by `destroy` and by a re-init.
- **`translator/runtime/libc.c`:**
  - errno is per thread through `C_ERRNO_ADDR`.
  - The heap is locked (`c_alloc`, `c_block`, `c_release`), and `printf`/`fprintf` format under an I/O lock.
  - `printf`'s float digit buffer is a local with `RT_THREADS`.
  - Main-thread TLS is set up in `rt_start`.
  - Without `RT_THREADS` the lock and errno macros expand to nothing and the old `c_errno_addr` is used.
- **Tests:** `tests/translator/libsrc/cthreads.c`, plus `regenerate.sh` changes:
  - `cthreads` and `cthreads_lse` are added to `LPROGS`, with `CFLAGS_THREADS`.
  - The lane `main.c` gets `#define RT_THREADS 1` when the generated C requires it.

  The new expected, generated and lane files are all written by `regenerate.sh`.

## Deviations from plan (and why)
- **Where `RT_THREADS` is defined.** The plan says recomp *emits* `RT_THREADS` in the generated C. That cannot
  work: the generated C is compiled after `runtime.c` (the lane `main.c` includes `runtime.c` first), and the
  generated C has no `#include`. So the generated C of a threaded program instead *requires* the macro: it stops the
  build with `#error` without it. The program that includes the runtime defines it; for the lane tests, that is the
  `main.c` that `regenerate.sh` writes. The intent is kept: `apps/breakout` and `apps/nxhello` compile the runtime
  as before. checks.sh §4b built `apps/breakout` with `ppu-gcc`, and it passed.
- **What makes a program threaded.** It is a call to *any* thread wrapper, not only `pthread_create`. Otherwise a
  program that calls only, say, `pthread_mutex_lock` would reference wrappers that exist only with `RT_THREADS`. In
  practice every threaded program calls `pthread_create`.
- **Instruction scope.** The survey's families are implemented for all sizes and A/L variants, because each family
  shares one code path. `CLREX`, `DSB`, `ISB`, the pairs, `LDAPR` and the LSE MAX/MIN forms were not found, so they
  stay unsupported, as the plan says.
- **Thread-local blocks.** They are freed when the thread ends, before the join. Using another thread's `__thread`
  object after that thread ends is undefined in C anyway.

## Lanes run
Lanes and builds ran one at a time, in the lanes container (D19). There was no RPCS3 run.
- **Single tests while developing:**
  - Host: `bash tools/host-lane.sh tests/host/xlat_cthreads tests/host/xlat_cthreads_lse tests/host/xlat_clib tests/host/xlat_memory`
    gave `host lane: 4 passed, 0 failed`.
  - Big-endian: `bash tools/big-endian-lane.sh tests/big-endian/xlat_cthreads tests/big-endian/xlat_cthreads_lse`
    gave `big-endian lane: 2 passed, 0 failed`.
  - Before that, a scratch build ran the host binary 8 more times per variant. All matched `qemu-aarch64`.
- **Final:** `PRIVATE_WORDS=/scratch/private-words.txt bash .pipeline/031-threads/checks.sh` printed
  `ALL CHECKS PASSED` on the first run. It covers:
  - host `host lane: 37 passed, 0 failed`
  - big-endian, with 27 tests, `xlat_cthreads*` included
  - switch-host `host lane: 3 passed, 0 failed`
  - 5 repeat runs of the two threaded host tests
  - the `ppu-gcc` build of `apps/breakout`
  - regenerate equality, scope and privacy

  checks.sh deletes its logs on success, so only its summary line was kept.
- **checks.sh itself:** it is correct as committed. Finding 1's path fix was already in it. No change is needed.

## Known gaps / doubts
- **The loop barrier is not proven by a test.** With the barrier removed, GCC 13 `-O2` still did not hoist the
  test's spin load, and the program finished. So the barrier is a guarantee that the test does not prove.
  `docs/translator.md` says this.
- **Memory ordering on a real PPU is unchecked.** Neither lane can catch a missing fence: x86-64 is TSO, and so is
  `qemu-ppc64` on it. That check belongs to the PS3 backend ticket. `ppu-gcc` compiles `guest.h`'s atomic helpers
  (Breakout built), but no threaded program was built for the PPU.
- **Exclusive monitor ABA.** A value that changes and changes back between `LDXR` and `STXR` does not make the
  `STXR` fail. This is accepted and documented.
- **Stale host objects.** A guest mutex, condition variable or semaphore whose memory is reused without `destroy`
  keeps its old host object. This is a documented limit.
- **The plan doc.** `docs/plan.md` is not changed; that is left for the close.
- **Two decisions made without the plan's guidance:**
  - Error-checking mutexes (type 2) stop the program; adaptive mutexes (type 3) run as normal.
  - `pthread_exit` from the main thread stops the program.

## Owner's checklist and results
none

## Round 2
Round 2 fixes the findings that `04-triage.md` accepted from `03-review.md`. The `qsort` leak nit goes to the
backlog, as triaged.

1. **Major: memory orders.** This applies in threaded programs (`LDAR`/`STLR`) and everywhere for the exclusive and
   LSE forms.
   - `LDAR`, `STLR`, `LDAXR` and `STLXR` are now `__ATOMIC_SEQ_CST`.
   - The `L` and `AL` LSE forms are `__ATOMIC_SEQ_CST`; `MO` is changed in `recomp.py`, with a comment explaining
     RCsc against RCpc.
   - `A`-only forms stay acquire, and forms with no bit stay relaxed. A failed `CAS` is acquire if `A`, else relaxed.
   - The memory-order table in `docs/translator.md` is updated, with the reason.

   I added a store-buffering case to `cthreads.c` (`x = 1; r0 = y` against `y = 1; r1 = x`, seq_cst, 2,000 rounds).
   - **QEMU breaks the test, not the translation:** `qemu-aarch64` 8.2 itself showed the forbidden outcome once in
     2,000 rounds of the exclusives build. That is QEMU's own LDAR/STLR mapping on an x86-64 host. The translated
     program showed 0 on the host and on big-endian.
   - **So the count is not printed:** the expected output must come from QEMU, so the test prints only
     `store buffering: 2000 rounds`.
   - **Building with `-DCTHREADS_SB_REPORT`** prints the count, for the PS3 backend ticket's run on hardware.

   This is documented in `cthreads.c` and in `docs/translator.md`. The survey lists in the docs now include the new
   forms: `LDAR` W, `STLR` W, `STLXR` X and `LDADDAL` W. Both builds still report `unsupported: 0`.
2. **Output lock.** Under `RT_THREADS`, `puts`, `putchar`, `fputs`, `fputc`, `fwrite` and `fflush` now take
   `c_io_lock`, as `printf` and `fprintf` already did. The docs say so.
3. **libnx programs.**
   - The thread wrappers are removed from the `--nx-map` symbol set (`lib_set = (LIB_SET - LIB_THREADS_SET) |
     NX_SET`), so libnx's (newlib's) thread calls still stop translation.
   - `MRS`/`MSR TPIDR_EL0` decode as unsupported while an `--nx-map` program is processed (`NX_MODE`).
   - 024 to 030's generated C and expected outputs are unchanged: switch-host passed in checks.sh, and
     `git status` shows no change outside the round-1 file set.
4. **`pthread_once`.** The wrapper now saves the thread's `exit_to` and installs its own `setjmp` around the
   routine.
   - If the routine leaves through `pthread_exit`, the control goes back to 0, the waiters are woken, and the thread
     goes on unwinding to its start.
   - A woken waiter that finds 0 runs the routine itself, as glibc does after cancellation.
   - No lane test covers this path. It compiled with `-Werror` on the host and big-endian.
5. **Docs:** the errno word is described as 4 bytes (an `int`).

### Lanes run (round 2)
Everything ran one at a time in the lanes container; there was no RPCS3 run.
- **Scratch builds of both variants:** translated, built host and big-endian, and compared with QEMU's output. All
  matched. The host binary was run 8 more times per variant, and every run matched.
- **`regenerate.sh`:** only `cthreads*` outputs changed. Every other generated and expected file is unchanged.
- **Final:** `PRIVATE_WORDS=/scratch/private-words.txt bash .pipeline/031-threads/checks.sh` printed
  `ALL CHECKS PASSED` on its first run. It covers:
  - host `host lane: 37 passed, 0 failed`
  - big-endian, `xlat_cthreads*` included
  - switch-host `host lane: 3 passed, 0 failed`
  - 5 repeats of the threaded host tests
  - the `ppu-gcc` build of `apps/breakout`
  - regenerate equality, scope and privacy
