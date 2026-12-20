---
status: done
base_sha: 84884e4
rounds: 1 of 3
---
# 030: SIMD forms

**Goal:** switch-breakout builds with upstream's flags (vectoriser on) and translates with nothing unsupported,
drawing the same frames.

## What changed
- `translator/recomp.py`: four Advanced SIMD forms found by the survey (18 instructions in Breakout): INS `.S` from a
  W register, UMOV X from `.D`, ZIP1 `.4S`, LD1 one `.S` lane (little-endian guest load). Inline bit moves on
  `cpu->v`.
- `tests/translator/src/simd2.S` (QEMU-checked, every lane and half, aliasing, WZR/XZR/SP, unaligned loads) and the
  host and big-endian `xlat_simd2` tests.
- Breakout's `generate.sh` and `apps/breakout/Makefile` drop `-fno-tree-vectorize`; `xlat_breakout_count.expected`
  regenerated (guest code changed slightly); every other expected output unchanged.
- Docs: `docs/translator.md` (the survey commands and the forms), `docs/breakout.md`, `docs/switch-toolchain.md`,
  `ports/breakout/README.md` and the patch header, a note in `docs/assessment.md`.

## Decisions
- D20: 030 before 029 (029 waits for the PS3 profiling run).
- Scope is exactly the survey's four forms; the C library test programs keep `-fno-tree-vectorize`.

## Deferred
- Other element sizes and post-index LD1; two test nits (`backlog.md`).

## Lanes and results
- host 35, switch-host 3, big-endian 25, switch-ps3-emulator 2 (headless RPCS3): checks.sh ALL CHECKS PASSED.
  Breakout's frame hashes unchanged on both.

## Owner's checks and results
- None new. A package built with upstream's flags is in the session scratch folder (`impl030/breakout.pkg`), not
  played.

## Plan doc update
The Claude Docs connector cannot be reached from this session, so the doc was not updated. Make these changes there
(the same ones are in `docs/plan.md`): 25 tickets; D20; Status board: 030 Done. "Where we are": 020 to 028 and 030
done, 030's sentence; "Done": 030 closed after one round; "In progress": nothing. The changes listed in 005's,
013's, 016's to 019's and 020's to 028's summaries are also still to make.
