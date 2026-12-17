---
verdict: APPROVE
round: 1
---
# Code review

Reviewed: `git diff cdb3732 -- . ':(exclude).pipeline/021-memory-and-calls'` and the untracked files outside that
folder (working tree on branch `021-memory-and-calls`, HEAD `1d91f8f`; `base_sha` in the plan is `cdb3732`).
Everything ran in the `ps3-homebrew-lanes` container (linux/amd64, emulated, on an Apple-silicon Mac).

## Lanes run again
- host: `bash tools/host-lane.sh` - `host lane: 14 passed, 0 failed`
- big-endian: `bash tools/big-endian-lane.sh` - `big-endian lane: 13 passed, 0 failed`
- checks: `PRIVATE_WORDS=/scratch/private-words.txt bash .pipeline/021-memory-and-calls/checks.sh` -
  `ALL CHECKS PASSED`; afterwards `git status --ignored` shows no build output in the repo.

Own differential tests (in `/scratch/r021`, not in the repo). Each program ran under `qemu-aarch64`, translated
for the host (`gcc -O2 -Wall -Wextra -Werror`) and translated for big-endian (`powerpc64-linux-gnu-gcc -O2 -mcpu=cell`,
`qemu-ppc64`). Stdout and exit code were compared byte for byte:
- `edge.S`, 26 lines, all the same. It covers `SXTW #3` with a negative index and garbage upper bits, `UXTW #2` with
  garbage upper bits, a register offset that wraps around 2^64, `LDRSB` W (upper half zero), `LDRSH`/`LDRSW` X,
  `LDURSW` with a negative offset, a negative `LDRSW` literal, `LDPSW`, `ldr x1, [x1, #8]` and `ldp x1, x2, [x1]`
  (`Rt == Rn` without writeback), `stp xzr, xzr, [sp, #-16]!` and `str xzr, [sp, #-16]!`, post-index `ldp` that
  restores SP, post-index with a negative offset, `STRH`/`STUR` at odd addresses read back as X, `LDAR` W/H,
  `STLRB`, `BLR x30`, `RET x5`, and a `CBZ` into another chunk followed by a `B` back.
- `bigsw.c` (new). Its `noinline` function `big` is a 200-case `switch` that calls itself, 0x1570 bytes =
  1,372 words, so the function is split into two chunks inside itself. 22 lines, all the same; `unsupported: 0`.
- `cfuncs.c`, `cswitch.c` and `cmem.c` built at `-O0`, `-O1`, `-O3` and `-Os` (the plan uses `-O2`; `tiny.c` stays
  at `-O2`). All 12 programs gave the same output, each with `unsupported: 0`.

## Plan conformance
- Acceptance criteria met / missed: all met. Arena, helpers, loads and stores, calls and chunk dispatch are as in
  decisions 1-3 and 10. Every test program exists and regenerates to the same bytes. Coverage: `unsupported: 0`
  for all ten programs. Lane counts are 14 and 13. The error programs stop with the planned messages, the random
  words compile, `ppu-gcc` compiles every generated file, the docs are updated, and nothing out of scope changed
  (check 8).
- Semantics checked by hand against ARM DDI 0487:
  - Class masks: ldst `op0 = x1x0`, exclusive/ordered `0x08`, literal `0x18`, pair `0x28`, single `0x38`/`0x39`;
    `BL` via `0x7c000000`; `BR`/`BLR`/`RET` with `op3 = 0` and `Rm = 0`, so PAC forms are excluded.
  - Pair immediates scale by access size, `LDPSW` by 4.
  - The CONSTRAINED UNPREDICTABLE exclusions follow the pseudocode: writeback with `n == t`/`t2` and `n != 31`, and
    `LDP` with `t == t2`, whatever the addressing form.
  - Register 31 is SP as `Rn` and ZR as `Rt`/`Rm`. A load into ZR still makes its access (`(void)` expression).
  - A pair loads both values before writing either register.
  - The order is base read, then access, then writeback.
  - `BLR` reads its target before it writes x30.
  - The helpers are UB-free: unsigned arithmetic, `memcpy`, `__builtin_bswap*` only when `__BYTE_ORDER__` is
    big-endian, and `#error` otherwise.
  - `rt_ptr` is wrap-safe.
