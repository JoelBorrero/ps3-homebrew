---
status: awaiting-owner
round: 1
---
# Implementation report

## Done (map to acceptance criteria)
- [x] The 31 SDL and 2 libnx functions are on their lists (140 and 15 names), named in `docs/translator.md`, and follow the
      plan's rules. The code is in `translator/runtime/sdl.c` and `nx.c`; the file hook is in `guest.h`.
- [x] `tests/switch/sdlfiles` calls all 33, with pictures of 1, 4, 8, 24 and 32 bits, 3 sounds, a text file, and missing
      and damaged files. `checks.sh` compared its library calls with the lists.
- [x] `assets.py` makes its 14 files, the same bytes in two runs. No `.bmp` or `.wav` file is in the repo.
- [x] `xlat_sdlfiles` and `sdlfiles_frames` print the same lines; the two expected files are byte-identical. RPCS3 reads the
      files from disk through `romfs.h`.
- [x] `apps/sdlrender` builds `sdlfiles` (`HSDL00039`); the package folder `USRDIR/romfs/` is equal to what `assets.py` gives.
- [x] `tests/host/sdl_files_test.c`: 296 checks, covering each group in the plan. It passes in the big-endian lane with the same
      expected file. The 5,000 loads and frees are 2,200, then 2,800 more in which neither the heap nor the handles grow.
- [x] `tests/host/romfs_test.c`: 16 checks on real files in a temporary folder.
- [x] Every existing expected output is unchanged.

The unit tests' expected values were worked out by hand from the rules. The frame, pixel and audio hashes come from the x86-64
run, and RPCS3 gave the same. A separate reader in Python gave the same hashes for the 5 pictures and the 3 sounds.

## Deviations from plan (and why)
None from a stated rule. Where the plan is silent, these choices were made:
- The rows of a BMP are checked against the file before the surface is made. A short file that claims a huge size gives NULL,
  not a heap stop.
- A conversion stops if an `INDEX8` source has a colour key at or above `ncolors` (possible if the program lowers `ncolors`).
- `SDL_ConvertSurfaceFormat` to format 0 stops, as for any format that is not supported.
- A file seek whose result does not fit 63 bits gives -1.
- All the bytes the `fmt ` chunk claims must be in the file, else NULL.
- The normal PS3 build prints the files' folder when the first file is asked for, not at the start, so the programs without
  files print nothing new.
- The Makefile makes files, the root header and `romfs/` only for a program that has an `assets.py`.

Two refactors in `sdl.c` that the new formats needed: `sdl_format_of_masks` was taken out of `SDL_CreateRGBSurface` for the BMP
masks, and `SDL_CreateTextureFromSurface` now builds 036's four formats with the same row reader as the new ones. 036's tests pass.

## Lanes run
From one full run of `PRIVATE_WORDS=<word list> bash .pipeline/039-sdl2-files/checks.sh` in the lanes container. It ended with
`ALL CHECKS PASSED`, exit 0. `checks.sh` was not changed.
- host: `bash tools/host-lane.sh` - 48 passed, 0 failed (536 s)
- big-endian: `bash tools/big-endian-lane.sh` - 34 passed, 0 failed (571 s)
- switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh` - 9 passed, 0 failed (189 s)
- switch-ps3-emulator: `PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh <3 tests>`, twice, for the six SDL
  programs - 3 passed, 0 failed (623 s) and 3 passed, 0 failed (607 s). The lane's other tests were not run.
- the package: `make pkg SDLRENDER_PROGRAM=sdlfiles` - exit 0 (168 s)

The local command that followed this run was stopped by mistake soon after the start. The container was not touched and ran
to its end; the results were read from its own output.

Outside `checks.sh`, before it: both new host tests under GCC's address and undefined-behaviour checkers gave no error.

## Known gaps / doubts
- Not tested: a real PS3; the installed package's own `romfs` folder, and the folder assumed without a usable `argv[0]`; the
  sound and the picture on a real output. Frame 30 was looked at once as an image, before the colours of one picture changed.
- The memory checker ran with leak detection off. Guest memory is one host block, so it cannot see an overrun from one
  guest block into the next.
- SDL's own behaviour was not run for comparison: the rules are the plan's, read from the library's machine code.
- A loaded file is held in host memory until its stream is closed. On the PS3 no test opens a file near the 64 MiB limit.
- `sdl.c` grew by over 1,000 lines in this ticket. Files and images could move to a file of their own later.
- Some new lines are a little over 120 columns, as some older ones are.

## Owner's checklist and results
1. Optional: install `sdlfiles.pkg` in RPCS3 or on a PS3. The pictures show and one sound plays: the package's own `romfs`
   folder was found (the TTY names the folder used). Agents can only test the folder next to a `.self`.
   Result:
   Log or screenshot:
