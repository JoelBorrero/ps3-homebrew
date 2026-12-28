---
status: draft
ticket: 059
base_sha: 0fed76b1b2ccf505d565c25639f6c8e64c7ddb40
lanes: host, switch-host, switch-ps3-emulator
round: 1
---
# 059: Capture the Flag, how strong the computer plays

Numbers are **M** (measured with a prototype outside the repo, native, 1 processor) or **E** (estimated).

## Goal
The match menu has a row CPU: EASY, NORMAL or HARD. HARD is the computer of today. EASY is preset, so that a new player can win the first match. The choice is kept.

## Non-goals
- Any change to the rules, the routes, upstream's `core/bot.c` or how HARD plays.
- A level for each computer player, or a level that changes during a match.
- A computer that dashes: upstream's never does, so "less dashing" is no way to weaken it.
- The one gap in the sound and the 40.7 ms picture (decision 7).

## What makes it strong
- **It does miss.** Upstream spoils 5% of the jumps on purpose, and 35% of those into the goal. HARD against HARD spoils 6 to 8% of all jumps, and 18 to 29% of its climbs end below
  the ledge, 35 to 39% on Sky (M). It is strong because it plans again at once: alone it scores 4.2 to 6.1 flags a minute, 2.5 on Sky (M).
- **The knobs exist, but as constants** in `core/bot.h` (`BOT_JUMP_MISS`, `BOT_REACT`, `BOT_FIGHT` ...). There is no choice at run time.
- What each change did alone, against HARD, in 10-minute matches (M): 15 or 30% more missed jumps and a longer pause before a jump cost the most rounds. Slower and rarer attacks cost
  a few. More misses into the goal, or a new aim taken up later, cost almost nothing.
- Arena and Forest have the same routes, byte for byte, so the numbers below are for six stages. Forest plays as Arena.

## Decisions
1. **A layer around `bot_input`**, in new files `ports/capture/level.c` and `level.h`. It changes what the computer sees before the call, and public fields of `Bot` after it.
   `cpu.c` calls it through a small change in `capture.patch`. HARD returns upstream's input at once: no copy, no random number.

   | What | HARD | NORMAL | EASY |
   |---|---|---|---|
   | More planned jumps missed, of 100 (into the goal) | 0 (0) | 30 (35) | 40 (50) |
   | Longer pause before a jump, pictures, at random | 0 | 0 to 75 | 0 to 110 |
   | Later attack, pictures; chances to attack that it keeps | 0; all | 20; 20% | 40; 10% |
   | Sees its own flag taken or scored later, pictures | 0 | 600 to 1799 | 900 to 2699 |
   | Pause after it took a flag, pictures | 0 | 45 to 134 | 60 to 179 |

   The table stands in one place, so another strength is one line.
   - **A missed jump** has no double jump or a late one, is let go too early, or starts too early. After two of its own misses in a row the next jump is not spoiled.
   - **No longer pause** at a moving platform or on a conveyor belt. Without this rule EASY stood still for up to 30 s on Sky and was much too weak on Factory (M).
   - **Tried and left out:** walking slower. It halved the flags on Factory (M).
   - Whole numbers, and a random row of its own for each player, from the match's seed. Upstream's row stays as it is.
2. **EASY is preset.** NORMAL still beats the model of a player below. The owner can change it after playing: it is one number.
3. **The model of a player** is HARD with late hands: each change on the pad comes 0 to 3 pictures late. It lost all 468 rounds against HARD (M), which fits what the owner says.
   **How far to trust it:** it puts the levels in order, and shows that each step is large. It does not say how often a person wins: it never dashes, does not correct a jump in the air,
   and nobody compared it with a real player. A slower model (0 to 6 pictures) still loses to EASY, 14 rounds to 64 (M). The owner's play decides.
4. **The menu.** CPU is the fourth row, after TEAMS: up and down choose it, left and right change it, with the pad and with the keyboard in RPCS3. Rows stand 22 lines apart instead of 24.
   The level is not shown in play. It is for all computer players, on both sides: a partner is as strong as the opponents. A place whose controller was pulled out is played at that level too.
