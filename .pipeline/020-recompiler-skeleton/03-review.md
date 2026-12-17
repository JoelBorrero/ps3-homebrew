---
verdict: APPROVE
round: 1
---
# Code review

Reviewed: `git diff 31261d3 -- . ':(exclude).pipeline/020-recompiler-skeleton'` (only `docs/cross-toolchains.md`)
and the untracked files (`translator/`, `tests/translator/`, `tests/{host,big-endian}/xlat_*`, `docs/translator.md`).
All runs were in the lanes container on the owner's Apple-silicon Mac. Scratch work was in `/scratch/r020`, and the
repo was mounted read-only for everything except `checks.sh`.

## Lanes run again
- checks: `docker run --rm --platform linux/amd64 -v ps3dev-opt:/opt -v <scratch>:/scratch -v "$PWD":/src -w /src
  ps3-homebrew-lanes bash -c 'git config --global --add safe.directory /src; export PYTHONDONTWRITEBYTECODE=1;
  PRIVATE_WORDS=/scratch/private-words.txt bash .pipeline/020-recompiler-skeleton/checks.sh'` printed
  `ALL CHECKS PASSED` and exited 0. That run includes both lanes: `host lane: 9 passed, 0 failed` and
  `big-endian lane: 8 passed, 0 failed`, with every `xlat_*` passing in both. It also covers regeneration in a copy,
  `--stats` coverage, the error programs, the rejection fixtures, the 200,000 random words and the `ppu-gcc` compiles.
- host: run inside `checks.sh` (check 3): `host lane: 9 passed, 0 failed`.
- big-endian: run inside `checks.sh` (check 3): `big-endian lane: 8 passed, 0 failed`.

## Independent attack (my own tools; none of the implementer's `/scratch/i020`)
- **Differential tester** (`/scratch/r020/gen.py`, `run.sh`, `myrt.c`, `cmp.py`).
  - Each case sets all 31 registers, SP and NZCV with `MOVZ`/`MOVK`, `mov sp` and `cmp` + `ccmp ..., ne`. Register
    values are biased to 0, 1, -1, `INT64_MIN`/`MAX`, `0x7fffffff`, `0x80000000`, `0xffffffff`, `0x100000000`,
    31/32/33/63/64/65 and other edge values, plus random 32- and 64-bit values.
  - Then one random word runs from one of the 16 supported data-processing and hint classes. The word has random
    fields, both widths, and register 31 in Rd/Rn/Rm/Ra about 25% of the time. Branch cases are generated as
    `B`, `B.cond` (all 16 conditions), `CBZ`/`CBNZ` (W/X, register 31 included) and `TBZ`/`TBNZ` (bits 0, 31, 32, 63
    and random bits), and record which way each branch went.
  - The state is then dumped. The `qemu-aarch64` build dumps with `msr tpidr_el0` + stores + `write`. The
    translated build uses an `svc #0` padded with `nop`s to the same length, so `ADR`/`ADRP` addresses match, and an
    own runtime that dumps x0-x30, SP and NZCV in little-endian bytes.
  - The translated build ran on host `gcc -O2 -Werror`, on `powerpc64-linux-gnu-gcc -O2 -mcpu=cell -static` under
    `qemu-ppc64`, and on host `gcc -O0 -fsanitize=undefined -fno-sanitize-recover=all`.
  - About 5,000 cases over 20 seeds, with classes re-weighted in the last 1,600 so that the classes the decoder
    mostly rejects (`ADC`, the 1-, 2- and 3-source groups, `EXTR`) are well covered. Result: **0 mismatches** in any
    register, SP or NZCV, and no UBSan report, except for the pointer-authentication hints (finding 2).
  - Translating the same ELF twice gave identical bytes.
- **Helper unit test** (`/scratch/r020/helpers.c`, UBSan, with `__int128` and native references).
  - `g_umulh`, `g_smulh`, `g_sdiv32/64`, `g_adc32/64` (result, C and V), `g_asr`/`g_ror` at every amount,
    `g_clz`, `g_cls`, `g_rev64` and `g_sxtw` on 25 edge values each: 0 errors, no UB.
- **Rejected words.** 60,000 distinct in-class words that `decode()` rejects were disassembled with
  `aarch64-linux-gnu-objdump`.
  - The only supported mnemonics among them are `svc #n` with n != 0 (documented) and `smulh`/`umulh` with Ra != 31
    (finding 3). Everything else is unallocated or another extension (CSSC, FlagM, PAC, MTE), as the report says.
  - No accepted word made `qemu-aarch64` raise SIGILL, apart from the `AUT*` hints (finding 2).
- **ELF reader.** 1,500 mutations of a valid test ELF: random bytes, header fields set to 0, 1, 0xffff or random,
  program header offsets, sizes and addresses set to 0, 2^63, 2^64-1, the file length or random values, and random
  truncation. Every run exited 0 or 2 with a `recomp: ` line, no traceback, no output file left on exit 2, and no
  hang.
