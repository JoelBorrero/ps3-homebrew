---
verdict: PLAN_CHANGES
round: 1
---
# 016 plan review (adversary, plan mode)

## What I verified
- **Lanes today (lanes container, this branch at 76cc59b).** `host lane: 21 passed, 0 failed`,
  `big-endian lane: 20 passed, 0 failed`, `ps3-emulator lane: 5 passed, 0 failed`. With `viewport_test` (host only)
  and `split_frames`, the planned 22 / 20 / 6 are right. RPCS3 headless runs in the container (Null renderer, see
  `docs/rpcs3.md`), so the emulator lane and checks.sh section 4's 20 s run work there, but no lane sees a picture.
  The picture is checked only by the owner's RPCS3 screenshot.
- **Names the plan relies on exist:** `video_clear_rect`, `video_clear_depth`, `mat4_perspective`, `mat4_look_at`,
  `text_layout`, `apps/basics3d/models/*.gltf`, `apps/sprites/shaders/sprite.{vcg,fcg}`, and `__gettime` timing in
  `apps/sprites/source/main.c:241-261`. `mat4.h` has **no scale function** (see finding 3).
- **PSL1GHT viewport calls, measured by disassembling `$PSL1GHT/ppu/lib/librsx.a` (`commands.o`).**
  - `rsxSetViewportClip(ctx, sel, w, h)` writes method `0x2c0 + 8*sel` with `(w-1)<<16` and `(h-1)<<16`. The clip
    is always `[0, w-1] x [0, h-1]` and has no origin parameter (finding 1).
  - `rsxSetSurface` writes `SET_SHADER_WINDOW = height | 0x1000` (origin bottom). This affects fragment-shader
    window coordinates. Viewport and scissor offsets stay in top-down surface rows: today's full-screen
    `scale.y = -h/2, offset.y = h/2` gives a right-side-up picture that matches the reference in RPCS3, and
    Hello PS3's `video_clear_rect` digits use a top-down scissor y.
  - The doc comment on `rsxSetViewport` (`rsx/commands_inc.h`) has a "lower left origin" recipe,
    `y = WINDOW_HEIGHT - Y - HEIGHT` with a negative scale. That recipe puts player 1 at the bottom (finding 2).
- **Scene feasibility, measured.** I wrote a float64 model of decisions 1, 3 and 4 that imports
  `basics3d-reference.py` with importlib. It is in the scratchpad, not the repo. Setup: 4 viewports at 1280x720,
  gap 4, the cameras of decision 3, 16 ring objects and the centre cube at scale 2. No vertex has clip w below 2.5,
  so the reference's missing near-plane clipping never triggers. Results: 2865 samples (7x7 rule, each square fully
  inside one rectangle, top-left counter box excluded); `--swap-cameras` fails 759 and `--no-scissor` fails 563,
  both well over the 20 required. A full 4-view render takes about 2 s in the container, and basics3d's `make` takes
  3.7 s, so checks.sh's six renders and checks are cheap.
- **checks.sh** mostly matches the plan, including the emulator lane's `PASS <path>` format and the lane totals.
  Problems are in findings 4 and 7.

## Findings

### [blocker] Setting the "viewport clip" to the player's rectangle blanks players 2 to 4 on a real PS3
- Where: 01-plan.md Decision 2 ("viewport, viewport clip and scissor to that rectangle").
- Why: `rsxSetViewportClip` has no x/y. It sets the window clip to `[0, w-1] x [0, h-1]` (disassembly above).
  Suppose `video_set_viewport(642, 0, 638, 358)` sets the eight clips to 638x358. Then everything outside the
  top-left 638x358 is clipped: on hardware that applies window clips, only player 1 is drawn. RPCS3 may ignore
  these clips, so the owner's RPCS3 screenshot can pass while the real PS3 (checked only after HEN) shows one view.
  No lane would catch it.
- Suggested change: `video_set_viewport` sets only `rsxSetViewport` (rectangle plus scale and offset) and
  `rsxSetScissor`. The eight viewport/window clips stay at the full screen, as `video_begin_frame` sets them. Say so
  in Decision 2 and in `video.h`. Have checks.sh reject `rsxSetViewportClip` inside `video_set_viewport`, for example
  by checking that it appears only in the full-screen `set_viewport`.

### [major] The y-flip formula for a sub-rectangle is not written down, and PSL1GHT's own doc points the wrong way
- Where: Decision 2 ("with the y flip of `video_begin_frame`"); Edge cases ("a rectangle at the top of the screen
  must map to the top of the viewport").
- Why: with x = y = 0 and the full screen, "flip the y offset" and "flip the scale" give the same numbers, so
  today's code does not show which is right for a sub-rectangle. The header doc's glViewport recipe
  (`y = H - Y - h`, negative scale) swaps the top and bottom players. In RPCS3, draws are also clipped to the
  intersection of the viewport rectangle and the scissor. With that recipe the scissor (top-down) and the viewport
  (bottom-up) do not overlap for the top-left player, so it comes out blank or wrong. Only the owner's screenshot
  would show it.
- Suggested change: write the exact formula in Decision 2, all y top-down like `video_clear_rect`:
  `rsxSetViewport(ctx, x, y, w, h, 0, 1, {w/2, -h/2, 0.5, 0}, {x + w/2, y + h/2, 0.5, 0})` and
  `rsxSetScissor(ctx, x, y, w, h)`. `video_reset_viewport()` is the same with (0, 0, W, H), and that must reproduce
  today's `set_viewport` exactly. Note that the `rsxSetViewport` header recipe is not used.

### [major] "One large cube at the centre" needs a scale the engine lacks, and the lit shader would then light it wrong
- Where: Decision 3, Scene; `engine/include/engine/mat4.h` (no `mat4_scale`); `apps/basics3d/shaders/basics3d.vcg`
  ("the models have no scaling, so no inverse-transpose is needed").
- Why: the cube mesh has side 2. A larger cube needs a scale in its model matrix. `mat4.c` is not in the files in
  scope, and the plan does not say how the matrix is built. If the app copies basics3d's vertex shader, a scale s
  multiplies the normal by s: diffuse becomes `0.8*s*dot` and the centre cube saturates to its full base colour. The
  reference then disagrees with RPCS3 unless it copies the same mistake.
- Suggested change: state the scale (for example 2, uniform) and how it is built. Either add `mat4_scale` to
  `mat4.c` and `mat4_test.c` and put them in scope (host count unchanged), or write the diagonal in `scene.c`. Make
  the app's `.vcg` normalise the turned normal (`normalize(mul(model, float4(normal, 0)).xyz)`), or pass a
  rotation-only normal matrix. Have the reference use the unit normal. Also require the 17 base colours to differ
  pairwise by more than TOLERANCE in some channel, so `--swap-cameras` cannot pass by coincidence.

### [major] Importing `basics3d-reference.py` writes `tools/__pycache__/`, which fails check 7 and litters the owner's repo
- Where: Decision 4 (importlib); checks.sh section 2 runs `python3 "$PY" make/check` without
  `PYTHONDONTWRITEBYTECODE`; check 7 lists untracked files that `.gitignore` does not hide (it has no `__pycache__`).
- Measured: a script that loads `tools/basics3d-reference.py` with
  `importlib.util.spec_from_file_location(...).loader.exec_module` leaves
  `tools/__pycache__/basics3d-reference.cpython-312.pyc` (tried in a scratch copy). Run outside a shell that exports
  `PYTHONDONTWRITEBYTECODE=1`, as the owner does on the Mac, checks.sh section 7 fails with "files outside scope"
  and the owner's tree gets a `.pyc`.
- Suggested change: `split-reference.py` sets `sys.dont_write_bytecode = True` before the import. Add a check that
  runs `make` without the variable and then asserts no `__pycache__` exists under `tools/`.

### [major] The frame does not say how state is reset between the lit 3D pass and the sprite counter
- Where: Decision 3, Frame ("... then the dividers ...; then the counter").
- Why: after the last player, the viewport and scissor are player 4's rectangle, depth test and write are on, and
  attributes 0 (POS) and 2 (NORMAL) point at the last mesh. `sprite.vcg` maps pixels through the full-screen
  `screen` uniform, so the counter needs the full-screen viewport. Without `video_reset_viewport()` it is squeezed
  into player 4's quadrant and clipped away. Clears follow the scissor, which `video_clear_rect` resets, but whether
  a viewport rectangle clips clears differs between RPCS3 and hardware, so clears should not rely on it either.
  Depth test on, with the text at z 0.5, can hide text behind near geometry. The stale NORMAL binding (stride 32 at
  the mesh offset) is still fetched for the 78 sprite vertices, past the end of the mesh block. That read is harmless
  but worth avoiding. In the other direction, `video_begin_frame` already turns blending off for the next frame's 3D
  pass.
- Suggested change: spell out the frame in order:
  1. `video_begin_frame`, clear colour, clear depth.
  2. Depth test and write on, load the lit programs.
  3. For each player: `video_set_viewport`, bind POS and NORMAL, draw.
  4. `video_reset_viewport()`.
  5. Dividers and the empty quadrant with `video_clear_rect`.
  6. Depth test and write off, blending on, bind POS, TEX0 and COLOR0, load the sprite programs and texture, draw
     the counter.

  Add `rsxSetDepthTestEnable` to the grep list in checks.sh section 4.

### [minor] The counter's vertex buffer is rewritten while the RSX may still be reading the previous frame's copy
- Where: Decision 3, Counter (normal build). `video_flip` returns as soon as the flip is queued
  (`engine/ps3/video.c` `video_flip`), so the PPU writes frame N+1's text while the RSX may still be drawing frame N.
- Why: the digits can tear between two values. The string also grows to `FRAME 100.0 MS` at 100 ms or more, which
  changes the vertex count and the excluded box.
- Suggested change: use one text buffer per colour buffer (index `current`), clamp the shown value to `99.9`, and
  make the not-sampled counter box cover the longest string.

### [minor] Plan wording the implementer will have to guess
- `make` usage: Decision 4 writes `make <out.png> [w h] [--viewports N]`, but checks.sh calls
  `make --swap-cameras <out>` (option first) and `make <out> 1280 720 --viewports 2` (option last). Give one grammar
  that accepts both.
- `--no-scissor`: say "each player's projection mapped to its own rectangle, but rasterised over the whole screen
  with the shared depth buffer". That is what a missing scissor does, and what my model measured.
- Samples: say "the whole 7x7 square inside one player's rectangle". "Away from edges" could keep samples on the
  dividers' neighbours.
- The counter is never checked by any tool, yet it is the instrument for the 30 fps acceptance. A cheap check would
  make `check` assert that the counter box holds some near-white pixels.

### [nit] Weak greps in checks.sh section 4
- `rsxSetViewport`, `rsxSetScissor` and `video_clear_depth` already exist in `engine/ps3/video.c` at `base_sha`, so
  those greps pass with no change. Grep `video_set_viewport`'s body instead, or `apps/split/source/*.c` only, for
  the app-side calls.
