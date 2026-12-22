---
verdict: PLAN_CHANGES
round: 1
---
# 035 plan review: SDL2 render part 2 and surfaces

Evidence is of three kinds: the repo's code; small probes in the lanes container (tiny files in its `/tmp`); and the
disassembly of `SDL_render.o`, `SDL_surface.o` and `SDL_render_gles2.o` from the portlib's `libSDL2.a` (2.28.5).
No lane, repo build or RPCS3 run was made.

## Findings

### Major

**1. Render-target views contradict 2.28.5: a target texture does not keep its view.**
- Where: `01-plan.md`, "View" ("`SDL_SetRenderTarget` switches views and keeps both"), and the unit test's "view kept
  per target".
- What SDL does (`SDL_SetRenderTarget`, disassembled): on entering a texture it sets the viewport to the whole texture,
  clears the clip rect, sets scale to 1 and the logical size to the texture's size, every time. It saves the screen's
  view only when it leaves the screen, and restores it on `NULL`. Setting the target that is already set returns early
  and resets nothing.
- Failing scenario: each frame a game sets target T, clears it, draws a background, then sets a clip rect and draws a
  panel, then goes back to `NULL`. From frame 2 on, SDL draws the background unclipped. The plan still has frame 1's
  clip, so only the panel's area gets a background: a wrong picture, with no stop.
- Change: one saved screen view. Entering a different target texture (from the screen or from another texture) resets
  the view to whole texture, scale 1, no clip. `NULL` restores the screen's view. The same target again changes nothing.
  Test: set a clip and a scale on T, go to `NULL` and back to T, and check that both are gone and the screen's view is
  intact.

**2. Rotation under unequal scales is applied in the wrong space.**
- Where: `01-plan.md`, "`RenderCopyEx`" (the pixel rect is found first, then rotated in pixels).
- What SDL does: the GLES2 backend has no `QueueCopyEx`, so `SDL_RenderCopyExF` rotates the corners in the program's
  coordinates and passes the scale to the geometry call. Scaling comes after rotation.
- Failing scenario: `SetScale(2, 1)`, a 64x32 dst, 90 degrees. SDL covers 64x64 pixels; the plan covers 32x128.
- Change: map the target pixel's offset from the centre back through the scale, rotate, and scale again. In pixels:
  `u = cos * dx + sin * dy * (sx / sy)`, `v = -sin * dx * (sy / sx) + cos * dy`. With `sx == sy`, use a ratio of exactly
  1, which gives the plan's current result. Alternatively, stop when the scales differ and the angle is not a multiple
  of 180 degrees, and document it.

**3. The letterbox box can lose its last column or row.**
- Where: `01-plan.md`, "`SetLogicalSize`" (`floor(w * scale)` on both axes). The plan does not say whether `scale` is
  `float` or `double`.
- Failing scenario (computed): with a `float` scale, as `SetScale` stores, 854x480 gives a box 1279 wide, and 480x272,
  256x224 and 320x200 give one 719 high. With a `double` scale the common sizes are right, but widths 77, 616 and 1077
  and heights 156, 312 and 624 (and others) still lose a pixel. The lost column or row is never drawn, so it shows stale
  or clear-colour pixels at the edge.
- What SDL does (`UpdateLogicalSize`): the axis that fits takes the output size itself; only the other is floored.
- Change: use integers. If `w * H >= h * W` the box is `W` by `h * W / w`; otherwise it is `w * H / h` by `H`. Its
  offset is `(W - bw) / 2`, `(H - bh) / 2`. State the scale's type. Test 854x480 and 640x480.

**4. Many of the 29 functions have no rule, or only part of one, although the plan says the rules are "implemented
exactly".** Tests worked out "by hand from the rules" cannot cover these. The SDL behaviour below was read in the
portlib unless marked (source knowledge).
- `SDL_QueryTexture`, `SDL_GetRendererOutputSize`: no rule. Out pointers may be NULL (source knowledge), and
  `SDL_QueryTexture(t, NULL, NULL, &w, &h)` is the usual call. Scenario: a wrapper that stores to all four stops nearly
  every game. The output size is the current target's size while a target is set.
