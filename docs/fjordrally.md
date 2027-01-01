# Fjordrally

Written by ticket 062. Fjordrally, an open-source kart racer in C and SDL2 (MIT, `third_party/fjordrally/` at commit `72d21c5`), runs on the
PS3 as "Fjordrally" (`HFJR00062`): 1 to 4 players in split screen against the computer's karts, 8 animal drivers, 4 tracks, 9 items,
drifting, turbo, a cup, single races and a time trial.

It is built for the Switch with devkitA64 and devkitPro's SDL2, translated to C by `translator/recomp.py`, and run by
`apps/sdlrender`'s program ([sdlrender.md](sdlrender.md)), which `apps/fjordrally/Makefile` includes. The rules, tracks, drivers, items
and tunes are upstream's. The menus, the drawing's code, the mixer and the controllers are the port's (`ports/fjordrally/`).

## How to play

Three laps, 45 to 90 seconds. Drive through a box for an item, through cloudberries for turbo.

| PS3 | In a race | In menus |
|---|---|---|
| Cross | accelerate | OK |
| Square | brake, reverse | - |
| Left stick or D-pad | steer | choose |
| R1 or R2 | hop, hold to drift | - |
| Circle | use the item | back |
| L1, L2 or Triangle | turbo, while held | - |
| START | pause | OK; in a pause: go on |
| START and SELECT | leave the game | leave the game |

- **A fast start:** press Cross when the 1 comes, and hold it. On NORMAL and HARD, Cross all through the countdown spins the kart.
- **Drifting** fills the turbo. Let go when the sparks are blue or orange: that gives a push.

| Item | What it does |
|---|---|
| coffee | a push |
| snowball; 3 snowballs | thrown forwards |
| herring | a trap behind |
| gull | hunts the kart ahead |
| sweater | a shield |
| waffle | a full turbo |
| north wind | pushes all others that are near |
| skis | grass and ice do not slow the kart |

- **One controller is enough.** PLAYERS follows the controllers that are in, and can be set lower. On the driver screen another one joins with
  Cross. When all are ready and one has not joined, the screen waits 2 seconds more.
- **A controller that is pulled out** in a race pauses it, and the pause names the player. After GO ON the computer drives that kart until a
  controller is in the empty place again. The first one that comes in takes the first empty place. The race stores no record for that kart.
- **A spare controller**, one that nobody plays with or whose player has finished, takes the empty place with its first button, in the pause or
  later in the race.
  When the first one comes back after that, it is the spare one.
- With two or more players a race ends a minute after the first of them has finished. A kart that the computer brings in does not begin the minute.
- The result has "-:--.--" for a kart that is still driving.
- A result takes no button for its first second and the cup's end for three, because Cross is still being pressed. The cup's end takes START.
- **RIVALS** is EASY at first. On EASY and NORMAL the rivals wait when they are far ahead of the best person.
- TIME TRIAL is for one. PLAYERS is as before when you come back to the title.
- **What is kept:** the best time and lap of each track, stored when a person finishes, also if the race is left after that, MUSIC and RIVALS, in `fjordrally.txt` in the folder of saved files
  ([sdlrender.md](sdlrender.md), "Saved files"). A line that makes no sense counts as empty. When the file cannot be written, the game goes on.

What differs from upstream, rule by rule and in the picture, is listed in [ports/fjordrally/README.md](../ports/fjordrally/README.md).

## The rivals

`lev` in `ports/fjordrally/fjordrally.patch` is a table of three lines: a rival's top speed against a player's, how much slower it gets up to
100 places ahead of the best person, and how much faster far behind.

| Level | Speed | Waits | Chases |
|---|---|---|---|
| EASY | 0.70 | 0.40 | 0 |
| NORMAL | 0.80 | 0.30 | 0 |
| HARD | 1.0 | 0.05 | 0.045 |

Modelled players against 7 rivals, 40 races on each of the four tracks, in percent of races won / first or second:

| Modelled player | EASY | NORMAL | HARD |
|---|---|---|---|
| Slow: reacts after 0.18 s, wanders, no turbo, no drift | 59 / 79 | 0 / 14 | 0 / 0 |
| Average: 0.15 s, turbo, a good start | 100 / 100 | 69 / 86 | 0 / 0 |
| Good: 0.12 s, and drifts | 100 / 100 | 100 / 100 | 32 / 60 |

On the first track the slow player is first or second in every race on EASY. These players are models, not people. `tests/host/fjordrally_rules/main.c` has them.

**If EASY is too hard, do this first:** steering help. On EASY only, a part of the direction to the road's middle is added to a person's
steering, about three lines in `kart_step`. The plan's review measured it on the first track: with 0.35 of it a modelled child (reacts
after 0.30 s, swings from side to side) is first or second in 57 % of the races instead of 2 %, and last in 2 % instead of 60 %. A model
that reacts after 0.22 s is first or second in 95 % instead of 27 %. With 0.15 it does little.

## The clock

The rules make 60 steps a second by the clock, so a race never gets slower. A picture that comes 0.75 to 1.25 refreshes after the last one is
one step, so 59.94 Hz does not stutter. A late picture makes up to 4 steps.

## Files

On a PS3 upstream's own start would take more than a minute. So the build makes the pictures, tracks and tunes with upstream's code
(`make-files.c`), and the game reads them: `romfs/` next to the program (`/dev_hdd0/game/HFJR00062/USRDIR/romfs` once installed).

| File | Size | |
|---|---|---|
| `sprites.bin` | 6.0 MB | 151 pictures |
| `track0.bin` to `track3.bin` | 5.1 MB each | map, sky, centre line, trees, boxes, small map |
| `song0.adp` to `song4.adp`, `song1f.adp` to `song4f.adp` | 1.0 to 1.6 MB each | IMA ADPCM, stereo, 22,050 Hz; `f` is the last lap's, 1.1 times as fast at the same pitch |
| `CREDITS.txt` | | the credits and the licence |

They are little-endian. When a file is missing or cut short, the game prints `fjordrally: ...` on the TTY and ends.

## The picture

It is 400x240 inside, copied 3 times larger to the middle 1200x720 of the screen, with a black bar of 40 at each side. The PS3's RSX does
the scaling ([translator.md](translator.md), "The picture hook (042)").

## Build

As Starfall ([starfall.md](starfall.md), "Build"), with `fjordrally` for `starfall`. The build runs
`tests/switch-host/xlat_fjordrally/generate.sh` first. One for the owner is made with `bash tools/package.sh fjordrally`.

## Checks

- `tests/host/fjordrally_rules` plays without pictures: a whole race of a modelled player on each track and level, races without a controller,
  and the screens with scripted controllers: the waits of a result and a cup, joining, a controller out and back, a spare one, the start, laps,
  points, records, the saved file, every button and stick. It draws a few pictures: each player's view, a result, the records.
  The ticket's checks also run it on a big-endian CPU under QEMU and with the address and undefined-behaviour sanitizers,
  and the table above. Its maths come from `ports/fjordrally/host/maths.h`, so every machine prints the same.
- `tests/switch-host/xlat_fjordrally` (x86-64) and `tests/switch-ps3-emulator/fjordrally_frames` (RPCS3) play the same scripted game of 785
  pictures, `xlat_fjordrally/script.h`: the menus, a race of two, an item, a controller pulled out and back, the pause, MUSIC OFF, NORMAL.
  They print the hashes of 29 pictures and of the sound, and their expected files are the same.
- `xlat_fjordrally` also starts the game a second time with the first one's saved file: it must be silent, and must keep the level.
- The ticket's checks play whole races with 1 to 4 views, a cup and a time trial with the translated program (`count/count.c` in the
  ticket's folder).

Two builds make the same files, or `generate.sh` stops: it compares them with `ports/fjordrally/romfs.sha256`.

## Speed

An **estimate**: nothing here was timed on a PS3. The counts are exact, from `count/count.c` of the ticket's folder on x86-64; the time is by
040's method at its high end ([starfall.md](starfall.md), "Cost"). The low end is about a third of it. The copy to the RSX is not in it,
about 1 ms. A picture has 16.7 ms. Whole races on all four tracks, each with two line-ups, one of them on HARD; the computer steers for the
people too:

| Views | Mean, by race | 99 of 100 pictures under | Slowest, by race | The checks stop at |
|---|---|---|---|---|
| 1 | 7.6 to 8.8 ms | 11.0 ms | 10.0 to 12.7 ms | 13.0 ms |
| 2 | 8.7 to 10.0 ms | 12.6 ms | 12.0 to 13.7 ms | 14.0 ms |
| 3 | 9.0 to 10.5 ms | 13.1 ms | 11.8 to 14.0 ms | 14.5 ms |
| 4 | 10.7 to 12.4 ms | 15.2 ms | 14.4 to 16.1 ms | 16.3 ms, and 15.4 ms for 99 of 100 |

- With four views in a crowd a few pictures of a race may come late, 0 to 15 of 3,500 to 4,500. The race does not get slower ("The clock").
- **On a slower PS3:** with pictures 10 % slower than this, four players would see 2 to 7 % of the pictures twice on three tracks and almost none on
  BRYGGEKANTEN, mostly in the crowd; with 20 % slower 11 to 25 %, and 1 % on BRYGGEKANTEN. The race keeps its speed. One view stays clear even then.
- The menus take at most 11.6 ms. The one picture that loads a track takes 30 ms: the choice of another track, or the title.
- The start is 0.08 s of work, and reading 37 MB comes on top.

The normal build prints a line on the TTY every 600 frames, as Starfall's does ([starfall.md](starfall.md), "The time lines"):

```
fjordrally: 600 frames, work mean <m> us, largest <l> us, <n> over 16.7 ms
```

What made it fast enough, against 44 ms on average with one view before: parts of a row that are off the map or empty are worked out once and not tested
at each pixel; the fog's colours are made when a track is loaded; the sky is copied; the tunes are files, and the effects run at 22,050 Hz in
whole numbers; the things are sorted by a merge sort; and no hot function is longer than 4 KB
([ports/fjordrally/README.md](../ports/fjordrally/README.md), "The picture").

If a PS3 is slower than this with four views, the first thing to try is the map in tiles of 16x8: the floor reads its 4 MB partly across the
rows.
