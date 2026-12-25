# First Triangle

Written by ticket 011. The first drawing through the RSX's shader pipeline: one triangle with a red, a green and a
blue corner, its colours blended smoothly across it, on the dark blue background of [Hello PS3](hello-ps3.md). The
vertex and fragment shaders are written in Cg and compiled when the program is built.

## Build

Needs the PS3 SDK (`bash tools/ps3dev-setup.sh` once, then `source tools/ps3dev-env.sh` in each shell).

```
source tools/ps3dev-env.sh
make -C apps/triangle          # triangle.self (compiles shaders/triangle.vcg and triangle.fcg with cgcomp)
make -C apps/triangle pkg      # triangle.pkg and triangle.gnpdrm.pkg ("First Triangle", HBKR00011)
make -C apps/triangle clean    # removes build/ and every output
```

Build outputs land in `apps/triangle/` (`triangle.self` and the packages) and `apps/triangle/build/` (objects and
the compiled shaders `triangle.vpo` and `triangle.fpo`) and are not committed; run `make clean` when you are done.

The **test build** is the same source with `TRIANGLE_TEST_FRAMES=300`, which stops after 300 frames. The emulator
lane builds it from `tests/ps3-emulator/triangle_frames/Makefile`, which includes `apps/triangle/Makefile`. A
`TRIANGLE_TEST_FRAMES` left in your environment also makes a test build: unset it for the real one, and run
`make clean` before building with a different value.

The code: `engine/ps3/video.c` (RSX setup and double buffering, the viewport and the fixed draw state; shared with the
other apps since 012, see [sprites-and-text.md](sprites-and-text.md)), `apps/triangle/source/main.c` (shaders, vertices, the loop, pads, exit) and the two shaders
in `apps/triangle/shaders/`. The shader calls follow PSL1GHT's `rsxtest` sample.

## What it shows

![The reference image: a triangle with a red top, a green bottom-left and a blue bottom-right corner on dark blue](images/triangle-reference.png)

The triangle's corners are fixed in clip space: top `(0, 0.6)` red, bottom left `(-0.6, -0.6)` green, bottom right
`(0.6, -0.6)` blue. The viewport maps clip space to the whole screen (`x_px = (x + 1) / 2 * W`,
`y_px = (1 - y) / 2 * H`), so the triangle fills the middle of the screen the same way in every video mode; 720p
is tried first (since 012), and in 960x1080 the picture is stretched sideways, which is expected. The background is `0xff102040`, as in Hello PS3.

It prints `triangle: start`, `triangle: frame <n>` every 60 frames and `triangle: done after <n> frames` to the TTY.
It exits when START is pressed on any of up to 7 pads, or when Quit Game is chosen from the PS button menu. A setup
failure prints `triangle: error <what>` and exits.

The image above is `docs/images/triangle-reference.png`, made by `python3 tools/triangle-reference.py make
docs/images/triangle-reference.png` (1280x720) from the same numbers: a pixel is inside when the barycentric
weights of its centre are all at least 0, and its colour is the weights times the corner colours, rounded.

## Shaders and byte order

- `shaders/triangle.vcg` (vertex): takes `float3 position : POSITION` and `float4 color : COLOR`, outputs
  `float4(position, 1)` as the clip-space `POSITION` and the colour as `COLOR`. No uniforms, no matrices.
- `shaders/triangle.fcg` (fragment): outputs the interpolated `COLOR` as the pixel colour.

The build compiles them with the SDK's `cgcomp` (`ppu_rules`) and embeds them with `bin2o` (`data_rules`), which
also writes `triangle_vpo.h` and `triangle_fpo.h`; the C objects wait for those headers. At start the program gets
the ucode of both, copies the fragment ucode to 64-byte aligned RSX memory (the RSX runs it from there), and writes
the 3 vertices once to 128-byte aligned RSX memory.

A vertex is `struct { float pos[3]; float color[4]; }`, 28 bytes, the stride. Position is vertex attribute 0
(`GCM_VERTEX_ATTRIB_POS`, 3 floats), colour attribute 3 (`GCM_VERTEX_ATTRIB_COLOR0`, 4 floats R, G, B, A from 0 to
1), both `GCM_VERTEX_DATA_TYPE_F32`. **Byte order:** the floats are written by the PPU in big-endian, the order the
RSX reads them in, so nothing is swapped. Packed 8-bit colours are left for a later ticket that tests them.

Each frame sets the render target, a full-screen scissor, the viewport (`scale = {W/2, -H/2, 0.5, 0}`,
`offset = {W/2, H/2, 0.5, 0}`; the negative y scale flips y) and the 8 viewport clips, the colour mask, smooth
shading, and turns off culling, depth test, depth write, blending, alpha test and stencil test explicitly (nothing
ever clears the depth buffer). Then it clears the colour, binds the two attributes, loads both programs and draws 3
vertices as `GCM_TYPE_TRIANGLES`.

If the picture shows wrong colours, the fix is in the vertex data or the bindings, never in the check or its
tolerance.

## Checking a screenshot

Agents run the program without a screen with `bash tools/rpcs3-run.sh apps/triangle/triangle.self 20`: it ends
`rpcs3: timeout` with frame lines in the TTY. The Null renderer draws nothing, so the picture needs RPCS3 with a
screen.

In RPCS3, start the program (File > Boot (S)ELF / SELF and `triangle.self`, or install `triangle.pkg` with File >
Install Packages and start "First Triangle" from the game list) and take a screenshot while it runs (RPCS3's
screenshot key, F12, pressed in the game window). RPCS3 saves a PNG at the game's resolution in
`screenshots/<title id>/` in its folder, on the Mac `~/Library/Application Support/rpcs3/screenshots/HBKR00011/`
for the installed package; its log names the file (`SCREENSHOT: Successfully saved screenshot to ...`). Then:

```
python3 tools/triangle-reference.py check <screenshot.png>
```

It reads 8-bit RGB or RGBA PNGs of any size and compares 9 sample points, given as fractions of the width and
height: 4 background points near the corners, 1 below the triangle, the centroid and one point inside near each
corner. Every point is at least 4% of the height away from the triangle's edges, so small rasterisation differences
do not matter. Only R, G and B are compared (alpha is ignored); a point passes when each is within 24 of the
expected value. It prints `PASS` or `FAIL <name> got (r,g,b) want (r,g,b)` per point, then
`triangle-reference: N passed, M failed`, and exits 0 only when all 9 pass. A file it cannot read, or one of a few pixels, prints
`triangle-reference: <reason>` and exits 2.

## Checklist

For the owner. The main session builds `triangle.self`, and `triangle.pkg` and `triangle.gnpdrm.pkg` with
`bash tools/package.sh triangle` ([toolchain.md](toolchain.md), "Packages for the owner"), and sends them in the chat; on the
owner's Mac it may run checks 1 to 4 itself and show the owner the screenshot. Results go into the ticket's report.

1. **Picture in RPCS3 on the Mac:** install `triangle.pkg` (File > Install Packages) and start "First Triangle" from
   the game list. Expected: the reference image above, a triangle with red top, green bottom-left and blue
   bottom-right corners, blended smoothly, on dark blue. Report: matches or not.
2. **Screenshot check:** take an RPCS3 screenshot while it runs, then run
   `python3 tools/triangle-reference.py check <screenshot.png>`. Report: its last line.
3. **Exit:** press START (or the key mapped to Start). Expected: back to the game list. Report: ended or not.
4. **TTY:** the last line of `~/Library/Caches/rpcs3/TTY.log`. Expected: `triangle: done after <n> frames`.
5. **Real PS3 (only if it runs HEN; otherwise "skipped: no HEN"):** install the package from USB (as in
   [hello-ps3.md](hello-ps3.md)), start it, compare the TV picture with the reference, exit with START and with
   PS button > Quit Game.
