---
status: done
base_sha: 19c1df6
rounds: 1 of 3
---
# 022: Floating point and vectors

**Goal:** scalar floating point, FP and SIMD loads and stores, and the vector instructions on a committed list match
`qemu-aarch64` bit for bit in the host and big-endian lanes; the docs record how 128-bit registers are stored.

## What changed
- **Register storage:** `guest_cpu` has `uint64_t v[32][2]` (bits 0 to 63, then 64 to 127); elements are read and
  written with shifts, so the code is the same on both byte orders. The flag fields became `nf`, `zf`, `cf`, `vf`
  (020's and 021's generated C changed only in these names).
- **Scalar FP** (single and double): arithmetic, fused multiply-add family, min and max, all `FRINT` modes, compares,
  `FCSEL`, `FCVT`, conversions to and from integers (saturating, fixed-point forms), `FMOV` in every form. NaN
  selection, quieting and the default NaN follow the Arm pseudocode with FPCR = 0. Helpers are out-of-line `rt_`
  functions in `runtime.c`. No maths library: fused multiply-add uses the hardware instruction where the compiler has
  one (both PowerPC compilers) and an exact integer version elsewhere; square root is guarded and out of line.
- **FP and SIMD loads and stores** in every 021 form, with the SIMD&FP writeback rule.
- **Vector list** (20 entries, in `recomp.py` and `docs/translator.md`): `ADD 16B`, `ADD 4S`, `ADDV 4S`, `AND 16B`,
  `BIT 16B`, `BSL 16B`, `CMGT 4S`, `EOR 16B`, `FADD 4S`, `FMUL 4S` (vector and by element), `MOVI 1D`, `MOVI 2S`,
  `MOVI 4S`, `MUL 4S`, `ORN 16B`, `SHL 4S`, `SSHR 4S`, `SUB 4S`, `UMAX 16B`. Any other Advanced SIMD word is unsupported.
- **Tests:** `fp.S`, `simd.S`, `cfloat.c` (-O2), `cvec.c` (-O3), error programs `err_insn` (half precision) and
  `err_vec` (`TBX`), and `tests/translator/fpgen.py`, a seeded random differential test run by the checks.
- **`docs/translator.md`:** new section "Floating point and vectors".

## Decisions
- The plan review found inline helpers made compile time grow about 3.5x and an open-ended vector list (about 104
  entries for broad loops); helpers went out of line, and `cvec.c` was narrowed to 8-bit, 32-bit and float loops so the
  list could be fixed in the plan.
- `guest.h` refuses `__FAST_MATH__`, excess precision and non-ISO modes (contraction must be off).

## Deferred
- Wider vectors (16- and 64-bit integers, double, widening and narrowing); `MVNI` naming in `--stats`; FP and vector
  helper cost on the Cell (all in `backlog.md`).

## Lanes and results
- host: `host lane: 18 passed, 0 failed`; big-endian: `big-endian lane: 17 passed, 0 failed`.
- `checks.sh` printed `ALL CHECKS PASSED` for the implementer, the adversary and the main session after the review
  fix; `fpgen` seeds 1 and 2 (6,264 lines each) are equal under `qemu-aarch64`, host and big-endian.
- Independent differential tests: the implementer's further seeds (about 280,000 lines) and 24,000 cancelling
  fused multiply-adds; the adversary's own program, about 4.6 million operations over two seeds. No difference.
- Cost, recorded in an x86-64 container on an Apple-silicon Mac (not a real Cell): a float physics loop took
  1.11–1.18 s under `qemu-aarch64`, 0.34–0.37 s translated for the host and about 6.1 s translated for the big-endian
  lane under `qemu-ppc64`; a vectorised integer loop 0.46 s, 0.90–0.98 s and about 6.9 s. Each `fpgen` program
  (2.56 MB of C) compiles in about 6 s with host `gcc`, 9 s with `powerpc64` gcc and 44 s with `ppu-gcc`.

## Owner's checks and results
none

## Plan doc update
The Claude Docs connector still refused access at close, so the doc was not updated by this session. Make these
changes there (the same ones are in `docs/plan.md`): Status board: 022 Done. "Where we are": 022 added to the done
tickets with a sentence; "Done": 022 closed after one round; "Next": 013 or 016 on the engine track, 023 on the
translator track. The changes listed in 020's and 021's summaries are also still to make.
