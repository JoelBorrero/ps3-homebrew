---
status: awaiting-owner
round: 1
---
# Implementation report

Hydra Harmonics has matches of 1, 3 or 5 rounds, a mark for each head, an icon, and the leftovers of 060. The fourth complete run passed; the three
before it did not (see "The complete run").

## Done (map to acceptance criteria)
- [x] `match.c`: `hydra_rules` adds up matches of 1, 3 and 5 rounds with fixed scores, also below 0, checks 625 results for shared wins, and that a new match begins at 0.
- [x] Matches of 1, 3 and 5 rounds go from WHO PLAYS? to the last board, and a new one begins with 0 points (`hydra_match`: `one-round`, `three-rounds`, `boards`, `five-rounds`).
      `three-rounds` plays its rounds with bites, and has a pause in the last beats of each.
- [x] The points stay with the head when its controller goes and when somebody joins, in a round and on a board (`pulled-out`, `pulled-at-a-board`). WHO PLAYS? ends the match.
- [x] A press before the buttons does nothing (`one-round`, `three-rounds`). Up and down stop at 1 and 5 (`menus`).
- [x] 600 presses of Cross leave "THE MATCH" there, START begins a new one (`three-rounds`). One Circle or SELECT keeps the points, two end the match (`end-match`).
- [x] Pulled out at a board: the next round begins with the pause that names the player (`pulled-at-a-board`). A fifth controller cannot take a named head; after START it can (`more-controllers`).
- [x] Marks: 84 notes (4 heads, 7 kinds, 3 steps) have their head's cell of `marks.rgba` and are otherwise the same as without marks; the white ones are the same byte for byte (`marks`).
- [x] `romfs.sha256`: only `note-0` to `note-3`, `floor-light` and `floor-bottom` changed, and `marks` is new. `ticket_before` checks that.
- [x] All old lines of `hydra_rules.expected` stay; 4 are new. In the short script pictures 1, 18 and 885 stay. Before the marks, all 25 stayed with the wide floor.
- [x] The short script gives the same on x86-64 and in RPCS3.
- [x] The pause names one, two and four controllers. A fifth one gets a free head, or none when four play. The stick downwards picks the lower row. HOW TO PLAY on HARD is the right one (picture).
- [x] The first sample after a cut is the one before it, and a stopped tune is silent after 30 ms (`cuts`, 40 places in the tune). The lines on the clock did not change.
- [x] The speed check passes with the old limits, also over a translated match of 3 rounds. See below.
- [x] The package's `ICON0.PNG` is the committed file (`cmp` on an unpacked package that `tools/package.sh --build` made; 4 min 6 s).

### The speed (estimate, by 060's method)
| | Mean in play | Slowest in play | Slowest | Before: mean, slowest |
|---|---|---|---|---|
| One player, EASY | 6.1 ms | 7.1 ms | 9.5 ms | 6.7, 9.9 ms |
| One player, NORMAL | 6.3 ms | 7.7 ms | 9.6 ms | 6.9, 10.0 ms |
| One player, HARD | 6.1 ms | 8.0 ms | 9.6 ms | 6.7, 10.0 ms |
| Four players, HARD | 6.3 ms | 8.0 ms | 9.7 ms | 6.9, 10.0 ms |
| Match of 3 rounds, two players, NORMAL | 6.3 ms | 7.8 ms | 9.7 ms | - |

NORMAL with the old floor of 2 pixels and everything else new: 6.9 ms, slowest 10.2. So the wide floor saves 0.6 ms, the most that the plan expected, and m8 (the open curtain as a picture) was not needed.

## Deviations from plan (and why)
- **A controller gets the head back that it had** when it was pulled out, also when its number is another one (m9 says: the one with the head's number). Without it, controller 5 on head 2 would
  come back to another head and lose its points. Four lines in `main.c`; case `more-controllers`.
- **`main.c`'s loop is now two functions**, `open_game` and `show_picture`, and `main` calls them. So the test calls them from ordinary code, one picture after the other. The game's `main` itself (8 lines) is not run by `hydra_match`, but by the short script.
- **"ROUND 2 OF 3" is not on the curtain during a pause**: it stuck out on both sides of the pause's board.
- **"The strip is one picture too narrow" is not caught by the short script**, as the plan thought. The drawing repeats a strip that is too narrow, so the picture is right and only the speed suffers. `romfs.sha256` catches it.
- **The small SDL2 is 324 lines** and its header 91, not about 150.
- The end of the short script has a second SELECT, since a match needs two (also in the run with the kept files).
- `count.c` knows the board by its lower edge, not by its title: titles differ now.
- The icon stays: it costs one line in the Makefile.

## Changed pictures and sounds
I looked at every picture before I fixed its hash. The sheets are in the scratch folder's `deliver/`.
- `xlat_hydra.expected` and `hydra_frames.expected` (equal): 22 of 25 pictures and the `audio` line.
  - 50, 60, 860: WHO PLAYS? has the line for the rounds, and marks on its notes. 60 shows 1 ROUND.
  - 85, 120: HOW TO PLAY has marks, "YOUR MARK, OR WHITE: 1", and pairs further apart.
  - 130, 190: the round's name on the curtain, and the signs with marks. 360 to 585, 645, 675, 735 to 818: marks on notes, necks and signs.
  - 606, 620, 705: the pause's new lines.
  - `audio`: the smoothed cuts and two ticks for the rounds. The number of samples is the same.
- `hydra_rules.expected`: 4 new lines. `hydra_match.expected` is new, with 39 pictures.
- `count.c`: `EASY_PICTURE` and `MATCH_PICTURE` in place of `RESULT_PICTURE`.

## Planted faults
Each in a copy outside the repo. All were caught.

| Fault | Caught by |
|---|---|
| The last round counts once; a single round counts double | `hydra_match`: `three-rounds`, `boards`, `five-rounds`; `one-round` |
| Equal points give one winner | `hydra_match`: 3 pictures of winners |
| Points are not cleared | `three-rounds`, `one-round`, `five-rounds`, `end-match` |
| Points go with the controller (the match's; the round's) | `pulled-out`, `pulled-at-a-board` |
| A press before the buttons counts | `one-round`, `three-rounds` |
| The round before the last says X2 | picture `curtain-2` |
| Cross takes "THE MATCH" away | `three-rounds` |
| One press ends the match | `end-match` |
| Pulled out at a board is forgotten | `pulled-at-a-board` |
| A fifth controller takes the named head; a controller does not get its own head back | `more-controllers` |
| Heart and clover change places in `marks.rgba` alone; in `draw_mark` alone | `marks`, `romfs.sha256`; nearly all pictures of `hydra_match` |
| Two heads with each other's mark on the sour notes; a mark on the white note | `marks`, `romfs.sha256` |
| A sign is not drawn again when somebody joins | pictures of `sign` and five others |
| The strip is narrower than the picture | `romfs.sha256` only, see above |
| `pad < PLAYER_MAX` taken out; the stick's lower limit gone | `more-controllers`; `rows` |
| The second pulled controller is forgotten | `pulled-out` |
| HARD with EASY's text | picture `rules-hard` |
| The cut moves the tune's counter; is not smoothed; does not fade | `cuts` |
| UP goes past 5; the winners' grin is the last round's | `menus`; `boards` |

The second to last row first showed a gap: in `boards` the match's winner had also won the last round. I changed the points there, and then it was caught.

## Lanes run
In the lanes container with 3 processors, only the tests of changed files.
- host: `bash tools/host-lane.sh tests/host/hydra_rules tests/host/hydra_match` - 2 passed, 0 failed. `hydra_match` runs in 1.2 s on the Mac.
- switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh tests/switch-host/xlat_hydra` - 1 passed, 0 failed (56 s, with a run of the host tests beside it).
- switch-ps3-emulator: `PS3_TIMEOUT=300 PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh tests/switch-ps3-emulator/hydra_frames` - 1 passed, 0 failed
  (5 min 47 s with the build; the lane does not print the test's own time, which stayed below its limit of 300 s).
- `checks.sh` by hand, not through `tools/checks.sh`: `ticket_before` (5 s) found nothing. `ticket_after` (3 min 25 s on 3 processors) found one thing: `hydra_match` did not build with the
  sanitizers, because GCC warned about a buffer of 8 bytes in the test. The buffer is larger now, and I ran this part again with the same commands: it passes (8 s) and prints the expected lines.
  `ticket_after` was not run again as a whole. Its other parts passed: the rules on big-endian and with the sanitizers, the strength, the made files, five counted runs, the stop cases, and the package with its icon.
- The first host run of the finished `hydra_match` failed on six pictures. I had taken the hashes from a build on the Mac, where clang puts a*b+c into one step, which moves some pixels. With
  `-ffp-contract=off`, as the game itself is built, the Mac gives the lane's values. I looked at the six pictures and took those values. The faults were planted again after that.

### The complete run
`PRIVATE_WORDS=<word list> caffeinate -is bash tools/lanes-container.sh --whole 'bash tools/checks.sh 061-hydra-match'`, runs 1 to 3 on `b36586b`, run 4 on `a06c6e0`, which adds only this report and hydra's row in
`apps/versions.txt`. **Run 4 ended `ALL CHECKS PASSED`.** No limit was changed. The seconds are those of the whole job with its
build; the lane does not print the program's own time.

| | Run 1, 30 December | Run 2, 31 December | Run 3, 31 December, 23:52 | Run 4, 1 January, 05:42 |
|---|---|---|---|---|
| Result | `CHECKS FAILED`, 8 jobs | `CHECKS FAILED`, 11 jobs | `CHECKS FAILED`, 6 jobs | `ALL CHECKS PASSED` |
| Whole time | 1 h 28 min 42 s | 1 h 45 min 17 s | 1 h 19 min 55 s | 50 min 37 s |
| Slowest jobs | `capture_frames` 2487 s, `hydra_frames` 2308 s, `package_test.sh` 1972 s | `capture_frames` 3508 s, `package_test.sh` 2679 s, `hydra_frames` 2329 s | `capture_frames` 1997 s, `starfall_frames` 1897 s, `package_test.sh` 1509 s | `capture_frames` 1324 s, `hydra_frames` 1062 s, `package_test.sh` 979 s |
| `hydra_frames` | 2308 s, time limit | 2329 s, time limit | 1460 s, passed | 1062 s, passed |
| `capture_frames` | 2487 s, time limit | 3508 s, time limit | 1997 s, time limit | 1324 s, passed |
| `starfall_frames` | 1401 s, passed | 1664 s, passed | 1897 s, passed | 790 s, passed |
| `capture_replays` | 1418 s, time limit | 2254 s, passed | 1048 s, passed | 728 s, passed |

- **Run 1 failed in** `capture_frames`, `capture_replays`, `hydra_frames`, `maths_frames`, `sdlcolours_frames` (limit of 300 s), `xlat_capture`, `xlat_capture_match` (`generate.sh`, limit of 120 s), and `small_tools_test.sh`
  (`rpcs3_run`: "No record of process", a process that was gone before the test looked). All eight passed alone afterwards, one after the other.
- **Run 2 failed in** `breakout_frames`, `capture_frames`, `hydra_frames`, `maths_frames` (300 s), `xlat_capture`, `xlat_capture_match`, `xlat_capture_replays`, `xlat_hydra`, `xlat_starfall`, `xlat_starfall_boss` (`generate.sh`, 120 s), and
  `lanes_test.sh` (its `nxhello_frames`, a time limit too).
- **Run 3 failed in** `capture_frames` (300 s), `xlat_capture`, `xlat_capture_match`, `xlat_hydra`, `xlat_starfall`, `xlat_starfall_boss` (`generate.sh`, 120 s).
- **Why:** no job printed a wrong result. Flutter tests of another project ran on the same Mac. In run 1 the load was about 100 on 8 cores at the end. Run 2 began at a load of 8; the tests came back in its first minute
  and were among the two busiest programs in 77 of 103 samples, one a minute; the mean load was 37. A program of ours then got 40 to 48 % of a core, with the same CPU time as before. The Mac did not sleep in either run.
- **Why, run 3:** it began after 10 minutes without a Flutter test, but the load was already 245 and rose to 689 at 00:06; it stayed above 200 until about 00:22. The first Flutter test came at 00:39. What made the load before that is not
  known: nothing recorded the processes until 00:48. Then 4.7 of 5.1 GB of swap were in use, so a lack of memory is likely, not proven: the Mac has 8 GB for everything, and the other project's containers and tests,
  an RPCS3 window that was open for 3 days, Docker and our run do not fit together. "No Flutter test" alone does not mean that the Mac is free.
- **Run 4** began when the load had been below 6 for 10 minutes, with at most one Flutter test and no other container of ours. A first start at 05:26 was stopped after 2 minutes, because several Flutter tests came back;
  it does not count. Last lines: tools tests 4 passed, host 72 passed, switch-host 19 passed, switch-ps3-emulator 16 passed, `ALL CHECKS PASSED`.
- **The load rose again in run 4,** from 22 at 05:57 to 687 at 06:04, and fell below 30 at 06:13. The processes of an iOS simulator that starts (`SpringBoard`, `simctl`) are in the log from 06:02 to 06:09, and no Flutter
  test. So a simulator's start is the likely cause, in run 3 too, where nobody recorded it. At most 2.0 GB of swap were in use then, so the load can rise like this without full swap. Run 4 passed in spite of it.

## Known gaps / doubts
- The other tests of the lanes were not run. No file they compile changed, but `apps/sdlrender/Makefile` has one more line, for `hydra` only.
- The emulator test takes 219 s of its 300 (measured by the reviewer; 186 to 272 s before). Its script should not grow.
- When all four controllers are out, START of any other one goes on with one of their heads, and the others are free (since round 1 of the review).
- When two controllers are put back in the other order, the PS3 may give them each other's numbers. Then each takes the other's head. The names on the signs show it. The owner's check 4 looks at it.
- `hydra_match` runs on a small SDL2 of its own. It checks the game, not the runtime.
- Speed, clicks and the marks from the sofa were not tried on a PS3.

## Round 1 fixes
The four points of the fix plan in `04-triage.md`, and nothing else.
1. **All four controllers are out:** START of a controller that has no head frees the four heads and takes one, in a pause and on a board. Cross does not, and nobody can do it while
   somebody plays (`join_anyway` in `main.c`). In a pause the round goes on at once, as with a player's START.
2. **The grin follows the board:** when it shows the points of the match so far, the one who leads grins.
3. **New checks in cases of `hydra_match` that were there**, for the faults that no test saw. The check for a sound device that comes back assumed in which picture it takes a block; now it
   waits for the block.
4. `docs/hydra.md` says both, and this report has the time of `hydra_frames`.

Changed pictures, 3 of `hydra_match`, all for the grin. I looked at each before I fixed its hash:
- `after-2`: P2 leads with 17 points and grins; before it was P1, who had won the round.
- `nobody` and `two-joined`: the fourth head leads with 8 points and grins alone; before all four did, because the round had ended 0 to 0.

`xlat_hydra.expected`, `hydra_frames.expected`, `hydra_rules.expected` and the script did not change, so `hydra_frames` was not run again.

| Planted fault | Caught by |
|---|---|
| The menu keeps who was pulled out | `pulled-at-a-board` |
| `person_won` keeps an old "P2" | `pulled-out` |
| The controller with the head's own number cannot take the named head | `more-controllers` |
| The board of all points also after round 1 | `five-rounds` |
| No jingle for the match's winner; the menus' tune too early | `boards`, one check each |
| `music.last` holds the effects | `cuts` |
| The grin follows the match only at its end | `boards`, and the 3 pictures |
| No way on when all four are out; Cross frees the heads too | `more-controllers` |
| A stranger's START frees a head while somebody plays | `more-controllers` |

The last one passed at first, so I added a check. The 24 faults of before were planted again and are still caught.

Runs on the final code, in the lanes container with 3 processors:
- host: `bash tools/host-lane.sh tests/host/hydra_rules tests/host/hydra_match` - 2 passed, 0 failed.
- switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh tests/switch-host/xlat_hydra` - 1 passed, 0 failed (55 s, with the host tests beside it).
- `ticket_before` (3 s) and `ticket_after` as a whole (3 min 54 s), by hand, with a new package of `tools/package.sh --build`: nothing wrong. The five counted runs have the same times and
  the same last boards as before.
- Not run at that time: the complete run of `tools/checks.sh`, and `hydra_frames`. Both passed later, in run 4.

## Owner's checklist and results
In RPCS3 with the keyboard, then on the PS3. 060's checks on the tune and the beat stay open and can be done with this version.
1. Play a match of 3 rounds with friends. Is it clear who leads, that the last round counts double, and who won? Is 3 the right preset?
   Result:
   Log or screenshot:
2. Is the wait between two rounds too long or too short?
   Result:
   Log or screenshot:
3. Do you see the marks from the sofa? Do they disturb somebody who does not need them? If you know somebody with a red-green weakness: can they find their notes?
   Result:
   Log or screenshot:
4. Pull two controllers out at once: the pause names both. Put them back, once in the other order: whose head and points does each one get?
   Result:
   Log or screenshot:
5. Is there a click when you pause, go on, or turn the music off?
   Result:
   Log or screenshot:
6. The icon in the PS3's menu and in RPCS3's list.
   Result:
   Log or screenshot:
7. Send the work-time lines from the log.
   Result:
   Log or screenshot:
