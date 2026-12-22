---
status: approved
ticket: 035
base_sha: c0f3630
lanes: host, big-endian, switch-host, switch-ps3-emulator
round: 2
---
# 035: SDL2 by symbol, render part 2

## Goal
Finish the 2D renderer calls that ordinary SDL2 games use, on top of 034's wrappers and software renderer: rotated and
flipped copies, colour mod, points, lines and outlines, scale, logical size, viewport, clip rect and render targets.
The frames stay identical on x86-64 and in RPCS3.

## Non-goals
- Surfaces and `SDL_CreateTextureFromSurface`: ticket 036 (split off by the plan review).
- The float variants (`SDL_RenderCopyF`, ...), `SDL_RenderGeometry`, `SDL_RenderReadPixels`, `ADD`/`MOD`/`MUL` blending,
  linear filtering, integer scale.
- Events, timers, audio, files. Matching real SDL bit for bit (D24).

## New functions (15, added to `--sdl-list`; 36 in all)
`SDL_RenderCopyEx`, `SDL_SetTextureColorMod`, `SDL_QueryTexture`, `SDL_RenderDrawPoint`, `SDL_RenderDrawPoints`,
`SDL_RenderDrawLine`, `SDL_RenderDrawLines`, `SDL_RenderDrawRect`, `SDL_RenderDrawRects`, `SDL_RenderSetScale`,
`SDL_RenderSetLogicalSize`, `SDL_RenderSetViewport`, `SDL_RenderSetClipRect`, `SDL_SetRenderTarget`,
`SDL_GetRendererOutputSize`.

## Rules (written in `docs/translator.md`, implemented exactly)
034's rules stay: masked arguments, handles never reused, a stop with a message for anything unsupported.

**View.** The current view is a viewport (in target pixels), a scale (two `float`s) and an optional clip rect.
- A rect in the program's coordinates becomes a rect of whole target pixels: each edge is
  `viewport + floor(edge * scale + 0.5)`, computed in double and kept in 64 bits. An edge beyond +/-2^30 stops. 034's
  rules, sampling included, then apply to that pixel rect, with every subtraction in 64 bits. At scale 1 this is
  exactly 034's result.
- Drawing is clipped to target, viewport and clip rect. `RenderClear` ignores viewport and clip rect. For fills and
  copies, a NULL rect is the whole viewport in pixels.
- `SetScale(s0, s1)`: a NaN, an infinity, or a value of 0 or less stops.
- `SetViewport(rect)`: each field times the scale in force, rounded down. NULL is the whole target. A width or height
  of 0 or less leaves nothing to draw on.
- `SetClipRect(rect)`: each field times the scale in force, rounded down, relative to the viewport. NULL, or a negative
  width or height, turns clipping off. A width or height of 0 clips everything away.
- `SetLogicalSize(w, h)`: the box is worked out in integers. With a target of W by H, if `w * H >= h * W` it is `W` by
  `h * W / w`, otherwise `w * H / h` by `H`. The viewport is that box, at `((W - bw) / 2, (H - bh) / 2)`. Both scales
  are the fitting axis's `(float)W / w` or `(float)H / h`. The clip rect is not changed, and the bars are not drawn.
  If either side is 0, viewport and scale are reset. Otherwise a negative side stops.

**Render targets.** `SDL_TEXTUREACCESS_TARGET` textures and the `SDL_RENDERER_TARGETTEXTURE` flag are accepted.
- Entering a target texture sets the view to the whole texture, scale 1, no clip, every time. Only the screen's view
  is saved, and `SetRenderTarget(NULL)` restores it. Setting the target that is already set changes nothing.
- `SetRenderTarget` accepts a target texture of the same renderer, or NULL; anything else stops.
- Copying a texture onto itself stops, and so does `RenderPresent` while a target is set.
- Destroying the current target goes back to the screen.

**`RenderCopyEx`.** Arguments: renderer, texture, src, dst in `x0`-`x3`, angle in degrees clockwise in `d0`, centre in
`x4`, flip in `w5` (0 to 3; anything else stops).
- The pixel rect (`w` by `h` pixels) and the clipped source are found as in `RenderCopy`. The centre is relative to
  dst, times the scale; NULL is the middle of the pixel rect.
- Rotation happens in the program's coordinates, as in SDL. For a target pixel, `dx` and `dy` are its centre's offset
  from the rotation centre, in pixels. Then `u = cx + cos * dx + sin * dy * (sx / sy)` and
  `v = cy - sin * dx * (sy / sx) + cos * dy`, with the ratios exactly 1 when `sx == sy`.
- The pixel is drawn when `0 <= u < w` and `0 <= v < h`. It samples column `floor(u)` and row `floor(v)`, flipped as
  `w - 1 - column` and `h - 1 - row`, by 034's formula.
- Angle 0 without flips gives exactly `RenderCopy`'s pixels.
- Only the rotated rect's bounding box, clipped to the view, is scanned.
- Sine and cosine are the runtime's own: subtract `90 * k` with `k` in 64 bits (so multiples of 90 are exact), then a
  fixed polynomial in double, using only + - * /. libm is never used, because its last bit differs between hosts. A
  non-finite angle, or one beyond 1e12 degrees, stops.

**Points, lines, outlines.**
- A point is a 1x1 rect, so a scale above 1 makes it a block. Below 1 some points and lines round to nothing, as thin
  rects do; the docs say so.
- A line steps from start to end, never swapped. x is the major axis when `|dx| >= |dy|`. `d` starts at
  `2 * minor - major`. When `d >= 0`, step both axes and add `2 * (minor - major)`; otherwise step the major axis and
  add `2 * minor`. Each step is one point, both ends included. A coordinate beyond +/-16384 stops.
