---
status: approved
ticket: 022
base_sha: 19c1df6
lanes: host, big-endian
round: 1
---
# 022: Floating point and vectors

## Goal
The translator handles the FP and SIMD register file: scalar floating point in single and double precision, FP and
SIMD loads and stores, and the vector instructions on a committed list taken from the test programs. Every result,
including NaN bit patterns, signed zeros and saturated conversions, matches the original under `qemu-aarch64`, bit
for bit, in the host and big-endian lanes. `docs/translator.md` records how the 128-bit registers are stored.

## Found while planning (verified in this session)
- `aarch64-linux-gnu-gcc` 13.3.0 at `-O2` on sample float and double code emits only scalar FP (`FADD`, `FMUL`,
  `FMADD`, `FCMP`/`FCMPE`, `FCSEL`, `FCVT`, `FCVTZS`, `FCVTZU`, `SCVTF`, `FSQRT`, `FABS`, `FMINNM`, `FRINTA`/`M`/`P`/`Z`,
  `FMOV`) plus `MOVI`. At `-O3` it vectorises simple loops with `ADD`, `FADD`, `FMUL`, `UMAX`, `SHL`, `DUP`, `MOVI`
  and element moves (`.4s`, `.8b`, `.16b`, `.2s`). So a list of a few dozen vector entries covers ordinary loops.
- Both lanes compile with `-std=c11`, which in GCC sets `-ffp-contract=off`: a separate multiply and add in the
  generated C are not fused into one host instruction. `__builtin_fma` is inline on `powerpc64` and with `ppu-gcc`
  (`fmadd`); on baseline x86-64 it calls `fma` from the C maths library, which the host lane links (`-lm`).
- `backlog.md` (from 004) says `long double` differs between the lane (16 bytes) and the PS3 (8). The translator
  never needs it: binary32 and binary64 are exact host types.

## Decisions (planner)
1. **Register storage.** `guest_cpu` gains `uint64_t v[32][2]`: `v[n][0]` holds bits 0 to 63 of register n, and
   `v[n][1]` holds bits 64 to 127. An element is read and written with shifts and masks on these two words, never
   through a byte view, so the same code works on both byte orders. Element i of size e bits sits at bit i*e, as the
   architecture numbers it. A load of a Q register puts bytes 0 to 7 (little-endian) in `v[n][0]` and bytes 8 to 15
   in `v[n][1]`. Every write to a B, H, S or D register, and every 64-bit vector result, zeroes the rest of the
   128 bits, as the architecture says. The FP registers live in the struct like `x[]`.
2. **FPCR and FPSR.** The translated program runs with FPCR = 0, as Linux starts it: round to nearest even, no
   flush-to-zero, no default-NaN mode, AH = 0. Exception flags (FPSR) are not kept. `MRS` and `MSR` of FPCR or FPSR
   stay unsupported, so a program that reads or changes them stops instead of running wrong.
3. **Floating-point values are bits.** Registers hold bits, and every FP helper in `guest.h` takes and returns
   `uint32_t` or `uint64_t`. Before any host arithmetic, a helper handles NaN inputs as the Arm pseudocode does
   (`FPProcessNaNs`, `FPProcessNaNs3`, including the operand order of the fused forms and the quieting of a signalling
   NaN). A result that is NaN for any other reason (inf - inf, 0 * inf, sqrt of a negative, and the fused forms'
   invalid cases) is the default NaN (`0x7fc00000`, `0x7ff8000000000000`). Only non-NaN values go through host
   `float` and `double`, whose IEEE round-to-nearest-even arithmetic gives the Arm result for add, subtract, multiply,
   divide, square root and fused multiply-add (`__builtin_fma`, `__builtin_fmaf`). `guest.h` stops with `#error`
   when `__FAST_MATH__` is defined, when `__FLT_EVAL_METHOD__` is not 0, or when `__STRICT_ANSI__` is not defined
   (an ISO mode such as `-std=c11`, which sets `-ffp-contract=off`; GCC ignores `#pragma STDC FP_CONTRACT`). The docs
   say so. No generated or runtime code uses `long double`.
   No maths library: the lanes keep their flags (no `-fno-math-errno`, and the big-endian lane links no `-lm`), so
   square root guards the value itself (`if (!(d >= 0)) ...; return __builtin_sqrt(d);`, measured to need no `sqrt`
   call on all three compilers) and the `FRINT` family works on the bits. Only host `gcc` may call `fma` and `fmaf`
   (baseline x86-64 has no fused multiply-add). The generated objects, the runtime object and the random test's object
   built with `powerpc64-linux-gnu-gcc` and `ppu-gcc` reference only `rt_` symbols and the C library functions the
   020 and 021 runtime already used.
   **Out-of-line helpers.** Every FP arithmetic, compare, conversion and rounding helper and every per-element vector
   helper is an `rt_` function defined in `runtime.c` (declared in `guest.h`), so the generated C only calls them.
   Bit moves (`FMOV`, `FABS`, `FNEG`, element moves, loads and stores) may stay inline. (The plan review measured
   30,000 words with inline FP helpers at 49 s host, 73 s `powerpc64`, 340 s `ppu-gcc`; out of line, 11 s and 19 s.)
