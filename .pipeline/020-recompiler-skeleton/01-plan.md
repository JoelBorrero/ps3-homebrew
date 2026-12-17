---
status: approved
ticket: 020
base_sha: 31261d3
lanes: host, big-endian
round: 1
---
# 020: Recompiler skeleton

## Goal
The translator's first working form: small ARM64 Linux programs written for this project, made only of integer and
branch instructions, are translated into C. Built with the host's GCC and with the big-endian lane's GCC, the C prints
exactly what the original prints under `qemu-aarch64`. Only the Linux `write` and `exit` system calls are handled; any
other stops with its number. The same C also compiles with the PS3 toolchain's `ppu-gcc`.

## Found while planning (verified in this session)
- The lanes container has `aarch64-linux-gnu-gcc` 13.3.0, `qemu-aarch64` 8.2.2, `powerpc64-linux-gnu-gcc` 13.3.0 and
  Python 3.12 (`tools/cross-setup.sh` installs the cross packages; `docs/cross-toolchains.md` has an "ARM64 programs"
  section showing a static build run under `qemu-aarch64`).
- Both lanes build a test folder's `.c` files together with `-std=c11 -O2 -Wall -Wextra -Werror -static -I
  engine/include` (big-endian adds `-mcpu=cell`) and compare stdout with `<test>.expected`; a non-zero exit fails.
  A `.c` file may `#include` other `.c` files by relative path.
- Decisions D7 (the translator writes C that GCC compiles) and D10 (library code is replaced by symbol, from 023) set
  the direction; N64Recomp and XenonRecomp are the models (`docs/plan.md`).
- Loads, stores, the stack, calls and indirect branches are ticket 021; floating point and vectors 022.

## Decisions (planner)
1. **Layout.** A new top-level folder `translator/`:
   - `translator/recomp.py`: the translator, Python 3 standard library only (as `tools/assetc.py`), run at build time.
     `python3 translator/recomp.py <in.elf> <out.c>`; `--stats <in.elf>` prints one line `<NAME> <W|X|-> <form>` per
     supported instruction kind used (canonical upper-case names of decision 6 before any alias, `B.cond` as `B.COND`;
     width `-` where the instruction has one form; form one of `imm`, `sreg`, `ereg`, `reg`, `none`), sorted and
     unique, then `unsupported: <n>` counting decoded words not supported; `--raw <bin> <hex base> <out.c>` (test
     only) translates a file of little-endian words as code at that address, for the random-word check.
   - `translator/runtime/guest.h` and `translator/runtime/runtime.c`: the C the translated code runs on (portable
     C11, `<stdint.h>`, `<stdio.h>`, `<stdlib.h>`, `<string.h>`, and `<unistd.h>` for `write` only).
   - `docs/translator.md`.
2. **Input.** A static, non-PIE, little-endian ELF64 `EM_AARCH64` executable (`ET_EXEC`). The translator reads the
   program headers; every `PT_LOAD` segment is copied into the generated C as a byte array with its guest address,
   memory size and flags. Code is decoded only from the section headers' `SHF_EXECINSTR` sections (`.text` here):
   with `-nostdlib -static -no-pie` the one executable segment also holds the ELF header, the program headers and
   `.rodata`, which are not code. An ELF without section headers, or with no executable section, is an error. Anything else (wrong class, endianness, machine, type, a `PT_INTERP` or `PT_DYNAMIC`, a truncated file or a
   header or section pointing past the end) exits 2 with
   `recomp: <file>: <reason>`, no traceback and no output file (written to a temporary file and renamed, as 014).
3. **Guest state** (`guest.h`): `typedef struct { uint64_t x[32]; uint64_t sp, pc; uint32_t n, z, c, v; }
   guest_cpu;` `x[31]` is never read or written by generated code. Register 31 means, by class (the architecture's
   rule, to be followed exactly and listed in `docs/translator.md`):
   | Class | Rd = 31 | Rn = 31 | Rm = 31 |
   |---|---|---|---|
   | `ADD`/`SUB` immediate | SP | SP | - |
   | `ADDS`/`SUBS` immediate | ZR | SP | - |
   | `ADD`/`SUB` extended register | SP | SP | ZR |
   | `ADDS`/`SUBS` extended register | ZR | SP | ZR |
   | `AND`/`ORR`/`EOR` immediate | SP | ZR | - |
   | `ANDS` immediate | ZR | ZR | - |
   | every other class here | ZR | ZR | ZR |
   ZR reads as 0 and writes to it are dropped. The tests set SP themselves (e.g. `mov sp, x0` after building a value)
   before printing anything derived from it, since `qemu-aarch64`'s start SP differs from the runtime's. `rt_init` sets SP to the top of a 64 KiB guest stack region placed
   above every segment (rounded to 64 KiB), so 021 can use it; 020 never touches stack memory.