- `SDL_RenderSetClipRect`: a negative `w` or `h` turns clipping **off**; 0 clips everything away.
- `SDL_UpperBlit`:
  - Clipping also changes `dstrect`'s `x` and `y`, even when nothing is drawn. The plan gives only `w` and `h` for that
    case. Scenario: a program that reuses its rect after an off-screen blit continues from another position.
  - It fails, drawing nothing, when either surface is locked. Stop there, or do the same.
- `SDL_SetColorKey`: no rule for flag 0 (key off) or for the common `SDL_TRUE | SDL_RLEACCEL`. The second should set
  the key and ignore RLE, which does not change the picture.
- `SDL_LockSurface`, `SDL_UnlockSurface`: no rule. SDL counts in `surface->locked`, which programs can read.
- `SDL_FreeSurface`: SDL decrements `refcount` and frees only at 0. Scenario: a program that did `s->refcount++` frees
  once and goes on using `s`; the plan's version stops.
- `SDL_MapRGB`, `SDL_MapRGBA`: no rule. `MapRGB` gives alpha 255 on alpha formats, and `MapRGBA` drops alpha on X
  formats (source knowledge). Say what happens for a format pointer that is not one of the four blocks.
- `SDL_CreateRGBSurface*`: no size limits and no rule for 0x0 (SDL returns a surface with NULL pixels), nor for
  `CreateTextureFromSurface` of a surface over 4096 or of size 0.
- `SDL_CreateTextureFromSurface`: which format `QueryTexture` reports and `UpdateTexture` expects, above all for an X
  surface.
- `SDL_PixelFormat`'s field values: X formats have `BitsPerPixel` 32, `Amask` 0, `Aloss` 8 and `Ashift` 0.
- `SDL_RenderDrawPoints` and `DrawLines` with a small count or a null array; `DrawRect` with `w` or `h` of 0, 1 or less
  than 0; flip values above 3; a viewport of 0 or negative size; `SetLogicalSize` with one zero or a negative side.
- Change: one line for each in "Rules", and a unit-test check for the ones that write to guest memory.

### Minor

**5. Polylines: the closing-point rule and the line's tie rule are ambiguous.**
- Where: `01-plan.md`, "Points, lines, outlines".
- Scenario: `DrawLine(5, 5, 5, 5)` is a 2-point polyline whose last point equals its first. Read literally, "a closing
  point equal to the first is not drawn again", together with "each segment leaves out its end", draws nothing.
  "Bresenham's" does not fix ties either, so hand-worked pixels for a slope of 1/2 can disagree with the code.
- Change: "Draw the first point; then each segment without its start; in the last segment leave out the end if it
  equals the first point." For the line, use the portlib's rule: step from start to end, never swapped; x is the major
  axis when `|dx| >= |dy|`; `d = 2 * minor - major`; when `d >= 0` step both axes and add `2 * (minor - major)`,
  otherwise step the major axis and add `2 * minor`. Say also what `DrawRect(NULL)` means when the viewport is not a
  whole number of scaled units.

**6. Pixels exactly on an edge of the rotated rect are common, and the plan does not say who owns them.**
- Where: `01-plan.md`, "`RenderCopyEx`" ("falls inside the pixel rect").
- Scenario: a 3x2 dst turned 90 degrees around its middle maps every pixel centre onto a column and row boundary. The
  result depends on `>=` or `>`, and the hand-worked 90 and 270 degree tests need the answer.
- Change: inside means `0 <= u < w` and `0 <= v < h`; column `floor(u)`, row `floor(v)`, then the flip as
  `w - 1 - column` (and the same for rows). Compute `u` and `v` from offsets, so that angle 0 is exact.

**7. An angle limit of 1e6 degrees stops long-running games.**
- Scenario: `angle += 5` per frame at 60 frames a second, never wrapped, reaches 1e6 after about 55 minutes and stops.
- Change: the quadrant reduction `angle - 90 * k`, with `k` in 64 bits, is still exact far beyond that. Set the limit
  at 1e12 or so.

