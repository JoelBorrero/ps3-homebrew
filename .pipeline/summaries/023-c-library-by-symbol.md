---
status: done
base_sha: 1e43f07
rounds: 1 of 3
---
# 023: C library by symbol

**Goal:** statically linked ARM64 Linux test programs that use `printf`, `malloc` and string functions print the same
translated as under `qemu-aarch64`, in the host and big-endian lanes. Only the program's own code is translated; calls
into the C library go, by symbol, to small wrappers in the runtime.

## What changed
- **`translator/recomp.py`:** `--map <linker map>` translates only the executable input sections of the program's own
  objects (not archive members or `crt` files). Calls into the library are resolved by address to all the symbols
  there (aliases such as `__libc_malloc`, `_IO_printf`), and `.plt` stubs through their `R_AARCH64_IRELATIVE`
  resolver (`strlen`, `memcpy` and the other IFUNCs). A library function not on the list stops translation with
  `recomp: library function <name> called at 0x.. is not replaced`. Segment data is written as non-zero runs, without
  library code and most library read-only data. New listings: `--functions`, `--lib-calls`, `--lib-list`; `--stats`
  takes `--map`. glibc-specific names are in one per-library table for 024.
- **`translator/runtime/libc.c`** (included by `runtime.c`): 34 wrappers (`printf`, `fprintf`, `snprintf`, `sprintf`,
  `puts`, `putchar`, `fputs`, `fputc`, `fwrite`, `fflush`, `malloc`, `calloc`, `realloc`, `free`, 14 string and
  memory functions, `atoi`, `strtol`, `strtoul`, `qsort`, `exit`, `__errno_location`) following AAPCS64, including
  variadic arguments on the stack and in FP registers; a `printf` engine that handles lengths, `%p`, inf and NaN
  itself and gives the host only plain conversions (for the PS3's newlib); a deterministic allocator over a 32 MiB
  guest heap; start at `main` and exit; nested guest runs for `qsort`'s comparator, which sorts in glibc 2.39's
  comparison order.
- **Tests:** `clib`, `cheap`, `cstr` (lanes), `cexit` (stdout, stderr and exit status) and three error programs
  (checks only), in `tests/translator/libsrc/`.
- **Docs:** `docs/translator.md` section "C library"; `docs/third-party.md` records the glibc data bytes now in the
  generated tests.

## Decisions
- The plan review found that writing every segment byte would put about 3.3 MB of C in each test, that GCC rewrites
  `fprintf` into `fwrite` and `putchar`/`atoi` into `putc`/`strtol`, that newlib's `printf` lacks C99 lengths and its
  `qsort` is not stable, and that the build flags let GCC vectorise; the plan was changed for each.
- `strcmp`, `strncmp` and `memcmp` return the byte difference (C defines only the sign).

## Deferred
- `putc` on the list; `qsort` buffer from the heap; `printf` width `INT_MIN` (all in `backlog.md`).

## Lanes and results
- host: `host lane: 21 passed, 0 failed`; big-endian: `big-endian lane: 20 passed, 0 failed`.
- `checks.sh` printed `ALL CHECKS PASSED` for the implementer and the adversary (about 12 minutes); after triage the
  main session changed only `docs/third-party.md` and the checks' scope line, and checked scope again.
- The adversary's own tests matched `qemu-aarch64`: 22,776 `printf` calls, more than eight mixed integer and `double`
  arguments, tail and conditional calls into the library, nested `qsort` with 64-byte records, 5,000 allocator steps,
  128 `strtol` cases, and builds at `-O0`, `-Os`, with `--gc-sections` and with `-flto`.
- Each generated test is 430 to 470 KB and compiles in about 1 s with host `gcc`, 1.5 s with `powerpc64` gcc and
  6 s with `ppu-gcc`.

## Owner's checks and results
none

## Plan doc update
The Claude Docs connector still refused access at close, so the doc was not updated by this session. Make these
changes there (the same ones are in `docs/plan.md`): Status board: 023 Done. "Where we are": 023 added to the done
tickets with a sentence; "Done": 023 closed after one round; "Next": 013 or 016 on the engine track, 024 (needs 005)
on the translator track. The changes listed in 020's to 022's summaries are also still to make.
