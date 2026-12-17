---
verdict: PLAN_CHANGES
round: 1
---
# Plan review: 022 Floating point and vectors

Reviewed `01-plan.md` and `checks.sh` at `5a10ea2` against `AGENTS.md`, `docs/plan.md` (row 022, F7), `docs/translator.md`,
the 020 and 021 summaries, `backlog.md` and the current `translator/` sources. Experiments ran in the lanes container
(`ps3-homebrew-lanes`, linux/amd64 on the owner's Mac) in a scratch folder outside the repo.

## Measured
- Contraction: `a*b+c` (also across two statements on struct fields) gives no `fmadd` with `-std=c11` on
  `powerpc64-linux-gnu-gcc -mcpu=cell` 13.3 and `ppu-gcc` 13.2, and 2 fused ops each with `-std=gnu11`. The plan's
  claim holds for the lanes. All three compilers define `__FLT_EVAL_METHOD__ 0` and `__STRICT_ANSI__ 1` under `-std=c11`.
- `(float)int64_t` and `(float)uint64_t` on both PowerPC compilers: `fcfid` + `frsp` with GCC's sticky-bit fix-up
  first (`sradi 53` / `or` / `rldicr`), so a C cast rounds once. No libgcc call for int64/uint64 to and from double.
  (The planned double-rounding test values are still worth keeping.)
- **libm references** at `-std=c11 -O2` (the lanes' flags, math-errno on): `__builtin_sqrt`/`__builtin_sqrtf` reference
  `sqrt`/`sqrtf` on all three compilers; `__builtin_floor`, `trunc`, `rint`, `nearbyint` reference libm on both
  PowerPC compilers; `__builtin_fma`/`fmaf` are `fmadd(s)` on PowerPC and calls to `fma`/`fmaf` on x86-64.
  A sqrt helper guarded with bit tests (`(a & 0x7fff...) > 0x7ff0...`, sign bit) **still** references `sqrt` on all
  three. A guard on the double value itself, `if (!(x >= 0)) ...; return __builtin_sqrt(x);`, removes the call on all
  three. `__attribute__((optimize("no-math-errno")))` and `#pragma GCC optimize("no-math-errno")` do not.
- `cvec` size: a draft `cvec.c` following decision 7 literally (add, sub, mul, min, max, compare-select, zeroing,
  sum and max reductions over u8/s8/u16/s16/u32/s32/u64/s64/float/double, shifts, and/or/not, a struct copy and one
  widening loop) at `-O3` with the plan's flags uses **about 104 distinct vector (mnemonic, arrangement) pairs**
  (46 mnemonics), including `LD1R`, `EXT`, `UZP1`, `UMULL/UMULL2`, `SXTL/UXTL(2)`, `SSHL/USHL`, `BSL/BIT`, `ADDV`,
  `SMAXV/UMAXV`, `ADDP`, `FCMGT`, `MVNI`, `ORN`, `CMHI`.
- Compile time, proxy of generated code (30,000 words in 1,024-word chunks of the real chunk shape; 13% of the words
  call FP helpers written as planned: static inline, NaN processing, memcpy bit casts, default-NaN replacement):

  | | integer only | 13% FP, helpers inline | 13% FP, helpers `noinline` |
  |---|---|---|---|
  | host `gcc` | 13.6 s | 49.4 s | 10.6 s |
  | `powerpc64-linux-gnu-gcc` | 22.6 s | 72.6 s | 19.2 s |
  | `ppu-gcc` | 109 s | 340 s | not run |

## Findings

### [major] The plan's sqrt (and round) helpers pull in libm; the big-endian lane and check 5 will fail
- Where: 01-plan.md Decision 3 ("square root ... host `float` and `double`"; "objects ... reference only `rt_`"), Decision 4 (`FSQRT`).
- Why: measured above. With the lanes' flags (no `-fno-math-errno`), `__builtin_sqrt` keeps an errno call path
  to `sqrt` unless the compiler can prove the argument is not negative, and bit-pattern guards do not prove it. The
  big-endian lane links `-static` with no `-lm`, so `xlat_fp`/`fpgen` fail to link; check 5 flags `sqrt` in the
  `ppu-gcc` object. The tempting "fix" (add `-lm` to the big-endian lane or `-fno-math-errno` to the lane flags) is
  out of scope and would hide the PS3 build's problem.
- Suggested change: say in Decision 3 how the square root avoids libm: after the NaN and negative cases are handled
  on the bits, call `__builtin_sqrt(d)` behind a guard on the double value (`if (!(d >= 0)) return default NaN;`),
  which measured clean on all three compilers, or compute a correctly rounded square root on the integer bits. Add a
  check that `nm -u` of the **runtime** object and of `fpgen`'s object on both PowerPC compilers lists only `rt_`
  symbols (today check 5 covers only the test programs' generated objects, and `runtime.c` is never checked).
  Keep `FRINT*` off `__builtin_floor`/`trunc`/`rint` (they also call libm on PowerPC); the plan already says so.

### [major] Inline FP helpers make the generated C 3 to 4 times slower to compile; check run time unbounded
- Where: Decision 3 ("every FP helper in `guest.h`"), Decision 9 (fpgen at least 5,000 lines per seed, compiled
  with host and PowerPC GCC), check 5 (`ppu-gcc` on all 14 programs).
- Why: 021 already measured 56.7 s of `ppu-gcc` for ten integer tests. The proxy shows inline FP helpers add 3.6x on
  host GCC and 3.1x on `ppu-gcc` (340 s for 30,000 words, 13% FP). `fpgen` at 5,000 printed lines is plausibly
  50,000 to 100,000 words with a higher FP share than the proxy, and every vector entry expands to 2 to 16 inlined
  helper bodies; two seeds on two compilers could take 5 to 15 minutes before anything runs, every time any of the
  three parties runs `checks.sh`. This is the same class of risk 021's review found.
- Suggested change: put the FP and per-element vector helpers out of line (as `rt_` functions in `runtime.c`, or
  `static` with `__attribute__((noinline))` in `guest.h`), keeping only bit moves inline; the proxy then compiles at
  integer-code speed (10.6 s host, 19.2 s PowerPC). Record speed later in the cost note. Also add to Decision 11 a
  measured bound: the generated size and compile time of `fpgen` for one seed with each compiler, recorded before
  step 4 finishes, with a stated limit (for example under 60 s per compile in the lanes container) and a fallback
  (fewer cases per entry) if it is exceeded.

### [major] The 80-entry cap will very likely be hit, and the vector list is not committed in the plan
- Where: Decision 6 (at most 80 entries, "if the C programs need more, stop and report"), Decision 7 (`cvec`'s loop
  list), acceptance criterion 3, `docs/plan.md` F7 ("A committed list of instructions").
- Why: a `cvec.c` written to Decision 7's description uses about 104 vector entries at `-O3` (measured). The plan
  therefore either stops mid-ticket or the implementer quietly trims `cvec.c` until it fits, which makes "taken from
  the test programs" circular. F7 asked for a committed list; this plan commits only a cap. With the full scalar FP
  set, every FP and SIMD load and store form, two C programs, `fpgen` and the docs, 46 vector mnemonics (each with
  NaN rules for the FP ones, and the subtle ones `SSHL`/`USHL` with negative counts, `EXT`, `UZP1`, widening and
  narrowing, `LD1R`) is too much for one ticket next to 020 and 021.
- Suggested change (either):
  1. Commit the list in the plan now: write the draft `cvec.c` (its loop list in Decision 7: element types and
     operations), run `--stats`-equivalent `objdump` counting, and put the resulting entries (or a cap set above the
     measured number) in Decision 6. Keep `fpgen`/`simd.S` coverage per entry.
  2. Or split: 022 keeps scalar FP, FP and SIMD loads and stores, and only the vector entries `cfloat` at `-O2`
     needs (`MOVI`, `DUP`, `INS`, `UMOV`, `FMOV` element forms: around 10); a new ticket takes `cvec` and the
     vector list. That needs the owner's change to `docs/plan.md`'s row 022 (as F7 did), so say so in the plan.

### [major] "Unpredictable cases follow 021's rules" would reject valid SIMD&FP writeback loads and stores
- Where: Decision 5.
- Why: 021 treats integer `LDR`/`STR` with writeback and `Rn == Rt` (and `LDP` with `Rn == Rt/Rt2`) as unsupported.
  For SIMD&FP loads and stores Rt and Rt2 are V registers and Rn an X register or SP, so there is no overlap and no
  unpredictable case (ARM DDI 0487, LDR/STR (immediate, SIMD&FP), LDP/STP (SIMD&FP)). Applied by register number,
  021's rule would make `ldr q0, [x0], #16` or `ldp d0, d1, [x0, #16]!` stop as unsupported, and GCC emits these
  forms in vector loops. Only `LDP`/`LDNP` (SIMD&FP) with `Rt == Rt2` is CONSTRAINED UNPREDICTABLE.
- Suggested change: state the rule in Decision 5: SIMD&FP writeback forms are supported for any Rt and Rn; the only
  unsupported case is a SIMD&FP load pair with `Rt == Rt2`. Add one `simd.S` case with `Rt` and `Rn` of the same
  number with writeback (pre and post, single and pair).

### [minor] Contraction off is assumed, not enforced
- Where: Decision 3 ("must be compiled with `-ffp-contract=off` (which `-std=c11` implies)").
- Why: measured: `-std=gnu11` on both PowerPC compilers fuses `a*b` and `+c` into `fmadd`, even across two
  statements on `cpu` fields. The lanes use `-std=c11`, but 025's PS3 build (PSL1GHT makefiles) may not, and nothing
  would notice.
- Suggested change: in `guest.h`, `#error` unless `__STRICT_ANSI__` is defined (set by `-std=c11`, not `gnu11`)
  or the build defines an explicit `GUEST_FP_CONTRACT_OFF` it promises to pair with `-ffp-contract=off`. GCC ignores
  `#pragma STDC FP_CONTRACT`, so do not rely on it.

### [minor] `FCVT` width/form names are ambiguous; `need FCVT S d` may be unsatisfiable
- Where: Decision 10 ("width is the FP register size"; "`FCVT` the destination size `s` or `d`"), `checks.sh`
  `need FCVT S d; need FCVT D s`.
- Why: if width is the destination register's size (as for every other instruction), `FCVT S d` can never appear.
- Suggested change: say that for `FCVT` the width is the source size.

### [minor] `checks.sh` greps for the phrase `long double` in comments
- Where: `checks.sh` check 1, `grep -rn 'long double' translator tests/translator`.
- Why: a natural comment in `guest.h` or `fpgen.py` ("no long double") fails the check without any use of the type.
- Suggested change: match code only, e.g. `grep -rnE '\blong[[:space:]]+double\b' ... | grep -vE '^[^:]+:[0-9]+:[[:space:]]*(/?\*|//|#)'`,
  or tell the implementer to avoid the phrase.

### [minor] NaN sign after `FNMUL` not in the edge cases
- Where: Edge cases, "NaN".
- Why: with FPCR.AH = 0 the pseudocode negates `FNMUL`'s result after `FPMul`, so a NaN result (including the default
  NaN) has its sign flipped; this differs from the negated fused forms, which negate operands first.
- Suggested change: add `FNMUL` with NaN operands and with `0 * inf` to `fp.S`'s operand sets and the edge cases.

### [nit] `LDNP`/`STNP` are only checked in the docs, not in `--stats`
- Where: Decision 5, check 2.
- Suggested change: `need LDNP $w off; need STNP $w off` for `S D Q`, or drop them from Decision 5.

## Verdict
PLAN_CHANGES: settle the square-root/libm route, move FP helpers out of line (or bound compile time), commit the
vector list or split the ticket, and fix the SIMD&FP writeback rule. The rest of the semantics (register storage,
FPCR = 0, NaN processing, default NaN, saturating conversions, single rounding of 64-bit integers) is sound and
matches ARM DDI 0487 and the measured compiler behaviour.
