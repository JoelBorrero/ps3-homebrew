---
verdict: PLAN_OK
round: 1
---
# 058: plan review

The new table is right, and I would build the plan. Its numbers hold with other seeds, slower players and other driving. 0 blockers, 0 majors, 5 minors, 7 nits. The minors are small changes to the plan and `checks.sh`; fold them in before the code.

"Measured" is mine: native runs on copies, one processor, seeds that the planner did not use (7000 to 7099) unless noted. The players are the models of `models.h` with other numbers. No container and no emulator ran.

## The proof
**Is one race of the owner enough?** For the choice, yes: the table does not depend on the owner being exactly the beginner model. For "the table stays", no: that needs check 2. Places 1 to 4 in 100 races on easy, measured:

| Player (HAYFIELD time) | HAYFIELD today | HAYFIELD new | COPPER QUARRY today | COPPER QUARRY new |
|---|---|---|---|---|
| Beginner (76.6 s) | 7, 76, 17, 0 | 68, 32, 0, 0 | 11, 78, 11, 0 | 75, 25, 0, 0 |
| 5 % slower (80.6 s) | 0, 37, 63, 0 | 22, 77, 1, 0 | 0, 43, 57, 0 | 28, 71, 1, 0 |
| 10 % slower (84.6 s) | 0, 5, 89, 6 | 2, 89, 9, 0 | 0, 7, 87, 6 | 2, 92, 6, 0 |
| Slips of 0.5 s every 16 s | 0, 42, 58, 0 | 36, 61, 3, 0 | 2, 39, 58, 1 | 29, 70, 1, 0 |
| Slips of 0.5 s every 5 s | 0, 0, 41, 59 | 0, 36, 50, 14 | 0, 1, 30, 69 | 0, 25, 60, 15 |
| Flat out in bends, slips every 8 s | 29, 42, 29, 0 | 62, 36, 2, 0 | 21, 52, 24, 3 | 63, 34, 3, 0 |
| Late thumb (28 ticks, not 20) | 9, 77, 14, 0 | 69, 31, 0, 0 | 10, 78, 12, 0 | 75, 25, 0, 0 |
| Outside line, wanders more | 0, 52, 48, 0 | 27, 72, 1, 0 | 2, 35, 60, 3 | 37, 61, 2, 0 |

**The owner's laps, from the log.** Lap 1 about 25 to 26 s, lap 2 about 26 to 28 s, lap 3 about 23.5 to 25 s, with a pause of almost 2 minutes in lap 3 that the race clock does not count. The model's laps are 24.4 to 27.2 s.
So the total fits, and the owner may already have been getting faster.

**A player who gets better**, 120 races each, HAYFIELD (COPPER QUARRY is the same picture):

| | New easy | New normal | Today's normal |
|---|---|---|---|
| Race 1, a few slips (80.5 s) | 37, 81, 2, 0 | 0, 0, 18, 102 | 0, 0, 0, 120 |
| Race 2, none (76.6 s) | 76, 44, 0, 0 | 0, 0, 54, 66 | 0, 0, 0, 120 |
| Race 3, 5 % faster (72.8 s) | 115, 5, 0, 0 | 0, 8, 97, 15 | 0, 0, 4, 116 |
| Later (69.7 s) | 120, 0, 0, 0 | 0, 33, 86, 1 | 0, 2, 56, 62 |

**Would a smaller change do?**
- **Only the preset EASY:** no. The beginner wins 7 to 11 of 100, and one who is 5 % slower is mostly 3rd. It takes away most last places, but not "easy is too hard".
- **Preset and the easy row, normal as today:** no. A player at 69.7 s wins every easy race and is then last in more than half of the normal ones. The normal row costs no extra file except the sound test's outputs.
- **A smaller swing on easy:** possible, but not better. With 3.5 all criteria hold too, places and nearness are about the same, and the slowest rival crawls a little less (3.2 % and not 4.5 % of the time under 14 units a second).

## Is easy still a race?
Yes for the beginner, less than today. No for the casual model, but it was none before either.
- **Alone** (no rival within 50 units), laps 1, 2 and 3. Beginner on HAYFIELD: 10, 45, 60 %, today 2, 19, 44 %. On COPPER QUARRY 15, 54, 65 %, today 5, 26, 46 %. The longest time alone is 27 s and 37 s on average, today 16 s and 22 s.
  The start is a race, the last lap mostly is not. When the beginner wins, it is by about 3.4 s and 4.3 s.
- **Casual model:** always wins, by 14 s and 16 s (today 8 s and 10 s), and is alone from lap 2 on. It belongs on normal, where it is 1st or 2nd in 98 of 100.
- **Looks:** no rival stands still or leaves the road. The lowest speed is 11.3 units a second (today 15.3; top speed is 30). In 3 of 10 races one rival stays under 14 for 5 s or more. The beginner had such a rival within 50 units for 2 s or more in 0 of 240 races.
  Only a very slow player sees it often. Check 3 is the right question.
- **Bunching:** three rivals within 12 units 0.4 % of the time (today 0.1 %). Contacts go down, from 79 to 63 a race.