4. **Guest memory.** `rt_init(const rt_segment *segs, int count)` allocates each segment's memory size, copies its
   file bytes, zero-fills the rest. `rt_ptr(uint64_t addr, uint64_t len)` returns a host pointer when `[addr,
   addr+len)` lies inside one segment (or the stack), else stops with `recomp: bad guest address 0x<addr>`. Guest
   memory is kept in guest byte order (little-endian bytes); 020 only hands bytes to `write`, so no byte swapping
   happens yet. The rule for 021 is stated in `docs/translator.md`: every load and store goes through helpers that
   assemble or split values byte by byte in little-endian order. For 021, `docs/translator.md`'s Limits say: one arena with a single base-and-bound check may replace
   the per-segment search, the 64 KiB stack is small for 023, and the single `goto` function needs a dispatch table
   for indirect branches.
5. **Generated C, one function per program.** The file has no `#include`: it is compiled after `guest.h` (the lane
   wrappers include `runtime.c`, which includes `guest.h`, before it; a stand-alone compile uses `-include
   translator/runtime/guest.h`). The file defines the segments, `static void guest_run(guest_cpu *cpu)`
   and `int main(void)` that calls `rt_init`, sets PC to the ELF entry and calls `guest_run`. Inside `guest_run`
   every decoded instruction that is a branch target gets a label `L_<hex addr>:`; each instruction becomes a few C
   statements on `uint64_t`/`uint32_t` values with a comment holding its address, word and disassembly-like
   mnemonic. Direct branches become `goto`; a branch to an address outside the decoded code calls
   `rt_stop_branch(addr)`. Falling off the end of the code calls `rt_stop_branch(end)`. Every instruction the
   translator does not support, including every reserved or unallocated encoding inside a supported class (a 32-bit
   form with shift amount 32 or more or `imms` bit 5 set, an extended-register shift above 4, a `DecodeBitMasks`
   pattern the architecture rejects, bitfield or `EXTR` with `sf` != `N`, `MOVZ/MOVN/MOVK` with `hw` >= 2 in 32-bit
   form, and so on), becomes `rt_unsupported(addr, word)`, which prints `recomp: unsupported instruction 0x%08x at
   0x%llx` (lower-case hex, the address unpadded, as `objdump`) and exits 3. All stop functions are `_Noreturn` — at run time, so a word of data in a code
   segment does no harm unless it is reached. The output depends only on the input bytes.
