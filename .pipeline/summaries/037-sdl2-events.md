---
status: done
base_sha: 6ca3ca4
rounds: 1 of 3
---
# 037: SDL2 events, controllers and timers

**Goal:** translated SDL2 programs poll events, read controllers, tell the time and wait, with the same results on x86-64
and in RPCS3.

## What changed
- `recomp.py --sdl-list`: 37 more functions, 87 in all.
- `translator/runtime/sdl.c`: a count for each subsystem, the event queue with SDL's poll sentinel, both waits, 8
  joysticks and controllers with the Switch driver's rules, ticks, the performance counter and `SDL_Delay`.
- Host hooks for pads and the clock (`guest.h`); without them there are no pads and the clock is a virtual one.
- `apps/sdlrender`: real PS3 pads (`padmap.h`), the time base and `sysUsleep` in the normal build; it builds the new
  program with `SDLRENDER_PROGRAM=sdlinput`.
- Tests: `tests/switch/sdlinput` with `xlat_sdlinput` (switch-host) and `sdlinput_frames` (RPCS3 headless), whose
  expected files are identical; the unit tests `sdl_input_test` (host and big-endian) and `sdl_padmap_test` (host).
- Docs: the rules, limits and deviations in `docs/translator.md`, and `docs/sdlrender.md`.

## Decisions
- The behaviour follows devkitPro's `libSDL2.a` 2.28.5, read by disassembly. SDL's controller button A
  is the Switch's B, so Cross on the PS3.
- An unplugged pad reads as released, so releases arrive; SDL keeps the last state.
- `SDL_QuitSubSystem` ignores `AUDIO`, `HAPTIC` and `SENSOR`; an init with them stops. (Changed after the review.)
- `SDL_Delay` on the PS3 sleeps in pieces of 100 ms, with the system callback between them. (Changed after the review.)

## Deferred (backlog, "From 037")
- Window events, `SDL_AddTimer`, rumble, controller mappings, and a run with a real pad.

## Lanes and results
- checks.sh printed ALL CHECKS PASSED for the implementer, for the reviewer, and once more after the review's fixes. Its
  lanes, as the first two reported them: host 44 passed, big-endian 31, switch-host 7, RPCS3 headless 4 (the four SDL
  programs), 0 failed. The implementer's first run failed on a mistake in checks.sh itself, corrected.
- The reviewer also passed `breakout_frames`, `nxhello_frames` and `xlat_cthreads` in RPCS3 headless, before the fixes.
- A model written by the reviewer from the plan gives the same 213 main-loop event lines. Of 32 mutations of `sdl.c`, two
  showed test gaps; both now fail the unit test.
- 034's to 036's frame hashes are unchanged.
- Not tested: the real pad, clock and delay hooks are only compiled and linked, and the normal package was never run. No
  comparison with SDL2 running on a Switch.

## Owner's checks and results
- Optional, not run: install `sdlinput.pkg` and press buttons.

## Plan doc update
The Claude Docs connector has not been reachable from this session, so the doc was not updated. Make these changes there
(the same ones are in `docs/plan.md`):
- 32 tickets. Status board: a 037 row, Done.
- "Where we are": 037's sentence. "Done": 037 closed after one round. "In progress": nothing.
- "Next": the rest of SDL2 (audio, files, a first SDL2 game).

The changes listed in earlier summaries (005, 013, 016 to 019, 020 to 036) are also still to make.
