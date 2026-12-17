---
verdict: PLAN_CHANGES
round: 1
---
# Plan review: 023 C library by symbol

## What was checked
- Read `AGENTS.md`, `docs/plan.md` (rows 023 to 027, D10), `docs/translator.md`, summaries 020 to 022,
  `.pipeline/backlog.md`, `01-plan.md` and `checks.sh`; looked at `translator/recomp.py` (segment emission) and
  `translator/runtime/runtime.c`.
- Measured in the lanes container (GCC 13.3, glibc 2.39), with throwaway programs in a scratch folder:
  - a static program like the plan's (`-O2 -static`, the plan's flags, `-Wl,-Map`): calls, aliases, `.plt`/IRELATIVE,
    map layout, segment sizes;
  - what GCC turns library calls into;
  - what `-O2` without `-mgeneral-regs-only` emits as vector code;
  - `qsort` stability and comparator call counts under `qemu-aarch64`, x86-64 and `qemu-ppc64`;
  - the PS3 SDK's `newlib.h` and `ppu-gcc` type sizes.
- What holds up: alias resolution by address (`malloc` = `__libc_malloc` = `__malloc`; `fopen` has 6 names); the
  `.plt` stub pattern (`adrp x16 / ldr x17 / add x16 / br x17`) with `R_AARCH64_IRELATIVE` addends naming resolvers
  whose `i` symbols are `strlen`, `memcpy` and so on; the GOT slots hold `0x400240` before relocation, so
  resolving statically is right; the map attributes `.iplt` and `.rela.iplt` to `crt1.o`; the program's own code is
  `.text.startup` (`main`) and `.text` (`cmp`); `ppu-gcc` is LP64 like the guest; the lane counts 21 and 20 are
  right (18 + 3, 17 + 3).

## Findings

### [blocker] Plan does not say which segment bytes go into the generated C, and the 400 KB check cannot pass
- Where: `01-plan.md` decisions 1 and 8, acceptance criterion 2; `checks.sh` section 4d
  (`wc -c < generated/$p.c -lt 400000`); `recomp.py:1208-1219` (each `PT_LOAD` is written byte by byte as `0x.., `)
- Failing scenario: the measured static program has a 499,614-byte executable segment and a 22,172-byte RW segment.
  With today's emission that is about 3.3 MB of C for each program, even with no library code translated. So
  check 4d fails for `clib`, `cheap` and `cstr`, and the ticket commits about 10 MB of generated C. Zeroing only the
  library's code still leaves 100,654 non-zero bytes (about 0.6 MB as C). Zeroing library `.rodata`,
  `.eh_frame` and `.gcc_except_table` as well leaves 30,831 non-zero bytes (about 0.2 MB). That figure includes
  the 26 KB merged `.rodata.str1.8`, which the map credits to the program's object even though it holds libc's
  strings too. The size test is also only a stand-in for "no chunk for other code".
- Suggested fix:
  - Add a decision on data emission. With `--map`, write zeros in place of the library's executable input
    sections, and of its `.rodata*`, `.eh_frame` and `.gcc_except_table`. Keep `.data`, `.got*`,
    `.data.rel.ro` and `.bss`, because the program reads `stdout` and `stderr` from libc's `.data`. Keep every
    section the map credits to the program. Write each segment as runs of non-zero bytes over a zeroed arena.
  - Replace the byte budget with a direct check: every `case 0x..` address and every chunk start in
    `generated/$p.c` lies inside the program's own executable sections from the map, and the number of `case`
    labels equals the number of words in those sections.
  - Keep a size budget only after measuring a prototype.

### [major] `fwrite` is missing from the wrapper list; GCC makes it out of `fputs` and `fprintf`
- Where: decision 3, decision 8 (`cexit.c`: "writes a line to stderr with `fprintf`"), `checks.sh` `LIBNAMES` and
  "33 names"
- Failing scenario: measured, at the plan's flags, these three calls all compile to `bl _IO_fwrite`:
  `fprintf(stderr, "error line\n")`, `fputs("const\n", stdout)` and `fprintf(stdout, "%s", "abc")`. Translation
  then stops with exit 2 ("fwrite is not replaced"). `cexit` as written hits this. So does any real program that
  prints a fixed string to a stream, including 024's homebrew.