6. **Instructions (integer and branch; both 32-bit `W` and 64-bit `X` forms where they exist).** `ADD`, `ADDS`, `SUB`,
   `SUBS` (immediate with optional `LSL #12`, shifted register `LSL/LSR/ASR`, extended register `UXTB..SXTX` with
   shift 0-4, including the SP forms; `CMP`, `CMN`, `MOV` to/from SP are aliases); `ADC`, `ADCS`, `SBC`, `SBCS`;
   `AND`, `ANDS`, `ORR`, `EOR` (bitmask immediate, with the architecture's `DecodeBitMasks`), and the shifted register
   forms with `ROR` too plus `BIC`, `BICS`, `ORN`, `EON` (`TST`, `MOV`, `MVN` are aliases); `MOVZ`, `MOVN`, `MOVK`;
   `ADR`, `ADRP`; `SBFM`, `BFM`, `UBFM` (`LSL`, `LSR`, `ASR` immediate, `SXTB/H/W`, `UXTB/H`, `SBFX`, `UBFX`, `BFI`,
   `BFXIL` are aliases); `EXTR` (`ROR` immediate); `LSLV`, `LSRV`, `ASRV`, `RORV`; `MADD`, `MSUB`, `SMADDL`,
   `SMSUBL`, `UMADDL`, `UMSUBL`, `SMULH`, `UMULH`; `UDIV`, `SDIV` (divide by zero gives 0; `INT64_MIN / -1` gives
   `INT64_MIN`, and the 32-bit equivalents, as the architecture says, with no C undefined behaviour); `CLZ`, `CLS`,
   `RBIT`, `REV`, `REV16`, `REV32`; `CSEL`, `CSINC`, `CSINV`, `CSNEG`; `CCMP`, `CCMN` (immediate and register);
   `NOP` (and the other hint encodings as no-ops; note: `PACIASP` and friends are hints that change `x30` under
   `qemu-aarch64`'s default CPU, so the test programs do not use them); `B`, `B.cond` (all 16 conditions, `AL` and `NV` both always),
   `CBZ`, `CBNZ`, `TBZ`, `TBNZ`; `SVC #0`. 32-bit results are zero-extended into the 64-bit register. Flags follow
   the architecture's `AddWithCarry`. Shifts by register use the amount modulo the width. No C undefined behaviour:
   signed arithmetic is done on unsigned types, shifts never reach the width, and right shifts of negative values
   are written so their result does not depend on the compiler. Known traps, each handled explicitly: rotate by 0
   (`ROR #0`, `EXTR` lsb 0, `RORV` by 0), `CLZ`/`CLS` of 0 (no `__builtin_clz` on 0), all-ones masks of 64 bits
   (no `1ULL << 64`), 8- and 16-bit values promoted to `int` before a shift, negating the minimum value.
7. **System calls** (`rt_syscall(cpu, addr)` after `SVC #0` at `addr`; number in `x8`): 64 `write(fd, buf, count)`:
   fd 1 and 2 only, bytes from `rt_ptr(buf, count)`, written with `write(2)` in a loop until done or an error return
   (then the guest gets -5, `EIO`), result in `x0` (count, or -9, Linux's `EBADF`, as a constant, for another fd); 93 `exit` and 94 `exit_group`: `fflush` and `exit(x0 & 0xff)`. Any other: `recomp: unsupported
   system call <n> at 0x<addr>` on stderr and exit 3.
8. **Test programs, written for this project, in ARM64 assembly** (`tests/translator/src/<name>.S`, GNU as syntax,
   `_start` only, no C library, built with `aarch64-linux-gnu-gcc -nostdlib -static -no-pie -Wl,--build-id=none -o
   <name>.elf <name>.S`). They print with only integer instructions and `SVC`: a macro `PRINT_HEX reg` writes the
   16 hex digits of a register one at a time with `write(1, digits + nibble, 1)` (`digits` is `"0123456789abcdef"` in
   `.rodata`, its address formed with `ADRP` + `ADD`), then a newline; `PRINT_FLAGS` writes `NZCV` as 4 digits taken
   with `CSET`. The macros change the flags and use fixed scratch registers (`x0`-`x2`, `x8`-`x12`, documented in
   `print.inc`), so `PRINT_FLAGS` comes straight after the instruction under test, and tested values live in
   `x13`-`x28`. Each test value is printed with a short label written the same way. Programs:
   - `arith`: add, sub, adc, sbc and their flag-setting forms on edge values (0, 1, -1, `INT64_MIN`, `INT64_MAX`,
     `0x7fffffff`, `0x80000000`, `0xffffffff`), immediate, shifted and extended forms, W and X; flags after each.
   - `logic`: logical immediates (at least 12 bitmask patterns of sizes 2 to 64 and both widths), shifted-register
     logic with all 4 shift types, `MOVZ/MOVN/MOVK`, bitfield aliases, `EXTR`, variable shifts by 0, 1, 31, 32, 63, 64,
     `CLZ`, `CLS`, `RBIT`, the `REV`s.
   - `muldiv`: the multiplies and divides, including divide by zero and `MIN / -1`, W and X.
   - `branch`: every condition of `B.cond` taken and not taken after `CMP`s chosen to set each NZCV pattern,
     `CBZ/CBNZ`, `TBZ/TBNZ` on bits 0, 31, 32, 63, `CSEL` family and `CCMP/CCMN` both ways; it prints which way each
     went.
   - `loops`: a backwards-branch loop (e.g. Collatz step counts for 1 to 30, and the GCD of 10 pairs by subtraction)
     printing its results.
   Each ends with `exit(0)`. Together the five use every name of decision 6 in each width it has (both `W` and `X`
   except the 64-bit-only `SMADDL`, `SMSUBL`, `UMADDL`, `UMSUBL`, `SMULH`, `UMULH`, `REV32` and the width-free `ADR`,
   `ADRP`, branches, `NOP`, `SVC`) and each form (`imm`, `sreg`, `ereg` for `ADD/ADDS/SUB/SUBS`; `imm`, `sreg` for
   `AND/ANDS/ORR/EOR`; `imm`, `reg` for `CCMP/CCMN`), checked with `--stats`, which must also print `unsupported: 0`
   for each program; the list is in `docs/translator.md` and in `checks.sh`. Each tested result is printed, so
   `qemu-aarch64` is the oracle for it.
9. **Generated files and lane tests**, made by `tests/translator/regenerate.sh` (needs the cross tools; run in the lanes
   container; finds the repo from its own location, not from git, so it also works in a copy; builds each program as
   decision 8 with `-I tests/translator` so `#include "print.inc"` works) and committed:
   - `tests/translator/generated/<name>.c` (the translator's output) and `tests/translator/expected/<name>.txt` (the
     original's stdout under `qemu-aarch64`, exit 0 required).
   - Lane tests, one folder per program in each lane: `tests/host/xlat_<name>/main.c` and
     `tests/big-endian/xlat_<name>/main.c`, each holding only two `#include` lines (the runtime `.c` and the generated
     `.c`, by relative path), and `tests/host/xlat_<name>.expected` and `tests/big-endian/xlat_<name>.expected`,
     copies of the original's output.
   - The `.elf` files are built in a temporary folder and never committed.
   Lane counts after this ticket: host `9 passed` (4 + 5), big-endian `8 passed` (3 + 5).
10. **Random words.** `checks.sh` feeds 200,000 words from a seeded generator (half uniformly random, half random
    words inside the supported classes' fixed bits) through `--raw`; the translator must not fail, and the C must
    compile with `gcc -std=c11 -O2 -Wall -Wextra -Werror -c -include translator/runtime/guest.h`.
11. **Error tests** (in `checks.sh`, not the lanes, since they exit non-zero): `tests/translator/src/err_syscall.S`
    (`SVC` with `x8` = 63, `read`) must stop with `recomp: unsupported system call 63 at 0x<addr>` and exit 3;
    `tests/translator/src/err_insn.S` (an `LDR`, a 021 instruction) must stop with `recomp: unsupported instruction
    0x<word> at 0x<addr>` and exit 3, the word and address matching `aarch64-linux-gnu-objdump -d`.
12. **PS3 compiler.** Each generated `.c` (with `-include translator/runtime/guest.h`) and the runtime compile with
    `ppu-gcc -std=c11 -O2 -Wall -Wextra -Werror -c`
    (compile only: running on the PS3 starts at 025).
13. **Speed, recorded not checked** (the plan's risk row): the report gives the run time of a compute-only loop
    (about 10^8 iterations, one print at the end, made in a scratch folder and not committed) translated and built
    for the host and the big-endian lane, against the original under `qemu-aarch64`, with the commands used.

## Non-goals
- No loads or stores, stack use, `BL`, `BLR`, `BR`, `RET` (021), floating point or SIMD (022), C library (023), libnx
  or Switch executables (024), no running on the PS3.
- No optimisation of the generated C beyond what GCC does; no dynamic recompilation or interpreter fallback.

## Acceptance criteria (testable)
Numbers in brackets are the checks in `checks.sh`.
- [ ] `translator/recomp.py`, `translator/runtime/guest.h`, `translator/runtime/runtime.c` as decisions 1 to 7. [1]
- [ ] The seven `tests/translator/src/*.S` programs as decisions 8 and 10; `tests/translator/regenerate.sh`; the
      generated C, expected output and lane wrapper files of decision 9 regenerate to the same bytes. [2]
- [ ] `--stats` over the five programs covers every mnemonic in `docs/translator.md`'s list with `unsupported: 0`. [2]
- [ ] Host lane `host lane: 9 passed, 0 failed`; big-endian lane `big-endian lane: 8 passed, 0 failed`; every
      `xlat_*` test passes in both. [3]
- [ ] The error programs stop as decision 11 says; the translator rejects a non-ARM64 ELF, a dynamic `-no-pie` ARM64
      ELF, a PIE, an ELF with its class or endianness byte changed, a truncated ELF and a text file with exit 2,
      `recomp: `, no traceback and no output file; the random words of decision 10 pass. [4]
- [ ] Every generated `.c` with the runtime compiles with `ppu-gcc` as decision 12. [5]
- [ ] `docs/translator.md`: Overview, Input, Guest state and memory, Generated C, Instructions (the list), System
      calls, Tests, Limits; `docs/cross-toolchains.md` "ARM64 programs" links it. [6]
- [ ] No personal data, binaries or build output; only files in scope changed. [7, 8]

## Files in scope
- New: `translator/recomp.py`, `translator/runtime/guest.h`, `translator/runtime/runtime.c`,
  `tests/translator/src/{arith,logic,muldiv,branch,loops,err_syscall,err_insn}.S`, `tests/translator/print.inc`
  (the print macros, included by the programs), `tests/translator/regenerate.sh`,
  `tests/translator/generated/{arith,logic,muldiv,branch,loops}.c`, `tests/translator/expected/*.txt`,
  `tests/host/xlat_*/main.c`, `tests/host/xlat_*.expected`, `tests/big-endian/xlat_*/main.c`,
  `tests/big-endian/xlat_*.expected`, `docs/translator.md`
- Changed: `docs/cross-toolchains.md`
- `.pipeline/020-recompiler-skeleton/02-impl-report.md`

## Steps
1. ELF reader and decoder skeleton; `--stats`; the print macros and one program end to end (`loops`).
2. The rest of decision 6, program by program, each checked against `qemu-aarch64` before moving on.
3. Runtime system calls and stops; error programs.
4. `regenerate.sh`, lane wrappers, both lanes; `ppu-gcc` compile; docs; `checks.sh` until `ALL CHECKS PASSED`.

## Edge cases
- Register 31: zero register or SP by encoding; the generated code must never index `x[31]` as a general register
  read.
- Shift amounts equal to or above the width, `ASR` of negative values, `INT_MIN / -1`, divide by zero, 32-bit results
  zero-extended, flags of 32-bit operations computed at 32 bits.
- `ADRP` uses the instruction's own address with the low 12 bits cleared.
- Branch targets outside the decoded code, and a branch into the middle of nothing (unaligned is impossible in A64).
- Words in a code segment that are data: translated as unsupported and only fatal if reached.
- Determinism: no time, paths or dictionary order in the output; the expected files come only from `qemu-aarch64`.

## Lanes and checks
`lanes: host, big-endian`. Agents run them and `checks.sh` in the lanes container (`docker run --rm --platform
linux/amd64 -v ps3dev-opt:/opt -v "$PWD":/src -w /src ps3-homebrew-lanes bash -c '<command>'`), with `PRIVATE_WORDS`
set; the implementer and the adversary both get `ALL CHECKS PASSED`. Its checks:
1. New files exist; Python compiles; runtime includes only the allowed headers.
2. `regenerate.sh` in a copy gives the committed bytes; each program built and run under `qemu-aarch64` prints its
   expected file and exits 0; `--stats` coverage; the wrappers hold only two `#include` lines.
3. Lanes: host 9, big-endian 8, each `xlat_*` passes in both.
4. Error programs and translator rejections.
5. `ppu-gcc` compile of each generated file with the runtime.
6. Docs headings and the mnemonic list; the link from `docs/cross-toolchains.md`.
7. No personal data, email addresses, binaries or build output.
8. Only files in scope changed since `base_sha` (this folder excluded).

## Checks for the owner
none

## Plan review triage
The review (`00-plan-review.md`) gave PLAN_CHANGES: 2 blockers, 3 majors, 5 minors, 2 nits. All accepted and folded
in; approved by the main session, as the owner asked.
- Blockers: code is decoded from `SHF_EXECINSTR` sections only (the executable segment also holds headers and
  `.rodata`); the generated C has no `#include` and is compiled after `guest.h` (`-include` when alone).
- Majors: a per-class register-31 table; reserved encodings are unsupported, with a 200,000 random-word check;
  `--stats` reports name, width and form, and coverage needs both widths and every form.
- Minors: tests set SP themselves; the C undefined-behaviour traps listed; stronger rejection fixtures (dynamic
  `-no-pie`, PIE, patched class and endianness, truncated) that must exist before use; `pc` in the state,
  `rt_syscall(cpu, addr)`, `_Noreturn` stops, `write` loop errors, Linux error numbers as constants, `objdump`-style
  message formats, `--name` dropped; the speed record uses a compute-only loop.
- Nits: print macros' flag and register use documented; 021 notes (one arena, stack size, `PACIASP`, dispatch) go
  in Limits.
