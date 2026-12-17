---
round: 1
decision: close
---
# Triage

| Finding | Severity | Decision (accept/reject/defer) | Reason |
|---|---|---|---|
| `arith.S` pads with 2,612 NOPs to keep 020's ADR/ADRP output | minor | accept | The padding was removed and `arith.txt` regenerated: only `adr_fwd` and `adrp` changed, both `qemu-aarch64` output. `arith.c` is smaller again and the fragile `.fill` is gone |
| `docs/translator.md` says any alignment works, but unaligned `LDAR`/`STLR` fault without FEAT_LSE2 | nit | accept | A line was added under Limits |
| The jump-table check finds a `br` anywhere in the `cswitch` binary, not in its interpreter function | nit | defer | Correct today; in `backlog.md` |
| Big-endian speed 2.4–2.9x slower than 020, and every call and return searches the chunk table | nit | defer | Expected cost of decision 3, recorded as decision 9 asks; in `backlog.md` before 025 |

## Fix plan (if decision = fix)
None: the main session made the two accepted changes, regenerated the tests and ran `checks.sh` again
(`ALL CHECKS PASSED`).

## Usage
- Rounds used: 1 of 3
- Notes on quota cost: one plan review round with a blocker (compile time), one implementation and one code review.
