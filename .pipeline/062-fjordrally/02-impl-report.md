---
status: awaiting-owner
round: 1
---
# Implementation report

## Done (map to acceptance criteria)
- [x] `unsupported: 0`; nothing in `translator/` or `engine/` changed. `generate.sh` stops otherwise.
- [x] `third_party/fjordrally/` has upstream's six files (compared with the ids of git at the commit, `upstream.blobs`) and `UPSTREAM.md`.
- [x] Two builds give the files of `romfs.sha256`: clang on the Mac and GCC in the lanes container make the same bytes. The unpacked package has the same files
  as another build, with the credits and the licence.
- [x] The script (785 pictures, 29 hashes and the sound) gives the same lines on x86-64 and in RPCS3.
- [x] The rules natively: the same output on the Mac (ARM), on x86-64 and on an emulated
  big-endian CPU, and under the address and undefined-behaviour sanitizers.
- [x] A cup from the title through four races to its end, back to the title and out by QUIT (15,512 pictures, translated). A time trial saves its
  record; a cup that starts with an older, better record keeps it.
- [x] Speed: see the table below. All 34 runs pass.
- [x] A result ignores Cross for 60 pictures; the cup's end for 180, and then takes only START.
- [x] A kart whose controller is out has the level's speed (it won 0 of 8 races), and its race stores no record.
- [x] The start is 80 ms of counted work.
- [x] The levels, 40 races a track: slow is first or second in 79 % on EASY, 100 % on the first track; NORMAL: slow wins 0 %, average 69 %;
  HARD: good wins 32 %.
- [x] A controller out pauses and is named; the computer drives; it comes back. A race of two with one standing still ends after a minute.
- [x] MUSIC OFF and NORMAL are kept over a second start. Ten broken or odd `fjordrally.txt` give empty records.
- [x] A missing or cut file ends the game with a line on the TTY. Eight cases: four missing files, four cut ones.
- [x] No Norwegian text but names. I looked at every screen: each text is inside its box.

| Views | Mean, by race | 99 of 100 under | Slowest | Over 15.7 ms | Limit now |
|---|---|---|---|---|---|
| 1 | 7.6 to 8.8 ms | 11.0 | 12.7 | 0 | 13.0 |
| 2 | 8.7 to 10.0 | 12.6 | 13.7 | 0 | 14.0 |
| 3 | 9.0 to 10.5 | 13.1 | 14.0 | 0 | 14.5 (was 15.0) |
| 4 | 10.7 to 12.4 | 15.2 | 16.1 | 0 to 15 of 3,500 to 4,500 | 16.3 and 15.4 (were 16.5 and 15.7) |

An estimate by 040's method at its high end, without the copy to the RSX. Four tracks, two line-ups each, the second on HARD.

## Deviations from plan (and why)
- **A fast start** comes from holding Cross for at most 60 steps before GO; upstream has less than 42. HOW TO PLAY says "CROSS AT 1", and with 42 a
  press at the 1 came too early.
- **The same effect from several karts in one step sounds once.** At GO four boosts started together. That cost 0.8 ms in the slowest picture
  with four views, which was 16.9 ms, over the limit; now it is 16.1.
- The shadows' widths come from a table, and the panels of the help and the boards are copied instead of mixed. The pictures are the same: the
  hashes of 32 scenes did not change.
- `make-files.c` plays only the last eighth of a tune before it keeps it, not all of it: that is for the echo at the beginning. It saves
  seven eighths of the first of the two passes.
- The script has 785 pictures, not 620, so that a player reaches a box and uses the item.
- The lane's rules test plays 3 races and 2 without a controller on each track. With all 9 it took 20 s on a busy machine, and the lane's limit is
  10 s. Now 3.3 s. `ticket_after` plays the 9, 40 times on each track.
- The marks of a tune are checked when it is loaded.
- The buffers for the names of the tracks and tunes are 24 bytes, not 16: GCC with `-O2 -Wall -Werror` in `ticket_after` refused 16. The names
  themselves (`track3.bin`, `song4f.adp`) always fitted.

- `make-files.sh` builds `make-files.c` with `-O3`, `-fno-math-errno`, `-fno-trapping-math` and, on x86-64, `-msse4.1`, and takes the folder
  that `source.sh` has already filled. The files are the same byte for byte. The reason is under "Time", below.

## Planted faults
| Fault | Caught by |
|---|---|
| red and blue swapped | the script: 29 of 29 pictures |
| a mirrored sprite one pixel off | the script: 26 of 29 |
| the floor's row ends one pixel off | the script: 17 of 29 |
| the last lap's tune at the wrong place | rules test: "begins at 0.583, not 0.531" |
| a motor goes on in the pause | the script's sound hash, and the rules test |
| two levels swapped | rules test: the races' lines |
| a lap counted again after driving back | rules test. **At first not seen**: the test drove on lap 1, where nothing is counted. It now drives on lap 2 |
| a record saved from the computer's kart | rules test. **At first not seen**: no rival was faster. Now one is |
| the pad's place not freed | rules test |
| a map's number in the wrong byte order | rules test: "not a track" |
| a result takes Cross at once | rules test: "stays for 11 steps" |
| a kart without its pad at full speed | rules test |
| its record stored | rules test: "the records are 2000 and 600" |

All were planted in copies outside the repo.

## Lanes run
In the lanes container with 3 processors, with the final code.
- host: `bash tools/host-lane.sh tests/host/fjordrally_rules` - 1 passed, 0 failed, 32 s.
- switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh tests/switch-host/xlat_fjordrally` - 1 passed, 0 failed, 2 min 9 s.
- switch-ps3-emulator: `PS3_TIMEOUT=300 PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh <test>` for `fjordrally_frames`
  and for `sdlcolours_frames`, whose Makefile changed - each 1 passed, 0 failed.
- The package as `tools/checks.sh` builds it (`tools/package.sh --build`) - made, 38,253,792 bytes, 11 min 20 s.
- `ticket_before` and `ticket_after` of `checks.sh` - no complaint, 6 min.
- The other tests of these lanes were not run: that is for the complete run.

### Time
| | Mac nearly quiet (load 4) | Mac overloaded (load 57 at the start) |
|---|---|---|
| `fjordrally_frames`: the PS3 build, which has no limit | 400 s | 569 s |
| `fjordrally_frames`: the test itself in RPCS3, limit 300 s | **84 s** | 205 s |
| `xlat_fjordrally`: `generate.sh`, limit 120 s | 31 s | over 120 s once, see below |

- **The 1,031 s** of an earlier run were the PS3 build and the test together, on a loaded Mac. The two were not timed apart in that run. On a
  nearly quiet Mac they are 484 s: 83 % is the compile, nearly all of it for the one generated C file. "Nearly quiet": another project's tests
  used 1 to 1.5 of the Mac's 8 processors.
- The package compiles that file a second time. The compile peaks at 443 MB, and all processes of the package's build at 472 MB.
- **`xlat_fjordrally` met its limit of 120 s once.** It was held to 2 processors that 061's complete run used too. It needed 151 s of processor time
  there. The longest chain is the Switch compile (49 s of processor time under load) and then the translation; the tunes run beside it and took
  the most work. I took a fifth off the tunes and made the source once instead of twice. It now needs 72 s of processor time on a quiet Mac.
  I did not run the new version under that load again.
- A package build of mine was stopped after 30 minutes by my tool's time limit, while 061's complete run and another project's build had the Mac at
  a load of 179. It was made again afterwards, with the result above.

### The complete run
2027-01-01, 07:08 to 08:10, on `9fce95c` with main (061) merged in: **one failure, a time limit, in a test of Capture the Flag.** 62 min 10 s.

```
tools tests: 4 passed (4 on the disk)
host: 73 passed (72 + 1), 18 by exit code only
switch-host: 19 passed (19 + 1)
switch-ps3-emulator: 17 passed (16 + 1)
ps3-emulator: NOT RUN, the plan's lanes: line does not name it (15 tests)
big-endian: NOT RUN, the plan's lanes: line does not name it (46 tests)
failures:
  switch-host/xlat_capture_match: exit 1
CHECKS FAILED (logs in /logs/checks)
```

- **The failure:** "generate.sh timed out after 120 seconds", from 07:38:48 to 07:40:52. No result was wrong. The run started at a load of 2 and had at most one
  `flutter_tester` for 25 minutes, with a load of 8 to 16. From 07:33 another project had three or four of them. The load was 127 at 07:36 and 40 to 62 during
  this test. The ticket changes no file that this test uses.
- **Alone afterwards:** passed, 2 min 17 s in all, with the load at 43 to 22 and four testers still there.
- All of this ticket passed: its three tests, `sdlcolours_frames`, the package, `ticket_before` and `ticket_after` with 34 of 34 races, slowest picture 16.1 ms.

| Job | Seconds, with the build |
|---|---|
| `fjordrally_frames` (the slowest) | 1,146 |
| `starfall_frames` | 1,120 |
| `capture_frames` | 1,041 |
| `package/fjordrally` | 888 |
| `tests-tools/package_test.sh` | 852 |
| `hydra_frames` | 781 |
| `capture_replays` | 624 |
| `xlat_fjordrally` | 321 |

### The second complete run
2027-01-01, 09:08 to 10:20, on `b22dd20`, allowed by the coordinator: **six failures, five of them time limits.** 71 min 56 s. No third run was started.

```
tools tests: 3 passed (4 on the disk)
host: 73 passed (72 + 1), 18 by exit code only
switch-host: 16 passed (19 + 1)
switch-ps3-emulator: 16 passed (16 + 1)
ps3-emulator: NOT RUN, the plan's lanes: line does not name it (15 tests)
big-endian: NOT RUN, the plan's lanes: line does not name it (46 tests)
failures:
  tests-tools/small_tools_test.sh: exit 1
  switch-ps3-emulator/fjordrally_frames: exit 1
  switch-host/xlat_capture: exit 1
  switch-host/xlat_capture_match: exit 1
  switch-host/xlat_fjordrally: exit 1
  switch-host/xlat_hydra: exit 1
CHECKS FAILED (logs in /logs/checks)
```

| Failed job | Ended | What its log says | The Mac then | Alone afterwards, load 3 to 5 |
|---|---|---|---|---|
| `small_tools_test.sh` | 09:10:44 | a wrong result, see below | load 12, one `flutter_tester` | passed, 55 s |
| `fjordrally_frames` | 09:41:30 | RPCS3 over 300 s | load 22 to 53, one to four testers from 09:37 | passed, 375 s with the build |
| `xlat_capture` | 09:48:33 | `generate.sh` over 120 s | load 22 to 23, four testers | passed, 83 s in all |
| `xlat_capture_match` | 09:49:47 | `generate.sh` over 120 s | load 21 to 22, four testers | passed, 78 s in all |
| `xlat_fjordrally` | 09:51:23 | `generate.sh` over 120 s | load 20 to 21, four testers | passed, 93 s in all |
| `xlat_hydra` | 09:51:52 | `generate.sh` over 120 s | load 20 to 21, three or four testers | passed, 61 s in all |

- **The Mac:** quiet for the first minutes. At 09:21 an iOS simulator started (`launchd_sim`, `SpringBoard`, `xcodebuild`), and the load went to 769 at 09:28.
  From 09:39 to 10:09 three or four `flutter_tester` processes ran. The stop rule covers only the first 10 minutes, so the run went on.
- **The five time limits:** none shows a wrong result, but a test that was cut off has not shown a right one either; the runs alone do. Two of the five are this
  ticket's tests.
- **`small_tools_test.sh` is not a time limit.** Its case `rpcs3_run`, step "TERM right after the start", wants exit 143 and no output. The exit was 143, but bash
  wrote "planted.sh: line 25: wait_for: No record of process 2020". Line 25 is `keep()` in `tools/rpcs3-run.sh`, which only the trap at the exit calls, just before
  `rm -rf`. So bash most likely lost track of a process while it cleaned up; the cause inside bash is not proven. The same case
  12 more times, on the quiet Mac: no failure.
  This ticket changes nothing in `tools/` or `tests/tools/`. The test can fail again, and it needs a look of its own.

| Job | Seconds, with the build |
|---|---|
| `fjordrally_frames` (the slowest, failed) | 1,654 |
| `starfall_frames` | 1,333 |
| `capture_frames` | 1,266 |
| `hydra_frames` | 1,035 |
| `package/fjordrally` | 995 |
| `tests-tools/package_test.sh` | 990 |
| `capture_replays` | 775 |

### The third complete run: green
2027-01-01, 15:23 to 16:33, on `6760187` with main (064) merged in: **all 116 jobs passed on their first try.** 69 min 20 s.

```
tools tests: 4 passed (4 on the disk)
host: 73 passed (72 + 1), 18 by exit code only
switch-host: 20 passed (19 + 1)
switch-ps3-emulator: 17 passed (16 + 1)
ps3-emulator: NOT RUN, the plan's lanes: line does not name it (15 tests)
big-endian: NOT RUN, the plan's lanes: line does not name it (46 tests)
ALL CHECKS PASSED
```

- **No second try was needed:** the run has no such line and no `checks/first/`. The five tests that ran out of time in the earlier runs (`xlat_capture`,
  `xlat_capture_match`, `xlat_fjordrally`, `xlat_hydra` and `fjordrally_frames`) kept their limits.
- **The Mac was not quiet:** the minute log has three or four `flutter_tester` processes in 54 of 67 minutes, and the load reached 146 at 15:30.
- The counted races: 34 of 34 passed, slowest picture 16.1 ms. The private word list was used: no hit.

| Job | Seconds, with the build |
|---|---|
| `fjordrally_frames` (the slowest) | 1,874 |
| `capture_frames` | 1,598 |
| `tests-tools/package_test.sh` | 1,279 |
| `hydra_frames` | 1,168 |
| `capture_replays` | 992 |
| `starfall_frames` | 990 |
| `package/fjordrally` | 628 |
| `xlat_fjordrally` | 307 |

## Known gaps / doubts
- The third complete run is green. In the first two, tests ran out of time while another project kept the Mac busy, two of this ticket's tests among them.
  On a busy Mac that can happen again.
- `small_tools_test.sh` failed once, in the second run, with an extra line from bash. Ticket 064 took that up; it passed in the third run.
- Nothing ran on a PS3, and nobody heard the sound. Speed is an estimate; four views are the closest to the limit.
- NORMAL's average player wins 69 %, and the target ends at 70 %. The number does not change by itself (the seeds are fixed), but a small change of
  the rules can move it over.
- The players in that table are models.
- With four views, two players' names can lie over each other when their karts are far away and in line.
- The private word list was used in all three complete runs: no hit.
- For the owner to look at and hear: `/private/tmp/claude-501/ps3-062/deliver/` (whole races with 1 to 4 views, menus and boards, 9 tunes).

## Owner's checklist and results
In RPCS3 with the keyboard, then on the PS3.
Played by the owner on 2027-01-01, version 01.01. In the same answer, Hydra Harmonics 01.02: it is clear who leads and who won, and 3 rounds are the right preset.
1. Start it, choose a driver, race on the first track on EASY. Did you come first or second? Is NORMAL worth a try, or are both too hard or too easy?
   Result: the rivals on EASY are right. NORMAL was not mentioned.
   Log or screenshot:
2. The five tunes: title, and one for each track. Are they pleasant? Does one remind you of a tune you know? Are the motors and effects clear over them, and not too loud?
   Result: nothing is wrong with the sound or the picture. The tunes were not named one by one.
   Log or screenshot:
3. Does the kart feel right: steering, hop and drift with R1, turbo with L1?
   Result: the kart feels good.
   Log or screenshot:
4. How long is it from the start to the title, on the PS3?
   Result:
   Log or screenshot:
5. PS3, two to four pads: joining, a whole race, one pad pulled out and back. Is it smooth with four views, also at the start of the race?
   Result:
   Log or screenshot:
6. Can you read the place, the lap and the item from the sofa with four views?
   Result:
   Log or screenshot:
7. A cup to its end, and a time trial. MUSIC OFF and the records are still there after a new start.
   Result:
   Log or screenshot:
8. Any crackle or gap in the sound: when a track is chosen, in the last lap, after the PS menu?
   Result:
   Log or screenshot:
9. Send the work-time lines from the log.
   Result:
   Log or screenshot:

## Round 1 fixes
All of `04-triage.md`'s fix plan is done, and no limit changed.

- **How the spare controller works:** it takes the empty place with its first button, in the pause or later in the race, not by itself. So the pause
  always comes first, and a controller that is out for a second gets its own place back.
- **The record** is stored, and the file written, in the step of the finish, and only when it is better. The write now falls into the race for those who
  still drive. How long it takes on a PS3 is not known; the owner's check 5 would show a jerk when the first player finishes with a record.
- **`count/count.c` had to change too.** It took the saved file as the sign that a race was over. With the record stored at the finish, 19 of its 34 runs
  failed: on the first track nothing was saved, and elsewhere a part of the race counted as menu. The counted build (`FJ_DRIVE`) now writes a file
  `race-over` at the result. The races, their numbers of pictures and the limits are as before.

### Changed pictures
Looked at each one, old beside new. Sheet: `/private/tmp/claude-501/ps3-062/deliver/pictures/round-1-changes.png`. The same screens in the older sheets there
(`scripted-game.png`, `menus-and-boards.png`) are from before.

| Picture | Reason |
|---|---|
| script, 80 and 98: the driver screen | the names are drawn last, so the "K" of "P1 OK" is in front of the moose's antler. The other 27 hashes and the sound's are the same |
| several players on one driver (not in the script) | the names stand inside all the frames. Drawn over the frames, as proposed, they were hard to read |
| a result with rivals that still drive (not in the script) | "-:--.--" |
| the shield's dots (not in the script) | one pixel smaller, as upstream's |

### Planted faults
In copies outside the repo; the rules test caught all. Its expected file did not change.

| Fault | The test says |
|---|---|
| left stick turned round | "axis 0 at 32767: buttons 256, steering -1.0" |
| R2 and L2 dead | "axis 5 at 32767: buttons 0" |
| points not reset for a new cup | "a second cup begins with 40 points" |
| START AGAIN goes to the title | "START AGAIN: screen 0" |
| TIME TRIAL with 8 karts | "8 karts in TIME TRIAL" |
| equal points in the wrong order | "equal points: 2, 6, 0" |
| the best lap as the time, on a board and in TIME TRIAL | "the result's row 1 has another time"; "the result of TIME TRIAL has other times" |
| views of players 2 and 3 swapped, without and with their signs | "view 2 is not player 2's"; "view 2 does not say P2" |
| who moves up gets the other's driver | "who moves up has driver 6" |
| 4 points for fourth place | "place 4 gets 4 points, and 16 in a cup" |
| a single race's result goes to the title | "a single race's result goes to screen 0" |
| the first track's record on every track, shown and stored | "track 2 shows another one's record"; "the third track's record: 1850, ..." |
| QUIT does nothing | "QUIT does not leave the game in a picture of two steps" |
| old: `quit = ok != 0` | "the title on QUIT forgets that the game must end" |
| old: the others are dead in TIME TRIAL | "the second pad is dead when the first one is out" |
| old: a record only at the result | "a race that is left keeps 0 and 0" |
| old: PLAYERS stays at 1 | "PLAYERS is 1 after Circle in TIME TRIAL" |
| old: a spare controller cannot take over | "the spare pad does not take over: -1 1 2" |
| old: the computer's finish begins the minute | "the computer's finish ends a person's race" |
| old: frames over the names; no time for who still drives | "P1 cannot be read"; "the result's row 5 has another time" |
| a spare controller takes a place that is not empty | "a spare pad takes a place that is not empty". **At first not seen**: the test now looks during the pause |

Also 360,000 steps of random presses with 0 to 5 controllers that come and go, under the sanitizers: no error, no controller in two places, and nobody in
a race lost one that stayed in. That program is not in the repo.

### Runs on the final code
With 3 processors in the lanes container.

| Run | Result | Time |
|---|---|---|
| `fjordrally_rules` | 1 passed, 0 failed | 12 s; on the Mac the program takes 1 to 3 s |
| `xlat_fjordrally` | 1 passed, 0 failed | 43 s |
| `fjordrally_frames` | 1 passed, 0 failed | 226 s of 300 s in RPCS3 and 1,357 s for the build, on a Mac with a load of up to 624 from other work. The same test half an hour before, load 3: **84 s** and 303 s. Between the two only the `FJ_DRIVE` lines were added, which this build does not have |
| `ticket_before` and `ticket_after`, whole | no complaint; 34 of 34 races | 8 min 14 s, and 13 min 50 s for the package it needs |

- **The slowest picture with 4 views is still 16.1 ms.** The levels' table is the same too.
- The rules on the big-endian CPU and under the sanitizers are in `ticket_after`, and equal.
- Open as before: the complete run, the private word list, a PS3, the sound by ear.

## Round 2 fixes
- **`spare_pad`:** a finished player's controller is a spare one too. In the review's case, player 2, whose controller came back into the finished player 1's place,
  drives again with the first button. The docs and the README's "Controllers" say it; nothing else in the README was wrong.
- **The tests** have lines for the six faults, and a table of all 12 buttons. Each fault was planted once, in a copy outside the repo:

| Fault | The rules test says |
|---|---|
| Triangle uses the item | "button 0x8 does 8" |
| a better lap with a worse time is not written | "a better lap in a worse time: the file has 0 and 0" |
| a spare controller takes a finished player's place | "a spare pad takes the place of who has finished" |
| the buttons do not move with the controller | "taking over with Down: screen 4, pad 0, row 2" |
| who comes into place 1 is ready at once | "who comes into the first place is ready at once" |
| taking over ends the pause with any button | "taking over with Down: screen 3, pad 0, row 1" |
| the old `spare_pad` | "the second player cannot drive from the place of who has finished" |

- Round 1's 26 faults were planted again, and all are seen.
- **Run natively on the Mac only:** the whole rules test gives its expected file, which did not change, also with the address and undefined-behaviour sanitizers.
  120,000 steps of random presses with the sanitizers: no error.
- **Not run on this code: every lane, the big-endian rules, the counted races and the package.** They come with the complete run. GCC has not compiled the new
  test lines yet, only clang.
- **The scripted game's pictures cannot change:** nobody finishes in it, and it has no controller behind the players, so `spare_pad` does nothing there, as before.
