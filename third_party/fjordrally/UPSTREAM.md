# Fjordrally (upstream copy, part of it)

A kart racer for 1 to 4 players in split screen, written in C with SDL2 for RetroPie. Taken for ticket 062 (Fjordrally on the PS3).

- Source: https://github.com/andregja/fjordrally
- Commit: `72d21c579df1d9df746b86e7bfed45ea7558c847`
- Licence: MIT, see `LICENSE`.
- Every file here is exactly as upstream (decision D18). What the port changes is apart, in `ports/fjordrally/fjordrally.patch`.

## What is here

| File | What it is |
|---|---|
| `main.c` | the rules of the race, its picture, the menus |
| `track.h` | the four tracks, as points and colours, and how a map is drawn from them |
| `sprites.h` | the drivers, karts, items and things, as spheres and boxes for a small ray tracer |
| `gfx.h` | colours, the font, the ray tracer |
| `audio.h` | the five tunes, the effects and the mixer |

The game has no picture, sound or font file: all of it is made by this code.

## What was left out, and why

| Left out | Why |
|---|---|
| `input.h` | It reads a keyboard and RetroPie's settings. `ports/fjordrally/input.h` is new |
| The readme and its pictures | `docs/fjordrally.md` explains the game |
| The web version, the install script, the Makefile | Not for the PS3 |

## Read for borrowed things

All of it was read for names, texts, drawings and tunes of other games, and nothing was found. The drivers, the items (coffee, herring, gull, sweater, waffle,
north wind) and the tracks are upstream's own, and upstream says the same of the tunes. Boxes with items, an item that hunts and the
colours of drift sparks are common to many kart racers.
