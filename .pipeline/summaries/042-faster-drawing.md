---
status: done
base_sha: 2fdbfb4
rounds: 1 of 3
---
# 042: Faster drawing

**Goal:** the RSX does the two dearest per-pixel jobs of a translated game's frame, turning R, G, B, A bytes into its own texels and scaling a
small picture to the screen, and the pictures stay the same. This takes in 029 (Frame upload without conversion).

## What changed
- **No conversion.** `apps/breakout/source/frame.c` copies the guest's rows as they are; the texture's remap word puts the colours
  in order. `rgba.c` is gone.
- **The RSX scales.** After a clear and one plain copy of a whole texture, 2 to 16 times larger, the software renderer in
  `translator/runtime/sdl.c` keeps the small picture and hands it to a new hook, `rt_sdl_host_picture`. Any other drawing first draws
  the picture as before. `apps/sdlrender` shows it as one quad, with two textures and two vertex buffers in turn.
- `apps/sdlrender/source/picture.{c,h}`, new: the RSX words, pitch and corners in plain C, tested on both CPUs.
- Tests: `picture_test` (host and big-endian), and the program `sdlcolours` with `xlat_sdlcolours` and `sdlcolours_frames`;
  `starfall_frames` fails unless every frame takes the hook. No existing expected output changed.
- Docs: `docs/translator.md`, `docs/sdlrender.md`, `docs/starfall.md`, `docs/breakout.md`, `docs/assessment.md`.

## Before and after
- Starfall, bytes sent to the RSX a frame: 3,686,400 before, 76,800 after.
- A full 1280x720 frame: 4.75 PPU instructions a pixel before, 1.4 after.
- Starfall in headless RPCS3, title screen, no sound, one run of 240 s each, emulator time: 8.8 ms of work a frame before, 1.8 ms after;
  frames over 16.7 ms: 5.4% before, 0.2% after.
- Estimate for a boss frame on a PS3 (low, middle, high): 5, 10, 19 ms before, 1, 2, 3 ms after. No PS3 was timed.

## Decisions
- Only a clear followed by one plain, whole-number copy goes to the RSX; every other frame is drawn as before.

## Deferred (backlog, "From 042")
- A test for the freed picture memory, automatic checks of the RSX code, and the lost count in 031's `cthreads` test.

## Lanes and results
- checks.sh ended ALL CHECKS PASSED on the final code: host 53 passed, switch-host 13, big-endian 38, ps3-emulator 3,
  switch-ps3-emulator 11, 0 failed. The run before it, on the same files, failed on one test: `xlat_cthreads_lse` lost a count. The mistake is
  in that test since 031; the same source also failed in 2 of 219 runs without 042.
- The implementer's 20 planted faults were all found. The reviewer planted 14 others: 12 were found, a new test case finds one
  more, and one is in the backlog.
- Not tested: anything on a screen, video modes other than 1280x720, and a real PS3.

## Owner's checks and results
Open at the merge, which the owner asked for on 2026-12-24.
1. `sdlcolours.pkg` in RPCS3: each square has the colour it is named after, and nothing jumps or changes when the small white square in
   the bottom left corner comes or goes: open.
2. `starfall.pkg` in RPCS3: the picture looks as before and is smooth: open.
3. `breakout.pkg` in RPCS3: the colours look as before: open.

## Plan doc update
The online doc gets the same changes as `docs/plan.md`: this ticket's row and "Where we are".