- **Runtime.**
  - `write(1)` returns its count, `write(3)` returns -9 and `write(1, p, 0)` returns 0.
  - A bad buffer stops with `recomp: bad guest address 0x9c` and exit 3, as planned.
  - The exit status is `x0 & 0xff`.
  - Findings 1 and 4 are the divergences found here.

## Plan conformance
- Acceptance criteria met: all eight (checks 1-8 pass, and I checked them independently as above). The register-31
  table, the reserved-encoding rejections, the no-UB rules, `_Noreturn` stops, message formats and atomic output all
  hold in the code and in the tests above.
- Out-of-scope changes: none. Only `docs/cross-toolchains.md` changed, and every new file is in the plan's list.
  The repo has no `.elf`, `.o` or `__pycache__` files.
- Deviations in the report (`rt_init` returns SP, `SMULH`/`UMULH` with Ra != 31 rejected, hints counted as `NOP`,
  `CHECKF`) are reasonable and stated.
- Owner's checks: none.

## Findings
### [minor] `write` checks the full 64-bit fd, but Linux truncates it to 32 bits
- Where: `translator/runtime/runtime.c:89`
- Failing scenario: `x0 = 0x100000001`, `x8 = 64`, `svc #0`. Under `qemu-aarch64` (and Linux, where `fd` is an
  `unsigned int`), "ok" is written and `x0 = 3`. The translation returns -9 (`EBADF`) and writes nothing. My
  `rtprog` exits 0 under QEMU and 2 when translated.
- Suggested fix: compare `(uint32_t)cpu->x[0]` with 1 and 2.

### [minor] Pointer-authentication hints differ from the oracle in more ways than `docs/translator.md` says
- Where: `translator/recomp.py:537-539`, `docs/translator.md:204-205`
- Failing scenario: the Limits text names only `PACIASP` changing x30. The differential tester also found these
  under `qemu-aarch64`:
  - `PACIA1716` (`d503211f`) changes x17 (for example `0x7fffffffffffffff` becomes `0x3c46ffffffffffff`), but the
    translation leaves it unchanged.
  - `PACIAZ` (`d503231f`) changes x30.
  - `AUTIAZ`/`AUTIBZ`/`AUTIBSP`/`AUTIA1716` (`d503239f`, `d50323df`, `d50323ff`, `d503219f`) with an unsigned
    pointer kill the original with SIGILL (FEAT_FPAC), while the translation goes on.

  No test program uses these, so nothing fails today. A program built with `-mbranch-protection=standard` would
  silently diverge.
- Suggested fix: list the hint numbers that are not no-ops under QEMU's default CPU (7, 8, 10, 12, 14, 24-31) in
  Limits, with the registers they touch. Better: decode them as unsupported until they are implemented, since
  they change guest state.

### [nit] `SMULH`/`UMULH` with Ra != 31 are rejected, but the docs do not say so
- Where: `translator/recomp.py:464`, `docs/translator.md` (Generated C list of rejected encodings)
- Failing scenario: `9bc13147` (`objdump`: `umulh x7, x10, x1`, Ra = 12) becomes `rt_unsupported` and stops with
  exit 3. QEMU executes it as `UMULH`. The field is should-be-one, so the architecture calls this CONSTRAINED
  UNPREDICTABLE and rejecting it is defensible. The report says so, but the docs' list of rejected encodings does
  not.
- Suggested fix: add the case to the list in `docs/translator.md`.

### [nit] `write` error codes on a closed stdout differ from Linux
- Where: `translator/runtime/runtime.c:93`, `translator/runtime/runtime.c:102`
- Failing scenario: run with stdout closed (`>&-`). `write(1, p, 3)` gives -5 (`EIO`) where Linux gives -9
  (`EBADF`), and `write(1, p, 0)` gives 0 where Linux gives -9. The QEMU original exits 7 and the translation exits
  6. Decision 7 specifies -5, so this follows the plan. The doc's "the numbers are Linux's" reads as if they
  matched.
- Suggested fix: optional. Pass `-errno` through for `EBADF` (or say in the docs that host errors all map to `EIO`).

### [nit] Hand-made ELFs that the translator accepts and the runtime then refuses
- Where: `translator/recomp.py:68-86`, `translator/runtime/runtime.c:14`, `translator/runtime/runtime.c:70-78`
- Failing scenario:
  - An ELF with 16 or more `PT_LOAD` segments translates, then stops at start-up with
    `recomp: cannot map guest memory` (exit 3).
  - Overlapping `PT_LOAD` segments translate, and `rt_ptr` silently uses the first.
  - A `write` buffer that spans two adjacent segments stops, where Linux succeeds.

  Linker output never does this, so nothing fails today. These are 021 concerns. The planned one-arena `rt_ptr` in
  Limits would remove the last two.
- Suggested fix: reject more than 15 segments and overlapping segments in `read_elf` with exit 2, or note them in
  Limits.
