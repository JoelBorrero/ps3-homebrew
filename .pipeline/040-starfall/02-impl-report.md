---
status: awaiting-owner
round: 1
---
# Implementation report

## Done (map to acceptance criteria)
- [x] Vendored game: `third_party/starfall/` (upstream's `LICENSE`, `main.c`, `src/`, `include/`) and `UPSTREAM.md`. Only
      `src/soundtrack.c` differs from upstream: no Blue Danube note tables, and the title plays the Mountain King voices. Row in
      `docs/third-party.md`.
- [x] Port patch: `ports/starfall/starfall.patch`, with a Makefile and a README. New `port_input.{c,h}`; changes in `main.c`,
      `src/game_render.c` and `src/highscore.c`.
- [x] `recomp.py` gives `unsupported: 0`. New forms: scalar SCVTF, UCVTF, FCVTZS, FCVTZU (S and D) and SSHR `.2S`/`.4S`. The
      neighbours (half precision, other lane sizes, vector conversions) stay unsupported, and `checks.sh` tests that.
- [x] `simd3` matches QEMU on x86-64 and big-endian. Rounding modes: only the default one, see Deviations.
- [x] `rand` gives newlib's sequence; constant and start value confirmed in the library's disassembly.
- [x] `sin`, `sinf`, `cosf` in the new `translator/runtime/rt_math.h`. Largest errors measured: `sin` 0.784 ulp, `sinf` and
      `cosf` 0.50001 ulp. The method is in `docs/translator.md`.
- [x] `libm_test`: the same output, the hash of the raw bits included, on x86-64 and big-endian.
- [x] `xlat_starfall` and `starfall_frames`: 780 frames, 11 hashed, the same expected file byte for byte.
- [x] `xlat_starfall_boss`: 2,891 frames, 14 hashed; three phases, death, GAME OVER with a new high score, title, SELECT.
      About 4 s alone, against the lane's 10 s.
- [x] `apps/starfall` builds `starfall.self` and `starfall.pkg` (APPID `HSTF00040`).
- [x] The normal build prints a time line every 600 frames. It is built, but no lane runs it: see Known gaps.
- [x] `docs/starfall.md`: controls, build, checks, counts, pixels and the PS3 estimate.
- [x] Every existing expected output is unchanged (`checks.sh` compares them with `base_sha`).
- [x] The picture is centred in all 25 hashed frames, two of them (669 and 671) during a shake; `picture.h` checks and prints it.

Twelve frames were also looked at as images (title, play, pause, shake, boss phases, death, game over): all right.

## Deviations from plan (and why)
- **Rounding modes not tested.** The plan asks `simd3` for SCVTF and UCVTF in every FPCR rounding mode. The translator supports
  only FPCR = 0, so the test covers round to nearest even only: ties, up, down, both signs. That part of the criterion is not met
  as written.
- **`translator/runtime/runtime.c` changed**, though it is not in the scope list: the SSHR `.2S` helper belongs next to `.4S`.
  `checks.sh`'s scope list allows it.
- **`SDL_RenderCopy` and unblended fills made faster in `sdl.c`**, beyond the two wrappers. The boss test took 17.6 s for 2,000
  frames; 80% was a 64-bit division per copied pixel. A scratch test of 4,000 random copies and fills (all formats, clipping,
  blending, colour mods) gave the same pixels as the base commit's code. That test is not in the repo.
- **`recomp.py` now keeps newlib's `.rodata._ctype_`.** The game's inline `toupper` reads it; zeroed, the title was not drawn.
- `tests/switch-host/xlat_starfall/picture.h` is an extra header (the centring check, shared by the three tests).
- `rand`, `sin`, `sinf` and `cosf` are replaced only in programs translated with `--nx-map`; other hosts' `rand` differs.
- The help line says "DPAD MOVE": the game's font has no hyphen.
- The boss's own flashes are unblended white shapes, so the blended flash in the cost table is the ship's death.
- The game is built with `-fno-tree-vectorize`; without it 10 more instruction words are unsupported.

## Lanes run
All from one run of `PRIVATE_WORDS=<word list> bash .pipeline/040-starfall/checks.sh` in the lanes container, on the final code. It
ended with `ALL CHECKS PASSED`.
- host: `bash tools/host-lane.sh` - 50 passed, 0 failed (039's 48 plus 2)
- big-endian: `bash tools/big-endian-lane.sh` - 36 passed, 0 failed
- switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh` - 11 passed, 0 failed (039's 9 plus 2)
- ps3-emulator: `bash tools/ps3-emulator-lane.sh` with its two `xlat_*` tests - 2 passed, 0 failed; the other tests of this lane
  were not run, as planned
- switch-ps3-emulator: `PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh` in three parts, 9 passed, 0 failed:
  `starfall_frames`, nxhello and Breakout's (3); the files, audio and input programs (3); the surface, render and view programs (3)
- the package of `apps/starfall`, the privacy scan, the scope check and the unchanged expected files - passed

An earlier full run failed because of two mistakes in `checks.sh` itself, not in the code. A `cd` in the package part leaked into the
next part, so `starfall_frames`, nxhello and Breakout did not start. And I had added `ppm|png` to the build-output pattern, which matched
images committed long ago; it is 039's pattern again. Every lane that ran in that first run passed.

## Known gaps / doubts
- Nothing was timed on a PS3. The estimate for a boss frame is 5, 10 or 19 ms (low, middle, high) against 16.7 ms; the high case
  would be slower and harder than intended. Over three quarters of the middle figure is clearing, copying and converting pixels.
- The TTY time line has never been seen running: the lanes run the test build. The owner's check is its first run.
- Library read-only data other than `_ctype_` is still zeroed silently. A future program that reads another library table inline
  would get zeros without a message, as this one did at first.
- Sound was checked by hash and loudness only. Nobody has listened to it.
- Some comment lines in `libm_test.c` are longer than 120 columns.

## Owner's checklist and results
1. In RPCS3 on the Mac (firmware installed) or a PS3: install `starfall.pkg`. The title shows moving stars and plays music; START
   starts; the ship moves, Cross fires, enemies explode with sound; START pauses. Say if it feels slow or the sound crackles, and
   copy the TTY's time lines.
   Result:
   Log or screenshot:
