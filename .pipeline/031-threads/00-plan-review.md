---
verdict: PLAN_CHANGES
round: 1
---
# 031 plan review (adversary, plan mode)

Kept light (D19): no lanes, no RPCS3. I ran one experiment in the lanes container, in `/var/tmp`, with nothing left
in the repo. It used a small pthread program with `__thread`, a mutex, a condition variable, `pthread_once`, a
semaphore, a `volatile` spin flag, `__atomic_fetch_add` and a CAS loop.

## What the experiment showed
- **Exclusives build.** With `CFLAGS_LIBC -pthread -mno-outline-atomics`, the program's code has `ldxr`/`stxr`,
  `ldaxr`/`stlxr`, `ldar` and `mrs tpidr_el0`. `recomp.py --stats` reports 6 unsupported instructions.
- **LSE build.** With `-march=armv8.1-a -mno-outline-atomics` it has `casal`, `ldadd` and `ldar`. 4 are unsupported.
- **Outline atomics.** Without `-mno-outline-atomics`, GCC calls `__aarch64_cas8_acq_rel` and
  `__aarch64_ldadd8_relax`, which are libgcc helpers. The plan's flags avoid them. Keep that, and say why in the docs.
- **Library calls.** They are plain `bl pthread_*` / `sem_*`. Nothing is inlined. The first stop is
  `recomp: library function sem_init called at ... is not replaced`, as 023 designed.
- **TLS segment.** It is present (`PT_TLS memsz 0x70, align 8`). It includes glibc's own TLS, which no translated
  code touches. The program code reads TP with `mrs; add #:tprel_hi12; add #:tprel_lo12_nc` (local-exec). errno
  goes through `__errno_location`, not through TP.
- **Big-endian lane.** It needs no `-pthread`. glibc 2.39 has pthread in `libc.a`. A static `powerpc64` threaded
  program runs under `qemu-ppc64` 8.2.2 in 0.16 s. It had 4 threads × 100,000 16-bit fetch-adds, 8-bit CAS loops and
  64-bit fetch-adds, and every total was right (`6784 128 1200000`). So QEMU threads and PowerPC's own sub-word
  atomics work.
- **Host lane.** It needs no `-pthread` either: Ubuntu 24.04, glibc 2.39, pthread in libc. But see finding 5.

## Findings

### 1. major: checks.sh §4 runs no test
`.pipeline/031-threads/checks.sh` §4 calls `bash tools/host-lane.sh xlat_cthreads xlat_cthreads_lse` from the repo
root. `host-lane.sh` treats each argument as a path (`[ -d "$t" ]`). It prints `FAIL xlat_cthreads (missing)`, and
the repeat check fails every time, even on a correct implementation.

**Fix:** pass `tests/host/xlat_cthreads tests/host/xlat_cthreads_lse`.

### 2. major: errno is one word for the whole process (Decision 1 misses it)
`translator/runtime/libc.c:28` has `static uint64_t c_errno_addr`. `rt_start` sets it to the heap's first word
(`libc.c:146`), and `rt_c_errno_location` (`libc.c:582`) returns it to every caller. The plan names several pieces of
state that become per-thread: the dispatch loop, nested runs, the heap, stdio, static buffers and `rand`. errno is
not in that list.

**Failing scenario:** two threads call `strtol` and `malloc`. One thread sees the other's `ERANGE` or `ENOMEM`.
This is the C library's per-thread contract, and the wrappers break it.

**Fix:** give each thread its own errno word, for example in `guest_cpu` with a guest address in the thread's stack
area or TLS block. Make `__errno_location` return it. Add a check to `cthreads.c`: a thread that sets errno does not
change main's errno.

### 3. major: plain guest loads can be hoisted out of spin loops
The plan maps `LDAR`/`STLR`, the exclusives and `DMB` to host atomics and fences. Plain `LDR`/`STR` stay as
`g_ld*m`/`g_st*m` (`guest.h`): `memcpy` through a non-volatile pointer, inside a chunk whose registers are C locals
(028). GCC emits plain `LDR` for `volatile` objects and for `__atomic_load_n(..., __ATOMIC_RELAXED)`. My experiment's
`while (!flag);` on a `volatile int` was an `ldr`/`cbz` loop.

