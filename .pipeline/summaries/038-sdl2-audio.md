---
status: done
base_sha: 857005d
rounds: 1 of 3
---
# 038: SDL2 audio

**Goal:** translated SDL2 programs play sound from a callback or from `SDL_QueueAudio`, with the same samples on x86-64 and in
RPCS3, and through a real audio port on the PS3.

## What changed
- `recomp.py --sdl-list`: 22 more functions, 109 in all.
- `translator/runtime/sdl.c`: one playback device in all ten formats, mono or stereo, any rate from 4,000 to 192,000 Hz; the
  callback as a nested run of guest code; the queue; pause, lock and status; mixing; conversion to 48,000 Hz stereo in integers.
- `SDL_INIT_AUDIO`, `HAPTIC` and `SENSOR` are accepted with real counts, so `SDL_INIT_EVERYTHING` works.
- Four host hooks for sound (`guest.h`); without them a simulated device keeps the clock's speed.
- `apps/sdlrender`: a real port (`audioport.c`, `audioblocks.h`) in the normal build; it builds the new program with
  `SDLRENDER_PROGRAM=sdlaudio`.
- Tests: `tests/switch/sdlaudio` with `xlat_sdlaudio` (switch-host) and `sdlaudio_frames` (RPCS3 headless), whose expected
  files are identical; the unit tests `sdl_audio_test` and `sdl_audioblocks_test` (host and big-endian).
- Docs: the rules, limits and deviations in `docs/translator.md`, and `docs/sdlrender.md`.

## Decisions
- D25: the callback runs on the program's own thread, inside common SDL calls. Its costs are in the decision log.
- The behaviour follows devkitPro's `libSDL2.a` 2.28.5, read by disassembly. Rate conversion is this project's own.
- A close feeds silence until the host has played what it holds, and gives up after 1 s if the host's device has stopped.
  (The limit was added after the review.)

## Deferred (backlog, "From 038")
- A second thread for the port, the time services add to `SDL_Delay`, WAV files, audio streams and `SDL_mixer`.

## Lanes and results
- checks.sh printed ALL CHECKS PASSED for the implementer, for the reviewer, and once more after the review's fixes: host 46
  passed, big-endian 33, switch-host 8, RPCS3 headless 5 (the five SDL programs), 0 failed. For the last run its lanes were
  started side by side, in a container limited to 5 processors; its assertions did not change.
- A model written by the reviewer from the plan gives the same three sample hashes and callback counts. Of 23 mutations two
  showed test gaps; both now fail the unit test.
- 034's to 037's frame hashes are unchanged.
- Not tested: sound on a real port, in RPCS3 with the firmware or on a PS3.

## Owner's checks and results
- Optional, not run: install `sdlaudio.pkg` and listen.

## Plan doc update
The Claude Docs connector works in this session but refuses access to the doc, so it was not updated. Make these changes there
(the same ones are in `docs/plan.md`):
- 33 tickets. Status board: a 038 row, Done. Decision log: D25.
- "Where we are": 038's sentence. "Done": 038 closed after one round. "In progress": nothing.
- "Next": files and images, then a first SDL2 game.

The changes listed in earlier summaries (005, 013, 016 to 019, 020 to 037) are also still to make.
