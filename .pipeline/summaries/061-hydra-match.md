---
status: done
base_sha: 4e7e751b2e66d8d801d36526d0d18ff343882874
rounds: 1 of 3
---
# 061: Hydra Harmonics, a match over several rounds

**Goal:** a round becomes a match with a winner, and everybody finds their own notes, also with a red-green weakness.

## Why
060 left these open: one round has no story, green and yellow notes look alike for some players, and a few cases had no test.

## What changed
- **A match of 1, 3 or 5 rounds,** 3 preset. The points add up, and the last round counts double. Ending a match early takes two presses.
- **A mark for each head** on its notes, its neck and its sign: heart, clover, diamond or star.
- **Controllers:** the pause names every controller that was pulled out. The points stay with the head. When all four are out, START of another one takes a head.
- **Sound:** a pause, MUSIC OFF and the end fade the tune in 30 ms instead of cutting it.
- **An icon** for the package. `docs/hydra.md` describes all of it. `translator/` and `engine/` did not change.

## Decisions
- The last round counts double, so that a match stays open to its end. Equal points share the win.
- The winners stay on the screen for at least three seconds.
- The one who leads the board that is shown grins, not the winner of the last round.
- The floor's strip is as wide as the screen: 0.6 ms less work a picture, which pays for the marks.

## Deferred (backlog, "From 061")
- More tunes; the owner's checks; the short time left for `hydra_frames`; complete runs on a busy Mac.

## Lanes and results
- `tools/checks.sh 061-hydra-match`, complete, ended ALL CHECKS PASSED in 51 minutes on a06c6e0, on the fourth try: host 72 passed, switch-host 19, switch-ps3-emulator 16, tools' tests 4 of 4, 0 failed.
  big-endian and ps3-emulator were not run as lanes: they compile no changed file. The ticket's own check plays the rules on a big-endian CPU.
- **Three complete runs before it failed**, in 8, 11 and 6 jobs. All were time limits while other work loaded the Mac, but for one test of `rpcs3_run` that looked for a process that was gone. No job printed a wrong result.
  No limit and no test was changed for the fourth.
- Estimated speed: 9.7 ms for the slowest picture, 6.1 to 6.3 ms on average in play (060: 10.0 and 6.7 to 6.9).
- The review played 373 whole matches with random presses and nearly 30,000 pulled controllers: no hang, no lost points.
- Not tested: a real PS3, and people playing a match.

## Owner's checks and results
Check 1 was answered after the close; the others are open. Handed over 2027-01-01: Hydra Harmonics 01.02. On 01.01 the owner kept the tune, found the bites on the beat and EASY right.
1. A match of 3 rounds with friends: is it clear who leads, that the last round counts double, and who won? Is 3 the right preset?
   Result (2027-01-01, 01.02): it is clear who leads and who won, and 3 rounds are the right preset.
2. Is the wait between two rounds too long or too short?
3. Do you see the marks from the sofa? Do they disturb somebody who does not need them?
4. Pull two controllers out at once and put them back in the other order: whose head and points does each one get?
5. Is there a click when you pause, go on, or turn the music off?
6. The icon in the PS3's menu and in RPCS3's list:
7. The work-time lines from the log:

## Plan doc update
The online doc gets the same changes as `docs/plan.md`: this ticket's row and "Where we are".
