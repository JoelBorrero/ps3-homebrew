---
status: draft
ticket: 021
base_sha: cdb3732
lanes: host, big-endian
round: 1
---
# 021: Memory and calls

## Goal
The translator handles guest memory and control flow between functions: loads and stores of every size, the stack,
calls and returns, function pointers and jump tables. Indirect branches go through a table from guest address to
translated code, and an address with no entry stops with an error. For the first time the test programs include C
compiled by GCC for ARM64, so the translator meets real compiler output. As in 020, every result is compared with the
original under `qemu-aarch64`, in the host and big-endian lanes.

## Found while planning (verified in this session)
- 020's runtime keeps one block per segment plus a 64 KiB stack and searches them on every `rt_ptr`; its Limits and
  `backlog.md` ask 021 for one arena with a single bound check and a larger stack.
- 020's generated C is one `goto` function; labels exist only for direct branch targets and the entry.
- `tests/translator/src/err_insn.S` uses an `LDR` as its unsupported instruction, which this ticket makes supported.
- The lanes container's `aarch64-linux-gnu-gcc` 13.3.0 accepts `-mgeneral-regs-only` (no FP or SIMD registers, so
  022's instructions stay out of compiled tests), `-ffreestanding`, `-fno-stack-protector` and
  `-mbranch-protection=none`.

## Decisions (planner)
1. **One guest arena.** `rt_init` allocates one block from the lowest segment's start (rounded down to 4 KiB) to the
   stack top, copies each segment's file bytes and zero-fills the rest. The stack is 1 MiB, its base the highest
   segment end rounded up to 64 KiB plus a 64 KiB unmapped-in-spirit gap that is still inside the arena (it only
   keeps the stack away from `.bss`). A span above 256 MiB is an error at start (`recomp: guest memory span too
   large`, exit 3). Overlapping segments: later bytes overwrite earlier ones, as a loader would. `rt_ptr(addr, len)`
   is one base-and-bound check. No permissions: stores into code or read-only data succeed in guest memory but never
   change the translated code (no self-modifying code; documented).
2. **Loads and stores** (integer registers only; FP and SIMD forms are 022 and stay unsupported):
   - `LDR`/`STR` W and X, `LDRB`/`STRB`, `LDRH`/`STRH`, `LDRSB`/`LDRSH` (to W and X), `LDRSW`: unsigned scaled
     offset (`uoff`), pre-index (`pre`), post-index (`post`), register offset with `LSL`/`UXTW`/`SXTW`/`SXTX` and
     optional scale (`reg`), unscaled `LDUR`-family (`unsc`, reported under the `LDR`-family name), and literal
     (`lit`: `LDR` W/X and `LDRSW`).
   - `LDP`/`STP` W and X and `LDPSW`: signed offset (`off`), pre- and post-index.
   - `LDAR`/`STLR` (W, X, `B`, `H` variants) as plain loads and stores (one thread); `PRFM` (all forms) as a no-op.
   - Exclusives, atomics (`LDXR`, `STXR`, `CAS`, `LDADD` ...), unprivileged (`LDTR`) and non-temporal (`LDNP`) forms,
     and every encoding the architecture calls unpredictable (writeback with `Rn == Rt` on loads or `Rn == Rt`/`Rt2`
     on stores with writeback, `LDP` with `Rt == Rt2`) are unsupported (stop with exit 3).
   - Register 31: as base `Rn` it is SP; as `Rt`/`Rt2` it is ZR (stores write 0, loads are dropped); as `Rm` in the
     register-offset form it is ZR. Added to `docs/translator.md`'s table.
   - Accesses go through `static inline` helpers in `guest.h` (`g_ld8/16/32/64`, `g_st8/16/32/64`) that bound-check
     with `rt_ptr` and copy with `memcpy`; on a big-endian host (`__BYTE_ORDER__ == __ORDER_BIG_ENDIAN__`) the value
     is byte-swapped with `__builtin_bswap16/32/64`, so guest memory stays little-endian everywhere. Unaligned
     addresses are allowed (Linux user mode allows them on normal memory). SP alignment is not checked (documented).
   - A bad address stops with `recomp: bad guest address 0x<addr> at 0x<pc>` and exit 3, the access's instruction
     address included (helpers take it as a constant argument).
