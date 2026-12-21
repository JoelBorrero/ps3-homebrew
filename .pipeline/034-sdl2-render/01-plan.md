---
status: approved
ticket: 034
base_sha: 1d4205e
lanes: host, switch-host, switch-ps3-emulator
round: 1
---
# 034: SDL2 by symbol, video and render (part 1)

## Goal
A Switch program that draws with SDL2's 2D renderer runs translated, on x86-64 and in RPCS3, with the same frames on
both. As with the C library (023) and libnx (024), SDL2's own code is never translated. The program's calls to SDL
functions go by symbol to wrappers in the runtime. This is the first of the SDL2 tickets 027 sized: video and render,
part 1.

## Decision (D24, proposed)
The wrappers draw with a small software renderer of our own, written for this project. It draws into the 1280x720
RGBA framebuffer that 026 already presents on the PS3 (the framebuffer hook and `rgba.c`). We do not use PSL1GHT's
SDL 2.0.13 portlib:
- Our own renderer gives the same pixels on every lane, so a hash check works, as in 026.
- SDL 2.0.13 lacks newer functions.
- Its renderer would add a third-party library to every translated game for a few fills and copies.

The PSL1GHT SDL may still serve audio or joysticks later; those tickets decide.

## Non-goals
- `SDL_Surface` functions and `SDL_RenderCopyEx` (rotation and flips), logical size and scaling, render targets,
  `SDL_RenderGeometry`, lines and points. These are 035, part 2.
- Events, game controllers, timers, audio, files (later tickets).
- Matching real SDL's pixel output bit for bit. Our renderer's rules are written down instead (see below).
- Any window size other than 1280x720. Any pixel format other than the two listed.

## Acceptance criteria (testable)
- [ ] **Test program.** `tests/switch/sdlrender/` holds an SDL2 program written for this project (`Makefile`,
      `source/main.c`). It is built with devkitA64 and linked with devkitPro's SDL2 portlib (`sdl2.pc`'s libraries plus
      `-lm`, which Mesa needs for `exp2f` and `log2f`). The program:
  - calls `SDL_Init(SDL_INIT_VIDEO)`, `SDL_CreateWindow` (1280x720) and `SDL_CreateRenderer(win, -1,
    SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC)`;
  - creates a streaming `SDL_PIXELFORMAT_ABGR8888` texture and a static `SDL_PIXELFORMAT_ARGB8888` texture, fills
    them with `SDL_UpdateTexture` and `SDL_LockTexture`/`SDL_UnlockTexture`, and sets
    `SDL_SetTextureBlendMode` (`NONE` and `BLEND`) and `SDL_SetTextureAlphaMod`;
  - for a fixed number of frames (`SDLRENDER_TEST_FRAMES`, 120 in the tests), draws with
    `SDL_SetRenderDrawColor`, `SDL_SetRenderDrawBlendMode`, `SDL_RenderClear`, `SDL_RenderFillRect` (including a
    NULL rect and rects partly off-screen), `SDL_RenderFillRects`, and `SDL_RenderCopy` (NULL and partial source
    rects, scaled destination rects, clipped at the edges); then `SDL_RenderPresent`;
  - animates only by frame number, with no clock;
  - ends with `SDL_DestroyTexture`, `SDL_DestroyRenderer`, `SDL_DestroyWindow` and `SDL_Quit`;
  - `SDL_GetError` is called once and its result printed (an empty string).

  No Switch binary or generated C is committed. It is built in the lanes from the toolchain copy, as 024 and 026 do.
- [ ] **Translator.**
  - `recomp.py` gets an SDL list next to the libnx list. A call whose target symbol is on it goes to
    `rt_sdl_<name>`.
  - `--sdl-list` prints the list. `--lib-calls` on the test program shows only listed names.
  - The program's own code is chosen by 023's map rule, so `libSDL2.a`'s members, EGL and Mesa are never
    translated.
  - Anything else stops translation, as today.
- [ ] **Wrappers**, in the new file `translator/runtime/sdl.c`, included from `runtime.c` after `nx.c`.
  - Windows, renderers and textures are guest pointers to small zeroed guest heap blocks. The host state for each
    sits in a table keyed by that guest address. A wrong or destroyed handle stops the program with a message
    (exit 3).
  - Guest structs are read field by field, little-endian, with `g_ld32`. `SDL_Rect` is 4 `int`s, each cast to
    `int32_t`.
  - Arguments are masked to their C type, because the caller leaves the upper register bits undefined: `Uint8` is
    `(uint8_t)x[n]`, `int` and enums are `(int32_t)(uint32_t)x[n]`, and `Uint32` is `(uint32_t)x[n]`.
    `xlat_sdlrender`'s colours come from expressions whose register bits exceed 8 (the probe saw 357 and
    `0xffffffff`), so the hashes check the masking.
  - Handle blocks are never freed. A destroyed handle's address stays marked destroyed, so a later handle never
    reuses it.
  - Return values and error codes follow SDL 2.28's documentation for the supported cases. Unsupported arguments
    (another window size, another format, `SDL_TEXTUREACCESS_TARGET`, another blend mode) stop with
    `recomp: SDL_<name>: <what> is not supported` (exit 3), never a silent wrong picture.
  - `SDL_RenderPresent` calls 026's framebuffer hook with the 1280x720 RGBA buffer, in the same byte order as
    `framebufferEnd`.
