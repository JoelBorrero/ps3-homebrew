# Translator

## Overview

`translator/recomp.py` is Track B's static recompiler. It reads a small ARM64 Linux program written for this project
and writes C that does the same thing. GCC then builds that C for the host, for the big-endian lane, or for the PS3
with `ppu-gcc`. Ticket 020 handles integer and branch instructions. It handles only the `write` and `exit` system
calls. N64Recomp and XenonRecomp are the models (decision D7 in `docs/plan.md`). The tool uses only Python 3's standard
library, so nothing is vendored and `docs/third-party.md` has no row for it.

```sh
python3 translator/recomp.py <in.elf> <out.c>          # translate
python3 translator/recomp.py --stats <in.elf>          # list the instruction kinds used
python3 translator/recomp.py --raw <in.bin> <hex base> <out.c>   # tests: raw little-endian words as code
gcc -std=c11 -O2 -include translator/runtime/guest.h -o prog out.c translator/runtime/runtime.c
```

`--stats` prints one line `<NAME> <W|X|-> <form>` for each supported instruction kind the code uses, sorted and
unique. `NAME` is the canonical name, before any alias (`CMP` counts as `SUBS`, `LSL` immediate as `UBFM`). The width
is `-` for instructions with one form. The form is one of `imm`, `sreg` (shifted register), `ereg` (extended
register), `reg` or `none`. The last line is `unsupported: <n>`: the number of decoded words that are not supported.

Instruction meanings follow the Arm architecture's pseudocode in ARM DDI 0487: `AddWithCarry`, `DecodeBitMasks`,
`ShiftReg`, `ExtendReg`, `ConditionHolds` and the bitfield moves. `qemu-aarch64` is the oracle for every tested value.

## Input

The input is a static, non-PIE, little-endian ELF64 `EM_AARCH64` executable (`ET_EXEC`). The test programs are built
like this:

```sh
aarch64-linux-gnu-gcc -nostdlib -static -no-pie -Wl,--build-id=none -I tests/translator -o prog.elf prog.S
```

Every `PT_LOAD` segment is copied into the generated C as a byte array with its guest address, memory size and
flags. Code is decoded only from the `SHF_EXECINSTR` sections (`.text` here). With this build line, the one
executable segment also holds the ELF header, the program headers and `.rodata`, which are not code. An ELF without
section headers, or with no executable section, is an error.

The translator exits 2 with `recomp: <file>: <reason>`, writes no output file and prints no traceback when the input
has any of these faults: wrong class, endianness, machine or type; a `PT_INTERP` or `PT_DYNAMIC` segment; a truncated
file; a header or section that points past the end. The output is written to a temporary file and then renamed. It
depends only on the input bytes, never on paths, time or dictionary order.

## Guest state and memory

`translator/runtime/guest.h` holds the guest state:
`typedef struct { uint64_t x[32]; uint64_t sp, pc; uint32_t n, z, c, v; } guest_cpu;`. Generated code never uses
`x[31]`. Register number 31 means SP or the zero register (ZR), depending on the class, as the architecture defines
it:

| Class | Rd = 31 | Rn = 31 | Rm = 31 |
|---|---|---|---|
| `ADD`/`SUB` immediate | SP | SP | - |
| `ADDS`/`SUBS` immediate | ZR | SP | - |
| `ADD`/`SUB` extended register | SP | SP | ZR |
| `ADDS`/`SUBS` extended register | ZR | SP | ZR |
| `AND`/`ORR`/`EOR` immediate | SP | ZR | - |
| `ANDS` immediate | ZR | ZR | - |
| every other class here | ZR | ZR | ZR |

ZR reads as 0, and writes to it are dropped. A 32-bit (`W`) result is zero-extended into the 64-bit register.

`rt_init(segs, count)` gives each segment its own block of memory of its memory size. It copies the segment's file
bytes into the block and fills the rest with zeros. It also adds a 64 KiB stack above every segment, with the
stack's base rounded up to 64 KiB, and returns the stack's top. `main` stores that value in SP. `rt_ptr(addr, len)`
returns a host pointer when `[addr, addr+len)` lies inside one segment or the stack. Otherwise it stops with
`recomp: bad guest address 0x<addr>`.

Guest memory keeps the guest's byte order (little-endian bytes). In 020 the runtime only hands bytes to `write`, so
no byte swapping happens. The rule for 021: every load and store goes through helpers that assemble or split values
byte by byte, in little-endian order, so the code is right on the big-endian PS3.

`qemu-aarch64` starts SP at a different value than the runtime does. So the tests set SP themselves (for example
`mov sp, x14`) before they print anything derived from it, and nothing reads the initial SP, x0 or argc.

## Generated C

The generated file has no `#include`. It must be compiled after `guest.h`. The lane tests include `runtime.c`, which
includes `guest.h`, and then the generated file. A stand-alone compile uses
`-include translator/runtime/guest.h`:

```sh
gcc -std=c11 -O2 -Wall -Wextra -Werror -include translator/runtime/guest.h -c out.c
ppu-gcc -std=c11 -O2 -Wall -Wextra -Werror -include translator/runtime/guest.h -c out.c
```

The file defines the segments, `static void guest_run(guest_cpu *cpu)` and `int main(void)`. `main` calls `rt_init`,
sets PC to the ELF entry and calls `guest_run`. `guest_run` is one function. Each decoded instruction becomes a few C
statements on `uint64_t`/`uint32_t` values, after a comment that holds its address, word and a disassembly-like text.
Every instruction that is a branch target, and the entry, gets a label `L_<hex addr>:`. Direct branches become
`goto`. A branch to an address outside the decoded code calls `rt_stop_branch(addr)`, and so does falling off the
end of the code.

The translator turns every instruction it does not support into `rt_unsupported(addr, word)`. That includes every
reserved or unallocated encoding inside a supported class, for example:
- a 32-bit form with a shift amount of 32 or more, or with `imms` bit 5 set;
- an add/sub shift type of 3;
- an extended-register shift above 4;
- a `DecodeBitMasks` pattern the architecture rejects;
- a bitfield or `EXTR` with `sf` != `N`;
- `MOVZ`/`MOVN`/`MOVK` with `hw` >= 2 in the 32-bit form;
- `SVC` with an immediate other than 0.

`rt_unsupported` prints `recomp: unsupported instruction 0x%08x at 0x%llx`, with lower-case hex and the address
unpadded, as `objdump` prints them. Then it exits 3. All the stop functions are `_Noreturn`, and they act at run
time. So a data word inside a code section does no harm unless the program reaches it.

The C has no undefined behaviour for any guest value. Signed arithmetic is done on unsigned types. No shift reaches
the width of its operand. Arithmetic right shifts and rotates go through helpers (`g_asr*`, `g_ror*`) that work for
every amount from 0 to the width minus 1. These traps are handled explicitly:
- rotate by 0 (`ROR #0`, `EXTR` with lsb 0, `RORV` by 0);
- `CLZ`/`CLS` of 0 (no `__builtin_clz` is used);
- all-ones masks of 64 bits (masks are constants computed in Python);
- 8- and 16-bit values (masked `uint64_t`/`uint32_t` values are used, never promoted `uint8_t` or `uint16_t`);
- negating the minimum value (`0 - x` on unsigned types);
- `INT64_MIN / -1` and division by zero (the divide helpers work on magnitudes);
- the high half of a 128-bit product (computed from 32-bit halves, with no 128-bit type).

## Instructions

Both the 32-bit `W` and the 64-bit `X` forms are supported wherever both exist. The supported instructions:

- Add and subtract: `ADD`, `ADDS`, `SUB`, `SUBS`. These come in immediate form (with an optional `LSL #12`),
  shifted register form (`LSL`/`LSR`/`ASR`) and extended register form (`UXTB` to `SXTX`, shift 0 to 4), including
  the SP forms. `CMP`, `CMN`, `NEG` and `MOV` to or from SP are aliases.
