---
verdict: APPROVE
round: 2
---
# Code review

Round 2 re-review of `git diff 92c5b5e -- . ':(exclude).pipeline'` plus the untracked files, against `04-triage.md`'s
"Fix plan (round 2)" and the "## Round 2" section of `02-impl-report.md`. Changed tracked files: docs/rpcs3.md,
docs/translator.md, translator/runtime/pthread.c (1 line), translator/runtime/runtime.c, translator/runtime/thread.h.
Untracked: translator/runtime/thread_ps3.c, tests/ps3-emulator/xlat_cthreads*/ and `.expected`,
tests/translator/sb-build.sh.

## Lanes run again
In round 2 I ran no lanes and no RPCS3, as the coordinator asked.
- checks.sh, implementer's round-2 run: **ALL CHECKS PASSED**, 449 s. ps3-emulator, 3 runs of both tests, at 59, 58
  and 58 s. Host, big-endian, switch-host, regenerate, breakout, scope and personal-data checks passed.
- My round-1 targeted runs (ps3-emulator, big-endian and host on `xlat_cthreads` and `xlat_cthreads_lse`) passed. My
  round-1 ppu-gcc probe tested exactly the declaration now at `pthread.c:366` (`c_thread *const volatile self`) with no
  pragma: it gave no warning. So I ran no new probe; the implementer's `-Werror` build and checks.sh confirm it.

## Plan conformance
- Acceptance criteria met: all of them, with the `__lv2ppu__` amendment. Plan `round: 2`. The scope is widened in
  04-triage.md to the one declaration in pthread.c.
- Out-of-scope changes: none. pthread.c differs from `base_sha` by that one line only.
- Owner's checks: the optional real-PS3 store-buffering run is still empty. The ticket stays In review for it, which
  does not change this verdict. The rebuilt package is at the path the report gives (166,704 bytes).

## Round-1 findings, rechecked
- **Major, `-Wclobbered` pragma: fixed at the root.** `runtime.c` no longer has any `#pragma GCC diagnostic`. The
  `#include "pthread.c"` block is back to its 031 form, apart from the `__lv2ppu__` choice of backend. `pthread.c:366`
  is `c_thread *const volatile self = c_self();`, with a comment. That is correct C: `self` is only read after
  `setjmp`, so `volatile` costs one reload and changes no behaviour on any host. `-Wclobbered` now stays on for all of
  pthread.c on the PS3. No line in pthread.c or thread_ps3.c is longer than 120 characters.
- **Minor, rebind while woken waiters still count: documented.** docs/translator.md has a "Limits on the PS3, beyond
  031's" bullet, which says POSIX allows the second case.
- **Minor, pending list fills: documented.** The same bullet covers it, with what fills the list and that the hosts go
  on.
- **Nit, where the `longjmp` redeclaration lives: rejected in triage. That is fine.** The comment at
  `thread_ps3.c:21-23` now says it serves pthread.c's `-Werror` build and why it is in this file.
- **Nit, `runtime.c:9` too long: fixed.** The head comment is wrapped at 120.
- The docs bullet that described the pragma now describes the `volatile` declaration instead.

## Findings
None. I found no new defects in the round-2 changes. The round-1 "checked and found sound" items are unchanged: lazy
mutex creation, lock order, the condition-variable binding with its generation counter and ESRCH handling, deferred
destroy, the trampoline and the `pthread_exit` longjmp, `_Thread_local`, the CELL codes, personal data and
third-party rows.
