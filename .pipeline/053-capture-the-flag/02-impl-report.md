---
status: awaiting-owner
round: 1
---
# Implementation report

Capture the Flag plays from the title to the end of a match, with 1 to 4 players on 7 stages, with sound effects, pads and computer
players. It has no music, which is the next ticket. All tests that this ticket
adds or changes pass on x86-64, on a big-endian CPU and in RPCS3. No complete run was made, and nobody has seen the game on a PS3 yet.

## Done (map to acceptance criteria)
- [x] `recomp.py --stats` reports `unsupported: 0` (`generate.sh` stops otherwise). In `translator/` only the two `GetAttached` calls and
  their flag changed, and no expected files but the four of the input tests.
- [x] All 33 replays (62,594 steps) end on upstream's hashes on x86-64, on a big-endian CPU under QEMU, and in RPCS3.
- [x] The scripted match gives the same 21 picture hashes and the same sound hash on x86-64 and in RPCS3. All 889 pictures go through the
  picture hook: one that does not is an error line in both tests. A build with clang on the Mac (ARM64) gave the long match's hashes too.
- [x] The short script covers everything the plan lists.
- [x] The long script (x86-64 only) has a match won by three rounds, the winner's screen and the match menu again.
- [x] Speed, estimated: table below. All play pictures are under 8.5 ms, two on Factory over 8.0 (deviation 6). The slowest is 15.1 ms.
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
Estimated by 040's method at its **high** end, from exact counts. Stages 0 to 6: one player who runs, jumps, dashes and attacks, three computer
players, 1,300 pictures with one pause. The last row: a round won in 1,800 pictures. A picture has 16.7 ms.

| Stage | Play, mean | Slowest picture | Pictures over 8.0 ms |
|---|---|---|---|
| Arena | 3.5 ms | 14.3 ms | the pause |
| Forest | 3.5 ms | 14.3 ms | the pause |
| Desert | 4.2 ms | 14.7 ms | the pause |
| Snow | 3.5 ms | 14.2 ms | the pause |
| Lava | 3.5 ms | 14.1 ms | the pause |
| Sky | 3.6 ms | 14.3 ms | the pause |
| Factory | 4.5 ms | 15.1 ms | the pause; the match's first two, 8.3 and 8.4 ms |
| A won round (Desert) | 4.3 ms | 13.9 ms | the won round's two, 13.9 and 13.8 ms |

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
6. The speed check allows the pictures over 8.0 ms at three moments, two pictures each: the match's start, a pause and its end (or a won
   round and the next). The plan names the same moments.
7. `ports/capture/make-levels.sh` is new: the checks and the README use it to make the levels again.

## Lanes run
Single tests, no complete run, as asked. All in the lanes container.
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
- ps3-emulator: not run. Its tests do not use what changed; the complete run has them.
- `ticket_before` and `ticket_after`: no failure, on the real package; `ticket_after` takes 99 s with 3 processors. They ran by themselves, not through `tools/checks.sh`
- The private word list, paths, e-mail addresses and home-network addresses: none in the 147 new or changed files, `third_party/capture`
  included.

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
