# Mallard

Written by ticket 063. Mallard, an open-source game in C for the Nintendo 64 (MIT, `third_party/mallard/` at commit `0dea720`, from the N64brew
Game Jam 2024), runs on the PS3 as "Mallard" (`HMAL00063`): 1 to 4 players on one screen, each one a duck in a park. They slap
snowmen for 60 seconds. The computer plays every duck without a controller.

It is built for the Switch with devkitA64 and devkitPro's SDL2, translated to C by `translator/recomp.py`, and run by
`apps/sdlrender`'s program ([sdlrender.md](sdlrender.md)), which `apps/mallard/Makefile` includes. The rules are upstream's, with
changes. The pictures, the tunes, the sounds and the screens are ours (`ports/mallard/`).

## How to play

| What | Effect |
|---|---|
| Two slaps for a snowman | 2 points for the second one. After the first it is broken: everybody sees that one is left |
| A slap for a duck | 1 of its points goes to you, if it has one. It cannot be slapped again for a second |
| A slap that touches nothing | the duck shakes its head and stands for 0.4 s |

| PS3 | In play | In menus |
|---|---|---|
| D-pad, left stick | walk, in eight directions | up, down: 1, 3 or 5 rounds; left, right: the computer's level |
| Cross | slap | join, go on |
| Square or Circle, held | run | Square: MUSIC; Circle: back |
| START | pause | play, go on; after a match: again |
| Triangle | - | HOW TO PLAY |
| SELECT | in a pause, twice: ends the match (a single round: once) | on the title: leaves the game |

- Everybody may walk while 3, 2, 1 is counted, to find the own duck. Slaps count from GO on.
- A slap holds a player's feet for 0.2 s, and the next one cannot start before. The computer's ducks may walk on in it. A snowman takes the next slap after half a second.
- **Who plays.** A controller joins with Cross or START, also in a round, and takes the duck with its light's number, with its points.
- **A controller that is pulled out** pauses the round, and the pause names the player. Matches, boards and controllers work as in Hydra
  Harmonics: [hydra.md](hydra.md), "A match". The points of the last round count double.
- **Marks.** Heart, clover, diamond and star for players 1 to 4, over the duck, on its sign and on the boards, for players who cannot tell
  the colours apart. The ducks also differ in brightness. "P1" stands beside the mark until 2 seconds after GO, and in a pause.
- When two ducks slap each other in the same step, the one that is higher on the screen wins.
- HOW TO PLAY comes by itself before the first round, and its buttons wait for half a second. START does not pause in a round's first
  half second. So two players may both press START. MUSIC OFF is kept, also when the game is left.

## What differs from upstream

- **A miss costs time**, for people only. Without that, who taps Cross without looking wins nearly every round, on every level.
- Points are whole. Upstream gave 1 for a snowman and 0.1 for a duck and showed them rounded, so nobody saw the second.
- **Ducks that walk into each other come apart again.** In upstream two ducks can get into each other by a pixel when both walk in the same
  step or meet at a corner, and then neither could walk on: two of the computer's ducks once stood so for 30 seconds.
- Four snowmen stand there from the start. The ducks start further apart.
- The computer's ducks: three levels of our own, a slow walk while they rest, and a way round what they stand at for half a second.
- Matches, marks, all pictures, tunes, sounds, title, menus and boards. [UPSTREAM.md](../third_party/mallard/UPSTREAM.md) says why.
- **The picture** is 320x240, copied 3 times larger to the middle 960x720 of the screen, between two black bars. The PS3's RSX does
  the scaling ([translator.md](translator.md), "The picture hook (042)").

## The clock

Each picture is one step of 1/60 s. A round has 180 steps before GO, 3,600 in play, and 75 at TIME!. The same buttons in the same pictures
give the same round on every machine: the random numbers are our own, and their seed is the picture in which somebody starts the round.

- The round's tune starts at GO and has 50.0 s. The same tune, faster and a tone higher, starts 10 seconds before the end and has 10.0 s.
- At 59.94 pictures a second the time before the fast tune is a little longer than the first tune. So that does not start again in the last half second.
- At 50 pictures a second a round takes 72 s, and the tune starts again before the fast one.

## The computer players

`bot_levels` in `round.c` has the numbers: how long a duck rests after a snowman, how fast it walks, and how readily it slaps. First place (ties
included) against three of them, lowest and highest of five seeds with 100 rounds each:

| Modelled player | EASY | NORMAL | HARD |
|---|---|---|---|
| Clumsy: looks about twice a second, up to 9 pixels off, never runs | 56 to 64 % | 0 to 1 % | 0 % |
| Clumsy, taps Cross 3 times a second | 85 to 95 % | 7 to 13 % | 0 to 1 % |
| Clumsy, taps 5 times a second | 73 to 80 % | 2 to 5 % | 0 to 1 % |
| Average: looks 4 times a second, up to 5 pixels off | 100 % | 69 to 82 % | 0 to 5 % |
| Average, taps 3 times a second | 98 to 100 % | 54 to 68 % | 8 to 10 % |
| Average, taps 5 times a second | 92 to 99 % | 27 to 34 % | 2 to 5 % |
| Average, slaps at once when it stands right | 100 % | 99 to 100 % | 44 to 48 % |

- These players are models, not people.
- Who taps against three who slap as soon as they can: first in none of 50 rounds.
- Four computers for 40 rounds on each level: the longest time that one of them stood in one place was 2.4 s.

## The pictures, the tunes and the sounds

`draw.py` draws the pictures: a duck of 22x16 pixels from a table of letters, in 30 steps, coloured four times; a snowman, whole and broken;
the park. `synth.c` plays a tune of 24 bars, written for this game, with Hydra Harmonics' instruments: for the round, for its last ten seconds, and slowly for the menus.
Both use whole numbers only, so every machine makes the same bytes.

## Files

`romfs/` next to the program (`/dev_hdd0/game/HMAL00063/USRDIR/romfs` once installed) has the sprites (`sheets/*.rgba`: "RGBA", width and
height as two big-endian 16-bit numbers, then the pixels), three tunes and nine sounds (`audio/*.wav`, little-endian) and `CREDITS.txt`,
7 MB in all. When a file is missing or cut short the game prints `mallard: ...` on the TTY and ends. MUSIC OFF is a file,
`mallard-music-off`, in the folder of saved files ([sdlrender.md](sdlrender.md), "Saved files"). When it cannot be written, the game goes
on and forgets the choice.

## Build

As Starfall ([starfall.md](starfall.md), "Build"), with `mallard` for `starfall`. The build runs
`tests/switch-host/xlat_mallard/generate.sh` first. One for the owner is made with `bash tools/package.sh mallard`.

## Checks

- `tests/host/mallard_rules` plays the rules without pictures: what a slap gives and takes, what a miss costs, GO, the length of a round, the
  places at the start, ducks that walk into each other, the same round for the same seed, ducks that get stuck, and rounds against the computer. The ticket's checks
  also run it on a big-endian CPU under QEMU and with the address and undefined-behaviour sanitizers, and the table above.
- `tests/host/mallard_match` plays matches natively, with the game's own `main.c` on a small SDL2 for tests: 1, 3 and 5 rounds, the boards
  and winners, two presses to end a match, controllers that come and go, the D-pad and the stick, the marks, and when each tune plays, also at 59.94 pictures a second. It
  prints the hashes of the menus, boards and pauses. `mallard_match <folder>` writes these pictures, to look at.
- `tests/switch-host/xlat_mallard` (x86-64) and `tests/switch-ps3-emulator/mallard_frames` (RPCS3) play the same scripted game of 420
  pictures, `xlat_mallard/script.h`. They print the hashes of 10 pictures and of the sound, and their expected files are the same.
- `xlat_mallard` also starts the game a second time with the first one's saved files: it must be silent, and MUSIC ON must delete the
  file.
- The ticket's checks play a single round with one and with four players, and a match of 3 rounds, with the translated program, to the last board and into the next round
  (`count/count.c` in the ticket's folder). RPCS3 does not see the end of a round.

## Cost

An **estimate**: nothing here was timed on a PS3. The counts are exact, from `count/count.c` of the ticket's folder on x86-64; the time is by
040's method at its high end ([starfall.md](starfall.md), "Cost"). The copy to the RSX is not in it, about 1 ms. A picture has 16.7 ms.

| A whole round | Mean in play | Slowest in play | Slowest: the last board |
|---|---|---|---|
| One player, EASY | 2.4 ms | 3.8 ms | 3.9 ms |
| Four players | 2.6 ms | 3.9 ms | 4.1 ms |
| A match of 3 rounds, two players, NORMAL | 2.4 ms | 3.6 ms | 3.8 ms |

- Loading takes about 0.08 s of work, and reading the files comes on top.
- The ticket's checks stop at 8 ms for the slowest picture.

The normal build prints a line on the TTY every 600 frames, as Starfall's does ([starfall.md](starfall.md), "The time lines").
