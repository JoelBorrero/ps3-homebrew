---
status: ready-for-review
round: 1
---
# Implementation report

The plan's "Checks for the owner" says "None required" (one optional look in RPCS3), so the status is
`ready-for-review`.

## Done (map to acceptance criteria)
- [x] **Test program.** `tests/switch/sdlrender/` (`Makefile`, `source/main.c`), written for this project. Linked with
  `sdl2.pc`'s libraries (`-lSDL2 -lEGL -lstdc++ -lglapi -ldrm_nouveau -lnx -lpthread`, written out in the Makefile)
  plus `-lm`. It makes every call the plan lists: `SDL_Init(SDL_INIT_VIDEO)`, a 1280x720 window, an
  `ACCELERATED | PRESENTVSYNC` renderer, a streaming ABGR8888 and a static ARGB8888 texture, `UpdateTexture` (whole,
  and a sub-rect from a wider buffer, so the pitch matters), a partial `LockTexture`/`UnlockTexture` each frame after
  the whole-texture update, `SetTextureBlendMode` `NONE` and `BLEND`, `SetTextureAlphaMod`, draw colours and blend
  modes, `RenderClear`, `RenderFillRect` (NULL and partly off-screen), `RenderFillRects` (with an empty rect),
  `RenderCopy` (NULL and partial source rects, a source leaving the texture, scaled and clipped destinations),
  `RenderPresent`, then the four destroys/quit. 120 frames (`SDLRENDER_TEST_FRAMES`), animated only by the frame
  number. It prints `sdl error: [%s]` with `SDL_GetError()` (a `printf`, per n1). Several Uint8 arguments come from
  int expressions over 8 bits (`3 * f`, `255 + f`, `f * 3 + 40`). Built only in the lanes, from the toolchain copy.
- [x] **Translator.** `recomp.py` has `SDL_LIB`/`SDL_SET` next to the libnx list; with `--nx-map` a call to a listed
  name goes to `rt_sdl_<name>` (`rt_sdl_SDL_RenderCopy`); `--sdl-list` prints the 21 names; anything else still stops.
  `--lib-calls` on the test program gives the 21 SDL names and `printf` only; `--functions` gives `main`; `--stats`
  ends `unsupported: 0`.
- [x] **Wrappers** in the new `translator/runtime/sdl.c`, included from `runtime.c` after `nx.c`; declarations in
  `guest.h` (the generated C needs prototypes). Handles are 16-byte zeroed guest heap blocks, keyed in a host table,
  never freed, destroyed ones kept as tombstones; wrong, null or destroyed handles stop (exit 3). Arguments masked
  per M1. Unsupported arguments stop with `recomp: SDL_<name>: <what> is not supported (call at 0x<addr>)`.
  `SDL_RenderPresent` calls `rt_nx_host_framebuffer` with the RGBA buffer, stride 5120.
- [x] **Renderer rules** written in `docs/translator.md`, "SDL2 video and render (034)", and implemented as written
  (defaults, clear/fill(NULL), the two blend formulas, source clip then 64-bit nearest sampling then screen clip,
  empty rects, alpha mod, format conversion on update/unlock).
- [x] **Texture updates and locks.** As the plan and M2: update reads `rect.h` rows of `rect.w * 4` bytes with the
  caller's pitch; lock writes `*pixels` (`g_st64`) at the rect's offset and `*pitch` = `w * 4` (`g_st32`); unlock
  converts only the locked rect. Both the test program and the unit test lock a partial rect after an update; the
  unit test checks the rest is unchanged, the program's hashes cover it.
- [x] **switch-host lane.** `tests/switch-host/xlat_sdlrender/` (`generate.sh`, `main.c`, `frames.h`) and
  `xlat_sdlrender.expected`. `generate.sh <out>` writes `<out>/sdlrender.elf`, `<out>/sdlrender.map` (m6) and
  `<out>/sdlrender.c`, and requires `unsupported: 0`.
- [x] **switch-ps3-emulator lane.** `tests/switch-ps3-emulator/sdlrender_frames/Makefile` and its `.expected`
  (byte-identical to the switch-host one). `apps/sdlrender/` (`Makefile`, `source/main.c`, `source/guest.c`) with
  `make` and `make pkg`; it reuses `apps/breakout/source/frame.c` and `rgba.c` by file name (`vpath` and an explicit
  `SHARED_CFILES` list) and the sprite shaders. `engine/ps3` and `apps/breakout` are unchanged.
- [x] **Host unit test** `tests/host/sdl_wrappers_test.c` and `.expected` (45 checks): defaults, a blend on known
  pixels (hand-computed), clipped and scaled copies, a source rect leaving the texture, the alpha mod under `NONE`
  and `BLEND`, both format conversions, the partial lock after an update, register masking with garbage in bits
  8-63, no handle reuse after destroy, destroy cascade, and the stops in child processes (wrong handle, null handle,
  texture after destroy, wrong window size, unsupported texture and draw blend modes, another format, TARGET access,
  a second window, CreateWindow before Init, lock twice, update while locked).
- [x] **Unchanged:** no existing expected or generated file is changed (checks.sh section 2).
- [x] **Licences:** `docs/third-party.md` rows for the SDL2 portlib (zlib), Mesa EGL/glapi (MIT), libdrm_nouveau
  (MIT) and libstdc++ (GPL-3.0-or-later with the GCC runtime exception), each saying the code is never translated or
  committed and the data ends up in the locally built generated C and package.
- [x] **Docs:** `docs/translator.md` "SDL2 video and render (034)" (list between `<!-- sdl-list -->` markers,
  arguments, handles and the deviation, what each wrapper accepts, the renderer rules, limits, library data, tests);
  `docs/sdlrender.md` for the PS3 program and its build.

