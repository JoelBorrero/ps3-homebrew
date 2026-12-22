---
status: draft
ticket: 035
base_sha: c0f3630
lanes: host, big-endian, switch-host, switch-ps3-emulator
round: 1
---
# 035: SDL2 by symbol, render part 2 and surfaces

## Goal
Finish the 2D drawing calls that ordinary SDL2 games use, on top of 034's wrappers and software renderer: rotated and
flipped copies, colour mod, points, lines and outlines, scale, logical size, viewport, clip rect, render targets, and
32-bit surfaces. The frames stay identical on x86-64 and in RPCS3.

## Non-goals
- `SDL_LoadBMP` and `SDL_RWops` (files), `SDL_BlitScaled`, `SDL_ConvertSurface*`, palettes, any depth but 32, RLE.
- The float variants (`SDL_RenderCopyF`, ...), `SDL_RenderGeometry`, `SDL_RenderReadPixels`, `ADD`/`MOD`/`MUL` blending,
  linear filtering, integer scale.
- Events, timers, audio (later tickets). Matching real SDL bit for bit (D24).

## New functions (29, added to `--sdl-list`)
- Render: `SDL_RenderCopyEx`, `SDL_SetTextureColorMod`, `SDL_QueryTexture`, `SDL_RenderDrawPoint`, `SDL_RenderDrawPoints`,
  `SDL_RenderDrawLine`, `SDL_RenderDrawLines`, `SDL_RenderDrawRect`, `SDL_RenderDrawRects`, `SDL_RenderSetScale`,
  `SDL_RenderSetLogicalSize`, `SDL_RenderSetViewport`, `SDL_RenderSetClipRect`, `SDL_SetRenderTarget`,
  `SDL_GetRendererOutputSize`, `SDL_CreateTextureFromSurface`.
- Surfaces: `SDL_CreateRGBSurface`, `SDL_CreateRGBSurfaceWithFormat`, `SDL_FreeSurface`, `SDL_LockSurface`,
  `SDL_UnlockSurface`, `SDL_FillRect`, `SDL_MapRGB`, `SDL_MapRGBA`, `SDL_SetColorKey`, `SDL_SetSurfaceBlendMode`,
  `SDL_SetSurfaceAlphaMod`, `SDL_SetSurfaceColorMod`, `SDL_UpperBlit` (what `SDL_BlitSurface` expands to).

## Rules (written in `docs/translator.md`, implemented exactly)
034's rules stay: masked arguments, handles never reused, a stop with a message for anything unsupported.

**View.** Each target (the screen, and each target texture) has its own view: viewport, scale, logical size and clip
rect. It starts as the whole target, scale 1, no clip. `SDL_SetRenderTarget` switches views and keeps both.
- A rect in the program's coordinates becomes a rect of whole target pixels: each edge is
  `viewport + floor(edge * scale + 0.5)`, computed in double. Then 034's rules (sampling included) apply to that pixel
  rect. With scale 1 this is exactly 034's result.
- Drawing is clipped to target, viewport and clip rect. `SDL_RenderClear` ignores viewport and clip rect.
  A NULL rect means the whole viewport.
- `SetViewport` and `SetClipRect` rects are multiplied by the scale in force when they are set, rounded down.
  The clip rect is relative to the viewport. A NULL viewport is the whole target; a NULL clip rect turns clipping off.
- `SetScale` takes two `float`s (`s0`, `s1`). A NaN, an infinity, or a value of 0 or less stops.
- `SetLogicalSize(w, h)`: scale is `min(W/w, H/h)` on both axes, and the viewport is the centred box of
  `floor(w * scale)` by `floor(h * scale)` pixels. (0, 0) resets viewport and scale. The bars are not drawn.

**`RenderCopyEx`.** Arguments: renderer, texture, src, dst in `x0`-`x3`, angle in degrees clockwise in `d0`, centre in
`x4`, flip in `w5`.
- The pixel rect and the clipped source are found as in `RenderCopy`. The centre (NULL: the middle of dst) is
  relative to dst and scaled.
- For each target pixel, its centre is rotated back by the angle around the rotation centre. If it falls inside the
  pixel rect, the column and row it falls in (after the flips) are sampled by 034's formula.
- Angle 0 without flips gives exactly `RenderCopy`'s pixels.
- Sine and cosine are the runtime's own: reduce the angle to a quadrant (exact at multiples of 90 degrees), then a
  fixed polynomial in double, using only + - * /. libm is never used, because its last bit differs between hosts.
  A non-finite angle, or one beyond 1e6 degrees, stops.

**Points, lines, outlines.** A point is a 1x1 rect, so a scale above 1 makes it a block. A line is Bresenham's in the
program's coordinates, both ends included. In `DrawLines` each joint is drawn once, and a closing point equal to the
first is not drawn again. In `DrawRect` each outline pixel is drawn once; NULL is the viewport's outline. This matters
with `BLEND`. A line coordinate beyond +/-16384 stops.

**Colour mod.** Each source channel is `c * mod / 255` before blending, as 034's alpha mod.

**Render targets.** `SDL_TEXTUREACCESS_TARGET` textures and the `SDL_RENDERER_TARGETTEXTURE` flag are accepted.
- `SetRenderTarget` accepts a target texture of the same renderer, or NULL.
- Copying a texture onto itself stops, and so does `SDL_RenderPresent` while a target is set.
- Destroying the current target goes back to the screen.

