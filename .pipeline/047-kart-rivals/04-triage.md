---
round: 1
decision: fix
---
# Triage

The review approves. The fixes are small, so the implementer makes them and no second review round follows; the coordinator reads the difference.

| Finding | Severity | Decision (accept/reject/defer) | Reason |
|---|---|---|---|
| A diagonal stick changes driver and level again and again | minor | accept | A player meets it, and it leaves a criterion partly met |
| Only the hashes check that rivals take the short way round | minor | accept | The table will be tuned after the owner's play, and the outputs recorded again |
| `docs/kart.md` conflicts with main | minor | accept | The coordinator keeps both sentences at the merge |
| The cost is a mean | nit | accept | One sentence |
| A rival that never finishes counts as slow | nit | accept | One line |
| The doc's table leaves out who was cut off | nit | accept | One sentence |
| `levels.c` ends with 0 after `NOT FINISHED` | nit | reject | It is run by hand |
| `count` in `checks.sh` is global | nit | reject | Harmless |
| An early START leaves no `race over` on the TTY | nit | accept | One sentence |

## Fix plan (if decision = fix)
1. The step of a stick (last direction, new direction, press) moves to `lineup.c`; a press counts only from the centre. `kart_lineup` tests a trembling diagonal.
2. `kart_bot` checks that the closed line is shorter than the centre line and that no `line` is beyond `BOT_EDGE`.
3. The accepted nits.

## Usage
- Rounds used: 1
- Notes on quota cost: one implementer and one reviewer session.
