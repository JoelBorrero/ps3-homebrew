---
status: draft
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
