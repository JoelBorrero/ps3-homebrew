---
status: done
base_sha: 31261d3
rounds: 1 of 3
---
# 020: Recompiler skeleton

**Goal:** small ARM64 Linux programs of integer and branch instructions, translated to C, print the same output as the
originals in the host and big-endian lanes; only `write` and `exit` are handled; the C also compiles with `ppu-gcc`.

## What changed
- **`translator/recomp.py`** (Python 3 standard library): reads a static, non-PIE ARM64 ELF, decodes the
  `SHF_EXECINSTR` sections and writes one C file: the segments as byte arrays and one `goto`-based function. Integer
  instructions (add/sub with all forms and flags, carry, logical with bitmask immediates, moves, `ADR`/`ADRP`,
  bitfield, `EXTR`, variable shifts, multiplies, divides, bit counting and reversal, conditional select and compare)
  and branches (`B`, `B.cond`, `CBZ`/`CBNZ`, `TBZ`/`TBNZ`), both widths, register 31 per class. Reserved encodings
  and anything else stop at run time with `recomp: unsupported instruction ...`, exit 3. `--stats` reports name,
  width and form; `--raw` is for tests.
- **`translator/runtime/`** (`guest.h`, `runtime.c`): guest state, guest memory in little-endian bytes with bounds
  checks, a 64 KiB stack, `write` (fd 1 and 2) and `exit`/`exit_group`; other system calls stop with their number.
- **Tests:** five assembly programs written for this project (`arith`, `logic`, `muldiv`, `branch`, `loops`) that
  print every tested result using only integer instructions and `svc`; `tests/translator/regenerate.sh` makes the
  generated C, the expected output (from `qemu-aarch64`) and five lane tests in each of the host and big-endian
  lanes; two error programs.
- **`docs/translator.md`**, linked from `docs/cross-toolchains.md`.

## Decisions
- The translator is Python, run at build time; the generated C has no `#include` and is compiled after `guest.h`.
- Unsupported words stop only when reached, so data in a code section does no harm.
- Pointer-authentication hints are unsupported (they change registers under QEMU); other hints are no-ops.

## Deferred
- One memory arena and a larger stack (021, 023); `write` error numbers; generated test size; rejected words never
  compared with QEMU (all in `backlog.md`).

## Lanes and results
- host: `host lane: 9 passed, 0 failed`; big-endian: `big-endian lane: 8 passed, 0 failed`.
- The ticket's checks script printed `ALL CHECKS PASSED` for the implementer, the adversary and the main session
  (after the review fixes), including 200,000 random words compiling under `-Werror` and `ppu-gcc` builds.
- Independent differential tests by the implementer (1,200 cases) and the adversary (about 5,000 cases, also under
  `-fsanitize=undefined`): no difference from `qemu-aarch64` in any register, SP or flag.
- Speed, recorded once in an x86-64 container on an Apple-silicon Mac (not a real Cell): 10^8 loop steps took 0.42 s
  under `qemu-aarch64`, 0.33 s translated for the host and 0.42 s translated for the big-endian lane under `qemu-ppc64`.

## Owner's checks and results
none

## Plan doc update
The Claude Docs connector refused access at close ("forbidden: role": the session's account has no edit right on the
doc), so the doc was not updated by this session. Make these changes there (the same ones are in `docs/plan.md`):
Status board: 020 Done. "Where we are": 020 added to the done tickets with a sentence; "Done": 020 closed after one
round; "In progress" recipes list adds `docs/translator.md`; "Next": 013 or 016 on the engine track, 021 on the
translator track.
