---
verdict: CHANGES_REQUESTED
round: 1
---
# Code review

Reviewed: `git diff 92c5b5e -- . ':(exclude).pipeline'` (docs/rpcs3.md, docs/translator.md, translator/runtime/runtime.c,
translator/runtime/thread.h) and the untracked files (translator/runtime/thread_ps3.c, tests/ps3-emulator/xlat_cthreads*/
and `.expected`, tests/translator/sb-build.sh). checks.sh was not rerun (the implementer's run 2 passed, 442 s); only the
targeted commands below, one at a time, in the lanes container.

## Lanes run again
- ps3-emulator: `PS3_TIMEOUT=180 bash tools/ps3-emulator-lane.sh tests/ps3-emulator/xlat_cthreads tests/ps3-emulator/xlat_cthreads_lse` - `2 passed, 0 failed` (58 s wall).
- big-endian: `bash tools/big-endian-lane.sh tests/big-endian/xlat_cthreads tests/big-endian/xlat_cthreads_lse` - `2 passed, 0 failed`.
- host: `bash tools/host-lane.sh tests/host/xlat_cthreads tests/host/xlat_cthreads_lse` - `2 passed, 0 failed`.
- Compile-only probe (copy of `translator/runtime` and `tests/translator/generated` in /tmp of the container, test's
  flags minus `-Werror`, with `ppu-gcc -c`):
  - pragma lines removed: exactly one warning, `pthread.c:366:13: variable 'self' might be clobbered by 'longjmp' or
    'vfork' [-Wclobbered]`.
  - pragma removed and `self` declared `c_thread *const volatile`: no warning at all.
- Header probe: `sysMutexAttrInitialize` sets PRIO/not recursive/not pshared/not adaptive (FIFO overridden after it);
  `sysCondAttrInitialize` sets `SYS_COND_ATTR_PSHARED` (0x200); newlib's `setjmp.h` declares `longjmp` without
  `noreturn`, as the report says. `git status` after the runs: no build outputs left in the tree.
- Expected files: `cmp` shows both `.expected` files byte-identical to `tests/translator/expected/cthreads.txt` and
  `cthreads_lse.txt`.

## Plan conformance
- Acceptance criteria met: thread.h split (POSIX block unchanged inside `#else`); thread_ps3.c on LV2 only, no
  `pthread.h`/`libpthread`; lazy mutex state word; deferred destroy list; unbound/bind/rebind/gen; trampoline with
  heap block; `_Thread_local`; two ps3-emulator tests with the plan's flags and `-lrt -llv2`; 3 repeats (checks.sh run
  2); SB package built and kept outside the repo; docs. Missed: the "never weaken a check" invariant (M1 below).
- Out-of-scope changes: none in files; the `-Wclobbered` pragma in runtime.c is a behavioural change to how
  pthread.c is checked (M1).
- Owner's checks: the SB package run on a real PS3 is optional and does not block; the result is empty, which keeps the
  ticket In review but does not change this verdict.

## Decisions on the report's deviations
1. **`__lv2ppu__` instead of `__PPU__`: accepted.** The plan's `__PPU__` (from plan-review nit n1, my mistake) is
   wrong: the big-endian lane's `powerpc64-linux-gnu-gcc -mcpu=cell` defines it too, so the Linux build took the LV2
   path and checks.sh run 1 failed. `__lv2ppu__` is PSL1GHT-specific, and the big-endian and host lanes pass again with
   it (rerun above). The plan's criterion text should be amended at close to say `__lv2ppu__`.
2. **`noreturn` redeclaration of `longjmp`: accepted.** It is true (longjmp never returns), compatible with newlib's
   prototype (GCC merges the attribute), adds information rather than removing a check, and a future conflicting
   declaration would fail loudly. Nit N2 on where it lives.
3. **`#pragma GCC diagnostic ignored "-Wclobbered"` around `#include "pthread.c"`: not accepted (M1).** The warning
   *is* a false positive in C11 terms: `self` (line 366) is set before `setjmp` (line 383) and never changed after it,
   so 7.13.2.1 keeps its value, and newlib's ppu `setjmp` saves the non-volatile GPRs that hold it. GCC warns because
   the inlined `c_self()` (`t ? t : &c_main_thread`) gives the pseudo two sets. So there is no setjmp bug today. But
   the fix as made weakens a check, which AGENTS.md forbids: see M1.

## Findings

### [major] `-Wclobbered` turned off for all of pthread.c on the only compiler that reports it
- Where: `translator/runtime/runtime.c:858-865` (pragma push/ignored/pop around `#include "pthread.c"`); the warning's
  source is `translator/runtime/pthread.c:366`.
