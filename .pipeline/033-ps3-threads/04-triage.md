---
round: 1
decision: fix
---
# 033 triage, round 1

Review: `03-review.md`, CHANGES_REQUESTED (1 major, 2 minor, 2 nits). Targeted ps3-emulator, big-endian and host runs
pass.

| Finding | Decision | Note |
|---|---|---|
| Deviation: `__lv2ppu__` instead of `__PPU__` | Accept | The big-endian lane's gcc defines `__PPU__` too. The plan's criterion is amended. |
| Deviation: `noreturn` redeclaration of `longjmp` | Accept | It adds information and weakens no check. |
| Major: PS3-only `-Wclobbered` pragma over all of `pthread.c` (`runtime.c:858-865`) | Accept | It weakens a check. The scope is widened by one declaration in `pthread.c`. |
| Minor: a rebind after a broadcast, while woken threads still count as waiters, is fatal (`thread_ps3.c:181-202`) | Accept, docs | It goes into the documented limits. |
| Minor: the 32-entry pending mutex list can fill (`thread_ps3.c:100-125`) | Accept, docs | The plan accepted a fatal full list, so this is documented. |
| Nit: the `longjmp` redeclaration lives in `thread_ps3.c` | Reject | `thread_ps3.c` is the only PS3-specific file. A comment there says why. |
| Nit: `runtime.c:9` is about 160 characters | Accept | Wrap it at 120. |

## Fix plan (round 2)
1. In `translator/runtime/pthread.c:366`, declare `c_thread *const volatile self = c_self();`, with a one-line
   comment on why. Change nothing else in `pthread.c`.
2. In `translator/runtime/runtime.c`, remove the `-Wclobbered` pragma (and its push and pop) and wrap line 9.
3. In `docs/translator.md`, "On the PS3 (033)", add the two limits: a rebind while woken waiters still hold the
   count, and a full pending list (32 mutexes destroyed while their condition variables live). Drop any mention of
   the pragma.
4. Check that the `longjmp` redeclaration in `thread_ps3.c` has a comment saying it serves `pthread.c`'s `-Werror`
   build.
5. Run `checks.sh` once. Its scope now allows `translator/runtime/pthread.c`. Host and big-endian outputs must stay
   unchanged.
