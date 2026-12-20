---
round: 1
decision: close
---
# Triage, round 1

The adversary approved round 1 (`03-review.md`) with no blocker, major or minor finding; checks.sh ALL CHECKS PASSED
in all five lanes; the switch-host and switch-ps3-emulator hashes are identical. The owner's RPCS3 check is done: the
game starts, plays, ends and quits, at about 46 ms per loop iteration (about a third of upstream's speed).

| Finding | Severity | Decision |
|---|---|---|
| First frame-time line covers 119 intervals but divides by 120 | nit | Deferred (backlog) |
| Pacing assumes 59.94 Hz; a 50 Hz mode plays slower | nit | Deferred (backlog) |
| Slow play in RPCS3 (about 46 ms per iteration) | owner's check | Recorded; input to 027 |

## Usage
- Rounds used: 1 of 3.
- Notes on quota cost: one plan review (with a scratch port), one implementation, one code review, one RPCS3 session.
