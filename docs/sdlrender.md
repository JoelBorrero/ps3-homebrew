# SDL2 render test

Written by ticket 034; ticket 035 added a second program, `sdlview` (see "The view test program"), ticket 036 a third,
`sdlsurface` (see "The surface test program"), ticket 037 a fourth, `sdlinput` (see "The input test program"), with
the PS3's pads and clock (see "Pads and time"), ticket 038 a fifth, `sdlaudio` (see "The audio test program"), with
its sound (see "Sound"), ticket 039 a sixth, `sdlfiles` (see "The files test program"), with files of its own (see
"Files"), ticket 041 a seventh, `sdlsave` (see "The save test program"), with files it saves (see "Saved files"), ticket 042
an eighth, `sdlcolours` (see "The colour test program"), for the frames that the RSX scales, and ticket 048 a ninth, `sdlwindow` (see
"The window test program"), for windows of other sizes.
`tests/switch/sdlrender` is an SDL2 program written for this project. It is built with devkitA64 and devkitPro's SDL2
portlib, translated to C by `translator/recomp.py`, and runs on the PS3 as a PSL1GHT program, "SDL2 render test"
(`HSDL00034`). SDL2's own code is never translated: the program's SDL calls go to the runtime's wrappers
(`translator/runtime/sdl.c`), whose software renderer draws each frame into an RGBA buffer of the window's size. The PS3 side
shows it with the RSX, as Switch Breakout does (see "How a frame reaches the screen"). The wrappers and
the renderer's rules are in [translator.md](translator.md), "SDL2 video and render (034)", "SDL2 render part 2
(035)", "SDL2 surfaces (036)", "SDL2 events, controllers and timers (037)", "SDL2 audio (038)", "SDL2 files and images
(039)", "Files (041)", "The picture hook (042)" and "SDL2 windows (048)".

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

## The view test program

`tests/switch/sdlview/source/main.c` (ticket 035) calls the 15 functions of "SDL2 render part 2 (035)". It prints what
`SDL_QueryTexture` and `SDL_GetRendererOutputSize` give, some of their pointers NULL. Each of its 120 frames, animated
only by the frame number, has:
- a target texture drawn again: a background and an outline, then a panel under a scale and a clip rect;
- turned and flipped copies: 0, 90 and in-between angles, a centre off the middle, one partly off the screen, one with
  a colour mod and an alpha mod, one at an uneven scale;
- blended polylines (one closed) and outlines, a fan of lines, points at scale 1 and at an uneven scale;
- a viewport with a clip rect sliding through it;
- the target texture copied to the screen, scaled, straight and turned;
- a 640x480 logical size, tinted, so that the bars at both sides show.

Some `int` arguments reach SDL in registers whose upper halves are not clean. At the end it destroys the target texture
while it is the render target. The same app builds it, as "SDL2 view test" (`HSDL00035`), with
`SDLRENDER_PROGRAM=sdlview`.

## The surface test program

`tests/switch/sdlsurface/source/main.c` (ticket 036) calls the 14 functions of "SDL2 surfaces (036)". It checks the
offsets of `SDL_Surface` and `SDL_PixelFormat` when it is compiled, and prints the public fields of an `ARGB8888` and an
XRGB8888 surface and of their formats, a clipped blit's rect and a lock count. Each of its 120 frames, animated only by
the frame number, has:
- a 320x180 XRGB8888 canvas filled again, then drawn on with blits: a gradient picture written through `pixels`,
  blended, tinted, more and more see-through and partly off each side; and balls with a colour key, one from ABGR8888
  and one from XBGR8888;
- a ticker that scrolls by a blit onto itself;
- textures made from the canvas, the picture, both balls and a label made for that frame only, copied to the screen and
  destroyed.

Some arguments reach SDL in registers whose upper bits are not clean. It is built with `-fno-tree-vectorize`: GCC's
vectoriser scales a rect's two sides with `ADD` and `SHL` (vector, `2S`), which the translator did not support before 051. The same app
builds it, as "SDL2 surface test" (`HSDL00036`), with `SDLRENDER_PROGRAM=sdlsurface`.

## The input test program

`tests/switch/sdlinput/source/main.c` (ticket 037) calls the 37 functions of "SDL2 events, controllers and timers
(037)". It checks the offsets of `SDL_Event` when it is compiled, and prints what the subsystem, time and queue calls
give, then every event it polls, one line each: `event <frame> <name> which <n>` and ` button <n>` or ` axis <n> value
<n>`, `event <frame> user <code>` or `event <frame> quit`. Each frame shows:
- for each of the first two controllers, its buttons (green when pressed), its triggers as bars and its sticks;
- under them the joystick's 28 buttons as a row, and its first axis as a bar;
- a bar that `SDL_GetTicks` moves.

It runs until `SDL_QUIT`. The lanes give it the pad script and the quit request of
`tests/switch-host/xlat_sdlinput/input.h`, which depend only on the number of frames shown: every button of the first
pad, both its sticks slowly and in jumps, a second pad plugged in late and pulled out with a button held, and the quit
after 120 frames. It is built with `-fno-tree-vectorize`, as `sdlsurface` is. The same app builds it, as "SDL2 input
test" (`HSDL00037`), with `SDLRENDER_PROGRAM=sdlinput`.

## The audio test program

`tests/switch/sdlaudio/source/main.c` (ticket 038) calls the 22 functions of "SDL2 audio (038)". It checks the offsets of
`SDL_AudioSpec` when it is compiled, starts with `SDL_INIT_EVERYTHING`, and plays three tones of its own, triangle waves
made in integers, 40 frames each:
- a callback device, 44,100 Hz, mono, `AUDIO_S16SYS`, 1,024 samples: a low tone with a higher one mixed over it, louder
  and louder; paused from frame 14 to 19;
- a queue device, 48,000 Hz, stereo, `AUDIO_F32SYS`: a tone a side, topped up to 100 ms;
- `SDL_OpenAudio`, 22,050 Hz, mono, `AUDIO_U8`: a tone that fades, paused twice.

It prints what the calls give, some states and queued sizes, and how often its callbacks ran, and draws the level of
every frame so far as a bar, a colour for each part. It ends after 120 frames, or when it is asked to quit. It is built
with `-fno-tree-vectorize`, as `sdlsurface` is. The same app builds it, as "SDL2 audio test" (`HSDL00038`), with
`SDLRENDER_PROGRAM=sdlaudio`.

In the lanes the sound device is `tests/switch-host/xlat_sdlaudio/audio.h`: it takes samples at the virtual clock's speed
and prints, at each close, `audio <n> frames <f> loud <k> hash <16 digits>`: the frames written, those with a side beyond
1,000, and the FNV-1a 64 of all samples as little-endian bytes. x86-64 and the PS3 must give the same three lines.

## The files test program

`tests/switch/sdlfiles/source/main.c` (ticket 039) calls the 33 functions of "SDL2 files and images (039)", some through
libnx's `romfsInit` and `romfsExit` and SDL's `SDL_LoadBMP` and `SDL_LoadWAV` macros. Its files come from
`tests/switch/sdlfiles/assets.py <folder>`, which makes 14 original ones from integers, the same bytes every run: pictures
of 1, 4, 8, 24 and 32 bits, three sounds, a text, some numbers and four damaged files. None is committed. It checks the
offsets of `SDL_RWops.type`, `SDL_Palette` and `SDL_AudioSpec` when it is compiled, and prints:
- the text, numbers in both byte orders, and what streams over memory give;
- what missing files give: a wrong name, a folder, a file used as a folder, a wrong letter case, a doubled slash, modes that
  write, paths outside `romfs:`; and damaged ones;
- the spec, length and FNV-1a 64 hash of each sound, and the size, format and hash of each picture (`w * bytes` of each row).

Then it shows the pictures for 120 frames while a two-second tune plays from a queue: a canvas of hills with balls blitted
on, the hills again, converted and with an alpha mod, a stamp, tiles whose palette changes every frame, a ball with a
colour key that moves, and a glowing square that slides over it. The same app builds it, as "SDL2 files test"
(`HSDL00039`), with `SDLRENDER_PROGRAM=sdlfiles`.

## The save test program

`tests/switch/sdlsave/source/main.c` (ticket 041) calls the 17 stdio functions of "Files (041)" and SDL's streams on files. It
checks newlib's size of `FILE` and the place of its flags when it is compiled. The first run finds no files. It prints what the
calls give, and saves five:
- `scores.txt`, a text, read back by lines, with `feof`, `ferror` and `clearerr`;
- `art/deep/picture.bin`, 1,024 bytes of every value, written with SDL out of order, with one byte put right by `fopen`;
- `notes.txt`, made with `wx` and grown with `a` and `a+`;
- `left/open.txt` and `left/stream.bin`, never closed, so the program's end saves them.

It prints `saved <name>: <n> bytes, hash <16 digits>` for each, from the bytes it meant to write. A run that finds files prints
`found <name>: ...` instead, from the bytes it reads. Both then draw the picture's bytes as squares for 120 frames.

The switch-host test gives it a folder of its own under `$TMPDIR` or `/tmp`, runs it twice in two processes and compares the
second run's `found` lines and frames with the first one's. In RPCS3 the lane runs it once; ticket 041's `checks.sh` runs it twice
on one folder. The same app builds it, as "SDL2 save test" (`HSDL00041`), with `SDLRENDER_PROGRAM=sdlsave`.

## The colour test program

`tests/switch/sdlcolours/source/main.c` (ticket 042) only clears the screen and copies one small texture to it: the kind of frame that the
RSX scales. It is the check for the eye of what no lane can see. A 47x50 texture, whose rows are no multiple of 64 bytes, holds a grey
panel with five squares, each with its name beside it: `RED`, `GREEN`, `BLUE`, `WHITE` and `BLACK`, all pure. It is drawn 10 times wider and
12 times higher, 470x600, and moves by 3 pixels across and 1 down or up a frame. The background goes slowly from amber (200, 140, 0) to
raspberry (200, 40, 80) and back, so its red is always far above its blue.

For 3 seconds the RSX scales the frames. Then, for 3 seconds, the program also fills a small white square in the bottom left corner,
which makes the software renderer draw the whole frame; and so on. **So the white square tells which way a frame came**, and nothing
else may change when it comes or goes. It runs until it is asked to quit. The same app builds it, as "SDL2 colour test" (`HSDL00042`),
with `SDLRENDER_PROGRAM=sdlcolours`.

## The window test program

`tests/switch/sdlwindow/source/main.c` (ticket 048) goes through six windows, for ever:

| Part | Window |
|---|---|
| 1 | 640x480, from the start |
| 2 | 800x600 |
| 3 | 1280x720, with a yellow disc on squares: one scaled copy, which the RSX scales (042) |
| 4 | `SDL_WINDOW_FULLSCREEN` from 640x480, which gives 1280x720 |
| 5 | `SDL_WINDOW_FULLSCREEN_DESKTOP`, 1920x1080 |
| 6 | 320x240 with a logical size of 160x120 |

All but the third show a white frame one pixel wide on the window's edge, a grid, a yellow circle, the window's size in digits and a red
square that moves a pixel a frame. So a cut edge, a wrong pitch or a wrong size shows at once. In the first round a window stays for 15
frames, which is what the lanes play; from then on for 180, 3 seconds or more. The program prints the display's modes, and for each part
the window's size, output size, flags and mode, and the size events. It runs until it is asked to quit. The same app builds it, as "SDL2
window test" (`HSDL00048`), with `SDLRENDER_PROGRAM=sdlwindow`.

**What to look for.** The white frame touches all four edges of the screen in every part. The circle is round in parts 4 and 5, and wider than
high in the 4:3 windows, 1, 2 and 6: they are stretched. With `SDLRENDER_KEEP_SHAPE=1` it is round in all of them, with a black bar at each
side in 1, 2 and 6.

## How a frame reaches the screen

`source/main.c` has the runtime's three hooks for a frame ([translator.md](translator.md), "The picture hook (042)" and "SDL2 windows
(048)"), and `apps/breakout/source/frame.c` draws the three kinds with the RSX:
- **a whole frame** (`frame_upload`, `frame_draw`): the 1280x720 picture is copied into a texture in the RSX's memory, 3.7 MB, and
  drawn over the whole screen;
- **a picture** (`frame_picture`): the small picture is copied, at most 0.9 MB (77 KB for a 160x120 one), the screen is cleared with the
  background colour and one quad is drawn over the picture's box, with nearest sampling. The RSX does the scaling;
- **a window's frame** (`frame_window`): the frame of a window that is not 1280x720 is copied, at most 8.3 MB, and drawn where
  `picture_window` says.

**A window of another size fills the screen.** A 4:3 window is stretched to 16:9. That is a reading of libnx's source, whose windows have the
scaling mode "fit to layer"; nobody has seen it on a Switch. `SDLRENDER_KEEP_SHAPE=1`, an argument or environment variable of make,
builds a program that keeps the window's shape instead, with black bars; for the owner,
`bash tools/package.sh sdlwindow SDLRENDER_KEEP_SHAPE=1`. The default is chosen in one place, `PICTURE_KEEP_SHAPE` in
`source/picture.h`. The sampling is nearest when each of the window's pixels covers a whole number of the screen's, such as 640x360 on
720p or 1080p, and linear otherwise: with nearest, some lines would be thicker than others.

No pixel is converted: the texture's remap puts R, G, B, A in their places ([breakout.md](breakout.md), "How a frame reaches the
screen"). There are two textures, each with room for 1920x1080, and two vertex buffers, and one count of frames picks them in turn for all kinds, so the PPU
never rewrites texels or vertices that the RSX may still read.

`source/picture.c` has the arithmetic, without PS3 calls: the background's word, the pitch, the quad's corners, the remap word, the box of a window and the
copy of the rows. `tests/host/picture_test.c`, `sdl_window_test.c` and `nx_framebuffer_test.c` test it, also on a big-endian CPU. What the lanes do **not** show
is anything the RSX draws: the remap, the sampling, the pitch, the vertices and the two buffers in turn. Headless RPCS3 draws nothing.

## Pads and time

`source/main.c` defines the runtime's other host hooks too (`guest.c` has the defines), for all nine programs. In the
normal build:
- `rt_nx_host_running`, which SDL's pump asks, polls the sysutil callback itself and gives 0 once the XMB asked the
  program to quit. So a program that waits for events without drawing can be closed.
- `rt_sdl_host_pad`: `ioPadInit(7)` runs before the program. The hook keeps each pad's last data, uses it when
  `ioPadGetData` gives a `len` of 0 (nothing new), and forgets it when the pad is unplugged. The 8th pad is never
  plugged in.
- `rt_sdl_host_ns`: the time base, `t / f * 10^9 + t % f * 10^9 / f`, which does not overflow.
- `rt_sdl_host_delay`: `sysUsleep`, with `sysUtilCheckCallback` after each 100 ms slept in total, across calls, so that
  the system is answered during a long delay, also when the runtime makes it of 10 ms pieces (038).

`source/padmap.h` converts a pad, without PS3 calls (`tests/host/sdl_padmap_test.c` tests it on the host):

| PS3 | Switch | SDL controller |
|---|---|---|
| Cross, Circle, Square, Triangle | B, A, Y, X | A, B, X, Y |
| L1, R1, L2, R2 | L, R, ZL, ZR | shoulders, triggers |
| L3, R3 | stick clicks | stick clicks |
| START, SELECT | +, - | start, back |
| the D-pad | the D-pad | the D-pad |

A stick goes through the engine's dead zone (`input_stick`: raw 104 to 152 is 0, the ends are -1000 and 1000), times
32767 / 1000.

The test build takes the pads and the quit request from the script instead, and keeps the runtime's virtual clock.

## Sound

`source/audioport.c` defines the four `rt_sdl_host_audio_*` hooks in the normal build: one audio port of 2 channels and 16
blocks of 256 frames (5.3 ms each) at 48,000 Hz, opened as Input and Sound's is ([input.md](input.md), "Sound").
- If a call fails, the port is not opened, one line `sdlrender: error audio <call> <code>` goes to the TTY, and the
  program's open fails: it goes on without sound. RPCS3 without the firmware does that.
