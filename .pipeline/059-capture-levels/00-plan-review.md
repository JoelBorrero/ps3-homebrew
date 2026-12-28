---
verdict: PLAN_CHANGES
round: 1
---
# 059: plan review

The idea holds: the levels are clearly apart, the misses can be seen, and nothing in the pictures looks broken. Three things must change before the code: a file name that breaks the build, a
criterion that the plan's own prototype misses on most seeds, and an EASY that a slower player still loses. 0 blockers, 3 majors, 6 minors, 6 nits.

"Measured" is mine: native on the Mac, my own copy of the layer after `sim.c`, seeds 5000 and 9000 unless named, 14 matches a stage, 10 minutes at most. I ran no container and no emulator.
**p3** is the plan's player model (0 to 3 pictures late), **p6** and **p10** are later hands. None of them is a person.

## Majors

### M1. `level.c` and `level.h` clash with upstream's `core/level.c` and `core/level.h`, and the game does not link
- Where: decision 1, "Files in scope", step 3 (the layer is copied to `platform/common/`); `ports/capture/Makefile`, `VPATH` and `OFILES`
- Failing scenario, measured with that Makefile's expressions and a small layer: objects are named without their folder, so both files become `level.o`. `VPATH` finds `core/level.c` first, the layer is never
  compiled, and the link stops at the layer's function, undefined. The native test does not see it: one `gcc` command with both files works. So it would show only in the container, after steps 1 and 2.
- Change: another name, such as `cpu_level.c` and `cpu_level.h`, with an include guard that is not upstream's.

### M2. The criterion for NORMAL fails on most seeds, with the planner's own program
- Where: the fourth criterion, "25 to 45% against NORMAL"; the table, "43:84"
- Failing scenario, measured with `sim.c` unchanged, p3 against NORMAL: 28, 21, 24, 27, 23, 26 and 27% for the seeds 1, 100, 200, 300, 400, 500 and 5000. Three of seven are under 25%. My copy gives 20 and 21%. The
  table's 34% is a lucky draw. The real layer draws its random numbers in another order, so it gets a new draw, and the implementer must then hunt for a seed or change the table.
- EASY is better but not wide: 63 to 71% in four runs of `sim.c`, 74 and 70% in mine, with a limit of 60%.
- "Misses at most 8 times in a row" has little room too: the planner saw 7.
- Change: limits with room, such as at least 55% against EASY, 10 to 40% against NORMAL, at most 2% against HARD. Correct the table to about 25%. The order of the levels is the strong criterion, and it holds: EASY 15% against NORMAL, NORMAL 0:245 and EASY 0:248 against HARD.

### M3. EASY is not shown to be winnable for a new player, and the only slower model loses clearly
- Where: the goal, "so that a new player can win the first match"; decisions 2 and 3

| Rounds won against | EASY | NORMAL | HARD |
|---|---|---|---|
| p3 | 74%, 70% | 20%, 21% | 0% |
| p3 that dashes now and then | 52%, 56% | 19%, 18% | 0% |
| p3 that only attacks and never takes a flag back | 52%, 53% | 25%, 27% | 0% |
| p3 that only guards | 9%, 0% | 0% | 0% |
| **p6** | **22%, 15%** | 4%, 2% | 0% |
| **p10** | **1%, 1%** | 0% | 0% |

- Failing scenario: p6 knows every route by heart and is on average a twentieth of a second late. It loses four of five rounds on EASY. A person who does not know the stages yet is not better than that.
- The preset is the first match that anyone sees. Too easy costs one press on the CPU row; too hard repeats the owner's complaint.
- Change: a weaker EASY, and p6 in the criteria. Measured for `55 (60)` missed, pause 0 to 150, attack 40 and never, sees its flag after 1800 to 5399, pause 60 to 179 (my copy): p6 wins 58% and 48% (seeds 9000 and 700), p3 90% (8 matches
  a stage). It still scores 1.2 to 1.7 flags a minute against somebody who stands still, 0.7 on Sky and 0.8 on Snow, so it is no dead opponent. It stands more (30 to 45% of the time, below). NORMAL can stay.
- It also makes matches shorter. Played to the end, 6 matches each with p3:

| Mean length | Arena | Snow | Factory |
|---|---|---|---|
| EASY of the plan | 20 min (1 open after 40) | 14 min | 24 min |
| NORMAL | 23 min (1 open) | 10 min | 14 min |
| the weaker EASY | 8 min | 8 min | 14 min |