3. **Calls and indirect branches.** `BL` sets x30 to its address + 4 and jumps like `B`. `BLR`, `BR` and `RET`
   (any register; `BLR` reads its register before writing x30) set `cpu->pc` to the register and `goto dispatch`.
   `dispatch` is a `switch` on the guest address with one `case` per aligned word of the decoded code sections, each
   `goto L_<addr>`: the table from guest address to translated code. GCC compiles a dense switch to a jump table. A
   value with no case (outside the code, or unaligned) calls `rt_stop_dispatch(addr)`: `recomp: no code at 0x<addr>`,
   exit 3. Every word being a target keeps jump tables and computed returns correct without analysing them; the cost
   (no optimisation across instructions) is measured in decision 8. The entry also goes through `dispatch`. Calls do
   not use C recursion, so guest call depth is limited only by the guest stack. `BLRAA`, `RETAA` and the other
   pointer-authenticated branches are unsupported.
4. **Test programs in assembly** (`tests/translator/src/`, written for this project, printing with `print.inc`):
   - `memory.S`: every load and store name, form and width of decision 2, on a `.data` buffer and on the stack, with
     values chosen so sign and zero extension show; writeback values printed; register offsets with each extend and
     scale; unaligned loads and stores; stores of one size read back with another (proves little-endian layout on the
     big-endian lane); `LDP`/`STP` on the stack with SP as base; literal loads; `LDAR`/`STLR`; `PRFM`.
   - `calls.S`: nested `BL`/`RET` with frame records (`STP x29, x30, [sp, #-16]!`), a recursive function, `BLR`
     through a table of function addresses in `.data`, a `BR` tail call, `RET x<n>` with a register other than x30,
     and a hand-written jump table (`ADR`, `LDRB`, `ADD ... LSL #2`, `BR`).
5. **Test programs in C** (`tests/translator/csrc/`, written for this project), built with
   `aarch64-linux-gnu-gcc -std=c11 -O2 -ffreestanding -nostdlib -static -no-pie -fno-stack-protector
   -mgeneral-regs-only -mbranch-protection=none -fno-pic -Wl,--build-id=none` with `tests/translator/csrc/tiny.c`
   (`_start` in top-level `asm`: clear x29, call `main`, `exit` with its result; `write` and `exit` through inline
   `svc`; `print_str`, `print_u64`, `print_hex` buffering one line per `write`; `memcpy`, `memmove`, `memset`,
   `memcmp` compiled with `-fno-builtin -fno-tree-loop-distribute-patterns` so they never call themselves):
   - `cfuncs.c`: recursion (Fibonacci, Ackermann (2, 3)), an insertion sort and a quicksort taking a comparator
     function pointer, an array of function pointers, a struct passed and returned by value, 32- and 64-bit mixed
     arithmetic.
   - `cswitch.c`: a small bytecode interpreter whose `switch` GCC compiles to a jump table (the checks find a `br` in
     its disassembly), and a dense `switch` returning strings.
   - `cmem.c`: a byte-wise CRC-32 over a buffer, string reversal and comparison, a struct array sorted by key, a
     linked list in a static pool, `memset`/`memcpy`/`memmove` with overlaps.
   No program prints an address or anything derived from the initial SP. The build is exactly two commands, which
   `regenerate.sh` and `checks.sh` both use: `tiny.c` compiled alone (the flags above plus `-I tests/translator/csrc
   -c -fno-builtin -fno-tree-loop-distribute-patterns`) to `tiny.o`, then `<name>.c` compiled and linked with
   `tiny.o` (the flags above plus `-I tests/translator/csrc`).
6. **Regeneration and lane tests.** `tests/translator/regenerate.sh` builds both kinds (assembly as in 020, C as
   decision 5) and writes the generated C, expected output and lane wrappers as in 020, for `arith logic muldiv
   branch loops memory calls cfuncs cswitch cmem`. Lane counts: host `14 passed`, big-endian `13 passed`.
7. **Error tests** (checks, not lanes): `err_insn.S` now uses `fadd d0, d1, d2` (022); new `err_dispatch.S` (`BR` to
   an address in `.data`) must stop with `recomp: no code at 0x<addr>`; new `err_addr.S` (a load from 0x10) must stop
   with `recomp: bad guest address 0x10 at 0x<pc>`; all exit 3. `err_syscall.S` stays.
