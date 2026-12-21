---
status: ready-for-review
round: 1
---
# Implementation report

## Done (map to acceptance criteria)
- [x] **Result-first fast path in the runtime** (`translator/runtime/runtime.c`). `f_arith` does the host operation
  first and returns unless the result is a NaN; then `f_nan2`, then the default NaN. `f_muladd` is result-first only
  in its `__FP_FAST_FMA`/`__FP_FAST_FMAF` branch (M1); the integer branch keeps the NaN tests first. The NaN rules
  moved into `f_muladd_nan`, used by both branches, with the same order as before (quiet-NaN addend with inf x 0 gives
  the default NaN, then FPProcessNaNs3, then inf x 0). `f_sqrt` is unchanged (M2). `f_fix` is now used only by the
  integer FMA, so it sits inside the same `#if` (otherwise ppu-gcc and the BE gcc, which have FMA, would warn
  about an unused static function under `-Werror`). The vector helpers get the change through `f_arith`.
- [x] **Inline fast paths** (`translator/runtime/guest.h`): `static inline` `g_fadd_s/_d`, `g_fsub_s/_d`,
  `g_fmul_s/_d`, `g_fdiv_s/_d` (host operation, `r == r` test, else the `rt_` helper) and `g_fcmp_s/_d` (`<`, `>`,
  `==` give 8, 2, 6, else `rt_fcmp_*`), with four `memcpy` bit casts (`g_hf`, `g_bf`, `g_hd`, `g_bd`). Each is 4 to 9
  lines. `recomp.py` emits them for scalar FADD, FSUB, FMUL, FDIV and FCMP/FCMPE (register and zero). FNMUL, FCCMP,
  FCCMPE and all other FP instructions keep their `rt_` helpers.
- [x] **Compile time** (best of 3, CPU user+sys, host lane flags, in the lanes container): see "Numbers" below;
  well under 1.5x.
- [x] **cfbench** (`tests/translator/libsrc/cfbench.c`): 32 particles x 200 steps in `float`, gravity, damped
  bounces, a centre pull with two divisions and one `__builtin_sqrtf(dx*dx + dy*dy)` per particle per step, a
  `double` energy accumulator; prints the result bits. The aarch64 object has 1 `fsqrt`, no `sqrtf` reference (0
  matches in the ELF's objdump), and no `fnmul` or `fmadd` (contraction off). 6.7 M PowerPC instructions at base (under
  the ~20 M bound). Added to `LPROGS`; its QEMU output, generated C and lane tests `xlat_cfbench` (host, big-endian)
  were made by `regenerate.sh`.
  - **Frozen** after step 1: its SHA-1 was recorded before the first `fpcost` run and checked (`shasum -c`: OK)
    before the "after" run. It was not edited after any PowerPC measurement. Its size was chosen beforehand from an
    estimate and the host `--count` totals (297 k guest instructions), not from a PowerPC count.
