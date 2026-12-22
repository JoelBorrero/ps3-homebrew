---
verdict: CHANGES_REQUESTED
round: 1
---
# Code review

## Lanes run again
- All: `PRIVATE_WORDS=<word list> bash .pipeline/035-sdl2-render2/checks.sh`, once in the lanes container - "ALL CHECKS
  PASSED", exit 0, 9 min 44 s. It covers the four lanes below; it deletes its logs when it passes, so the counts are the
  ones it requires. Two of the reviewer's probes ran on the Mac during its first minutes.
- host: `bash tools/host-lane.sh` - passed (in `checks.sh`)
- big-endian: `bash tools/big-endian-lane.sh` - passed, `sdl_view_test` included (in `checks.sh`)
- switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh` - passed (in `checks.sh`)
- switch-ps3-emulator: `sdlview_frames`, `sdlrender_frames`, `breakout_frames` - 3 passed (in `checks.sh`)

Extra probes, outside the repo. The C probes were built with the Mac's own clang:
- `sdl_view_test` under the address and undefined-behaviour sanitizers: same output as the expected file, no report.
- A second renderer written from the plan's rules, compared with `sdl.c` over the whole target after each of about
  34,500 random calls (views, clips, logical sizes, targets, mods, fills, points, lines, polylines, outlines, both
  copies): no difference. Pixels within about 1e-7 of a turned rect's edge or a texel edge were left out. A copy of
  `sdl.c` with a bounding box two pixels too small was caught.
- 6,300 random calls with extreme values (scales from 1e-45 to 3.4e38, `INT_MIN`, `INT_MAX`, +/-2^30, 1e12 degrees)
  under both sanitizers: each returned or stopped with exit 3. In 2,168 of them, `RenderCopyEx` was compared with a scan
  of the whole target, and its bounding box missed no pixel (272 of these drew something).

## Plan conformance
- Acceptance criteria met / missed: all are met as written. The major below is a gap in the `DrawRect(NULL)` rule.
- Expected values worked out again by hand from the rules, all equal to the test's: the 3x2 rect at 90 degrees; scale
  (2, 1) at 90 degrees; the closed polyline with `BLEND`; the slope 1/2 line both ways; the 854x480 box; the edges at
  scale 1.5; the viewport and clip at scale 1.5; the colour mod with the alpha mod.
- Target and view state: `SetRenderTarget`, destroying the current target, `DestroyRenderer` and `Quit` with a target set
  all follow the rules. Drawing on a small target stays inside it.
- Deviations: 2, 3, 4 and 7 are acceptable and documented. 1 is right about 1920x1080 but does not solve the problem
  (major). 5 and 6 are acceptable but not in the docs (nits).
- `sdl_wrappers_test`: the one changed case is justified. Access 3 still tests the stop.
- `sdlview` has everything on the plan's list. In the built program the four `*_dirty` functions are single tail
  calls, so the unclean upper halves do reach the wrappers.
- `apps/sdlrender`: without `SDLRENDER_PROGRAM`, the title, `APPID` and `CONTENTID` are 034's, and `sdlrender_frames`
  passes.
- Out-of-scope changes: none.
- Owner's checks: none required.

## Findings
### [major] `DrawRect(NULL)` still loses its right or bottom side at common logical sizes
- Where: `translator/runtime/sdl.c:1035`, `rt_sdl_SDL_RenderDrawRect` (`const float w = (float)r->view.vw / r->view.sx`, then
  `sdl_pixel`); the rule at `docs/translator.md:1469`; deviation 1 in `02-impl-report.md`.
- Failing scenario (reproduced with the wrappers): `SetLogicalSize(w, h)`, then `DrawRect(NULL)`.
  - 1920x1200: the box is columns 64 to 1215. The width comes to 1919 units, and unit 1918 rounds to no pixels, so the
    whole right side of the outline is missing.
  - 800x600: the box is columns 160 to 1119. The right side is drawn at 1118, and column 1119 stays empty.
  - 1152x648: the bottom side is drawn at row 718, and row 719 stays empty.
  There is no stop. Deviation 1 chose `float` so that the right column is not lost, but that only helps some sizes:
  1280 / (1280 / w) in `float` comes out below `w` for 243 of the widths from 1 to 4096, and 720 / (720 / h) for 204 of
  the heights. The unit test checks 1920x1080 only.
- What SDL does (`SDL_RenderDrawRectF` in the portlib's `SDL_render.o`, disassembled): it does not round the size down.
  It passes 1919.9999 on, so the right side stays at the box's edge.
- Suggested fix: take the nearest whole number `n` of units when `floor(n * scale + 0.5)` equals the viewport's size in
  pixels, and round down otherwise. 1920x1080 and the test's 5x5 viewport at scale 2 (2 units) keep their results, and so
  does `sdlview` (640x480 is exact). This changes the plan's "rounded down", so the main session must amend the rule. Add
  1920x1200 and 800x600 to the unit test.

### [nit] The docs say SDL divides in `float`; it does not
- Where: `docs/translator.md:1469` ("in `float` as SDL does"); `translator/runtime/sdl.c:1026`, the
  comment on `rt_sdl_SDL_RenderDrawRect` ("the division is in float, as SDL's").
- Failing scenario: none in the picture. The disassembly divides in `double` and then narrows to `float`, which gives the
  same number, but SDL does not round it down afterwards. The sentence reads as if the result were SDL's.
- Suggested fix: reword it with the fix above.

### [nit] The docs do not mention a polyline whose closing point is given twice
- Where: `docs/translator.md:1466`, `SDL_RenderDrawLines` ("So with `BLEND` a joint is drawn once"); `sdl.c:1005`,
  `rt_sdl_SDL_RenderDrawLines` (`closes`).
- Failing scenario (reproduced): A, B, A, A with `BLEND` blends A twice (red 150, not 100). The code follows the rule; only
  the report mentions the case.
- Suggested fix: one sentence in the docs.

### [nit] `SetLogicalSize(-1, 0)` stops, and the docs do not say which rule comes first
- Where: `sdl.c:837`, `rt_sdl_SDL_RenderSetLogicalSize` (`if (w < 0 || h < 0)`); `docs/translator.md:1429`.
- Failing scenario (from reading): the docs say that a side of 0 resets and that a negative side stops, and both apply. SDL
  2.28.5 checks for 0 first and resets (disassembled).
- Suggested fix: check for 0 first, or say in the docs that the negative side wins.

### [nit] An exported `SDLRENDER_PROGRAM` changes what `sdlrender_frames` tests
- Where: `apps/sdlrender/Makefile:42` (`SDLRENDER_PROGRAM ?= sdlrender`);
  `tests/switch-ps3-emulator/sdlrender_frames/Makefile:11`, which does not set it.
- Failing scenario (reproduced by parsing the Makefile, not by building): with `SDLRENDER_PROGRAM=sdlview` exported, that
  test selects `sdlview.c` and `HSDL00035`, so it would fail against `sdlrender`'s hashes.
- Suggested fix: set `SDLRENDER_PROGRAM := sdlrender` there, as `sdlview_frames` does. The file is outside the plan's
  scope list, so the list and `checks.sh` need it too; otherwise put it in the backlog.

### [nit] "`SDL_UpdateTexture` works" on a target texture has no test
- Where: `docs/translator.md:1438`; the report lists it as a gap.
- Failing scenario: none. A probe updated the current ARGB8888 target and copied it to the screen with the right colours.
- Suggested fix: add that check to `sdl_view_test.c`.
