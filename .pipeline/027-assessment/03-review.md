---
verdict: APPROVE
round: 1
---
# Code review

A light review, as the owner asked (the Mac is slow). I read the plan (with its triage and checks amendment),
00-plan-review.md, 02-impl-report.md, `git diff 8d65d41 -- . ':(exclude).pipeline'`, the untracked files and
`tests/switch-host/xlat_breakout_count.expected`. I re-derived the report's arithmetic with one python command. I
built nothing and ran no lane, no RPCS3 and no PS3.

## Lanes run again
None rerun, on the caller's instruction (keep the Mac light). The record I rely on:
- checks.sh (host, switch-host, both apps/breakout builds, profile string in one ELF only, byte-identical C without
  `--count`, report headings, privacy, scope): **ALL CHECKS PASSED**, run by the main session after the section-2
  amendment (02-impl-report.md, last section). Not re-verified here.

## Plan conformance
- Acceptance criteria met / missed: all met, by checks.sh and by reading.
  - `--count`: a counter after every `L_<addr>` label (recomp.py `emit_chunk`), one per object file. Chunks are cut
    at function symbols (`chunks_of`), so `object_of(start)` attributes each chunk to the object its function is
    in. Also counted: dispatches (chunks, `lib_*` stubs, `nx_entry`), each wrapper and helper call, and `memset` and
    `memcpy` bytes. Counters are zero-initialised globals and the input is scripted, so the counts are deterministic.
    The per-object sums in `.expected` add up to the per-frame figures in the report (python: play mean 4,207,079.5;
    objects 4,205,469 / 1,212 / 367 / 31; 119.1 dispatches; 8,304 memcpy bytes).
  - Without `--count`: emission is gated on `count is not None` everywhere. checks.sh section 2 (amended) compared
    base_sha's recompiler and this one on the same ELF.
  - Profiling build: `ifeq ($(strip $(BREAKOUT_PROFILE)),1)`; `PROFILE` also needs `!BREAKOUT_TEST_FRAMES`.
  - Report: all the sections are there; it has the single `**Verdict:** go` line.
- Out-of-scope changes: none. The USB-file write and the `frame_draw` split are deviations, declared in the report
  and inside the files in scope.
- Owner's checks: the real-PS3 profiling run is still open. It does not block the verdict.

## The report's arithmetic (re-derived)
| Claim | Re-derived | OK |
|---|---|---|
| 4,207,079 × 11.4 = 47.8 M (43 to 53 M) | 47.96 M; the loop sum (921,600×29 + 346,993×59 + 54,308×11.4) is 47.82 M, so 11.4 is 11.37 rounded | yes (nit below) |
| Guest 20 / 45 / 66 ms | 43×1.5/3.2 = 20.2; 47.8×3/3.2 = 44.8; 53×4/3.2 = 66.3 | yes |
| Conversion 4.4 M; 2 / 4 / 9 ms | 4.38 M → 2.05 / 4.10 / 5.47 ms compute, + 0.9 to 3.7 ms upload, overlapped at low, added at high → 2 / 4 / 9.2 | yes |
| Total 22 / 49 / 75 ms | sums | yes |
| Gap 66 → 24 ms = 2.7x | 66 / (33.3 − 9) = 2.72 | yes |
| Optimised 11.8 M, 4.0x | 921,600×8 + 346,993×11 + 54,308×11.4 = 11.81 M; 47.82/11.81 = 4.05 | yes |
| Optimised 5 to 16 ms, 7 to 25 ms | 11.8×0.9×1.5/3.2 = 5.0; 11.8×1.1×4/3.2 = 16.2; +2 / +9 | yes |
| 1.36 ns per guest instruction (emulated) | 5.71 ms / 4,209,699 = 1.356 ns | yes |
| Two loops are 98.6% | (2,764,800 + 1,387,971) / 4,207,079 = 98.7% | nit |
| Owner check: G ≈ 97,000 with C = 9,000 | 9,000 + 97,000/4 = 33,250 | yes |
| SDL2 tickets 11 to 14 | row sums: 11 and 14 | yes |

Labels are right: counts from `.expected` are "counted"; the 5.71 / 0.62 ms are "measured (emulated x86-64)";
29/59, 19.1 and 11.4 are "measured (PPU code)"; the CPI, bandwidth, 4.0x and all PS3 times are "estimated". The
report says RPCS3's 46 ms is not a proxy for a real PPU.

The verdict follows the criteria as written. The upper bound (75 ms) misses 33.3 ms. The lower bound (22 ms) is not
above 100 ms. The named ticket 028's estimated 4.0x is more than the 2.7x needed, giving 7 to 25 ms. So **go**
applies by the "or a named optimisation ticket with an estimated gain closes the gap" clause. It is labelled
provisional, the report says what would reverse it, and it says that upstream play speed (16.7 ms) is reached only
in the lower half.

The SDL2 section is grounded in what it states (an offline `nm -u` of devkitPro's `libSDL2.a` against libnx and
newlib, and ps3dev-opt's `SDL_config.h`). It is presented as an estimate. Its libnx sub-counts add to 50 (13 + 13 +
12 + 3 + 9). One overlap figure is off (below).

## Findings

