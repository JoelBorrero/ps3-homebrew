---
verdict: CHANGES_REQUESTED
round: 1
---
# Code review

## Lanes run again
One line per lane: the command and its real result. Everything ran in the lanes container from the repo root.
- checks: `PRIVATE_WORDS=/scratch/private-words.txt bash .pipeline/022-float-and-vectors/checks.sh`. It ends
  `ALL CHECKS PASSED`. It also runs both lanes: they ended `host lane: 18 passed, 0 failed` and
  `big-endian lane: 17 passed, 0 failed`. The fpgen compile times it printed: seed 1 took 15 s on the host and 20 s
  for `powerpc64`; seed 2 took 15 s and 21 s.
- host: `bash tools/host-lane.sh` (run by checks.sh). It ended `host lane: 18 passed, 0 failed`.
- big-endian: `bash tools/big-endian-lane.sh` (run by checks.sh). It ended `big-endian lane: 17 passed, 0 failed`.
- Independent differential test (in scratch, not committed). I wrote a C program, `fpt.c`, built with `tiny.c` and the
  FP flags plus `-fno-tree-vectorize`. It uses inline asm for every scalar instruction of decision 4 in both sizes:
  - arithmetic, min and max, `FNMUL`, the four fused forms, `FSQRT`, `FABS`, `FNEG` and all 7 `FRINT`;
  - `FCVT` both ways, including double-to-single halfway cases;
  - `FCMP`, `FCMPE`, `FCCMP` and `FCSEL`;
  - all 10 `FCVT*` to integer, to W and X from S and D;
  - the fixed-point `FCVTZS`/`FCVTZU`/`SCVTF`/`UCVTF` with scales 1, 16, 31, 32, 53, 63 and 64;
  - `SCVTF`/`UCVTF` from 64-bit integers near powers of two, to catch double rounding.

  The operands are special values, random bits and narrow exponent bands. A third of the fused cases use an addend of
  -(n*m) +/- 2 ulp, which gives deep cancellation, and a third push results toward the subnormal range. Results are
  hashed per group. I ran two seeds, at 4,000 and 30,000 cases per group, about 4.6 million operations in all. The
  output of `qemu-aarch64` matched both translations exactly: the host one, which uses the integer FMA, and the
  `powerpc64 -mcpu=cell` one under `qemu-ppc64`, which uses `fmadd`. All 145 groups were equal and the program had
  `unsupported: 0`. The big-endian build needed `-lm` to link (see finding 1).

## Plan conformance
- Acceptance criteria met / missed:
  - Met, as far as checks.sh, the lanes and my own runs show: the expected files, `--stats` with `unsupported: 0`,
    the vector list and the docs list, fpgen seeds 1 and 2, `err_insn`/`err_vec`, the three compilers, the unchanged
    020/021 expected output, and the docs section.
  - I checked that the 020/021 generated C changed only by the field names. For all 10 files, the committed file at
    `19c1df6` matches the new file after mapping `cpu->nf/zf/cf/vf` back to `cpu->n/z/c/v`, byte for byte.
  - Decision 3 ("No maths library ... measured to need no `sqrt` call on all three compilers") is not met in
    general. See finding 1.
- Out-of-scope changes: none. The untracked files all match the plan's file list. I found no build outputs, logs or
  temp files in the tree. No third-party files were added.
- Owner's checks: none in the plan.

### Deviations in the report
- **NZCV renamed `nf`/`zf`/`cf`/`vf`.** Accepted. It was forced by the plan's `v[32][2]` name. The renamed 020/021
  generated C differs only in the field names (checked above), and the docs are updated.
- **No host `fma`: `__builtin_fma` only under `__FP_FAST_FMA`, otherwise an exact integer FMA.** Accepted, and
  better than the plan, because no object needs `-lm` for FMA.
  - I read `f_fma_int` against FPMulAdd and it is exact:
    - The 106-bit product sits at bit 124 or 125 and the addend at bit 124.
    - The low 20 and 72 bits are zero, so any alignment shift of 20 or less is exact. Deep cancellation only happens
      at shifts of 0 or 1.
    - The sticky bit lands at bit 0, about 70 bits below the rounding point, so it can only break ties, never make
      one.
    - An exact zero gives +0. A zero addend takes the product's sign. An infinite or zero product goes through one
      exact host step.
    - `f_round` handles the subnormal clamp, carry into the exponent and overflow.
  - The NaN order follows the pseudocode: `FPProcessNaNs3(addend, op1, op2)`, and a quiet-NaN addend with an inf*0
    product gives the default NaN.
  - Negating the operands before the NaN handling for FMSUB, FNMADD and FNMSUB matches `opa_neg`/`op1_neg`.
  - My 270,000 fused cases per form and size matched QEMU on both paths.
