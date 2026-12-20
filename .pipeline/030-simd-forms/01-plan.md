---
status: approved
ticket: 030
base_sha: 84884e4
lanes: host, switch-host, big-endian, switch-ps3-emulator
round: 1
---
# 030: SIMD forms

## Goal
switch-breakout and the other libnx programs build with upstream's flags (GCC's vectoriser on) and translate with no
unsupported instruction, with the same behaviour: Breakout's frame hashes are unchanged on x86-64 and on the PS3 in
RPCS3. Every newly supported Advanced SIMD form is checked bit for bit against `qemu-aarch64`.

## Non-goals
- Wider vector coverage than the programs need (backlog 022: 16- and 64-bit lanes, widening and narrowing, structure
  loads), except forms the survey in Decision 1 finds.
- Making vector code fast (032 territory); SIMD helpers stay `rt_` functions or inline bit moves as now.
- Threads, SDL2.

## Decisions
1. **Survey first.** The implementer builds, with upstream's flags (no `-fno-tree-vectorize`): switch-breakout
   (devkitA64, GCC 15), `tests/switch/hello` (nxhello), and the translator's C test programs at `-O3`
   (aarch64-linux-gnu GCC, as `cvec`), runs `recomp.py --stats` on each and lists every unsupported form with its
   count. The list (form, encoding, which program) goes in `02-impl-report.md` and `docs/translator.md`. Scope is
   exactly that list: at least the four forms 026 found (`INS` from a general register, `ZIP1 .4S`, `UMOV` to X
   (`mov x, v.d[n]`), `LD1` to one lane), plus anything else the survey finds in those programs.
2. **Semantics** follow the Arm pseudocode with the existing storage (`v[n][0]`, `v[n][1]`, shifts and masks, never a
   byte view; writes of 64-bit vectors zero the top half; element inserts keep the other elements). Bit moves and
   permutes are inline; anything with arithmetic is an `rt_` helper, as 022 decided.
3. **Test.** A new assembly test `tests/translator/src/simd2.S` exercises every new form with edge values (every lane
   index, both register halves, top-half zeroing, all-ones and sign-bit patterns), printed with `print.inc`, added to
   `regenerate.sh`'s list; its `.expected` comes from QEMU through `regenerate.sh`. Host and big-endian lane tests
   `xlat_simd2` come from `regenerate.sh` as for the others.
4. **Upstream's flags.** `tests/switch-host/xlat_breakout/generate.sh` and `apps/breakout/Makefile` drop
   `DEFINES=-fno-tree-vectorize`; `generate.sh` keeps requiring `unsupported: 0`. The C library programs in
   `regenerate.sh` keep `-fno-tree-vectorize` (their flags are a separate choice, 023) unless the survey's forms
   cover them too, in which case the flag may go and their generated C and `.expected` must still match QEMU.
5. **Same game.** `tests/switch-host/xlat_breakout.expected` and `tests/switch-ps3-emulator/breakout_frames.expected`
   stay byte-identical: the vectorised build must draw the same frames. `xlat_breakout_count.expected` will change
   (different guest code) and is regenerated, with the new counts noted in the report.

## Acceptance criteria (testable)
- [ ] The survey list is in `docs/translator.md`; every form on it is supported.
- [ ] `recomp.py --stats` reports `unsupported: 0` for switch-breakout built with upstream's flags.
- [ ] `xlat_simd2` passes in the host and big-endian lanes; `tests/translator/expected/simd2.txt` comes from QEMU.
- [ ] Every other `.expected` file and `tests/translator/expected/*.txt` unchanged, except
      `tests/switch-host/xlat_breakout_count.expected`.
- [ ] host, switch-host, big-endian and switch-ps3-emulator lanes pass.
- [ ] The committed translator test C is what `regenerate.sh` makes.
- [ ] No personal data; nothing built from libnx in the repo.
- [ ] `.pipeline/030-simd-forms/checks.sh` ends `ALL CHECKS PASSED`.

## Files in scope
- `translator/recomp.py`, `translator/runtime/*`
- `tests/translator/src/simd2.S`, `tests/translator/regenerate.sh`, `tests/translator/generated/*.c`,
  `tests/translator/expected/simd2.txt`, `tests/{host,big-endian}/xlat_simd2/main.c`,
  `tests/{host,big-endian}/xlat_simd2.expected`
- `tests/switch-host/xlat_breakout/generate.sh`, `tests/switch-host/xlat_breakout_count/generate.sh`,
  `tests/switch-host/xlat_breakout_count.expected`, `tests/switch-ps3-emulator/breakout_frames/*` (flags only)
- `apps/breakout/Makefile`, `ports/breakout/breakout.patch` (header comment only), `ports/breakout/README.md`
- `docs/translator.md`, `docs/breakout.md`, `docs/switch-toolchain.md`, `docs/assessment.md`, `docs/plan.md`

## Lanes and checks
- host, switch-host, big-endian, switch-ps3-emulator (headless in the container), one at a time (D19).

## Checks for the owner
- None new; 027's PS3 profiling run is still open.

## Plan review triage
The adversary's light review (`00-plan-review.md`, PLAN_CHANGES, 2 majors) was accepted in full; it overrides the
decisions above where they differ.
- **Survey (M2, minor 3):** only switch-breakout (upstream `-O2`, no DEFINES) and nxhello. The reviewer's survey
  found exactly 026's four forms in Breakout, 18 instructions (INS from a general register 7, `ZIP1 .4S` 4, UMOV to
  X 6, `LD1 {v.s}[1]` 1), and nothing in nxhello. That is the scope; if the implementer's survey differs, stop and
  report. The C library programs keep `-fno-tree-vectorize` (a non-goal; Decision 4's "unless" clause is dropped).
  The exact survey commands (build, `recomp.py --stats --nx-map`, `objdump -d --no-show-raw-insn build/*.o | grep
  -E '\b[vq][0-9]+'`) go in `docs/translator.md`.
- **Docs that describe the flag (M1):** `ports/breakout/breakout.patch` (header text before the first `diff` only),
  `ports/breakout/README.md`, `docs/switch-toolchain.md` are in scope and updated; `docs/assessment.md` gets a
  one-line note that 030 removed the flag (it stays a dated report otherwise). Comments that name
  `-fno-tree-vectorize` in `apps/breakout/Makefile` and `generate.sh` must be reworded (checks.sh greps the files).
- **checks.sh §4 (minor 4):** removed; the switch-host lane's `generate.sh` already fails unless `unsupported: 0`.
- **LD1 to one lane** uses the guest's little-endian load (`g_ld32`); the big-endian lane checks it.
