---
status: approved
ticket: 042
base_sha: 2fdbfb4
lanes: host, switch-host, big-endian, ps3-emulator, switch-ps3-emulator
round: 1
---
# 042: Faster drawing

## Goal
The RSX does the two dearest per-pixel jobs that the PPU does today for each frame of a translated game: turning R, G, B, A bytes into
its own texels, and scaling a small picture to the screen. The pictures stay the same. This takes in 029 (Frame upload without
conversion), which 027 proposed.

## Why
- docs/starfall.md, "Cost": of about 10 ms estimated for a boss frame, 4 are conversion and upload, 4.6 the software renderer's pixels,
  mostly the clear and the 6 times larger copy.
- The owner's game in RPCS3: 11.7 ms of work a frame on average, 6% of the frames over 16.7 ms. No PS3 was measured.

## Non-goals
- A renderer on the RSX for all SDL calls: only the case below; every other frame is drawn as today.
- Faster blending, sound or translated code; any change to the pictures, to SDL's rules or to an existing expected output.
- The other apps' drawing (`apps/nxhello`, the engine).

## Part A: no conversion
`apps/breakout/source/frame.c`, shared by Switch Breakout and the SDL programs, copies the guest's rows as they are into the texture.
Read as A8R8G8B8, big-endian, the bytes R, G, B, A land in the texture's A, R, G, B; the texture's `remap` puts them back (A from B, R from
A, G from R, B from G). The remap word is `0xAA93`,
against the identity `0xAAE4`, by the comment and the example in PSL1GHT's `gcm_sys.h`. Its rows go with `memcpy`, whole when the strides
are equal. `rgba.c` goes away; its three other users are named below.

## Part B: the RSX scales
**The snapshot.** The software renderer keeps, in the `sdl_renderer`, at most one *picture*: a background colour, a box on the screen, and a
copy of a texture's pixels (R, G, B, A bytes), width and height. It is taken at `SDL_RenderCopy`, with everything it needs, so nothing that
happens to the texture, the draw colour, the target or the view later can change it. One function draws it into the screen's buffer
(`r->fb`, never `r->px`) from the snapshot alone.
**What is noted.** With the screen as the target: a `SDL_RenderClear`, then one `SDL_RenderCopy` of a whole texture that is plain (040's
`plain` test, moved to one function: mode none, no mods, no X format), whose box after `sdl_view_clip` equals the box before, lies on the screen,
and is k and l times the texture's size, whole numbers from 2 to 16 on each axis. Above 16 a pixel's centre comes within 1/32 texel
of an edge; at 1 there is nothing to scale, and the copy would cost too much.
**States**, for the screen only. A clear, copy or drawing with a texture as the target changes nothing here.

| State | Clear | Copy that fits | Any other drawing on the screen | Present |
|---|---|---|---|---|
| nothing | clear noted | as today | as today | framebuffer hook |
| clear noted | clear noted, new colour | picture noted | draw the clear first; nothing | draw the clear; framebuffer hook; nothing |
| picture noted | clear noted | draw the picture first; nothing | the same | picture hook; picture kept |
| picture kept | clear noted | draw the picture first; nothing | the same | picture hook again; picture kept |

The end of the renderer frees the snapshot and draws nothing.
**The hook**, under its own define `RT_SDL_HOST_PICTURE`: `void rt_sdl_host_picture(const rt_sdl_picture *p)`, with the pixels, stride, width, height,
box and background. Without the define nothing is noted and the renderer works as today. Inside the define a static switch turns noting
off, for the test. The snapshot's stride is the RSX texture's pitch (a multiple of 64) and its memory is aligned to 16, so one `memcpy`
moves it: newlib's goes byte by byte when an address is not a multiple of 8.
**On the PS3.** `apps/sdlrender` copies the picture into a texture in RSX memory and draws the background and one quad, nearest
sampling. Two textures *and two vertex buffers* in turn, chosen by one counter that the 1280x720 path shares. Both hooks share the frame
counter, the callbacks and the time lines. The background word (0xAARRGGBB), the pitch, the quad's corners and the remap word come from
plain C (`picture.h`).
**The test build** also takes the hook: at checkpoints only it makes the 1280x720 picture in plain C from what the hook got, for the hash and
`starfall_picture`. At exit it prints an error line if fewer frames than expected took the hook.

## Acceptance criteria (testable)
- [ ] Every existing expected output is unchanged, Starfall's, the SDL programs' and Breakout's included.
- [ ] `picture_test`, on x86-64 and big-endian with one expected file: one build with the define; two forked children play the same seeded random
      SDL calls (clears, fills, plain and other copies, X formats, mods, targets, viewports, clips, logical sizes, texture updates, locks and
      destruction, several presents without a clear), one with noting off; the parent compares every presented frame's hash and prints
      how many took the hook, how many were drawn late and how many never noted: all three are many. At most a few hundred frames: it stays
      well inside the lane's 10 s.
