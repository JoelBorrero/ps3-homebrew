---
status: done
base_sha: 9fa4a7c
rounds: 1 of 3
---
# 012: Sprites and text

**Goal:** textured sprites and bitmap-font text through the RSX, a frame-time counter, and one shared RSX video module
for every app.

## What changed
- **`engine/ps3/video.{c,h}`.** The shared RSX setup, double buffering and per-frame state (from First Triangle,
  plus Hello PS3's `video_clear_rect`); `video_init("<name>")` prints `<name>: error <what>`. Tries 1280x720 first,
  then 960x1080, 720x480, 720x576. Hello PS3 and First Triangle use it; their own `video.c` files are gone and their
  emulator tests are unchanged.
- **`engine/src/font8x8.c`.** An 8x8 font for ASCII 32 to 126, drawn for this project, in a fixed one-line-per-glyph
  format a script can read.
- **`engine/src/sprite.c`.** `sprite_quad` (6 vertices of 32 bytes: pixel position, UV, RGBA), the 128x48 font atlas
  (`font_atlas_fill`, texels `0xAARRGGBB`) and `text_layout` (`"AB C"` at scale 1 gives 18 vertices; `'\n'` moves
  down 10 pixels per scale; other bytes outside 32 to 126 draw as `?`). Portable C11, tested in the host and
  big-endian lanes.
- **`apps/sprites`.** "Sprites and Text" (`HBKR00012`): Cg shaders with a `screen` uniform and a sampler; textures
  made in code, nearest sampling, alpha blending; a fixed scene of four tiles and five lines of text in a 640x400
  box centred on the screen. TTY: frame lines every 60 frames and
  `sprites: frame time avg <f> us, cpu avg <c> us over 600 frames`.
- **`tools/sprites-reference.py`.** `make` writes `docs/images/sprites-reference.png`; `check` samples every pixel
  of every character cell and every tile texel, 8644 points at any resolution, and ends
  `sprites-reference: 8644 passed, 0 failed`.
- **`tools/big-endian-lane.sh`.** Compiles with `-I engine/include`.

## Decisions
- Texels are `uint32_t` `0xAARRGGBB`, the A, R, G, B bytes the RSX reads on the big-endian PPU; vertices are floats.
  Nothing is swapped.
- Pixel coordinates go to clip space in the vertex shader (`screen = {2/W, -2/H, -1, 1}`), so whole-pixel sprites at
  whole-number scales sample texel centres exactly.
- The emulator test measures frame time over 120-frame windows and stops at 300 frames, inside the lane's 60 s limit.
- The lanes image on the owner's Mac now also has the cross compilers (outside the repo, see backlog).

## Deferred
- The scene is described twice, in `apps/sprites/source/scene.c` and `tools/sprites-reference.py` (`backlog.md`).
- `check` samples block centres, so a whole-picture shift by one pixel would pass (`backlog.md`).

## Lanes and results
- host: `bash tools/host-lane.sh` printed `host lane: 2 passed, 0 failed`.
- big-endian: `bash tools/big-endian-lane.sh` printed `big-endian lane: 2 passed, 0 failed`.
- ps3-emulator: `bash tools/ps3-emulator-lane.sh` printed `ps3-emulator lane: 4 passed, 0 failed`.
- The ticket's checks script printed `ALL CHECKS PASSED` for the implementer and the adversary.

## Owner's checks and results
Run by the main session in RPCS3 0.0.44-20772-5a561078 on the owner's Mac (firmware 4.93, Vulkan, 1280x720).
1. Picture: passed. Installed as `HBKR00012`, started from the game list; every character readable.
2. Screenshot check: passed. `sprites-reference: 8644 passed, 0 failed` on RPCS3's F12 screenshot.
3. Frame time: recorded. `29417 us, cpu avg 281 us` (first window, with start-up shader compiling), then
   `25263 us, cpu avg 50 us` over 600 frames: about 40 frames per second in RPCS3 on that Mac.
4. Exit with START: passed.
5. TTY: passed. `sprites: done after 1410 frames`.
6. Hello PS3 and First Triangle after the refactor: passed. Both reinstalled and started from the game list; First
   Triangle's screenshot gave `triangle-reference: 9 passed, 0 failed`; both exit on START.
7. Real PS3: skipped, not tested (HEN on the target PS3 is still an open question).

## Plan doc update
none
