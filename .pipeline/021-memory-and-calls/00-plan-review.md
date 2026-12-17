---
verdict: PLAN_CHANGES
round: 1
---
# 021 plan review (adversary, plan mode)

Plan: `.pipeline/021-memory-and-calls/01-plan.md` at `610b081`. Checks: `.pipeline/021-memory-and-calls/checks.sh`.

## What I verified (lanes container, GCC 13.3 for aarch64, x86-64 and powerpc64; ppu-gcc 13.2)
- **Planned C flags work.** A test program had recursion, a struct of about 84 bytes passed and returned by value, a
  quicksort with a comparator pointer, an array of function pointers, a CRC, `memmove` overlaps, a linked list and
  a struct array sort. It built with exactly decision 5's two commands, `_start` in top-level `asm` with `-no-pie`,
  and printed correctly under `qemu-aarch64`. Its mnemonics were all 020's or this plan's: `ldp/stp`, `ldr/str`,
  `ldrb/strb`, `ldur/stur`, `ldurb/sturb`, `ldrsw`, `ldrsh`, `blr`, `bl`, `ret`, `cset`, `sbfiz`, `umull`, `umulh`,
  `ccmp` and so on. No `LDXR/STXR`, SIMD, `MOVI`, `LDNP`, `LDTR`, BTI/PAC hints, `udf` or zero padding. GCC called
  `memcpy` and `memset`, and `tiny.c` supplied them. Linker padding between `tiny.o` and the program is `nop`.
- **ELF layout:** `LOAD R E 0x400000` (`.text .rodata .eh_frame`), then `LOAD RW 0x41ffe8` (`.data .bss`, not
  page-aligned because of a `GNU_RELRO` segment), plus `GNU_STACK` and `GNU_RELRO`, which are not loaded. The span
  is about 0x20330 bytes, so decision 1's arena is about 1.25 MiB.
- **Determinism:** building the same sources in another directory gives a byte-identical ELF and generated C.
- **Endianness helpers:** `memcpy` plus `__builtin_bswap16/64` under `#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__`
  compiles with `-std=c11 -pedantic -Wall -Wextra -Werror` on host gcc, powerpc64 gcc and ppu-gcc. ppu-gcc defines
  `__BYTE_ORDER__` as big-endian and emits `lhbrx`/`ldbrx`.
- **Lane counts:** host today is 4 `.c` + 5 `xlat_*` = 9, so 14 after this ticket. Big-endian today is 3 + 5 = 8,
  so 13 after. The checks' 14/13 are right.
- **Dispatch prototype:** I took a copy of 020's `recomp.py`, gave every word a label and added a `switch (cpu->pc)`
  with one `case` per word (scratchpad, not the repo). Numbers are below.

## Findings

### F1 (blocker): check 4's 200,000 random words cannot compile once every word is a switch case. Checks.sh §4, decision 3
In 020, most random words follow a noreturn `rt_unsupported` with no label, so GCC deletes them as dead code. With a
`case` per word, all of them are reachable. Measured with `gcc -O2 -Wall -Wextra -Werror -c`:

| words | 020 layout | one case per word |
|---|---|---|
| 5,000 | 1.3 s | 5.7 s |
| 20,000 | 3.0 s | 57 s |
| 200,000 | under 1 min | still running after about 18 min at 1.4 GB RSS (stopped) |

The cost grows faster than linearly, so check 4 cannot pass in reasonable time. Change: cut the random test to at
most 20,000 words (about 1 min), or split it into several `--raw` files of about 5,000 words each, keeping the same
total and classes. State the number in the plan and in checks.sh, together. Also record this scaling in
`docs/translator.md`'s Limits. 023 will translate statically linked libc programs of tens of thousands of words, and
this design will cost minutes per compile there. That should be a known risk now, not a discovery in 023.

### F2 (major): decision 8 records run speed but not the compile-time and size cost of decision 3, which is large on the lanes that matter
On 020's `branch.c` (847 KB, 1.22 MB with dispatch):

| compiler | 020 layout | one case per word |
|---|---|---|
| host gcc | 1.7 s | 5.1 s |
| powerpc64 gcc (big-endian lane) | 11.7 s | 37.9 s |
| ppu-gcc (check 5) | 32.8 s | 103 s |

Run speed of a 10^8-step add/eor/subs loop on the host: 82 ms → 145 ms (1.8 times slower; `qemu-aarch64` took
231 ms). Check 5 alone (ppu-gcc on 10 files, with `memory.S` and `calls.S` larger than `branch.S`) will take on the
order of 10 minutes, and the big-endian lane several. Change:
- Decision 8 also records the generated C size and compile time per compiler for each program.
- Shrink the tests. The backlog says 020's 2.2 MB of generated C comes from print macros that expand inline, and that
  "021's calls let them shrink". Add `tests/translator/print.inc` to scope, make `PRINT_*`/`CHECK` `bl` one shared
  routine, and regenerate all ten. Or say explicitly that this is deferred and why.

