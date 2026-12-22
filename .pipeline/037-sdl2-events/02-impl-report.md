---
status: awaiting-owner
round: 1
---
# Implementation report

Nothing is committed.

## Done (map to acceptance criteria)
- [x] The 37 functions are on `--sdl-list` (87 names) and in `docs/translator.md`, "SDL2 events, controllers and timers
      (037)". They are implemented in `translator/runtime/sdl.c`, with prototypes and hooks in `guest.h`.
- [x] `tests/switch/sdlinput` calls all 37, prints every event it polls, asserts the offsets it relies on, and has
      `unsupported: 0`.
- [x] `tests/switch-host/xlat_sdlinput/input.h` is keyed only on the number of frames shown: buttons 0 to 15 down and up,
      both sticks slowly and in jumps, a second pad from frame 40 to 85 pulled out with B, ZL and a stick held, the quit
      after 120 frames.
- [x] `xlat_sdlinput` and `sdlinput_frames` print the same lines; the expected files are byte-identical. Hashes:

  | Frame | Hash |
  |---|---|
  | 1 | `7f0be351d1a69a45` |
  | 2 | `d955e6b36e60eac5` |
  | 30 | `d47062c250f03565` |
  | 60 | `023883d03f327dd5` |
  | 120 | `0a67de5d816c35c5` |
- [x] `apps/sdlrender` builds it with `SDLRENDER_PROGRAM=sdlinput` (`HSDL00037`); the default is unchanged. The normal
      build's `guest.o` leaves the pad, clock and running hooks to `main.o`.
- [x] `tests/host/sdl_input_test.c` and `tests/host/sdl_padmap_test.c`: expectations worked out by hand from the rules.
- [x] `tests/big-endian/sdl_input_test.c` includes the host source and has the same expected file.
- [x] No existing expected output changed.

**Changed cases in `sdl_wrappers_test`:** none. The file is untouched and passes.

**How the expected output of `xlat_sdlinput` was made.** The file is the program's own x86-64 output; its hashes cannot be
worked out by hand. Its 205 joystick, controller, user and quit lines of the main loop were compared with a separate
model of the plan's rules (a scratch script, not in the repo) and are the same. That comparison, with a count of the buttons
seen, found a mistake in the test program: it waited for an event at frame 25, the end mark the wait left hid frame 26,
and so button 12 was never seen. The waits are now at frames 50 and 100.

## Deviations from plan (and why)
- `SDL_PushEvent` also stops for a type above `0xFFFF`: SDL would queue such an event and never give it back.
- `SDL_QuitSubSystem` stops for the audio, haptic and sensor flags too, by the plan's "accepted flags" rule.
  `SDL_WasInit` takes any flag.
- `checks.sh`, one correction: its last check of step 5 took the first `main.o` that `find` met under the app's `build`,
  which was the Switch program's own ARM64 object (`build/gen/src/build/main.o`), so it reported that `main.o` does not
  define `rt_sdl_host_pad`. It now names `build/guest.o` and `build/main.o`. What it tests in them is unchanged.

Decided where the plan was silent, from the library:
- A joystick event is stamped before its controller event, though it is queued after it.
- `SDL_EventState(type, 0)` on a type already disabled does not flush. Only the type's low 16 bits pick the state.
- SDL's `SDL_JoystickOpen` also reads the clock once; the wrapper does not. Only the virtual clock could show it.

SDL behaviour that differs by the plan itself (no window events, an unplugged pad reads as released, stops in place of
errors) is listed in `docs/translator.md`, "Deviations from SDL".

## Lanes run
All in the lanes container, one at a time, by `PRIVATE_WORDS=<word list> bash .pipeline/037-sdl2-events/checks.sh`. The
first full run failed on one check only, the `main.o` one corrected above; the second ended with `ALL CHECKS PASSED`.
Both runs gave these lane results:
- host: `bash tools/host-lane.sh` - 44 passed, 0 failed
- big-endian: `bash tools/big-endian-lane.sh` - 31 passed, 0 failed
- switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh` - 7 passed, 0 failed
- switch-ps3-emulator (headless RPCS3): `PS3_TESTS_DIR=tests/switch-ps3-emulator PS3_TIMEOUT=180 bash
  tools/ps3-emulator-lane.sh` with `sdlinput_frames`, `sdlsurface_frames`, `sdlrender_frames` and `sdlview_frames` - 4
  passed, 0 failed
- by hand, not part of the checks: `sdl_input_test` built with `-fsanitize=address,undefined` - no failure or report

## Known gaps / doubts
- The real pad, clock and delay hooks were only compiled and linked: the PS3 test build uses the script and the virtual
  clock, and headless RPCS3 has no pad. The pad conversion is tested on the host. The normal package was built, never run.
- Not compared with a real Switch, or with SDL2 running anywhere: the rules come from reading the library's code.
- A PS3 pad with nothing new to report before its first data reads as at rest.

## Owner's checklist and results
1. Optional: install `sdlinput.pkg` and press buttons. A pad cannot be tested in headless RPCS3, so the real pad hook is
   only compiled and its conversion tested on the host.
   Result:
   Log or screenshot:
