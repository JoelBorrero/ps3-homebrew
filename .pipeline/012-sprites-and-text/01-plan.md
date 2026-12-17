---
status: approved
ticket: 012
base_sha: 9fa4a7c
lanes: host, big-endian, ps3-emulator, real-ps3
round: 1
---
# 012: Sprites and text

## Goal
Textured sprites and bitmap-font text through the RSX: a program draws a fixed scene of textured squares and lines of
text, from textures made in code at start, with alpha blending. The font is an 8x8 bitmap font drawn for this
project. A frame-time counter prints its average over 600 frames (recorded, not a gate). The RSX setup of Hello PS3
and First Triangle becomes one shared module in `engine/ps3/`. A host script makes the reference image and checks an
RPCS3 screenshot against it, now at every font pixel and every sprite texel, so a wrong glyph or texel fails.

## Found while planning (verified in this session)
- **Texture calls, from PSL1GHT's `rsxtest`** (`samples/graphics/rsxtest/source/main.cpp`, MIT): texels in
  `rsxMemalign(128, w * h * 4)` memory, offset from `rsxAddressToOffset`; `rsxInvalidateTextureCache(context,
  GCM_INVALIDATE_TEXTURE)`; a `gcmTexture` with `format = GCM_TEXTURE_FORMAT_A8R8G8B8 | GCM_TEXTURE_FORMAT_LIN`,
  `mipmap = 1`, `dimension = GCM_TEXTURE_DIMS_2D`, `cubemap = GCM_FALSE`, the identity `remap` (each of R, G, B, A
  `GCM_TEXTURE_REMAP_TYPE_REMAP` from its own `GCM_TEXTURE_REMAP_COLOR_*`), `depth = 1`, `location =
  GCM_LOCATION_RSX`, `pitch = w * 4`; then `rsxLoadTexture(context, unit, &tex)`, `rsxTextureControl(context, unit,
  GCM_TRUE, 0 << 8, 12 << 8, GCM_TEXTURE_MAX_ANISO_1)`, `rsxTextureFilter(...)` and `rsxTextureWrapMode(...)`. The
  unit is `rsxFragmentProgramGetAttrib(fpo, "texture")->index` for a Cg `uniform sampler2D texture`.
- **Texel byte order:** `rsxtest` stores each texel as the bytes A, R, G, B in memory. On the big-endian PPU that is
  a `uint32_t` holding `0xAARRGGBB`, the same form as clear colours.
- **Vertex uniforms:** `rsxVertexProgramGetConst(vpo, "<name>")` and `rsxSetVertexProgramParameter(context, vpo,
  param, const f32 *value)`, as `rsxtest` sets its matrices.
- **Timer:** `__gettime()` in `<ppu-asm.h>` reads the time base (`mftb`); `sysGetTimebaseFrequency()` in
  `<sys/systime.h>` gives its ticks per second.
- **Resolutions:** the apps today pick the first available of 960x1080, 1280x720, 720x480, 720x576. The smallest
  width is 720 and the smallest height 480. 960x1080 is shown stretched 2:1 sideways on a 1080p TV, so a pixel scene
  drawn there would not look like the reference (decision 2 changes the order).
- **Lane timing on the Mac:** `bash tools/ps3-emulator-lane.sh tests/ps3-emulator/triangle_frames` (300 frames, build
  included) took 23 s in the container; the lane's limit is `PS3_TIMEOUT=60` per run.
- **The big-endian lane has no `-I engine/include`** (`tools/big-endian-lane.sh`, the compile line), unlike the host
  lane, so a test that includes engine sources cannot build there yet.
- **Engine code today:** `engine/src/segments.c` is portable C11 (no platform headers), tested by
  `tests/host/segments_test.c`; `apps/hello/Makefile` compiles `engine/src` into Hello PS3. Host lane tests `#include`
  the engine `.c` files they test.
- **On the owner's Mac** the agent lanes run in the x86-64 Ubuntu container as in 011 (see 011's summary): at
  `base_sha` the host lane ends `host lane: 1 passed, 0 failed` and the emulator lane `3 passed, 0 failed`. The
  big-endian lane needs `bash tools/cross-setup.sh` once in that container's `/opt` volume (not yet run there).

## Decisions (planner)
1. **A new app, `apps/sprites`** ("Sprites and Text", `HBKR00012`), built like `apps/triangle` (includable
   `Makefile`, absolute paths, shader rules, test build by `SPRITES_TEST_FRAMES`).
2. **One shared PS3 video module, `engine/ps3/video.c` and `engine/ps3/video.h`** (PS3 only; `engine/src` stays
   portable). It is `apps/triangle/source/video.c` plus Hello PS3's `video_clear_rect`, and `video_init(const char
   *name)` takes the program name for its error lines (`<name>: error <what>`). `video_begin_frame` keeps the state
   First Triangle sets (blending off). The resolution order becomes 1280x720, 960x1080, 720x480, 720x576 for all
   three apps, so an HDTV gets square pixels; Hello PS3 and First Triangle draw from the screen's size and are
   unaffected. `apps/hello` and `apps/triangle` switch to it and their own `video.c` and
   `video.h` are deleted; their behaviour and their lane tests' expected files do not change. Hello PS3's failure
   lines gain the word `error` (`hello: error no usable video resolution`); docs that quote them are updated.
3. **Portable engine code in `engine/src`, tested in the host and big-endian lanes:**
   - `font8x8.c` / `engine/include/engine/font8x8.h`: `extern const uint8_t font8x8[95][8]` for ASCII 32 to 126.
     Its format is fixed so a script can read it: exactly 95 lines of the form `  {0xNN, 0xNN, 0xNN, 0xNN, 0xNN,
     0xNN, 0xNN, 0xNN}, /* <character> */` in order (two hex digits each, `/* */` comments only, no `0x` anywhere
     else in the file; the comment for `*` and `/` names them in words).
     Row 0 is the top; bit 7 of a row byte is the leftmost pixel. Space (32) is all zero; every other glyph has at
     least one pixel set. The glyphs are drawn for this project: uppercase, lowercase, digits and punctuation, each
     within columns 0 to 6 and rows 0 to 6 where it fits (descenders may use row 7), so neighbours never touch. Not
     copied or traced from any existing font.
   - `sprite.c` / `engine/include/engine/sprite.h`:
     - `typedef struct { float x, y, u, v, r, g, b, a; } sprite_vertex;` (32 bytes, the stride; `x, y` in pixels,
       origin at the top-left of the screen, y down; `u, v` in 0 to 1).
     - `int sprite_quad(sprite_vertex *out, int max, float x, float y, float w, float h, float u0, float v0,
       float u1, float v1, const float rgba[4])`: writes 6 vertices, two triangles (top-left, bottom-left,
       top-right) and (top-right, bottom-left, bottom-right), returns 6, or -1 writing nothing when `out` is NULL or
       `max < 6`.
     - The font atlas: 16 columns by 6 rows of 8x8 cells, 128x48 texels; character `c` sits in cell
       `i = c - 32`, column `i % 16`, row `i / 16`. `void font_atlas_fill(uint32_t *texels)` writes 128 * 48 texels,
       row-major, `0xFFFFFFFF` where a glyph pixel is set and `0x00FFFFFF` elsewhere.
     - `int text_layout(sprite_vertex *out, int max, const char *s, float x, float y, int scale,
       const float rgba[4])`: one quad per character, `8 * scale` pixels square, its UVs the character's cell
       (`u0 = col * 8 / 128.0`, `v0 = row * 8 / 48.0`, `u1 = (col * 8 + 8) / 128.0`, `v1 = (row * 8 + 8) / 48.0`);
       the pen moves right `8 * scale` per character; a space moves the pen and writes nothing; `'\n'` returns the
       pen to `x` and moves down `10 * scale`; any other byte outside 32 to 126 is drawn as `'?'`. Returns the
       number of vertices written, or -1 writing nothing when `out` or `s` is NULL, `scale < 1` or the text needs
       more than `max` vertices.
   - Portable files include only `<stdint.h>`, `<stddef.h>`, `<string.h>` and `"engine/..."` headers. Hello PS3
     also compiles them (it builds all of `engine/src`); unused, harmless.
   - Byte order: texels are `uint32_t` values `0xAARRGGBB` and vertices are `float`s, written by the PPU in its own
     big-endian order, which is the RSX's: nothing is swapped. The big-endian lane test checks the bytes in memory.
4. **Shaders, written for this project.** `sprite.vcg`: inputs `float2 position : POSITION`, `float2 texcoord :
   TEXCOORD0`, `float4 color : COLOR`, `uniform float4 screen`; outputs `float4(position * screen.xy + screen.zw,
   0, 1)` as `POSITION`, the texcoord as `TEXCOORD0` and the colour as `COLOR`. `screen = {2 / W, -2 / H, -1, 1}` maps
   pixels to clip space (y flips); with the viewport of 011 a pixel edge at integer `x` lands on the screen's pixel
   edge `x`. `sprite.fcg`: `uniform sampler2D texture`, output `tex2D(texture, texcoord) * color` as `COLOR`.
   Attributes: `GCM_VERTEX_ATTRIB_POS` (2 `F32`, offset 0), `GCM_VERTEX_ATTRIB_TEX0` (2 `F32`, offset 8),
   `GCM_VERTEX_ATTRIB_COLOR0` (4 `F32`, offset 16), stride 32.
5. **Textures, made in code at start into RSX memory** (no image files; 014 brings the asset converter): the font
   atlas (`font_atlas_fill`) and a 16x16 tile, `A8R8G8B8 | LIN`, pitch `w * 4`, `rsxtest`'s remap and control,
   `GCM_TEXTURE_NEAREST` for min and mag with `GCM_TEXTURE_CONVOLUTION_QUINCUNX`, `GCM_TEXTURE_CLAMP_TO_EDGE` for
   s, t and r. Filter bias 0; wrap mode's `unsignedRemap` `GCM_TEXTURE_UNSIGNED_REMAP_NORMAL`, `zfunc`
   `GCM_TEXTURE_ZFUNC_NEVER` and `gamma` 0 (a gamma bit would change every colour). Texture cache invalidated after the texels are written. The tile (texel `(tx, ty)`, opaque): the
   border ring (`tx` or `ty` is 0 or 15) white `(255, 255, 255)`; else the middle square (`tx` and `ty` in 6 to 9)
   `(16, 16, 16)`; else by quadrant, top-left `(255, 64, 64)`, top-right `(64, 200, 64)`, bottom-left
   `(64, 96, 255)`, bottom-right `(255, 210, 40)` (left is `tx < 8`, top is `ty < 8`).
6. **Blending** for every sprite: `rsxSetBlendEnable(GCM_TRUE)`, `rsxSetBlendFunc(GCM_SRC_ALPHA,
   GCM_ONE_MINUS_SRC_ALPHA, GCM_SRC_ALPHA, GCM_ONE_MINUS_SRC_ALPHA)`, `rsxSetBlendEquation(GCM_FUNC_ADD,
   GCM_FUNC_ADD)`, set after `video_begin_frame` each frame.
7. **The scene is fixed, in pixels, inside a 640x400 box** whose top-left is `ox = (W - 640) / 2`,
   `oy = (H - 400) / 2` (integer division), so it fits every resolution of the list. Background `0xff102040`. In box
   coordinates, in drawing order:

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

   The vertices are written once at start into 128-byte aligned RSX memory: the 4 tiles first, then the text. Each
   frame draws the tiles with the tile texture, then the text with the atlas, as `GCM_TYPE_TRIANGLES`.
8. **Frame time.** With the time base: `frame` = time from one return of `video_flip` to the next; `cpu` = time from
   the start of a frame (before `video_begin_frame`) to just before `video_flip`. After each frame's flip and count,
   every 60 frames `sprites: frame <n>`; every 600 frames
   `sprites: frame time avg <f> us, cpu avg <c> us over 600 frames` (whole microseconds, averages over the last 600
   frames; the first frame's interval is measured from the end of setup). The window is
   `SPRITES_TIME_WINDOW` frames (a compile-time define, default 600; the line says the real number). A test build
   (`SPRITES_TEST_FRAMES` set) prints `sprites: frame time recorded over <window> frames` instead (no numbers, so the
   lane output is fixed). The emulator test uses a window of 120 and 300 frames, which stays well inside the lane's
   60 s limit (decision from the plan review; 600 frames had not been timed). Recorded in the
   report from the owner's RPCS3; never a pass or fail.
9. **The reference** `docs/images/sprites-reference.png` (1280x720) is made by `tools/sprites-reference.py`
   (standard library only), which reads the glyphs from `engine/src/font8x8.c` (the 760 hex bytes of the array, in
   order; anything else is an error) and repeats decisions 5 to 7 in Python: an opaque item replaces the pixel with
   `round(texel * colour)`; the half-transparent tile gives `round(0.5 * texel + 0.5 * background)`; text pixels
   are the text colour times 255, rounded, where the glyph bit is set, otherwise the pixel below is kept.
   `check <png>` takes the screenshot's size as W and H (it must be the frame at 1:1, RPCS3's resolution scale
   100%; below 640x400 it exits 2) and samples, for every character position of every text line, spaces included,
   all 64 pixels of its 8x8 cell (set or not), and every texel of every tile: the pixel at `(left + s / 2, top + s / 2)` of the `s` by `s` block (integer
   division), plus 4 background points near the screen's corners. A sample passes when R, G and B are each within 24.
   It prints `FAIL <item> ...` for at most the first 20 failures, then `sprites-reference: N passed, M failed`, and
   exits 0 only when M is 0. The total is 8644 at every resolution: 119 character positions times 64, 4 tiles times
   256 texels, and 4 background points. The script finds `engine/src/font8x8.c` from its own location
   (`../engine/src/font8x8.c`), reads only the 95 array lines of the fixed format (decision 3) and exits 2 if there
   are not exactly 95.
10. **Same TTY and exit as First Triangle**, with `sprites:` lines, START on up to 7 pads or Quit from the PS
    button menu, `sprites: done after <n> frames` and `sysProcessExit(0)`.

## Non-goals
- No image files or asset loading (014), no sprite movement, rotation or animation, no per-frame vertex updates, no
  depth or 3D (015), no packed (`U8`) vertex colours, no frame-time number on screen.
- No Mac container recipe in the repo (backlog), no change to `tools/triangle-reference.py`.

## Acceptance criteria (testable)
Numbers in brackets are the checks in `checks.sh`.
- [ ] **`engine/ps3/video.c`, `engine/ps3/video.h`** as decision 2; `apps/hello` and `apps/triangle` build with them
      (`SOURCES` and `INCLUDES` add `engine/ps3`), their `source/video.c` and `source/video.h` are gone, and the
      emulator lane still passes `hello_frames` and `triangle_frames` with unchanged expected files. [1, 3, 8]
- [ ] **`engine/src/font8x8.c`, `engine/src/sprite.c`, `engine/include/engine/font8x8.h`,
      `engine/include/engine/sprite.h`** as decision 3, C11 with no platform headers. [1, 3]
- [ ] **`tests/host/sprite_test.c`** checks: the 95 glyphs (space empty, others not; no pixel in column 7),
      `font_atlas_fill` at the cell of `'A'` against `font8x8`, `sprite_quad`'s 6 vertices, `text_layout` for
      `"AB C"` (18 vertices, positions and UVs), `"A\nB"`, a byte 200 drawn as `'?'`, too small `max` (-1, nothing
      written), NULL and `scale 0` (-1). Prints what it checks and exits 0. [3]
- [ ] **`tests/big-endian/sprite_bytes.c`** checks that `sizeof(sprite_vertex)` is 32, the bytes of a vertex with
      `x = 1.0f` start `3f 80 00 00`, and an atlas texel set to `0xFFFFFFFF` and one at `0x00FFFFFF` are the bytes
      `ff ff ff ff` and `00 ff ff ff` in memory. [3]
- [ ] **`apps/sprites/`**: `Makefile`, `source/main.c`, `source/scene.c`, `source/scene.h`, `shaders/sprite.vcg`,
      `shaders/sprite.fcg`. [1, 4]
  - `make` builds `sprites.self` (both shaders compiled during the build, none committed); `make pkg` builds
    `sprites.pkg` and `sprites.gnpdrm.pkg` with `TITLE := Sprites and Text`, `APPID := HBKR00012`,
    `CONTENTID := UP0001-HBKR00012_00-0000000000000000`; `make clean` removes `build/` and every output. Built with
    `-O2 -Wall -Wextra -Werror`; `SPRITES_TEST_FRAMES` (default empty) becomes `-DSPRITES_TEST_FRAMES=<n>`; shader
    objects first and the C objects depend on the generated shader headers, as in `apps/triangle`.
  - At start: `video_init("sprites")`, the programs, the `screen` uniform and the sampler's unit, both textures and
    the vertices (decisions 4, 5, 7). Any setup failure prints `sprites: error <what>` and exits with
    `sysProcessExit(1)`.
  - Each frame: `video_begin_frame`, clear to `0xff102040`, blending (decision 6), bindings and programs, the
    `screen` uniform, the tiles with the tile texture, the text with the atlas, `video_flip`; timing, TTY and exit as
    decisions 8 and 10.
- [ ] **`tests/ps3-emulator/sprites_frames/Makefile`** (a clear `$(error ...)` without `PS3_REPO`, exports
      `SPRITES_TEST_FRAMES := 300` and `SPRITES_TIME_WINDOW := 120`, includes `$(PS3_REPO)/apps/sprites/Makefile`,
      which turns `SPRITES_TIME_WINDOW` into `-DSPRITES_TIME_WINDOW=<n>` when set) and **`sprites_frames.expected`**:
      `sprites: start`, `sprites: frame 60`, `sprites: frame 120`, `sprites: frame time recorded over 120 frames`,
      `sprites: frame 180`, `sprites: frame 240`, `sprites: frame time recorded over 120 frames`,
      `sprites: frame 300`, `sprites: done after 300 frames`. [3]
- [ ] **`tools/big-endian-lane.sh`** compiles with `-I <repo>/engine/include` (the repo found from the script's own
      folder, as the host lane does); its header comment says so. [3]
- [ ] **`tools/sprites-reference.py`**, standard library only: `make <out.png> [<w> <h>]` (default 1280x720, same
      pixels every run) and `check <png>` as decision 9; unreadable or unsupported PNG (anything but 8-bit RGB or
      RGBA, non-interlaced) prints `sprites-reference: <reason>` and exits 2. [2]
- [ ] **`docs/images/sprites-reference.png`**: the pixels of `make` at 1280x720. [2]
- [ ] **`docs/sprites-and-text.md`**: build, what it shows (with the reference image), the shared video module,
      textures and byte order, the font, frame time, checking a screenshot, and the owner's checklist. `docs/hello-ps3.md`
      and `docs/first-triangle.md` point at `engine/ps3/video.c` instead of their old `video.c`. [5]
- [ ] **`docs/third-party.md`**: the PSL1GHT row adds 012: `apps/sprites` and `engine/ps3` follow `rsxtest`'s
      texture and uniform calls (written for this project, nothing copied). [5]
- [ ] No personal data, email addresses, binaries or build output (the PNGs under `docs/images/` are the only
      binaries); only files in scope changed. [6, 7]

## Files in scope
- New: `engine/ps3/video.c`, `engine/ps3/video.h`, `engine/src/font8x8.c`, `engine/src/sprite.c`,
  `engine/include/engine/font8x8.h`, `engine/include/engine/sprite.h`, `apps/sprites/Makefile`,
  `apps/sprites/source/main.c`, `apps/sprites/source/scene.c`, `apps/sprites/source/scene.h`,
  `apps/sprites/shaders/sprite.vcg`, `apps/sprites/shaders/sprite.fcg`, `tests/host/sprite_test.c`,
  `tests/big-endian/sprite_bytes.c`, `tests/ps3-emulator/sprites_frames/Makefile`,
  `tests/ps3-emulator/sprites_frames.expected`, `tools/sprites-reference.py`, `docs/images/sprites-reference.png`,
  `docs/sprites-and-text.md`
- Changed: `tools/big-endian-lane.sh`, `apps/hello/Makefile`, `apps/hello/source/main.c`, `apps/triangle/Makefile`, `apps/triangle/source/main.c`,
  `docs/hello-ps3.md`, `docs/first-triangle.md`, `docs/third-party.md`
- Deleted: `apps/hello/source/video.c`, `apps/hello/source/video.h`, `apps/triangle/source/video.c`,
  `apps/triangle/source/video.h`
- `.pipeline/012-sprites-and-text/02-impl-report.md`

## Steps
1. `engine/ps3/video.*`; switch `apps/hello` and `apps/triangle`; the emulator lane must still pass 3 of 3.
2. `font8x8`, `sprite`, the host and big-endian tests; both lanes pass.
3. `tools/sprites-reference.py` and the reference image.
4. `apps/sprites`, its emulator test (lane 4 of 4) and a normal-build run with
   `bash tools/rpcs3-run.sh apps/sprites/sprites.self 20` (frame lines, `rpcs3: timeout`, no `sprites: error`). Then
   `make clean` in every app.
5. Docs; `checks.sh` until `ALL CHECKS PASSED`; the report, with the build sizes, how the glyphs were designed
   (drawn cell by cell for this project; no font file, image or other font's data was looked at or converted), and
   anything that differed from the plan.

## Edge cases
- Byte order: texels `0xAARRGGBB` and big-endian floats, checked in the big-endian lane; a texel order mistake shows
  as wrong colours in `check`. The fix is always in the data, never in `check` or its tolerance.
- Nearest sampling at pixel centres: a pixel's centre is at `+0.5`, never on a texel edge, because every sprite and
  glyph starts on a whole pixel and its scale is a whole number. `check` samples inside each block, away from edges.
- Resolutions: the 640x400 box fits 720x480 and 960x1080; `check` places its samples from the screenshot's size.
- Determinism: the test build's TTY has no timing numbers; `make` writes the same pixels every run.
- Text input: NULL, empty string (0 vertices), bytes above 126 and control bytes other than `'\n'`.

## Lanes and checks
`lanes: host, big-endian, ps3-emulator, real-ps3`. On the Mac, agents run the lanes and `checks.sh` inside the
lanes container: `docker run --rm --platform linux/amd64 -v ps3dev-opt:/opt -v "$PWD":/src -w /src
ps3-homebrew-lanes bash -c '<command>'`. Run `bash tools/cross-setup.sh` there once first (it installs into `/opt`).
The implementer runs `checks.sh` (with `PRIVATE_WORDS` set) and the adversary runs it again; it must end with
`ALL CHECKS PASSED`. Its checks:
1. The new files exist and are not empty; the old app `video.*` files are gone; the Python script compiles.
2. Reference: `make` twice gives the committed pixels; `check` passes on it and on one made at 960x1080 and at
   720x480, each with 8644 samples; fails (exit 1) on an all-background image, on one with red and blue swapped and
   on one with a single glyph pixel changed; exits 2 on a non-PNG file and on a 320x200 image; a copy of the script
   beside a `font8x8.c` with one glyph changed makes different pixels.
3. Lanes (the lanes image now has the cross compilers): host `host lane: 2 passed, 0 failed`; big-endian `big-endian lane: 2 passed, 0 failed`; emulator
   `ps3-emulator lane: 4 passed, 0 failed`, with `sprites_frames.expected` as planned.
4. The app: `make` and `make pkg` in a copy give `sprites.self`, `sprites.pkg` and `sprites.gnpdrm.pkg` with both
   shaders compiled; the normal build runs until the timeout with `sprites: start` and `sprites: frame 60` and no
   error; the source uses the calls of decisions 4 to 6.
5. Docs: `docs/sprites-and-text.md` has its headings and the image link; the PSL1GHT row names `apps/sprites`; no
   doc still names `apps/hello/source/video.c` or `apps/triangle/source/video.c`.
6. No personal data, email address, binaries or build output except the two reference PNGs.
7. Only files in scope changed since `base_sha` (this folder excluded).
8. Hello PS3 and First Triangle still build their normal and package targets.

## Checks for the owner
The main session may run checks 1 to 5 on the owner's Mac (RPCS3 with firmware is installed there) and show the
owner the screenshot. Results go into the report.
1. **Picture in RPCS3 on the Mac:** install `sprites.pkg` and start "Sprites and Text" from the game list. Expected:
   the reference image: the title, four tiles (one large, one dimmed, one half see-through), every printable
   character in yellow and the digits in light blue, all sharp-edged, on dark blue. Report: matches or not, and
   whether every character is readable.
2. **Screenshot check:** F12 in the game window, then `python3 tools/sprites-reference.py check <screenshot.png>`.
   Report: its last line.
3. **Frame time:** after at least 600 frames, the `sprites: frame time avg ...` line from the TTY. Recorded only.
4. **Exit:** START. Expected: back to the game list.
5. **TTY:** the last line is `sprites: done after <n> frames`.
6. **Hello PS3 and First Triangle still work:** start each from the game list after reinstalling their packages;
   same picture as before, START exits.
7. **Real PS3 (only if it runs HEN; otherwise "skipped: no HEN"):** install the package from USB, compare the TV
   picture with the reference, exit with START and with PS button > Quit Game.

## Plan review triage
The review (`00-plan-review.md`) gave PLAN_CHANGES: 1 high, 3 medium, 4 low. All accepted and folded in; approved by
the main session, as the owner asked (approve plans and continue).
- High: the big-endian lane gets `-I engine/include` and is in scope.
- Medium: the emulator test measures over 120 frames and stops at 300 (23 s measured for 300 triangle frames);
  1280x720 is tried first, and `check` needs a 1:1 frame and exits 2 below 640x400; every cell pixel is sampled,
  set or not, 8644 samples in all.
- Low: a fixed, parseable font format and a check that the script really reads it; the report records how the glyphs
  were drawn; wrap, gamma and bias arguments written in; portable files' includes listed.
