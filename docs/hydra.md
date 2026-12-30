# Hydra Harmonics

Written by tickets 060 and 061. Hydra Harmonics, an open-source game in C for the Nintendo 64 (MIT, `third_party/hydra/` at commit `0dea720`, by
the team Catch-64), runs on the PS3 as "Hydra Harmonics" (`HHYD00060`): 1 to 4 players on one screen, each one head of a hydra. The
heads eat the notes of a tune that gets faster. The computer plays every head without a controller.

It is built for the Switch with devkitA64 and devkitPro's SDL2, translated to C by `translator/recomp.py`, and run by
`apps/sdlrender`'s program ([sdlrender.md](sdlrender.md)), which `apps/hydra/Makefile` includes. The heads, the notes, the points and
the scenery are upstream's. The screens, the tune, the sounds and the computer players are ours (`ports/hydra/`).

## How to play

A note comes from the right, in one of three rows. Hold up or down to be in its row, and bite when it is at your head's lips: that is
on the beat. A round is one tune of 69 seconds. A match has several rounds.

| Note | Effect |
|---|---|
| your mark (or colour), or white | 1 point |
| sweet, with a halo | 2 points |
| your sour one | -1 point |
| one that swaps | 1 point, and heads change places |
| another colour | EASY: a head that bites it is stunned. NORMAL and HARD: also a head that only stands in its row |

| PS3 | In play | In menus |
|---|---|---|
| D-pad | up, down: the row, while it is held | up, down: 1, 3 or 5 rounds; left, right: the computer's level |
| Left stick | up, down: the row, while it is held | - |
| Cross | bite | join, go on |
| START | pause | play, go on; after a match: again |
| Square | in a pause: MUSIC | MUSIC |
| Triangle | - | HOW TO PLAY |
| Circle | - | back; between two rounds, twice: ends the match |
| SELECT | in a pause, twice: ends the match (a single round: once) | on the title: leaves the game |

- **Biting again.** Once a note is eaten and counted, the next press ends the chewing and bites again. After a miss, a swap note or your sour
  one the head first finishes, and a stunned head waits a second.
- The front head gets the first chance at white notes, so places matter.
- **Who plays.** A controller joins with Cross or START, also in a round, and takes the head with its light's number.
- **A controller that is pulled out** pauses a round, and the pause names the player. The computer plays that head until the controller is
  back and Cross or START is pressed. See "A match" for the points.
- HOW TO PLAY comes by itself before a round whose level has a rule that it has not shown yet.
- MUSIC OFF is kept, also when the game is left. The sounds stay.
- **Marks.** Each head has one, for players who cannot tell the colours apart: heart, clover, diamond and star for heads 1 to 4. It is on the
  head's notes, on its neck, on its sign and on the boards. White notes have none. Somebody with a red-green weakness still sees red, green
  and yellow as much alike: the mark is what to look for.

## A match

WHO PLAYS? sets 1, 3 or 5 rounds; 3 is preset. One round is a game of its own. In a match the points of all rounds add up, and **the last round
counts double**, so that who is behind can still win. Equal points win together. `match.c` has these rules.

- The curtain says which round comes. After a round the board shows its points, from round 2 on also the points of the match so far. The heads
  that lead on the board that is shown grin.
- The signs under the heads show the points of the present round, not doubled. The board of the last round shows them doubled.
- The buttons on a board count when they are there: 1 second after the points between rounds, 3 seconds at a
  match's end. A new match takes START, not Cross, because somebody may still be biting.
- **Ending a match takes two presses**, of SELECT in a pause or of Circle on the board. After the first one the line says "AGAIN: END MATCH".
  Any other button takes it back.
- **The points belong to the head.** When a controller is pulled out, the computer plays on with them, and the player gets them back. Who
  joins later takes over a computer's head with its points.
- The pause names every player whose controller is out. Until somebody presses START, such a head waits for the controller that had it, or
  for the one with its number; others get a free head or nothing. START goes on also when a controller is still out. Then its head is free for all.
  When all four are out, START of any other controller does the same and takes a head.
- A controller that is pulled out on a board is named in a pause when the next round begins.

Taken from 6,000 rounds with model players on each of eight tables: with four equal players 5 to 6 % of the matches of 3 have more than one
winner, the last round changes who leads in 46 to 49 %, and who is last before it wins 10 %.

## What differs from upstream

- **The notes follow the tune.** Upstream's come at random. Here the melody says when a note comes and in which row; its colour and kind
  stay random. `ports/hydra/score.h` holds the tune once, for the sound and for the notes, so they always agree.
- **A round ends with the tune.** Upstream waits until every head rests. Here nobody bites in the last three beats, and the result comes
  at the tune's end, or when the last swap is over, at most 4 seconds later.
- **A press ends the chewing.** Upstream's head chews to the end, 42 steps with the bite. That is longer than a fast beat, so the second of two
  notes on neighbouring beats was always lost.
- EASY's softer rule, and other computer players (`bot.c`).
- Matches, marks, another tune, sounds, letters, title, menus and result. [UPSTREAM.md](../third_party/hydra/UPSTREAM.md) says why.
- `hydra.patch` also mends three faults: notes and hills used after they were freed, and a hill that was not set up in full.
- **The picture** is upstream's 320x240, copied 3 times larger to the middle 960x720 of the screen, between two black bars. The PS3's RSX
  does the scaling ([translator.md](translator.md), "The picture hook (042)").

## The clock

The rules make 60 steps a second. In a round the tune is the clock (`round.c`): each picture compares the steps with the samples that the
sound device has taken, less the 85 ms that it still holds, and makes 0, 1, 2 or 4 steps.

- A note moves 48 pixels in a beat, the distance of two heads. So it is at each head's lips on a beat.
- At 50, 59.94 and 60 pictures a second sound and picture are at most 2 steps apart. After a stop of 250 ms they are together again within a
  second.
- A press counts from 23 steps (0.38 s) before the heard beat to 11 after it when the tune is fast, and to 15 or more when it is calm. That is
  for a head at rest. When a head has a note on each of two neighbouring fast beats, 25 steps apart, a press up to 6 steps before or after
  each beat bites both.
- A pause stops both. MUSIC OFF makes the tune silent, but it still counts.
- A sound device that takes nothing for 30 pictures no longer counts: then each picture is one step. When it takes samples again, the tune
  goes to the round's place.
- When the tune stops, starts or jumps, the step from its last sample fades out within 30 ms, so that it does not click. The clock does not see it.
- The delay of a TV is not known. `HELD` in `round.c` is the number to change if bites feel late or early.

## The computer players

For each note that comes near, a head decides once whether it goes for it, and how badly it times the bite. `bot_levels` in `bot.c` has the
numbers. Against models of people, 300 rounds with each of six seeds, first place (ties included):

| Modelled player | EASY | NORMAL | HARD |
|---|---|---|---|
| Clumsy: tries 45 % of the notes, up to 22 pixels off | 59 to 69 % | 17 to 24 % | 0 % |
| Average: 65 %, up to 16 off | 93 to 96 % | 57 to 64 % | 3 to 7 % |
| Good: 93 %, up to 8 off | 100 % | 94 to 97 % | 32 to 39 % |
| Presses all the time, in any row | 56 to 65 % | 22 to 31 % | 0 to 1 % |

These players are models, not people. HARD is for good players: in matches of 3, two average ones and two computers, the computers win
95 %.

## The tune and the sounds

`synth.c` makes them from `score.h` when the game is built: plain waves, 22,050 Hz, mono, with whole numbers only, so every machine makes
the same bytes. The tune was written for this game: 136 beats, calm at 96 a minute, then fast at 144. What another tune costs is in
[ports/hydra/README.md](../ports/hydra/README.md), "Another tune".

## Files

`romfs/` next to the program (`/dev_hdd0/game/HHYD00060/USRDIR/romfs` once installed) has the sprites (`sheets/*.rgba`: "RGBA", width and
height as two big-endian 16-bit numbers, then the pixels), two tunes and nine sounds (`audio/*.wav`, little-endian) and `CREDITS.txt`,
7 MB in all. When a file is missing or cut short, or the tune is not that of the notes, the game prints `hydra: ...` on the TTY and
ends. MUSIC OFF is a file, `hydra-music-off`, in the folder of saved files ([sdlrender.md](sdlrender.md), "Saved files"). When it cannot
be written, the game goes on and forgets the choice.

## Build

As Starfall ([starfall.md](starfall.md), "Build"), with `hydra` for `starfall`. The build runs
`tests/switch-host/xlat_hydra/generate.sh` first. One for the owner is made with `bash tools/package.sh hydra`.

## Checks

- `tests/host/hydra_rules` plays the rules without pictures: every note at the lips on its beat, the clock against a simulated sound device
  (50, 59.94 and 60 pictures a second, a pause, a stop, a dead device), when a press is a bite, the pause, the end, who wins, and rounds
  against the computer. It also adds up matches with fixed scores. The ticket's checks also run it on a big-endian CPU under QEMU and with
  the address and undefined-behaviour sanitizers, and the table above with five seeds.
- `tests/host/hydra_match` plays matches natively, with the game's own `main.c` on a small SDL2 for tests: 1, 3 and 5 rounds, the boards and
  winners, two presses to end a match, controllers that come and go, the stick, the marks on every note, and the cuts of the tune. It
  prints the hashes of the menus, boards and pauses. `hydra_match <folder>` writes these pictures, to look at.
- `tests/switch-host/xlat_hydra` (x86-64) and `tests/switch-ps3-emulator/hydra_frames` (RPCS3) play the same scripted game of 900 pictures,
  `xlat_hydra/script.h`: three controllers, the number of rounds, HOW TO PLAY on two levels, the curtain, notes eaten, a swap, pauses, MUSIC
  OFF, a controller pulled out and back, and the way back to the title. They print the hashes of 25 pictures and of the sound, and their
  expected files are the same.
- `xlat_hydra` also starts the game a second time with the first one's saved files: it must be silent, and MUSIC ON must delete the file.
- The ticket's checks play four single rounds and a match of 3 rounds with the translated program, to the last board and into the next round
  (`count/count.c` in the ticket's folder), one with four players who bite all the time. Two last boards must be the pictures that `count.c`
  knows.

Two builds make the same files, or `generate.sh` stops: it compares them with `ports/hydra/romfs.sha256`.

## Cost

An **estimate**: nothing here was timed on a PS3. The counts are exact, from `count/count.c` of the ticket's folder on x86-64; the time is by
040's method at its high end ([starfall.md](starfall.md), "Cost"). The low end is about a third of it. The copy to the RSX is not in it,
about 1 ms. A picture has 16.7 ms.

| A whole round | Mean in play | Slowest in play | Slowest: the closed curtain |
|---|---|---|---|
| One player, EASY | 6.1 ms | 7.1 ms | 9.5 ms |
| One player, NORMAL | 6.3 ms | 7.7 ms | 9.6 ms |
| One player, HARD | 6.1 ms | 8.0 ms | 9.6 ms |
| Four players | 6.3 ms | 8.0 ms | 9.7 ms |
| A match of 3 rounds, two players, NORMAL | 6.3 ms | 7.8 ms | 9.7 ms |

- The curtain is drawn over the whole scene, so the first pictures of a round are the slowest.
- Turning the notes and the flowers (`SDL_RenderCopyEx`) is 0.4 to 0.5 ms, at most 1.8 ms, of it. Each pixel that is turned back is counted
  with 100 instructions, which is a guess on the high side.
- The boards are drawn once, at the start, and copied. A sign is drawn when it changes. The floor's strips are as wide as the picture, so
  that each row of it is one copy: with strips of 2 pixels NORMAL's mean was 6.9 ms. Loading takes about 0.1 s of work, and reading the
  files comes on top.
- The ticket's checks stop at 12.5 ms for the slowest picture and at 7.0 ms for the mean in play.

The normal build prints a line on the TTY every 600 frames, as Starfall's does ([starfall.md](starfall.md), "The time lines"):

```
hydra: 600 frames, work mean <m> us, largest <l> us, <n> over 16.7 ms
```