## Deviations from plan (and why)
- **Wrapper names.** The plan says `rt_sdl_<name>` and the list holds the full symbol names, so the wrappers are
  `rt_sdl_SDL_Init` and so on (the literal reading; libnx's names have no prefix to repeat).
- **Failure paths stop instead of returning -1.** The review (m2) mentioned that SDL returns -1 for a null `pixels`
  or a zero pitch in `SDL_UpdateTexture`; the plan's triage (n1) says no supported call fails and failing paths
  stop, so those stop too (documented). Likewise a lock rect with nothing left after clipping stops.
- **Lock buffer vs. update.** The plan does not say whether `SDL_UpdateTexture` writes the guest lock buffer. It
  does not: as the Switch's GLES2 backend keeps a separate `pixel_data` for locks, the guest buffer starts zeroed
  and only the guest writes it. Documented and unit-tested.
- **Extra output line.** Both lanes also print `frames 120` at exit, so a run that stops early cannot pass on the
  hash lines alone. The expected files are still one identical pair.
- **`frames.h`.** The checkpoints and FNV-1a helper are shared by the switch-host `main.c` and `apps/sdlrender` in
  `tests/switch-host/xlat_sdlrender/frames.h` (as `xlat_breakout/input.h` is); inside the plan's allowed folder.
- **Window flags, title and position** are ignored rather than checked (documented).
- **The SDL2 package's metadata says `LGPL`** (SDL 1.2's licence); the row says zlib (SDL 2's licence) and notes the
  discrepancy. No licence file for it is in the image.

## Lanes run
All in the lanes container (ps3dev-opt and devkitPro's volume), one at a time.
- switch-host (targeted): `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh tests/switch-host/xlat_sdlrender`
  - `PASS`, `host lane: 1 passed, 0 failed`.
- host (targeted): `bash tools/host-lane.sh tests/host/sdl_wrappers_test.c` - `PASS`, `host lane: 1 passed, 0 failed`.
- switch-ps3-emulator (targeted): `PS3_TESTS_DIR=tests/switch-ps3-emulator PS3_TIMEOUT=180 bash
  tools/ps3-emulator-lane.sh tests/switch-ps3-emulator/sdlrender_frames` - `PASS`, `ps3-emulator lane: 1 passed, 0
  failed`, 57 s for the build and the RPCS3 run together, on the first try.
- checks.sh (run once, as instructed): `PRIVATE_WORDS=/scratch/private-words.txt bash
  .pipeline/034-sdl2-render/checks.sh` - **CHECKS FAILED**, 5 min 31 s. The only failures were 9 lines of one docs
  check: `SDL_<name> is on --sdl-list but not in docs/translator.md` for `SDL_Init`, `SDL_CreateWindow`,
  `SDL_CreateRenderer`, `SDL_DestroyTexture`, `SDL_UnlockTexture`, `SDL_SetTextureBlendMode`,
  `SDL_SetTextureAlphaMod`, `SDL_SetRenderDrawColor` and `SDL_SetRenderDrawBlendMode`. The check greps for the bare
  name in backticks; my docs had those 9 only inside the fenced list block or as `` `SDL_Init(flags)` `` call forms.
  That is my docs' fault, not a checks.sh bug. Everything else in that run passed: files, the identical expected
  files, `--sdl-list`, no changed expected/generated files, `regenerate.sh` reproducible, `--lib-calls` names all
  listed, `unsupported: 0`, host lane `40 passed, 0 failed` (with `PASS .../sdl_wrappers_test.c`), switch-host lane
  `4 passed, 0 failed` (with `xlat_sdlrender`), switch-ps3-emulator `sdlrender_frames` and `breakout_frames`: `2
  passed, 0 failed`, `engine/` unchanged, `apps/sdlrender` `make pkg` built its package with nothing written in the
  repo, the personal-data and email scans, no build outputs, scope.
  - **Fix after the run:** `docs/translator.md` now has a "By group" paragraph naming all 21 functions in backticks,
    right after the `<!-- sdl-list -->` block. I re-ran only that check's loop (`for nm in $(python3
    translator/recomp.py --sdl-list); do grep -q "\`$nm\`" docs/translator.md || echo missing $nm; done`): nothing
    is missing, and the block still equals `--sdl-list`. I did not run checks.sh a second time, because the
    instruction was to run it exactly once. A rerun should end with "ALL CHECKS PASSED".

Frame hashes (both lanes, identical):
```
sdl error: []
frame 1 hash 729cd737d9541ead
frame 2 hash a602eda65dbf7734
frame 30 hash 1d49e7520b2e1cfc
frame 60 hash 400e60d11a87f487
frame 120 hash b32eb6b66ea1718d
frames 120
```

## Known gaps / doubts
- The renderer is checked for agreement between x86-64 and the PS3 and against hand-computed pixels in the unit
  test, not against real SDL on a Switch (a non-goal). I looked at frame 60 dumped from a scratch build (not in the
  repo): the scaled gradient, the trail of the moving locked square (earlier lock rects stay converted, as they
  should), the blended rects, the alpha-ramped static texture with its cyan patch and the yellow strip all look as
  intended.
- The PS3 build's frame conversion and per-pixel loops have not been profiled; the lane run was fast enough.
- `SDL_LockTexture` with a null `pixels` or `pitch` pointer stops through the runtime's bad-address check rather
  than with an SDL message.

## Owner's checklist and results
none (the plan lists only an optional look: install `apps/sdlrender`'s package in RPCS3 and watch the animation;
see `docs/sdlrender.md`, "Looking at it").
