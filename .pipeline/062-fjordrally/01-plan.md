---
status: approved
ticket: 062
base_sha: fb9c35be57718f8da9795bc58b9d72c9f5639b15
lanes: host, switch-host, switch-ps3-emulator
round: 1
---
# 062: Fjordrally

(M) is measured in a prototype outside the repo, (E) is an estimate. The prototype was translated, counted and played by scripts. A script of 620 pictures (menus, a race of two, the
pause) gave the same 23 picture hashes and the same sound hash in RPCS3 as on the Mac (M). No lane of the repo ran, nothing ran on a PS3, and nobody has heard the sound. The review's findings (`00-plan-review.md`) are in this text, marked with their numbers.

## Goal
Fjordrally, an open-source kart racer in C and SDL2, runs translated on the PS3: 1 to 4 players in split screen against computer karts, 8 animal drivers, 4 tracks, 9 items,
drifting, turbo, cup, single race and time trial, in English. This ticket gives the whole game.

## Non-goals
- An icon, rumble, another language, more tracks or tunes, new items, online play.
- Changes in `translator/` or `engine/`. None was needed (M): `unsupported: 0`, and every call that is left has a wrapper.
- The RSX drawing the floor or the sprites.

## Decisions
1. **One ticket.** The prototype already has every screen and all three modes, so half of it would not be ready sooner. What comes after depends on the owner's play (last section).

2. **What comes in**, from upstream's commit `72d21c579df1d9df746b86e7bfed45ea7558c847`: `main.c`, `gfx.h`, `track.h`, `sprites.h`, `audio.h` and `LICENSE` (MIT), unchanged.
   Out: `input.h` (keyboard, RetroPie's files: written anew), the readme and its pictures, the web version, the install script.
   - The licence line names upstream's account and stays as it is. The MIT text goes into `CREDITS.txt`, in the package too. Title and content id: "Fjordrally", `HFJR00062`,
     `UP0001-HFJR00062_00-0000000000000000`, program `fjordrally`.
   - **Read for borrowed things:** no name, text, drawing or file of another game. Drivers, items (coffee, herring, gull, sweater, waffle, north wind) and tracks are upstream's own.
     Boxes with items, a homing gull and blue and orange drift sparks are common to the genre and stay. Upstream says that the tunes are its own. The five melodies are short tables in
     `audio.h`; I recognise none, but I read them and did not hear them. So the owner listens (check 2). Nothing is changed for this reason.

3. **What the port changes.** `ports/fjordrally/fjordrally.patch` takes parts out of upstream's files and calls ours. Our parts are files of their own, because upstream's lines are up to
   300 characters long and a patch of them cannot be read: `input.h`, `draw.h` (sky, floor, things, the race's signs), `mixer.h`, `files.h`, `tune.h`, `screens.h` (menus, pause, results, the
   main loop). So in `main.c` the patch only takes parts away and changes rules. The rules it changes are a list in the README, and the review reads it against that list (m10).

4. **Speed.** Whole races of 6,000 pictures with 8 karts, items and sound; the computer drives the people's karts too. Milliseconds of a picture by 040's method at its high end (M, counted;
   the time is E). The copy to the RSX is not in it, about 1 ms.

   | Views | Upstream, mean / slowest | Prototype, mean over a race, by track | Slowest, by track |
   |---|---|---|---|
   | 1 | 44 / 65 | 9.0, 8.5, 8.1, 8.9 | 11.9, 10.8, 11.7, 11.9 |
   | 2 | not measured | 9.7, 9.5, 9.1, 9.7 | 13.0, 12.7, 12.2, 13.0 |
   | 3 | not measured | 10.3, 10.1, 9.6, 10.4 | 13.9, 12.8, 12.7, 14.3 |
   | 4 | 52 / 73 | 11.9, 11.8, 11.0, 12.1 | 17.3, 16.7, 14.7, 16.9 (99 % under 13.7 to 16.0) |

   Upstream's numbers are 300 pictures on one track. The low end is about a third. The menus take at most 11 ms, a pause 2.5 ms; choosing another track takes one picture of 32 ms.
   - **What a player gets:** 60 pictures a second with 1 to 3 views. With 4 views 60 too, but in a crowd a few pictures may come late. The rules make 60 steps
     a second by the clock, so the race never gets slower: such a picture makes two steps.
   - What took the most, and what the prototype does about it:

   | Part, 1 view | Upstream | Prototype | How |
   |---|---|---|---|
   | Floor and sky | 11.5 ms with the things' own work | 3.7 | the part of a row that is on the map is worked out once, not tested at each pixel; the fog's 226 palettes are made when a track is loaded; sky rows are copied |
   | Sprites | 9.4 | 2.4 | each row knows where its first and last pixel are, and whether it has a hole |
   | Sound | about 9.6 | 0.6 | tunes are files; effects and motors at 22,050 Hz, 16 samples at a time, in whole numbers; no `tanhf` |
   | Dispatches | 6 | 0.4 | `draw_world` was longer than a chunk of the translator (4 KB), and its inner loop crossed the border at each pixel |

   - **No hot function may be longer than 4 KB**: the README says so.
   - **The picture differs from upstream's in four things:** the sky does not widen with the turbo's zoom, its columns are picked at a slightly other place, small views have 13 speed lines
     instead of 26, and "GO!" stands lower in small views, where it covered the item.
   - **With 4 views (M4):** the things are sorted by a merge sort on whole numbers instead of `qsort`, and an empty item box is not drawn. The review measured 15.7 to 16.2 ms for the slowest
     picture and 14.8 to 15.3 for 99 %, and 2 to 8 late pictures of 2,800 instead of 22 to 58.
   - Colours are stored as R, G, B, A (`generate.sh` swaps the constants with one `sed`; all of upstream's colour arithmetic is the same for red and blue). So nothing is converted.
   - **Reserve, not used:** the floor reads a map of 4 MB, partly across its rows. A model of the PS3's caches gives 0.9 to 1.4 ms of waiting on average and 3.1 ms at most (E); stored in
     tiles of 16x8 it is 0.4 to 0.9 and 1.1. The high end's 4 cycles an instruction should cover it. If the owner's time lines say otherwise, tiles come first.

5. **The start.** On a PS3 upstream's own would take 51 s for the sprites and 24 s for every track (M, counted; high end; the low end is a third). So the build makes them, with upstream's
   code, and the game reads files:

   | File | Size | |
   |---|---|---|
   | `sprites.bin` | 6.0 MB | 151 pictures and their rows' ends |
   | `track0.bin` to `track3.bin` | 5.1 MB each | map, sky, centre line, trees, boxes, small map |
   | `song0.adp` to `song4.adp`, `song1f.adp` to `song4f.adp` | 1.0 to 1.6 MB each, 11.2 MB | stereo, 22,050 Hz, 4 bits a sample; `f` is the last lap's, 1.1 times as fast at the same pitch |

   - 37 MB in all, made in 3 s. All are read at the start: 0.15 s of work (M, counted) and the disk, together 2 to 4 s (E). Upstream's picture with the red bar is shown meanwhile.
   - No file is over 6.1 MB (docs/translator.md, "Memory on the PS3 (044)": up to 24 MB is safe). The heap has 96 MB.
   - With the maths of decision 11 (M3) the files are the same bytes on the Mac and in the lanes container. `romfs.sha256` has their sums.

6. **What a player sees**

   | Screen | Buttons |
   |---|---|
   | Title, over a race of the computer's | up, down: the row; left, right: change it; Cross or START: go on. RACE: SINGLE RACE, CUP, TIME TRIAL. PLAYERS. RIVALS. MUSIC. HOW TO PLAY. QUIT |
   | CHOOSE YOUR DRIVER | each player's frame has a colour; Cross: ready; Circle: back |
   | Track | left, right; best time and lap; Cross: race; Circle: back. A cup goes through all four |
   | Race | below. 3, 2, 1, GO! Three laps, 45 to 90 s |
   | PAUSE | GO ON, START AGAIN, MUSIC, MAIN MENU. START always goes on; a line says that START and SELECT leave the game |
   | Result | Cross: go on (single race: the track again, so the next race is two presses away). No button counts for the first 60 pictures, and "CROSS: GO ON" comes then (M1) |
   | Cup's end | START: go on, after 180 pictures (M1) |

   | PS3 | In a race | As in our Kart Racer |
   |---|---|---|
   | Cross; Square | accelerate; brake, reverse | yes |
   | Left stick or D-pad | steer | yes |
   | R1 or R2 | hop, hold to drift | - |
   | Circle | use the item | - |
   | L1, L2 or Triangle | turbo, while held | - |
   | START; START and SELECT | pause; leave the game | yes |

   - **One pad is enough**, so RPCS3's keyboard is too. In menus Circle goes back; upstream had it as OK.
   - **PLAYERS follows the pads:** it is set to the number of pads that are in, and can be set lower. On the driver screen a pad that is not in yet joins as the next player with Cross.
     A pad that comes later waits for the next driver screen. When all are ready and a pad is in that has not joined, the screen stays 2 s more and shows "P2: CROSS TO JOIN" (m7).
   - **A pad that is pulled out** in a race pauses it, and the pause says "P2: CONTROLLER OFF". After GO ON the computer drives that kart until a pad is in that place again,
     at the level's speed as a rival. A race in which it did so stores neither best time nor best lap for that kart (M2).
   - **A race cannot hang:** with two or more players it ends 60 s after the first of them has finished. One player alone has all the time.
   - Pads count in the order of their numbers. A fifth pad does nothing. With two pads out, the first that comes back takes the first empty place; the README says so.
   - **Who is who (m8):** P1 to P4 in their colours beside the lap, over the karts and in the result.
   - **The start (m2):** holding Cross all through the countdown does not spin the kart on EASY. HOW TO PLAY says "CROSS AT 1: A FAST START".
   - **Items (m3, m4):** HOW TO PLAY says under each picture what it does. With one view "CIRCLE: USE" stands under the box until the first item was used. An empty box is not drawn; in small
     views it is in the upper right corner.

7. **English.** Every text is in "All texts" below. Drivers' and tracks' names stay; what they are is said in English. The font keeps Æ, Ø and Å. The screens were looked at (M).

8. **The picture** is 400x240 inside, 3 times larger in the middle of 1280x720 (1200x720), with a black bar of 40 at each side, scaled by the RSX (042). The smallest letters are 21 lines
   high on the TV and have a dark edge, as Hydra Harmonics' 24. With four views the place, the item and GO! are 63 lines or more.

9. **The rivals.** Upstream has three levels, with the middle one preset, and its easiest is too hard. Models of a player against 7 rivals, 40 races on each of the four tracks, in percent of
   races won / first or second (M, natively; upstream's row: 14 races a track):

   | Level: speed, waits, chases | Slow | Average | Good |
   |---|---|---|---|
   | Upstream's easiest: 0.86, 0.05, 0.045 | 0 / 0 | 5 / 33 | 96 / 98 |
   | **EASY**, preset: 0.70, 0.40, 0 | 66 / 88 | 100 / 100 | 100 / 100 |
   | **NORMAL**: 0.80, 0.30, 0 | 1 / 12 | 56 / 76 | 100 / 100 |
   | **HARD**, upstream's hardest: 1.0, 0.05, 0.045 | 0 / 0 | 0 / 0 | 22 / 49 |

   - *Speed* is a rival's top speed against a player's, *waits* how much slower it gets up to 100 places of the centre line ahead of the best person, *chases* how much faster far behind.
     It is one table of three lines. On the first track the slow model is first or second in all 40 races.
   - Slow: reacts after 0.18 s, steers with the D-pad only, wanders 34 units, no turbo, no drift, forgets its item for 1.5 s, starts late. Average: 0.15 s, turbo, a good start. Good: 0.12 s
     and drifts. They are models, not people. A fourth one that reacts after 0.22 s swings from side to side, takes 100 to 190 s and is last everywhere: a person who brakes does better.

10. **What is kept.** One text file, `fjordrally.txt`, in the folder of saved files: for each track the best time and lap in steps, then music on or off, then the level. Read with limits;
    a broken or missing one counts as empty, and so does a race under 20 s or a lap under 5 s (m6). Written after a race and when a choice changes. When it cannot be written, the game goes on,
    and the old file stays whole: the runtime saves at `fclose`, a new file beside the old one (041).

11. **The same race everywhere.** The step is fixed, 60 a second. Random numbers are upstream's own generator. Upstream sets it when a track is loaded, so a track's first race always had
    the same luck; the port mixes the clock in at each start (the lanes' clock is virtual). Floats are single, with `-ffp-contract=off` and without upstream's `-ffast-math`.
    The host's test and `make-files.c` get `sinf`, `cosf`, `atan2f`, `hypotf`, `powf` and `expf` from one small header, worked out in double and rounded once (M3), so neither depends on the
    machine's C library. The translated program keeps the functions of 040 and 051. The rules are compared on a big-endian CPU before the expected file is fixed.
    A picture that comes between 0.75 and 1.25 refreshes after the last one is one step, so 59.94 Hz does not stutter; at most 4 steps a picture.

## Acceptance criteria (testable)
- [ ] `recomp.py --stats` reports `unsupported: 0`. No file in `translator/` or `engine/` changed.
- [ ] `third_party/fjordrally/` holds upstream's six files byte for byte, and `UPSTREAM.md`. No file marked "out" is there.
- [ ] Two builds give the files of `romfs.sha256`. The package has them, and `CREDITS.txt` with the MIT text.
- [ ] The short script gives the same picture and sound hashes on x86-64 and in RPCS3, and every picture comes through the picture hook.
- [ ] Whole races without pictures give the same places, times and state on x86-64 and on a big-endian CPU: the translated rules, all four tracks.
- [ ] A cup goes from the title through four races to its end and back to the title. A time trial saves a record that the next start shows.
- [ ] Speed, on all four tracks, a whole race each with two line-ups: slowest picture 13.0, 14.0 and 15.0 ms with 1, 2 and 3 views (m9); with 4 views 16.5 ms, and 99 % of the pictures under
      15.7 ms (M4). Menus 12 ms, but for the picture that changes the track.
- [ ] A result stays while somebody taps Cross: 60 pictures, the cup's end 180, and the cup's end does not take Cross (M1).
- [ ] A kart whose pad is out does not win more than a rival does, and its race stores no record (M2).
- [ ] The time from the first picture to the title is at most 0.3 s of counted work.
- [ ] Decision 9's levels: slow is first or second in at least 75 % of all races on EASY and 95 % on the first track; slow 0 to 15 % and average 40 to 70 %
      win on NORMAL; good wins 10 to 50 % on HARD (m5).
- [ ] A pad pulled out pauses and is named; the computer drives; the pad comes back. A race of two in which one stands still ends.
- [ ] MUSIC OFF and the level are kept after a new start. A cut or senseless `fjordrally.txt` gives an empty record and no crash.
- [ ] A missing or cut file ends the game with `fjordrally: ...` on the TTY.
- [ ] No Norwegian text is left but names, and every text stays inside its box.

## Files in scope
- `third_party/fjordrally/` - the six files, `UPSTREAM.md`
- `ports/fjordrally/` - `fjordrally.patch`, `input.h`, `draw.h`, `mixer.h`, `files.h`, `tune.h`, `screens.h`, `source.sh` (puts the patched source together), `make-files.c` and `make-files.sh`
  (upstream's ray tracer, tracks and tunes, written out), `host/` (a small `SDL.h` and `maths.h`), `Makefile`, `README.md`, `CREDITS.txt`, `romfs.sha256`
- `apps/fjordrally/Makefile`; `apps/sdlrender/Makefile`, `apps/sdlrender/source/main.c` - the new program; `.gitignore`
- `tests/host/fjordrally_rules/` and its expected file - the rules natively: the levels, records, pads, the end of a race
- `tests/switch-host/xlat_fjordrally/` (`generate.sh`, `main.c`, `script.h`) and its expected file
- `tests/switch-ps3-emulator/fjordrally_frames/Makefile` and its expected file, equal to the one above
- `docs/fjordrally.md` (new), `docs/sdlrender.md`, `docs/third-party.md`
- 061 also changes `apps/sdlrender/Makefile`: only lists there overlap. Who merges second keeps both.

## Steps
1. Vendor the six files, write `UPSTREAM.md` and the third-party row. Run the private word check.
2. Write `make-files.c` and `tune.h`, then `romfs.sha256`. Numbers are written byte by byte, little-endian.
3. Write `draw.h`, `mixer.h`, `input.h`, `files.h` and the patch: files instead of making, English texts, the levels, the pause, records, joining, the end of a race. The prototype
   (`p5/` in the planner's scratch folder) has most of it. It lacks: joining on the driver screen, the named pause, the computer for a pulled-out pad, MUSIC in the pause, the kept choices,
   the end after 60 s, the checks of file sizes, the clock in the random numbers.
4. Add the program to `apps/sdlrender`, then `generate.sh` and the script. Look at each checkpoint's picture before its hash is fixed.
5. Write the rules test and its models, then `checks.sh` with `PACKAGES=('fjordrally:HFJR00062:Fjordrally')`. In `ticket_after`, side by side: the counted races, a cup, the rules on `qemu-ppc64`,
   the rules with the sanitizers, the missing and cut files, the package's files.
6. Plant the faults below, see each one caught, and take it out. Then write the docs.

The script, 620 pictures: title, both players choose, the second track, countdown, a race of two with steering, drift, turbo and items, a pad out, the pause, MUSIC, main menu.

Faults to plant: red and blue swapped; a mirrored sprite one pixel off; the floor's row ends one pixel off at the map's edge; the last lap's tune at the wrong place; a motor that goes on in
the pause; two levels swapped; a result that takes Cross at once; a kart without its pad at full speed; its record stored; a lap counted when driving back over the line; a record saved in a race of the computer's; the pad's place not freed; a map's number read in the wrong byte order.

## Edge cases
- Byte order: the game's files are little-endian, as the translated program is. The rules test reads the numbers through a function, because it also runs on a big-endian CPU.
- The camera outside the map (its floor is one colour); a sprite larger than the view; 640 things at once.
- Two finish in the same step; a finish in reverse; the pause in the countdown and after the finish; START from two pads at once; all pads out.
- PLAYERS larger than the pads that are left; the first pad out on the title; TIME TRIAL with four pads: one player.
- No sound device; MUSIC OFF at the change to the last lap.

## Lanes and checks
- host: `bash tools/host-lane.sh`: 0 failed.
- switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh`: 0 failed. A program may run 10 s; the script needs about 3 (E).
- switch-ps3-emulator: `PS3_TIMEOUT=300 PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh`: 0 failed. One new test. In RPCS3 the script took 1 min 39 s, and the PS3 build before it
  6 min 36 s, nearly all of it for the one generated C file (M, once, with other containers on the machine). The package compiles that file again, so it is alone in `PACKAGES`, as a job of
  its own that starts first.
- big-endian and ps3-emulator are not needed: no file that their tests compile changes. If `translator/` or `engine/` changes, they come back.
- Whole run: `PRIVATE_WORDS=<word list> bash tools/lanes-container.sh --whole 'bash tools/checks.sh 062-fjordrally'` ends with `ALL CHECKS PASSED`.

## Checks for the owner
In RPCS3 with the keyboard, then on the PS3.
1. Start it, choose a driver, race on the first track on EASY. Did you come first or second? Is NORMAL worth a try, or are both too hard or too easy?
2. The five tunes: title, and one for each track. Are they pleasant? Does one remind you of a tune you know? Are the motors and effects clear over them, and not too loud?
3. Does the kart feel right: steering, hop and drift with R1, turbo with L1?
4. How long is it from the start to the title, on the PS3?
5. PS3, two to four pads: joining, a whole race, one pad pulled out and back. Is it smooth with four views, also at the start of the race?
6. Can you read the place, the lap and the item from the sofa with four views?
7. A cup to its end, and a time trial. MUSIC OFF and the records are still there after a new start.
8. Any crackle or gap in the sound: when a track is chosen, in the last lap, after the PS menu?
9. Send the work-time lines from the log.

## Risks
- **Speed is an estimate.** If a PS3 waits longer for memory than the high end assumes, 4 views show it first. Then: tiles for the map, then a shorter view for small things.
- Our mixer replaces upstream's: motors and effects follow its formulas but are not its samples. Only an ear can judge that.
- The strength rests on models. Another table is three lines, and it changes the expected files.
- The patch touches most of `main.c`'s drawing. The hashes show that it draws the same everywhere, not that it is right: somebody looks at each checkpoint.

## All texts
| Place | Norwegian | English |
|---|---|---|
| Loading | VARMER OPP MOTORENE... | WARMING UP THE ENGINES... |
| Title | KJØR: CUP, ENKELTLØP, TIDSKJØRING | RACE: CUP, SINGLE RACE, TIME TRIAL |
| | SPILLERE; MOTSTAND: ROLIG, FRISK, VILL | PLAYERS; RIVALS: EASY, NORMAL, HARD |
| | MUSIKK: PÅ, AV; SLIK SPILLER DU; AVSLUTT | MUSIC: ON, OFF; HOW TO PLAY; QUIT |
| | 2 KONTROLLERE TILKOBLET; TASTATUR: ... | 2 CONTROLLERS; NO CONTROLLER |
| Drivers | VELG SJÅFØR; ELGAR ER EN ELG | CHOOSE YOUR DRIVER; ELGAR THE MOOSE |
| | LUNDE, REV, BJØRN, SEL, ULV, TROLL, UGLE | PUFFIN, FOX, BEAR, SEAL, WOLF, TROLL, OWL |
| | TOPPFART, AKSELERASJON, STYRING | TOP SPEED, ACCELERATION, HANDLING |
| | LUNA, RIKKE, BJØRG, SELMA, ULRIK, TROND, UGLA | the same |
| Tracks | FJORDRUNDEN: GRØNNE LIER OG KALDT VANN | FJORDRUNDEN: GREEN HILLS AND COLD WATER |
| | HØYFJELLET: SNØ, IS OG SLEPNE SVINGER | HØYFJELLET: SNOW, ICE AND SLIPPERY BENDS |
| | BRYGGEKANTEN: SMALE PLANKER OVER SJØEN | BRYGGEKANTEN: NARROW PLANKS OVER THE SEA |
| | NORDLYSET: NATTKJØRING UNDER HIMMELLYS | NORDLYSET: NIGHT RACING UNDER NORTHERN LIGHTS |
| | BESTE TID, BESTE RUNDE, VELG BANE | BEST TIME, BEST LAP, CHOOSE A TRACK |
| Race | RUNDE 1/3, BESTE, 1. | LAP 1/3, BEST, 1ST |
| | KJØR!, NY RUNDE, SISTE RUNDE!, FEIL VEI! | GO!, NEXT LAP, FINAL LAP!, WRONG WAY! |
| | TURBO, TURBO KLAR!, I MÅL!, 1. PLASS | TURBO, TURBO READY!, FINISH!, 1ST PLACE |
| Pause | FORTSETT, START PÅ NYTT, HOVEDMENY | GO ON, START AGAIN, MAIN MENU; new: MUSIC: ON, P2: CONTROLLER OFF |
| Result | CUPEN ER AVGJORT!, REKORD, NY BANEREKORD! | THE CUP IS DECIDED!, RECORD, NEW TRACK RECORD! |
| | TRYKK GASS FOR Å FORTSETTE | CROSS: GO ON |
| Items | KAFFE, SNØBALL, SILD, MÅKE, ULLGENSER | COFFEE, SNOWBALL, HERRING, GULL, SWEATER |
| | VAFFEL, 3 SNØBALL, NORDAVIND, SKI | WAFFLE, 3 SNOWBALLS, NORTH WIND, SKIS |
| How to play | GASS; BREMS / RYGG; BRUK GJENSTAND | ACCELERATE; BRAKE, REVERSE; USE YOUR ITEM |
| | HOPP OG SLADD; TURBO - HOLD INNE; AVSLUTT SPILLET | HOP, HOLD TO DRIFT; TURBO, HOLD; LEAVE THE GAME |
| | SLADD TIL BLÅ ELLER ORANSJE GNISTER, OG SLIPP. | DRIFT UNTIL THE SPARKS TURN BLUE OR ORANGE, LET GO. |
| | SLADD OG MULTER FYLLER TURBOEN. | DRIFTING AND CLOUDBERRIES FILL THE TURBO. |
| | VAFFEL FYLLER TURBOEN - SKI TÅLER GRESS OG IS | A WAFFLE FILLS THE TURBO. SKIS LIKE GRASS AND ICE. |

## Next ticket: Fjordrally, after the owner's play
**First, if the owner finds EASY too hard (m1): steering help.** On EASY only, a part of the direction to the road's middle is added to a person's steering, about three lines. The review measured
it on the first track: with 0.35 of it a modelled child (reacts after 0.30 s, swings from side to side) is first or second in 57 % of the races instead of 2 %, and last in 2 % instead of 60 %;
the plan's fourth model is first or second in 95 % instead of 27 %. With 0.15 it does little.

What the play asks for first: another table of rivals, volumes, more speed with four views. Then an icon, the items' effect in a few words when one is picked up first, a choice of three or five
laps, and records with the driver who drove them.