**8. Large scaled edges break 034's sampling formula.**
- Where: `translator/runtime/sdl.c`, `rt_sdl_SDL_RenderCopy`: `(int64_t)(x - d.x)` subtracts in 32 bits. The plan
  clamps edges to `int32_t`.
- Scenario: an edge clamped to -2^31 overflows `x - d.x` (undefined behaviour); a clamped rect's width does not fit
  `int32_t`; and a rect clamped on one side samples the wrong texels.
- Change: keep pixel edges in `int64_t`, subtract in 64 bits, and stop beyond a stated bound (such as 2^30) instead of
  clamping.

**9. checks.sh rejects correct code and misses some wrong code (the libm check).**
- Where: `checks.sh`, section 1, the `grep` that reports "sdl.c calls libm".
- Scenario: the comment `floor(edge * scale + 0.5)`, copied from the rules, or "round (half up)", matches, so the check
  fails. `__builtin_floor(x)` does not match (tested), nor do `sqrt`, `tan`, `trunc`, `ceil` and `rint`.
- Change: strip comments first, and add `(__builtin_)?` and the missing names. The big-endian lane is the real guard:
  it links without `-lm`, and a probe with `floor` failed there with an undefined reference.

**10. checks.sh does not require the big-endian test's expected file.**
- Where: `checks.sh`, section 1. It lists neither `tests/big-endian/sdl_surface_test.c` nor its `.expected`.
- Scenario: without the `.expected` file the lane compares no output and passes on the exit status alone, so a test that
  returns early passes.
- Change: list both files, and `cmp` the big-endian `.expected` with the host's.

**11. The build-time layout check does not cover the runtime.**
- Where: `01-plan.md`, "Surfaces" (`_Static_assert` in the test program).
- Scenario: the asserts compare SDL's header with numbers in the test program. A wrong offset in `sdl.c`, such as
  `refcount` at 84, still builds and passes unless the program reads that field.
- Change: the program also prints every public field of a surface and its format (`w`, `h`, `pitch`, `locked`,
  `clip_rect`, `refcount`, the masks, shifts and losses) through the header's structs.

**12. Rotated copies must scan only the bounding box.**
- Scenario: "for each target pixel" taken literally is 921,600 double-precision inverse mappings for each sprite. With
  a dozen rotated sprites over 120 frames, the switch-host lane's 10-second limit and RPCS3's 180 seconds are at risk.
- Change: say that the loop covers the rotated rect's bounding box, clipped to the view.

**13. Freed surfaces use up the guest heap, and handle lookup gets slower.**
- Where: `01-plan.md`, "Surfaces" ("the struct's block is never reused"); `sdl.c`, `sdl_find` (a linear search).
- Scenario: a 96-byte `SDL_Surface` takes a 128-byte heap block, and the texture handle made from it 16 more. A program
  that builds 5 text images a frame loses about 43 KB a second, so the 32 MiB heap is gone in about 13 minutes. By then
  the table has over 400,000 entries, and each late lookup walks them all.
- Change: at least store the table index in the handle's record so lookup is constant-time, and put the limit in the
  docs and the backlog. Better, reuse a freed struct's block after a long queue.

**14. `SDL_Quit` treats every kind that is not a texture as a renderer.**
- Where: `sdl.c`, `rt_sdl_SDL_Quit`'s second loop (`kind == SDL_K_TEXTURE ? sdl_kill_texture : sdl_kill_renderer`).
- Scenario: if surfaces join this table, `SDL_Quit` with a live surface frees it as a renderer. The plan's edge case
  "surfaces survive `SDL_Quit`" covers the behaviour, but step 1 should name this line.

**15. The ticket fits one round only narrowly; splitting it is safer.**
- It has 29 functions (034 had 21), a refactor of the renderer's core, rotation, guest-visible structs, a new program
  and four lanes. The two halves share only 034's pixel formula.
- Split exactly here:
  - **035, render (15):** `RenderCopyEx`, `SetTextureColorMod`, `QueryTexture`, the six `RenderDraw*`,
    `RenderSetScale`, `RenderSetLogicalSize`, `RenderSetViewport`, `RenderSetClipRect`, `SetRenderTarget`,
    `GetRendererOutputSize`; also the test program, its lanes and `SDLRENDER_PROGRAM`.
  - **036, surfaces (14):** the 13 surface functions and `SDL_CreateTextureFromSurface`, added to the same program or
    to a second one.
- If it stays whole, `checks.sh`'s count (50) and list are right as they are. After a split, 035 has 36 names.

### Nits

**16.** With a scale below 1 (a 1920x1080 logical size gives 2/3), a third of 1-pixel lines and points round to nothing.
SDL also draws them as rects `scale` wide, so this is not a deviation. Say so in the docs, so that nobody "fixes" it.

**17.** Both builds of `apps/sdlrender` share the content ID `HSDL00034`, so installing one package replaces the other.
Objects are also not rebuilt when `SDLRENDER_PROGRAM` changes in the same folder; the Makefile's "run make clean" note
should cover it.

## Answers to the questions asked
- **FP arguments: they arrive.** 028 keeps only `x0`-`x30`, SP and the flags in locals. Vector registers always live in
  `cpu->v`, and `emit_chunk` writes the locals back before a wrapper call, tail calls included. devkitA64 passes the
  arguments as the plan says (`x0`-`x3`, `d0`, `x4`, `w5`; `s0`, `s1`), and compiled the probe's `RenderCopyEx` call as
  a tail call. `d0` is `cpu->v[0][0]`; `s0` and `s1` are the low 32 bits of `cpu->v[0][0]` and `cpu->v[1][0]`. Mask
  them, and copy the bits with `memcpy`.
- **Pixel rules.** `floor(edge * 1 + 0.5)` is the integer edge, so scale 1 equals 034. Angle 0 equals `RenderCopy` if
  finding 6 is adopted. Open points: findings 2, 3, 5, 6 and 8.
- **Matches with SDL.** These agree with the portlib: viewport and clip multiplied by the scale (the viewport's floor was seen, the clip's not), a viewport
  set after a logical size measured from the window's corner, colour mods copied to textures, and `BLEND` for a keyed
  surface's texture. From source knowledge, so do `FillRect(NULL)` as the whole viewport, the clip relative to the
  viewport, `BLEND` as the default for alpha surfaces, and the key compared without alpha. The differences that show are
  findings 1 to 4.
- **Sine: host-independent as specified.** With `-std=c11`, `powerpc64-linux-gnu-gcc` and `ppu-gcc` with `-mcpu=cell`
  give `fmul` then `fadd`; with `-std=gnu11` both give `fmadd`. x86-64 uses SSE2. `guest.h` refuses GNU modes.
- **Layouts: right.** Compiled against the portlib's headers. `SDL_Surface` (96 bytes): `flags` 0, `format` 8, `w` 16,
  `h` 20, `pitch` 24, `pixels` 32, `userdata` 40, `locked` 48, `list_blitmap` 56, `clip_rect` 64, `map` 80, `refcount`
  88. `SDL_PixelFormat` (56 bytes): `format` 0, `palette` 8, `BitsPerPixel` 16, `BytesPerPixel` 17, masks 20 to 32,
  losses 36 to 39, shifts 40 to 43, `refcount` 44, `next` 48.
- **Header code that touches them:** only `SDL_MUSTLOCK` (reads `flags`, so keep it 0). `SDL_BlitSurface` is a plain
  rename. No inline function in SDL's own headers reads either struct; programs' own get-pixel and put-pixel code reads
  `format->BytesPerPixel`, `pitch` and `pixels`.
- **Big-endian test: yes.** The lane is 64-bit and static, and already builds `runtime.c` with `sdl.c`. A probe with
  `fork`, `waitpid` and `_POSIX_C_SOURCE` built with its flags and ran under QEMU. A one-line file with
  `#include "../host/sdl_surface_test.c"` works, because the nested include resolves from `tests/host`. Nothing may
  need `-lm`.

## Verdict
PLAN_CHANGES: no blockers, 4 majors, 11 minors, 2 nits. Fix findings 1 to 4 in "Rules" before the frame hashes are
fixed. The rest are short edits to the plan and `checks.sh`.
