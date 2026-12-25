---
round: 1
decision: fix
---
# Triage

The review approves. The fixes are small, so the implementer makes them and no second review round follows; the coordinator reads the difference.

| Finding | Severity | Decision (accept/reject/defer) | Reason |
|---|---|---|---|
| No test fails when the ground stays on in a pause, in the select or after the race | minor | accept | A sound that never stops is the fault a player would hate most |
| Two rules for grass and sand are in no hash either | minor | accept | One check |
| `checks.sh` does not see the mixer changed directly | nit | accept | One line |
| Engines can be cut within one frame | nit | reject | It needs two presses 17 ms apart, and gives one small click |
| Comments that are no longer true | nit | accept | Four comment lines; the files come into scope |
| "At least 20 ticks" | nit | accept | One word |
| The report leaves out the limit that counts | nit | accept | One sentence |
| The select at 720x480 with 2 to 4 players | nit | defer | It was so before 052; the docs say 720p |

## Fix plan (if decision = fix)
1. `kart_sound_test`: the ground is heard, then silent in a pause, in the select and after the race; its pitch rises with the speed on both tracks. Plant the review's faults again.
2. The accepted nits. No sample and no hash changes.

## Usage
- Rounds used: 1
- Notes on quota cost: one implementer and one reviewer session, both stopped once by a usage limit.
