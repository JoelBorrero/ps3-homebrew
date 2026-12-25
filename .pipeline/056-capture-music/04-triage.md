---
round: 1
decision: fix
---
# Triage

The review approves. The fixes are small and nearly all in tests, so the implementer makes them and no second review round follows; the coordinator reads the difference.

| Finding | Severity | Decision (accept/reject/defer) | Reason |
|---|---|---|---|
| No test hears the music after a pause | minor | accept | Music that stays quiet or wrong for a whole match is what a player would notice first |
| RESTART is in no script | nit | accept | It fits into the same second start |
| The unit test does not cover all of `adpcm.h` | nit | accept | A few lines |
| `kept_quiet` returns a pointer to a closed file | nit | accept | One line |
| Four people cannot choose P1 and P4 against P2 and P3 | nit | accept, docs only | The third setting goes to the backlog, for the owner's play with four people |
| The README's words on a Mac's compiler | nit | accept | One sentence |
| The limit of the mixer is tested nowhere | nit | defer | It is from 053 and right by reading |
| The names P4 to P8 are in no checked picture | nit | defer | Seen by the review; the script has three pads |

## Fix plan (if decision = fix)
1. The second start goes on after MUSIC ON: RESUME, play, pause, RESTART, play, pause, QUIT TO TITLE. Its sound's hash is compared inside `main.c`, with a line only when it is wrong. Plant the review's five faults again.
2. The accepted nits. No expected file and no picture changes.

## Usage
- Rounds used: 1
- Notes on quota cost: one implementer and one reviewer session; the implementer was stopped once by a usage limit.
