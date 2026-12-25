---
status: approved
ticket: 048
base_sha: 042612db8244500f66494c63d2af019ba15371f7
lanes: host, switch-host, big-endian, ps3-emulator, switch-ps3-emulator
round: 1
---
# 048: SDL2 windows of any size

## Goal
A translated SDL2 game opens a window of the size it asks for, up to 1920x1080, and it fills the screen as on a Switch.
This is the first of two tickets. The second, pad buttons as keys, is at the end.

## Non-goals
- Keys (the next ticket). Touch and mouse: a PS3 makes neither.
- Window events when a window is made (`ENTER`, `FOCUS_GAINED`, `SHOWN`). `sdlinput` prints every event, so its expected output would change.
- Docking, high DPI, several windows, integer scale, `SDL_SetWindowTitle` and other calls no program has asked for.
- The picture hook (042) for windows that are not 1280x720.
- Starfall, its patch, and every expected output stay as they are.

## What SDL2 does (evidence)
**How it was measured.** The toolchain's `libSDL2.a` (2.28.5) was linked with stubs for libnx, EGL and GL and run with `qemu-aarch64`. So this is
SDL's own code, not a reading of it. Nothing was compared with a real Switch.

| Question | Result |
|---|---|
| Window of w x h | `SWITCH_CreateWindow` gives w x h to `nwindowSetDimensions`. `SDL_GetWindowSize`, `SDL_GetRendererOutputSize` and the first `glViewport` are all w x h |
| Scaling, borders | SDL does none. libnx's `__nx_win_init` sets scaling mode 2, `ViScalingMode_FitToLayer`; mode 4 is `PreserveAspectRatio`. **So 640x480 fills the whole 16:9 screen: 2 times wider, 1.5 times higher, no bars** |
| Sides | Below 1: 1. Over 16384: no window |
| Display modes | Two: 1920x1080 (0), 1280x720 (1), 60 Hz, format `0x16462004`. A wrong index gives -1. Desktop: always 1920x1080. Current: the same, but the window's mode while it is in `FULLSCREEN` |
| `FULLSCREEN` | The smallest mode that holds the **last windowed size**, not the present one. 640x480 becomes 1280x720; 1600x900 and 2000x1200 become 1920x1080 |
| `FULLSCREEN_DESKTOP` | 1920x1080 |
| Made with a fullscreen flag | The mode's size at once, also when hidden, and **that mode for good**: a later size or a return to `FULLSCREEN` does not pick another (found by the random comparison) |
| Hidden, or the desktop bit alone | Only the flag changes: no size, no event |
| Leaving fullscreen | The window **keeps** the fullscreen size, until `SDL_SetWindowSize`. The native window becomes 1920x1080, so a Switch may show the picture in a part of the screen |
| `SDL_SetWindowSize` | At once, before any poll. One `SIZE_CHANGED` event; a queued older one is replaced. Same size: no event. A side below 1: no change. In fullscreen it is the new windowed size: `FULLSCREEN` picks its mode again (1600x900 gives 1920x1080), desktop fullscreen stays |
| Events of a fullscreen change | With a new size `SIZE_CHANGED`, then `RESIZED`; otherwise `SIZE_CHANGED` alone, also when leaving. Then a mouse motion. A queued `SIZE_CHANGED` is replaced; a queued `RESIZED` is put before the new `SIZE_CHANGED`, with the new size |
| Window events disabled | The size changes, the viewport does not |
| Window id | 1, 2 and so on; from 1 again after `SDL_Quit` |
| Renderer after a resize | Viewport: the whole window. Scale and clip rect stay. With a logical size, viewport and scale are worked out again. A target texture stays the target, but its view starts again |
| Window flags | `0x606` (it has the focus from the start) plus fullscreen, borderless, resizable, grabbed, high DPI, always on top, skip taskbar, utility, tooltip, popup and keyboard grabbed. Hidden: `0x60a`, and it is drawn all the same |

**The stretch is a reading of libnx, not seen on a Switch.** It rests on that call and the names in `vi.h`. Each buffer also carries a scaling mode of its own, 0, which the header does not name.
The system's smoothing filter is not in any library, so it is unknown.

## Decisions
- **The software renderer draws at the window's own size, and the RSX does the stretch.** The factor 1.5 never reaches the PPU. The tests hash the window's own pixels.
- **A new hook, `rt_sdl_host_window`, gets every frame of a window that is not 1280x720.** 1280x720 windows use the hooks they use today.
- **Without the hook's define such a window stops, as today.** So the old tests keep their meaning.
- **Largest window: 1920x1080**, checked after a fullscreen mode is chosen. A larger one stops with a message.
- **Filter:** nearest when both factors, worked out for the real video mode, are whole; otherwise linear. No lane can see this; the owner looks at it.
- **Shape:** the default is the Switch's stretch. `SDLRENDER_KEEP_SHAPE=1`, a make setting for a port, keeps the window's shape between black bars. The box is rounded down, with at least 1 pixel a side, and centred.
  One constant in `picture.h` holds the default.
- **After a resize the pixels are all zero.** On a Switch they are undefined. The old buffer and the note's copy are freed before the new one is made.

**Measured in a scratch copy** (28 changed lines of `sdl.c`): two frames each at 640x480, 800x600, 641x479, 320x240, 1920x1080, 1x1 and 1280x720 have equal hashes on
the Mac, on x86-64 and on big-endian PowerPC in QEMU. RPCS3 was not run.

**Cost a frame.** The bytes are exact. The times are **estimates**, scaled by pixels from 042's 1, 2 and 5 ms (low, middle, high) for a full 1280x720 upload:

| Window | Bytes to the RSX | Upload |
|---|---|---|
| 640x480 | 1,228,800 | 0.3, 0.7, 1.7 ms |
| 1280x720, whole frame | 3,686,400 | 1, 2, 5 ms |
| 1920x1080 | 8,294,400 | 2, 5, 11 ms |

The software renderer's work grows with the pixels too, so a game at 1920x1080 may miss 60 frames a second.

## Acceptance criteria (testable)
- [ ] In a unit test, on the host and on a big-endian CPU: 1 sizes; 2 display modes; 3 the four fullscreen sequences of the review's M1; 4 the events of each change, M2;
      5 the renderer after a resize, with a target, a logical size, a clip rect; 6 window events disabled; 7 ids; 8 flags; 9 the limit and the missing hook; 10 pixels after a resize.
- [ ] Random calls give the same results as SDL's own code in QEMU (once, outside the repo).
- [ ] 8 more calls, 150 in all: `SDL_GetWindowSize`, `SDL_SetWindowSize`, `SDL_SetWindowFullscreen`, `SDL_GetWindowFlags`, `SDL_GetNumDisplayModes`, `SDL_GetDisplayMode`,
      `SDL_GetCurrentDisplayMode`, `SDL_GetDesktopDisplayMode`.
- [ ] `sdlwindow` prints the same lines on x86-64 and in RPCS3. Each hash line names the window's size.
- [ ] The quad for the screen is right for 640x480, 1280x720, 1920x1080, 641x479, 1x1, 1x1080 and 1920x1, with both shapes, with its pitch and filter, in `sdl_window_test`.
- [ ] No expected file of the base changes, and `starfall_frames` still takes the picture hook for all 780 frames.
- [ ] `sdlwindow` and `starfall` build as packages.

## Files in scope
- `translator/runtime/sdl.c`: the window's size, flags and fullscreen; the renderer's size; the logical size kept in the view; the 8 calls; the event
- `translator/runtime/guest.h`: the calls, and the hook with its define `RT_SDL_HOST_WINDOW`
- `translator/recomp.py`: the SDL list
- `apps/sdlrender/source/{main.c,guest.c,picture.c,picture.h}`, `apps/sdlrender/Makefile`: the hook, the box, `sdlwindow` ("SDL2 window test", `HSDL00048`), the shape setting
- `apps/breakout/source/{frame.c,frame.h}`: textures with room for 1920x1080, a draw call with a size, a box and a filter
- `tests/switch/sdlwindow/`, `tests/switch-host/xlat_sdlwindow*`, `tests/switch-ps3-emulator/sdlwindow_frames*`
- `tests/host/sdl_window_test*`, `tests/big-endian/sdl_window_test*`: new. They also check the screen's box. `picture_test` stays as it is
- `apps/versions.txt`: a row for `HSDL00048`, once 045 is merged
- `docs/translator.md`, `docs/sdlrender.md`

## Steps
1. Take in `main` after 045: it changes `apps/sdlrender/Makefile`, both docs and the way packages are made.
2. `sdl.c`: give the window a size and flags, and take `SDL_W` and `SDL_H` out of the renderer. They stay only in the picture hook, which notes nothing unless the
   window is 1280x720.
3. Add the 8 calls and one resize function. It drops the note, makes a zeroed buffer, and sets the views of the screen and of a target.
4. Add `rt_sdl_host_window(rgba, stride, w, h)`. `SDL_RenderPresent` picks one of the three hooks.
5. `picture.c`: `picture_window` gives the texture's size, pitch and filter and the box, for a window, a video mode and a shape. `frame.c` only passes them on.
   Whole 1280x720 frames and pictures are drawn as before.
6. `sdlwindow`, looping. 15 frames a part in the first round, which the lanes play, then 180. Each part has a one-pixel frame at the window's edge, a circle, a grid and a moving bar:
   640x480 from the start; 800x600; 1280x720 with one scaled copy, so the picture hook; fullscreen from 640x480; desktop fullscreen; 320x240 with a logical size of 160x120.
   It prints what the size, mode and flag calls give, and each `SIZE_CHANGED` and `RESIZED` event.
7. Both lane tests, the unit test, the docs.

## Edge cases
- Resize while a texture is the target; while a clear or picture is noted; twice before a poll; with no renderer yet.
- Leaving fullscreen, then a resize. `SDL_SetWindowSize` with 0 or a negative side.
- Odd widths: rows are no multiple of 64 bytes, so they are copied one by one. This is slower, not wrong.
- NULL pointers for the sizes. A display or mode index that does not exist gives -1; the error text stays empty, a deviation.
- Byte order: the sizes, `SDL_DisplayMode` and the event are written as little-endian fields.
- Memory: a 1920x1080 window needs 4.6 MB more of main memory (044 measured 33 MiB free at the worst moment, in RPCS3) and 9.2 MB more of the RSX's. A file of 32 MiB no longer
  loads beside it: 044's text in the docs is corrected.
- Deviations to list in the docs: the full picture after leaving fullscreen, no mouse motion, no window events at a creation, the limits, the empty error text.

## Lanes and checks
Each test ends with exit code 0 and its expected output.
- host, big-endian: `sdl_window_test`, `picture_test` and the other `sdl_*` tests.
- switch-host: `xlat_sdlwindow`, and all others unchanged. switch-ps3-emulator: `sdlwindow_frames`, whose expected file is the same file, and all others.
- ps3-emulator: all tests, unchanged. They compile the runtime, `sdl.c` included. `heap_budget` stays as it is: it prints its free memory, so more blocks would change its expected file.

**Faults to plant,** each of which must fail a test: width and height swapped in the hook; a stride of 5120 for every window; the picture hook used at 640x480;
the old view kept after a resize; the clip rect lost; the logical size not worked out again; a target's view kept; 640x480 fullscreen as 1920x1080; the old size back
after fullscreen; two events for two resizes; an event for the same size from `SDL_SetWindowSize`; `RESIZED` left out; the present size used for the mode; the current mode always 1920x1080; a fixed id; a wrong pitch; a wrong filter; a big-endian `w` in `SDL_DisplayMode`; the bars of the kept shape one pixel off.

**What no lane shows:** the RSX's stretch and filter. Headless RPCS3 draws nothing.

## Checks for the owner
In RPCS3 on the Mac, no extra hardware:
1. `sdlwindow`: in every part the thin frame touches all four edges of the screen. In the 640x480, 800x600 and 320x240 parts the circle is wider than high: that is right.
2. The same, built with `SDLRENDER_KEEP_SHAPE=1`: the circle is round in every part, with black bars at the sides where the window is 4:3.
3. In the 640x480 part the grid lines look even, not thick and thin in turn.
4. `sdlcolours`: nothing but the white square changes when it comes or goes. This checks whole frames, which `starfall` does not.
5. `starfall`: looks as before.

## Risks
1. The stretch and its look are only seen in check 1 to 3. If the linear filter looks bad, it is one line in `frame.c`.
2. `frame.c` is shared with Switch Breakout, and no lane sees what it draws. Check 4 does.
3. A game that asks for desktop fullscreen gets 1920x1080, which may be too slow. Its port can ask for 1280x720.

## The next ticket: pad buttons as keys
Both change `sdl.c`, so this comes after 048. Measured in the same way:
1. **Form:** `ports/<game>/keys.h`, rows of pad (0 to 7, or any), button and scancode. Sticks are already buttons 16 to 23. x86-64 and the PS3 include the same file.
2. **Events:** at each pump, before the joysticks, in the order of the scancodes, `SDL_KEYDOWN` or `UP` with scancode, key code, modifiers and window id. They need a window.
3. **No repeat:** a key held for 2 s gave one event, `repeat` 0.
4. **Calls:** `SDL_GetKeyboardState` is one fixed array of 512 bytes, new after each pump, also when the event type is disabled. `SDL_GetModState` follows Shift, Ctrl, Alt and Caps Lock. SDL2 has no `SDL_GetModFromState`.
5. **Focus:** the window has it from the start. Its end lets every key go, with events.
6. **Two controllers:** rows for any pad are added up, down with the first and up with the last. Rows for one pad give each player their own keys.
7. **Without a table** no key event is ever made and the array is all 0, as on a Switch without a keyboard. A game's controllers work as today, beside the table too.
8. **Starfall keeps its patch.** Its START is Space, Return or P by the game's state, which a fixed table cannot say, and SELECT quits. Its stick threshold is 12,000, the runtime's 16,384.
9. **A key held** over a resize or a fullscreen change stays down, with no event. The window's id and focus flags are 048's.
10. **Tests:** a program that prints its key events and state, with scripted pads, in both Switch lanes; a unit test on both CPUs.
11. **Faults to plant:** a repeat event, a release by the first of two pads, a key left down at the window's end, a wrong modifier bit.
