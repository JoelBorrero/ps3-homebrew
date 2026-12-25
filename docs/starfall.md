# Starfall

Written by ticket 040; ticket 041 saves the high score, and ticket 042 lets the RSX scale the picture. Starfall, an open-source space shooter in C and SDL2 (MIT,
`third_party/starfall/` at commit `f4f8f10`), is built for the Switch with devkitA64 and devkitPro's SDL2, translated to
C by `translator/recomp.py` and runs on the PS3 as "Starfall" (`HSTF00040`), with a PS3 controller and sound. It is the
first SDL2 game not written for this project to go through the translator. The game makes all its pictures and sounds in
code, so it comes with no files.

SDL2's own code is never translated: the game's SDL calls go to the runtime's wrappers, and the program around them is
`apps/sdlrender`'s ([sdlrender.md](sdlrender.md)), which `apps/starfall/Makefile` includes.

## Controls

| PS3 | Switch, by position | What it does |
|---|---|---|
| D-pad or left stick | the same | moves the ship |
| Cross or Circle | B or A | fires while held; on the title, starts the game |
| START | + | title: starts; in the game: pauses and goes on; game over: back to the title |
| SELECT | - | on the title only: quits |

Every plugged-in controller plays the same ship: a press counts from any of them, and what they hold is added up.
Pulling a controller out only lets its buttons go. The press that starts a game does not fire until it is let go
(upstream's rule).

The high score is saved when a game ends with a new one, and the title shows it the next time. It is upstream's own code and
file: `highscore.dat`, the number as text, in the folder `save` next to the program, `/dev_hdd0/game/HSTF00040/USRDIR/save` once
installed ([sdlrender.md](sdlrender.md), "Saved files"). Deleting the game from the XMB deletes it. If it cannot be saved the game
goes on, with a line on the TTY.

## What differs from upstream

- `third_party/starfall/` differs in one file: the title's tune, whose arrangement is CC BY-SA 4.0, is not there, and the
  title plays the boss's theme. See `UPSTREAM.md` in that folder.
- Everything else is in `ports/starfall/starfall.patch`, applied in build folders only; its header says what each hunk
  does, and `ports/starfall/README.md` how to work on it. In short: controllers instead of a keyboard, texts that name the
  buttons, and the picture's placing.
- **The picture.** The game draws 160x120 pixels. The port draws them into a texture and copies that, 6 times larger, to
  the middle 960x720 of the 1280x720 screen, between two black bars. Upstream lets SDL scale with a logical size
  instead. But its screen shake sets the viewport every frame, which drops the logical size's side bars, so on a wide
  screen the picture would sit at the left edge. On the PS3 the RSX does this scaling since ticket 042 ([translator.md](translator.md),
  "The picture hook (042)").
- The developer tools (`STARFALL_DEV_TOOLS`) are never in the released build. The boss test turns them on, with two more
  buttons: L1 jumps to the boss wave, L2 makes the ship invulnerable or not.

## Build

In the lanes container with both volumes, in a folder outside the repo (the translated C carries library data and build
paths, so neither it nor anything built from it is committed):

```sh
docker run --rm --pull=never --platform linux/amd64 -v ps3dev-opt:/opt \
  --mount type=volume,src=devkitpro-opt,dst=/opt/devkitpro,volume-subpath=devkitpro \
  -v "$PWD":/src -w /src ps3-homebrew-lanes bash -c '
    source tools/ps3dev-env.sh
    mkdir -p /var/tmp/starfall && echo "include /src/apps/starfall/Makefile" > /var/tmp/starfall/Makefile
    make -C /var/tmp/starfall pkg    # starfall.pkg and starfall.gnpdrm.pkg ("Starfall", HSTF00040)'
```

This package says version 01.00, "not handed over". One for the owner is made with `bash tools/package.sh starfall`
([toolchain.md](toolchain.md), "Packages for the owner").

`make` alone gives `starfall.self`. The build runs `tests/switch-host/xlat_starfall/generate.sh` first: it copies the
vendored source, applies the patch, builds it with `ports/starfall/Makefile`, checks that `recomp.py --stats` reports
`unsupported: 0` and translates it. It runs again when the vendored source, the patch, the port's Makefile, `recomp.py` or
`generate.sh` changes.

## Checks

- `tests/switch-host/xlat_starfall` (x86-64) and `tests/switch-ps3-emulator/starfall_frames` (RPCS3) play the same scripted
  game of 780 frames, `tests/switch-host/xlat_starfall/script.h`, on the runtime's virtual clock: the title, a start from
  pad 1, moving in all four directions, firing (also with two pads held and one let go), pause and resume, two kills and one
  hit taken. They print the hashes of 11 frames, two of them during the screen shake, and of the sound. Their expected
  files are the same file, so both machines draw and play exactly the same. On the PS3 all 780 frames must come through the picture
  hook (042), or the test fails.
- `tests/switch-host/xlat_starfall_boss` (x86-64 only) builds the game with its developer tools and plays the boss wave:
  the three phases, the boss's end, the next wave, the ship's death, START ignored in the pause that follows, GAME OVER
  with a new high score, SELECT ignored there, the title again with that score, and SELECT to quit. Then it prints the bytes of
  `highscore.dat`, starts the game again in a new process on the same folder, and checks that the title's 60th frame differs from
  one without a file only inside the high score's line.
- After each hash of these games both print `bars black, both halves drawn`: columns 0 to 159 and 1120 to 1279 of that
  frame are black, and both halves of the middle show something (`picture.h`).

## The time lines

The normal build prints a line on the TTY every 600 frames:

```
starfall: 600 frames, work mean <m> us, largest <l> us, <n> over 16.7 ms
```

A frame's work is the time from one present's end to the next one's, less the time inside `video_flip` (which waits for the
display) and inside `SDL_Delay`. When the work stays under 16.7 ms, the game runs at 60 frames a second.
The numbers count only if the TTY shows no `audioInit` error: without a sound device, as in RPCS3 without the firmware, the sound
code never runs, and it is most of the game's translated work.

