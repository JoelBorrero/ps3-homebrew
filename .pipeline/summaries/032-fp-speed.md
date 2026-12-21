---
status: done
base_sha: 17b96d2
rounds: 1 of 3
---
# 032: Floating-point speed

**Goal:** make common floating point cheap in translated code, stay bit-exact against QEMU, and measure the cost on
PowerPC for the first time.

## What changed
- `runtime.c`: `f_arith` does the host operation first and runs the NaN rules only when the result is a NaN. A NaN
  input always gives a NaN result, so this is exact. `f_muladd` does the same, but only where the host has a fused
  instruction (`__FP_FAST_FMA`). Square root is unchanged.
- `guest.h`: inline `g_fadd`, `g_fsub`, `g_fmul`, `g_fdiv` and `g_fcmp` for S and D, with the `rt_` helpers as their
  slow path. `recomp.py` emits these forms for scalar FADD, FSUB, FMUL, FDIV and FCMP/FCMPE only.
- Tests:
  - `cfbench`, a float particle simulation written for this project, with no libm;
  - `xlat_cfbench` in the host and big-endian lanes;
  - `xlat_cfbench_count`, the `--count` test on an FP program that the backlog asked for.
- `tools/fpcost.sh` counts the PowerPC instructions executed, before and after, under `qemu-ppc64 -one-insn-per-tb
  -d exec`. It checks itself first on a calibration program.
- Docs: `docs/translator.md`, "Floating-point speed (032)".

## Decisions
- D23: after 033, add 032 and start it.
- The pass gate was "fewer instructions than before", with 1.3x as a reported goal, because the "before" cost was
  never measured (plan review).
- cfbench was frozen before the first measurement.

## Results
- cfbench runs 6,735,861 PowerPC instructions before and 2,424,360 after: 2.78x fewer, about 23 saved per guest FP
  instruction.
- Per guest FP instruction, the whole program less its start-up costs 35.7 instructions before and 12.5 after.
- Compile time of `fp.c` and `cfloat.c` is 1.01 to 1.14 times what it was.
- Not shown by QEMU: on the PPU each inline FP instruction still moves its values through memory 1 to 3 times, about
  3 to 4 per guest FP instruction in cfbench. Each move can be a load-hit-store stall on a real Cell.

## Deferred
- Keeping FP values in FPRs; FNMUL, FMADD and FCCMP inline; fpcost's unchecked start-up count (see `backlog.md`).

## Lanes and results
- checks.sh passed on its second run. The first failed only on its literal `g_fadd_` check, a style issue in the code.
- Its runs:
  - full host, big-endian and switch-host lanes;
  - `regenerate.sh`, which reproduces the committed files;
  - fpgen seeds 1 to 3;
  - compile time;
  - fpcost, ratio 2.778;
  - ppu-gcc builds of Breakout and of cfbench's C;
  - the personal-data and scope scans.
- The reviewer ran fpgen seed 7 and a special-value differential test on the host and on PPC64.

## Owner's checks and results
- None.

## Plan doc update
The Claude Docs connector cannot be reached from this session, so the doc was not updated. Make these changes there
(the same ones are in `docs/plan.md`):
- 28 tickets; D23.
- Status board: a 032 row, Done.
- "Where we are": 032's sentence. "Done": 032 closed after one round. "In progress": nothing.
- "Next": 032 removed.

The changes listed in 005's, 013's, 016's to 019's, 020's to 031's and 033's summaries are also still to make.