4. **Scalar instructions** (binary32 and binary64; half precision stays unsupported):
   - `FMOV` (register, immediate, and to and from W and X registers, including the upper half `V.D[1]`)
   - `FADD`, `FSUB`, `FMUL`, `FDIV`, `FNMUL`, `FMADD`, `FMSUB`, `FNMADD`, `FNMSUB`, `FABS`, `FNEG`, `FSQRT`
   - `FMIN`, `FMAX`, `FMINNM`, `FMAXNM`, with -0 below +0 and the NaN rules of each
   - `FRINTN`, `FRINTA`, `FRINTP`, `FRINTM`, `FRINTZ`, `FRINTX`, `FRINTI` (the last two round to nearest even, as
     FPCR says), done on the bits or with exact host operations, without the C library
   - `FCMP`, `FCMPE`, `FCCMP`, `FCCMPE` (register and zero forms): equal 0110, less 1000, greater 0010, unordered 0011
   - `FCSEL`; `FCVT` between single and double (NaN quieted, payload kept or cut as the pseudocode says)
   - `FCVTNS`, `FCVTNU`, `FCVTAS`, `FCVTAU`, `FCVTPS`, `FCVTPU`, `FCVTMS`, `FCVTMU`, `FCVTZS`, `FCVTZU` to W and X:
     saturating, NaN to 0, and never a C cast of an out-of-range value (undefined behaviour). `FCVTZS` and `FCVTZU`
     also in their fixed-point forms
   - `SCVTF` and `UCVTF` from W and X, also fixed-point, rounded once. 64-bit integer to single precision must not
     round twice through double on any of the three compilers (the `ppu-gcc` target lacks `fcfids`); the tests
     include values where double rounding would give a different answer.
   - Unsupported: half precision, `FJCVTZS`, `FRINT32*`/`FRINT64*`, BFloat16, `FCVT` to or from H.
5. **FP and SIMD loads and stores.** `LDR` and `STR` of B, H, S, D and Q registers in every form 021 supports
   (unsigned offset, pre- and post-index, register offset with its extends, unscaled), `LDR` literal of S, D and Q, and
   `LDP`/`STP`/`LDNP`/`STNP` of S, D and Q (offset, pre, post; `LDNP`/`STNP` offset only). Rt and Rt2 are V
   registers here, so writeback with Rt or Rt2 numbered like Rn is valid (`ldr q0, [x0], #16`,
   `ldp d0, d1, [x0, #16]!`, which GCC emits); the only unpredictable case is a load pair with Rt == Rt2, which stays
   unsupported. `simd.S` tests a writeback whose Rt has Rn's number. Other
   SIMD loads and stores (`LD1` to `LD4`, `ST1` to `ST4`, the replicate forms) are allowed only through the list.
6. **The vector list.** Every Advanced SIMD instruction outside decisions 4 and 5 (vector forms, and scalar forms
   such as `ADD Dd` or `ADDP`) is supported only if its entry is on the list: one line per entry, exactly as
   `--stats` prints it (decision 10). The list lives in `recomp.py` as data, and `recomp.py --vector-list` prints it.
   `docs/translator.md` has the same lines between the lines `<!-- vector-list -->` and `<!-- /vector-list -->`.
   **The list is fixed here** (measured on a draft of `cvec.c` with the loops of decision 7, GCC 13.3 `-O3`; name and
   arrangement, the form as decision 10): `ADD 16B`, `ADD 4S`, `SUB 4S`, `MUL 4S`, `AND 16B`, `EOR 16B`, `ORN 16B`,
   `BIT 16B`, `BSL 16B`, `CMGT 4S`, `UMAX 16B`, `SHL 4S`, `SSHR 4S`, `MOVI 4S`, `ADDV 4S`, `FADD 4S`, `FMUL 4S` (vector)
   and `FMUL 4S` (by element). It may grow only by what `cfloat` and the tests' printing need (element moves such as
   `UMOV`, `INS`, `DUP`, `MOVI 2D`), to at most 30 entries; anything more stops and is reported. Wider coverage
   (16- and 64-bit integer and double vectors, widening and narrowing) is backlog for a later ticket. Each entry is implemented per element as the pseudocode says, and each is tested in `simd.S` and by the
   random test (decision 9). A word of an Advanced SIMD class that is not on the list stops as unsupported.
