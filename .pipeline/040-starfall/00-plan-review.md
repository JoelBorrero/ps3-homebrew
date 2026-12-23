---
ticket: 040
verdict: PLAN_CHANGES
round: 1
---
# Plan review: 040 Starfall

Checked against the repo at the draft-plan commit, upstream at `f4f8f10`, and the probe. One experiment: the probe's
translated game, built for the host with stubs for the six missing wrappers (host `libm` for `sin`, `sinf`, `cosf`), ran
900 frames of the title screen. Every SDL call it made up to there was accepted. A second build with
`STARFALL_DEV_TOOLS` translated too: 70 unsupported words, all in the plan's five forms, and no further library calls.

## Findings

### B1 (blocker): the whole game is drawn 160 pixels left of centre
Plan: "`ports/starfall/starfall.patch`: 1280x720 window"; upstream `src/game_render.c:350-351`;
`translator/runtime/sdl.c` `rt_sdl_SDL_RenderSetViewport` and `rt_sdl_SDL_RenderSetLogicalSize`.

A 160x120 logical size on 1280x720 gives scale 6 and a viewport at x = 160. Upstream then calls
`SDL_RenderSetViewport({shake_x, shake_y, 160, 120})` every frame, which replaces the viewport with `shake * 6`, so the
letterbox offset is lost. The runtime copies SDL 2.28 here. Upstream never sees it, because 640x480 has no bars.
Observed: frames 1 to 900 light only x 0..959 (never past 959); in frame 300 the text is centred on x = 480 and the
right 320 pixels are black. The probe's patch changes only the window size. The frame hashes would record this as
correct.

Change: the port patch must deal with it. 160/6 is not a whole number, so no logical viewport restores the offset.
Suggested: draw each frame into a 160x120 `TARGET` texture (the shake viewport works inside it) and
`SDL_RenderCopy` it to `{160, 0, 960, 720}`. All of those calls are already supported, and it also cuts fill work.
Add an acceptance criterion with its check: in every hashed frame, columns 0..159 and 1120..1279 are black, including a
frame taken during screen shake (shake offsets are negative too). Do not change the runtime's viewport rule.

### M1 (major): the controller rules depend on events the runtime never sends
Plan, "Controls": "opens the first controller added; when that one is removed it closes it, clears the table, pauses a
game in play, and takes the next one added or one already plugged in."

`docs/translator.md`, "SDL2 events, controllers and timers (037)": there are always 8 joysticks, plugged in or not,
always attached; starting `GAMECONTROLLER` queues 8 `CONTROLLERDEVICEADDED` events (`sdl.c` `sdl_start`); no removal or
hot-plug events are ever made (SDL's Switch driver makes none either). So:
- "the first added" is always index 0. A player whose pad is on another PS3 port gets a dead game, with no way out but
  the XMB.
- The remove path, the pause on unplug and "takes the next one" are dead code that no test can reach.
- The edge cases "a pad pulled out while fire is held" and "two pads plugged in" cannot behave as written. An unplugged
  pad just reads as released.

Change: open all 8 controllers at their added events, OR their held state, and accept button-down from any of them.
Drop the removal and pause-on-unplug text, or say that unplugging only releases the buttons (a pause would need a new
runtime feature, which is a non-goal). Script a second pad index in `xlat_starfall` to prove it.

### M2 (major): the boss test has no way to reach the boss
Plan: "`xlat_starfall_boss` (host only) builds the game with its developer tools on and runs the boss wave."

The developer actions come only from keys: the grave key event opens the panel (`main.c` `process_input_events`), and
keys `5` and `B` are read from the keyboard table (`src/dev_tools.c` `dev_tools_handle_legacy_shortcuts`). The port's
table and event conversion, as specified, produce only arrows, SPACE, RETURN and P. The script drives only pads, so with
developer tools on nothing changes, and reaching wave 5 by playing does not fit a scripted test.

Change: say how the script gets there, for example a mapping compiled only under `STARFALL_DEV_TOOLS` in
`port_input.c` (a spare button gives key `5`, held for one frame only, since the action repeats while held), and which
button gives invulnerability if the three phases need it. State that the release patch build contains none of it. Note
that the probe's `w/src` has no `dev_tools.c`, so its Makefile and the port's source list need it for this build.

### m1 (minor): the `sin` accuracy criterion has no defined check, and NaN bits are not fixed
Plan, the `sin`, `sinf`, `cosf` criterion and "Expected values".
- A byte-compared expected file cannot express "within 1 ulp": it either records the code's own output (which the plan
  forbids) or fails for a correct 1-ulp result. Say that `libm_test.c` holds reference inputs and outputs as bit
  patterns made with Python `decimal` (with enough extra precision to measure ulps), computes the error itself, prints
  the worst case, and prints a hash of the raw outputs for cross-lane identity. Include inputs near multiples of pi/2 and
  near 2^20 * pi/2, and an out-of-range child that exits with the message.