8. **Speed, recorded not checked:** the 020 compute loop again (to show the cost of decision 3) and a call-heavy one
   (recursive Fibonacci(32) in C), translated for host and big-endian lane, against `qemu-aarch64`, in the report.

## Non-goals
- No FP or SIMD (022), no C library or libnx by symbol (023, 024), no threads, signals, exclusives or atomics, no
  memory permissions, no self-modifying code, no running on the PS3.
- No change to 020's instruction semantics beyond the new classes.

## Acceptance criteria (testable)
Numbers in brackets are the checks in `checks.sh`.
- [ ] Runtime and translator as decisions 1 to 3; `docs/translator.md` updated (arena, loads and stores, register 31,
      calls and dispatch, Limits). [1, 6]
- [ ] `memory.S`, `calls.S`, `cfuncs.c`, `cswitch.c`, `cmem.c`, `tiny.c`, the new and changed error programs;
      everything regenerates to the same bytes; each original prints its expected file under `qemu-aarch64`. [2]
- [ ] `--stats` coverage: each load and store name in each of its widths and forms of decision 2, `LDP`/`STP`/`LDPSW`
      forms, `LDAR`/`STLR`, `PRFM`, `BL`, `BLR`, `BR`, `RET`; `unsupported: 0` for all ten programs (an integer instruction GCC
      emits that 020 or this plan lacks is added and listed in the report; anything else is a plan question). [2]
- [ ] Host lane `host lane: 14 passed, 0 failed`; big-endian lane `big-endian lane: 13 passed, 0 failed`. [3]
- [ ] Error programs as decision 7; random words still compile under `-Werror`. [4]
- [ ] `ppu-gcc` compiles every generated file. [5]
- [ ] No personal data, binaries or build output; only files in scope changed. [7, 8]

## Files in scope
- Changed: `translator/recomp.py`, `translator/runtime/guest.h`, `translator/runtime/runtime.c`,
  `tests/translator/regenerate.sh`, `tests/translator/src/err_insn.S`, `tests/translator/generated/*.c`,
  `docs/translator.md`
- New: `tests/translator/src/{memory,calls,err_dispatch,err_addr}.S`, `tests/translator/csrc/{tiny,cfuncs,cswitch,
  cmem}.c`, `tests/translator/csrc/tiny.h`, generated C, expected files and lane wrappers for the five new programs
- `.pipeline/021-memory-and-calls/02-impl-report.md`

## Steps
1. Arena and helpers; loads and stores; `memory.S` against `qemu-aarch64`.
2. Calls and dispatch; `calls.S`.
3. `tiny.c` and the C programs; fix what real compiler output shows.
4. Errors, regeneration, lanes, `ppu-gcc`, docs, speed; `checks.sh` until `ALL CHECKS PASSED`.

## Edge cases
- Writeback forms where the base is SP; pre-index with negative offsets; post-index reading the old base.
- `LDRSW`/`LDRSB`/`LDRSH` sign extension into W (upper 32 bits zero) and X.
- Register-offset `UXTW`/`SXTW` of a negative 32-bit index; scale only when `S` is set.
- `BLR x30` (reads x30 before writing it); `RET` to an address that is not a return site.
- Accesses that straddle the end of the arena; address arithmetic that wraps around 2^64.
- Big-endian host: every multi-byte load and store swaps; byte views of stored words prove it.

## Lanes and checks
`lanes: host, big-endian`. Agents run them and `checks.sh` in the lanes container, with `PRIVATE_WORDS` set; the
implementer and the adversary both get `ALL CHECKS PASSED`. Its checks:
1. New files exist; Python compiles; runtime headers as in 020.
2. Regeneration in a copy gives the committed bytes; originals print their expected files; `--stats` coverage; a
   `br` in `cswitch`'s disassembly; wrappers are two `#include` lines.
3. Lanes: host 14, big-endian 13, every `xlat_*` passes in both.
4. Error programs; translator rejections from 020 still hold; 200,000 random words (now including load/store and
   branch-register classes) compile with `-Werror`.
5. `ppu-gcc` compile of each generated file.
6. Docs headings and content markers.
7. No personal data, email addresses, binaries or build output.
8. Only files in scope changed since `base_sha` (this folder excluded).

## Checks for the owner
none
