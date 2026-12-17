---
verdict: PLAN_CHANGES
round: 1
---
# 012 plan review (adversary, round 1)

Read: `AGENTS.md`, `docs/plan.md` row 012, `01-plan.md`, `checks.sh`, `apps/hello` and `apps/triangle` (Makefiles,
`main.c`, `video.c`/`video.h` diffed against each other), `tools/host-lane.sh`, `tools/big-endian-lane.sh`,
`tools/ps3-emulator-lane.sh`, `tools/rpcs3-run.sh`, the 011 summary and backlog, PSL1GHT's `rsxtest` copy, and the
SDK headers in the `ps3dev-opt` volume. No lanes run (plan mode; a cross-compiler install was in progress).

## Verified (no change needed)
- Every RSX name the plan uses exists in the SDK headers with the expected meaning: `GCM_TEXTURE_FORMAT_A8R8G8B8`
  (5), `GCM_TEXTURE_FORMAT_LIN` (0x20), `GCM_TEXTURE_DIMS_2D`, `GCM_TEXTURE_REMAP_TYPE_REMAP`,
  `GCM_TEXTURE_REMAP_COLOR_{A,R,G,B}` and their `_SHIFT`s, `GCM_LOCATION_RSX`, `GCM_TEXTURE_MAX_ANISO_1`,
  `GCM_TEXTURE_NEAREST` (1), `GCM_TEXTURE_CONVOLUTION_QUINCUNX`, `GCM_TEXTURE_CLAMP_TO_EDGE`,
  `GCM_INVALIDATE_TEXTURE`, `GCM_SRC_ALPHA`, `GCM_ONE_MINUS_SRC_ALPHA`, `GCM_FUNC_ADD`, `GCM_VERTEX_ATTRIB_POS` (0),
  `GCM_VERTEX_ATTRIB_COLOR0` (3), `GCM_VERTEX_ATTRIB_TEX0` (8), `GCM_TYPE_TRIANGLES`, `GCM_VERTEX_DATA_TYPE_F32`.
  Functions (`rsx/commands_inc.h`): `rsxLoadTexture(ctx, u8 index, const gcmTexture *)`,
  `rsxTextureControl(ctx, index, enable, minlod, maxlod, maxaniso)`, `rsxTextureFilter(ctx, index, bias, min, mag,
  conv)`, `rsxTextureWrapMode(ctx, index, s, t, r, unsignedRemap, zfunc, gamma)`, `rsxSetBlendFunc(ctx, sfcolor,
  dfcolor, sfalpha, dfalpha)`, `rsxSetBlendEquation(ctx, color, alpha)`, `rsxSetBlendEnable`,
  `rsxInvalidateTextureCache`, `rsxSetVertexProgramParameter`; `rsxVertexProgramGetConst` and
  `rsxFragmentProgramGetAttrib` in `rsx/rsx_program.h`; `__gettime()` in `ppu-asm.h`; `sysGetTimebaseFrequency()` in
  `sys/systime.h`. `gcmTexture` has exactly the fields the plan lists.
- Texel order: `rsxtest` `init_texture` writes `buffer[i+0]=A, [1]=R, [2]=G, [3]=B`, so a big-endian `uint32_t`
  `0xAARRGGBB` is right. Its remap is the identity the plan describes (not the swapped example in the
  `gcm_sys.h` comment).
- Cg semantics: `TEXCOORD0` binds to attribute 8 and `COLOR` to 3 (011 already proved `COLOR`); `rsxtest` uses a
  sampler named `texture` with `cgcomp`, so the name compiles.
- Pixel exactness: every quad edge is on a whole pixel and every scale is a whole number, so no edge passes through a
  pixel centre (top-left fill rule never decides) and a pixel centre `p + 0.5` maps to texel coordinate
  `(p + 0.5) / s`, never an integer. The closest sample to a texel edge is 1/16 texel (the 128x128 tile, s = 8),
  well inside any sub-texel precision. Opaque items blend as `src*1 + dst*0` (exact); atlas texels `0x00FFFFFF` leave
  the destination. Half-transparent and 0.86/0.31 colour quantisation differ from the Python model by at most 1 or 2,
  far below 24. The colours in the scene are all more than 24 apart from the background and from each other where it
  matters.
