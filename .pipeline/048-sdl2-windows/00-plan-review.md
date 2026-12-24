---
verdict: PLAN_CHANGES
round: 1
---
# 048: plan review

The main idea is right: the software renderer draws at the window's own size, and the RSX stretches. The table of SDL's behaviour is not
ready to be pinned in a test: its fullscreen part has wrong and missing rows.
0 blockers, 3 majors, 11 minors, 4 nits.

"Measured" is the toolchain's `libSDL2.a` under `qemu-aarch64`, with programs of my own on the planner's stubs for libnx, EGL and GL. So a mistake in
the stubs would be in both. "Read" is code or disassembly. No Switch and no PS3 was used, and RPCS3 gave no result (see "Open").

## Checked and found right
- **Sizes.** A window has the size it asks for, and a resize shows at once, before any poll.
- **A resize before the renderer is made**, or a renderer made again: the renderer takes the window's present size. The logical size is gone with the old one.
- **Two resizes with a present between and no poll:** one `SIZE_CHANGED`, with the last size. Away and back to the first size gives one event too.
- **Viewport, scale and clip.** A resize resets the viewport and keeps the scale. With a logical size both are worked out again, also when the program had set its own.
  The clip rect keeps its **pixels**, not its logical units: 10,10 100x50 at scale 4 reads as 20,20 200x100 at scale 2. The runtime's view keeps pixels too.
- **Targets.** A target texture stays the target and its view starts again, also a logical size set under it. The screen's view is right afterwards.
- **`SDL_GetWindowSurface` works** in this SDL, and a resize makes the surface invalid. It is not on the list, so a program that calls it is not supported. That fits the non-goals.
- **Creation flags and `SDL_SetWindowFullscreen`** give the same sizes: 800x600 made with `FULLSCREEN` is 1280x720, with `FULLSCREEN_DESKTOP` 1920x1080.
- **Today's programs.** All make a 1280x720 window without a fullscreen flag, so none changes its size. The list has 142 calls, so 150 is right.
- **The 1280x720 path has guards.** `starfall_frames` and `sdlcolours_frames` print an error when fewer frames than expected take the picture hook. A whole frame sent to the
  new hook would print a size in its line, which no old expected file has. The switch-host programs do not define the new hook, so they would stop.
- **The renderer's buffer is host memory** (`c_zeroed`), not the guest heap. 1920x1080 is 4.6 MB more than today, and the two textures 9.2 MB more of the RSX's memory.
- **The RSX's limits.** 1920x1080 is under 4096 texels a side, the RSX's limit as I know it (not looked up here), and the pitch of 7680 is a multiple of 64. A size change cannot touch a texture the RSX still reads: the two
  textures and vertex buffers are used in turn whatever the size, as long as the new call shares the one frame count.

## Majors

### M1. Fullscreen: three rows are wrong or incomplete, and a test would pin them
Place: "What SDL2 does", rows `FULLSCREEN`, `SDL_SetWindowSize` and "Display modes"; the first acceptance criterion. All measured:
- **"In fullscreen: no change" is wrong.** 640x480, `FULLSCREEN` (1280x720), then `SDL_SetWindowSize(1600, 900)`: the window becomes 1920x1080, with events. The planner tried 320x240,
  whose mode is 1280x720 again, and a size under desktop fullscreen, where nothing changes.
- **The mode comes from the last windowed size, not the present one.** 640x480, `FULLSCREEN`, `FULLSCREEN_DESKTOP`, windowed (still 1920x1080), `FULLSCREEN`: the window is 1280x720. Code
  that asks for "the smallest mode that holds the window" gives 1920x1080. A size asked for in fullscreen counts as the windowed size.
- **The current mode is not always 1920x1080.** In `FULLSCREEN` at 1280x720 `SDL_GetCurrentDisplayMode` gives 1280x720. The desktop mode stays 1920x1080.

Failing scenario: a game that reads the current mode after going fullscreen, to place its picture, lays it out for 1920x1080 in a 1280x720 window.
Change: correct the three rows. Keep a windowed size beside the window's size. Test each sequence above, and plant a fault for each.

### M2. The events of a fullscreen change are left out
Place: table, "One `SIZE_CHANGED` event"; step 6; the fault "an event for the same size".
Measured: going fullscreen with a change of size queues `SIZE_CHANGED` (6) **and** `RESIZED` (5), then a mouse motion. Leaving fullscreen queues `SIZE_CHANGED` although the size is the
same. `SDL_SetWindowSize` alone never gives `RESIZED`.
Failing scenario: a game that lays out its screen on `SDL_WINDOWEVENT_RESIZED`, which is common, never hears of the new size when its fullscreen option is used, and draws for the old one.
The planned fault "an event for the same size" is also right only for `SDL_SetWindowSize`.
Change: write the events of each change in the table and make them. Name the mouse motion as a deviation. `sdlwindow` prints both kinds.

### M3. Nobody looks at a whole 1280x720 frame after `frame.c` changes
Place: "Checks for the owner" 1 to 4; step 5; Risk 2.
`frame_upload` and `frame_draw` carry the frames of `sdlrender`, `sdlview`, Breakout and half of `sdlcolours`. Step 5 changes their textures and the shared draw. But `starfall` uses the picture
hook for all 780 frames, and `sdlwindow`'s 1280x720 part is a scaled copy on purpose. Risk 2 says Breakout's test guards the file, but that test compares hashes taken before the RSX.
Failing scenario: the linear filter, or the last window's pitch, stays set for whole frames. Every lane is green, every owner check passes, and Breakout is blurred or sheared.
Change: add `sdlcolours` to the owner's checks. It changes between the two ways every 3 seconds, and nothing but its white square may change. Or make `sdlwindow`'s 1280x720 part do both.

## Minors
- **m1. The stretch rests on more than the plan says.** Place: "Scaling, borders". Read: `__nx_win_init` does set mode 2 on the layer. But `nwindowQueueBuffer` also sends the window's own
  `scaling_mode` with each buffer. `nwindowCreate` leaves it 0, and the header gives that number no name. If it had Android's meaning, 0 would be "freeze". Nothing I read says that the
  system obeys it, and nothing shows that it does not. The touch code only shows that touches cover the panel, not that the picture does. If the reading is wrong, 4:3 games look too wide by default;
  the cost is one default, as `SDLRENDER_KEEP_SHAPE` exists. Say this in the docs, and keep the choice in one place.
- **m2. After leaving fullscreen a Switch may not fill the screen.** Measured: from 1280x720 fullscreen the native window becomes 1920x1080, while SDL's window and viewport stay 1280x720. So SDL
  draws in a part of the buffer. The plan's full picture is the better choice, but it is a deviation: write it down.
- **m3. Window events turned off.** Measured: after `SDL_EventState(SDL_WINDOWEVENT, SDL_DISABLE)` a resize changes the output size, but the viewport stays 640x480 in an 800x600 window.
  Scenario: the runtime draws on all of it, SDL on a part. Follow SDL or list the deviation.
- **m4. The window's id.** Measured: a window made after another was destroyed has id 2; after `SDL_Quit` it is 1 again. The plan gives no rule. Scenario: a fixed 1 fails a game that compares ids.
- **m5. More flags are kept.** Measured: borderless (0x10), input grabbed (0x100), always on top (0x8000) and skip taskbar (0x10000) come back from `SDL_GetWindowFlags`; maximized and minimized do not.
  Scenario: a borderless window reads 0x616, and by the table 0x606.
- **m6. Where the 1920x1080 limit is checked.** The table says that 2000x1200 with `FULLSCREEN` becomes 1920x1080, and the decision says a larger window stops. Checking the size asked for stops a program that
  works on a Switch. Check the size after the mode is chosen. Say also that a resize without the hook's define stops, not only a creation.
- **m7. Memory at a resize.** "4.6 MB more" is for a window made at 1920x1080. Going there from 1280x720 with the new buffer made first needs 8.3 MB more for a moment. Heap blocks made
  later can keep the old 3.7 MB from being used again, and `heap_budget`'s own comment says that the system does not get such a block back. Against 33 MiB free this fits. But 044 measured only 3.3 MiB free with a file of 32 MiB,
  so such a file no longer loads beside a 1920x1080 window. Free the old buffer first, as its pixels are thrown away, free the note's copy (0.9 MB) too, and correct 044's text about files.
- **m8. The filter rule names no screen.** `video.c` takes 720p first, but falls back to 960x1080, 480 and 576 lines. 640x360 is 2 times on the 1280x720 screen and 1.125 by 1.333 at 480 lines, where nearest gives
  uneven pixels. Work the factors out from `video_width` and `video_height`, in a function of `picture.c` that a test can call.
- **m9. The kept shape has no rounding rule.** 641x479 is 963.5 pixels wide, so "one pixel off" cannot be judged. Rounded down, 1x1080 gives a box 0 wide and 1920x1 one 0 high: nothing is
  drawn. Write the rule, with at least 1 pixel, and add both sizes to the fourth criterion.
- **m10. The RSX's texture has no check in plain C.** Width, height, pitch, filter and box are chosen in `frame.c`, which no lane checks. Let `picture_window` return all of them, with a test for 641x479 (pitch 2624) and
  1920x1080 (7680), and that pitch times height fits the texture's memory. Then `frame.c` only passes them on. Plant a wrong pitch and a wrong filter.
- **m11. The emulator's time is unknown.** Place: step 6. `sdlwindow_frames` has at least 90 frames at 1920x1080, drawn in software, and the lane stops a run after 60 seconds. The plan says RPCS3 was not run.
  Scenario: the test is green alone and fails in a complete run on a busy machine. Measure it before the parts are fixed, and shorten the 1920x1080 part if it is slow.

## Nits
- `SDL_SetWindowFullscreen` with 0x1000 alone sets the flag and changes no size (measured).
- `SDL_SetWindowSize` to 20000x5 is accepted by SDL; the runtime stops. That is in line with the limit, but belongs in the deviations.
- The table's flags row should say that the values are for a window with the focus, which it has from the start.
- The first criterion is one line for about 20 results. Number them, so the report can name the one that fails.

## Size of the plan
It fits the goal. The kept shape is not needed for the goal, but it is a cheap way out if m1 goes wrong, so I would keep it.

## The second ticket
It can follow without changes here, with three ties: the window's id (m4) goes in every key event, the focus flags of `SDL_GetWindowFlags` must agree with its focus rule, and both add to the pump's event order.
Measured for it: a key held over a resize and a change to fullscreen stays down, with no event. Add that to its rules.

## Open
- How a Switch really scales a 640x480 window (m1), and its smoothing.
- The time of 1920x1080 frames in RPCS3 (m11). I started `sdlcolours_frames` twice. The first run was cut off by my limit of 110 seconds, with nothing printed. I stopped the second, because the machine's load was above 50 and 045 was making its complete run. Neither says anything about the test.
- What the RSX draws: the stretch, the filter and the bars. Only the owner's checks show it.
- I did not repeat the planner's comparison of hashes at seven sizes on three CPUs.
