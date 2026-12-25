---
round: 1
decision: fix
---
# Triage

The review approves. The fixes are small, so the implementer makes them and no second review round follows; the coordinator reads the difference.

| Finding | Severity | Decision (accept/reject/defer) | Reason |
|---|---|---|---|
| The picture's test does not see a map upside down or layers in the wrong place | minor | accept | Two short checks; also the ground's reach and the kerbs' place, which the review's faults showed |
| No check sees `main.c` draw the wrong track | minor | defer | The backlog's entry "From 047" gets a line; the owner's check 2 shows it at once |
| The cuts test does not say what it leaves out | nit | accept | One sentence |
| "The last one that fits" in low views | nit | accept | The comment only |
| `docs/kart.md` names only 720x480 | nit | accept | Say "views under 340 pixels high" |
| A comment line of 201 characters | nit | accept | Wrap it |

## Fix plan (if decision = fix)
1. `kart_scene_test`: y of the map's first dot, the finish line near point 0, kerbs beside the asphalt, the ground around the whole track. Plant each of the review's four faults again.
2. The accepted nits.

## Usage
- Rounds used: 1
- Notes on quota cost: one implementer and one reviewer session.