- With carry: `ADC`, `ADCS`, `SBC`, `SBCS` (`NGC`, `NGCS` are aliases).
- Logical: `AND`, `ANDS`, `ORR`, `EOR`, as bitmask immediates or shifted registers (`LSL`/`LSR`/`ASR`/`ROR`).
  `BIC`, `BICS`, `ORN`, `EON` come as shifted registers. `TST`, `MOV` and `MVN` are aliases.
- Move wide: `MOVZ`, `MOVN`, `MOVK`.
- PC-relative: `ADR`, `ADRP` (`ADRP` uses the instruction's own address with the low 12 bits cleared).
- Bitfield: `SBFM`, `BFM`, `UBFM`. `LSL`, `LSR` and `ASR` immediate, `SXTB`/`SXTH`/`SXTW`, `UXTB`/`UXTH`, `SBFX`,
  `UBFX`, `SBFIZ`, `UBFIZ`, `BFI` and `BFXIL` are aliases.
- Extract: `EXTR` (`ROR` immediate is an alias).
- Variable shifts: `LSLV`, `LSRV`, `ASRV`, `RORV`. The amount is taken modulo the width.
- Multiply: `MADD`, `MSUB`, `SMADDL`, `SMSUBL`, `UMADDL`, `UMSUBL`, `SMULH`, `UMULH` (`MUL`, `MNEG`, `SMULL`, `UMULL`
  are aliases).
- Divide: `UDIV`, `SDIV`. Division by zero gives 0. `INT64_MIN / -1` gives `INT64_MIN`, and the 32-bit form behaves
  the same way.
- Bit operations: `CLZ`, `CLS`, `RBIT`, `REV`, `REV16`, `REV32`.
- Conditional select: `CSEL`, `CSINC`, `CSINV`, `CSNEG` (`CSET`, `CSETM`, `CINC`, `CINV`, `CNEG` are aliases).
- Conditional compare: `CCMP`, `CCMN`, in immediate and register forms.
- Hints: `NOP`, plus the other hint encodings as no-ops.
- Branches: `B`, `B.COND` (all 16 conditions; `AL` and `NV` both mean always), `CBZ`, `CBNZ`, `TBZ`, `TBNZ`.
- System call: `SVC` (`#0` only).

Flags follow `AddWithCarry`. The logical flag-setting forms set N and Z from the result and clear C and V.

## System calls

`SVC #0` at address `addr` calls `rt_syscall(cpu, addr)`. The number is in `x8`:

| Number | Call | Behaviour |
|---|---|---|
| 64 | `write(fd, buf, count)` | fd 1 and 2 only. The bytes come from `rt_ptr(buf, count)` and are written with `write(2)` in a loop until done. The guest gets `count`. If a write returns an error or 0, the guest gets -5 (`EIO`). Any other fd gives -9 (`EBADF`). The numbers are Linux's, written as constants. |
| 93, 94 | `exit`, `exit_group` | `fflush`, then `exit(x0 & 0xff)` |
| other | - | `recomp: unsupported system call <n> at 0x<addr>` on stderr, exit 3 |

## Tests

- `tests/translator/src/*.S` are ARM64 programs written for this project in GNU as syntax. Each has only `_start`
  and no C library. They print using only integer instructions and `SVC`, with the macros in
  `tests/translator/print.inc`:
  - `PRINT_HEX` writes the 16 hex digits of a register, one `write` per digit. It finds the digit in `"0123456789abcdef"` in `.rodata`, whose
    address comes from `ADRP` + `ADD`.
  - `CHECKF` first saves `NZCV` into x12 with `CSET`/`CINC`, so it must come straight after the instruction under
    test. Then it prints a label, the value and the flags.
  - The macros use x0-x2 and x8-x12 and change the flags. Tested values live in x13-x28.
  - `arith`: add, sub, adc, sbc and their flag-setting forms on edge values; immediate, shifted and extended forms;
    W and X; the SP forms.
  - `logic`: logical immediates, shifted-register logic, move wide, bitfield aliases, `EXTR`, variable shifts by 0,
    1, 31, 32, 63 and 64, and `CLZ`, `CLS`, `RBIT` and the `REV`s.
  - `muldiv`: the multiplies and divides, including division by zero and `MIN / -1`.
  - `branch`: all 16 conditions under all 16 NZCV patterns and after real comparisons; `CBZ`/`CBNZ`; `TBZ`/`TBNZ` on
    bits 0, 31, 32 and 63; the conditional selects; `CCMP`/`CCMN` both ways.
  - `loops`: Collatz step counts for 1 to 30, the GCD of 10 pairs by subtraction, and a wrapping 32-bit counter.
  - `err_syscall` and `err_insn`: a `read` system call and an `LDR`. Each must stop with its message and exit 3.
- Together the five main programs use every instruction above in each width it has. They use each form of
  `ADD`/`ADDS`/`SUB`/`SUBS` (`imm`, `sreg`, `ereg`), of `AND`/`ANDS`/`ORR`/`EOR` (`imm`, `sreg`) and of `CCMP`/`CCMN`
  (`imm`, `reg`). `--stats` reports `unsupported: 0` for each. The ticket's `checks.sh` holds the required list.
- `bash tests/translator/regenerate.sh` must run in the lanes container, because it needs the cross tools. It builds
  each program in a temporary folder and runs it under `qemu-aarch64`, which must exit 0. Then it writes:
  - `tests/translator/expected/<name>.txt`, the original's output;
  - `tests/translator/generated/<name>.c`;
  - the lane tests `tests/{host,big-endian}/xlat_<name>/main.c`, each two `#include` lines: the runtime and the
    generated file;
  - `xlat_<name>.expected`.

  The `.elf` files are never kept.
- The host and big-endian lanes build and run the `xlat_*` tests, so the translation runs on a little-endian and a
  big-endian 64-bit CPU. Each generated file also compiles with `ppu-gcc`. Running on the PS3 starts at ticket 025.
- The ticket's checks also feed 200,000 seeded random words through `--raw`. The translator must not fail, and the C
  must compile with `-Werror`.

## Limits

- Ticket 020 has no loads or stores, no stack use and no `BL`, `BLR`, `BR` or `RET` (all ticket 021), and no floating
  point or SIMD (022).
- For 021:
  - one arena from the lowest segment to the stack top, with one base-and-bound check, may replace the per-segment
    search in `rt_ptr`;
  - the 64 KiB stack is small for 023's C library;
  - the single `goto` function needs a dispatch table, a `switch` on the address, for indirect branches.
- The pointer-authentication hints (`XPACLRI`, `PACIA1716`, `PACIB1716`, `AUTIA1716`, `AUTIB1716` and the `Z` and
  `SP` forms such as `PACIASP` and `AUTIASP`) are unsupported: under `qemu-aarch64`'s default CPU they change x17 or
  x30, or kill the program on a bad pointer, so a no-op would be silently wrong. Other hints, `BTI` included, run as
  no-ops. The cross GCC here does not turn on branch protection by default.
- `SMULH` and `UMULH` with an `Ra` field other than 31 (a should-be-one field) are unsupported.
- `write` cuts the fd to 32 bits as Linux does. Its errors are simplified: a failing host write gives the guest -5
  (`EIO`), and a zero-length write returns 0 before the fd is checked; Linux would give -9 (`EBADF`) in both cases.
- The ELF reader accepts at most 15 loadable segments (more stop at start-up), takes the first of overlapping
  segments, and a `write` buffer must lie inside one segment; linker output has none of these cases.
- The flags live in the `guest_cpu` struct, and GCC optimises only within what it can prove. There is no
  optimisation of the generated C beyond GCC's own, and no interpreter fallback.
- Speed was recorded once in ticket 020's implementation report (`.pipeline/020-recompiler-skeleton/02-impl-report.md`),
  not checked.
