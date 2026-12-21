---
status: done
base_sha: 92c5b5e
rounds: 2 of 3
---
# 033: PS3 thread backend

**Goal:** translated threaded C programs run on the PS3. This is the second of the two threads tickets (D21).

## What changed
- `translator/runtime/thread_ps3.c` (new) implements `thread.h` on PSL1GHT's LV2 calls, with no pthread library.
  `thread.h` and `runtime.c` choose it with `__lv2ppu__`; the hosts keep `thread.c`, unchanged.
  - Mutexes: `sysMutex*`, with static initialisers created on first use (an atomic state word).
  - Condition variables: `sysCond*`, bound lazily to the first waiting mutex, rebound when nobody waits, with a
    generation counter so an ESRCH after a rebind is harmless.
  - A mutex destroyed while a condition variable is still bound to it (LV2 returns EPERM, as in `sem_destroy`) goes
    on a pending list and is freed when that condition variable goes.
  - Threads: `sysThreadCreate` with a 256 KiB host stack, at the caller's priority, through a trampoline.
  - The current-thread pointer is `_Thread_local`.
- `pthread.c:366`: one `volatile` declaration, so ppu-gcc's `-Wclobbered` stays on (round 2).
- Tests: `tests/ps3-emulator/xlat_cthreads` and `xlat_cthreads_lse`. Their expected output is QEMU's, byte for byte.
- `tests/translator/sb-build.sh` builds the store-buffering report version of `cthreads` and translates it, for an
  owner-only package that also writes its output to `/dev_hdd0/tmp/xlat_cthreads.txt`.
- Docs: `docs/translator.md`, "On the PS3 (033)", with the mapping and the limits; `docs/rpcs3.md`.

## Decisions
- D22: the PS3 thread backend becomes 033 and starts now. The SDL2 proposals move to 034+, and 029 and 032 stay
  proposals.
- PSL1GHT's `libpthread.a` (Pthreads-embedded, LGPL) is not used.
- `__lv2ppu__`, not `__PPU__`: the big-endian lane's Linux gcc with `-mcpu=cell` defines `__PPU__` too.
- Round 2: a `volatile` declaration instead of a pragma that turned `-Wclobbered` off for all of `pthread.c`.

## Deferred
- The owner's store-buffering run on a real PS3, plus two documented limits (see `backlog.md`).

## Lanes and results
- checks.sh passed once in each round (442 s and 449 s). It covers:
  - the full host, big-endian and switch-host lanes;
  - `regenerate.sh` (committed files unchanged);
  - the two RPCS3 tests 3 times, at 57 to 59 s a run, headless in the lanes container;
  - an `apps/breakout` ppu-gcc build;
  - the SB package build;
  - the scope and personal-data scans.
- A trial of the SB build in RPCS3 printed 0 forbidden outcomes and wrote the same output to the file.

## Owner's checks and results
- Optional, when a PS3 is at hand: install the store-buffering package and read
  `/dev_hdd0/tmp/xlat_cthreads.txt`. The forbidden-outcome count must be 0. Not run yet.

## Plan doc update
The Claude Docs connector cannot be reached from this session, so the doc was not updated. Make these changes there
(the same ones are in `docs/plan.md`):
- 27 tickets; D22.
- Status board: a 033 row, Done.
- "Where we are": 033's sentence. "Done": 033 closed after two rounds. "In progress": nothing.
- "Next": the SDL2 proposals renumbered 034+.

The changes listed in 005's, 013's, 016's to 019's and 020's to 031's summaries are also still to make.
