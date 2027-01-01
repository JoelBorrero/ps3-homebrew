# Triage

The review requests changes: 0 blockers, 1 major, 5 minors, 7 nits. All are accepted but for one nit. The reviewer looks at the fixes before the complete run.

| Finding | Decision |
|---|---|
| The title on QUIT: the PS menu cannot end the game, and Cross is lost in a late picture | Accepted |
| TIME TRIAL: the others are dead when player 1's controller goes out | Accepted |
| A record is lost when somebody leaves before the result | Accepted: it is stored in the step in which the person finishes |
| PLAYERS stays at 1 after TIME TRIAL | Accepted: TIME TRIAL counts as one where it is used |
| A spare controller cannot take over | Accepted, in the code: an empty place of a player takes one that nobody plays with |
| Faults that no test sees | Accepted, all twelve |
| The shield's dots are one pixel larger | Accepted: `z` is an `int` again |
| The shadow's first column | README's list names it |
| The minute begins with a kart that the computer brings in | Accepted: only a kart that a person drove to the end begins it |
| Frames cover the names on the driver screen | Accepted |
| GO! and names lie over each other in small views | No change. The owner's check 6 looks at it |
| No time for rivals that still drive | Accepted: "-:--.--" |
| What a slower PS3 would show | Accepted, in the docs, with the reviewer's table in short |

## Fix plan
1. `screens.h` and `input.h`: the decisions above. A race that all karts of people leave to the computer must still end.
2. The record: each finish stores once, a helped kart stores nothing, NEW TRACK RECORD! stays on the result as now, and the file is written once per finish at most.
3. The spare controller: it takes over only in a race and its pause, and nobody loses a controller to it. When the first one comes back, it gets a free place or none.
4. Tests: a few lines each in `fjordrally_rules` for the stick, the triggers, a second cup from 0, the points of all eight places, START AGAIN, one kart in TIME TRIAL, equal points, the time on the result, a driver who moves up,
   the way after a single race, each track's own record, and for findings 1 to 5. The views of four players: natively, by a checkpoint or by where each view's camera is. The test keeps clear of its 10 s on a busy Mac.
5. Plant the twelve faults and the five old behaviours once each, and see them caught.
6. `docs/fjordrally.md`, README and the report.

## Round 2
The review approves: 0 blockers, 0 majors, 2 minors, 3 nits. Small fixes, no new round, then the complete run.

| Finding | Decision |
|---|---|
| A controller lands in the place of a player who has finished | Accepted, as proposed: a finished player's controller is a spare one too |
| Six faults that no test sees | Accepted, all six |
| The file is written in the race | No change. The owner's check 5 looks for a jerk |
| Controller 1 out for a moment on the driver screen | No change. It is the price of the fix |
| README, "Controllers" | Accepted if a sentence is wrong |
