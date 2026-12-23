---
status: done
base_sha: bb63900
rounds: 1 of 3
---
# 039: SDL2 files and images

**Goal:** translated SDL2 programs read their files from `romfs:/` or memory, load BMP pictures and WAV sounds, and convert
pixel formats, with the same results on x86-64 and in RPCS3.

## What changed
- `recomp.py`: 31 more SDL functions (140 in all) and 2 more libnx ones (15 in all).
- `translator/runtime/sdl.c`: read streams over files and memory, BMP and WAV loading, and pixel-format conversion;
  `nx.c`: mounting `romfs:/`; `guest.h`: a host hook that gives a file's bytes.
- `apps/sdlrender`: `romfs.h` reads files from the folder `romfs` next to the PS3 program; the package carries that folder.
  `SDLRENDER_PROGRAM=sdlfiles` builds the new program.
- Tests: `tests/switch/sdlfiles`, whose pictures and sounds `assets.py` generates, with `xlat_sdlfiles` (switch-host) and
  `sdlfiles_frames` (RPCS3 headless), whose expected files are identical; the unit tests `sdl_files_test` (host and
  big-endian) and `romfs_test` (host).
- Docs: the rules, limits and deviations in `docs/translator.md`, and `docs/sdlrender.md`.

## Decisions
- D26: `romfs:/` is a folder next to the PS3 program; files are read whole, up to 64 MiB.
- The behaviour follows devkitPro's `libSDL2.a` 2.28.5, read by disassembly. It was not run for comparison.

## Deferred (backlog, "From 039")
- Saving files, a larger guest heap, the C `fopen` family, PNG, and the rarer BMP and WAV kinds.

## Lanes and results
- checks.sh printed ALL CHECKS PASSED for the implementer, for the reviewer, and once more on the final code: host 48 passed,
  big-endian 34, switch-host 9, RPCS3 headless 6 (the six SDL programs), 0 failed. The package builds.
- The reviewer's own Python reader agreed on 110,000 damaged or random BMP and WAV files. Of 700 mutations 624 were caught,
  74 survived and 2 did not compile; the review named eight rules without a test, and each of them now has one that fails
  when the rule is broken. The mutation run was not repeated.
- Not tested: the `romfs` folder of an installed package, the folder assumed without a usable `argv[0]`, real sound or picture
  output, and any real PS3.

## Owner's checks and results
- Optional, not run: install `sdlfiles.pkg`; the pictures show and one sound plays.

## Plan doc update
None: the online doc was brought up to date in this session, with this ticket and the changes that the summaries of 005, 013,
016 to 028 and 030 to 038 list.
