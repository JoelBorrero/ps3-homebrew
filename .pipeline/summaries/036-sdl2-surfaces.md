---
status: done
base_sha: 5811f59
rounds: 1 of 3
---
# 036: SDL2 by symbol, surfaces

**Goal:** 32-bit SDL surfaces for translated programs, with the same results on x86-64 and in RPCS3.

## What changed
- `recomp.py --sdl-list`: 14 more functions, 50 in all.
- `translator/runtime/sdl.c`:
  - `SDL_Surface` and `SDL_PixelFormat` are real little-endian guest structs, so programs read fields and pixels
    directly. Four 32-bit formats.
  - Fills, colour key, mods, `NONE` and `BLEND` blits with SDL's clipping, self-blits, and textures from surfaces.
  - `SDL_CreateTexture` also takes the two X formats.
  - Handles: a hash table for lookup, and reuse of a destroyed handle after 1,024 more of its kind were destroyed.
- `translator/runtime/libc.c`: marks the heap blocks the runtime owns; the guest's `free` or `realloc` of one stops.
- Tests: `tests/switch/sdlsurface` with `xlat_sdlsurface` (switch-host) and `sdlsurface_frames` (RPCS3 headless), whose
  expected files are identical; the unit test `sdl_surface_test` in the host and big-endian lanes.
- `apps/sdlrender` builds it with `SDLRENDER_PROGRAM=sdlsurface`.
- Docs: the rules, limits and deviations in `docs/translator.md`, and `docs/sdlrender.md`.

## Decisions
- A blit from an X format compares the X byte with the colour key, as SDL does.
- Deviations from SDL are listed in `docs/translator.md`: among them, alpha after a `BLEND` blit from an X format with an
  alpha mod.

## Deferred (backlog, "From 036")
- Blit speed, the vector `ADD` and `SHL` forms, a larger heap.

## Lanes and results
- checks.sh printed ALL CHECKS PASSED twice: the implementer's run and the reviewer's. It covers the full host,
  big-endian and switch-host lanes, RPCS3 headless for `sdlsurface_frames`, `sdlview_frames` and `sdlrender_frames`,
  `regenerate.sh`, the package build and the scans.
- The reviewer also passed `breakout_frames` and `nxhello_frames` in RPCS3 headless, for the change to `libc.c`.
- Against SDL 2.28.5's own code, 20,000 random cases: rects, keyed pixels, `NONE` blits, fills and mapped colours are
  equal, the X byte left out; `BLEND` colours differ by at most 2.
- After the review only docs and a Makefile comment changed; the checks were not run again.
- 034's and 035's frame hashes are unchanged.
- Not tested: the normal (non-test) package was built but not run; blit speed on a PS3 or in RPCS3; reuse of renderer
  handles on its own; SDL calls from two threads.

## Owner's checks and results
- None required.

## Plan doc update
The Claude Docs connector has not been reachable from this session, so the doc was not updated. Make these changes there
(the same ones are in `docs/plan.md`):
- 31 tickets. Status board: a 036 row, Done.
- "Where we are": 036's sentence. "Done": 036 closed after one round. "In progress": nothing.
- "Next": SDL2 events, controllers and timers, and the rest of SDL2.

The changes listed in earlier summaries (005, 013, 016 to 019, 020 to 035) are also still to make.
