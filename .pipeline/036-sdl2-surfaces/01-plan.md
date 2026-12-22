---
status: approved
ticket: 036
base_sha: 5811f59
lanes: host, big-endian, switch-host, switch-ps3-emulator
round: 1
---
# 036: SDL2 by symbol, surfaces

## Goal
32-bit `SDL_Surface`s for translated programs: create them, read and write their pixels directly, fill, blit with
colour key, mods and blending, and turn them into textures. The results are the same on x86-64 and in RPCS3.

## Non-goals
- `SDL_LoadBMP` and `SDL_RWops` (files), `SDL_BlitScaled`, `SDL_ConvertSurface*`, `SDL_SetClipRect`, the surface
  getters, `SDL_CreateRGBSurfaceFrom`, palettes, any depth but 32, RLE, blend modes other than `NONE` and `BLEND`.
- SDL_image and SDL_ttf. Matching real SDL's blending bit for bit (D24).

## New functions (14, added to `--sdl-list`; 50 in all)
`SDL_CreateRGBSurface`, `SDL_CreateRGBSurfaceWithFormat`, `SDL_FreeSurface`, `SDL_LockSurface`, `SDL_UnlockSurface`,
`SDL_FillRect`, `SDL_MapRGB`, `SDL_MapRGBA`, `SDL_SetColorKey`, `SDL_SetSurfaceBlendMode`, `SDL_SetSurfaceAlphaMod`,
`SDL_SetSurfaceColorMod`, `SDL_UpperBlit` (what the `SDL_BlitSurface` macro names), `SDL_CreateTextureFromSurface`.

## Rules (written in `docs/translator.md`, implemented exactly)
034's and 035's rules stay: masked arguments, and a stop with a message for anything unsupported or invalid (a NULL
surface included, unless a rule says otherwise). Functions that return an `int` return 0.

**Formats.** Four, all 4 bytes a pixel. In guest memory: ARGB8888 (`0x16362004`) is B, G, R, A; ABGR8888
(`0x16762004`) is R, G, B, A; XRGB8888 (`0x16161804`) is B, G, R, X; XBGR8888 (`0x16561804`) is R, G, B, X.
- An X byte reads as alpha 255. Blits write it as 0 in every pixel they do not skip (SDL sometimes leaves another
  value: a documented deviation). `FillRect` writes the whole colour value as given.
- `CreateTexture` accepts the two X formats too. Such a texture's alpha is 255 whenever it is sampled, whatever was
  stored: a new one, an updated one and a target drawn with alpha 0 included.

**The structs.** The guest reads `SDL_Surface` and `SDL_PixelFormat` directly, so both are little-endian guest structs
with the portlib's layout (offsets in the backlog, "From 035").
- `SDL_PixelFormat`: one block per format, made on first use and never freed. `BitsPerPixel` 32, `BytesPerPixel` 4, the
  masks, shifts and losses of the format (for X formats: `Amask` 0, `Ashift` 0, `Aloss` 8), `refcount` the number of
  live surfaces with that format, `palette` and `next` 0.