### [minor] The go verdict rests on two experiments whose inputs are not in the repo
- Where: `docs/assessment.md:47`, `:117`, `:161`; 02-impl-report.md "Deviations" (scripts in `/scratch/impl027/tools/`)
- Failing scenario: someone reviewing the verdict, or the 028 implementer measuring "fall by at least 2.7x" by
  "this report's method", cannot reproduce:
  - the per-label counts behind 98.6%, the loop iteration counts and the 11.4 dynamic expansion;
  - the hand-shaped loops behind 8 and 11 PPU instructions (and so behind 4.0x, the number "go" depends on).

  They exist only in a session scratch folder that will be lost. The report describes them, but in words, not as
  code.
- Suggested fix: put the two hand-shaped loops (a few lines of C) and the `ppu-gcc`/`ppu-objdump` command in the
  report, in a short appendix or a fenced block. Say how to get the per-label counts again (for example, "`--count`
  C with `object_of` replaced by a per-label index"). There is no need to commit tools.

### [minor] The CPI model is instruction-bound only; the frame is larger than the PPU's L2
- Where: `docs/assessment.md` "PS3 estimate", assumptions (CPI 1.5 to 4), and "What would close the gap" ("At the same
  CPI range")
- Failing scenario: loop A writes a 3.7 MB frame and loop B another ~1.4 MB per frame, all through a 512 KB L2, so
  most stores miss. After 028 cuts loop A to 8 instructions per pixel, the loops may be bound by the store or memory
  path, not by instructions. Then the real gain is below 4.0x at "the same CPI". If it falls below 2.7x, by the
  report's own table the verdict becomes "go, conditional". The CPI rationale only names L1 hits, load-to-use and
  load-hit-store stalls. It does not name this risk.
- Suggested fix: one sentence under the assumptions and one under 028's estimate. Name the L2 misses on the 3.7 MB
  frame as the main way the 4.0x could fall short. The owner's profile run (G) is what settles it. No new
  measurement is needed.

### [minor] "Only 4 of the 50" libnx functions overlap the wrappers: it is 5
- Where: `docs/assessment.md:207`
- Failing scenario: line 202 lists SDL2's pad calls as `padConfigureInput`, `padInitializeWithMask` and `padUpdate`.
  All three are in recomp.py's `NX_LIB` (recomp.py:1601). With `appletMainLoop` and `nwindowGetDefault` that is 5,
  not "4 ... and two of the pad calls".
- Suggested fix: "Only 5 of the 50 (`appletMainLoop`, `nwindowGetDefault` and the three pad calls)".

### [nit] Rounding in two places
- Where: `docs/assessment.md:47` and `:262` (98.6%); `:117` (4,207,079 × 11.4 = 47.8 million)
- Failing scenario: the stated product is 47.96 M. The 47.8 M comes from the loop sum (11.37 per instruction). The
  share of the two loops is 98.7%. Neither changes any range or the verdict.
- Suggested fix: write "× 11.37 (11.4)" or "about 48 million", and 98.7%.

### [nit] The USB write is untested on any target; low risk, one side effect on the frame-time lines
- Where: `apps/breakout/source/main.c:240-247`
- Assessment:
  - It fails silently: `fopen` is tried once. A NULL result disables the file, and each write is guarded by
    `if (prof_file)`. With no stick, lv2's open of a path on an absent mount point returns an error, it does not
    wait, so nothing blocks. With a stick in, each write is ~130 bytes plus an `fflush`, every 120 frames.
  - The write happens after `window_start = end` and before `prof_exit`. So its time is left out of G, C and D, but
    it goes into the next window's "frame time" line and can cause one frame skip per window.
  - It is built only into the profiling build, so the default build and 026's behaviour are unaffected.
  - Remaining risk, since no RPCS3 or PS3 run happened:
    - the stick may mount at another `/dev_usb00N` (the report says to try the other port);
    - newlib's `fopen` on PSL1GHT may not reach `/dev_usb000` as expected.

    Either way the owner just gets no file. The TTY and RPCS3 fallback is documented, so the risk is a lost owner
    run, not a wrong number.
- Suggested fix: none needed. Optionally, also try `/dev_usb001` and `/dev_usb006` when `/dev_usb000` fails.

### [nit] `--count` helper counting is never compiled for FP or SIMD code
- Where: `translator/recomp.py` `Counting.helpers`
- Failing scenario: Breakout has no FP or SIMD, so the `(rt_count_calls[i]++, rt_fadd_d)(...)` form is never
  compiled by a lane. It is valid C for the helpers as they are declared today: all are functions in `guest.h`, none
  are macros. It would break if a helper ever became a function-like macro.
- Suggested fix: none now. 032 (FP speed), which plans to use `--count`, should add a count test on an FP program.

## Not a problem (checked)
- Default and 026 builds: `PROFILEFLAGS` is empty unless the variable is exactly 1. The `frame_draw` split is a pure
  refactor (`frame_convert` + `frame_draw`, called back to back in `show`). It has no other callers.
- Profile timing: guest time is `now − prof_exit` from the previous return, so it leaves out convert, draw, flip and
  printing. The first frame is left out. The tick-to-µs products do not overflow (at most ~1e15).
- `frame.h` says convert writes straight into RSX memory, so the profile's C is "conversion and upload", matching the
  estimate's row.
