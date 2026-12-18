---
round: 1
decision: close
---
# Triage

| Finding | Severity | Decision (accept/reject/defer) | Reason |
|---|---|---|---|
| A stall longer than the 75 ms lead usually goes uncounted (the read index is modulo 16) | minor | accept (docs), defer (code) | `docs/input.md` states the limit; a timebase-based underrun count is in the backlog. Owner's check 3 also listens for gaps, not only the counter |
| `docs/third-party.md` still names `engine/ps3/io` | minor | accept | Fixed |
| `info.status[i]` tested as a whole byte | nit | accept | Now `& 1` (connected bit) |
| About 75 ms of sound latency | nit | defer | Follows from the lead of 14; tune with 017 if it is noticeable (backlog) |
| The plan says the clamp is exactly 1.0, the formula gives 32767/32768 | nit | accept | The formula is right; recorded here |
| The implementer's report describes the old `engine/ps3/io/` and `#include_next` | nit | accept | A note at the top of the report |

## Fix plan (if decision = fix)
None: the fixes were made by the main session at triage, and `checks.sh` re-ran afterwards.

## Usage
- Rounds used: 1 of 3.
- Notes on quota cost: one plan review (resumed after a usage limit), one implementation, one code review.
