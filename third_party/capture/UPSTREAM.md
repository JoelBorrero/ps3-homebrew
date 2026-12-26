# Capture the Flag (upstream copy, part of it)

A game for 1 to 4 players on one screen, written in C for the Nintendo 64 and PCs. Taken for ticket 053 (Capture the Flag on
the PS3), the tune and libxm for ticket 056.

- Source: https://github.com/gmcnaught/n64-capture-the-flag
- Commit: `98aa8a6c197d7489847e1d39ae5a97d9246a9017`
- Licence of the code, the levels and the sound effects: MIT, see `LICENSE`. Upstream's own list of credits: `CREDITS.md`. It also
  names works that are not in this copy.
- Every file here is exactly as upstream (decision D18), but for the first lines of libxm's (below). What the port changes is apart, in
  `ports/capture/capture.patch`.

## The pictures, which are not under MIT

The coordinator read both artists' pages on 2026-12-25.

| Files | Work | What the page says |
|---|---|---|
| `new-assets/RockyRoads/` (17 pictures) | Rocky Roads by Essssam, https://essssam.itch.io/rocky-roads | "Free for personal and commercial use, no attribution required (Creative Commons Zero, CC0)"; asset licence "Creative Commons Zero v1.0 Universal" |
| `new-assets/sheets/` (`mort` and `doux`) | Dino Characters by Arks, https://arks.itch.io/dino-characters | asset licence "Creative Commons Attribution v4.0 International"; it asks to "credit me properly" and to name the handle @ArksDigital |

The licence of the Dino pictures: https://creativecommons.org/licenses/by/4.0/. The credit is "Dino Characters by Arks (@ArksDigital),
CC BY 4.0, changed". It stands in the game (CREDITS in the pause menu) and in the package (`ports/capture/CREDITS.txt`, which also
lists the changes).

## The music, which is not under MIT

- `new-assets/music/napping_on_a_cloud.xm`: "Napping on a cloud" by congusbongus, CC0,
  https://opengameart.org/content/napping-on-a-cloud. The listing says CC0, 25 June 2021, MilkyTracker, a zipped XM of about 5.6 KB; this
  file zips to 5,555 bytes. The page refuses automated reading, so the files themselves were not compared. SHA-256:
  `5d0ff2a44bc0ff7c0eaad9a91da605f37f1d323e7af241b1521cc279dd3d1f9a`. Its sounds are seven drawn waves of 64 to 512 bytes, no recordings.
- `platform/host/external/libxm/`: libxm by Artefact2, https://github.com/Artefact2/libxm, at commit `d8067bd`, which plays the tune
  while the game is built. It is not in the package. Licence: WTFPL version 2, http://www.wtfpl.net/about/, which asks for no notice.
  - **What was cut.** Each of the five files starts with one line of ours. It stands in place of upstream's comments at the head, from the
    first line to "http://sam.zoy.org/wtfpl/COPYING for more details. */": who wrote the file, with addresses, and the licence's
    notice. That is 7 lines in `xm.c` and `xm_internal.h`, and 8 in `load.c`, `play.c` and `xm.h.in`. All after it is byte for byte as upstream.
  - Left out: `analyze.c`, which the build does not need, `README` and `COPYING`.

## What is here

- `core/`: the rules, the levels' format, the computer players.
- `platform/common/`: what is drawn where (`scene.c`), the computer players' routes (`cpu.c`), the names of the sounds.
- `tools/`: the Python programs that make the sheets, the sounds and the levels, and `navbuild.c`, which makes the routes.
- `assets/src/levels/arena.ldtk`: the drawing of the levels. `tests/replays/`: 33 recorded matches with the hash each must end on.

## What was left out, and why

- Art and fonts whose licence does not allow it, or does not say: the Roundabout font (`assets/src/fonts/`: the font file itself says
  "FontStruct Non-Commercial License"), the Tiny Adventure Forest tiles and `arena.png` made with them ("free for use in games", no
  licence text), and the picture of a Nintendo 64 controller with `tools/controls.py`, which puts it together. The Pixel
  Nook's mountains (CC BY 4.0) are not needed.
- The other tune, "Which Brand Of Mustard Shall I Buy". Upstream lists it as CC0, but it holds nine recorded instruments, and nothing
  says who made them.
- The programs for the Nintendo 64 and for PCs with SDL3, `platform/common/replay.*`, the headers that the tools write
  (`font_glyphs.h`, `backdrops.h`, `tilesets.h`), tests, scripts, documents and all Makefiles.
- The rest of Rocky Roads and of the Dino Characters.
