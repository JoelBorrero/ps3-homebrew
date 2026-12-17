---
status: ready-for-review
round: 1
---
# Implementation report

All commands ran in the lanes container on the owner's Apple-silicon Mac, from the repo root:
`docker run --rm --platform linux/amd64 -v ps3dev-opt:/opt -v <scratch>:/scratch -v "$PWD":/src -w /src
ps3-homebrew-lanes bash -c '...'`. The plan has no owner checks, so the status is `ready-for-review`.

## Done (map to acceptance criteria)
- [x] `translator/recomp.py`, `translator/runtime/guest.h` and `translator/runtime/runtime.c`, as decisions 1 to 7 say [1].
  - The ELF reader decodes only the `SHF_EXECINSTR` sections and copies every `PT_LOAD` segment.
  - `--stats` prints `<NAME> <W|X|-> <form>` lines, then `unsupported: <n>`. `--raw` is for the tests.
  - The register-31 table is applied per class.
  - Every reserved encoding in a supported class becomes `rt_unsupported`.
  - The generated C has no `#include`, and the `rt_*` stops are `_Noreturn`.
  - The `write` loop returns -5 on an error and -9 for another fd. `exit`/`exit_group` are handled.
  - The message formats match `objdump`.
  - The helpers in `guest.h` avoid every C undefined-behaviour trap that decision 6 lists: `g_asr*`/`g_ror*` are
    correct for amount 0, `g_clz*` handles 0 without builtins, the divides work on magnitudes, and `g_umulh` uses
    32-bit halves, so there is no `__int128`.
- [x] The seven `tests/translator/src/*.S` programs, `tests/translator/print.inc` and `tests/translator/regenerate.sh`
  [2].
  - The generated C, the expected output and the lane wrappers regenerate to the same bytes in a copy.
  - Each original exits 0 under `qemu-aarch64` and prints its expected file. Line counts: arith 95, logic 220,
    muldiv 45, branch 80, loops 92.
- [x] `--stats` over the five programs covers every name, width and form in the list, and `unsupported: 0` for each [2].
- [x] Host lane `9 passed, 0 failed`. Big-endian lane `8 passed, 0 failed`. Every `xlat_*` test passes in both [3].
- [x] Error tests and rejections [4]:
  - `err_syscall` stops with `recomp: unsupported system call 63 at 0x400088`.
  - `err_insn` stops with `recomp: unsupported instruction 0xf9400420 at 0x400080`, as `objdump` shows it. Both exit 3.
  - The translator rejects every one of these with exit 2, a `recomp: ` line, no traceback and no output file: the
    x86-64, dynamic `-no-pie`, PIE, class-patched, endian-patched, truncated and text inputs.
  - The C from 200,000 seeded random words compiles with `-Werror`. On this machine, gcc took about 10 s on the
    24 MB file.
- [x] Each generated `.c` (with `-include translator/runtime/guest.h`) and `runtime.c` compile with `ppu-gcc`
  13.2.0 `-std=c11 -O2 -Wall -Wextra -Werror -c` [5].
- [x] `docs/translator.md` has every required section and the mnemonic list. The "ARM64 programs" section of
  `docs/cross-toolchains.md` links to it [6].
- [x] No personal data, email addresses, binaries, `.elf`, `.o` or `__pycache__` files. Only files in scope changed [7, 8].
- [x] `PRIVATE_WORDS=/scratch/private-words.txt bash .pipeline/020-recompiler-skeleton/checks.sh` printed `ALL CHECKS
  PASSED`.

### Extra verification (not in the checks, scratch only)
- A differential fuzz in `/scratch/i020`, not committed. Four seeds of 300 random words each, drawn from the
  supported data-processing classes. Each word kept only if the decoder supports it; branches were excluded. The
  register fields were mostly x13-x28 or 31.
- Each word ran on random register values (edge values included), a random SP and all 16 starting NZCV patterns.
  The program then printed x13-x28, SP and NZCV.
- The original under `qemu-aarch64`, the translation on the host and the translation under `qemu-ppc64` (built with
  `-mcpu=cell`) printed the same bytes for all 1,200 instructions.

## Speed record (decision 13, recorded not checked)
- The program was a compute-only loop in `/scratch/i020/speed/speed.S`, not committed: 10^8 iterations of a 64-bit
  xorshift step summed into a register (3 `EOR` shifted register, `ADD`, `SUBS`, `B.NE`, so 6 instructions per
  iteration), with one print at the end.
