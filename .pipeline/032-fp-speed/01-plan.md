---
status: draft
ticket: 032
base_sha: 17b96d2
lanes: host, big-endian, switch-host
round: 1
---
# 032: Floating-point speed

## Goal
Every scalar FP instruction is now a call to a full IEEE helper. Each helper checks NaNs before it does any
arithmetic, and the generated C calls it out of line. Most SDL2 games use `float` for positions and timing, so this
ticket makes the common case cheap. Results must stay bit-exact against QEMU. The ticket also measures the cost on
PowerPC, which 027 could not do: Breakout has no floating point, and the static method of 028 does not count
instructions inside out-of-line helpers.

## Non-goals
- Keeping FP registers in host `double`/`float` variables or in FPRs across instructions (a register-allocation
  change in `recomp.py`). The measurement below decides whether a later ticket should do this.
- FPCR modes other than 0, FPSR flags.
- Vector (SIMD) instructions beyond what the runtime-side change below gives them for free.
- Any change to results: every expected output stays byte-identical.

## Acceptance criteria (testable)
- [ ] **Result-first fast path in the runtime.** For add, subtract, multiply, divide, square root and fused
      multiply-add, `f_arith`, `f_sqrt` and `f_muladd` do the host operation first. Only if the result is a NaN do
      they run today's NaN handling (`f_nan2` or `f_nan3`, then the default NaN). This is exact because, for these
      operations, a NaN input always gives a NaN result. So a non-NaN result means non-NaN inputs, and the host's
      IEEE round-to-nearest-even result is the Arm result.
  - The fused forms keep the operand order and negation of today's helpers, including the rule that a quiet-NaN
    addend with infinity times zero gives the default NaN. Only the non-NaN path is reordered.
  - The vector helpers that call these functions (per-element `FADD`, `FMUL` and so on) get the change with no edit
    of their own.
- [ ] **An inline fast path in the generated C for the hottest forms.** These forms are scalar `FADD`, `FSUB`, `FMUL`,
      `FDIV` (S and D) and `FCMP`/`FCMPE` (S and D, register and zero).
  - They become small `static inline` functions in `guest.h` (for example `g_fadd_s`). Each one does the host
    operation on the bits, returns at once if the result is not a NaN, and otherwise calls today's `rt_` helper.
  - The compare form returns NZCV when neither operand is a NaN, and otherwise calls `rt_fcmp_*`.
  - `recomp.py` emits these instead of the `rt_` calls. All other FP instructions keep calling their `rt_` helpers.
  - Each inline function is at most about 8 lines of C. 022 found that inlining the full helpers made the
    generated C 3 to 4 times slower to compile.
- [ ] **Compile time.** Compiling `tests/translator/generated/fp.c` and `cfloat.c` with the host lane's flags takes at
      most 1.5 times as long as at `base_sha`. checks.sh measures CPU time (user plus sys, best of 3) and prints both
      numbers.
- [ ] **A floating-point benchmark program**, `tests/translator/libsrc/cfbench.c`, written for this project. It is a
      small particle simulation in `float` (positions, velocities, gravity, bounces, a few divisions and one
      `sqrtf` per particle per step) plus a `double` accumulator. It uses no libm (`sqrtf` comes from
      `__builtin_sqrtf`, which GCC emits as `FSQRT`). It prints a checksum of the result bits.
  - It runs in well under a second on the host.
  - It is in `regenerate.sh`'s `LPROGS`, with its QEMU output, generated C and host and big-endian lane tests
    (`xlat_cfbench`).
- [ ] **A `--count` test on a floating-point program**, from the backlog: `tests/host/xlat_cfbench_count`, as
      `xlat_breakout_count` does for Breakout. It prints the per-object counts, including helper calls, and its
      expected file is committed. `regenerate.sh` also writes its generated C, `generated/cfbench_count.c`, with
      `recomp.py --count --map`.
- [ ] **The cost, measured on PowerPC.** `tools/fpcost.sh` is new.
  - It builds `xlat_cfbench` with the big-endian lane's compiler and flags (`-std=c11 -O2 -mcpu=cell`, `-static`),
    once with the runtime and `recomp.py` of `base_sha` (taken with `git archive`) and once with the working tree's.
  - It runs each build under `qemu-ppc64 -one-insn-per-tb -d exec -D <log>` and counts the executed PPC64
    instructions: one log line per instruction with one instruction per TB. The script checks that assumption on
    a known 10-instruction loop.
  - It prints both totals and the ratio before/after. It also prints the guest FP instruction count from the
    `--count` build, so it can give PowerPC instructions per guest FP instruction before and after.
  - The tool is deterministic. Its output for this ticket goes in `docs/translator.md`.
