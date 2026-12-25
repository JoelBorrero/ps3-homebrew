---
status: awaiting-owner
round: 1
---
# Implementation report

## Done (map to acceptance criteria)
- [x] **Unit test**, `tests/host/sdl_window_test.c` and its big-endian twin, the same expected file: sizes, display modes, fullscreen, events, the renderer after a resize, disabled
  window events, ids, flags, the limit, the pixels after a resize. The missing hook is `sdl_wrappers_test`'s case "640x480 stops", unchanged.
- [x] **Random calls against SDL's own code**: 300 runs of 60 calls each, the same script for `libSDL2.a` in `qemu-aarch64` and for the runtime. Size, flags, id, output size, mode,
  viewport, scale, clip rect and window events were compared after each call, 38,142 lines. All are equal, but for 13 lines where a logical size's box is one pixel off: 035's
  documented integer rule. The first comparison found six errors that the plan or the code had; all are fixed (see "Deviations").
- [x] **8 more calls**, 150 in all. The list in the docs equals `recomp.py --sdl-list`.
- [x] **`sdlwindow`** prints the same lines on x86-64 and in RPCS3, with the window's size in each hash line (a 1280x720 line has none, as before).
- [x] **The box on the screen**: `picture_window`, 20 cases with pitch and filter in both shapes, and every width from 1 to 1920 with 84 heights.
- [x] **No expected file of the base changes.** `starfall_frames` passes, which fails unless all 780 frames take the picture hook.
- [x] **Packages** of `sdlwindow` (`HSDL00048`) and `starfall` build, as a check only: version 01.00, not handed over.

## Deviations from plan (and why)
- **A window made with a fullscreen flag keeps its first mode for good.** The plan did not know it; the random comparison showed it.
- **A waiting `RESIZED` is not simply replaced.** SDL puts it before the new `SIZE_CHANGED`, with the new size.
- **Hidden windows, the desktop bit alone and four more kept flags** (utility, tooltip, popup, keyboard grabbed) also follow the measurement now. The plan's table is corrected for all of these.
- **`sdlwindow` has a quick first round**, 15 frames a window, and 180 after it. With 90 frames a window the x86-64 test met its 10 s limit on a busy machine, in the 1920x1080 part. The
  limit is unchanged. The owner now sees each window for 3 seconds instead of 1.5.
- **035's integer rule for logical sizes stays**, so a box can differ from SDL's by one pixel. Changing it could move pixels in games at 1280x720. It is in the docs' list of deviations.

## Lanes run
Small runs only; the complete run is made after the review, with `main` merged in.
- host, `bash tools/host-lane.sh tests/host/<test>`: `picture`, `nx_framebuffer`, `sdl_wrappers`, `sdl_view`, `sdl_surface`, `sdl_input`, `sdl_padmap`, `sdl_files`, `sdl_audio`,
  `sdl_audioblocks`, `sdl_window`: 11 PASS.
- big-endian, `bash tools/big-endian-lane.sh tests/big-endian/<test>`: `picture`, `sdl_view`, `sdl_surface`, `sdl_input`, `sdl_files`, `sdl_audio`, `sdl_audioblocks`, `sdl_window`
  and `nx_framebuffer.c`: 9 PASS.
- switch-host, `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh tests/switch-host/<test>`: the nine `xlat_sdl*`, `xlat_starfall`, `xlat_starfall_boss`, `xlat_breakout`,
  `xlat_breakout_count`: 13 PASS.
- PS3 builds with `-Werror`: `sdlwindow`, its test build with `SDLRENDER_KEEP_SHAPE=1`, and Switch Breakout: exit 0, no warning.
- switch-ps3-emulator, `PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh tests/switch-ps3-emulator/<test>`: all 12, `sdlwindow_frames` among them: 12 PASS.
- ps3-emulator, `bash tools/ps3-emulator-lane.sh tests/ps3-emulator/<test>`: `heap_budget`, `xlat_cthreads`, `xlat_cthreads_lse`, which compile the runtime: 3 PASS. The other 10 were not run.
- Not run: `tools/checks.sh` as a whole. Its `ticket_before` was run alone and is clean. The private-word scan and `git diff --check` are clean.

**The complete run**, after the round 1 fixes, on commit `f9fd997` with 045 and 047 merged in:
`PRIVATE_WORDS=<word list> bash tools/lanes-container.sh --whole 'bash tools/checks.sh 048-sdl2-windows'`, exit 0 after 1,666 s (28 minutes), at the first try. Its last lines:

```
slowest: tests-tools 1346 s, switch-ps3-emulator/starfall_frames 511 s, package/starfall 400 s
host: 59 passed (58 + 1), 16 by exit code only
switch-host: 14 passed (13 + 1)
big-endian: 42 passed (41 + 1), 7 by exit code only
ps3-emulator: 14 passed (14 + 0)
switch-ps3-emulator: 12 passed (11 + 1)
ALL CHECKS PASSED
```

**Times in RPCS3**, headless in the lanes container, nothing else running: `sdlwindow_frames` 27.5 s and 24.7 s, of which 22 to 24 s are RPCS3's start and 2 s the program;
`sdlrender_frames` 24.5 s. The lane's limit is 60 s. A 1920x1080 frame took 26 to 38 ms (13 frames, two runs), one of 640x480 to 1280x720 about 17 ms. This is an emulated x86-64
container on the Mac, so it says nothing about a real PS3, only that 1920x1080 costs about twice as much.

## Planted faults
Each was put in a scratch copy. "Unit" is `sdl_window_test`, "program" is `xlat_sdlwindow`.

| Fault | Caught by |
|---|---|
| Width and height swapped in the hook | unit, program |
| A stride of 5120 for every window | unit, program |
| The picture hook used at 640x480 | unit |
| The old view kept after a resize | unit, program |
| The clip rect lost | unit |
| The logical size not worked out again | unit |
| A target's view kept | unit |
| 640x480 fullscreen as 1920x1080 | unit, program |
| The old size back after fullscreen | unit |
| Two events for two resizes | unit, program |
| An event for the same size | unit |
| `RESIZED` left out | unit, program |
| A waiting `RESIZED` lost | unit |
| The present size used for the mode | unit |
| The current mode always 1920x1080 | unit, program |
| A fixed window id | unit |
| Ids go on after `SDL_Quit` | unit |
| A big-endian `w` in `SDL_DisplayMode` | unit, program |
| A window made in fullscreen picks a new mode | unit |
| A hidden window goes to fullscreen | unit |
| The noted picture kept over a resize | unit |
| No limit on the size | unit |
| A wrong pitch | unit, `picture_test` |
| A wrong filter | unit |
| The bars one pixel off | unit |
| The shape kept by default | unit |

## Known gaps / doubts
- What the RSX draws: the stretch, the linear filter and the black bars. No lane sees it; checks 1 to 3 do.
- The stretch is a reading of libnx. Nobody has seen it on a Switch.
- **Speed at 1920x1080** on a real PS3 is not known.

## To add when `main` (045) is merged in
- One row in `apps/versions.txt`, after `HSDL00042`: `HSDL00048  01.00  sdlwindow      SDL2 window test`.
- Nothing else: 045's change to the `pkg` rule of `apps/sdlrender/Makefile`, and its lines in both docs, do not touch the lines changed here.
- The owner's two packages: `bash tools/package.sh sdlwindow` and `bash tools/package.sh sdlwindow SDLRENDER_KEEP_SHAPE=1`. The coordinator makes them.

## Owner's checklist and results
In RPCS3 on the Mac, no extra hardware:
1. `sdlwindow`: in every part the thin white frame touches all four edges of the screen. In the 640x480, 800x600 and 320x240 parts the circle is wider than high: that is right.
   Result:
   Log or screenshot:
2. The same, built with `SDLRENDER_KEEP_SHAPE=1`: the circle is round in every part, with black bars at the sides where the window is 4:3.
   Result:
   Log or screenshot:
3. In the 640x480 part the grid lines look even, not thick and thin in turn.
   Result:
   Log or screenshot:
4. `sdlcolours`: nothing but the white square changes when it comes or goes.
   Result:
   Log or screenshot:
5. `starfall`: looks as before.
   Result:
   Log or screenshot:

## Round 1 fixes
The fix plan of `04-triage.md`. No line of code changed outside the test: `sdl.c` and `picture.h` have new comments only.
- **Six checks** in `sdl_window_test`, one for each fault that passed. Each fault was planted again in a copy and is caught by name:

| Fault | Caught by the check |
|---|---|
| A note when only the width is 1280 | "nor in a 1280x400 one, whose screen has fewer rows than a picture's" |
| Other waiting events lost at a resize | "another event that waits stays where it is" |
| The logical size lost when a texture is the target | "also when a texture is the target during the resize" |
| The scale back to 1 at a resize | "a scale stays" |
| A size asked for in desktop fullscreen forgotten | "a larger one a larger mode" |
| `RESIZED` queued while window events are disabled | "nor does anything when window events are disabled" |

- **The flags test** asks for 0x13a130, with one of the three flags that SDL refuses together. A second window checks that a flag SDL does not keep (maximized) is dropped, which the old value covered.
- **Two deviations** in `docs/translator.md`: the refused flags, and a size over the limit in fullscreen.
- **Nits:** the logical size's scale, 8.3 MB, `picture_copy` and odd widths, three wrapped lines. The comment in Starfall's patch is deferred.
- `apps/versions.txt` is in `SCOPE`.
- **Tests run again**, in one container with 3 processors: host 11 PASS, big-endian 9 PASS, switch-host 13 PASS (the same tests as in "Lanes run"), `sdlwindow_frames` in RPCS3 PASS, and
  `ticket_before` clean. No expected file of the base changed. Not run: the other emulator tests and the complete run.
