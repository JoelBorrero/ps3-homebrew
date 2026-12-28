---
status: done
base_sha: 0fed76b
rounds: 1 of 3
---
# 058: Easier rivals in the kart racer

**Goal:** a new player's first race is one they can win or nearly win, and everybody sees the rivals' level.

## Why
The owner played 01.05 on 2026-12-28 and found easy too hard. The log shows that the first race ran on NORMAL, the preset level: 4th in 1:16.53. The modelled beginner drives that race in 76.53 s and is 4th too.
On the old easy it won 7 of 60 races.

## What changed
- **The level table** in `game/kart/src/bot.c`: easy and normal are slower, hard is as before. In 60 races on each track the beginner wins 40 and 47 on easy and is otherwise second.
- **EASY is the preset level**, and up and down stop at both ends: down on EASY no longer gives HARD (`lineup_next_level`).
- **`RIVALS <level>`** stands under the countdown and in the results with 1 to 3 players, and beside the portrait in low views of the select.
- `kart_levels_test` has three new checks for a beginner. The rivals test in RPCS3 runs 54 ticks a frame, 411 frames instead of 418.

## Decisions
- Three levels stay, no rival waits for a player, and neither the level nor the music is kept after the game is left.
- The 60 seconds after the first finisher stay: on easy every beginner gets to the end.
- The price: the beginner is alone for more than half of the last lap. A milder table is named below.

## Deferred (backlog, "From 058")
- A test of the select, and new limits in the levels tests if the table changes again.

## Lanes and results
- `tools/checks.sh 058-easier-rivals`, complete, ended ALL CHECKS PASSED in 17 minutes on 2da03bd: host 69 passed, big-endian 46, ps3-emulator 3 (12 left out by `PS3_TESTS`), tools' tests 4 of 4, 0 failed.
  The two switch lanes compile no changed file and were not run.
- The review ran the real select and texts natively: 296,986 pictures of the select and 4,000 races, 0 wrong. Eight faults that it planted in them pass every check; two of them are now caught.
- Not tested: a real PS3, a real controller in the new select, and a person on the new easy.

## Owner's checks and results
Open at the close. Handed over 2026-12-28: Kart Racer 01.06. RPCS3 with the keyboard is enough.
1. The first select says RIVALS EASY. Down stays on EASY, Up gives NORMAL:
2. One whole race on EASY on each track: place and time, and is a rival near you or is it lonely?
   1st or 2nd on both: the table stays. 3rd or worse on both: a slower one. A win with nobody in sight for most of the race: a milder one, paces 23.7, 21.2 and 19.0 with swing 3.0:
3. Do the slowest rivals look like drivers, or silly?
4. The level is seen in the countdown and in the results, and is not in the way. After the race the select still shows the level you chose:
5. After an easy win, one race on NORMAL. A beginner is 3rd or last there; that is no sign that it is too hard. Not hopeless?

## Plan doc update
The online doc gets the same changes as `docs/plan.md`: this ticket's row and "Where we are".
