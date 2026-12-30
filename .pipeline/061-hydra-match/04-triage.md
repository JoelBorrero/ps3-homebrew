# Triage

The review approves: 0 blockers, 0 majors, 2 minors, 5 nits. No new round; small fixes, then the complete run.

| Finding | Decision |
|---|---|
| All four are out: a fifth person can do nothing | Accepted |
| Faults that no test sees | Accepted, all six rows |
| "AFTER 2 OF 3" shows the match, the heads the round | Accepted: when the board shows all points, the one who leads grins |
| `hydra_match` can pass 10 s on a very busy machine | No change. The complete run gives it 60 s |
| Two people's presses count as the two presses | No change. It is what the plan says |
| Four characters do not fit on the board | No change. Such points do not happen |
| The time of `hydra_frames` | The report gets it: 219 s of 300 |

## Fix plan
1. When nobody plays, START of a controller that the pause does not name frees the named heads, and it takes one, as START of a player does today. The same on a board.
2. The grin follows the board that is shown.
3. `hydra_match`, a few lines each in cases that are there: `out` after the menu; `person_won` after a computer took over; the controller with the head's own number takes the named head; one board only after round 1;
   the jingle and the place of the menus' tune at the end of a match; `music.last` without the effects. Plant each fault once and see it caught.
4. `docs/hydra.md` and the report where they say otherwise.
