# Mallard (upstream copy, part of it)

A game for 1 to 4 players on one screen, written in C with libdragon for the Nintendo 64. It is one of the games of the N64brew Game Jam
2024. Taken for ticket 063 (Mallard on the PS3).

- Source: https://github.com/n64brew/N64brew-GameJam2024
- Commit: `0dea720fc295797ae779302425791c01cb67d244`
- Licence: MIT, "Copyright (c) 2024 N64brew", see `LICENSE`. It is the whole collection's.
- Every file here is exactly as upstream (decision D18), and keeps upstream's path. What the port changes is apart, in
  `ports/mallard/mallard.patch`.

## What is here

`code/mallard/game/` (10 files, 1,917 lines): the ducks, the snowmen, the slaps, the points and the computer's ducks. No other notice and no
name is in them.

## What was left out, and why

| Left out | Why |
|---|---|
| `mallard.c`, the introduction, `sequence_game.c`, `sequence_game_graphics.c` | One holds a person's name; the others only load, free and draw what the port replaces |
| 20 pictures of ducks, 3 of snowmen | Nobody is named as their maker, and their names and data look like parts of a pack that was changed |
| The park | Its trees and tiles look like those of a tile set. Nobody is named |
| Logos, the word PAUSED | Letters of unknown fonts, and logos of others |
| 4 fonts | Three files are one font, "All rights reserved"; the fourth has a copyright line and no licence |
| 2 tunes | One was made by a named composer for a contest, the other holds samples of unknown origin |
| The collection's 4 sounds | Nothing says where they come from |

All pictures, tunes, sounds and texts of the port are this project's own (`ports/mallard/`).

Nothing of libdragon is here either: see [third_party/hydra/UPSTREAM.md](../hydra/UPSTREAM.md), "libdragon".
