---
status: done
base_sha: c0f3630
rounds: 2 of 3
---
# 035: SDL2 by symbol, render part 2

**Goal:** the rest of the 2D renderer calls that ordinary SDL2 games use, with the same frames on x86-64 and in RPCS3.

## What changed
- `recomp.py --sdl-list`: 15 more functions, 36 in all.
- `translator/runtime/sdl.c`, now built around a target and a view:
  - `RenderCopyEx` (any angle, flips, centre), with the runtime's own sine and cosine, never libm's;
  - points, lines and outlines that draw each joint and corner once;
  - scale, logical size, viewport and clip rect;
  - render-target textures; colour mod; `QueryTexture` and `GetRendererOutputSize`.
- Tests: `tests/switch/sdlview` with `xlat_sdlview` (switch-host) and `sdlview_frames` (RPCS3 headless), whose expected
  files are identical; the unit test `sdl_view_test` in the host and big-endian lanes.
- `apps/sdlrender` builds either program (`SDLRENDER_PROGRAM=sdlview`); the default is unchanged.
- Docs: the rules in `docs/translator.md`, and `docs/sdlrender.md`.

## Decisions
- The plan review split the first draft: surfaces are ticket 036.
- As in SDL 2.28.5, entering a target texture resets its view, and rotation happens before the scale.
- `DrawRect(NULL)` measures the viewport to the nearest whole unit when that ends exactly on the viewport's edge. The
  first rule, always rounding down, lost a side at sizes such as 1920x1200 (the code review's major).

## Deferred
- 036: surfaces and `SDL_CreateTextureFromSurface`.
- The float variants, `RenderGeometry`, `RenderReadPixels`, other blend modes, linear filtering, integer scale.

## Lanes and results
- checks.sh printed ALL CHECKS PASSED three times: the implementer's run, the reviewer's, and the main session's after
  the fixes. It covers the full host, big-endian and switch-host lanes, RPCS3 headless for `sdlview_frames`,
  `sdlrender_frames` and `breakout_frames`, `regenerate.sh`, the package build and the scans.
- 034's frame hashes are unchanged.
- The reviewer's second renderer, written from the rules, matched over about 34,500 random calls (pixels almost exactly
  on a turned edge or a texel edge left out). That was before the fixes, which were not reviewed again: the main
  session made them, with a test for each change in behaviour.
- The normal (non-test) `sdlview` package builds but was not run.

## Owner's checks and results
- None required.

## Plan doc update
The Claude Docs connector has not been reachable from this session, so the doc was not updated. Make these changes there
(the same ones are in `docs/plan.md`):
- 30 tickets. Status board: a 035 row, Done.
- "Where we are": 035's sentence. "Done": 035 closed after two rounds. "In progress": nothing.
- "Next": 036, SDL2 surfaces, and the rest of SDL2.

The changes listed in earlier summaries (005, 013, 016 to 019, 020 to 034) are also still to make.
