---
status: approved
ticket: 058
base_sha: 0fed76b1b2ccf505d565c25639f6c8e64c7ddb40
lanes: host, big-endian, ps3-emulator
round: 1
---
# 058: Easier rivals in the kart racer

## Goal
A new player's first race is one they can win or nearly win. Everybody sees the rivals' level before the race and in the results.

## What the evidence says
**The owner's log (measured).** First race: HAYFIELD, NORMAL, 4th in 1:16.53; the rivals took 61.8 to 69.5 s. Second race: COPPER QUARRY, EASY, left in lap 2. The end of lap 1
there is only known to about a second: 31 s after GO.

**The same races with the models (measured, native runs on copies).**
- The modelled beginner with the first race's seed also finishes 4th, in 76.53 s. The owner drives like that model, whose mean is 76.7 s.
- With the second race's seed the beginner ends lap 1 after 31.5 s, 2.6 s behind the first rival, and finishes 2nd, 6.6 s behind.
  That is the model. The owner ended lap 1 after 30 to 32.5 s, 2nd or 3rd against that seed's rivals (28.8, 31.5, 35.7 s), and the place at leaving is unknown. The owner has not finished a race on EASY yet.
- On today's easy the beginner wins 7 of 60 races and is 2nd in 44. With slips of 0.5 s it is 3rd or 4th in 56 of 60. "Easy is too hard" is right, apart from the wrong preset.

**Three levels are enough.** The new easy is slower. Normal moves down, or a player who always wins on easy would be last on normal. Hard stays.

| Level | Paces | Shares | Swing | Offset | Ahead |
|---|---|---|---|---|---|
| Easy, today | 24.5, 22.5, 20.0 | 40, 20, 0 | 2.0 | 2.0 | 11 |
| **Easy, new** | **23.0, 20.0, 18.0** | **30, 15, 0** | **4.0** | 2.0 | 11 |
| Normal, today | 28.5, 27.2, 26.0 | 70, 45, 20 | 2.0 | 1.5 | 12 |
| **Normal, new** | **28.0, 25.8, 23.6** | **60, 40, 20** | **2.5** | 1.5 | 12 |
| Hard | not changed | | | | |

Places 1 to 4 in 60 races, `levels.c` (measured):

| | HAYFIELD today | HAYFIELD new | COPPER QUARRY today | COPPER QUARRY new |
|---|---|---|---|---|
| Easy: rivals' mean times | 73, 80, 91 s | 79, 90, 101 s | 87, 94, 107 s | 94, 106, 120 s |
| Easy: beginner | 7, 44, 9, 0 | 40, 20, 0, 0 | 8, 44, 8, 0 | 47, 13, 0, 0 |
| Easy: beginner, slips of 0.5 s | 0, 4, 43, 13 | 4, 41, 14, 1 | 0, 3, 44, 13 | 2, 38, 20, 0 |
| Easy: beginner, slips of 0.75 s | 0, 0, 0, 60 | 0, 0, 6, 54 | 0, 0, 0, 60 | 0, 0, 5, 55 |
| Easy: a rival within 50 units of the beginner | 74 % | 57 % | 69 % | 42 % |
| Normal: rivals' mean times | 62, 65, 69 s | 64, 69, 76 s | 74, 78, 82 s | 76, 81, 90 s |
| Normal: casual (64.3 s, 76.4 s) | 5, 37, 16, 2 | 16, 43, 1, 0 | 6, 39, 14, 1 | 27, 32, 1, 0 |
| Normal: beginner | 0, 0, 0, 60 | 0, 0, 17, 43 | 0, 0, 0, 60 | 0, 0, 25, 35 |

- Seeds 60 to 119 give the same picture: the beginner wins 37 and 42 of 60.
- The model with slips of 0.75 s (111 s) is still last 9 times in 10. A slowest rival that it beats more often is cut off by the 60 s when a casual player wins, and `kart_levels_track2_test` fails.
- A wide table with the old swing gave only 2 passes in 12 races; `kart_levels_test` asks for 12. The larger swing gives 27.
- No rival waits or gets extra speed: the table does it.

**The 60 seconds stay.** On the new easy all beginners finish, and the slowest model finishes 60 and 59 of 60. On hard it finishes only 48 and 31, but it does not belong there.

**The preset is EASY, and it is not saved.** The music's choice is not kept after the game is left either: both stay between races only, and the game writes no settings file. Saving both would be a
ticket of its own. Each start on EASY also suits a console that several people use.

**Down on EASY gives HARD today**, because the choice goes round. That is a trap for a player who wants it easier, so it stops at both ends.

## Non-goals
- A fourth level, a change to hard, rivals that wait, saving settings, the 60 seconds, the race's rules.
- The frame time. The log shows 17 to 20 ms for most of the race and 25 ms once, on a loaded Mac. What follows: it is above 16.7 ms, it says nothing about a real PS3, and a measurement on an idle Mac comes first.

## Acceptance criteria (testable)
- [ ] The level table is the one above. The `hard:` lines of both `kart_levels` outputs are the base's.
- [ ] `levels.c`, both tracks, 60 races each: on easy the beginner wins 30 or more and is never 3rd or 4th; with slips of 0.5 s it is 1st or 2nd in 36 or more and last in 3 or fewer. A rival is within 50 units of the
  beginner in 40 % of the time or more.
- [ ] `levels.c`: on normal the casual model is 1st or 2nd in 50 or more, and the beginner is not last in 12 or more.
- [ ] `kart_levels_test`, both tracks, 12 seeds: beginner on easy wins 6 or more; with slips of 0.5 s 1st or 2nd in 6 or more; beginner on normal not last in 3 or more. Today: 2 and 3; 0 and 1; 0 and 0. New: 9 and 11; 10 and 11; 5 and 8.
- [ ] Every older check of the kart tests still passes, with its limit unchanged.
- [ ] The first select after the start shows EASY. Up and down stop at HARD and EASY. A confirmed player, or 4 players, change nothing.
- [ ] With 1 to 3 players each view shows `RIVALS <level>` during the countdown and in the results, on no other text, at 1280x720 and 720x480. With 4 players it is not shown.
- [ ] In a view under 340 pixels high the select shows the level beside the portrait, inside its own view.
- [ ] `kart_rivals_frames` draws no more frames than today (418), and prints the four hashes of the host tests.

## Files in scope
- `game/kart/src/bot.c` - the two rows of the table.
- `game/kart/src/lineup.c`, `game/kart/include/kart/lineup.h` - `lineup_next_level(level, levels, players, ready, step)`, like `lineup_next_track`, but it stops at the ends.
- `apps/kart/source/main.c` - the preset, the call, the texts, 54 ticks a frame in the rivals test, the header comment.
- `tests/host/kart_lineup_test.c` - the new rule. `tests/host/kart_levels_test.c`, `kart_levels_track2_test.c` - the three new checks, and the loop also ends when the race is over.
- `tests/kart/models.h` - its comment only: one race of the owner is now measured.
- `tests/ps3-emulator/kart_rivals_frames/Makefile` - its comment (48 ticks).
- Expected outputs that change: `tests/host/kart_{bot,bot_track2,levels,levels_track2,lineup,sound}_test.expected`, `tests/big-endian/kart_{bot,bot_track2,sound}.expected`, `tests/ps3-emulator/kart_rivals_frames.expected`.
- `docs/kart.md` - the select, the HUD, the race's longest times, the tables, and `kart_sound` in the list of what to record again: it is missing there.