- `SDL_Surface`: `flags` 8 (`SDL_SIMD_ALIGNED`, as on a Switch) with pixels and 0 without, so `SDL_MUSTLOCK` is false; `format`, `w`, `h`, `pitch` `w * 4`, `pixels`,
  `clip_rect` the whole surface, `refcount` 1, everything else 0. (`map` and a
  format's `next` are not 0 in SDL: documented deviations; both are private.)
- The runtime keeps its own record of format, size and pixel address. Every call on a surface stops if the guest
  changed `format`, `w`, `h`, `pitch`, `pixels` or `clip_rect`. `userdata` is the guest's.
- Pixels are a zeroed guest heap block. Every call reads and writes them there, so direct guest writes always count.

**Create and free.**
- `CreateRGBSurface(flags, w, h, depth, R, G, B, A)`: flags ignored; depth 32 only. The masks must be one of the four
  formats' masks; if R, G and B are all zero the format is XRGB8888, whatever A is, as in SDL.
- `CreateRGBSurfaceWithFormat(flags, w, h, depth, format)`: one of the four formats; flags and depth ignored.
- Sides from 0 to 16384. With a side of 0, `pixels` is NULL and fills and blits do nothing. Running out of guest heap
  stops, with the size asked for in the message. The docs give the real limits of the 32 MiB heap and its power-of-two
  blocks: 7 surfaces of 1280x720, 3 of 1920x1080, and at most 16 MiB of pixels in one.
- A new surface has colour and alpha mods 255, no colour key, and blend mode `BLEND` for the formats with alpha, `NONE`
  for the X formats.
- `FreeSurface(NULL)` does nothing. Otherwise `refcount` goes down by 1 in the guest's struct
  (subtracted unsigned), and the surface is freed
  when the result is 0 or less. A locked surface is freed too.
- Surfaces do not need `SDL_Init` and outlive `SDL_Quit`.

**Lock.** `LockSurface` adds 1 to `locked`; `UnlockSurface` takes 1 off unless it is 0 already.

**Colours.** `MapRGB(format, r, g, b)` puts the bytes at the format's shifts, with alpha 255 for the formats with alpha
and 0 in an X byte. `MapRGBA` uses the given alpha, and drops it for the X formats. The format pointer must be one of
the four blocks. The result is a `Uint32` in `w0`.

**`FillRect(dst, rect, color)`.** NULL is the whole surface. A rect is clipped to the surface; zero or negative sizes
fill nothing. The pixels get `color` as it is, with no blending. The given rect is not changed. A locked surface is
accepted, as in SDL.

**`SetColorKey(surface, flag, key)`.** Flag 0 turns the key off; any other flag (`SDL_RLEACCEL` included) turns it on.
- In `UpperBlit`, a pixel of an alpha format matches when its R, G and B bits equal the key's. A pixel of an X format
  matches when all 32 bits do, so the X byte counts.
- In `CreateTextureFromSurface`, R, G and B are compared for all four formats.

**`UpperBlit(src, srcrect, dst, dstrect)`,** in 64 bits, in this order (SDL 2.28.5's):
1. Source: `srcrect`, or the whole surface. For x: if it is below 0, `w` shrinks by that amount, the destination's x
   moves right by it, and x becomes 0; then `w` is at most `src->w - x`. The same for y.
2. Destination: only `x` and `y` of `dstrect` count (NULL: 0, 0). If x is below 0, `w` shrinks, the source's x moves
   right and the destination's x becomes 0; then `w` is cut at the destination's right edge. The same for y.
3. If `dstrect` is not NULL, the moved x and y are written back, with the final `w` and `h`, or 0 and 0 if either is 0
   or less.
4. For each pixel: skip it if it matches the key. Read R, G, B, A; multiply by the colour and alpha mods
   (`c * mod / 255`); then 034's `NONE` or `BLEND` formula on the destination's R, G, B, A.
- A surface may be blitted to itself: the result is as if the clipped source had been copied first.
- `srcrect` is read before `dstrect` is written, so one rect may serve as both.
- Blitting from or to a locked surface stops.

**`CreateTextureFromSurface(renderer, surface)`.** A static texture of the same size, sides 1 to 4096.
- Its format is the surface's, except that with a colour key XRGB8888 gives ARGB8888 and XBGR8888 gives ABGR8888. `QueryTexture` reports it, and
  `UpdateTexture` expects it.
- Pixels are copied without mods; pixels that match the key get alpha 0 and keep their colour.
- The mods are copied. The blend mode is `BLEND` if there is a colour key, otherwise the surface's.
- A locked surface is accepted. The surface is not changed.

**Handles.** Surfaces join 034's table.
- Lookup becomes constant-time: a host hash table from address to entry index. It and the reuse queues hold indexes,
  never pointers, because the table moves when it grows. `sdl_find` keeps its present form (`sdl_view_test` uses it).
- A destroyed handle (any kind) is reused only after 1,024 more handles of its kind were destroyed, oldest first. Its
  entry, its guest block and its address then serve a new object, with the block zeroed. Until then, any use of it stops
  as before. So a program that makes surfaces and textures every frame uses bounded memory. The docs say that a
  handle older than that can reach a newer object without a stop.
- `SDL_Quit` destroys windows, renderers and textures by kind, and leaves surfaces alone.

**Blocks the runtime owns.** `libc.c` marks the heap blocks behind handles, surfaces, their pixels, format blocks, texture
lock buffers and the error string, in a spare bit of `c_heap_cls`. The guest's `free` or `realloc` of a marked block
stops ("bad free", "bad realloc"). Releasing a block clears the mark. Ordinary allocation is unchanged.

## Acceptance criteria (testable)
- [ ] The 14 functions are on `--sdl-list`, documented by name in `docs/translator.md`, and follow the rules above.
- [ ] A new Switch program written for this project, `tests/switch/sdlsurface`, calls all 14 and draws 120 frames,
      animated by frame number only. It includes: a picture written through `surface->pixels` with `pitch` and
      `SDL_MapRGBA`; colour-keyed, blended, tinted and partly off-surface blits; each of the four formats; a texture made
      from a surface every frame and destroyed. It first prints every public field of a surface and of its format, for
      an alpha and an X format, read through SDL's own headers, and `_Static_assert`s the offsets.
- [ ] `tests/switch-host/xlat_sdlsurface` and `tests/switch-ps3-emulator/sdlsurface_frames` print the same lines and
      frame hashes (034's checkpoints, through its `frames.h`). The two expected files are byte-identical.
- [ ] `apps/sdlrender` builds it with `SDLRENDER_PROGRAM=sdlsurface` (`APPID` `HSDL00036`); the default is unchanged.
- [ ] Host unit test `tests/host/sdl_surface_test.c` checks bytes worked out by hand from the rules:
  - every struct field for the four formats, each accepted mask set, sides of 0;
  - `MapRGB` and `MapRGBA` for the four formats; fills clipped on each side;
  - blits: each clipping case with the rect written back, one entirely off each side, NULL rects, one rect as both, a
    surface onto itself in both directions, both top-byte values against both keys for each format, each mod, `BLEND` onto alpha and X formats, `NONE` with an alpha mod;
  - lock counts, `refcount` 2 freed twice, key off, a direct guest write seen by the next blit;
  - textures: format, key, mods and blend mode of each case, with an `UpdateTexture` after for the keyed X formats; an
    X-format texture that is new, updated, and a target cleared with alpha 0, each copied with `BLEND`;
  - reuse: after 2,000 surface and texture pairs, 98,000 more leave `c_heap_top` and the table's entry count unchanged;
    a destroyed handle still stops after 1,000 more, and its address comes back exactly when the rule says, with a
    zeroed block; surfaces alive after `SDL_Quit`;
  - the guest's `free` and `realloc` of a surface, its pixels, a format block and a texture lock buffer stop;
  - each stop in a child process.
- [ ] The same test passes in the big-endian lane as `tests/big-endian/sdl_surface_test.c` (it includes the host
      source), with the same expected file.
- [ ] Every existing expected output is unchanged, the hashes of `sdlrender` and `sdlview` included.

## Plan review triage
Round 1 (`00-plan-review.md`, PLAN_CHANGES: 3 majors, 7 minors, nits). All accepted:
- 1, 3: the keyed XBGR texture's format, and the X byte in a blit's key comparison.
- 2: the reuse test watches the heap top and the entry count, and tests the reuse itself.
- 4: the runtime marks its own blocks; `libc.c` joins the scope.
- 5 to 9: alpha of X textures, self-blits, the heap's real limits, `flags` 8, the X byte deviation.
- 10, 11: indexes in the hash table; the nits as rules, tests or documented deviations.
- `checks.sh`: its three nits.

## Files in scope
- `translator/recomp.py` (the list only), `translator/runtime/sdl.c`, `translator/runtime/libc.c` (the ownership mark
  only); `guest.h` for declarations.
- `tests/switch/sdlsurface/`, `tests/switch-host/xlat_sdlsurface/`, `tests/switch-ps3-emulator/sdlsurface_frames/`,
  `tests/host/sdl_surface_test.c`, `tests/big-endian/sdl_surface_test.c`, each with its `.expected`.
- `tests/host/sdl_wrappers_test.c` and `.expected`: only where a case tested a stop that is now supported, or text
  this ticket makes untrue (an address never reused). The report lists each such change.
- `apps/sdlrender/`, `docs/translator.md`, `docs/sdlrender.md`.
- At close, the main session: `.pipeline/backlog.md`, the summary, `docs/plan.md`.

## Steps
1. Ownership mark; handle table: hash lookup, delayed reuse, `SDL_Quit` by kind, with the existing hashes unchanged.
2. Formats and surfaces, with the unit test growing alongside.
3. The program, its two lane tests and the app's third program.
4. Docs, then `checks.sh` once.

## Edge cases
- Overflow: clipping in 64 bits; rects at `INT32_MIN` and `INT32_MAX`; the written-back x and y are the low 32 bits.
- Byte order: pixels are read and written as bytes, struct fields with `g_ld32`, `g_st32`, `g_st64` and byte stores.

## Lanes and checks
`checks.sh` runs once in the lanes container and must end with "ALL CHECKS PASSED": files; unchanged outputs and
`regenerate.sh`; the program's library calls; the host, switch-host and big-endian lanes; RPCS3 headless for
`sdlsurface_frames`, `sdlview_frames` and `sdlrender_frames`; the package build; personal-data and scope scans.

## Checks for the owner
None required.