5. **Kept** as MUSIC is: a file `capture-level` with one digit, written when the choice changes. A missing, empty or wrong file means EASY. When it cannot be written, the game goes on.
6. **`Game.level` is new, and 0 is HARD.** So the recorded matches and upstream's own tests get HARD without a change. It is not in the hash, and `main.c` carries it over a stage change, as `quiet`.
7. **The gap and the 40.7 ms are not fixed here.**
   - The time lines leave out the first picture and the last 7. In all the others the work was at most 40.7 ms, and a gap needs 74 ms without a look at the sound. So the gap was before the first
     picture ended, in the last moments, or in a wait that is not counted as work, such as the PS menu or a stall of RPCS3.
   - The start is the most likely: sound opens before the level, the routes, three sheets and the first drawing. The tune starts in silence there. That is a reading of the code, not a proof.
   - The 40.7 ms came after the first picture, in the first 10 s. A stage change in the menu fits: it reads five files and draws the layer. Also not proven.
   - Opening the sound later would only hide the count. For the backlog: `audioport.c` prints at which picture a gap came.

## How the levels do (M)
Rounds won. A match ends at three rounds or after 10 minutes. Sides change every match.

| Pair | Matches a stage | Arena | Desert | Snow | Lava | Sky | Factory | All |
|---|---|---|---|---|---|---|---|---|
| Player model - EASY | 14 | 26:6 | 15:6 | 27:17 | 22:13 | 5:0 | 14:10 | **109:52** |
| Player model - NORMAL | 14 | 9:11 | 5:8 | 15:21 | 5:24 | 3:1 | 6:19 | **43:84** |
| Player model - HARD | 28 | 0:84 | 0:84 | 0:84 | 0:84 | 0:48 | 0:84 | **0:468** |
| EASY - NORMAL | 8 | 3:24 | 0:21 | 6:20 | 8:21 | 1:8 | 5:16 | **23:110** |
| EASY - HARD | 8 | 0:24 | 0:24 | 0:24 | 0:24 | 0:23 | 0:24 | **0:143** |
| NORMAL - HARD | 14 | 0:42 | 0:42 | 0:42 | 0:42 | 0:32 | 0:39 | **0:239** |

- **EASY alone** wins every stage: 143 of 144 rounds in 48 matches, the last one missing on Sky. Longest time without a flag 153 s (Sky), longest stand 3 s, at most 7 misses in a row at one
  ledge. 34 to 40% of its climbs fall short, 59% on Sky.
- **Longer stands are upstream's:** with nothing to fetch it guards its own flags. HARD stood up to 66 s on Sky, EASY up to 13 s on Lava.
- **Two against two**, the player model with a computer partner, on four stages, 6 matches each: HARD 3:24, NORMAL 33:23, EASY 42:9.
- **Equals take long.** HARD against HARD was not over after 30 minutes in 58 of 60 matches on Arena. The player model and EASY play about 2 rounds in 10 minutes.

## Acceptance criteria (testable)
- [ ] The 33 recorded matches end on upstream's hashes, with their expected files unchanged, also on a big-endian CPU.
- [ ] `third_party/capture/` is unchanged. No file in `translator/` or `apps/sdlrender/source/` changed.
- [ ] HARD plays as today: `xlat_capture_match` on HARD keeps its lines for pictures 1600, 2200 and 4240.
- [ ] Over the six stages, 14 matches each with fixed seeds, the player model wins at least 60% of the rounds against EASY, 25 to 45% against NORMAL, and at most 2% against HARD.
- [ ] On every stage the stronger level wins more rounds. Over all stages NORMAL wins at least 70% against EASY, and HARD at least 95% against NORMAL.
- [ ] Alone, EASY and NORMAL score on all seven stages, never wait over 240 s for a flag, never stand over 5 s, and miss at most 8 times in a row at one ledge.
- [ ] Without a file the menu says EASY. A choice is there after the next start; a file with other content means EASY.
- [ ] The level stays through a stage change, RESTART, QUIT TO TITLE and a controller pulled out.
- [ ] The short script gives the same hashes on x86-64 and in RPCS3. No new emulator test, and none plays more pictures.
- [ ] 053's and 056's speed limits hold: 15.5 ms for the slowest picture, 8.0 ms in play.

