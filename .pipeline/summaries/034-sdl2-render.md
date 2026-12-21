---
status: done
base_sha: 1d4205e
rounds: 1 of 3
---
# 034: SDL2 by symbol, video and render (part 1)

**Goal:** a Switch program that draws with SDL2's 2D renderer runs translated, with the same frames on x86-64 and in
RPCS3. This is the first SDL2 ticket.

## What changed
- `recomp.py`: an SDL list of 21 functions (`--sdl-list`). For `--nx-map` programs, calls to these go to
  `rt_sdl_SDL_<name>`. SDL2's own code, EGL and Mesa are never translated.
- `translator/runtime/sdl.c`:
  - Windows, renderers and textures are guest handles in a table that never reuses them, and a destroyed handle
    stops the program.
  - Every argument is masked to its C type.
  - A software renderer written for this project: clear, fill and fill-rects with blending, alpha mod, and
    `RenderCopy`, which clips the source, samples nearest-neighbour in 64 bits and clips the destination.
  - Texture updates, and locks with partial rects, for ABGR8888 and ARGB8888.
  - It presents through 026's framebuffer hook.
- Tests:
  - `tests/switch/sdlrender`, written for this project and linked with devkitPro's SDL2 portlib;
  - `xlat_sdlrender` (switch-host) and `sdlrender_frames` (RPCS3 headless), whose expected files are identical;
  - the host unit test `sdl_wrappers_test`.
- `apps/sdlrender`, a PS3 program and package that reuses Breakout's frame upload by file list. `engine/` is
  unchanged.
- Docs: `docs/translator.md` "SDL2 video and render (034)", `docs/sdlrender.md`, and rows in `docs/third-party.md`
  for SDL2 (zlib), Mesa EGL and glapi (MIT), libdrm_nouveau (MIT) and libstdc++.

## Decisions
- D24: the SDL wrappers draw with this project's own software renderer, not PSL1GHT's SDL 2.0.13. The frames are
  the same on every lane, the renderer's rules are documented, and the result does not match real SDL bit for bit.
- Unsupported or invalid uses stop the program with a message, never draw a wrong picture.

## Deferred
- Part 2 (035): surfaces, `RenderCopyEx`, logical size and scaling, render targets, lines and points.
- Then events and controllers, timers, audio, files.
- Dropping library data the program never references from the generated C.
- Unit tests with garbage in the upper bits of more arguments.

## Lanes and results
- checks.sh failed once, on its docs-name check only; the docs were fixed. The reviewer's run afterwards printed ALL
  CHECKS PASSED. It covered:
  - the full host lane (40) and the full switch-host lane (4);
  - RPCS3 headless for `sdlrender_frames` and `breakout_frames`;
  - `regenerate.sh`, `make pkg`, the scope and personal-data scans.
- The main session's fix for the review's minor (a stop on a texture buffer the guest freed) passes
  `sdl_wrappers_test`, `xlat_sdlrender` and a ppu-gcc build.

## Owner's checks and results
- None required. Optional: install `apps/sdlrender`'s package in RPCS3 and watch the animation.

## Plan doc update
The Claude Docs connector cannot be reached from this session, so the doc was not updated. Make these changes there
(the same ones are in `docs/plan.md`):
- 29 tickets; D24.
- Status board: a 034 row, Done.
- "Where we are": 034's sentence. "Done": 034 closed after one round. "In progress": nothing.
- "Next": 035, SDL2 render part 2, and the rest of SDL2.

The changes listed in earlier summaries (005, 013, 016 to 019, 020 to 033) are also still to make.
