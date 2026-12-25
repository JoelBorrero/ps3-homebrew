---
verdict: APPROVE
round: 1
---
# Code review

**No way was found for a program to reach outside its memory, crash the runtime or show a wrong picture through the window's size.**
0 blockers, 0 majors, 3 minors, 5 nits. Two minors are cases where the runtime differs from SDL, against the docs' "all of this is
what SDL does"; the third is faults that no test catches.

## Lanes run again
Single tests, not the whole lanes, in one container with 2 or 3 processors. `<lane>: 1 passed, 0 failed` for each.
- host, `bash tools/host-lane.sh tests/host/<test>.c`: `sdl_window`, `sdl_wrappers`, `sdl_view`, `picture`, `sdl_input`, `sdl_surface`, `sdl_files`, `sdl_audio`: 8 PASS.
  The same eight and `nx_framebuffer` on the Mac with ASan and UBSan: clean.
- big-endian, `bash tools/big-endian-lane.sh tests/big-endian/<test>.c`: `sdl_window`, `sdl_view`, `picture`, `sdl_input`: 4 PASS.
- switch-host, `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh tests/switch-host/<test>`: `xlat_sdlwindow`, `xlat_sdlcolours`, `xlat_sdlview`, `xlat_sdlinput`,
  `xlat_starfall`, `xlat_starfall_boss`, `xlat_breakout`, `xlat_breakout_count`: 8 PASS.
- switch-ps3-emulator, `PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh tests/switch-ps3-emulator/<test>`, one at a time: `sdlwindow_frames`,
  `starfall_frames`, `sdlcolours_frames`, `breakout_frames`: 4 PASS.
- ps3-emulator, `bash tools/ps3-emulator-lane.sh tests/ps3-emulator/heap_budget`: PASS.
- Not run: the other tests of the five lanes. The complete run has them.

## Plan conformance
- Acceptance criteria met: all seven, with minor 1 and 2 as exceptions to "the same results as SDL's own code".
- Out-of-scope changes: none. The scan for private words and `git diff --check` are clean. No expected file of the base changed.
- Owner's checks: open. They do not block the verdict.

## Findings
### [minor] In fullscreen, a size that no mode holds changes the window; in SDL it does not
- Where: `translator/runtime/sdl.c:2441` (`sdl_mode_for`), used at `:2547`; `docs/translator.md:2533`
- Failing scenario: a window in `SDL_WINDOW_FULLSCREEN` at 1280x720, then `SDL_SetWindowSize(window, 1760, 1630)`. SDL's own code leaves
  the window at 1280x720, with one `SIZE_CHANGED` of 1280x720, and gives 1920x1080 as the current mode. The runtime makes the window
  1920x1080 and also sends `RESIZED`. The picture is complete, but 2.25 times as large as the game's window on a Switch would be. The plan's
  2000x1200 is right only for a window that is **made** in fullscreen. All 39 seeds of 500 that differed had such a call before the first difference.
- Suggested fix: stop there with the message of the limit, or list it as a deviation. Following SDL is not worth the code.

### [minor] Flags that SDL refuses together make a window, and the test calls that SDL's behaviour
- Where: `tests/host/sdl_window_test.c:355`; `translator/runtime/sdl.c:2569`; `docs/translator.md:2540`
- Failing scenario: `SDL_CreateWindow` with `UTILITY`, `TOOLTIP` and `POPUP_MENU` together (measured with 0x1fb137). SDL gives NULL, "Conflicting
  window flags specified"; the runtime gives a window. The test asks for 0xffffeff6, which has the three bits too, and calls the
  result "the flags that SDL keeps". The planner's measurement tried one flag at a time.
- Suggested fix: test with only one of the three, such as 0x13a130, and add the refusal to the deviations.

### [minor] Six planted faults pass every test
- Where: `tests/host/sdl_window_test.c:251` to `:304`, `:321` to `:324`, `:364` to `:399`
- Failing scenario: a later change to `sdl.c` brings one of these in, and every lane stays green. The code is right today:
  1. The note of a clear is allowed when only the width is 1280. In a 1280x400 window `sdl_settle` then writes 720 rows: **past the end of the
     buffer**. The test draws a clear and a copy at 1279x720, never at 1280 by another height.
  2. Other waiting events are lost when a `SIZE_CHANGED` takes an older one's place: a button press before a resize would vanish.
  3. The logical size of the screen is lost when the window is resized while a texture is the target.
  4. The scale goes back to 1 at a resize. The docs say that it stays.
  5. A size asked for in desktop fullscreen is forgotten. The check at `:324` has 1280x720 before and 320x240 after, and both give 1280x720.
  6. `RESIZED` is queued although window events are disabled, when a fullscreen change is made.
- Suggested fix: one check for each. The first is the one worth having, as it guards memory: a clear and a copy at 1280x400 must reach
  the window hook. For 5, ask for 1000x800 in desktop fullscreen and expect 1920x1080.

### [nit] 1. The logical size's deviation is a little larger than the docs say
- `docs/translator.md`, "Deviations and limits": near 16:9 the scale differs too. 2183x1228 in 1920x1080 gives a scale of 0.880 in SDL, which
  takes nearly equal shapes as equal, and 0.879 here. One seed of 500. This is 035's rule, not new.

