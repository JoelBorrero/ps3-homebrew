---
verdict: PLAN_CHANGES
round: 1
---
# 062: plan review

The game is worth it, one ticket is right, and the way it is built is sound: it looks good on all tracks, nobody gets stuck, and the planner's numbers hold. Four things must change in the plan before code:
the boards vanish at once, a pulled-out pad wins the race, the native test depends on the C library, and with 4 views the stutter is worse than the plan says, while a cheap cure exists.
0 blockers, 4 majors, 10 minors, 10 nits.

"Measured" is mine, on copies of the prototype `p5/`, with other seeds, drivers and player models than the planner's. Milliseconds are counted by 040's method at its high end. Nothing ran in RPCS3 or on a PS3.

## Majors

- **M1. The result is gone before anybody has read it.** Decision 6, "Result, cup's end: Cross: go on". Cross is also the accelerator, every player's press counts, and there is no wait (`p5/main.c`, `ST_RESULT` and `ST_CUPEND` in `update`).
  Measured, two players, one of them taps Cross every 35 pictures: the results of four cup races stay for 9 to 14 pictures (0.2 s), "THE CUP IS DECIDED!" for 35 (0.6 s). Then the title comes and all points are gone.
  Failing scenario: four people finish a cup of about 5 minutes, one still taps the accelerator, and nobody sees who won. It is the same fault as 061's M1.
  **Change:** no button counts for the first 60 pictures of a result and 180 of the cup's end, and "CROSS: GO ON" appears only then. The cup's end takes START, not Cross. A criterion and a planted fault for it.

- **M2. Who pulls out the pad wins, and gets the record.** Decision 6, "the computer drives that kart until a pad is in that place again". The computer's steering is used, but the rivals' speed is not: `kart_step` slows a kart only `if(!k->human||auto_all)`.
  Measured, 30 races a track: a kart whose pad is out wins 30 of 30 on every track, on EASY and on NORMAL, in 48 s on the first track (a casual player: 53 s).
  Failing scenario: P2's battery is empty, P2's kart drives away from everybody and wins the cup race. `finish_race` then stores its time as the track's best, and nobody beats it.
  **Change:** such a kart gets the level's speed as a rival does. A race in which the computer drove a person's kart for a time stores neither best time nor best lap for it. A line in the rules test for both, and a planted fault.

- **M3. The rules test in `tests/host` and the tracks depend on the machine's C library.** Decisions 5 and 11, "Files in scope", step 5. The test runs the rules natively, so `sinf`, `cosf`, `atan2f` and `hypotf` are the host's.
  Measured: 8 races of 4,500 steps on equal track files, clang on the Mac against GCC and glibc 2.39 in the container: **8 of 8 end in another state**. The first differences are there after 300 steps in 2 of 8.
  Failing scenario: Ubuntu's glibc gets another `atan2f`, or the test runs on another machine. The expected file is wrong, and so is `romfs.sha256`, though nobody changed the game. AGENTS.md wants tests that are deterministic.
  The cause is small. In the tracks only the angles (`ca`, `curv`) differ; line, map and sky are equal already.
  **Change:** the port's files get these functions from one small header, worked out in double and rounded once: `(float)atan2((double)y,(double)x)` and so on, `hypotf` with `sqrt`. Measured: then all 8 races and all 4 tracks are equal, bit for bit, on the Mac and in the container.
  For the host's test and `make-files.c` only; the translated program keeps 040's and 051's functions, which are the same everywhere. If the test must run natively on a big-endian CPU too, compare it there before the expected file is fixed: I did not finish that run.
  To the question "is always the container safe?": yes, in the sense that a change cannot pass unseen, because the sums stop the build. With or without the processor's FMA the container gives the same. But an update would stop the build for no good reason.

- **M4. With 4 views the late pictures come in clusters, and a cheap change takes nearly all of them away.** Decision 4, "single pictures may come one refresh late", and criterion 7. A picture has 16.7 ms, and the plan puts the copy to the RSX at about 1 ms on top, so one over 15.7 is late.
  Measured, NORDLYSET, first 45 s: 58 late pictures, **26 of them in a row**, 37 within one second. FJORDRUNDEN: 52, 27 within one second.
  Failing scenario: at the first bend, with all karts together, four people see half a second at 30 pictures a second with double steps, exactly when they steer most. All of this passes the plan's limits.
  Two thirds of the dispatches (4,400 of 6,800 a picture) are `qsort` calling `icmp`. I replaced it with a merge sort on whole numbers inside `draw_world`, did not draw an empty item box, translated that and counted the same races again:

  | 4 views, 2,800 pictures | Slowest | 99 % under | Late |
  |---|---|---|---|
  | FJORDRUNDEN, two line-ups: before | 16.7, 17.3 | 16.1, 16.1 | 43, 52 |
  | after | 16.0, 16.1 | 14.8, 15.3 | 5, 5 |
  | NORDLYSET, two line-ups: before | 16.8, 17.0 | 15.6, 15.9 | 22, 58 |
  | after | 15.7, 16.2 | 15.0, 15.0 | 2, 8 |

  **Change:** take both into `draw.h`. The limits with 4 views become 16.5 ms for the slowest and 15.7 for 99 %. Correct the sentence for the player: "in a crowd a few pictures may come late".
  A shorter view or tiles are not needed for the first ticket. They stay the reserve, as planned.

## Minors

- **m1. EASY is right for most beginners and too hard for the weakest.** Decision 9. My models on EASY, 40 races a track:

  | Model | First track: 1st or 2nd / last / time | Four tracks, 1st or 2nd | Off the road |
  |---|---|---|---|
  | New, keyboard, 0.25 s, half knows what the last press will do | 100 % / 0 / 58 s | 92 to 100 % | 0 to 4 % |
  | New, pad, 0.25 s | 100 % / 0 / 61 s | 72 to 100 % | 0 to 5 % |
  | The plan's fourth model, but it lets go in a bend | 27 % / 10 % / 71 s | 0 to 27 % | 0 to 7 % |
  | A child: 0.30 s, swings from side to side | 2 % / 60 % / 78 s | 0 to 2 % | 0 to 13 % |

  So a real beginner is probably between the plan's "slow" and its fourth model. Three laps are bearable for all: 78 s on the first track, 119 s at most.
  Failing scenario: a small child or a guest is last in every race on the easiest level.
  A cheap help is possible: on EASY, a part of the direction to the road's middle is added to a person's steering. With 0.35 of it the child is 1st or 2nd in 57 % on the first track and last in 2 %; the fourth model 95 %. With 0.15 it does little.
  **Change:** it is about three lines. Either take it in (EASY only, said in the README), or write it down as the first thing to do if check 1 says "too hard". It must not hold up the ticket.
- **m2. Holding Cross in the countdown spins the kart, and nothing says so.** `kart_step`: Cross for more than 150 of the 240 steps before GO! costs 50 steps of spinning. A new player holds Cross, because Cross chose the track.
  Measured: 8th after 5 s instead of 1st, and 3.5 s lost. Failing scenario: the first race begins with an unexplained spin, every time. **Change:** no spin on EASY. HOW TO PLAY gets a line on the good start: "CROSS AT 1: A FAST START".
- **m3. HOW TO PLAY shows nine pictures and explains two.** Decision 7. Nothing says that the herring is a trap that falls behind, that the gull hunts the one ahead, or that the sweater protects. In the race nothing says that Circle uses the item. The plan puts this into the next ticket.
  Failing scenario: the owner plays check 1, gets a herring and never presses Circle. **Change:** under each picture what it does instead of its name (BOOST, THROW, TRAP BEHIND, HUNTS, SHIELD, FULL TURBO, 3 THROWS, PUSHES ALL, ANY GROUND). In one view, under the box, "CIRCLE: USE" until the first item was used.
- **m4. The item box covers the road ahead in small views.** `hud`: 34 pixels of 119, in the middle, over the horizon where the next bend and the karts are. Seen in every picture with 2 to 4 views. **Change:** no box while it is empty (M4 needs that too), and in small views in the upper right corner.
- **m5. The level's criterion can pass while a level is broken.** "Good wins under 50 % on HARD" is also true at 0 %, and nothing asks how NORMAL is for a slow player. Failing scenario: HARD's speed is typed as 1.3, nobody ever wins, and the check is green. **Change:** a lower limit for each: good 10 to 50 % on HARD.
- **m6. A record of 1 step passes the reading limits.** Decision 10. The prototype takes every number from 1 to 999,999. Failing scenario: a damaged file says "1 1", the track shows 0:00.01 for ever, and no race can beat it. **Change:** under 20 s for a race or 5 s for a lap counts as empty. When writing fails in the middle, the old file must still count: say how, as 041 does it.
- **m7. Joining has almost no time.** Decision 6. The driver screen ends as soon as all who are in have pressed Cross. Failing scenario: PLAYERS is 1, P1 presses Cross, the second person reaches for the pad, and the track screen is already there. **Change:** when a pad is in that has not joined, wait 2 s and show "P2: CROSS TO JOIN"; or let it join on the track screen too.
- **m8. In four views and on the boards nobody sees which player is who.** The driver screen gives colours and P1 to P4, the race and the result do not use them. The result marks all people in the same red. Failing scenario: four new players look for their view at the start, and at the end two ask who BJØRG was. **Change:** "P1" in the player's colour beside the lap, and in the result beside the name.
- **m9. The speed limits for 1 to 3 views let a large loss pass.** 15.5 ms, measured 11.9, 13.0 and 14.3. **Change:** 13.0, 14.0 and 15.0, after M4's change lower.
- **m10. The patch is hard to review.** The prototype changes 155 of the 344 lines of `main.c`, half of its 37 KB, and lines have up to 300 characters.
  Failing scenario: a reviewer cannot see that a rule changed (levels, "GO!", spin) between moved drawing code. **Change:** what the patch may change in the rules is a list in the README: levels, helper kart, 60 s, records, random numbers, and what M1 and M2 add. The review reads the patch with `git diff --word-diff` against that list.

## Nits
- START in the pause takes the chosen row, so on MAIN MENU it ends the race. START should always go on.
- START and SELECT leave the game at once, also in the third race of a cup. It is the same in Kart Racer; the pause could say it.
- `blit` works out an address outside the picture before it sees that nothing is to be drawn (`gfx.h:106`). It writes nothing, but the sanitizers planned in step 5 stop there. Move the line below the test.
- "A program may run 10 s": in `tools/checks.sh` it is 60 s. Only a single run by hand has 10.
- The speed table is one race for each cell: `track_load` sets the random numbers anew. The counted check should use two line-ups.
- The change to the last lap's tune jumps back to the last mark, up to 0.19 s. It may be heard as a stumble; check 8 asks for it.
- On EASY a casual player leads from the first bend and then sees no rival: 100 % wins. That is right for a first race; the title should not hide NORMAL.
- With two pads out, the first that comes back takes the first empty place, so P3's pad can become P2 (`slots` in `input.h`). The pause names the places; write the rule in the README.
- The package is about 37 MB, capture's 9. That costs a longer copy to the PS3 and nothing else.
- What could be left out: nothing large. MUSIC in the pause and joining on the driver screen are the only parts that a first play does not need.

## Checked and found right
- **Play.** 360 rivals' races on all tracks and levels: no rival stood still for 2 s (longest 9 steps), fell into the water, drove the wrong way or left the road; all came in within 200 s. No jam at the start. I looked at strips of whole races with 1, 2, 3 and 4 views and at all menus: no hole, no wrong sprite, no text outside its box.
- **Sanitizers.** 150,000 steps of random pads through all states but the cup's end, with drawing, sound and pads that come and go, on 6 seeds: no hang, no NaN, no write outside a buffer. Only the address in the nits.
- **Speed.** 12 more races with 4 views and other drivers: mean 11.0 to 12.8, slowest 14.5 to 17.3. The plan's table is right. The two-step rule itself is right: a race never gets slower.
- **Memory.** No file is over 6.1 MB, and 044's test holds 96 MB of heap and a file of 24 MB with 33 MB to spare. 37 MB in the heap leaves more than half of it. The tunes may be read whole: 11.2 MB, and no reading from the disk in a race.
- **The PS3 build.** The generated C is 6.2 MB, Hydra's is 5.9, and that passed the complete run. GCC took at most 0.4 GB in the 10 minutes that I watched, beside another container, so 4 GB are enough. It did not finish while I watched, so its last part is not measured.
- **Licence.** MIT, one `LICENSE`, no other notice in the code. The notice in the repo and in the package's `CREDITS.txt` is right. No name, text or drawing of another game. Boxes, a hunting bird, coloured drift sparks and the start boost are the genre's.
- **The five melodies, read and not heard.** Broken chords and steps over simple chord rows. I know none of them. That is no proof; check 2 stays.
- **Pads.** A fifth pad does nothing, two STARTs at once give one pause (read in the code, not run with real pads).
- **Lanes.** The three are right.

## Before code, and after the owner's play
- **Before:** M1 to M4, and m2, m3, m4, m6, which are a few lines each and shape the first impression.
- **Can wait:** the steering help (m1) if the owner has no trouble on EASY, m7 and m8 if two people play together first, and everything in the plan's last section.

## Open, not run
- RPCS3, a PS3, a TV, the sound by ear, the time from the disc, and real people. My players are models.
- The rules natively on a big-endian CPU, and the whole time and memory of the PS3 compile.
- The parts that the prototype lacks (step 3's list): I could only review their description.
