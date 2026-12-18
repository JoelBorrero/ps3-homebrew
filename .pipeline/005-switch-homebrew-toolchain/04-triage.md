---
round: 1
decision: close
---
# Triage

| Finding | Severity | Decision (accept/reject/defer) | Reason |
|---|---|---|---|
| A relative `<dir>` fails when `CDPATH` is exported | minor | accept | `CDPATH= cd -- "$1" > /dev/null` in `tools/switch-build.sh` |
| The libnx row omits the BSD-licensed headers from FreeBSD | minor | accept | Row updated; the hello world links none of that code |
| The libnx copyright line was not read from a file | nit | accept | Row now says so instead of quoting it |
| Two checks cannot fail on OrbStack; the checks' readelf run lacks `--pull=never` | nit | accept (partly) | `--pull=never` added; the two checks stay, and the script's `--user` and `--pull=never` are grepped, which is what they guard |

## Fix plan (if decision = fix)
None: fixed by the main session at triage; `checks.sh` re-ran.

## Usage
- Rounds used: 1 of 3.
- Notes on quota cost: one plan review, one implementation, one code review.
