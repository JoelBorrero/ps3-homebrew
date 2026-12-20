---
round: 1
decision: close
---
# Triage, round 1

The adversary approved round 1 (`03-review.md`): no blocker or major; checks.sh ALL CHECKS PASSED (main session,
after the section-2 amendment).

| Finding | Severity | Decision |
|---|---|---|
| The two experiments behind 11.4, 98.6% and 4.0x are not reproducible from the repo | minor | Fixed: the optimised-shape code and commands are in the assessment's appendix; the per-label count is described in the report and 028 re-measures it |
| Cache misses may cap the 4.0x (3.7 MB frame vs 512 KB L2) | minor | Fixed: a "Risk to the 4.0x" paragraph |
| "Only 4 of the 50" libnx functions overlap; it is 5 | minor | Fixed |
| Rounding: 47.96 M vs 47.8 M, 98.7% vs 98.6% | nit | Accepted; no range or verdict changes |
| USB profile write never run on a target | nit | Accepted; owner's check, RPCS3 TTY fallback documented |
| Helper-counting form never compiled for FP/SIMD | nit | Deferred to 032 (backlog) |

## Usage
- Rounds used: 1 of 3. Light mode: one checks.sh run by the implementer, one by the main session; reviews read code.