**Failing scenario:** in translated C, that loop has no call and no store. The host compiler is free to hoist the
load out of the loop (LICM), so the program never terminates. Relaxed flags and `volatile` flags are common in game
code. None of Decision 7's tests contains such a loop, so the lanes would not catch it.

**Fix:**
- Add a relaxed-atomic or `volatile` spin-wait between two threads to `cthreads.c`.
- Make plain guest loads impossible to hoist. Two options:
  - A compiler barrier (`__asm__ __volatile__("" ::: "memory")`) at backward-branch targets / loop heads inside
    chunks. This is cheap and keeps 028's speed.
  - Relaxed `__atomic` accesses for aligned loads. This costs more.
- Do it only in programs that use threads, so 028's expansion figure for Breakout is unchanged.
- Document it under the limits.

### 4. major: runtime.c is also built for the PS3, and no lane in 031 builds it
`apps/breakout/Makefile` (lines 10, 49–55, 75) builds `guest.c`, which includes `runtime.c`, with `ppu-gcc`. So
everything the plan adds to `runtime.c` / `libc.c` / the new `thread.c` is compiled into 026's PS3 game.

The ticket's lanes are host, big-endian and switch-host. None of them compiles with `ppu-gcc`.
`/opt/ps3dev/ppu/include/pthread.h` and `semaphore.h` exist in `ps3dev-opt`. Whether PSL1GHT's newlib provides
`pthread_mutexattr_settype`, `sem_*`, `nanosleep` and a link without extra libraries is unverified. Changes to the
shared load and store helpers (finding 3) would also change the PS3's hot path.

**Fix:**
- Compile the thread layer only for programs that need it. For example, recomp emits `#define RT_THREADS 1` (or a
  thread table) only when the program calls `pthread_create`, and `runtime.c` includes `thread.c` only then. A
  build of Breakout then compiles exactly what it does today.
- Also, or instead: add a build-only check to checks.sh (`make` of `apps/breakout` with `ppu-gcc`, no RPCS3, about
  6 s). That is light enough for D19.

### 5. minor: `-std=c11` hides the POSIX declarations the runtime will need
`guest.h` refuses anything but strict ISO C (`#error` without `__STRICT_ANSI__`). Under `-std=c11`, glibc's headers
declare no `pthread_mutexattr_settype` or `PTHREAD_MUTEX_RECURSIVE`, and no `nanosleep` or `clock_gettime`.
Confirmed: `gcc -std=c11 -Werror` gives `implicit declaration of function 'pthread_mutexattr_settype'`.

**Fix:** put `#define _XOPEN_SOURCE 700` (or `_POSIX_C_SOURCE 200809L`) at the very top of `runtime.c`, before
`#include "guest.h"`, which pulls in `<stdint.h>` / `<string.h>` and so fixes the feature macros. Or keep every
POSIX call in `thread.c` and compile that file separately, if the lanes allow it (today they compile one main.c
include chain).

### 6. minor: the TLS details the plan leaves implicit
- **Where TP sits.** The linker's local-exec offsets are `align_up(16, p_align) + offset`. TP itself must be aligned
  to `max(16, p_align)`, or `__thread` objects with larger alignment end up misaligned. Allocate the block from the
  guest heap, because guest code addresses it.
- **.tdata and .tbss.** recomp must emit PT_TLS's image address, filesz, memsz and align. The `.tdata` bytes must
  survive 023's data writer (PT_TLS is flagged `R`). `.tbss` must be zeroed only in each thread's block, never at
  its link address, which overlaps the next sections.
- **Tests.** Give `cthreads.c` one `__thread` variable with a non-zero initialiser (`.tdata`) and one without
  (`.tbss`). Read both in the threads before writing them.

