# Hello PS3

Written by ticket 010. The first PS3 program of our own: it clears the screen every frame, draws the frame count in
the middle, prints it to the TTY and exits on START. It also set up the host lane (`bash tools/host-lane.sh`),
because it added the first portable C code.

## Build

Needs the PS3 SDK (`bash tools/ps3dev-setup.sh` once, then `source tools/ps3dev-env.sh` in each shell).

```
source tools/ps3dev-env.sh
make -C apps/hello          # hello.self
make -C apps/hello pkg      # hello.pkg and hello.gnpdrm.pkg
make -C apps/hello clean    # removes build/ and every output
```

Build outputs land in `apps/hello/` and are not committed; run `make clean` when you are done.

This package says version 01.00, "not handed over". One for the owner is made with `bash tools/package.sh hello`
([toolchain.md](toolchain.md), "Packages for the owner").

The **test build** is the same source with `HELLO_TEST_FRAMES=300`, which stops after 300 frames. The emulator
lane builds it from `tests/ps3-emulator/hello_frames/Makefile`, which includes `apps/hello/Makefile`. A
`HELLO_TEST_FRAMES` left in your environment also makes a test build: unset it for the real one. `make` does not
notice a changed `HELLO_TEST_FRAMES`: run `make clean` before building with a different value.

The code: `engine/src/segments.c` (portable C: which rectangles draw a number as seven-segment digits, tested on the
host by `tests/host/segments_test.c`), `engine/ps3/video.c` (RSX setup, double buffering, scissored clears; follows
PSL1GHT's `rsxtest` sample; shared with the other apps since 012, see [sprites-and-text.md](sprites-and-text.md))
and `apps/hello/source/main.c` (the loop, pads, exit).

## What it shows

A dark blue screen with the frame count in white seven-segment digits in the middle, each digit a tenth of the
screen tall. The count goes up by one per flip, so about 60 a second at 60 Hz; the last digit changes too fast to
read. The PS3 picks the first video mode the TV offers from 720p, 960x1080, 480 and 576 (720p first since 012); in
960x1080 the picture is stretched sideways, so the digits look about twice as wide as tall. That is expected. It prints `hello: start`, `hello: frame <n>` every 60 frames and `hello: done after <n> frames` to the TTY.

It exits when START is pressed on any of up to 7 pads, or when Quit Game is chosen from the PS button menu. A START
held at launch exits at once. A setup failure prints `hello: error <what>` (for example
`hello: error no usable video resolution`) and exits. CROSS does nothing (it is left for games). Nothing is drawn with shaders, text or
assets; the screen is only rectangle clears.

## RPCS3 on the Mac

RPCS3 installed with the PS3 firmware, as in the checklist in [rpcs3.md](rpcs3.md). Choose File > Boot (S)ELF / SELF
and pick `hello.self`. To install it as a game: File > Install Packages and pick `hello.pkg`, then start "Hello PS3"
from the game list. The TTY is in the log window's TTY tab, or in `~/Library/Caches/rpcs3/TTY.log`.

Agents run the program without a screen with `bash tools/rpcs3-run.sh apps/hello/hello.self 20`: it ends
`rpcs3: timeout` with frame lines in the TTY (the Null renderer draws nothing, and no input is possible).

## On a PS3 with HEN

Copy `hello.pkg` to the root of a FAT32 USB stick, enable HEN, then Package Manager > Install Package Files >
Standard, choose the package, and start "Hello PS3" from the Game column. If `hello.pkg` will not install, try
`hello.gnpdrm.pkg`. The packages embed the SDK's default `ICON0.PNG`, so they are shared privately, not published.

## Checklist

For the owner. The main session sends `hello.self`, and `hello.pkg` and `hello.gnpdrm.pkg` made with `tools/package.sh`,
in the chat; results go back in the chat.

1. **RPCS3 on the Mac:** File > Boot (S)ELF / SELF, `hello.self`. Expected: a dark blue screen with a white number
   in the middle that goes up by about 60 a second. Report: shown or not, and whether the digits look like digits.
2. **Exit in RPCS3:** press START on a controller (or the key mapped to Start under Configuration > Pads). Expected:
   the program ends and RPCS3 goes back to its game list. Report: ended or not.
3. **TTY in RPCS3:** the TTY tab (or `TTY.log`) shows `hello: start`, frame lines every 60 frames and
   `hello: done after <n> frames`. Report: the last line.
4. **Install in RPCS3:** File > Install Packages > `hello.pkg`, then start "Hello PS3". Report: installed and
   started, or the error.
5. **Real PS3 (only with HEN; otherwise write "skipped: no HEN"):** install `hello.pkg` as above, start it, check 1
   and 2 on the TV (exit with START and with PS button > Quit Game). Report: which package installed, what the
   screen showed, how it exited. Wide digits on a 1080 TV are expected (see What it shows). A blue screen with no
   digits points at the scissored clears; a black screen points at the colour mask: say which you see.
