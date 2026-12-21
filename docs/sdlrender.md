# SDL2 render test

Written by ticket 034. `tests/switch/sdlrender` is an SDL2 program written for this project. It is built with
devkitA64 and devkitPro's SDL2 portlib, translated to C by `translator/recomp.py`, and runs on the PS3 as a PSL1GHT
program, "SDL2 render test" (`HSDL00034`). SDL2's own code is never translated: the program's SDL calls go to the
runtime's wrappers (`translator/runtime/sdl.c`), whose software renderer draws each frame into a 1280x720 RGBA
buffer. The PS3 side converts each frame and shows it with the RSX, as Switch Breakout does ([breakout.md](breakout.md)).
The wrappers and the renderer's rules are in [translator.md](translator.md), "SDL2 video and render (034)".

## The test program

`tests/switch/sdlrender/source/main.c` calls `SDL_Init(SDL_INIT_VIDEO)`, makes a 1280x720 window and an accelerated,
vsynced renderer, a streaming `ABGR8888` texture (64x64) and a static `ARGB8888` texture (32x32), fills them with
`SDL_UpdateTexture` (the static one also with a sub-rect from a wider buffer, so the pitch matters) and sets their
blend modes (`NONE` and `BLEND`). It prints `sdl error: []` (`SDL_GetError`, empty). Then, for
`SDLRENDER_TEST_FRAMES` (120) frames, animated only by the frame number:
- a clear in a colour whose blue exceeds 8 bits in the C expression;
- a partial `SDL_LockTexture` of the streaming texture (a moving 16x16 square), written and unlocked;
- copies of the streaming texture: whole and scaled 4x, a partial source clipped at the screen's left edge, and a
  source rect that leaves the texture, clipped at the bottom-right;
- blended fills: one rect, one partly off the top-right, and `SDL_RenderFillRects` with three rects (one empty, one
  partly off the left);
- the static texture copied with `BLEND` and an alpha mod that wraps at 256 in its C expression;
- a `NONE` fill over a strip, then a blended `SDL_RenderFillRect(NULL)` over everything;
- `SDL_RenderPresent`.

It ends with `SDL_DestroyTexture`, `SDL_DestroyRenderer`, `SDL_DestroyWindow` and `SDL_Quit`. Its `Makefile` is libnx's
application template as in `tests/switch/hello`, with `sdl2.pc`'s libraries and `-lm`.

## Build

Needs the PS3 SDK (`ps3dev-opt` at `/opt`) and devkitPro with the SDL2 portlib (the `devkitpro-opt` volume at
`/opt/devkitpro`), so it builds in the lanes container with both volumes (see
[switch-toolchain.md](switch-toolchain.md), "The lanes"). The translated C carries SDL's, Mesa's and newlib's data
and build paths, so neither it nor anything built from it is committed: build in a folder outside the repo whose
Makefile includes the program's:

```sh
docker run --rm --pull=never --platform linux/amd64 -v ps3dev-opt:/opt \
  --mount type=volume,src=devkitpro-opt,dst=/opt/devkitpro,volume-subpath=devkitpro \
  -v "$PWD":/src -w /src ps3-homebrew-lanes bash -c '
    source tools/ps3dev-env.sh
    mkdir -p /var/tmp/sdlrender && echo "include /src/apps/sdlrender/Makefile" > /var/tmp/sdlrender/Makefile
    make -C /var/tmp/sdlrender pkg    # sdlrender.pkg and sdlrender.gnpdrm.pkg ("SDL2 render test", HSDL00034)'
```

The package is named after the folder make runs in. `make` alone gives the SELF; `make clean` removes `build/` and
every output. Without devkitA64 at `DEVKITPRO` the build stops with `sdlrender: no devkitA64 at <path>: ...`.

What the build does (`apps/sdlrender/Makefile`):
1. Runs `tests/switch-host/xlat_sdlrender/generate.sh` into `$(CURDIR)/build/gen`: it copies `tests/switch/sdlrender`
   to `build/gen/src`, builds it with devkitA64, copies the ELF and map to `build/gen/sdlrender.elf` and
   `build/gen/sdlrender.map`, checks that `recomp.py --stats` reports `unsupported: 0` and translates it with
   `recomp.py --nx-map` into `build/gen/sdlrender.c`. This happens again when the program's source or Makefile,
   `recomp.py` or `generate.sh` changes.
2. Compiles `apps/sdlrender/source`, the portable engine (`engine/src`), the PS3 video module (`engine/ps3`), and two
   files of Switch Breakout's frame upload, `apps/breakout/source/frame.c` and `rgba.c`, named one by one with
   `vpath` (`apps/breakout` is not changed, and its `main.c` and `guest.c` are not built), with
   `ppu-gcc -std=c11 -O2 -Wall -Wextra -Werror`, and Sprites and Text's shaders (`apps/sprites/shaders`).
   `source/guest.c` is the only file that sees the runtime: it defines `RT_NX_HOST_FRAMEBUFFER`, includes
   `runtime.c`, then `sdlrender.c` with its `main` renamed `sdlrender_guest_main`.

`source/main.c` sets up video and the frame upload, then runs the program. Its framebuffer hook converts each
presented frame to A8R8G8B8 and draws it over the screen; `video_flip` waits for the previous flip, so the program
shows one frame per display frame and quits after its 120 frames, printing
`sdlrender: done after 120 frames` on the TTY.

The **test build** is the same source with `SDLRENDER_TEST_FRAMES=120`: it also prints `frame <n> hash <FNV-1a 64>`
at `tests/switch-host/xlat_sdlrender/frames.h`'s checkpoints (frames 1, 2, 30, 60 and 120, over the picture's bytes
before conversion) and `frames <n>` at exit, as the switch-host test does. The `switch-ps3-emulator` lane builds it
from `tests/switch-ps3-emulator/sdlrender_frames/Makefile`; its expected file is the same file as
`tests/switch-host/xlat_sdlrender.expected`.

## Looking at it

Optional, not a lane: install `sdlrender.pkg` in RPCS3 on the Mac (File, Install Packages/Raps/Edats) and boot it.
The picture shows a scaled gradient texture with a small square moving across it, a blended texture sliding down,
blended rectangles and a yellow strip at the bottom, all under a blue tint that thickens over the 120 frames.