- Shared video module: the two `video.c` files differ only in the program name, `error` wording, the `rsxInit` check,
  `video_context`, the extra state in `video_begin_frame` and Hello's `video_clear_rect`. Hello does only clears, so
  the added viewport/colour-mask/state settings do not change its picture; `video_clear_rect` leaves the scissor
  narrowed but the next `video_clear_screen`/`video_begin_frame` resets it. No test or doc quotes Hello's failure
  lines (grep), so the `error` wording change affects nothing checked. Neither expected file changes.
- Layout fits: title 448 px, the 40-character row 640 px exactly, tiles end at x 368 / y 176, last text ends at y 288,
  all inside 640x400 and inside 720x480.
- `checks.sh`: `PASS` lines are `PASS <abs path>`, so the `^PASS .*$t$` grep works; the `poke` pixel
  `(ox + 2, oy + 2)` is the sample point of cell pixel (0, 0) of the title's `S` at scale 4.

## Findings

### 1. High: the big-endian lane cannot build `tests/big-endian/sprite_bytes.c` as planned
- Where: decision 3 / acceptance "`tests/big-endian/sprite_bytes.c`"; `tools/big-endian-lane.sh:56`; files in
  scope; `checks.sh:209` (allowed list).
- Why: the host lane passes `-I "$repo/engine/include"` (`tools/host-lane.sh`), the big-endian lane does not; it
  compiles `-std=c11 -O2 -mcpu=cell -Wall -Wextra -Werror -static ${BE_CFLAGS} <srcs>`. Engine sources include their
  headers as `"engine/segments.h"` (`engine/src/segments.c:1`), so `sprite.c`/`font8x8.c` will include
  `"engine/sprite.h"`/`"engine/font8x8.h"`. A test that `#include "../../engine/src/sprite.c"` (the repo pattern) then
  fails with "engine/sprite.h: No such file" and the lane prints `FAIL ... (build)`; check 3 expects
  `big-endian lane: 2 passed`. `checks.sh` does not set `BE_CFLAGS`, and `tools/big-endian-lane.sh` is neither in
  scope nor in check 7's allowed list, so the implementer cannot fix it without failing check 7, and a test that
  re-declares `sprite_vertex` locally would test nothing.
- Change: put `tools/big-endian-lane.sh` in scope (add `-I "$repo/engine/include"`, as the host lane does, and the
  same line in `docs/cross-toolchains.md` if it describes the flags), add it to check 7's regex, and say the
  big-endian test includes `engine/src/sprite.c` and `engine/src/font8x8.c`.

### 2. Medium: the 600-frame emulator test has no measured margin against the 60 s lane timeout
- Where: acceptance "`tests/ps3-emulator/sprites_frames`"; `tools/ps3-emulator-lane.sh` (`PS3_TIMEOUT` default 60,
  one value for every test); `checks.sh:125` runs the lane with the default.
- Why: at about 33 frames per second in the container (the triangle's rate), 600 frames is about 18 s of frames
  alone, plus RPCS3 start-up and its per-run LLVM compile (fresh cache every run, `docs/rpcs3.md:111`) under
  Rosetta and `qemu-x86_64`. The triangle test only ran 300 frames, so nobody has measured a 600-frame run. If boot
  is near 40 s on the Mac the test ends `FAIL ... (timeout)`; raising `PS3_TIMEOUT` afterwards would look like
  weakening a check.
- Change: in step 4 (or before), time `triangle_frames` at `base_sha` and the first `sprites_frames` run, and write
  both wall times in the report. Decide now what happens if a run takes more than about 45 s: e.g. the lane's
  timeout made per test (a `PS3_TIMEOUT` line in the test folder), or the test build printing its fixed
  `recorded` line after fewer frames, with the 600-frame window still used in the normal build.

### 3. Medium: pixel scene vs 960x1080 and vs RPCS3 screenshot size
- Where: Found while planning "Resolutions", decision 7, decision 9 (`check` takes W and H from the screenshot),
  owner's checks 1, 2 and 7.
- Why: (a) the shared module tries `VIDEO_RESOLUTION_960x1080` first
  (`apps/triangle/source/video.c:36`). On a PS3 set to 1080p it gets it, and 960x1080 is shown at 1920x1080, so every
  pixel is twice as wide as it is tall: the title, glyphs and tiles appear stretched 2:1 sideways. The triangle was in
  clip space, so this never showed; the sprites scene is in pixels. Owner check 7 says "compare the TV picture with
  the reference", which will not match. (b) `check` assumes the screenshot is the framebuffer at 1:1. RPCS3 with a
  resolution scale other than 100%, or a capture of a 960x1080 buffer at its display size, gives a PNG of another
  size; then `ox, oy` and every sample point are wrong and `check` fails on a correct picture (or, at 1920x1080,
  places the box on the wrong pixels).
- Change: state the expected 960x1080 appearance in owner check 7 and the doc (or let `video_init` take a preferred
  list and have Sprites try 720p first; decide which). In owner check 2 and the doc, require RPCS3's resolution scale
  at 100% and say `check` expects a 1:1 framebuffer capture; make `check` print `sprites-reference: <reason>` and
  exit 2 (not a traceback, cf. the 011 backlog item) when W < 640 or H < 400.

### 4. Medium: "one sample per glyph pixel" must mean all 64 cell pixels, set or not
- Where: decision 9 ("samples one pixel per glyph pixel of every drawn character").
- Why: if only set bits are sampled, a glyph with extra pixels, a bleeding neighbour or an atlas row/column offset
  that lands on set pixels passes, so the stated goal "a wrong glyph ... fails" is not met. Read literally, "glyph
  pixel" suggests set pixels only. (`checks.sh`'s `poke` would happen to catch the narrow reading only if the title's
  `S` has cell pixel (0, 0) clear, which depends on the font design, not on the check.)
