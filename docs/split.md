# Split-Screen

Written by ticket 016. The engine draws 1 to 4 viewports at 720p, each with its own camera, as the 4-player kart
race will need. Split-Screen shows one static test scene from up to four cameras, with grey dividers and an
on-screen frame-time counter. Its picture is checked against a software reference.

## Build

Needs the PS3 SDK (`bash tools/ps3dev-setup.sh` once, then `source tools/ps3dev-env.sh` in each shell).

```
source tools/ps3dev-env.sh
make -C apps/split          # split.self (compiles shaders/lit.* and shaders/sprite.* with cgcomp)
make -C apps/split pkg      # split.pkg and split.gnpdrm.pkg ("Split-Screen", HBKR00016)
make -C apps/split clean    # removes build/ and every output
```

Build outputs land in `apps/split/` and `apps/split/build/` and are not committed; run `make clean` when you are
done. The build compiles `apps/split/source`, the portable engine code in `engine/src` (`mat4.c`, `asset.c`,
`viewport.c`, `sprite.c`, `font8x8.c` among them) and the PS3 video module in `engine/ps3`, with
`-O2 -Wall -Wextra -Werror`.

The **test build** is the same source with `SPLIT_TEST_FRAMES=300` and `SPLIT_TEST_VIEWPORTS=4`: it stops after 300
frames, prints no timing numbers and its counter shows `FRAME --.- MS`, so its screenshot is always the same. The
emulator lane builds it from `tests/ps3-emulator/split_frames/Makefile`, which includes `apps/split/Makefile`. The
variables left in your environment change the build: unset them for the real one, and run `make clean` before
building with other values.

The code: `apps/split/source/main.c` (programs, uniforms, meshes and the counter in RSX memory, the frame, pads,
timing, exit), `apps/split/source/scene.c` (objects, colours, cameras, light), `apps/split/source/models.h` (the
meshes of 3D Basics), the lit shaders (`shaders/lit.vcg`, `lit.fcg`, the same as 3D Basics') and the counter's
(`shaders/sprite.vcg`, `sprite.fcg`, copies of Sprites and Text's), `engine/src/viewport.c` (the layout) and
`video_set_viewport` / `video_reset_viewport` in `engine/ps3/video.c`.

`apps/split/models/regenerate.sh` writes `source/models.h` from `apps/basics3d/models/cube.gltf` and
`pyramid.gltf` with `tools/assetc.py`; the result is byte for byte `apps/basics3d/source/models.h`.

## What it shows

![The reference image: four views of a ring of coloured cubes and pyramids around a light grey cube, seen from four sides, with grey dividers between the quadrants, on dark blue](images/split-reference.png)

World space is right-handed with y up; the background is `0xff102040`, as in the other apps.

| Item | Value |
|---|---|
| Ring | 16 objects, object i at angle a = 22.5 degrees * i, position (6 sin a, 0, 6 cos a); cubes for even i, pyramids for odd i |
| Centre | one cube at the origin, drawn last |
| Size | the meshes' own (cube side 2; pyramid base 2x2, height 2): models are translations only, never scaled or turned |
| Colours | 17 base colours in `scene.c` (0 to 255 per channel); any two differ by more than 40 in some channel |
| Light | direction to the light `L = normalize(0.4, 0.9, 0.6)` |
| Colour | `base * (0.2 + 0.8 * max(0, dot(N, L)))`, as in 3D Basics |

The scene is static, so a screenshot does not depend on when it is taken. Culling is off.

It prints `split: start`, `split: viewports <n>` at start and on every change, `split: frame <n>` every 60 frames,
`split: frame time avg <us> us over 120 frames` every 120 frames (not in the test build) and
`split: done after <n> frames` to the TTY. A setup failure prints `split: error <what>` and exits.

The image above is `docs/images/split-reference.png`, made by `python3 tools/split-reference.py make
docs/images/split-reference.png` (1280x720, 4 viewports).

## Layout

`engine/include/engine/viewport.h` (portable C11, tested by `tests/host/viewport_test.c` in the host lane):
`viewport_layout(count, screen_w, screen_h, gap, out)` fills `count` rectangles `{x, y, w, h}` (pixels, origin
top-left, y down) and returns `count`, or -1 for a count outside 1 to 4, a gap below 0 or a screen too small.

- 1: the whole screen.
- 2: the top half (player 1) and the bottom half (player 2).
- 3 and 4: quadrants, player 1 top-left, 2 top-right, 3 bottom-left, 4 bottom-right. With 3 players the
  bottom-right quadrant stays empty and is painted grey.
- Rectangles are `gap` pixels apart (Split-Screen uses 4); with the dividers they tile the screen exactly. When the
  screen minus the gap is odd, the extra pixel goes to the right or bottom rectangle. At 1280x720 the quadrants are
  638x358 at x 0 and 642, y 0 and 362.

`viewport_aspect(rect)` gives `w / h` for the player's projection (the pixel aspect of its rectangle).

On the PS3, `video_set_viewport(x, y, w, h)` (`engine/ps3/video.h`) sets only:

- the viewport: `rsxSetViewport(context, x, y, w, h, 0, 1, {w/2, -h/2, 0.5, 0}, {x + w/2, y + h/2, 0.5, 0})`, all y
  counted down from the top of the screen like the scissor and `video_clear_rect`; clip y is up, so the y scale is
  negative. PSL1GHT's header suggests a bottom-up recipe (`y = H - Y - h`); it would swap the top and bottom players
  and is not used;
- the scissor: `rsxSetScissor(context, x, y, w, h)`, so nothing drawn for one player lands in another's rectangle.

It never sets the viewport clips: PSL1GHT's `rsxSetViewportClip` takes no x or y and always clips to
`[0, w-1] x [0, h-1]`, so a clip per rectangle would hide players 2 to 4 on hardware. The clips stay the whole
screen, as `video_begin_frame` sets them. `video_reset_viewport()` restores the whole-screen viewport and scissor
exactly as `video_begin_frame` sets them.

Each frame, in this order:

1. `video_begin_frame()`, `video_clear_screen(0xff102040)`, `video_clear_depth()` (the whole screen once);
2. depth test (`GCM_LESS`) and write on, the lit programs loaded, the light uniform;
3. for each player: `video_set_viewport` to its rectangle, then all 17 objects (attributes bound per mesh, `mvp`,
   `model` and `color` uniforms, `rsxDrawIndexArray`);
4. `video_reset_viewport()`;
5. the dividers and, with 3 players, the empty quadrant: `video_clear_rect` in grey `0xff404040`;
6. depth test and write off, blending on, the sprite programs, the font texture and the counter's attributes; the
   counter is drawn;
7. `video_flip()`.

Changing the number of viewports mid-run leaves no stale pixels: the whole screen is cleared every frame.

## Cameras

Player k (0 to 3) looks from angle a = 90 degrees * k around the ring: eye (9 sin a, 2.5, 9 cos a), target the
origin, up (0, 1, 0); `perspective(55 degrees, w / h of the player's rectangle, 0.5, 40)`. Player 1 looks from +z,
player 2 from +x, player 3 from -z and player 4 from -x. The view-projection of every object is computed again only
when the number of viewports changes.

## Counter

`FRAME 16.7 MS` in white at scale 2, its pen at (8, 8) of the whole screen, drawn with `engine/src/sprite.c`
(`text_layout` and the 8x8 font atlas) and the counter's own sprite shaders. The value is the average frame time
over the last 30 frames, in milliseconds with one decimal, measured from one return of `video_flip` to the next with
`__gettime` (as Sprites and Text does), shown at most as `99.9`; before the first frame it shows `FRAME --.- MS`,
and the test build always does.

The text is laid out every frame into one of two vertex buffers in RSX memory, one per colour buffer, so the PPU
never rewrites vertices the RSX may still be reading (`video_flip` waits for the previous flip before queueing the
next). The vertex cache is invalidated before the counter is drawn.

## Controls

- D-pad right: one more viewport (4 wraps to 1). D-pad left: one fewer (1 wraps to 4). On the press only, on any
  of up to 7 pads. The count starts at 4.
- START, or Quit Game from the PS button menu: exits.

## Checking a screenshot

Agents run the program without a screen with `bash tools/rpcs3-run.sh apps/split/split.self 20`: it ends
`rpcs3: timeout` with frame and frame-time lines in the TTY. The Null renderer draws nothing, so the picture needs
RPCS3 with a screen.

In RPCS3, install `split.pkg` (File > Install Packages) and start "Split-Screen" from the game list, with the
resolution scale at 100% so the frame is saved 1:1, and take a screenshot while it runs (F12 in the game window).
RPCS3 saves a PNG at the game's resolution, on the Mac in
`~/Library/Application Support/rpcs3/screenshots/HBKR00016/`. Then:

```
python3 tools/split-reference.py check <screenshot.png>                  # 4 viewports
python3 tools/split-reference.py check --viewports 2 <screenshot.png>    # after D-pad to 2 viewports
```

`tools/split-reference.py` (standard library) imports the renderer of `tools/basics3d-reference.py` with
`importlib` (matrices, glTF reader, rasteriser, PNG reader; it sets `sys.dont_write_bytecode` first, so no
`__pycache__` appears in `tools/`) and writes the layout rules above again in Python. Each player's triangles are
mapped into its rectangle and filled only inside it, with one depth buffer for the screen. `check` renders at the
screenshot's size with the given number of viewports.

**Samples:** on a grid every 16 pixels starting at (8, 8), a point is a sample when its 7x7 square lies inside one
player's rectangle, does not touch the counter's box (the top-left 224x32 pixels, room for `FRAME 99.9 MS` with a
margin) and shows one face or only background. Grey is sampled too (since 055): a point of the grid when its 3x3 square is all
divider or empty quadrant and, since a divider is only 4 pixels wide, also the points between those of the grid on its rows and columns. So the
number of viewports must be right: `check --viewports 3` on a 4-viewport picture fails 857 samples, all in the empty quadrant.
The counter is never sampled.
4390 samples at 1280x720 with 4 viewports, 4524 with 3, 4532 with 2, 3777 at 960x1080. A sample passes when R, G and B are each
within 24 of the expected colour. `check` prints `FAIL x y ...` for at most the first 20 failures, then
`split-reference: N passed, M failed`, and exits 0 only when M is 0; 2 (with a `split-reference:` line saying why)
for a file it cannot read (anything but an 8-bit RGB or RGBA, non-interlaced PNG) or one smaller than 320x240.

`make [--viewports N] [--swap-cameras | --no-scissor] <out.png> [<w> <h>]` writes the reference (default 1280x720,
4 viewports); the options may come anywhere on the line. `make` asserts that the base colours differ by more than
the tolerance and that there are at least 100 samples in the players' rectangles. Test-only images that must fail `check`:
`--swap-cameras` (players 1 and 2 exchange cameras; 731 of 4390 samples fail) and `--no-scissor` (each player's
objects mapped to its rectangle but filled over the whole screen, players 1 to 4 in order, so they spill into the
neighbours; 1877 fail).

## Checklist

For the owner. The main session may run checks 1 to 4 in RPCS3 on the owner's Mac; 5 needs a PS3 with HEN. Results
go into the ticket's report.

The package is made with `bash tools/package.sh split` ([toolchain.md](toolchain.md), "Packages for the owner").

1. **Picture and screenshot check:** install `split.pkg` and start Split-Screen. Expected: four views of the ring
   from four sides, grey dividers, the counter in the top-left showing a number that changes (no tool checks the
   counter). F12, then `python3 tools/split-reference.py check <screenshot.png>`: it must end `0 failed`.
2. **Viewports:** D-pad right and left: 1, 2, 3 and 4 viewports in turn (3 shows the empty grey quadrant); the TTY
   prints `split: viewports <n>` each time.
3. **Frame time:** record the counter with 4 viewports and with 1 in RPCS3 (not a pass or fail: RPCS3's speed is the
   Mac's).
4. **Exit:** START returns to the game list; the TTY ends `split: done after <n> frames`.
5. **Real PS3 (only if it runs HEN; otherwise "skipped: no HEN"):** with 4 viewports the counter shows 33.3 ms or
   less (30 fps) after a minute.
