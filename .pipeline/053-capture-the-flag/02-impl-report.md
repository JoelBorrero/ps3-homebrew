---
status: awaiting-owner
round: 1
---
# Implementation report

Capture the Flag plays from the title to the end of a match, with 1 to 4 players on 7 stages, with sound effects, pads and computer
players. It has no music, which is the next ticket. All tests that this ticket
adds or changes pass on x86-64, on a big-endian CPU and in RPCS3. The complete run passes. Nobody has seen the game on a PS3 yet.

## Done (map to acceptance criteria)
- [x] `recomp.py --stats` reports `unsupported: 0` (`generate.sh` stops otherwise). In `translator/` only the two `GetAttached` calls and
  their flag changed, and no expected files but the four of the input tests.
- [x] All 33 replays (62,594 steps) end on upstream's hashes on x86-64, on a big-endian CPU under QEMU, and in RPCS3.
- [x] The scripted match gives the same 23 picture hashes and the same sound hash on x86-64 and in RPCS3. All 889 pictures go through the
  picture hook: one that does not is an error line in both tests. A build with clang on the Mac (ARM64) gave the long match's hashes too.
- [x] The short script covers everything the plan lists.
- [x] The long script (x86-64 only) has a match won by three rounds, the winner's screen and the match menu again.
- [x] Speed, estimated: table below. All play pictures are under 8.5 ms, two on Factory over 8.0 (deviation 6). The slowest is 14.3 ms.
- [x] Two builds give the same assets, on the Mac and in the container. New levels and routes, made in an empty folder, equal the
  committed ones.
- [x] No file from a row marked **out** is there (`ticket_before` looks). The package has `CREDITS.txt` and every sheet (`ticket_after`).
- [x] The game stops with a message when a sheet is missing or short, a level is cut off, or a route file is another level's: four cases
  in `ticket_after`.
- [x] No text in the game names an N64 button (`ticket_before` looks).
- [x] No ELF, translated C, SELF or package is in the repo.

## Two people against the computer: in this ticket
The match menu's CPU row had nothing left to choose, so it is TEAMS now. No new row, about 40 lines, no change to the rules.

## Speed table
Estimated by 040's method at its **high** end, from exact counts, after round 1. A picture has 16.7 ms. Three runs a stage: one player who runs,
jumps, dashes and attacks, with three computer players and one pause; four such players with a pause, and a second one because three pads
are pulled out in the same picture; and two computer players who win rounds, 3,600 pictures.

| Stage | Play, mean | Slowest, one player | Slowest, four players | Slowest, won rounds |
|---|---|---|---|---|
| Arena | 3.5 ms | 10.3 ms | 10.5 ms | 10.7 ms |
| Forest | 3.5 ms | 10.3 ms | 10.5 ms | 9.6 ms |
| Desert | 4.2 ms | 11.1 ms | 11.2 ms | 10.7 ms |
| Snow | 3.5 ms | 10.3 ms | 10.5 ms | 13.5 ms |
| Lava | 3.5 ms | 10.4 ms | 10.5 ms | 13.2 ms |
| Sky | 3.6 ms | 10.4 ms | 11.3 ms | 10.7 ms |
| Factory | 4.5 ms | 11.4 ms | 11.5 ms | 14.3 ms |

Over 8.0 ms are only the pauses, the won rounds, and on Factory the first two pictures of a round (8.2 to 8.4 ms).

The check found a real fault: the picture that wins a round was at 21.6 ms, because it drew two canvases. The port now spreads them over
two pictures. No picture's hash changed.

## Planted faults, each taken out again
| Fault | Caught by |
|---|---|
| One tile of the committed Arena level changed | `xlat_capture_replays`: "cpu_capture: the routes do not fit the level", 32 of 33. The others do not touch that tile |
| One input of a replay changed (jump to down) | `xlat_capture_replays`: "capture: ... FAIL", 32 of 33 |
| The levels' bytes in swapped pairs, in the PS3 build's `rt_sdl_host_file` | `capture_frames` in RPCS3: "capture: not a level: arena.lvl" and no picture. My first try at this fault swapped nothing, because of a wrong condition in the fault itself, and passed; this is the second |
| Mirrored sprites one pixel off, in the port | `xlat_capture`: all 21 pictures differ |
| The layer not drawn again after a stage change | `xlat_capture`: 17 pictures differ, from picture 100 |
| Effects started one picture late | `xlat_capture`: the sound hash, and only that |
| `GetAttached` always 1 | `xlat_capture`: 6 lines, from picture 735; `sdl_input_test` checks it too (its new lines) |
| The computer plays places that have a pad | `xlat_capture`: 17 lines, from picture 330 |
| A `RenderCopy` after the frame | `xlat_capture`: 889 error lines, "the RSX cannot scale it" |
| A sheet missing from the package | `ticket_after`: "the package's files are not those of another build", "Only in ...: flag.rgba" |
| `CREDITS.txt` missing from the package | `ticket_after`: "the package has no CREDITS.txt" |
| Two N64 button names back in the patch, and an `arena.png` | `ticket_before`: both named |

## Deviations from plan (and why)
1. The pause menu's order is RESUME, CONTROLS, RESTART, CREDITS, QUIT TO TITLE. The plan names CREDITS before RESTART. Upstream's numbers of
   the first three items stay as they are, because the rules know the items by number.
2. Computer players are called "CPU" over the heads and in TEAMS, not P2 to P4, so a person finds their own character at once.
3. A pad without a place can also take a place whose own pad is out. The plan's table allows it ("its own old one first"); it means that a
   player can go on with another pad.
4. The long match is on Desert, with player 1's pad pulled out in the match menu, so that two computer players play for red. The match I
   tried first took 9 to 11 s, too near the lane's limit of 10 s. The start picture (199) was searched for: it gives one of the shortest
   matches. That still took 8 s on a busy machine. So the test now draws only the 20 pictures up to each checkpoint in full. All steps of the
   game and all sound still run, and the hashes are the same as with every picture drawn. It takes 3 s.
5. `.gitignore` has one line more, `apps/capture/romfs/`, as `apps/sdlrender` has. The plan did not name the file.
6. The speed check allows pictures over 8.0 ms only at the moments that the plan names, up to three pictures each: a match's start, each pause
   and its end, each won round and the next one's start. That is 3 moments with one player, and 5 in the two other runs.
7. `ports/capture/make-levels.sh` is new: the checks and the README use it to make the levels again.

## Lanes run
**Complete run**, on commit `9daf2ad` with base `044f2bb` (`main` with 051, 052 and 054), 2026-12-25: passed at the first try, exit 0, 44 min 39 s
with 6 processors. Its last lines:

```
slowest: tests-tools 1475 s, switch-ps3-emulator/capture_frames 896 s, switch-ps3-emulator/starfall_frames 748 s
host: 68 passed (68 + 0), 18 by exit code only
switch-host: 18 passed (15 + 3)
big-endian: 46 passed (46 + 0), 7 by exit code only
ps3-emulator: 15 passed (15 + 0)
switch-ps3-emulator: 15 passed (13 + 2)
ALL CHECKS PASSED
```

**Before it, in the first round**: single tests, all in the lanes container.
The times are with other tickets' containers running, so they are longer than on a free machine. Each includes making and compiling
the C.
- host: `bash tools/host-lane.sh tests/host/sdl_input_test.c` - PASS, 9 s
- big-endian: `bash tools/big-endian-lane.sh tests/big-endian/sdl_input_test.c` - PASS, 12 s. The replays under QEMU (`ticket_after`): same
  output as x86-64.
- switch-host (`HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh tests/switch-host/<test>`): `xlat_capture` PASS, 112 s;
  `xlat_capture_match` PASS, 116 s; `xlat_capture_replays` PASS, 100 s; `xlat_sdlinput` PASS, 40 s; `xlat_starfall` PASS, 62 s. The program of
  the match test runs 3 s, of 10 s.
- switch-ps3-emulator (`PS3_TIMEOUT=300 PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh tests/switch-ps3-emulator/<test>`):
  `capture_replays` PASS, 267 s; `capture_frames` PASS, 435 s, most of it the PS3's compiler; `sdlinput_frames` PASS, 120 s.
- ps3-emulator: not run then. Three of its tests, `heap_budget`, `xlat_cthreads` and `xlat_cthreads_lse`, compile the translator's runtime, which
  this ticket changes; the complete run has them.
- `ticket_before` and `ticket_after`: no failure, on the real package; `ticket_after` takes 99 s with 3 processors. They ran by themselves, not through `tools/checks.sh`
- The private word list, paths, e-mail addresses and home-network addresses: none in the 147 new or changed files, `third_party/capture`
  included.

## Round 1 fixes
All from the fix plan in `04-triage.md`, nothing else.

1. **m1.** The picture that changes the stage keeps `humans`, so TEAMS says "P1 P3 VS CPU" there. A checkpoint is on it (104).
2. **m2.** A pause now makes the dark canvas from the bright one, a copy and one dark fill, in place of drawing it anew. It takes about 20 lines
   with its function, not ten; I kept it because it is small, and no pixel changes. Pauses take at most 11.5 ms, also with four players
   and three pads pulled out in one picture (it was 16.8). The slowest picture of all is now a won round on Factory, 14.3 ms.
   The speed check has the three runs of the table, 21 in all. Its won run has two rounds on some stages, so it allows 5 moments over 8.0 ms, not 3.
3. **m3.** `ports/capture/romfs.sha256` has the hashes of all 42 sheets and sounds; `ticket_after` makes the list anew and compares.
   **m4.** `docs/capture.md` says that a sound cut short plays short without a message.
