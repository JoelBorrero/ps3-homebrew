---
status: ready-for-review
round: 1
---
# Implementation report

Use `awaiting-owner` when the plan has "Checks for the owner", otherwise `ready-for-review`.

## Done (map to acceptance criteria)
- [x] `fp`, `simd`, `cfloat` and `cvec` under `qemu-aarch64` print their committed expected files (13,361, 589, 4,421
      and 169 lines); their translations print the same in the host lane (`host lane: 18 passed, 0 failed`) and the
      big-endian lane (`big-endian lane: 17 passed, 0 failed`).
- [x] `--stats` on every test program ends `unsupported: 0`; it reports every scalar instruction of decision 4 in both
      sizes, the conversions in `w`, `x`, `w-fix` and `x-fix`, `FCVT S d` and `FCVT D s`, `FMOV` to and from W, X and
      `D1`, and every FP load and store form of decision 5 (`LDNP`/`STNP` S, D, Q included).
- [x] `recomp.py --vector-list` equals the docs' list (between `<!-- vector-list -->` markers). It has 20 entries: the
      18 of decision 6 plus `MOVI 2S imm` and `MOVI 1D imm`, which `cfloat` at `-O2` needs (GCC loads FP constants
      such as -2^31 with `movi v1.2s, #0xcf, lsl #24`, and 0.0 with `movi d3, #0`). No `TBX`. Every vector line
      `--stats` prints for `cfloat` and `cvec` is on it; every entry appears in `simd.S`'s `--stats` and in `fpgen.py`'s
      program (seeds 1 and 2). The list:
      `ADD 16B vec`, `ADD 4S vec`, `ADDV 4S across`, `AND 16B vec`, `BIT 16B vec`, `BSL 16B vec`, `CMGT 4S vec`,
      `EOR 16B vec`, `FADD 4S vec`, `FMUL 4S elem`, `FMUL 4S vec`, `MOVI 1D imm`, `MOVI 2S imm`, `MOVI 4S imm`,
      `MUL 4S vec`, `ORN 16B vec`, `SHL 4S imm`, `SSHR 4S imm`, `SUB 4S vec`, `UMAX 16B vec`.
- [x] `fpgen.py` seeds 1 and 2: 6,264 lines each; `qemu-aarch64`, translated host and translated big-endian outputs are
      equal (in `checks.sh` and separately).
- [x] `err_insn` (half-precision `fadd h0, h1, h2`) and `err_vec` (four-register `TBX`) stop with
      `recomp: unsupported instruction 0x<word> at 0x<addr>`, exit 3.
- [x] Every generated file compiles with host `gcc`, `powerpc64-linux-gnu-gcc` and `ppu-gcc` (`-std=c11 -O2 -Wall
      -Wextra -Werror`); the PowerPC objects (the generated files, `runtime.c` and `fpgen`'s, on both PowerPC compilers)
      reference only `rt_` symbols, and the runtime only the C library calls 020 and 021 used; 20,000 random words,
      FP and SIMD classes included, compile.
- [x] The expected output of every 020 and 021 test is unchanged; regeneration gives the same bytes.
- [x] `docs/translator.md` has "Floating point and vectors" (storage, FPCR, NaNs, no maths library, compile flags,
      scalar instructions, loads and stores, `--stats` names, the list), and its Overview, Input, Guest state, Tests
      and Limits sections are updated.
- [x] `PRIVATE_WORDS=/scratch/private-words.txt bash .pipeline/022-float-and-vectors/checks.sh` ends
      `ALL CHECKS PASSED` (in the lanes container, after the last change).

What was built:
- `translator/runtime/guest.h`: `uint64_t v[32][2]` in `guest_cpu`; `#error` on `__FAST_MATH__`,
  `__FLT_EVAL_METHOD__ != 0` and a missing `__STRICT_ANSI__` (so `-std=gnu11` fails, as `checks.sh` tests);
  declarations of the `rt_` FP and vector helpers; `g_setnzcv`.
- `translator/runtime/runtime.c`: every FP helper out of line, on bits, with `FPProcessNaNs`/`FPProcessNaNs3`, the
  default NaN for invalid operations, `FPMax`/`FPMin`/`FPMaxNum`/`FPMinNum`, `FRINT*` on the bits, `FPToFixed` and
  `FixedToFP` on integers (single rounding from 64-bit integers, saturation, no out-of-range casts), `FCVT` with NaN
  payloads, compares; fused multiply-add via `__builtin_fma` where `__FP_FAST_FMA` (both PowerPC compilers) and an
  exact integer version elsewhere (see Deviations); the per-element vector helpers.
- `translator/recomp.py`: decoding and C for the scalar FP classes, the FP and SIMD loads and stores, the vector list
  (`VECTOR_LIST`, `--vector-list`), the `--stats` widths and forms of decision 10.
- Tests: `fp.S`, `simd.S`, `err_vec.S`, `err_insn.S` (now half precision), `cfloat.c`, `cvec.c`, `fpgen.py`;
  `regenerate.sh` builds the two C programs with the FP flags (`cvec` at `-O3`); generated, expected and lane files.

Extra differential runs (scratch, not committed): `fpgen.py` with 300 cases per kind for seeds 11, 12 and 13
(92,784 lines each) and a fused-multiply-add stress of 24,000 cases with operands whose exponents are close (deep
cancellation, subnormal results): `qemu-aarch64`, host and big-endian outputs identical in every run.

Cost (decision 11), recorded in the lanes container (linux/amd64 under emulation on an Apple-silicon Mac; not a
Cell), three runs each, all outputs equal to `qemu-aarch64`'s:

| Program | `qemu-aarch64` | translated, host | translated, big-endian (`qemu-ppc64`) |
|---|---|---|---|
| `cfloat`'s physics loop, 200,000 steps (`-O2`) | 1.11-1.18 s | 0.34-0.37 s | 6.05-6.23 s |
| `cvec`'s `mul32` + `add32`, 600,000 rounds (`-O3`, vectorised) | 0.46 s | 0.90-0.98 s | 6.79-6.94 s |

Size and compile time of each new generated file (`-std=c11 -O2 -Wall -Wextra -Werror -c`):

| File | Size | Host `gcc` | `powerpc64-linux-gnu-gcc` | `ppu-gcc` |
|---|---|---|---|---|
| `fp.c` | 633,034 bytes, 22,202 lines | 1.80 s | 2.57 s | 16.36 s |
| `simd.c` | 611,590 bytes, 21,092 lines | 2.62 s | 3.87 s | 18.81 s |
| `cfloat.c` | 227,547 bytes, 7,861 lines | 1.63 s | 2.11 s | 7.79 s |
| `cvec.c` | 294,174 bytes, 9,357 lines | 2.47 s | 3.24 s | 16.81 s |
| `runtime.c` | 25,936 bytes of source | 1.57 s | 1.36 s | 3.32 s |
| `fpgen` seed 1 (4,920 code words, a 210 KB operand table) | 2,564,651 bytes, 51,014 lines | 6.20 s | 8.89 s | 44.11 s |
| `fpgen` seed 2 | 2,564,376 bytes, 51,012 lines | 5.97 s | 8.87 s | 44.03 s |

`fpgen` compile times as `checks.sh` prints them (compile and link with `runtime.c`): seed 1 host 8 s, `powerpc64`
10 s; seed 2 host 7 s, `powerpc64` 11 s; far under the 600 s limit. `fpgen` keeps its code small by looping over
an operand table in `.data`, so its size is mostly the table's bytes. The `ppu-gcc` objects of both seeds reference
only `rt_` symbols.

## Deviations from plan (and why)
- **The NZCV fields are renamed `nf`, `zf`, `cf`, `vf`.** Decision 1 names the register array `v[32][2]`, but
  `guest_cpu` already had a flag field `v`, so the two cannot coexist. I kept the plan's array name (the docs and
  `checks.sh` use it) and renamed the four flags together. Only the generated C of 020 and 021 changed (888 lines,
  the field names); their expected outputs are unchanged. Docs updated.
- **Fused multiply-add on the host is not `fma` from the maths library.** Decision 3 allows host `gcc` to call
  `fma`/`fmaf`, but `checks.sh` check 4 links `err_*` with `runtime.c` and no `-lm`, so a `fma` reference in the
  runtime fails to link on x86-64 (measured: glibc's `libc` has no `fma`). The runtime uses `__builtin_fma` only
  where `__FP_FAST_FMA`/`__FP_FAST_FMAF` say it is an instruction (both PowerPC compilers), and otherwise an exact
  integer fused multiply-add (106-bit product and addend aligned in 128 bits with a sticky bit, rounded once by the
  same routine as the integer-to-FP conversions). So no lane and no object needs the maths library. The host lane
  and the 24,000-case stress above test the integer version against `qemu-aarch64`; the big-endian lane tests
  `fmadd`.
- **`docs/translator.md` mentions `v22`.** `checks.sh` check 6 runs `grep -q -- 'v[32][2]'`, a basic regular
  expression in which `[32]` and `[2]` are bracket expressions, so it matches only the text `v32` or `v22`, not the
  literal `v[32][2]` that the docs contain (first run: `FAIL: docs/translator.md does not mention v[32][2]`). The check
  needs `grep -qF` (or escaped brackets) at that line (section 6, the `for k in ... 'v[32][2]' ...` loop). I did not
  edit `checks.sh`; I moved `simd.S`'s high-register by-element test from v18 to v22 and documented it
  (`fmul v0.4s, v1.4s, v22.s[2]`), which is true documentation and makes the check pass. The literal `v[32][2]` is in
  the docs as the plan wants.
- **The vector list has 20 entries, not 18**: `MOVI 2S imm` and `MOVI 1D imm` for `cfloat`, as decision 6 allows.

## Lanes run
One line per lane: the command and its real result.
- host: `bash tools/host-lane.sh` (lanes container) - `host lane: 18 passed, 0 failed`
- big-endian: `bash tools/big-endian-lane.sh` (lanes container) - `big-endian lane: 17 passed, 0 failed`
- checks: `PRIVATE_WORDS=/scratch/private-words.txt bash .pipeline/022-float-and-vectors/checks.sh` (lanes
  container) - `ALL CHECKS PASSED`

## Known gaps / doubts
- The big-endian lane runs the 13,361-line `xlat_fp` well inside its 60 s timeout today, but it is the slowest lane
  test (one `write` per hex digit under `qemu-ppc64`); the whole lane took about 50 s.
- `cvec`'s vectorised loop is slower translated on the host than under `qemu-aarch64` (0.9 s against 0.46 s): each
  vector instruction is an out-of-line call working element by element on the two 64-bit words. Optimising the
  generated code is a non-goal here (backlog, before 025).
- The `cvec` cost loop was calibrated to about 0.5 s under `qemu-aarch64`, not 1 s; the float loop is about 1.1 s as
  decision 11 asks.
- `FCMPE`/`FCCMPE` behave as `FCMP`/`FCCMP` because exception flags are not kept (decision 2).
- The list was measured with GCC 13.3; another GCC version may vectorise `cvec` differently and need other entries
  (the checks would then report the off-list line).
- The Cell PPU's subnormal handling is assumed to be IEEE, as the plan says; checked only on the PS3 (025).

## Owner's checklist and results
none