- "NaN gives NaN, an infinity gives a NaN": name the bits. `x - x` for an infinity gives `0xfff8...` on x86-64 and
  `0x7ff8...` on PowerPC, which breaks "every lane gives the same bits". Use the guest's: a NaN input quieted, the
  AArch64 default NaN for an infinity.
- If the coefficients or reduction are copied from fdlibm, it is not "own code" and needs a `docs/third-party.md` row.

### m2 (minor): a `translator/runtime/math.h` would shadow the C library's header
Plan, "Files in scope": "a new `translator/runtime/math.h` or `libc.c`". `apps/sdlrender/Makefile` puts
`translator/runtime` on `-I` and compiles `engine/src/mat4.c`, which does `#include <math.h>`. A file of that name is
found first and the PS3 build breaks. Name it `rt_math.h`, or keep it in `libc.c`.

### m3 (minor): the shared PS3 program cannot take a seventh program as it stands
Plan: "`apps/starfall` builds ... by including `apps/sdlrender/Makefile`" and "the same scripted game".
`apps/sdlrender/Makefile` lists `tests/switch/$(PROGRAM)/Makefile` and `.../source/*` as prerequisites, which do not
exist for Starfall (make stops with "No rule to make target"; a changed patch would also not regenerate).
`apps/sdlrender/source/main.c` hard-codes `xlat_sdlinput/input.h`'s pad script and quit frame, and
`xlat_sdlrender/frames.h`'s checkpoints (1, 2, 30, 60, 120). Say where Starfall's script and checkpoints live (one
header, included by both `xlat_starfall` and `main.c`), how `main.c` picks it, and that the prerequisites become
`third_party/starfall`, the patch and the port's Makefile. These edits touch a file six programs share.

### m4 (minor): the cost estimate leaves out what probably dominates
Plan, `docs/starfall.md` criterion. `--count` sees guest instructions and helper and wrapper calls. The software
renderer is host C behind the wrappers: every frame `SDL_RenderClear` writes 921,600 pixels one at a time (`sdl.c`
`sdl_fill`/`sdl_put`), plus 960x720 blends during a flash, then the conversion and upload. 027's method adds only the
conversion and upload. An estimate without the renderer can look far inside 16.7 ms when it is not. Require the estimate
to include pixels written per frame (title, play, boss with flash) and a stated cost per pixel.
Related: upstream moves things a fixed amount per frame but spawns and expires them by milliseconds, so below 60 frames
a second the game is both slower and harder. Say so in the doc.

### m5 (minor): the TTY time line is underdefined and shared
"Without the wait for the display": the game also sleeps in `SDL_Delay`, which must be excluded too, and the wait is
inside `video_flip` in the shared `main.c` hook. Define it (for example, time between presents minus time inside
`video_flip`'s wait and `rt_sdl_host_delay`), and say whether the other six programs print it ("build as before").

### Nits
- n1: the Mountain King and Funeral March note tables stay in the repo. Record their stated sources (Mutopia 1888; the
  1840 first edition) in the `docs/third-party.md` row, not only "MIT".
- n2: "`ps3-emulator` ... for the tests that use the translator's runtime" runs part of a lane named in `lanes:`. Say
  which tests, or run the lane.
- n3: the boss run may be thousands of frames. The host lane's run limit is 10 s by default (`tools/host-lane.sh`); 900
  title frames took 1.7 s here under x86-64 emulation. Cap the boss script's frames so the documented command passes.
- n4: the audio callback's boss-warning phase grows while the game is paused during the warning; after roughly 18
  minutes it would pass the `sin` limit and stop. Very unlikely; mention it with the limit.

## Checked and fine
- Renderer flags `ACCELERATED`; `AUDIO_F32SYS` (0x8120), mono, 512 samples, `allowed_changes` 0; blend modes `NONE` and
  `BLEND`; `SDL_QUIT`. The title ran with these.
- Timing: the flip wait is inside `SDL_RenderPresent`, so `frame_time` includes it and the game's `SDL_Delay` does not
  normally add a second wait.
- `toggle_pause` ignores START during the death pause.
- Laser, effect and music phases are reset per sound or note, so they stay well inside the `sin` range.
- Upstream has no email addresses. The name in `LICENSE` has to stay (MIT), as with `switch-breakout`.
