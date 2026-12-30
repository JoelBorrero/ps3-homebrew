---
verdict: APPROVE
round: 1
---
# Code review

The game is whole and holds. I found no way to hang it, crash it, get stuck or show a wrong picture. 0 blockers, 0 majors, 4 minors, 8 nits.
"Mine" below are models and programs of this review, on copies in a scratch folder.

## Lanes run again
Single tests, in the lanes container with 3 processors. No complete run, as the task says.
- host: `bash tools/host-lane.sh tests/host/hydra_rules` - 1 passed, 0 failed, 5 s
- switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh tests/switch-host/xlat_hydra` - 1 passed, 0 failed, 32 s, beside the one above
- switch-ps3-emulator: `PS3_TIMEOUT=300 PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh tests/switch-ps3-emulator/hydra_frames` - 1 passed, 0 failed, 186 s with the build
- `ticket_before` by hand: nothing wrong.
- Parts of `ticket_after` by hand: the rules on a big-endian CPU give the committed lines; the counted program's four whole rounds PASS, with the same numbers as the report: mean in play 6.7 to 6.9 ms, slowest 10.0 ms.
- Not run: the other tests of the three lanes, the package, the five stop cases.

## Plan conformance
- Acceptance criteria met / missed: met as far as they were run here. Criterion 8 holds for a head that is at rest; minor 1 says what the test leaves out.
- Out-of-scope changes: none. No file in `translator/` or `engine/` changed.
- Owner's checks: open. They do not block the verdict.

## Findings
### [minor] A press on the beat is lost when the head still chews the note before; no test, text or document says so
- Where: `ports/hydra/hydra.patch:82` (a bite needs `HYDRA_ANIMATION_NONE`), `tests/host/hydra_rules/main.c:291` (only every fourth note is tried, the others are moved out of the way), `docs/hydra.md`, "The clock"
- Failing scenario: a bite with its chewing takes 42 steps. A fast beat has 25. Two notes that a head may eat on beats 80 and 81: who presses within 4 steps of the first beat, or later, cannot catch the second with any press from 24 steps
  before its beat to 11 after. Only a first press that is 9 or more steps early leaves a chance. On EASY a head has 18.5 such notes in the fast part of a round, and 3.6 of them follow another one by a beat (600 rounds). A person who presses exactly on
  every heard beat loses about 24 % of the fast presses to this and to swaps. `docs/hydra.md` says that a press counts from 23 steps before the beat to 11 after it.
- It is upstream's rule, and it is the same for all heads and for the computer, so it does not block. But the owner's check 2 asks whether the bites feel on the beat, and this will feel like a lost press.
- Suggested fix: say it in `docs/hydra.md`, and to the owner beside check 2. If the owner minds, a shorter chewing in the fast part, or no two notes for one head on neighbouring beats (`follow_tune`).

### [minor] Nothing checks who wins, or what the result shows
- Where: `third_party/hydra/code/hydraharmonics/logic.c:20` (`scores_get_winner`), `ports/hydra/main.c:470` (`draw_result`), `ports/hydra/main.c:707` (`step_result`), `.pipeline/060-hydra-harmonics/count/count.c:122` (`look` reads only the words HATS OFF TO)
- Failing scenario: the sort in `scores_get_winner` turned around, so that the last one gets the star and the grin. `hydra_rules` prints the same lines. The short script never reaches a result, and the whole rounds look at the
  heading only. The same goes for equal scores (only one winner), the order on the board turned around, "CPU" instead of a person's name, and a grin for everybody: five faults, none caught.
- The code is right today: 200,000 random results, 61,175 with equal best scores, no wrong winner; and I looked at the results of three whole rounds.
- Suggested fix: some lines in `check_end` that set scores, also equal ones and ones below 0, and ask `score_is_winner`; and in `count.c` the hash of the whole board for one of the four rounds.

### [minor] The left stick does not change the computer's level, and the document says it does
- Where: `docs/hydra.md:26`, `ports/hydra/main.c:629`
- Failing scenario: in WHO PLAYS? a player pushes the left stick to the right under "< COMPUTER: EASY >". Nothing happens: `press` knows only the D-pad's buttons, and the runtime makes no button of a stick. In a round the stick works.
- Suggested fix: correct the table, or read the stick there too.

### [minor] `ticket_after` builds the package a second time in the way the package job already does
- Where: `.pipeline/060-hydra-harmonics/checks.sh:48`
- Failing scenario: none for the game; it costs time in each complete run. `tools/checks.sh` builds `PACKAGES` with `tools/package.sh --build`, which runs `make -j3 pkg` in a clean environment and fails when make does. `ticket_after` runs the same `make -j3 pkg`
  again. It was about 290 s of the 418 s with 2 processors, by the implementer's log. The other parts: the big-endian rules take 52 s, and beside them the counted program 36 s and its rounds 28 s, on 3 processors. (The strength and the files were not timed.)
- Suggested fix: take that block and its check out. Nothing is lost: the comparison of the package's files with a second build uses the counted program's files, not this package.

### [nit] The first press of a fifth controller has no test
- Where: `ports/hydra/main.c:597`
- Without `pad < PLAYER_MAX` a fifth controller reads and writes behind `player_pads`. All tests still pass. The code is right: seven controllers in my random runs. The same is true for the stick downwards, and for HARD's text in HOW TO PLAY.

### [nit] A note used after it was freed would not be seen again
- Where: `ports/hydra/hydra.patch:234` (`current = next`), `tests/host/hydra_rules/main.c`
- With upstream's `current = current->next` put back, the test prints the committed lines when GCC builds it in the lanes container. On the Mac 3 lines change, because its allocator does other things with freed memory. The patch is right: the
  sanitizers found nothing.
- Suggested fix: in `ticket_after` build the x86-64 rules with `-fsanitize=address,undefined`, if the container's GCC has it.

### [nit] The rules test's notes are not as wide as the game's
- Where: `tests/host/hydra_rules/main.c:40`
- The stand-in's picture is 32 wide, the game's `note-<n>` is 96. So a note is removed earlier, fewer sparkles ask for a random number, and a seed gives another round than in the game. The strength is the same within the spread
  (seed 11, 100 rounds, NORMAL: 19, 54 and 96 % with 32; 22, 64 and 96 % with 96).

### [nit] Two controllers pulled out in one picture: the pause names only one
- Where: `ports/hydra/main.c:680`

### [nit] The tune stops in one sample
- Where: `ports/hydra/main.c:113`
- A pause, MUSIC OFF and SELECT cut the tune at whatever height it has, which can be a small click. The files themselves start and end near 0. The owner's check 5 covers it.

### [nit] HOW TO PLAY does not say when to bite
- Where: `ports/hydra/main.c:429`
- "CROSS: BITE" leaves out "at your lips, on the beat". Only the title says "EAT YOUR NOTES IN TIME!".

### [nit] The mean of 7.0 ms is a limit with 1 % left
- Where: `.pipeline/060-hydra-harmonics/count/count.c:22`
- It does not flicker: it counts instructions, not time, and the same program always gives the same number. But another tune or a small change may pass it, and then the reason is not a slower game.

### [nit] An empty line cuts the list under the table of "Cost" in two
- Where: `docs/hydra.md:130`

## Planted faults, mine
| Fault | Caught by |
|---|---|
| the device holds 130 ms, not 85 | `hydra_rules`: 10 lines |
| the clock is not smoothed | `hydra_rules`: 8 lines |
| pressing goes on in the last beats | `hydra_rules`: 1 line |
| a dead device stays dead | `hydra_rules`: 1 line |
| a held row is ignored | `hydra_rules`: 319 lines |
| a note used after it was freed, again | **nothing** in the lanes container; on the Mac `hydra_rules`: 3 lines |
| EASY's softer rule gone; a swap with the wrong head; fewer double notes | `hydra_rules`: 1, 3 and 2 lines |
| a hill used after it was freed, again | the short script: it crashes (on the Mac; not tried in the container) |
| turning only from 1/9 radian on; the floor's colours changed; the tune goes on in a pause | the short script: 15, 20 and 9 lines |
| the sounds a third as loud, not half; a low head's sound too high | the short script: the sound's hash |
| equal scores give one winner; the last one wins; the board's order; the names; a grin for all | **nothing** |
| a fifth controller; the stick downwards; HARD's text | **nothing** |

The faults ran natively on the Mac: those of the rules against the committed lines, those of the short script with its 25 pictures and its sound against the same program without a fault. Only the freed note was also tried in the container.

## Checked and found right
- **Hang, crash, stuck.** Random presses natively with the address and undefined-behaviour sanitizers: 690,000 pictures in five runs, up to seven controllers that come and go on every screen, several events in one picture, lumps and stops of
  the sound, one run without a device. 54 rounds came to their result. No report. Checks at each picture: the round goes on, a controller has one head, the heads have four places, the tune stops only in a pause, no round is longer than 4,150 steps.
- **The end.** 4,000 rounds of mine on all levels: longest 4,150 steps, scores from -2 to 26, no effect stays on the result's picture.
- **The same seed** gives the same round after five other rounds that were left in the middle.
- **The clock** with other devices. One that starts 200 ms late: -2 to -1 steps. Pictures of 12 to 21 ms: -3 to 0. A device that asks at every fourth picture: 0 to 1. A stop of 1 s: 55 steps behind, made up for within 90 pictures.
  The callback runs on the program's own thread and never inside the lock, so the clock cannot change under it.
- **Sound.** Four people on HARD: 16 of 1.7 million samples at the limit.
- **Strength.** My seeds 101, 202 and 303, 300 rounds each: clumsy 65 to 67 % on EASY and 18 to 23 % on NORMAL, average 58 to 64 % on NORMAL, good 34 to 37 % on HARD. A person who presses on the heard beat of each note, with a scatter of 30 to 130 ms:
  100 % on EASY, 88 to 96 % on NORMAL, 16 to 30 % on HARD. So NORMAL is a step.
- **Pictures.** I looked at whole rounds of 1 person on EASY, 2 on NORMAL and 4 on HARD, and at the short script's 25 pictures. Heads, swaps, scores, boards and texts are right, and the texts fit the rules of each level.
- **Licences.** 72 files with upstream's blob ids, 59 pictures. What was left out is not in the repo. The patch's context has only MIT code. `CREDITS.txt` has the licence.
- **`apps/sdlrender`.** Only new branches for `hydra` and comments; the other programs get the same flags and sources.

## Open
- The one complete run after this review, with the package and the five stop cases.
- The owner's eight checks: RPCS3 with the keyboard, the PS3, the ear.
- The private word list was not at hand here.
