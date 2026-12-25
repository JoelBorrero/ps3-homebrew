# Input and Sound

Written by ticket 013. The engine reads up to 4 controllers, plays sound effects through a small software mixer,
and runs game logic in a fixed step that does not depend on the frame rate. Input and Sound shows all four pads and
plays a sound on a button, so the owner can check pads and sound in RPCS3 and on a PS3.

## Build

Needs the PS3 SDK (`bash tools/ps3dev-setup.sh` once, then `source tools/ps3dev-env.sh` in each shell).

```
source tools/ps3dev-env.sh
make -C apps/input          # input.self (compiles shaders/sprite.* with cgcomp)
make -C apps/input pkg      # input.pkg and input.gnpdrm.pkg ("Input and Sound", HBKR00013)
make -C apps/input clean    # removes build/ and every output
```

Build outputs land in `apps/input/` and `apps/input/build/` and are not committed; run `make clean` when you are
done. The build compiles `apps/input/source`, the portable engine code in `engine/src`, the PS3 video module in
`engine/ps3` and the PS3 pad and audio back ends and the ticker in `engine/ps3/extra`, with `-std=c11 -fasm -O2 -Wall -Wextra -Werror`,
and links `-laudio`. Only this app and Kart Racer compile `engine/ps3/extra`: the other apps do not link the audio library.
`-std=c11` (never `gnu11`) keeps GCC from fusing the mixer's float operations into multiply-adds; `-fasm` keeps
the `asm` keyword that PSL1GHT's headers use.

The folder is `engine/ps3/extra`, not `engine/ps3/io`: every app has `engine/ps3` in its include path, so a file
`engine/ps3/io/pad.h` would hide PSL1GHT's own `<io/pad.h>` from all of them.

The **test build** is the same source with `INPUT_TEST_FRAMES=300`: it stops after 300 frames, prints no pad, tick
or timing lines, shows `TICKS --` and `FRAME --.- MS`, and never opens the audio port. Instead it renders the mixer
into a 16-block buffer in RAM through `audio_ring_due`, with a simulated read index that advances 3 blocks a frame,
plays the high blip at frame 30 and reports whether it finished. The emulator lane builds it from
`tests/ps3-emulator/input_frames/Makefile`, which includes `apps/input/Makefile`.

The code:

