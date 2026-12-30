# Capture the Flag

Written by ticket 053, with the music by 056 and the computer's levels by 059. Capture the Flag, an open-source game in C for the Nintendo
64 and PCs (MIT, `third_party/capture/` at commit `98aa8a6`), runs on the PS3 as "Capture the Flag" (`HCTF00053`): 1 to 4 players on one
screen, red against blue, seven stages. The computer plays every place without a controller.

It is built for the Switch with devkitA64 and devkitPro's SDL2, translated to C by `translator/recomp.py`, and run by
`apps/sdlrender`'s program ([sdlrender.md](sdlrender.md)), which `apps/capture/Makefile` includes. The rules, the computer players and
the layout of the screens are upstream's. `ports/capture/main.c` is ours: files, pictures, controllers, sound and music with SDL2.

## How to play

Carry the other team's three flags, one at a time, up to the three marks on your side. That wins a round; three rounds win the match.
Carrying a flag you cannot dash or attack.

| PS3 | In play | In menus |
|---|---|---|
| D-pad or left stick | move | choose and change |
| Cross | jump; again in the air, or off a wall | go on |
| Square | attack; with up or down it aims | - |
| Circle | dash | back |
| R1 | dash | - |
| START | pause | start, go on |
| SELECT | - | on the title: quits |

- **Who plays.** A controller gets a place with its first press. In a match it takes a place over from the computer, and that press already
  counts. The match menu's TEAMS row shows who is red and who is blue; left and right swap two places, so two people can play against each
  other or together against the computer. "P1" is the first controller, the number of its light, wherever its player stands; "CPU" is the
  computer. With four people TEAMS has two settings, P1 P3 against P2 P4 and P1 P2 against P3 P4; for P1 and P4 against P2 and P3 they join
  in another order. The names stand over the heads until GO is gone.
- **A controller that is pulled out** or switched off pauses the game, and the pause names the player. After RESUME the computer plays
  that place until the controller is back and a button is pressed. Another controller without a place can take it over too.
- **CPU**, the match menu's last row, says how well the computer plays: EASY, NORMAL or HARD (below). It is for all computer players, on
  both sides. The row stops at EASY and at HARD; the other rows go round.
- The pause menu has CONTROLS, CREDITS and MUSIC, which Cross turns off and on. The choice is kept, also when the game is left. MUSIC is
  only there, so who wants it back starts a match first.

## What differs from upstream

- `ports/capture/capture.patch` changes upstream's files, in build folders only; its header lists what and why. The rules are not
  changed: upstream's 33 recorded matches still end on upstream's hashes.
- Upstream's CPU row, how many places the computer plays, is TEAMS here. The CPU row here is new: upstream's computer has one strength,
  which is HARD.
- All ground tiles and backdrops come from one source, Rocky Roads. The two night stages, Lava and Factory, are lighter, so that player
  4's dark blue can be seen.
- Small letters come from `engine/src/font8x8.c`, and the controller on the CONTROLS screen is our own drawing.
- **The picture.** Upstream's coordinates are 640x240, where a pixel is half as wide as tall. The port draws 320x240 and copies that, 3
  times larger, to the middle 960x720 of the screen, between two black bars. The PS3's RSX does the scaling
  ([translator.md](translator.md), "The picture hook (042)"). Steps of half a pixel to the side are lost.

## How well the computer plays

| | EASY | NORMAL | HARD |
|---|---|---|---|
| Jumps that it misses on purpose, of 100 (into the goal) | 70 (70) | 40 (45) | 5 (35) |
| Longer pause before a jump, at random | up to 1 s | up to 1 s | none |
| Sees that a flag of its own was taken | after 30 to 90 s | after 10 to 30 s | at once |

- The table is `skills` in `core/bot.c`, which `ports/capture/capture.patch` adds; the pauses there are in pictures, 60 a second. Another
  strength is another number there. The tests' expected files then change.
- HARD is upstream's computer, bit for bit. It is number 0, so upstream's recorded matches play it.
- On EASY and NORMAL the computer never misses more than two jumps in a row on purpose. It does not pause longer at a moving platform, which
  would leave, or on a conveyor belt, which would carry it off.
- A flag of its own that it has not seen go still looks at home to it. It touches such a flag as anybody does.
- **The choice is kept** in `capture-level`, in the folder of saved files, as one digit: 0 is HARD, 1 NORMAL, 2 EASY. Everything else, and
  no file, is EASY. It is written when a match starts with another choice than the kept one. When it cannot be written, the game goes on.
- With four people the row changes nothing, until a controller is pulled out and the computer plays that place.

How the levels do, without a person. **p3** and **p6** are models of a player: HARD whose presses come 0 to 3, or 0 to 6, pictures late.
They know every route by heart, so they put the levels in order and do not say how often a person wins. These are rounds, the first side's
first, on six stages (Forest has Arena's routes) with 6 times 14 matches each. A match ends after three rounds or ten minutes.

| Pair | Arena | Desert | Snow | Lava | Sky | Factory | The other side wins |
|---|---|---|---|---|---|---|---|
| EASY - p3 | 15:202 | 11:169 | 60:129 | 28:140 | 0:41 | 16:179 | 87% |
| EASY - p6 | 40:84 | 29:69 | 102:70 | 59:44 | 7:7 | 116:43 | 47% |
| NORMAL - p3 | 63:43 | 57:38 | 178:44 | 116:23 | 15:3 | 149:7 | 21% |
| HARD - p3 | 252:0 | 252:0 | 252:0 | 252:0 | 183:0 | 252:0 | 0% |
| EASY - NORMAL | 9:245 | 5:225 | 28:232 | 14:237 | 0:85 | 6:251 | 95% |
| NORMAL - HARD | 0:252 | 0:250 | 0:248 | 0:252 | 0:149 | 0:252 | 100% |

EASY and NORMAL stand still with something to do for about 5% of the time, HARD for 1%. On Sky all levels score few flags.

An even match can last a quarter of an hour or more, because two equal sides take each other's flags back. Played to the end, the review's
matches of EASY against p6 took 16 to 27 minutes on average, and most on Sky were not over after an hour.

To play such matches, for example EASY against p3 and NORMAL against HARD, 14 a stage from seed 1, make an empty folder outside the repo. On
a Mac, add `LEVELS_CC=cc`:

```sh
bash tests/host/capture_levels/generate.sh --build <empty folder>
<empty folder>/matches ports/capture/levels 14 1 E3 NH
```

## How it draws

Tiles, scenery and goals do not move, so `main.c` draws them once a stage, into a layer. The sky moves every 4 pictures. Two canvases
hold sky and layer together: while one is shown, the other is made for the next step, a quarter of its rows in each picture. The title,
the menus and the pause are dimmed; for them the canvas and the sprites are drawn dark, instead of a blend over everything. Mirrored
sprites are made when a sheet is loaded.

## Music

One tune, "Napping on a cloud" by congusbongus (CC0), plays as it is in the title and the match menu, and at 122 beats a minute
instead of 81 in a match. Upstream's own tune for the match is left out ([UPSTREAM.md](../third_party/capture/UPSTREAM.md)).

| Screen | Music |
|---|---|
| Title, match menu | the menu tune; it goes on from one to the other and through a stage change |
| Countdown, play, a won round, RESTART | the match tune; it goes on |
| Pause, CONTROLS, CREDITS | the match tune goes on, at two fifths of its volume |
| The match is won | none |

- The old tune fades out in a quarter of a second, then the new one starts from its beginning. A tune that is over starts again; it ends and
  starts in silence. MUSIC ON goes on where MUSIC OFF stopped.
- The music is about 16 dB quieter than a jump. `MUSIC_GAIN` in `main.c` is its volume.
- **Made at build time.** `ports/capture/music.c` plays the tracker module with libxm on the machine that builds, and writes 22,050
  Hz, mono, 4 bits a sample (IMA ADPCM): 2.7 MB and 1.8 MB. libxm in the game would cost up to 15 ms of every picture (an estimate).
  The game reads both files whole at the start, so nothing is read in play.
- **Changing the stage** reads five files. The PS3's port holds 74 ms of sound, so `main.c` lets the runtime fill it after each file.
- **MUSIC OFF** is a file, `capture-music-off`, in the folder of saved files ([sdlrender.md](sdlrender.md), "Saved files"). It is
  there only while the music is off. When it cannot be written, the game goes on and forgets the choice.

## Files

`romfs/` next to the program (`/dev_hdd0/game/HCTF00053/USRDIR/romfs` once installed) has the sheets (`sheets/*.rgba`: "RGBA", width
and height as two big-endian 16-bit numbers, then the pixels), the levels and routes (`levels/`, big-endian), the 16 sounds
(`audio/*.wav`, little-endian), the two tunes (`music/*.adp`: `ports/capture/adpcm.h` has the form) and `CREDITS.txt`. The game
reads its numbers byte by byte or through SDL. When a file is missing, or a sheet, tune, level or route file is cut short or does
not fit, it prints `capture: ...` on the TTY and ends. A sound that is cut short after its header only plays short, without a
message.

`generate.sh` makes the sheets and the sounds at build time with upstream's Python tools, and the tunes. It stops when the tunes are not
those of `ports/capture/romfs.sha256`. The levels and routes are in the repo
([ports/capture/README.md](../ports/capture/README.md), "Making the levels again").

## Build

As Starfall ([starfall.md](starfall.md), "Build"), with `capture` for `starfall`. The build runs
`tests/switch-host/xlat_capture/generate.sh` first. One for the owner is made with `bash tools/package.sh capture`.

## Checks

- `tests/switch-host/xlat_capture_replays` (x86-64) and `tests/switch-ps3-emulator/capture_replays` (RPCS3) play upstream's 33 recorded
  matches, 62,594 steps, through the translated rules without pictures. Each must end on the hash that upstream recorded. The
  ticket's checks also ran it on a big-endian CPU under QEMU.
- `tests/switch-host/xlat_capture` (x86-64) and `tests/switch-ps3-emulator/capture_frames` (RPCS3) play the same scripted game of
  889 pictures, `xlat_capture/script.h`: title, a second and a third controller, PLAYERS and TEAMS, another stage, the countdown,
  play on NORMAL, a controller that joins in play, pause, CONTROLS, CREDITS, MUSIC OFF, a controller pulled out and back, and quitting. They
  print the hashes of 26 pictures and of the sound. Every picture must come through the picture hook, or the test fails.
- `tests/switch-host/xlat_capture_match` (x86-64 only) plays a whole match of 4,500 pictures on HARD to the winner's screen and the menu.
  Every step of the game runs, but only the 20 pictures up to each checkpoint are drawn in full, to save time. Every file comes
  slowly there, and the sound must not have a gap.
- `xlat_capture` also starts the game a second time with the first one's saved files: it must be silent, and MUSIC ON must delete the
  file. Then come pauses, RESTART and QUIT TO TITLE, with the music on. The level must be kept too: the first start saves NORMAL, the
  second finds it and saves HARD, and a third one that finds a broken file starts with EASY,
  then saves the choices of two matches.
- `tests/host/capture_levels` plays 2 matches a stage on each level, through `platform/common/cpu.c` as the game does, and compares rounds,
  flags and a hash with its expected file. HARD must play as upstream's own `bot.c` does.
- `tests/host/capture_music_test.c` checks the tunes' form: known codes, the limits, the end and the start again.

The expected files of each pair are the same, so both machines draw and play exactly the same. The ticket's checks also compare all
sheets, sounds and tunes with `ports/capture/romfs.sha256`, because the tests do not show every stage and player.

## Cost

An **estimate**: nothing here was timed on a PS3. The counts are exact, from `count/count.c` of 053's, 056's and 059's ticket folders on
x86-64; the time is by 040's method at its high end ([starfall.md](starfall.md), "Cost"): 5.64 PPU instructions for a guest
instruction, 50 for a helper, 143 for a dispatch, 14 to 57 for a pixel, and 4 clock cycles for each. The low end is a third to a half of
it. The copy to the RSX is not in it, about 1 ms. A picture has 16.7 ms.

| Stage | Play, mean | Slowest picture: a pause | Slowest picture: a won round |
|---|---|---|---|
| Arena | 3.7 ms | 10.9 ms | 10.9 ms |
| Forest | 3.7 ms | 10.9 ms | 9.8 ms |
| Desert | 4.4 ms | 11.6 ms | 10.7 ms |
| Snow | 3.7 ms | 10.8 ms | 13.7 ms |
| Lava | 3.6 ms | 10.9 ms | 13.4 ms |
| Sky | 3.8 ms | 11.6 ms | 10.9 ms |
| Factory | 4.7 ms | 11.9 ms | 14.5 ms |

The pauses are the slowest of two runs: one player with three computer players, and four players of whom three lose their controllers in the
same picture. A pause makes the dark canvas from the bright one. A won round draws the dark canvas over two or three pictures. Pictures over
8.0 ms come at these moments and at a match's start, a few in each run. The music is about 0.2 ms of every picture. Changing the stage
takes a few pictures, in the menu only: the port loads its sheets and draws the layer.

The normal build prints a line on the TTY every 600 frames, as Starfall's does ([starfall.md](starfall.md), "The time lines"):

```
capture: 600 frames, work mean <m> us, largest <l> us, <n> over 16.7 ms
```
