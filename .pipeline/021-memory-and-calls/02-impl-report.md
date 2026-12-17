---
status: ready-for-review
round: 1
---
# Implementation report

## Done (map to acceptance criteria)
- [x] Runtime and translator as decisions 1 to 3; `docs/translator.md` updated (arena, loads and stores, register
      31, calls and dispatch, Limits). [1, 6]
  - `translator/runtime/runtime.c`: one arena from the lowest segment start (rounded down to 4 KiB) to the stack
    top; segments copied in order (file bytes, then zeros to `memsz`); 1 MiB stack, base = highest segment end
    rounded up to 64 KiB + 64 KiB gap; span above 192 MiB stops with `recomp: guest memory span too large` (exit 3).
    `rt_run` is the dispatch loop (binary search over the chunk table), `rt_stop_dispatch` prints
    `recomp: no code at 0x<addr>`, `rt_bad_address` prints `recomp: bad guest address 0x<addr> at 0x<pc>`.
  - `translator/runtime/guest.h`: `rt_mem`, `rt_mem_start`, `rt_mem_size` declared `extern`; `rt_ptr` is
    `static inline`, one base-and-bound check on unsigned arithmetic (wrap-safe); `g_ld8/16/32/64`,
    `g_st8/16/32/64` copy with `memcpy` and swap with `__builtin_bswap16/32/64` when
    `__BYTE_ORDER__ == __ORDER_BIG_ENDIAN__` (`#error` if `__BYTE_ORDER__` is neither); `g_sext8`, `g_sext16`.
  - `translator/recomp.py`: every load/store of decision 2 (and the listed unsupported encodings return
    `None`); `BL`, `BR`, `BLR`, `RET`; chunks per `STT_FUNC` symbol (read from `.symtab`) or fixed runs, at most
    1,024 words, each `static void chunk_<addr>(guest_cpu *cpu)` with `switch (cpu->pc)`, one `case` per word;
    `--stats` forms of decision 10 (`uoff`, `pre`, `post`, `unsc`, `lit`, `off`, `base`, `reg-<ext>[-s]`).
- [x] `memory.S`, `calls.S`, `cfuncs.c`, `cswitch.c`, `cmem.c`, `tiny.c`/`tiny.h`, `err_insn.S` (now `fadd d0, d1,
      d2`), `err_dispatch.S`, `err_addr.S`, `err_edge.S`; everything regenerates to the same bytes; each original
      prints its expected file under `qemu-aarch64`. The five 020 expected files are byte-for-byte unchanged. [2]
- [x] `--stats` coverage of every name, width and form in checks.sh; `unsupported: 0` for all ten programs. GCC's
      output for the three C programs needed no integer instruction beyond 020 and this plan. [2]
- [x] Host lane `host lane: 14 passed, 0 failed`; big-endian lane `big-endian lane: 13 passed, 0 failed`. [3]
- [x] Error programs as decision 8 (all exit 3 with their messages); 20,000 random words compile under `-Werror`.
      [4]
- [x] `ppu-gcc` compiles every generated file. [5]
- [x] No personal data, binaries or build output; only files in scope changed. [7, 8]
- [x] `.pipeline/021-memory-and-calls/checks.sh`: `ALL CHECKS PASSED` (twice: once before and once after the final
      edits, the second on the exact tree this report describes).

## Deviations from plan (and why)
- **arith.S gained NOP padding.** Its output prints `ADR`/`ADRP` results (`adr_fwd`, `adrp`), which are code
  addresses. With the shorter print macros (decision 6) they moved, so the expected output changed. Decision 6 and the
  task both require 020's expected output to stay the same, so `arith.S` now has
  `.fill (0x38fc - (. - _start)) / 4, 4, 0xd503201f` before those tests (2,612 NOPs), which puts `adr_here` and
  `.rodata` back at their 020 addresses. The cost: `generated/arith.c` is 510 KB, larger than 020's 464 KB (each NOP
  is now a case, a label and a comment). The other 020 programs shrank (logic 732 KB to 333 KB, muldiv 149 to 81,
  branch 847 to 821). Alternative for the main session: accept a changed `arith.txt` (two lines), which would drop
  the padding.
- **Where the print routines are placed.** `print.inc` defines a `PRINT_ROUTINES` macro and invokes it once at its
  own end, inside `.pushsection .text, 1`, so the routines land after each program's code with no edit to the 020
  `.S` files (only `arith.S`, for the padding above). The routines are leaf `%function` symbols, so each is its own
  chunk. The macros now also clobber x30 (documented in `print.inc` and the docs).