- `DrawLines` draws the first point, then each segment without its start. With 3 points or more, the last segment
  leaves out its end if that equals the first point. `DrawLine` is always drawn whole.
- `DrawRect` draws each outline pixel once: the top row, the bottom row if `h > 1`, and the left and (if `w > 1`)
  right columns between them. A width or height of 0 or less draws nothing. NULL is the outline of the viewport
  measured in the program's units: the nearest whole number when its edge falls exactly on the viewport's end,
  otherwise rounded down (amended after code review round 1).
- `DrawPoints`, `DrawLines` and `DrawRects`: a null array stops. A count below 1 draws nothing, and so does a
  `DrawLines` count of 1.

**Queries and mods.**
- `QueryTexture` and `GetRendererOutputSize` skip each NULL out pointer and store the others little-endian.
  `GetRendererOutputSize` gives the current target's size.
- `SetTextureColorMod`: each source channel is `c * mod / 255` before blending, as 034's alpha mod.

## Acceptance criteria (testable)
- [ ] The 15 functions are on `--sdl-list`, documented by name in `docs/translator.md`, and follow the rules above.
- [ ] A new Switch program written for this project, `tests/switch/sdlview`, calls all 15 and draws 120 frames,
      animated by frame number only. It includes: rotation at 0, 90 and in-between angles, both flips, off-centre
      rotation; blended polylines and outlines; a logical size that letterboxes; a viewport with a clip rect; a scaled
      target texture drawn to the screen, redrawn each frame with a clip set on it; `QueryTexture` with NULL
      pointers; arguments whose upper register bits are not clean.
- [ ] `tests/switch-host/xlat_sdlview` and `tests/switch-ps3-emulator/sdlview_frames` print the same frame hashes
      (034's checkpoints, through its `frames.h`). The two expected files are byte-identical.
- [ ] `apps/sdlrender` builds either program (`SDLRENDER_PROGRAM=sdlview`; the default stays `sdlrender`), each with its
      own `APPID` and `CONTENTID`. No new app. The Makefile's note says to run `make clean` when switching.
- [ ] Host unit test `tests/host/sdl_view_test.c` checks known pixels worked out by hand from the rules:
  - 90, 180 and 270 degree copies (a 3x2 rect included), each flip, angle 0 equal to `RenderCopy`, and a 90 degree
    copy at scale (2, 1);
  - a line of slope 1/2 in both directions, a one-point line, a joint, a closed polyline and an outline with `BLEND`;
  - rects at scale 2 and 1.5;
  - the letterbox boxes of 854x480 and 640x480;
  - a clip inside a viewport, clip sizes of 0 and -1;
  - a clip and a scale set on a target that are gone on re-entry, with the screen's view restored;
  - colour mod, both queries with NULL pointers, and each stop in a child process.
- [ ] The same test passes in the big-endian lane as `tests/big-endian/sdl_view_test.c` (it includes the host source),
      with the same expected file, so byte order and sine are checked without RPCS3.
- [ ] Every existing expected output is unchanged, `sdlrender`'s hashes included.

## Plan review triage
Round 1 (`00-plan-review.md`, PLAN_CHANGES: 4 majors, 11 minors, 2 nits). All accepted:
- 1 to 3: the target view resets, rotation in program coordinates, the integer letterbox box.
- 4: a rule for each render function above. Its surface items go to 036.
- 5 to 8, 12, 16, 17: the line, joint and edge rules, the angle limit, 64-bit edges, the bounding box, the docs note
  and the package IDs.
- 9, 10: `checks.sh` strips comments before its libm check and compares the big-endian expected file.
- 11, 13, 14: about surfaces, so they go to 036.
- 15: split. 035 has the 15 render functions; 036 has the 13 surface functions and `SDL_CreateTextureFromSurface`.

## Files in scope
- `translator/recomp.py` (the list only), `translator/runtime/sdl.c`; `guest.h` for declarations.
- `tests/switch/sdlview/`, `tests/switch-host/xlat_sdlview/`, `tests/switch-ps3-emulator/sdlview_frames/`,
  `tests/host/sdl_view_test.c`, `tests/big-endian/sdl_view_test.c`, each with its `.expected`.
- `tests/host/sdl_wrappers_test.c` and `.expected`: only where a case tested a stop that is now supported. The report
  lists each such change.
- `tests/switch-ps3-emulator/sdlrender_frames/Makefile`: names its program (added after code review round 1).
- `apps/sdlrender/`, `docs/translator.md`, `docs/sdlrender.md`.
- At close, the main session: `.pipeline/backlog.md`, the summary, `docs/plan.md`.

## Steps
1. Refactor `sdl.c` around a target (pixels, size) and a view, with `sdlrender`'s hashes unchanged.
2. Add the functions, with the unit test growing alongside.
3. Add the program, its two lane tests and the app's `SDLRENDER_PROGRAM`.
4. Docs, then `checks.sh` once.

## Edge cases
- Host independence: no libm, no contraction (guest.h requires ISO C), and no float-to-int conversion out of range.
- Float arguments: `s0` and `s1` are the low 32 bits of `cpu->v[0][0]` and `cpu->v[1][0]`; `d0` is `cpu->v[0][0]`.
- Destroying a renderer, or quitting, with a target set.

## Lanes and checks
`checks.sh` runs once in the lanes container and must end with "ALL CHECKS PASSED": files; unchanged outputs and
`regenerate.sh`; the program's library calls; the host, switch-host and big-endian lanes; RPCS3 headless for
`sdlview_frames`, `sdlrender_frames` and `breakout_frames`; the package build; personal-data and scope scans.

## Checks for the owner
None required.