7. **Test programs** (written for this project):
   - Assembly, printing with the unchanged `print.inc` after moving values to X registers (`FMOV`, `UMOV`):
     - `fp.S`: every scalar instruction of decision 4 in both sizes. Operand sets include ±0, ±inf, the largest and
       smallest normal, the smallest subnormal, quiet and signalling NaNs with payloads (alone and in pairs), halfway
       cases for each rounding (0.5, 1.5, 2.5, -2.5), out-of-range and boundary values for every conversion (2^63,
       -2^63, 2^64, -1, NaN), fixed-point scales 1, 16, 32 and 64, and the double-rounding integers of decision 4.
       Each result is printed as bits, and each compare as NZCV.
     - `simd.S`: every list entry with at least three operand vectors whose lanes all differ, and the FP loads and
       stores of decision 5 in every form.
   - C, with `tiny.c` as in 021: `cfloat.c` at `-O2` (float and double arithmetic, conversions both ways, compares,
     `__builtin_sqrt`, `__builtin_fabs`, `__builtin_fma`, `__builtin_fmin`, `__builtin_floor` and friends, a small
     physics-style loop; prints bits in hex) and `cvec.c` at `-O3` (loops over 8-, 16-, 32- and 64-bit integers, float
     that GCC vectorises: 32-bit add, multiply-subtract, shift-xor, compare-select and bit ops, 8-bit add and unsigned
     max, float `k*a+b` and multiply, a 32-bit sum reduction, a struct copy and zeroing; each loop in a `noinline`
     function over 64-element arrays). Their flags are 021's without `-mgeneral-regs-only` and with `-fno-math-errno` (so the
     builtins are single instructions); `tiny.c` stays `-mgeneral-regs-only`. 021's C programs keep their flags.
   - The C programs are only the measured shape: 8-bit, 32-bit and float vectors. `regenerate.sh` builds them, and the lanes get `xlat_fp`, `xlat_simd`, `xlat_cfloat` and `xlat_cvec`. The
     expected output of every 020 and 021 test stays the same.
8. **Error tests:** `err_insn.S` uses a half-precision `FADD` (unsupported); new `err_vec.S` reaches a four-register
   `TBX`, which must not be on the list.
9. **Random differential test** (compile time recorded in the report; each compile must finish within 600 s): `tests/translator/fpgen.py <seed> <out.S>` writes an assembly program that runs, for
   every scalar instruction kind of decision 4 and every list entry, random cases whose operands come half from the
   special values of decision 7 and half from random bits, printing every result and NZCV. `checks.sh` runs it for
   seeds 1 and 2 (at least 5,000 printed lines each) under `qemu-aarch64`, translated on the host, and translated in
   the big-endian lane under `qemu-ppc64`; the three outputs must be equal.
10. **`--stats` for FP and SIMD.** The width column is the FP register size for scalar FP (`S`, `D`; `B`, `H`, `Q`
    also for loads and stores) and the arrangement for list entries (`8B`, `16B`, `4H`, `8H`, `2S`, `4S`, `1D`, `2D`;
    scalar Advanced SIMD forms use `1B`, `1H`, `1S`, `1D`). Forms: arithmetic, select, round and register moves
    `reg`; compares with zero `zero`; `FMOV` immediate `imm`; `FCVT` has the source size as its width and the destination size `s` or `d` as its form; FP to and from
    integer conversions `w`, `x`, `w-fix`, `x-fix`; `FMOV` to or from a general register `to-w`, `to-x`, `from-w`,
    `from-x`, with width `D1` for the upper half; loads and stores 021's form names. List entries choose their form
    from `vec`, `imm`, `elem`, `across`, `pair`, `widen`, `narrow`, `ldst` and say it in the docs.
11. **Cost, recorded not checked:** run time of a float loop (`cfloat`'s physics loop scaled to about a second under
    QEMU) and of a vectorised integer loop under `qemu-aarch64`, host and big-endian. Also the size and compile time
    of each new generated file with the three compilers.

## Non-goals
- Half precision, BFloat16, FP exception flags, rounding modes other than FPCR = 0, `long double` (128-bit quad, done
  in libgcc as integer code; 023 may meet it).
- Vector instructions not on the list; SVE; crypto; exclusives and atomics.
- Running on the PS3 (025). Denormal behaviour of the Cell's PPU is assumed to be IEEE and checked there.
- Optimising the generated code or the dispatch (backlog, before 025).

## Acceptance criteria (testable)
- [ ] `fp`, `simd`, `cfloat` and `cvec` under `qemu-aarch64` print their committed expected files; their translations
      print the same in the host lane (`host lane: 18 passed, 0 failed`) and the big-endian lane
      (`big-endian lane: 17 passed, 0 failed`).
- [ ] `--stats` on every test program ends `unsupported: 0`; it reports every scalar instruction of decision 4 in
      both sizes and the conversions in `w` and `x`, and every FP load and store form of decision 5.
