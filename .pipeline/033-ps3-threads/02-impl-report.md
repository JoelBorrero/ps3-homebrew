---
status: awaiting-owner
round: 1
---
# Implementation report

## Done (map to acceptance criteria)
- [x] `thread.h` chooses its platform by `__lv2ppu__` (not `__PPU__`: see Deviations): the POSIX block (`#include <pthread.h>`, the typedefs and
      initialisers) is unchanged inside `#else`; the PS3 block has `rt_th_mutex` (state word + LV2 id), `rt_th_cond`
      (bound, gen, waiters, LV2 id, bound LV2 mutex id), `rt_th_thread` = `sys_ppu_thread_t` and the two
      initialisers. `runtime.c` includes `thread_ps3.c` instead of `thread.c` on `__lv2ppu__`. `_XOPEN_SOURCE` did not
      need to become host-only (the PS3 build compiles with it). The only other text changes in the two files are
      comments (thread.h's head comment no longer says "a later ticket"), plus the `-Wclobbered` pragma (see
      Deviations).
- [x] `translator/runtime/thread_ps3.c`: every `thread.h` function on LV2 calls; no `pthread.h`, no `libpthread`.
  - attributes from `sysMutexAttrInitialize` / `sysCondAttrInitialize` (0x200 not shared), FIFO, not recursive.
  - `RT_TH_MUTEX_INIT` created on first use: state 0/1/2, CAS 0→1 (acquire), release store of 2 after the id,
    losers `sysThreadYield` until they read 2; new threads at `sysThreadGetPriority` of the creator.
  - deferred mutex destroy: `sysMutexDestroy` returning `EPERM` (0x80010009) puts the id on a 32-entry pending list
    under its own lock (`rt_th_admin`, itself a lazily created LV2 mutex); a full list stops with exit 3. After every
    `sysCondDestroy` (destroy or rebind) the bound mutex id is retried if pending, and removed when LV2 accepts it.
    An instrumented one-off run in RPCS3 (a copy in the container, not in the repo) showed the path taken twice in
    `cthreads` (`sem_destroy` of `ping` and `pong`): deferred, then destroyed by the condition variable's destroy.
  - condition variables: unbound until the first wait, which binds to that wait's LV2 mutex id; signal/broadcast on
    unbound do nothing; rebind with no waiters destroys and re-creates; rebind with waiters stops (exit 3, message);
    waiter count changed under the wait's mutex, read atomically; a generation number changes on every destroy and
    rebind, and `ESRCH` from signal/broadcast with a changed generation is ignored (the plan says "the id changed";
    a generation also covers LV2 reusing the same id, which then cannot give ESRCH anyway).
  - threads: `sysThreadCreate`, `THREAD_JOINABLE`, 256 KiB, caller's priority, trampoline with a heap block it frees,
    then `sysThreadExit(0)`; join `sysThreadJoin`; yield `sysThreadYield`.
  - current-thread pointer: `static _Thread_local void *`. Both lane tests pass, so per-thread errno and
    `pthread_self` work through it.
  - every LV2 error goes through `rt_th_fail` (message with the hex code, exit 3), except `sysThreadCreate`, which
    `rt_th_start` reports as -1 (freeing the block). The instrumented run also showed stderr in RPCS3's TTY (n5).
- [x] `tests/ps3-emulator/xlat_cthreads/` and `xlat_cthreads_lse/` (`Makefile`, `source/main.c`): define
      `RT_THREADS`, `#include "runtime.c"` and `#include "cthreads.c"` / `"cthreads_lse.c"` (quoted; the Makefile puts
      `$(PS3_REPO)/translator/runtime` and the generated folder on the include path), flags
      `-std=c11 -O2 -Wall -Wextra -Werror -mcpu=cell -fasm`, `LIBS := -lrt -llv2`, no main wrapper. The `.expected`
      files are copies of `tests/translator/expected/cthreads.txt` and `cthreads_lse.txt`. Both pass.
- [x] Three passing runs in a row in the ps3-emulator lane (checks.sh, below).
- [x] Owner-only package: `make pkg CTHREADS_SB_REPORT=1` in a copy of `xlat_cthreads` runs the new
      `tests/translator/sb-build.sh <build/gen>` (libsrc/cthreads.c with `-DCTHREADS_SB_REPORT` and regenerate.sh's
      `CFLAGS_LIBC` + `CFLAGS_THREADS`, linked with a map, `recomp.py --map`), builds with `-DXLAT_CTHREADS_FILE`,
      whose constructor opens `/dev_hdd0/tmp/xlat_cthreads.txt` and sets `rt_out_hook` to copy every guest stdout
      write there. `TITLE`, `APPID` (HBKR00033) and `CONTENTID` are set. `regenerate.sh` is unchanged (it does not
      share the script; sb-build.sh repeats its two flag strings, with a comment to keep them in step).
      A trial run of the SB `.self` in RPCS3 (outside the repo) printed QEMU's lines plus
      `store buffering: forbidden outcomes 0`, and the same text appeared in the run's `dev_hdd0/tmp/xlat_cthreads.txt`.
