---
status: draft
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
A, G from R, B from G). `rgba.c` goes away if nothing else uses it.

## Part B: the RSX scales
- The software renderer notes, instead of drawing, a frame that is only: a clear of the whole screen (no clip or viewport in the way),
  then one `SDL_RenderCopy` of a whole texture, opaque (its blend mode none, or blend with every pixel's alpha 255 is NOT looked for:
  only mode none, no colour or alpha mod), to a rectangle inside the screen whose width and height are whole multiples, 1 or more, of the
  texture's. That is Starfall's frame.
- At `SDL_RenderPresent` such a frame goes to a new host hook, under its own define `RT_SDL_HOST_PICTURE`:
  `void rt_sdl_host_picture(const rt_sdl_picture *p)` with the texture's pixels (R, G, B, A bytes, stride, width, height), the rectangle
  and the background colour. Without the define nothing is noted: the renderer works as today in every other host.
- Anything else first draws what was noted into the screen's buffer, by today's code, and goes on: any other drawing on the screen, a
  second copy, a change or the end of the noted texture before the present, the end of the renderer.
- The screen's buffer keeps its contents after a present, as today: a program may draw on top of the last frame without a clear. So the
  picture's pixels are kept in a copy at the present (19,200 pixels for Starfall), and drawn into the buffer only if the next frame needs
  them. A clear of the whole screen drops them.
- `apps/sdlrender` defines the hook: it copies the small picture into a texture in RSX memory and draws the background and one quad with
  nearest sampling. At whole multiples each screen pixel's centre falls well inside one texel, so the result is the software one.
  Textures up to 1280x720; two in turn, as `frame.c` does.
- The test build uses the hook too: it makes the 1280x720 picture from what the hook gets, in plain C shared with the unit test, for the
  hash and `picture.h`'s check. So `starfall_frames` tests this path against x86-64's software one.

## Acceptance criteria (testable)
- [ ] Every existing expected output is unchanged, `xlat_starfall*`, `starfall_frames`, `sdl*_frames` and Breakout's included.
- [ ] A unit test, `picture_test`, on x86-64 and big-endian with one expected file: seeded random programs of SDL calls (clears, fills,
      copies plain and not, mods, targets, viewports, clips, logical sizes, texture updates, locks and destruction before and after the
      present, several presents without a clear) run twice, with and without the hook, and every presented frame is the same, pixel by
      pixel. It prints how many frames took the hook; both kinds are many. The runtime is one file per program: two processes or two
      builds compare hashes.
- [ ] Cases of it by hand: scale 1, 6, unequal factors, a rectangle at each edge, one pixel outside (not noted), a texture changed
      between copy and present, one destroyed there, a frame with no clear after a noted one, a present twice in a row.
- [ ] In `starfall_frames` every frame but those that cannot takes the hook: the test build counts them, and `checks.sh` reads the count
      from a line that does not change the expected output (a build with a define that prints it).
- [ ] The remap is checked where it can be: the constants against PSL1GHT's identity and the byte order, worked out in a comment, by a
      plain C function that applies a remap word to a texel, tested on x86-64 and big-endian. Headless RPCS3 draws nothing, so colours
      on a screen are the owner's check.
- [ ] Counts, before and after, with 040's method: PPU instructions per pixel and pixels per frame for Starfall and for a plain
      1280x720 frame, in `docs/starfall.md` and `docs/sdlrender.md`, and the PS3 estimate from them, said to be an estimate.
- [ ] The normal build of Starfall runs headless in RPCS3 to its time lines, before and after, on the same machine: reported as emulator
      time.
- [ ] A new sample `colours` build is not needed: `sdlview`'s and `sdlfiles`' packages show colours; the report names which screen has
      pure red, green, blue and white, for the owner.
- [ ] Docs: `docs/translator.md` (the hook, what is noted), `docs/sdlrender.md`, `docs/starfall.md`, `docs/assessment.md` (029 done here).

## Files in scope
- `translator/runtime/{sdl.c,guest.h}`, `apps/breakout/source/{frame.c,frame.h,rgba.c,rgba.h,main.c}`, `apps/breakout/Makefile`
- `apps/sdlrender/{Makefile,source/main.c,source/guest.c}`, new `apps/sdlrender/source/picture.*`
- tests: `tests/{host,big-endian}/picture_test.*`, a remap test beside it, tests that use `rgba.c` today
- docs above; `.pipeline/042-faster-drawing/checks.sh` (from 041's: `git show 2fdbfb4^2~1:.pipeline/041-saving-files/checks.sh`)

## Steps
1. Measure before: counts, and the headless time lines of the base build. 2. Part A. 3. Part B in the runtime with `picture_test`.
4. The hook in `apps/sdlrender`, both builds. 5. Measure after; docs; `checks.sh`; packages of Starfall, Breakout and `sdlview`.

## Edge cases
- The PPU must not rewrite texels the RSX still reads: two textures in turn, for the small picture as well.
- A frame through the hook after one through the full texture, and back; the first frame; a video mode that is not 1280x720.
- The RSX's linear textures: pitch and alignment of small widths (a multiple of 64 bytes for the pitch), widths that are not powers of 2.
- Alpha in the screen's buffer: whatever the software path leaves there, the kept picture must leave too when it is drawn later.
- `SDL_RenderSetLogicalSize`, a scale or a viewport turn a plain rectangle into another: compare the final box, not the arguments.
- Noting must not move the virtual clock, the sound callback or any event.
- Writes to RSX memory are uncached: whole rows with `memcpy`, no reads back.

## Lanes and checks
`PRIVATE_WORDS=<word list> bash .pipeline/042-faster-drawing/checks.sh` in the lanes container ends with `ALL CHECKS PASSED`: host,
big-endian, switch-host (`HOST_TIMEOUT=60` when lanes run side by side), ps3-emulator (`xlat_*`, `saves_disk` and any test that uses
`frame.c`), all of switch-ps3-emulator; packages of Starfall and Breakout; privacy, scope, unchanged expected files. 0 failed.

## Checks for the owner
1. In RPCS3: install `starfall.pkg`, play: the picture looks as before, white stars are white, coloured things have the same colours,
   it is smooth. The log's time lines are read afterwards.
2. Start `sdlview.pkg` or the package the report names: red is red, green is green, blue is blue.
