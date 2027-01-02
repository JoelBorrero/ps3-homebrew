---
status: done
base_sha: 939b38f15bffa496cda0a50cde788a27ae145ccf
rounds: 1 of 3
---
# 063: Mallard, ducks against snowmen

**Goal:** the sixth translated game: one to four ducks run around a park and slap snowmen for 60 seconds.

## Why
The next game for several players on one screen, from the same open-source collection as Hydra Harmonics (MIT). Its code is short and its rules are quickly learnt.

## What changed
- **The whole game:** matches of 1, 3 or 5 rounds with a winner, computer ducks on EASY, NORMAL and HARD, controllers that join during a round.
- **Only code comes from upstream** (`third_party/mallard/`, 10 unchanged files). Its pictures, tunes, sounds and fonts have no clear licence or maker, so all of them were left out.
- **All pictures, tunes, sounds and screens are new,** made by scripts in `ports/mallard/`. Each duck has a mark (heart, clover, diamond, star), so that nobody needs the colours.
- `docs/mallard.md` describes all of it. Hydra, `ports/libdragon/`, `translator/` and `engine/` did not change.

## Decisions
- A snowman needs two slaps and gives 2 points. A slapped duck loses 1 point to the other.
- A slap that hits nothing costs a person 0.4 s. Without that, tapping all the time won everything (found by the plan's review).
- Ducks that got stuck in each other, a fault of upstream's, can walk out again.
- START does not pause in a round's first half second, and HOW TO PLAY waits half a second for its buttons: two people may both press START.

## Deferred (backlog, "From 063")
- Knock-back, other snowmen, a second park, another tune; one shared copy of four files with Hydra; `hydra_frames` in the first complete run.

## Lanes and results
- `tools/checks.sh 063-mallard`, complete, ended ALL CHECKS PASSED in 45 minutes on d12d988, on the second try: host 75 passed, switch-host 21, switch-ps3-emulator 18, tools' tests 4 of 4, 0 failed, no second try of a job.
  big-endian and ps3-emulator were not run as lanes: the plan does not name them. The ticket's own check plays the rules on a big-endian CPU.
- **The first complete run failed** in five jobs of other games; all of this ticket passed. Four translations ran out of time at a load of 23 to 43. All passed alone, one of them on the second attempt.
  The fifth, `hydra_frames`, had its whole output and had not ended at its limit. **That is not explained.** It ended in all 11 runs since. No test, limit or tool was changed.
- Strength, by models: a clumsy player wins 60 % on EASY, an average one 75 % on NORMAL, one who slaps at once 46 % on HARD.
- Estimated speed, slowest picture: 4.1 ms. The review's 8.4 million pictures of random play found no crash and no lost point.
- Not tested: a real PS3, and people playing it.

## Owner's checks and results
Open at the close. Handed over 2027-01-01: Mallard 01.01.
1. A whole match to the winner's board. Is it clear on EASY without help, and can you win it? Is NORMAL a good fight?
2. Is it fun after three matches? What do you miss most?
3. Do you find your own duck at once, from the sofa, also with four players?
4. The tunes: pleasant, also after five rounds? Do they remind you of a tune you know? Do the last ten seconds feel faster?
5. Is the slap's sound right, or too much with four ducks?
6. PS3, two to four pads: join in a round, pull one out and put it back.
7. MUSIC OFF, leave the game, start it again: it stays silent. The icon in the menu.
8. The work-time lines from the log:
9. A slap that hits nothing costs 0.4 s: fair, or annoying? Does the duck that shakes its head say it?

## Plan doc update
The online doc gets the same changes as `docs/plan.md`: this ticket's row and "Where we are".
