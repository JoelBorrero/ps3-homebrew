---
round: 1
decision: fix
---
# Triage

The review approves. The fix is one line with a case, so the implementer makes it and no second review round follows; the coordinator reads the difference.

| Finding | Severity | Decision (accept/reject/defer) | Reason |
|---|---|---|---|
| m1 A TERM can leave the emulator alive when `timeout` has just started it | minor | accept | It is the fault this ticket is about, and the fix is one line, tried by the review |
| No case has a neighbour folder whose name begins with the pack's | nit | accept | One more link in a case that is there |
| No case sends a second signal, or one after the emulator's end | nit | accept, the second signal only | The emulator that ignores TERM gives the time for it. After the end: only if it needs no luck |
| The `wait` after the loop does nothing | nit | reject | It is harmless, and the new KILL comes after it |
| Size of the test | nit | reject | The review finds nothing without use |

## Fix plan (if decision = fix)
1. `stop` ends the process group of `timeout` with KILL after the wait; the comment and `docs/rpcs3.md` say what is true. The review's stand-in for `timeout` becomes a case.
2. The two nits. Nothing else changes.

## Usage
- Rounds used: 1
- Notes on quota cost: one implementer and one reviewer session.