- [ ] **Renderer rules**, written in `docs/translator.md` and implemented exactly:
  - Defaults: the draw colour is (0, 0, 0, 255), the draw blend mode is `NONE`, and a new texture has blend mode
    `NONE` and alpha mod 255 (checked in `libSDL2.a`'s `SDL_CreateTexture`).
  - `RenderClear` ignores the blend mode and fills with the draw colour. `FillRect(NULL)` fills the whole target
    with the blend mode in force.
  - Blend mode `NONE` writes RGBA. `BLEND` uses
    `dst = (src * a + dst * (255 - a) + 127) / 255` for each RGB channel and `dstA = a + dstA * (255 - a) / 255`
    (integer).
  - `RenderCopy` first clips the source rect to the texture. As SDL does, this leaves the destination rect
    unchanged. It then scales with nearest-neighbour sampling: the source pixel for destination x is
    `src.x + (int)(((int64_t)(x - dst.x) * src.w) / dst.w)`, and the same for y, computed in 64 bits. The destination
    is clipped to the screen after that, so a clipped copy samples the same pixels as an unclipped one.
  - A rect with zero or negative width or height draws nothing and returns 0. This is a documented choice: the
    Switch's GLES2 backend may differ.
  - The texture alpha mod multiplies source alpha as `a * mod / 255`.
  - Texture formats are converted to RGBA when a texture is updated or unlocked: ABGR8888 is R, G, B, A in memory
    on a little-endian guest; ARGB8888 is B, G, R, A.
- [ ] **Texture updates and locks.**
  - `UpdateTexture(t, rect, pixels, pitch)` reads `rect.h` rows of `rect.w * 4` bytes, `pitch` bytes apart, from guest
    memory. The rect may be NULL, meaning the whole texture.
  - `LockTexture(t, rect, &pixels, &pitch)` writes `*pixels`, which points at the rect's offset in the texture's
    guest buffer, and `*pitch`, the texture width times 4, as a little-endian `int`.
  - `UnlockTexture` converts only the locked rect.
  - The test program and the unit test both lock a partial rect after an `UpdateTexture`, and check that the rest of
    the texture is unchanged.
- [ ] **switch-host lane.** `tests/switch-host/xlat_sdlrender`, with `generate.sh`, `main.c` and the expected file,
      builds and translates the program. It runs 120 frames and prints the FNV-1a 64 hash of frames 1, 2, 30, 60
      and 120, plus the `SDL_GetError` line.
- [ ] **switch-ps3-emulator lane.** `tests/switch-ps3-emulator/sdlrender_frames` runs it in RPCS3 headless and prints
      the same lines. Its `.expected` file is byte-identical to the switch-host one.
  - There is a PS3 program for it, `apps/sdlrender`, with `make` and `make pkg`. It reuses `apps/breakout`'s frame
    upload (`frame.c`, `rgba.c` and the sprite shaders), listed by file in its own Makefile. `engine/ps3` is not
    changed: eight apps compile all of its files.
- [ ] **A host unit test**, `tests/host/sdl_wrappers_test.c`. It calls the wrappers from a hand-made guest program,
      as `nx_framebuffer_test.c` does, and covers:
  - a blend on known pixels;
  - a clipped and scaled copy;
  - the alpha mod;
  - the two format conversions;
  - the stops: a wrong handle, a texture used after it is destroyed, a wrong size, and an unsupported blend
    mode, each in a child process.
- [ ] **Unchanged:** every existing expected output, `xlat_breakout` and `breakout_frames` included. `regenerate.sh`
      reproduces the committed files.
- [ ] **Licences:** `docs/third-party.md` gets rows for every library `sdl2.pc` links: devkitPro's SDL2 portlib
      (zlib), Mesa's EGL and glapi (MIT), libdrm_nouveau (MIT), and libstdc++ (GPL with the GCC runtime library
      exception).
  - Their code is never translated or committed, and the repo holds none of their source.
  - The translator copies the ELF's data segments into the generated C, so their data (tables and strings) does end
    up in the generated C and in `apps/sdlrender`'s package. Those are built locally and never committed or
    published.
  - The rows say so. Dropping library data that the program never references goes to the backlog.
- [ ] **Docs:** `docs/translator.md` gets "SDL2 video and render (034)" covering the list, the handles, the renderer
      rules and the limits. `docs/sdlrender.md` covers the PS3 program and its build.

## Plan review triage
Round 1 (`00-plan-review.md`, PLAN_CHANGES). All findings are accepted:
- M1: argument masking.
- M2: lock-rect semantics, with tests.
- M3: licence rows for every linked library, and the data in the generated C stated.
- M4: no `engine/ps3` change; files are shared by explicit list.
- m1 to m3: defaults, clear and fill semantics, source clipping, 64-bit sampling, update pitch, negative sizes as a
  documented choice, handles never reused.
- m4: `-lm`.
- m5: an exact `unsupported: 0` match.
- m6: `generate.sh` writes `<out>/sdlrender.elf` and `<out>/sdlrender.map`.
- n1: `SDL_GetError` is printed after a failing call: `SDL_SetTextureBlendMode` with an invalid mode on a texture
  stops instead, so the line is printed after `SDL_Init` as an empty string, and the unit test checks the stop.
- n2: `--sdl-list` is documented and compared with the docs list.
- n3: the stop on a bad handle is a documented deviation.

## Files in scope
- `translator/recomp.py`: the SDL list, `--sdl-list`, the call routing.
- `translator/runtime/sdl.c` (new); `translator/runtime/runtime.c`: the include. `guest.h`: declarations only, if
  needed.
- `tests/switch/sdlrender/` (new).
- `tests/switch-host/xlat_sdlrender/` and `xlat_sdlrender.expected` (new).
- `tests/switch-ps3-emulator/sdlrender_frames/` and `sdlrender_frames.expected` (new).
- `tests/host/sdl_wrappers_test.c` and its `.expected` (new).
- `apps/sdlrender/` (new).
- `apps/breakout/`: only if a file must change for sharing; Breakout's output must not change.
- `docs/translator.md`, `docs/sdlrender.md` (new), `docs/third-party.md`.
- `.pipeline/backlog.md`, `.pipeline/summaries/034-sdl2-render.md`, `docs/plan.md`: the main session, at close.

## Steps
1. Write and build `tests/switch/sdlrender` with devkitA64 (`generate.sh <out>` writes `<out>/sdlrender.elf` and
   `<out>/sdlrender.map`) in the lanes container. Run `recomp.py --lib-calls` on
   it to get the exact SDL names. Note any C library or libnx names it also needs; the inline `SDL_` helpers in
   SDL's headers compile into the program.
2. Add the SDL list and routing to `recomp.py`, and `sdl.c` with the handles and the renderer.
3. Add the switch-host test and the host unit test.
4. Add `apps/sdlrender` and the switch-ps3-emulator test. Run them in RPCS3 headless, in the container only.
5. Docs, licence row, then run `.pipeline/034-sdl2-render/checks.sh` once.

## Edge cases
- **Byte order:** guest structs and texture pixels are little-endian guest memory. The renderer's buffer is RGBA
  bytes in memory order, as 026's.
- **Clipping:** negative x and y, rects wider than the screen, zero or negative width or height (draw nothing, return
  0, as SDL does), and copies whose source rect leaves the texture (clip to the texture first, as SDL does).
- **Locked textures:** `LockTexture` returns a guest buffer and pitch (little-endian `int` at `*pitch`). The data is
  converted only on `UnlockTexture`. Locking twice, or updating while locked, stops the program.
- **Determinism:** no clock and no randomness. Hashes are taken over the RGBA bytes.
- **Memory:** texture pixels live in guest heap (the guest may write them through the lock). The renderer's RGBA copy
  of a texture is host memory, freed on destroy.

## Lanes and checks
`checks.sh` in this folder runs once in the lanes container (ps3dev-opt and devkitPro's volume) and must end with
"ALL CHECKS PASSED". It runs, one at a time:
- files and scope;
- expected outputs unchanged, and `regenerate.sh` reproducibility;
- the full host lane, including the new unit test;
- the full switch-host lane;
- the switch-ps3-emulator lane for `sdlrender_frames` and `breakout_frames` only (RPCS3 headless, container only);
- the two expected files identical;
- `--lib-calls` on the test program lists only SDL, libnx and C library names that are on the lists;
- no build outputs in the repo, and the personal-data scans.

## Checks for the owner
None required. Optional: install `apps/sdlrender`'s package in RPCS3 on the Mac and look at the animation. The lane
already checks the frames headless.