## Steps
1. `kart_levels_test`: end the loop on `RACE_OVER`. Today it runs for ever when the 60 s cut a rival off (seen with a slower table), so the lane would only say timeout. Add the three checks and see them fail on the old table.
2. Change the table. Run `levels.c` and compare with the criteria.
3. `lineup_next_level` with its test, then `main.c`:
   - The select reads each pad's direction once a frame into an array, also for players who are ready, and uses it for the driver and for the level: `direction_press` keeps the stick's last direction, so a second call in a frame
     returns the centre.
   - The select, low views: `UP/DN`, `RIVALS`, `EASY` in three lines right of the portrait (x = middle + 72, y = panel + 74), where the map is in high views; it mirrors `SQUARE MUSIC ON`.
     For a player who is ready the first of the three is empty, as `UP DOWN: ` goes away in high views. The old line below, which lies outside such
     a view, goes away there. High views stay as they are.
   - Countdown: `RIVALS EASY`, scale 2, centred at cy + 12, under the number, until GO disappears. Nothing new during the race.
   - Results: `RIVALS EASY`, scale 2, at cy - 12, between the heading and `START: RACE AGAIN`, which moves to cy + 8. The four places stay at cy + 32.
4. 54 ticks a frame in the rivals test: about 411 frames, estimated from native tick counts; the numbers and GO last 60 ticks each, so 60 is the most it may be. The emulated ticks grow by 11 %.
5. Record the outputs, update the docs, run the lanes one at a time.

**Can be done while the owner's test runs:** steps 1 to 3 with native runs, and the docs. **Must wait for the coordinator's word:** every container: the PS3 build, the big-endian and emulator lanes, the complete run.

## Faults to plant (each must fail a check, then is taken back)
1. The old easy row: `kart_levels_test`, beginner on easy.
2. The old normal row: `kart_levels_test`, beginner on normal.
3. Easy's swing back at 2.0 with 17.0 as the slowest pace: the passes.
4. `lineup_next_level` goes round, or ignores `ready`, or works with 4 players: `kart_lineup_test`.
5. The preset NORMAL; the level left out of the countdown only, of the results only, and of low views; the directions read twice: `checks.sh`.

## Edge cases
- A player joins in the countdown: with the 4th, the level's line goes away.
- Two players press up and down in one frame: player by player, stopping at each end.
- On easy at COPPER QUARRY the third rival can be left without a time (`-:--.--`): in 8 of 120 races for the expert, 5 for the good model, 1 for the casual one. START works as always.
- The table is whole numbers, so all machines have the same race. Byte order: nothing new.
- The replay has no rivals: `kart_frames.expected`, its race hash and its sound hash must not change.

## Lanes and checks
`checks.sh` has the ticket's own checks. Complete run: `PRIVATE_WORDS=<word list> bash tools/lanes-container.sh --whole 'bash tools/checks.sh 058-easier-rivals'`, pass: `ALL CHECKS PASSED`.
- host: `bash tools/host-lane.sh`, 0 failed.
- big-endian: `bash tools/big-endian-lane.sh`, 0 failed.
- ps3-emulator: the three kart tests, 0 failed. The seconds of `kart_rivals_frames` go in the report beside the base's (189 to 275 s in earlier runs, build included).
- The switch lanes compile no changed file.
- No lane sees the texts. The implementer computes the text boxes for 1 to 3 views at both sizes in a scratch program and reports that none overlap.

## Checks for the owner
RPCS3 with the keyboard is enough.
1. The first select says RIVALS EASY. Down stays on EASY, Up gives NORMAL.
2. One whole race on EASY on each track, without practice: place and time. Is a rival near you, or is it lonely?
   1st or 2nd on both: the table stays. 3rd or worse on both: a slower table. A win with nobody in sight for most of the race: a milder one, paces 23.7, 21.2 and 19.0 with swing 3.0.
   Another table also means new limits in the two levels tests.
3. Do the slowest rivals look like drivers, or silly?
4. The level is seen in the countdown and in the results, and is not in the way. After the race the select still shows the level you chose.
5. After an easy win, one race on NORMAL. A beginner is 3rd or last there, and 3rd is usual for one who always wins on EASY: neither is a sign that it is too hard. Not hopeless?

## Decisions for the owner
None before the start. Check 2 decides whether the table stays.