- Failing scenario: the pragma covers the whole 660-line pthread.c, including `c_thread_main`'s two `setjmp` sites
  (`pthread.c:252`, `:256`) and any future code there, and ppu-gcc 13 is the only compiler in the lanes that emits this
  warning (the hosts' GCC and the big-endian GCC do not). A later change that, say, updates a local in
  `rt_c_pthread_once` or `c_thread_main` between `setjmp` and a guest `pthread_exit` (a real clobber: the value after
  longjmp is indeterminate) builds silently with `-Werror` on the PS3, and no lane catches it because no test runs
  `pthread_exit` inside a `pthread_once` routine. That is "weakening a failing check" (AGENTS.md, Invariants), and the
  root fix is one line and verified: with `c_thread *const volatile self = c_self();` at `pthread.c:366` and no
  pragma, ppu-gcc reports nothing (probe above). (Re-reading `c_self()` inside the `if (setjmp(...))` branch also works,
  since the current pointer is per-thread.)
- Suggested fix: drop the pragma; make the one-line change in `pthread.c:366`. The plan's non-goals exclude changes
  to "pthread.c's wrappers", so the main session should amend the plan's scope for this single declaration (no
  behaviour change; the host and big-endian builds then compile a one-word-different pthread.c, which the
  "byte-identical POSIX path" criterion, about thread.h, does not forbid). Update the docs bullet ("ppu-gcc 13 needs two
  allowances", docs/translator.md) accordingly.

### [minor] A legal rebind right after a broadcast stops the program, because `waiters` still counts woken threads
- Where: `translator/runtime/thread_ps3.c:181-183` (rebind check) with `:200-202` (decrement after `sysCondWait`
  returns).
- Failing scenario: thread A holds `m1` and waits on `c`; thread B locks `m1`, broadcasts `c`, and keeps `m1` locked;
  thread C, holding `m2`, then waits on `c`. POSIX ends the cond/mutex binding once the last blocked thread is
  unblocked (A is unblocked by the broadcast; it only waits to re-take `m1`), so C's wait is defined behaviour. Here A
  has not decremented `waiters` yet (it is inside `sysCondWait` re-taking `m1`), so `rt_th_bind` calls `rt_th_stop`:
  exit 3 with "waited on with a second mutex while threads wait with the first". No lane test does this, and the
  outcome is a clean stop rather than corruption, hence minor.
- Suggested fix: at least document it in docs/translator.md's "On the PS3 (033)" bullet and the code comment as "while
  threads wait or are still returning from a wait with the first", so it is a known limit rather than a silent
  divergence from POSIX. (A real fix would need LV2 to accept the destroy of a cond whose signalled waiters are still
  re-taking the mutex, which is not proven; not worth it in this ticket.)

### [minor] The pending list only drains when the bound condition variable is destroyed or rebound
- Where: `translator/runtime/thread_ps3.c:121-125` (push), `:100-114` (drain only from `rt_th_drop`).
- Failing scenario: a guest that, 33 times, creates a heap object holding a mutex and a cond, waits on it once, then
  calls `pthread_mutex_destroy` and frees the object without `pthread_cond_destroy` (common in C code that treats cond
  destroy as a no-op, and harmless on glibc) fills the 32-entry list and stops with exit 3 on the PS3, while the same
  program passes on the host and big-endian lanes. The plan accepted "a full list is fatal", so this is not a
  conformance miss, but the docs only say "a full list stops the program" without saying what fills it.
- Suggested fix: docs/translator.md: add "it fills when a program destroys mutexes whose condition variables it never
  destroys or reuses" to the deferred-destroy bullet (and, if cheap, list it under the limits 031 documented).

### [nit] `noreturn` redeclaration lives in thread_ps3.c but serves pthread.c
- Where: `translator/runtime/thread_ps3.c:21-23`.
- Failing scenario: none today. If thread_ps3.c's include order in runtime.c changes, or pthread.c is built with another
  backend on a newlib target, the attribute disappears and `rt_c_pthread_exit` fails `-Werror` with a confusing
  message.
- Suggested fix: optional: put it next to `#include "pthread.c"` in runtime.c under the same `__lv2ppu__` guard, or keep
  it and leave the comment as is.

### [nit] Over-long comment line
- Where: `translator/runtime/runtime.c:9` (about 160 characters; the rest of the file wraps at 120).
- Failing scenario: none (style); reflow the comment.

## Checked and found sound (no finding)
- Lazy mutex: CAS 0->1 acquire, id written, release store of 2; losers spin with `sysThreadYield` at equal priority
  (`rt_th_start` copies the caller's priority). `rt_th_admin` uses the same path; lock order is always
  `c_thr_lock`/wait mutex -> `rt_th_admin`, never the reverse, so no deadlock.
- Cond binding: id/mutex stored relaxed before a seq_cst store of `bound`, read after an acquire/seq_cst load of
  `bound`; a rebind needs a different held mutex, so the unlocked fast path in `rt_th_wait` only races in POSIX-undefined
  use. `gen` is bumped before `bound = 0` and `sysCondDestroy`, so a signal that gets ESRCH sees the new gen; an LV2 id
  reused for the new cond only gives a harmless wake. CELL codes 0x80010005 (ESRCH) and 0x80010009 (EPERM) are right.
- Deferred destroy: a pending LV2 mutex is never destroyed while bound, so its id cannot be reused under a cond that
  records it; `c_obj_free`'s sem order (mutex then cond) drains through `rt_th_drop`; the report's instrumented run shows
  the path taken twice.
- Trampoline: the heap block is copied then freed; `pthread_exit`'s longjmp stays on the same host stack and returns
  into the trampoline, which calls `sysThreadExit(0)`; `c_thread` (with its `jmp_buf`) is heap memory freed by join.
- `_Thread_local` current pointer: the per-thread errno and `pthread_self` checks in `cthreads` ("worker n: ..." lines)
  pass in RPCS3.
- No personal data, no third-party files added (PSL1GHT's `libpthread` is not linked), no build outputs in the tree.