## Minors

### m1. Three of the five rows do nearly nothing, and upstream's constants as variables do the main two in four lines
- Where: decision 1, the table
- Measured, p3 against EASY, seed 5000:

| What is left on | Rounds | p3 wins |
|---|---|---|
| all five | 151 | 74% |
| without the pause after a flag | 154 | 58% |
| without the attack row | 120 | 62% (73% with seed 9000) |
| missed jumps and longer pause only | 65 | 58% |
| missed jumps only | 174 | 1% |
| longer pause only | 141 | 4% |

- One run moves by 5 to 10 points, so 58 to 74% is hardly a difference. For NORMAL the two rows give 17% and all five 20%.
- **Missed jumps and the longer pause together make the strength.** Seeing its lost flag later does not change who wins, but more than doubles the rounds that end. That row earns its place. The attack row and the pause after a flag do not show in the numbers.
- **As variables:** I changed four lines of `core/bot.c` (both miss chances, the pause, the attack) and added the fields to `Bot`. HARD ended on the same hash in the two matches I compared. The rule for platforms and belts is one condition there,
  because `navigate` has the two nodes at hand; the layer has to walk the path again to guess them. The numbers are not the same: the plan's EASY becomes far too weak (p3 98%), as every
  pause and miss then counts. `40 (20)` and 0 to 110 alone give p3 79% and p6 31%, but few rounds.
- Failing scenario for the layer: it reads and writes `settle`, `move`, `move_edge`, `botched`, `react_need`, `fight_roll` and `stuck` after the call, and m2 is a mistake of just that kind. The patch has the price that `bot.c` is changed in the build copy; `third_party/` stays as it is in both.
- Change: my choice is the patch for misses and pause, and a small layer only for the flag it does not see. If the planner keeps the layer, leave out the attack row and the pause after a flag.

### m2. The pause after it took a flag is broken off three times in four
- Where: the last row of the table; `sim.c`, `b->settle=0` during the rest
- Failing scenario, measured on Arena: 231 of 306 such pauses had a jump in the middle. At the takeoff the layer sets `settle` to 0, upstream draws 1 to 6 anew in each picture, and a 1 starts the jump at once. What a person sees is a jump and then a stop, not a pause.
- For the same reason one longer pause in six does not happen: when upstream draws 1, the jump starts in that picture and the layer finds nothing to make longer.
- Change: leave the row out (m1), or hold `settle` at 2. Held so, p3 wins 61% and 70%: no clear change.

### m3. The test must play through `cpu.c`, not beside it
- Where: steps 1, 2 and 6; edge case "A place given to the computer"
- Failing scenario: `matches.c` calls the layer itself, as `sim.c` does. The seeding, the counters that must be 0 when a place is given over, and the call with the level are all in `cpu.c`. If `cpu.c` does not clear the counters or does not seed the layer's row from the match,
  only the few hundred pictures of `xlat_capture` could show it, and those hashes are made new in this ticket.
- Change: `matches.c` uses `cpu_set_level`, `cpu_seed` and `cpu_play` for the computer, and one of its matches gives a place away and back. Say in the plan that `cpu_play` clears the counters of every place that is not in its mask. Plant both faults.

### m4. The choice is saved on every press, with the music playing
- Where: decision 5; `apps/sdlrender/source/saves.h`, `saves_write` and `saves_replace`
- Failing scenario: a save writes a new file, waits for the disk (`fsync`), renames twice and deletes once, all inside one picture. From EASY through NORMAL to HARD that is two saves, back to EASY three. The port holds 74 ms of sound, so a slow PS3 disk can make a gap at each press. No test measures this: `CAPTURE_SLOW_NS` slows only reads. MUSIC has the same cost, but there the
  music stops or starts anyway.
- Change: save once, when the match starts and the level is not the saved one. The kept file, a full disk and a cut-off file are then as the plan says: `saves.h` leaves the whole old file or the whole new one.

### m5. The menu's rows need PRESS START lower
- Where: decision 4; `scene.c`, `draw_setup`
- Seen in pictures with 1, 2 and 4 people and rows at 96, 118, 140 and 162: all is readable, "P4 P6 VS P5 P7" too. The CPU row then ends close above PRESS START. I drew that at 190; the patch has it at 184, 6 lines nearer, and the plan does not name a number.
- Change: name it, 190.

### m6. The review of how it looks is not in the plan
- Where: Risks, "Nobody has watched it yet"
- Failing scenario: the strength changes after this review, and the owner is again the first to see it.
- Change: the implementer looks at one strip of pictures a stage for EASY and NORMAL and says in the report what is there. My viewer is about 60 lines on `scene.c` and stays out of the repo.

## Nits
- `CPU` with four people: the row changes nothing that they see. Fine as the plan has it, because of a pulled-out controller; `docs/capture.md` should say so.
- `capture-level`: the plan does not say which digit is which level. Write it down once, with the rule that everything else is EASY.
- 2 matches a stage show only that nothing changed, not that a level is right. That is fine for the lane; say so in the test's header. The full table is gone when the ticket closes.
- The host test plays inside `generate.sh`, which has 120 s. Other tests' `generate.sh` only make code. It is acceptable, but `main.c` then only prints a file; one line in its header should say why.
- The short script has room for the fourth row (98 to 110), but only with presses of two pictures. Picture 104, the stage change, must stay a checkpoint.
- The table shows EASY as p3's 109:52 beside "a person wins". Put p6's row beside it.

## What it looks like (seen)
Strips of pictures for EASY and NORMAL on all seven stages, 50 seconds in a row on Arena and on Snow, and one missed jump picture by picture. Measured beside them, p3 against the computer, 5 times 5 minutes on six stages:

| | HARD | NORMAL | EASY | the weaker EASY |
|---|---|---|---|---|
| Climbs that fall short, a minute | 4 to 9 | 8 to 11 | 8 to 12 | 8 to 12 |
| Of all climbs | 20 to 23%, Sky 43% | 34 to 51% | 40 to 49% | 45 to 54% |
| Stands for a second or longer, share of the time | 0 to 8% | 13 to 20% | 23 to 37% | 30 to 45% |
| Longest stand | 17 s | 3.1 s | 3.4 s | 4.1 s |
| Its flag is gone and it does not know, of that time | 0% | 48 to 69% | 61 to 82% | 81 to 98% |

- **Yes, a person sees it fall now**, every 5 to 8 seconds. HARD falls nearly as often in a minute, but goes on at once; the pause is what makes a miss visible.
- **It looks like a beginner, not broken.** It stops before nearly every jump for 1 to 2 s, jumps short and lands where it stood. The weakest moment, on Arena: 17 s at the foot of one ledge with a flag, four misses, while the player stands on its head. Three or more misses at one ledge come once in 3 to 6 minutes.
- **Not seeing its lost flag** is the oddest thing: it walks past the thief without a kick. In the pictures it reads as "busy with its own flag", because it always goes somewhere.

## Checked and found right
- **HARD** returns before anything is copied or drawn, so it is today's. `new_match`, RESTART and a new round do not touch a field of the port. `game_set_level` empties the game, and `main.c` must put the level back, as the plan says. Stage and CPU cannot change in the same picture: the menu has one cursor for all controllers.
- **Limits of the fields:** `settle` stays at 116 and `react_need` at 58 of 255; with a pause of 0 to 150 at 156. No state got stuck in any match.
- **Two against two** (8 matches a stage), two p3: EASY 87%, NORMAL 64%, HARD 0%. With a computer partner: 77%, 62%, 1%. The partner is of use.
- **A strength for all** computer players on both sides is right for this size.
- **The gap and the 40.7 ms.** The reading fits the code: the first picture is in no line (`work_time` in `apps/sdlrender/source/main.c`), the log ends after 5,407 pictures, and sound opens before the level, the routes and the first drawing. The wait for the display is not counted as work, so a
  stall there would not show either. It is not proven, and I see no small, certain fix. A line that says at which picture a gap came is right for the backlog.
- **The log is 90 seconds of play.** The owner's judgement of HARD rests on one short match. It fits all numbers here, but the next one should be asked for after a whole match.
- **Lanes:** complete. No test in `big-endian` or `ps3-emulator` compiles a changed file.

## What could be left out
The attack row and the pause after a flag (m1). With them go two numbers of the table and one thing that can be wrong.

## Still open
- A real person against EASY. No model answers it; the owner's checks do. Ask them for one more thing: how the first round went.
- Everything in a container: the translation, the new hashes, the time of `capture_levels` on a busy machine, the speed limits (the layer copies 1,512 bytes for each computer player in each picture, which should be small), RPCS3.
- The time of one save on a PS3's disk (m4).
