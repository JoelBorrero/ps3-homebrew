# Sprites and Text

Written by ticket 012. Textured sprites and bitmap-font text through the RSX: a fixed scene of textured squares and
lines of text, from textures made in code at start, with alpha blending. The font is an 8x8 bitmap font drawn for
this project. The RSX setup of [Hello PS3](hello-ps3.md) and [First Triangle](first-triangle.md) is now one shared
module, `engine/ps3/video.c`.

## Build

Needs the PS3 SDK (`bash tools/ps3dev-setup.sh` once, then `source tools/ps3dev-env.sh` in each shell).

```
source tools/ps3dev-env.sh
make -C apps/sprites          # sprites.self (compiles shaders/sprite.vcg and sprite.fcg with cgcomp)
make -C apps/sprites pkg      # sprites.pkg and sprites.gnpdrm.pkg ("Sprites and Text", HBKR00012)
make -C apps/sprites clean    # removes build/ and every output
```

Build outputs land in `apps/sprites/` and `apps/sprites/build/` and are not committed; run `make clean` when you
are done. The build compiles `apps/sprites/source`, the portable engine code in `engine/src` and the PS3 video
module in `engine/ps3`.

The **test build** is the same source with `SPRITES_TEST_FRAMES=300`, which stops after 300 frames and prints no
timing numbers, and `SPRITES_TIME_WINDOW=120`. The emulator lane builds it from
`tests/ps3-emulator/sprites_frames/Makefile`, which includes `apps/sprites/Makefile`. Either variable left in your
environment changes the build: unset them for the real one, and run `make clean` before building with other values.

