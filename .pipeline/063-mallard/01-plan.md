---
status: approved
ticket: 063
base_sha: 939b38f15bffa496cda0a50cde788a27ae145ccf
lanes: host, switch-host, switch-ps3-emulator
round: 1
---
# 063: Mallard, a whole game

(M) is measured in a native prototype outside the repo: upstream's rules, our own screens, pictures, sounds and tunes, on the small SDL2 of `tests/host/hydra_match`. (P) is from the
earlier probe, which translated upstream's game. (E) is an estimate. The prototype itself was not translated, and nothing ran in RPCS3 or on a PS3.
The findings of `00-plan-review.md` are folded in: (M1), (m1) to (m10).

## Goal
1 to 4 ducks run around a park and slap snowmen for 60 seconds. This ticket gives the owner the whole game: a match with a winner, computer ducks that a new player can beat, tunes and sounds.

## Non-goals
- Other parks, moving snowmen, things to pick up, knock-back, more tunes: see "The next ticket".
- Any change in `ports/hydra/`, `ports/libdragon/`, `translator/` or `engine/`.

## Decisions
1. **One ticket for the whole game.** The prototype plays three rounds from the title to the winner, with about 600 dense lines of our own C and scripts (M). Half a game would not reach the owner sooner.

2. **All pictures are new. Only code comes from upstream.**

   | What | Signs | Group |
   |---|---|---|
   | Code, `code/mallard/game/` | The collection's MIT licence; no other notice and no name in the files | In: 10 files, 1,917 lines |
   | Code: `mallard.c`, the introduction, `sequence_game.c`, `sequence_game_graphics.c` | One holds a person's name; the others only load, free and draw what we replace | Out, not needed |
   | 20 duck and 3 snowman pictures | Nobody is named. Other metadata than the author's own files. Names like `duck_walk_1` and `snowman_idle_evil` look like parts of a pack, changed | Doubtful: out |
   | The park | Put together in Photoshop Elements; its trees and tiles look like a tile set. Nobody is named | Doubtful: out |
   | Logos, the word PAUSED, libdragon's logo | Letters of unknown fonts, somebody's logo | Out |
   | 4 fonts | Three files are one font, "All rights reserved"; the fourth has a copyright line and no licence | Out |
   | 2 tunes | One names its composer and a contest, the other holds samples of unknown origin | Out |
   | The collection's 4 sounds | Nothing says where they come from | Out |

   - **The work is done in the prototype** (M): one duck of 22x16 pixels from a table of letters, in 26 steps, coloured four times, each with a scarf in its player's colour; one snowman, whole and broken; one park. 140 lines
     of Python, 0.6 s, the same bytes each time.
   - **DamN64 instead?** Its pictures are cleaner, but it has 2 players, no computer players, no way to win, 5 tunes without a maker and pictures of up to 46 ms (P). Mallard is less work and fits 1 to 4 players.

3. **The rules are upstream's, in whole points.** A snowman needs two slaps and gives 2 points. Slapping a duck takes 1 point from it, when it has one (m1). Upstream gave 1 and 0.1, shown rounded, so nobody saw the second one.
   With half a snowman for a duck, who only chases ducks wins 10 % against three average players (M, 180 rounds, before the four snowmen at the start were added).
   - A snowman that was slapped once is broken: everybody sees that one slap is left. "+2" and "-1" rise from the ducks; no "-1" from a duck that had no point.
   - Four snowmen stand there from the start. Upstream's first one comes after 1.5 s.
   - People may move in the countdown, to find their duck. Slaps count from GO, and GO ends those under way (m3).
   - **A miss costs time (M1), for people only**: a slap holds the feet for its 12 steps and cannot be started again meanwhile. When it touched no snowman and no duck, the duck stands for 24 steps
     more and shakes its head, without a sound. Otherwise who taps without looking wins every round. Who slaps a snowman again too early has touched it, so that is free.
   - The state of a computer's duck is part of the duck, so a seed gives the same round every time (m2).

4. **Matches as in Hydra Harmonics**: 1, 3 or 5 rounds, 3 preset, the last one counts double, equal points share the win, two presses end a match. With four equal players up to 3 % of the matches of 3
   are shared, and the last round changes who leads in 45 to 51 % (M, 60 matches for each of three values of a slapped duck, before the four snowmen at the start).

5. **Marks**: heart, clover, diamond, star over the ducks, always, drawn by Hydra's `sheets.draw_mark`, here in the player's colour. 061 measured these shapes for a red-green weakness. "P1" stands beside the mark
   until 2 seconds after GO and in a pause. The ducks also differ in brightness: grey with a green head, brown, white, nearly black.

6. **Screens and buttons are Hydra's** where they can be:

   | PS3 | In play | In menus |
   |---|---|---|
   | D-pad, left stick | walk, 8 ways | rounds, level |
   | Cross | slap | join, go on |
   | Square or Circle, held | run | Square: MUSIC; Circle: back |
   | START | pause | play, go on, again |
   | Triangle | - | HOW TO PLAY |
   | SELECT | in a pause, twice: ends the match | on the title: leaves |

   - **One pad**: title, START, WHO PLAYS?, START, HOW TO PLAY (only the first time), Cross, 3-2-1-GO, 60 seconds, TIME!, the board, Cross, round 2. RPCS3's keyboard is enough.
   - **Two to four pads**: Cross or START joins, also in a round, and takes the duck with its light's number and its points. A pad that is pulled out pauses, and the pause names every player who is out. The
     computer plays on after START. All as 061 decided, with the same code.
   - The time left is large at the top, yellow and red in the last ten seconds.

7. **The computer ducks** rest after a snowman, walk slower and hesitate before a slap. A resting one strolls at half a step, in a new direction about each second (m4). First place, ties included, against three computers
   (M, with the rules above, 5 seeds of 100 rounds; lowest to highest seed):

   | Modelled player | EASY (preset) | NORMAL | HARD |
   |---|---|---|---|
   | Clumsy / the same, taps 3 times a second | 56 to 64 / 85 to 95 % | 0 to 1 / 7 to 13 % | 0 / 0 to 1 % |
   | Average / the same, taps 3 times a second | 100 / 98 to 100 % | 69 to 82 / 54 to 68 % | 0 to 5 / 8 to 10 % |
   | Average, but slaps at once when it stands right | 100 % | 99 to 100 % | 44 to 48 % |

   - The owner found EASY of other games too hard, so the clumsy player who does not tap wins there more often than not. Against three people who slap at once, one who taps wins none of 50 rounds.
   - The models are stand-ins, not people (m9). What counts is also the order: each wins less often from level to level.
   - The table is `bot_levels`: rest 3.75, 2, 0.5 s; speed 0.75, 1, 1.25; slaps in 3, 8, 20 of 100 steps.
   - **Ducks that jam**: in upstream two ducks that walk in the same step can get into each other by a pixel. Then every further step collides, and both stand: 30 s among computers, 42 s beside model players. Found while
     building (`mallard_rules`); now what a duck is already in only keeps it from going further in. One that stays in one place for half a second also goes round for a third of a second. The longest jam is now
     2.4 s among computers and 2.1 s beside model players.
   - A resting duck does not go on slapping, and a variable that upstream reads before it is set gets a value.

8. **Hydra stays as it is. Mallard shares by including.**

   | Way | Gain | Risk |
   |---|---|---|
   | Move controllers, sound, text and matches out of `ports/hydra/main.c` now | No copy of about 300 lines | Changes Hydra's program and both its long tests, when its emulator test has the least time left |
   | **Include what is apart already, copy the rest** | Hydra's files do not change by a byte | About 300 similar lines for one ticket |

   - Included unchanged: `ports/libdragon/`, Hydra's `synth.c` (instruments) and `sheets.py` (marks). The sheets hold each duck in both directions, so the drawing part needs no mirror.
   - Copied into files of their own, with nothing of the game in them: `sound.c`, `text.c`, `pads.c`, `match.c`. A later ticket can move both games to one copy, with Hydra's hashes as proof.

9. **Tunes, our own**: 24 bars in G. The round's has 50.0 s at 115 beats a minute; the last ten seconds are the same tune at 144, a tone higher, 10.0 s; the menus' is slow, without drums (M). The steps start them, so sound
   and time agree without Hydra's clock. The round's tune starts again only when more than 30 steps are left before the fast one (m5). Nine sounds. MUSIC OFF is a file, `mallard-music-off`, as in Hydra.

10. **Speed: far below the limit.** Pixels by 060's costs are 1.8 ms on average in play and 2.5 ms at most; at most 224 drawing calls (M). With the calls' own cost 2.0 ms on average and 3.8 ms for the slowest screen (E). The
    probe counted 2.2 and 2.7 ms for upstream's own (P). The check stops at 8 ms for any picture, half of the 15.5 that we allow.

11. **The same round everywhere.** Our own random numbers, the seed is the picture in which somebody presses. One step a picture of 1/60 s, no clock. Floats only add, compare and multiply, with `-ffp-contract=off`.
    Two native runs of a match gave the same pictures and samples (M).

12. **Names**: title "Mallard", program `mallard`, APPID `HMAL00063`, an icon from the title screen as in 061. The title screen and `CREDITS.txt` name the N64brew Game Jam 2024 and its licence.

## Acceptance criteria (testable)
- [ ] `tests/host/mallard_rules`: two slaps for 2 points; a slapped duck that has a point loses it to the slapper, and one at 0 loses and gives nothing; a press in any of the last 12 steps before GO does
      nothing; a slap holds the feet, and a miss costs 24 steps more; 3,600 steps from GO to the end; ducks stay in the park and start at least 40 pixels apart, below y 70; one seed, another one and the
      first again in one program give the first round again.
- [ ] Strength, means of 5 seeds of 100 rounds: clumsy 50 to 70 % on EASY; average 60 to 80 % on NORMAL; who slaps at once 30 to 50 % on HARD. Each model wins less often from level to level, or 0 or 100 %.
      Tapping 3 or 5 times a second gains at most 58, 27 and 0 points of percent for the clumsy one on the three levels, and 0, 19 and 9 for the average one. One tapper against three who slap at once wins
      under 10 %. Without people no jam over 5 s.
- [ ] `tests/host/mallard_match`, with the game's own `main.c`: matches of 1, 3 and 5 rounds; the last one doubled; shared wins; one press does not end a match; the buttons of a board wait until they are shown; a sign with 100 points (m8); marks under the signs are seen (m6); "CPU WINS!" has the mark.
- [ ] There too: joining in a round and on a board, two and four pads out, a fifth pad, a pad back with its points, a pause in the countdown and in the last ten seconds, MUSIC OFF, no sound device. With a device at 59.94 pictures a second the round's tune does not start again (m5).
- [ ] The rules print the same lines on a big-endian CPU and with the address and undefined-behaviour sanitizers.
- [ ] The short script gives the same pictures and samples on x86-64 and in RPCS3. A second start with the first one's files is silent.
- [ ] A whole translated round with one and with four players: no picture over 8 ms by the count, and no missing call or instruction.
- [ ] `git diff` of `ports/hydra`, `ports/libdragon`, `translator`, `engine` and of Hydra's tests against the base is empty.
- [ ] `third_party/mallard/` is upstream's 10 files, its licence and `UPSTREAM.md`, and no picture, font, tune or sound. The package holds our icon, the credits and the files of a second build.
- [ ] `mallard_frames` takes at most 100 s of its 300 in RPCS3, without its build. (Changed after the measurement: RPCS3 compiles the program for 65 s before the first picture, and the 420 pictures take 8 s, so the 60 s planned could not be met by a shorter script. The lane's limit does not change.)

## Files in scope
- `third_party/mallard/` (new) - 10 files of `code/mallard/game/`, `LICENSE`, `UPSTREAM.md`
- `ports/mallard/` (new) - `main.c`, `round.c`, `match.c`, `pads.c`, `sound.c`, `text.c`, their headers, `mallard.patch`, `draw.py`, `synth.c`, `make-files.sh`, `romfs.sha256`, `Makefile`, `ICON0.PNG`, `CREDITS.txt`, `README.md`
- `apps/mallard/Makefile` (new); `apps/sdlrender/Makefile`, `apps/sdlrender/source/main.c` - the program's entry
- `docs/mallard.md` (new), `docs/sdlrender.md`, `docs/third-party.md`
- tests (new): `tests/host/mallard_rules`, `tests/host/mallard_match`, `tests/switch-host/xlat_mallard`, `tests/switch-ps3-emulator/mallard_frames`, with expected files

`CHANGED_EXPECTED` is empty. `PACKAGES` has one entry, `mallard:HMAL00063:Mallard`.

## Steps
1. `third_party/mallard/` and the patch, from the prototype: 79 lines in, 678 out, nearly all of them one case for each of eight directions (M). Translate it at once: a missing call or instruction must show on the first day.
2. `round.c` and `mallard_rules`.
3. `draw.py`, `synth.c`, `make-files.sh`, `romfs.sha256`. Compare the bytes of the Mac and the container.
4. `main.c` and the four shared-to-be files. The prototype shows every screen, but is dense: write it in the repo's style.
5. `mallard_match` on Hydra's small SDL2, included from its folder. `SDL.h` there has one axis of the stick, so this test gets a copy of its two files.
6. `apps/mallard`, `xlat_mallard`, then `mallard_frames`. **The script has at most 420 pictures and 10 hashes**: joining, GO, a broken and a fallen snowman, a slapped duck, a pad out and back, MUSIC OFF, the title. The end of a
   round is left to the native test. Measure it first; if it takes over 60 s, cut pictures, not checks. 30 to 50 s is expected (E, from Hydra's 219 s for 900 pictures with three times the work).
7. The count of whole rounds in `checks.sh`, from 061's `count.c`. The icon. The docs.
8. Plant the faults.

Faults to plant, and what must fail:
- A snowman falls after one slap; a slapped duck loses nothing; the slap at 0 gives a point; a slap from before GO counts; a miss costs nothing; 3,599 steps; a duck's state outlives a round (`mallard_rules`).
- The detour taken out; EASY with NORMAL's numbers; HARD with a rest of 1 s (`mallard_rules`).
- The last round counts once; the points go with the pad; one SELECT ends the match; a fifth pad takes a named duck (`mallard_match`).
- Two ducks with each other's mark; the duck drawn to the wrong side; the broken snowman drawn whole (`mallard_match`, the short script).
- The fast tune starts a second late, or goes on in a pause (`mallard_match`).
- The round's tune always starts again (`mallard_match`).
- Not planted: `-ffp-contract=fast`. Every product is a speed times -1, 0 or 1, so nobody can see it. The flag stays.

## Small changes from the review
All sounds but the tunes 10 % lower; an ice colour for the pond; the body leans forward in a run; the mark before "CPU WINS!"; HOW TO PLAY says "SLAP A DUCK:" / "TAKE 1 OF ITS POINTS" and "A MISS COSTS TIME".

## Edge cases
- Byte order: the sheets' sizes are big-endian and read byte by byte, the sounds little-endian, as Hydra's.
- 100 points or more in a round: small digits in the sign (m8). 1,000 or more in a match: small digits on the board.
- Marks and numbers that rise are drawn after the signs, and at least at y 30 (m6).
- Up to 100 snowmen; 68 was the most in 510,000 random pictures (M). Two snowmen at one place. No free place for a new one cannot happen with four ducks.
- All pads out, in the countdown, at TIME! and on a board. A slap in the picture of a pause is forgotten.
- At 50 pictures a second a round takes 72 s and the tune starts again before the fast one: accepted, and written down.
- MUSIC OFF cannot be written: the game goes on. A missing or short file ends the game with a message.

## Lanes and checks
- host: `bash tools/host-lane.sh`: 0 failed.
- switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh`: 0 failed.
- switch-ps3-emulator: `PS3_TIMEOUT=300 PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh`: 0 failed.
- big-endian and ps3-emulator compile no changed file. `checks.sh` runs the rules on the big-endian CPU itself.
- Whole run: `PRIVATE_WORDS=<word list> bash tools/lanes-container.sh --whole 'bash tools/checks.sh 063-mallard'` ends with `ALL CHECKS PASSED`. It gets two builds of a translated program and one package longer, about 5 minutes (E).

## Checks for the owner
RPCS3 with the keyboard first, then the PS3.
1. A whole match, to the winner's board. Is it clear on EASY without help, and can you win it? Is NORMAL a good fight?
2. Is it fun after three matches? What do you miss most: more to do in the park, stronger slaps, or other parks?
3. Do you find your own duck at once, from the sofa, also with four players?
4. The tunes: pleasant, also after five rounds? Do they remind you of a tune you know? Do the last ten seconds feel faster?
5. Is the slap's sound right, or too much with four ducks?
6. PS3, two to four pads: join in a round, pull one out and put it back.
7. MUSIC OFF, leave the game, start it again: it stays silent. The icon in the menu.
8. Send the work-time lines from the log.
9. A slap that hits nothing costs 0.4 s. Is that fair, or annoying? Does the duck that shakes its head say it?

## Risks
- **It may be thin**: one park and one task. The match, the broken snowmen and the points from ducks help; only play tells. That is why it comes whole and early.
- The prototype was not translated. Upstream's rules were, without a missing call (P), and our part makes the same kinds of calls as Hydra's. Step 1 settles it.
- The short script sees no end of a round, so TIME!, the boards and the winner are never drawn in RPCS3 (m10). The count plays them on x86-64, which cannot show a fault in byte order. The owner's check 1 is a
  whole round on the PS3 or in RPCS3.
- The levels rest on model players. NORMAL is a large step for a clumsy one.
- Time limits of the complete run: one more emulator test, and a short one.

## Decisions for the owner
None before the work.

## The next ticket
After the owner's play, in this order unless they say otherwise: a slapped duck is knocked back (that also frees jams), snowmen that hop or throw, a golden one in the last ten seconds, a second park, another tune.
Apart from that, a small ticket without news for the owner: Hydra and Mallard share one copy of `sound.c`, `text.c`, `pads.c` and `match.c`.
