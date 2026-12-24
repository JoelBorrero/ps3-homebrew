---
round: 1
decision: fix
---
# Triage

| Finding | Severity | Decision | Reason |
|---|---|---|---|
| The test passes with a recursive mutex that never locks | major | accept | An acceptance criterion; a `sched_yield` between the read and the write of the count shows the fault |
| `saves_disk` waits for disk syncs and meets its 300 s limit on a busy machine | note | accept | Its `TMPDIR` goes to a memory disk in this ticket's `checks.sh`; no limit changes and nothing is left out |

The smaller points of the review, if any, are the implementer's to fix when they cost little; the report says which were not.

## Fix plan
1. The yield, the generated files again, and the planted fault again with the committed programs.
2. `checks.sh`: a memory disk for `saves_disk` only. 3. One complete run that ends `ALL CHECKS PASSED`.
