---
verdict: PLAN_CHANGES
round: 1
---
# Plan review: 011 First triangle

Reviewed: `AGENTS.md`, the 011 row of `docs/plan.md`, `01-plan.md`, `checks.sh`, `apps/hello`, the SDK in the
`ps3dev-opt` volume and PSL1GHT's `rsxtest`.

## Verified against the real repo and SDK (no change needed)
- **Shader build with an includable Makefile works.** A probe (hello's Makefile with `SHADERS` as an absolute folder,
  its `VPATH` entry, `OFILES` = `triangle.vpo.o triangle.fpo.o` then the C objects), included from a
  `tests/ps3-emulator/triangle_frames`-style Makefile, builds `.self`, `.pkg` and `.gnpdrm.pkg`. `cgcomp` runs
  during the build, `build/` gets `triangle.vpo`, `triangle.fpo`, `triangle_vpo.h`, `triangle_fpo.h`, and the ELF has
  `triangle_vpo` and `triangle_fpo` (`extern const u8 triangle_vpo[]`; the header needs `<ppu-types.h>` first). The
  log shows `triangle.vcg`, `triangle.vpo`, `triangle.fcg`, `triangle.fpo`, so check 4's grep works. No new rule is
  needed beyond `SHADERS`/`VPATH`/`OFILES`: `ppu_rules` and `data_rules` already have `%.vpo`, `%.fpo` and
  `%.vpo.o`, `%.fpo.o`.
- A tiny program using the embedded programs ran in RPCS3 headless (TTY: vp ucode 48 bytes, fp 16 bytes).
  `rsxVertexProgramGetAttrib` gives `position` index 0 and `color` index 3, so `POS` (0) and `COLOR0` (3) are the right
  attribute slots.
- `rsxDrawVertexArray`, `rsxBindVertexArrayAttrib(ctx, attr, freq, offset, u8 stride, u8 elems, u8 dtype, u8 loc)`,
  `rsxLoadVertexProgram`, `rsxLoadFragmentProgramLocation`, `GCM_TYPE_TRIANGLES` (5), `GCM_VERTEX_ATTRIB_COLOR0` (3)
  and `GCM_VERTEX_DATA_TYPE_U8` (4) exist. Stride 16 fits `u8`. `base_sha` d6c5892 exists.
- The reference/check design is sound. 9 points, 24 per channel: at 1280x720 the colour gradient is about 0.6 per
  pixel, points are 29 px or more from an edge, and a red/blue swap moves the near-corner points by 200 or more, so
  24 detects it and still absorbs rasteriser differences. Fractions work for 960x1080. The checks list is testable
  and `checks.sh` implements it (independent PNG writer and geometry; non-PNG exit 2).

## Findings

### [major] Viewport mapping is stated as maths, not as the RSX call arguments (Decision 2, "Each frame")
- The SDK header comment for `rsxSetViewport` (`commands_inc.h`) calls `scale[1] = +height*0.5` the "upper left
  origin" conversion and `scale[1] = -height*0.5` the "lower left origin" one. `rsxtest` uses `-h*0.5`,
  `offset[1] = y + h*0.5`, which puts clip y = +1 on the top row, which is what Decision 2 needs. An implementer who follows
  the header's first recipe gets an upside-down triangle (red at the bottom).
- Why it matters: the emulator lane uses the Null renderer, so nothing in the agent lanes can see it. The first
  evidence is the owner's screenshot, at the end of the ticket.
- Change: write the arguments into the plan: `x=0, y=0, w=W, h=H, min=0, max=1`, `scale = {W/2, -H/2, 0.5, 0}`,
  `offset = {W/2, H/2, 0.5, 0}` (as `rsxtest`), plus `rsxSetViewportClip(ctx, i, W, H)` for `i` in 0..7 as `rsxtest`
  does, and a comment in `video.c` on the sign.

