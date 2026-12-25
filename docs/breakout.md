# Switch Breakout

Written by ticket 026. switch-breakout, an existing open-source Breakout clone for the Nintendo Switch (MIT, kept
unmodified in `third_party/switch-breakout/` at commit `75747e7`, decision D18), is built with devkitA64 and libnx,
translated to C by `translator/recomp.py` and runs on the PS3 as a PSL1GHT program, "Switch Breakout"
(`HBKR00026`), played with a controller. It is the first program not written for this project to run through the
translator. The game draws every frame itself, pixel by pixel, into libnx's framebuffer; the PS3 side converts each
frame and shows it with the RSX.

## The port patch

The upstream source does not build with the pinned libnx (4.12.0: the old `KEY_*` names and the HID calls are gone),
and it runs its game logic on a second thread and talks to `nxlink` over sockets, which the translator does not
have. `ports/breakout/breakout.patch` makes the smallest changes it needs; its header says what each hunk does:

- input: `hidScanInput`, `hidKeysHeld(CONTROLLER_P1_AUTO)` and `KEY_PLUS`, `KEY_MINUS`, `KEY_LEFT`, `KEY_RIGHT` become
  libnx's pad API (`padConfigureInput`, `padInitializeDefault`, `padUpdate`, `padGetButtons`) and
  `HidNpadButton_Plus`, `_Minus`, `_AnyLeft`, `_AnyRight`, with the same held-button meaning;
- the game thread becomes a step in the main loop: `updateWorld` runs once every 3 iterations (the thread slept
  50 ms per step, about 3 frames at 60 Hz), so play speed matches upstream at 60 frames a second;
- `socketInitializeDefault`, `nxlinkStdio`, `socketExit`, the `pthread_*` calls and the final `sleep(1)` are removed.

The patch is applied with `git apply -p1` to a copy of the upstream folder in a build folder, never to
`third_party/` (the lanes container has no `patch`). `ports/breakout/README.md` says how to make the patched copy by
hand. The patch's context lines are upstream's code, under its MIT licence.

The patched game is built with upstream's flags (plain `make`, `-O2`). GCC 15's vectoriser turns parts of
`updateWorld` into four Advanced SIMD forms (INS from a general register, ZIP1 `4S`, UMOV to X and LD1 to one lane;
18 words). Ticket 026 built with `make DEFINES=-fno-tree-vectorize` to avoid them; ticket 030 added the four forms
to the recompiler (see [translator.md](translator.md), "SIMD forms (030)") and dropped the flag. `recomp.py --stats`
reports `unsupported: 0`, which `generate.sh` requires, and the frame hashes are the same as with the flag.

**`itoa` writes past an array.** Upstream's `renderBallCount` passes a 1-byte array, `char ballCountChar[1]`, to
`itoa`, which writes the digit and a NUL: 2 bytes. On the Switch that overflow lands on the stack; the runtime's
`itoa` writes exactly what newlib writes, onto the guest's stack, so the result is the same on every host and is not
rejected (see [translator.md](translator.md), "Framebuffer (026)").

## Build

Needs the PS3 SDK (`ps3dev-opt` at `/opt`) and devkitPro (the `devkitpro-opt` volume at `/opt/devkitpro`), so it
builds in the lanes container with both volumes (see [switch-toolchain.md](switch-toolchain.md), "The lanes"). As for
Switch Hello ([nxhello.md](nxhello.md)), the translated C carries newlib's build paths, so neither it nor anything
built from it is committed: build in a folder outside the repo whose Makefile includes the program's:

```sh
docker run --rm --platform linux/amd64 -v ps3dev-opt:/opt \
  --mount type=volume,src=devkitpro-opt,dst=/opt/devkitpro,volume-subpath=devkitpro \
  -v "$PWD":/src -w /src ps3-homebrew-lanes bash -c '
    source tools/ps3dev-env.sh
    mkdir -p /var/tmp/breakout && echo "include /src/apps/breakout/Makefile" > /var/tmp/breakout/Makefile
    make -C /var/tmp/breakout pkg    # breakout.pkg and breakout.gnpdrm.pkg ("Switch Breakout", HBKR00026)'
```

This package says version 01.00, "not handed over". One for the owner is made with `bash tools/package.sh breakout`
([toolchain.md](toolchain.md), "Packages for the owner").

The package is named after the folder make runs in. `make` alone gives the SELF; `make clean` removes `build/` and
every output. Without devkitA64 at `DEVKITPRO` (default `/opt/devkitpro`) the build stops with
`breakout: no devkitA64 at <path>: mount the devkitpro-opt volume ...`.

What the build does (`apps/breakout/Makefile`):
1. Runs `tests/switch-host/xlat_breakout/generate.sh` into `$(CURDIR)/build/gen`: it copies
   `third_party/switch-breakout` to `build/gen/src`, applies the patch with `git apply`, builds it with devkitA64 and
   upstream's flags, checks that `recomp.py --stats` reports `unsupported: 0` and translates it with
   `recomp.py --nx-map` into `build/gen/breakout.c`. This happens again when the upstream source, the patch,
   `recomp.py` or `generate.sh` changes.
2. Compiles `apps/breakout/source`, the portable engine (`engine/src`) and the PS3 video module (`engine/ps3`) with
   `ppu-gcc -std=c11 -O2 -Wall -Wextra -Werror`, and Sprites and Text's shaders (`apps/sprites/shaders`).
   `source/guest.c` is the only file that sees the runtime: it defines `RT_NX_HOST_HOOKS` and
   `RT_NX_HOST_FRAMEBUFFER`, includes `runtime.c`, then `breakout.c` with its `main` renamed `breakout_guest_main`.

The **test build** is the same source with `BREAKOUT_TEST_FRAMES=<n>`: the pads are replaced by the switch-host test's
input script (`tests/switch-host/xlat_breakout/input.h`), every frame is shown (no pacing), the frame hashes are
printed as the switch-host test prints them, and the program quits after n frames, printing nothing else. The
`switch-ps3-emulator` lane builds it with n = 600 from `tests/switch-ps3-emulator/breakout_frames/Makefile`.

## Controls

| Button (any pad) | Switch button | Action |
|---|---|---|
| D-pad left and right, left stick | left and right (`HidNpadButton_Left`, `_Right`, `_StickLLeft`, `_StickLRight`) | move the paddle |
| SELECT or Cross | - (`HidNpadButton_Minus`) | start a game from the attract screen (the game starts there, and goes back after the last ball) |
| START | + (`HidNpadButton_Plus`) | quit at once, as + does on the Switch |
| PS button, Quit | - | the XMB's exit request: `appletMainLoop` returns false, the game leaves its loop |

START quits at once, so start a game with SELECT or Cross, not START. SELECT and START held together also quit (+
is held), as in 013's input test.

## What it shows

![The reference image: the game at frame 300 of the scripted run: ten rows of coloured bricks, the ball, the paddle near the bottom, the score 0 at the top right and 2 balls left at the bottom right](images/breakout-reference.png)

The game's 160x90 world drawn at 8x8 pixels per world pixel into a 1280x720 RGBA8888 framebuffer: ten rows of bricks
(red, orange, yellow, green, blue), the ball, the paddle, the score at the top right and the balls left at the bottom
right, white text in the game's own 8x8 font (public-domain font8x8). The picture is the game's own MIT-licensed
graphics.

The image is `docs/images/breakout-reference.png`: frame 300 of the switch-host test's scripted run, which
`tools/breakout-reference.py` writes from the raw frame the test dumps when `BREAKOUT_DUMP=<file>` is set:

```sh
# in the lanes container with both volumes; /var/tmp/ref is outside the repo
mkdir -p /var/tmp/ref/gen && bash tests/switch-host/xlat_breakout/generate.sh /var/tmp/ref/gen
gcc -std=c11 -O2 -I engine/include -I /var/tmp/ref/gen tests/switch-host/xlat_breakout/main.c -lm -o /var/tmp/ref/xb
BREAKOUT_DUMP=/var/tmp/ref/frame300.rgba /var/tmp/ref/xb
python3 tools/breakout-reference.py /var/tmp/ref/frame300.rgba docs/images/breakout-reference.png
python3 tools/breakout-reference.py --check docs/images/breakout-reference.png /var/tmp/ref/frame300.rgba
```

`--check` compares decoded pixels (red, green and blue; the screen ignores alpha), not PNG bytes, which depend on
zlib's version. Compare the PS3's picture (RPCS3 at 1280x720, or the TV) with it by eye: the bricks, colours and
layout must match; the ball, paddle and score depend on play.

## How a frame reaches the screen

- The game calls `framebufferBegin`, draws the whole frame into the buffer it gets (it clears every pixel each
  frame) and calls `framebufferEnd`. In the runtime (`translator/runtime/nx.c`) the buffer is one zeroed linear
  1280x720 buffer of guest memory, as libnx's linear mode has one shadow buffer, and `framebufferEnd` hands its bytes
  to the host's framebuffer hook (see [translator.md](translator.md), "Framebuffer (026)").
- The hook (`apps/breakout/source/main.c`) copies the bytes, R, G, B, A per pixel as the game wrote them, with one `memcpy`
  into one of two 1280x720 linear textures (pitch 5120) used in turn, so the PPU never writes a texture the RSX may
  still read.
- The textures are A8R8G8B8, so the RSX takes the bytes for A, R, G, B. Their **remap** puts them back (042): the shader's A comes
  from the texel's B, R from A, G from R and B from G. The word is `0xaa93` (the identity is `0xaae4`), worked out from the comment and
  the example in PSL1GHT's `gcm_sys.h` (`apps/sdlrender/source/picture.h`, shared with the SDL programs). The tests check the word only
  against a model of that comment: **only a screen confirms it**, and RPCS3's colours do not prove a real PS3's. Until 042 the PPU
  converted every pixel.
- `source/frame.c` then draws one quad over the whole screen with Sprites and Text's shaders (nearest sampling) and
  the frame is flipped (`video_flip` waits for the previous flip).

**Play speed and frame skip.** The game updates every third iteration of its loop, so it plays at upstream's speed
only when the loop runs 60 times a second. The hook paces the loop from the time base: iteration n is due n periods
(1/59.94 s) after the first frame. An iteration that ends more than one period late skips its upload and
flip, at most one frame in a row; when the loop is more than 4 periods behind, the lost time is forgotten, and the
game plays slower than upstream. A fast game is held to the display's rate by the flip. The test build never skips.

## TTY

The game prints nothing. The PS3 side prints, every 120 iterations of the game's loop,
`breakout: frame time avg <us> us over 120 frames (<shown> shown, <skipped> skipped)`: the average time of one
iteration (time base to time base) and how many of the 120 frames were shown and skipped. At exit it prints
`breakout: done after <n> frames (<shown> shown)`. A setup failure prints `breakout: error <what>` and exits. The
test build prints only the frame hashes.

## Profiling build (027)

`make BREAKOUT_PROFILE=1 pkg` (exactly `1`; unset or any other value is the normal build) builds the normal program
plus, every 120 iterations, one more line:

```
breakout: profile guest avg <us> us over <n> frames, convert avg <us> us and draw+flip avg <us> us over <shown> shown
```

- **guest**: time base from the end of one framebuffer hook to the start of the next, averaged over the window's
  frames (the first frame of the run, which holds the start-up, is left out): the translated game's own code and the
  runtime's wrappers it calls, which is everything the PPU does for the game between frames.
- **convert**: `frame_upload` per shown frame: the copy of the frame into RSX memory. Until 042 it also converted the pixels, and
  the line kept its name.
- **draw+flip**: `frame_draw` and `video_flip` per shown frame; `video_flip` waits for the previous flip, so this
  includes waiting for the display.

The line goes to the TTY and, because a real PS3 shows no TTY, is also appended to
`/dev_usb000/breakout-profile.txt` when a USB stick in the first port takes it (FAT32; nothing happens without
one). The flag is not a dependency of the objects: `make clean` between a profiling and a normal build in the same
folder. The test build (`BREAKOUT_TEST_FRAMES`) ignores it. The package has the title "Switch Breakout Profile" and the same
title ID as the normal one, so installing it replaces "Switch Breakout". The two share one version counter: for the owner it is
made with `bash tools/package.sh breakout BREAKOUT_PROFILE=1`. To go back, install a normal package with a higher version.
How the numbers are read is in [assessment.md](assessment.md), "Owner's check on a real PS3".

## Frame rate

- The translated game's own work (no upload), measured in RPCS3 by the plan review: 19.1 ms per frame,
  so RPCS3 cannot run the loop at 60 frames a second; the game plays slower than upstream there.
- RPCS3 headless in the lanes container (x86-64 emulated on the owner's Mac, no screen; not the owner's RPCS3), the
  normal build: `breakout: frame time avg` 23.7 to 25.5 ms over 120 frames, about 70 shown and 50 skipped.
- The owner's RPCS3 and a real PS3: to be recorded by the owner's checks (ticket 026's report).
- Where the time goes, counted and estimated without a PS3: [assessment.md](assessment.md) (ticket 027).

## Lanes

- `switch-host` (agents, lanes container with devkitPro's volume): `tests/switch-host/xlat_breakout` builds and
  translates the patched game (`generate.sh`), then runs it on the host for 600 frames with the scripted pad of
  `input.h` (written for this project: the attract screen, - starts a game, the first ball is lost, the paddle moves
  left and then right under the ball, which breaks two bricks) and prints `frame <n> hash <FNV-1a 64>` for frames
  1, 150, 300, 450 and 600, the hash over the guest's 1280x720x4 bytes. The run takes about 3.5 s in the lanes
  container on the owner's Mac.
- `switch-ps3-emulator`: `tests/switch-ps3-emulator/breakout_frames` (the test build, 600 frames) prints the same
  lines, hashed on the PPU over the same guest bytes before conversion; its `.expected` is the same file as the
  switch-host one, so x86-64 and the PS3 (big-endian) agree bit for bit. The RPCS3 run takes about 28 s of the lane's
  60 s.
- `host`: `tests/host/nx_framebuffer_test.c` tests the upload's copy, the runtime's framebuffer wrappers and `itoa` on
  hand-made data. `big-endian`: `tests/big-endian/nx_framebuffer.c` checks on a big-endian CPU that the bytes
  stay in their order and that the remap word gives `0xAARRGGBB`.

## Privacy

As for Switch Hello: devkitPro's prebuilt newlib holds `__FILE__` strings with a developer's build paths, which reach
the generated C's data, so nothing built or generated from the game goes into the repo (the patched copy, the ELF,
its map, the generated C, the SELF, the PKG, a frame dump). Only the upstream source in `third_party/` (with its
licence and author notice, D18), the patch and the reference image of the game's own graphics are committed.
