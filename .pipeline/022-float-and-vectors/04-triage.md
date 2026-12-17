---
round: 1
decision: close
---
# Triage

| Finding | Severity | Decision (accept/reject/defer) | Reason |
|---|---|---|---|
| `FSQRT` inlined into a chunk with a single site calls libm's `sqrt`, so the big-endian lane fails to link | major | accept | Fixed by the main session: `f_sqrt` in `runtime.c` is `noinline`, so its guard keeps every compiler from calling `sqrt`. `checks.sh` gains check 4c: a single-site `FSQRT` program, built the lanes' way, links on PowerPC with no `-lm` and has no `sqrt` reference on host `gcc` or `ppu-gcc` |
| `MVNI` would print as `movi` in `--stats` | nit | defer | No `MVNI` entry is on the list; in `backlog.md` |

## Fix plan (if decision = fix)
None: the fix was small and made in triage; `checks.sh` then printed `ALL CHECKS PASSED`, with the lanes at 18 and 17.

## Usage
- Rounds used: 1 of 3
- Notes on quota cost: the code review stopped once on the 5-hour limit and was resumed.
