---
verdict: APPROVE
round: 1
---
# Code review

No blocker and no major. Two minors, four nits.

## Lanes run again
`PRIVATE_WORDS=<word list> bash .pipeline/040-starfall/checks.sh` in the lanes container, on a quiet machine: `ALL CHECKS PASSED`, 1,152 s.
- host: `bash tools/host-lane.sh` - 50 passed, 0 failed
- big-endian: `bash tools/big-endian-lane.sh` - 36 passed, 0 failed
- switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh` - 11 passed, 0 failed
- ps3-emulator: its two `xlat_*` tests - 2 passed, 0 failed
- switch-ps3-emulator: nine programs in three parts, `starfall_frames` among them - 9 passed, 0 failed
- package, privacy scan, scope and unchanged expected files - passed

This was the second run. I stopped the first one: my own jobs ran beside it, and `xlat_starfall_boss`'s `generate.sh` passed the lane's
120 s limit (see the last nit).

## What was attacked, with my own tools
- **`SDL_RenderCopy` and fills against the base commit.** Random calls on 14 textures and the screen: view scale, viewport, clip rect,
  targets, source and destination rects (negative, 1 pixel, up to millions of pixels), colour and alpha mods, blending. The target's
  pixels were hashed after each call on a texture target and every 50th call on the screen. The same on x86-64 (five seeds, 84,000
  calls) and big-endian (10,000 calls). A texture cannot be copied onto itself (it stops), so the row copy never overlaps.
- **`sin`, `sinf`, `cosf`** at 113,118 inputs against a 420-bit integer sine in Python. They include the doubles closest to a multiple
  of pi/2, found by going through all n up to 2^27, and both ends of the range. `sin`: at most 0.765 units, with 4 inputs under the 2^-60
  rule. `sinf`, `cosf`: at most 0.50000. x86-64 and big-endian give the same bits. NaN, infinity, -0 and `rand`: read in the code, and
  `libm_test` passes.
- **Decoder.** 196,608 words around the new classes, compared with the base's decoder and binutils: exactly 40 forms are new (8
  conversions, 32 shifts of SSHR `.2S`), and their text matches `objdump`'s.
- **New instructions.** 200,000 random operands for each conversion, with one of the 64 shifts each time: x86-64, big-endian and QEMU agree.
- **`_ctype_`.** For `sdlview`, the generated data gains one run of 128 bytes (the table's non-zero part); all other data is the same and
  only shifts. It is the only library data object that the game's own code uses. The rule is by section name, so it holds for any newlib program.
- **Port.** The vendored copy matches upstream at `f4f8f10` but for `src/soundtrack.c` and the files `UPSTREAM.md` lists as left out. No
  notes of the title tune in the repo or in git's history. The released ELF has no developer-tool functions. Input, pause, the
  start press and quitting read correctly in the code, and the scripts cover them.
- **The normal build, run for the first time.** `starfall.self` ran headless in RPCS3 for 200 s. This is **emulator time, not PS3 time**, on the
  title screen only (no pad) and **without sound** (RPCS3 has no audio port without the firmware, docs/rpcs3.md):
  ```
  sdlrender: error audio audioInit 80010002
  Failed to open audio device: 
  Audio initialization failed.
  Wave 1 begins!
  starfall: 600 frames, work mean 2228 us, largest 6893 us, 0 over 16.7 ms
  ```
  16 such lines came: means 2,031 to 3,765 us, largest frame 13,443 us, none over 16.7 ms. The lines work, and the game goes on
  without a sound device. Play, sound and real pads in this build are still the owner's check.
- **`make -j` race: old.** `make -j4 pkg` in a clean folder fails the same way (at the link) with the base commit's and this branch's
  `apps/sdlrender/Makefile`. See the nit.

## Plan conformance
- Acceptance criteria met / missed: met, except `simd3` in every FPCR rounding mode. The translator runs with FPCR = 0 only and rejects
  writes to it, so that part cannot be tested. The deviation is right; the plan was wrong. I did not recount the cost tables; the
  pixel and copy totals add up.
- Out-of-scope changes: `translator/runtime/runtime.c` (SSHR `.2S` beside `.4S`) and the faster renderer, both reported and justified.
- Owner's checks: an empty owner result keeps the ticket In review. It does not block the verdict.

## Findings
### [minor] Two mistakes in the new `SDL_RenderCopy` path would pass the SDL tests I tried
- Where: `translator/runtime/sdl.c:2950` (`plain`) and `:2958` (the row copy)
- Failing scenario: I put 14 mistakes into the new code. Two passed `sdl_view_test`, `sdl_wrappers_test`, `sdl_surface_test`,
  `sdl_files_test`, `xlat_sdlrender`, `xlat_sdlview` and `xlat_starfall`: leaving `cmod[2] == 255` out of `plain` (a blue-only
  colour mod is ignored), and copying the row above from the unclipped `d.x0` (wrong pixels in an enlarged copy whose left edge
  the clip rect or viewport cuts). The code is right today; a later edit could break it unseen. The comparison that covered this is not in the repo.
- Suggested fix: two small cases in `tests/host/sdl_view_test.c`: an unblended copy with only blue modded, and a 2x copy with its
  left column clipped away.

### [minor] The time lines can leave the sound out without saying so
- Where: `docs/starfall.md`, "The time lines"
- Failing scenario: where the sound device does not open (RPCS3 without the firmware, as above), the lines still print, but no sound
  callback runs. By the document's own counts, sound is most of the game's translated work. Someone who copies those lines gets
  a time that is too low.
- Suggested fix: one sentence there: the lines count only if the TTY shows no `audioInit` error.

### [nit] Two STARTs in one frame cancel out
- Where: `ports/starfall/starfall.patch`, `port_input_event`, `SDL_SCANCODE_P`
- Two pads that press START in the same frame pause and resume at once. Harmless in a one-ship game.

### [nit] Other library tables are still zeroed without a message
- Where: `translator/recomp.py`, `LIB_DROP` and `LIB_KEEP`
- Already in the report's known gaps. Backlog: report an error when the program's own code refers to a dropped section.

### [nit] `make -j pkg` fails in a clean folder (old)
- Where: `apps/sdlrender/Makefile`, `pkg: $(BUILD) $(OUTPUT).pkg`; the other apps have the same line
- The two prerequisites are built side by side, so the outer make links before the objects exist. Not this ticket's. Backlog.

### [nit] `generate.sh` can pass the lane's 120 s limit on a busy machine
- Where: `tests/switch-host/xlat_starfall_boss/generate.sh`
- Seen once, with my extra compilers on the same 5 processors; it passed on a quiet run.
