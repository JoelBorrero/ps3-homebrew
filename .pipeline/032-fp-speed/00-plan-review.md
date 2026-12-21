---
verdict: PLAN_CHANGES
round: 1
---
# 032 plan review (adversary, plan mode)

What I read: `01-plan.md`, `checks.sh`, `AGENTS.md`, `.pipeline/README.md`, `translator/runtime/runtime.c` (FP section),
`translator/runtime/guest.h`, `translator/recomp.py` (`decode_fp`, `--count`), `docs/translator.md` ("Floating point
and vectors", "Counting (027)"), `tests/translator/regenerate.sh`, `tests/translator/fpgen.py`, `tools/host-lane.sh`,
`tools/big-endian-lane.sh`, `tests/switch-host/xlat_breakout_count/`, `apps/breakout/Makefile`.

Probes I ran in the lanes container (scratch files only, no lanes and no repo builds):
- QEMU is `qemu-ppc64 8.2.2`. A 20-instruction loop (`li`, `mtctr`, 5 x `addi addi bdnz`, `li li sc`) logs exactly 20
  `Trace` lines with `-one-insn-per-tb -d exec`, and the same with `,nochain`. A 17-instruction `bl`/`blr` loop logs
  17. Without `-one-insn-per-tb`, `-d exec` also prints `Linking TBs ...` lines.
- With logging on, QEMU runs about 1.1 million PPC instructions a second in this container, and the log takes 71
  bytes per instruction (2.95 M instructions: 2.7 s piped, 4.9 s and 209 MB written to a file).
- The instruction count of a static glibc program depends on the environment and on the program's path:
  `puts("hi")` runs 106,299 instructions under `env -i`, 109,817 with the container's environment, 110,274 with one
  3000-byte variable added and 106,550 from a longer path.
- `/usr/bin/time` is not installed in the container. Bash's `time` with `TIMEFORMAT='%U %S'` works.
- `aarch64-linux-gnu-gcc` with `CFLAGS_LIBC` compiles `__builtin_sqrtf(x)` to `fcmp s0,#0.0; bpl; b sqrtf`, a call
  into libm. `__builtin_sqrtf(x*x+y*y)` is a bare `fsqrt`, and `x*x+y*y` is not fused, so `-std=c11` contraction
  is off.
- A scratch file holds `f_arith` and two `rt_` wrappers copied from runtime.c, plus 300 chunk-like callers in the
  same translation unit, the way the lane tests include runtime.c. GCC 13 at `-O2` (`-mcpu=cell` and x86-64)
  inlines some of the calls and turns the rest into 132 calls to the generic `f_arith`. Almost none go to
  `rt_fadd_s`.

## Findings

### 1. major: result-first `f_muladd` is unsound on the x86-64 host lanes
Location: plan, "Acceptance criteria", first bullet; `translator/runtime/runtime.c:494-524` (`f_muladd`, the
`#if !(defined(__FP_FAST_FMA) && defined(__FP_FAST_FMAF))` branch).

The rule "a NaN input always gives a NaN result" holds for an IEEE fused multiply-add instruction. On the host lane
and the switch-host lane (x86-64 `gcc -O2`, no `-mfma`), `__FP_FAST_FMA` is not defined. There `f_muladd` does no
single host operation. It goes through `f_fma_int`, which uses `f_unpack`, and `f_unpack` reads a NaN or an infinity
as a large finite number. It also has two shortcuts that skip the addend: `f_isinf(a)` returns `a`, and `f_iszero(a)`
returns the product alone.

Failing scenario: `FMADD s0, s1, s2, s3` with s3 = `0x7fc00123` (a quiet NaN addend) and s1, s2 = 1.5. Run "result
first", the x86 path reaches `f_fma_int(a = NaN, ...)` and returns a finite or infinite value. That value is not a
NaN, so the fast path returns it, while QEMU prints `0x7fc00123`. fpgen hits this case often: about 7% of cases have
a NaN addend with a finite product. Checks step 4 would catch it, but only after a wasted code round.

Change: apply result-first to the fused form only in the `__FP_FAST_FMA` branch (`__builtin_fma`/`fmaf`, which is
the PPU's `fmadd`/`fmadds`). Keep today's order in the integer branch. State in the plan that on x86-64 the fused
form gets no fast path.

### 2. major: result-first `f_sqrt` brings back the libm call that the guard prevents
Location: plan, first acceptance criterion ("`f_sqrt` ... do the host operation first");
`translator/runtime/runtime.c:526-543`; docs/translator.md, "No maths library".

`-std=c11` leaves `-fmath-errno` on. Without the `x >= 0` guard, GCC compiles `__builtin_sqrt(x)` to a hardware
square root plus a branch to libm's `sqrt` for negative inputs. I confirmed the AArch64 form above (`b sqrtf`), and
x86-64 and PowerPC GCC do the same. The host lane links `-lm`, so it would hide this. The big-endian lane (`-static`,
no `-lm`), the fpgen builds in checks step 4 and the PPU build would fail to link, or would depend on libm, which the
docs forbid.

Failing scenario: `f_sqrt` becomes `r = __builtin_sqrt(x); if (!isnan(r)) return r; ...`. Then `tools/big-endian-lane.sh`
fails with `undefined reference to 'sqrt'`.

Change: drop square root from the result-first list. Today's code is already "one NaN test, one compare, sqrt", and
the guard is what keeps libm out. If anything changes, write `if (x >= 0) return sqrt(x);` first, with NaN and
negative inputs both falling to the slow path. That is still exact: `sqrt(-0)` is `-0` and passes `x >= 0`.

### 3. major: the measuring run writes gigabytes, and the plan sets no size for cfbench
Location: plan, `tools/fpcost.sh` bullet ("`-d exec -D <log>`"); `cfbench` bullet ("runs in well under a second on
the host").

A logged run costs 71 bytes and about 0.9 µs per PPC instruction in this container. The "well under a second on the
host" bound allows hundreds of millions of instructions. For example, 100 M PPC instructions in the "before" build
means a 7 GB log and about 90 s, written twice (before and after) on the owner's Mac, plus the checks run. The plan
does not limit this at all.

Change:
- Size cfbench by its PPC count, not by host time: for example at most about 20 M instructions in the base build.
  fpcost should fail if a run goes past a stated cap.
- Never write the log to a file. Pipe it into a counter, for example
  `env -i qemu-ppc64 -one-insn-per-tb -d exec -D /dev/stderr ./prog 2>&1 >/dev/null | grep -c '^Trace'`. That form
  works: I used it above.

### 4. major: the fixed 1.3x gate rests on an unmeasured premise ("called out of line")
Location: plan, "Goal" and "Target"; `checks.sh` step 6.

The lane tests and `apps/breakout/source/guest.c` include `runtime.c` and the generated C in one translation unit, so
GCC may inline `rt_fadd_s` and the rest. In my scratch reproduction, GCC inlined some call sites and sent the rest to
a generic, not constant-folded `f_arith` (132 calls). The "before" cost is therefore a mix that nobody has measured.
In the fully inlined case, the non-NaN path of today's FADD S is about 23 PPC instructions against about 15 for the
proposed inline form. That saves about a third per FP instruction, far less than the plan expects. cfbench also has
its non-FP guest code (loads, stores and loop control, each costing several PPC instructions) and about 106 k
instructions of glibc start-up, which dilute that saving. Whether the program as a whole reaches 1.3x is unknown,
and the author picks the benchmark mix. A fixed gate invites tuning cfbench toward FP density until it passes.

Failing scenario: step 2 gives a "before" where GCC already inlined most helpers. The after/before ratio comes out
at 1.15, and checks step 6 fails with no defect in the code. That costs up to 3 rounds and then goes back to the
owner.

Change:
- Take the "before" number in step 2 and record in `02-impl-report.md` how many `bl rt_f*`/`bl f_arith` calls the
  base `xlat_cfbench` object has (`powerpc64-linux-gnu-objdump -d`).
- Fix cfbench's content before measuring: for example, its source is final after step 1 and is not edited after
  step 2.
- Make the gate per FP instruction (see finding 5), or make 1.3x a target that is reported, with the hard gate only
  "after < before". Let the owner decide; do not let the implementer re-tune cfbench to pass.

### 5. major: the "per-FP-instruction cost" has no denominator once the inline forms land
Location: plan, `fpcost.sh` bullet ("prints the guest FP instruction count from the `--count` build");
`translator/recomp.py:2264` (`COUNT_HELPER = re.compile(r'\b(rt_(?:f|icvtf_|v_|syscall)\w*)\(')`).

`--count` counts guest instructions per object file, not per opcode. FP instructions show only as calls to `rt_f*`
helpers. After this ticket the generated C calls `g_fadd_s` and the other inline forms. `COUNT_HELPER` does not match
them, and their slow-path `rt_` calls inside `guest.h` are not counted either. The working tree's `--count` build,
and the committed `xlat_cfbench_count.expected`, will therefore no longer show the hot FP instructions. FMOV, FNEG,
FCSEL, FP loads and stores were never counted.

Failing scenario: fpcost divides by the working tree's helper total, which now leaves out FADD, FSUB, FMUL, FDIV and
FCMP. The docs then report a per-FP-instruction cost that is several times too high, and nobody can reproduce it.

Change:
- Define the denominator as the base_sha `--count` build's sum of `rt_fadd_*`, `rt_fsub_*`, `rt_fmul_*`, `rt_fdiv_*`
  and `rt_fcmp_*` calls. That equals the executed guest instructions of the inlined kinds; FCCMP counts only when it
  is evaluated.
- Define the reported figure as (before − after) / that count, the PPC instructions saved per inlined guest FP
  instruction, next to before/after totals.
- Say in the docs that the 032 `--count` output no longer lists the inlined forms. That matters for the backlog item
  this test closes ("the helper-counting form is untested for FP"): only FSQRT, FCVT, SCVTF and the like remain as
  counted helpers, so cfbench should use at least one of them.

### 6. major: checks step 5 always passes, because `/usr/bin/time` does not exist in the container
Location: `checks.sh:83-91` (`ctime`).

In the container, `{ /usr/bin/time -f '%U %S' gcc ... 2>&1 >/dev/null; } | tail -n 1 | awk '{print $1 + $2}'` sees
bash's "No such file or directory" line. awk turns that into `0`, so `best` is 0 for both base and now, and
`0 <= 1.5*0 + 0.05` passes. The compile-time criterion is never tested.

The same function also ignores a failed gcc. With GNU time, the format line still comes last, so a compile error is
timed and passes.

Fix:
- Use the shell keyword: `TIMEFORMAT='%U %S'; t=$( { time gcc ... -o "$L/ct.o" "$L/ct.c" >/dev/null 2>"$L/ct.err"; } 2>&1 )`.
- Check gcc's exit status.
- Fail if `t` is empty or not above 0.

### 7. minor: fpcost's count is not deterministic unless the environment and path are fixed
Location: plan, `fpcost.sh` bullet ("The tool is deterministic"), and "Edge cases"/"Determinism".

The static glibc start-up scans the environment and argv, so the total moves with them: 106,299, then 109,817, then
110,274 instructions for the same binary, and 106,550 from a longer path. fpcost builds in `mktemp` folders, whose
names are random.

Failing scenario: the owner reruns fpcost in a different shell, or from a different temporary path. The totals in
`docs/translator.md` do not reproduce. The ratio moves only slightly, but the docs claim exact numbers.

Change: run both builds under `env -i`, from a fixed working directory and with a fixed program name (for example
`cd "$w" && env -i qemu-ppc64 ... ./cfbench`). Print the start-up count of an empty `main` once, so readers can
subtract it.

### 8. minor: cfbench's `__builtin_sqrtf` is a libm call under `CFLAGS_LIBC`
Location: plan, cfbench bullet ("`sqrtf` comes from `__builtin_sqrtf`, which GCC emits as `FSQRT`");
`tests/translator/regenerate.sh:29` (`CFLAGS_LIBC` has no `-fno-math-errno`, unlike `CFLAGS_FP`).

As probed above, `__builtin_sqrtf(x)` becomes `fcmp; bpl; b sqrtf` unless GCC can prove x ≥ 0.

Failing scenario: cfbench takes `sqrtf(len2)`, where `len2` comes through a value GCC cannot prove non-negative. The
static link then pulls `sqrtf` from glibc's libm.a, or fails without `-lm`, and recomp meets a library function it
does not replace.

Change: write the argument so GCC can prove it non-negative (`dx*dx + dy*dy`, which I checked compiles to a bare
`fsqrt`), or guard it (`x >= 0 ? __builtin_sqrtf(x) : 0`). Then check with `aarch64-linux-gnu-objdump` that the ELF
has no `sqrtf`. Do not add `-fno-math-errno` to `CFLAGS_LIBC`, because that would change the other LPROGS' generated
C.

### 9. minor: the PPC counting method needs a `^Trace` filter, and the calibration must cover indirect branches
Location: plan, `fpcost.sh` bullet ("one log line per instruction").

On QEMU 8.2.2, `-one-insn-per-tb -d exec` gives exactly one `Trace` line per executed instruction, including
`bl`/`blr`/`bdnz` and `sc`. No `nochain` is needed: `-one-insn-per-tb` sets `CF_NO_GOTO_TB`, and indirect jumps are
logged by `lookup_tb_ptr`.

There are two weak points:
- Without `-one-insn-per-tb`, or if QEMU's chaining rules change, the same `-d exec` also prints `Linking TBs` lines.
  "Count log lines" would then be wrong, and the calibration might not show it if its loop is too simple.
- A loop of straight-line `addi` instructions does not exercise the indirect-jump path, which is what the generated
  code's dispatch (`bctrl` through function pointers) uses.

Change:
- Count only `^Trace` lines.
- Make the calibration program include a `bl` and a `blr`, an indirect `mtctr`/`bctrl` and a syscall, with a known
  total. My 17-instruction example above is one such program.
- Put the calibration assembly inside fpcost.sh as a heredoc. A separate `.S` file would fail the scope regex of
  checks step 9.

### 10. minor: the plan says the helpers are called "out of line", which is not true for the lane builds
Location: plan, "Goal" ("the generated C calls it out of line"); docs/translator.md, "Values are bits".

As finding 4 shows, including runtime.c in the same translation unit lets GCC inline the `rt_` helpers wholly or
partly. The docs and the 032 section should describe what was measured. They should not say that each FP instruction
"is a call". Otherwise the per-FP-instruction cost in the docs explains the wrong mechanism.

Change: one sentence in the 032 docs section, backed by the objdump call counts from finding 4.

### 11. nit: the fpcost ratio line format is not specified
Location: `checks.sh:96`: `awk '/^ratio:/ {print $2}'`.

If fpcost prints `ratio before/after: 1.42`, `$2` is `before/after:` and the check fails. Fix the format in the plan:
`ratio: <before/after>`, with before divided by after.

### 12. nit: the PPU compile is untested where it matters
Location: `checks.sh` step 7.

Breakout has no FP, so its PPU build only parses the new `static inline` bodies. ppu-gcc never generates code for
them. The disassembly paragraph needs a ppu-gcc object of the inline forms anyway. Have fpcost, or the implementer's
step 4, compile a small file that calls each `g_f*` with ppu-gcc's flags (`-std=c11 -O2 -Wall -Wextra -Werror
-mcpu=cell`), and record its result in the report.

### 13. nit: "at most about 8 lines" is not checkable
Location: plan, inline fast path bullet. No check enforces it. The compile-time gate (once fixed, finding 6) is the
real limit, so say that instead.

## Answers to the specific questions
- **"A non-NaN host result implies non-NaN inputs and equals the Arm result"**:
  - **Add, sub, mul, div (S and D, x86-64 SSE and PPU FPU):** true. Every IEEE operation with a NaN operand returns
    a NaN. Neither host has excess precision (guest.h refuses `__FLT_EVAL_METHOD__ != 0`). `fadds`, `fmuls` and
    `fdivs` round once to single, and SSE `addss` and the others do too.
  - **Division by zero:** gives ±inf on both, as on Arm, and DZ is not kept.
  - **FNMUL:** the XOR after the call (`recomp.py`, FNMUL) still flips the sign of any result, the default NaN
    included, so `g_fmul` plus the XOR is exact.
  - **FMSUB, FNMADD and FNMSUB:** the negations are applied to the operand bits before the call, so they are
    unchanged.
  - **Fused multiply-add:** true only where the host has a fused instruction (finding 1). With FMA hardware, inf·0
    with a quiet NaN addend gives a NaN, which goes to the slow path, and that path returns the default NaN. Correct.
  - **Square root:** `sqrt(-0) = -0` is not a NaN, so it is correct, but the libm problem remains (finding 2).
  - **GCC folding** (`x*1.0`, `x-0.0` without `-fsignaling-nans`): it can only produce a NaN from a NaN, which still
    goes to the slow path, so it is safe.
- **FCMP fast path:** exact. `<`, `==` and `>` on host values give 8, 6 and 2. `-0 == +0` gives 6. Any NaN makes all
  three false, and the slow path gives 3. FCCMP keeps `rt_fcmp_*`.
- **Contraction:** off. guest.h requires `__STRICT_ANSI__`, so `-ffp-contract=off` applies, including on ppu-gcc and
  the BE gcc (I confirmed on aarch64 that `x*x+y*y` is not fused). Excess precision is refused by guest.h. No risk
  found.
- **`-d exec` as a counter on QEMU 8.2:** sound with `-one-insn-per-tb`. Chained TBs are not a problem, and `nochain`
  is not needed. Count `^Trace` only, and pipe the log (findings 3 and 9).
- **1.3x:** plausible but unproven, because the "before" is partly inlined (finding 4). Measure first.
- **1.5x compile-time bound:** measurable with bash's `time` (millisecond resolution). As written it is vacuous,
  because `/usr/bin/time` is missing (finding 6). The image is amd64 on an arm64 Mac, so CPU times are emulated and
  noisy. Best-of-3 plus the 0.05 s slack is acceptable.