- [ ] `recomp.py --vector-list` equals the docs' list; it has the 18 entries of decision 6 and at most 30 in all and no `TBX`; every vector line that
      `--stats` prints for `cfloat` and `cvec` is on it; every entry appears in `simd.S`'s `--stats` and in
      `fpgen.py`'s program.
- [ ] `fpgen.py` seeds 1 and 2: the three outputs are equal, at least 5,000 lines each.
- [ ] `err_insn` and `err_vec` stop with `recomp: unsupported instruction 0x<word> at 0x<addr>`, exit 3.
- [ ] Every generated file compiles with host `gcc`, `powerpc64-linux-gnu-gcc` and `ppu-gcc` (`-std=c11 -O2 -Wall
      -Wextra -Werror`); the PowerPC objects reference only `rt_` symbols; 20,000 random words, now including FP and
      SIMD classes, compile.
- [ ] The expected output of every 020 and 021 test is unchanged; regeneration gives the same bytes.
- [ ] `docs/translator.md` has a section "Floating point and vectors" (storage, FPCR, NaNs, the list, compile flags).
- [ ] Every check in `checks.sh` passes.

## Files in scope
- `translator/recomp.py`, `translator/runtime/guest.h`, `translator/runtime/runtime.c`
- `tests/translator/src/{fp,simd,err_insn,err_vec}.S`, `tests/translator/csrc/{cfloat,cvec}.c`,
  `tests/translator/fpgen.py`, `tests/translator/regenerate.sh`
- `tests/translator/generated/*.c` (regenerated; 020's and 021's may change only if the translator's output for
  them changes), `tests/translator/expected/{fp,simd,cfloat,cvec}.txt`
- `tests/{host,big-endian}/xlat_{fp,simd,cfloat,cvec}/main.c` and `.expected`
- `docs/translator.md`

## Steps
1. Register file, FP helpers with NaN handling, conversions and rounding in `guest.h`; decode and generate scalar FP
   and FP loads and stores in `recomp.py`.
2. `fp.S` and the FP parts of `simd.S`; compare with `qemu-aarch64`.
3. `cfloat.c` and `cvec.c`; take the list from `--stats`; implement each entry; finish `simd.S`.
4. `fpgen.py`; run seeds 1 and 2 against QEMU until equal.
5. Error tests, `regenerate.sh`, lanes, docs, cost record, `checks.sh`.

## Edge cases
- Byte order: Q loads and stores and element access on the big-endian host; FMOV to and from `V.D[1]`.
- NaN: which operand's NaN wins; signalling NaN quieted; default NaN for invalid operations; sign of NaN after
  `FNEG`, `FABS` and the negated fused forms (as the pseudocode: `FNMADD` negates its operands before NaN handling).
- `FNMUL` negates after the multiply (FPCR.AH = 0), so a NaN result, the default NaN included, has its sign flipped.
- Signed zero: `FMIN(-0, +0)`, `x + -x`, `FRINT` of -0.4, `FNMUL` of zero.
- Conversions: saturation at both ends, NaN to 0, -0.0 to unsigned, ties for `FCVTNS` and `FCVTAS`, fixed-point scale
  64, 64-bit integers to single precision.
- Subnormal inputs and results; host flush-to-zero must not be on.
- Writes to S and D registers zero the upper bits; 64-bit vector forms zero the upper half.

## Lanes and checks
- host: `bash tools/host-lane.sh` ends `host lane: 18 passed, 0 failed`.
- big-endian: `bash tools/big-endian-lane.sh` ends `big-endian lane: 17 passed, 0 failed`.
- `PRIVATE_WORDS=<list> bash .pipeline/022-float-and-vectors/checks.sh` ends `ALL CHECKS PASSED` (in the lanes
  container on the owner's Mac).

## Checks for the owner
none

## Plan review triage
The adversary's review (`00-plan-review.md`, verdict PLAN_CHANGES) was accepted in full:
- **F1 (major), maths library calls:** decision 3 now guards square root on the value and does `FRINT` on the bits;
  `checks.sh` also checks the runtime and `fpgen` objects on both PowerPC compilers.
- **F2 (major), compile time:** FP and per-element helpers are out of line in `runtime.c` (decision 3); `fpgen`
  compiles have a 600 s limit and their times are recorded.
- **F3 (major), unbounded list:** instead of splitting the ticket, `cvec.c` was narrowed and measured: 18 entries,
  now fixed in decision 6, at most 30 with `cfloat` and printing. Wider vectors go to the backlog.
- **F4 (major), writeback rule:** decision 5 states the SIMD&FP rule and adds a test.
- **F5 to F9 (minor, nit):** `guest.h` requires `__STRICT_ANSI__`; `FCVT`'s width is its source; the `long double`
  check ignores comments; `FNMUL` NaN sign is an edge case; `LDNP`/`STNP` are checked in `--stats`.
