---
status: done
base_sha: b28e472
rounds: 1 of 3
---
# 028: Translator speed

**Goal:** the recompiler's C runs at most 4.2 PPU instructions per guest instruction on Breakout (027: 11.4), with
every program's behaviour unchanged.

## What changed
- **Entry points:** a chunk keeps a `case` only for symbol starts, return addresses, `ADR`/`ADRP`+`ADD` targets,
  code addresses in relocated data, cross-chunk direct targets and the program's entries; functions with a computed
  `BR` (jump tables) keep every word. A missed entry stops with `no code at 0x...`. `--stats` prints entry counts;
  stripped ELFs are refused.
- **Locals:** guest registers and flags live in C locals within a chunk, written back and reloaded around every call
  that receives `cpu`; flags are computed only where read (per flag); the arena is read once per chunk.
- **Measuring:** `recomp.py --count=words` and `tools/expansion.py` (027's method, now in the repo).
- **Tests:** `tests/host/xlat_entry` (each entry kind and the missed-entry stop); `tests/translator/generated`
  regenerated; no `.expected` file changed.
- **Docs:** `docs/translator.md` (entry points, locals and flags, measuring, a new limit); `docs/assessment.md`
  "After 028".

## Decisions
- D19: 028 added after 027's go; work kept light on the owner's Mac.
- The target uses 027's attribution (3.67), which reproduces 027's 11.4 on the old code; the inline-aware figure
  (5.64) over-counts the hot loop and is reported as the pessimistic end.

## Deferred
- Dispatch cost, `LDR` literal pools, the memory-write risk, the owner's PS3 run (`backlog.md`).

## Lanes and results
- host 34, switch-host 3, big-endian 24, switch-ps3-emulator 2 (headless RPCS3 in the container): checks.sh ALL
  CHECKS PASSED, `expansion: base 11.37, now 3.67`.

## Owner's checks and results
- Real PS3 profiling run: not run (no PS3 at hand). Package: the session scratch folder's
  `impl028/breakout-profile.pkg`.

## Plan doc update
The Claude Docs connector cannot be reached from this session, so the doc was not updated. Make these changes there
(the same ones are in `docs/plan.md`): 24 tickets; D19; Status board: 028 Done. "Where we are": 020 to 028 done,
028's sentence; "Done": 028 closed after one round; "Next": the owner's decision on 029 to 033+ and the PS3
profiling run. The changes listed in 005's, 013's, 016's to 019's and 020's to 027's summaries are also still to
make.
