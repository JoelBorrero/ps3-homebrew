---
verdict: PLAN_CHANGES
round: 1
---
# 053: plan review

The game runs in RPCS3 and draws the same pictures as on x86-64. The drawing, the speed and the assets hold. Three things must change before the code: a pad that joins during play gets no control, the rule for
quiet pads takes the place of people who are there, and the scripted match cannot hold what criterion 4 asks. 0 blockers, 3 majors, 9 minors, 6 nits.

"Measured" is the planner's prototype, copied, built with devkitA64, translated and run on x86-64 in the lanes container, unless it says something else. Milliseconds are 040's high
estimate from counted runs, not times of a PS3.

## Checked and found right
- **Two canvases.** I built the prototype a second time so that it draws sky and scenery whole for every picture. All 9,700 pictures of six scripts are the same as with the quarters: play on four stages, stage
  changes, pauses, CONTROLS. So old and new sky never tear.
- **Speed in play.** Four pads that mash buttons for 1,350 pictures on each of the seven stages: mean 3.2 to 4.2 ms, slowest 4.5 ms (Factory). With computer players the planner's own counts give 6.3 ms at most, when they
  plan their first way. The limit of 8.0 ms has a margin there (see m1 for the other pictures).
- **The whole game in RPCS3**, which nobody had tried. I built the prototype as a program of `apps/sdlrender` in my scratch folder and played 900 pictures: three pads join, two stage changes, play on the Desert stage, pause and resume. All 8 checked pictures have the same hash as on x86-64, and
  all 900 came through the picture hook. So files, big-endian sheets, targets and memory work there. Sound came out too, but I did not compare its hash.
- **Assets on another machine.** Python 3.9.6 and 3.11.9 on the Mac give the same sprites, sounds, levels and three headers, byte for byte, as Python in the container. Beside six other jobs on 3 processors sprites took 15 and 19 s, sounds 16 s, one pass of the translator 15 to 19 s. So `generate.sh` stays well under 120 s.
- **The pictures that come in.** A trace of `build_sprites.py` opens exactly 17 Rocky Roads and 2 Dino pictures. None of the 19 holds text, a name or a path. All sheets have only alpha 0 and 255.
- **Private words, addresses.** The word list finds nothing in upstream's tree. The home addresses are only in the Makefile that stays out.
- **`arena.ldtk`** holds no picture. It names `../tilesets/arena.png` and has tile numbers for it, no pixels. The replays are button lists. The sounds are made by formulas and a fixed seed.
- **Four pads.** They join in the order of their first press, whatever their port. Places 1 and 3 are red, 2 and 4 blue. A fifth pad is ignored. Every joined pad works every menu and can pause and resume.
- **Holding a direction** counts as playing. The plan should say so.
- **Delay.** A picture shows the buttons of two display frames before (about 33 to 50 ms, read in `video_flip`), as in Starfall. Sounds come up to 75 ms after that, the runtime's buffer. Nothing in this plan adds to it.

## Majors

### M1. A pad that joins during play is shown out of its own place
Decision 8 and "Edge cases". The plan speaks of joining "in play", but not of the place it gets. In the prototype (`port/main.c`, `join` and the loop over `cpu_mask`) a new pad takes the first place without a pad, also one that
the match menu gave to the computer. `g.cpus` stays, so `cpu_play` overwrites the pad's buttons.
Failing scenario, measured: one pad starts 1 against 1. At picture 400 a second pad presses Cross. It holds place 2 (`pads 0 1`), and the computer goes on playing it (`cpus 1, mask 2`). The second player can do nothing until the match ends.
The dead pad also counts as a pad: when the first player then puts their pad down, their place goes to the computer instead of a pause.
**Change:** a table in the plan: title, match menu, countdown, play, pause, winner screen; for each, what a new pad, a known pad and a pulled-out pad do. Take: a place with a pad is never the computer's, so the mask leaves out every place
that has a pad. A criterion and a script line: pad 2 joins in play and its character moves. A planted fault: the mask without that rule.

### M2. The quiet pad: teach the runtime to see a pulled-out pad instead
Decision 8. Failing scenarios, measured, except the lost first press, which I read in `join`:
- A player guards the flags for 20 s without a press. The computer walks off with their character. The press that takes it back does nothing else, so the first jump is lost.
- The same player pushes the stick. Nothing happens for as long as they push: only a button gives the place back.
- A pad is pulled out in the match menu or in play. Its character stands still for 20 s before the computer takes it. With one pad the game runs on for 20 s before it pauses.

The runtime already knows the answer: `rt_sdl_host_pad` returns whether a pad is plugged in (`guest.h:419`), and `apps/sdlrender/source/main.c:202` fills it from the PS3. Only `SDL_GameControllerGetAttached` throws it away and always says 1
(`sdl.c:1582`). Cost, estimated: about 10 lines in `sdl.c` (keep the flag per pad when it is read, return it from the two `GetAttached` calls), two lines in `docs/translator.md`, one more check in `sdlinput`, whose expected files change.
SDL's real driver always says 1, so it is a deviation to write down, like the rule that an unplugged pad reads as released.
**I would take this one**, and drop the quiet rule. A pulled-out pad pauses the game at once, as upstream's own PC version does; the pause says which player. On RESUME the computer plays that place, and any press of the pad takes it back. A PS3 pad that
switches itself off is reported in the same way. A player who walks away can be replaced in the match menu. It is less code in the port, and the script gets 2,400 pictures shorter (M3).
`git diff` of `translator/` is then no longer empty: criterion 1 should name the two functions. If the planner keeps the quiet rule, it needs 60 s or more, the stick must give the place back, and the taking press must act.

### M3. The scripted match cannot hold what criterion 4 asks
"Lanes and checks" says about 900 pictures. Criterion 4 wants a quiet pad taken over (1,200 pictures), the pause when the only pad is quiet (1,200 more) and a won match. Upstream's `match.rpl`, in which player 1 wins three rounds with nobody against them, has
6,190 steps. So the script needs 6,000 to 8,000 pictures.
Failing scenario: 6,200 pictures in RPCS3 are about 2 minutes, after 1 minute or more of start-up (table below). The lane's command in the plan stops at 60 s. The whole run allows 300 s, but then holds a processor for over 3 minutes at each run. The implementer
will drop the won match or a quiet pad, and the won match is a part that nobody has seen drawn.
**Change:** two scripts. The short one, about 900 pictures, runs on x86-64 and in RPCS3: title, joining, stage change, play, pause, CONTROLS, CREDITS, a pad pulled out and back. The long one runs on x86-64 only, as `xlat_starfall_boss` does: a match to the winner screen
and back to the match menu. x86-64 drew 3,600 pictures in 5.1 s, so 7,000 take about 10 s, which is the lane's limit when it runs alone (60 s in the whole run). Hash few pictures, or let the computer players win a shorter way.

## Minors
- **m1. "No play picture over 8.0 ms" fails as written.** Every picture that draws the whole canvas again costs more, measured: pause and resume 13.5 to 14.5 ms, a won round 14.0, the first picture of a match 9.5 to 11.5. They fit into 16.7 ms with about 1 ms for the copy, but not
  under 8.0. Change: two limits, 8.0 ms for play and 15.5 ms for those named pictures, and put them in the table of decision 7. Or draw the dark canvas over two pictures.
- **m2. Stage change.** The table leaves out the files: 1.1 to 1.2 MB each time, read whole from the disk. At 20 MB/s (a guess) that is about 60 ms more, so four to six late pictures, not one or two. The sound buffer holds 75 ms, so the menu's click can break up.
  Change: every sheet except the tiles has only pairs of equal columns (measured, 0 unequal pairs), and the port drops every second column when loading. Let `generate.sh` write the sheets 320 wide. That halves the files, the reading and the loop, and changes no pixel.
- **m3. The computer's routes can be wrong without any test seeing it.** Two ways. (a) `navbuild` keeps a `.nav` that is newer than itself and fits the level's cells (`tools/navbuild.c`, "keep"). If the check copies `levels/` and runs it there, it compares the
  committed files with themselves. (b) If the game cannot read a `.nav`, the prototype builds the routes itself, with the same result and the same hashes, but the picture stands still for seconds on a PS3. Change: build into an empty folder; and in the test build, print or fail when `cpu_set_level` returns false.
- **m4. Player 4 is hard to see on the two night stages.** Calculated contrast of the dark blue body with our own night colours on Lava and Factory: 1.5 to 2.2; player 1 has 2.4 to 3.6, player 3 over 6. In the pictures it is a dark spot on dark violet. The night colours are this port's, so they are free to choose.
  Change: a lighter night, or `tone(p2, 1.1, 0.8)` for player 4, and name it in owner check 3.
- **m5. Nobody is told who they are.** Neither the match menu nor the countdown shows which pad has which character, or that a pad has joined. With four people the first seconds go into finding out. Two people also cannot play together against the computer: pads 1 and 2 are always on different teams.
  Change: "P1" to "P4" over the characters until GO!, which is a few lines in the patched `scene.c`. Playing together can wait for the next ticket; say it in "Next ticket".
- **m6. "CC BY 4.0, recoloured".** The place is good, the words are too few. The licence asks for the maker, a link to the work, the licence with its link, and that it was changed. The tools do more than recolour: they put frames in another order, lean one and draw speed lines on it, and stretch them.
  Change: "changed" in the game, and in `CREDITS.txt` both links and one line that lists the changes, for `mort` and `doux`.
- **m7. The licences of both art packs rest on upstream's word only.** Neither Rocky Roads' archive (110 files) nor the Dino archive (14 files) holds a licence text. The font had the same source, and there the credits were wrong. I had no network. Change: before step 1 the coordinator reads both itch.io pages and writes the date and the
  words into `UPSTREAM.md`.
- **m8. Splitting the replays does not make them shorter.** The plan expects 30 s for each half. I ran the planner's program with all 33 again: 53 s until the first line, 4 s for the 62,594 steps, 57 s together. The 53 s are RPCS3 compiling the program (in a second run its log shows modules compiled until 46 s and the first result at 49 s), and each half would need them again.
  So two tests cost twice the time and stay just as near to 60 s. The whole run allows 300 s (`tools/checks.sh:309`), so 60 s matter only for the command in the plan. Change: one test with all 33 replays, and `PS3_TIMEOUT=300` in the plan's command. The scripted match needs it too: 74 s, and once 104 s.
  Building costs more than running: `starfall_frames` took 511 s in 048's whole run, the PS3 build of this game took me 7 min 42 s beside other containers. Three builds instead of four save the most.
- **m9. Two faults are missing from the list.** The mask of M1, and `CREDITS.txt` or a sheet missing from the package. The planted "level number in the wrong byte order" is caught by x86-64 already only if the port reads it itself; say in which file it is planted.

## Nits
- `ports/capture/PIL/` makes a `__pycache__` in the repo when somebody runs a tool there without `PYTHONDONTWRITEBYTECODE=1`. `.gitignore` does not know it. Set the variable in `generate.sh`, or copy the folder to the build folder first.
- The stand-in was compared with itself on two machines, not with real Pillow. Neither machine has Pillow, so I could not either. It matters little: the pictures are ours to define, and I looked at them. Say so in the README. It must stop on what it does not know (it does for a PNG's kind).
- `platform/common/font_glyphs.h` upstream has the widths of the Roundabout font. The build must write it again from our font before it compiles, or small text is spaced wrongly.
- After a match the pads close up in the match menu. If place 1 is empty then, player 2 becomes player 1 and changes from blue to red. With M2 this is rare.
- Neither `docs/plan.md` nor the backlog names 053. The coordinator adds it at close.
- "Half-pixel steps are lost" is harmless: a carried flag and its carrier are always rounded the same way (read: both offsets are odd, facing left and right). Only the attack slash can sit one pixel off.

## Size of the plan
It is one ticket. I would take out the second replay test (m8) and the quiet rule (M2). CREDITS in the game should stay, because of the licence. Everything else is what makes it a game.

## Measured in RPCS3
Headless, in a container with 3 processors, beside two other agents' containers (load 7 to 9).

| Program | First line after | Ends after |
|---|---|---|
| The game, 900 pictures, limit 60 s | never | stopped at 60 s |
| The game again, limit 280 s | about 86 s | 104 s |
| The game, third run | 59 s | 74 s |
| The planner's 33 replays | 53 s | 57 s |

## Still open
- The time on an idle machine, and inside a whole run: the machine was busy all the time.
- The licences on the two itch.io pages (m7), and the stand-in against real Pillow.
- Everything on a real PS3: the time of a picture, reading files from the disk (my 20 MB/s is a guess), the sound during a stage change, a pad that is pulled out or switches itself off.
- The won match drawn, CREDITS, the pad drawing and the PS3's button names. The prototype has none of them.
- Fun, the strength of the computer players, and whether player 4 can be seen from the sofa: the owner's play.