- [x] **`--count` test** `tests/host/xlat_cfbench_count` (`main.c` registers an `atexit` reporter that prints
  the counts by object, the dispatches and the non-zero helper calls after the program's output). `regenerate.sh`
  writes `generated/cfbench_count.c` with `recomp.py --count --map`. The expected file was made by running the
  test once; it now shows only `rt_c_printf 2 rt_fcvt_sd 6400 rt_fsqrt_s 6400 rt_icvtf_s 128` (the inline forms are
  not counted, as the docs say).
  - The base `--count` totals (step 1, before any runtime change): rt_fadd_d 6400, rt_fadd_s 44800, rt_fcmp_s 25588,
    rt_fdiv_s 12864, rt_fmul_d 6400, rt_fmul_s 70477, rt_fsub_s 19214 (sum 185743), rt_fcvt_sd 6400, rt_fsqrt_s
    6400, rt_icvtf_s 128; 296965 guest instructions.
- [x] **`tools/fpcost.sh`**: as specified (base translator by `git archive`, BE flags, `env -i` and a fixed folder
  and name `./cfbench`, log piped into `grep -c '^Trace'`, a cap of 40 M per run, calibration heredoc with `bl`,
  `blr`, `mtctr`/`bctrl` and `sc` counted 31 = 31, start-up of an empty main printed, base `--count` denominator,
  `bl` counts into FP helpers from each build's objdump, the exact five output lines). It also checks both builds'
  output against QEMU's.
- [x] **Gate**: ratio 2.778 > 1.0; the 1.3 goal is met.
- [x] **What QEMU does not show**: the paragraph is in `docs/translator.md`, with the counts below.
- [x] Every existing expected output unchanged; `regenerate.sh` reproduces the committed files (checks.sh step 2).
- [x] fpgen seeds 1 to 3: QEMU, host and big-endian outputs identical (6264 lines each).

## Numbers
`tools/fpcost.sh` (run on the final tree, also inside checks.sh):
```
calibration: 31 instructions counted as 31
startup (an empty main): 105199
bl into FP helpers, base: f_cmp 7 f_max 6 f_muladd 1 f_nan2 47 f_rint 1 f_round.constprop.0 6 f_roundup 3 f_sqrt 2 (total 73)
bl into FP helpers, now: f_cmp 9 f_max 6 f_muladd_nan 2 f_nan2 44 f_rint 1 f_round.constprop.0 6 f_roundup 3 f_sqrt 3 (total 74)
before: 6735861
after: 2424360
fp_insns: 185743
saved_per_fp: 23.21
ratio: 2.778
```
- The "before" was first taken right after freezing cfbench, before any runtime change (both builds were then
  identical: before = after = 6735861, ratio 1.000), and is the same number in the final run.
- The `bl` counts are static call sites. In the base binary GCC already inlined `f_arith` and the `rt_` wrappers
  everywhere (0 `bl` to any `rt_f*` arithmetic wrapper or `f_arith`), and called `f_nan2` out of line (47 sites).
  So the old cost per FP instruction was the out-of-line NaN tests plus the four-way operation select and `f_fix`,
  not a call to a full helper. (Review finding 4 predicted a partly inlined base; it is fully inlined here.)

Compile time (CPU s, best of 3, `gcc -std=c11 -O2 -Wall -Wextra -Werror -c`, runtime.c + generated C):
- my run: fp.c base 2.270, now 2.283; cfloat.c base 1.933, now 2.211 (1.14x); cfbench.c now 2.223.
- checks.sh run 2: fp.c base 3.381, now 3.423 (1.01x); cfloat.c base 2.797, now 2.849 (1.02x). The absolute times
  differ from my run because the lanes ran in the same container just before (noisy emulated CPU); the ratios are
  what the check uses.

GPR/FPR moves through memory (ppu-gcc `-std=c11 -O2 -Wall -Wextra -Werror -mcpu=cell -mhard-float`, `ppu-objdump`):
- A file calling each `g_f*` on `cpu.v` registers compiled cleanly. Per fast path: single add/sub/mul/div 3 moves
  (`ld`+`stw`+`lfs` for each operand, `stfs`+`lwz` for the result); double add/sub/mul/div 1 (operands loaded with
  `lfd` straight from `cpu->v`, result `stfd`+`ld`); `g_fcmp_s` 2 and `g_fcmp_d` 2 (operands in through the stack,
  NZCV is integer).
- cfbench's generated C with the runtime, compiled by ppu-gcc: the chunk functions hold 2230 instructions, with 106
  loads into FPRs from the stack (`lfs`/`lfd` off r1) and 86 stores out of FPRs to the stack (`stfs`/`stfd` off r1),
  192 in all, for 43 inline call sites (57 FP arithmetic instructions in the object, as GCC duplicates paths): about
  3 to 4 load-hit-store round trips per guest FP instruction. The docs name keeping FP values in FPRs as the
  follow-up backlog entry.

## Deviations from plan (and why)
- checks.sh ran twice instead of once: run 1 failed on step 1's literal `g_fadd_` grep (my implementation's style,
  not a checks.sh bug), I made the names literal in `recomp.py`, and run 2 passed. Details under "Lanes run".
- `tools/fpcost.sh`'s base commit is a default (`FPCOST_BASE`, 17b96d2) in the script, since the plan's `base_sha`
  lives in the pipeline folder that the tool should not depend on.
- The `bl` counter matches ELFv1 dot symbols (`<.f_nan2>`) and leaves out `rt_fatal` (it starts with `rt_f` but is
  not an FP helper). My first fpcost run counted 0 for both builds because of the dot; fixed before the final runs.
  This changed only the printed `bl` line, not any count.
- FNMUL keeps `rt_fmul_*` with the XOR, as the plan lists only FADD, FSUB, FMUL, FDIV, FCMP/FCMPE. cfbench has no
  FNMUL, so the denominator is not affected.
- The plan's "Files in scope" mentions `f_sqrt` among the result-first functions; per M2 and the acceptance criterion
  it is unchanged.
- Docs: besides the new "Floating-point speed (032)" section and the "Values are bits" update, a `cfbench` bullet in
  "Tests", which lists the libsrc programs.

## Lanes run
All in the lanes container (`ps3-homebrew-lanes`, no pulls), one job at a time.
- Targeted during work: `bash tools/host-lane.sh tests/host/xlat_*` (all xlat test folders passed),
  `bash tools/host-lane.sh tests/host/xlat_cfbench_count tests/host/xlat_cfbench` - 2 passed;
  `bash tools/big-endian-lane.sh tests/big-endian/xlat_{fp,cfloat,cvec,clib,cfbench,simd,simd2}` - 7 passed.
- fpgen seeds 1-3 (scratch script mirroring checks.sh step 4): all identical.
- `PRIVATE_WORDS=/scratch/private-words.txt bash .pipeline/032-fp-speed/checks.sh` (host, big-endian, switch-host
  lanes, fpgen, compile time, fpcost, ppu-gcc builds, scans, scope) was run **twice**, not once (see deviations):
  - Run 1: `CHECKS FAILED`, one failure only: `FAIL: recomp.py does not emit the inline forms`. Step 1 greps for the
    literal text `g_fadd_` in `recomp.py`, and my code built the name as `'%s_%s_%s' % ('g', name.lower(), sfx)`.
    Every other step passed in that run (same compile-time and fpcost numbers as run 2).
  - Fix: `recomp.py` now names the inline forms in a table, `FP2_INLINE = {'FADD': 'g_fadd_', ...}`; the emitted C
    is the same (regenerate.sh run again; the generated files are as before).
  - Run 2: `ALL CHECKS PASSED`. It printed: compile time fp.c base 3.381 s, now 3.423 s; cfloat.c base 2.797 s, now
    2.849 s; before 6735861, after 2424360, fp_insns 185743, saved_per_fp 23.21, ratio 2.778.

## Known gaps / doubts
- The counts are QEMU instruction counts; stalls on a real Cell (load-hit-store, FP latency) are not measured. The
  PS3 timing waits for the owner's profiling run (027 backlog).
- The `bl` counts in fpcost are static call sites, not executed calls.
- The compile-time numbers are emulated amd64 CPU time on the owner's Mac and are noisy.

## Owner's checklist and results
none
