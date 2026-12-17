---
verdict: APPROVE
round: 1
---
# Code review

## Lanes run again
All in the lanes container (`ps3-homebrew-lanes`, SDK volume `ps3dev-opt`), on the uncommitted tree.
- checks: `PRIVATE_WORDS=/pw bash .pipeline/011-first-triangle/checks.sh` - `ALL CHECKS PASSED`
- host: `bash tools/host-lane.sh` - `host lane: 1 passed, 0 failed`
- ps3-emulator: `bash tools/ps3-emulator-lane.sh` - `PASS hello_frames`, `PASS lane_selftest`, `PASS triangle_frames`,
  `ps3-emulator lane: 3 passed, 0 failed`
- Extra probes in a copy under `/var/tmp` (the repo's `git status` was identical before and after):
  - `make -j4`: builds; `build/` holds `triangle_vpo.h`, `triangle_fpo.h`, both `.vpo`/`.fpo` and their objects.
  - Incremental: touching `shaders/triangle.fcg` rebuilds and relinks the `.self`; a second `make` has nothing to do
    except a clock-skew warning from my `touch -d '+1 min'`; touching `video.h` recompiles `main.c` and `video.c`.
  - `make clean` leaves only `Makefile`, `shaders`, `source`.
  - PNG decode: the reference re-encoded as RGB and RGBA with each of the filter types 0 to 4, and with filters
    cycling per row, decoded to identical pixels (12 of 12). Truncated file and missing file: reason printed, exit 2.
    A 100x100 reference passes 9 of 9.

## Plan conformance
- Acceptance criteria met / missed: all met as far as the agent lanes can show. RSX call sequence compared with
  `rsxtest`: ucode from the embedded programs, fragment ucode copied to `rsxMemalign(64)` memory and its offset taken
  with `rsxAddressToOffset`, `rsxSetViewport` with `scale {W/2, -H/2, 0.5, 0}` and `offset {W/2, H/2, 0.5, 0}`,
  `rsxSetViewportClip` 0 to 7, colour mask, smooth shading, `rsxBindVertexArrayAttrib` for `GCM_VERTEX_ATTRIB_POS`
  (3 F32) and `GCM_VERTEX_ATTRIB_COLOR0` (4 F32), stride 28 = `sizeof(vertex)`, both offsets inside one 128-aligned
  RSX buffer, `rsxLoadVertexProgram`, `rsxLoadFragmentProgramLocation(..., GCM_LOCATION_RSX)`, then
  `rsxDrawVertexArray(GCM_TYPE_TRIANGLES, 0, 3)`. Cull, depth test, depth write, blend, alpha test and stencil test
  are disabled explicitly each frame. COLOR is input attribute 3 for `cgcomp`, so the binding matches the vertex
  shader. The reference maths (sample points, barycentric weights, y flip) agree with the viewport numbers.
  Exit paths: START or Quit leave the loop, then `video_finish`, callback unregistered, `ioPadEnd`, flush,
  `sysProcessExit(0)`; setup failures print `triangle: error ...` and `sysProcessExit(1)`.
- Out-of-scope changes: none. Changed or added files are exactly the plan's list (`docs/third-party.md` row updated
  with 011; the PSL1GHT row says no sample code or shaders were copied, which matches: the shaders are not rsxtest's).
  No binaries other than the reference PNG, no build output, no `.vpo`/`.fpo`.
- Owner's checks: not in yet (the picture and the real renderer are being checked separately on the Mac). The Null
  renderer draws nothing, so orientation, colours and the COLOR0 binding stay unproven until then. No claim about
  RPCS3 pixels is made in the implementation or docs.

## Findings
### [nit] State rsxtest sets that this program leaves at its defaults
- Where: `apps/triangle/source/video.c:136` (`video_begin_frame`)
- Failing scenario: `rsxtest` also calls `rsxSetZMinMaxControl(context, GCM_FALSE, GCM_TRUE, GCM_FALSE)` per frame
  and `rsxSetUserClipPlaneControl(... DISABLE ...)` before drawing. Here both stay at the RSX defaults. The triangle
  has z = 0, w = 1 (depth 0.5), so it is inside near/far and no user clip plane is enabled by anything; nothing
  fails. If the real-renderer picture is empty, this is the first thing to add.
- Suggested fix: none now; add the two calls only if the owner's picture is missing.

### [nit] `check` on an image where an assertion would fail ends in a traceback
- Where: `tools/triangle-reference.py:92` (`assert_samples`, called from `check`)
- Failing scenario: `assert_samples` uses `assert`, so for a tiny image where a sample is closer than 4% of the
  height to an edge, `check` raises `AssertionError` (exit 1 with a traceback), and with `python3 -O` the guard is
  skipped. Real screenshots (hundreds of pixels tall) are unaffected; the sizes 8x8, 20x20, 64x64 and 100x100 did not
  trigger it.
- Suggested fix: raise a normal error and print it with exit 2, or leave as is.

### [nit] Build-output wording in the docs
- Where: `docs/first-triangle.md:21-22`
- Failing scenario: "Build outputs, the compiled shaders (`build/triangle.vpo`, `build/triangle.fpo`) among them,
  land in `apps/triangle/`" reads as if `.vpo` files land next to the sources; they are in `apps/triangle/build/`
  (as the probe showed), the `.self`/`.pkg` in `apps/triangle/`.
- Suggested fix: "The `.self` and packages land in `apps/triangle/`, the intermediate files (shader objects among
  them) in `apps/triangle/build/`."

### [nit] Screenshot key and folder are from memory
- Where: `docs/first-triangle.md:79-81`
- Failing scenario: F12 and `~/Library/Application Support/rpcs3/screenshots` are RPCS3's usual layout, not verified
  on the Mac (the implementation report says so). The text hedges ("its log names the file"), so a wrong path costs
  the owner a search only.
- Suggested fix: after the main session's Mac run, correct the path if it differs.