**Surfaces.** The guest reads `SDL_Surface` and `SDL_PixelFormat` directly, so both are real little-endian guest
structs with the portlib's 64-bit layout.
- The struct offsets are checked at build time by `_Static_assert`s on `offsetof` in the test program.
- Four formats: ARGB8888, ABGR8888, XRGB8888, XBGR8888. `CreateRGBSurface` maps depth 32 and the masks to one of them;
  all-zero masks mean XRGB8888. One shared `SDL_PixelFormat` block per format.
- Pixels are zeroed guest memory, read and written there on every call, because the guest may write them directly.
  The runtime uses its own record of size and address. It stops if the guest changed `w`, `h`, `pitch` or `pixels`.
- An X format reads as alpha 255, and blits write its X byte as 0. `FillRect` writes the colour value as given.
- A new surface's blend mode is `BLEND` for the formats with alpha and `NONE` for the X formats.
- `UpperBlit` clips the source to its surface and moves the destination by the same amount (unlike `RenderCopy`),
  then clips to the destination surface and moves the source back. It ignores dst's `w` and `h`, and writes the final
  rect back to `dstrect` when it is not NULL (`w` and `h` 0 when nothing is drawn). Blending is 034's formula, after
  the colour and alpha mods. Blitting a surface to itself stops.
- The colour key compares the pixel without its alpha bits; matching pixels are skipped.
- `CreateTextureFromSurface` makes a static texture with the same pixels (keyed pixels become alpha 0), and copies the
  mods and the blend mode (`BLEND` if there is a colour key).
- `FreeSurface(NULL)` does nothing. Freeing releases the pixels with 034's checked release; the struct's block is never
  reused, and later uses stop.

## Acceptance criteria (testable)
- [ ] The 29 functions are on `--sdl-list`, documented by name in `docs/translator.md`, and follow the rules above.
- [ ] A new Switch program written for this project, `tests/switch/sdlsurface`, calls all 29 and draws 120 frames,
      animated by frame number only. It includes: rotation at 0, 90 and in-between angles, both flips, off-centre
      rotation; blended polylines and outlines; a logical size that letterboxes; a viewport with a clip rect; a
      scaled target texture drawn to the screen; direct pixel writes through `surface->pixels`; colour-keyed, blended
      and partly off-surface blits; arguments whose upper register bits are not clean.
- [ ] `tests/switch-host/xlat_sdlsurface` and `tests/switch-ps3-emulator/sdlsurface_frames` print the same frame hashes
      (checkpoints as in 034, through its `frames.h`). The two expected files are byte-identical.
- [ ] `apps/sdlrender` builds either program (`SDLRENDER_PROGRAM=sdlsurface`; the default stays `sdlrender`). No new app.
- [ ] Host unit test `tests/host/sdl_surface_test.c` checks known pixels, worked out by hand from the rules: 90, 180 and
      270 degree copies, each flip, angle 0 equal to `RenderCopy`, a line, a joint and an outline with `BLEND`, scale 2
      and scale 1.5 rects, the letterbox viewport, clip in viewport, view kept per target, each surface format's
      bytes, key, mods, blit clipping and the rect written back, and each stop in a child process.
- [ ] The same test passes in the big-endian lane as `tests/big-endian/sdl_surface_test` (it includes the host
      source), so the byte order and the sine are checked without RPCS3.
- [ ] Every existing expected output is unchanged, `sdlrender`'s hashes included.

## Files in scope
- `translator/recomp.py` (the list only), `translator/runtime/sdl.c`; `guest.h` for declarations.
- `tests/switch/sdlsurface/`, `tests/switch-host/xlat_sdlsurface/`, `tests/switch-ps3-emulator/sdlsurface_frames/`,
  `tests/host/sdl_surface_test.c`, `tests/big-endian/sdl_surface_test*`, each with its `.expected`.
- `tests/host/sdl_wrappers_test.c` and `.expected`: only where a case tested a stop that is now supported. The report
  lists each such change.
- `apps/sdlrender/`, `docs/translator.md`, `docs/sdlrender.md`.
- At close, the main session: `.pipeline/backlog.md`, the summary, `docs/plan.md`.

## Steps
1. Refactor `sdl.c` around a target (pixels, size) and a view, with `sdlrender`'s hashes unchanged.
2. Add the render functions, then the surfaces, with the unit test growing alongside.
3. Add the program, its two lane tests and the app's `SDLRENDER_PROGRAM`.
4. Docs, then `checks.sh` once.

## Edge cases
- Overflow: rect edges in 64 bits or double, and clamped before conversion to `int32_t`.
- Host independence: no libm, no contraction (guest.h requires ISO C), and no float-to-int conversion out of range.
- Destroying a renderer or quitting with a target set; surfaces survive `SDL_Quit`.

## Lanes and checks
`checks.sh` runs once in the lanes container and must end with "ALL CHECKS PASSED": files; unchanged outputs and
`regenerate.sh`; the program's library calls; the host, switch-host and big-endian lanes; RPCS3 headless for
`sdlsurface_frames`, `sdlrender_frames` and `breakout_frames`; the package build; personal-data and scope scans.

## Checks for the owner
None required.