- Change: write "every one of the 64 cell positions of every drawn (non-space) character: glyph colour where the bit
  is set, the pixel underneath otherwise", and give the expected sample total in the plan so check 2 can compare it
  (it already compares counts across resolutions; also compare against the number).

### 5. Low: reference script and font file must agree on what "the 760 hex bytes" are
- Where: decision 9; decision 3 (`font8x8.c`).
- Why: "anything else is an error" is undefined for comments. Hex in comments (`/* 0x41 'A' */`) would be counted
  by a naive scan; a `// '\'` comment ends in a backslash, which splices the next line (the `]` glyph) into the
  comment in C but not in Python, so the C array silently gets 94 rows plus a zero row while Python reads 95. The host
  test catches the latter only indirectly (`~` empty).
- Change: specify the parse (C comments stripped, region between the array's `{` and `};`, every token `0xNN`,
  exactly 760), forbid hex and backslashes in the file's comments, and add to check 2 one run of `make` against a
  copy of `font8x8.c` with one byte changed that must give different pixels (proves the script reads the file
  rather than holding its own copy).

### 6. Low: the font's originality has no evidence trail
- Where: decision 3 ("Not copied or traced from any existing font").
- Why: an agent drawing 95 8x8 glyphs from memory can reproduce a well-known font (font8x8_basic, the IBM VGA ROM
  font) nearly bit for bit; nothing in the checks can see this, and AGENTS.md forbids copied assets.
- Change: have the report say how the glyphs were designed (e.g. drawn row by row as `#`/`.` art in comments-free
  form or a design note) and state the design rules (x-height, cap height, descender row) so the owner can judge;
  owner check 1 already covers legibility.

### 7. Low: wrap-mode arguments unspecified
- Where: decision 5.
- Why: `rsxTextureWrapMode` also takes `unsignedRemap`, `zfunc` and `gamma`; a non-zero `gamma` turns on sRGB
  conversion per channel and moves every texel colour off the reference.
- Change: say `0, GCM_TEXTURE_ZFUNC_LESS, 0` as in `rsxtest`, and `bias 0` for `rsxTextureFilter`.

### 8. Low: `checks.sh` details
- `checks.sh:38` only rejects `rsx|sys|ppu|io|sysutil` includes; "no platform headers" would still pass with e.g.
  `<malloc.h>`, `<lv2/...>` or `<sysmodule/...>`. Consider an
  allow-list of standard headers (`stddef|stdint|string|stdbool|stdio`) instead.
- Hello's `SOURCES` includes all of `engine/src`, so Hello PS3 will now also compile and link `font8x8.c` and
  `sprite.c` (harmless, slightly bigger `hello.self`); mention it in the report rather than be surprised by size.

## Verdict
PLAN_CHANGES. Finding 1 makes check 3 fail with the files in scope as written. Findings 2 to 4 are about the
emulator lane's margin and whether `check` really tests the picture; they need a sentence each in the plan.
Findings 5 to 8 are small clarifications.
