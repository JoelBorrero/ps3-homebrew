---
status: ready-for-review
round: 1
---
# Implementation report

## Done (map to acceptance criteria)
- [x] The 14 functions are on `--sdl-list` (50 names) and documented in `docs/translator.md`, "SDL2 surfaces (036)".
- [x] `tests/switch/sdlsurface` calls all 14, asserts the offsets of both structs at compile time, prints the public
      fields of an ARGB8888 and an XRGB8888 surface and of their formats, and draws 120 frames.
- [x] `tests/switch-host/xlat_sdlsurface` and `tests/switch-ps3-emulator/sdlsurface_frames` print the same lines; the
      two expected files are byte-identical.
- [x] `apps/sdlrender` builds it with `SDLRENDER_PROGRAM=sdlsurface` (`HSDL00036`); the default is unchanged.
- [x] `tests/host/sdl_surface_test.c`: every case the plan lists. The expected values were worked out by hand from the
      plan's rules (the working is in the comments); the first complete run had no failing check.
- [x] `tests/big-endian/sdl_surface_test.c` includes it, with the same expected file.
- [x] Every existing expected output is unchanged, except one line of text in `sdl_wrappers_test.expected` (below).

Step 1 (ownership mark, handle table) was run alone first: `sdl_wrappers_test`, `sdl_view_test`, `xlat_sdlrender` and
`xlat_sdlview` passed with their expected files untouched.

Frame hashes (x86-64 and RPCS3):

```
frame 1 hash 526ca7117f4e82db
frame 2 hash b0d92eac3208a8cf
frame 30 hash bc16127d87b8be30
frame 60 hash 8e25c96185619c8c
frame 120 hash e22098ca43b871fe
```

## How it is built
- `libc.c`: `C_OWNED` (0x40) in `c_heap_cls`, set by `c_own` and cleared by any release. `c_block` gives 0 for a marked
  block, so the guest's `free` and `realloc` stop with their existing messages; the runtime uses `c_release_owned`.
- `sdl.c`, handles: an open-addressing hash table of entry indexes, at most half full. Entries and their addresses are
  never removed, so it needs no deletion. Destroyed entries form one first-in, first-out list per kind, linked by index;
  the oldest is reused once more than 1,024 are in it.
- `sdl.c`, surfaces: pixels exist only in guest memory and are handled as bytes. `SDL_CreateTexture` and
  `SDL_CreateTextureFromSurface` share `sdl_new_texture`. X textures have alpha forced to 255 at the one place where
  texels are sampled.

## Changes to `sdl_wrappers_test`
- `bad_format` used XRGB8888 (`0x16161804`), which is now supported. It uses `0x17101803` (24 bits). Same output line.
- "a texture made after a destroy never gets the destroyed handle" now reads "a texture made right after a destroy does
  not get the destroyed handle", in the `.c` and the `.expected`. The check itself is the same.

## Deviations from plan (and why)
- `tests/switch/sdlsurface/Makefile` has `-fno-tree-vectorize`. Without it GCC emitted 4 `ADD` (vector, `2S`) words for
  a rect scaled by 3, which the translator does not support, and new instructions are out of scope. 026 did the same.
- `apps/sdlrender/source/main.c` and `guest.c`: comments only, to name the third program.
- `sdl.c`'s stop for a texture buffer freed by the guest is gone: the guest's `free` now stops first.
- The "out of guest heap" message gives the size for every SDL allocation, not only for surfaces.
- No rule of the plan was found wrong or changed.

## Lanes run
One run of `PRIVATE_WORDS=<word list> bash .pipeline/036-sdl2-surfaces/checks.sh` in the lanes container ended with
`ALL CHECKS PASSED` (exit 0). `checks.sh` keeps no logs when it passes, so the lines below are what it requires:
- host: `bash tools/host-lane.sh` - every test passed, 0 failed.
- big-endian: `bash tools/big-endian-lane.sh` - passed, `sdl_surface_test` included.
- switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh` - every test passed, 0 failed.
- switch-ps3-emulator: `PS3_TESTS_DIR=tests/switch-ps3-emulator PS3_TIMEOUT=180 bash tools/ps3-emulator-lane.sh` with
  `sdlsurface_frames`, `sdlrender_frames` and `sdlview_frames` - 3 passed, 0 failed. `breakout_frames` and
  `nxhello_frames` are not in `checks.sh` and were not run.
- It also passed `regenerate.sh`, the program's library calls, the `sdlsurface` package build, and the personal-data and
  scope scans. This report was written after the run.

Also run: the unit test against 15 deliberate faults in a scratch copy of `sdl.c` (reuse after 1,023 or 1,025, no
zeroing, no ownership mark, key and X byte rules, both clipping moves, self-blit without a copy, and others). Every one
made it fail.

## Known gaps / doubts
- **Largest cost: the blit's inner loop.** Every pixel goes through the general path: the format's byte offsets, four
  mod multiplications and divisions by 255 even when all mods are 255, then the blend. On the owner's Mac, x86-64 in the
  container, one 1280x720 blit takes about 9.3 ms with `BLEND`, 5.2 ms with `NONE` and 1.1 ms when every pixel matches
  the key; a fill takes 0.2 ms. It was not measured in RPCS3 or on a PS3, where it will be slower. A game that composes
  a full screen from surfaces would feel it. Skipping the mods when they are 255, and a row copy for opaque blits, are
  the obvious next steps.
- Handles are cheap: making and freeing a 1x1 surface takes about 0.16 microseconds there. `SDL_CreateWindow`,
  `SDL_DestroyRenderer` and `SDL_Quit` still walk the whole table, now bounded by the live objects plus the resting ones.
- Resting surfaces hold up to 1,025 blocks of 128 bytes of guest heap (128 KiB); their pixels are released at once.
- From memory, not checked: SDL 2.28.5 may take XRGB8888 whenever `Rmask` alone is 0. The plan's rule (R, G and B all 0)
  is implemented, so such odd masks stop.
- `SDL_MapRGB` returns its value with the upper half of `x0` zero; the wrappers are not locked against each other when a
  program calls SDL from two threads (as in 034 and 035).
- The reuse of renderer handles is not tested on its own (windows, textures and surfaces are); all kinds share the code.
- `ADD` (vector, `2S`) is a candidate for the translator's vector list: a normal game scaling rects at `-O2` will hit it.
- The normal (not test) `sdlsurface` package was built, not run.

## Owner's checklist and results
none
