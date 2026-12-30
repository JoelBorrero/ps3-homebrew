# Hydra Harmonics (upstream copy, part of it)

A game for 1 to 4 players on one screen, written in C with libdragon for the Nintendo 64, by the team Catch-64. It is one of the games
of the N64brew Game Jam 2024. Taken for ticket 060 (Hydra Harmonics on the PS3).

- Source: https://github.com/n64brew/N64brew-GameJam2024
- Commit: `0dea720fc295797ae779302425791c01cb67d244`
- Licence: MIT, "Copyright (c) 2024 N64brew", see `LICENSE`. It is the whole collection's.
- Every file here is exactly as upstream (decision D18), and keeps upstream's path. What the port changes is apart, in
  `ports/hydra/hydra.patch`.

## What is here

- `code/hydraharmonics/` (12 files, 2,445 lines): the heads, the notes, the points, the scenery and the small effects.
- `assets/hydraharmonics/` (59 pictures): the heads, hats, notes, hills, floor, curtain and board. No file or page in upstream's folder
  names another licence for them, and upstream's readme credits the team's own artists. 39 of them carry a colour profile with
  its maker's copyright line (32 Hewlett-Packard, 7 Apple). The build leaves the profiles out, so they are not in the package.

## What was left out, and why

| Left out | Why |
|---|---|
| The tune (a tracker module) | Its samples are named like those of a commercial library |
| 11 sounds, and the collection's sound for a winner | Four come from outside makers, three say nothing about where they are from, four are not used |
| The font | "All rights reserved" |
| 4 pictures of signs with letters | The letters are probably set in that font |
| 8 pictures of Nintendo 64 buttons | Not needed |
| `intro.c`, `outro.c`, `audio.c`, `audio.h`, `hydraharmonics.c`, the readme | `ports/hydra/` has its own; two of them hold people's names |

The tune, the sounds and the texts of the port are this project's own.

## libdragon

Upstream draws with libdragon, the open library for the Nintendo 64. Nothing of it is here. `ports/libdragon/` is a small stand-in for the
drawing calls that this game makes. It was written from those calls, as they stand in the files above, and from what the picture must
show. libdragon's code and headers were not opened for it.
