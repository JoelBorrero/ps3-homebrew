---
status: draft
ticket: 031
base_sha: 9d4b9c7
lanes: host, big-endian, switch-host
round: 1
---
# 031: Threads

## Goal
A translated C library program (023's model: the program's own code translated, C library functions replaced by
runtime wrappers by symbol) can start threads and synchronise them: `pthread_create`/`join`, mutexes, condition
variables, semaphores, `pthread_once`, atomics (exclusives and LSE), memory barriers and `__thread` variables. A
threaded test program prints exactly what it prints under `qemu-aarch64`, on x86-64 (host lane) and on big-endian
PowerPC (big-endian lane, under `qemu-ppc64`, which also exercises PowerPC's own atomics).

This is the first of the two tickets 027 sized for threads (D21). Not in it: the PS3 thread backend (PSL1GHT
`sysThread*`), libnx's thread calls, and RPCS3 runs.

## Non-goals
- The PS3 backend and RPCS3 (next threads ticket); libnx (`threadCreate`, `svc*`, `__aarch64_read_tp`).
- Signals, `fork`, thread cancellation, `pthread_kill`, real-time scheduling, robust or process-shared mutexes.
- Making `--count` thread-safe (documented as single-thread only).
- Speed of threaded code.

## Decisions
1. **One guest CPU per thread.** Each guest thread has its own `guest_cpu` (registers, flags, vector registers,
   `TPIDR_EL0`, exclusive monitor) and its own stack in the arena. `pthread_create`'s wrapper allocates a stack
   (default 256 KiB, from a stack area reserved in the arena; the arena layout and the 192 MiB limit stay), builds a
   CPU with x0 = the argument, SP at the stack top, x30 = a new return address `RT_RET_THREAD`, and starts a host
   thread that runs the dispatch loop from the start routine; reaching `RT_RET_THREAD` ends it with x0 as the
   result. Translated chunks are already re-entrant (no static state); anything in the runtime that is not (the
   dispatch loop's state, nested runs, the heap, `stdout`/`stderr` buffering, the libc wrappers' static buffers,
   `rand`) is made per-thread or locked. The host side uses POSIX threads behind a small layer
   (`translator/runtime/thread.c` / `thread.h`) so the PS3 backend can replace it.
2. **Wrappers by symbol** (as 023's C library wrappers), keyed by guest object address: `pthread_create`, `join`,
   `detach`, `self`, `equal`, `exit`, `once`, `mutex_init`/`lock`/`trylock`/`unlock`/`destroy`, `mutexattr_*` for
   the normal and recursive types, `cond_init`/`wait`/`timedwait`/`signal`/`broadcast`/`destroy`, `key_create`/
   `getspecific`/`setspecific`/`delete`, `sem_init`/`wait`/`trywait`/`post`/`getvalue`/`destroy`, `sched_yield`,
   `nanosleep`/`usleep`. A guest `pthread_mutex_t` etc. is guest memory; the runtime maps its address to a host
   object created on first use, so zero-initialised statics (`PTHREAD_MUTEX_INITIALIZER`) work. The exact list is
   what the test programs and a survey of the symbols they call need; anything else still stops translation as an
   unknown library function.
3. **Atomics.** The survey (Decision 6) decides the forms; expected: `LDXR`/`LDAXR`/`STXR`/`STLXR` (B, H, W, X),
   `LDXP`/`STXP` only if found, `CLREX`, `DMB`/`DSB`/`ISB`, and the LSE forms GCC emits at `-march=armv8.1-a`
   (`CAS*`, `SWP*`, `LDADD*`, `LDCLR*`, `LDEOR*`, `LDSET*`, with their A/L variants). Exclusives are emulated per CPU:
   `LDXR` records the address, size and value; `STXR` succeeds by an atomic compare-and-swap of the recorded value
   (the usual emulation; ABA is accepted and documented); `CLREX` and any other `STXR` clear it. LSE forms are host
   atomics on guest memory (compare-and-swap loops where a byte-swapped value needs one). Acquire and release map to
   the host's memory orders; `DMB` to a sequentially consistent fence. `LDAR`/`STLR` become acquire loads and
   release stores (now that there are threads). Atomic accesses are naturally aligned or stop with
   `rt_bad_address`-style exit.
4. **TLS.** `MRS`/`MSR` of `TPIDR_EL0` read and write the CPU's field. When the ELF (023's `--map` programs) has a
   `PT_TLS` segment, each thread (the main one included) gets a TLS block laid out as AArch64's variant 1 (TP points
   to a 16-byte TCB, the block follows, aligned to `p_align`), initialised from `.tdata` and zeroed for `.tbss`, and
   `TPIDR_EL0` points to it; the block is freed when the thread ends. libnx's `PT_TLS` refusal (024) stays.
5. **Determinism of tests.** Test programs print only results that do not depend on scheduling (totals after joins,
   values protected by locks, counts of completed operations), so QEMU's output is the expected output on every
   lane.
6. **Survey first.** The implementer writes the test programs (Decision 7), builds them with the C library
   programs' flags (`CFLAGS_LIBC`, plus `-pthread`) twice: with `-mno-outline-atomics` (exclusives) and with
   `-march=armv8.1-a -mno-outline-atomics` (LSE), and lists with `recomp.py --stats` and objdump every unsupported
   instruction and every unknown library symbol. That list is the scope; it goes in the report and
   `docs/translator.md`. If it holds something this plan does not foresee, stop and report.
7. **Tests.** `tests/translator/libsrc/cthreads.c` (and the LSE build of it, `cthreads_lse`): 4 threads × 100,000
   atomic increments (`__atomic_fetch_add` and a compare-and-swap loop), a mutex-protected sum, a producer/consumer
   with a condition variable, a semaphore hand-off, `pthread_once`, a `__thread` variable written by each thread and
   checked after join, thread return values, a recursive mutex, `pthread_key` values. Added to `regenerate.sh`'s
   `LPROGS` (with `-pthread`; expected output from QEMU); `xlat_cthreads` and `xlat_cthreads_lse` in the host and
   big-endian lanes. The lanes link `-pthread` for these tests (lane changes only if needed, in scope).

## Acceptance criteria (testable)
- [ ] The survey list is in `docs/translator.md`; every form and symbol on it is supported.
- [ ] `xlat_cthreads` and `xlat_cthreads_lse` pass in the host and big-endian lanes; their expected outputs come
      from QEMU through `regenerate.sh`.
- [ ] Every existing `.expected` file and `tests/translator/expected/*.txt` unchanged; the committed generated C is
      what `regenerate.sh` makes.
- [ ] host, big-endian and switch-host lanes pass (switch-host for 024 to 030's programs).
- [ ] `docs/translator.md` covers threads, atomics and TLS, and their limits.
- [ ] No personal data; nothing built from libnx in the repo.
- [ ] `.pipeline/031-threads/checks.sh` ends `ALL CHECKS PASSED`.

## Files in scope
- `translator/recomp.py`, `translator/runtime/*` (including new `thread.c`/`thread.h`)
- `tests/translator/libsrc/cthreads.c`, `tests/translator/regenerate.sh`, `tests/translator/generated/*.c`,
  `tests/translator/expected/cthreads*.txt`, `tests/{host,big-endian}/xlat_cthreads*/main.c` and `.expected`
- `tools/host-lane.sh`, `tools/big-endian-lane.sh` (only to link `-pthread`, if needed)
- `docs/translator.md`, `docs/plan.md`

## Lanes and checks
- host, big-endian, switch-host, one at a time (D19). No RPCS3.

## Checks for the owner
- None.