## Files in scope
- `ports/capture/level.c`, `level.h` - new, the layer and its table
- `ports/capture/capture.patch` - `game.h`, `game.c`: the row and `level`; `scene.c`: the row; `cpu.c`: the call
- `ports/capture/main.c` - the preset, the kept file; `ports/capture/README.md`
- `apps/sdlrender/Makefile` - the two new files start a new build
- `tests/host/capture_levels/` (`generate.sh`, `main.c`, `matches.c`) and `capture_levels.expected` - new
- `tests/switch-host/xlat_capture/` (`generate.sh`, `main.c`, `script.h`), `tests/switch-host/xlat_capture_match/script.h`
- Changed expected files: `xlat_capture`, `xlat_capture_match`, `capture_frames`
- `docs/capture.md`

`CHANGED_EXPECTED` in `checks.sh` has the three expected files. `PACKAGES` has one entry, `capture`; if another joins, `capture` stays first, as it takes longest.

## Steps
1. Write the layer and `matches.c`, which plays the pairs of the table with the player model. The prototype is `sim.c` in the planner's scratch folder, `/private/tmp/claude-501/ps3-059/`; it is not for the repo.
2. `tests/host/capture_levels`: the lane compiles as C11 and upstream's files are C23, so `generate.sh` patches a copy outside the repo and builds `matches.c` with `gcc -std=gnu2x`, as `make-levels.sh`
   does. The test plays 2 matches a stage for each pair and prints rounds, flags and a hash of each match. About 3 s native (M, by the prototype's speed), 10 to 15 s in the container (E); it must fit the lane's 10 s for running, so the matches run in `generate.sh`, which has 120 s.
3. The patch: row, picture, call. Then `main.c`. `generate.sh` copies the layer to `platform/common/`, for the replays too.
4. The scripts. `xlat_capture`: the fourth row needs one more press on the way from TEAMS to STAGE; START stays at 110. It chooses NORMAL, and the second start must have it: `main.c` there
   checks the file's digit, and the kept sound hash is made again. `xlat_capture_match` chooses HARD before 199; START stays at 199, as the computer's seed is that number.
5. `checks.sh`: from 056's, with the big-endian replays, the counted speed runs on all levels, and the full table of 14 matches with the limits above. It also runs `matches.c` on a big-endian CPU: same lines.
6. Plant faults, each must be found: HARD draws a random number or copies the game; the file is not read, or not written; a stage change loses the level; the limit of two misses, the rule for
   platforms or the rule for belts is gone; EASY and NORMAL are swapped; the layer uses upstream's random row.
7. `docs/capture.md`: the row, the table of levels, the file, what the player model is.

## Edge cases
- Four people: the row stays and matters only when a controller is pulled out.
- A place given to the computer in the middle of a jump: upstream starts over when the body has moved, and the layer's counters start at 0.
- The flag it does not see yet can still be touched: the rules count it, and from then on it knows.
- Byte order: the kept file is one text digit. The layer has no other files and no floats.
- A match in the pause or the countdown: the layer counts nothing.

## Lanes and checks
- host: `bash tools/host-lane.sh`, 0 failed, with `capture_levels`.
- switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh`, 0 failed; `xlat_capture_replays` unchanged.
- switch-ps3-emulator: `PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh`, 0 failed, all 15 tests, because `apps/sdlrender/Makefile` is shared.
- big-endian and ps3-emulator compile no changed file. The ticket's own checks run the replays and the matches on a big-endian CPU.
- **Must wait until the owner's RPCS3 test is over:** everything in a container. That is every lane, the translation, the expected files, the speed check and the package. Steps 1 and 2 can
  start natively, with 1 processor.

## Risks
- **The model is not a person.** EASY can still be too hard or too easy. The answer is one line of the table.
- **It may look clumsy.** EASY spoils about two of five jumps. Nobody has watched it yet; only its numbers are known.
- **Sky is slow at every level:** few flags, and matches there often do not end in 10 minutes. That is upstream's stage.

## Checks for the owner
In RPCS3 with the keyboard, then on the PS3:
1. The match menu has CPU with EASY, and all four rows and PRESS START are easy to read.
2. One match on EASY, one on NORMAL, on a stage you know. Can you win on EASY? Is NORMAL a good fight? How long did each take?
3. Does the computer look like a player who makes mistakes? Look for standing still, the same jump again and again, and falling without end.
4. One match on Sky and one on Factory on EASY: the computer scores there too.
5. Choose NORMAL, leave the game, start it again: it still says NORMAL.
6. TEAMS with the computer on your side: is the partner of use?
