---
status: draft
ticket: 061
base_sha: 4e7e751b2e66d8d801d36526d0d18ff343882874
lanes: host, switch-host, switch-ps3-emulator
round: 1
---
# 061: Hydra Harmonics, a match and marks on the notes

(M) is measured in a native prototype outside the repo: the real `main.c` and rules on a small stand-in for SDL2. (E) is an estimate. Nothing was translated, and
nothing ran in RPCS3 or on a PS3.

## Goal
An evening with friends gets a match over several rounds with a winner. Each head gets a mark on its notes, so that players with a red-green weakness can tell them apart.
The package gets an icon, and the small leftovers of 060 are done.

## Non-goals
- More tunes: they wait for the owner's word on the first one. "More tunes later" says how they fit in.
- Other rules in a round, other computer players, `HELD`, a match that is kept when the game is left, a setting for the marks.
- Changes in `third_party/`, `translator/` or `engine/`.

## Decisions
1. **One ticket.** All of it is in the same few files and changes the same expected pictures. Two tickets would renew them twice.

2. **The points of all rounds add up, and the last round counts double.** 6,000 rounds with four model players on each of eight tables, taken as matches of 3 (M). For four
   equal players, on EASY and NORMAL:

   | How it is counted | Two or more share the win | The last round changes who leads | Who is last before it still wins |
   |---|---|---|---|
   | Rounds won | 34 to 35 % | 31 to 32 % | 27 % |
   | Points | 8 to 9 % | 31 to 33 % | 4 % |
   | **Points, last round double** | 5 to 6 % | 46 to 49 % | 10 % |

   - Counting rounds won leaves a third of the matches without one winner. Adding places (3, 2, 1, 0) leaves a fifth (21 %).
   - Who is 8 or more points behind before the last round wins 7 % of the time, 1.4 to 1.7 % without the double. The better player still wins: 81 % for an average player against a
     clumsy one and two computers on NORMAL, 84 % without.
   - **Equal points: they share the win**, as in a round. No extra round.

3. **1, 3 or 5 rounds; 3 is preset.** A match of 3 takes about 4 minutes, of 5 about 6.5 (E). One round is the game as it is today, with its board "HATS OFF TO" and no double.
   The choice is not kept when the game is left, like the level.

4. **WHO PLAYS?** gets one line more. Up and down change the rounds, left and right the level, so there is no cursor: "UP, DOWN: 3 ROUNDS", "LEFT, RIGHT: COMPUTER EASY". Both stop
   at their ends. It fits (M, picture).

5. **What players see**

   | When | Screen |
   |---|---|
   | The closed curtain of a match | "ROUND 2 OF 3", and in the last round "POINTS X2". It goes up with the curtain |
   | A round's end | The drum roll and that round's points, as today |
   | From round 2 on, 140 pictures later | The same board with all points: "AFTER 2 OF 3". Below: "NEXT: POINTS X2" before the last round, "CROSS: ROUND 3", "CIRCLE: END MATCH" |
   | The last round's end | The round, then "THE MATCH" with all points, "P2 WINS!" over the heads, the winners' jingle and grin. Two or three winners: "P1+P3 WIN!" |

   - After round 1 both boards would be equal, so there is only one, "ROUND 1 OF 3", with the buttons.
   - The buttons count only when they are shown, as today. A player who goes on biting does not skip the board.
   - The signs under the heads show the points of this round, not doubled. The board does the doubling.

6. **Points belong to the head, not to the controller.** Nothing ends or restarts a match but the players:
   - Somebody joins, also between rounds: they take the computer's head with its points.
   - A controller is pulled out: the pause as today, the computer plays on, and the player gets the head and its points back.
   - The level and the number of rounds change only in WHO PLAYS?. Going there ends the match, and the buttons say so: "SELECT: END MATCH" in the pause, "CIRCLE: END MATCH" on the board.
   - START in WHO PLAYS?, or "AGAIN" at the end, begins a new match with 0 points.