- [x] Host, big-endian and switch-host lanes, `apps/breakout` with ppu-gcc: in checks.sh (below).
- [x] `docs/translator.md`: "On the PS3 (033)" at the end of "Threads (031)", plus two sentences of 031's text that
      said the backend was a later ticket. `docs/rpcs3.md`: there is no test list; one sentence next to the
      "sysProcessExit(0)" rule says the translated threaded tests end with `exit()`.

## Deviations from plan (and why)
- **Platform macro `__lv2ppu__`, not `__PPU__`.** The plan (from review nit n1) says `__PPU__`. The first checks.sh
  run failed the big-endian lane on `xlat_cthreads` and `xlat_cthreads_lse`: the big-endian lane's
  `powerpc64-linux-gnu-gcc -mcpu=cell` also defines `__PPU__` (GCC defines it for any Cell target), so the Linux
  build took the LV2 path. `-dM -E` in the lanes container: `powerpc64-linux-gnu-gcc -mcpu=cell` defines only
  `__PPU__`; `ppu-gcc -mcpu=cell` defines `__PPU__` and `__lv2ppu__`. With `__lv2ppu__` the two big-endian tests pass
  and the second checks.sh run passed. The head comment of thread.h and the docs say why.
- Two ppu-gcc-only build fixes outside `thread_ps3.c`'s own logic, needed because `pthread.c` is out of scope and
  the first build with `-Werror` failed on it:
  - `rt_c_pthread_exit` ("'noreturn' function does return"): newlib declares `longjmp` without `noreturn`.
    `thread_ps3.c` (included before `pthread.c`) redeclares `void longjmp(jmp_buf, int) __attribute__((noreturn));`,
    which GCC merges into newlib's declaration. No behaviour change.
  - `rt_c_pthread_once`: "variable 'self' might be clobbered by 'longjmp'" (`-Wclobbered`, part of `-Wextra`).
    `self` is assigned once before `setjmp` and never changed, so C11 7.13.2.1 keeps its value: a false positive.
    `runtime.c` wraps `#include "pthread.c"` in `#pragma GCC diagnostic push / ignored "-Wclobbered" / pop`, on
    `__lv2ppu__` only; the hosts' and big-endian builds are unchanged. This turns off one warning in one file on one platform; the
    reviewer should judge whether it counts as weakening a check. The alternative, `volatile` or moving `self` in
    `pthread.c`, is outside this plan's scope.
- Condition-variable ESRCH test uses a generation counter rather than comparing ids (see above). Stricter, same
  outcome.
- The lse test's `APPID` is `HBKR0033L` (it never builds a package; ppu_rules needs a value).

