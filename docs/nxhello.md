# Switch Hello

Written by ticket 025. The libnx hello world that ticket 024 translates (005's `tests/switch/hello`) runs on the PS3
as a PSL1GHT program, "Switch Hello" (`HBKR00025`). Its console text is drawn on screen with the engine's 8x8 font,
START stands in for the Switch's +, and + exits the program, as its source says. It is the first Switch program
that runs on the PS3 through the translator. Ticket 026 runs a third-party game the same way, drawing its own
frames: see [breakout.md](breakout.md).

## Build

Needs the PS3 SDK (`ps3dev-opt` at `/opt`) and devkitPro (the `devkitpro-opt` volume at `/opt/devkitpro`), so it
builds in the lanes container with both volumes (see [switch-toolchain.md](switch-toolchain.md), "The lanes"). The
C translated from the libnx program carries newlib's build paths and is never committed, and neither is anything
built from it, so build in a folder outside the repo whose Makefile includes the program's:

```sh
docker run --rm --platform linux/amd64 -v ps3dev-opt:/opt \
  --mount type=volume,src=devkitpro-opt,dst=/opt/devkitpro,volume-subpath=devkitpro \
  -v "$PWD":/src -w /src ps3-homebrew-lanes bash -c '
    source tools/ps3dev-env.sh
    mkdir -p /var/tmp/nxhello && echo "include /src/apps/nxhello/Makefile" > /var/tmp/nxhello/Makefile
    make -C /var/tmp/nxhello pkg    # nxhello.pkg and nxhello.gnpdrm.pkg ("Switch Hello", HBKR00025)'
```

This package says version 01.00, "not handed over". One for the owner is made with `bash tools/package.sh nxhello`
([toolchain.md](toolchain.md), "Packages for the owner").

The package is named after the folder make runs in (`nxhello.pkg` here). `make` alone gives `nxhello.self`;
`make clean` removes `build/` and every output. `DEVKITPRO` defaults to `/opt/devkitpro`; without devkitA64 there
the build stops with `nxhello: no devkitA64 at <path>: mount the devkitpro-opt volume ...`. Running make in
`apps/nxhello` itself also works, but then the generated C lands in `apps/nxhello/build/gen` (ignored by git):
run `make clean` there when you are done.

What the build does (`apps/nxhello/Makefile`):
1. Runs 024's `tests/switch-host/xlat_nxhello/generate.sh` into `$(CURDIR)/build/gen`: it builds the hello world with
   devkitA64 and translates it with `translator/recomp.py --nx-map` into `build/gen/nxhello.c`. This happens again
   when the hello world's source, `recomp.py` or `generate.sh` changes.
2. Compiles `apps/nxhello/source`, the portable engine (`engine/src`) and the PS3 video module (`engine/ps3`) with
   `ppu-gcc -std=c11 -O2 -Wall -Wextra -Werror` (`translator/runtime/guest.h` needs an ISO C mode), and Sprites and
   Text's shaders (`apps/sprites/shaders`, compiled with cgcomp; nothing is copied).
   `source/guest.c` is the only file that sees the runtime: it defines `RT_NX_HOST_HOOKS`, includes `runtime.c`,
   then includes `nxhello.c` with its `main` renamed `nxhello_guest_main`. `translator/runtime` and `build/gen` are
   on the include path only.

The **test build** is the same source with `NXHELLO_TEST_FRAMES=<n>`: + is held from the n-th `padUpdate` on (RPCS3
without a screen has no pad) and no frame times are printed. The `switch-ps3-emulator` lane builds it with n = 4
from `tests/switch-ps3-emulator/nxhello_frames/Makefile`.

## What it shows

![The reference image: white text on black, "hello from libnx" on row 1, "press + to exit" on row 2 and "frame 0" on row 4, in the top-left corner](images/nxhello-reference.png)

A text console of 80 columns by 45 rows, as libnx's default console on a 1280x720 screen: each character is the
engine's 8x8 font at scale 2 (16x16 pixels), white on black. The console is laid out on a fixed 1280x720 virtual
screen, which the sprite shader maps to the whole video mode (1280x720 in RPCS3 and on the owner's PS3). The
program prints `hello from libnx` and `press + to exit`, then, once per frame, moves the cursor to row 4 with
`ESC[4;1H` and prints `frame <n>`, so the counter counts in place.

The console (`apps/nxhello/source/console.c`, portable C, tested by `tests/host/nx_console_test.c`) handles
printable ASCII, `\n`, `\r`, wrapping after column 80, scrolling at row 45 and `ESC [ <row> ; <col> H` (1-based,
clamped); other escape sequences are consumed and ignored, as are other control bytes and bytes from 127 up. It
keeps its parser state between writes, so a sequence split across writes works.

The image above is `docs/images/nxhello-reference.png`, made in the lanes container by
`python3 tools/nxhello-reference.py draw docs/images/nxhello-reference.png` (the screen after frame 0).
`python3 tools/nxhello-reference.py check <screenshot.png>` compares an RPCS3 screenshot with it at 13,600 points:
every glyph pixel of rows 1 and 2 and the centre of every cell of the other rows, except row 4, the counter's.

## Controls

| Button | Action |
|---|---|
| START (any pad) | the Switch's +: the program leaves its loop and exits |
| PS button, Quit | the XMB's exit request: `appletMainLoop` returns false at its next call, and the program exits |

## TTY

Everything the program writes to its stdout also goes to the TTY, escape bytes included:
`hello from libnx`, `press + to exit`, then the frame lines with no newline between them. The PS3 side adds
`nxhello: frame time avg <us> us over 600 frames` every 600 frames (not in the test build; frame time is
`video_flip` to `video_flip`) and `nxhello: done after <n> frames` at exit, each after a newline. A setup failure
prints `nxhello: error <what>` and exits.

## What is translated and what is replaced

- **Translated:** the hello world's own code (`main.o`), by `translator/recomp.py --nx-map`, as in 024 (see
  [translator.md](translator.md), "libnx programs (024)").
- **Replaced by symbol:** its 7 libnx calls (`nx.c`) and its newlib calls (023's `libc.c`), as in 024. On the PS3,
  `nx.c` asks the program's host hooks (see [translator.md](translator.md), "Host hooks (025)"), which
  `apps/nxhello/source/main.c` defines:
  - `rt_nx_host_buttons` (`padUpdate`): `HidNpadButton_Plus` (bit 10) while START is held on any pad;
  - `rt_nx_host_running` (`appletMainLoop`): 0 after the XMB's exit request;
  - `rt_nx_host_present` (`consoleUpdate`): draws the console and flips one frame;
  - `rt_nx_host_exit` (`consoleExit`): nothing.
  Both `rt_nx_host_running` and `rt_nx_host_present` poll `sysUtilCheckCallback`.
- **The output hook:** `main.c` sets the runtime's `rt_out_hook` to feed the console, so every byte the program
  writes to stdout is drawn as well as printed.
- **Exit:** when the program's `main` returns, the runtime calls `exit`; the `atexit` handler prints the done line,
  waits for the RSX (no frame is drawn after it) and ends the pad.

Drawing follows Split-Screen's counter (016): the font atlas goes to RSX memory once, and two vertex buffers of
21,600 vertices (a full 80x45 grid) are used in turn, so the PPU never rewrites vertices the RSX may still read.
Guest memory stays little-endian inside the runtime; the console receives host bytes only, and vertices and texels
are the PPU's own big-endian values, which the RSX reads.

## Lanes

- `switch-ps3-emulator` (agents, in the lanes container with both volumes):
  `PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh`. Test `nxhello_frames` (built with
  `NXHELLO_TEST_FRAMES=4`) must print exactly `nxhello_frames.expected`: the two lines, the three frame lines and
  `nxhello: done after 3 frames`. The `ps3-emulator` lane never needs devkitPro.
- `host`: `tests/host/nx_console_test.c` tests the console.
- `switch-host`: 024's test, unchanged (the runtime's default hooks are 024's scripted pad).
- Ticket 026 adds `breakout_frames` to `switch-ps3-emulator` and `xlat_breakout` to `switch-host` (see
  [breakout.md](breakout.md)). 026's fifth host hook, `rt_nx_host_framebuffer`, has its own macro, so this program
  still defines only the four hooks above.

## Privacy

devkitPro's prebuilt newlib holds `__FILE__` strings with a developer's build paths, which reach the generated C's
data. Nothing built or generated from a libnx program goes into the repo: not the generated C, the ELF, the SELF,
the PKG, nor a screenshot's raw memory. The reference image and screenshots show only the project's font and the
program's own text.