- All three builds printed the same `sum c7a724c6c152f9c0`.
- Commands:
  ```sh
  aarch64-linux-gnu-gcc -nostdlib -static -no-pie -Wl,--build-id=none -I . -o speed.elf speed.S
  python3 translator/recomp.py speed.elf speed.c
  gcc -std=c11 -O2 -include translator/runtime/guest.h -o speed.host speed.c translator/runtime/runtime.c
  powerpc64-linux-gnu-gcc -std=c11 -O2 -mcpu=cell -static -include translator/runtime/guest.h -o speed.be speed.c translator/runtime/runtime.c
  time qemu-aarch64 ./speed.elf; time ./speed.host; time qemu-ppc64 ./speed.be
  ```
- Results: wall time over three runs each, in the linux/amd64 lanes container on an Apple-silicon Mac, so the
  container itself runs under x86-64 emulation:

  | Run | Time |
  |---|---|
  | Original under `qemu-aarch64` | 0.421-0.424 s |
  | Translated, host `gcc -O2` (x86-64) | 0.326-0.329 s |
  | Translated, big-endian `-mcpu=cell` under `qemu-ppc64` | 0.415-0.422 s |

- Reading: the translated C runs natively at about 1.3 times the speed of QEMU's JIT on the same machine. Under
  `qemu-ppc64` it runs at about QEMU's speed.
- These numbers say nothing about a real Cell PPU: QEMU's PowerPC CPU is not a Cell, and the host is emulated. They
  are a baseline for the risk row, not a claim.
- `guest_cpu` lives behind a pointer, and the flags are stored on every flag-setting instruction. GCC keeps this
  tight loop in registers only between stores.

## Deviations from plan (and why)
- `rt_init(const rt_segment *segs, int count)` keeps the planned parameters and returns the initial SP (the stack's
  top). `main` stores it in `cpu.sp`. Decision 4's signature has no way to reach the CPU, and the plan's "rt_init sets
  SP" means exactly this value.
- `B.cond` is reported as `B.COND`, as the plan says. Every hint encoding is reported as `NOP` in `--stats`, because
  the plan puts other hints under `NOP`. Its comment text says `hint #n`.
- `SMULH`/`UMULH` with an `Ra` field other than 31 count as unsupported. The architecture marks that field
  should-be-one, so the result is CONSTRAINED UNPREDICTABLE.
- `PRINT_FLAGS` is named `SAVE_FLAGS` + `CHECKF` in `print.inc`. `CHECKF` first packs NZCV into x12 with
  `CSET`/`CINC`, then prints the label, the value and ` nzcv=<4 bits>` on one line. That keeps decision 8's rule
  that the flags are read straight after the instruction under test.
- In `branch`, each conditional select runs after a fresh `cmp 1, 0` (macro `SEL`), because `CHECK` changes the
  flags. The labels then name the condition's real outcome.
- `ADR`/`ADRP` checks were added to `arith` after the first `checks.sh` run found no direct `ADR` use. That run's only
  failure was `no test program uses ADR`.
- None of these change scope: no file outside the plan's list was touched, and `checks.sh` was not edited.

## Lanes run
- host: `bash tools/host-lane.sh` gave `host lane: 9 passed, 0 failed` (4 existing tests and `xlat_arith`,
  `xlat_branch`, `xlat_logic`, `xlat_loops`, `xlat_muldiv`).
- big-endian: `bash tools/big-endian-lane.sh` gave `big-endian lane: 8 passed, 0 failed` (3 existing tests and the
  five `xlat_*`).
- checks: `PRIVATE_WORDS=/scratch/private-words.txt bash .pipeline/020-recompiler-skeleton/checks.sh` gave `ALL CHECKS
  PASSED`.

## Known gaps / doubts
- The generated test C is large: about 2.2 MB in total, and `branch.c` is 0.85 MB. Each `PRINT_*` macro expands
  inline into a dozen instructions. It is committed as decision 9 says. Ticket 021's `BL`/`RET` would let the
  macros become subroutines and shrink it.
- Words the decoder rejects are never compared against `qemu-aarch64`. If a valid encoding inside a supported class
  were wrongly rejected, the only effect would be a clean exit 3 at run time. The fuzz above covers only the words
  the decoder accepts.
- Reserved encodings are judged from the ARM DDI 0487 encoding tables. FEAT_CSSC (`ABS`, `CNT`, `CTZ`, `SMAX`, ...)
  and FEAT_FlagM (`RMIF`, `SETF`) sit inside the supported classes' opcode space and are reported as unsupported.
- The timing was taken in an emulated x86-64 container. See the speed record.

## Owner's checklist and results
none