**Below 60 frames a second the game gets slower and harder.** Things move a fixed distance per frame, but enemies, shots and
effects come and go by the clock: at 40 frames a second everything crawls at two thirds of the speed while enemies appear
as often as before.

## Cost

Everything in this section is a count or an **estimate**. Nothing here was timed on a PS3. The first tables are 040's, with the
software renderer doing all the work; "After 042" below has the game as it is now.

**Counts** (measured, exact), means per frame, from the two scripted games translated with `recomp.py --count`:

| | Title | Play | Boss, phase 3 | Death flash | Game over |
|---|---|---|---|---|---|
| Guest instructions, sound | 121,022 | 56,213 | 132,447 | 81,118 | 120,328 |
| Guest instructions, the rest | 25,428 | 15,211 | 20,265 | 16,876 | 35,642 |
| Largest frame, both | 193,476 | 135,211 | 245,097 | 145,555 | 203,746 |
| Dispatches, sound / rest | 1,476 / 130 | 1,473 / 147 | 1,473 / 180 | 1,480 / 91 | 1,468 / 182 |
| Helper and wrapper calls, sound / rest | 2,950 / 887 | 896 / 470 | 3,568 / 717 | 9,027 / 1,067 | 2,933 / 1,463 |
| of them `sin` | 1,475 | 491 | 2,009 | 1,128 | 1,466 |
| of them `SDL_RenderFillRect` | 710 | 224 | 387 | 257 | 879 |

The frames are 2 to 60 of the main script (title), 160 to 280 (play), and 1450 to 2020 (boss), 2656 to 2673 (death) and 2740
to 2850 (game over) of the boss script. Sound is what runs inside the audio callback, 1.44 times a frame.