- The runtime asks at each service point how many frames to write. The answer is every block from the next unwritten one
  up to 14 ahead of the reader's (74.7 ms), never the one being read, as `audio_ring` (`engine/src/mixer.c`) says.
- The port's read index is only known modulo 16 blocks (85.3 ms). So if more than 74 ms passed since the last ask, the
  ring starts again just after the reader, whatever the index says, and so it does if the reader is found past the last
  block written. Until then the port has played its old blocks again: a program that makes no SDL call that serves the
  sound for that long is heard repeating itself (decision D25). `sdlrender: audio closed after <n> gaps` tells how often.
- A program that ends without closing its device leaves the port playing; an `atexit` stops and closes it.

`source/audioblocks.h` has the arithmetic, without PS3 calls (`tests/host/sdl_audioblocks_test.c` tests it with a
simulated reader, also on a big-endian CPU): the due blocks, a cursor in them, for writes may end anywhere, and each sample
as a float, `v / 32768`.

The test build compiles none of it and uses the lanes' simulated device: headless RPCS3 has no audio port.

## Files

`source/main.c` defines `rt_sdl_host_file` in both builds: a program's `romfs:/` is a folder named `romfs`.
- The folder is next to the program, as `argv[0]` gives it: `/app_home/romfs` for a `.self` in RPCS3. Without an `argv[0]`, or if
  it has no `/`, it is `/dev_hdd0/game/<APPID>/USRDIR/romfs`, where the package installs it.
- When the program asks for its first file, the normal build prints `sdlrender: files in <folder>` on the TTY, with
  ` (assumed: argv[0] has no folder)` in the second case.
- `source/romfs.h` reads a file with `fopen` and `fread`, without PS3 calls; the switch-host test uses it too, and
  `tests/host/romfs_test.c` tests it. A file or folder that is not there, a file used as a folder and a folder are missing
  files (`ENOENT`, `ENOTDIR`, `EISDIR`); any other error, and more than 64 MiB, stop the program.

`generate.sh` makes the program's files in `build/gen/romfs`, and the Makefile copies them to `romfs/` next to the `.self`, and
to `build/pkgfiles/USRDIR/romfs`, which `PKGFILES` puts in the package. A program without an `assets.py` has no such folders,
and its package is as before. To run the `.self` elsewhere, copy `romfs/` with it.

## Saved files

`source/main.c` defines the runtime's `rt_host_save_*` hooks in both builds: what a program saves is in a folder named `save`,
next to the program, found as `romfs` is. Installed, that is `/dev_hdd0/game/<APPID>/USRDIR/save`. The folder is made at the first
save, and deleting the game from the XMB deletes it. `make clean` leaves the one next to a `.self` alone.

The normal build prints, on the TTY:
- `sdlrender: saves in <folder>`, once, when the program first opens, saves or removes such a file;
- `sdlrender: <file> was not saved (<n> bytes)`, for each save that fails.

`source/saves.h` is the store, plain C without PS3 calls. **Stopping the program at any point of a save leaves the whole old file
or the whole new one.** PSL1GHT's `rename` does not replace a file in RPCS3 (it gives `EEXIST`), so a save of `x` is:
1. `x.ps3new` is deleted if it is there, then written whole: `fwrite`, `fflush`, `fsync`, `fclose`, each result checked;
2. if `x` is there, `x.ps3old` is deleted if it is there, and `x` becomes `x.ps3old`;
3. `x.ps3new` becomes `x`. If that fails, `x.ps3old` becomes `x` again, and the save fails;
4. `x.ps3old` is deleted. If only this fails, the save is good, and the next one deletes it.

A read takes `x`, or `x.ps3old` when `x` is missing: only a stop between 2 and 3 leaves it so. `x.ps3new` is never read. A
`remove` deletes `x.ps3new`, then `x.ps3old`, then `x`. If one of the three names is a folder, a save fails and touches
nothing.

**A power cut is not tested, and not promised.** Whether a real PS3 keeps the order of these steps on its disk is not known.

`tests/host/saves_test.c` tests it on real files, twice, with the host's `rename` and with one that never replaces a file: every
call of a save and of a `remove` fails once, and the program is stopped before each once. `tests/ps3-emulator/saves_disk` runs the
same file in RPCS3, on its disk.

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

`make -C <folder> pkg SDLRENDER_PROGRAM=sdlview` builds the view test program instead, `=sdlsurface` the surface
test program, `=sdlinput` the input test program, `=sdlaudio` the audio test program, `=sdlfiles` the files test
program, `=sdlsave` the save test program, `=sdlcolours` the colour test program and `=sdlwindow` the window test program. `=starfall` builds a game, Starfall (040): use `apps/starfall/Makefile`, which includes this one, and see
[starfall.md](starfall.md). `=capture` builds Capture the Flag (053) in the same way, with `apps/capture/Makefile`: see [capture.md](capture.md).
`=hydra` builds Hydra Harmonics (060) in the same way, with `apps/hydra/Makefile`: see [hydra.md](hydra.md).
`=fjordrally` builds Fjordrally (062) in the same way, with `apps/fjordrally/Makefile`: see [fjordrally.md](fjordrally.md).
`=mallard` builds Mallard (063) in the same way, with `apps/mallard/Makefile`: see [mallard.md](mallard.md).
The default is `sdlrender`, and any other name stops the build. The
objects are not rebuilt when it changes: use another folder, or run `make clean` first. Each program has its own title,
`APPID` and `CONTENTID`, so all the packages can be installed.

This package says version 01.00, "not handed over". One for the owner is made with `bash tools/package.sh sdlrender`
([toolchain.md](toolchain.md), "Packages for the owner").
The other programs go by their own names there, such as `sdlview`.

The package is named after the folder make runs in. `make` alone gives the SELF; `make clean` removes `build/`, `romfs/` and
every output, but not `save/`. Without devkitA64 at `DEVKITPRO` the build stops with `sdlrender: no devkitA64 at <path>: ...`.

What the build does (`apps/sdlrender/Makefile`), with `sdlrender` as the program (the others have the same steps
under their own names, `sdlfiles` also those of "Files"; Starfall is made from `third_party/starfall`, its patch and its
port's Makefile instead of a folder of `tests/switch`, Capture the Flag from `third_party/capture` and `ports/capture`, Hydra Harmonics from
`third_party/hydra`, `ports/hydra` and `ports/libdragon`, and Fjordrally from `third_party/fjordrally` and `ports/fjordrally`. Mallard is made as Hydra Harmonics):
1. Runs `tests/switch-host/xlat_sdlrender/generate.sh` into `$(CURDIR)/build/gen`: it copies `tests/switch/sdlrender`
   to `build/gen/src`, builds it with devkitA64, copies the ELF and map to `build/gen/sdlrender.elf` and
   `build/gen/sdlrender.map`, checks that `recomp.py --stats` reports `unsupported: 0` and translates it with
   `recomp.py --nx-map` into `build/gen/sdlrender.c`. This happens again when the program's source or Makefile,
   `recomp.py` or `generate.sh` changes.
2. Compiles `apps/sdlrender/source`, the portable engine (`engine/src`), the PS3 video module (`engine/ps3`), and Switch
   Breakout's frame upload, `apps/breakout/source/frame.c`, named with `vpath` (its `main.c` and `guest.c` are not built), with
   `ppu-gcc -std=c11 -O2 -Wall -Wextra -Werror`, and Sprites and Text's shaders (`apps/sprites/shaders`).
   `source/guest.c` is the only file that compiles the runtime: it defines the host hooks' macros, includes
   `runtime.c`, then `sdlrender.c` with its `main` renamed `sdlrender_guest_main`.

`source/main.c` sets up video and the frame upload, then runs the program. Its three hooks draw each
presented frame; `video_flip` waits for the previous flip, so the program
shows one frame per display frame and quits after its 120 frames, printing
`sdlrender: done after 120 frames` on the TTY. `sdlinput`, `sdlcolours`, `sdlwindow` and the games go on until the XMB asks them to quit. The games'
builds also print how long their frames take ([starfall.md](starfall.md), "The time lines").