- [ ] Every cell of the state table by hand in the same test; factors 1, 2, 16, 17, unequal ones; a box at each edge and one pixel outside.
- [ ] The report lists faults put in by hand on a copy, each found by a test: no late drawing before a fill; the live colour or view in place of
      the kept one; the late drawing into the current target; the picture not dropped at a clear; the X format's alpha; a second
      present that shows the old buffer; red and blue swapped in the background word.
- [ ] Unit tests on both CPUs for `picture.h`: background word, pitch, corners, and the remap word through a small C model, with the header's own
      example. The docs say that only a screen confirms the remap.
- [ ] A new program `tests/switch/sdlcolours`, written for this project, run by `xlat_sdlcolours` and `sdlcolours_frames` with one expected file: it only
      clears and copies: named squares of pure red, green, blue, white and black; a background that changes and is not grey (its red and blue
      differ); an odd width; unequal factors; a rectangle that moves. Every few seconds it adds one fill, so that both ways of drawing
      follow each other. Its package is the owner's check of both parts: a wrong colour or a jump between the two shows at once.
- [ ] Starfall: `starfall_frames` checks that all frames from the first took the hook; `starfall.pkg`, `breakout.pkg`, `sdlcolours.pkg` build.
- [ ] Before and after, with 040's method: instructions per pixel, pixels and bytes sent to the RSX, for Starfall and for a full 1280x720
      frame, Parts A and B apart, and the PS3 estimate from them, called an estimate. Which of conversion and copying dominates 027's figure
      is unknown and said so. The normal build of Starfall runs headless in RPCS3 to its time lines before and after on the same machine:
      emulator time.
- [ ] Docs: `docs/translator.md` (hook, table), `docs/sdlrender.md`, `docs/starfall.md`, `docs/breakout.md`, `docs/assessment.md` (029 done here).

## Files in scope
- `translator/runtime/{sdl.c,guest.h}`, `apps/breakout/source/{frame.c,frame.h,rgba.c,rgba.h,main.c}`, `apps/breakout/Makefile`
- `apps/sdlrender/{Makefile,source/main.c,source/guest.c}`, new `apps/sdlrender/source/picture.{c,h}`
- `rgba.c`'s other users, which each keep a check: `tests/host/nx_framebuffer_test.c`, `tests/big-endian/nx_framebuffer.c` (the byte order through the
  remap model; the padding untouched by the row copy), `tests/switch-host/xlat_breakout_count/main.c` (its timing mode; also `docs/assessment.md`)
- tests: `tests/{host,big-endian}/picture_test.*`, `tests/switch/sdlcolours/`, `tests/switch-host/xlat_sdlcolours*`,
  `tests/switch-ps3-emulator/sdlcolours_frames*`
- docs above; `.pipeline/042-faster-drawing/checks.sh` (from 041's: `git show 2fdbfb4^2~1:.pipeline/041-saving-files/checks.sh`)

## Steps
1. Measure before: counts, and the headless time lines of the base build. 2. Part A. 3. Part B in the runtime with `picture_test`.
4. The hook in `apps/sdlrender`, both builds. 5. Measure after; docs; `checks.sh`; packages of Starfall, Breakout and `sdlcolours`.

## Edge cases
- The PPU must not rewrite texels the RSX still reads: two textures and two vertex buffers in turn.
- A frame through the hook after one through the full texture, and back; the first frame; a video mode that is not 1280x720.
- The RSX's linear textures: pitch and alignment of small widths (a multiple of 64 bytes for the pitch), widths that are not powers of 2.
- Alpha in the screen's buffer: whatever the software path leaves there, the kept picture must leave too when it is drawn later.
- `SDL_RenderSetLogicalSize`, a scale or a viewport turn a plain rectangle into another: compare the final box, not the arguments.
- Noting must not move the virtual clock, the sound callback or any event.
- Writes to RSX memory are uncached: whole rows with `memcpy`, no reads back.

## Lanes and checks
`PRIVATE_WORDS=<word list> bash .pipeline/042-faster-drawing/checks.sh` in the lanes container ends with `ALL CHECKS PASSED`: host,
big-endian, switch-host (`HOST_TIMEOUT=60` when lanes run side by side), ps3-emulator (`xlat_*`, `saves_disk` and any test that uses
`frame.c`), all of switch-ps3-emulator; packages of Starfall, Breakout and `sdlcolours`; privacy, scope, unchanged expected files. 0 failed.

The lanes show the noting, the late drawing, the hashes and `picture.h`. They show nothing that the RSX draws (remap, filter, pitch, vertices, the two
buffers in turn): that is the owner's check, and speed needs a real PS3.

## Checks for the owner
1. In RPCS3: `sdlcolours.pkg`: each square has the colour it is named after, and nothing jumps or changes when the program switches between
   its two ways of drawing.
2. `starfall.pkg`: the picture looks as before and is smooth. The time lines are read from the log afterwards.
3. `breakout.pkg`: the colours look as before.
