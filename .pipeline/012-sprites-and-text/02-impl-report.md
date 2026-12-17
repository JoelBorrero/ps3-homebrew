---
status: done
round: 1
---
# Implementation report

## Done (map to acceptance criteria)
- [x] `engine/ps3/video.c`, `engine/ps3/video.h`: First Triangle's video module (moved with its history) plus Hello
      PS3's `video_clear_rect`; `video_init(const char *name)` prints `<name>: error <what>`; resolution order
      1280x720, 960x1080, 720x480, 720x576. `apps/hello` and `apps/triangle` add `engine/ps3` to `SOURCES` and
      `INCLUDES`, call `video_init("hello")` / `video_init("triangle")`; their `source/video.[ch]` are deleted.
      `hello_frames` and `triangle_frames` pass with unchanged expected files.
- [x] `engine/src/font8x8.c`, `engine/src/sprite.c`, `engine/include/engine/font8x8.h`,
      `engine/include/engine/sprite.h`: C11, includes only `<stdint.h>`, `<stddef.h>` and `engine/` headers. The font
      file has exactly 95 glyph lines in the fixed format and 760 `0x` in all.
- [x] `tests/host/sprite_test.c`: the 95 glyphs (space empty, others not, no column 7), the atlas cell of `'A'`,
      `sprite_quad`'s 6 vertices, `"AB C"` (18 vertices, positions and UVs), `"A\nB"`, byte 200 and a tab as `'?'`,
      the empty string (0), too small `max` (-1, nothing written), NULL out, NULL text, scale 0.
- [x] `tests/big-endian/sprite_bytes.c`: `sizeof(sprite_vertex)` 32, `x = 1.0f` is `3f 80 00 00`, atlas texels
      `ff ff ff ff` and `00 ff ff ff` in memory.
- [x] `apps/sprites/`: `Makefile` (`Sprites and Text`, `HBKR00012`, `SPRITES_TEST_FRAMES`, `SPRITES_TIME_WINDOW`),
      `source/main.c`, `source/scene.c`, `source/scene.h`, `shaders/sprite.vcg`, `shaders/sprite.fcg`, as decisions
      4 to 8 and 10.
- [x] `tests/ps3-emulator/sprites_frames/Makefile` and `sprites_frames.expected` (300 frames, window 120).
- [x] `tools/big-endian-lane.sh`: `-I <repo>/engine/include`, the repo found from the script's folder; header
      comment says so.
- [x] `tools/sprites-reference.py` (`make`, `check`, 8644 samples at every resolution) and
      `docs/images/sprites-reference.png` (1280x720).
- [x] `docs/sprites-and-text.md`; `docs/hello-ps3.md` and `docs/first-triangle.md` point at `engine/ps3/video.c` and
      give the new resolution order; `docs/third-party.md` PSL1GHT row adds 012.
- [x] No personal data, binaries or build output; only files in scope changed (checks 6 and 7).

Build sizes (normal build, in the lanes container): `sprites.self` 116128 bytes, `sprites.pkg` and
`sprites.gnpdrm.pkg` 131888 bytes each, `sprite.vpo` 224 bytes, `sprite.fpo` 128 bytes.

**How the glyphs were made:** all 95 glyphs were drawn by hand, cell by cell, as 7-column by 8-row `#`/`.` pictures
in a scratch script outside the repo, converted to the row bytes, then rendered back from `engine/src/font8x8.c` as
ASCII art and looked over. No font file, image or other font's data was looked at, copied, traced or converted.
Look-alikes were kept apart on purpose: `0` has a diagonal and `O` none; `1` has a flag and a wide foot, `I` short
bars at both ends, `l` a hook at the bottom, `|` a plain line; `5` has a flat top and `S` is round; `g`, `q` and `y`
differ in their tops and tails. All glyphs stay in columns 0 to 6; only descenders (g j p q y , ; _) use row 7.

## Deviations from plan (and why)
- `sprite_quad` and `text_layout` colour vertices white when `rgba` is NULL (the plan does not say; it avoids a
  crash and is documented in `sprite.h`).
- `video_clear_rect` sets the scissor back to the whole screen after its clear (Hello PS3's version left the
  rectangle as scissor; harmless there, but a later draw in the shared module would have been clipped).
- `sprites_init` also fails with `sprites: error screen WxH is smaller than the 640x400 scene` if a mode below
  640x400 were ever picked (cannot happen with the four modes listed).
- The comment of the backslash glyph names it in words too (`/* backslash */`), like `*` and `/`.
- The host test also checks a tab drawn as `'?'` and the empty string.
- The big-endian lane needed no `tools/cross-setup.sh`: the lanes image already has the cross compilers.

## Lanes run
All inside the lanes container (`docker run --rm --platform linux/amd64 -v ps3dev-opt:/opt -v "$PWD":/src -w /src
ps3-homebrew-lanes bash -c 'source tools/ps3dev-env.sh; ...'`).
- host: `bash tools/host-lane.sh` - `host lane: 2 passed, 0 failed`
- big-endian: `bash tools/big-endian-lane.sh` - `big-endian lane: 2 passed, 0 failed`
- ps3-emulator: `bash tools/ps3-emulator-lane.sh` - `ps3-emulator lane: 4 passed, 0 failed` (hello_frames,
  lane_selftest, sprites_frames, triangle_frames; 64 s for the whole lane)
- normal build run: `bash tools/rpcs3-run.sh apps/sprites/sprites.self 20` - frame lines up to `sprites: frame 540`,
  no `sprites: error`, last line `rpcs3: timeout`. A 40 s run printed
  `sprites: frame time avg 17533 us, cpu avg 23 us over 600 frames`, then `16669 us, cpu avg 17 us` and
  `16661 us, cpu avg 19 us` (RPCS3 headless, Null renderer; recorded only).
- checks: `PRIVATE_WORDS=<word list> bash .pipeline/012-sprites-and-text/checks.sh` - `ALL CHECKS PASSED`
- real-ps3: the owner (checklist item 7).
- `make clean` was run in `apps/hello`, `apps/triangle` and `apps/sprites`; `git status` shows only source files.

## Known gaps / doubts
- The picture itself is unverified by agents: RPCS3 headless uses the Null renderer. Only the owner's screenshot
  check (items 1 and 2) proves the texel byte order, nearest sampling, blending and the uniform on the RSX.
- The dimmed tile's expected channel is `round(127.5)` = 128; the RSX may give 127 or 128, well within the
  tolerance of 24.
- The 128x48 atlas is a non-power-of-two linear texture; linear (`LIN`) textures allow that, but it is first tried
  here.

## Owner's checklist and results
1. **Picture in RPCS3 on the Mac:** install `sprites.pkg` and start "Sprites and Text" from the game list. Expected:
   the reference image: the title, four tiles (one large, one dimmed, one half see-through), every printable
   character in yellow and the digits in light blue, all sharp-edged, on dark blue. Report: matches or not, and
   whether every character is readable.
   Result: passed, run by the main session on the owner's Mac (RPCS3 0.0.44-20772-5a561078, firmware 4.93, Vulkan, 1280x720). Installed as HBKR00012 and started from the game list: title, four tiles (large, dimmed, half see-through), every character and the digits, sharp-edged, on dark blue; every character readable.
   Log or screenshot:
2. **Screenshot check:** F12 in the game window, then `python3 tools/sprites-reference.py check <screenshot.png>`.
   Report: its last line.
   Result: passed. `sprites-reference: 8644 passed, 0 failed` on RPCS3's F12 screenshot (1280x720).
   Log or screenshot:
3. **Frame time:** after at least 600 frames, the `sprites: frame time avg ...` line from the TTY. Recorded only.
   Result: recorded. `sprites: frame time avg 29417 us, cpu avg 281 us over 600 frames` (first window, includes RPCS3's start-up shader compiling), then `25263 us, cpu avg 50 us`: about 40 frames per second in RPCS3 on this Mac. Not a gate.
   Log or screenshot:
4. **Exit:** START. Expected: back to the game list.
   Result: passed. Return (Start) ended the program; RPCS3 went back to its game list.
   Log or screenshot:
5. **TTY:** the last line is `sprites: done after <n> frames`.
   Result: passed. `sprites: done after 1410 frames`.
   Log or screenshot:
6. **Hello PS3 and First Triangle still work:** start each from the game list after reinstalling their packages;
   same picture as before, START exits.
   Result: passed. Both reinstalled from this branch's packages and started from the game list. Hello PS3 counted frames and exited on START (`hello: done after 403 frames`); First Triangle showed the triangle, its F12 screenshot gave `triangle-reference: 9 passed, 0 failed`, and START exited (`triangle: done after 468 frames`).
   Log or screenshot:
7. **Real PS3 (only if it runs HEN; otherwise "skipped: no HEN"):** install the package from USB, compare the TV
   picture with the reference, exit with START and with PS button > Quit Game.
   Result: skipped, not tested (HEN on the target PS3 is still an open question).
   Log or screenshot:
