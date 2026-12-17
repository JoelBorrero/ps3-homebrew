---
status: approved
ticket: 011
base_sha: d6c5892
lanes: host, ps3-emulator, real-ps3
round: 1
---
# 011: First triangle

## Goal
The first drawing through the RSX's shader pipeline: a triangle with a red, a green and a blue corner, its colours
blended smoothly across it, on the dark blue background of Hello PS3. The vertex and fragment shaders are written in
Cg and compiled at build time. A committed reference image, made by a host script from the same numbers, says what
the screen must show; the same script checks an RPCS3 screenshot against it at fixed sample points.

## Found while planning (verified in this session)
- **Shaders build with the SDK's own rules.** `$PSL1GHT/ppu_rules` compiles `%.vpo: %.vcg` with `$(CGCOMP) -v` and
  `%.fpo: %.fcg` with `$(CGCOMP) -f`; `$PSL1GHT/data_rules` turns `%.vpo` and `%.fpo` into objects with `bin2o`
  (symbols `<name>_vpo`, `<name>_fpo`). PSL1GHT's `rsxtest` lists shader folders in `SHADERS`, adds them to `VPATH`
  and adds `$(VPOFILES:=.o) $(FPOFILES:=.o)` to `OFILES` before the C objects.
- **`rsxtest` shows the calls** (`samples/graphics/rsxtest/source/main.cpp`, MIT): `rsxVertexProgramGetUCode`,
  `rsxFragmentProgramGetUCode`, the fragment ucode copied into `rsxMemalign(64, size)` memory and its offset from
  `rsxAddressToOffset`; per frame `rsxSetViewport` and `rsxSetViewportClip`, `rsxSetColorMask`, `rsxSetShadeModel
  (GCM_SHADE_MODEL_SMOOTH)`, `rsxBindVertexArrayAttrib(..., GCM_LOCATION_RSX)`, `rsxLoadVertexProgram`,
  `rsxLoadFragmentProgramLocation(..., GCM_LOCATION_RSX)`, then the draw.
- **This ticket runs on the owner's Mac** (Apple silicon) for the first time. The agent lanes run there in an
  x86-64 Ubuntu 24.04 container (OrbStack, Rosetta) built from a Dockerfile outside the repo, with the SDK and RPCS3
  in a Docker volume installed by the repo's own `tools/ps3dev-setup.sh` and `tools/rpcs3-setup.sh`. The SDK's host
  tools (`cgcomp`, `make_self`, `sprxlinker` ...) need x86-64-v3, which Rosetta lacks, so in that volume each one is
  a wrapper that runs it under `qemu-x86_64 -cpu max`. With that, `bash tools/host-lane.sh` ended
  `host lane: 1 passed, 0 failed` and `bash tools/ps3-emulator-lane.sh` ended `ps3-emulator lane: 2 passed, 0 failed`.
  The owner's RPCS3 (0.0.44-20772-5a561078, the lane's build) has PS3 firmware 4.93 installed outside the repo.

## Decisions (planner)
1. **A new app, `apps/triangle`** ("First Triangle", `HBKR00011`), built like `apps/hello` (includable `Makefile`,
   absolute paths, test build by `TRIANGLE_TEST_FRAMES`). Its RSX setup starts as a copy of `apps/hello/source/video.c`
   extended for drawing; making one shared video module is left for 012, which needs it too (`backlog.md`).
2. **The geometry is fixed in clip space:** top `(0, 0.6)` red, bottom left `(-0.6, -0.6)` green, bottom right
   `(0.6, -0.6)` blue, `z = 0`, `w = 1`; background `0xff102040` as in Hello PS3. With the viewport mapping
   `x_px = (x + 1) / 2 * W`, `y_px = (1 - y) / 2 * H` (y up in clip space, down on screen), the triangle fills the
   middle of any resolution the same way, so the reference works for 720p and 960x1080 alike. On the RSX that is
   `rsxtest`'s viewport: `rsxSetViewport(context, 0, 0, W, H, 0.0f, 1.0f, scale, offset)` with
   `scale = {W * 0.5f, H * -0.5f, 0.5f, 0.0f}` and `offset = {W * 0.5f, H * 0.5f, 0.5f, 0.0f}` (the negative y scale
   flips y; the SDK header's "upper left origin" example with a positive y scale would draw it upside down), and
   `rsxSetViewportClip(context, i, W, H)` for `i` 0 to 7.
3. **Vertex colours are 4 `float`s R, G, B, A (0 to 1)**, bound as `GCM_VERTEX_DATA_TYPE_F32` with 4 components,
   like the positions (3 `float`s). How the RSX normalises and orders `U8` components is not shown by the headers or
   the agent lanes, so floats avoid the question; packed colours can come with a later ticket that tests them. Floats
   are written by the PPU in big-endian, the RSX's native order: nothing is swapped. One vertex is
   `struct { float pos[3]; float color[4]; }`, 28 bytes, the stride.
4. **Shaders:** `triangle.vcg` takes `float3 position : POSITION` and `float4 color : COLOR`, outputs
   `float4 (position, 1)` as `POSITION` and the colour as `COLOR`; `triangle.fcg` outputs its input `COLOR` as
   `COLOR`. No uniforms, no matrices. Written for this project.
5. **The reference image** `docs/images/triangle-reference.png` (1280x720) is made by `tools/triangle-reference.py`
   (Python 3 standard library only: `zlib`, `struct`): a pixel is inside when the barycentric weights of its centre
   `(px + 0.5, py + 0.5)` are all >= 0; its colour is the weights times the corner colours, rounded; outside it is the
   background. The same script compares a screenshot (any size, 8-bit RGB or RGBA, non-interlaced PNG) with the
   expected colour at 9 sample points given in fractions of the width and height: 4 background points near the
   corners, 1 below the triangle, the centroid and one point inside near each corner. The script asserts, for every
   size it is run at, that each sample point is at least 4% of the height away from every edge of the triangle.
   Only R, G and B are compared (an RGBA screenshot's alpha is ignored); a sample passes when each is within 24 of
   the expected value. The PNG is written with one `IDAT`, filter 0 on every row and `zlib` level 9.
6. **Same TTY pattern as Hello PS3:** `triangle: start`, `triangle: frame <n>` every 60 frames,
   `triangle: done after <n> frames`. Exit on START (up to 7 pads) or Quit from the PS button menu.
7. **The owner's results** come back in the chat or are taken by the main session on the Mac with the owner's
   go-ahead; they go into the report, and the ticket stays In review until they are in.

## Non-goals
- No textures, depth buffer, matrices, index buffers, text or sprites (012, 015). No shared engine video module yet.
- No Mac build recipe in the repo (the container stays outside; a follow-up can add it).
- No automatic pixel check in the cloud lane: its Null renderer draws nothing.

## Acceptance criteria (testable)
Numbers in brackets are the checks in `checks.sh`.
- [ ] **`apps/triangle/`**: `Makefile`, `source/main.c`, `source/video.c`, `source/video.h`,
      `shaders/triangle.vcg`, `shaders/triangle.fcg`. [1, 3, 4]
  - `make -C apps/triangle` builds `triangle.self`, compiling both shaders with the SDK's `cgcomp` during the build
    (no `.vpo` or `.fpo` file is committed); `make -C apps/triangle pkg` builds `triangle.pkg` and
    `triangle.gnpdrm.pkg` with `TITLE := First Triangle`, `APPID := HBKR00011`,
    `CONTENTID := UP0001-HBKR00011_00-0000000000000000`. `make clean` removes `build/` and every output.
  - The `Makefile` takes its own folder as `TRIANGLE_DIR := $(abspath $(dir $(lastword $(MAKEFILE_LIST))))` before
    `ppu_rules`, uses absolute `SOURCES`, `SHADERS` and `INCLUDES` under it, `$(abspath ...)` in `VPATH` and `INCLUDE`
    as `apps/hello` does, and turns `TRIANGLE_TEST_FRAMES` (default empty) into `-DTRIANGLE_TEST_FRAMES=<n>`.
    Built with `-O2 -Wall -Wextra -Werror`. Shader objects come first in `OFILES`; the C objects depend on the
    generated `triangle_vpo.h` and `triangle_fpo.h` (as `rsxtest`'s `$(OFILES_SOURCES) : $(HFILES)`), so `make -j`
    cannot race; those headers are included after `<ppu-types.h>`.
  - At start: the RSX setup of `apps/hello`; the shader ucode from the embedded `triangle_vpo` and `triangle_fpo`;
    the fragment ucode copied to 64-byte aligned RSX memory; the 3 vertices (decision 3) in 128-byte aligned RSX
    memory, written once. Any setup failure prints `triangle: error <what>` and exits with `sysProcessExit(1)`.
  - Each frame: render target and full-screen scissor as in Hello PS3; viewport and viewport clip as in decision 2;
    colour mask R, G, B, A; smooth shading; cull face, depth test, depth write, blend, alpha test and stencil test
    all disabled explicitly (Hello PS3 never clears depth); clear colour only with `0xff102040`; bind position
    (attribute `POS`, 3 `F32`) and colour (attribute `COLOR0`, 4 `F32`) with stride 28;
    load the vertex program and the fragment program; draw the 3 vertices as `GCM_TYPE_TRIANGLES`; flip and wait as
    in Hello PS3.
  - TTY and exit as in decision 6, counting as Hello PS3 does (`n` goes up after each flip, never `frame 0`); at the
    end it waits for the RSX, unregisters the callback, ends the pads, flushes stdout and calls `sysProcessExit(0)`.
  - Comments say where byte order matters (decision 3). If the owner's picture shows wrong colours, the fix is in
    the vertex data or bindings, never in `check` or its tolerance.
- [ ] **`tests/ps3-emulator/triangle_frames/Makefile`** (a clear `$(error ...)` without `PS3_REPO`, exports
      `TRIANGLE_TEST_FRAMES := 300`, includes `$(PS3_REPO)/apps/triangle/Makefile`) and
      **`triangle_frames.expected`** (`triangle: start`, 5 frame lines, `triangle: done after 300 frames`). The lane
      then ends `ps3-emulator lane: 3 passed, 0 failed`. [3]
- [ ] **`tools/triangle-reference.py`**, standard library only:
  - `python3 tools/triangle-reference.py make <out.png> [<width> <height>]` writes the reference (default 1280x720),
    the same bytes every run.
  - `python3 tools/triangle-reference.py check <screenshot.png>` prints `PASS <name> ...` or `FAIL <name> got
    (r,g,b) want (r,g,b)` per sample, then `triangle-reference: N passed, M failed`, and exits 0 only when all 9
    pass. An unreadable or unsupported PNG prints `triangle-reference: <reason>` and exits 2.
  - `check` passes on the committed reference and on the reference made at 960x1080; it fails on an all-background
    image and on one with red and blue swapped. [2]
- [ ] **`docs/images/triangle-reference.png`**, equal to the output of `make` at 1280x720. [2]
- [ ] **`docs/first-triangle.md`**: build, what it shows (with the reference image), the shaders and byte order, how
      to take an RPCS3 screenshot and run `check` on it, and the owner's checklist below. [5]
- [ ] **`docs/third-party.md`**: the PSL1GHT row says `apps/triangle` follows `rsxtest`'s shader calls. [5]
- [ ] No personal data, email addresses, binaries or build output in the repo (the PNG is the only binary, under
      `docs/images/`); only files in scope changed. [6, 7]

## Files in scope
- `apps/triangle/Makefile`, `apps/triangle/source/main.c`, `apps/triangle/source/video.c`,
  `apps/triangle/source/video.h`, `apps/triangle/shaders/triangle.vcg`, `apps/triangle/shaders/triangle.fcg`
- `tests/ps3-emulator/triangle_frames/Makefile`, `tests/ps3-emulator/triangle_frames.expected`
- `tools/triangle-reference.py`, `docs/images/triangle-reference.png`, `docs/first-triangle.md` (new);
  `docs/third-party.md` (edit)
- `.pipeline/011-first-triangle/02-impl-report.md`

## Steps
1. `tools/triangle-reference.py` and the reference image; check `make`/`check` by hand.
2. `apps/triangle`, from `apps/hello` and `rsxtest`'s shader calls. Build `triangle.self` and the packages.
3. The emulator lane test; run the lane until 3 tests pass. Run the normal build with
   `bash tools/rpcs3-run.sh apps/triangle/triangle.self 20` (ends `rpcs3: timeout` with frame lines). Then
   `make -C apps/triangle clean`.
4. Docs and the third-party row; `checks.sh` until `ALL CHECKS PASSED`; the report.

## Edge cases
- Byte order: big-endian floats only (decision 3); a swapped red and blue must fail `check`.
- The video mode may be 960x1080 on a TV: clip-space geometry and fractional sample points keep the check valid.
- Interpolation and rasterisation rules differ slightly between RPCS3's renderers and the reference: samples stay
  away from edges and allow 24 per channel.
- PNG input to `check`: colour types 2 and 6, bit depth 8, all five filter types; anything else exits 2.
- Determinism: the test build's TTY does not depend on time or resolution; `make` writes identical bytes.

## Lanes and checks
`lanes: host, ps3-emulator, real-ps3`. On the Mac, agents run lanes and `checks.sh` inside the container:
`docker run --rm -v ps3dev-opt:/opt -v "$PWD":/src -w /src ps3-homebrew-lanes bash -c '<command>'`
(`/var/tmp` inside the container). The implementer runs `checks.sh` (with `PRIVATE_WORDS` set) and the adversary runs
it again; it must end with `ALL CHECKS PASSED`. Its checks:
1. The new files exist and are not empty; the Python script compiles (`python3 -m py_compile`).
2. Reference: `make` twice gives the same decoded pixels as the committed PNG; `check` passes on it and on a 960x1080 one;
   fails (exit 1) on an all-background image and on a red/blue swapped one; exits 2 on a non-PNG file.
3. Lanes: `bash tools/host-lane.sh` ends `host lane: 1 passed, 0 failed`; `bash tools/ps3-emulator-lane.sh` ends
   `ps3-emulator lane: 3 passed, 0 failed`.
4. The app: `make` and `make pkg` in a copy under `/var/tmp` give `triangle.self`, `triangle.pkg` and
   `triangle.gnpdrm.pkg`, and the build log shows both shaders compiled; the normal build run with
   `tools/rpcs3-run.sh ... 20` ends `rpcs3: timeout` with `triangle: start` and `triangle: frame 60`; the source
   checks `BTN_START`, registers the sysutil callback, calls `rsxDrawVertexArray`, `rsxSetViewportClip` and
   `rsxSetDepthTestEnable`, and binds `GCM_VERTEX_DATA_TYPE_F32`.
5. `docs/first-triangle.md` has `## ` headings `Build`, `What it shows`, `Shaders and byte order`,
   `Checking a screenshot` and `Checklist`, and links the reference image; the PSL1GHT row in `docs/third-party.md`
   names `apps/triangle`.
6. No personal data (file names only, from `$PRIVATE_WORDS`) or email address; no build output or binaries except
   `docs/images/triangle-reference.png`; no `.vpo` or `.fpo` file.
7. Only files in scope changed since `base_sha` (this folder excluded).

## Checks for the owner
The main session builds `triangle.self`, `triangle.pkg` and `triangle.gnpdrm.pkg` and sends them in the chat. On the
owner's Mac it may run checks 1 to 4 itself (RPCS3 is installed there with firmware), then show the owner the
screenshot. Results go into the report.
1. **Picture in RPCS3 on the Mac:** install `triangle.pkg` (File > Install Packages) and start "First Triangle" from
   the game list. Expected: the reference image, a triangle with red top, green bottom-left and blue bottom-right
   corners, blended smoothly, on dark blue. Report: matches or not.
2. **Screenshot check:** take an RPCS3 screenshot while it runs (Utilities, or the screenshot key), then run
   `python3 tools/triangle-reference.py check <screenshot.png>`. Report: its last line.
3. **Exit:** press START (or the key mapped to Start). Expected: back to the game list. Report: ended or not.
4. **TTY:** the last line of `~/Library/Caches/rpcs3/TTY.log`. Expected: `triangle: done after <n> frames`.
5. **Real PS3 (only if it runs HEN; otherwise "skipped: no HEN"):** install the package from USB, start it, compare
   the TV picture with the reference, exit with START and with PS button > Quit Game.

## Plan review triage
The review (`00-plan-review.md`) gave PLAN_CHANGES: 2 major, 3 minor, 3 nits. Approved by the main session after
these changes, as the owner asked (approve plans and continue).
- Fixed: `rsxtest`'s viewport numbers and viewport clip written in (decision 2); colours as `float`s instead of `U8`
  bytes, with a rule that a wrong picture is fixed in the data, never in `check` (decision 3); depth, blend, alpha
  and stencil disabled explicitly; the PNG written with fixed `zlib` settings and compared by decoded pixels; the
  generated shader headers made a dependency of the C objects; sample-point distances asserted at every size; RGB
  only compared.
- Kept: the host lane stays in `lanes:` as a regression check, though this ticket adds no host test.
