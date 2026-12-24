---
verdict: APPROVE
round: 1
---
# Code review

No blockers or majors. 1 minor, 3 nits. I found no case where a frame is presented wrongly, drawn late into the wrong place, or lost.
Nothing the RSX draws was seen; that stays the owner's check.

## Lanes run again
All by `PRIVATE_WORDS=/words bash .pipeline/042-faster-drawing/checks.sh` in the lanes container (5 processors), once, on the uncommitted
code: exit 0, `ALL CHECKS PASSED`, about 25 minutes.
- host: `bash tools/host-lane.sh` - 53 passed, 0 failed
- switch-host: `HOST_TIMEOUT=60 HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh` - 13 passed, 0 failed
- big-endian: `bash tools/big-endian-lane.sh` - 38 passed, 0 failed
- ps3-emulator: `bash tools/ps3-emulator-lane.sh` with `xlat_cthreads`, `xlat_cthreads_lse`, `saves_disk` - 3 passed, 0 failed
- switch-ps3-emulator: `PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh`, in three groups - 3, 3 and 5 passed, 0 failed
- packages: `starfall`, `sdlcolours` and `breakout` built (exit 0)

## Plan conformance
- Acceptance criteria met: all that a lane can show. One is met less fully than the report says: see the minor finding.
- Out-of-scope changes: none found. `picture_copy` and `picture_compose` in `picture.c` are declared in the report and reasonable.
- Existing expected files: none changed. `nx_framebuffer_test` and its big-endian twin replace each check of the removed conversion (byte
  order through the remap model, padding, height 0). `checks.sh` skips no `switch-ps3-emulator` test; it runs 3 of the `ps3-emulator`
  lane's tests, as the plan allows.
- Owner's checks: all three results are empty. That keeps the ticket In review. It does not block the verdict.

## Checked by reading
- **Every writer and reader of the screen's buffer** in `sdl.c`: `sdl_fill` (clear, fill, lines, points, rects), `SDL_RenderCopy`,
  `SDL_RenderCopyEx` and the present. Each settles first. There is no wrapper that reads pixels back. Destroying the current target
  returns to the screen with the note intact.
- **Bounds**: `sdl_view_clip` clips to the target too, so a noted box is on the screen, and factors of 2 or more keep the copy within 640x360;
  its largest stride, 2,560, and 360 rows are exactly `SDL_PICTURE_SIZE`.
- **Buffers in turn**: `video_flip` waits for the previous flip before it queues the next, so when frame N is written the RSX has finished
  frame N - 2, which had the same texture and vertices. One counter serves both hooks.
- **RSX values against PSL1GHT's `gcm_sys.h`**: shifts and component numbers give `0xaa93` for A from B, R from A, G from R, B from G. The pitch is a
  multiple of 64, the buffers are aligned to 128, the clear word is `0xAARRGGBB`.
- **Figures**: `memcpy`'s loop is 11 instructions for 32 bytes in the toolchain's `libc.a`. The raw time lines add up to the report's: 10 lines
  before (6,000 frames, 8.8 ms, 322 over), 18 after (10,800 frames, 1.8 ms, 20 over). The docs call the PS3 numbers estimates and the
  RPCS3 ones emulator time.

## Faults planted by this review
On a scratch copy, one at a time, against `picture_test`, `nx_framebuffer_test` and `sdl_view_test` on x86-64. The unchanged copy passes.
12 of 14 were caught.

| Fault | Result |
|---|---|
| the blue mod ignored in `sdl_plain` | caught by `sdl_view_test` only |
| **the height's remainder not checked (`h % t->h`)** | **not caught** |
| a clear over a noted picture keeps the old background | caught, `picture_test` |
| a present drops the note | caught, `picture_test` |
| a picture drawn late stays noted | caught, `picture_test` |
| the late drawing writes alpha 255 | caught, `picture_test` |
| the late drawing ignores the note's stride | caught, `picture_test` |
| the note points at the texture's own pixels when the strides agree | caught, `picture_test` (random part only) |
| the note's buffer one row short | caught, `picture_test` aborts |
| the note's address not a multiple of 16 | caught, `picture_test` |
| the note drawn while a texture is the target | caught, `picture_test` |
| the quad upside down | caught, `picture_test` |
| `picture_copy` steps by the row, not the pitch | caught, `nx_framebuffer_test` |
| **the note's memory not freed with the renderer** | **not caught** |

## Findings
### [minor] No test covers a height that is not a whole multiple
- Where: `tests/host/picture_test.c:540` (the only case, 2.5 and 2); the rule is at `translator/runtime/sdl.c:626`
- Failing scenario: remove `h % t->h ||` from line 626. An 8x6 texture copied to 16x13 is then noted with a factor of 2 down, against
  guest.h's contract, and a late drawing fills 12 rows of 13. All three tests still pass with that change, though `picture_test` is there to
  guard this rule. The code itself is right today.
- Suggested fix: add "2 and 2.5" by hand beside the present case (8x6 to 16x15), and update both expected files.

### [nit] Nothing notices when the note's memory is not freed
- Where: `translator/runtime/sdl.c:399`
- The line is there and right. Without it, each renderer that noted a picture would leak 0.9 MB, and no test would fail.

### [nit] The cost of the hook for other programs is only in the report
- Where: `docs/translator.md`, "The picture hook (042)"
- A program that clears, copies one scaled background and then draws on it pays one more copy of that picture a frame, up to 0.9 MB, and gains nothing
  from Part B. The report says so; the ticket folder goes away at close, so the docs should say it.

### [nit] The code around the RSX has no automatic check at all
- Where: `apps/breakout/source/frame.c:150` to `:161`, `apps/sdlrender/source/main.c:308` and `:327`
- A wrong pitch argument, a quad not rewritten after a picture, or one texture used for every frame would pass every lane, because headless RPCS3 draws
  nothing. The report and docs say this openly. `sdlcolours.pkg` shows the first two at once; the last may show only as occasional
  tearing, and perhaps only on a real PS3.

## Not checked
- Anything on a screen: colours, sampling, pitch, vertices, tearing. A video mode other than 1280x720. Any run on a PS3, and its speed.
- The before and after runs were not repeated; their raw logs were read. The three packages in the scratch folder were not compared with
  this run's builds.
- The planted faults were not run on the big-endian or RPCS3 lanes.
