---
verdict: APPROVE
round: 2
---
# Code review

0 blockers, 1 major, 5 minors, 7 nits. The major is one line in the title's step. Everything else that was asked about (races, points, pads, drawing, sound, files) holds, but for the minors below.
"Measured" is mine, on copies outside the repo. Nothing ran on a PS3, and nobody heard the sound.

## Lanes run again
In the lanes container with 3 processors. Another project's tests loaded the Mac: load 57 at the start of the first run, 6 at its end.
- host: `bash tools/host-lane.sh tests/host/fjordrally_rules` - 1 passed, 0 failed, 70 s, beside the PS3 build. Natively with clang on ARM: the same output.
- switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh tests/switch-host/xlat_fjordrally` - 1 passed, 0 failed, 138 s in all. Beside it a second `generate.sh` (with `--count --drive`) took 49 s of its 120 s.
- switch-ps3-emulator: `PS3_TIMEOUT=300 PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh tests/switch-ps3-emulator/fjordrally_frames` - 1 passed, 0 failed, 528 s with the PS3 build, load 4 to 12.
- Counted races, `count/count.c`: all 8 with four views, one with one view, the cup and the time trial: 11 of 11 pass, with the report's numbers.
- Not run, and open: the whole `checks.sh` (the coordinator's run comes after this review), the other tests of the lanes, the package, the rules on a big-endian CPU, the private word list.

## Plan conformance
- Acceptance criteria met / missed: met as far as I ran them. Not run again: the package's content, the big-endian rules, the strength table.
- Out-of-scope changes: none. `translator/` and `engine/` are untouched.
- Owner's checks: an empty owner result keeps the ticket In review. It does not block the verdict.

## Findings

### [major] The game cannot be left from the PS menu while the title stands on QUIT, and Cross on QUIT is lost in a late picture
- Where: `ports/fjordrally/screens.h:258`, `quit = ok != 0;`. Upstream only ever sets `quit` to 1 (`third_party/fjordrally/main.c:237`).
- Failing scenario 1: the title, the row is on QUIT, nobody presses. The player opens the PS menu and quits the game there. `frame_step` sets `quit` at `SDL_QUIT` (line 778), and the same picture's `update` sets it back to 0. This repeats in every picture, so the program never ends.
  Shown with the translated game: 540 pictures after the request it still runs; on any other row it ends at once. What a PS3 does with a program that ignores the request was not tried.
- Failing scenario 2: a picture that makes two steps. The first step sees Cross and sets `quit` to 1, the second sees no new press and sets it to 0. Measured natively: with one step a picture QUIT works at the first press, with two steps it does not work at all.
  On a PS3 the title is estimated at no more than 11.6 ms, so this is rare there. An RPCS3 that shows 30 pictures a second would never leave by QUIT, and the owner plays there first.
- Suggested fix: `if (ok) quit = 1;` (tried: both scenarios are right then). A line in the rules test for both: two steps after the press, and a `quit` that was set before the step.

### [minor] TIME TRIAL: when player 1's controller goes out on the driver screen, the others are dead
- Where: `ports/fjordrally/screens.h:272`, `drivers_leave` (`players > 1` only), and `:289`, `drivers_join` (not in TIME TRIAL); `input_poll` closes the places up only on the title.
- Failing scenario: two controllers are in, TIME TRIAL, driver screen, controller 1's battery dies. Controller 2 sits in place 2. Measured: 140 presses of all its buttons, and the screen stays; no Cross, no Circle.
  Only START and SELECT, which leave the game, or plugging a controller in again help. In SINGLE RACE the same case works: controller 2 joins and moves up.
- Suggested fix: close the places up on the driver screen when player 1 has no controller and there is one player. A line in `check_drivers`.

### [minor] A record is lost when somebody leaves before the result
- Where: `ports/fjordrally/screens.h:146`, `finish_race` is the only place that stores it; the pause's MAIN MENU and START AGAIN, and START and SELECT, go past it (`:414`, `:419`).
- Failing scenario: player 1 finishes with the best time, player 2 is far behind and has up to a minute left. After 10 s player 2 opens the pause and takes MAIN MENU. Measured: the record is empty. Alone it can happen in the 4 s after FINISH!.
- Suggested fix: store a person's time and lap when `fin` is set, or also when the race is left. Otherwise say it in `docs/fjordrally.md`.

### [minor] PLAYERS stays at 1 after TIME TRIAL
- Where: `ports/fjordrally/screens.h:237`, `players = 1`; `title_step` sets PLAYERS again only when the number of controllers changes.
- Failing scenario: four controllers are in and PLAYERS is 4. They look at TIME TRIAL, go back and choose CUP. Measured: PLAYERS is 1, so three people must join again with Cross, or the cup starts for one after 2 s. The docs say that PLAYERS follows the controllers.
- Suggested fix: leave `players` alone on the title and let TIME TRIAL count as one where it is used, or set it back in `to_title` and at Circle.

### [minor] A spare controller that is already in cannot take over
- Where: `ports/fjordrally/input.h:58`, `slots_update`: a controller with a place, also one behind the last player, never gets another in a race.
- Failing scenario: PLAYERS is 1, two controllers are in, controller 1's battery dies in the race. Controller 2 can press GO ON, but the computer drives to the end: controller 2 has place 2. It must be pulled out and put in again. The docs say only "until a controller is in the empty place again".
- Suggested fix: in a race, an empty place below `players` takes a controller from a place at or above `players`. Or one sentence in the docs.

### [minor] The tests do not see 12 of my 18 faults, among them the left stick the wrong way round
- Where: `tests/host/fjordrally_rules/main.c:542` (`screens`), `tests/switch-host/xlat_fjordrally/script.h:33`. The list is under "Planted faults".
- Failing scenario: a later change turns the stick's sign, does not reset the points for a second cup, or swaps the views of players 2 and 3. Both tests stay green, and the counted races do not look at it.
- Suggested fix: a few lines in the rules test: the stick left and right and the two triggers in `pad_buttons`; a second cup that begins at 0; the points of all eight places; START AGAIN; equal points; one kart in TIME TRIAL; a driver who moves up. For the views, one or two checkpoints with four players, natively if the script would get too long.

### Nits
- `draw.h:253`: `const float z`. Upstream's is an `int`, so each dot of the sweater's shield is one pixel larger here. It is the only difference in the floor and the things inside a view. Make it `int`, or add it to the README's list.
- `draw.h`, `draw_shadow`: upstream darkens the first column of a view twice, the port once. The port's is better; the README's list does not have it.
- `screens.h:391`, `race_screen_step`: the minute also begins when the computer brings in the kart of a missing controller. Measured: the other person's race ends 60 s later. Is that meant?
- `screens.h:578`: with four players on one driver, the inner frames cover the "P" of P1 and P2. Draw the names after the frames.
- In small views GO! lies over the other players' names at the start, and names of karts in line lie over each other (the report says the second).
- The result has no time for rivals that are still driving. A player may take it for an error; "-:--.--" as on the track screen would say it.
- `docs/fjordrally.md`, "Speed": a sentence on what a slower PS3 would show. The numbers are below.

## The questions of the task
- **Hang, crash, stuck, lost points.** 560,000 pictures of random presses, natively with the address and undefined-behaviour sanitizers, also for float to int and division by zero: 22 seeds, 0 to 8 controllers that come and go, late pictures, drawing and sound, a broken saved file in some. All screens and tracks, 104 races to their result (20 of a cup, 36 single ones with 1 to 4 players, 48 time trials), 4 cups' ends. No error, no kart off its numbers, no impossible record.
  START AGAIN in a cup gives no points twice. A second cup starts at 0. All controllers out and one back: the pause waits and goes on. Places are always 1 to 8, each once, also at equal times (read).
- **Is the drawing upstream's?** Yes. I put upstream's own floor and things beside the port's and compared 5,880 pictures on all tracks, three sizes of view, most of a race of eight, and every third one with a camera anywhere, also off the map. They are equal but for the two nits above; with `z` as an `int` and without the first column all 5,880 are equal. The sky was not compared: the README says that it differs.
- **Float to int.** No value was out of range in the sanitizers' runs, so ARM, PowerPC and x86 have nothing to differ about. The rules give the expected file with clang on ARM too.
- **Mixer and tunes.** No overflow in those runs. A voice's length is never 0. Where a tune goes round the step is 1,200 to 2,900, against 8,300 to 11,600 in the tunes themselves, so it should not click. MUSIC OFF cuts at once. The jump at the last lap is for the owner's ear.
- **Kept file.** 10 broken files are in the rules test, more in the random runs. A failed write leaves the old file whole: the runtime's store, tested in 041; read, not run with a full disk.
- **Speed.** The counts are right, and the docs are open about it: the copy to the RSX, 1 ms, is not in them, so 16.1 is really 17.1 and late. Pictures over 15.7 ms, by race:

  | 4 views | As estimated | 10 % slower | 20 % slower |
  |---|---|---|---|
  | FJORDRUNDEN | 6, 15 of 3,500 | 146, 228 | 698, 885 |
  | HØYFJELLET | 0, 1 of 4,200 | 87, 86 | 445, 523 |
  | BRYGGEKANTEN | 0, 0 of 4,000 | 4, 3 | 45, 51 |
  | NORDLYSET | 5, 10 of 4,500 | 193, 254 | 956, 1,043 |

  With 10 % more, four players see 2 to 7 % of the pictures twice on three tracks, mostly in the crowd; the race keeps its speed. One view stays clear even at 20 %. This is the high end of the estimate, and the owner's time lines decide.
- **Levels.** Not measured again. The plan's review had weaker models: a child who swings is last on EASY in 60 % of the races. So EASY is right for most beginners and not for all, as the docs say. The steering help stays the first thing to do.
- **Pictures.** I looked at every screen, the race and the drivers' screen in pictures of my own, HOW TO PLAY and the boards in the implementer's: 1 to 4 players, all karts on one spot, names in line and four controllers out. Nothing leaves its box; the nits are above.
- **Build.** `romfs.sha256` is right with clang on ARM (7 s) and GCC on x86-64. The double functions of `maths.h` can still differ between C libraries, far more rarely; then the sums stop the build. The files that make a new build necessary are all in the Makefile's lists.
- **Licence.** MIT, its text at the end of `CREDITS.txt`. I read the names, texts and tables of tunes and drawings: nothing of another game that I know. The tunes were not heard.

## Planted faults
Natively: the rules test against its expected file, and the script's 29 pictures and sound against those of the unchanged code. What the counted races would see is from reading them.

| Fault | Seen by |
|---|---|
| the worst time is kept as the record | rules |
| four snowballs instead of three | rules |
| the gull hunts the kart behind | rules |
| MUSIC OFF does nothing | script's sound |
| a new effect always takes the first voice | rules, script's sound |
| QUIT does nothing | neither; the counted cup leaves by QUIT |
| left stick turned round | **nothing** |
| R2 and L2 dead | **nothing** |
| points not reset for a new cup | **nothing** |
| START AGAIN goes to the title | **nothing** |
| TIME TRIAL with 8 karts | **nothing** |
| equal points in the wrong order | **nothing** |
| the result shows the best lap as the time | **nothing** |
| views of players 2 and 3 swapped | **nothing** |
| a player who moves up gets the other's driver | **nothing** |
| 4 points for fourth place, not 5 | **nothing** |
| the result of a single race goes to the title | **nothing** |
| the first track's record on every track | **nothing** |

## Still open
The complete run, the package, the owner's play in RPCS3 and on a PS3, the sound by ear, the private word list.

## Round 2
The fixes in `d473da7`. **APPROVE**: 0 blockers, 0 majors, 2 minors, 3 nits. All findings of round 1 are gone or settled in the triage; nothing below has to wait for another round.
All of it ran natively on the Mac with at most 3 processors, load 5 to 10. No container and no emulator, as asked: the lanes, the counted races and the big-endian run were not run again by me.

### Round 1's findings
| Finding | Now |
|---|---|
| QUIT and the PS menu | gone: the request holds on all six rows, and Cross on QUIT works with one and with two steps a picture |
| TIME TRIAL, controller 1 out on the driver screen | gone: controller 2 is the player at once |
| A record lost when the race is left | gone: it is there after MAIN MENU, and after START AGAIN |
| PLAYERS after TIME TRIAL | gone: 4 stays 4; with two controllers pulled out meanwhile it is 2 |
| A spare controller | gone, but for the first minor below |
| Faults that no test sees | gone: of my 18 faults the rules test now sees 17, and the script's sound the other one (MUSIC OFF) |
| The shield's dots | gone: 5,880 pictures beside upstream's floor and things, none differs outside the first column |
| The computer's finish begins the minute | gone |
| Names under the frames | gone, looked at with four on one driver |
| The other nits | in the docs, or left as the triage says |

### What the fixes could have broken
- **Random presses:** 135,000 pictures with the sanitizers, 9 seeds, controllers that come and go often, all three modes, 27 races to their result. No error, no controller in two places, and no player lost one that stayed in.
- **Two controllers out, one spare:** it takes the first empty place only. The second player's own controller then gets its own place back.
- **Cup:** a spare controller stays the player's in the next race, points and `helped` begin anew.
- **Records:** a kart that the computer drove for a time stores nothing, also when a spare controller brings it in. A worse time with a better lap stores the lap, and the file has both.
- **START AGAIN after a finish:** the record stays, the next finish counts again.
- **A race that never ends:** only when a person with a controller stands still and no other person has driven in: as for one player alone, and the pause has MAIN MENU. When the computer drives all, it ends.
- **`count.c`** (read, not run): it proves what it did. The result is now known from the file that only the counted build writes, so a save in the race cannot be taken for its end. The time trial still fails without a saved record, and the cup without a record on every track.

### Findings
#### [minor] A controller can land in the place of a player who has finished, and then its owner cannot drive
- Where: `ports/fjordrally/screens.h:415`, `spare_pad` looks only at places from `players` on; `slots_update` in `input.h` fills the first empty place. It was so before the fixes, and I did not see it in round 1.
- Failing scenario: a race of two. Player 1 has finished and switches the controller off. Player 2's controller goes out for a moment and comes back: it gets place 1, which is finished. Measured: after GO ON and Cross the computer still drives player 2's kart, and no button helps until the result.
- Suggested fix: in `spare_pad` a finished player's controller counts as a spare one too: `q` from 0, and `(q >= players || K[q].fin) && ctl[q].edge`. Tried natively: player 2 drives again with the first button.

#### [minor] Six of ten new faults in the fixes are not seen
- Where: `tests/host/fjordrally_rules/main.c`, `check_spare`, `check_record`, `check_buttons`. `docs/fjordrally.md:115` says that the test has "every button and stick".
- Failing scenario: a later change makes Triangle use the item instead of the turbo, or no longer writes a better lap when the time is worse. Both tests stay green.
- Suggested fix: the buttons in a table as the sticks are, and one finish with a worse time and a better lap. The others are less likely.

| Fault | Rules test |
|---|---|
| PLAYERS not kept for the way back from TIME TRIAL | seen |
| `over` not cleared for the next race | seen |
| the computer's finish begins the minute | seen |
| a helped kart stores a record | seen |
| Triangle uses the item | **not seen** |
| a better lap with a worse time is not written | **not seen** |
| a spare controller takes a finished player's place | **not seen** |
| the buttons do not move with the controller | **not seen** |
| who moves into place 1 is ready at once | **not seen** |
| taking over ends the pause with any button | **not seen** |

#### Nits
- The file is written in the race now, `fsync` included, while others still drive. The report says so. If the owner sees a jerk at a finish, write it at the next pause, result or way out instead; the record itself can stay where it is.
- The driver screen with PLAYERS 1 and two controllers: when controller 1 is out for a moment, controller 2 is the player, and controller 1 must join with Cross, as player 2. That is the price of the fix, and Circle leads out of it.
- `README.md`, "Controllers": "On the title and the driver screen the players behind move up" is true now for TIME TRIAL too.

### Still open
The complete run, the private word list, the owner's play in RPCS3 and on a PS3, the sound by ear.