- **`simd.S` register v18 changed to v22 for the doc example.** Harmless. The grep is now `-qF`, so the move is no
  longer needed, but v22 still tests the M bit (registers 16 to 31), so it can stay.
- **`MOVI 2S imm` and `MOVI 1D imm` added to the list.** Accepted. Both were measured from `cfloat`, which decision
  6 allows, and the list stays within the cap (20 of 30). The `AdvSIMDExpandImm` decoding and the upper-half zeroing
  for the 64-bit forms are right.
- **Cost (big-endian physics loop 6 s against 1.1 s under `qemu-aarch64`).** This is expected and not a defect:
  - The translated host build runs the same loop in 0.34 s, three times faster than `qemu-aarch64`, so the
    translation itself is not slow.
  - The big-endian figure runs `qemu-ppc64` inside an amd64 container that is itself emulated on Apple silicon. In
    that setup, every out-of-line `rt_` FP call costs a PowerPC call sequence through QEMU's TCG, plus the NaN
    classification and the host FP op (soft-float helpers in QEMU). On top of that comes the chunk dispatch, which
    `backlog.md` already says costs 2.4 to 2.9 times as much on this lane.
  - No new backlog item is needed. Add a clause to the existing dispatch item (backlog.md line 63, "before 025"):
    "and measure FP/vector helper cost on the Cell; consider an inline fast path for non-NaN operands". The
    meaningful number is the one measured on the PS3 itself in 025.

## Findings
### [major] `FSQRT` can still emit a libm `sqrt`/`sqrtf` call, so a translated program fails to link in the big-endian lane
- Where: `translator/runtime/runtime.c:536-550` (`f_sqrt`), with `rt_fsqrt_s`/`rt_fsqrt_d` at `:674-675`, and the
  check at `.pipeline/022-float-and-vectors/checks.sh:318-358`.
- Failing scenario:
  - The lanes compile `main.c`, which `#include`s both `runtime.c` and the generated C into one translation unit, so
    GCC can inline `f_sqrt` into a chunk.
  - The guard `if (!(x >= 0))` only removes the errno call in some contexts.
  - For a translated program with a single `fsqrt s` and a single `fsqrt d` in a large chunk (my `fpt.c`), the
    combined unit has `U sqrtf` and `U sqrt` on every compiler: host `gcc`, `powerpc64-linux-gnu-gcc` with and
    without `-mcpu=cell`, and `ppu-gcc`.
  - The x86 asm shows `comiss` on the guard and then `call sqrtf@PLT`, with no `sqrtss`.
  - The big-endian lane's own command (`-std=c11 -O2 -mcpu=cell -static`, no `-lm`) then fails:
    `undefined reference to 'sqrtf'` / `'sqrt'` in `chunk_400120`. The host lane hides the problem because it links
    `-lm`.
  - The committed tests pass only because `fp.c` and `cfloat.c` call `rt_fsqrt_*` from several sites (so GCC does
    not inline them), and because checks.sh `nm`s `runtime.c` compiled on its own, never a combined unit.
  - The results are not wrong (the call only runs for a value of 0 or more, where libm agrees), but decision 3 and
    the docs ("No maths library") promise something that depends on GCC's inlining choices. A 023 or 025 program
    could stop linking on the PPU toolchain.
- Suggested fix:
  - Make the square root independent of errno handling. Either:
    - keep it out of line, with `__attribute__((noinline))` on `f_sqrt` (or the `rt_fsqrt_*` wrappers) and a comment
      saying why, as measured standalone; or
    - compute it without the builtin, using the exact integer square root on the bits.
  - Add a check that builds a combined unit, like the lanes do, with a single-site `FSQRT` (a small `.S`, or one
    fpgen kind alone). Link it with `powerpc64-linux-gnu-gcc -mcpu=cell -static` and no `-lm`, and `nm` it with
    `ppu-gcc`.
  - Apply the same check to the other helpers that could pick up libm calls once inlined, `__builtin_fma` on the
    PowerPC compilers included.

### [nit] `MVNI` would print as `movi` in `--stats` text
- Where: `translator/recomp.py`, modified-immediate branch of `decode_simd` (`text = 'movi %s, #0x%x' ...`).
- Failing scenario: none today, because no `MVNI` entry is on the list. If one were added, the comment text would
  say `movi` with the inverted immediate, which is misleading but has no semantic effect.
- Suggested fix: use `name.lower()` in the text.
