---
status: approved
ticket: 059
base_sha: 33bab78
lanes: host, switch-host, switch-ps3-emulator
round: 1
---
# 059: Capture the Flag, how strong the computer plays

Numbers are **M** (measured outside the lanes, native) or **E** (estimated). The findings of `00-plan-review.md` are folded in, with the coordinator's choices: the form is new, and the strength was tuned again.

## Goal
The match menu has a row CPU: EASY, NORMAL or HARD. HARD is the computer of today. EASY is preset, so that a new player can win the first match. The choice is kept.

## Non-goals
- Any change to the rules, the routes, `third_party/capture/` or how HARD plays.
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
1. **Upstream's constants become variables, all inside `capture.patch`** (m1), so in build copies only. No new file: seeing a lost flag later is 25 lines in `bot.c`, and the clash of names (M1) is gone.

   | What | HARD | NORMAL | EASY |
   |---|---|---|---|
   | Jumps missed, of 100 (into the goal) | 5 (35), upstream's | 40 (45) | 70 (70) |
   | Longer pause before a jump, pictures, at random | none | 0 to 60 | 0 to 60 |
   | Sees that a flag of its own was taken after, pictures | 0 | 600 to 1799 | 1800 to 5399 |

   The table `skills` in `bot.c` is the only place, so another strength is one line. The attack row and the pause after a flag are left out (m1, m2).
   - After two missed jumps in a row the next one is not spoiled. HARD does not have this rule, as upstream does not.
   - **No longer pause** at a moving platform or on a conveyor belt; `navigate` has both nodes at hand. Without this rule the computer stood up to 30 s on Sky and was much too weak on Factory (M).
   - HARD draws no random number more and copies nothing, so it stays upstream's bot, bit for bit.
   - `cpu_play` clears the counters of every place that is not the computer's (m3).
   - **A shorter pause and more misses** instead of the other way round: 0 to 110 is about as strong, but stands 30% of the time instead of 5% (M).
2. **EASY is preset.** NORMAL still beats both models of a player below. The owner can change it after playing: it is one number.
3. **The models of a player** are HARD with late hands: each change on the pad comes 0 to 3 (**p3**) or 0 to 6 (**p6**) pictures late.
   They put the levels in order. They do not say how often a person wins: they know every route, never dash and do not correct a jump in the air. The owner's play decides.
4. **The menu.** CPU is the fourth row, after TEAMS: up and down choose it, left and right change it, with the pad and with the keyboard in RPCS3. It stops at both ends. The rows are at 90, 112, 134 and 156, and PRESS START at 190 instead of 184 (m5).
   The level is not shown in play. It is for all computer players, on both sides: a partner is as strong as the opponents. A place whose controller was pulled out is played at that level too.
5. **Kept** in a file `capture-level` with one digit: 0 is HARD, 1 NORMAL, 2 EASY. Everything else, and no file, is EASY. It is written once, when a match starts with another choice than the kept one (m4), as a save waits for the disk. When it cannot be written, the game goes on.
6. **`Game.skill` is new, and 0 is HARD.** So the recorded matches and upstream's own tests get HARD without a change. It is not in the hash, and `main.c` carries it over a stage change, as `quiet`.
7. **The gap and the 40.7 ms are not fixed here.**
   - The time lines leave out the first picture and the last 7. In all the others the work was at most 40.7 ms, and a gap needs 74 ms without a look at the sound. So the gap was before the first
     picture ended, in the last moments, or in a wait that is not counted as work, such as the PS menu or a stall of RPCS3.
   - The start is the most likely: sound opens before the level, the routes, three sheets and the first drawing. The tune starts in silence there. That is a reading of the code, not a proof.
   - The 40.7 ms came after the first picture, in the first 10 s. A stage change in the menu fits: it reads five files and draws the layer. Also not proven.
   - Opening the sound later would only hide the count. For the backlog: `audioport.c` prints at which picture a gap came.

## How the levels do (M)
Rounds won, the first side of the pair first. Six stages, six seeds (1, 1000, 2000, 3000, 4000, 5000) with 14 matches a stage each. A match ends at three rounds or after 10 minutes. Sides change every match.

| Pair | Arena | Desert | Snow | Lava | Sky | Factory | The other side wins, all | By seed |
|---|---|---|---|---|---|---|---|---|
| EASY - p3 | 15:202 | 11:169 | 60:129 | 28:140 | 0:41 | 16:179 | **87%** | 84 to 89% |
| EASY - p6 | 40:84 | 29:69 | 102:70 | 59:44 | 7:7 | 116:43 | **47%** | 43 to 52% |
| NORMAL - p3 | 63:43 | 57:38 | 178:44 | 116:23 | 15:3 | 149:7 | **21%** | 17 to 25% |
| HARD - p3 | 252:0 | 252:0 | 252:0 | 252:0 | 183:0 | 252:0 | **0%** | 0% |
| EASY - NORMAL | 9:245 | 5:225 | 28:232 | 14:237 | 0:85 | 6:251 | **95%** | 92 to 96% |
| EASY - HARD | 0:252 | 0:252 | 0:252 | 0:252 | 0:244 | 0:252 | **100%** | 100% |
| NORMAL - HARD | 0:252 | 0:250 | 0:248 | 0:252 | 0:149 | 0:252 | **100%** | 100% |

- **Standing** for a second or longer with something to do: EASY and NORMAL 5% of the time, HARD 1%. 45, 41 and 33% of the climbs fall short.
- **EASY alone** wins 1346 of 1346 rounds, on every stage. The longest time without a flag was 536 s, on Sky.

