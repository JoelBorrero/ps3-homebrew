---
round: 1
decision: close
---
# Triage, round 1

The adversary approved round 1 (`03-review.md`): no blocker or major. checks.sh ALL CHECKS PASSED (implementer's
run, `expansion: base 11.37, now 3.67`), including the switch-ps3-emulator lane headless. The reviewer re-derived
3.67 and 5.64, hand-counted the hot loops (8 and 12 per iteration) and judged 3.67 the fair figure for the target
(true ratio about 2.8).

| Finding | Severity | Decision |
|---|---|---|
| Dispatch cost rose about 3x (22 to 63 PPU instructions) | minor | Noted in docs/assessment.md; backlog (measure call-heavy code) |
| Code pointers in `LDR (literal)` pools missed (stops loudly) | minor | Listed under translator Limits; backlog |
| xlat_entry's symbol case is not discriminating | nit | Backlog |
| "3.10x" mixes an under-count and an over-count | nit | Fixed: a sentence in "After 028" (true hot-loop gain about 5x) |

## Usage
- Rounds used: 1 of 3. One checks.sh run (5 min 41 s); lanes one at a time (D19).
