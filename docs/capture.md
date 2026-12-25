# Capture the Flag

Written by ticket 053. Capture the Flag, an open-source game in C for the Nintendo 64 and PCs (MIT, `third_party/capture/` at commit
`98aa8a6`), runs on the PS3 as "Capture the Flag" (`HCTF00053`): 1 to 4 players on one screen, red against blue, seven stages. The
computer plays every place without a controller. There is no music yet.

It is built for the Switch with devkitA64 and devkitPro's SDL2, translated to C by `translator/recomp.py`, and run by
`apps/sdlrender`'s program ([sdlrender.md](sdlrender.md)), which `apps/capture/Makefile` includes. The rules, the computer players and
the layout of the screens are upstream's. `ports/capture/main.c` is ours: files, pictures, controllers and sound with SDL2.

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

- **Who plays.** A controller gets a place with its first press. In a match it takes a place over from the computer, and that press
  already counts. The match menu's TEAMS row shows who is red and who is blue; left and right swap players 2 and 3, so two people can
  play against each other or together against the computer. "P1" to "P4", or "CPU", stand over the heads until GO is gone.
- **A controller that is pulled out** or switched off pauses the game, and the pause names the player. After RESUME the computer plays
  that place until the controller is back and a button is pressed. Another controller without a place can take it over too.
- The pause menu has CONTROLS and CREDITS.

## What differs from upstream

- `ports/capture/capture.patch` changes upstream's files, in build folders only; its header lists what and why. The rules are not
  changed: upstream's 33 recorded matches still end on upstream's hashes.
- Upstream's CPU row, how many places the computer plays, is TEAMS here.
- All ground tiles and backdrops come from one source, Rocky Roads. The two night stages, Lava and Factory, are lighter, so that player
  4's dark blue can be seen.
- Small letters come from `engine/src/font8x8.c`, and the controller on the CONTROLS screen is our own drawing.
- **The picture.** Upstream's coordinates are 640x240, where a pixel is half as wide as tall. The port draws 320x240 and copies that, 3
  times larger, to the middle 960x720 of the screen, between two black bars. The PS3's RSX does the scaling
  ([translator.md](translator.md), "The picture hook (042)"). Steps of half a pixel to the side are lost.

## How it draws

Tiles, scenery and goals do not move, so `main.c` draws them once a stage, into a layer. The sky moves every 4 pictures. Two canvases
hold sky and layer together: while one is shown, the other is made for the next step, a quarter of its rows in each picture. The title,
the menus and the pause are dimmed; for them the canvas and the sprites are drawn dark, instead of a blend over everything. Mirrored
sprites are made when a sheet is loaded.

## Files

`romfs/` next to the program (`/dev_hdd0/game/HCTF00053/USRDIR/romfs` once installed) has the sheets (`sheets/*.rgba`: "RGBA", width and
height as two big-endian 16-bit numbers, then the pixels), the levels and routes (`levels/`, big-endian), the 16 sounds
(`audio/*.wav`, little-endian) and `CREDITS.txt`. The game reads its numbers byte by byte or through SDL. When a file is
missing, or a sheet, level or route file is cut short or does not fit, it prints `capture: ...` on the TTY and ends. A sound that is cut
short after its header only plays short, without a message.

`generate.sh` makes the sheets and the sounds at build time with upstream's Python tools. The levels and routes are in the repo
([ports/capture/README.md](../ports/capture/README.md), "Making the levels again").

## Build

As Starfall ([starfall.md](starfall.md), "Build"), with `capture` for `starfall`. The build runs
`tests/switch-host/xlat_capture/generate.sh` first. One for the owner is made with `bash tools/package.sh capture`.

## Checks

- `tests/switch-host/xlat_capture_replays` (x86-64) and `tests/switch-ps3-emulator/capture_replays` (RPCS3) play upstream's 33 recorded
  matches, 62,594 steps, through the translated rules without pictures. Each must end on the hash that upstream recorded. The
  ticket's checks also ran it on a big-endian CPU under QEMU.
- `tests/switch-host/xlat_capture` (x86-64) and `tests/switch-ps3-emulator/capture_frames` (RPCS3) play the same scripted game of 889
  pictures, `xlat_capture/script.h`: title, a second controller, PLAYERS and TEAMS, another stage, the countdown, play, a controller that joins in
  play, pause, CONTROLS, CREDITS, a controller pulled out and back, and quitting. They print the hashes of 23 pictures and of the
  sound. Every picture must come through the picture hook, or the test fails.
- `tests/switch-host/xlat_capture_match` (x86-64 only) plays a whole match of 4,280 pictures to the winner's screen and the menu. Every step of
  the game runs, but only the 20 pictures up to each checkpoint are drawn in full, to save time.

The expected files of each pair are the same, so both machines draw and play exactly the same. The ticket's checks also compare all
sheets and sounds with `ports/capture/romfs.sha256`, because the tests do not show every stage and player.

## Cost

An **estimate**: nothing here was timed on a PS3. The counts are exact, from `.pipeline/053-capture-the-flag/count/count.c` on
x86-64; the time is by 040's method at its high end ([starfall.md](starfall.md), "Cost"): 5.64 PPU instructions for a guest
instruction, 50 for a helper, 143 for a dispatch, 14 to 57 for a pixel, and 4 clock cycles for each. The low end is a third to a half of
it. The copy to the RSX is not in it, about 1 ms. A picture has 16.7 ms.

| Stage | Play, mean | Slowest picture: a pause | Slowest picture: a won round |
|---|---|---|---|
| Arena | 3.5 ms | 10.5 ms | 10.7 ms |
| Forest | 3.5 ms | 10.5 ms | 9.6 ms |
| Desert | 4.2 ms | 11.2 ms | 10.7 ms |
| Snow | 3.5 ms | 10.5 ms | 13.5 ms |
| Lava | 3.5 ms | 10.5 ms | 13.2 ms |
| Sky | 3.6 ms | 11.3 ms | 10.7 ms |
| Factory | 4.5 ms | 11.5 ms | 14.3 ms |

The pauses are the slowest of two runs: one player with three computer players, and four players of whom three lose their controllers in the
same picture. A pause makes the dark canvas from the bright one. A won round draws the dark canvas over two or three pictures. All other
pictures are under 8.5 ms. Changing the stage takes a few pictures, in the menu only: the port loads its sheets and draws the layer.

The normal build prints a line on the TTY every 600 frames, as Starfall's does ([starfall.md](starfall.md), "The time lines"):

```
capture: 600 frames, work mean <m> us, largest <l> us, <n> over 16.7 ms
```