- **The dispatch loop is `rt_run` in `runtime.c`**, not a `guest_run` emitted into every generated file. The table
  (`guest_chunks`, start/end/function) is in the generated file as planned; `main` calls
  `rt_run(&cpu, guest_chunks, n)`. Same behaviour, one copy of the loop.
- **`rt_ptr(addr, len)` returns NULL** when out of range instead of stopping, and the stop is
  `rt_bad_address(addr, pc)`, because the planned message needs the instruction address, which `rt_ptr`'s planned
  signature does not have. The helpers and `write` (with the `SVC` address) call it.
- **`rt_stop_branch` is gone.** A direct branch out of the code, or falling off the end, now sets `pc` and goes
  through dispatch, so it stops with `recomp: no code at 0x<addr>` (decision 3 says every transfer out of a chunk
  goes through dispatch). No 020 test exercised the old message.
- **ELF reader:** a `PT_LOAD` with `p_filesz == 0` (a `.bss`-only segment) is accepted whatever its file offset.
  GCC's output for `cswitch` and `cmem` has such a segment (`.bss` only, offset `0xffe8` past the 5 KB file), and
  020 rejected it with "segment 1 points past the end of the file".
- **"next symbol"** in decision 3 is read as the next *function* symbol; otherwise every ordinary assembly label
  (`STT_NOTYPE`) would cut a chunk.
- **Small choices the plan left open:** `LDAR`/`STLR` report form `base`; byte and halfword loads/stores that only
  write a W register (`LDRB`, `STRB`, `LDRH`, `STRH`, `LDARB`, ...) report width `-` (checks.sh accepts `[-WX]`);
  `LDAR`/`STLR` whose `Rs`/`Rt2` should-be-one fields are not all ones are unsupported (CONSTRAINED UNPREDICTABLE);
  `PRFM`'s encoding with pre- or post-index (unallocated) is unsupported.
- **The plan contradicts itself on the random-word count:** "Lanes and checks" item 4 says 200,000 words, while
  decision text, the acceptance criteria, the triage and `checks.sh` say 20,000. I followed `checks.sh` (20,000).
  `checks.sh` itself is consistent; only that one line of the plan is stale.

## Lanes run
All in the lanes container (`ps3-homebrew-lanes`, linux/amd64 under emulation on an Apple-silicon Mac).
- host: `bash tools/host-lane.sh` - `host lane: 14 passed, 0 failed`
- big-endian: `bash tools/big-endian-lane.sh` - `big-endian lane: 13 passed, 0 failed`
- checks: `PRIVATE_WORDS=/scratch/private-words.txt bash .pipeline/021-memory-and-calls/checks.sh` -
  `ALL CHECKS PASSED` (about 3.5 minutes)

## Differential test (implementer, not committed)
- `/scratch/i021/diff/gen.py` generates assembly programs of random instructions from the new classes, filtered
  through `recomp.decode` so only supported encodings are kept: unsigned offset, unscaled, pre/post-index, register
  offset (all four extends, scaled and not, W-extend indexes with random upper bits), literal, pairs (`LDP`, `STP`,
  `LDPSW`, all three forms), `LDAR`/`STLR` (all sizes, aligned), `PRFM`, and `BR`/`BLR`/`RET` through random
  registers (`BLR` link value captured). Register 31 appears as `Rt`/`Rt2` (ZR) and as `Rn` (SP). Before each case SP
  and the base register point into a 1 KiB `.data` buffer; after each case all registers except x28 (the dump
  pointer), SP and the whole buffer are written to stdout as raw bytes.
- Each program runs under `qemu-aarch64`, translated for the host (`gcc -O2 -Wall -Wextra -Werror`) and translated
  for the big-endian lane (`powerpc64-linux-gnu-gcc -O2 -mcpu=cell`, under `qemu-ppc64`); the three outputs are
  compared byte for byte.
- Result: 8 programs (seeds 101-108) x 400 = **3,200 cases (2,862 load/store over 186 name/width/form kinds, 338
  branch-register), no difference** on either host. A deliberate bug (LDRSB X without sign extension, in a copy of
  the translator) was caught on the first seed, so the harness does see errors.
- Found on the way (generator issues, not translator bugs): literal loads that read past the end of `.text` differ,
  because Linux maps the rest of the page from the file while the arena holds zeros there. Now in
  `docs/translator.md`'s Limits.

## Cost record (decision 9, recorded not checked)
All numbers: wall time in the linux/amd64 lanes container on an Apple-silicon Mac (the container itself is
emulated), best of three runs, two separate measurement runs shown as "first / second". Not a real Cell.

