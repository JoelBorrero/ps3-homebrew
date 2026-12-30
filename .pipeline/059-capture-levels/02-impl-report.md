---
status: awaiting-owner
round: 1
---
# Implementation report

The match menu has a fourth row, CPU: EASY, NORMAL or HARD. EASY is preset, and the choice is kept. HARD is upstream's computer, bit for bit.

## Done (map to acceptance criteria)
- [x] **33 recorded matches:** 33 of 33 on x86-64, in RPCS3 and on a big-endian CPU under QEMU. Their expected files are unchanged.
- [x] **`third_party/capture/`, `translator/` and `apps/` are unchanged.** All changes to the bot are in `ports/capture/capture.patch`; no new source file is in the game.
- [x] **HARD is upstream's computer.** With upstream's own `bot.c`, `bot.h` and `cpu.c` a second program printed the same lines in 374 matches: 126 while tuning, 140 with seed 9000, 84 in the ticket's checks and 24 in the lane's test. `xlat_capture_match` on HARD keeps its lines for pictures 1600, 2200 and 4240.
- [x] **Strength**, six stages, 14 matches each, seeds 1, 1000, 2000, 3000, 4000 and 5000. The share of the rounds that the other side wins, by seed:

  | Pair | 1 | 1000 | 2000 | 3000 | 4000 | 5000 | Limit |
  |---|---|---|---|---|---|---|---|
  | EASY - p3 | 88 | 87 | 86 | 84 | 89 | 84 | 75 or more |
  | EASY - p6 | 45 | 48 | 47 | 46 | 43 | 52 | 40 or more |
  | NORMAL - p3 | 17 | 18 | 25 | 23 | 25 | 18 | 10 to 40 |
  | HARD - p3 | 0 | 0 | 0 | 0 | 0 | 0 | 2 or less |

  In the container `checks.sh` uses a seventh seed, 7000: 80, 48, 17 and 0%. The matches are the same on x86-64, on ARM and on a big-endian CPU (6 of them there).
- [x] **The stronger level wins more rounds on every stage**, with every seed. Over all: NORMAL 95% against EASY, HARD 100% against NORMAL (1403:0) and EASY.
- [x] **Alone, EASY and NORMAL score on all seven stages** and win every round that ends. Longest stand 3 s.
- [x] **How much they stand:** 5% of the time for a second or longer with something to do, 10% at most on one stage (Sky); HARD 1%. A setting with a pause of up to 110 pictures was about as strong and stood 30%, so it was not taken.
- [x] **Kept:** no file is EASY; NORMAL, chosen before a stage change, is saved when the match starts and is there at the second start, which then saves HARD; a broken file is EASY. `xlat_capture` checks all of it in three starts.
- [x] **Short script** gives the same hashes on x86-64 and in RPCS3. No new emulator test, and none plays more pictures. In RPCS3 a second start on the same folder also found NORMAL again.
- [x] **Speed:** estimated as in 056, 49 runs on all seven stages and all three levels: at most 14.5 ms for the slowest picture (limit 15.5), 3.5 to 4.7 ms in play, and pictures over 8.0 ms only at the allowed moments. The table in `docs/capture.md` stays right: on HARD the numbers are 056's.

## Watched (m6)
One strip a stage for EASY and for NORMAL, 12 pictures over 8 seconds, against p3, with the final numbers. It is a viewer on `scene.c`, outside the repo.
- **EASY** looks like a beginner. On Arena, Desert and Forest it carries a flag up two ledges, drops back to the floor and starts again. On Snow and Factory it loses the flag to a kick and goes back for it. On Sky it falls between the ledges. It moves in nearly every pair of pictures.
- **NORMAL** falls less and scores: on Arena it drops from the goal's edge, climbs again and places the flag within the strip.
- The menu with 1, 2 and 4 people: all four rows and PRESS START are readable. Pictures 45, 94, 104 and 108 of the translated game show the same, and NORMAL is still there after the change to Factory.

## Deviations from plan (and why)
- **No new source file for the lost flag.** It is about 25 lines in `bot.c`, as the coordinator allowed.
- **`matches.c` is in `tests/host/capture_levels/program/`.** The lane links all `.c` files of a test's folder, and this one is a program of its own.
- **Forest is left out of the test's pairs**, except EASY and NORMAL alone: its routes are Arena's, byte for byte, and gave the same lines.
- **A third start in `xlat_capture`**, 60 pictures, for the broken file. The PS3 test plays no more pictures than before.

## Changed expected files (and why)
- `xlat_capture.expected`, and `capture_frames.expected`, which is the same file:
  - 30, 45, 60, 72, 87, 94, 104, 108: the menu has a fourth row, and its rows moved.
  - 330 to 865: the computer plays on NORMAL. The sound's hash: other jumps, and the presses for the new row.
  - Unchanged: 1, 150 and 880.
- `xlat_capture_match.expected`: 120 and 4500 show the menu, and the sound has the presses for HARD. 1600, 2200 and 4240 are unchanged.
- `CAPTURE_KEPT_HASH` in `xlat_capture/script.h`: the second start has the presses for the new row and plays on HARD.
- New: `tests/host/capture_levels.expected`.

## Planted faults
| Fault | Found by |
|---|---|
| HARD draws one more random number | `capture_levels`: not upstream's lines |
| HARD sees a lost flag late | `capture_levels`: not upstream's lines |
| No limit of two misses | `capture_levels`, 44 lines |
| EASY and NORMAL swapped | `capture_levels`, 44 lines |
| Longer pause also at moving platforms | `capture_levels`, 7 lines |
| Longer pause also on belts | `capture_levels`, 7 lines |
| Sees a lost flag at once on all levels | `capture_levels`, 30 lines |
| `cpu.c` does not clear the counters | `capture_levels`, 6 lines, all of the pair with a place given away |
| The computer is not seeded from the match | `capture_levels`: not upstream's lines |
| `main.c` does not write the file | `xlat_capture` |
| `main.c` does not read the file | `xlat_capture`, but **only after a repair**, below |
| `main.c` loses the level at a stage change | `xlat_capture`, 21 lines |
| A broken file means HARD | `xlat_capture`, the third start |
| The file holds a byte, not a digit | `xlat_capture` |

The first version of the test missed the fault "does not read the file": the second start sounded the same on EASY. Now the second start goes one step right, so that it saves HARD only when
it found NORMAL. `CAPTURE_KEPT_HASH` was made again for that.

## Lanes run
**The complete run**, on commit `d421ed5` with base `33bab78`: `bash tools/lanes-container.sh --whole 'bash tools/checks.sh 059-capture-levels'` - exit 0 after 47 minutes, on the first try. Its last lines:

```
slowest: switch-ps3-emulator/capture_frames 961 s, tests-tools/package_test.sh 817 s, switch-ps3-emulator/starfall_frames 813 s
tools tests: 4 passed (4 on the disk)
host: 70 passed (69 + 1), 18 by exit code only
switch-host: 18 passed (18 + 0)
switch-ps3-emulator: 15 passed (15 + 0)
ps3-emulator: NOT RUN, the plan's lanes: line does not name it (15 tests)
big-endian: NOT RUN, the plan's lanes: line does not name it (46 tests)
ALL CHECKS PASSED
```

- `capture_frames` took 961 s, `starfall_frames` 813 s and `capture_replays` 568 s, each with its build; six jobs ran at once.
- Speed: at most 14.5 ms for the slowest picture, 3.5 to 4.7 ms in play. Strength with seed 7000: EASY - p3 80%, EASY - p6 48%, NORMAL - p3 17%, HARD - p3 0%.

Before it, single tests in the lanes container, on 2 processors:
- host: `bash tools/host-lane.sh tests/host/capture_levels tests/host/capture_music_test.c` - 2 passed, 0 failed, 18 s for both.
- switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh tests/switch-host/<test>` - `xlat_capture` passed (52 s), `xlat_capture_match` passed (56 s), `xlat_capture_replays` passed (31 s).
- switch-ps3-emulator: `PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh tests/switch-ps3-emulator/capture_replays tests/switch-ps3-emulator/capture_frames` - 2 passed, 0 failed, 7 minutes with both builds.
  **`capture_frames` met its limit of 60 s twice before that.** The cause is the two processors, not this ticket. On the same two, in turns, five runs each: the base took 52 to 59 s and this version 53 to 59 s, with the
  right lines whenever the folder was empty at the start. The base's own lane test passed there once. The first failure also came while other work ran on the Mac. The limit is as it was.
- `checks.sh`, its two functions run one job after the other in the container, 8 minutes: 0 failed. That is the replays and matches on a big-endian CPU, the levels made again, the package with `make -j3 pkg` and its files, 49 speed
  runs, the table with seed 7000, and the messages for missing and broken files. After it only the second start of `xlat_capture` changed.

## Known gaps / doubts
- **No person has played against EASY.** The models know every route by heart; the owner's play decides.
- **Two computers can block each other.** One of about 500 matches of NORMAL against HARD, on Desert, ended with 407 s of standing: HARD stood on the guard's head right above the flag and stepped one pixel left and right. Both follow upstream's code there, and neither the longer pause nor the lost flag was involved. It did not come in 480 matches of HARD against HARD, nor in 480 of NORMAL against NORMAL. A person who moves near them ends it.
- **Sky is slow at every level.** EASY alone once needed 536 s for a flag.
- **EASY can miss often at one ledge:** up to 16 falls in a row in the worst of 2,520 matches. At most two in a row are on purpose.
- One command of mine, `git fetch --dry-run`, reached GitHub although the task says no network. It changed nothing.
- A save at each press, instead of one at the match's start, would not be found by a test.
- The gap in the sound and the 40.7 ms picture are as they were (decision 7).

## Round 1 fixes
The five points of the fix plan in `04-triage.md`, and nothing else. No limit and no strength changed.
1. The CPU row stops at EASY and at HARD, without a sound there (`setup_menu` in `capture.patch`). Both arrows stay.
2. `xlat_capture_match/script.h` and `count.c` go right twice from EASY to HARD. The match script presses right a third time, which must do nothing.
3. The third start of `xlat_capture` presses left on EASY first, then plays on NORMAL, quits to the title and starts a match on EASY. The kept digit must be 2. It has 100 pictures instead of 60, on x86-64 only.
4. `docs/capture.md`: the ends of the row, and how long an even match can last.
5. The owner's checks 1 and 2, here and in `01-plan.md`.

**Changed expected lines:** one, the `audio` line of `xlat_capture_match.expected`. The way to HARD is two presses with a sound instead of one. All its pictures, `xlat_capture`, `capture_frames` and `capture_levels` are as before.

**Tests**, single, in the container with 3 processors: `capture_levels` passed (68 s), `xlat_capture` passed (127 s), `xlat_capture_match` passed with its new line (57 s). The first two ran side by side with a first run of the third. The count program with the new presses still reaches HARD: 10.9 ms
for a won round on Arena, as before.
**Not run:** the replays and `capture_frames`. The patch changes only what a press at an end of the row does, and neither has one. The complete run had both, and they passed.

| Fault, planted in a copy | Found by |
|---|---|
| The row goes round at its ends | `xlat_capture`, the kept digit; `xlat_capture_match`, 5 lines |
| `kept` is not updated after a save | `xlat_capture`, the kept digit |

## Owner's checklist and results
In RPCS3 with the keyboard, then on the PS3:
1. The match menu has CPU with EASY, and all four rows and PRESS START are easy to read. The row stops at its ends: left on EASY stays EASY, right on HARD stays HARD.
   Result:
   Log or screenshot:
2. One match on EASY, one on NORMAL, on a stage you know. Can you win on EASY? Is NORMAL a good fight? How long did each take, and how did the first round go? An even match can last a quarter of an hour or more.
   Result:
   Log or screenshot:
3. Does the computer look like a player who makes mistakes? Look for standing still, the same jump again and again, and falling without end.
   Result:
   Log or screenshot:
4. One match on Sky and one on Factory on EASY: the computer scores there too.
   Result:
   Log or screenshot:
5. Choose NORMAL, start a match (that saves it), leave the game, start it again: it still says NORMAL.
   Result:
   Log or screenshot:
6. TEAMS with the computer on your side: is the partner of use?
   Result:
   Log or screenshot:
