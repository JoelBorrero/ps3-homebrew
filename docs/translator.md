# Translator

## Overview

`translator/recomp.py` is Track B's static recompiler. It reads a small ARM64 Linux program written for this project
and writes C that does the same thing. GCC then builds that C for the host, for the big-endian lane, or for the PS3
with `ppu-gcc`. Ticket 020 added integer and branch instructions; ticket 021 added loads and stores, the stack, calls,
returns and indirect branches; ticket 022 added floating point and a committed list of vector instructions (see
"Floating point and vectors"); ticket 023 added statically linked C library programs, whose library calls go to
wrappers in the runtime (see "C library"); ticket 024 added libnx programs (see "libnx programs (024)"); ticket 026 added the framebuffer and `itoa` for a
third-party game (see "Framebuffer (026)"); ticket 027 added `--count` (see "Counting (027)"); ticket 028 made the C
faster: switch cases only where control can enter, guest registers and flags in C locals, flags only where read (see
"Entry points (028)", "Locals and flags (028)" and "Measuring the translated code (028)"); ticket 030 added four
SIMD forms; ticket 031 added threads, atomics and thread-local storage for C library programs (see "Threads (031)").
Ticket 034 added SDL2 programs' video and render calls, by symbol (see "SDL2 video and render (034)"), ticket 035 the
rest of the ordinary 2D renderer calls (see "SDL2 render part 2 (035)"), ticket 036 surfaces (see "SDL2 surfaces
(036)"), ticket 037 events, controllers and time (see "SDL2 events, controllers and timers (037)"), ticket 038
audio (see "SDL2 audio (038)"), ticket 039 files, pictures and sounds (see "SDL2 files and images (039)"),
ticket 041 saved files and `fopen` (see "Files (041)"), and ticket 051 newlib's maths functions (see "Maths and C calls
(051)").
It handles
only the `write` and `exit` system calls. N64Recomp and XenonRecomp are the models (decision D7 in `docs/plan.md`).
The tool uses only Python 3's standard library, so nothing is vendored and `docs/third-party.md` has no row for it.

```sh
python3 translator/recomp.py <in.elf> <out.c>          # translate
python3 translator/recomp.py --stats <in.elf>          # list the instruction kinds used
python3 translator/recomp.py --vector-list             # print the vector list (see "Floating point and vectors")
python3 translator/recomp.py <in.elf> <out.c> --map <map>  # a C library program: its own code only (see "C library")
python3 translator/recomp.py --stats <in.elf> --map <map>  # the same listing, for the program's own code
python3 translator/recomp.py --functions <in.elf> --map <map>  # the functions translated, sorted
python3 translator/recomp.py --lib-calls <in.elf> --map <map>  # the replaced library functions it calls, sorted
python3 translator/recomp.py --lib-list                # print the wrapper list (see "C library")
python3 translator/recomp.py <in.elf> <out.c> --nx-map <map>  # a libnx program (see "libnx programs (024)")
python3 translator/recomp.py --nx-list                 # print the libnx wrapper list (see "libnx programs (024)")
python3 translator/recomp.py --sdl-list                # print the SDL2 wrapper list (see "SDL2 video and render (034)")
python3 translator/recomp.py --count <in.elf> <out.c> --nx-map <map>  # the same C plus counters (see "Counting (027)")
python3 translator/recomp.py --count=words <in.elf> <out.c> --nx-map <map>  # plus a counter per word (028)
python3 tools/expansion.py --breakout <out dir> [--recomp <recomp.py>]  # PPU instructions per guest instruction (028)
python3 translator/recomp.py --raw <in.bin> <hex base> <out.c>   # tests: raw little-endian words as code
gcc -std=c11 -O2 -include translator/runtime/guest.h -o prog out.c translator/runtime/runtime.c
```

`--stats` prints one line `<NAME> <W|X|-> <form>` for each supported instruction kind the code uses, sorted and
unique. `NAME` is the canonical name, before any alias (`CMP` counts as `SUBS`, `LSL` immediate as `UBFM`). The width
is `-` for instructions with one form, and for the byte and halfword loads and stores that only write a `W`
register. The form is one of `imm`, `sreg` (shifted register), `ereg` (extended register), `reg` or `none`; for loads
and stores it is the addressing form: `uoff` (unsigned scaled offset), `pre`, `post`, `unsc` (unscaled, the
`LDUR`/`STUR` family, reported under the `LDR`/`STR` name), `lit` (PC-relative literal), `off` (pair signed offset),
`base` (`LDAR`/`STLR`, and since 031 the exclusives, `CAS` and the LSE operations), `tpidr` (031: `MRS`/`MSR` of
`TPIDR_EL0`), or `reg-lsl`, `reg-uxtw`, `reg-sxtw`, `reg-sxtx` for a register offset, with `-s` appended
when the `S` bit (scale) is set. Floating-point and vector instructions use other widths and forms, listed under
"Floating point and vectors". Then (ticket 028) `entries: <n> of <m> words`, the words that get a `case` (see
"Entry points (028)"), and `functions kept whole: <k>`, the functions whose every word is an entry because they hold
a `BR`. The last line is `unsupported: <n>`: the number of decoded words that are not supported.

Instruction meanings follow the Arm architecture's pseudocode in ARM DDI 0487: `AddWithCarry`, `DecodeBitMasks`,
`ShiftReg`, `ExtendReg`, `ConditionHolds` and the bitfield moves. `qemu-aarch64` is the oracle for every tested value.

## Input

The input is a static, non-PIE, little-endian ELF64 `EM_AARCH64` executable (`ET_EXEC`). The assembly test programs
are built like this:

```sh
aarch64-linux-gnu-gcc -nostdlib -static -no-pie -Wl,--build-id=none -I tests/translator -o prog.elf prog.S
```

The C test programs are built with `tests/translator/csrc/tiny.c` (no C library) in exactly two commands:

```sh
F="-std=c11 -O2 -ffreestanding -nostdlib -static -no-pie -fno-stack-protector -mgeneral-regs-only -mbranch-protection=none -fno-pic -Wl,--build-id=none"
aarch64-linux-gnu-gcc $F -I tests/translator/csrc -c -fno-builtin -fno-tree-loop-distribute-patterns -o tiny.o tests/translator/csrc/tiny.c
aarch64-linux-gnu-gcc $F -I tests/translator/csrc -o prog.elf tests/translator/csrc/prog.c tiny.o
```

`-mgeneral-regs-only` keeps floating-point and SIMD registers out of the compiled code. The floating-point programs
`cfloat` and `cvec` (ticket 022) drop it and add `-fno-math-errno`, so `__builtin_sqrt` and friends are single
instructions; `cvec` is built at `-O3`, which vectorises its loops. `tiny.c` is always built with the flags above.
The C library programs of ticket 023 are built differently, against glibc with a linker map (see "C library").
`-mbranch-protection=none` keeps out the pointer-authentication and BTI hints. `tiny.c` is compiled alone with
`-fno-builtin -fno-tree-loop-distribute-patterns`, so its `memcpy`, `memmove`, `memset` and `memcmp` never become
calls to themselves.

Without `--map`, every `PT_LOAD` segment is copied into the generated C as a byte array with its guest address, memory
size and flags. Code is decoded only from the `SHF_EXECINSTR` sections (`.text` here). With this build line, the one
executable segment also holds the ELF header, the program headers and `.rodata`, which are not code. An ELF without
section headers, or with no executable section, is an error. A segment with no file bytes (`.bss` only) may have any
file offset. The `STT_FUNC` symbols of the symbol table mark where functions start (see "Calls and
indirect branches"). Since ticket 028 they are also entry points, so an ELF with no symbol table (stripped) is refused
with `recomp: <file>: no symbol table (a stripped ELF: its entry points cannot be found)` (see "Entry points
(028)"). `--raw` input has no symbols: its entries come from the other rules.

The translator exits 2 with `recomp: <file>: <reason>`, writes no output file and prints no traceback when the input
has any of these faults: wrong class, endianness, machine or type; a `PT_INTERP` or `PT_DYNAMIC` segment; a truncated
file; a header or section that points past the end. The output is written to a temporary file and then renamed. It
depends only on the input bytes, never on paths, time or dictionary order.

## Guest state and memory

`translator/runtime/guest.h` holds the guest state:
`typedef struct { uint64_t x[32]; uint64_t sp, pc; uint32_t nf, zf, cf, vf; uint64_t v[32][2]; } guest_cpu;`.
`nf` to `vf` are the NZCV flags (each 0 or 1; ticket 022 renamed them from `n`, `z`, `c` and `v` to free the name
`v` for the FP and SIMD registers, see "Floating point and vectors"). Generated code never uses `x[31]`. Register number 31 means SP or the zero register (ZR), depending on the class, as the architecture defines
it:

| Class | Rd = 31 | Rn = 31 | Rm = 31 |
|---|---|---|---|
| `ADD`/`SUB` immediate | SP | SP | - |
| `ADDS`/`SUBS` immediate | ZR | SP | - |
| `ADD`/`SUB` extended register | SP | SP | ZR |
| `ADDS`/`SUBS` extended register | ZR | SP | ZR |
| `AND`/`ORR`/`EOR` immediate | SP | ZR | - |
| `ANDS` immediate | ZR | ZR | - |
| loads and stores, all forms (`Rt`, `Rt2` in the Rd column) | ZR | SP | ZR (register offset) |
| `BR`, `BLR`, `RET` | - | ZR (the target is 0, so dispatch stops) | - |
| every other class here | ZR | ZR | ZR |

ZR reads as 0, and writes to it are dropped. A 32-bit (`W`) result is zero-extended into the 64-bit register. A
store of ZR writes zeros; a load into ZR still makes its access (so a bad address still stops), and drops the value.

Guest memory is one arena: one block from the lowest segment's start, rounded down to 4 KiB, to the stack's top.
`rt_init(segs, count)` allocates it, zero-filled, and copies each segment in order: its file bytes, then zeros up to
its memory size. Where segments overlap, later bytes overwrite earlier ones, as a loader would. The stack is 1 MiB.
Its base is the highest segment end rounded up to 64 KiB, plus a 64 KiB gap that is still inside the arena (it only
keeps the stack away from `.bss`). `rt_init` returns the stack's top, and `main` stores it in SP. An arena above
192 MiB stops at start with `recomp: guest memory span too large` and exit 3.

`rt_ptr(addr, len)` is one base-and-bound check, `static inline` in `guest.h` over `rt_mem`, `rt_mem_start` and
`rt_mem_size` (declared `extern` there, defined in `runtime.c`), so a generated file compiled alone still inlines it.
It returns a host pointer when `[addr, addr+len)` lies inside the arena, otherwise NULL. Its arithmetic is unsigned,
so a range that wraps around 2^64 is outside too. There are no permissions: a store into code or read-only data
succeeds in guest memory, but never changes the translated code (no self-modifying code).

Every load and store of the generated C goes through the always-inlined helpers `g_ld8m`, `g_ld16m`, `g_ld32m`,
`g_ld64m` and `g_st8m` to `g_st64m` in `guest.h` (ticket 028). They take the arena as three arguments, the chunk's
locals `mem`, `mem_lo` and `mem_n`, which are `rt_mem`, `rt_mem_start` and `rt_mem_size` read once when the chunk is
entered (the arena never moves after `rt_init`). The runtime's own code uses `g_ld8` to `g_st64`, the same accesses
on the globals. They check the range as `rt_ptr` does (one subtraction, two unsigned compares) and copy with
`memcpy`, so any alignment works (Linux user
mode allows unaligned accesses to normal memory). Guest memory keeps the guest's byte order (little-endian bytes) on
every host: on a big-endian host (`__BYTE_ORDER__ == __ORDER_BIG_ENDIAN__`, as on the PS3) the value is swapped
with `__builtin_bswap16`, `__builtin_bswap32` or `__builtin_bswap64`. A header compiled where `__BYTE_ORDER__` is
neither stops with `#error`. Each helper takes the accessing instruction's address as a constant, so a bad address
stops with `recomp: bad guest address 0x<addr> at 0x<pc>` and exit 3. A `write` buffer outside the arena stops the
same way, with the `SVC`'s address. SP alignment is not checked.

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

The file defines the segments, one C function per chunk of code, the chunk table `guest_chunks` and `int main(void)`.
`main` calls `rt_init`, sets PC to the ELF entry and calls `rt_run` (see "Calls and indirect branches"). Each decoded
instruction becomes a few C statements on `uint64_t`/`uint32_t` values, after a comment that holds its address, word
and a disassembly-like text. Since ticket 028 a word gets a label `L_<hex addr>:` only when it is an entry point or
the target of a `goto` in its chunk, and the statements work on the chunk's locals, not on `cpu` (see "Locals and
flags (028)").

The translator turns every instruction it does not support into `rt_unsupported(addr, word)`. That includes every
reserved or unallocated encoding inside a supported class, for example:
- a 32-bit form with a shift amount of 32 or more, or with `imms` bit 5 set;
- an add/sub shift type of 3;
- an extended-register shift above 4;
- a `DecodeBitMasks` pattern the architecture rejects;
- a bitfield or `EXTR` with `sf` != `N`;
- `MOVZ`/`MOVN`/`MOVK` with `hw` >= 2 in the 32-bit form;
- `SVC` with an immediate other than 0;
- the load and store encodings listed under "Instructions" as unsupported.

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
- Calls and indirect branches: `BL`, `BLR`, `BR`, `RET` (any register; see "Calls and indirect branches").
- System call: `SVC` (`#0` only).
- Loads and stores of the general-purpose registers:
  - `LDR` and `STR` (`W` and `X`), `LDRB`, `STRB`, `LDRH`, `STRH`, `LDRSB` and `LDRSH` (to `W` and `X`) and `LDRSW`,
    with an unsigned scaled offset, pre-index, post-index, a register offset (`LSL`, `UXTW`, `SXTW`, `SXTX`, scaled by
    the access size when `S` is set) and the unscaled `LDUR` family. `LDR` (`W`, `X`) and `LDRSW` also as literals.
  - `LDP` and `STP` (`W` and `X`) and `LDPSW`: signed offset, pre-index and post-index.
  - `LDAR`, `LDARB`, `LDARH`, `STLR`, `STLRB`, `STLRH` as plain loads and stores in a program without threads; in a
    threaded program (ticket 031) as acquire loads and release stores.
  - Ticket 031 (see "Threads (031)"): the exclusives `LDXR`, `LDAXR`, `STXR`, `STLXR` (`B`, `H`, `W`, `X`), `CAS`
    with its `A`/`L` variants and sizes, the LSE operations `LDADD`, `LDCLR`, `LDEOR`, `LDSET` and `SWP` (and the
    `ST<op>` aliases) with their `A`/`L` variants and sizes, `DMB`, and `MRS`/`MSR` of `TPIDR_EL0`.
  - `PRFM` and `PRFUM` (immediate, register, literal and unscaled) as no-ops: they never access memory, so a
    prefetch of a bad address does nothing.
  - The FP and SIMD registers' loads and stores: see "Floating point and vectors".
  - Unsupported (`rt_unsupported`): the exclusive and compare-and-swap pairs (`LDXP`, `STXP`, `CASP`), the LSE
    `LDSMAX`, `LDSMIN`, `LDUMAX`, `LDUMIN`, `CLREX`, `DSB`, `ISB`,
    `LDRAA`/`LDRAB`, `LDLAR`/`STLLR`, `LDAPR`, `LDAPUR`; the unprivileged `LDTR` and the general-register non-temporal
    `LDNP`/`STNP` forms; `STGP` and pair `opc=11`; single-register `size=10/11` with `opc=11`, and `PRFM`'s encoding with pre- or
    post-index; a register offset with `option<1> == 0`; `LDAR`/`STLR` whose `Rs` or `Rt2` field is not all ones; and
    the encodings the architecture calls unpredictable: writeback with `Rn == Rt` (or `Rt2`) and `Rn != 31`, and
    `LDP`/`LDPSW` with `Rt == Rt2`. So `str xzr, [sp, #-16]!` and `stp xzr, xzr, [sp, #-16]!` are supported.
  - A pre-index access uses the base plus the offset and writes that back; a post-index access uses the old base
    and then adds the offset. Addresses wrap modulo 2^64. A pair loads both values before it writes any register,
    so `ldp x0, x1, [x0]` works.

Flags follow `AddWithCarry`. The logical flag-setting forms set N and Z from the result and clear C and V.

## Calls and indirect branches

The code is split into chunks: one per `STT_FUNC` symbol, from its address to the next function symbol or the end of
its section, and fixed runs where no function symbol starts the code (the start of a section, or a program without
symbols). A chunk longer than 1,024 words is split. Each chunk is a C function
`static void chunk_<addr>(guest_cpu *cpu)` that loads its locals and then does `switch (cpu->pc)`, with one `case` per
entry point in the chunk (see "Entry points (028)"; before 028, one per word), each `goto L_<addr>;`, and `default:
rt_stop_dispatch(cpu->pc)`. A direct branch (`B`, `B.COND`, `CBZ`, `CBNZ`, `TBZ`, `TBNZ`, `BL`) to a word in the same
chunk is a `goto`. Any transfer out of the chunk sets `cpu->pc` and returns: a direct branch elsewhere, `BL` to
another chunk, `BLR`, `BR`, `RET`, and falling off the chunk's end.

`rt_run(cpu, chunks, count)` in `runtime.c` loops forever: it finds the chunk holding `cpu->pc` by binary search in
`guest_chunks` (start and end addresses, sorted; the table from guest address to translated code) and calls it. An
address in no chunk, or not 4-byte aligned, calls `rt_stop_dispatch(addr)`, which prints `recomp: no code at
0x<addr>` and exits 3. The entry goes through the same loop. The loop ends only through a system call (`exit`) or a
stop.

`BL` writes its address + 4 to x30. `BLR` reads its register before it writes x30, so `BLR x30` works. `BR`, `BLR`
and `RET` take any register; register 31 there is XZR, so the target is 0 and dispatch stops. Before 028 every word
was a case, so any computed target worked without analysis; since 028 an indirect transfer works when its target is
an entry point, and stops loudly otherwise (see "Entry points (028)").
Calls do not use C recursion, so the guest's call depth is limited only by the guest stack. `BLRAA`, `RETAA` and the
other pointer-authenticated branches, `ERET` and `DRPS` are unsupported.

## Floating point and vectors

Ticket 022 added scalar floating point in single and double precision, the loads and stores of the FP and SIMD
registers, and the Advanced SIMD instructions on a committed list. Semantics follow the Arm pseudocode with FPCR = 0,
and `qemu-aarch64` is the oracle for every printed bit, NaN payloads, signed zeros and saturated conversions
included.

**Storage.** `guest_cpu` holds the 32 FP and SIMD registers as `uint64_t v[32][2]`: `v[n][0]` is bits 0 to 63 of
register n and `v[n][1]` bits 64 to 127. Element i of e bits sits at bit i*e, as the architecture numbers it, and it
is read and written with shifts and masks on the two words, never through a byte view, so the code is the same on
both byte orders. A Q load puts bytes 0 to 7 of guest memory (little-endian) in `v[n][0]` and bytes 8 to 15 in
`v[n][1]`, through `g_ld64`. Every write to a B, H, S or D register, and every 64-bit vector result, zeroes the rest
of the 128 bits. `FMOV Vd.D[1], Xn` writes only `v[d][1]`.

**FPCR and FPSR.** The program runs with FPCR = 0, as Linux starts it: round to nearest even, no flush-to-zero, no
default-NaN mode, AH = 0. The exception flags (FPSR) are not kept. `MRS` and `MSR` of FPCR and FPSR stay unsupported,
so a program that reads or changes them stops instead of running wrong.

**Values are bits.** Registers hold bits, and every FP helper takes and returns `uint32_t` (single) or `uint64_t`
(double). The helpers that do arithmetic, compares, conversions, rounding and every per-element vector operation
are `rt_` functions defined in `runtime.c` and declared in `guest.h` (inlining the full helpers made the generated C
three to four times slower to compile). Since 032, scalar `FADD`, `FSUB`, `FMUL`, `FDIV`, `FCMP` and `FCMPE` call
small inline fast paths in `guest.h` instead, which call the `rt_` helper only for a NaN (see "Floating-point speed
(032)"). Bit moves (`FMOV`, `FABS`, `FNEG`, `FCSEL`, the bitwise vector operations, `MOVI`, loads and stores) are
inline. A NaN input or result is handled as `FPProcessNaNs` and `FPProcessNaNs3` do: a signalling NaN first, in
operand order, quieted (the top
fraction bit set); then a quiet NaN. For the fused forms the order is addend, then the two factors, and a quiet-NaN
addend with an infinity times zero gives the default NaN. `FMSUB`, `FNMADD` and `FNMSUB` negate their operands
before that (so a NaN's sign flips), while `FNMUL` negates the product after it (so a NaN result, the default NaN
included, changes sign). A result that is NaN for any other reason (infinity minus infinity, zero times infinity,
the square root of a negative number) is the default NaN, `0x7fc00000` or `0x7ff8000000000000`. Host `float` and
`double` give the Arm results for add, subtract, multiply, divide, square root and fused multiply-add on non-NaN
values (IEEE round to nearest even). Since 032, add, subtract, multiply and divide, and the fused multiply-add where
the host has the instruction, run the host operation first and do the NaN handling only when the result is a NaN
(a NaN input always gives a NaN result, so a result that is not a NaN is the Arm result); square root and the
integer fused multiply-add still test for NaNs first.
`FMIN`/`FMAX` order -0 below +0; `FMINNM`/`FMAXNM` replace one quiet NaN against a number by the infinity that loses.
Compares return NZCV: equal 0110, less 1000, greater 0010, unordered 0011 (`FCMPE` behaves as `FCMP`: no flags are
kept).

**No maths library.** The lanes keep their flags (the big-endian lane links no `-lm`), so nothing may call `libm`:
square root is guarded on the value itself (`if (!(x >= 0)) return the default NaN; return __builtin_sqrt(x);`, which
GCC compiles without the `sqrt` call that `errno` would otherwise need); the `FRINT` family and the conversions to
and from integers work on the bits; and fused multiply-add is `__builtin_fma`/`__builtin_fmaf` only where the
compiler has it as an instruction (`__FP_FAST_FMA` and `__FP_FAST_FMAF`, as on both PowerPC compilers). Elsewhere
(baseline x86-64, where it would call `fma`) `runtime.c` computes it exactly on integers: the 106-bit product and the
addend are aligned in 128 bits with a sticky bit and rounded once. The conversions saturate, turn NaN into 0 and
never cast an out-of-range value in C. Integer to FP conversions (also from 64 bits to single precision) round once,
from the exact integer. No code uses the C type for 128-bit quad precision.

**Compile flags.** `guest.h` stops with `#error` when `__FAST_MATH__` is defined, when `__FLT_EVAL_METHOD__` is not
0 (no excess precision), and when `__STRICT_ANSI__` is not defined. An ISO mode such as `-std=c11` sets
`-ffp-contract=off`, so GCC never fuses a separate multiply and add of the helpers into one instruction (with
`-std=gnu11` it does, on PowerPC); GCC ignores `#pragma STDC FP_CONTRACT`. The host must not flush subnormals to
zero (Linux does not). The Cell PPU's subnormal behaviour is assumed to be IEEE and is checked on the PS3 (025).

**Scalar instructions** (S and D; half precision, BFloat16, `FJCVTZS`, `FRINT32*`/`FRINT64*` and `FCVT` to or
from H are unsupported):
- `FMOV` (register, immediate, and to and from W and X registers, including the upper half `V.D[1]`);
- `FADD`, `FSUB`, `FMUL`, `FDIV`, `FNMUL`, `FMADD`, `FMSUB`, `FNMADD`, `FNMSUB`, `FABS`, `FNEG`, `FSQRT`;
- `FMIN`, `FMAX`, `FMINNM`, `FMAXNM`;
- `FRINTN`, `FRINTA`, `FRINTP`, `FRINTM`, `FRINTZ`, `FRINTX`, `FRINTI` (the last two round to nearest even);
- `FCMP`, `FCMPE` (register and zero forms), `FCCMP`, `FCCMPE`, `FCSEL`;
- `FCVT` between single and double precision (a NaN is quieted and its payload moved);
- `FCVTNS`, `FCVTNU`, `FCVTAS`, `FCVTAU`, `FCVTPS`, `FCVTPU`, `FCVTMS`, `FCVTMU`, `FCVTZS`, `FCVTZU` to W and X, and
  `SCVTF`, `UCVTF` from W and X; `FCVTZS`, `FCVTZU`, `SCVTF` and `UCVTF` also with a fixed-point scale;
- `SCVTF`, `UCVTF`, `FCVTZS` and `FCVTZU` from one SIMD&FP register to another, S to S and D to D (040; see "SIMD forms
  (040)").

**Loads and stores** of B, H, S, D and Q registers: `LDR` and `STR` with an unsigned offset, pre- and post-index, a
register offset (with its extends and scaling) and unscaled; `LDR` literal of S, D and Q; `LDP`, `STP` (offset,
pre, post) and `LDNP`, `STNP` (offset) of S, D and Q. Rt and Rt2 are V registers, so writeback with Rt numbered like
Rn is valid (`ldr q0, [x0], #16`); only a load pair with Rt == Rt2 is unpredictable and unsupported. The structure
loads and stores (`LD1` to `LD4`, `ST1` to `ST4`, the replicate forms) are unsupported.

**`--stats` names.** For scalar FP the width is the register size, `S` or `D` (also `B`, `H`, `Q` for loads and
stores); `FCVT` uses its source size as the width and the destination, `s` or `d`, as the form. Forms: `reg` for
arithmetic, selects, rounding and register moves; `zero` for a compare with zero; `imm` for `FMOV` immediate; `w`,
`x`, `w-fix`, `x-fix` for the conversions (the general register's size, and the fixed-point forms; `reg` when both
registers are SIMD&FP ones); `to-w`, `to-x`,
`from-w`, `from-x` for `FMOV` to or from a general register, with width `D1` for the upper half; loads and stores use
the integer form names. A vector entry's width is its arrangement (`8B`, `16B`, `4H`, `8H`, `2S`, `4S`, `1D`, `2D`;
scalar Advanced SIMD forms `1B`, `1H`, `1S`, `1D`) and its form one of `vec` (three registers of the same
arrangement), `imm` (an immediate operand, as `MOVI` or a shift), `elem` (by element), `across` (across lanes),
`pair`, `widen`, `narrow` and `ldst`.

**The vector list.** Every Advanced SIMD instruction outside the scalar set and the loads and stores above is
supported only if its `--stats` line is on this list; any other word of an Advanced SIMD class stops as unsupported
(a four-register `TBX` in `err_vec`, for example). The list lives in `recomp.py` as data and
`python3 translator/recomp.py --vector-list` prints it; it must equal the lines below. It was measured from `cvec`
(GCC 13.3, `-O3`) and `cfloat` (`MOVI 2S` and `MOVI 1D` load FP constants and zero), and it could hold at most 30
entries in ticket 022. The entries from `ADD 1D vec` on are 051's (see "SIMD forms (051)"). Each entry works per element as the pseudocode says (`BIT`: d = d ^ ((d ^ n) & m); `BSL`:
d = m ^ ((m ^ n) & d); `CMGT` signed, all ones when true; `SSHR` by 32 fills with the sign; `ADDV` writes an S
register; `FMUL` by element reaches registers 16 to 31 through the M bit, as `fmul v0.4s, v1.4s, v22.s[2]` in
`simd`; `FADD` and `FMUL` per element with the scalar NaN rules; `MOVI` as `AdvSIMDExpandImm`, the 64-bit forms
zeroing the upper half).

<!-- vector-list -->
```
ADD 16B vec
ADD 4S vec
ADDV 4S across
AND 16B vec
BIT 16B vec
BSL 16B vec
CMGT 4S vec
EOR 16B vec
FADD 4S vec
FMUL 4S elem
FMUL 4S vec
INS S from-w
LD1 S lane
MOVI 1D imm
MOVI 2S imm
MOVI 4S imm
MUL 4S vec
ORN 16B vec
SHL 4S imm
SSHR 2S imm
SSHR 4S imm
SUB 4S vec
UMAX 16B vec
UMOV D to-x
ZIP1 4S vec
ADD 1D vec
ADD 2S vec
ADDV 8B across
AND 8B vec
BIC 8B vec
BIF 8B vec
BIT 8B vec
BSL 8B vec
CNT 8B vec
EOR 8B vec
FABD 1D vec
FABD 1S vec
FCMLT 1S zero
MOVI 2D imm
MVNI 2S imm
MVNI 4S imm
NEG 2S vec
ORN 8B vec
ORR 8B vec
SHL 1D imm
SHL 2S imm
SUB 1D vec
SUB 2S vec
UMAXP 4S vec
UMOV B to-w
UMOV H to-w
UMOV S to-w
UQSUB 1H vec
USHR 1D imm
USHR 2S imm
```
<!-- /vector-list -->

Wider coverage (16- and 64-bit integer and double-precision vectors, widening and narrowing, the structure loads)
is for a later ticket.

### SIMD forms (030)

Ticket 030 added the four entries GCC's vectoriser makes in switch-breakout, so Breakout builds with upstream's flags
(`-O2`, no `-fno-tree-vectorize`). Their width is the element size (`S`, `D`), and their forms are `from-w` (from a
general register), `to-x` (to a general register), `vec` and `lane` (one element of a structure load):

| Entry | Encoding | Semantics | Breakout (upstream's flags) |
|---|---|---|---|
| `INS S from-w` | `mov vD.s[i], wN` (INS, general; Q = 1, imm5 = `i:100`, imm4 = `0011`) | element i (0 to 3) = `wN` (WZR for 31); the other three elements kept | 7 (`mov v30/v31.s[1], wN`) |
| `ZIP1 4S vec` | `zip1 vD.4s, vN.4s, vM.4s` (permute, opcode `011`, size `10`, Q = 1) | d = n0, m0, n1, m1 (element 0 first); the operands are read before d is written | 4 |
| `UMOV D to-x` | `mov xD, vN.d[i]` (UMOV; Q = 1, imm5 = `i:1000`, imm4 = `0111`) | `xD` = bits 64i to 64i+63 of vN; XZR discards | 6 (3 of `d[0]`, 3 of `d[1]`) |
| `LD1 S lane` | `ld1 {vT.s}[i], [xN\|sp]` (single structure, no writeback, opcode `100`, size `00`, i = Q:S) | element i = the guest's little-endian 32-bit load (`g_ld32`) at `xN`; the other elements kept | 1 (`ld1 {v31.s}[1], [x1]`) |

Each is inline: shifts and masks on `v[n][0]` and `v[n][1]` (element i is in `v[n][i >> 1]` at bit `32 * (i & 1)`),
never a byte view, so the same code runs on both byte orders. Other element sizes, arrangements and the
writeback form of `LD1` stay unsupported. The test is `simd2` (see "Tests").

**The survey** (the procedure for the next game; run in the lanes container with devkitPro's volume, in a folder
outside the repo because the build carries newlib's build paths):

```sh
mkdir -p /var/tmp/s030/src && cp -R third_party/switch-breakout/. /var/tmp/s030/src/
(cd /var/tmp/s030/src && git apply -p1 "$OLDPWD/ports/breakout/breakout.patch")
make -C /var/tmp/s030/src                         # upstream's flags (no DEFINES), DEVKITPRO=/opt/devkitpro
python3 translator/recomp.py --stats /var/tmp/s030/src/switch-breakout.elf \
  --nx-map /var/tmp/s030/src/build/switch-breakout.map | tail -n 1      # unsupported: <n>
/opt/devkitpro/devkitA64/bin/aarch64-none-elf-objdump -d --no-show-raw-insn /var/tmp/s030/src/build/*.o \
  | grep -E '\b[vq][0-9]+'                                              # every instruction on a vector register
```

`--stats` prints only the count; the per-form list comes from the objdump lines (the `/* ... (unsupported) */`
comments in the generated C give the same words). The same for `tests/switch/hello` (nxhello), built as
`tests/switch-host/xlat_nxhello/generate.sh` builds it (plain `make`, so already upstream's flags). Result before
030: switch-breakout `unsupported: 18`, exactly the four forms above (7 + 4 + 6 + 1; its `ldr q` and `stur q` were
already supported); nxhello `unsupported: 0` and no vector instruction. After 030 both report `unsupported: 0`.
The C library test programs (`clib`, `cheap`, `cheapbig`, `cstr`) keep `-fno-tree-vectorize` (023's choice; not surveyed).

### SIMD forms (040)

Starfall (see [starfall.md](starfall.md)), built without GCC's vectoriser, needs five forms that no program had before:
- **Conversions inside the SIMD&FP registers.** GCC loads an `int` straight into an S register and converts it there:
  `SCVTF`, `UCVTF`, `FCVTZS` and `FCVTZU`, `Sd, Sn` and `Dd, Dn` (`0x5e21d800` and its neighbours in `U` and `sz`). The
  integer has the FP value's size. They are the same helpers as the conversions from and to W and X (round to nearest
  even, since FPCR is 0; saturation; a NaN gives 0), and the rest of the V register is zeroed. They are in the scalar
  set, not on the vector list.
- **`SSHR` by immediate, `.2S`**, next to 022's `.4S`: shifts 1 to 32, and the upper half is zeroed.

Their neighbours stay unsupported: half precision, the vector conversions (`.2S`, `.4S`, `.2D`), the scalar
`SSHR Dd`, and `SSHR` with other element sizes. The test is `simd3` (see "Tests").

### SIMD forms (051)

What four more games, newlib's maths functions and GCC's next choices need. Each clears the bits above its result. Each
reads all its operands before it writes, so the result can be in a source register. All but `UMAXP` are inline.

| Entries | Meaning |
|---|---|
| `UMOV B`, `H`, `S to-w` | an element, zero-extended, to `Wd` |
| `UMAXP 4S vec` | the larger of each pair of neighbours, unsigned: Vn's two pairs, then Vm's |
| `CNT 8B vec`, `ADDV 8B across` | the bits set in each byte; the sum of the 8 bytes modulo 256, in `Bd` |
| `UQSUB 1H vec` | `Hd = Hn - Hm`, unsigned, 0 instead of a negative result |
| `MVNI 4S`, `2S imm`, `MOVI 2D imm` | every shift, `MSL` too; every byte mask |
| `ADD`, `SUB`, `NEG`, `SHL`, `USHR` `2S`, and all but `NEG` as `1D` (`Dd`) | integers that wrap; `USHR` by 32 or 64 gives 0 |
| `AND BIC ORR ORN EOR BSL BIT BIF` `8B vec` | bitwise, 64 bits. `BIF`: d = d ^ ((d ^ n) & ~m) |
| `FABD 1S`, `1D vec` | the subtraction with its NaN rules, then the sign cleared, a NaN's too |
| `FCMLT 1S zero` | all ones below 0; 0 for -0 and for a NaN |

`BIC`, `ORR` and `BIF` `.16B`, `USHR .4S`, `NEG .4S`, `FABD .2S` and `.4S` and the other element sizes stay unsupported. The test is
`simd4` (see "Tests").

## C library

Ticket 023 translates statically linked ARM64 Linux programs that use the C library (`printf`, `malloc`, the string
functions). Only the program's own code is translated. Each call into the library is found by symbol and goes to a
small wrapper in the runtime (`translator/runtime/libc.c`, included at the end of `runtime.c`), which does the work
with the platform's C library, or, for memory allocation, with an allocator over guest memory. None of the library's
code is decoded or translated: a static glibc program of this kind is about 84,000 instruction words, of which the
program's own are a few hundred.

**Building.** The test programs are compiled to an object and then linked, with a map:

```sh
F="-std=c11 -O2 -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 -fno-stack-protector -mbranch-protection=none -fno-pic -fno-tree-vectorize"
aarch64-linux-gnu-gcc $F -c -o prog.o prog.c
aarch64-linux-gnu-gcc -static -no-pie -Wl,--build-id=none -Wl,-Map=prog.map -o prog.elf prog.o
python3 translator/recomp.py prog.elf prog-out.c --map prog.map
```

Ubuntu's cross GCC turns on `_FORTIFY_SOURCE` (so `printf` becomes `__printf_chk`), the stack protector and branch
protection by default; the flags turn all three off. `-fno-tree-vectorize` keeps GCC 13's `-O2` vectoriser out, so the
022 vector list is enough (`-mgeneral-regs-only` is not an option: `printf` takes `double` arguments in FP
registers). An inline `memset` of a non-zero constant byte still becomes vector stores (`MOVI 16B` or `DUP`, not on
the list), so the tests give such a `memset` a size that is not a constant, which makes it a call. The map is a build
file: it is never committed, and no path from it reaches the generated C.

**The map.** `--map` reads the part after `Linker script and memory map` (not "Discarded input sections"). Each input
section line gives a section name, address, size and input file; a name of 14 or more characters sits alone on its
line with the rest on the next, and `*fill*` and size-0 entries are skipped. The program's own objects are the input
files that are not archive members (`.../libc.a(printf.o)`, `libgcc.a(...)`) and not `crt` objects (`crt1.o`,
`crti.o`, `crtn.o`, `crtbegin*.o`, `crtend*.o`), and whose name ends in `.o`. Their input sections that lie in an
executable ELF section are the code that is translated (`.text.startup` holds `main` at `-O2`, `.text` the rest); the
function symbols there start the chunks. `--functions` lists those symbols' names, which are the object file's own
functions. Without `--map` the translator works as in 022.

**Start and exit.** `_start`, `__libc_start_main` and the library's start-up code are not translated. The generated
`main` calls `rt_start`, which builds the arena (the segments, then a 96 MiB heap from the highest segment end rounded
up to 64 KiB, then the 64 KiB gap and the 1 MiB stack, all inside the 192 MiB limit) and calls the program's `main`
with `argc` = 1 and `argv` = `{"prog", NULL}` in guest memory, SP 16-byte aligned and x30 set to `RT_RET_MAIN`, an
address no code has. Reaching it ends the dispatch loop, and `main`'s result goes to `exit`: host `stdout` and
`stderr` are flushed and the process exits with the low 8 bits. A nested run of the loop (a `qsort` comparator)
returns at another such address, `RT_RET_NESTED`. Constructors, destructors and `atexit` are not supported;
thread-local storage is, since ticket 031 (see "Threads (031)").

**Data.** The segments go into the generated C as runs of non-zero bytes over a zeroed arena (`rt_bytes`; runs closer
than 8 zero bytes are joined). Bytes the program cannot need are left out (zero): every executable section's bytes
other than the program's own code, and the library objects' (and `crt` objects') `.rodata*`, `.eh_frame*` and
`.gcc_except_table`. One library table stays (040): newlib's `.rodata._ctype_`, which `toupper`, `isdigit` and the other
functions of `<ctype.h>` read inline from the program's own code. Without it they see zeros, and Starfall's title,
written in lower case, was not drawn. The merged sections `.rodata.str*` and `.rodata.cst*` stay whoever the map credits them to,
because the linker merges the program's own strings and constants into them and credits the result to the first
object that had one. Library `.data`, `.got` and `.bss` stay: the program reads `stdout` and `stderr` there. A test
program's generated file is about 0.45 MB.

**Symbol resolution.** A direct `BL` or `B` (or a conditional branch) from the program's code to an address outside
it is resolved to every function symbol (`STT_FUNC` or `STT_GNU_IFUNC`) at that address, because calls go to aliases:
`main` calls `__libc_malloc`, `_IO_printf`, `__snprintf`, `_IO_puts`, `__free`. `strlen`, `memcpy`, `memmove`,
`memset`, `memchr` and the other IFUNCs are called through a `.plt` (`.iplt`) stub, `adrp x16` / `ldr x17, [x16, #off]`
/ `add x16` / `br x17`: the translator decodes the stub's `.got` slot, finds the `R_AARCH64_IRELATIVE` relocation of
that slot in `.rela.plt` and takes the names of its resolver, whose symbols are the function's names (`strlen`). If
any name is on the wrapper list, the call goes to that wrapper: the generated C calls `rt_c_<name>(cpu, <call
address>)` and goes on at the return address (for `B`, a tail call, at x30). Otherwise translation stops with exit 2
and `recomp: library function <name> called at 0x<addr> is not replaced`, where `<name>` is the shortest of the
names that does not start with `_` (else the shortest; ties alphabetical): `fopen`, not `_IO_fopen`. The dispatch
table also maps each replaced function's address and its `.plt` stub's to a small function that calls the wrapper
with the function's address and returns to x30, so `free` or `strlen` called through a function pointer works.
`--lib-calls` lists the replaced names the program calls directly.

**GCC's rewrites.** GCC and glibc's headers change which library function a call reaches, so the program calls names
other than the ones in its source:
- `printf` of a string ending in a newline becomes `puts`; of one character, `putchar`; `printf("%s\n", s)` becomes
  `puts`;
- `fputs` of a constant string, and `fprintf` of a format with no conversion, become `fwrite`; `fprintf(f, "%s", s)`
  becomes `fputs` (`fwrite` when `s` is a constant);
- `malloc` followed by a `memset` to zero becomes `calloc`; `sprintf(d, "%s", s)` becomes `strcpy`; `strcpy` and
  `strcat` of constants are inlined;
- at `-O2` glibc's `<stdio.h>` makes `putchar` an inline call of `putc`, and `<stdlib.h>` makes `atoi` an inline call
  of `strtol` (`putc` is not on the list; `cstr.c` reaches `atoi` itself through a declaration with
  `__asm__("atoi")`, as a newlib program would call it).

**The wrapper list.** These functions are replaced. `python3 translator/recomp.py --lib-list` prints the list from
`recomp.py`; it must equal the lines below. The names that belong to one C library (glibc's stream objects
`_IO_2_1_stdout_` and `_IO_2_1_stderr_`, and `__errno_location`) sit in one per-library table in `recomp.py`, so
newlib's (`_impure_ptr`, `__getreent`, `__errno`) can be added there. `__getreent` was, by 041.

<!-- lib-list -->
```
printf
fprintf
snprintf
sprintf
puts
putchar
fputs
fputc
fwrite
fflush
malloc
calloc
realloc
free
memcpy
memmove
memset
memcmp
memchr
strlen
strcmp
strncmp
strcpy
strncpy
strcat
strchr
strrchr
strstr
atoi
strtol
strtoul
qsort
exit
itoa
rand
sin
sinf
cosf
fopen
fclose
fread
fgets
fgetc
getc
putc
fseek
ftell
rewind
remove
__getreent
__errno
__assert_func
strcspn
srand
__errno_location
pthread_create
pthread_join
pthread_exit
pthread_self
pthread_once
pthread_mutex_init
pthread_mutex_lock
pthread_mutex_unlock
pthread_mutex_destroy
pthread_mutexattr_init
pthread_mutexattr_settype
pthread_mutexattr_destroy
pthread_cond_init
pthread_cond_wait
pthread_cond_signal
pthread_cond_broadcast
pthread_cond_destroy
pthread_key_create
pthread_key_delete
pthread_getspecific
pthread_setspecific
sem_init
sem_wait
sem_post
sem_getvalue
sem_destroy
sched_yield
```
<!-- /lib-list -->

The names from `pthread_create` on are the thread wrappers (ticket 031): see "Threads (031)". `rand`, `sin`, `sinf` and
`cosf` (040), `fopen` to `__getreent` (041) and `__errno` to `srand` (051) are replaced in a libnx program only (`--nx-map`): the others here are glibc's,
whose `rand` is another sequence. In a glibc program (`--map`) they stop the translation, as any other name does.

**Arguments and results.** A wrapper follows AAPCS64: arguments in x0 to x7 (and v0 to v7 for FP), the rest on the
stack in 8-byte slots from SP; the result in x0. It returns to x30, like a `RET`, and changes no guest register but x0
(`qsort` restores every register after its comparator calls). `int` arguments are read from the low 32 bits (the
upper bits are not trusted); `char` and `short` arrive widened to 32 bits. Every guest pointer is checked against the
arena: a buffer over its whole length, a string up to its NUL, a bounded string (`strncmp`, `strncpy`, `memchr`,
`%.Ns`) only up to its length. A bad one stops with `recomp: bad guest address 0x<addr> at 0x<call address>` and
exit 3. `strcmp`, `strncmp` and `memcmp` return the difference of the first differing bytes, computed in the runtime
so every host gives the same value; glibc on ARM64 gives that for `memcmp`, and other values of the same sign for
`strcmp` and `strncmp`, so the tests print the sign. The host functions the runtime calls are only `write`, `exit`,
`calloc`, the memory and string functions, `snprintf`, `fwrite`, `fputs`, `fputc`, `fflush`, `fprintf`, `stdout` and
`stderr`.

**stdio.** `stdout` and `stderr` are a glibc program's only streams: a `FILE *` argument is compared with the guest addresses of
`_IO_2_1_stdout_` and `_IO_2_1_stderr_`, which the generated C holds, and any other stream stops with
`recomp: unsupported stream`. A libnx program also has files, and gets the two from `__getreent` (see "Files (041)"). Output goes to the host's `stdout` and `stderr`, flushed by `fflush` and at exit. The
`printf` family parses the format in the runtime and takes each argument as AAPCS64 passes variadic arguments on
Linux: integers and pointers from the next general register, `double` (and `float`, promoted) from the next FP
register, and either kind from the next stack slot once its registers are used up. Supported: flags `-+ #0`, width
and precision (also `*`, a negative width meaning `-`), lengths `hh h l ll z t j`, conversions
`d i u o x X c s p % f F e E g G`. The runtime handles every length itself (it narrows or widens the value), writes
`%p` as glibc does (`(nil)` for NULL, else `0x` and lowercase hex), infinities and NaNs as glibc spells them (`inf`,
`-inf`, `nan`, `-nan` for a NaN with the sign bit, upper case for `F`, `E` and `G`; space-padded), `%c`, `%s` (`(null)`
for NULL) and `%%`, and pads. Only the digits of an integer (with `ll`, from `%llu`, `%llo`, `%llx`, `%llX`) and of a
finite `%f`, `%e` or `%g` (`%F` as `%f`) come from the host's `snprintf`, because the PS3's newlib 1.20 lacks the C99
lengths and `%F`; no format string literal in the runtime has `hh`, `z`, `t`, `j`, `L`, `%F`, `%p` or `%a`. Anything
else (`%n`, `%a`, `%ls`, `L`, positional `%1$d`, a float result over 4,095 characters) stops with
`recomp: unsupported printf format at 0x<call address>`, exit 3. `snprintf` truncates and returns the full length;
`sprintf` checks that the whole output and its NUL fit the arena. `puts`, `fputs`, `fputc`, `fwrite` and `fflush`
return what glibc returns.

**Memory allocation.** Guest pointers must be guest addresses, so `malloc`, `calloc`, `realloc` and `free` are a small
deterministic allocator over the 96 MiB heap (044; 023's had 32 MiB). `malloc(0)` returns a unique non-NULL pointer as glibc
does; `free(NULL)` does nothing; `realloc(p, 0)` with `p` not NULL frees `p` and returns NULL, as glibc 2.39 does; `calloc`
checks `n * size` for overflow and zeroes. A request that does not fit returns NULL and sets the guest `errno` to `ENOMEM` (12),
as newlib does on the Switch. Addresses differ from glibc's; the tests never print them.
- **Blocks** lie side by side from the heap's start to the *top*; above it nothing was used yet. A block is 16-byte aligned. The 8
  bytes before it are its header, little-endian: a word with its size (header included, a multiple of 16, at least 32) and four flags
  in the low bits (1 in use, 2 the block before is not free, 4 the runtime's own, 8 waiting), and a check word made from the
  address and the first word. So `malloc(24)` takes 32 bytes, and `malloc(3686400)` 3,686,416.
- **A free block** holds the addresses of the next and the last block on its list, and its size again in its last 8 bytes. There is a
  list for each size below 1 KiB, and 8 for each power of two above. Freeing joins a block to free neighbours, or to the space above the top.
- **`malloc`** takes the best of the first 32 blocks of its size's list, then a block of the next list that has one, then the space above
  the top, and only then looks through the rest of its own list, which can be long. What it does not need, from 32 bytes on, becomes a free block.
- **Small blocks wait.** A freed block of at most 512 bytes (`malloc` of up to 504) keeps its size on a list of its own, for the next `malloc` of that
  size. All are joined before a request of 64 KiB or more (`realloc` too), before any refusal, and as soon as 512 wait: a request is refused only
  when no free block, nor the space above the top, holds it.
- **The longest call.** While there is room above the top, a `malloc` that joins nothing reads at most 32 headers. One call joins at most 512 blocks, and
  reads at most 11 headers for each: about 250,000 PowerPC instructions. That is 0.1 ms on a PS3 at one instruction a cycle (an estimate: cache misses are not counted).
  A program that frees more than 512 small blocks and then takes them again, as for all its particles in each frame, pays for the joins: about 1,000
  instructions for one `malloc` and `free`, 4 times as many as below 512.
- **`realloc`** stays in place when it shrinks, when the block is the last and there is room, and when the block after it is free, not
  waiting, and large enough. Otherwise it copies. If there is no place for the copy, it looks behind the block once more, now that no block waits, before it
  gives NULL. It never grows into a free block *before* it, so it can be refused although the two together would do.
- **Mistakes of the program.** A `free` of a pointer that is no block, or of a freed one, stops with `recomp: bad free of 0x<addr> at 0x<call
  address> (not a block, freed already, or the bytes before it were overwritten)`, a `realloc` of one with `recomp: bad realloc`.
  A write past a block's end changes the next header; the program stops when that is next read, with that message or with
  `recomp: heap damaged`, which is also what a freed block the program wrote into gives. Every link read from guest memory is checked first.
  The end of a block is not checked at each write, so the stop can come much later than the mistake.
- **Cost:** 044's summary has the PowerPC instructions of a `malloc` and `free`.

**Numbers, errno and sorting.** `atoi`, `strtol` and `strtoul` are written in the runtime (C locale, bases 0 and 2 to
36, as glibc 2.39 does them for C11 programs: no `0b` prefix; `"0x"` with no hex digit converts the `0` and leaves
`*endptr` at the `x`). `strtol` and `strtoul` write `*endptr` as a little-endian guest pointer and set the guest
`errno` to `ERANGE` (34) on overflow, or `EINVAL` (22) for a bad base; `atoi` is `(int) strtol(s, NULL, 10)` as in
glibc. `__errno_location` returns the address of the calling thread's errno word: for the main thread, one guest
word at the start of the heap (ticket 031: see "Threads (031)" for the others). `qsort` is the runtime's
own merge sort that follows glibc 2.39's `msort`: top-down, `n1 = n / 2`, the left element taken when the comparator
returns <= 0, the merged run copied back through a temporary heap block. So equal keys keep glibc's order and the
comparator is called with the same pairs in the same order (newlib's quicksort would differ). Each comparison is a
nested run of the dispatch loop from the guest's state with x0 and x1 the elements' addresses and x30 =
`RT_RET_NESTED`; the comparator may call wrappers itself. Elements move as bytes.

**`rand` (040).** newlib's: a 64-bit state that starts at 1, `state = state * 6364136223846793005 + 1`, and the result is
its bits 32 to 62. The constant, the shift and the start value were read in the disassembly of devkitPro's `libc.a`
(`rand` and the initial `_impure_data`). `srand(n)` (051) makes `n`, its upper 32 bits 0, the state.

### Maths and C calls (051)

**newlib's maths functions are translated.** When a libnx program's own code branches to a function of newlib's `libm.a` that is
not on the wrapper list, `recomp.py` translates that function too, from the program's own ELF, and whatever it branches to in
`libm.a`. The linker map gives the sections. So there is no list of names: `sqrtf`, `powf`, `atan2` and the rest work, and give
the bits a Switch gives, on every host. A wrapper wins over newlib's code: `sin`, `sinf` and `cosf` stay 040's. If anything
was added, all of `libm.a`'s read-only data stays in the generated C (12 kB at most). So
does the code of the `libm.a` functions that are linked but not translated, as data that nothing reads. glibc programs (`--map`) stop as before.

**Direct calls.** A `BL` to such a function calls its chunk at once and does not go through `rt_run`. If PC is not the return
address afterwards (the function went on in another chunk), the caller returns to `rt_run`, which goes on from PC. In PowerPC
instructions a call, by the ticket's count, `sqrtf` costs 272, `tanhf` 1,157.

**Limits.**
- `cos`, `tan`, `tanf`, `sincos`, `ldexp` and `scalbn` hold vector forms that are not on the list: `--stats` counts them, and they stop
  when they are reached.
- `libc.a` has copies of `frexp`, `ldexp`, `modf`, `scalbn` and a few more. With `-lc` before `-lm` in the link, a program gets those, and
  translation stops with `library function frexpf ... is not replaced`. Put `-lm` first.
- A maths function that the program only calls through a pointer is not translated: the call stops with `no code at`. The same holds for
  the four names below. The translator prints `recomp: note: the program takes the address of <name>, ...` for each it sees.

**Four C calls**, for a libnx program only:
- `__errno()`: the address of the `errno` word, as `__errno_location`. The translated maths functions set it, and `fopen` when it finds
  no file.
- `__assert_func(file, line, function, text)`: `stdout` is flushed, then newlib's message goes to `stderr`:
  `assertion "<text>" failed: file "<file>", line <n>, function: <name>`. The last part is missing when `function` is NULL. The program
  stops with exit code 3, as at the runtime's own errors, and saves no file.
- `strcspn(s, reject)`: how many characters come before the first one that is in `reject`.
- `srand(seed)`: see `rand` above.

**Tests.** `tests/switch/maths` calls 43 maths functions on special values and seeded numbers, and prints one hash for each, of all results and
`errno`s. `tests/switch-host/xlat_maths/generate.sh` also links it with a small start file against devkitA64's own `libm.a`, and
`qemu-aarch64` runs that: its output is the expected file, for `xlat_maths` and for `tests/switch-ps3-emulator/maths_frames`.
`tests/{host,big-endian}/nx_libc_test.c` checks the four C calls.

### Sine and cosine (040)

`sin`, `sinf` and `cosf` are this project's own code (`translator/runtime/rt_math.h`), not newlib's and not the host's
`libm` (see "No maths library"): only double `+`, `-`, `*`, compares and integer operations, never fused, so every lane
gives the same bits.

- **Method.** `n` is the whole number nearest `x * 2/pi`. `r = x - n * pi/2`, with `pi/2` in three pieces of at most 26
  bits and a rounded rest: for `|n|` up to 2^27 the products with the pieces are exact, and what the subtractions round off
  is kept in a second double. Then the Taylor series of sine (to `r^17`) or cosine (to `r^18`) for `|r|` up to about
  `pi/4`, chosen by the low two bits of `n`. `sinf` and `cosf` do the same in double and round once more.
- **Range.** `|x|` up to `2^27 * pi/2` (about 2.1e8). A larger finite one stops with
  `recomp: <name> of a number beyond 2^27 * pi/2 at 0x<call address> is not supported` and exit 3.
- **Accuracy.** `sin` is within 1 unit in the last place, or within 2^-60 where a sine is that close to 0; `sinf` and `cosf`
  are within 1 unit of `float`. Measured against a 113-bit sine at 24 million points in 040: at most 0.79 units for `sin`,
  0.50001 for `sinf` and `cosf`. newlib's own last bit can differ.
- **Special values.** A NaN gives itself, quieted; an infinity the default NaN (`0x7ff8000000000000`, `0x7fc00000`); -0
  gives -0.
- **The constants** come from this script (Python 3, no input): pi by Machin's formula in 120 digits, and the reciprocals
  of the factorials.

```python
from decimal import Decimal as D, getcontext
import struct, math
getcontext().prec = 120
def atan_inv(n):
    x = D(1) / n; s = t = x; k = 1
    while abs(t) > D(10) ** -118:
        t = -t / (n * n); k += 2; s += t / k
    return s
PI = 4 * (4 * atan_inv(5) - atan_inv(239))
h = PI / 2
def near(v): return float(v).hex()
def cut(v, bits):
    k = int(v * 2 ** bits)          # floor: v > 0
    return D(k) / 2 ** bits
p1 = cut(h, 25); p2 = cut(h - p1, 51); p3 = cut(h - p1 - p2, 77); p4 = h - p1 - p2 - p3
print('2/pi', near(2 / PI))
for p in (p1, p2, p3): assert D(float(p)) == p
print([near(p) for p in (p1, p2, p3, p4)])
m = h * 2 ** 27; f = float(m)
if D(f) > m: f = math.nextafter(f, 0)
print('max', f.hex(), f)
print('pi/4', near(PI / 4))
for n in range(3, 20): print(n, near(D(1) / math.factorial(n) * (-1) ** (n // 2)))
```

`tests/{host,big-endian}/libm_test` checks them: its inputs and references are bit patterns made with Python's `decimal`
(the script is in the test, after `#if 0`), with inputs next to multiples of `pi/2` and up to the range's end. The test
works out each error itself, prints the worst, and a hash of the raw results, which both lanes must share; the
out-of-range stop runs in a child process.

## libnx programs (024)

Ticket 024 translates 005's libnx hello world (`tests/switch/hello`), a Switch homebrew program built with devkitA64,
in the same way: only the program's own code is translated, and its calls into libnx and newlib go by symbol to
wrappers in the runtime. It runs in the `switch-host` lane (`HOST_TESTS_DIR=tests/switch-host bash
tools/host-lane.sh`), which needs devkitPro's volume (see [switch-toolchain.md](switch-toolchain.md), "The lanes").

```sh
python3 translator/recomp.py hello.elf nxhello.c --nx-map build/hello.map   # translate a libnx program
python3 translator/recomp.py --functions hello.elf --nx-map build/hello.map # its functions (main)
python3 translator/recomp.py --lib-calls hello.elf --nx-map build/hello.map # the libnx and C library calls
python3 translator/recomp.py --nx-list                                      # print the libnx wrapper list
python3 translator/recomp.py --relocs hello.elf                             # the relocated words
```

`--stats` also takes `--nx-map`. Everything else is as with `--map` ("C library"), with these differences.

**Input.** The ELF must be an AArch64 `ET_DYN` (position-independent) executable, as devkitA64's `switch.specs`
links it; anything else, a `PT_INTERP` or a `PT_TLS` segment exits 2 (`recomp: <file>: not a position-independent
executable ...`). The program's own objects come from the map by 023's rule unchanged: crt0 is a `libnx.a` member, so
in the hello world only `main.o` is the program's. Map entries outside allocated output sections are ignored, since
devkitA64's debug sections are at address 0, where `.text` is too.

**Load base.** The image is placed at the fixed base `0x10000000` (64 KiB aligned, so the segments keep their
alignment and `adrp` stays right): every segment, section, symbol and branch target is its link address plus the
base. The base is not 0 so that a null pointer is never a guest address of the image. With the 96 MiB heap and the
stack the arena is the image and about 98 MiB more, under the 192 MiB limit.

**Relocations.** The ELF's relocations are RELR only (`DT_RELR`, `DT_RELRSZ`, `DT_RELRENT` 8). The translator decodes
the table per the ELF gABI (an even entry is an address and relocates that word, then the word after it starts a
run; an odd entry is a bitmap whose bits 1 to 63 relocate the next 63 words of the run) and adds the base to every
location, little-endian, in the whole file image before the program's data is chosen (so a relocated word is never
one that was dropped). A table that starts with a bitmap, a location relocated twice, or one outside every `PT_LOAD`
segment's file bytes (`.bss` included) exits 2. Any other dynamic relocation (`DT_RELASZ` not 0, `DT_REL`,
`DT_JMPREL`) exits 2 with `recomp: <file>: has RELA relocations ...` (or REL, or PLT). `--relocs <elf>` prints each
relocated location and its new value as `<address> <value>` in 16-digit hexadecimal, by address, with the base
added to both; it lists the same 387 locations as `aarch64-none-elf-readelf -rW` for the hello world, none of them in
`main.o`'s bytes.

**Start.** crt0's `_start`, `__nx_dynamic` (which applies the relocations on a Switch) and `__libnx_init` (services,
heap, console) are not run: `main.o` reads nothing they set up. The generated C has a small start function at
`0x10000000 - 0x10`, an address no code has, that sets x0 = x1 = 0 and goes to `main`, as `__libnx_init`'s caller
does; the `rt_program`'s start address, the one `rt_start` jumps to for a C library program's `main`, is that
function's. `rt_start` is unchanged: it builds the arena, writes argv into the heap (unused) and runs to
`RT_RET_MAIN`, and `main`'s result is the exit status.

**No TLS.** libnx keeps thread-local data behind `__aarch64_read_tp` (`-mtp=soft`, reading libnx's `ThreadVars` at
`tpidrro_el0` + 504). The hello world has no `PT_TLS` segment and `main.o` never calls `__aarch64_read_tp`, so there
is no TLS support; a program that calls it stops translation like any library function not on a list.

**The wrappers.** A call goes to a libnx wrapper `rt_nx_<name>` (`translator/runtime/nx.c`, included at the end of
`runtime.c` after `libc.c`) when a name at its target is on the libnx list, or to 023's `rt_c_<name>` when it is on
the C library list; anything else stops translation with `recomp: library function <name> called at 0x<addr> is not
replaced`. GCC turns the program's two plain `printf` calls into `puts`, so newlib's `puts` and `printf` go to 023's
wrappers, which write to the host's `stdout`. The libnx wrappers do only what the hello world needs:
- `consoleInit` returns a non-zero guest pointer (a zeroed 64-byte heap block, the same each call); `consoleUpdate`
  and `consoleExit` do nothing (the program's output is written as it is made);
- `padConfigureInput` does nothing; `padInitializeWithMask` (`padInitializeDefault` is inline around it) zeroes the
  guest `PadState` (56 bytes in libnx 4.12.0);
- `padUpdate` is a script that depends only on how many times it was called: `buttons_old` (offset 0x18) takes the
  previous `buttons_cur` (offset 0x10), and `buttons_cur` is 0 for the first 3 calls and `HidNpadButton_Plus` (bit
  10) from the 4th on. The inline `padGetButtonsDown` reads both, so the program prints frames 0, 1 and 2 and leaves
  its loop on the 4th;
- `appletMainLoop` returns 1.

Since ticket 025 the pad script and `appletMainLoop`'s result come from the runtime's default host hooks, and
`consoleUpdate` and `consoleExit` call hooks that do nothing by default (see "Host hooks (025)").

`python3 translator/recomp.py --nx-list` prints the list; it must equal the lines below. Ticket 026 added the six
framebuffer functions (see "Framebuffer (026)"), and ticket 039 the last two (see "SDL2 files and images (039)").

<!-- nx-list -->
```
consoleInit
consoleUpdate
consoleExit
padConfigureInput
padInitializeWithMask
padUpdate
appletMainLoop
nwindowGetDefault
framebufferCreate
framebufferMakeLinear
framebufferBegin
framebufferEnd
framebufferClose
romfsMountSelf
romfsUnmount
```
<!-- /nx-list -->

**Nothing is committed.** devkitPro's prebuilt newlib holds `__FILE__` strings with a developer's build paths, which
the merged string sections bring into the generated C's data. So the lane test `tests/switch-host/xlat_nxhello` keeps
only `main.c` (two `#include` lines: the runtime and `nxhello.c`), its `generate.sh` and the expected output, written
by hand from the program's source. `generate.sh` copies `tests/switch/hello` into the lane's temporary folder, builds
it there with `make` and translates it; `tools/host-lane.sh` runs it first and adds its folder to the include path.
The ELF, its map and the generated C live only in that folder. They are not 005's bytes: built outside `/project`,
the ELF's debug paths and build id differ from run to run, but the translated code and the output do not. The
generated C compiles with `ppu-gcc -std=c11 -O2 -Wall -Wextra -Werror` (ticket 024's `checks.sh`); the big-endian
lane and the PS3 come in 025.

## Host hooks (025)

Ticket 025 runs the hello world on the PS3 (`apps/nxhello`, see [nxhello.md](nxhello.md)). The libnx wrappers in
`nx.c` no longer decide the platform's behaviour themselves; they call four host hooks declared in `guest.h`:

| Hook | Called by | Default (the lanes) |
|---|---|---|
| `uint64_t rt_nx_host_buttons(void)` | `padUpdate`: the Switch button bits for `buttons_cur` | the scripted pad: 0 for the first 3 calls, `HidNpadButton_Plus` from the 4th on |
| `int rt_nx_host_running(void)` | `appletMainLoop`: its result, as 1 or 0 | 1 |
| `void rt_nx_host_present(void)` | `consoleUpdate` | nothing |
| `void rt_nx_host_exit(void)` | `consoleExit` | nothing |

Unless `RT_NX_HOST_HOOKS` is defined, `nx.c` defines the defaults, so 024's `switch-host` test is unchanged. A
program that defines `RT_NX_HOST_HOOKS` before including `runtime.c` defines the four hooks itself
(`apps/nxhello/source/guest.c` and `main.c`). Since 037 `rt_nx_host_running` also tells SDL2 programs to quit, and SDL's
pads, clock, (038) sound device and (039) files have hooks of their own (see "SDL2 events, controllers and timers
(037)", "Host hooks"), and so have the files a program saves (see "Files (041)").

**The output hook.** `rt_out_hook`, a function pointer `void (*)(const unsigned char *bytes, size_t len)` defined in
`runtime.c`, is NULL by default, which changes nothing. When it is set, every byte the runtime writes for the
guest's stdout also goes to it, in order, after it has been written to the host's stdout: the `write` system call on
fd 1, and 023's `printf`, `puts`, `putchar`, `fputs`, `fputc` and `fwrite` wrappers (and `fprintf`) when they write
to stdout. stderr never goes to it. The PS3 program sets it to feed its text console; the bytes still go to stdout,
which RPCS3 prints to its TTY log.

## Framebuffer (026)

Ticket 026 runs switch-breakout, a third-party MIT game (`third_party/switch-breakout`, patched by
`ports/breakout/breakout.patch`; see [breakout.md](breakout.md)), through the translator. Its own code
(`checkOverlap`, `initWorld`, `main`, `render`, `renderAttractText.part.0`, `renderBlocks`, `renderScore`,
`updateWorld`) is translated as in 024; built with upstream's flags since 030 (with `-fno-tree-vectorize` in 026),
`--stats` reports `unsupported: 0`. It calls
(`--lib-calls`) `appletMainLoop`, `padConfigureInput`, `padInitializeWithMask`, `padUpdate` (024's wrappers;
`padInitializeDefault` and `padGetButtons` are inline), `memcpy` (struct copies), `itoa` and six libnx framebuffer
functions. Exactly those are new: `itoa` on the C library list and the framebuffer on the libnx list.

**`itoa`** (`rt_c_itoa`, `libc.c`): newlib's `itoa(int value, char *str, int base)`. A base outside 2 to 36 writes
`""` and returns NULL; otherwise it writes a `-` when the base is 10 and the value negative, then the digits
(lower-case; for other bases, of the value as a 32-bit unsigned) and a NUL, and returns `str`. It writes as many
bytes as that takes, whatever the guest's array holds, as newlib does: switch-breakout's `char ballCountChar[1]`
gets 2 bytes on its own stack, which is deterministic and is not rejected.

**The framebuffer** (`nx.c`). One framebuffer, in libnx's linear mode, which keeps one shadow buffer:
- `nwindowGetDefault` returns a non-zero guest pointer (a zeroed 64-byte heap block, the same each call);
- `framebufferCreate(fb, win, width, height, format, num_fbs)` accepts only 1280x720 `PIXEL_FORMAT_RGBA_8888` (1)
  with 1 or 2 buffers, a non-null `fb` and `win`, and no framebuffer already created; it records `fb` (the guest's
  `Framebuffer` is not written: the game never reads it) and returns 0. Anything else stops with
  `recomp: ... is not supported` (exit 3);
- `framebufferMakeLinear(fb)` allocates the one buffer, 1280 * 720 * 4 bytes of guest heap, zeroed, and returns 0;
- `framebufferBegin(fb, &stride)` returns that buffer, the same every frame, and stores 5120 (little-endian) at
  `stride` when it is not null; before `framebufferMakeLinear` it stops (block-linear buffers are not supported);
- `framebufferEnd(fb)` calls the framebuffer hook with the buffer's bytes;
- `framebufferClose(fb)` frees the buffer and forgets the framebuffer; for one that was not created it does nothing.
A call with an `fb` other than the created one stops. The guest writes each pixel as libnx's `RGBA8` value, `r |
g << 8 | b << 16 | a << 24`, stored little-endian: bytes R, G, B, A. The runtime passes those bytes as they are, and
since 042 the PS3 copies them so too: the RSX puts the colours in their places ([breakout.md](breakout.md), "How a frame
reaches the screen").

**The framebuffer hook.** A fifth host hook, `void rt_nx_host_framebuffer(const uint8_t *rgba, uint32_t stride)`
(`guest.h`): 720 rows of `stride` bytes, guest order. `nx.c` defines it as doing nothing unless
`RT_NX_HOST_FRAMEBUFFER` is defined. It has its own macro, apart from `RT_NX_HOST_HOOKS`, so that `apps/nxhello`,
which defines only the four hooks of 025, still links. `tests/switch-host/xlat_breakout/main.c` and
`apps/breakout/source/guest.c` define both macros.

**Tests.** `tests/switch-host/xlat_breakout` runs the game for 600 frames with a scripted pad and prints FNV-1a 64
hashes of five frames; `tests/switch-ps3-emulator/breakout_frames` prints the same lines on the PS3.
`tests/host/nx_framebuffer_test.c` calls the framebuffer wrappers and `itoa` from a hand-made guest program run
through `rt_start` (the stops in a child process).

## Counting (027)

`recomp.py --count <in.elf> <out.c> --map <map>` (or `--nx-map`) writes the same translation with counters added,
for measuring where a program's time goes (ticket 027, `docs/assessment.md`). `--count` is accepted only with a
translation that has `--map` or `--nx-map`; anything else prints the usage and exits 2. Without `--count` the output
is byte for byte what it was before 027 (checked in 027 by translating `xlat_nxhello`'s and `xlat_breakout`'s ELFs
with this recompiler and the base commit's; compare translations of the same ELF, since two builds of a libnx
program in different folders differ in their build-id note).

The generated C then defines `RT_COUNTING` and these variables, declared in `guest.h`:

| Variable | What it counts | Where the C counts it |
|---|---|---|
| `rt_guest_insns[i]` | guest instructions run, one counter per object file of the map (`rt_count_objects[i]`, sorted names, `rt_count_nobjects` of them) | `rt_guest_insns[i]++;` at every word (after its label, when it has one), so a chunk entered mid-way (after a call returns, or through an indirect branch) is counted exactly; each chunk lies in one input section, so in one object file. Inlining cannot move work between objects: the count follows where the code is |
| `rt_count_dispatches` | chunks, library stubs and the entry rt_run called | first statement of each chunk, `lib_<name>` stub and `nx_entry` |
| `rt_count_calls[i]` | calls to each runtime wrapper and out-of-line helper (`rt_count_call_names[i]`: `rt_c_memset`, `rt_nx_framebufferEnd`, `rt_fadd_d`, `rt_v_add_4s`, `rt_syscall` and so on, sorted; `rt_count_ncalls` of them) | a wrapper call is counted before it is made, at the call site or in its stub; a helper call `rt_x(...)` is written `(rt_count_calls[i]++, rt_x)(...)`, so a call on one side of a condition (`FCCMP`) counts only when made |
| `rt_count_memset_bytes`, `rt_count_memcpy_bytes` | the bytes passed to `memset` and `memcpy` (`x2`) | with the wrapper's count |

Ticket 028 changed what the C looks like without `--count` (see "Locals and flags (028)"), and the counters now
read the chunk's locals (`x2` for `memset`'s bytes); the counts did not change, since they are a property of the
program (`xlat_breakout_count.expected` is unchanged). `--count=words` (028) adds `rt_count_word[i]++` at every word
and `rt_count_chunk[j]++` at each chunk's entry, with the tables `rt_count_word_addr`, `rt_count_nwords`,
`rt_count_chunk_addr` and `rt_count_nchunks` and the macro `RT_COUNT_WORDS`, all defined in the generated C (not in
`guest.h`); `tools/expansion.py` reads them.

A direct call to a translated maths function (051) counts as a dispatch too, although `rt_run` has no part in it: for a program with
much maths, a cost worked out from the dispatches is too high.

The inline helpers of `guest.h` (`g_ld32m`, `g_adc64` and the others) are not counted: they are part of each
instruction's C. Counting adds about one load, add and store per guest instruction, so time a build without
`--count`.

**Test.** `tests/switch-host/xlat_breakout_count` (switch-host lane) translates 026's Breakout with `--count`
(`generate.sh` runs 026's and then translates the same ELF again) and runs the same scripted 600 frames. It prints
guest instructions per frame (minimum, median, mean, maximum) for frame 1 (start-up included), the attract screen
(frames 2 to 9) and play (frames 10 to 600), and per phase the instructions per object file, the dispatches, the
wrapper and helper calls and the `memset` and `memcpy` bytes. All are counts, so `xlat_breakout_count.expected` is
exact. Its `main.c` also times the run (`BREAKOUT_TIMING=1`) when it is built from C made without `--count`; the lane
never does that (see `docs/assessment.md`, "Measurements").

## Entry points (028)

A chunk's `switch` has a `case` only for the words where control can enter it from outside: from `rt_run`, after a
return, an indirect branch, a direct branch from another chunk or the fall-through from the chunk before. The
`Entries` class of `recomp.py` collects them for the whole program:
- every chunk start (a chunk can be fallen into from the one before) and every `STT_FUNC` symbol;
- the program's start: the ELF entry, or `main` for `--map` and `--nx-map` (the nx entry function is not code of the
  program, so it needs nothing);
- the word after each `BL` and `BLR` (return addresses);
- every `ADR` value, and every `ADRP` page plus the immediate of an `ADD` (64-bit, no flags) later in the same
  function whose source register an `ADRP` wrote. This is not a data-flow analysis: any such pair counts, which can
  only add entries;
- every 8-byte-aligned 8-byte value in the loaded image outside the executable sections (`.data`, `.rodata`, the
  GOT, ...), read after relocation (the RELR-relocated image for `--nx-map`), that is the address of a translated
  word: function pointers in tables, vtables and GOT entries;
- every target of a direct branch (`B`, `B.COND`, `CBZ`, `CBNZ`, `TBZ`, `TBNZ`, `BL`) from another chunk;
- every word of a function (a symbol to the next, or the section when there is no symbol) that holds a `BR` (not
  `RET` or `BLR`): GCC's jump tables compute their targets (`ADR`, `LDRB`/`LDRH`, `ADD ... SXTB #2`, `BR`), so those
  are not known. `--stats` prints how many functions were kept whole. Decoding the table idiom to narrow this is
  left for later.
Only addresses of translated words are kept. Values that the program computes any other way (an `ADR` plus an
offset, arithmetic on a code address) are not found: a transfer there reaches the chunk, misses every `case` and stops
with `recomp: no code at 0x<addr>` and exit 3, as an address with no code at all does. Nothing runs on silently.

What the C library programs rely on: the `qsort` comparators and the functions called through pointers in `cstr`
(`strlen` and the others reach their stubs) are function symbols or stubs, so they are entries whatever the pointer's
origin. A program that enters the middle of a function through a pointer it computes, or that has no symbols, is out
of reach; a stripped ELF is refused.

The test is `tests/host/xlat_entry` (host lane): its `gen.py` writes a small ARM64 ELF in Python (no toolchain), which
enters code through each kind above (a symbol reached through a computed pointer, a return address, `ADR`,
`ADRP`+`ADD`, a data word, case 1 of a jump table, a branch from another chunk) and then calls the middle of a
function through `ADR` plus `ADD #4`. `generate.sh` translates it, builds it with the host `gcc`, runs it, and checks
the lines it printed, exit 3 and `recomp: no code at 0x<that address>`; `main.c` prints what it saw, with the
`--stats` entry lines. `xlat_calls` and `xlat_cswitch` (jump tables) exercise the kept-whole rule.

## Locals and flags (028)

In a chunk function the guest registers `x0` to `x30`, SP and the flags are C locals (`x0` ... `x30`, `xsp`, `nf`,
`zf`, `cf`, `vf`), so GCC can keep them in host registers across the chunk's loops. Only the locals the chunk's
statements use exist; each is loaded from `cpu` before the `switch`, unconditionally (so `-Wmaybe-uninitialized`
cannot fire). The vector registers stay in `cpu->v`. The arena's base, start and size are loaded once into `mem`,
`mem_lo` and `mem_n` (see "Guest state and memory").

The locals the chunk writes are stored back to `cpu` before every `return` (a branch out of the chunk, `BR`, `BLR`,
`RET`, the fall-through at its end) and before every call that receives `cpu`: the C library and libnx wrappers and
`rt_syscall`. After such a call every local is loaded again, because the call may change any of them (`rt_c_qsort`
runs guest comparators through a nested dispatch loop, which re-enters chunks, perhaps this one). The stops
(`rt_stop_dispatch`, `rt_unsupported`, `rt_bad_address`) get no write-back: nothing reads `cpu` after them. The FP
and vector helpers take values, not `cpu`, so they need none.

Flags are computed only where they are read. A backward liveness pass over the chunk's words, per flag (N, Z, C, V),
follows fall-through, branches inside the chunk and the return after a wrapper call. All four flags are live where
the chunk is left and at every call. A flag-setting instruction (`ADDS`, `SUBS`, `ADCS`, `SBCS`, `ANDS`, `BICS`,
`CCMP`, `CCMN`, `FCMP`, `FCMPE`, `FCCMP`, `FCCMPE`) passes the flag helpers (`g_adc64`, `g_adc32`, `g_nz64`, `g_nz32`,
`g_setnzcv`) a pointer to each live flag's local and 0 for each dead one, so `cmp x1, x0` followed by `b.ne` computes
only `x1 == x0`. The helpers are always inlined, so a local whose address is passed stays a register.

Chunks and the round trips through `rt_run` are unchanged: a branch to another chunk still returns to `rt_run`, and
`dispatches` in `xlat_breakout_count.expected` did not change.

## Measuring the translated code (028)

`python3 tools/expansion.py --breakout <out dir> [--recomp <recomp.py>]` prints how many PPU instructions the
translated Switch Breakout runs per guest instruction, 027's method (docs/assessment.md) made repeatable. It needs the
lanes container with devkitPro's volume and `ps3dev-opt`. In `<out dir>` (made if missing; nothing goes into the
repo) it:
1. builds the patched game with devkitA64 (`tests/switch-host/xlat_breakout/generate.sh`);
2. translates it with this repo's `recomp.py --count=words`, and runs `xlat_breakout_count`'s 600 scripted frames
   with a harness that writes each word's and each chunk's count (taken from the current recompiler whatever
   `--recomp` says: the counts belong to the program);
3. translates the same ELF with the recompiler under test, without counters, and compiles it as
   `apps/breakout/source/guest.c` does, with that recompiler's own runtime (`dirname(recomp)/runtime`), `ppu-gcc`
   and the app's flags (`-std=c11 -O2 -Wall -Wextra -Werror -mcpu=cell -mhard-float -fmodulo-sched
   -ffunction-sections -fdata-sections`) plus `-g`;
4. reads `ppu-objdump -dl --inlines` of the chunk functions (`.long` data, the jump tables GCC puts in `.text`, is not
   counted) and charges each PPU instruction to a guest word through the `/* <addr>: ... */` comment that comes last
   before its source line, weighted by how often that word ran. Instructions before a chunk's first word (locals,
   `switch`) or after its last word's block (final write-back, return) are weighted by the chunk's dispatches.

It prints two attributions:
- **027's** (the `ratio:` line, the last one, which the 028 target is stated in): each instruction's innermost source
  line; an instruction whose line is in `guest.h` (an inlined helper) goes with the instruction before it.
  On base_sha's generator this gives 11.37, 027's 11.4 (loop A 29 and loop B 59 PPU instructions per iteration, as
  027 found).
- **inline-aware** (`ratio (inline-aware):`): the outermost line in the generated C of each instruction's inline
  chain, so a helper's instructions go with the guest instruction that uses them; instructions on a path to a stop
  (whose innermost line calls `rt_bad_address`, `rt_stop_dispatch`, `rt_unsupported` or `rt_fatal`) or in a `.cold`
  part are not charged. On base_sha's generator this gives 15.5.

Both are static attributions: an instruction is charged each time its guest word runs, so code GCC duplicates
(unrolled loop copies, loop preheaders, both arms of a versioned loop) is charged more often than it runs, and code
GCC moves between words follows its source line. The path through a hot loop, counted by hand in the
disassembly, is the check on both (see docs/assessment.md, "After 028"). Instructions with no guest word and no
chunk prologue line are `unassigned`; the tool fails if their weighted share is above 5% in either attribution.

## Threads (031)

Ticket 031 lets a translated C library program start threads and synchronise them: `pthread_create` and `join`,
mutexes (normal and recursive), condition variables, semaphores, `pthread_once`, thread-specific keys, atomics (the
exclusives and the LSE forms), `DMB` and `__thread` variables. It runs on the hosts' POSIX threads, in the host and
big-endian lanes. Ticket 033 added the PS3 thread backend on LV2's own calls and its RPCS3 runs (see "On the PS3
(033)" below); libnx's thread calls are a later ticket.

**Building.** A threaded program is built with the C library programs' flags plus `-pthread -mno-outline-atomics`,
and with `-march=armv8.1-a` as well for the LSE forms:

```sh
F="-std=c11 -O2 -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 -fno-stack-protector -mbranch-protection=none -fno-pic -fno-tree-vectorize"
aarch64-linux-gnu-gcc $F -pthread -mno-outline-atomics [-march=armv8.1-a] -c -o prog.o prog.c
aarch64-linux-gnu-gcc -static -no-pie -pthread -Wl,--build-id=none -Wl,-Map=prog.map -o prog.elf prog.o
python3 translator/recomp.py prog.elf prog-out.c --map prog.map
```

Without `-mno-outline-atomics`, GCC 13 calls libgcc's helpers for every atomic (`__aarch64_cas8_acq_rel`,
`__aarch64_ldadd8_relax`, ...), which pick exclusives or LSE at run time; they are library functions not on the
wrapper list. The flag makes the atomics inline instructions. With `_GNU_SOURCE`, glibc 2.39's headers rename
`strtol` to `__isoc23_strtol` (not on the list); the test program defines `_GNU_SOURCE` (for
`PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP`), so it calls no `strto*` function.

**The survey.** The scope is what `tests/translator/libsrc/cthreads.c` needs, built both ways (`recomp.py --stats`
with `--map`, and `aarch64-linux-gnu-objdump -d` of the object; the library calls from its `R_AARCH64_CALL26` and
`JUMP26` relocations):

- Exclusives build: `LDXR` (`W`, `X`), `LDAXR` (`W`, `X`, `B`, `H`), `STXR` (`W`, `X`), `STLXR` (`W`, `X`, `B`,
  `H`), `LDAR` (`W`), `LDARB`, `STLR` (`W`), `DMB ISH`, `DMB ISHLD`, `MRS x, TPIDR_EL0`.
- LSE build: `CASAL`, `CASALB`, `LDADD` (`W`, `X`), `LDADDAL` (`W`), `LDADDALH`, `LDCLRA`, `LDEORAL`, `LDSETL`,
  `SWPAL` (`X`), `LDAR` (`W`), `LDARB`, `STLR` (`W`), `DMB ISH`, `DMB ISHLD`, `MRS x, TPIDR_EL0`.
- Library calls (both builds): `pthread_create`, `pthread_join`, `pthread_exit`, `pthread_self`, `pthread_once`,
  `pthread_mutex_init`, `_lock`, `_unlock`, `_destroy`, `pthread_mutexattr_init`, `_settype`, `_destroy`,
  `pthread_cond_init`, `_wait`, `_signal`, `_broadcast`, `_destroy`, `pthread_key_create`, `_delete`,
  `pthread_getspecific`, `pthread_setspecific`, `sem_init`, `sem_wait`, `sem_post`, `sem_getvalue`, `sem_destroy`,
  `sched_yield`, and 023's `malloc`, `free`, `printf`, `__errno_location`. `pthread_equal` is inline in glibc's
  header, so it is not a call.

The translator implements each instruction family it found for every size and acquire/release variant (one code
path each); `CLREX`, `DSB`, `ISB`, the pairs (`LDXP`, `STXP`, `CASP`), `LDAPR` and the LSE `MAX`/`MIN` forms were not
found and stay unsupported. The wrappers are exactly the calls above (`--lib-list` prints them after
`__errno_location`); `pthread_detach`, `pthread_mutex_trylock`, `pthread_cond_timedwait`, `sem_trywait`,
`nanosleep`, `usleep` and the others still stop translation as library functions that are not replaced.

**Threaded programs and RT_THREADS.** A program that calls any thread wrapper is threaded. The thread wrappers are
for C library (`--map`) programs only: they follow glibc's object layouts, so a libnx (`--nx-map`) program's thread
calls (newlib's) still stop translation as library functions that are not replaced. Its generated C starts
with `#if !defined(RT_THREADS)` / `#error`, so the program that includes the runtime must define `RT_THREADS` before
`#include "translator/runtime/runtime.c"` (the lane tests' `main.c`, which `regenerate.sh` writes, does). Only then
does `runtime.c` define `_XOPEN_SOURCE 700` (the POSIX declarations under `-std=c11`) and compile the thread layer
(`thread.h`, `thread.c`) and the wrappers (`pthread.c`), and lock the C library wrappers' shared state. Without
`RT_THREADS` the runtime compiles as before, so `apps/breakout` and `apps/nxhello` (built with `ppu-gcc`) are
unchanged. The generated C of a program without threads is unchanged too: the thread wrappers' indirect-branch stubs
(glibc's own code has `pthread_mutex_lock` and others) are left out of it, `LDAR`/`STLR` stay plain, and there are no
loop barriers.

**Guest threads.** Each guest thread has its own `guest_cpu` (registers, flags, vector registers, `tpidr` =
`TPIDR_EL0` and the exclusive monitor `excl`) and runs the dispatch loop on its own host thread. `pthread_create`
(attributes must be NULL, or it stops) takes a 256 KiB stack from the guest heap and, when the program has
TLS, a thread-local block; it returns `EAGAIN` when the heap has no room or the host cannot start a thread. The new
CPU has x0 = the argument, SP 16 bytes below the stack's top (the 4 bytes at SP are the thread's errno word, an `int`), x30 =
`RT_RET_THREAD` (`0xfffffffffffff020`, an address no code has) and PC = the start routine. Reaching `RT_RET_THREAD`
ends the thread with x0 as its result; `pthread_exit` unwinds the host thread (`longjmp`) from any depth, nested runs
included. Then the key destructors run (as nested runs, up to 4 rounds, as glibc), and the stack and the TLS block go
back to the heap. The guest's `pthread_t` is a small number: 1 for the main thread, then 2, 3, ... in creation order;
`pthread_create` writes it before the thread starts. `pthread_join` waits for the host thread and frees the record
(`ESRCH` for an unknown thread, `EDEADLK` for itself or the main thread). `exit` from any thread ends the process,
and `main` returning ends it whatever the other threads are doing, as on Linux.

**Synchronisation objects.** A guest `pthread_mutex_t`, `pthread_cond_t` or `sem_t` is guest memory, 8-byte aligned.
The runtime keeps a host object per guest address (a hash table under one lock), made on first use, so zeroed
statics (`PTHREAD_MUTEX_INITIALIZER`, `PTHREAD_COND_INITIALIZER`) work, and removed by `destroy` (and by an `init` over
an address already used). A mutex's type is glibc's `__kind`, the `int` at offset 16, read on first use, so
`PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP` works; `pthread_mutex_init` writes it from the attribute (whose first `int`
holds the type that `pthread_mutexattr_settype` stores). Types 0 (normal) and 3 (adaptive, run as normal) and 1
(recursive) are supported; error-checking (2) stops. A recursive mutex counts its owner's locks; a normal one relocked
by its owner deadlocks, as glibc's does. `pthread_cond_wait` releases and retakes the host mutex with the guest
mutex's owner and depth. Condition attributes must be NULL. A semaphore is a host mutex, condition variable and count
(`pshared` is ignored: one process); `sem_*` return 0 or -1 with errno. `pthread_once` keeps 0 (not run), 1 (running)
or 2 (done) in the guest's `int` and runs the routine as a nested run in the calling thread; others wait until it is
done. Keys are indexes 0 to 127 (`EAGAIN` beyond); a key's values are per thread, under a sequence number, so a
value set under a deleted key is not seen under a new one. `sched_yield` yields the host thread.

**Per-thread runtime state.** errno is per thread: `__errno_location` returns the calling thread's word (the main
thread's at the heap's start, another's at its stack's top), and the wrappers that set errno set the calling
thread's. Each call of the heap allocator runs under one lock, from the first look at a header to the last change (044); every output wrapper (the `printf` family, `puts`, `putchar`, `fputs`,
`fputc`, `fwrite`, `fflush`) writes under another, so one call's output is never split by another thread's and the
output hook (025) is never entered by two threads at once. `printf`'s digit buffer is per call. The dispatch loop, nested runs and
the translated chunks keep no static state.

**The host thread layer.** `thread.h` is everything the runtime needs from the platform: plain mutexes, condition
variables, start and join of a host thread, yield, and one pointer per host thread (the guest thread it runs).
`thread.c` implements it on POSIX threads; on the PS3, `thread.h`'s other types and `thread_ps3.c` do (ticket 033, "On
the PS3 (033)" below).

**Atomics.** Every atomic access must be naturally aligned, or the program stops with `recomp: unaligned atomic
access to 0x<addr> at 0x<pc>` (exit 3). The arena is `calloc`'d at a page-aligned guest base, so an aligned guest
address is an aligned host address, and each atomic is a host `__atomic` builtin of the same size on the guest bytes
(1, 2, 4 and 8 bytes are lock-free on both lanes' targets, so no `libatomic`).

- `LDXR` reads the bytes atomically and records the address, the size and the raw bytes (as the host holds them, not
  swapped) in the CPU's monitor. `STXR` succeeds (status 0) only if the monitor holds the same address and size, by
  an atomic compare-and-swap of the recorded raw bytes with the new value's guest bytes; any `STXR` clears the
  monitor. This is the usual emulation: a value changed and changed back between the two (ABA) does not make the
  `STXR` fail, as it would on hardware. That does not break the compare-and-swap loops compilers emit, but code that
  relies on a store by another CPU always clearing the monitor is not supported.
- `CAS` compares and swaps raw bytes (the comparison value converted to guest bytes), so it needs no loop on either
  byte order. `SWP` is an atomic exchange. `LDCLR`, `LDEOR` and `LDSET` are atomic AND NOT, XOR and OR, which work on
  raw bytes in any byte order. `LDADD` is an atomic add on a little-endian host and a compare-and-swap loop on a
  big-endian one (a carry crosses bytes).

The memory orders:

| Guest | Host |
|---|---|
| `DMB` with an `LD` option (`ISHLD`, ...) | `__atomic_thread_fence(__ATOMIC_ACQUIRE)` |
| `DMB` with an `ST` option (`ISHST`, ...) | `__atomic_thread_fence(__ATOMIC_RELEASE)` |
| `DMB` with any other option (`ISH`, `SY`, ...) | `__atomic_thread_fence(__ATOMIC_SEQ_CST)` |
| `LDAR` / `STLR` (threaded programs) | seq_cst load / seq_cst store |
| `LDXR` / `LDAXR` | relaxed / seq_cst load |
| `STXR` / `STLXR` | relaxed / seq_cst compare-and-swap (a failed one relaxed) |
| LSE forms | by variant: none relaxed, `A` acquire, `L` and `AL` seq_cst; a failed `CAS`/`CASL` relaxed, a failed `CASA`/`CASAL` acquire |

Why seq_cst and not C's release and acquire: AArch64's acquire and release are RCsc. A store-release (`STLR`, the
release half of `STLXR` or of an `L`/`AL` form) followed in program order by a load-acquire (`LDAR`, `LDAXR`, an
`A` form) is never reordered, and GCC's `seq_cst` atomics are exactly those bare instructions, with no `DMB`. C's
release and acquire are RCpc: they let the load pass the store (x86-64's store buffer does so for plain `mov`s, and
PowerPC's `lwsync` never orders a store before a load). So every release form is mapped to `__ATOMIC_SEQ_CST`; an
acquire-only form needs nothing more than acquire. `cthreads` has a store-buffering case (`x = 1; r0 = y` against
`y = 1; r1 = x`, 2,000 rounds) that counts the outcome r0 = r1 = old, which this ordering forbids. The count is
not in the expected output: `qemu-aarch64` 8.2 itself (on an x86-64 host) showed the forbidden outcome once in
2,000 rounds of the exclusives build, while the translated program showed none on either lane. So the test prints
only that the rounds ran, and states the intent more than it tests it; built with `-DCTHREADS_SB_REPORT` it prints
the count, which the PS3 backend ticket should check on a real PPU.

Neither lane can show a missing fence: both run on x86-64, and `qemu-ppc64` on an x86-64 host is in effect TSO, so
PowerPC's weaker ordering is not exercised. A check of the mapping on a real PPU belongs to the PS3 backend ticket.

**Plain loads in loops.** A guest `volatile` or relaxed-atomic load is a plain `LDR`, which becomes a non-volatile
`memcpy` load in C; with the guest registers in C locals (028), GCC could hoist it out of a loop with no call and no
store, and a spin-wait on a flag another thread sets would never end. So in a threaded program the generated C puts
`__atomic_signal_fence(__ATOMIC_SEQ_CST)` (a compiler barrier, no instruction) at every backward-branch target inside
a chunk: each turn of a loop reads guest memory again. A loop that leaves the chunk goes through the dispatch loop,
a function call, which also reads memory again. (GCC 13 at `-O2` did not hoist the test's spin loop even without the
barrier; the barrier makes it a guarantee, not a property of one compiler version.)

**Thread-local storage.** `MRS`/`MSR` of `TPIDR_EL0` read and write the CPU's `tpidr` (in a libnx program they stay
unsupported: it gets no TLS block, and libnx's thread calls are not wrapped). When the program's code uses
`TPIDR_EL0` and the ELF has a `PT_TLS` segment, the generated C has a `rt_tls` with its address, file size, memory
size and alignment, and `main` calls `rt_set_tls` before `rt_start`. Each thread, the main one included, then gets a
block from the guest heap laid out as AArch64's variant 1, which the linker's local-exec offsets
(`add xN, xN, #:tprel_hi12:v` / `#:tprel_lo12_nc:v`) assume: TP points to a 16-byte thread control block (zeros), the
TLS block starts at TP + `align_up(16, p_align)`, and TP is aligned to `max(16, p_align)`. The `.tdata` bytes are
copied from the image (023's data writer keeps them: they are in a `PT_LOAD` segment) and the `.tbss` bytes are zeroed
in each block only, never at their link address, which overlaps the sections after `.tdata`. A thread's block is
freed when it ends. glibc's own TLS (in the same segment) is laid out too, but no translated code touches it. A
libnx program's `PT_TLS` is still refused (024).

**Limits.**
- Not supported: signals, `fork`, cancellation, `pthread_kill`, real-time scheduling, robust, process-shared or
  error-checking mutexes, thread attributes (stack size, detached state), `pthread_detach`, timed waits, and
  `pthread_exit` from the main thread (it stops).
- A guest mutex, condition variable or semaphore freed and its memory reused without `destroy` keeps its old host
  object: its type and state can be stale. Objects must be 8-byte aligned.
- `--count` counters are not thread-safe: count single-threaded programs only.
- The exclusive monitor's ABA case above; `LDXR`/`STXR` to different addresses or sizes make the `STXR` fail (the
  architecture allows either).
- A nested run (a `qsort` comparator, a `pthread_once` routine, a key destructor) runs on the calling thread's
  stack below its SP.
- glibc's own internal locking (`stdio`, `malloc`) is not run: the runtime's wrappers lock instead.
- Thread stacks are fixed at 256 KiB, from the 96 MiB heap, which bounds the number of live threads (about 380). On the PS3 each one
  also takes a 256 KiB host stack, so memory ends sooner there.

**On the PS3 (033).** `thread.h` chooses its platform by `__lv2ppu__`, which PSL1GHT's ppu-gcc defines (not by `__PPU__`: the
big-endian lane's `powerpc64-linux-gnu-gcc` defines that one too for `-mcpu=cell`): the POSIX types and
`thread.c` on the hosts, unchanged; on the PS3 its own types and `translator/runtime/thread_ps3.c`, which `runtime.c`
includes in `thread.c`'s place. It uses only PSL1GHT's LV2 calls from `liblv2` (`sysThread*`, `sysMutex*`,
`sysCond*`), never PSL1GHT's POSIX threads library (`libpthread.a`, LGPL), so a program links `-lrt -llv2` only.
- Mutexes are LV2 mutexes: not recursive, FIFO, attributes from `sysMutexAttrInitialize` (whose "not shared" value is
  `0x200`; 0 is `EINVAL` in RPCS3). `RT_TH_MUTEX_INIT` is a static value created on first use: an atomic state word
  goes 0 (not created), 1 (being created), 2 (ready; a release store after the id is written), and a thread that
  finds it being created calls `sysThreadYield` until it reads 2. Every thread runs at its creator's priority
  (`sysThreadGetPriority`), so a yielding thread cannot starve the creator.
- Condition variables: LV2 binds a condition variable to one mutex when it creates it. So `RT_TH_COND_INIT` and
  `rt_th_cond_init` give an unbound value, and the first `rt_th_wait` creates it bound to that wait's mutex. It
  records the LV2 id of that mutex, never the `rt_th_mutex *`, whose memory can be reused. A signal or broadcast on an
  unbound one does nothing (no thread waits). A wait with another mutex while no thread waits destroys and
  re-creates it; with waiters it stops the program (exit 3, POSIX's undefined behaviour). The waiter count changes
  only while the wait's mutex is held and is read atomically. A generation number changes on every destroy and
  rebind, so a signal or broadcast that gets `ESRCH` after one (an unlocked signal racing with a rebind) is not an
  error: there were no waiters.
- Deferred mutex destroy: LV2 refuses to destroy a mutex while condition variables are bound to it (`EPERM`), and
  `pthread.c` destroys a semaphore's mutex before its condition variable (`sem_destroy` in `cthreads` does). Such a
  mutex goes on a small pending list (32 entries, under its own lock; a full list stops the program, exit 3). After
  every `sysCondDestroy` (destroy or rebind), the mutex the variable was bound to is destroyed if it is pending and
  LV2 accepts it, that is when no other variable is bound to it.
- Threads: `sysThreadCreate`, joinable, at the caller's priority, with a 256 KiB host stack (the guest's stack stays
  in the guest heap). A trampoline gets `fn` and `arg` in a heap block, frees it, calls `fn(arg)` and then
  `sysThreadExit(0)`; a guest `pthread_exit` unwinds inside `fn` and returns there too. `rt_th_join` is
  `sysThreadJoin` and `rt_th_yield` is `sysThreadYield`. The current-thread pointer is a `_Thread_local` variable
  (newlib on this toolchain keeps its own per-thread state in TLS, and `sysThreadCreate` sets TLS up per thread).
- Every LV2 error stops the program with `recomp: host <call> failed (error 0x<code>)` (exit 3), except a failed
  `sysThreadCreate`, which `pthread_create` reports as `EAGAIN`. The message goes to stderr, which RPCS3's TTY shows.
- ppu-gcc 13 builds `pthread.c` with `-Werror` thanks to two small changes: newlib declares `longjmp` without
  `noreturn` (`thread_ps3.c` adds the attribute), and `rt_c_pthread_once`'s `self` is `volatile`, so `-Wclobbered`
  has nothing to report across its `setjmp`.
- Limits on the PS3, beyond 031's:
  - A condition variable waited on with a second mutex while threads still wait with the first, or are still
    returning from such a wait (woken by a broadcast but not yet holding their mutex again, so still counted as
    waiters), stops the program (exit 3). POSIX allows the second case.
  - The pending list holds 32 mutexes. It fills when a program destroys mutexes whose condition variables it never
    destroys or reuses (for example, freeing a mutex and condition variable pair after `pthread_mutex_destroy`
    alone); the 33rd stops the program (exit 3), where the hosts go on.
- Tests: `tests/ps3-emulator/xlat_cthreads` and `xlat_cthreads_lse` build the committed `cthreads.c` and
  `cthreads_lse.c` with `-std=c11 -O2 -Wall -Wextra -Werror -mcpu=cell -fasm` and run them in RPCS3 headless; their
  `.expected` files are QEMU's output, byte for byte. The generated `main` ends the run with `exit()`.
- The store-buffering package (for the owner's real PS3): `bash tools/package.sh xlat_cthreads CTHREADS_SB_REPORT=1`
  ([toolchain.md](toolchain.md), "Packages for the owner"), which runs `make pkg` with that setting in a copy of
  `tests/ps3-emulator/xlat_cthreads`. The build runs
  `tests/translator/sb-build.sh`, which builds `libsrc/cthreads.c` with `-DCTHREADS_SB_REPORT` and `regenerate.sh`'s
  flags and translates it into the copy's `build/gen`, so the program also prints
  `store buffering: forbidden outcomes <n>`. That build alone copies everything the program prints to
  `/dev_hdd0/tmp/xlat_cthreads.txt` (a real PS3 shows no TTY; read it with a file manager or FTP). A count above 0
  would mean the seq_cst mapping is not enough on Cell. RPCS3 showed 0. The package is never committed.

## Floating-point speed (032)

Ticket 032 made the common case of scalar floating point cheap, with every result unchanged (the committed expected
outputs, QEMU's, are byte for byte the same, and 022's random differential test passes for seeds 1 to 3).

**Result first in the runtime.** `f_arith` (add, subtract, multiply, divide, and through it the per-element vector
helpers `rt_v_fadd_4s`, `rt_v_fmul_4s` and `rt_v_fmul_elem_4s`) does the host operation first and returns its result
unless it is a NaN; only then does it run `FPProcessNaNs` (`f_nan2`) or give the default NaN. This is exact because,
for these operations, any NaN input gives a NaN result, so a result that is not a NaN came from inputs that are not
NaNs. `f_muladd` does the same only where the host has a fused multiply-add instruction (`__FP_FAST_FMA` and
`__FP_FAST_FMAF`, both PowerPC compilers): a NaN input or infinity times zero always gives a NaN there, and the slow
path (`f_muladd_nan`) keeps the rule that a quiet-NaN addend with infinity times zero gives the default NaN. The
integer version (x86-64 without `-mfma`) reads NaNs and infinities as finite numbers, so it keeps the tests first.
Square root is unchanged: its `x >= 0` guard is what keeps GCC from calling libm's `sqrt` (see "No maths library").

**Inline fast paths in the generated C.** `recomp.py` emits `g_fadd_s`, `g_fsub_s`, `g_fmul_s`, `g_fdiv_s`, their
`_d` forms, `g_fcmp_s` and `g_fcmp_d` (`static inline` in `guest.h`) for scalar `FADD`, `FSUB`, `FMUL`, `FDIV`,
`FCMP` and `FCMPE` (register and zero forms). Each does the host operation on the bits (through `memcpy`, the same on
both byte orders), returns at once when the result is not a NaN (`r == r`), and otherwise calls the `rt_` helper,
which gives the exact NaN. The compares return NZCV for `<`, `>` and `==` (so `-0 == +0` is equal) and call
`rt_fcmp_*` for an unordered pair. `FNMUL`, `FCCMP`, `FCCMPE` and every other FP instruction keep their `rt_` helpers.
The forms are a few lines each: compiling `tests/translator/generated/fp.c` and `cfloat.c` with the host lane's
flags took 2.283 s and 2.211 s of CPU against 2.270 s and 1.933 s at the base commit (best of 3, in the lanes
container on the owner's Mac; the limit is 1.5 times). Nothing fuses: `guest.h` requires an ISO mode, which sets
`-ffp-contract=off`.

**What --count shows.** The inline forms are not helper calls, so a `--count` translation (see "Counting (027)") no
longer lists `FADD`, `FSUB`, `FMUL`, `FDIV` and `FCMP`, nor their slow-path calls inside `guest.h`. `FSQRT`, `FCVT`,
`SCVTF`/`UCVTF`, `FCCMP`, `FNMUL` and the other helpers still appear. `tests/host/xlat_cfbench_count` checks that
form on a floating-point program.

**The benchmark.** `tests/translator/libsrc/cfbench.c`, written for this project, is a particle simulation in
`float`: 32 particles, 200 steps, gravity, damped bounces off the walls of a box, and a pull toward its centre with
two divisions and one square root (`__builtin_sqrtf(dx * dx + dy * dy)`, a bare `FSQRT`, no libm) per particle per
step, plus a `double` energy accumulator. It prints the bits of its results. Its size was fixed before any
measurement. Its lane tests are `xlat_cfbench` (host and big-endian) and `xlat_cfbench_count` (host).

**The cost on PowerPC.** `bash tools/fpcost.sh <work dir>` builds `xlat_cfbench` with the big-endian lane's compiler
and flags, once with the base commit's `recomp.py` and runtime (`git archive`) and once with the working tree's, and
counts the PowerPC instructions each executes: `env -i qemu-ppc64 -one-insn-per-tb -d exec ./cfbench` from a fixed
folder, its log piped into `grep -c '^Trace'`. It first checks the count on a calibration program with a known
count of 31 (with `bl`, `blr`, `mtctr`/`bctrl` and a system call), and prints the start-up of an empty `main`
(105,199 instructions). The denominator is the number of guest `FADD`, `FSUB`, `FMUL`, `FDIV` and `FCMP`
instructions the run executes, from the base commit's `--count` translation. Its output for this ticket:

```
before: 6735861
after: 2424360
fp_insns: 185743
saved_per_fp: 23.21
ratio: 2.778
```

So the program runs 2.78 times fewer PowerPC instructions, and each inlined guest FP instruction costs about 23
fewer. Per guest FP instruction, the whole program less its start-up costs 35.7 PowerPC instructions before and 12.5
after (this includes the program's integer work, so the cost of the FP instructions alone falls by more). The absolute
counts shift by a few instructions with the length of the work folder's path (the program's environment and
arguments sit on its stack). The ratio and the per-instruction saving do not change. `cfbench` is built in ISO C,
so it has no `FMADD` or `FNMUL`. A game built in GNU C mode has them, and they still go through the helpers, so its
gain will be smaller. In the base build GCC had already inlined `f_arith` into every helper (the lanes compile `runtime.c` and the
generated C as one translation unit), so the old cost was not one call per FP instruction: it was the operand NaN
tests of `f_nan2`, called out of line (47 `bl` to `f_nan2` in the base binary's objdump, 44 in the new one, which are
now on slow paths and in other helpers), plus the select among the four operations and the `f_fix` test on the
result. The fast path is the host operation, one compare of the result with itself and a branch.

**What QEMU does not show.** The PPU cannot move bits directly between general-purpose and floating-point registers:
every bits-to-float move is a store followed by a load through memory. On a real Cell such a load-hit-store stall can
cost tens of cycles, and QEMU counts instructions, not stalls. In ppu-gcc's object of the inline forms (`-std=c11
-O2 -mcpu=cell`, read with `ppu-objdump`), a single-precision add, subtract, multiply or divide makes 3 such moves
(two operands in through `stw`/`lfs`, the result out through `stfs`/`lwz`), a single compare 2, a double compare 2,
and a double operation 1 (its operands are loaded with `lfd` straight from `cpu->v`, only the result goes out through
`stfd`/`ld`). In cfbench's chunks, compiled with ppu-gcc, there are 192 such stack moves (106 into FPRs, 86 out) for
43 inline call sites in the C (57 FP arithmetic instructions in the object, as GCC duplicates some paths), about 3 to
4 per guest FP instruction. That likely dominates the fast path's cost on a real Cell. Keeping FP values in FPRs
across instructions (host `float`/`double` locals in `recomp.py`) is the follow-up, a backlog entry for the owner to
decide on.

## SDL2 video and render (034)

Ticket 034 runs an SDL2 program, `tests/switch/sdlrender` (written for this project), through the translator. As
with the C library (023) and libnx (024), SDL2's own code is never translated: the program's calls to SDL functions
go by symbol to wrappers in the runtime, `translator/runtime/sdl.c` (included from `runtime.c` after `nx.c`). This
is part 1 of the SDL2 work that ticket 027 sized: video and render. See [sdlrender.md](sdlrender.md) for the PS3
program.

```sh
python3 translator/recomp.py --sdl-list                                              # print the SDL2 wrapper list
python3 translator/recomp.py --lib-calls sdlrender.elf --nx-map sdlrender.map        # SDL, libnx and C library calls
```

**The program.** `tests/switch/sdlrender` is built with devkitA64 and linked with devkitPro's SDL2 portlib
(`switch-sdl2` 2.28.5): `sdl2.pc`'s libraries (`-lSDL2 -lEGL -lstdc++ -lglapi -ldrm_nouveau -lnx -lpthread`) plus
`-lm`, which Mesa's nv50 code needs for `exp2f` and `log2f`. `SDL_main.h` has no Switch case, so `main` stays
`main`, and the ELF has RELR relocations only and no `PT_TLS` segment, so `--nx-map` takes it as it is. 023's map
rule picks the program's own code (`main.o`): `libSDL2.a`'s members, EGL, Mesa, libdrm_nouveau and libstdc++ are
never translated. `--functions` gives `main`; `--stats` reports `unsupported: 0`. `--lib-calls` gives the first 21
SDL functions below and `printf`.

**Routing.** `recomp.py` has an SDL list next to the libnx list. With `--nx-map`, a call whose target symbol is on it
goes to `rt_sdl_<name>` (for example `rt_sdl_SDL_RenderCopy`), with the arguments and result as AAPCS64 passes them;
anything on no list still stops translation (`recomp: library function <name> called at 0x<addr> is not replaced`).
`python3 translator/recomp.py --sdl-list` prints the list; it must equal the lines below.

<!-- sdl-list -->
```
SDL_Init
SDL_Quit
SDL_GetError
SDL_CreateWindow
SDL_DestroyWindow
SDL_CreateRenderer
SDL_DestroyRenderer
SDL_CreateTexture
SDL_DestroyTexture
SDL_UpdateTexture
SDL_LockTexture
SDL_UnlockTexture
SDL_SetTextureBlendMode
SDL_SetTextureAlphaMod
SDL_SetRenderDrawColor
SDL_SetRenderDrawBlendMode
SDL_RenderClear
SDL_RenderFillRect
SDL_RenderFillRects
SDL_RenderCopy
SDL_RenderPresent
SDL_RenderCopyEx
SDL_SetTextureColorMod
SDL_QueryTexture
SDL_RenderDrawPoint
SDL_RenderDrawPoints
SDL_RenderDrawLine
SDL_RenderDrawLines
SDL_RenderDrawRect
SDL_RenderDrawRects
SDL_RenderSetScale
SDL_RenderSetLogicalSize
SDL_RenderSetViewport
SDL_RenderSetClipRect
SDL_SetRenderTarget
SDL_GetRendererOutputSize
SDL_CreateRGBSurface
SDL_CreateRGBSurfaceWithFormat
SDL_FreeSurface
SDL_LockSurface
SDL_UnlockSurface
SDL_FillRect
SDL_MapRGB
SDL_MapRGBA
SDL_SetColorKey
SDL_SetSurfaceBlendMode
SDL_SetSurfaceAlphaMod
SDL_SetSurfaceColorMod
SDL_UpperBlit
SDL_CreateTextureFromSurface
SDL_InitSubSystem
SDL_QuitSubSystem
SDL_WasInit
SDL_GetTicks
SDL_GetTicks64
SDL_GetPerformanceCounter
SDL_GetPerformanceFrequency
SDL_Delay
SDL_PumpEvents
SDL_PollEvent
SDL_WaitEvent
SDL_WaitEventTimeout
SDL_PushEvent
SDL_FlushEvent
SDL_EventState
SDL_NumJoysticks
SDL_JoystickOpen
SDL_JoystickClose
SDL_JoystickUpdate
SDL_JoystickGetAttached
SDL_JoystickInstanceID
SDL_JoystickName
SDL_JoystickGetAxis
SDL_JoystickGetButton
SDL_JoystickNumAxes
SDL_JoystickNumButtons
SDL_JoystickNumHats
SDL_JoystickEventState
SDL_IsGameController
SDL_GameControllerOpen
SDL_GameControllerClose
SDL_GameControllerGetAttached
SDL_GameControllerName
SDL_GameControllerGetJoystick
SDL_GameControllerGetAxis
SDL_GameControllerGetButton
SDL_GameControllerFromInstanceID
SDL_GetNumAudioDrivers
SDL_GetAudioDriver
SDL_GetCurrentAudioDriver
SDL_GetNumAudioDevices
SDL_GetAudioDeviceName
SDL_OpenAudio
SDL_OpenAudioDevice
SDL_CloseAudio
SDL_CloseAudioDevice
SDL_GetAudioStatus
SDL_GetAudioDeviceStatus
SDL_PauseAudio
SDL_PauseAudioDevice
SDL_LockAudio
SDL_LockAudioDevice
SDL_UnlockAudio
SDL_UnlockAudioDevice
SDL_QueueAudio
SDL_GetQueuedAudioSize
SDL_ClearQueuedAudio
SDL_MixAudio
SDL_MixAudioFormat
SDL_RWFromFile
SDL_RWFromMem
SDL_RWFromConstMem
SDL_RWsize
SDL_RWseek
SDL_RWtell
SDL_RWread
SDL_RWwrite
SDL_RWclose
SDL_ReadU8
SDL_ReadLE16
SDL_ReadLE32
SDL_ReadLE64
SDL_ReadBE16
SDL_ReadBE32
SDL_ReadBE64
SDL_LoadFile
SDL_LoadFile_RW
SDL_malloc
SDL_calloc
SDL_realloc
SDL_free
SDL_GetBasePath
SDL_GetPrefPath
SDL_LoadBMP_RW
SDL_ConvertSurface
SDL_ConvertSurfaceFormat
SDL_GetRGB
SDL_GetRGBA
SDL_LoadWAV_RW
SDL_FreeWAV
SDL_GetRenderDrawBlendMode
SDL_memset
SDL_GetWindowSize
SDL_SetWindowSize
SDL_SetWindowFullscreen
SDL_GetWindowFlags
SDL_GetNumDisplayModes
SDL_GetDisplayMode
SDL_GetCurrentDisplayMode
SDL_GetDesktopDisplayMode
```
<!-- /sdl-list -->

By group: set-up `SDL_Init`, `SDL_Quit` and `SDL_GetError`; windows `SDL_CreateWindow` and `SDL_DestroyWindow`;
renderers `SDL_CreateRenderer` and `SDL_DestroyRenderer`; textures `SDL_CreateTexture`, `SDL_DestroyTexture`,
`SDL_UpdateTexture`, `SDL_LockTexture`, `SDL_UnlockTexture`, `SDL_SetTextureBlendMode` and `SDL_SetTextureAlphaMod`;
drawing `SDL_SetRenderDrawColor`, `SDL_SetRenderDrawBlendMode`, `SDL_RenderClear`, `SDL_RenderFillRect`,
`SDL_RenderFillRects`, `SDL_RenderCopy` and `SDL_RenderPresent`. The 15 after them are in "SDL2 render part 2 (035)",
the next 14 in "SDL2 surfaces (036)", the next 37 in "SDL2 events, controllers and timers (037)", the next 22 in
"SDL2 audio (038)" and the next 31 in "SDL2 files and images (039)", which also extend some of the rules below. The next
two came with Starfall (040): `SDL_GetRenderDrawBlendMode` writes the draw blend mode as a little-endian 32-bit value and
returns 0; `SDL_memset` is the C library's `memset`, which `SDL_zero` and `SDL_zerop` call.
The last 8 are in "SDL2 windows (048)".

**Arguments.** The caller leaves the register bits above a parameter's C type undefined (GCC passes
`SDL_SetRenderDrawColor(r, f, 2 * f, 3 * f, 255)` with 357 in `w3` and `0xffffffff` in `w4`), so each argument is
masked to its type: `Uint8` is `(uint8_t)x[n]`, `int` and enums `(int32_t)(uint32_t)x[n]`, `Uint32`
`(uint32_t)x[n]`; a pointer is the whole register. Guest structs are read field by field, little-endian, with
`g_ld32`: an `SDL_Rect` is 4 `int`s, each cast to `int32_t`, and `SDL_RenderFillRects` reads its array 16 bytes a
rect. `SDL_LockTexture` writes `*pixels` with `g_st64` and `*pitch` with `g_st32`.

**Handles.** `SDL_Window`, `SDL_Renderer` and `SDL_Texture` pointers are guest addresses of 16-byte zeroed guest heap
blocks (the types are opaque, so the guest never reads them). The host state for each sits in a table keyed by that
address. A destroyed handle stays in the table marked destroyed; since 036, its entry, block and address serve a new
object after 1,024 more of its kind were destroyed (see "SDL2 surfaces (036)", "Handles"). **Deviation:** a null,
wrong-kind or destroyed handle stops the program with `recomp: SDL_<name>: 0x<addr> is not a <kind>` or `... the <kind>
0x<addr> was destroyed` (exit 3), where SDL returns -1 or NULL and sets "Invalid renderer" or "Invalid texture".
`SDL_DestroyRenderer` destroys the renderer's live textures, and `SDL_DestroyWindow` the window's renderer, as SDL does;
`SDL_Quit` destroys everything left except surfaces.

**What each wrapper accepts.** Anything else stops with `recomp: SDL_<name>: <what> is not supported (call at
0x<addr>)` (exit 3), never a silent wrong picture. No supported call but the audio ones (038), the file ones (039) and
`SDL_SetColorKey` with an index (039) fails, so every other supported call returns 0 (or a handle), and `SDL_GetError`
returns an empty guest string.
- `SDL_Init(flags)`: every subsystem since 038 (034 had `SDL_INIT_VIDEO` and `_EVENTS`, 037 added `_TIMER`,
  `_JOYSTICK` and `_GAMECONTROLLER`), and `_NOPARACHUTE`, which is ignored. `SDL_Quit()`.
- `SDL_CreateWindow(title, x, y, w, h, flags)`: one window at a time, after `SDL_Init(SDL_INIT_VIDEO)`. The title and
  position are ignored. The size is 1280x720, or any up to 1920x1080 when the host has the window hook (048), as every program of
  `apps/sdlrender` has: see "SDL2 windows (048)", also for the flags. `SDL_DestroyWindow(window)`.
- `SDL_CreateRenderer(window, index, flags)`: one per window; `index` -1 or 0; `flags` from `SDL_RENDERER_SOFTWARE`,
  `_ACCELERATED`, `_PRESENTVSYNC` and (035) `_TARGETTEXTURE`. `SDL_DestroyRenderer(renderer)`.
- `SDL_CreateTexture(renderer, format, access, w, h)`: `SDL_PIXELFORMAT_ABGR8888`, `SDL_PIXELFORMAT_ARGB8888` or (036)
  their X forms; `SDL_TEXTUREACCESS_STATIC`, `_STREAMING` or (035) `_TARGET`; sides 1 to 4096.
  `SDL_DestroyTexture(texture)`.
- `SDL_UpdateTexture(texture, rect, pixels, pitch)`: the rect (NULL: the whole texture) is clipped to the texture,
  and its rows of `w * 4` bytes are read from `pixels`, `pitch` bytes apart (the caller's pitch, not `w * 4`), and
  converted. Nothing left after clipping returns 0. A null `pixels`, a pitch of 0 or less (SDL returns -1) and a
  locked texture stop.
- `SDL_LockTexture(texture, rect, &pixels, &pitch)`: streaming textures only. The rect (NULL: the whole texture) is
  clipped to the texture; `*pixels` is the texture's guest buffer plus `rect.y * pitch + rect.x * 4`, and `*pitch`
  the texture's width times 4, a little-endian `int`. The guest buffer (`w * h * 4` bytes of guest heap, zeroed when
  the texture is made) is not written by `SDL_UpdateTexture`, as the Switch's GLES2 backend keeps its lock buffer
  apart from the texture. Locking a locked texture, or a rect with nothing left, stops.
- `SDL_UnlockTexture(texture)`: converts only the locked rect from the guest buffer, so the rest of the texture keeps
  what `SDL_UpdateTexture` wrote. For a static or unlocked texture it does nothing, as SDL.
- `SDL_SetTextureBlendMode(texture, mode)` and `SDL_SetRenderDrawBlendMode(renderer, mode)`: `SDL_BLENDMODE_NONE` or
  `SDL_BLENDMODE_BLEND` (`ADD`, `MOD` and `MUL` stop). `SDL_SetTextureAlphaMod(texture, alpha)`.
  `SDL_SetRenderDrawColor(renderer, r, g, b, a)`.
- `SDL_RenderClear(renderer)`, `SDL_RenderFillRect(renderer, rect)`, `SDL_RenderFillRects(renderer, rects, count)`
  (a count below 1 draws nothing; a null array stops), `SDL_RenderCopy(renderer, texture, srcrect, dstrect)` (a
  texture of another renderer stops) and `SDL_RenderPresent(renderer)`.

**Renderer rules** (decision D24: our own software renderer, the same pixels on every lane; real SDL's pixels are not
matched bit for bit):
- The target is one buffer in host memory, of the window's size (1280x720 below; 048 for the others), R, G, B, A bytes in memory order, all zero when the renderer is
  made. `SDL_RenderPresent` calls 026's framebuffer hook, `rt_nx_host_framebuffer`, with it and a stride of 5120, in
  the same byte order as `framebufferEnd`. The target keeps its pixels after a present. A host that defines
  `RT_SDL_HOST_PICTURE` gets the simplest frames another way: see "The picture hook (042)".
- Defaults: the draw colour is (0, 0, 0, 255) and the draw blend mode `NONE`; a new texture has blend mode `NONE`
  and alpha mod 255 (checked in `libSDL2.a`'s `SDL_CreateTexture`, which never writes the blend mode; only
  `SDL_CreateTextureFromSurface` picks `BLEND`), and all pixels zero.
- `SDL_RenderClear` ignores the blend mode and writes the draw colour over the whole target. `SDL_RenderFillRect`
  with NULL covers the whole target with the blend mode in force.
- Blend mode `NONE` writes R, G, B, A. `BLEND` uses `dst = (src * a + dst * (255 - a) + 127) / 255` for each of R, G
  and B, and `dstA = a + dstA * (255 - a) / 255`, in integers.
- A rect with zero or negative width or height draws nothing and returns 0. This is this project's rule; the
  Switch's GLES2 backend may differ.
- Fill rects are clipped to the screen (negative x and y, rects wider than the screen).
- `SDL_RenderCopy` first clips the source rect (NULL: the whole texture) to the texture; as in SDL, this leaves the
  destination rect (NULL: the whole target) unchanged, and an empty source draws nothing. It then scales with
  nearest-neighbour sampling: the source pixel for destination x is
  `src.x + (int)(((int64_t)(x - dst.x) * src.w) / dst.w)`, and the same for y, in 64 bits. The destination is clipped
  to the screen after that, so a clipped copy samples the same pixels as an unclipped one. The code finds the source
  columns by steps, without a division per pixel, and copies the row above when the same source row comes again and
  nothing blends or changes it (040): the pixels are the same. `SDL_RenderClear` and fills without blending write one row
  and copy it to the others.
- The texture alpha mod multiplies the source alpha: `a * mod / 255`, under `NONE` too (the written alpha). The
  texture's own blend mode applies to copies; the draw blend mode to fills.
- Texture formats are converted to R, G, B, A when a texture is updated or unlocked: `ABGR8888` is R, G, B, A in
  memory on the little-endian guest, `ARGB8888` is B, G, R, A. Each texture keeps its converted copy in host memory,
  freed on destroy; a streaming texture's guest buffer goes back to the guest heap then.

**Limits.** One window, 1920x1080 at most (048), one renderer, four pixel formats (and two more in surfaces loaded from a file,
039), two blend modes. Not supported: what "SDL2
render part 2 (035)" and "SDL2 surfaces (036)" list.
Events, game controllers and time are in "SDL2 events, controllers and timers (037)" and audio in "SDL2 audio (038)";
files, pictures and sounds in "SDL2 files and images (039)".

**Library data.** `--nx-map` keeps the library input sections that 023's rule keeps (see "C library", "Data"), so SDL's,
Mesa's, newlib's and libstdc++'s `.data` sections and merged strings are copied into the generated C: about 3.1 MB of C for a `main` of a
few hundred words. That C, and `apps/sdlrender`'s package, are built locally and never committed or published (see
`docs/third-party.md`). Dropping library data the program never references is a backlog item.

**Tests.** `tests/switch-host/xlat_sdlrender` builds and translates the program (`generate.sh <out>` writes
`<out>/sdlrender.elf`, `<out>/sdlrender.map` and `<out>/sdlrender.c`), runs its 120 frames and prints the
`SDL_GetError` line, the FNV-1a 64 hash of frames 1, 2, 30, 60 and 120, and the frame count;
`tests/switch-ps3-emulator/sdlrender_frames` prints the same lines in RPCS3 (the two expected files are the same
file). `tests/host/sdl_wrappers_test.c` calls the wrappers from a hand-made guest program: the defaults, a blend on
known pixels, clipped and scaled copies, the alpha mod, both format conversions, a partial lock after an update, the
argument masking, and the stops (a wrong handle, a texture used after it is destroyed, a wrong size, unsupported
blend modes, formats and access), each stop in a child process.

## SDL2 render part 2 (035)

Ticket 035 adds the renderer calls that ordinary 2D games use on top of 034's: turned and flipped copies, the colour
mod, points, lines and outlines, scale, logical size, viewport, clip rect and render targets. The wrappers are in the
same `translator/runtime/sdl.c`, and 034's rules stay: masked arguments, checked handles, and a stop with a
message for anything unsupported. The 15 functions:
- copies and textures: `SDL_RenderCopyEx`, `SDL_SetTextureColorMod`, `SDL_QueryTexture`;
- points, lines and outlines: `SDL_RenderDrawPoint`, `SDL_RenderDrawPoints`, `SDL_RenderDrawLine`,
  `SDL_RenderDrawLines`, `SDL_RenderDrawRect`, `SDL_RenderDrawRects`;
- the view: `SDL_RenderSetScale`, `SDL_RenderSetLogicalSize`, `SDL_RenderSetViewport`, `SDL_RenderSetClipRect`;
- the target: `SDL_SetRenderTarget`, `SDL_GetRendererOutputSize`.

**Float arguments.** AAPCS64 passes them in vector registers, apart from the integer ones: `SDL_RenderCopyEx` has the
renderer, texture, source and destination in `x0` to `x3`, the angle in `d0` (all of `cpu->v[0][0]`), the centre in
`x4` and the flip in `w5`. `SDL_RenderSetScale` has its scales in `s0` and `s1`, the low 32 bits of `cpu->v[0][0]` and
`cpu->v[1][0]`.

**The view.** The current view is a viewport (in target pixels), a scale (two `float`s) and an optional clip rect.
- A rect in the program's coordinates becomes a rect of whole target pixels: each edge is
  `viewport + floor(edge * scale + 0.5)`, computed in double and kept in 64 bits. An edge beyond +/-2^30 stops. 034's
  rules, sampling included, then apply to that pixel rect. At scale 1 this is exactly 034's result. Neighbouring rects
  share their edge, so they meet without a gap or an overlap at any scale.
- Drawing is clipped to the target, the viewport and the clip rect. `SDL_RenderClear` ignores the viewport and the
  clip rect. For fills and copies, a NULL rect is the whole viewport in pixels.
- `SDL_RenderSetScale(renderer, sx, sy)`: a NaN, an infinity, or a value of 0 or less stops.
- `SDL_RenderSetViewport(renderer, rect)`: each field times the scale in force, rounded down. NULL is the whole target.
  A width or height of 0 or less leaves nothing to draw on. A field or edge beyond +/-2^30 stops.
- `SDL_RenderSetClipRect(renderer, rect)`: each field times the scale in force, rounded down, relative to the viewport.
  NULL, or a negative width or height, turns clipping off. A width or height of 0 clips everything away. No size stops:
  a rect as large as an `int` allows is just cut to the viewport.
- A later scale changes neither the viewport nor the clip rect, which are kept in pixels.
- `SDL_RenderSetLogicalSize(renderer, w, h)`: with a target of W by H, the box is `W` by `h * W / w` if
  `w * H >= h * W`, otherwise `w * H / h` by `H`, in integers. The viewport is that box, at
  `((W - bw) / 2, (H - bh) / 2)`, and both scales are the fitting axis's `(float)W / w` or `(float)H / h`. The clip rect
  is not changed, and the bars are not drawn: they keep what the last `SDL_RenderClear` gave them. If either side is 0,
  the viewport and the scale are reset. Otherwise a negative side stops.

**Render targets.** A target texture has `SDL_TEXTUREACCESS_TARGET`; its pixels start all zero.
- `SDL_SetRenderTarget(renderer, texture)` takes a target texture of the same renderer, or NULL for the screen;
  anything else stops. Entering a texture sets the view to the whole texture, scale 1, no clip, every time, as SDL
  2.28.5 does. Only the screen's view is kept, and NULL restores it. Setting the target that is already set changes
  nothing.
- Copying the current target onto itself stops, and so does `SDL_RenderPresent` while a texture is the target.
- Destroying the current target goes back to the screen and its view.
- `SDL_LockTexture` of a target texture stops, as for a static one. `SDL_UpdateTexture` works.

**`SDL_RenderCopyEx(renderer, texture, srcrect, dstrect, angle, center, flip)`.** The angle is in degrees, clockwise.
The flip is 0 to 3 (`SDL_FLIP_HORIZONTAL` is 1, `SDL_FLIP_VERTICAL` 2); anything else stops.
- The pixel rect (`w` by `h` pixels) and the clipped source are found as in `SDL_RenderCopy`. The centre is relative to
  `dstrect`, times the scale; NULL is the middle of the pixel rect. A centre beyond +/-2^30 pixels stops.
- The turn happens in the program's coordinates, before the scale, as in SDL. For a target pixel, `dx` and `dy` are its
  centre's offset from the rotation centre, in pixels. Then `u = cx + cos * dx + sin * dy * (sx / sy)` and
  `v = cy - sin * dx * (sy / sx) + cos * dy`, with the ratios exactly 1 when `sx == sy`.
- The pixel is drawn when `0 <= u < w` and `0 <= v < h`. It samples column `floor(u)` and row `floor(v)`, or
  `w - 1 - column` and `h - 1 - row` when flipped, by 034's formula.
- Angle 0 without flips gives exactly `SDL_RenderCopy`'s pixels. Only the turned rect's bounding box, clipped to the
  view, is scanned.
- The sine and cosine are the runtime's own: `90 * k` is subtracted from the angle, with `k` in 64 bits, so multiples of
  90 degrees are exact; the rest goes through a fixed polynomial in double, using only `+`, `-`, `*` and `/`. The C
  maths library is never used, because its last bit differs between hosts. An angle that is not finite, or is beyond
  1e12 degrees, stops.

**Points, lines and outlines** use the draw colour and blend mode.
- A point is a 1x1 rect, so a scale above 1 makes it a block. With a scale below 1 some points, and some rows or columns
  of lines and outlines, round to nothing, as thin rects do. That is the edge rule at work, not a fault: SDL also draws
  them as rects one unit wide.
- `SDL_RenderDrawLine(renderer, x1, y1, x2, y2)` steps from start to end, never swapped, so a line drawn backwards can
  differ where it ties. x is the major axis when `|dx| >= |dy|`. `d` starts at `2 * minor - major`. When `d >= 0`, both
  axes step and `d` gains `2 * (minor - major)`; otherwise the major axis steps and `d` gains `2 * minor`. Each step is
  one point, both ends included. A coordinate beyond +/-16384 stops.
- `SDL_RenderDrawLines(renderer, points, count)` draws the first point, then each segment without its start. With 3
  points or more, the last segment leaves out its end if that equals the first point. So with `BLEND` a joint is drawn
  once. Only the last point is checked: A, B, A, A draws A twice.
- `SDL_RenderDrawRect(renderer, rect)` draws each outline pixel once: the top row, the bottom row if `h > 1`, and the
  left and (if `w > 1`) right columns between them. A width or height of 0 or less draws nothing. NULL is the outline of
  the viewport measured in the program's units: the nearest whole number of units when their edge falls exactly on the
  viewport's end, otherwise rounded down. SDL does not round here.
- `SDL_RenderDrawPoints`, `SDL_RenderDrawLines` and `SDL_RenderDrawRects`: a null array stops. A count below 1 draws
  nothing, and so does an `SDL_RenderDrawLines` count of 1.

**Queries and the colour mod.**
- `SDL_QueryTexture(texture, &format, &access, &w, &h)` and `SDL_GetRendererOutputSize(renderer, &w, &h)` skip each NULL
  pointer and store the others as little-endian 32-bit values. The output size is the current target's.
- `SDL_SetTextureColorMod(texture, r, g, b)`: each source channel is `c * mod / 255` before blending, as 034's alpha
  mod. A new texture's mods are 255.

**Not supported:** the float variants (`SDL_RenderCopyF` and the others), `SDL_RenderGeometry`, `SDL_RenderReadPixels`,
`ADD`, `MOD` and `MUL` blending, linear filtering and integer scale.

**Tests.** `tests/switch/sdlview` is an SDL2 program written for this project that calls all 15.
`tests/switch-host/xlat_sdlview` and `tests/switch-ps3-emulator/sdlview_frames` run its 120 frames and print the same
hashes at 034's checkpoints. `tests/host/sdl_view_test.c` checks pictures worked out by hand from the rules above, and
each stop in a child process; `tests/big-endian/sdl_view_test.c` includes it, so the big-endian lane checks the same
pictures.

## SDL2 surfaces (036)

Ticket 036 adds 32-bit `SDL_Surface`s (039 added two formats, for pictures loaded from a file): pictures in guest memory that the program makes, reads and writes directly,
fills, blits and turns into textures. The wrappers are in the same `translator/runtime/sdl.c`, and the rules of 034 and
035 stay: masked arguments, and a stop with a message for anything unsupported or invalid, a NULL surface included
unless a rule below says otherwise. Functions that return an `int` return 0 (but see 039's INDEX8 rule for
`SDL_SetColorKey`). The 14 functions:
- surfaces: `SDL_CreateRGBSurface`, `SDL_CreateRGBSurfaceWithFormat`, `SDL_FreeSurface`, `SDL_LockSurface`,
  `SDL_UnlockSurface`;
- colours and fills: `SDL_MapRGB`, `SDL_MapRGBA`, `SDL_FillRect`;
- blits: `SDL_UpperBlit` (what the `SDL_BlitSurface` macro names), `SDL_SetColorKey`, `SDL_SetSurfaceBlendMode`,
  `SDL_SetSurfaceAlphaMod`, `SDL_SetSurfaceColorMod`;
- textures: `SDL_CreateTextureFromSurface`.

**Formats.** Four that a program can ask for, all 4 bytes a pixel ("SDL2 files and images (039)", "Two more surface
formats", has the others, BGR24 and INDEX8, and what differs for them):

| Format | Value | Bytes in guest memory |
|---|---|---|
| `SDL_PIXELFORMAT_ARGB8888` | `0x16362004` | B, G, R, A |
| `SDL_PIXELFORMAT_ABGR8888` | `0x16762004` | R, G, B, A |
| `SDL_PIXELFORMAT_XRGB8888` | `0x16161804` | B, G, R, X |
| `SDL_PIXELFORMAT_XBGR8888` | `0x16561804` | R, G, B, X |

- An X byte reads as alpha 255. Blits write it as 0 in every pixel they do not skip. `SDL_FillRect` writes the whole
  value it is given.
- `SDL_CreateTexture` accepts the X formats too. Such a texture's alpha is 255 whenever it is sampled, whatever was
  stored: a new texture, an updated one and a target drawn with alpha 0 are all opaque.

**The structs.** The program reads `SDL_Surface` and `SDL_PixelFormat` directly, so both are little-endian structs in
guest memory with libSDL2.a's layout. Offsets in bytes:
- `SDL_Surface` (96): `flags` 0, `format` 8, `w` 16, `h` 20, `pitch` 24, `pixels` 32, `userdata` 40, `locked` 48,
  `list_blitmap` 56, `clip_rect` 64, `map` 80, `refcount` 88. A new one has `flags` 8 (`SDL_SIMD_ALIGNED`, as on a
  Switch) with pixels and 0 without, so `SDL_MUSTLOCK` is false; `pitch` is `w * 4` (`w * bytes` rounded up to 4 for 039's formats), `clip_rect` the whole surface,
  `refcount` 1, and everything not named here 0.
- `SDL_PixelFormat` (56): `format` 0, `palette` 8 (0, but for INDEX8), `BitsPerPixel` 16, `BytesPerPixel` 17, the R, G, B and A masks 20 to
  32, losses 36 to 39 and shifts 40 to 43, `refcount` 44, `next` 48. There is one block per format, made with its first
  surface and never freed (039's INDEX8 surfaces have one each, freed with them). For the X formats `Amask` and `Ashift` are 0 and `Aloss` 8. `refcount` is the number of live
  surfaces with that format.
- The runtime keeps its own record of a surface's format, size and pixel address. Every call on a surface stops if the
  program changed `format`, `w`, `h`, `pitch`, `pixels` or `clip_rect`. `userdata` is the program's.
- The pixels are a zeroed guest heap block. Every call reads and writes them there, as bytes, so what the program writes
  directly always counts, locked or not.

**Create and free.**
- `SDL_CreateRGBSurface(flags, w, h, depth, R, G, B, A)`: depth 32 only. The masks must be one of the four formats'
  masks; if R, G and B are all 0 the format is XRGB8888, whatever A is. (SDL does that whenever R alone is 0; here such
  masks stop.)
- `SDL_CreateRGBSurfaceWithFormat(flags, w, h, depth, format)`: one of the four formats; the depth is ignored. Both
  ignore the flags.
- Sides from 0 to 16384. With a side of 0, `pixels` is NULL, and fills and blits do nothing.
- The guest heap is the real limit: 96 MiB, of which a surface takes `w * h * 4` bytes and a few more. 27 surfaces of 1280x720 fit,
  or 12 of 1920x1080. That is for a fresh heap: `malloc`, thread stacks and texture lock buffers share it. Freed surfaces join, so
  their room serves larger ones (044). Running out stops, with the number of bytes asked for in the message.
- A new surface has colour and alpha mods 255, no colour key, and blend mode `BLEND` for the formats with alpha, `NONE`
  for the X formats.
- `SDL_FreeSurface(surface)` takes 1 off `refcount` in the guest's struct, and frees the surface, locked or not, when
  that leaves 0 or less. `SDL_FreeSurface(NULL)` does nothing.
- Surfaces do not need `SDL_Init`, and `SDL_Quit` leaves them alone.

**Locks.** `SDL_LockSurface` adds 1 to `locked`, and `SDL_UnlockSurface` takes 1 off unless it is 0 already. Only
`SDL_UpperBlit` looks at it.

**Colours and fills.**
- `SDL_MapRGB(format, r, g, b)` puts the bytes at the format's shifts, with alpha 255, or 0 in an X byte. `SDL_MapRGBA`
  uses the given alpha, and drops it for the X formats. The format must be a surface's `format`.
- `SDL_FillRect(surface, rect, color)`: the rect (NULL: the whole surface) is clipped to the surface; zero or negative
  sizes fill nothing. The pixels get `color` as it is, with no blending. The rect is not changed.

**`SDL_SetColorKey(surface, flag, key)`.** Flag 0 turns the key off, any other (`SDL_RLEACCEL` included) turns it on.
- In `SDL_UpperBlit`, a pixel of a format with alpha matches when its R, G and B are the key's. A pixel of an X format
  matches when all 32 bits are, as in SDL: a program that writes 255 in the X byte and takes its key from `SDL_MapRGB`
  (0 there) gets those pixels drawn, on a Switch too.
- In `SDL_CreateTextureFromSurface`, R, G and B are compared for all four formats.

**`SDL_UpperBlit(src, srcrect, dst, dstrect)`,** in 64 bits, in SDL 2.28.5's order:
1. The source is `srcrect`, or the whole surface. If its x is below 0, `w` shrinks by that amount, the destination's x
   moves right by it, and x becomes 0. Then `w` is at most `src->w - x`. The same for y.
2. Only `x` and `y` of `dstrect` count (NULL: 0, 0). If x is below 0, `w` shrinks, the source's x moves right and x
   becomes 0. Then `w` is cut at the destination's right edge. The same for y.
3. If `dstrect` is not NULL, the moved x and y are written back (their low 32 bits), with the final `w` and `h`, or 0
   and 0 if either is 0 or less. `srcrect` was read before, so one rect may be both.
4. Each pixel that matches the colour key is skipped. The others are read as R, G, B, A, multiplied by the colour and
   alpha mods (`c * mod / 255`), and written with the source's blend mode, by 034's `NONE` or `BLEND` formula.

A surface may be blitted to itself: the result is as if the clipped source had been copied first. A blit from or to a
locked surface stops (SDL returns -1).

**`SDL_CreateTextureFromSurface(renderer, surface)`** gives a static texture of the same size, sides 1 to 4096.
- Its format is the surface's; with a colour key, XRGB8888 gives ARGB8888 and XBGR8888 gives ABGR8888.
- The pixels are copied without the mods. Pixels that match the key get alpha 0 and keep their colour.
- The mods become the texture's. Its blend mode is `BLEND` with a colour key, otherwise the surface's.
- A locked surface is accepted, and the surface is not changed.

**Handles.** Surfaces are in 034's handle table, now found through a hash table on the address.
- A destroyed handle of any kind (a window, renderer, texture or surface) is reused after 1,024 more of its kind were
  destroyed, oldest first: its entry, its block (zeroed) and its address then serve a new object. Until then, any use of
  it stops. So a program that makes surfaces and textures every frame uses bounded memory.
- **Limit:** a pointer kept longer than that can reach a newer object without a stop.
- The blocks behind handles, surfaces, their pixels, format blocks, texture lock buffers and `SDL_GetError`'s string are
  the runtime's: `libc.c` marks them, and the program's `free` or `realloc` of one stops with 023's `bad free` or
  `bad realloc` message.

**Deviations from SDL** that a program could see: a stop where SDL returns an error; the X byte after a blit (SDL
sometimes copies the source's, keeps the destination's or leaves 255); `map` in a surface and `next` in a format are 0
(both are private); `BLEND` rounds as 034's formula does (D24); and a
`BLEND` blit from XRGB8888 to ARGB8888, or from XBGR8888 to ABGR8888, with an alpha mod below 255, no colour mod and no
key blends the destination's alpha like any other, where SDL sets it to 255.

**Not supported:** `SDL_BlitScaled`, `SDL_SetClipRect`, the surface getters, `SDL_CreateRGBSurfaceFrom`, the palette
functions, making a surface of any depth but 32, RLE, other blend modes, SDL_image and SDL_ttf. `SDL_LoadBMP`, `SDL_RWops`
and `SDL_ConvertSurface` came with 039.

**Tests.** `tests/switch/sdlsurface` is an SDL2 program written for this project that calls all 14.
`tests/switch-host/xlat_sdlsurface` and `tests/switch-ps3-emulator/sdlsurface_frames` run its 120 frames and print the
same lines: the fields of two surfaces and their formats, read through SDL's own headers, and the hashes at 034's
checkpoints. `tests/host/sdl_surface_test.c` checks bytes worked out by hand from the rules above, the reuse of handles,
and each stop, with its message, in a child process; `tests/big-endian/sdl_surface_test.c` includes it.

## SDL2 events, controllers and timers (037)

Ticket 037 lets SDL2 programs poll events, read controllers, tell the time and wait. The wrappers are in the same
`translator/runtime/sdl.c`, and the rules of 034 to 036 stay: masked arguments; a stop with a message for anything
unsupported or invalid, a NULL or closed handle included unless a rule below says otherwise. The behaviour was read
from devkitPro's `libSDL2.a` (2.28.5), whose Switch drivers it follows. The 37 functions:
- subsystems: `SDL_InitSubSystem`, `SDL_QuitSubSystem`, `SDL_WasInit`;
- time: `SDL_GetTicks`, `SDL_GetTicks64`, `SDL_GetPerformanceCounter`, `SDL_GetPerformanceFrequency`, `SDL_Delay`;
- events: `SDL_PumpEvents`, `SDL_PollEvent`, `SDL_WaitEvent`, `SDL_WaitEventTimeout`, `SDL_PushEvent`,
  `SDL_FlushEvent`, `SDL_EventState`;
- joysticks: `SDL_NumJoysticks`, `SDL_JoystickOpen`, `SDL_JoystickClose`, `SDL_JoystickUpdate`,
  `SDL_JoystickGetAttached`, `SDL_JoystickInstanceID`, `SDL_JoystickName`, `SDL_JoystickGetAxis`,
  `SDL_JoystickGetButton`, `SDL_JoystickNumAxes`, `SDL_JoystickNumButtons`, `SDL_JoystickNumHats`,
  `SDL_JoystickEventState`;
- controllers: `SDL_IsGameController`, `SDL_GameControllerOpen`, `SDL_GameControllerClose`,
  `SDL_GameControllerGetAttached`, `SDL_GameControllerName`, `SDL_GameControllerGetJoystick`,
  `SDL_GameControllerGetAxis`, `SDL_GameControllerGetButton`, `SDL_GameControllerFromInstanceID`.

**Subsystems.** The flags `SDL_INIT_TIMER`, `_VIDEO`, `_JOYSTICK`, `_GAMECONTROLLER`, `_EVENTS` and `_NOPARACHUTE`
(ignored) are accepted, and since 038 `_AUDIO`, `_HAPTIC` and `_SENSOR` too (see "SDL2 audio (038)", "Subsystems").
- `GAMECONTROLLER` implies `JOYSTICK`; `VIDEO`, `AUDIO` and `JOYSTICK` imply `EVENTS`; the same for quitting.
- Each has a count. `SDL_Init` and `SDL_InitSubSystem` (the same function) add 1 to each named or implied subsystem;
  `SDL_QuitSubSystem` takes 1 off each, unless it is 0. A subsystem starts at 0 to 1 and ends at 1 to 0. Also, when
  `VIDEO`, `JOYSTICK` or `SENSOR` starts it adds 1 more to `EVENTS`, and when it ends it takes that 1 off again.
  `SDL_Quit` ends all, whatever the counts.
- Ending `VIDEO` destroys the window, its renderer and its textures. Ending `JOYSTICK` closes every joystick,
  `GAMECONTROLLER` every controller, whatever their counts; ending `JOYSTICK` while a controller is open and
  `GAMECONTROLLER` goes on running stops. Ending `EVENTS` empties the queue and forgets `SDL_EventState`'s changes.
- `SDL_WasInit(flags)` gives the running ones among `flags`, or all of them for 0. It takes any flag.
- Starting `GAMECONTROLLER` queues 8 `SDL_CONTROLLERDEVICEADDED` events, `which` 0 to 7. No `SDL_JOYDEVICEADDED` is
  made.
- Event calls need `EVENTS`, joystick calls `JOYSTICK` and controller calls `GAMECONTROLLER`; otherwise they stop.
  `SDL_IsGameController` needs only `JOYSTICK`. `SDL_NumJoysticks`, and a close or a `GetAttached` of NULL, need none.

**Time.** The clock is a host hook in nanoseconds (see "Host hooks" below).
- `SDL_GetTicks64` is whole milliseconds since the first init, `SDL_GetTicks` or `SDL_GetTicks64`; `SDL_Quit` makes the
  next one start again. `SDL_GetTicks` is its low 32 bits.
- `SDL_GetPerformanceCounter` is the clock at 19,200,000 Hz (`ns * 12 / 625`, without overflow), and
  `SDL_GetPerformanceFrequency` 19200000, as on a Switch.
- `SDL_Delay(ms)` calls the second hook; with an audio device open, in pieces of at most 10 ms (038).

**Events.** An `SDL_Event` is 56 little-endian guest bytes: `type` 0, `timestamp` 4 and `which` 8, 32 bits each; an
axis or a button at 12 and a button's `state` at 13, one byte each; an axis's `value` at 16, 16 bits. Every other byte
is 0.
- The queue holds 65,535 events. Each gets `timestamp` = `SDL_GetTicks` when it is queued. When the queue is full a new
  event is dropped, and `SDL_PushEvent` returns -1.
- `SDL_PumpEvents`: with `VIDEO` running, one `SDL_QUIT` if `rt_nx_host_running` gives 0, at every pump. Then it updates
  the joysticks, if at least one of the event types `0x600` to `0x607` is enabled.
- `SDL_PollEvent(event)` works with SDL's sentinel, an event of type `0x7F00` that marks the end of a drain. If none is
  queued, it pumps and queues one at the end. Then it takes the first event into `*event`; if that is the sentinel it
  returns 0 (`*event` holds the sentinel, as in SDL), otherwise 1. So one drain of the queue pumps once, and ends before
  an event that the program pushed in its middle. With NULL it takes nothing: 1 if an event is first; if the sentinel
  is, it removes that and returns 0.
- `SDL_WaitEvent(event)` is `SDL_WaitEventTimeout(event, -1)`, and a timeout of 0 is `SDL_PollEvent`. Otherwise:
  1. If no sentinel is queued, pump and queue one.
  2. Look: remove events from the front, copying each into `*event`, until one is not a sentinel; that one gives 1.
  3. For a positive timeout the end is `SDL_GetTicks` + `ms`. Any negative timeout waits forever.
  4. Repeat: pump, remove any queued sentinel and queue a new one at the end; look, 1 if found; for a positive timeout,
     0 if the end minus `SDL_GetTicks`, as a signed 32-bit number, is 0 or less; `SDL_Delay(1)`.

  After a timeout `*event` holds a sentinel. With NULL nothing is removed: 1 if any event but a sentinel is queued. The
  sentinel a wait leaves in the queue ends the next drain at once, in SDL too.
- `SDL_PushEvent(event)` writes the timestamp into the program's event, queues a copy of its 56 bytes and returns 1. It
  does not look at `SDL_EventState`. Types `0x600` to `0x606`, `SDL_SYSWMEVENT`, `0x7F00` and those above `0xFFFF`
  (`SDL_LASTEVENT`: SDL would never give one back) stop.
- `SDL_FlushEvent(type)` removes every queued event of a type.
- `SDL_EventState(type, state)` returns the old state, 1 or 0. State 0 disables an enabled type and flushes it, 1
  enables it, anything else only asks. `SDL_TEXTEDITING`, `SDL_TEXTINPUT` and `SDL_SYSWMEVENT` start disabled. `0x7F00`
  with state 0 stops. Only the type's low 16 bits pick the state, as in SDL. Joystick and controller events of a
  disabled type are not made; `SDL_QUIT` and the 8 `SDL_CONTROLLERDEVICEADDED` events are made even then.
- `SDL_JoystickEventState(state)`: -1 returns 1 if any of `0x600` to `0x607` is enabled; anything else is passed to
  `SDL_EventState` for each and returned.

**Joysticks.** Always 8, whether pads are plugged in or not: 4 axes, 28 buttons, 0 hats, name `Switch Controller`,
instance id = index, attached while the pad is plugged in (053).
- Buttons 0 to 15: A, B, X, Y, left stick, right stick, L, R, ZL, ZR, +, -, left, up, right, down. 16 to 23: the left
  then the right stick pushed left, up, right, down. 24 to 27 (SL, SR) are never pressed.
- Axes 0 to 3: left x, left y, right x, right y, -32767 to 32767, down positive.
- `SDL_JoystickOpen(index)`: 0 to 7. Opening an open one returns the same handle and adds 1 to its count;
  `SDL_JoystickClose` takes 1 off and closes it at 0. NULL closes nothing. `SDL_JoystickGetAttached(NULL)` is 0.
- There are two states. Each **pad** has its last values: buttons and axes. They outlive a close and `SDL_Quit`;
  starting `JOYSTICK` reads the 8 pads' buttons again (not the axes). Each open **joystick** has its own: 28 button
  states and, for each axis, `value`, all 0 when opened. `SDL_JoystickGetButton` and `SDL_JoystickGetAxis`, and the
  controller getters through them, give the joystick's own, and 0 for a button or axis out of range.
- An update of a joystick reads the pad, then handles what differs from the pad's last values: axes 0 to 3, then buttons
  0 to 27. Then the pad's last values are the new ones. A pump and `SDL_JoystickUpdate` update every open joystick, the
  newest first. `SDL_JoystickOpen` updates only the joystick it has just opened, and nothing if it was open already.
- A button: if the joystick's own state is already the new one, nothing; otherwise it is stored, and
  `SDL_JOYBUTTONDOWN` or `UP` is made if its type is enabled. So a button held since before the open reads 0, and its
  release makes no event.
- An axis change to `v` follows SDL's start-up rule. For each axis of an open joystick:
  1. The first change sets `initial = value = v` and makes no event.
  2. The second change, if `initial` is -32767, -32768 or 32767 and `|v|` is at most 8190, is a first change again.
  3. If `v == value`, nothing.
  4. Until an event was sent: if `|v - value|` is at most 409, nothing (`value` stays); otherwise an event with
     `initial` comes first.
  5. `value = v`, and an `SDL_JOYAXISMOTION`.

  These states change even when the event type is disabled.

**Controllers.** SDL's mapping for this joystick goes by position:

| Controller | Joystick |
|---|---|
| A, B, X, Y | buttons 1, 0, 3, 2 (the Switch's B, A, Y, X) |
| back, start | 11 (-), 10 (+) |
| stick clicks, shoulders | 4 and 5, 6 and 7 |
| D-pad up, down, left, right | 13, 15, 12, 14 |
| axes 0 to 3 | the joystick's |
| triggers, axes 4 and 5 | buttons 8 (ZL) and 9 (ZR), as 0 or 32767 |

Guide and every other button or axis read 0.
- `SDL_IsGameController(index)` is 1 for 0 to 7 and 0 otherwise. Opening a controller opens its joystick (one count);
  opening it again adds 1 to the controller's count alone. The close that brings that to 0 closes the joystick once. An
  `SDL_JoystickClose` that would close a joystick an open controller holds stops. `SDL_GameControllerClose(NULL)` does
  nothing, and `SDL_GameControllerGetAttached(NULL)` is 0. `SDL_GameControllerFromInstanceID` is the open controller or
  NULL.
- While a controller is open, each joystick event made for it first queues the mapped controller event (button down, up,
  or axis motion, if that type is enabled), then itself. As in SDL, the joystick event was stamped first. Joystick
  buttons 16 to 27 have none. A joystick event that is not made, because its type is disabled or by the axis rule, makes
  no controller event either.
- The update inside `SDL_GameControllerOpen` comes before the controller counts as open.

**Host hooks.** Two more groups of 025's kind (038 added the third and 039 the fourth), declared in `guest.h`, each with its own define, so
that programs written before still link:

| Define | Hook | Default (the lanes) |
|---|---|---|
| `RT_SDL_HOST_PAD` | `int rt_sdl_host_pad(int index, rt_sdl_pad *pad)`: whether pad 0 to 7 is plugged in, its buttons 0 to 15 (bits) and four axes | no pads |
| `RT_SDL_HOST_CLOCK` | `uint64_t rt_sdl_host_ns(void)`: the clock in nanoseconds | a virtual clock from 0: a read returns it, then adds 1,000 ns |
| `RT_SDL_HOST_CLOCK` | `void rt_sdl_host_delay(uint32_t ms)`: `SDL_Delay` | adds `ms` milliseconds to the virtual clock |
| `RT_SDL_HOST_AUDIO` | `int rt_sdl_host_audio_open(void)`: opens the sound device, 48,000 Hz stereo; 1, or 0 when there is no sound | 1: a simulated device |
| `RT_SDL_HOST_AUDIO` | `uint32_t rt_sdl_host_audio_wanted(void)`: how many frames to write now; the runtime writes them all before it asks again | what keeps the simulated device 3,584 frames ahead |
| `RT_SDL_HOST_AUDIO` | `void rt_sdl_host_audio_write(const int16_t *lr, uint32_t frames)`: left, right, in the host's byte order, at most 256 frames a call | throws them away |
| `RT_SDL_HOST_AUDIO` | `void rt_sdl_host_audio_close(void)` | nothing |
| `RT_SDL_HOST_FILES` | `int rt_sdl_host_file(const char *path, uint8_t **data, uint32_t *size)`: the bytes of a file of `romfs:/` (039, "Host hook") | 0: no files |

- The runtime makes buttons 16 to 23 from the axes (at least 16384 from the centre: this project's choice), masks other
  bits, and limits axes to -32767.
- Each `SDL_RenderPresent` adds 16,666,667 ns to the virtual clock. So a loop that waits for `SDL_GetTicks` ends, and
  every lane sees the same times. With the defaults an `SDL_WaitEvent` that nothing ends never returns.
- `rt_nx_host_running` (025) is what makes `SDL_QUIT`.

**Deviations from SDL** that a program could see:
- No window events at `SDL_CreateWindow`, where SDL queues some (shown, focus gained). A program that waits for one waits
  forever. A change of the window's size does send its events (048).
- An unplugged pad reads as nothing pressed and sticks at 0, so releases arrive. SDL keeps the last state.
- `SDL_JoystickGetAttached` and `SDL_GameControllerGetAttached` are 0 for an open pad that was not plugged in at its last update
  (053). SDL's Switch driver always says 1, so a program could not see a pad that was pulled out. No event says it.
- A stop where SDL returns an error or goes on: an index out of range (NULL in SDL), a NULL or closed handle, a call
  without its subsystem, a joystick closed or ended under its controller (SDL then reads freed memory), the event types
  above, and an init with a flag that names no subsystem.
- Enabling `SDL_TEXTINPUT` with `SDL_EventState` changes nothing else. On a Switch it stops the joysticks' updates.
- Buttons 16 to 23 go down at this project's threshold, not at the Switch's.
- Bytes of an event that SDL leaves unset are 0.

**Not supported:** rumble, `SDL_AddTimer`, `SDL_JoystickGetHat`, mappings and
GUIDs, event filters and watches, `SDL_PeepEvents`. Touch, keyboard, mouse, text input, window and hot-plug events are
never made; SDL's Switch driver makes no hot-plug events either. SDL calls from two threads are not locked.

**Tests.** `tests/switch/sdlinput` is an SDL2 program written for this project that calls all 37 and prints each event
it polls, read through SDL's own headers. `tests/switch-host/xlat_sdlinput` and
`tests/switch-ps3-emulator/sdlinput_frames` run it for 120 frames with the pad script of
`tests/switch-host/xlat_sdlinput/input.h` and the virtual clock, and print the same lines, with the hashes at 034's
checkpoints. `tests/host/sdl_input_test.c` checks values worked out by hand from the rules above, and each stop, with
its message, in a child process; `tests/big-endian/sdl_input_test.c` includes it. `tests/host/sdl_padmap_test.c` checks
the PS3's pad conversion (see [sdlrender.md](sdlrender.md), "Pads and time").

## SDL2 audio (038)

Ticket 038 lets SDL2 programs play sound, from an audio callback or from `SDL_QueueAudio`. The wrappers are in the same
`translator/runtime/sdl.c`, and the rules of 034 to 037 stay. The behaviour was read from devkitPro's `libSDL2.a`
(2.28.5), whose Switch driver it follows. The 22 functions:
- devices: `SDL_GetNumAudioDrivers`, `SDL_GetAudioDriver`, `SDL_GetCurrentAudioDriver`, `SDL_GetNumAudioDevices`,
  `SDL_GetAudioDeviceName`;
- open and close: `SDL_OpenAudio`, `SDL_OpenAudioDevice`, `SDL_CloseAudio`, `SDL_CloseAudioDevice`;
- state: `SDL_GetAudioStatus`, `SDL_GetAudioDeviceStatus`, `SDL_PauseAudio`, `SDL_PauseAudioDevice`, `SDL_LockAudio`,
  `SDL_LockAudioDevice`, `SDL_UnlockAudio`, `SDL_UnlockAudioDevice`;
- the queue: `SDL_QueueAudio`, `SDL_GetQueuedAudioSize`, `SDL_ClearQueuedAudio`;
- mixing: `SDL_MixAudio`, `SDL_MixAudioFormat`.

**No second thread** (decision D25). The audio callback runs on the program's own thread, inside some SDL calls (the
service points below), not on a thread of its own. The runtime runs libnx programs on one thread, and this keeps every
lane's samples the same. SDL lets a callback run at any moment outside a lock, so a correct program cannot tell, with
these exceptions:
- a program that makes no serving call for more than about 75 ms hears its last 85 ms repeated on the PS3 until its next
  one (silence would need a second thread);
- one that waits for its callback without a serving call waits forever;
- one that guards data with a lock of its own, not SDL's, may hang if it makes a serving call while holding it.

**Errors.** Where a rule below says so, a call fails as SDL's does, with its return value: programs run without sound after
a failed open, and close twice. Unsupported requests stop with a message, as before. `SDL_GetError` stays empty.

**Subsystems.**
- `SDL_INIT_AUDIO` has a count, and implies `EVENTS` in init and quit; it holds no extra count of it. Starting it makes one
  `SDL_AUDIODEVICEADDED` (`0x1100`; `which`, at 8, and `iscapture`, one byte at 12, are 0) if that type is enabled. Ending
  it closes the open device.
- `SDL_INIT_HAPTIC` and `SDL_INIT_SENSOR` have counts and nothing behind them: the Switch library's drivers are empty. So
  `SDL_INIT_EVERYTHING` works. `SENSOR` does not imply `EVENTS`, but while it runs it holds one extra count of it, as
  `VIDEO` does.
- Start order: events, timer, video, audio, joystick, controller, haptic, sensor. Quit order: sensor, controller, joystick,
  haptic, audio, video, timer, events.

**Devices.** One driver, `switch`: `SDL_GetNumAudioDrivers` is 1, and `SDL_GetAudioDriver` of any index but 0 is NULL.
`SDL_GetCurrentAudioDriver` is NULL unless `AUDIO` runs. `SDL_GetNumAudioDevices(0)` is 1, of any other argument 0, and -1
unless `AUDIO` runs. `SDL_GetAudioDeviceName(0, 0)` is `System audio output device`; NULL for anything else, or unless
`AUDIO` runs.

**Opening.** `SDL_OpenAudio(desired, obtained)` makes device 1, `SDL_OpenAudioDevice(name, iscapture, desired, obtained,
allowed)` device 2; only one device of either kind can be open.
- `SDL_OpenAudio` starts `AUDIO` (count 1) if it is not running. It returns 0, or -1 if a device is open.
- `SDL_OpenAudioDevice` returns 2; or 0 if `AUDIO` is not running, `iscapture` is not 0, `name` is neither NULL nor the
  device's name, or a device is open.
- An `SDL_AudioSpec` is 32 little-endian bytes: freq 0, format 4, channels 6, silence 7, samples 8, size 12, callback 16,
  userdata 24. `desired` is copied to `obtained` first; then 0 means a default: freq 22050, format `AUDIO_S16LSB`, 2
  channels, samples the power of two at or above `freq / 1000 * 46`. `desired` is read whole before anything is written:
  both pointers may be the same.
- `obtained` is written once `AUDIO` runs, `iscapture` is 0 and, for `SDL_OpenAudio`, device 1 is closed. The copy with its
  defaults, `silence` and `size` stays there when the open then fails on the name, an open device or the host (over 8
  channels: without the samples default, `silence` and `size`). A failed `SDL_OpenAudio` with `obtained` NULL leaves
  `desired` alone.
- Over 8 channels fails (0 or -1); 3 to 8 stop, and so do a freq outside 4,000 to 192,000, samples over 32,768, and a
  format that is not one of SDL's ten. A stop comes before the name or an open device is looked at.
- The device itself is always `AUDIO_S16LSB`, at the program's freq and channels, with samples rounded up to a power of
  two. `obtained` shows the device's format only with `SDL_AUDIO_ALLOW_FORMAT_CHANGE` (2), and its samples only with
  `SDL_AUDIO_ALLOW_SAMPLES_CHANGE` (8). `SDL_OpenAudio` allows both when `obtained` is not NULL, none otherwise. What
  `obtained` says, or would say if it is NULL, is the callback's spec.
- `silence` is 0x80 for `AUDIO_U8`, `AUDIO_U16LSB` and `AUDIO_U16MSB`, else 0. `size` is bytes per sample * channels *
  samples. With `obtained` NULL, `SDL_OpenAudio` writes `silence` and `size` into `desired`; `SDL_OpenAudioDevice` writes
  nothing.
- If the host has no sound, the open fails like SDL's (0 or -1).
- A device starts paused. The buffer for the callback is one guest heap block of `size` bytes, which the program cannot
  free, given back at the close. A full guest heap stops the program.

**Making sound.** At each *service point* the runtime asks the host how many frames it wants, at 48,000 Hz stereo, and
writes exactly those. The service points: `SDL_RenderPresent` (at its end), each pump (`SDL_PumpEvents`, `SDL_PollEvent`
and both waits), `SDL_Delay`, `SDL_GetTicks`, `SDL_GetTicks64`, `SDL_GetPerformanceCounter`, `SDL_GetQueuedAudioSize`,
`SDL_GetAudioStatus`, `SDL_GetAudioDeviceStatus`, and an unlock that brings the count to 0. A call's result is taken after
its service. Nothing happens at one if no device is open, the device is locked, or a callback is running; with no device
open every one of these calls is exactly what it was.
- Frames come from blocks of the callback's `samples`. When the last block is used up, the next one is made:
  - paused: `silence` bytes;
  - a queue device (`callback` NULL): bytes from the queue, then `silence` bytes;
  - otherwise the buffer is filled with `silence` bytes and the callback is called: x0 `userdata`, x1 the buffer, w2 `size`.
    It is a nested run like `qsort`'s comparator (x30 `RT_RET_NESTED`, the caller's sp); every guest register is restored
    after.
- Each sample becomes a 16-bit one, as SDL's converters do: S16, itself; U8 and S8, `v * 32767 / 128` (toward 0) with v
  centred on 0; U16, `(v - 32768) * 32767 / 32768`, toward 0; F32, limited to -1..1, then `x * 32767.0f` as one float
  product, cut toward 0, NaN 0; S32, `(float)(v >> 8) * (1.0f / 8388607.0f)`, then as F32. Mono goes to both sides.
- Rate conversion is linear interpolation in integers: `a` starts as silence and `b` as the first frame. Each output is
  `a + (b - a) * r / 48000` (64-bit product, toward 0), with r starting at 0; then r grows by freq, and while r is at
  least 48000 it drops by 48000, `a` takes `b`, and `b` the next frame. So a block is made as soon as `b` needs it.
- `SDL_Delay(ms)` with a device open: pieces of at most 10 ms, each `rt_sdl_host_delay(piece)` and then a service (which
  does nothing while locked or in a callback); `ms` 0 is one piece of 0.

**State.** Calls with an id that is not the open device's do nothing: status 0 (`SDL_AUDIO_STOPPED`), queued size 0,
`SDL_QueueAudio` -1. `SDL_CloseAudio`, `SDL_PauseAudio`, `SDL_LockAudio`, `SDL_UnlockAudio` and `SDL_GetAudioStatus` are for
device 1.
- Status: 2 paused, 1 playing. Pause: any value but 0 pauses, from the next block on.
- Lock adds 1 to a count, unlock takes 1 off, not below 0. While it is over 0 no callback runs and the queue does not
  drain. Inside a callback both do nothing.
- Close, and ending `AUDIO`: the device takes no new block. In a loop: ask the host how many frames it wants; write exactly
  that many, from the frames of the last block still unused (through the converter, until it needs an input frame that does
  not exist), then zeros; `rt_sdl_host_delay(10)`. The loop ends 80 ms (8 pieces) after the first ask that wrote such a
  zero, so the host is still fed silence while it plays what it holds. Then the host's device closes. It also
  closes after 100 asks in a row that wanted nothing (1 s): the host's device has stopped. The lock count is
  ignored here. This replaces the real library's own wait of two blocks. What is left in the queue is not played.
- Inside a callback, a close of the open device, `SDL_Quit`, and an `SDL_QuitSubSystem` that ends `AUDIO` stop: SDL waits
  forever there.
- `SDL_QueueAudio(dev, data, len)`: -1 if the device has a callback; else 0 for a `len` of 0, without reading `data`; else
  copies `len` bytes and returns 0. `SDL_GetQueuedAudioSize` is the bytes not yet taken into a block, 0 for a callback
  device. `SDL_ClearQueuedAudio` empties the queue. The queue is host memory; if there is none left, the program stops.

**Mixing.** `SDL_MixAudioFormat(dst, src, format, len, volume)`: volume 0 does nothing. For each whole sample of `len`:
- U8: `s = (uint8_t)((src - 128) * volume / 128 + 128)`, `dst` = `dst + s - 128` limited to 0..255.
- S8, S16, S32: `src * volume / 128` cut to the sample's type (S32 in 64 bits, not cut), plus `dst`, limited to the type.
- U16: as S16 after taking 32768 off both, and back.
- F32: `(double)dst + (double)((src * (float)volume) * 0.0078125f)`, limited to plus and minus `FLT_MAX`, as a float. A
  result that is not a number is stored as `0x7fc00000`: its sign would differ between the lanes.
- `volume` is a signed 32-bit number, not limited. Division is toward 0; products wrap at 32 bits. Both byte orders of
  each format; any other format stops.
- `SDL_MixAudio` uses the format of device 1's callback spec, and does nothing if device 1 is not open.

**The simulated device** (`rt_sdl_sim_audio` in `guest.h`), the default of `RT_SDL_HOST_AUDIO`'s hooks (037's table,
"Host hooks"), plays 48,000 frames a second (`ns * 3 / 62500`) from what it holds, never below 0, and wants whole blocks of
256 until it holds 3,584. It reads the clock once in `open` and once in each `wanted`, never in `write` or `close`. On the
PS3 a real audio port is behind the hooks (see [sdlrender.md](sdlrender.md), "Sound").

**Deviations from SDL** that a program could see:
- D25's, above.
- The Switch keeps one block ahead of the callback, this runtime as many frames as the host wants (about 75 ms). So several
  callbacks can follow each other at once, and sound comes about 75 ms after it was made.
- The callback's buffer is silent at its start. SDL gives it with an old block in it.
- SDL's converters give -32768 or -32767 for a sample of exactly -1.0, depending on its place in the buffer; here it is
  always -32767. Rate conversion differs in quality from SDL's.
- A close waits until the host has played what it holds, at least 80 ms, not two blocks. The last input frame is not
  heard: the converter has no next one to go to.
- `SDL_Delay` with a device open lasts longer than asked by the time its services take: that time is not taken off the
  pieces.
- A stop where SDL goes on: 3 to 8 channels, a freq or a block size outside the limits, a full guest heap or no memory for
  the queue (errors in SDL), and a close inside the callback.

**Not supported:** `SDL_AudioCVT`, `SDL_AudioStream`, recording and
`SDL_DequeueAudio`, `SDL_GetAudioDeviceSpec`, `SDL_GetDefaultAudioInfo`, `SDL_AudioInit`, `SDL_AudioQuit`, `SDL_mixer`. Audio
calls from two threads are not locked.

**Tests.** `tests/switch/sdlaudio` is an SDL2 program written for this project that calls all 22 and plays three tones,
made in integers. `tests/switch-host/xlat_sdlaudio` and `tests/switch-ps3-emulator/sdlaudio_frames` run it for 120 frames
with `tests/switch-host/xlat_sdlaudio/audio.h`, a sound device with the simulated one's timing that hashes the samples:
both print the same lines, an `audio` line at each close, and the hashes at 034's checkpoints.
`tests/host/sdl_audio_test.c` checks values worked out by hand from the rules above, with a device of its own, and each
stop in a child process; `tests/host/sdl_input_test.c` checks the default device. `tests/host/sdl_audioblocks_test.c` checks
the PS3 port's block arithmetic with a simulated reader. `tests/big-endian` runs all three too.

## SDL2 files and images (039)

Ticket 039 lets SDL2 programs load their own pictures (BMP), sounds (WAV) and data files with SDL's functions, from the
program's `romfs:/`. The wrappers are in the same `translator/runtime/sdl.c`, two of them in `nx.c`, and the rules of 034 to
038 stay. The behaviour was read from devkitPro's `libSDL2.a` (2.28.5) and `libnx.a`. The 31 SDL functions:
- streams: `SDL_RWFromFile`, `SDL_RWFromMem`, `SDL_RWFromConstMem`, `SDL_RWsize`, `SDL_RWseek`, `SDL_RWtell`, `SDL_RWread`,
  `SDL_RWwrite`, `SDL_RWclose`;
- numbers: `SDL_ReadU8`, `SDL_ReadLE16`, `SDL_ReadLE32`, `SDL_ReadLE64`, `SDL_ReadBE16`, `SDL_ReadBE32`, `SDL_ReadBE64`;
- whole files: `SDL_LoadFile`, `SDL_LoadFile_RW`;
- memory: `SDL_malloc`, `SDL_calloc`, `SDL_realloc`, `SDL_free`;
- paths: `SDL_GetBasePath`, `SDL_GetPrefPath`;
- pictures: `SDL_LoadBMP_RW` (what the `SDL_LoadBMP` macro calls), `SDL_ConvertSurface`, `SDL_ConvertSurfaceFormat`,
  `SDL_GetRGB`, `SDL_GetRGBA`;
- sounds: `SDL_LoadWAV_RW` (what the `SDL_LoadWAV` macro calls), `SDL_FreeWAV`.

And 2 libnx functions, `romfsMountSelf` and `romfsUnmount`, which libnx's inline `romfsInit` and `romfsExit` call.

**A program's `romfs:/` is a folder named `romfs` next to the PS3 program** (decision D26), inside the package's `USRDIR`. On a
Switch the files are appended to the NRO; they are not in the ELF, so whoever builds the package supplies the folder. A
file is read whole into host memory when it is opened, so every seek and read after that is the same code on every lane.
The cost is memory: a file may have at most 64 MiB, and it is held until its stream is closed. While it is
read, up to one and a half times the block it ends in is needed.

**Errors.** A missing or damaged file is normal, so these calls fail as SDL's do (NULL, 0 or -1). `SDL_GetError` stays empty.
What SDL can do and this runtime cannot stops with a message.

**Paths, `SDL_RWFromFile(file, mode)`.**
- NULL if either is NULL or empty, or if the mode does not start with `r`, `w` or `a`.
- A path that starts with `romfs:`, while it is mounted. A mode that starts with `w` or `a`, or has a `+` anywhere, gives
  NULL: romfs is read-only. Other characters after the first are ignored, as newlib does: `rw` reads. After the first colon
  one `/` is skipped if there is one, and the rest is split at `/`:
  - an empty part gives NULL, so a doubled slash or one at the end does;
  - the last part is the file's name; `.` or `..` there gives NULL;
  - in the parts before it, `.` is dropped, and `..` drops the part before it, or nothing at the root.

  The host is asked for the parts joined with `/`. A folder or a missing file gives NULL. A joined path over 255 bytes
  stops. Letter case counts, on the Switch and on the PS3's disk. **Deviation:** a folder that is named and left again by
  `..` is not checked: `none/../a.bmp` opens.
- `romfs:` while it is not mounted gives NULL. Every other path names a file the program saves, in every mode: see "Files (041)"
  for the paths, the modes and when a file is saved. **Deviation:** a file the author ships beside the NRO or on the SD card is
  reported as missing. **Move such files into `romfs:/`.**
- `romfsMountSelf(name)`: `romfs` only, another name stops. It gives 0, and adds 1 to a count. `romfsUnmount("romfs")` gives
  `0x1359` (libnx's "not found") if the count is 0. Else it takes 1 off, gives 0, and `romfs:` is not mounted until the next
  `romfsMountSelf`, whatever the count. Another name gives `0x1359`. **Deviations:** open streams stay usable, a program with no
  files still gets 0, and there is no limit of 32 mounts.

**Streams.** A stream is a handle like 034's, of the kind `rwops`, with a 72-byte guest block: `type`, at 40, is 2 for a file, 4
for `SDL_RWFromMem` and 5 for `SDL_RWFromConstMem`; all else is 0. **Deviation:** its function pointers cannot be called. A
NULL, closed or wrong handle stops. `SDL_Quit` leaves streams alone.
- `SDL_RWFromMem(mem, size)` and `SDL_RWFromConstMem`: NULL if `mem` is NULL or `size` (an `int`) is 0 or less. The bytes
  stay the program's: reads see its later changes.
- `SDL_RWread(rw, ptr, size, n)`, in 64 bits: 0 if `size` or `n` is 0, or if `size * n` does not fit. It copies
  `min(size * n, bytes left)` bytes, moves on by as many, and returns the whole items among them.
- `SDL_RWwrite`: 0 for const memory and for a file open for reading only (also when `size` is 0, where SDL gives `n`:
  **deviation**). For memory: `n` items, or as many whole ones as fit; it copies them, moves on and returns the number. For a file
  open for writing (041): `n` items at the position, or at the end after `a`; or 0 when they do not fit in 64 MiB. A `size` of 0
  returns `n`.
- Nothing is read from a file open for writing only.
- `SDL_RWseek(rw, offset, whence)`: 0 from the start, 1 from the position, 2 from the end; another gives -1. In memory the
  position is limited to 0 and the size. In a file a position below 0 (or beyond 63 bits) gives -1 and moves nothing; one
  past the end is kept, and reads there give 0. It returns the position.
- `SDL_RWtell` is `SDL_RWseek(rw, 0, 1)`. `SDL_RWsize` is the size. `SDL_RWclose` ends the handle and returns 0, or -1
  when a file could not be saved (041).
- `SDL_ReadU8` to `SDL_ReadBE64` read their bytes at once; bytes that are missing count as 0. The result is zero-extended.

**Whole files.** `SDL_LoadFile_RW(src, datasize, freesrc)` gives NULL if `src` is NULL. Else it reads from the position to the end
into a block of the program's heap, puts a 0 byte after it, stores the length (a `size_t`) if `datasize` is not NULL, and
closes `src` if `freesrc` is not 0. `SDL_LoadFile(file, datasize)` opens with `rb` and closes. **A full heap stops, with the
number of bytes in the message** (deviation: SDL gives NULL): a game would silently lose its music. How large a file
can be on a PS3 is in "Memory on the PS3 (044)".

**Memory.** The four are 023's `malloc`, `calloc`, `realloc` and `free`, with SDL's sizes: `SDL_malloc(0)` asks for 1 byte,
`SDL_calloc` with either 0 for 1 by 1, `SDL_realloc(NULL, 0)` for 1. Blocks from any of these, `SDL_LoadFile` and
`SDL_LoadWAV_RW` may be freed by any of them, or by `free`. `SDL_FreeWAV` is `SDL_free`. `SDL_GetBasePath` and
`SDL_GetPrefPath` give NULL, as on a Switch.

**Two more surface formats,** made only by `SDL_LoadBMP_RW`: `SDL_CreateTexture` and `SDL_CreateRGBSurfaceWithFormat` still
stop for both.

| Format | Value | Bytes a pixel | Struct |
|---|---|---|---|
| `SDL_PIXELFORMAT_BGR24` | `0x17401803` | 3: B, G, R | bits 24, bytes 3, masks and shifts as XRGB8888, `Aloss` 8; one block for the format, as in 036 |
| `SDL_PIXELFORMAT_INDEX8` | `0x13000801` | 1: a palette index | bits 8, bytes 1, masks and shifts 0, losses 8; its own block for each surface, `refcount` 1 |

- `pitch` is `w * bytes` rounded up to 4. Everything 036 says about surfaces holds with this pitch.
- An `INDEX8` surface's format has a `palette` (offset 8), an `SDL_Palette` of 24 bytes: `ncolors` 0, `colors` 8, `version` 16
  (1), `refcount` 20 (1). `colors` is a block of 256 `SDL_Color`s (R, G, B, A bytes), all 255 at first. The runtime reads
  the palette from guest memory at each call, so what the program writes there counts. Every call that reads the colours
  stops if one below `ncolors` has an A other than 255 (`the palette's alpha`): SDL may make such colours transparent. The
  palette, its colours and the format block are the runtime's, freed with the surface. Every call on the surface stops if
  the program changed `palette` or `colors`, or set `ncolors` outside 1 to 256.
- A pixel whose index is at or above `ncolors` stops `SDL_UpperBlit`, `SDL_CreateTextureFromSurface` and the conversions; in a
  conversion, so does a colour key there.
- Neither format has alpha: pixels read as alpha 255, and the blend mode starts as `NONE`.
- `SDL_FillRect` writes the low 3 bytes, or the low byte, of the colour.
- `SDL_MapRGB` and `SDL_MapRGBA`: BGR24 as XRGB8888. INDEX8: the first entry with the smallest sum of squared differences in R,
  G, B and A, where every entry's A is 255.
- Colour key: BGR24 compares the pixel's 24 bits with the whole key; INDEX8 compares the index. `SDL_SetColorKey` with an
  INDEX8 key at or above `ncolors` returns -1 and changes nothing, whatever the flag.
- `SDL_UpperBlit`: both may be a source, for any destination but INDEX8. BGR24 may be a destination: its alpha reads as 255 and
  is not written. An INDEX8 destination stops.
- `SDL_CreateTextureFromSurface`: the texture is `XRGB8888`, or `ARGB8888` with a colour key; pixels that match the key (by
  index in INDEX8, by R, G and B in BGR24) get alpha 0 and keep their colour. The rest is as in 036.
- `SDL_GetRGB(pixel, format, &r, &g, &b)` and `SDL_GetRGBA`, for all six formats: the bytes at the shifts; alpha 255 without
  one. INDEX8: the entry, with alpha 255; 0, 0, 0 (and 0) for an index at or above `ncolors`.

**`SDL_ConvertSurface(src, format, flags)`** and **`SDL_ConvertSurfaceFormat(src, format, flags)`** make a new surface of the same
size in one of the four 32-bit formats; another stops. The flags are ignored. NULL for a NULL `src` or format.
- A format pointer, here and in `SDL_GetRGB` and `SDL_GetRGBA`, must be the `format` of a live surface or one of the shared
  blocks; an INDEX8 format whose surface was freed stops.
- Pixels are copied without mods, key or blending; without a source alpha it is 255; an X byte is 0. A locked source is
  accepted. The mods are copied. `userdata` is 0.
- With a key, to a format with alpha: matching pixels get alpha 0 and keep their colour, and the new surface has no key.
  Matching is by index for INDEX8, by R, G and B otherwise.
- With a key, to an X format: the new surface has a key, the converted colour.
- The blend mode is `BLEND` if the new format has alpha and either the source has it or there was a key; also if the alpha
  mod is not 255; else `NONE`.

**`SDL_LoadBMP_RW(src, freesrc)`.** The file starts at the stream's position. NULL for a NULL `src`, a file that does not start
with `BM`, a header that ends early, a header size below 40 other than 12, a width of 0 or less, or a height of 0.
- Header size 12: 16-bit width, height and bits. Else 32-bit width and height (below 0: rows from the top down), bits,
  compression and number of colours used. Rows otherwise go from the bottom up. The number of planes is ignored.
- Compression 0: 1, 2, 4 and 8 bits give INDEX8; 24 BGR24; 32 `ARGB8888`, and if every pixel's alpha is 0 all become 255;
  15 and 16 stop. Any other count gives NULL, whatever the compression.
- Compression 3 with 32 bits: the red, green and blue masks after a 40-byte header, or in a header of 52 or more, and alpha
  in one of 56 or more (else 0), must be one of the four 32-bit formats'; pixels are kept as they are. Any other mask or
  compression stops.
- Colours, for INDEX8, right after the header: B, G, R and one ignored byte (no such byte with header size 12). The number
  is the header's; 0 or over 256 is 256 (also for fewer bits, as SDL does). It becomes `ncolors`. Colours past the file's
  end stay 255.
- Pixels, at the offset the file header gives, in rows padded to 4 bytes; 1, 2 and 4 bits are taken from the top of each
  byte. A row that ends early gives NULL; for 1, 2 and 4 bits the last padding may be missing. An index at or above the
  number of colours gives NULL.
- The checks come in this order: `BM`, header size, a header that ends early, width and height (in 64 bits), then bits,
  compression and masks, then 036's limit of 16384 a side, then the rows. The first that fails decides, and the surface is
  only made after all of them: a damaged file never asks for memory. A picture that fits no heap block stops, as 036's
  surfaces do.
- For 8, 24 and 32 bits the padding bytes are copied into the surface's. On success the stream stays after the last row
  read, with its padding. On failure it goes back to where it was. In every case it is closed if `freesrc` is not 0.
- **Deviations:** NULL for a header that ends early even if the pixel offset points into it, and for 12-bit files; a 64-byte
  header with compression 3 stops.

**`SDL_LoadWAV_RW(src, freesrc, spec, audio_buf, audio_len)`** returns `spec`, or NULL. NULL without closing `src` if any pointer
is NULL. First `*audio_buf` is NULL and `*audio_len` 0.
- `RIFF`, a length, `WAVE`, then chunks; a chunk of odd length has a padding byte. Also a file that starts with `WAVE` and
  no `RIFF`: its first chunk is at byte 4 of the stream, right after those letters, even if the stream did not start at 0;
  its length is unknown. A RIFF length of 0 also means unknown.
- The RIFF end is `start + 8 + length`; unknown, `start + 8 + 0xffffffff`. Another chunk is read only while the end of the
  last one, padding byte included, is below it (the first is at `start + 12`). A chunk that starts below it is used even
  if it goes past it. The search also ends at the file's end, or once `fmt ` and `data` are found; it uses the first of
  each. `fmt ` after `data`, or a missing one, gives NULL. So does a 10,001st try.
- The checks come in this order: chunks, `fmt ` size, channels, rate, bits of 0, then the tag, then bits and block size. The
  first that fails decides; a stop is only reached when all before it pass. On NULL, `spec` is not written.
- `fmt `, at least 16 bytes: tag, channels (1 to 255), rate (1 to 2^31 - 1), byte rate (ignored), block size, bits. Tag
  0xFFFE (at least 40 bytes, extra size 22 or more) takes the tag from its GUID, `<tag> 0000 0010 8000 00AA00389B71`.
- Tag 1 with 8, 16, 24 or 32 bits, or tag 3 with 32. Tags 2, 6, 7 and 17 (ADPCM, A-law, mu-law) stop. Any other tag or
  bits gives NULL. A block size of 0 counts as 1. It must then be `channels * bits / 8`; another stops if it divides that,
  and gives NULL otherwise.
- The sound is the data chunk's bytes that are in the file, whole blocks only, in a block of the program's heap: 24 bits
  become 32, with 0 in the low byte. With no whole block it is NULL and 0, and the call still succeeds. The size asked for
  comes from the bytes in the file, never from a length it claims (**deviation:** SDL asks for the claimed length, and can
  fail). A full heap stops, as for `SDL_LoadFile`.
- `spec`, 32 bytes, all 0 but freq, format (`AUDIO_U8`, `AUDIO_S16LSB`, `AUDIO_S32LSB`, `AUDIO_F32LSB`), channels, silence (0x80
  for `AUDIO_U8`) and samples (4096). `size` stays 0, as in SDL.
- `src` is closed if `freesrc` is not 0. If not, it is left at the end the RIFF length gives, or after the data chunk if that is
  unknown; after a failure its position is not defined (**deviation**).

**Host hook** (`guest.h`), one define, `RT_SDL_HOST_FILES`: `int rt_sdl_host_file(const char *path, uint8_t **data, uint32_t
*size)`. `path` is the joined path, such as `img/a.bmp`. It returns 1, with a `malloc`ed block (never NULL) of `*size` bytes in
`*data`, which the runtime frees; 0 when there is no such file; or -1 when it is there but cannot be read, or is over
64 MiB: then the runtime stops, with the path in the message. The default returns 0. `apps/sdlrender/source/romfs.h` reads
a folder on the PS3 and in the lanes ([sdlrender.md](sdlrender.md), "Files").

**Not supported:** `chdir`; `SDL_AllocRW` and streams the
program makes itself, `SDL_RWFromFP`, the `SDL_Write*` helpers, `SDL_SaveBMP`; RLE and 16-bit BMP files; ADPCM, A-law and
mu-law WAV files; the palette functions; SDL_image, SDL_ttf and SDL_mixer.

**Tests.** `tests/switch/sdlfiles` is an SDL2 program written for this project that calls all 33; `assets.py` beside it makes its
files. `tests/switch-host/xlat_sdlfiles` and `tests/switch-ps3-emulator/sdlfiles_frames` run it for 120 frames and print the
same lines: each picture's size, format and hash, each sound's spec and hash, a text, what missing and damaged files give,
an `audio` line and the hashes at 034's checkpoints. `tests/host/sdl_files_test.c` checks values worked out by hand from the
rules above, on files it makes byte by byte, and each stop, with its message, in a child process;
`tests/big-endian/sdl_files_test.c` includes it. `tests/host/romfs_test.c` checks `romfs.h` on real files.

## Files (041)

Ticket 041 lets libnx programs save files and read them back after a restart: with newlib's `fopen` family, and with SDL's
streams (039). The wrappers and the layer under both are in `translator/runtime/files.c`, which `runtime.c` includes after
`libc.c`. The rules were read in the disassembly of devkitPro's newlib. The new names, for `--nx-map` only: `fopen`, `fclose`,
`fread`, `fgets`, `fgetc`, `getc`, `putc`, `fseek`, `ftell`, `rewind`, `remove` and `__getreent`. `fwrite`, `fputs`, `fputc`,
`fprintf` and `fflush` now take a file too. A glibc program (`--map`) that calls `fopen` still fails to translate.

**Where files go.** Everything a program saves is in one folder, the save folder: on the PS3 `save`, next to the program
(decision D28; [sdlrender.md](sdlrender.md), "Saved files"). Deleting the game from the XMB deletes it.

**Paths.**
- `name`, `/name`, `sdmc:/name` and `sdmc:name` are the same file. **Deviation:** a Switch program starts in the folder of its
  NRO; here the current folder counts as the SD card's root.
- `romfs:/` opens with `fopen` too, to read only, while it is mounted, by 039's rules.
- Any other name before a `:`, `SDMC:` included, gives NULL. So does a path that names no file: an empty one, one of slashes
  only, one whose last part is `.` or `..`.
- The rest is split at `/`. Empty parts are skipped (`dir//save.dat` works, and a slash at the end counts for nothing), `.` is
  dropped, and `..` drops the part before it and never leaves the save folder. **Deviation:** libnx hands the path to the
  system as it is.
- **Deviation:** letter case counts. On a Switch's SD card it does not.
- These stop with a message: a joined path over 255 bytes; a part over 248 bytes; a part that ends in `.ps3new` or `.ps3old`,
  the names the save folder uses while it saves.
- Folders are made when a file is saved. **Deviation:** on a Switch, `fopen` fails when the folder is missing. A path that is a
  folder on the disk, or goes through a file, fails at `fclose`, not at `fopen` (**deviation**).

**Modes.** The first letter is `r`, `w` or `a`; anything else gives NULL. After it, `+`, `b` and `x` may come in any place, and
other letters are ignored, so `rw` only reads.

| Mode | File there | No file | Reads | Writes | Starts at |
|---|---|---|---|---|---|
| `r` | opens | NULL | yes | no | 0 |
| `r+` | opens | NULL | yes | yes | 0 |
| `w`, `w+` | cut to nothing | made | `w+` only | yes | 0 |
| `a`, `a+` | opens | made | `a+` only | at the end, always | the end |
| `w` or `a` with `x` | NULL, and the file stays | made | with `+` | yes | 0 |

**A file is whole in host memory while it is open**, at most 64 MiB. Writes change that memory. The whole file is saved:
- at `fclose` and `fflush`, and `SDL_RWclose`; `fflush(NULL)` saves all;
- at the program's end: `exit`, or a return from `main`. Not after a stop with an error;
- only if it changed since it was last saved, or its open made or cut it.

So `fflush` after every line writes the whole file each time. An open file that cannot be read, or is over 64 MiB, stops.

**One file, open twice.** Several opens that only read are fine; each has its own position. Any other second open stops, with the
file's name. So does `remove` of an open file.

**End of file and errors.** newlib's `feof`, `ferror` and `clearerr` are inline: they read and write 16 bits at offset 16 of the
`FILE`, 0x20 for the end and 0x40 for an error. So a `FILE` is a block of 184 bytes in guest memory that holds only these flags,
little-endian. SDL's streams have none.
- A read that runs out of bytes sets the end's flag. While it is set, every read gives nothing, until a seek that works, a
  write, `rewind` or `clearerr`.
- A read of a file open for writing only, or a write to one open for reading only, sets the error flag and gives the error value.

**The calls.**
- `fread(p, size, n, f)`: the whole items read. The bytes of an item cut short are copied, and not counted. Reading exactly the
  last bytes does not set the end's flag.
- `fgets(s, n, f)`: at most `n - 1` bytes, up to and with a newline, then a 0. NULL at the end, and then `s` is not written. An
  `n` below 2 gives NULL and reads nothing.
- `fgetc` and `getc`: a byte, 0 to 255, or -1.
- `fseek(f, offset, whence)`: 0, or -1 when the place is before the start, or `whence` is not 0 to 2: then nothing moves. Past
  the end is fine: a read there finds the end, and a write fills the gap with zeros.
- `ftell`: the position. `rewind`: the start, without either flag.
- `fwrite`: `n`, or 0 when it fails. `fputs`: 0, or -1. On `stdout` it still gives 1, as 023 says. `fputc` and `putc`: the byte,
  or -1. `fprintf`: the length, or -1, also when
  the error flag was set before and the text is written.
- A write puts all its bytes, or none: a file never passes 64 MiB, and without host memory it does not grow. Then it gives the
  error value and the error flag.
- Nothing to write (`fputs("")`, `fwrite` of 0 items) is no error, also in a file open for reading only. An `fprintf` of nothing
  there gives -1.
- **Deviation:** a write right after a read lands at the position. newlib has its buffer in the way, and C asks for a seek there.
- `fclose`: 0, or -1 when the save failed; the file is closed all the same. `fclose(NULL)` gives 0.
- `fflush`: 0, or -1 when a save failed; the next `fflush` or `fclose` tries again.
- `remove`: 0, or -1 when there is no such file.
- `errno` is 2 (`ENOENT`) after an `fopen` to read finds no file (051). `SDL_RWFromFile` and the SDL calls that open a file through
  it set it too. Nothing else here does.

**A failed save is normal**: a full disk, a folder that cannot be written. The calls say so, the file is as it was, and the
program goes on. At the program's end nobody hears of it but the TTY.

**Streams.** `__getreent()` gives a block with `stdin`, `stdout` and `stderr` at 8, 16 and 24, as `<stdio.h>` reads them. `stdout` and
`stderr` print as 023's do; `fclose`, `fseek` and the reads stop on them. Using `stdin`, a closed `FILE`, NULL (but for `fclose` and
`fflush`) or any other pointer stops with 023's `recomp: unsupported stream`. The block of a closed `FILE` is only used again
after 64 more were closed, so that most uses of a closed one are found.

**SDL's streams** (039) use the same files: `SDL_RWFromFile` opens them in every mode, a file is one file whoever opens it, and
"SDL2 files and images (039)" has the rules of the calls.

**Byte order.** The bytes of a file are never swapped. The guest's `FILE` and its flags are little-endian.

**Host hooks** (`guest.h`), one define, `RT_HOST_SAVES`. `path` is the joined path.

| Hook | What it does |
|---|---|
| `int rt_host_save_load(const char *path, uint8_t **data, uint32_t *size)` | reads a file whole: 1, 0 when there is none, -1 when it cannot be read, as 039's `rt_sdl_host_file` |
| `int rt_host_save_store(const char *path, const uint8_t *data, uint32_t size)` | saves a whole file: 0; or -1, and the file is as it was |
| `int rt_host_save_remove(const char *path)` | deletes one: 0, or -1 when there is none or it could not |

The defaults keep the files in host memory **until the program ends**, so a program behaves the same in every lane without a disk.
`apps/nxhello` and `apps/breakout` use them: what a program saved there would be lost at the end. Theirs save nothing.
`apps/sdlrender` defines the hooks, for every program it builds, with `source/saves.h`.

**Not supported:** `mkdir`, `stat`, `chdir`, `opendir`, `rename`, `fscanf`, `fileno`, `ungetc`, `setvbuf`, `freopen`, `tmpfile` stop the
translation with their name. Two threads on files: libnx programs have no threads here.

**Tests.** `tests/host/files_test.c` checks these rules against values worked out by hand, each stop with its message in a child
process, and a host that cannot save; `tests/big-endian/files_test.c` includes it. `tests/host/saves_test.c` checks `saves.h` (see
[sdlrender.md](sdlrender.md)). `tests/switch/sdlsave` is a program written for this project that saves and finds five files, run by
`tests/switch-host/xlat_sdlsave` and `tests/switch-ps3-emulator/sdlsave_frames`. The switch-host test runs it twice on one folder.
`tests/switch-host/xlat_starfall_boss` does so with a game.

## The picture hook (042)

Many small games draw into a small texture, and then clear the screen and copy that texture to it, some times larger. The
software renderer writes every pixel of the screen for that, and the host sends them all to the RSX. A host that defines
`RT_SDL_HOST_PICTURE` gets such a frame as what it is, one colour and one small picture, and lets the RSX scale it:

```c
void rt_sdl_host_picture(const rt_sdl_picture *p);   /* guest.h: pixels, stride, width, height; x, y, w, h; background */
```

`SDL_RenderPresent` calls it **instead of** the framebuffer hook. The pixels are R, G, B, A bytes at an address that is a multiple of
16, and the stride is the width times 4 rounded up to a multiple of 64, which the RSX wants of a texture's rows. So one `memcpy` moves
them all, 8 bytes or more at a time: newlib's goes byte by byte when an address is not a multiple of 8. They are good until the hook
returns. Without the define nothing below happens. The hook changes no picture, no result of a call and no time.

**What is noted.** With the screen as the target, in a window of 1280x720 (048), `SDL_RenderClear` is not drawn but noted, and so is the first `SDL_RenderCopy`
after it, if all of this is true:
- the texture is plain: blend mode `NONE`, alpha and colour mods of 255, no X format (`sdl_plain`, the rule of 040's fast copy);
- the source is the whole texture, after clipping to it;
- the final box lies whole on the screen, inside the viewport and the clip rect. A logical size, a scale or a viewport can make such
  a box of any arguments, or spoil one, so only the box in screen pixels counts;
- the box is k times the texture's width and l times its height, k and l whole numbers from 2 to 16. At 1 there is nothing to
  scale, and the copy of the pixels would cost too much. Above 16 the centre of a screen pixel comes within 1/32 texel of a
  texel's edge, and how exactly the RSX samples there is not known.

The note is a copy: the clear's colour, the box and the pixels as they were at `SDL_RenderCopy`, at most 640x360. What the program does
later to the texture, the draw colour, the view or the target does not change it. When something else is drawn on the screen,
`sdl_settle` first draws the note into the screen's buffer, from the note alone, and everything goes on as without the hook.

| State | Clear | Copy that fits | Any other drawing on the screen | Present |
|---|---|---|---|---|
| nothing | clear noted | drawn | drawn | framebuffer hook |
| clear noted | clear noted, new colour | picture noted | the clear is drawn first; nothing | the clear is drawn; framebuffer hook; nothing |
| picture noted | clear noted | the picture is drawn first; nothing | the same | picture hook; picture kept |
| picture kept | clear noted | the picture is drawn first; nothing | the same | picture hook again; picture kept |

**What it costs others.** A program that clears, copies one scaled picture and then draws on top of it pays for one extra copy of that
picture a frame, the note, at most 0.9 MB. It gains nothing from the RSX's scaling, for the software renderer draws its frames.

"Kept" is the same note after a present: SDL's screen keeps its pixels, so a second present must show the same. Drawing with a texture as
the target changes nothing in the table. The end of the renderer frees the note and draws nothing.

**Tests.** `tests/host/picture_test.c`, also on a big-endian CPU, goes through every cell of the table, the factors 1, 2, 16 and 17, each
edge of the screen and the changes after the copy, against pictures it draws itself. Then two child processes play the same
random calls, one with noting turned off (`sdl_noting`, a static switch for this test), and every presented frame must be equal.
`tests/switch/sdlcolours` is a program that only clears and copies, with one more fill for 3 seconds of every 6: x86-64 draws all
of it in software (`tests/switch-host/xlat_sdlcolours`), the PS3's test build takes the hook, and the hashes are the same
(`tests/switch-ps3-emulator/sdlcolours_frames`). What the RSX makes of a picture only a screen shows ([sdlrender.md](sdlrender.md),
"The colour test program").

## SDL2 windows (048)

A window can have any size up to 1920x1080, change it, and go to fullscreen. All of this is what SDL 2.28.5's own code for the Switch
does: `libSDL2.a` ran under QEMU with the console's calls replaced, and 300 random runs of 60 calls each gave the same sizes, flags,
modes, views and events as the runtime, but for the deviations below. No Switch was used.

**The size.** `SDL_CreateWindow` takes the size asked for; a side below 1 becomes 1. The renderer's screen has that size, all zero bytes
at first. `SDL_SetWindowSize(window, w, h)` changes it: the screen starts again, all zero. A side below 1, or the size it has, changes
nothing. `SDL_GetWindowSize(window, &w, &h)` takes NULL for either. `SDL_GetRendererOutputSize` gives the window's size too.

**The display** has two modes, both 60 Hz and `SDL_PIXELFORMAT_RGBA8888`: 0 is 1920x1080, 1 is 1280x720.
- `SDL_GetNumDisplayModes(0)` gives 2. `SDL_GetDisplayMode(0, mode, &m)`, `SDL_GetDesktopDisplayMode(0, &m)` (always 1920x1080) and
  `SDL_GetCurrentDisplayMode(0, &m)` write an `SDL_DisplayMode`, 24 little-endian bytes, and give 0. A NULL `m` is left alone.
- The current mode is the desktop's, or that of the window in fullscreen.
- A display or a mode that does not exist gives -1. **Deviation:** `SDL_GetError` stays empty.
- Before `SDL_INIT_VIDEO` the four calls stop the program.

**Fullscreen.** `SDL_SetWindowFullscreen(window, flags)` gives 0.
- `SDL_WINDOW_FULLSCREEN_DESKTOP`: the window becomes 1920x1080.
- `SDL_WINDOW_FULLSCREEN`: it becomes the smallest mode that holds the size last asked for, so 640x480 gives 1280x720. A
  `SDL_SetWindowSize` in this state picks the mode again. In desktop fullscreen it changes nothing at once, but counts for the next mode.
- 0: the window keeps the size it has. A game that wants its old size back asks for it.
- A window made with a fullscreen flag has the mode's size from the start and keeps that mode for good, also after it left fullscreen and
  came back.
- A hidden window (`SDL_WINDOW_HIDDEN`) only gets the flag, no other size, unless it was made so.

**Flags.** `SDL_GetWindowFlags` gives OpenGL, input focus and mouse focus, always; shown or hidden; and what `SDL_CreateWindow` got of:
fullscreen, borderless, resizable, mouse and keyboard grabbed, high DPI, always on top, skip taskbar, utility, tooltip and popup menu.

**Events.** They have the window's id (1, 2 and so on; 1 again after `SDL_Quit`) and its new size.
- A change of size, and each step into or out of fullscreen, sends `SDL_WINDOWEVENT_SIZE_CHANGED`. It takes the place of one that still
  waits, so a program that resizes twice before it polls sees one.
- `SDL_WINDOWEVENT_RESIZED` comes after it, only when fullscreen changed the size. If one still waits at the next change, it goes first,
  with the new size.

**The view.** With the event, the viewport becomes the whole window, or the logical size is fitted again. The scale and the clip rect, in
pixels, stay. A target texture stays the target, and its own view starts again. With `SDL_WINDOWEVENT` disabled the view stays as it was, as
in SDL, whose renderer listens to the event.

**The window hook.** A window that is not 1280x720 needs a host that defines `RT_SDL_HOST_WINDOW`:

```c
void rt_sdl_host_window(const uint8_t *rgba, uint32_t stride, uint32_t w, uint32_t h);   /* guest.h */
```

`SDL_RenderPresent` calls it with the whole frame, rows of `w * 4` bytes, instead of the framebuffer hook. 1280x720 frames go where they
always went: the framebuffer hook, or 042's picture hook, which never gets anything of another size. Without the define a window of another
size stops the program, as before 048. How the PS3 shows such a frame is in [sdlrender.md](sdlrender.md), "How a frame reaches the screen".

**Deviations and limits:**
- More than 1920x1080 stops. SDL allows up to 16384 a side, but the PS3 has neither the memory nor the time.
- A second window stops; SDL gives NULL.
- `SDL_CreateWindow` with two or more of the utility, tooltip and popup menu flags makes a window; SDL gives NULL.
- In `SDL_WINDOW_FULLSCREEN`, a `SDL_SetWindowSize` over 1920x1080, which no mode holds, makes the window 1920x1080, with both events. SDL
  leaves the window's size as it is and sends `SIZE_CHANGED` alone.
- No events when a window is made, and no mouse motion after a change of fullscreen, which SDL sends.
- After it leaves fullscreen a Switch's window may show only a part of the picture, for its buffer keeps the old size; here the whole
  frame is always shown.
- `SDL_RenderSetLogicalSize` works its box out in integers (035), SDL in floats: a side can differ by one pixel.
  SDL also takes a shape very near the window's as equal to it, so the scale can differ in the third decimal: 0.880 there and 0.879 here
  for 2183x1228 in 1920x1080.

**Speed.** The software renderer writes every pixel, and 1920x1080 has 2.25 times as many as 1280x720. A game that takes desktop
fullscreen for granted may be too slow: its port can ask for 1280x720.

**Tests.** `tests/host/sdl_window_test.c`, also on a big-endian CPU: sizes, events, fullscreen, views, modes, ids, stops, and the box on the
screen. `tests/switch/sdlwindow` goes through six windows ([sdlrender.md](sdlrender.md), "The window test program"), in
`tests/switch-host/xlat_sdlwindow` and `tests/switch-ps3-emulator/sdlwindow_frames`, with the same expected file.

## Memory on the PS3 (044)

A PS3 program shares its memory between the arena (the heap and the image), the RSX's host buffer, and what the host keeps itself:
the picture, a second copy of each texture, open files, sound and thread stacks. The totals here are RPCS3's, without firmware: 209 MiB for a
program, its own code included. How much the system takes on a real PS3 is not measured.
- `engine/ps3/video.c` gives the RSX a host buffer of 1 MiB, which holds only the 512 KiB of commands: every surface, texture and vertex
  buffer is in the RSX's own memory. Until 044 it was 128 MiB, and a heap of 96 MiB did not fit beside it.
- The arena is one block, cleared at the start. When it does not fit, the program stops with `recomp: out of memory for guest memory`.
- `tests/ps3-emulator/heap_budget` takes the RSX's buffer, the arena with an 8 MiB image, 8 threads and 16 MiB of host blocks, and then reads a
  file of 24 MiB. The least free memory on the way is 33 MiB in RPCS3, while the file's
  block grows from 16 to 32 MiB.
- **Files.** A file is read into a host block that doubles, so while it moves the old and the new one are both there; then `SDL_LoadFile` puts
  a copy into the guest heap. Files up to 24 MiB have room to spare. From 32 MiB on nearly all the memory is in use (3.3 MiB free in
  RPCS3), and a file of 64 MiB, the limit elsewhere, does not load on a PS3.
- **A window of 1920x1080** (048) takes 4.4 MiB more than one of 1280x720. So a file of 32 MiB does not load beside it; one of 24 MiB does.
  A new size frees the old screen before it takes the new one.

## System calls

`SVC #0` at address `addr` calls `rt_syscall(cpu, addr)`. The number is in `x8`:

| Number | Call | Behaviour |
|---|---|---|
| 64 | `write(fd, buf, count)` | fd 1 and 2 only. The bytes come from `rt_ptr(buf, count)` and are written with `write(2)` in a loop until done. Bytes written to fd 1 also go to `rt_out_hook` when it is set (025). The guest gets `count`. If a write returns an error or 0, the guest gets -5 (`EIO`). Any other fd gives -9 (`EBADF`). The numbers are Linux's, written as constants. |
| 93, 94 | `exit`, `exit_group` | `fflush`, then `exit(x0 & 0xff)` |
| other | - | `recomp: unsupported system call <n> at 0x<addr>` on stderr, exit 3 |

## Tests

- `tests/translator/src/*.S` are ARM64 programs written for this project in GNU as syntax, with no C library. They
  print using only integer instructions and `SVC`, with the macros in `tests/translator/print.inc`. Each macro loads
  its arguments and `BL`s to one shared routine per kind; the macro `PRINT_ROUTINES` places the routines once, in
  `.text` subsection 1, after the program's own code:
  - `PRINT_STR` calls `print_write`; `PRINT_HEX` calls `print_hex`, which writes the 16 hex digits of x9, one
    `write` per digit, finding each in `"0123456789abcdef"` in `.rodata` (address from `ADRP` + `ADD`).
  - `CHECKF` first saves `NZCV` into x12 with `CSET`/`CINC`, so it must come straight after the instruction under
    test. Then it prints a label, the value and the flags (`print_hexf`).
  - The macros use x0-x2, x8-x12 and x30 (the link register), and `PRINT_HEX`/`CHECKF` change the flags; the
    routines use no stack. Tested values live in x13-x28. A function that prints must save x30 first.
  - `arith`: add, sub, adc, sbc and their flag-setting forms on edge values; immediate, shifted and extended forms;
    W and X; the SP forms. NOPs before its PC-relative tests keep the addresses it prints as they were in 020.
  - `logic`: logical immediates, shifted-register logic, move wide, bitfield aliases, `EXTR`, variable shifts by 0,
    1, 31, 32, 63 and 64, and `CLZ`, `CLS`, `RBIT` and the `REV`s.
  - `muldiv`: the multiplies and divides, including division by zero and `MIN / -1`.
  - `branch`: all 16 conditions under all 16 NZCV patterns and after real comparisons; `CBZ`/`CBNZ`; `TBZ`/`TBNZ` on
    bits 0, 31, 32 and 63; the conditional selects; `CCMP`/`CCMN` both ways.
  - `loops`: Collatz step counts for 1 to 30, the GCD of 10 pairs by subtraction, and a wrapping 32-bit counter.
  - `memory`: every load and store name, width and form above, on a `.data` buffer and on the stack, with bytes
    chosen so sign and zero extension show; writeback values (as offsets); each register-offset extend with and
    without scaling, negative 32-bit indexes and a wrapping 64-bit one; unaligned accesses; stores read back with
    other sizes (the little-endian layout, which matters on the big-endian lane); pairs with SP as the base;
    literals; `LDAR`/`STLR`; `PRFM` in each form, including at an address outside memory.
  - `calls`: nested `BL`/`RET` with frame records, recursion, `BLR` through a table of function addresses in
    `.data`, a `BR` tail call, `RET` through x9, `BLR x30`, a hand-written jump table (`ADR`, `LDRB`, `ADD ... LSL
    #2`, `BR`) and a computed return.
  - `fp`: every scalar FP instruction in both sizes, in loops over operand tables in `.rodata`: zeros of both
    signs, infinities, the largest and smallest normals, the smallest subnormal, quiet and signalling NaNs with
    payloads (alone and in pairs), halfway cases for each rounding (0.5, 1.5, 2.5, -2.5, -0.4), the boundaries of
    every conversion (2^31, 2^32, 2^63, 2^64, -1, NaN), fixed-point scales 1, 16, 32 and 64, integers that would round
    twice through double precision, and fused multiply-adds that cancel or underflow. It prints each result's 64 bits
    (so the zeroed upper half of an S result shows), the general register a conversion writes, or NZCV.
  - `simd`: every vector list entry on three operand sets whose lanes all differ (and with the destination equal to
    a source), `MOVI` with each shift; the FP and SIMD loads and stores in every form, on a `.data` buffer, the stack
    and with writeback where Rt has Rn's number (`ldr q3, [x3], #16`).
  - `simd2` (030): the four "SIMD forms (030)": `INS` into every `.S` index from W registers whose upper halves
    hold other bits (all ones, sign bit, one, WZR, into v31), two inserts into one register; `UMOV` of both halves,
    from high registers and to XZR; `ZIP1` on four operand pairs (and reversed, with the destination equal to either
    source or both sources the same); `LD1` into every lane from aligned and unaligned addresses, two lanes of one
    register, and with SP as the base (no writeback). The old destination's elements all differ, so a lost element
    shows.
  - `simd3` (040): the forms of "SIMD forms (040)", each with a destination that was all ones: the conversions on zeros
    of both signs, infinities, NaNs, halves, values at and past each integer limit, and integers that round to even, up
    and down in both signs; every shift from 1 to 32, `.2S` and `.4S`, also in place.
  - `simd4` (051): the forms of "SIMD forms (051)", each with its result in a register of its own, in its first source, in its
    second, and with one register for all three. No byte of an old result is 0.
  - `err_syscall`, `err_insn`, `err_dispatch`, `err_addr`, `err_edge` and `err_vec`: a `read` system call; a
    half-precision `FADD`; a `BR` to a code address + 2; a load from 0x10; an 8-byte load at the stack top minus 4
    (SP at entry is the top of the arena); a four-register `TBX`, which is not on the vector list. Each must stop
    with its message (`unsupported system call`, `unsupported instruction`, `no code at`, `bad guest address`) and
    exit 3.
- `tests/translator/csrc/*.c` are C programs written for this project, built as in "Input". `tiny.c` and `tiny.h`
  give `_start` (top-level `asm`: clear x29 and x30, call `main`, exit with its result), `write` and `exit` through
  inline `SVC`, `print_str`, `print_u64` and `print_hex` buffering one line per `write`, and the memory functions.
  None prints an address or anything derived from the initial SP.
  - `cfuncs`: recursion (Fibonacci, Ackermann), an insertion sort and a quicksort taking a comparator function
    pointer, an array of function pointers, a struct passed and returned by value, and 32- and 64-bit mixed
    arithmetic.
  - `cswitch`: a bytecode interpreter in a `noinline` function whose 20-case dense `switch` GCC compiles to a jump
    table (`ADR`, `LDRB`, `ADD ... SXTB #2`, `BR`), and a dense `switch` returning strings.
  - `cmem`: a byte-wise CRC-32, string reversal and comparison, a struct array sorted by key, a linked list in a
    static pool, and `memset`/`memcpy`/`memmove` with overlaps.
  - `cfloat` (`-O2`, FP flags): float and double arithmetic, conversions both ways, compares, `__builtin_sqrt`,
    `__builtin_fabs`, `__builtin_fma`, `__builtin_fmin`, `__builtin_floor` and the other rounding functions on a
    table of special values read through `noinline` functions (so nothing is folded), and a small physics loop
    (particles under gravity bouncing off a floor). It prints bits in hex. Its initialisation runs in a `noinline`
    function so GCC's `-O2` vectoriser leaves it scalar.
  - `cvec` (`-O3`, FP flags): `noinline` loops over 64-element arrays that GCC vectorises: 32-bit add,
    multiply-subtract, shift-xor, compare-select and bit operations, 8-bit add and unsigned maximum, float `k*a+b`
    and multiply, a 32-bit sum reduction, a struct copy and zeroing. The inputs come from a seeded generator in a
    `noinline` function.
- Together the seventeen programs (the C library ones counted with `--stats --map`) use every instruction above in
  each width and form it has (loads and stores in each addressing form). `--stats` reports `unsupported: 0` for each.
  The ticket's `checks.sh` holds the required list.
- `bash tests/translator/regenerate.sh` must run in the lanes container, because it needs the cross tools. It builds
  each program in a temporary folder and runs it under `qemu-aarch64`, which must exit 0. Then it writes:
  - `tests/translator/expected/<name>.txt`, the original's output;
  - `tests/translator/generated/<name>.c`;
  - the lane tests `tests/{host,big-endian}/xlat_<name>/main.c`, each two `#include` lines: the runtime and the
    generated file;
  - `xlat_<name>.expected`.

  The `.elf`, `.o` and `.map` files are never kept.
- `tests/translator/libsrc/*.c` are the C library programs of ticket 023, written for this project and built as in
  "C library". They print no heap or stack address, and their values come through `volatile` objects and `noinline`
  functions, so GCC folds no call away.
  - `clib`: `printf` with every supported conversion, flag, width and precision (with `*`), every length, 64-bit
    extremes, `double` values with many digits, both zeros, infinities and NaNs, eleven integer and eleven `double`
    arguments and a mix of twenty (so some come from the stack), `%p` of NULL and of static data; `snprintf`
    truncation, size 0 and size 1, `sprintf`, `puts`, `putchar` (through `printf("%c")`), `fputs`, `fputc`,
    `fwrite` (through `fputs` of a constant), `fprintf` and `fflush` on `stdout`.
  - `cheap`: a 1,000-node linked list, an array grown to 5,000 elements by `realloc`, a hash table with `calloc`'d
    buckets, blocks of many sizes freed and allocated again, `calloc` over a dirty freed block, `malloc(0)`,
    `free(NULL)`, `realloc(NULL, n)`, `realloc(p, 0)`, and requests above `PTRDIFF_MAX` (NULL and `ENOMEM`). It
    prints checksums.
  - `cheapbig` (044): blocks as large as pictures and music, loaded and freed in turn, and a random mix with 10 MiB of blocks there.
  - `cstr`: every string and memory function with edge cases (empty strings, not found, overlapping `memmove` both
    ways, `strncpy` padding, zero sizes), `atoi`, `strtol` and `strtoul` with bases, signs, `endptr`, overflow and bad
    bases, `qsort` of ints, of 8-byte records with equal keys, of 48-byte records (glibc sorts those indirectly) and of
    strings with a comparator that calls `strcmp`, printing the order and the number of comparator calls; `strlen`,
    `strcmp` and `free` through function pointers; `exit(0)` from a nested function.
  - `cexit` (checks only): stdout, `fflush`, two lines on `stderr` (one through `fwrite`), `exit(3)` from a nested
    function; its stdout, stderr and status must match `qemu-aarch64`'s. `err_lib` calls `fopen` (translation stops
    with exit 2), `err_fmt` prints with `%a` and `err_free` frees a pointer into a block (both stop with exit 3).
  - Together the three lane programs call every name on the wrapper list before `rand` and the thread wrappers.
  - `cthreads` (ticket 031; built as `cthreads` with exclusives and `cthreads_lse` with `-march=armv8.1-a`, see
    "Threads (031)"): 4 threads × 100,000 atomic increments of 64- and 16-bit counters, a 32-bit compare-and-swap
    loop and an 8-bit one, exchange, OR, AND NOT and XOR; a sum under a mutex with heap blocks in each thread; a
    producer and consumer with two condition variables; a semaphore hand-off; `pthread_once`; recursive mutexes made
    by `pthread_mutexattr_settype` and by `PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP`; a key with a destructor;
    `.tdata` and `.tbss` `__thread` variables read and then written by each thread; per-thread errno (a failed
    `malloc` and the thread's own value); `pthread_self`; `pthread_exit`; thread results; a spin-wait on
    `volatile` flags with fences; and a store-buffering count (round 2 of 031). It prints only totals after the joins and per-thread checks, so `qemu-aarch64`'s
    output is the expected output on every lane, whatever the scheduling. Its lane tests define `RT_THREADS`.
  - `cfbench` (ticket 032): the floating-point benchmark, a particle simulation in `float` with a `double`
    accumulator (see "Floating-point speed (032)"). It needs no `volatile`: its loops are long and its results are
    printed. `regenerate.sh` also writes `generated/cfbench_count.c` with `--count`, which
    `tests/host/xlat_cfbench_count` includes; that test's `main.c` and expected file (the program's output, then the
    counts by object and by helper) are written by hand, since the counts are not QEMU's output.
- `tests/{host,big-endian}/libm_test.c` (ticket 040): `rand`, `sin`, `sinf` and `cosf`; see "Sine and cosine (040)".
- `tests/{host,big-endian}/nx_libc_test.c`, `tests/switch-host/xlat_maths` and `tests/switch-ps3-emulator/maths_frames` (ticket 051): see
  "Maths and C calls (051)".
- `tests/{host,big-endian}/files_test.c` and `tests/host/saves_test.c` (ticket 041): see "Files (041)".
- `tests/{host,big-endian}/heap_test.c` (ticket 044): random `malloc`, `calloc`, `realloc` and `free` against a model, with walks over the whole
  heap that read the headers' bytes one by one; exact fits; how many headers a search reads; the lock, counted; and what stops.
  `tests/ps3-emulator/heap_budget` (044): see "Memory on the PS3 (044)".
- `tests/host/xlat_refused` (ticket 051) changes each fixed bit of each form of "SIMD forms (051)", one at a time, and prints which of these
  neighbours the translator takes; it must refuse the others. The ones it takes were compared with objdump. It needs no cross tools.
- `tests/host/xlat_entry` (ticket 028) checks the entry points with a program `gen.py` writes in Python; see "Entry
  points (028)". It is not made by `regenerate.sh` and needs no cross tools.
- The host and big-endian lanes build and run the `xlat_*` tests, so the translation runs on a little-endian and a
  big-endian 64-bit CPU. Each generated file also compiles with `ppu-gcc`. Running on the PS3 starts at ticket 025.
- `python3 tests/translator/fpgen.py <seed> <out.S>` writes a random differential test: for every scalar FP
  instruction kind in both sizes and every vector list entry, 20 cases whose operands come half from special values
  and half from random bits (a quarter of the fused cases nearly cancel), loaded from a table into q0 to q3. 051's forms
  also run with the result in each source register. It
  prints every result (both halves of a V register) and every NZCV, over 5,000 lines. The ticket's checks run seeds 1
  and 2 under `qemu-aarch64`, translated on the host and translated on the big-endian lane, and require the same
  output. Its generated C is not committed.
- The ticket's checks also feed 20,000 seeded random words (half of them in the supported classes, the load/store,
  branch-register, FP and SIMD classes included) through `--raw`. The translator must not fail, and the C must compile with
  `-Werror`.

## Limits

- **Code pointers in literal pools (028):** the entry analysis scans non-executable data and `ADR`/`ADRP`+`ADD`,
  not `LDR (literal)` pools in `.text`; a program that loads a non-symbol code address with `ldr xN, =label` and
  jumps to it stops with `no code at 0x...` instead of running.

- Floating point only in single and double precision with FPCR = 0 and no exception flags; vectors only on the
  list (see "Floating point and vectors"). No signals, no memory permissions and no self-modifying code. Threads,
  atomics and TLS only as "Threads (031)" says, with its limits.
- C library programs (see "C library"): static, glibc, only the functions on the wrapper list, only `stdout` and
  `stderr` (libnx programs have files, see "Files (041)"); no `vprintf` or other `va_list` functions, `scanf`, locale, signals, constructors or `atexit`. 128-bit floating point is done by `libgcc` functions, which are library calls not on the list.
  `qsort` needs a heap block as big as the array. The heap is 96 MiB and its addresses are not glibc's. Matching the
  PS3's newlib `printf` output (`%g`, NaN spelling) is ticket 025's to check.
- Before ticket 028 every word was a `switch` case and a label, so GCC could not keep values in registers across
  instructions. Since 028 only entry points are (see "Entry points (028)"); a function holding a `BR` still has a
  case at every word, and its registers stay in memory across its instructions. The compile time of one function grows faster than linearly with its number of cases (measured for 021's plan review:
  20,000 words in one function took about 57 s with host `gcc -O2`, and 200,000 did not finish). Chunks of at most
  1,024 words keep the total roughly linear in the program size; ticket 021's implementation report
  (`.pipeline/021-memory-and-calls/02-impl-report.md`) records the size and compile time of each generated test with
  host `gcc`, `powerpc64-linux-gnu-gcc` and `ppu-gcc`. 023's C library programs translate only their own code (about
  0.45 MB of C each, mostly data) and compile in about 1 s with host `gcc`, 2 s with `powerpc64-linux-gnu-gcc` and
  6 s with `ppu-gcc` (023's implementation report).
- Every transfer out of a chunk (each call and return) costs a binary search and an indirect call, but for direct calls to
  maths functions (051).
- The arena holds only what the segments say: bytes between segments, or after a segment's end in the same 4 KiB
  page, read as zeros. Linux maps whole pages from the file, so there a program reading past a segment's end sees
  the file's next bytes (or faults where nothing is mapped). Compiled code does not do this.
- The 192 MiB arena limit is close to all a PS3 program can allocate (see "Memory on the PS3 (044)"), so on the PS3 a
  large arena fails first in `calloc`, with `recomp: out of memory for guest memory`.
- The pointer-authentication hints (`XPACLRI`, `PACIA1716`, `PACIB1716`, `AUTIA1716`, `AUTIB1716` and the `Z` and
  `SP` forms such as `PACIASP` and `AUTIASP`) are unsupported: under `qemu-aarch64`'s default CPU they change x17 or
  x30, or kill the program on a bad pointer, so a no-op would be silently wrong. Other hints, `BTI` included, run as
  no-ops. The cross GCC here does not turn on branch protection by default.
- `LDAR` and `STLR` work at any alignment in a program without threads, as every access does. On hardware without
  FEAT_LSE2 an unaligned one faults, so a program that relies on that fault behaves differently. In a threaded
  program they, like every atomic, must be naturally aligned (see "Threads (031)").
- `SMULH` and `UMULH` with an `Ra` field other than 31 (a should-be-one field) are unsupported.
- `write` cuts the fd to 32 bits as Linux does. Its errors are simplified: a failing host write gives the guest -5
  (`EIO`), and a zero-length write returns 0 before the fd is checked; Linux would give -9 (`EBADF`) in both cases.
- Between chunks the registers and flags live in the `guest_cpu` struct; every branch to another chunk is a round
  trip through `rt_run`. Beyond 028's locals, entry points and flag liveness there is no optimisation of the
  generated C beyond GCC's own, and no interpreter fallback.
- Speed was recorded in ticket 020's and 021's implementation reports (`.pipeline/<ticket>/02-impl-report.md`), not
  checked.