### [major] The U8 colour byte order is asserted, not shown, and the plan has no fallback (Decision 3)
- "4 bytes R, G, B, A in memory order, normalised 0..1" is the plan's belief. Nothing in the repo, the headers or the
  agent lanes proves how the RSX (or RPCS3) maps the 4 bytes of a `U8` attribute to the shader's `.xyzw`. The headers
  define only `F32` and `U8`, and say nothing on order. A swap of red and blue (or an ARGB read) only shows in the
  owner's RPCS3 picture.
- Why it matters: the fix then changes vertex bytes or the format, but `checks.sh` requires the literal
  `GCM_VERTEX_DATA_TYPE_U8`, and weakening `check` is not allowed. The ticket would loop at the end.
- Change, either: (a) use `F32` x4 colours (stride 28 or pad to 32) and drop `U8` from criteria, check 4 and the
  docs; the ticket's goal needs only a shaded triangle; or (b) keep `U8`, but say in the plan that the owner's first
  look decides the byte order, that a mismatch is fixed by reordering the 4 bytes per vertex (with the reason in
  `docs/first-triangle.md`), never by changing `check`, and that the report records which order was needed.
  Recommendation: (a), it removes the unknown.

### [minor] Fixed-function state is only partly listed (Acceptance, "Each frame")
- The plan sets colour mask, smooth shading, cull off. It does not say depth test, depth write, blend, alpha test or
  stencil test are off. Hello's `video_clear_screen` clears colour only (`CLEAR_ALL` = R,G,B,A) while the surface
  has a Z24S8 depth buffer that nobody clears; `rsxtest` turns depth test on and clears depth itself. If
  RPCS3 or a real console starts with depth test on, the triangle depends on uninitialised depth.
- Change: list `rsxSetDepthTestEnable(GCM_FALSE)`, `rsxSetDepthWriteEnable(GCM_FALSE)`, blend, alpha-test and
  stencil-test disabled, `rsxSetCullFaceEnable(GCM_FALSE)`.

### [minor] "Same bytes" for the PNG depends on the zlib build (Decision 5, check 2)
- `make` output is compared with `cmp` against a committed file. `zlib.compress` output is stable only for one zlib
  implementation and level; Python on another host (macOS, zlib-ng builds) can write different bytes, and the plan
  says a person may run `make` by hand on the Mac.
- Change: fix the level in the script (and say so in a comment), or write the IDAT as stored blocks (level 0, about
  2.7 MB for 1280x720, too large), or compare decoded pixels. Cheapest: a fixed level and a note that the check
  runs in the container; or add a `verify` mode comparing pixels.

### [minor] Generated shader headers have no declared dependency (Decisions in Makefile text)
- `main.o` includes `triangle_vpo.h`, which is a by-product of `triangle.vpo.o`. It works because the shader
  objects come first in `OFILES` and make runs serially (verified); `make -j` races. The header also needs
  `<ppu-types.h>` before it and a cast to `rsxVertexProgram *`.
- Change: one line in the plan or Makefile comment: "do not use `-j`", plus a `main.o: ...` dependency if wanted.

### [nit] Sample points must be verified at every size, not just chosen (Decision 5)
- "At least 4% of the height from an edge" holds at 1280x720 and 960x1080 only for suitably chosen fractions (the apex
  region is narrow: the half-angle is 41.6 degrees at 16:9 and 24 degrees at 960x1080). Have `make`/`check` assert it
  for the sizes they use (an `assert` over the 9 points in the script) rather than trust the choice.

### [nit] `check` compares RGB only (Decision 5)
- RPCS3 screenshots may be RGBA with a non-255 alpha. Say "R, G, B; alpha ignored" in the script's spec.

### [nit] `host` lane in `lanes:` tests nothing new
- No host test is added; "1 passed" is the existing one. Harmless (the Python script is covered by check 2), but the
  plan could say so, so nobody looks for one.

## Scope and other checks
- Files in scope match the acceptance criteria and `checks.sh` check 7. No commercial content, shaders written new.
  `docs/third-party.md` row covered. Non-goals are clear. Edge cases cover byte order and 960x1080.
- Owner checks are concrete. The owner's "Utilities, or the screenshot key" is vague: name RPCS3's screenshot
  shortcut when writing `docs/first-triangle.md` (not a plan blocker).