Run time. The compute loop is 020's: 10^8 steps of a 64-bit xorshift summed into a register (3 `EOR` shifted
register, `ADD`, `SUBS`, `B.NE`), one print at the end; all builds print `sum 7579446237a72250`. "020" is the
translator and runtime at `base_sha` (`cdb3732`), "021" this tree. Fibonacci(32) is a recursive C function built with
`tiny.c` and decision 5's flags (about 7 million calls), printing `fib32 2178309`.

| Program | `qemu-aarch64` | Translated, host `gcc -O2` | Translated, big-endian (`-mcpu=cell`, `qemu-ppc64`) |
|---|---|---|---|
| Compute loop, 020 | 0.29 / 0.42 s | 0.23 / 0.26 s | 0.34 / 0.42 s |
| Compute loop, 021 | 0.39 / 0.43 s | 0.37 / 0.38 s | 0.99 / 1.00 s |
| Fibonacci(32), 021 | 0.16 / 0.16 s | 0.18 / 0.17 s | 0.87 / 0.88 s |

- Reading: decision 3 (every word a `case` and a label) costs the compute loop about 1.5 times on the host and 2.4
  to 2.9 times on the big-endian lane: GCC can no longer keep the loop in registers across instructions. Translated
  code now runs at about QEMU's speed on the host and about 2.3 (loop) to 5.5 (calls) times slower than QEMU on the big-endian lane.
  The call-heavy program pays a binary search and an indirect call per call and return.

Size and compile time of each generated file (`-std=c11 -O2 -Wall -Wextra -Werror -include guest.h -c`; host `gcc`,
`powerpc64-linux-gnu-gcc -mcpu=cell`, `ppu-gcc`). "(020)" rows are the files committed at `base_sha`.

| File | Bytes | host gcc | powerpc64 gcc | ppu-gcc |
|---|---|---|---|---|
| arith (020) | 463,787 | 1.27 s | 1.97 s | 7.82 s |
| logic (020) | 731,864 | 2.09 s | 3.46 s | 12.95 s |
| muldiv (020) | 149,240 | 0.89 s | 1.09 s | 2.88 s |
| branch (020) | 847,498 | 1.72 s | 4.19 s | 11.79 s |
| loops (020) | 28,804 | 0.68 s | 0.84 s | 1.36 s |
| arith | 510,198 | 1.54 s | 2.17 s | 9.42 s |
| logic | 332,566 | 1.25 s | 1.70 s | 5.88 s |
| muldiv | 81,472 | 0.80 s | 0.98 s | 2.29 s |
| branch | 821,372 | 2.01 s | 2.67 s | 11.01 s |
| loops | 29,249 | 0.68 s | 0.80 s | 1.44 s |
| memory | 288,621 | 1.34 s | 2.00 s | 6.97 s |
| calls | 47,263 | 0.75 s | 0.92 s | 1.87 s |
| cfuncs | 187,342 | 1.71 s | 2.31 s | 8.29 s |
| cswitch | 100,535 | 1.16 s | 1.48 s | 4.57 s |
| cmem | 123,528 | 1.26 s | 1.56 s | 4.96 s |

- Totals: 020's five files 2.22 MB, 6.6 s / 11.5 s / 36.8 s; the same five now 1.77 MB, 6.3 s / 8.3 s / 30.0 s; all
  ten 2.52 MB, 12.5 s / 16.6 s / 56.7 s (host / powerpc64 / ppu-gcc).
- 20,000 random words (checks.sh §4): 3.6 MB of C, 9.1 s with host `gcc -O2 -Wall -Wextra -Werror -c` (20 chunks of
  1,024 words; the plan review measured about 57 s for one function of 20,000 cases).
- Scripts: `/scratch/i021/speed/speed.S`, `fib.c`, `speed.sh`, `cost.sh` (not committed).

## Known gaps / doubts
- Speed: see the cost record; the every-word-is-a-case design roughly halves the big-endian lane's speed on tight
  loops. Not checked, but worth a ticket before 025 (for example labels only for words that can be entered
  indirectly, with a fallback).
- `LDAR`/`STLR` at an unaligned address: real hardware without FEAT_LSE2 faults; the translator allows it. The
  differential test used aligned addresses only.
- SP alignment is not checked (documented); Linux would raise SIGBUS for a misaligned SP base.
- Bytes after a segment's end within its page read as zero in the arena, not the file's bytes (documented; compiled
  code does not rely on it).
- `arith.S`'s padding is a trade-off (see Deviations); the main session may prefer the two changed expected lines.
- Timing comes from an emulated x86-64 container, not a PS3.

## Owner's checklist and results
none