### 7. minor: keying guest objects by address leaves stale host objects
A `pthread_mutex_t` in heap or stack memory that is freed without `destroy` keeps its host mutex. Its type
(recursive or normal) and state can be stale when the address is reused. Also,
`PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP` is not zero: glibc sets `__kind` at offset 16. So "zero-initialised statics
work" covers only the normal type.

**Fix:** on first use, read `__kind` from guest memory. Remove the mapping on `destroy`. Document the reuse limit.
Optionally store a magic and an index in the guest object. Guard map creation with a lock, because two threads may
make the first use together.

### 8. minor: `pthread_cond_timedwait` needs a time source the plan does not list
The guest builds its absolute deadline with `clock_gettime`, which is not in the wrapper list.

**Fix:** either drop `timedwait` (the tests don't need it) or add `clock_gettime`/`time` and document that they read
the wall clock, which no test output may depend on.

### 9. minor: two lines of Decision 1 and Decision 2 contradict the rest of the plan
- **Stacks.** Decision 1 says thread stacks come from "a stack area reserved in the arena" and that "the arena
  layout stays". It cannot be both. Take them from the 32 MiB guest heap (locked allocator), which leaves 023's
  layout and every existing output alone. Say what happens when the heap is full: `pthread_create` returns `EAGAIN`.
- **The wrapper list.** Decision 2 lists about 45 symbols, but also says "the exact list is what the tests and survey
  need". Make the survey the authority. Implement only those symbols, plus the trivial ones (`self`, `equal`,
  `destroy`). That keeps the round small.

### 10. minor: say what neither lane can show about memory ordering
Both lanes run on x86 hosts: `qemu-ppc64` on an x86 host is effectively TSO. A missing fence in the PowerPC mapping
would pass both lanes and fail only on a real Cell PPU.

**Fix:** document the mapping in `docs/translator.md`:

| Guest | Host |
|---|---|
| `DMB ISH` | seq_cst fence |
| `DMB ISHLD` | acquire fence |
| `DMB ISHST` | release fence (or seq_cst) |
| `LDAR` | acquire load |
| `STLR` | release store |
| `LDAXR` / `STLXR` | acquire / release CAS |
| LSE forms | the memory order of their A/L variant |

Leave the PS3 check to the backend ticket.

### Nits
- **Big-endian exclusives.** Record the raw guest bytes at `LDXR`, not the swapped value. `STXR` then does
  `CAS(raw_old, swap(new))`. `CAS`/`SWP` need no loop on either byte order. Only `LDADD`/`LDCLR`/`LDEOR`/`LDSET`
  need a CAS loop on a big-endian host. On x86 they map straight to `__atomic_fetch_*`. The arena comes from
  `calloc`, which is 16-byte aligned, at a page-aligned guest base. So a naturally aligned guest address is
  naturally aligned on the host. State that.
- **16-byte forms.** If the survey ever finds `LDXP`/`STXP`/`CASP`, do not use host 16-byte atomics. x86 needs
  `-mcx16` or libatomic, and neither lane links `-latomic`. Use a lock.
- **Exiting.** `pthread_exit` called inside a nested run (a qsort comparator or a `pthread_once` routine) must
  unwind the host thread (`longjmp` to the thread's base). `exit` from a non-main thread ends the process. Note both.

## Is the plan too big for one round?
It is borderline, but one round works if finding 9's trim is applied. The survey shows a small instruction scope:
the exclusives (B/H/W/X), `CLREX`, `DMB`, `CAS*`/`LDADD*` and friends, and `MRS`/`MSR TPIDR_EL0`. Most of the work
is in the runtime: per-thread state, locking and the wrappers. If the implementer's survey or first lane run grows
beyond that, split it:

- **031a:** atomics + `TPIDR_EL0`/TLS + per-thread runtime state + `pthread_create`/`join`/`mutex`, with the
  `cthreads` atomic, mutex and TLS parts.
- **031b:** condition variables, semaphores, `once`, keys, sleep, plus the producer/consumer and hand-off tests.

## Verdict
PLAN_CHANGES. Fix findings 1 to 4: the checks path, per-thread errno, the hoisting hazard with its test, and keeping
the PS3 build safe. The minors can be handled in the plan text.