### [nit] 2. An old comment is no longer true
- `ports/starfall/starfall.patch:16`: "1280x720, the only size the runtime's `SDL_CreateWindow` takes". The plan leaves the patch alone, so this is for later.

### [nit] 3. Two units in one list
- `docs/sdlrender.md:186`: "at most 7.9 MB" is MiB. The whole frame above it, 3.7 MB, is in millions of bytes. The same unit gives 8.3 MB.

### [nit] 4. `picture_copy`'s promise and odd widths
- `apps/sdlrender/source/picture.h`: it says that addresses and strides are multiples of 8, which a window of an odd width breaks. It is right but slow: newlib
  goes byte by byte on every second row. The plan knows it; the comment does not.

### [nit] 5. Lines
- The new text in the head comment of `sdl.c`, and the comment of `SDL_RenderPresent`, were not wrapped again: three lines are over 132 characters.

## What was attacked
All with copies in the scratch folder; ASan and UBSan where the code ran on the Mac.
- **Memory and pictures.** 160 and then 80 random runs of drawing, targets, streaming locks, clip rects, logical sizes, resizes, fullscreen,
  disabled events, and renderers and windows made again. Each ran with the picture notes on and off. All frames were equal
  (1,615 whole ones, 411 pictures and 758 windows, both ways counted), and no sanitizer spoke. Everything drawn is clipped to the target's present size, so a view that is larger than
  the window (events disabled) cannot reach outside it.
- **By hand.** 1280x400, 1280x1080 and 1920x720 never use the picture hook. Waiting pad events survive a resize. A window after `SDL_Quit`, a renderer after its
  window, a NULL window, a present with a target, and a heap without room for the second screen all stop with exit 3 and a message.
- **The implementer's comparison is sound**, with SDL's own code on one side. It left out: calls before there is a renderer, sizes over the limit
  in fullscreen, logical sizes other than five small ones, events that the program pushes or flushes, and `SDL_INIT_VIDEO` counted twice. It cannot see pixels. The 13 lines are 035's rule: a
  logical 240x120 in 1000x800 is exactly 500 high, which the runtime gives; SDL's floats give 499.
- **My own sequences:** 500 seeds of 70 calls with all of that. Without sizes over the limit after the creation 499 are equal (nit 1 is the other). With them, 39 differ, all by minor 1. The
  same sequences give the same output, byte for byte, on big-endian PowerPC in QEMU.
- **The report's deviations** (the first mode kept for good, `RESIZED` put first, hidden windows, the desktop bit) are what SDL 2.28.5 does: my sequences have them all.
- **1280x720 has not changed.** 400 frames with the base's runtime and with this one: the same hash, 300 whole frames and 100 pictures in both, and the same time on the Mac (69 and 70 ms).
  Starfall and `sdlcolours` ask for 1280x720 without a fullscreen flag, and Switch Breakout uses libnx's framebuffer, not SDL, so none of them reaches the new hook.
- **The PS3 side, read only.** All three draws set size, pitch and filter each time, so nothing stays from the last frame. One frame count
  picks the texture for all of them, so a resize cannot touch one that the RSX still reads. The box, pitch and filter are right in both shapes. The RSX's own drawing is seen by no lane.
- **Big-endian.** The mode, events and sizes are written field by field; read, and checked by the comparison above.
- **15 frames in the first round** weaken nothing: a picture depends on the frame only by the bar's and the box's place. The way back from part 6 to part 1 is printed but not hashed; the unit test has that change.
- **Size.** Nothing is there without need. The list has 150 calls and equals the docs. `ticket_before` is clean, and each row of `SCOPE` has a change.

## Planted faults
28 of my own, on copies. **20 were caught**, all by `sdl_window_test`; `picture_test` also caught two of them. 8 passed every test, `xlat_sdlwindow` too:
- the six of minor 3;
- a pushed window event of another kind is lost at a resize: only a program that pushes its own would notice;
- the note's copy is kept over a resize: harmless, only 0.9 MB of memory.

Caught: a note when only the height is 720; the hook chosen by the width, or the height, alone; a target drawing into the screen's buffer after a resize; the screen's view
fitted to the target; the scale kept by a logical size of 0; the clip rect scaled; `data1` and `data2` swapped; another window's events replaced; 1280x720 not counted as the small mode; the
mode picked by the width alone; a side of 0 taken as 1; hidden and shown together; a screen that is not zero; 59 Hz; the limit one row too high; a third mode; the
filter judged for 720p only, or by the width only; the kept shape rounded up.

## 045
It fits. The three files that both change (`apps/sdlrender/Makefile`, `docs/sdlrender.md`, `docs/translator.md`) merge without a conflict.
On a copy of `main` with this diff on top (not a git merge), the packages of `sdlwindow`, `sdlwindow` with `SDLRENDER_KEEP_SHAPE=1`, Switch Breakout and Starfall build with
`make pkg`, without a warning. `tools/package.sh` was read, not run: it takes the shape setting, as that changes the compiler's flags.
The row for `HSDL00048` in `apps/versions.txt` is still to be added, as the report says.

## Open
- The one complete run of `tools/checks.sh`, with `main` merged in. This review ran no complete run.
- The owner's five looks at the screen: the stretch, the filter, the bars, whole frames beside pictures, and Starfall.
- Speed at 1920x1080 on a real PS3, and how a Switch really scales a 4:3 window.