- Suggested fix: add `fwrite` (34 names; update the acceptance criterion, `LIBNAMES` and the "33" messages), and
  make one lane program and `cexit` call it through the GCC rewrites above. In the docs, list the rewrites GCC
  makes and the names they produce: `printf` to `puts`, `putchar` or `fwrite`; `fputs` or `fprintf` to `fwrite`;
  `malloc` plus `memset` to `calloc`; `sprintf "%s"` to `strcpy`; constant `strcpy` and `strcat` inlined. The
  coverage check needs non-constant arguments, or the calls disappear.

### [major] `checks.sh` rejects the runtime the plan describes
- Where: `checks.sh` section 1 (include whitelist on `guest.h` and `runtime.c`); section 5 (`RTOK`, unchanged
  from 022)
- Failing scenario:
  - Decision 7 runs the host's `strlen`, `strcmp`, `strchr`, `strstr`, `memchr`, `memcmp`, `strtol`, `strtoul`,
    `atoi` and `qsort`. The stdio wrappers need `puts`, `putchar` or `fputc`, or else `fwrite`. None of these is
    in `RTOK`, so "the ppu-gcc runtime object references: ..." fails, and so does the powerpc64 line.
  - "Files in scope" suggests a `libc.c` included by `runtime.c`. The line `#include "libc.c"` fails the
    section 1 grep, and `libc.c`'s own includes are never scanned.
  - Reading the host `strtol`'s overflow needs `<errno.h>`, which is not on the whitelist.
- Suggested fix: name in the plan the exact host functions the runtime may call, and extend `RTOK` to them; on
  newlib, errno is `__errno` or `_impure_ptr`. Allow `"libc.c"` and scan every file under `translator/runtime/`.
  Alternatively, decide that `strtol`, `strtoul` and `atoi` are written in the runtime. That needs no host errno
  and gives the same result on glibc and newlib, which is preferable.

### [major] Handing formats to the host `snprintf` gives different output on the PS3's newlib
- Where: decision 4; Non-goals ("Matching the PS3's newlib `printf` output")
- Failing scenario:
  - The PS3 SDK's `newlib.h` is newlib 1.20.0 with `_WANT_IO_LONG_LONG` but without `_WANT_IO_C99_FORMATS`. In
    that configuration newlib's `vfprintf` does not accept the `hh`, `z`, `t` and `j` lengths or `%F` (inferred
    from the configuration header; the PPU binary was not run).
  - newlib prints `%p` of NULL as `0x0`, where glibc prints `(nil)`.
  - So a runtime that passes `%zu`, `%hhd` or `%p` through to the host passes both glibc lanes and prints wrong
    text on the PS3 in 025. The lanes cannot show this.
  - This runtime is the code 025 ships, so this is a design decision for now, not a known risk to record later.
- Suggested fix: the runtime does the length handling itself. It narrows or extends each integer to the guest's
  type, then hands the host only `ll` or no length, with `d i u o x X c s`. It formats `%p` as glibc does
  (`(nil)`, or `0x` plus lowercase hex) and writes `inf`, `nan` and `-nan` (upper case for `F`, `E` and `G`)
  itself. Only the digits of finite `%f`, `%e` and `%g` come from the host's `snprintf` on a `double`. Add a check
  that greps the runtime's format strings for `z`, `t`, `j`, `hh`, `%p`, `%F` and `L`.

### [major] `qsort` on the host's `qsort` is stable in the lanes and unstable on the PS3; the nested run is underspecified
- Where: decision 7; decision 8 (`cstr.c` sorts structs)
- Failing scenario:
  - Measured: 200 structs with 5 keys sorted by glibc 2.39's `qsort` come out stable, with 1,210 comparator calls
    and the same order under `qemu-aarch64`, x86-64 and `qemu-ppc64`. glibc 2.39 uses a merge sort.
  - newlib's `qsort` is a BSD quicksort: not stable, with a different comparator call order. Structs with equal
    keys, or a comparator that counts or prints, pass both lanes and differ on the PS3.
  - Nested run: decision 7 sets x30 to "the return address of decision 5", and decision 5 says reaching that
    address ends the run through `exit`. A nested run has to return to the wrapper instead.
  - After the nested run the wrapper must also restore the guest's x30 (the return address of the `qsort` call)
    and the registers it promises to keep. The plan names only callee-saved registers and SP.
- Suggested fix: the runtime sorts with its own merge sort that follows glibc 2.39's `msort`: top-down, with
  `n1 = n / 2`. That gives the same order and comparator sequence on every host and needs no re-entry into the
  host's `qsort`. Have `cstr.c` sort structs with equal keys and print the comparator call count. Specify that a
  nested run stops at a sentinel distinct from the end-of-program address (or one checked by depth) and that the
  wrapper restores x30.

