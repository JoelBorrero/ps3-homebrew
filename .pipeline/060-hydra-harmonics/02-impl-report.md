---
status: awaiting-owner
round: 1
---
# 060: implementation report

Hydra Harmonics is there as a whole game: title, WHO PLAYS?, HOW TO PLAY, a round for 1 to 4 people, pause, result and again, with our own tune
and sounds. The complete run after round 1 ended `ALL CHECKS PASSED` ("Lanes run").

## Done (map to acceptance criteria)
- [x] `unsupported: 0` (`generate.sh` stops otherwise). No file in `translator/` or `engine/` changed.
- [x] `third_party/hydra/` has 72 files of upstream and `UPSTREAM.md`. Each file has the git blob id that it has in upstream's commit
  (`upstream.blobs`, compared by `ticket_before`). None of the files marked "out" is there.
- [x] clang on the Mac and GCC 13 in the container make the same sprites, tunes and sounds. `generate.sh` stops when they are not those of `romfs.sha256`.
- [x] The short script has the same picture and sound hashes on x86-64 and in RPCS3. It passed there on its first run.
- [x] Whole translated rounds: one player on each level and four on HARD, who bite all the time. The result comes 4 or 5 pictures after the tune's end,
  a pause of 60 pictures included, and a second round starts.
- [x] The rules give the committed results on x86-64, big-endian PowerPC and the Mac. Decision 9's targets hold on six seeds (table below).
- [x] Every note is at each head's lips on its beat, at most 1 step off (300 passes).
- [x] A press up to 6 steps before or after the heard beat is a bite, in both speeds, all four places and at 50, 59.94 and 60. The real window:
  23 before to 11 after when fast, 23 before to 15 after when calm, for a head at rest. Two notes on neighbouring beats: "Round 1 fixes".
- [x] Sound minus picture: -1 to 1 steps at 50, -2 to 0 at 59.94 and 60, the same after a pause. After a stop of 250 ms up to 13, and back to at most 1
  within 60 pictures. A dead device: 578 steps in 600 pictures, never more than 1 in one. When it comes back: 59 steps in 60 pictures.
- [x] Speed: slowest 10.0 ms (limit 12.5), mean in play 6.9 ms (limit 7.0). See below.
- [x] The game stops with `cannot read romfs:/...`, `not a sprite: hats`, `not a sound: menu` and `not the tune of the notes: round`.
- [x] The title says "BY CATCH-64, 2024". `CREDITS.txt` in the package names the team and ends with upstream's licence, compared with `LICENSE`.

## Deviations from plan (and why)
- **Turning is drawn (m2)**, but not below 1/32 radian: that moves a note's edge by less than half a pixel. It costs 0.4 to 0.5 ms of a mean picture. With all
  turns NORMAL's mean was 7.0 ms, at the limit; now it is 6.9.
- **The same seed gives the same round, whatever was played before.** Two of upstream's variables went on from one round to the next (whose note came
  last, the sparkle's pause). The rules test found it when I split it in parts. `hydra.patch` clears them.
- **The rules test has parts** (`hydra_rules part <0 to 7>`). In one piece it took 171 s under QEMU, beside the complete run; `ticket_after` runs the parts side by side.
- **The device is assumed to hold 85 ms**, not the port's 74 ms alone: the runtime also holds the rest of a block of 512 samples.
- `roll.wav` ends after its last stroke (a nit of the plan review), so its bytes are not the prototype's. All other files' are.
- The program also stops when `round.wav` is not as long as `score.h`'s tune. The plan did not ask for it.
- NORMAL's computers: 44 % of the notes, up to 16 off, dodge 36 %, sour 21 %. The review's proposal, tuned again after M1.

## Another tune
Change `score.h`, then `bash ports/hydra/make-files.sh --list` makes the files and writes their hashes. `ports/hydra/README.md`, "Another tune", has the steps.
These expected lines depend on the tune:

| File | Lines |
|---|---|
| `ports/hydra/romfs.sha256` | `audio/round.wav`, `audio/menu.wav` (written by the command) |
| `tests/host/hydra_rules.expected` | `tune`, `beats`, `presses`, `end`, and the three levels |
| `tests/switch-host/xlat_hydra.expected`, `tests/switch-ps3-emulator/hydra_frames.expected` (equal) | `audio`, and the pictures from 360 to 818 |
| `count/count.c` | `RESULT_PICTURE` |

With other notes the short script may no longer hit any, so look at its pictures. The strength table must be checked again (`ticket_after` does).

## The expected files
All three are new. I looked at all 25 pictures of the short script, and at a whole round with four people on NORMAL with the second round's start, before
I fixed a hash. The sheets and the sounds are in the scratch folder's `deliver/`: `four-players-1.png`, `four-players-2.png`, `script.png`, `round.wav`,
`menu.wav`, the nine sounds, and `whole-game-with-sounds.wav` (menu, round, result).

## Strength
First place, ties included, in percent: the least and the most of six seeds, 300 rounds each. `ticket_after` plays seeds 1 to 5.

| Modelled player | EASY | NORMAL | HARD |
|---|---|---|---|
| Clumsy | 59 to 69 (target 55 to 75) | 17 to 24 (15 to 30) | 0 |
| Average | 93 to 96 | 57 to 64 (50 to 70) | 3 to 7 |
| Good | 100 | 94 to 97 | 32 to 39 (under 50) |
| Presses all the time, in any row | 56 to 65 | 22 to 31 | 0 to 1 |

## Speed (estimate, 040's method at its high end)
Milliseconds. All PASS.

| Whole round | Mean in play | Slowest in play | Slowest | Turning: mean, most |
|---|---|---|---|---|
| One player, EASY | 6.7 | 7.7 | 9.9 | 0.41, 1.09 |
| One player, NORMAL | 6.9 | 8.3 | 10.0 | 0.52, 1.54 |
| One player, HARD | 6.7 | 8.6 | 10.0 | 0.43, 1.82 |
| Four players, HARD | 6.9 | 8.5 | 10.0 | 0.49, 1.67 |

The slowest pictures are the first ones of a round, with the closed curtain. Each pixel that `SDL_RenderCopyEx` turns back counts 100 PPU instructions, a guess on the high
side. Loading is 99 ms of work, without reading the files.

## Planted faults
Each was built in a scratch copy, and all were caught.

| Fault | What caught it |
|---|---|
| a note's pitch in `score.h` changed | `romfs.sha256`; `hydra_rules`: 4 lines |
| two lengths changed, no note moves | `romfs.sha256` only: the rules see the notes, not the tones between |
| a length changed so that a note leaves its beat | `hydra_rules`: "a note is not on a beat, half beat 29" |
| the notes half a beat late | `hydra_rules`: "a note is 20 steps off its beat", 35 lines |
| two random calls in one list of arguments, in the rules | x86-64 and PowerPC give other rounds |
| EASY's and NORMAL's computers swapped | `hydra_rules`: 2 lines, and the strength targets |
| a round waits for resting heads without a limit | the whole round with four people: no result in the 1,500 pictures after the tune. One player who bites all the time does not show it (20 pictures late) |
| the tune goes on in a pause | `xlat_hydra`: `audio` and the pictures after the pause |
| the clock's lag forgotten | `hydra_rules`: "sound and picture are more than 3 steps apart" |
| a dead device not noticed | `hydra_rules`: "a round without sound does not go on" |
| a press kept through a pause | `hydra_rules`: "a press before or in a pause bites after it" |
| what the last round left is not cleared | `hydra_rules`: 3 lines |
| a pad pulled out does not pause | `xlat_hydra`: 7 lines, from picture 705 on |
| mirror wrong in the stand-in | `xlat_hydra`: 8 pictures, all with a board |
| the part of a picture wrong | `xlat_hydra`: all 25 pictures |
| notes turned the other way | `xlat_hydra`: 15 lines |
| the width of a sprite read in the wrong byte order | the load stops: "not a sprite: note-0" |
| a sound or a sprite cut short, or missing; another tune's sound | the load stops (`ticket_after`, five cases) |
| the file stays after MUSIC ON | `xlat_hydra`: "MUSIC ON left the file" |

## Lanes run
### The complete run, after round 1
`PRIVATE_WORDS=<word list> bash tools/lanes-container.sh --whole 'bash tools/checks.sh 060-hydra-harmonics'`, on 2026-12-30, HEAD `f71c2fc`, base `e30fae2`, 6 jobs at once.
It passed the first time, in 32 min 39 s. No job failed. The last lines:
```
slowest: switch-ps3-emulator/capture_frames 876 s, tests-tools/package_test.sh 728 s, switch-ps3-emulator/starfall_frames 591 s
tools tests: 4 passed (4 on the disk)
host: 71 passed (70 + 1), 18 by exit code only
switch-host: 19 passed (18 + 1)
switch-ps3-emulator: 16 passed (15 + 1)
ps3-emulator: NOT RUN, the plan's lanes: line does not name it (15 tests)
big-endian: NOT RUN, the plan's lanes: line does not name it (46 tests)
ALL CHECKS PASSED
```
Seconds of a job, with its build and beside up to five others:

| Job | Seconds |
|---|---|
| `switch-ps3-emulator/capture_frames` | 876 |
| `tests-tools/package_test.sh` | 728 |
| `switch-ps3-emulator/starfall_frames` | 591 |
| `switch-ps3-emulator/hydra_frames` | 578 |
| `switch-ps3-emulator/capture_replays` | 515 |
| `package/hydra` | 343 |
| `switch-host/xlat_hydra` | 118 |
| `host/hydra_rules` | 11 |

The estimate of a picture's time: mean in play 6.9 ms at most (limit 7.0), slowest 10.0 ms (limit 12.5).

