---
round: 1
decision: fix
---
# Triage

The review approves. The fixes are words, comments and two lines of `checks.sh`, so no second review round follows; the coordinator reads the difference.

| Finding | Severity | Decision (accept/reject/defer) | Reason |
|---|---|---|---|
| The levels tests refuse a milder or a slower table | minor | accept, comment only | The limits stay: they hold for this table. The header and check 2 say that another table means new limits |
| "Third place is usual there at first" is wrong | minor | accept | The owner would report normal as too hard |
| Eight faults in what the player sees pass every check | minor | accept, as suggested | Two lines in `checks.sh`, and two more things to look at for the owner. A test of the select is in the backlog since 047 |
| `checks.sh` fails on harmless changes | nit | reject | The file goes away at the close |
| The thumps without their date; `lineup.c` in the file table; 1 race in 20; the 139 s; the wide comment | nit | accept | A few words each |

## Fix plan (if decision = fix)
1. `docs/kart.md:221` and check 5: a beginner is third or last on normal, and third is usual for one who always wins on easy.
2. The headers of the two levels tests, and check 2.
3. `checks.sh`: a line for the `harder[p]` line and one for the `UP DOWN: ` drawing call. Checks 1 and 4: Up gives NORMAL, and after the race the select still shows the level.
4. The accepted nits.

## Usage
- Rounds used: 1
- Notes on quota cost: one implementer and two reviewer sessions.
