---
verdict: APPROVE
round: 1
---
# Code review

Reviewed `git diff 9fa4a7c -- . ':(exclude).pipeline/012-sprites-and-text'` and the untracked files
(`git ls-files --others --exclude-standard`), against `01-plan.md` (approved, with its triage) and `AGENTS.md`.

## Lanes run again
All inside the lanes container on the owner's Mac (`docker run --rm --platform linux/amd64 -v ps3dev-opt:/opt ...
ps3-homebrew-lanes`, `source tools/ps3dev-env.sh`, `PRIVATE_WORDS` set to the private word list):
- checks: `bash .pipeline/012-sprites-and-text/checks.sh` - `ALL CHECKS PASSED`, exit 0. That includes:
- host: `bash tools/host-lane.sh` - `host lane: 2 passed, 0 failed` (check 3)
- big-endian: `bash tools/big-endian-lane.sh` - `big-endian lane: 2 passed, 0 failed` (check 3)
- ps3-emulator: `bash tools/ps3-emulator-lane.sh` - `ps3-emulator lane: 4 passed, 0 failed`, `hello_frames`,
  `triangle_frames` and `sprites_frames` each PASS (check 3)
- normal build run in RPCS3 headless: `sprites: start`, `sprites: frame 60`, no `sprites: error` (check 4)
- reference script: `make` reproduces the committed PNG, `check` gives 8644 passed at 1280x720, 960x1080, 720x480,
  and fails or exits 2 on the planted bad inputs (check 2)
- real-ps3: owner only.
- Afterwards `git status --short --ignored` shows no ignored files: no build output left in the repo.

## Plan conformance
- Acceptance criteria met: all agent-checkable criteria. Verified by reading as well as by the checks:
  - Shared video module: `engine/ps3/video.c` is First Triangle's `video.c` (diffed line by line) plus Hello's
    `video_clear_rect`, the name parameter and the new resolution order. Hello's clears were already colour only
    (`CLEAR_ALL` was R|G|B|A), so Hello loses nothing; it gains the viewport/state setup, which it does not depend on.
  - Texture setup matches `rsxtest` and the plan: `A8R8G8B8 | LIN`, the identity remap (checked against
    `gcm_sys.h` shifts: type B/G/R/A at 14/12/10/8, colour at 6/4/2/0), pitch `w * 4`, 128-byte aligned texels,
    offset from `rsxAddressToOffset`, `rsxInvalidateTextureCache(GCM_INVALIDATE_TEXTURE)` queued after both
    textures are written and before any draw, NEAREST/NEAREST, clamp, `UNSIGNED_REMAP_NORMAL`, `ZFUNC_NEVER`,
    gamma 0. The unit comes from `rsxFragmentProgramGetAttrib(fpo, "texture")->index`.
  - Vertex bindings match the shaders: POSITION -> attribute 0 at offset 0, COLOR -> 3 at offset 16, TEXCOORD0 -> 8
    at offset 8, stride 32, all F32; the `screen` uniform `{2/W, -2/H, -1, 1}` with 011's viewport maps pixel x to
    screen x and pixel y to screen y (worked through both axes).
  - Per frame: begin (blend off) -> clear -> blend on (SRC_ALPHA, ONE_MINUS_SRC_ALPHA, ADD) -> bindings -> programs
    -> uniform after the vertex program load -> tile texture + draw -> atlas + draw -> flip. Correct order.
  - The scene fits: 720 vertices of the 1024 allocated; line 1 is exactly 640 px wide; no item overlaps another, so
    the reference's "pixel below kept" rule is only ever applied over the background.
  - Pixel-centre convention: the check samples at `left + s/2` of each block (s >= 2), which is inside the right
    texel whether the RSX uses half-pixel or integer pixel centres, so the check does not depend on that setting.
  - Frame-time math: `ticks * 1e6 / (freq * n)` in 64 bits overflows only after about 2.3e13 ticks (about 80 hours
    at 79.8 MHz) in one window; the window resets every 600 frames. The test build's TTY has no numbers, and its
    expected file matches the loop (frame lines before the window line, stop checked at the top of the loop).
  - Reference vs app: `tools/sprites-reference.py` TILES/TEXTS and `tile_texel` agree with
    `apps/sprites/source/scene.c` value by value (positions, sizes, colours, quadrant split `< 8`, middle square
    6..9); yellow `(1, 0.86, 0.31)` -> `(255, 219, 79)`. The tolerance of 24 is far below the gap between any two
    tile colours, a glyph pixel and the background, dimmed vs full (128 vs 255) and blended vs opaque, so a wrong
    texel, a red/blue swap, a vertically flipped texture, a lost vertex colour, blending off or a misread alpha
    (solid glyph cells, since every cell pixel is sampled) all fail.
  - Font: rendered all 95 glyphs from `engine/src/font8x8.c` as ASCII art and looked at the reference PNG. Every
    glyph is legible and distinct (`0`/`O`, `1`/`l`/`I`/`|`, `5`/`S`); column 7 is always clear; only
    descenders and `_` use row 7. The shapes are the generic 5x7 style; nothing marks them as copied.
- Out-of-scope changes: none (check 7 and `git status`).
- Owner's checks: none filled in yet (`02-impl-report.md`, all results empty). The picture, the texel byte order on
  the RSX, the blending and the uniform are only proven by owner items 1 and 2. The ticket stays In review until
  they are in; this does not block the verdict.

## Findings
### nit The scene is written twice, in C and in Python, with no automated cross-check
- Where: `apps/sprites/source/scene.c:35` (TILES), `scene.c:61` (texts), `scene.c:8` (`scene_tile_fill`) vs
  `tools/sprites-reference.py:31` (TILES), `:37` (TEXTS), `:84` (`tile_texel`)
- Failing scenario: someone moves a tile or changes a quadrant colour in `scene.c` only. Every agent check still
  passes (the script reads only the font from C); only the owner's screenshot check would show it. Today the two
  agree, so nothing fails now.
- Suggested fix (later ticket): have a host-lane test compile `scene.c` and print its vertices and tile texels in a
  form the script can compare, or let the script parse the tables from `scene.c` as it does the font.

### nit The screenshot check cannot see some one-pixel shifts
- Where: `tools/sprites-reference.py:132` and `:138` (samples at `left + s // 2`)
- Failing scenario: if the RSX drew every sprite one pixel right or down (a half-pixel offset in the viewport or the
  uniform), the scale-2 text and the 4x4 / 8x8 tile texels would still be sampled inside the right block, so
  `check` would pass a picture that is off by one pixel. A one-pixel shift left or up is caught for scale 2.
- Suggested fix: none needed for this ticket (the plan chose block centres to stay off edges on purpose); if
  exact placement matters later, add samples at the first and last pixel of a few blocks.

### nit Division by zero if the time base frequency were 0
- Where: `apps/sprites/source/main.c:236` (`average_us`)
- Failing scenario: `sysGetTimebaseFrequency()` returning 0 would crash the normal build at frame 600. It returns
  79.8 MHz on the PS3 and in RPCS3, so this cannot happen in practice.
- Suggested fix: skip the line (or print `n/a`) when `freq == 0`.
