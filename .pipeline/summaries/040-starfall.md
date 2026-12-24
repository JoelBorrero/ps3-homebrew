---
status: done
base_sha: 5303228
rounds: 1 of 3
---
# 040: Starfall, a first SDL2 game

**Goal:** an open-source SDL2 game not written for this project runs translated on the PS3, with a controller and sound, and
installs as a package.

## What changed
- `third_party/starfall/`: Starfall (MIT) at `f4f8f10`; only `src/soundtrack.c` differs, without the CC BY-SA title tune.
  `ports/starfall/`: the port patch (controllers, button names, high score in memory, the picture's placing).
- `recomp.py`: scalar conversions between integers and floating point, SSHR on two and four lanes,
  `SDL_GetRenderDrawBlendMode`, `SDL_memset`, and newlib's `rand`, `sin`, `sinf` and `cosf`; it keeps newlib's `_ctype_` table.
- `translator/runtime/`: `rt_math.h` with the new functions; faster unblended fills and copies in `sdl.c`.
- `apps/starfall`: the PS3 program and package (`HSTF00040`), with a time line on the TTY every 600 frames.
- Tests: `simd3` and `libm_test` (host and big-endian), `xlat_starfall` and `xlat_starfall_boss` (switch-host), and
  `starfall_frames` (RPCS3 headless), whose expected file is `xlat_starfall`'s.
- Docs: `docs/starfall.md` (controls, build, checks, cost), `docs/translator.md`, `docs/sdlrender.md`.

## Decisions
- D27: Starfall, without its title tune, and with a high score that lasts until the program quits.
- The game draws into a 160x120 texture that the port scales 6 times: SDL's logical size loses its side bars during the shake.

## Deferred (backlog, "From 040")
- Speed work if the time lines ask for it, saving the high score, a message for zeroed library tables, `make -j pkg`.

## Lanes and results
- checks.sh printed ALL CHECKS PASSED for the implementer, for the reviewer (second run; the first was stopped because their
  own parallel jobs slowed it past a time limit), and once more on the final code: host 50 passed, big-endian 36,
  switch-host 11, RPCS3 headless 11 (nine SDL and Switch programs, two translator tests), 0 failed. The package builds.
- The reviewer compared 94,000 random draws with the code before the ticket and 200,000 operands per conversion with QEMU: no
  difference. Two planted mistakes in the copy code passed the tests; `sdl_view_test` now catches both.
- The normal build ran 200 s in headless RPCS3 on its title screen, without sound: frame work 2.0 to 3.8 ms on average, 13.4 at
  most. That is emulator time and says nothing about a PS3.
- **Estimate** for a boss frame on a PS3: 5, 10 or 19 ms (low, middle, high), against 16.7 ms.
- Not tested: sound by ear, real controllers, play in the normal build, and any real PS3.
- Not met as written: the plan asked for the conversions in every rounding mode; only round to nearest is supported and tested.

## Owner's checks and results
- 2026-12-23, in RPCS3 on the owner's Mac, with a keyboard: installed and played, with sound, over several games; "works perfectly".
  The log has 11 time lines (6,600 frames): work 11.7 ms on average, 394 frames (6%) over 16.7 ms, 4 gaps in the sound, no error from
  the game. The session stayed in wave 1, so the boss was not reached.
- Not run: a real controller, a real PS3. The check was: install `starfall.pkg`; the title shows moving stars and plays music, START starts, the ship moves, Cross
  fires, enemies explode with sound, START pauses. Copy the TTY's time lines.

## Plan doc update
The online doc gets this ticket's row, D27 and the "Where we are" changes right after the merge.