The code: `apps/sprites/source/main.c` (programs, uniform, textures, the frame, timing, pads, exit),
`apps/sprites/source/scene.c` (the tile texture and the scene's vertices), the two shaders in
`apps/sprites/shaders/`, `engine/src/sprite.c` (quads, the font atlas, text layout) and `engine/src/font8x8.c` (the
font). The texture and uniform calls follow PSL1GHT's `rsxtest` sample.

## What it shows

![The reference image: the title SPRITES & TEXT in white, four tiles (one large, one dimmed, one half see-through), every printable character in yellow and the digits in light blue, on dark blue](images/sprites-reference.png)

Everything sits in a 640x400 box centred on the screen (top-left `((W - 640) / 2, (H - 400) / 2)`), so it fits
every video mode; pixels are drawn 1:1, so the box looks the same size in pixels everywhere. The background is
`0xff102040`, as in Hello PS3. In box coordinates, in drawing order:

| Item | Where (x, y) | Size or scale | Colour (vertex RGBA) |
|---|---|---|---|
| Tile | (0, 48) | 64x64 (texel = 4x4 px) | (1, 1, 1, 1) |
| Tile | (80, 48) | 128x128 (texel = 8x8 px) | (1, 1, 1, 1) |
| Tile, dimmed | (224, 48) | 64x64 | (0.5, 0.5, 0.5, 1) |
| Tile, half transparent | (304, 48) | 64x64 | (1, 1, 1, 0.5) |
| Text `SPRITES & TEXT` | (0, 0) | scale 4 | (1, 1, 1, 1) |
| Text: characters 32 to 71 | (0, 192) | scale 2 | (1, 0.86, 0.31, 1) |
| Text: characters 72 to 111 | (0, 212) | scale 2 | same |
| Text: characters 112 to 126 | (0, 232) | scale 2 | same |
| Text `0123456789` | (0, 264) | scale 3 | (0.47, 0.86, 1, 1) |

It prints `sprites: start`, `sprites: frame <n>` every 60 frames, the frame-time line every 600 frames (see Frame
time) and `sprites: done after <n> frames` to the TTY. It exits when START is pressed on any of up to 7 pads, or
when Quit Game is chosen from the PS button menu. A setup failure prints `sprites: error <what>` and exits.

The image above is `docs/images/sprites-reference.png`, made by `python3 tools/sprites-reference.py make
docs/images/sprites-reference.png` (1280x720) from the same numbers and the glyphs in `engine/src/font8x8.c`.

## Shared video module

`engine/ps3/video.c` and `engine/ps3/video.h` (PS3 only; `engine/src` stays portable) are the RSX setup Hello PS3
and First Triangle each had in their own `video.c`, now shared by all three apps, which add `engine/ps3` to their
`SOURCES` and `INCLUDES`:

- `video_init(name)`: picks the first available resolution of 1280x720, 960x1080, 720x480 and 720x576 (1280x720
  first, so an HDTV shows square pixels), sets up the RSX, two colour buffers and a depth buffer. On failure it
  prints `<name>: error <what>` (for example `hello: error no usable video resolution`) and returns -1.
- `video_begin_frame()`: the render target, a full-screen scissor, the viewport and its 8 clips, colour writes on,
  smooth shading, and culling, depth test, depth write, blending, alpha test and stencil test off. An app that
  blends turns blending on after it.
- `video_clear_screen(color)`, `video_clear_rect(x, y, w, h, color)` (Hello PS3's digits), `video_flip()`,
  `video_finish()`, `video_width()`, `video_height()`, `video_context()`.

## Textures and byte order

Both textures are made in code at start into 128-byte aligned RSX memory (no image files; 014 brings the asset
converter):

- **The font atlas**, 128x48 texels: 16 columns by 6 rows of 8x8 cells; character `c` sits in cell `i = c - 32`,
  column `i % 16`, row `i / 16`. `font_atlas_fill` writes `0xFFFFFFFF` (opaque white) where a glyph pixel is set and
  `0x00FFFFFF` (transparent white) elsewhere, so the vertex colour tints the text and the background shows through.
- **The tile**, 16x16 opaque texels: a white border ring, a near-black `(16, 16, 16)` middle square (texels 6 to 9),
  and quadrants red `(255, 64, 64)` top-left, green `(64, 200, 64)` top-right, blue `(64, 96, 255)` bottom-left and
  yellow `(255, 210, 40)` bottom-right.

Each is `GCM_TEXTURE_FORMAT_A8R8G8B8 | GCM_TEXTURE_FORMAT_LIN`, pitch `w * 4`, `rsxtest`'s identity remap and
texture control, `GCM_TEXTURE_NEAREST` for min and mag (sharp texels), clamped to the edge, no gamma. The texture
cache is invalidated after the texels are written. Every sprite blends with `GCM_SRC_ALPHA,
GCM_ONE_MINUS_SRC_ALPHA` and `GCM_FUNC_ADD`.

A vertex is `sprite_vertex { float x, y, u, v, r, g, b, a; }`, 32 bytes: position in pixels (top-left origin, y
down) as attribute 0, texture coordinates as attribute 8 (`GCM_VERTEX_ATTRIB_TEX0`), colour as attribute 3. The
vertex shader maps pixels to clip space with the uniform `screen = {2 / W, -2 / H, -1, 1}`; the fragment shader
returns `tex2D(texture, texcoord) * color`. Each quad is two triangles, drawn as `GCM_TYPE_TRIANGLES`: the 4 tiles
with the tile texture, then all the text with the atlas. The vertices are written once at start.

**Byte order:** texels are `uint32_t` values `0xAARRGGBB` and vertices are `float`s, written by the PPU in its own
big-endian order, which is the RSX's: a texel sits in memory as the bytes A, R, G, B, and nothing is swapped. The
big-endian lane (`tests/big-endian/sprite_bytes.c`) checks those bytes. Wrong colours in a screenshot point at the
data, never at the check or its tolerance.

## Font

`engine/src/font8x8.c` holds `font8x8[95][8]`, ASCII 32 (space) to 126 (tilde): row 0 at the top, bit 7 of a row
byte the leftmost pixel. Every glyph was drawn cell by cell for this project; no font file, image or other font's
data was looked at, copied, traced or converted. Glyphs keep to columns 0 to 6 and rows 0 to 6, with descenders (g,
j, p, q, y, comma, semicolon, underscore) in row 7, so neighbours never touch. Look-alikes are kept apart: `0` has a
diagonal and `O` none, `1` has a flag and a wide foot, `I` has short bars at both ends, `l` a hook at the bottom,
and `5` a flat top where `S` is round.

The file's format is fixed so that `tools/sprites-reference.py` can read it: exactly 95 lines of
`  {0xNN, ..., 0xNN}, /* <character> */` in order, no hex prefix anywhere else (the comments for `*`, `/` and the
backslash name them in words).

`text_layout` places one 8 * scale square quad per character; the pen moves right 8 * scale per character, a space
moves it without drawing, `'\n'` returns it to the line's start and down 10 * scale, and any other byte outside 32 to
126 is drawn as `?`. `tests/host/sprite_test.c` tests the font, the atlas, quads and layout.

## Frame time

With the PPU's time base (`__gettime()`, ticks per second from `sysGetTimebaseFrequency()`): **frame** is the time
from one return of `video_flip` to the next, **cpu** the time from the start of a frame to just before `video_flip`.
Every 600 frames it prints

```
sprites: frame time avg <f> us, cpu avg <c> us over 600 frames
```

with whole microseconds averaged over those 600 frames (the first interval is measured from the end of setup). The
test build prints `sprites: frame time recorded over <window> frames` instead, so the lane's output is fixed. The
numbers are recorded in each ticket's report and are never a pass or a fail. At 60 Hz with vsync, frame is about
16667 us; in RPCS3 without a screen it printed 16661 to 17533 us, with cpu about 20 us.

## Checking a screenshot

Agents run the program without a screen with `bash tools/rpcs3-run.sh apps/sprites/sprites.self 20`: it ends
`rpcs3: timeout` with frame lines in the TTY. The Null renderer draws nothing, so the picture needs RPCS3 with a
screen.

In RPCS3, install `sprites.pkg` (File > Install Packages) and start "Sprites and Text" from the game list, with the
resolution scale at 100% so the frame is saved 1:1, and take a screenshot while it runs (F12 in the game window).
RPCS3 saves a PNG at the game's resolution, on the Mac in
`~/Library/Application Support/rpcs3/screenshots/HBKR00012/`; its log names the file. Then:

```
python3 tools/sprites-reference.py check <screenshot.png>
```

It takes the screenshot's size as the screen's (below 640x400 it exits 2) and checks 8644 samples: all 64 pixels of
the 8x8 cell of each of the 119 character positions (spaces included), every texel of the 4 tiles (256 each), each
at the centre of its block, and 4 background points near the corners. A sample passes when R, G and B are each
within 24 of the expected value (alpha is ignored), so a wrong glyph or texel fails. It prints `FAIL <item> ...` for
at most the first 20 failures, then `sprites-reference: N passed, M failed`, and exits 0 only when M is 0. A file it
cannot read (anything but an 8-bit RGB or RGBA, non-interlaced PNG) prints `sprites-reference: <reason>` and exits 2.

## Checklist

For the owner. The main session may run checks 1 to 5 on the owner's Mac (RPCS3 with firmware is installed there)
and show the owner the screenshot. Results go into the ticket's report.

The package is made with `bash tools/package.sh sprites` ([toolchain.md](toolchain.md), "Packages for the owner").

1. **Picture in RPCS3 on the Mac:** install `sprites.pkg` and start "Sprites and Text" from the game list.
   Expected: the reference image above: the title, four tiles (one large, one dimmed, one half see-through), every
   printable character in yellow and the digits in light blue, all sharp-edged, on dark blue. Report: matches or
   not, and whether every character is readable.
2. **Screenshot check:** F12 in the game window, then `python3 tools/sprites-reference.py check <screenshot.png>`.
   Report: its last line.
3. **Frame time:** after at least 600 frames, the `sprites: frame time avg ...` line from the TTY. Recorded only.
4. **Exit:** START. Expected: back to the game list.
5. **TTY:** the last line is `sprites: done after <n> frames`.
6. **Hello PS3 and First Triangle still work:** start each from the game list after reinstalling their packages;
   same picture as before, START exits.
7. **Real PS3 (only if it runs HEN; otherwise "skipped: no HEN"):** install the package from USB (as in
   [hello-ps3.md](hello-ps3.md)), compare the TV picture with the reference, exit with START and with PS button >
   Quit Game.