### [major] The plan's build flags let GCC emit vector instructions that are not on 022's fixed list
- Where: decision 8 and `checks.sh` `CFLAGS_LIBC` (no `-mgeneral-regs-only` and no `-fno-tree-vectorize`)
- Failing scenario: measured with these flags:
  - `memset(buf, 'A', 32)` becomes `movi v0.16b, #0x41`; the list has only `MOVI 1D/2S/4S`.
  - A constant-trip byte-sum loop (`for (i = 0; i < 64; i++) s += bytes[i];`) becomes `uxtl`, `uxtl2`, `uaddw` and
    `uaddw2`; GCC 13 vectorizes at `-O2`.
  - The checksums and hash loops `cheap.c` and `cstr.c` plan to use are exactly this kind of code. `--stats`
    then ends `unsupported: N`. Widening the list is out of scope: `simd.S` and `fpgen.py` must cover every entry.
  - `-mgeneral-regs-only` is not an option, because `printf` needs `double` arguments.
- Suggested fix: add `-fno-tree-vectorize` to the glibc build line (decision 8, `CFLAGS_LIBC`, `regenerate.sh`,
  docs). State that the test programs must translate with the 022 list unchanged. Inline `memset` of a non-zero
  byte of 16 or more bytes still needs `MOVI 16B`, so the tests avoid it or call `memset` with a non-constant
  value.

### [minor] Which name the "not replaced" error prints is undefined
- Where: decision 2 ("one of its names"); the `err_lib` check expects `fopen`
- Failing scenario: `fopen`'s address carries `_IO_fopen`, `_IO_fopen64`, `_IO_new_fopen`, `__new_fopen`,
  `fopen` and `fopen64`. An implementation that takes the first symbol or the lowest name prints `_IO_fopen` and
  fails the check.
- Suggested fix: fix the rule. For example, prefer global or weak names that do not start with `_`, then the
  shortest, then alphabetical order. `--lib-calls` prints the name from the list.

### [minor] Map parsing details to state
- Where: decision 1
- Failing scenario: a naive parser misreads the map in three ways:
  - It counts entries from "Discarded input sections" (where `t1.o` appears with size 0).
  - It misses wrapped lines: names of 14 or more characters, such as `.rodata.str1.8`, sit alone on their line,
    with the address on the next.
  - It treats size-0 entries and `*fill*` lines as sections.
- Suggested fix: parse only after "Linker script and memory map", handle wrapped lines, and skip size 0 and
  `*fill*`.

### [minor] `cheap.c`'s "too big" request has to fail in glibc too
- Where: decision 6, decision 8
- Failing scenario: a request just over 32 MiB returns NULL from the translator, but glibc under `qemu-aarch64`
  serves it with `mmap`, so the expected file differs.
- Suggested fix: use a size glibc also refuses, above `PTRDIFF_MAX`, held in a `volatile` so GCC neither warns nor
  folds it. State `realloc(p, 0)` as glibc does it: frees `p` and returns NULL.

### [minor] Bounded string arguments are checked up to the NUL
- Where: decision 3 ("a string is checked up to its NUL")
- Failing scenario: `strncmp`, `strncpy`, `memchr` and `%.Ns` may legally read a buffer with no NUL that ends at
  the arena's end. Checking up to the NUL then reports a bad address.
- Suggested fix: check `min(n, distance to NUL)`.

### [minor] Keep glibc-specific names data-driven for 024
- Where: decisions 2, 4 and 7
- 024 does not look blocked: alias-by-address and map reading carry over, and devkitPro's build rules normally
  pass `-Wl,-Map` (to confirm in 005).
- But newlib reaches `stdout` through `__getreent()` or `_impure_ptr` and its `_stdout` field, not through
  `_IO_2_1_stdout_`, and its errno function is `__errno`, not `__errno_location`.
- Suggested fix: keep the stream symbols and the errno function in a per-libc table in `recomp.py` and the runtime
  instead of hard-coding them.

## Verdict
PLAN_CHANGES. The core design is sound against real static glibc binaries: alias by address, `.plt` and IRELATIVE
resolved statically, the map for the program's own code, starting at `main`. These must change before
implementation:
- the generated data size and the impossible 400 KB check (blocker);
- `fwrite` missing from the list;
- `checks.sh` contradicting the runtime design (`RTOK`, include whitelist);
- `printf` and `qsort` delegated to the host, which the lanes cannot catch and the PS3 will break;
- build flags that produce vector code outside 022's list.