| File | What |
|---|---|
| `engine/src/input.c` | button edges, pending presses (`input_take`), sticks (`input_stick`), the pad's button bytes (`input_from_pad`) |
| `engine/src/fixedstep.c` | fixed-step accounting in integers (`fixedstep_advance`, `fixedstep_alpha`) |
| `engine/src/mixer.c` | 8 voices, 10 loops, mixing, the audio ring (`audio_ring_due`), `synth_blip` |
| `engine/ps3/extra/pad.c` | pads 0 to 3 through `ioPadGetInfo` and `ioPadGetData` |
| `engine/ps3/extra/audio.c` | the audio port: open, pump once a frame, close |
| `engine/ps3/extra/ticker.c` | a thread that calls a function again and again, with a lock (Kart Racer's audio; not used here) |
| `apps/input/source/main.c` | the panels, the logic step, the sounds, timing, TTY, exit |

Host tests: `tests/host/input_test.c`, `fixedstep_test.c`, `mixer_test.c`; big-endian: `tests/big-endian/mixer_bytes.c`
(the blips and a mix give the same checksums on both byte orders); emulator: `tests/ps3-emulator/input_frames`.

## What it shows

Four panels in the 4-viewport layout of Split-Screen (1280x720, 4-pixel grey dividers), player 1 top-left, 2
top-right, 3 bottom-left, 4 bottom-right. Each panel shows, in the 8x8 font at scale 2:

```
P1 CONNECTED
L -1000 0
R 0 1000
CROSS L1 START
```

`P<n>` and `CONNECTED` or `NO PAD` (grey text when no pad), the left and right stick values (x then y, -1000 to
1000, y down positive, 0 in the dead zone), and the names of the held buttons, wrapped at 36 characters. A 16x16
square in the player's colour (red, blue, green, yellow) starts in the middle of the panel; the D-pad moves it 4
pixels per logic step and the left stick by up to 4 pixels per step, scaled by the stick's value. It stays inside
the panel. The top-left corner of the screen shows `TICKS <n>   FRAME 16.7 MS`: logic steps since start, and the
average of the last 30 frame times.

TTY: `input: start`, `input: audio port open` (or `input: error audio <call> <code>`), `input: pads <n>` when the
number of connected pads changes, `input: frame <n>` every 60 frames, `input: ticks <t> frames <f> dropped <d>`
every 600 frames, `input: audio underruns <n>` every 600 frames when the port is open, `input: sound <player> <x|o>`
per sound, `input: done after <n> frames`.

## Controls

| Button | Does |
|---|---|
| D-pad, left stick | move the player's square |
| X (CROSS) | high blip |
| O (CIRCLE) | low blip |
| SELECT and START held together, any pad | exit (START alone is shown like any other button) |
| PS button menu, Quit | exit |

Every button shows its name while held. Pads 0 to 3 are players 1 to 4; higher pads are ignored. A pad pulled out
with a button held fires no release; one plugged in with a button held fires that press.

## Sound

The port's read index gives only the block number modulo 16, so a frame that stalls for more than about
85 ms usually looks like a normal or full ring: the 14 blocks already written play again and the stall is not
counted in `input: audio underruns` (about 1 stall in 16 is). A clock-based count is in the backlog.

Both sounds are made at start by `synth_blip`, our own code, from integers only: a square wave whose frequency
slides linearly while its amplitude fades linearly to 0. X: 0.15 s, 880 to 440 Hz. O: 0.25 s, 220 to 110 Hz. Both
at 48,000 Hz, gain 160 of 256, panned by player (P1 -192, P2 -64, P3 64, P4 192 of -256 to 256). No sound file is
read.

The mixer has 8 voices and steals none: a ninth sound while 8 play is skipped. Per voice,
`l = gain * (256 - pan) / 512` and `r = gain * (256 + pan) / 512`; each sample adds `s * l` and `s * r` to `int32_t`
sums, clamped to `[-32768 * 256, 32767 * 256]`, and each output is `(float)sum / (32768.0f * 256.0f)`.

The mixer also has 10 loops, for sounds that go on, like Kart Racer's engines and music (this app uses none). A loop has a pitch, a gain and a pan. A new
setting is reached in a glide of 1,024 samples (21 ms), so that nothing clicks. Between two samples of a loop the mixer takes the straight line. A silent
loop stands still and costs nothing. A loop never takes a voice.

The audio port has 16 blocks of 256 stereo frames (5.3 ms each). Once per frame the app reads the port's read index
and writes the blocks from the next unwritten one up to 14 blocks ahead of the reader (75 ms), never the block being
read. Frames up to about 70 ms long play without gaps. When the reader reaches a block not yet written (an
underrun), writing restarts just ahead of it and the count shown every 600 frames goes up.

**RPCS3 without the firmware cannot open audio:** `audioInit` fails with `80010002` (`CELL_EINVAL`), so the app
prints `input: error audio audioInit 80010002` and runs without sound. The emulator lane therefore simulates the
port; the real port is checked by the owner in RPCS3 with the firmware installed (and on a PS3).

## Timing

Logic runs at 60 steps per second through `fixedstep`: time is kept as an exact remainder (`acc += dt_us * 60`,
one step costs 1,000,000), so 10 seconds are exactly 600 steps at any frame rate. At most 5 steps run per frame;
more due at once are dropped (counted in `dropped`), keeping the fraction of a step. A gap longer than 10 s counts as
10 s, and a clock going backwards as no time. Pads are read once per frame; presses and releases wait in pending
masks until a logic step takes them, so a press on a frame that runs no step is not lost.

The clock is the time base: `now_us = (ticks / freq) * 1000000 + (ticks % freq) * 1000000 / freq`, with `freq` from
`sysGetTimebaseFrequency()` (80 MHz in RPCS3, 79.8 MHz on a PS3), without overflow or rounding drift.

## Checklist

For the owner (from the plan's "Checks for the owner"):

The package is made with `bash tools/package.sh input` ([toolchain.md](toolchain.md), "Packages for the owner").

1. Install `input.pkg` in RPCS3 and start Input and Sound: four panels, P1 `CONNECTED`, the others `NO PAD`, `TICKS`
   counting up.
2. On P1, each button shows its name while held; the D-pad and the left stick move the square; the stick values
   change and read 0 at rest.
3. Sound (RPCS3 with the firmware installed; the TTY prints `input: audio port open`): X plays a short high falling
   blip, O a lower longer one, from the left for P1; quick repeated X presses overlap without crackles or gaps;
   `input: audio underruns` stays 0.
4. Timing: after a minute the `input: ticks <t> frames <f>` lines show about 60 ticks per second of running time,
   and `dropped 0`.
5. SELECT and START together exit to the game list; the TTY ends `input: done after <n> frames`.
6. Four pads: each panel shows `CONNECTED` and reacts only to its own pad; `input: pads <n>` as pads come and go.
7. Real PS3 (when HEN is available): checks 1 to 6 with real controllers.
