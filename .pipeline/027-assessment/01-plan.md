---
status: approved
ticket: 027
base_sha: 8d65d41
lanes: host, switch-host
round: 1
---
# 027: Assessment

## Goal
A report, `docs/assessment.md`, on how fast and how complete the translator is after 026, what the next step
(running SDL2-based Switch games, the stack most open-source Switch games use) would cost, and a go or no-go for
more translator work. It rests on measurements taken without a PS3 and with light use of the owner's Mac (the owner
asked for both on 2026-12-20), plus a ready-made profiling build so the owner can confirm the numbers on a real PS3
later.

## Non-goals
- Speeding anything up (the report recommends; later tickets do).
- RPCS3 runs on the owner's screen; real-PS3 runs (left as an owner's check).
- Translating SDL2 or adding SIMD forms.

## Decisions
1. **Instruction counts.** `translator/recomp.py` gains `--count`: the generated C adds each basic block's guest
   instruction count to a 64-bit counter in the runtime (`rt_guest_insns`), off by default so 024 to 026's generated
   code and tests are unchanged. A switch-host run of Breakout's scripted 600 frames with `--count` prints guest
   instructions per frame (minimum, median, maximum) for the attract screen and in play, and how many of them are
   inside `render` versus `updateWorld` and the rest (by the map's function ranges).
2. **Host timing.** The same run, built natively with `-O2`, times each frame's guest code and the RGBA-to-A8R8G8B8
   conversion separately (monotonic clock, median of 3 runs; timing lines are printed but not compared by the lane,
   only the counts are). Numbers come from the lanes container on the owner's Mac (x86-64 under emulation) and,
   where cheap, natively on the Mac (arm64): the report says which.
3. **PS3 estimate.** From the counts and from the translated code's shape (instructions of generated C per guest
   instruction, memory accesses through the guest memory helpers, byte swaps), the report estimates the Cell PPU's
   time per frame with stated assumptions and a range, and compares it with 026's RPCS3 figure (about 46 ms per
   loop iteration). It says plainly that this is an estimate.
4. **Profiling build for the owner.** `apps/breakout` gains `BREAKOUT_PROFILE=1`: every 120 frames it prints the time
   spent in guest code, in the conversion and in upload/flip (PPU time base), so a run on a real PS3 (or RPCS3)
   splits the 46 ms. Built and run once in the emulator lane only if the Mac is idle enough; otherwise left for the
   owner.
5. **Completeness.** The report lists what the translator supports and what it does not, from `docs/translator.md`,
   the backlog and 026: the four SIMD forms, threads and synchronisation, TLS, RELA relocations, the libnx services
   SDL2 needs (audio, threads, events, time, file system), floating point coverage; with a size estimate (tickets)
   for the SDL2 step.
6. **Verdict.** The report ends with go or no-go for more translator work and, if go, the next tickets in order
   (proposed rows for the plan's status board); if no-go, what to keep and what to stop.

## Acceptance criteria (testable)
- [ ] `recomp.py --count` exists; without it, 024 to 026's generated C is byte-identical (checked by translating
      `xlat_nxhello` and `xlat_breakout` with and without the change).
- [ ] A switch-host test `xlat_breakout_count` prints Breakout's per-frame guest instruction counts for the scripted
      run, matching its `.expected` (counts are deterministic).
- [ ] host and switch-host lanes pass.
- [ ] `apps/breakout` builds with and without `BREAKOUT_PROFILE=1`.
- [ ] `docs/assessment.md` has: measurements (with where each came from), the PS3 estimate with assumptions,
      completeness, the SDL2 step's cost, a verdict, and the owner's real-PS3 check.
- [ ] No personal data; nothing built from libnx in the repo.
- [ ] `.pipeline/027-assessment/checks.sh` ends `ALL CHECKS PASSED`.

## Files in scope
- `translator/recomp.py`, `translator/runtime/*` (the counter only)
- `tests/switch-host/xlat_breakout_count/{main.c,generate.sh}`, `tests/switch-host/xlat_breakout_count.expected`
- `apps/breakout/source/*`, `apps/breakout/Makefile` (the profiling build)
- `docs/assessment.md`, `docs/translator.md`, `docs/breakout.md`, `docs/plan.md`

## Steps
1. `--count` and the count test.
2. Host timings; the profiling build.
3. The report.

## Lanes and checks
- host and switch-host (the PS3 lanes are not run, to keep the Mac light; `apps/breakout` is only built).

## Checks for the owner
1. When a PS3 is at hand: run the profiling build of Switch Breakout and send its TTY lines.

## Plan review triage
The adversary's light review (`00-plan-review.md`, PLAN_CHANGES) was accepted in full. These amendments override the
decisions above where they differ.
- **Counting (M1, M2):** under `--count`, every `L_<addr>` label increments a counter, so entries mid-chunk (after
  calls and indirect branches) are counted exactly. There is one counter per object file from the map (`main.o`,
  `gamelogic.o`, `renderer.o`, libraries), so callees and inlining are attributed by where the code lives. Also
  counted: chunk dispatches (round trips through `rt_run`), calls to each runtime wrapper and helper (libc, libnx,
  soft-float, SIMD), and bytes passed to `memset` and `memcpy`.
- **Timing (M3):** timing runs in a build without `--count`, behind `BREAKOUT_TIMING=1`, which the lanes never set;
  the report gives the exact command. Native arm64 timing is dropped (keeps the Mac light); the container's x86-64
  numbers are labelled as emulated.
- **Profiling build (M4):** the Makefile turns it on only with `ifeq ($(BREAKOUT_PROFILE),1)`; checks build it with
  `BREAKOUT_PROFILE=1` and without the variable (`env -u`), and confirm the profile's print string is in one ELF and
  not the other.
- **PS3 estimate (M5):** dynamic PPU instructions per frame = guest instructions x the expansion ratio measured from
  `ppu-objdump` of the translated `guest.o` (PPU instructions per guest instruction, per object file where it
  differs), plus the counted wrapper and helper calls x their measured PPU instruction counts, plus `memset` and
  `memcpy` bytes, plus the conversion (921,600 pixels) and the upload. Time = that x a stated CPI range (for example
  1.5 to 3 for the in-order PPU) at 3.2 GHz, giving a range. The report says plainly that RPCS3's 46 ms is not a
  proxy for real-PPU speed.
- **Verdict criteria (M6), fixed now:**
  - **go:** the estimate's upper bound for guest code plus conversion fits 33.3 ms per frame (30 fps, which 026's
    frame skip handles), or a named optimisation ticket with an estimated gain closes the gap;
  - **no-go:** the estimate's lower bound is above 100 ms per frame with no identified optimisation worth more than
    2x;
  - anything between is **go, conditional** on the optimisation tickets the report names.
  The verdict is provisional until the owner's `BREAKOUT_PROFILE` run on a real PS3; the report says what result
  would reverse it.
- **Minor:** the report carries one line `**Verdict:** go`, `**Verdict:** go, conditional` or `**Verdict:** no-go`.
  checks.sh compares `nxhello.c` and `breakout.c` by name (missing on either side fails) and prunes the worktree.
- **Checks amendment (after implementation):** section 2 of checks.sh built each program twice in two folders and
  compared the translations, which differ in the GNU build-id note (backlog 024), so it failed on an unchanged
  recompiler. It now runs base_sha's `translator/` and the new one on the same ELF and map. Raised by the
  implementer, who confirmed both give byte-identical C.