- Reported deviations, judged:
  - `rt_run` in `runtime.c` instead of a generated `guest_run`: accepted. Same behaviour, one copy, the table stays
    in the generated file.
  - `rt_ptr` returns NULL and `rt_bad_address(addr, pc)` stops: accepted. The planned message needs the PC.
  - `rt_stop_branch` removed: accepted. Decision 3 sends every transfer out of a chunk through dispatch. The docs no
    longer mention it, and no 020 check depends on its message.
  - ELF reader accepts `p_filesz == 0` at any offset: accepted and correct. A loader reads no file bytes for such a
    segment. `fail` still covers non-zero `p_filesz` past the end, and the 020 rejection fixtures still pass.
  - Chunk cuts at `STT_FUNC` symbols only: accepted. Cutting at every `STT_NOTYPE` label would split assembly
    programs for no gain. Correctness does not depend on where chunks start, because every word is a `case`
    (`bigsw.c` proves a split inside one function works).
  - Big-endian slowdown of 2.4-2.9x on the compute loop (and Fibonacci 5.5x slower than QEMU): an expected cost of
    decision 3, which the plan approved knowing it. Decision 9 asks for it to be recorded, not checked. See the nit
    below.
  - `arith.S` NOP padding: see the minor finding below.
  - The stale 200,000 in the plan's "Lanes and checks": the implementer followed `checks.sh` and the acceptance
    criteria (20,000). That is correct.
- Out-of-scope changes: none. No debug prints, temp files, binaries or third-party additions. No commercial content.
  No claims about RPCS3 or a real PS3.
- Owner's checks: none in the plan.

## Findings
### [minor] `arith.S` is padded with 2,612 NOPs only to keep two printed code addresses
- Where: `tests/translator/src/arith.S:243`
- Failing scenario: decision 6 aims for smaller generated tests. Because of this `.fill`, `generated/arith.c` grows
  from 463,787 to 510,198 bytes, and `ppu-gcc` takes 9.4 s on it instead of 7.8 s. That is the opposite of the
  decision's aim, and the 2,612 words test nothing. The padding is also brittle: if `print.inc` or the code before
  line 243 grows past 0x38fc bytes, GAS only warns that the repeat count is below 0 and ignores the `.fill`.
  `adr_fwd`/`adrp` then change anyway, and the next person has to work out why a NOP count stopped being enough.
- Suggested fix: remove the `.fill` and its comment, and regenerate. Accept the two changed lines in
  `expected/arith.txt` (`adr_fwd`, `adrp`). They are `qemu-aarch64`'s own output, so the lanes still compare the
  translation against the original, and only those two printed addresses differ from 020. Say so in the report.

### [nit] Docs say any alignment works, but `LDAR`/`STLR` need alignment on hardware
- Where: `docs/translator.md:102` (and `translator/recomp.py:642`)
- Failing scenario: on Linux on hardware without FEAT_LSE2, `ldar x0, [x1]` with `x1 = buf + 1` raises SIGBUS.
  The translated program loads the value and continues. Compiled code never does this, so this is only a
  documentation gap. The report's "Known gaps" already mentions it.
- Suggested fix: add one Limits line saying that load-acquire/store-release alignment is not checked.

### [nit] The jump-table check greps the whole `cswitch` binary for `br`
- Where: `.pipeline/021-memory-and-calls/checks.sh:160`
- Failing scenario: a later GCC or a later edit could turn the interpreter's `switch` into a compare chain, while a
  `br` elsewhere (a computed tail call, for example) keeps the check passing. Today the only `br` is in `run` at
  `0x40026c`, so the check is not wrong now.
- Suggested fix (for a later ticket's checks): only match a `br` inside the interpreter function's
  `objdump --disassemble=<name>` output.

### [nit] Big-endian speed cost of decision 3 needs a follow-up
- Where: `docs/translator.md:321`; `02-impl-report.md`, "Cost record"
- Failing scenario: none today. The cost was recorded as decision 9 asks. With every word a label, the tight loop on
  the big-endian lane runs 2.4-2.9x slower than 020, and a call-heavy program pays a binary search plus an indirect
  call on every call and every return. Before 025 this will matter on a real Cell.
- Suggested fix: add a backlog item at close, for example labels and cases only for words that can be entered
  indirectly (function starts, return sites, words whose address is taken), with the full table as a fallback,
  and a one-entry dispatch cache in `rt_run`.