7. **The marks: heart, clover, diamond, star** for heads 1 to 4, white with a dark edge, 9x9 pixels (11x11 with the edge). White notes have none: they are for everybody.
   - **Where:** at the lower right of a note that looks like one, on the body of the two arrow notes; on the sign before the name; on the result board before the name. Three "CPU" rows can be
     told apart then too. HOW TO PLAY and WHO PLAYS? have them because they draw the same notes.
   - **Drawn into the pictures by the build** (`sheets.py`), so they turn, grow and shrink with the note. `third_party/` stays as it is. Cost in play: 35 pixels a picture, 0.001 ms (M).
   - **Readable:** I looked at all 7 kinds and at play, in simulated deuteranopia and protanopia (full strength, Machado 2009). Without marks red, green and yellow notes look alike. Turned by
     0.06 and 0.1 radians, 4 % smaller and 5 % larger, sharp and blurred: 0 of 144 marks are nearest to another one. With 7x7 pixels 4 of 144 were, also with digits (M).
   - **Why not digits 1 to 4:** they fit "P1", but next to notes that give 1, 2 or -1 points a "3" reads as 3 points.
   - **Always on.** They are small, cover no face, and save a setting. The owner's check 3 asks whether they disturb.
   - A sign becomes 38 pixels wide instead of 34, so that mark and "CPU" fit.

8. **Speed: this ticket makes the game faster.** Limits stay: 7.0 ms for the mean in play, 12.5 ms for the slowest picture.

   | A picture in play, 1 player on NORMAL (M, native) | Before | After |
   |---|---|---|
   | SDL draw calls | 729 | 392 |
   | Time of the pixels, by 060's costs | 4.93 ms | 4.87 ms |

   - **The floor as one strip.** Its two pictures are 2 pixels wide, so today each picture makes 320 small copies. `n64.c` lays a picture of up to 8 pixels side by side in its texture when it loads
     it: 318 calls less, and 6 of 6 compared pictures were equal byte for byte (M). It saves 0.2 to 0.6 ms (E).
   - **Each sign is drawn when it changes, and copied.** That pays for the marks on the signs.
   - With both the mean should be 6.2 to 6.7 ms (E). The closed curtain gets the round's name, +0.08 ms of pixels, and 328 calls less (M), so it stays at or below 10.0 ms (E).
   - Open for the implementer: the count of the translated program, which alone decides.

9. **An icon, if one look confirms it.** `tools/package.sh` and our Makefiles do not know icons; packages have the SDK's default `ICON0.PNG` (`docs/hello-ps3.md`). `ppu_rules` copies `PKGFILES` into
   the package beside `USRDIR`, and this program already uses that. So `ICON0.PNG` goes into `pkgfiles`, or into the variable that `ppu_rules` has for it.
   - Open: whether `PKGFILES` is copied after the default icon. The SDK is only in the container. Read `ppu_rules` first.
   - `ports/hydra/ICON0.PNG`, 320x176, committed: the title's scene with the game's name. The draft is in the planner's scratch folder.
   - If it needs more than a few lines in `apps/sdlrender/Makefile`, leave it out and write in the report what it takes.

10. **Leftovers of 060**
    - The pause names every pulled controller: "CONTROLLER OFF:" and below "P2 P3", each in its colour.
    - **The tune's cut is smoothed.** When it stops, starts or changes, the step from the last sample fades out in about 15 ms. The tune's own counter does not change, so neither does the clock.
      Going on after a pause with MUSIC ON made a step of 4,389, now at most 331 (M). The tune's own steps reach 6,600, so the click was never large.
    - Tests for a fifth controller, the stick downwards and HARD's text: in the new test below.

11. **A new test plays whole matches natively**, `tests/host/hydra_match`: the real `main.c` on a small SDL2 for tests. The translated script has 900 pictures and never reaches a result, and `hydra_frames`
    needs up to 272 s of its 300, so it cannot grow. A match of 3 rounds took 4.7 s with drawing mostly off, on the Mac (M). The lane allows 10 s: the test must skip each drawing that nobody looks at,
    and play the long matches in parts if it needs more than 4 s in the container.

## Acceptance criteria (testable)
- [ ] `match.c`: for scripted scores the points are the sum with the last round double; one round counts once; equal points share the win; scores below 0 count; a new match begins at 0.
- [ ] A native match of 3 rounds goes from WHO PLAYS? to "THE MATCH" and "AGAIN" starts a new one with 0 points. Matches of 1 and 5 rounds end after 1 and 5.
- [ ] The points stay with the head when its controller is pulled out and when somebody joins, in a round and between rounds. WHO PLAYS? ends the match.
- [ ] A press before the buttons are shown does nothing. Up and down stop at 1 and 5.
- [ ] Every coloured note of every kind has its head's mark in all three steps of its movement, white ones have none, and no pixel outside the mark's 11x11 changes (test of the made files).
- [ ] In `romfs.sha256` only `note-0` to `note-3` change and `marks` is new. The tune, the sounds and all other pictures keep their hashes.
- [ ] All old lines of `hydra_rules.expected` stay. In the short script the pictures without notes, signs and new texts stay (1, 18 and 885): that also proves the floor.
- [ ] The short script gives the same pictures and sound on x86-64 and in RPCS3.
- [ ] A pause names two and four pulled controllers. A fifth controller gets a free head, or nothing when four play. The stick downwards picks the lower row. HOW TO PLAY on HARD is the right one.
- [ ] When no other sound plays, the first sample after a cut of the tune is the one before it, and a stopped tune is silent within 30 ms. Sound and picture stay within 060's limits (`hydra_rules`).
- [ ] The speed check passes with the old limits, also over a whole translated match of 3 rounds.
- [ ] The package's `ICON0.PNG` is the committed file, or the icon is left out with a reason.

## Files in scope
- `ports/hydra/match.c`, `match.h` (new) - the match, without SDL
- `ports/hydra/main.c` - screens, signs, marks, pause, the smoothed cut; `README.md`
- `ports/hydra/sheets.py`, `make-files.sh`, `romfs.sha256` - the marks; `ports/hydra/ICON0.PNG` (new)
- `ports/libdragon/n64.c`, `libdragon.h`, `README.md` - narrow pictures side by side
- `apps/sdlrender/Makefile` - the icon
- `tests/host/hydra_match/` (new: `generate.sh`, `main.c`, a small SDL2) and its expected file; `tests/host/hydra_rules/` and its expected file (`match.c`)
- `tests/switch-host/xlat_hydra/` (`generate.sh`, `script.h`) and its expected file; `tests/switch-ps3-emulator/hydra_frames.expected`
- `docs/hydra.md`, `docs/third-party.md`

`CHANGED_EXPECTED`: the two files of the short script, because marks, signs and texts are in nearly every picture and the cut is in the sound; `hydra_rules.expected`, with new lines only.

## Steps
1. `n64.c`: the floor's strip. All 25 hashes of the short script must stay as they are. Count the speed before and after.
2. `sheets.py`: the marks and `marks.rgba`, from tables of 9 characters a row. Then `make-files.sh --list`.
3. `match.c` with its lines in `hydra_rules`. Both `generate.sh` copy it.
4. `main.c`: WHO PLAYS?, curtain, boards, signs, pause, cut. Look at each picture.
5. `hydra_match`: the small SDL2, then the cases of the criteria. Hash the pictures of the boards, not of play.
6. The short script: press down and up in WHO PLAYS?. Keep 900 pictures and the times of the other presses. Look at the pictures, then renew the hashes.
7. The icon.
8. `checks.sh`: take 060's back from git (`git show 867fe28:.pipeline/060-hydra-harmonics/checks.sh`, with `count/` and `upstream.blobs`). `count.c` also plays a match of 3 rounds; its four
   single rounds pick 1 ROUND. Keep the sanitizers, the big-endian rules, the strength and the stop cases. Add the icon, and `hydra_match` with the sanitizers.
9. Plant the faults, then write the docs: the marks, the match, the buttons, and "Colour is the only mark" goes.

Faults to plant, and what must fail:
- The last round counts once; a single round counts double; equal points give one winner; points are not cleared for a new match (`hydra_rules`, `hydra_match`).
- The points go to the controller instead of the head after a pull; a press before the buttons skips the board; the round before the last says X2 on the curtain (`hydra_match`).
- Two heads with each other's mark on one kind of note; a mark on a white note (`hydra_match` on the files, `romfs.sha256`).
- A sign that is not drawn again when a controller joins and the points stay (`hydra_match`, the short script).
- The strip is one picture too narrow (the short script, step 1).
- `pad < PLAYER_MAX` taken out of `join`; the stick's lower limit gone; the second pulled controller forgotten; HARD with EASY's text (`hydra_match`).
- The cut moves the tune's counter, or is not smoothed (`hydra_match`).

## Edge cases
- Byte order: `marks.rgba` has the form of the other sheets, sizes big-endian. `sheets.py` changes bytes, not words.
- All controllers are pulled out between rounds: the board waits until somebody joins and goes on.
- A second controller is pulled out when the pause is already there; one that comes back takes only its own name away.
- Four winners; "CPU" as winner; three winners fit over the heads; points below 0 and above 99 (most in the simulations: 117).
- MUSIC OFF during a fade; a pause and START in two pictures one after the other; no sound device.
- START in the last beats of the last round; SELECT in the pause of a last round; 5 rounds chosen after a match of 3.

## Lanes and checks
- host: `bash tools/host-lane.sh`: 0 failed.
- switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh`: 0 failed.
- switch-ps3-emulator: `PS3_TIMEOUT=300 PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh`: 0 failed.
- big-endian and ps3-emulator are not needed: they compile no changed file.
- Whole run: `PRIVATE_WORDS=<word list> bash tools/lanes-container.sh --whole 'bash tools/checks.sh 061-hydra-match'` ends with `ALL CHECKS PASSED`.

## Checks for the owner
In RPCS3 with the keyboard, then on the PS3. 060's checks on the tune and the beat stay open and can be done with this version.
1. Play a match of 3 rounds with friends. Is it clear who leads, that the last round counts double, and who won? Is 3 the right preset?
2. Is the wait between two rounds too long or too short?
3. Do you see the marks from the sofa? Do they disturb somebody who does not need them? If you know somebody with a red-green weakness: can they find their notes?
4. Pull two controllers out at once: the pause names both. Put them back: the points are still theirs.
5. Is there a click when you pause, go on, or turn the music off?
6. The icon in the PS3's menu and in RPCS3's list.
7. Send the work-time lines from the log.

## Risks
- Three rounds with the same tune may be too much of it. Then the next ticket is the tunes, or 1 round becomes the preset.
- How often the lead changes comes from model players, not people.
- The time that the strip saves is an estimate, and drawing a sign in the middle of a picture changes the render target. If the count passes 7.0 ms, look there first.
- `hydra_match` needs its own small SDL2, about 150 lines. It checks the screens and the match, not the PS3's drawing: the short script does that.

## More tunes later
`score.h` gets a table of tunes in place of the one melody, `round_start` gets the tune's number, and each tune is one more file of about 3 MB. Round n of a match plays the next tune in turn, so no menu
line is needed. `match_round` is there for it. The rules test, the strength and the speed then run once for each tune.

## Decisions for the owner
None is needed before the work. The preset of 3 rounds, the double last round and the marks that are always on can each be changed in a line after they have played.