4. **The short script.** Pad 1 joins with Cross, stick up is used, and PLAYERS goes below the number of people. It has 23 checkpoints: 100 is gone,
   87, 104 and 108 are new.
5. **Nits.** `generate.sh` stops with a message when its folder is in a Git repo; `new-assets/` starts a new build; `save` is out of the Pillow
   stand-in; the sentence on the ps3-emulator tests above is right now.

**Expected hashes that changed**: only the short script's, in its two files, which are the same.
- 1, 30, 45 and 75 stay.
- 150 to 880: the stage changes at picture 103, not 92, because the new presses come before it. The stage's clock starts there, so clouds, belts and
  the computer's play are at another point. Proof: the old script with only this press moved gives all the new picture hashes from 104 on.
- The sound: the same, and the clicks of the new presses.
- The old script with the new `main.c` gives all its old hashes, so the fixes themselves change no picture that was checked.

**Faults planted again**, each in a copy:

| Fault | Caught by |
|---|---|
| The press that joins also acts: Cross starts the match | `xlat_capture`, 23 lines, from picture 45 |
| `fit_places` not called | `xlat_capture`, 21 lines, from picture 87 |
| Stick up does nothing | `xlat_capture`, 21 lines, from picture 87 |
| m1 undone | `xlat_capture`, picture 104 and only that |
| The layer not drawn again after a stage change | `xlat_capture`, 18 lines |
| `GetAttached` always 1 | `xlat_capture`, 6 lines, from picture 735 |
| Player 3's sheet as player 4's, and a sound cut short | the list of hashes, both named |

Of the review's list these still have no test: another pad gets a pulled-out place first, a pad pulled out on the winner's screen, old textures
not freed, and the attack downwards one row off.

**Pictures I looked at**: the second player's join (45), PLAYERS lowered (87), the stage change (104, 108) and the pulled-out pad's pause (735).
All are right. `owner/screens.png` is new.

**Tests run again**, in the lanes container, by themselves and not through `tools/checks.sh`:
- switch-host: `xlat_capture` PASS, 109 s; `xlat_capture_match` PASS, 138 s; `xlat_capture_replays` PASS, 82 s. The last two keep their expected files.
- switch-ps3-emulator, `PS3_TIMEOUT=300`: `capture_frames` PASS, 843 s; `capture_replays` PASS, 425 s; `starfall_frames` PASS, 364 s (it uses the changed Makefile).
  The times are long because other tickets' containers, and this ticket's checks, ran beside them.
- `ticket_before` and `ticket_after`: no failure, on a package built from these files; `ticket_after` took 268 s beside the emulator tests.
- `new-assets/`: a second `make` starts nothing; after a touched `hearts.png` (its folder has a space in its name) it runs `generate.sh`.
- Private words, paths, e-mail and network addresses: none in the changed files.

## Known gaps / doubts
- Nobody has seen the game on a PS3 or heard it. RPCS3 ran headless: its pictures were compared by hash, never looked at.
- The speed is an estimate. Reading the files at a stage change is not in it; the menu may stop for a moment there.
- The Pillow stand-in was never compared with Pillow itself. The pictures it makes were looked at.
- `make-levels.sh` and the replays do not cover Forest's own level file with a replay: upstream has none for it. Its cells are Arena's.
- On Desert the dark blue player 4 stands before dark spikes near the ground. It can be seen, but less well than elsewhere.
- `third_party/capture/LICENSE`, and `CREDITS.txt` with it, has the author's real name: the MIT licence asks for it. The game itself shows the
  account name.
- While a round's winner is shown, a pad that is pulled out does not pause; the computer then has the place (the plan's table).

## Pictures for the owner
Outside the repo, in the ticket's scratch folder, `owner/`: `screens.png` (every screen) and `stages-1.png` to `stages-4.png` (all seven
stages with four players).

## Owner's checklist and results
In RPCS3 with the keyboard as one pad, then on the PS3 with up to four pads:
1. Title, match menu, one match against the computer to the winner screen, and a second match. Is it fun, and is the computer too strong?
   Result:
   Log or screenshot:
2. The picture: right shape, black bars at the sides, sharp pixels, nothing cut off on the TV.
   Result:
   Log or screenshot:
3. All seven stages: movement stays smooth, and the dark blue player 4 is easy to see on Lava and Factory.
   Result:
   Log or screenshot:
4. Effects sound at the right moment and at a good volume.
   Result:
   Log or screenshot:
5. PS3 only: two to four pads join; switch one off: the game pauses and names the player; after RESUME the computer plays; switch it on,
   press Cross, and the place is yours again. Two people together against the computer (TEAMS).
   Result:
   Log or screenshot:
6. CONTROLS and CREDITS are readable from the sofa. SELECT on the title goes back to the XMB.
   Result:
   Log or screenshot:
7. Send the work-time lines from the log.
   Result:
   Log or screenshot:
