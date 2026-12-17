---
round: 1
decision: close
---
# Triage

| Finding | Severity | Decision (accept/reject/defer) | Reason |
|---|---|---|---|
| `check --viewports 3` cannot tell 3 viewports from 4 (the empty quadrant and dividers are never sampled) | minor | accept (docs) | `docs/split.md` now says so; the grey quadrant is checked by eye (owner's check 2, done in RPCS3). Sampling the dividers and the quadrant is in the backlog |
| `video.h` says clears are not limited by `video_set_viewport`, but they do not reset its viewport | nit | accept | Comment fixed: call `video_reset_viewport` before clearing |
| The picture is unproven until the owner's RPCS3 run | nit | accept | Done by the main session: owner's checks 1 to 4 pass (2942 and 3172 samples, 0 failed); 5 (real PS3) waits for HEN |

## Fix plan (if decision = fix)
None: both fixes were made by the main session at triage (docs and a comment), and `checks.sh` re-ran
`ALL CHECKS PASSED`.

## Usage
- Rounds used: 1 of 3.
- Notes on quota cost: one plan review, one implementation, one code review.
