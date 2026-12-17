---
verdict: APPROVE
round: 1
---
# Code review

Reviewed `git diff 1e43f07 -- . ':(exclude).pipeline/023-c-library-by-symbol'` and the untracked files (the new
`libc.c`, the seven `libsrc` programs, generated C, expected files and lane wrappers). Everything ran in the lanes
container on the owner's Apple-silicon Mac (x86-64 emulated). My own test programs lived in a scratch folder outside
the repo, and the repo was mounted read-only for them.

## Lanes run again
- checks: `PRIVATE_WORDS=/scratch/private-words.txt bash .pipeline/023-c-library-by-symbol/checks.sh` → `ALL CHECKS PASSED`,
  exit 0. It runs both lanes and requires their exact last lines:
- host: `bash tools/host-lane.sh` (through checks.sh) → `host lane: 21 passed, 0 failed`
- big-endian: `bash tools/big-endian-lane.sh` (through checks.sh) → `big-endian lane: 20 passed, 0 failed`

Adversarial experiments (scratch only), each compared byte for byte with `qemu-aarch64` running the original:
- **printf fuzz: identical on host `gcc` and on `powerpc64-linux-gnu-gcc` under `qemu-ppc64`.** 22,776 calls,
  table-driven: 13 flag sets (`- + space # 0` and combinations), widths none, 1, 8 and `*`, precisions none, `.`, `.0`,
  `.3`, `.12` and `.*`, every supported conversion and length (`hh h l ll z t j`). Values include 0, INT_MIN, LLONG_MIN,
  ULLONG_MAX, NULL and non-NULL `%s` and `%p`, `%c` of 0, ±0.0, ±inf, ±NaN, denormals, 1e300 and 0.5/2.5 rounding.
  Output and return values were the same.
- **Variadic passing: identical.** More than 8 general and more than 8 FP arguments interleaved, with `float`, `short`,
  `char` and `unsigned char` promotions. `snprintf` and `fprintf` with stack arguments, `snprintf(NULL, 0)`, size 1
  and truncation, and `sprintf`.
- **Calls that are not a plain `BL`: identical.** `B` tail calls (GCC emitted `b printf`, `b malloc`, `b puts` and
  `b strcmp`), and hand-written `b.ne puts`, `tbnz x1, #0, puts` and `cbnz x0, free`. Indirect calls to `printf`,
  `fprintf`, `malloc`, `free`, `strlen` (IFUNC `.iplt`), `memcpy` and `qsort` through function pointers.
- **qsort and nested runs: identical.** A comparator that runs a nested `qsort` and calls `printf` matched in order
  and comparator count, as did 100 records of 64 bytes (glibc's indirect sort, a 6.4 KB malloc'd buffer path), and
  `qsort` called through a pointer with a comparator that calls `strcmp`. `strcmp` itself passed as the comparator
  matched too.
- **Allocator: identical.** 5,000 mixed `malloc`/`calloc`/`realloc`/`free` steps with checksums, `malloc` of
  `SIZE_MAX/2`, `calloc` overflow, a failed `realloc` keeping the old block, `realloc(p, 0)`, `malloc(0)` and
  `realloc(NULL, n)`.
- **strtol and strtoul: identical.** 16 inputs × 8 bases, including `"0x"`, `" -0x1g"`, `"0b101"`,
  `"-18446744073709551615"`, overflow and bad bases 1, 37 and -5 (errno and `endptr`), plus `atoi` overflow.
- **Other link layouts: translated and identical.** A two-file program built in one step at `-O0`, `-Os`,
  `-O2 -ffunction-sections -fdata-sections -Wl,--gc-sections` (cold code in `.text.unlikely`) and `-O1 -flto` (a
  `.ltrans.o` input). In each, `--functions` listed exactly the program's functions.
- **Stops: each gives exit 3 with the planned message.** Bad pointers given to `strlen`, `%s`, `memcpy`, `snprintf`,
  `memset` past the arena and `strtol`'s `endptr`. Double free, `free` and `realloc` of an interior pointer, a
  written-over free block ("heap damaged"), a bad `FILE *`, `%ls`, `%5$d` and `%Lf`, and a bad comparator ("no code at
  0x10").

## Plan conformance
- **Acceptance criteria: all met.** checks.sh verifies each one: the lane results above; `--functions` and the `case`
  count against the object's code words, with every file under 1 MB; `--lib-list` matching the docs and the union of
  `--lib-calls`; `cexit` on host and qemu-ppc64; the three error tests; compiles with gcc,
  powerpc64-linux-gnu-gcc and ppu-gcc under `-Werror`; 020 to 022 unchanged and byte-identical on regeneration; the
  "C library" docs section.
- **Deviations: all accepted.**
  - *Library `.rodata.str*`/`.rodata.cst*` kept:* right call. GNU ld merges these and credits the result to one input
    object, so the program's own strings and constants can sit in a section the map credits to `crt1.o` or libc.
    Zeroing it would corrupt the program silently. The cost is about 50 KB of non-zero data per file, still under
    0.5 MB of C. See the minor finding on third-party bytes below.
  - *`strcmp`/`strncmp`/`memcmp` computed in the runtime, returning the byte difference:* acceptable. ISO C defines
    only the sign, glibc's own magnitude differs between architectures and between its IFUNC variants, and the
    runtime's value is the same on every host. It is documented. A program that prints the raw value would differ from
    qemu, but that program depends on unspecified behaviour (nit below).
  - *`putchar` through `printf("%c")` and `atoi` through `__asm__("atoi")`:* the test workarounds are sound, and
    `--lib-calls` really does see both names. `atoi` written normally becomes a `strtol` call, which is on the list,
    so it translates. `putchar` written normally does not, because `putc` is missing from the list (minor finding
    below). The list otherwise matches what GCC 13 emits for the covered functions.
  - *Program objects must be named `*.o`:* fine. One-step builds (`/tmp/cc*.o`) and LTO (`*.ltrans.o`) both satisfy it
    (verified above).
  - *Conditional branches into the library as tail calls:* correct, because x30 still holds the caller's return
    address. Verified with `b.ne`, `tbnz` and `cbnz` above.
  - *Extra stop messages:* fine. All exit 3 with the `recomp:` prefix, and the "heap damaged" one was exercised.
  - *qsort's buffer from the guest heap:* comparator order and count still match glibc's. The only difference is that
    the heap is used where glibc uses a stack buffer under 1 KB (nit below).
  - *err_free.c's undefined behaviour:* acceptable. It is compiled and translated, never run natively, and the check
    tests the binary GCC actually produced.
- **Out-of-scope changes:** none. No debug prints, no build outputs, `git status` is clean apart from the ticket's
  files, and no PS3 or RPCS3 claims are made.
- **Owner's checks:** none in the plan.

## Findings
### [minor] `putc` is not replaced, so an ordinary `putchar(c)` at -O2 cannot be translated
- Where: `translator/recomp.py:1194` (`LIB_COMMON`), and the list in plan decision 3.
- Failing scenario: `int main(void){ for (int i = 0; i < 3; i++) putchar('a' + i); putchar('\n'); return 0; }` built
  with the plan's flags. glibc's `<bits/stdio.h>` extern inline turns each call into `putc(c, stdout)`, and
  translation stops: `recomp: library function putc called at 0x400618 is not replaced`, exit 2. So `putchar`, which
  is on the list, is only reachable when GCC rewrites a `printf`. The usual way of calling it fails. The failure is
  clean, with no wrong output, and the report and docs both state it.
- Suggested fix (main session triage, because it changes the planned list of 34): add `putc` to the list, with the
  same wrapper as `fputc`, or record it for 024. A newlib build may have the same inline issue with its own `putc`
  macro.

### [minor] Committed generated files now embed glibc data bytes; the glibc row in third-party.md says it is not in the repo
- Where: `tests/translator/generated/{clib,cheap,cstr}.c` (`guest_bytes`), `translator/recomp.py:1209` (`LIB_KEEP`),
  `docs/third-party.md:10`.
- Failing scenario: `guest_bytes` in `cstr.c` holds about 50 KB, including about 24 KB of glibc's own printable
  strings: malloc assertion and corruption messages, `<aspace type=...>` `malloc_info` XML and similar. It also holds
  glibc's `.data` and `.got`. Planned decision 11 already kept library `.data`; the merged-section deviation adds
  libc's merged `.rodata.str*` too. LGPL glibc content is therefore committed in three files, while the glibc row of
  `docs/third-party.md` says "Not in the repo". AGENTS.md asks that third-party content in the repo has an accurate
  row.
- Suggested fix: update the glibc row (or add one) to say that the generated translator tests contain bytes of
  glibc's data and merged string sections, under the LGPL, regenerated by `regenerate.sh`. Optionally, shrink
  `LIB_KEEP` by keeping only merged-section bytes that a program relocation or ADRP/ADD/LDR from program code can
  reach. The rule as written is safe, so this is not required.

### [nit] `strcmp`/`strncmp` magnitudes differ from glibc on ARM64
- Where: `translator/runtime/libc.c:321` (`c_diff`).
- Failing scenario: `printf("%d\n", strcmp("abc", "abz"))` prints -23 translated but -184 under qemu-aarch64 (the
  report's measurement). Only the sign is defined by C, so nothing correct depends on it. It is documented.
- Suggested fix: none needed. Keep the docs note.

### [nit] qsort always takes its merge buffer from the guest heap
- Where: `translator/runtime/libc.c:624`.
- Failing scenario: when the 32 MiB heap is nearly full, a small `qsort` (under 1 KB, which glibc sorts in a stack
  buffer) stops with `out of memory in qsort` where glibc succeeds. The freed buffer also goes onto a free list, so
  later block reuse differs from a run without the sort. Heap addresses are never compared, so no test is affected.
- Suggested fix: optional. Use a host-side buffer (host `calloc` is allowed) and copy bytes, or note the limit in the
  docs' heap limits.

### [nit] A `*` width of INT_MIN, and output past INT_MAX
- Where: `translator/runtime/libc.c:893-897`, `libc.c:1018-1021`.
- Failing scenario: `printf("%*d", INT_MIN, 1)` makes a width of 2^31. The runtime then writes 2 GiB of spaces and
  returns -1 without setting errno, while glibc returns -1 with `EOVERFLOW` and writes nothing. This is pathological
  input only.
- Suggested fix: optional. Apply the literal-width check (`> C_INT_MAX` → unsupported format) to `*` widths too.
