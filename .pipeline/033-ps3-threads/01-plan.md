---
status: approved
ticket: 033
base_sha: 92c5b5e
lanes: host, big-endian, ps3-emulator
round: 2
---
# 033: PS3 thread backend

## Goal
Translated threaded C programs run on the PS3. Today `translator/runtime/thread.c` implements the thread layer
(`thread.h`) with POSIX threads, so a threaded program builds only on the hosts. This ticket adds a second
implementation on PSL1GHT's own LV2 calls (`sysThread*`, `sysMutex*`, `sysCond*`). 031's `cthreads` and
`cthreads_lse` programs then run in RPCS3 headless and print exactly QEMU's output. This is the second of the two
threads tickets (D21).

## Non-goals
- libnx's thread calls (`threadCreate`, `svc*`, TLS for `--nx-map` programs): later, with SDL2.
- PSL1GHT's `libpthread.a` (Pthreads-embedded, LGPL). It is not used: linking it statically into our programs brings
  licence duties, and thread.h needs only five small things.
- Any change to `recomp.py`, `pthread.c`'s wrappers (round 2 allows one `volatile` declaration, see `04-triage.md`), guest memory orders or the generated C.
- Proving the memory ordering on a real PS3. A package is built for that (see "Checks for the owner"), and the run
  waits until the owner has a PS3.
- `pthread_cond_timedwait`, priorities, the limits 031 documented.

## Acceptance criteria (testable)
- [ ] `thread.h` chooses its platform by `__lv2ppu__` (only PSL1GHT's ppu-gcc defines it; the big-endian lane's gcc defines `__PPU__` too): the POSIX types and
      `thread.c` on the hosts, unchanged; on the PS3 new types and a new `thread_ps3.c`, included from the same place
      in `runtime.c`. The host and big-endian builds compile the same source as at `base_sha` (the POSIX path is
      byte-identical in `git diff`, apart from the `#if`).
- [ ] `thread_ps3.c` implements every `thread.h` function on LV2 calls, with no `pthread.h` and no `libpthread`:
  - attributes start from `sysMutexAttrInitialize`/`sysCondAttrInitialize` (PSL1GHT's "not shared" value is
    0x200, named `..._PSHARED`; 0 is EINVAL in RPCS3); mutexes are not recursive, FIFO protocol.
  - mutexes: `sysMutexCreate`; `RT_TH_MUTEX_INIT` is a static value created on first use, made safe by an atomic
    state word (0 not created, 1 creating, 2 ready; acquire loads, release store of 2), where losers call
    `sysThreadYield` until ready. All threads run at the creating thread's priority (`sysThreadGetPriority`), so
    the spin cannot starve the creator.
  - destroying a mutex that LV2 condition variables are still bound to (LV2 returns EPERM; `c_obj_free` destroys a
    semaphore's mutex before its condition variable, so `sem_destroy` hits it): the LV2 mutex id goes on a small
    pending list (its own lock). Whenever a condition variable is destroyed or rebound, after `sysCondDestroy` the
    mutex it was bound to is destroyed if it is on that list and no other bound variable remains. `cthreads`'
    `sem_destroy` path must pass; a full list is fatal (exit 3).
  - condition variables: LV2 binds a condition variable to one mutex when it is created. So `RT_TH_COND_INIT` and
    `rt_th_cond_init` give an unbound value, and the first `rt_th_wait` creates it bound to that wait's mutex. A
    condition variable records the LV2 mutex id it is bound to (never the `rt_th_mutex *`, whose memory can be
    reused).
    `rt_th_signal` and `rt_th_broadcast` on an unbound one do nothing (there are no waiters). A wait with another
    mutex, while no thread waits, destroys and re-creates the variable. With waiters it is fatal (exit 3, with a
    message), which is undefined behaviour in POSIX anyway. The waiter count is changed only while the wait's mutex
    is held and read atomically. An ESRCH from a signal or broadcast whose variable was rebound meanwhile (the id
    changed) is not an error: there were no waiters.
  - threads: `sysThreadCreate`, joinable, with a 256 KiB host stack (the guest stack stays in the guest heap, as in
    031), at the caller's priority, through a trampoline that calls `fn(arg)` and then `sysThreadExit(0)`; `fn`
    and `arg` travel in a heap block the trampoline frees; `rt_th_join` is `sysThreadJoin`;
    `rt_th_yield` is `sysThreadYield`.
  - the current-thread pointer: a `_Thread_local` pointer (newlib on this toolchain already keeps per-thread state in
    TLS). The two lane tests prove it per-thread, since every wrapper's errno and `pthread_self` go through it.
  - every LV2 error is fatal through `rt_th_fail` (message and exit 3), as on the hosts, except a failed
    `sysThreadCreate`, which `rt_th_start` reports as -1.
- [ ] Two new ps3-emulator tests, `tests/ps3-emulator/xlat_cthreads` and `xlat_cthreads_lse`. Each is a PSL1GHT
      folder whose Makefile builds one source file that defines `RT_THREADS` and includes `runtime.c` and the
      committed `tests/translator/generated/cthreads.c` (or `cthreads_lse.c`), with `-std=c11 -O2 -Wall -Wextra
      -Werror -mcpu=cell -fasm` (PSL1GHT's syscall headers need `asm` under `-std=c11`, as in `apps/kart`) and
      `LIBS := -lrt -llv2`; no main wrapper (`exit()` from the generated `main` ends an RPCS3 run cleanly). Its `.expected` file is byte-identical to `tests/translator/expected/cthreads.txt` (or
      `cthreads_lse.txt`), the QEMU output. Both pass in `tools/ps3-emulator-lane.sh`.
- [ ] The threaded tests pass 3 times in a row in the ps3-emulator lane, with no output changes.
- [ ] An owner-only package: `make pkg CTHREADS_SB_REPORT=1`, run in a copy of `xlat_cthreads`, builds
      `xlat_cthreads.pkg`. That build does not use the committed generated C. Instead it builds
      `tests/translator/libsrc/cthreads.c` with `-DCTHREADS_SB_REPORT` and the same flags `regenerate.sh` uses for
      `cthreads`, then translates it with `recomp.py --map` into the copy's `build/gen`. A small script, which
      `regenerate.sh` may share, does both steps. The package runs the store-buffering test and prints the
      violation count; this build alone also copies everything the program prints to
      `/dev_hdd0/tmp/xlat_cthreads.txt`, since a real PS3 shows no TTY (the owner reads it with a file manager or
      FTP). The Makefile sets `TITLE`, `APPID` (HBKR00033) and `CONTENTID` for the package. It is built once in the checks and kept outside the repo, never committed. The lane test
      never sets that flag.
- [ ] Host, big-endian and switch-host lanes as at `base_sha`, all passing. `apps/breakout` still builds with ppu-gcc,
      which is the non-threaded PS3 path.
- [ ] `docs/translator.md`, "Threads (031)": a short "On the PS3 (033)" part covering the LV2 mapping, the
      condition-variable binding and deferred mutex destroy, the 256 KiB host stack, and the store-buffering package.
      Also `docs/rpcs3.md` or the lane's test list, if that is where tests are listed.

## Plan review triage
Round 1 (`00-plan-review.md`, PLAN_CHANGES). Accepted: B1 (deferred mutex destroy, conds record the LV2 mutex id),
M1 (`-fasm`), M2 (checks.sh compares the SB build's generated C with the committed one instead of grepping guest
strings), M3 (SB output also to a file), m1 (ESRCH after rebind), m2 (priority, ordering), m3 (`_Thread_local`
instead of the table), m4 (attributes), m5 (scope regex allows subfolders), m6 (grep `pthread.h`/`-lpthread` only),
m7 (SB package must be kept: checks fail without an output folder; package fields), m8 (`PS3_TIMEOUT=180`, run
times in the report), nits (`__PPU__`, trampoline heap block, quoted include path, stderr in TTY checked once).

## Files in scope
- `translator/runtime/thread.h`: platform choice, PS3 types and initialisers.
- `translator/runtime/thread_ps3.c`: new, the LV2 implementation.
- `translator/runtime/runtime.c`: include `thread_ps3.c` instead of `thread.c` on the PS3. Make the
  `_XOPEN_SOURCE` define host-only if needed.
- `tests/ps3-emulator/xlat_cthreads/` and `xlat_cthreads_lse/` (`Makefile`, one `.c` file) and their `.expected` files.
- `tests/translator/sb-build.sh` (or a similar name), and `tests/translator/regenerate.sh` if it shares that script.
- `tests/translator/libsrc/cthreads.c`: only if `CTHREADS_SB_REPORT` needs a build hook. The generated C and the
  expected outputs do not change.
- `docs/translator.md`, `docs/rpcs3.md` (test list only, if there is one).
- `.pipeline/backlog.md`, `.pipeline/summaries/033-ps3-threads.md`, `docs/plan.md` (the main session, at close).

## Steps
1. Read PSL1GHT's `sys/thread.h`, `lv2/thread.h`, `sys/mutex.h` and `sys/cond.h` in `/opt/ps3dev/ppu/include` for
   the exact attribute structs and constants.
2. Split `thread.h` by platform. Write `thread_ps3.c`. Build `apps/breakout` (non-threaded) to see nothing changed.
3. Add the two lane tests and a main wrapper, if `exit()` from the generated `main` does not end the RPCS3 run
   cleanly. Run them in the lanes container with `bash tools/ps3-emulator-lane.sh tests/ps3-emulator/xlat_cthreads
   tests/ps3-emulator/xlat_cthreads_lse`.
4. Build the `CTHREADS_SB_REPORT` package once and record its path in the report.
5. Docs, then run `.pipeline/033-ps3-threads/checks.sh` once.

## Edge cases
- 8- and 16-bit atomics: Cell has no `lbarx`/`lharx`, so GCC must emulate them with word-sized loops.
  `cthreads_lse` covers byte and halfword `CAS`, `SWP` and `LDADD`, and it must pass in RPCS3.
- Static initialisers race: two threads lock a never-used `RT_TH_MUTEX_INIT` mutex at once, and only one LV2 mutex
  may be created.
- `pthread_exit` unwinds with `longjmp` inside the host thread. The slot must still be freed and `sysThreadExit`
  called.
- The main thread is not created by `rt_th_start`. Its slot is set by `rt_th_set_current`.
- Determinism: the expected output is the same file as QEMU's. Scheduling must not change it (3 repeats).
- Byte order: the runtime already swaps guest memory. The LV2 ids are host values and never enter guest memory.
- RPCS3 runs headless in the lanes container only. Nothing appears on the owner's screen (D19).

## Lanes and checks
`checks.sh` in this folder, run once in the lanes container with `ps3dev-opt` and devkitPro's volume (see 031's
command). It must end with "ALL CHECKS PASSED". It runs:
- host: the full host lane passes with as many tests as at `base_sha`.
- big-endian: the full lane passes, including `xlat_cthreads` and `xlat_cthreads_lse`.
- switch-host: passes, unchanged.
- ps3-emulator: only the two new tests, 3 times (the other ps3-emulator tests do not include the runtime).
- `apps/breakout` builds with ppu-gcc; the SB package builds; personal-data and scope scans.

## Checks for the owner
1. When a PS3 is at hand (optional; it does not block closing this ticket): install the `xlat_cthreads.pkg` the
   report names. Run it and read the TTY or the screen. The test ends with "store buffering: 2000 rounds" and a
   violation count, which must be 0. A non-zero count means the seq_cst mapping is not enough on Cell, and it goes
   to the backlog.