- [ ] **Target:** the PowerPC instruction count of `xlat_cfbench` falls by at least 1.3 times. Whatever the result,
      the docs state the per-FP-instruction cost before and after.
- [ ] **What QEMU does not show.** The docs explain it in a short paragraph: the PPU cannot move bits directly between
      general-purpose and floating-point registers, so every bits-to-float move goes through memory (a store
      followed by a load). On a real Cell such a load-hit-store stall can cost tens of cycles. QEMU counts
      instructions, not stalls.
  - The paragraph counts these moves per guest FP instruction from the PPU disassembly of the inline fast path:
    ppu-gcc's object, read with `ppu-objdump`.
  - It names keeping FP values in FPRs across instructions as the follow-up if that count dominates. That is a
    backlog entry for the owner to decide on, not a new ticket.
- [ ] Every existing expected output is unchanged: host, big-endian, switch-host and the committed QEMU outputs.
      `regenerate.sh` reproduces the committed files.
- [ ] 022's random differential test passes for seeds 1 to 3. Each seed runs `fpgen.py <seed>`, builds the result,
      runs it under QEMU, translates it and runs the translation on the host and on the big-endian lane. All three
      outputs must be identical. Nothing from this is committed.

## Files in scope
- `translator/runtime/runtime.c`: the result-first `f_arith`, `f_sqrt` and `f_muladd`.
- `translator/runtime/guest.h`: the inline `g_f*` functions.
- `translator/recomp.py`: emits the inline forms for the listed instructions.
- `tests/translator/libsrc/cfbench.c` (new); `tests/translator/regenerate.sh` (`LPROGS`).
- `tests/translator/generated/*.c`: regenerated, because the emitted calls change. The outputs must not change.
- `tests/translator/expected/cfbench.txt`.
- `tests/host/xlat_cfbench/`, `tests/host/xlat_cfbench_count/` and `tests/big-endian/xlat_cfbench/`, each with its
  `.expected` file, in the existing lane layouts.
- `tools/fpcost.sh` (new).
- `docs/translator.md`: a "Floating-point speed (032)" section and an update to "Floating point and vectors".
- `tests/switch-host` and `apps/breakout`: nothing to change. Breakout has no FP; its generated C may change only
  if it uses an FP form, and it does not.
- `.pipeline/backlog.md`, `.pipeline/summaries/032-fp-speed.md` and `docs/plan.md`: the main session, at close.

## Steps
1. Write `cfbench.c`, add it to `regenerate.sh`, and make its lane tests at `base_sha` behaviour. Record its
   `--count` FP totals.
2. Write `tools/fpcost.sh` and take the "before" number.
3. Runtime result-first paths. Then the inline `g_f*` forms and `recomp.py`. Then regenerate.
4. Run the fpgen seeds, the compile-time check and the "after" number. Look at the PPU disassembly of one inline
   form for the GPR-to-FPR moves.
5. Docs, then run `.pipeline/032-fp-speed/checks.sh` once.

## Edge cases
- **Signed zeros:** `-0 + +0`, `x - x` and `-0 * +y` come from the host's IEEE operations, which already handle
  them. They are not NaNs, so the fast path returns them as they are.
- **Subnormals:** the PPU FPU and x86-64 SSE both handle subnormals without flush-to-zero. guest.h already refuses
  `-ffast-math` and excess precision.
- **Contraction:** guest.h already requires ISO C, so `-ffp-contract=off` is in effect. Inline operations next to
  each other must never fuse into an FMA. The fpgen seeds and `cfbench` (whose a*b+c expressions are separate
  guest instructions) check it.
- **FCMP with a signalling NaN:** no flags are kept, so it is the same as with a quiet NaN (unordered). The slow path
  is today's.
- **Determinism:** `cfbench` uses no clock and no randomness. Its loop count is fixed.
- **Byte order:** the inline forms work on register bits (`uint32_t`/`uint64_t`) with `memcpy`, as the helpers do.
  They are the same on both byte orders.

## Lanes and checks
`checks.sh` in this folder runs once, in the lanes container, and must end with "ALL CHECKS PASSED". In order, one
at a time:
1. Files and scope.
2. Expected outputs unchanged (added files allowed); `regenerate.sh` reproduces the committed files.
3. The full host, big-endian and switch-host lanes.
4. fpgen seeds 1 to 3: QEMU, host and big-endian outputs identical.
5. Compile time at most 1.5 times base.
6. `tools/fpcost.sh` ratio at least 1.3.
7. `apps/breakout` builds with ppu-gcc.
8. Personal-data scans.

No RPCS3 in this ticket.

## Checks for the owner
None. The PS3 timing of floating point waits for the owner's general profiling run (the 027 backlog).
