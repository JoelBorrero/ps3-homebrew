---
verdict: PLAN_CHANGES
round: 1
---
# 020 plan review (adversary, plan mode)

Checked against the repo at `14e449a` (branch `020-recompiler-skeleton`). I ran the experiments below in the lanes
container (`ps3-homebrew-lanes`, linux/amd64) in a scratch folder, not in the repo.

## Verified in this review
- `aarch64-linux-gnu-gcc -nostdlib -static -no-pie -Wl,--build-id=none` gives `ET_EXEC` with no `PT_INTERP` or
  `PT_DYNAMIC`, entry `0x400078`, and **one** `PT_LOAD` (`R E`, offset 0, vaddr `0x400000`). That one segment holds
  the ELF header and program headers (`0x0`-`0x77`), `.text` (`0x78`) and `.rodata` (after `.text`). A program built
  with only `_start` and a `write` runs under `qemu-aarch64` and exits 0.
- The error-test ELFs in `checks.sh` build: host `gcc` gives an x86-64 `ET_DYN`, and `aarch64-linux-gnu-gcc` with
  default flags gives an `ET_DYN` with `PT_INTERP` and `PT_DYNAMIC`. `-no-pie` gives a dynamic `ET_EXEC`, and
  `-static-pie` gives an `ET_DYN`.
- `objdump -d` prints addresses without padding (`  400094:`) and the word as 8 hex digits (`b27c1c1f`).
- `orr sp, x0, #0xff0` assembles to `b27c1c1f`, with Rd = 31 meaning **SP** in a logical immediate.
- `ppu-gcc` and `powerpc64-linux-gnu-gcc` with `-std=c11 -O2 -Wall -Wextra -Werror` both compile `<unistd.h>`
  `write` and `unsigned __int128`.
- GCC resolves a nested `#include "guest.h"` only from the directory of the file that contains it. The directory of
  the file that included that one is not searched. In a mock of the planned layout,
  `tests/host/xlat_a/main.c` → `generated/a.c` → `#include "guest.h"` fails, and compiling `generated/a.c` on its
  own also fails.
- The lane counts on `main` are host 4 and big-endian 3, so 9 and 8 are right. `../../../` from
  `tests/{host,big-endian}/xlat_<p>/` reaches the repo root from both lane folders.

## Findings

### B1 (blocker): `unsupported: 0` cannot hold with decision 2's code range (decisions 2 and 8, check 2)
Decision 2 decodes "every aligned word from segment start to file size" of each executable segment. With the build
line in decision 8, that one `R E` segment starts at file offset 0. It holds the ELF header (`7f 45 4c 46 ...`), the
program headers, and `.rodata` (`"0123456789abcdef"` and every label string). Those words decode as unallocated or
load/store encodings, so `--stats` counts them as unsupported. The `tail -n 1 ... 'unsupported: 0'` test in check 2
then fails for all five programs, and no valid implementation can pass it.
**Change:** pick one of these and write it into decisions 1, 2 and 8.
- (a) Decode only `SHF_EXECINSTR` sections (`.text`), found from the section headers, and keep segments for memory.
- (b) Count `unsupported` only over words reachable from the entry by direct branches and fallthrough.
- (c) Build with `-Wl,-z,separate-code` and check that `.rodata` and the headers then sit outside the `R E` segment.
  Test this first, because the header may still be inside it.

Data words that are decoded and never reached stay as they are now.

### B2 (blocker): the generated C cannot find `guest.h` under the planned compiles (decisions 5, 9 and 11; checks 4 and 5)
The generated file needs `guest_cpu` and the `rt_*` prototypes, and the plan never says how it gets them. The three
places it is compiled set conflicting constraints:
- In the lane wrappers, it is included from `tests/{host,big-endian}/xlat_<p>/main.c` with only `-I engine/include`.
- Check 4 compiles `$L/err_*.c` in `/var/tmp/...` with no `-I` at all, as a separate unit from `runtime.c`.
- Check 5 compiles `tests/translator/generated/<p>.c` on its own with `ppu-gcc -c` and no `-I`.

`#include "guest.h"` fails in all three, as tested above. `#include "../../../translator/runtime/guest.h"` works for
the lanes and check 5, but fails for check 4's temporary file. A self-contained file would redefine
`guest_cpu` after `runtime.c` in the lane unit.
**Change:** decide this in the plan. The simplest option: the generated C has no `#include`, and the documented
contract is that it is compiled after `guest.h`. The lane wrappers already do that through `runtime.c`. Checks 4 and
5 then compile with `-include translator/runtime/guest.h`, which `ppu-gcc` accepts, and the commands go into
decision 11 and `docs/translator.md`. Make `rt_*` external (not `static`) so the two-unit compile in check 4 links.

### M1 (major): the register-31 rule in decision 3 is incomplete
Decision 3 says SP appears only in add/sub immediate and extended register. The architecture has more cases:
- **Logical immediate** `AND`/`ORR`/`EOR` (not `ANDS`): Rd = 31 is **SP**, and Rn = 31 is ZR (verified: `orr sp, x0,
  #0xff0`). GCC emits `and sp, xN, #-align` for over-aligned frames, so 021 and 023 will meet it.
- `ADDS`/`SUBS` immediate and extended: Rn = 31 is SP, but Rd = 31 is **ZR** (`CMP sp, #n`). "As base or destination"
  in the plan suggests the opposite.
- Extended register: Rm = 31 is always ZR.

**Change:** write the exact table (Rd, Rn and Rm per class) into decision 3 and `docs/translator.md`, add `ORR`/`AND`
immediate to SP to `arith` or `logic`, and add `CMP sp`/`ADDS` from SP.

### M2 (major): reserved encodings must be "unsupported", never a Python exception or C with undefined behaviour (decisions 2, 5 and 6)
The header and data words are decoded too (B1, even with option (b) for stats). So the decoder will see reserved
forms inside supported classes, including:
- add/sub shifted: shift `11`, or `imm6 >= 32` with `sf = 0`
- extended: `imm3 > 4`
- logical: `sf = 0` with `N = 1`, or an invalid `DecodeBitMasks` pattern (`imms = 0b111111` with `N = 0`, or
  `len < 1`)
- bitfield: `sf != N`, or `immr`/`imms >= 32` in 32-bit forms
- `EXTR`: `sf = 0` with `imms >= 32`, or `N != sf`
- `MOVZ`/`MOVN`/`MOVK`: `sf = 0` with `hw >= 2`
- `SVC` with an immediate other than 0, and `HINT` versus other system-register encodings

If the translator decodes these naively, it either raises (a traceback) or emits C that shifts by 32 or more, which
is undefined behaviour that `-O2` may exploit. **Change:** state that every such word is unsupported. Add a check:
translate an ELF, or call a decode entry point, over a fixed seeded set of 100k+ random words plus all-ones and
all-zeros. The check passes when nothing raises and the generated C compiles with `-Werror`.

### M3 (major): coverage via `--stats` cannot see width, form or flag use (decision 8, check 2)
`--stats` names are form-less (`ADD`, `SUBS`, `CCMP`). The print macros themselves use `ADD`, `ADRP`, `SUBS`/`CBNZ`,
`CSINC` (`CSET`), `LSRV`/`UBFM` and `AND`. So a mnemonic can count as covered with only its 64-bit form, used only
inside a macro, and with a result that is never printed. The checks do not enforce the riskiest areas: 32-bit flags,
32-bit zero-extension, the extended-register and shifted forms, and the `CCMP` register form. **Change:** make
`--stats` print a form-qualified name, such as `ADDS.W.ext`, `ADD.X.imm`, `CCMP.W.reg` and `SBFM.W`, and give
`checks.sh` the list of required forms. Count or exclude macro uses: for example, put the macro bodies between two
symbols and leave them out of the coverage. A lighter option is to require each mnemonic in both widths where both
exist.

### m1 (minor): SP values printed under `qemu-aarch64` versus the runtime (decisions 3 and 8)
`rt_init` places SP above the segments. QEMU places it near its own stack top, which depends on the environment and
argv size. A test that prints any value derived from the **initial** SP gives an expected file that differs from the
translation, and can vary between machines. **Change:** state in decision 8 that tests set SP themselves (`mov sp,
xN`) before reading it. This is legal under QEMU with no memory access. Also state that nothing reads the initial
SP, x0 or argc.

### m2 (minor): specific C undefined-behaviour traps to name in the edge cases
- `ROR #0` (shifted register), `EXTR` with `lsb = 0` and `RORV` by 0: `x >> 0 | x << 64`.
- `CLZ`/`CLS` with `__builtin_clz*(0)`.
- Masks such as `(1ULL << 64) - 1` for a 64-bit bitfield. Compute masks in Python as constants.
- `uint16_t`/`uint8_t` promotions to `int` in `REV16`/`UXTB` before a shift.
- Negating `INT64_MIN`.

The general sentence in decision 6 is right, but these are the known failures, and the tests should hit each one
(`logic` already lists shifts by 0 and 64; add `ROR #0`, `EXTR #0` and `CLZ`/`CLS` of 0 and -1).

### m3 (minor): rejection tests are weak (check 4)
Both "dynamic" ELFs are `ET_DYN`, so the type check rejects them and the `PT_INTERP`/`PT_DYNAMIC` paths go untested.
**Add:**
- `aarch64-linux-gnu-gcc -no-pie` (dynamic `ET_EXEC`, verified to build)
- a copy of a good ELF with `EI_DATA` patched to 2 and another with `EI_CLASS` patched to 1 (via `python3`)
- a truncated ELF (the first 64 bytes, and the first 100 bytes), where header parsing is most likely to raise a
  traceback

Also assert that each input file exists before translating it. Otherwise a failed `gcc` gives "no such file", exit
2, and a vacuous pass.

### m4 (minor): runtime interface gaps (decisions 3, 5 and 7)
- Decision 5 sets "PC", but `guest_cpu` has no `pc`.
- `rt_syscall(cpu)` must print `at 0x<addr>`, but receives no address.
- `rt_unsupported` and `rt_stop_branch` should be `_Noreturn`.
- The `write` loop must stop on a `-1` return and give `x0` a negative value, not spin.
- `-EBADF` cannot come from `<errno.h>` (not an allowed header), and it should be the **guest's** Linux value (9)
  anyway, written as a constant.
- Fix the message formats: `0x%08x` for the word and unpadded lower-case `0x%llx` for the address, cast to
  `unsigned long long`, so the formats match `objdump` and check 4.
- `--name <id>` has no stated purpose or default. Drop it, or say what it names and that the default does not depend
  on the input path.

### m5 (minor): the speed record (decision 12) measures system calls, not translated code
`loops` makes about 17 `write` calls per printed value, so its run time is dominated by system calls under both QEMU
and the lane binaries. For the 027 risk row, time a compute loop that prints once: for example, Collatz over 1 to
100000, printing only the total. The lane timeouts (host 10 s, big-endian 60 s) bound how long that loop can run.

### n1 (nit): `PRINT_HEX` clobbers flags and registers
With no stack, the macros need fixed scratch registers (`x0`-`x2`, `x8` and the loop registers), and their loop
changes NZCV. State the reserved registers in `print.inc`, and require `PRINT_FLAGS` to run before any other print
after the instruction under test. Printing with integer instructions and `SVC` alone does work, as checked:
`ADRP`/`ADD` plus the nibble gives the address passed to `write`, and no load is needed.

### n2 (nit): things for later that the design leaves open
- Guest memory as one allocation per segment with an `rt_ptr` search makes every 021 access a lookup. A single
  arena from the lowest vaddr up to the stack top, with one bounds check, is simpler and faster on the Cell.
- The 64 KiB stack is small for 023's C library.
- `HINT` as no-op is right for `PACIASP`/`AUTIASP` pairs, which cancel. Under QEMU's default `max` CPU, though,
  `PACIASP` really changes `x30`, so a test that prints `x30` after it would differ. The cross GCC here does not
  enable branch protection by default.
- One `guest_run` with `goto` labels will need a dispatch `switch` or a split into functions for 021's indirect
  branches.

None of these blocks 020. Note them in `docs/translator.md` under Limits.

## Checks script, other notes
- Check 2 compares the copy's regeneration and a fresh translation byte for byte. That is good, and it catches path
  or name leakage into the output.
- Checks 4 and 5 need the B2 change: `-include $RT/guest.h`, or whatever is decided.
- Check 2's `unsupported: 0` needs the B1 change.
- Check 2's coverage loop needs the M3 change if it is accepted.
- Check 3's `PASS` regex matches the lanes' `PASS <abs path>` output, and the counts are right.
- The big-endian lane uses a relative `TESTS_DIR`, so it must run from the repo root. `checks.sh` `cd`s there, so this
  is fine.

## Verdict
**PLAN_CHANGES.** B1 and B2 make the plan's own checks impossible to pass as written. M1 to M3 are correctness and
evidence gaps in the area this ticket exists to get right.