## Lanes run
All in the lanes container (`ps3-homebrew-lanes`, `ps3dev-opt` at /opt, devkitPro's volume), one job at a time.
- ps3-emulator, iteration: `PS3_TIMEOUT=180 bash tools/ps3-emulator-lane.sh tests/ps3-emulator/xlat_cthreads` -
  PASS (28 s wall for the whole container run); same for `xlat_cthreads_lse` - PASS (27 s).
- ps3-emulator, instrumented copy of `xlat_cthreads` (container copy only, debug prints on the pending list) - the
  expected FAIL (output) with only the 4 debug lines added: deferred/destroyed twice. Used as evidence for B1, not a
  lane result.
- SB `.self` trial in RPCS3 (`tools/rpcs3-run.sh`, 180 s timeout, outside the repo) - `rpcs3: ok`, forbidden
  outcomes 0, file copy present (29 s).
- big-endian, after the macro fix: `bash tools/big-endian-lane.sh tests/big-endian/xlat_cthreads tests/big-endian/xlat_cthreads_lse` -
  `big-endian lane: 2 passed, 0 failed`.
- checks.sh, run 1 (`PRIVATE_WORDS=/scratch/private-words.txt SB_PKG_OUT=/scratch/impl033 bash .pipeline/033-ps3-threads/checks.sh`) -
  CHECKS FAILED, 436 s: the big-endian lane failed `xlat_cthreads` and `xlat_cthreads_lse` (the `__PPU__` problem
  above), and "no folder to keep the SB package in": `/scratch/impl033` did not exist yet (checks.sh needs the
  folder to exist; my mistake, not a checks.sh bug). Host, switch-host, the 3 ps3-emulator runs (57, 57, 58 s),
  breakout, regenerate, personal-data and scope checks all passed in that run. The run was repeated once because a
  code fix was needed; I did not use checks.sh to iterate.
- checks.sh, run 2 (same command, after `mkdir` of the output folder and the macro fix) - **ALL CHECKS PASSED**,
  442 s. ps3-emulator runs (each = both tests, `PS3_TIMEOUT=180`): run 1 59 s, run 2 57 s, run 3 58 s.
  `SB package: /scratch/impl033/sb033/xlat_cthreads.pkg`, which on the owner's Mac is
  `/private/tmp/claude-501/s/537476007550/scratchpad/impl033/sb033/xlat_cthreads.pkg` (166,704 bytes; a scratch
  folder that a reboot can clear: copy it somewhere durable before installing).

## Known gaps / doubts
- `CELL_EPERM` (0x80010009) and `CELL_ESRCH` (0x80010005) are written as constants in `thread_ps3.c`; PSL1GHT has no
  header for them. The EPERM value is confirmed by the instrumented run (the deferred path was taken, and any other
  code would have stopped the program). The ESRCH path (an unlocked signal racing a rebind) is not exercised by any
  test.
- A rebind of a condition variable while another thread concurrently starts a wait with a *different* mutex (both
  holding different mutexes) can still fail with exit 3: POSIX calls that undefined, and the plan accepts it.
- RPCS3 is HLE and emulates 2 PPU hardware threads; a pass here is not a proof for Cell's memory ordering. RPCS3's
  forbidden-outcome count was 0 in the one SB trial; the real PS3 run is the owner's check.
- The `-Wclobbered` pragma (see Deviations).

## Round 2
Fix plan: `04-triage.md`, "Fix plan (round 2)". All 5 steps applied, nothing else changed.
1. `translator/runtime/pthread.c:366`: `c_thread *const volatile self = c_self();` with a one-line comment (volatile:
   kept across setjmp/longjmp, no -Wclobbered). No other change in `pthread.c`.
2. `translator/runtime/runtime.c`: the `-Wclobbered` pragma, its push/pop and its comment are removed;
   `#include "pthread.c"` is back to its 031 form. The head comment is re-wrapped to 120 columns. (Three longer lines
   at 64, 747 and 748 were already there at `base_sha` and are untouched.)
3. `docs/translator.md`, "On the PS3 (033)": the pragma sentence is replaced by the `volatile` one, and a "Limits on
   the PS3" bullet lists (a) a rebind while threads still wait or are still returning from a wait with the first
   mutex (woken by a broadcast but still counted) stops the program, though POSIX allows it, and (b) the 32-entry
   pending list fills when a program destroys mutexes whose condition variables it never destroys or reuses; the
   33rd stops the program.
4. `thread_ps3.c`: the `longjmp` comment now says it is there for `pthread.c`'s `-Werror` build on the PS3, and why
   it lives in this file.
5. A ppu-gcc build of `xlat_cthreads` without the pragma (`-Wall -Wextra -Werror`) gave no warning. Then checks.sh,
   once (`PRIVATE_WORDS=/scratch/private-words.txt SB_PKG_OUT=/scratch/impl033 bash .pipeline/033-ps3-threads/checks.sh`):
   **ALL CHECKS PASSED**, 449 s. ps3-emulator runs (both tests each, `PS3_TIMEOUT=180`): 59 s, 58 s, 58 s. Host,
   big-endian (with `xlat_cthreads` and `xlat_cthreads_lse`), switch-host, regenerate (committed test files
   unchanged), breakout, scope and personal-data checks all passed.
   SB package, rebuilt: `/scratch/impl033/sb033/xlat_cthreads.pkg`, on the owner's Mac
   `/private/tmp/claude-501/s/537476007550/scratchpad/impl033/sb033/xlat_cthreads.pkg` (166,704 bytes, replaces
   round 1's file).
- The round-1 deviation about the pragma no longer applies.

## Owner's checklist and results
1. When a PS3 is at hand (optional; it does not block closing this ticket): install the `xlat_cthreads.pkg` the
   report names (`/private/tmp/claude-501/s/537476007550/scratchpad/impl033/sb033/xlat_cthreads.pkg` on the owner's Mac). Run it and read the TTY or the screen (on a real PS3: the file
   `/dev_hdd0/tmp/xlat_cthreads.txt`, with a file manager or FTP). The test ends with "store buffering: 2000 rounds"
   and a violation count ("store buffering: forbidden outcomes <n>"), which must be 0. A non-zero count means the
   seq_cst mapping is not enough on Cell, and it goes to the backlog.
   Result:
   Log or screenshot:
