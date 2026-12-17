---
status: approved
ticket: 023
base_sha: 1e43f07
lanes: host, big-endian
round: 1
---
# 023: C library by symbol

## Goal
Statically linked ARM64 Linux test programs that use `printf`, `malloc` and string functions print the same under
the translator as under `qemu-aarch64`, in the host and big-endian lanes. Only the program's own code is translated:
each call into the C library is found by symbol and goes to a small wrapper in the runtime, which does the work with
the platform's C library (or, for memory allocation, with an allocator over guest memory). None of the library's code
is translated.

## Found while planning (verified in this session)
- A static glibc program (`aarch64-linux-gnu-gcc -O2 -static`, a linked list, `qsort`, `printf`, `snprintf`, `puts`,
  `strlen`, `strcmp`) is 634 KB with 910 functions and 84,435 instruction words. `main`'s own code is 76 words. Every
  call it makes goes to a function on the list below.
- Ubuntu's cross GCC turns on `_FORTIFY_SOURCE` (so `printf` becomes `__printf_chk`), the stack protector (a load of
  `__stack_chk_guard` in `main`) and branch protection by default. The test programs turn all three off.
- Calls go to aliases: `main` calls `__libc_malloc`, `_IO_printf`, `__snprintf`, `_IO_puts`, `__free`, so replacement
  must be by address (every symbol at that address), not by the name written at the call.
- `strlen`, `memcpy`, `memmove`, `memset` and `memchr` are IFUNCs (`nm` type `i`): the program calls a `.plt` stub that
  loads a `.got` slot, and an `R_AARCH64_IRELATIVE` relocation in `.rela.plt` names the resolver, whose symbols are the
  function's names.
- `-Wl,-Map=<file>` writes a map whose input sections name their source: the program's own object (`h.o`), archive
  members (`.../libc.a(printf.o)`, `libgcc.a(...)`) and the `crt` objects. The binary keeps `stdout`, `stderr`,
  `_IO_2_1_stdout_` and `_IO_2_1_stderr_` as data symbols.
- (Plan review) GCC rewrites `fprintf(stderr, "literal\n")`, `fputs("lit", stdout)` and `fprintf(f, "%s", s)` into
  `fwrite`; at `-O2` GCC 13 vectorises short fixed loops and inline `memset` of a non-zero byte (`movi v.16b`,
  `uxtl`, `uaddw`, outside 022's list). Writing every segment byte, as 022 does, would put about 3.3 MB of C in each
  generated file.

## Decisions (planner)
1. **What is translated: the program's own code, from the linker map.** `recomp.py <in.elf> <out.c> --map <map>`
   translates the executable input sections that the map assigns to the program's own objects: every input file that
   is not an archive member (`lib*.a(...)`) and not a `crt` object (`crt1.o`, `crti.o`, `crtn.o`, `crtbegin*.o`,
   `crtend*.o`). Library code is never decoded. The parser reads only the part after `Linker script and memory map`
   (not "Discarded input sections"), joins entries whose section name is on its own line, and skips `*fill*` and
   size-0 entries. Without `--map` the translator behaves as in 022 (the 020 to 022 tests
   do not change). The entry is `main`: `_start` and `__libc_start_main` are not translated (decision 5).
2. **Calls into the library are found by symbol.** A direct `BL` or `B` from program code to an address outside the
   program's code is resolved to the symbols at that address. A `.plt` stub resolves through its `.got` slot and the
   `R_AARCH64_IRELATIVE` resolver to the resolver's symbols. If any of those names is on the wrapper list
   (decision 3), the call goes to that wrapper. Otherwise translation stops with exit 2 and
   `recomp: library function <name> called at 0x<addr> is not replaced`, where `<name>` is the shortest of its names
   that does not start with `_` (else the shortest name; ties alphabetical): `fopen`, not `_IO_fopen`. Indirect calls reach
   wrappers too: the dispatch table also maps each replaced function's address (and its `.plt` stub's) to its wrapper,
   so `free` passed as a function pointer works.
3. **The wrapper list** (fixed here; `recomp.py --lib-list` prints it, one name per line; the docs list the same
   names between `<!-- lib-list -->` and `<!-- /lib-list -->`):
   - stdio: `printf`, `fprintf`, `snprintf`, `sprintf`, `puts`, `putchar`, `fputs`, `fputc`, `fwrite`, `fflush`
   - memory: `malloc`, `calloc`, `realloc`, `free`
   - strings: `memcpy`, `memmove`, `memset`, `memcmp`, `memchr`, `strlen`, `strcmp`, `strncmp`, `strcpy`, `strncpy`,
     `strcat`, `strchr`, `strrchr`, `strstr`
   - other: `atoi`, `strtol`, `strtoul`, `qsort`, `exit`, `__errno_location`
   (34 names.) The names that belong to glibc itself (the stream symbols of decision 4, `__errno_location`) sit in one
   per-library table in `recomp.py`, so 024 can add newlib's (`_impure_ptr`, `__getreent`, `__errno`).
   A wrapper follows AAPCS64: arguments in x0 to x7 (and v0 to v7 for FP), the rest on the stack in 8-byte slots; the
   result in x0; it returns to x30, like a `RET`. It changes only x0 (and the registers AAPCS64 lets a call clobber, all
   left as they were). Every guest pointer is checked with `rt_ptr`; a string is checked up to its NUL inside the arena
   (a bounded function such as `strncmp`, `strncpy` or `memchr` only up to its length), and a bad one stops with `recomp: bad guest address 0x.. at 0x<call address>`, exit 3.
4. **stdio.** The `printf` family parses the format in the runtime and takes each argument from the guest as
   AAPCS64 passes variadic arguments on Linux (general registers, then FP registers for `double`, then stack slots),
   then formats each conversion. The runtime itself handles every length modifier (it widens or narrows the value)
   and writes `%p` (glibc's form: `(nil)` for NULL, else `0x` and lowercase hex), inf and NaN (glibc's spelling) and
   `%c`, `%s` and `%%`. Only integer conversions with no length or `ll`, and the digits of finite `%f`, `%e`, `%g`
   (and their capitals, `%F` as `%f` upper-cased), go to the host's `snprintf`, because the PS3's newlib 1.20 lacks the
   C99 lengths (`hh`, `z`, `t`, `j`) and `%F`. No format string literal in the runtime uses `hh`, `z`, `t`, `j`, `L`,
   `%F`, `%p` or `%a`. Supported: flags `-+ #0`, width and
   precision (also `*`), lengths `hh h l ll z t j`, conversions `d i u o x X c s p % f F e E g G`. Anything else (`%n`,
   `%a`, `%ls`, `L`) stops with `recomp: unsupported printf format at 0x<call address>`, exit 3. `sprintf` checks the
   whole output fits the arena. `FILE *` arguments are compared with the guest values of `stdout` and `stderr` (the
   addresses of `_IO_2_1_stdout_` and `_IO_2_1_stderr_`, written into the generated C); any other stream stops.
   Output goes to the host's `stdout` and `stderr`, flushed by `fflush` and at exit.
5. **Start and exit.** With `--map`, the runtime starts the program by calling `main` with `argc` = 1, `argv` = a
   one-element array holding the program name `"prog"` and a NULL, in guest memory, SP 16-byte aligned, and x30 set to a
   return address that no code has (`RT_RET_MAIN`), which ends the run. A nested run (decision 7) uses another such
   address (`RT_RET_NESTED`), which ends only that run. `main`'s return value goes to the `exit` wrapper, which flushes
   host stdio and exits with the low 8 bits. Constructors, destructors, `atexit` and thread-local storage are not
   supported (documented).
6. **Memory allocation.** Guest pointers must be guest addresses, so `malloc` and friends are a small deterministic
   allocator in the runtime over a heap of 32 MiB placed after the program's highest segment, inside the arena (the
   192 MiB limit still holds). 16-byte alignment, `malloc(0)` returns a unique non-NULL pointer as glibc does,
   `free(NULL)` does nothing, `realloc` copies (and `realloc(p, 0)` with `p` not NULL frees `p` and returns NULL, as
   glibc 2.39 does), `calloc` checks `n * size` for overflow, and an allocation that does
   not fit returns NULL and sets the guest `errno` to `ENOMEM` (12); the test asks for more than `PTRDIFF_MAX`, which
   glibc refuses too. Addresses differ from glibc's; the tests never
   print them. A `free` of a pointer the allocator did not return stops with `recomp: bad free of 0x.. at 0x..`.
7. **Strings, numbers, sorting.** The string and memory functions run the host's own functions on checked host
   pointers and return guest addresses. `atoi`, `strtol` and `strtoul` are written in the runtime (C locale, bases 0
   and 2 to 36, as glibc), not taken from the host. `strtol` and `strtoul` write `*endptr` as a guest address and set the guest `errno`
   (`ERANGE`, 34) on overflow; `__errno_location` returns the address of one guest word in the arena. `qsort` is the
   runtime's own merge sort that makes the same comparisons in the same order as glibc 2.39's (`msort`: top-down,
   `n1 = n / 2`, the left element taken when the comparator returns <= 0), so results with equal keys and the number of
   comparator calls match (newlib's quicksort would not). Each comparison is a nested run of the dispatch loop from the
   guest's current state, with x0 and x1 set to the elements' guest addresses and x30 set to `RT_RET_NESTED`; the
   wrapper keeps x30 and SP across it and restores them. The host functions the runtime may call are only: `write`,
   `exit`, `calloc`, `memcpy`, `memmove`, `memset`, `memcmp`, `memchr`, `strlen`, `strcmp`, `strncmp`, `strcpy`,
   `strncpy`, `strcat`, `strchr`, `strrchr`, `strstr`, `snprintf`, `fwrite`, `fputs`, `fputc`, `fflush`, `fprintf`
   and `stdout`/`stderr` (and the C library's own internal names for them).
8. **Test programs** (written for this project, `tests/translator/libsrc/`), built with
   `-std=c11 -O2 -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 -fno-stack-protector -mbranch-protection=none -fno-pic
   -fno-tree-vectorize` (so only 022's vector list is needed), compiled to an object first and then linked with
   `-static -no-pie -Wl,--build-id=none -Wl,-Map=<file>` (two steps, so the checks can list the object's own
   functions; the map is a build file in a temporary folder, never committed, and no build path appears in the
   generated C). Tests avoid an inline `memset` of a non-zero constant byte:
   - `clib.c`: `printf` with every supported conversion, flag, width and precision (including `*`, negative and zero
     values, 64-bit extremes, `double` values with many digits, ±0, inf and NaN), more than eight arguments (so some go
     on the stack), mixed integer and `double` arguments, `snprintf` truncation and return value, `sprintf`, `puts`,
     `putchar`, `fputs`, `fputc`, `fprintf` and `fflush` on `stdout`.
   - `cheap.c`: `malloc`, `calloc`, `realloc` and `free` in a deterministic pattern (a linked list, a growing array, a
     hash table), with checksums printed, `malloc(0)`, `free(NULL)`, and a request too big for the heap (NULL, errno).
   - `cstr.c`: every string function with edge cases (empty strings, not found, overlapping `memmove`), `atoi`,
     `strtol`/`strtoul` with bases, signs, `endptr` and overflow, `qsort` of ints and of structs with comparator
     callbacks (with equal keys, printing the order and the number of comparator calls), and a function-pointer table that includes `free` and `strlen`.
   - The lanes need exit status 0 and compare stdout and stderr together with the expected file (stdout under
     `qemu-aarch64`), so the three lane programs exit 0 and write nothing to `stderr`. `cexit.c` (checks only, not a
     lane test) prints to `stdout`, calls `fflush(stdout)`, writes a line to `stderr` with `fprintf`, and calls `exit(3)`
     from a nested function; the checks compare its stdout, stderr and exit status with `qemu-aarch64`'s.
   - Their expected output comes from the program under `qemu-aarch64`; `regenerate.sh` makes the generated C,
     expected files and lane wrappers as before, so the lanes get `xlat_clib`, `xlat_cheap`, `xlat_cstr`.
9. **Error tests** (checks, not lanes): `err_lib.c` calls `fopen` (translation stops with exit 2 and the message of
   decision 2); `err_fmt.c` prints with `%a` (exit 3, unsupported format); `err_free.c` frees a pointer into the middle
   of a block (exit 3, bad free).
10. **Listings for the checks.** `--stats` also takes `--map` (and then counts only the program's code). `recomp.py --functions <in.elf> --map <map>` prints the names of the function
    symbols it translates, one per line, sorted; `recomp.py --lib-calls <in.elf> --map <map>` prints the replaced
    names the program calls, sorted and unique.
11. **Data in the generated C** (with `--map`): the segment bytes go into the generated C as runs of non-zero bytes
    only (the arena starts zeroed). Bytes of library input sections that the program cannot need are left out
    (zero): library and `crt` code, and library `.rodata*`, `.eh_frame*` and `.gcc_except_table`. Library `.data`,
    `.got` and `.bss` stay, because the program reads `stdout` and `stderr` from them. Everything of the program's own
    objects stays (including merged string sections). Measured in the review: about 31,000 non-zero bytes remain,
    about 0.2 MB of C. Without `--map` the output is as in 022.

## Non-goals
- Translating any library code; dynamic linking; `vprintf` and other `va_list` functions; files other than `stdout`
  and `stderr`; `scanf`; locale; threads, TLS, signals; constructors and `atexit`.
- `long double` (128-bit quad, done in `libgcc` by soft-float functions, which would be library calls).
- Matching the PS3's newlib `printf` output (025 runs on the PS3; differences in `%g` or NaN spelling are a known
  risk to record there). Matching glibc's heap addresses.

## Acceptance criteria (testable)
- [ ] `clib`, `cheap` and `cstr` under `qemu-aarch64` print their committed expected files and exit 0; their translations print the same in the host lane
      (`host lane: 21 passed, 0 failed`) and the big-endian lane (`big-endian lane: 20 passed, 0 failed`).
- [ ] For each of them, `--functions` lists exactly the defined functions of the program's own object file, and no
      generated file has a `case` for any address outside the program's own executable sections: the number of
      `case` labels equals the number of words in the object's executable sections, and each generated file is under
      1 MB.
- [ ] `--lib-list` equals the docs' list and the 34 names of decision 3; every name on it is in the union of the
      three programs' `--lib-calls`.
- [ ] Translated `cexit` gives the same stdout, stderr and exit status 3 as under `qemu-aarch64`, on the host and in
      the big-endian lane's way (`qemu-ppc64`).
- [ ] `err_lib` stops translation with exit 2 and `recomp: library function fopen called at 0x<addr> is not
      replaced`; `err_fmt` and `err_free` stop with exit 3 and their messages.
- [ ] Every generated file compiles with host `gcc`, `powerpc64-linux-gnu-gcc` and `ppu-gcc` (`-std=c11 -O2 -Wall
      -Wextra -Werror`), and the runtime compiles with all three.
- [ ] The 020 to 022 tests: expected output unchanged, regeneration gives the same bytes.
- [ ] `docs/translator.md` has a section "C library" (map, symbol resolution, IFUNC stubs, the wrapper list,
      argument passing, start and exit, allocator, limits).
- [ ] Every check in `checks.sh` passes.

## Files in scope
- `translator/recomp.py`, `translator/runtime/guest.h`, `translator/runtime/runtime.c`, and new runtime files if
  needed under `translator/runtime/` (for example `libc.c`, included by `runtime.c` so the lane wrappers stay two
  `#include` lines)
- `tests/translator/libsrc/{clib,cheap,cstr,cexit,err_lib,err_fmt,err_free}.c`, `tests/translator/regenerate.sh`
- `tests/translator/generated/*.c`, `tests/translator/expected/{clib,cheap,cstr}.txt`
- `tests/{host,big-endian}/xlat_{clib,cheap,cstr}/main.c` and `.expected`
- `docs/translator.md`

## Steps
1. Map reading, program sections, symbol resolution (aliases, `.plt` and IRELATIVE) and the listings in `recomp.py`.
2. Start and exit, nested calls, the wrapper mechanism and the allocator in the runtime.
3. Wrappers for strings and numbers, then `qsort`, then the `printf` family.
4. Test programs, error tests, `regenerate.sh`, lanes, docs, `checks.sh`.

## Edge cases
- Byte order: every argument and result crosses between guest memory (little-endian) and host values; `qsort`
  moves guest elements as bytes; `strtol` writes `*endptr` as a little-endian guest pointer.
- Variadic arguments past x7 and v7 come from the stack in 8-byte slots; `float` arguments arrive as `double`; `char`
  and `short` arrive widened in a 32-bit register (upper bits not trusted).
- A string or buffer that runs to the end of the arena; `snprintf` with size 0 and a NULL buffer.
- A wrapper called by `B` (tail call) returns to the caller's caller; a wrapper called indirectly; a comparator that
  itself calls a wrapper (nested runs).
- Exit status: the low 8 bits, both from `main`'s return and `exit`.

## Lanes and checks
- host: `bash tools/host-lane.sh` ends `host lane: 21 passed, 0 failed`.
- big-endian: `bash tools/big-endian-lane.sh` ends `big-endian lane: 20 passed, 0 failed`.
- `PRIVATE_WORDS=<list> bash .pipeline/023-c-library-by-symbol/checks.sh` ends `ALL CHECKS PASSED` (in the lanes
  container on the owner's Mac).

## Checks for the owner
none

## Plan review triage
The adversary's review (`00-plan-review.md`, verdict PLAN_CHANGES) was accepted in full:
- **F1 (blocker), data size:** new decision 11 (non-zero runs, library code and read-only data left out); the size
  check became a `case` count against the program's code words, plus a 1 MB bound.
- **F2 (major), `fwrite`:** added; the list has 34 names.
- **F3 (major), runtime checks:** the plan names the host functions the runtime may call; the checks allow them,
  allow the runtime's own `.c` files to be included, and scan all runtime files. `atoi`, `strtol` and `strtoul` are
  written in the runtime.
- **F4 (major), newlib `printf`:** the runtime handles lengths, `%p`, inf and NaN itself; only plain or `ll` integer
  conversions and finite float digits go to the host; a check greps the runtime's format literals.
- **F5 (major), `qsort`:** the runtime's own merge sort with glibc 2.39's comparison order; its own nested-run
  return address; the test prints equal-key order and comparator calls.
- **F6 (major), vector code:** `-fno-tree-vectorize`; no inline non-zero `memset`.
- **Minor:** the alias rule for the error message, map parsing details, the too-big request above `PTRDIFF_MAX`,
  `realloc(p, 0)`, bounded string checks, a per-library name table for 024.
