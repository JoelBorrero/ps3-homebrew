---
verdict: APPROVE
round: 1
---
# Code review

Reviewed `git diff 17b96d2 -- . ':(exclude).pipeline/032-fp-speed'` and the untracked files (11, all in scope).
checks.sh was not rerun (it passed for the implementer; the owner's Mac is slow). Targeted runs only, all in the
lanes container, nothing written in the repo (`git status` unchanged after the runs).

## Lanes run again
- host: `bash tools/host-lane.sh tests/host/xlat_fp tests/host/xlat_cfbench tests/host/xlat_cfbench_count` -
  `host lane: 3 passed, 0 failed`.
- big-endian: `bash tools/big-endian-lane.sh tests/big-endian/xlat_cfbench tests/big-endian/xlat_fp` -
  `big-endian lane: 2 passed, 0 failed`.
- switch-host: not rerun (no switch-host file changed; checks.sh run 2 passed it).
- fpgen seed 7 (not one of the plan's seeds): QEMU, host and big-endian outputs identical (6264 lines); the
  translation used every inline form (`g_fadd_s` ... `g_fcmp_d`) and still `rt_fmul_*` for FNMUL and `rt_fcmp_*`
  for FCCMP.
- Extra differential probe (outside the repo): a program over 20 single and 18 double special values (both zeros,
  min subnormals, max finite, both infinities, quiet NaNs with payloads, signalling NaNs of both signs, 0.5+ulp, 3.0,
  min normal) that prints `rt_fadd/fsub/fmul/fdiv/fcmp` of every pair and `rt_fmuladd` of every triple (14,556
  lines, so every inf x 0 + qNaN / sNaN combination), built once against base's `runtime.c` (git archive 17b96d2)
  and once against the working tree's, which also checks each `g_f*` against its `rt_f*`:
  - host gcc (integer FMA branch): base == new, 0 inline mismatches.
  - powerpc64-linux-gnu-gcc `-mcpu=cell` under qemu-ppc64 (`__FP_FAST_FMA`/`__FP_FAST_FMAF` both 1, so the
    reordered fused branch): base == new, 0 inline mismatches.
  - host output == big-endian output. Both compilers report `__FLT_EVAL_METHOD__ 0`.
- `bash tools/fpcost.sh /tmp/fc`: exit 0, calibration 31 = 31, `before: 6735867`, `after: 2424366`,
  `fp_insns: 185743`, `saved_per_fp: 23.21`, `ratio: 2.778`; `bl` lines identical to the report. Absolute counts
  differ by 6 from the report (see the minor finding below).

## Plan conformance
- Acceptance criteria met / missed:
  - Result-first `f_arith`: met. The new order (host op; non-NaN returns; else `f_nan2`; else default NaN) is
    equivalent to the old (`f_nan2` first; then `f_fix`), since a NaN operand always gives a NaN host result.
  - `f_muladd`: met. Reordered only under `__FP_FAST_FMA && __FP_FAST_FMAF`; `f_muladd_nan` is a faithful
    refactor of the old tests: `(qNaN addend && infzero) || (!done && infzero)` gives the default NaN, else `done`
    with `r` from `f_nan3` - the same three-way order as before. Operand order (addend, op1, op2) and the
    negations done by the callers are untouched. A non-NaN fused result rules out NaN inputs and inf x 0, so the
    early return is exact; inf x finite + opposite inf falls to `F_DNAN`. Confirmed by the probe above.
    `f_sqrt` unchanged (M2). `f_fix` moved under the integer `#if`, which matches its only remaining user.
  - Inline `g_f*` forms: met, 4 to 9 lines each, `memcpy` bit casts, `r == r` test (cannot fold: `-ffast-math` is
    rejected by `guest.h`). FCMP: `<` 1000, `>` 0010, `==` 0110 (so -0 == +0 is equal), unordered falls to
    `rt_fcmp_*` (0011). Correct for both FCMP and FCMPE as no flags are kept.
  - Contraction / excess precision: `guest.h` already errors without `__STRICT_ANSI__` (so GCC's default
    `-ffp-contract=off`) and with `__FLT_EVAL_METHOD__ != 0`; after inlining a `g_fmul` feeding a `g_fadd`
    cannot fuse. The fpgen seeds and cfbench agree with QEMU on both lanes.
  - `recomp.py` emits inline forms only for scalar FADD/FSUB/FMUL/FDIV and FCMP/FCMPE (register and zero):
    checked by rewriting base's generated `fp.c`, `cfloat.c`, `clib.c`, `cvec.c` with
    `rt_f(add|sub|mul|div|cmp)_[sd](` -> `g_f..._[sd](` and diffing against the new files: no other difference.
    FNMUL (`rt_fmul_* ^ sign`) and FCCMP/FCCMPE (`rt_fcmp_*`) keep their helpers; FMADD etc. untouched.
  - Compile time: met per checks.sh run 2 (1.01x, 1.02x); not rerun.
  - cfbench: met. libm-free (one `fsqrt` via `rt_fsqrt_s`, no `sqrtf` symbol in the generated C), deterministic
    LCG start state and fixed loops, prints bits only, 6.7 M PowerPC instructions at base (bound ~20 M). Its FP
    mix is FADD/FSUB/FMUL/FDIV/FCMP plus FSQRT, FCVT, SCVTF; no FNMUL or fused forms (contraction off under the
    repo's existing `CFLAGS_LIBC`, not a choice made for this ticket - see the nit). Freezing is asserted by the
    report (SHA-1 check); the files are untracked, so git cannot confirm it, but nothing in the file looks tuned
    (32 x 200, round numbers chosen from the host `--count`).
  - `--count` test `xlat_cfbench_count`: met; `regenerate.sh` writes `generated/cfbench_count.c`.
  - `tools/fpcost.sh`: met. Calibration (31 instructions with `bl`, `blr`, `mtctr`/`bctrl`, a backward loop branch
    and `sc`) is a real check: a chained-TB undercount would show in its 3-iteration loop. `env -i`, a fixed
    relative name `./cfbench`, log piped to `grep -c '^Trace'` with stdout to `/dev/null`, a cap, base built from
    `git archive`, the lane's BE flags, both builds' output checked against QEMU's, and the denominator taken from
    base's `--count` (`rt_f(add|sub|mul|div|cmp)_[sd]`; cfbench has no FNMUL or FCCMP, so it counts exactly the
    inlined instructions). Output lines as planned (plus informational calibration/startup/`base --count` lines).
  - Gate: met, ratio 2.778 > 1.0 (goal 1.3 met).
  - "What QEMU does not show": present, with the PPU move counts per form and the FPR follow-up as a backlog item.
  - "The docs state the per-FP-instruction cost before and after": partly - see the minor finding.
  - Expected outputs unchanged and `regenerate.sh` reproduces: per checks.sh run 2; generated-file diffs are pure
    renames (above). fpgen seeds 1-3 per checks.sh; seed 7 by me.
- Out-of-scope changes: none. The docs' extra `cfbench` bullet under "Tests" is fine.
- Owner's checks: none in this plan.

## Deviations (decisions)
- checks.sh run twice: accepted. Run 1 failed only the literal `g_fadd_` grep; the fix (`FP2_INLINE` table)
  changes no emitted C, which the rename-diff above confirms.
- `FPCOST_BASE` default `17b96d2` inside the script: accepted (documented, overridable; the tool is this ticket's
  measurement).
- ELFv1 dot symbols and `rt_fatal` excluded in the `bl` counter: accepted; it only affects the informational line.
- FNMUL left on `rt_fmul_*`: accepted, it is what the plan lists.
- `f_sqrt` not changed despite the "Files in scope" wording: accepted, the acceptance criterion and M2 rule.
- Docs bullet under "Tests": accepted.

## Findings
### [minor] fpcost's absolute counts depend on the work directory, so the documented numbers do not reproduce
- Where: `tools/fpcost.sh:36-44` (`count`: `cd "$w/run"`), `docs/translator.md:1195` and `:1199-1200`
- Failing scenario: `bash tools/fpcost.sh /tmp/fc` prints `startup (an empty main): 105205`, `before: 6735867`,
  `after: 2424366`; twice in a row the same, but with `/tmp/a-much-longer-work-directory-name/x/y` it prints
  105210 / 6735872 / 2424371. The docs and the report give 105,199 / 6735861 / 2424360 (checks.sh's work dir).
  The `env -i` + fixed name was meant to make the count exact; the run folder's absolute path still leaks into the
  guest's start-up (QEMU/glibc start-up work scales with its length). `before - after`, `saved_per_fp` and `ratio`
  are unaffected (both runs shift equally), so the gate is sound.
- Suggested fix: run the binary from a constant absolute folder (for example `/tmp/fpcost-run`, created and removed
  by the script) instead of `$w/run`, regenerate the docs' numbers; or state in the docs that the absolute counts
  shift by a few instructions with the work directory and only the difference and ratio are meaningful.

### [minor] Per-FP-instruction cost "before and after" is given only as a difference
- Where: `docs/translator.md:1206-1207`
- Failing scenario: the acceptance criterion says "The docs state the per-FP-instruction cost before and after". The
  docs give "about 23 fewer" (`saved_per_fp`) and describe the fast path qualitatively, but a reader cannot answer
  "how many PPC instructions does a guest FADD cost now, and how many before?" - which is the number the owner
  needs to judge the FPR follow-up.
- Suggested fix: add the two numbers, for example from the PPU/BE disassembly of one `g_fadd_s` fast path
  (instructions from operand load to result store) and of base's inlined `rt_fadd_s` path, or as an upper bound
  `(before - startup - non-FP work) / fp_insns` with the method stated. One sentence suffices.

### [nit] cfbench has no fused or negated-multiply forms, unlike typical GNU-mode builds
- Where: `docs/translator.md:1206` (the 2.78x claim), `tests/translator/regenerate.sh` `CFLAGS_LIBC` (`-std=c11`)
- Failing scenario: a Switch homebrew game built with GCC's default `-std=gnu17` contracts `px + vx * dt` into
  `FMADD`, which still goes to `rt_fmuladd_s` (result-first on PPC, but not inline), so its speed-up will be smaller
  than cfbench's. Not a flattering choice made by this ticket (the flags predate it), but the docs present 2.78x
  without that caveat.
- Suggested fix: one clause in the docs noting that cfbench is built without contraction, so `FMADD`/`FMSUB`/`FNMUL`
  (which real GNU-mode builds emit) keep their helpers; a candidate for the FPR follow-up entry.

### [nit] fpcost's start-up line hides a failed count
- Where: `tools/fpcost.sh:82`
- Failing scenario: `echo "startup ...: $(count ...)"` - if `count` dies inside the command substitution, `set -e`
  does not stop the script (the status of `echo` wins) and it prints `startup (an empty main): ` and carries on. Only
  informational, the real counts use `total[$t]=$(count ...)`, which does stop.
- Suggested fix: `s=$(count "$w/cal/empty")` then `echo "startup (an empty main): $s"`.
