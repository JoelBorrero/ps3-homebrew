---
verdict: PLAN_CHANGES
round: 1
---
# 042: plan review

The idea is sound: Starfall's real frame matches the pattern and the remap is right. The plan needs changes in how a noted frame is
kept, in the RSX vertices, and in how the tests are built. 0 blockers, 5 majors, 8 minors, 3 nits.

## Checked and found right
- **Starfall's frame** (`ports/starfall/starfall.patch`, main.c's last hunk): target = picture, `game_render_frame`, target = NULL,
  colour (0, 0, 0, 255), `SDL_RenderClear`, `SDL_RenderCopy(picture, NULL, {160, 0, 960, 720})`, present. The texture is 160x120
  ABGR8888 TARGET, its blend mode is never set, so NONE, and its mods are 255 (`sdl.c`, `sdl_new_texture`). The screen shake's
  viewport is set while the texture is the target, so it does not touch the screen's view. Factor 6 both ways.
- **Remap.** In memory R, G, B, A read as A8R8G8B8 is A=R, R=G, G=B, B=A. In PSL1GHT's `gcm_sys.h` (the `remap` field's comment, with its
  red/blue swap example) the shift names the output and the value names the input. So output A from B, R from A, G from R, B from G is
  right: word `0xAA93`, against the identity `0xAAE4`. This is read from the header, not seen on RPCS3 or a PS3.
- **Alpha** does no harm on the screen: the colour surface is X8R8G8B8, and `video_begin_frame` turns blending and alpha test off.
- **`memcpy` to RSX memory** is safe: newlib's for the PPU has no `dcbz` and no vector stores (disassembled). See m2 for its slow case.
- **Two textures in turn** are enough: `video_flip` waits for the previous flip before it queues the next.
- **Edges:** at 1280x720 the quad's edges fall on whole pixels and the samples on pixel centres, half a pixel from any edge.

## Majors

### M1. A noted frame drawn later "by today's code" uses the renderer's state of that moment
Part B, bullet 3; `translator/runtime/sdl.c:559` (`sdl_fill`), `:553` (`sdl_at`), `:2908` (`SDL_RenderCopy`).
Today's code reads `r->color`, `r->view`, `r->px`/`tw`/`th`, and the texture's blend mode, mods and pixels when it runs. Failing scenarios:
- clear with black, copy, `SetRenderDrawColor(red)`, `FillRect`: the late clear is red. This is the normal order of any program with a HUD;
- copy, `SetRenderTarget(t2)`, draw: if the change of a texture triggers the late drawing, it goes into `t2`, not the screen;
- copy, then `SetTextureAlphaMod(t, 128)`, `SetTextureBlendMode`, `RenderSetViewport` or `SetClipRect`, then a fill: the late copy is wrong.

The plan names only a change or the end of the texture. The writers to watch would be `UpdateTexture`, `UnlockTexture`, every drawing call
with it as the target, and four ways to destroy it.
**Change:** take the snapshot at `SDL_RenderCopy`, not at the present: the box, the colour and the texture's pixels, in the
`sdl_renderer`. The plan copies the pixels at the present anyway, so it costs the same for Starfall. Then no texture call matters, the
"change or end of the noted texture" rules go away, and one function draws the snapshot into `r->fb` (never `r->px`) with the kept colour.
To bound the copy for programs that draw a full background and then sprites, note only factors of 2 or more on both axes: at most
640x360 pixels.

### M2. The picture's vertices also need two buffers in turn
Part B, bullet 5, and "Edge cases", bullet 1; `apps/breakout/source/frame.c:90`.
`frame.c`'s quad is written once, at the start. The picture's rectangle comes with each frame. With one vertex buffer, a program whose
rectangle moves or zooms makes the PPU rewrite vertices that the RSX has not fetched for the previous frame, which then shows the new
rectangle, or half of each. The plan protects only the texels, and headless RPCS3 cannot show the fault.
**Change:** one vertex buffer per texture, chosen by the same index; one counter for both kinds of frame. Say so in Part B.

### M3. The code that really draws the picture is checked by nothing but a black background and one rectangle
Acceptance criteria 4 to 6; "Checks for the owner".
The test build composes the picture in C, so `starfall_frames` checks the noting and that composer, not `frame.c`'s texture, pitch, vertices
or background. The Null renderer draws nothing. The only program that takes the hook is Starfall: `sdlrender`, `sdlview`, `sdlsurface` and
`sdlfiles` draw more than one copy. Failing scenario: the background goes to `video_clear_screen` as R, G, B, A, while
`rsxSetClearColor` takes 0xAARRGGBB. If the word is built with red and
blue swapped, Starfall's black bars stay black and nobody sees it. Unequal factors, a width whose row is not a multiple of 64 bytes, and a moving rectangle are never seen.
**Change:**
- put the background word, the pitch, the quad's corners and the remap word in plain C (`picture.h`), tested on x86-64 and big-endian;
- drop "a new sample is not needed". Add one small SDL program that only clears and copies: pure red, green, blue and white squares, a
  coloured background that is not grey, an odd width, unequal factors, a moving rectangle. It is the second user of the hook in the
  lanes, and the owner's one clear check of both parts (alternate a few seconds of hook frames with frames that have one extra fill).

### M4. `picture_test` as described does not fit the lanes, and its two halves contradict each other
Acceptance criterion 2; `tools/host-lane.sh` (one build per test, the output compared as a whole).
"One expected file" and "with and without the hook" and "prints how many frames took the hook" cannot all hold: two builds of one
source would print different counts. One program cannot hold both builds either: `runtime.c` defines global `rt_*` functions, so two
copies do not link. Nothing in the lane compares two processes. An implementer may end with two fixed hash lists, which prove nothing
about the other CPU if both are regenerated.
**Change:** build with `RT_SDL_HOST_PICTURE`, and give `sdl.c` a static switch, inside the define, that turns noting off. The test includes
`runtime.c`, so it can set it. It forks two children with the same seed, and the parent compares each frame's hash through a pipe and
prints the counts. Bound it: hashing one frame byte by byte takes about 5 ms on x86-64 and in QEMU (measured), twice per frame, and the host
lane allows 10 s. So a few hundred frames at most, or 8 bytes at a time.
Require proof that it can fail: the report lists faults put in by hand, each found by the test (no late drawing before a fill; the live
colour in place of the kept one; the kept picture not dropped at a clear; the X format's alpha).

### M5. What a present does with a noted or kept picture is not fully said
Part B, bullets 2 to 4; `sdl.c:3079`.
Three cases are open:
- **Two presents in a row.** The buffer does not hold the picture. If the second present goes to the framebuffer hook, it shows an old
  frame. The plan lists the test case but no rule.
- **A clear and no copy, then a present.** The clear is noted and nothing "else" triggers the drawing: the old frame shows.
- **A clear with a texture as the target.** Starfall does this every frame (`third_party/starfall/src/game_render.c:329`). It must neither
  start nor drop anything of the screen's.

**Change:** write the states: *nothing*, *clear noted*, *picture noted*, *picture kept*, with what clear, copy, other drawing and present do in
each, only while the screen is the target. Simplest: present in *picture noted* or *kept* calls the picture hook and leaves *kept*;
present in *clear noted* draws first. Destroying the renderer frees the snapshot and draws nothing (the plan's "end of the renderer"
trigger is wasted work).

## Minors

- **m1. X formats.** Part B's "opaque" rule asks for blend mode NONE and no mods, but an XRGB8888 or XBGR8888 texture must write alpha 255 while
  its stored bytes hold anything (`sdl.c`, `opaque`; 040's `plain` test excludes them). As written, the picture's hash differs from the
  software one. Change: reuse `plain`, moved to one function, so both rules stay the same.
- **m2. Slow rows.** newlib's `memcpy` copies byte by byte when source or destination is not a multiple of 8. For a picture of odd width
  every second row starts 4 bytes off, so its texels go to uncached memory one byte at a time. Change: make the snapshot's stride the texture's
  pitch (a multiple of 64), which allows one copy for the whole picture, and align the snapshot.
- **m3. Large factors.** "Each screen pixel's centre falls well inside one texel" is not true for large factors: the nearest centre is
  1/(2k) texel from the edge, 1/1280 for a 2-pixel texture over 1280. The RSX's sampling precision is unknown here, so a column may be off by
  one pixel. Change: a largest factor, for example 16 (1/32 texel), and a comment with the margin.
- **m4. The frame counter and callbacks.** `rt_nx_host_framebuffer` in `apps/sdlrender/source/main.c` also counts `frames` (the script, the
  checkpoints and the end depend on it), polls the sysutil callback and times the work. Change: say that both hooks share that code. In the
  test build, compose the picture only at checkpoints, or 780 full pictures slow the RPCS3 lane.
- **m5. The count of hook frames.** A separate build that prints the count costs another Starfall build and run. Change: the test build
  prints an error line at exit if fewer frames than expected took the hook, as `done()` does for `frames` now. The expected output stays the
  same, and the check is in the lane for good.
- **m6. `rgba.c`'s other users.** `tests/host/nx_framebuffer_test.c`, `tests/big-endian/nx_framebuffer.c` and
  `tests/switch-host/xlat_breakout_count/main.c` (its timing mode, whose command is in `docs/assessment.md`) include it. Removing it takes away
  checks. Change: name these three files and say what replaces each check: the remap test in place of the byte order, and a row copy test
  for the untouched padding. `docs/breakout.md:118`, `docs/translator.md:885`, `docs/sdlrender.md:266` and `apps/sdlrender/Makefile`'s
  `SHARED_CFILES` also name it; `docs/breakout.md` is not in the plan's list.
- **m7. The remap test proves less than it seems.** A C model of the crossbar written by the author of the constants agrees with itself. Keep it
  short: it guards the word and the byte order. Change: cite the header's example in the comment, and say in the docs that only the owner's screen
  confirms it. RPCS3's colours do not prove a real PS3's.
- **m8. The estimate.** For Starfall, Part A saves nothing once Part B works: its upload falls from 3.7 MB to 77 KB. For other frames Part A
  removes about 4.75 instructions a pixel but still writes 3.7 MB to the RSX, and nobody measured which of the two dominates 027's 2, 4 and
  9 ms. Change: report the two parts apart, instructions and bytes, and do not claim the 4 ms for Part A. A texture in main memory that
  the RSX reads itself could avoid the copy; `memcpy` is the simpler choice, and fine here, but list the other as later work.

## Nits

- "A clear of the whole screen (no clip or viewport in the way)": `SDL_RenderClear` ignores both here (`sdl.c:2689`), so there is
  nothing to test. It is the copy that needs it: its box after `sdl_view_clip` must equal the box before.
- "Checks for the owner" 2: I found no pure red, green or blue in the test programs' sources, so the report may have no screen to name.
  M3's program settles it. Breakout also goes through Part A, so add one look at `breakout.pkg`.
- `docs/plan.md` has no row for 042 yet; add it at close with 029 marked as done here.

## Can the lanes meet the criteria?
Yes for the noting, the late drawing, the hashes and the helpers of M3. No for anything the RSX draws: remap, filter, pitch, vertices and the
two buffers in turn need the owner's screen, and a real PS3 for speed. The plan says this for colours only; say it for all of them.

## Can be cut
The rules for changed or destroyed textures (M1), factor 1 (M1), the counting build (m5).