### Before it, while building
Single tests, in the lanes container.
- host: `bash tools/host-lane.sh tests/host/hydra_rules`: 1 passed, 0 failed, 10 s; 15 s beside the complete run of 059
- switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh tests/switch-host/xlat_hydra`: 1 passed, 0 failed, 38 s; 61 s beside that run.
  The program alone takes 2.1 s on a free machine. Beside that run an earlier form took 12.3 s (8.0 s of processor time) by hand, over the lane's 10 s. The cause was the
  load, and a second process with 340 pictures; it now has 120, which is enough for its presses.
- switch-ps3-emulator: `PS3_TIMEOUT=300 PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh tests/switch-ps3-emulator/hydra_frames`:
  1 passed, 0 failed, 272 s with the build
- the same lane, `sdlcolours_frames`, because the shared `Makefile` and `main.c` changed: 1 passed, 0 failed, 79 s
- `checks.sh`, by hand and not through `tools/checks.sh`: `ticket_before` (6 s) and `ticket_after` (418 s on 2 processors, partly beside that run) found nothing wrong.
  `ticket_after` has the rules on a big-endian CPU, the strength with five seeds, four whole rounds, five stop cases, `make -j3 pkg` (gone since round 1), and a package whose files are
  those of a second build. The package itself was built once before with `make -j2 pkg` (288 s, 7.5 MB).

## Known gaps / doubts
- **No real PS3 and no ear.** Whether the tune is pleasant, the bites feel on the beat and nothing crackles is the owner's to say. The delay of a TV is not in the clock.
- The sound can reach full scale when several heads bite and swap in one moment: 4 of 1.9 million samples clipped in a game where four scripted pads
  press all the time (158 before round 1's fixes). Nobody should hear it.
- `hydra_frames` in RPCS3 plays the first process only. The second start with the saved file is tested on x86-64.
- The strength is against models of people.
- Colour is the only mark of whose note it is (m7): `docs/hydra.md` says so, and the next ticket has it.
- `checks.sh` leaves `PS3_TESTS` empty, as the plan has no `ps3-emulator` lane.

## Round 1 fixes
The fix plan of `04-triage.md`, and nothing else. `bot_levels` and all limits are as they were. The tables above have the new numbers.

1. **Chewing.** One condition in `hydra.patch` (`hydra_move`): once a note is eaten and counted, a press ends the chewing and starts the next bite. A miss, a stun, a swap
   note and the own sour note last as long as before. The head also keeps its row until that press, as before.
2. **Who wins:** the rules test sets all 625 results with scores from -2 to 2, 225 of them shared. The count program compares EASY's whole result picture (board, heads and signs), not the
   board alone, so that the winner's grin is in it.
3. The rules test's notes are 96 pixels wide.
4. `ticket_after` builds no second package. It runs the x86-64 rules with the address and undefined-behaviour sanitizers too; the container's GCC has them.
5. HOW TO PLAY: "CROSS: BITE AT LIPS, ON THE BEAT". "AT THE LIPS" came too near the board's frame.
6. `docs/hydra.md`, the plan and this report say so. The stick is in the table as it works.

**Before and after**, both with the new test, so also with the wide notes:

| | Before | After |
|---|---|---|
| Two notes on neighbouring fast beats, each press 6 early, on the beat or 6 late, four places | 468 of 936 bites | 936 of 936, at 50, 59.94 and 60 |
| Presses all the time, in any row, first place (6,000 rounds a level) | EASY 61.0, NORMAL 24.0, HARD 0 % | 60.0, 24.3, 0 % |
| The same, but always in the row of its next note (2,000 rounds) | 99, 98, 58 % | 100, 98, 57 % |
| Clumsy, first place (6,000 rounds) | EASY 64.3, NORMAL 20.0 % | 64.7, 20.0 % |
| Average on NORMAL; good on HARD | 62.7; 34.3 % | 62.0; 34.7 % |

So pressing all the time pays no more than before. Who does it and is always in the right row did well before too: the row is what counts.

**Expected files**
| File | What changed, and why |
|---|---|
| `tests/host/hydra_rules.expected` | new: `winners`, three lines on neighbouring beats, the player who presses all the time. The three levels have other rounds: wide notes, and the chewing. All other lines are the same |
| `tests/switch-host/xlat_hydra.expected`, `tests/switch-ps3-emulator/hydra_frames.expected` | pictures 85 and 120: the new line in HOW TO PLAY. The other 23, and the sound, are the same: nobody presses in a chewing there |

I looked at the 25 pictures, the four results and a round with four people. New in `deliver/`: `script.png`, `results.png`, `four-players-1.png`, `four-players-2.png` and
`whole-game-with-sounds.wav`. The tunes and sounds did not change.

**Planted faults**, each taken out again:

| Fault | What caught it |
|---|---|
| the last one wins | `hydra_rules`: "with -1 -2 -2 -2 head 0 does not win"; the counted round on EASY: "the result's picture is another one" |
| equal scores give one winner | `hydra_rules`: "with -2 -2 -2 -2 head 1 does not win" |
| the chewing cannot be ended | `hydra_rules`: "a head that eats loses the next press", at all three rates |
| a freed note used again | the sanitizers in `ticket_after`: heap-use-after-free. The plain build prints the committed lines, as the review says |
| a grin for all (one more) | the counted round on EASY: "the result's picture is another one" |

**Runs**, single tests, 3 processors:
- `hydra_rules`: 1 passed, 0 failed. `xlat_hydra`: 1 passed, 0 failed, 62 s beside the package's build.
- `hydra_frames` with `PS3_TIMEOUT=300`: 1 passed, 0 failed, 175 s with the build.
- `ticket_before` (4 s) and `ticket_after` by hand: nothing wrong. `ticket_after` took 132 s with 3 processors; before it took 418 s with 2, about 290 s of that for the second package.
  The package for it was built with `make -j2 pkg`, 165 s.
- The complete run came after these fixes: see "Lanes run".

## Owner's checklist and results
In RPCS3 with the keyboard, then on the PS3.
1. Is the tune pleasant, also after five rounds? Does it remind you of a tune you know?
   Result:
   Log or screenshot:
2. Do the bites feel on the beat? If they are early or late, say which, on the PS3 and in RPCS3.
   Result:
   Log or screenshot:
3. Is the first round on EASY clear without help, and can you win it? Are NORMAL and HARD worth a try?
   Result:
   Log or screenshot:
4. Can you read everything from the sofa, and find your own head after a swap?
   Result:
   Log or screenshot:
5. Is there a crackle or a gap in the sound: at the start of a round, in a pause, after the PS menu?
   Result:
   Log or screenshot:
6. PS3, two to four pads: joining, also in a round; pull one out and put it back.
   Result:
   Log or screenshot:
7. MUSIC OFF, leave the game, start it again: it stays silent.
   Result:
   Log or screenshot:
8. Send the work-time lines from the log.
   Result:
   Log or screenshot:
