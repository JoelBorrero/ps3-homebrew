---
round: 1
decision: close
---
# Triage

| Finding | Severity | Decision (accept/reject/defer) | Reason |
|---|---|---|---|
| An ESC inside an unfinished CSI does not start a new sequence | nit | accept | In `STATE_CSI`, ESC goes to `STATE_ESC` and CAN/SUB abort; `nx_console_test` checks it |
| `NXHELLO_TEST_FRAMES` is not a dependency of the objects | nit | accept (doc) | The Makefile says to run `make clean` between normal and test builds; the lane and checks use fresh folders |
| The first frame-time window includes start-up | nit | defer | Recorded in the report and the backlog; the median is unaffected |

## Fix plan (if decision = fix)
None: fixed by the main session at triage; `checks.sh` re-ran (ALL CHECKS PASSED), and the RPCS3 check on the Mac
passed (13600 of 13600 samples, START exits, about 20 ms a frame).

## Usage
- Rounds used: 1 of 3.
- Notes on quota cost: one plan review, one implementation (resumed once after the usage limit), one code review.