## Checked and found right
- **The planner's tables:** the same places for the new easy with seeds 0 to 59 (beginner, and slips of 0.5 s), and the same 9 and 11, 10 and 11, 5 and 8 in the tests.
- **The three new checks can fail and have a margin.** Written as a prototype: the old easy row fails two of them on both tracks, the old normal row the third. The nearest margin is 5 against 3.
- **The passes:** swing 2.0 with 17.0 gives 2 passes in 12 races and fails. Swing 2.0 alone also fails (10 of 12).
- **The end on `RACE_OVER` is right.** `race_step` returns before it counts the tick, so `TOO_LONG` never comes. With the new end a cut-off rival counts as missing and fails "every rival finished": seen with 17.0 on COPPER QUARRY. `kart_bot_test` has this end already.
- **The bot and sound tests pass** with the new table. Only the files in the plan's list change. The least time left before the 60 s cut in `kart_bot_test` is 16.9 s and 11.2 s (today 26.6 and 22.2).
- **The texts.** I computed all boxes for 1 to 3 views at 1280x720, 720x480 and 720x576, with names of 16 letters, `NORMAL`, GO, the pause, the results and the frame counter. No new text touches another or leaves its view.
  What overlaps today stays: long names in a quadrant at 480 lines, `PAUSED` on the number, the last place on the frame counter with 2 views at 480 lines. `TIME LEFT` is never on screen together with the new line.
- **54 ticks a frame loses no check.** The numbers and GO last 60 ticks each, so each is still drawn once, and the join still falls in the countdown. 60 is the most it may be.
- **The stop at both ends.** A held stick is one press. The level stays after a race and after going back.

## Minors
- **m1. Planted fault 5 passes `checks.sh`.** `checks.sh`, "What no lane can see": it asks for one `"RIVALS %s"`. Failing scenario, tried with the grep lines: a `main.c` with the text in the countdown and not in the results is accepted, and no lane sees it.
  **Change:** ask for each drawing call, for example one `add_centred` with `cy + 12` and one with `cy - 12` for this line, and one for the moved `START: RACE AGAIN` at `cy + 8`. Name both texts in fault 5.
- **m2. The stick can stop changing the level.** Step 3, `main.c:856-890`. `direction_press` keeps the stick's last direction, so a second call for the same pad in one frame returns the centre. Failing scenario: the new call before the loop asks for the directions, the loop asks again for the driver:
  the D-pad works and the stick changes only one of the two. No lane sees it. **Change:** the plan says that each pad's direction is read once a frame into an array, also for players who are ready, and used for both.
- **m3. Low views tell a ready player to press UP/DN.** Step 3 and the last grep. High views drop `UP DOWN: ` after confirming (`main.c:696`), because it does nothing then. Failing scenario: 2 players at 720x480, one has confirmed, reads `UP/DN RIVALS EASY` and presses in vain. `SQUARE MUSIC ON` is no model for this: Square works after confirming.
  **Change:** leave the first line empty for a ready player, and let the grep allow it.
- **m4. "So the owner was not last on easy" says too much.** "What the evidence says". 2nd place and 6.6 s are the model's. From the log, the owner ended lap 1 after 30 to 32.5 s; that seed's rivals need 28.8, 31.5 and 35.7 s. So 2nd or 3rd then, and unknown when the owner left, about 14 s later.
  The owner has never finished a race on EASY. **Change:** say that. The choice of the table does not need the stronger sentence.
- **m5. The owner's checks do not say what result means what.** Checks 2 and 5. Failing scenario: the owner wins on easy, is 3rd or 4th on normal, and reports "normal is too hard", though the table gives just that: a player who wins 96 % on easy is 3rd in 4 of 5 on normal, and the beginner is last in half.
  **Change:** check 5 says that 3rd is expected. Check 2 says what follows: 1st or 2nd on both tracks, the table stays; 3rd or worse on both, a slower table; a win with nobody in sight for most of the race, the milder one (23.7, 21.2, 19.0 with swing 3.0: beginner 35, 65, 0, 0 and 41, 59, 0, 0).

## Nits
- The rivals test's base seconds are known, from the logs of eight earlier runs: 189 to 275 s for the whole job, build included, 260 s in 057. The limit of 300 s counts the emulator only. The new test has 411 frames, not about 413.
- A rival without a time is not only the expert's: on COPPER QUARRY 8 of 120 races for the expert, 5 for the good model, 1 for the casual one. None on HAYFIELD.
- "40 % of the time or more" leaves 2 points on COPPER QUARRY (42 %), and `levels.c` counts from lap 2 only. The seeds are fixed, so it cannot flicker.
- The header of `kart_levels_test.c` says 72 races; it becomes 108, and 90 on the second track. Natively the tests take 1.6 and 2.5 times as long, both still 0.2 s.
- `docs/kart.md` has more old text than the plan lists: "nobody has measured a real beginner", the races that the last model did not finish, and "the lines below it do not fit", since the level now fits.
- "RIVALS EASY" is clear enough beside three other karts. A new player learns in the select what it is.
- What could be left out: the select's three lines for low views. They help only at 480 or 576 lines with 2 or 3 players. They are small, so I would keep them.

## Open, not run
- The PS3 build, the big-endian and emulator lanes and the complete run, so also the seconds of `kart_rivals_frames` with 54 ticks and its count of finished sounds.
- The texts on a real screen. My boxes are computed from the plan's places, not from code.
- How a real person finds the new easy. Only check 2 can say it.