The **test build** is the same source with `SDLRENDER_TEST_FRAMES=120`: it also prints `frame <n> hash <FNV-1a 64>`
at `tests/switch-host/xlat_sdlrender/frames.h`'s checkpoints (frames 1, 2, 30, 60 and 120, over the picture's
bytes) and `frames <n>` at exit, as the switch-host test does. The `switch-ps3-emulator` lane builds it
from `tests/switch-ps3-emulator/sdlrender_frames/Makefile`; its expected file is the same file as
`tests/switch-host/xlat_sdlrender.expected`. `tests/switch-ps3-emulator/sdlview_frames` does the same for `sdlview`,
against the same file as `tests/switch-host/xlat_sdlview.expected`, `sdlsurface_frames` for `sdlsurface`,
`sdlinput_frames` for `sdlinput`, `sdlaudio_frames` for `sdlaudio`, `sdlfiles_frames` for `sdlfiles` and `sdlsave_frames` for `sdlsave`.
`starfall_frames` (`SDLRENDER_TEST_FRAMES=780`) does it for Starfall, with the pads, the checkpoints and the end of
`tests/switch-host/xlat_starfall/script.h` in place of `input.h`'s and `frames.h`'s. `sdlcolours_frames` (400 frames) does it for
`sdlcolours`, with `tests/switch-host/xlat_sdlcolours/script.h`. When a frame comes through the picture hook, the test build makes the
1280x720 picture from it in plain C (`picture_compose`), at the checkpoints only, and hashes that. `sdlwindow_frames` (90 frames) does it for `sdlwindow`, with
`tests/switch-host/xlat_sdlwindow/script.h`; a window's hash line also names its size, unless that is 1280x720. `capture_frames` (889 frames) does it for
Capture the Flag, with `tests/switch-host/xlat_capture/script.h`, and `hydra_frames` (900 frames) for Hydra Harmonics, with
`tests/switch-host/xlat_hydra/script.h`, and `fjordrally_frames` (785 frames) for Fjordrally, with
`tests/switch-host/xlat_fjordrally/script.h`. `mallard_frames` (420 frames) does it for Mallard, with `tests/switch-host/xlat_mallard/script.h`.
For Starfall, `sdlcolours`, `sdlwindow`, Capture the Flag, Hydra Harmonics, Fjordrally and Mallard
it also counts the picture hook's frames: with fewer than 780, 220, 15, 889, 900, 785 and 420 it prints an error line at exit, and the test fails.

## Looking at it

Optional, not a lane: install `sdlrender.pkg` in RPCS3 on the Mac (File, Install Packages/Raps/Edats) and boot it. The
picture shows a scaled gradient texture with a small square moving across it, a blended texture sliding down, blended
rectangles and a yellow strip at the bottom, all under a blue tint that thickens over the 120 frames. The view test
program shows turning textures, thin lines and outlines, and a white frame around the middle 960 columns, with a darker
bar at each side. The surface test program shows a large green canvas with coloured pillars, gradient discs, orange and
light blue balls (the blue ones with magenta corners, where the X byte is not the key's) and a scrolling strip, and
beside it the disc and the balls again, with no magenta. The input test program shows two dark panels with grey buttons,
which react to the first two pads, and a purple bar sliding below. Close it from the XMB (the PS button). The audio test
program plays three tones in turn, for two seconds in all, and shows their levels as blue, green and orange bars; the sound
needs the firmware installed in RPCS3, or a PS3. The files test program shows
hills with four orange balls, the hills again, a stamp with a diamond, tiles that change colour and a ball under a
see-through square that slides over it, and plays a tune for two seconds. If it ends at once, without a picture, it did not
find the package's `romfs` folder: the TTY names the folder it used. The save test program shows a board of coloured squares that
moves up a row a frame, the same each time it is started; from the second time on, the TTY has five `found` lines. For the colour and the window test programs, see their sections.