### F3 (minor): `cswitch.c` as described will not produce a jump table. Decision 5
With GCC 13.3 `-O2` for aarch64, a 10-case dense `switch` in a `noinline` interpreter loop compiles to a compare
tree with no `br`. An 18-case one compiles to `adr`/`ldrb [..., w, uxtw]`/`add ..., sxtb #2`/`br`. A dense `switch`
that returns constants (the planned "returning strings") becomes a `CSWTCH` table load, again with no `br`. Inlined
into `main`, the interpreter also became a compare tree. Check 2 will catch this, but the plan should say: at least
about 16 dense cases with distinct bodies, in a `noinline` function. Then the `br` grep and the dispatch path are
exercised on purpose.

### F4 (minor): the unpredictable-writeback rule is wrong for register 31. Decision 2
The Arm pseudocode is `if wback && n == t && n != 31` (single) and `if wback && (t == n || t2 == n) && n != 31`
(pair). With `n == 31` the base is SP and `Rt == 31` is ZR: different registers, and a valid encoding (for example
`str xzr, [sp, #-16]!` or `stp xzr, xzr, [sp, #-16]!`). As written, the plan rejects them. `LDP`'s `t == t2` rule has
no `n != 31` exception (`ldp xzr, xzr` stays unsupported). Also name these in decision 2 as unsupported, so the
decoder does not take them for supported forms:
- `STGP`: pair class, `opc=01`, `L=0`, MTE. Only `L=1` is `LDPSW`.
- Pair `opc=11`.
- Single-register `size=10/11` with `opc=11`.
- Register offset with `option<1> == 0`.
- Words with bit 21 set in the `0x38` space: atomics when bits 11:10 are `00`, `LDRAA/LDRAB` when they are `x1`.
- `LDLAR`/`STLLR` (`o0=0`), `LDAPR`/`LDAPUR`.

Add some of these to the random-word classes or the error checks.

### F5 (minor): check 2's `.elf` guard and check 7's build-output guard never see ignored files. Checks.sh §2 line `git status --porcelain ... '\.elf$'`, §7
`.gitignore` ignores `*.elf` and `*.o`, so `git status --porcelain --untracked-files=all` and `git ls-files --others
--exclude-standard` never list them. A `regenerate.sh` that leaves `tiny.o` or `cfuncs.elf` in
`tests/translator/csrc/` passes both checks. This ticket is the first to build `.o` files. Use `git status
--porcelain --ignored --untracked-files=all | grep -E '\.(elf|o)$'`, before and after regeneration.

### F6 (minor): coverage checks cannot show the claims they back. Checks.sh §2, decision 4, Edge cases
- `--stats` reports `reg` for every register-offset access, so nothing shows that `UXTW`, `SXTW`, `SXTX` and `LSL`,
  with and without `S`, are each tested. Either make the form say so (for example `reg` for LSL/UXTX and `regw` for
  the W extends, with scale as a separate line), or have check 2 grep `memory.S` for each `uxtw`/`sxtw`/`sxtx`/`lsl #`
  operand.
- `PRFM` is required in any one form, but the plan says "all forms" (immediate, literal, register, `PRFUM`). Require
  each form: a wrong `PRFUM` decode is a silent load or store.
- The Edge cases list "accesses that straddle the end of the arena", "wraps around 2^64" and "RET to an address that
  is not a return site", and the error tests cover only address 0x10 and a `.data` target. Add `err_addr` variants
  (or a second program): an 8-byte load at the last 4 bytes of the arena, and an unaligned `BR` target (`no code at`).
  Or drop these from Edge cases.

### F7 (minor): branch-register `Rn == 31` is not specified. Decision 2, "Register 31"
`BR`/`BLR`/`RET` read register 31 as XZR, so the dispatch goes to 0 and stops with `no code at 0x0`. Add it to the
register-31 table in `docs/translator.md`.

### F8 (nit): the 256 MiB span limit is above what a PS3 game can allocate (about 213 MiB of 256 MiB XDR)
On the PS3, the arena `calloc` fails first with 020's out-of-memory message. That is fine, but say so in Limits.

### F9 (nit): `rt_ptr` for every guest access is an out-of-line call when the generated file is compiled alone
This affects ppu-gcc and any future PS3 build. Decision 1 says "one base-and-bound check". Consider making the arena
base and size `extern` globals checked inline in `guest.h`, so `g_ld*`/`g_st*` stay inlined, and keep `rt_ptr` for
`write`. This matters for decision 8's numbers.

## Things that hold up
- `BLR x30` reading before writing, `RET Xn`, the entry through `dispatch`, unaligned or out-of-code values going to
  `rt_stop_dispatch`, and calls without C recursion are sound.
- The random-word classes in checks.sh §4 match the intended encodings: `0x39`/`0x38` forms with bits 11:10, literal,
  pair, the `0x08` class, `BL` and branch-register.
- The adaptation from 020's checks has no stale names or paths. The scope regex allows exactly the planned files. The
  `need` patterns match the plan's form names (W/X for the plain and signed loads, `[-WX]` for byte and halfword).
- The planned build is deterministic, and `-mgeneral-regs-only` keeps 022's instructions out of the C tests.

## Verdict
PLAN_CHANGES: fix F1 (the random-word count, or a split, in plan and checks). Decide F2 (record compile cost; shrink
the tests through `print.inc` or defer explicitly). Fold in the minors (F3 to F7).