**Pixels** the software renderer writes per frame (measured), and what each costs in PPU instructions (counted in the
disassembly of the app's `guest.o`):

| | Pixels a frame | PPU instructions |
|---|---|---|
| Clearing the screen and the texture, without blending | 940,800 | 17 a pixel in the first row; the other rows are copied, 4 bytes a pixel |
| The game's own drawing in the 160x120 texture | 500 to 4,300 | 17 a pixel |
| Copying the texture to the screen, 6 times larger | 691,200 | 14 a pixel in one row of six (115,200); the others are copied, 4 bytes a pixel |
| A flash (the ship's death, over the whole texture) | 19,200 | about 57 a pixel, 9 of them multiplications |
| Conversion for the RSX, and the upload | 921,600 | 4.75 a pixel (027), then 3.7 MB to the RSX's memory |

The boss's own flashes are drawn by the game as white shapes, without blending. The boss test's time limit is why 040
made the renderer copy rows: before, every copied pixel took a 64-bit division, about 80% of the test's time.

**Estimate for the PS3**, with 027's method ([assessment.md](assessment.md)): PPU instructions times 1.5, 3 or 4 clock
cycles at 3.2 GHz (low, middle, high). The assumptions:
- translated code: 3.67 PPU instructions per guest instruction at the low end (028), 5.64 at the others;
- each dispatch: 143 (028's review: 63 to enter and leave a chunk, 80 for the call and return);
- each `sin`: about 170, wrapper included; each `SDL_RenderFillRect`: about 300; other helpers: about 50;
- memory copied from row to row, 6.0 MB a frame: 4, 2 or 1 GB/s;
- conversion and upload: 027's 2, 4 and 9 ms.

| Part, per boss frame | Low | Middle | High |
|---|---|---|---|
| Translated code, helpers and wrappers, sound | 0.6 ms | 1.3 ms | 1.8 ms |
| The same, the rest of the game | 0.1 ms | 0.3 ms | 0.3 ms |
| Renderer, pixel by pixel | 0.8 ms | 1.6 ms | 2.1 ms |
| Renderer, rows copied | 1.5 ms | 3.0 ms | 6.0 ms |
| Conversion and upload | 2.0 ms | 4.0 ms | 9.0 ms |
| **Together** | **5 ms** | **10 ms** | **19 ms** |

The title, play and game over are within 1 ms of these. A flash adds 0.5 to 1.5 ms. So the game should hold 60 frames a
second (16.7 ms) unless the PS3's memory is as slow as the high column assumes. The pixels weigh far more than the game: over
three quarters of the middle column are the copy to the screen, the clear and the conversion. If the time lines show work above
16.7 ms, those come first: clearing only the bars, and letting the RSX scale the 160x120 picture itself.
What the estimate leaves out: waits when a value goes from the integer to the floating-point registers through
memory ([translator.md](translator.md), "What QEMU does not show"), which the sound code does thousands of times a frame.
At 40 cycles each, 10,000 of them would add 0.1 ms.

### After 042

Ticket 042 did what 040 proposed. The game's frames all come through the picture hook ([translator.md](translator.md), "The picture hook
(042)"): the PPU copies the 160x120 picture twice, once into the note and once into the RSX's memory, and the RSX clears the screen
and scales. Counts for one frame (exact; the instructions are read in the disassembly, `memcpy`'s loop included):

| | Before | After |
|---|---|---|
| Screen pixels the PPU clears | 921,600 | 0 |
| Screen pixels the PPU copies from the texture | 691,200, 14 instructions a pixel in 115,200 of them | 0 |
| Pixels noted | 0 | 19,200, 1.4 instructions a pixel |
| Pixels sent to the RSX | 921,600, 4.75 instructions a pixel | 19,200, 1.4 instructions a pixel |
| Bytes sent to the RSX | 3,686,400 | 76,800, 48 times fewer |

What the game draws into its own texture is as before. **Estimate** for a boss frame on a PS3, with the assumptions above and 1 to 4 GB/s
for writes to the RSX's memory (027):

| Part, per boss frame | Low | Middle | High |
|---|---|---|---|
| Translated code, helpers and wrappers, as before | 0.7 ms | 1.6 ms | 2.1 ms |
| Renderer, pixel by pixel, and `memcpy`'s instructions | 0.1 ms | 0.1 ms | 0.2 ms |
| Rows copied in memory, 0.15 MB | 0.0 ms | 0.1 ms | 0.2 ms |
| Upload, 0.08 MB | 0.0 ms | 0.0 ms | 0.1 ms |
| **Together** | **1 ms** | **2 ms** | **3 ms** |
| Before | 5 ms | 10 ms | 19 ms |

Nearly all of the gain is the scaling by the RSX. The other half of the ticket, no conversion of pixels, matters to programs whose
frames are whole pictures; [assessment.md](assessment.md), "After 042", has its numbers.

**In RPCS3** (measured, emulator time, which says nothing about a PS3's): the normal build ran 240 seconds before and after in headless
RPCS3, in the lanes container on the same Mac, on the title screen and without sound. The mean of the time lines' work fell from
8.8 ms to 1.8 ms. Before, 322 of 6,000 frames took more than 16.7 ms; after, 20 of 10,800. Headless RPCS3 draws nothing, so what
the RSX itself needs for the scaling is not in these numbers.
