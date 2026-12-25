---
status: done
base_sha: 042612d
rounds: 1 of 3
---
# 048: SDL2 windows of any size

**Goal:** a translated SDL2 game opens the window it asks for, not only 1280x720.

## What changed
- **Windows from 1x1 to 1920x1080**, also resized while the game runs. `SDL_CreateWindow(..., 640, 480, 0)` stopped the program before; now its frame fills the screen.
- **Fullscreen, display modes and size events** work as in SDL 2.28.5 on the Switch: 8 more SDL calls, 150 in all. More than 1920x1080 stops with a message.
- **The picture:** the software renderer draws at the window's size, and the RSX stretches the frame to the screen. A 4:3 window is stretched to 16:9, as a Switch does by
  libnx's source. A port that is built with `SDLRENDER_KEEP_SHAPE=1` keeps the shape, with black bars.
- **`sdlwindow`** (`HSDL00048`) shows six window sizes one after the other.
- 1280x720 takes the same path as before: same frames, same speed.

## Decisions
- One new host hook, `rt_sdl_host_window`. A program without it still takes 1280x720 only.
- The deviations from SDL are listed in `docs/translator.md`. The largest: a logical size's box is worked out in integers (035), so a side can differ by one pixel.
- Pad buttons as keys is a ticket of its own (050).

## Deferred (backlog, "From 048")
- Speed at 1920x1080 on a real PS3, and how a Switch really shows a 4:3 window.

## Lanes and results
- `tools/checks.sh 048-sdl2-windows`, complete, ended ALL CHECKS PASSED in 28 minutes: host 59 passed, switch-host 14, big-endian 42, ps3-emulator 14,
  switch-ps3-emulator 12, 0 failed.
- 300 random call sequences by the implementer and 500 by the reviewer were compared with SDL's own code. They differ only where the docs say so.
- Not tested: the RSX's stretch, filter and bars (no lane sees them), a real PS3.

## Owner's checks and results
Open at the close, as in 044. Handed over 2026-12-25: SDL2 window test 01.01 (stretched) and 01.02 (shape kept), SDL2 colour test 01.01, Starfall 01.02.
1. `sdlwindow` 01.01: the thin white frame touches all four edges in every part. In the 640x480, 800x600 and 320x240 parts the circle is wider than high:
2. `sdlwindow` 01.02: the circle is round in every part, with black bars at the sides where the window is 4:3:
3. In the 640x480 part the grid lines look even:
4. `sdlcolours`: nothing but the white square changes when it comes or goes:
5. `starfall`: looks as before:

## Plan doc update
The online doc gets the same changes as `docs/plan.md`: this ticket's row and "Where we are".