## Acceptance criteria (testable)
- [ ] The 33 recorded matches end on upstream's hashes, with their expected files unchanged, also on a big-endian CPU.
- [ ] `third_party/capture/` is unchanged. No file in `translator/` or `apps/sdlrender/source/` changed.
- [ ] HARD is upstream's computer: the same hashes with upstream's own `bot.c` and `cpu.c` over at least 200 matches, and `xlat_capture_match` on HARD keeps its lines for pictures 1600, 2200 and 4240.
- [ ] Over the six stages, 14 matches each: against EASY p3 wins at least 75% of the rounds and p6 at least 40%; against NORMAL p3 wins 10 to 40%; against HARD at most 2%. It holds with at least five more seeds.
- [ ] On every stage the stronger level wins more rounds.
- [ ] Alone, EASY and NORMAL score on all seven stages and never stand over 5 s. They stand at most 10% of the time.
- [ ] Without a file the menu says EASY. The choice of the last match that was started is there after the next start; a file with other content means EASY.
- [ ] The level stays through a stage change, RESTART, QUIT TO TITLE and a controller pulled out.
- [ ] The short script gives the same hashes on x86-64 and in RPCS3. No new emulator test, and none plays more pictures.
- [ ] 053's and 056's speed limits hold: 15.5 ms for the slowest picture, 8.0 ms in play.

## Files in scope
- `ports/capture/capture.patch` - `bot.c`, `bot.h`: the table and its three uses; `cpu.c`: the counters; `game.h`, `game.c`: the row and `skill`; `scene.c`: the row
- `ports/capture/main.c` - the preset, the kept file; `ports/capture/README.md`
- `tests/host/capture_levels/` (`generate.sh`, `main.c`, `matches.c`) and `capture_levels.expected` - new
- `tests/switch-host/xlat_capture/` (`main.c`, `script.h`), `tests/switch-host/xlat_capture_match/script.h`
- Changed expected files: `xlat_capture`, `xlat_capture_match`, `capture_frames`
- `docs/capture.md`

`CHANGED_EXPECTED` in `checks.sh` has the three expected files. `PACKAGES` has one entry, `capture`; if another joins, `capture` stays first, as it takes longest.

## Steps
1. Write the patch and `matches.c`, which plays the pairs of the table through `cpu.c`, as the game does (m3); in one pair a place is given away and back. Tune before any expected file is made.
2. `tests/host/capture_levels`: the lane compiles as C11 and upstream's files are C23, so `generate.sh` patches a copy outside the repo and builds `matches.c` with `gcc -std=gnu2x`, as `make-levels.sh`
   does. The test plays 2 matches a stage for each pair and prints rounds, flags and a hash of each match. About 3 s native (M, by the prototype's speed), 10 to 15 s in the container (E); it must fit the lane's 10 s for running, so the matches run in `generate.sh`, which has 120 s.
3. The row in the menu, then `main.c`. Look at a strip of pictures a stage for EASY and NORMAL (m6), and at the menu with 1, 2 and 4 people.
4. The scripts. `xlat_capture`: the fourth row needs one more press on the way from TEAMS to STAGE; START stays at 110. It chooses NORMAL, and the second start must have it: `main.c` there
   checks the file's digit, and the kept sound hash is made again. `xlat_capture_match` chooses HARD before 199; START stays at 199, as the computer's seed is that number.
5. `checks.sh`: from 056's, with the big-endian replays, the counted speed runs on all levels, and the full table of 14 matches with the limits above. It also runs `matches.c` on a big-endian CPU: same lines.
6. Plant faults, each must be found: HARD draws a random number or copies the game; the file is not read, or not written; a stage change loses the level; the limit of two misses, the rule for
   platforms or the rule for belts is gone; EASY and NORMAL are swapped; `cpu.c` does not clear the counters; the computer is not seeded from the match; the row for the lost flag is gone.
7. `docs/capture.md`: the row, the table of levels, the file, what the player model is.

## Edge cases
- Four people: the row stays and matters only when a controller is pulled out.
- A place given to the computer in the middle of a jump: upstream starts over when the body has moved, and the counters for lost flags start at 0.
- The flag it does not see yet can still be touched: the rules count it, and from then on it knows.
- Byte order: the kept file is one text digit. There is no other new file and no float.
- A match in the pause or the countdown: the bot is not asked, or counts nothing.

## Lanes and checks
- host: `bash tools/host-lane.sh`, 0 failed, with `capture_levels`.
- switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh`, 0 failed; `xlat_capture_replays` unchanged.
- switch-ps3-emulator: `PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh`, 0 failed.
- big-endian and ps3-emulator compile no changed file. The ticket's own checks run the replays and the matches on a big-endian CPU.

## Risks
- **The model is not a person.** EASY can still be too hard or too easy. The answer is one line of the table.
- **It may look clumsy.** Nearly half of EASY's climbs fall short. The reviewer watched an earlier strength; the implementer watches the final one.
- **Sky is slow at every level:** few flags, and matches there often do not end in 10 minutes. That is upstream's stage.

## Checks for the owner
In RPCS3 with the keyboard, then on the PS3:
1. The match menu has CPU with EASY, and all four rows and PRESS START are easy to read. The row stops at its ends: left on EASY stays EASY, right on HARD stays HARD.
2. One match on EASY, one on NORMAL, on a stage you know. Can you win on EASY? Is NORMAL a good fight? How long did each take, and how did the first round go? An even match can last a quarter of an hour or more.
3. Does the computer look like a player who makes mistakes? Look for standing still, the same jump again and again, and falling without end.
4. One match on Sky and one on Factory on EASY: the computer scores there too.
5. Choose NORMAL, start a match (that saves it), leave the game, start it again: it still says NORMAL.
6. TEAMS with the computer on your side: is the partner of use?
