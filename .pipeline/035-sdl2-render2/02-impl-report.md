---
status: ready-for-review
round: 1
---
# Implementation report

## Done (map to acceptance criteria)
- [x] The 15 functions are on `--sdl-list` (36 names) and documented in `docs/translator.md`, "SDL2 render part 2
      (035)". `sdl.c` was first refactored around a target and a view, with `sdlrender`'s hashes unchanged, and the
      functions were added after that.
- [x] `tests/switch/sdlview` calls all 15 and draws 120 frames with everything the plan lists. Its `*_dirty` functions
      pass 64-bit values on as `int`s. The disassembly shows them as bare tail calls, so the unclean upper halves do
      reach the wrappers. (A first version used 64-bit sums, which GCC narrowed to clean 32-bit adds; it was replaced.)
- [x] `xlat_sdlview` and `sdlview_frames` print the same hashes; the two expected files are byte-identical.
- [x] `apps/sdlrender` builds either program with `SDLRENDER_PROGRAM` (default `sdlrender`; any other name stops the
      build). `sdlview` is "SDL2 view test", `HSDL00035`. The Makefile's note says to run `make clean` when switching.
- [x] `tests/host/sdl_view_test.c` checks every item in the plan's list. The expected pictures are drawn in characters
      in the source, with the working in comments, and were worked out from the rules before the code was run.
- [x] `tests/big-endian/sdl_view_test.c` includes the host source and has the same expected file.
- [x] Existing expected outputs are unchanged, apart from the one line listed below.

Frame hashes (`xlat_sdlview` and `sdlview_frames`):
```
frame 1 hash c7d22aca4f025e5a
frame 2 hash 6001af8dce68a995
frame 30 hash 423d43d089395eff
frame 60 hash 587824d3baee6b70
frame 120 hash 833d57e5425beca3
frames 120
```

Change in `sdl_wrappers_test` (`.c` and `.expected`), one case: "CreateTexture with SDL_TEXTUREACCESS_TARGET stops" is
now supported, so it became "CreateTexture with an unknown access (3) stops".

## Deviations from plan (and why)
No rule was changed. These are readings of points the rules leave open:
1. `DrawRect(NULL)`: "measured in the program's units, rounded down" does not say in which precision. The viewport's
   size is divided by the scale in `float`, from knowledge of SDL's source (the library was not disassembled for this).
   In double, a 1920x1080 logical size gives 1919.99994, so 1919 units, and the right column is lost.
2. A viewport field or edge beyond +/-2^30 stops, like a rect's edge. The rule gives no limit.
3. A clip rect never stops for its size. Its ends are held at +/-2^31 pixels, which cannot change the picture, so a clip
   of `INT_MAX` by `INT_MAX` works.
4. A `RenderCopyEx` centre beyond +/-2^30 pixels stops. The rule gives no limit.
5. `SetLogicalSize` with one negative side and one side of 0 stops: the negative side is checked first.
6. `DrawLines` follows its rule literally: a closed polyline whose closing point is given twice (A, B, A, A) draws A
   twice.
7. `LockTexture`'s stop message for a texture that is not streaming now says so, instead of "a static texture".

## Lanes run
All in the lanes container. `PRIVATE_WORDS=<word list> bash .pipeline/035-sdl2-render2/checks.sh` was run once: "ALL
CHECKS PASSED", in 9 min 33 s. It deletes its logs when it passes; the counts below are the ones it requires.
- host: `bash tools/host-lane.sh` - 41 passed, 0 failed (in `checks.sh`)
- big-endian: `bash tools/big-endian-lane.sh` - all 29 tests, no failure (in `checks.sh`)
- switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh` - 5 passed, 0 failed (in `checks.sh`)
- switch-ps3-emulator: `PS3_TESTS_DIR=tests/switch-ps3-emulator PS3_TIMEOUT=180 bash tools/ps3-emulator-lane.sh` with
  `sdlview_frames`, `sdlrender_frames` and `breakout_frames` - 3 passed, 0 failed (in `checks.sh`). `sdlview_frames` was
  also run alone before that: passed at the first try, 1 min 47 s with its build. RPCS3's own time was not measured.

Extra checks, not in a lane:
- `sdl_view_test` under GCC's address and undefined-behaviour sanitizers: clean.
- Nine deliberate faults put one at a time in a scratch copy of `sdl.c` (line ties, edge ownership, the closing point,
  the scale ratio, re-entering a target, float division, a clip of 0, the sine's sign, argument masking): the unit test
  caught each.
- The runtime's sine and cosine against glibc's from -720 to 720 degrees in steps of 0.001: largest difference 2.2e-14.
- Frames 60 and 120 of `sdlview`, written as images from the host build, look as intended.

## Known gaps / doubts
- `SDL_UpdateTexture` of a target texture is documented as working (it is 034's code, unchanged) but has no test.
- The normal (not test) build of `sdlview` is only built as a package, not run.
- A pixel centre exactly on a turned rect's edge, at angles that are not multiples of 90 degrees, depends on the last
  bit of the double arithmetic. The result is the same on every lane, but it may differ from real SDL's.

## Owner's checklist and results
none
