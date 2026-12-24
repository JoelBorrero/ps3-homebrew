# Translator assessment (027)

Written by ticket 027. It covers how fast and how complete the translator (Track B) is after 026, what the next
step would cost, and whether more translator work should go ahead. The next step is running SDL2-based Switch
games, the stack most open-source Switch homebrew uses. The owner asked for no PS3 and light use of the Mac for this
ticket. So every number below is labelled with where it comes from:

- **counted**: exact counts from the translated program (deterministic, the same on every host);
- **measured (emulated x86-64)**: timed in the lanes container on the owner's Mac. It runs as x86-64 Linux under
  Apple's emulation (`/proc/cpuinfo` says "VirtualApple @ 2.50GHz"), so its speed says little about a native CPU and
  nothing about the PS3;
- **measured (PPU code)**: read from `ppu-gcc -O2 -mcpu=cell` output with `ppu-objdump`. These are instruction
  counts, not times;
- **estimated**: worked out from the above with stated assumptions, given as a range.

Nothing here was run on a PS3 or in RPCS3 for this ticket. The PS3 figures are estimates until the owner's check
(last section) is done.

## Measurements

### Guest work per frame (counted)

`tests/switch-host/xlat_breakout_count` (switch-host lane) runs 026's scripted 600 frames of Switch Breakout. It uses
C translated with `recomp.py --count` (see [translator.md](translator.md), "Counting (027)"). A frame is the guest
work between two `framebufferEnd` calls. Its expected output is the source of these numbers:

| Phase | Guest instructions per frame: min / median / mean / max |
|---|---|
| Frame 1 (start-up included) | 4,357,749 |
| Attract screen (frames 2-9) | 4,356,414 / 4,356,414 / 4,356,421 / 4,356,443 |
| Play (frames 10-600) | 4,198,414 / 4,209,699 / 4,207,079 / 4,214,504 |

Where the play frames' instructions are, by object file of the map (591 frames, mean per frame):

| Object | Instructions per frame | Share |
|---|---|---|
| `renderer.o` (all drawing: `render`, `renderBlocks`, `renderScore`, ...) | 4,205,469 | 99.96% |
| `gamelogic.o` (`updateWorld`, run every third frame, and the rest) | 1,212 | 0.03% |
| `utilities.o` | 367 | 0.01% |
| `main.o` | 31 | <0.01% |

Per play frame there are also 119 chunk dispatches (round trips through `rt_run`), 4 `memcpy` calls of 8,304 bytes
in all, 2 `itoa` calls, and one each of `appletMainLoop`, `padUpdate`, `framebufferBegin` and `framebufferEnd`. There
are no `memset` calls and no floating-point or SIMD helper calls: the game uses no floating point. So the dispatcher,
the wrappers and the helpers cost almost nothing here. The frame cost is the translated code itself.

Two loops account for 98.6% of the guest instructions (counted per label in an experiment: `--count` C with one
counter per label instead of per object, not committed):

| Loop (guest address) | Guest code | Iterations per frame | Guest instructions per frame |
|---|---|---|---|
| A, `0x10000ae8` | `str w2, [x0], #4; cmp x1, x0; b.ne` (clears the 1280x720 frame, one pixel per iteration) | 921,600 | 2,764,800 |
| B, `0x10000950` | `str w4, [x3, w0, uxtw #2]; add w0, w0, #1; cmp w1, w0; b.ne` (fills rectangles: bricks, paddle, ball, text) | 346,993 on average | 1,387,971 |

So the game is almost entirely a pixel fill: it clears the whole frame and redraws everything every frame, one
32-bit store per pixel. The "render versus updateWorld" split is about 3,500 to 1: game logic does not matter here.

### Host timing (measured, emulated x86-64)

The same run, from C made **without** `--count`, built with `gcc -O2` and timed with the monotonic clock. Each figure
is the median of the per-frame medians of 3 runs. The guest time includes the runtime's wrappers. The conversion was
`apps/breakout/source/rgba.c` into a host buffer (042 removed it: the program now times the copy that took its place, as `copy`):

| | Run 1 | Run 2 | Run 3 | Median |
|---|---|---|---|---|
| Guest, play frames, median per frame | 5.54 ms | 5.71 ms | 6.24 ms | **5.71 ms** |
| Guest, attract frames, median per frame | 4.96 ms | 5.68 ms | 5.68 ms | 5.68 ms |
| Conversion, median per frame | 0.61 ms | 0.62 ms | 0.69 ms | **0.62 ms** |

That is about 1.36 ns per guest instruction on an emulated x86-64 core. The command, in the lanes container with
devkitPro's volume (the scratch folder is outside the repo):

```sh
W=/var/tmp/timing && mkdir -p $W/gen
bash tests/switch-host/xlat_breakout/generate.sh $W/gen      # 026's C, without --count
gcc -std=c11 -O2 -Wall -Wextra -Werror -I engine/include -I $W/gen tests/switch-host/xlat_breakout_count/main.c \
  -lm -o $W/xbt
for i in 1 2 3; do BREAKOUT_TIMING=1 $W/xbt; done              # take the median of the three medians
```

The lanes never set `BREAKOUT_TIMING`. A `--count` build refuses it, because it would time the counters too. Native
arm64 timing on the Mac was dropped to keep the Mac light (plan review, M3).

### Shape of the translated code on the PPU (measured, PPU code)

`guest.c` (the runtime plus the generated `breakout.c`) was compiled with the Makefile's flags (`-std=c11 -O2
-mcpu=cell -mhard-float -fmodulo-sched -ffunction-sections -fdata-sections`) plus `-g`. The code is the same with and
without `-g` (checked). `ppu-objdump -dl` assigns each PPU instruction to a source line, and so to the guest label
it belongs to:

- The chunk functions hold 13,007 PPU instructions for 681 guest words: **19.1 per guest word** (static).
- Weighted by how often each label runs (the per-label counts above): **11.4 PPU instructions per guest instruction
  run** (dynamic). 2,969 static instructions could not be assigned to a label. Nearly all of them are each chunk's
  entry `switch`, which runs only once per dispatch.
- Loop A takes 29 PPU instructions per iteration (3 guest instructions); loop B takes 59 (4 guest instructions).

The code shows why. Every guest word is a `switch` case, so GCC must assume control can arrive at any label:

- guest registers are loaded from and stored back to the `guest_cpu` struct around each instruction;
- each store reloads `rt_mem` and `rt_mem_start` from the TOC and checks the bounds twice;
- `cmp` computes all four flags and stores them to the struct, though only Z is read.

GCC does keep Z in a register for the branch that follows, and it folds the byte swap into `lwbrx`. In loop A,
`x0` is stored at the end of one iteration and loaded at the start of the next, about 25 instructions later. On
the PPU's in-order pipeline that can be a load-hit-store stall.

The conversion (`rgba_to_argb`, `rgba.o`) is about 4.75 PPU instructions per pixel: `lwz`, `rotlwi`, `stw` and
address updates, unrolled by two.

## PS3 estimate

Estimated. Method (plan review, M5): dynamic PPU instructions = guest instructions × the measured expansion, plus the
wrappers, helpers and `memset`/`memcpy` bytes, plus the conversion. Time = that × a CPI range at 3.2 GHz.

Assumptions:
- **Expansion:** 11.4 PPU instructions per guest instruction, ±10% for the line-to-label attribution. That gives
  4,207,079 × 11.4 = 47.8 million PPU instructions per play frame (43 to 53 million).
- **Wrappers, helpers, dispatch:** below 0.05 million PPU instructions per frame (119 dispatches with a binary search
  each, 8 KB of `memcpy`, 2 `itoa`), so left out.
- **CPI 1.5 to 4** on the PPU (one in-order, dual-issue thread at 3.2 GHz):
  - 1.5 if the code pairs well and every load hits L1;
  - about 3 for typical branchy compiled integer code with load-to-use stalls on the struct and TOC loads;
  - 4 if each iteration of loop A and B also takes a load-hit-store stall on the guest register stored to the
    struct the iteration before.
  - The PPU has one hardware thread for this program; the other thread and the SPUs are unused.
- **Conversion:** 921,600 pixels × about 4.75 instructions = 4.4 million, at the same CPI. Plus writing 3.7 MB into
  RSX local memory per shown frame. Assumed 1 to 4 GB/s for PPU writes to RSX memory, which is 0.9 to 3.7 ms,
  overlapped with the compute at best and added at worst.

| Part, per frame | Low | Middle | High |
|---|---|---|---|
| Guest code (play frame) | 20 ms (43 M × 1.5) | 45 ms (47.8 M × 3) | 66 ms (53 M × 4) |
| Conversion and upload (shown frame) | 2 ms | 4 ms | 9 ms |
| **Guest + conversion** | **22 ms** | **49 ms** | **75 ms** |

Draw and flip are a few RSX commands and are left out.

These are estimates. RPCS3's numbers from 026 are **not** a measure of real-PPU speed:
- about 46 ms per loop iteration on the owner's Mac;
- 19.1 ms of guest work per frame in the plan review's RPCS3 run;
- 23.7 to 25.5 ms per iteration headless in the container.

RPCS3 recompiles PPU code for the Mac's CPU, and its speed relative to a real Cell is unknown. At most they are a
sanity bound: the 19.1 ms guest figure is at the low end of the range above. The real numbers come from the owner's
profiling run.

**What it means for play speed.** The game runs `updateWorld` every third loop iteration. So it plays at upstream's
speed only when one iteration takes 16.7 ms. 026's frame skip can drop the conversion on every other frame, but not
the guest code. At 33.3 ms per iteration the game is drawn at 30 frames a second and plays at half speed.

### What would close the gap (estimated)

To know what a better translator would gain, the two hot loops were written by hand in the shape a translator could
emit. Guest registers are C locals between entry points, flags are computed only where they are read, and the arena's
base and size are read once. Bounds checks and the byte swap are kept (an experiment, not committed). `ppu-gcc -O2
-mcpu=cell` makes:

- loop A: 8 PPU instructions per iteration (was 29);
- loop B: 11 PPU instructions per iteration (was 59).

Per frame that is 11.8 million PPU instructions instead of 47.8 million, **4.0 times fewer**. At the same CPI range
(no credit taken for losing the load-hit-store stalls), guest code would take 5 to 16 ms, and guest + conversion 7 to
25 ms.

**Risk to the 4.0x:** this counts instructions only. The 3.7 MB frame is far larger than the PPU's 512 KB L2 cache,
so once the loops are short they may be limited by memory writes rather than instructions, and the real gain may be
smaller. Below 2.7x the verdict becomes "go, conditional"; 028 must measure it. The code of this experiment is in
the appendix, so 028 can reproduce it.

## Completeness

From [translator.md](translator.md), the backlog and 026.

**Supported:**
- ARM64 integer, branch, load and store instructions, the forms GCC emits for C, including jump tables and function
  pointers;
- scalar single- and double-precision floating point with FPCR = 0, exact against QEMU;
- 20 Advanced SIMD instructions from 022's committed list;
- statically linked programs whose C library calls (34 functions plus `itoa`) and libnx calls (13 functions: console,
  pad, applet, the linear framebuffer) go by symbol to wrappers;
- position-independent devkitA64 ELFs with RELR relocations, started at `main` without libnx's start-up code;
- on the PS3: the console (025), the pads and the linear framebuffer (026).

**Not supported:**

| Area | State | Why it matters next |
|---|---|---|
| SIMD | 20 forms. GCC 15's vectoriser makes 4 more in switch-breakout alone (INS from a general register, ZIP1 4S, UMOV, LD1 to one lane), so 026 builds with `-fno-tree-vectorize` (030 added the four forms and removed the flag; see translator.md, "SIMD forms (030)") | Real games are built with their own flags; each new game will bring new forms |
| Threads and synchronisation | None. One guest CPU. Exclusives and atomics (`LDXR`, `STXR`, `CAS`, `LDADD`) are unsupported; `LDAR`/`STLR` are plain accesses | SDL2's Switch port starts threads (`pthread_create`) and calls 24 `pthread_*` and 7 `sem_*` functions; its audio runs on its own thread |
| TLS | `PT_TLS` refused; no `TPIDR_EL0` | newlib's re-entrancy and threaded code use it |
| Relocations | RELR only; RELA, REL and JMPREL refused | Larger and C++ programs may have them |
| libnx services | 13 functions | SDL2 calls 50 libnx functions (below) |
| C library | 34 functions plus `itoa`; no files, `va_list` functions, `scanf`, locale or libm | SDL2 calls about 90 other C library functions (below) |
| Floating point speed | Every FP instruction is a call to a full IEEE helper (021/022's backlog: a float loop took about 6 s in the big-endian lane against 1.1 s under QEMU) | Most SDL2 games use `float` for positions and timing; not measured on the PPU here (Breakout has none) |
| Code speed | See above: about 11 PPU instructions per guest instruction (3.7 after 028: see "After 028") | The first optimisation ticket below |

## SDL2 step: cost

**What SDL2's Switch port calls.** These counts come from devkitPro's `portlibs/switch/lib/libSDL2.a` (SDL 2.28.5)
in the `devkitpro-opt` volume. They are the symbols it leaves undefined that libnx or newlib define
(`aarch64-none-elf-nm -u` against `libnx.a`), read offline:

- **50 libnx functions**:
  - audio: `audren*` and `audrv*`, 13;
  - input: `hid*`, 13, with keyboard, mouse, touch screen, vibration and the controller applet;
  - software keyboard: `swkbdInline*`, 12;
  - pad: `padConfigureInput`, `padInitializeWithMask`, `padUpdate`;
  - applet, window and other: `appletMainLoop`, `appletGetOperationMode`, `nwindowGetDefault`,
    `nwindowSetDimensions`, `psmInitialize`, `psmExit`, `svcSleepThread`, `svcSetThreadPriority`,
    `armDCacheFlush`.

  Only 5 of the 50 (`appletMainLoop`, `nwindowGetDefault` and the three pad calls) are among the 13 wrappers today.
- **21 EGL functions.** SDL's Switch video goes through EGL to Mesa's OpenGL ES (`SDL_egl.o`, `SDL_switchvideo.o`).
  Even its software renderer presents through GL, and GL functions are looked up at run time through
  `eglGetProcAddress`. The libnx framebuffer that 026 supports is not used.
- **143 other functions** from newlib and the rest:
  - 24 `pthread_*` and 7 `sem_*`;
  - 30 libm (`sinf`, `powf`, `atan2`, ...);
  - 9 stdio file functions (`fopen`, `fread`, `fseeko`, ...);
  - 8 wide-string functions;
  - `vsnprintf`, `vsscanf`, `strtod`, `getenv`/`setenv`, `clock_gettime`, `memalign` and others.

**Route.** Translating SDL2's own code would mean putting OpenGL ES (through EGL and Mesa) on the RSX: far too large.
The project's rule D10 points the other way: replace SDL2 **by symbol**, as the C library and libnx already are.

The PS3 SDK's portlibs already hold **SDL 2.0.13 for PSL1GHT**. It has `SDL_VIDEO_DRIVER_PSL1GHT`, `SDL_AUDIO_DRIVER_PSL1GHT`,
`SDL_JOYSTICK_PSL1GHT`, `SDL_THREAD_PSL1GHT` and `SDL_TIMER_PSL1GHT`, from `ps3dev-opt`'s `SDL_config.h`.
The game's SDL calls would go to wrappers that call that SDL, or the engine, with guest structs
(`SDL_Event`, `SDL_Rect`, `SDL_Surface`, ...) converted between the guest's little-endian layout and the PPU's.

Then libnx's audio, HID and EGL never need wrapping. But every SDL function the game calls does, and the cost moves
there. Functions added after 2.0.13 (for example `SDL_RenderGeometry`, 2.0.18) would need their own code. Linking
that portlib needs its row in `docs/third-party.md` (backlog, 002).

**Estimate, in tickets of this project's usual size** (020 to 026 took 7 tickets to reach a framebuffer game):

| Work | Tickets |
|---|---|
| Translator speed (below, 028), needed anyway | 1 |
| Threads: a guest CPU per thread, exclusives and atomics, a thread-safe runtime heap, `pthread_*`/`sem_*` wrappers; TLS (`PT_TLS`, `TPIDR_EL0`) | 2 |
| SDL2 by symbol, video and render: window, renderer, textures, surfaces in guest memory, present | 2 |
| SDL2 events, game controllers, timers (`SDL_GetTicks`, `SDL_Delay`) | 1 |
| SDL2 audio with its callback on an audio thread (after threads); SDL2_mixer if the chosen game uses it | 1 to 2 |
| Files: `romfs:` and the stdio file wrappers, `SDL_RWops` | 1 |
| C library breadth (libm, `vsnprintf`, `strtod`, ...) and floating-point speed on the PPU | 1 to 2 |
| Wider SIMD (the vectoriser on, as games ship), RELA relocations | 1 |
| A first SDL2 game end to end (chosen with its licence, as in 026) | 1 to 2 |
| **Total** | **11 to 14** |

That is about twice what 020 to 026 took. The risk is in two places:
- threads, because the runtime is single-threaded throughout;
- floating-point speed, which has not been measured on the PPU at all.

## Verdict

Criteria fixed in the plan before the numbers came in (plan review, M6):
- **go** if the estimate's upper bound for guest code plus conversion fits 33.3 ms per frame, or a named optimisation
  ticket with an estimated gain closes the gap;
- **no-go** if the lower bound is above 100 ms with no optimisation worth more than 2x;
- anything between is **go, conditional**.

How they apply:
1. Upper bound: **75 ms**, which does not fit 33.3 ms. Lower bound: **22 ms**, not above 100 ms. So no-go does not
   apply.
2. The gap at the upper bound: guest code must drop from 66 ms to 33.3 − 9 = 24 ms, a factor of 2.7.
3. The named optimisation ticket below (028) is estimated at 4.0 times fewer PPU instructions in the code that makes
   up 98.6% of the work. That estimate comes from `ppu-gcc` output of the hand-written loops, at the same CPI. With
   it, guest + conversion is 7 to 25 ms, under 33.3 ms even at the upper bound.

**Verdict:** go

This verdict is provisional. It rests on an estimate, not a PS3 measurement, and on an optimisation not yet built.
"Go" here means the 30 fps bound of the criteria. Upstream's play speed needs about 16.7 ms per iteration, and that is
reached only in the lower half of the optimised range, so 029 may also be needed.

The verdict applies to this kind of program: integer, fill-bound 2D. For SDL2 games, the floating-point and thread
costs above are not yet measured, and the next tickets should measure them early.

**Next tickets, in order** (proposed rows for the plan's status board):

| # | Ticket | Depends on | Done when |
|---|---|---|---|
| 028 | Translator speed | 027 | Labels and `switch` cases only where control can enter: function starts, the word after each call, and indirect-branch targets found by analysis, with a stop for any other. Guest registers stay in C locals between them, flags are computed only where read, and the arena's base and size are read once per chunk. Breakout's counts (`xlat_breakout_count`) and 026's hashes are unchanged. PPU instructions per guest instruction (this report's method) fall by at least 2.7x, and the owner's profiling run shows the guest time |
| 029 | Frame upload without conversion | 028 | The RSX reads the guest's RGBA bytes directly (the framebuffer in RSX-mapped memory, with a texture format or remap that takes R, G, B, A bytes), so the per-frame PPU conversion goes. Needed only if the owner's run shows conversion above a few ms, or if 028 leaves the loop above 16.7 ms |
| 030 | SIMD forms | 027 | The four forms from 026 and the vectoriser's other common forms, each with a QEMU-checked test; Breakout builds with upstream's flags |
| 031 | Threads and TLS | 028 | Guest threads on PPU threads, exclusives and atomics, a thread-safe heap, `pthread_*`/`sem_*` wrappers, `PT_TLS` and `TPIDR_EL0`; a threaded test program matches QEMU |
| 032 | Floating-point speed | 028 | The FP helpers' cost measured on the PPU (counts with `--count` plus the profile method) and an inline fast path for ordinary operands, still exact against QEMU |
| 033+ | SDL2 by symbol | 031, 032 | The table above: video and render, events and controllers, audio, files, then a first SDL2 game |

## After 028

Ticket 028 changed the C the translator writes (see [translator.md](translator.md), "Entry points (028)" and "Locals
and flags (028)"): `switch` cases only where control can enter, guest registers and flags in C locals, flags computed
only where read, the arena read once per chunk. Bounds checks and byte swaps stay. Breakout's guest counts
(`xlat_breakout_count.expected`) and 026's frame hashes did not change.

### Expansion (measured, PPU code)

`tools/expansion.py --breakout` (translator.md, "Measuring the translated code (028)") repeats 027's measurement:
the translated game compiled with `ppu-gcc` and the app's flags plus `-g`, each PPU instruction charged to a guest
word by `ppu-objdump -dl` and weighted by how often that word ran in the scripted 600 frames. Two attributions:

| PPU instructions per guest instruction run | base_sha (027's generator) | after 028 | Gain |
|---|---|---|---|
| 027's attribution (innermost source line; the target's units) | 11.37 | **3.67** | 3.10x |
| Inline-aware attribution (outermost line in the generated C, stop paths not charged) | 15.51 | 5.64 | 2.75x |

The first reproduces 027's 11.4 (and its 29 and 59 instructions per iteration of loops A and B), so it is the one the
target (at most 4.2) is stated in: **3.67, met**. The second gives every inlined helper instruction to the guest
instruction that uses it. Both are static attributions: code GCC duplicates (the two copies of an unrolled loop,
preheaders) is charged every time its guest word runs, so both count more than runs.

The check on both is the path through the hot loops, counted by hand in the disassembly (measured, PPU code):

| Loop | 027's attribution, base | Path, base | Path, after 028 | 027's hand-written shape |
|---|---|---|---|---|
| A (`str`, `cmp`, `b.ne`: clears the frame) | 29 | 41 (37 in the loop, 4 in its back edge, which reloads `x0` and two TOC words) | **8** (GCC unrolls it by two: 16 for two iterations, one bounds check each) | 8 |
| B (`str`, `add`, `cmp`, `b.ne`: fills rectangles) | 59 | not counted | **12** (a `bdnz` counted loop) | 11 |

So the two loops, 98.6% of the guest work, now run about 921,600 × 8 + 346,993 × 12 = 11.5 million PPU instructions
per play frame: 2.8 per guest instruction, close to the 11.8 million 027's experiment predicted. GCC kept `x2` (the
fill colour) in a register and needs no flag but Z, as the experiment assumed.

### PS3 estimate after 028 (estimated)

027's method and ranges, with the measured expansion in 027's units: 4,207,079 guest instructions per play frame ×
3.67 = 15.4 million PPU instructions, ±10% for the attribution (13.9 to 17.0 million); CPI 1.5 to 4 at 3.2 GHz;
conversion and upload as in 027 (2 to 9 ms):

| Part, per frame | Low | Middle | High |
|---|---|---|---|
| Guest code (play frame) | 6.5 ms (13.9 M × 1.5) | 14.5 ms (15.4 M × 3) | 21.2 ms (17.0 M × 4) |
| Conversion and upload (shown frame) | 2 ms | 4 ms | 9 ms |
| **Guest + conversion** | **8.5 ms** | **18.5 ms** | **30.2 ms** |

The upper bound, 30.2 ms, fits 33.3 ms: by 027's criteria the verdict stays **go**. Read with the other two counts:
- with the hot loops' path count (11.5 million, plus about 0.3 million for the other 54,308 guest instructions at an
  assumed 5 each: 11.8 million per frame), guest code is 5.5 to 14.8 ms and the upper bound 23.8 ms;
- with the inline-aware attribution (23.7 million, ±10%), guest code is 10.0 to 32.6 ms and the upper bound 41.6 ms,
  which would not fit 33.3 ms. That count charges the unrolled loop A at 21 instructions per iteration where its path
  is 8, so it is the pessimistic end, not the likely one.

Still estimates: no PS3 and no RPCS3 timing were used for these numbers. 027's risk stands and is not measured here:
the frame is 3.7 MB, far above the PPU's 512 KB L2, so with loops of 8 to 12 instructions per pixel the memory writes,
not the instructions, may set the speed (deferred in the backlog; it needs a PS3 or a cycle model). Upstream's play
speed (16.7 ms per iteration) is inside the range only below the middle.

**The owner's check after 028:** the profiling build (below) now runs 028's code, so its `G` is the guest time after
028 itself: compare `G + C` with 33,300 us directly, with no division by 4.0. 028's session left one ready-built in
its scratch folder (`impl028/breakout-profile.pkg`; see the ticket's implementation report).

### Review notes on these numbers
- The "3.10x" compares two counts with opposite errors: 027's attribution under-counts loop A before 028 (29 per
  iteration against a true 41) and over-counts it after (12 against a true 8). Counted along the path, the hot loops
  gained about 5x; the true ratio after 028 is about 2.8 (11.8 M PPU instructions for 4.2 M guest instructions), so
  3.67 is on the high side.
- **Dispatch cost rose:** a chunk entry plus exit now costs about 63 PPU instructions, up from about 22 (locals loaded
  and written back). That is negligible for Breakout (about 117 dispatches a frame), but in call-heavy code it adds
  about 80 PPU instructions per call and return and could cancel the gain. It is not measured yet (backlog: 031 and
  the SDL2 tickets should measure a call-heavy program).

## After 042: no conversion

Ticket 042 did what this report proposed as 029, "Frame upload without conversion": the PS3 copies the guest's bytes as they are, and the
texture's remap puts the colours in their places ([breakout.md](breakout.md), "How a frame reaches the screen"). For one 1280x720 frame:

| | Before | After |
|---|---|---|
| PPU instructions per pixel (measured, PPU code) | 4.75 (`rgba_to_argb`) | 1.4 (newlib's `memcpy`: 11 for 8 pixels) |
| PPU instructions per frame | 4.4 million | 1.3 million |
| Bytes written to the RSX's memory | 3,686,400 | 3,686,400 |
| Estimate: the instructions alone, at a CPI of 1.5, 3 and 4 | 2.1, 4.1 and 5.5 ms | 0.6, 1.2 and 1.6 ms |
| Estimate: the bytes alone, at 4, 2 and 1 GB/s | 0.9, 1.8 and 3.7 ms | the same |
| Estimate together, as in "PS3 estimate" (overlapped; added in the high column) | 2, 4 and 9 ms | 1, 2 and 5 ms |

**Which of the two, conversion or copying, makes up most of 027's 2, 4 and 9 ms is not known**: nobody timed it on a PS3. If it is the
writing to the RSX's memory, this gains little. A texture in main memory that the RSX reads by itself would save that copy too;
it was not tried. The profiling build's `convert` time is now this copy, so in the owner's check below C should come out lower than the
estimate there.

Frames that are one scaled picture gain far more, for the RSX scales them: [starfall.md](starfall.md), "After 042".

## Owner's check on a real PS3

The profiling build splits each frame's time on the PS3 itself.

**Build it.** For the owner, with `bash tools/package.sh breakout BREAKOUT_PROFILE=1` ([toolchain.md](toolchain.md), "Packages for the
owner"). For a try, which says version 01.00, in the lanes container with both volumes (as in [breakout.md](breakout.md), "Build"):

```sh
docker run --rm --platform linux/amd64 -v ps3dev-opt:/opt \
  --mount type=volume,src=devkitpro-opt,dst=/opt/devkitpro,volume-subpath=devkitpro \
  -v "$PWD":/src -w /src ps3-homebrew-lanes bash -c '
    source tools/ps3dev-env.sh
    mkdir -p /var/tmp/breakout-profile && echo "include /src/apps/breakout/Makefile" > /var/tmp/breakout-profile/Makefile
    BREAKOUT_PROFILE=1 make -C /var/tmp/breakout-profile pkg   # breakout-profile.pkg'
```

(027's session left one ready-built in its scratch folder; see the ticket's implementation report.) It installs over
"Switch Breakout" (same title ID) and is called "Switch Breakout Profile" since ticket 045.

**Run it:**
1. Put a FAT32 USB stick in the PS3, so that it is mounted as `/dev_usb000` (with only one stick in, it usually is;
   if no file appears, try the other port).
2. Install the package with HEN and start "Switch Breakout".
3. Leave the attract screen for about 10 seconds, then start a game with Cross and play for at least 30 seconds.
4. Quit with START.

`breakout-profile.txt` on the stick then holds one line every 120 frames:

```
breakout: profile guest avg <G> us over <n> frames, convert avg <C> us and draw+flip avg <D> us over <s> shown
```

Send the lines from play. The TTY gets the same lines, with the frame-time lines, if a TTY reader is at hand. The
USB file is the route for a PS3 without one. It was not tried for this ticket, since RPCS3 and a PS3 were out of
scope. If the file does not appear, say so; the fallback is RPCS3 on the Mac, whose TTY tab shows the lines.

**How to read it.** G is the guest time per frame, C the upload (until 042 with the conversion), both in microseconds. Compare them with
the estimate: G from 20,000 to 66,000 us, C from 2,000 to 9,000 us.

| Result | What it means for the verdict |
|---|---|
| C + G/4.0 ≤ 33,300 us | **go** stands: 028's estimated gain brings the frame within 33.3 ms |
| C + G/4.0 > 33,300 us (for example G above about 97,000 us with C at 9,000, or C above 33,300 alone) | the verdict becomes **go, conditional**: 028 alone does not close the gap; 029 (no conversion) and a second speed ticket become conditions |
| G + C above 100,000 us, and 028, once built, gives less than 2x on the PS3 | **no-go** for more translator work toward SDL2: keep 020 to 026's translator for small framebuffer programs, and stop at 028 |

D is draw plus flip, including the wait for the display. A large D with a small G + C means the RSX or the display
is the limit, not the translator.

## Appendix: the optimised-shape experiment
The hand-written C behind the 4.0x estimate (not built by the repo). Compile with `ppu-gcc -O2 -mcpu=cell -c
opt_shape.c` and count each loop's instructions with `ppu-objdump -d opt_shape.o`.

```c
/* Experiment (ticket 027): the shape of C an optimised translator could emit for Breakout's two hot loops (guest
 * registers in locals between entry points, flags only where read, the arena's base and size read once), to count
 * PPU instructions per iteration. Not built by the repo. */
#include <stdint.h>
#include <string.h>
extern unsigned char *rt_mem;
extern uint64_t rt_mem_start, rt_mem_size;
_Noreturn void rt_bad_address(uint64_t addr, uint64_t pc);
static inline void st32(unsigned char *mem, uint64_t start, uint64_t size, uint64_t a, uint32_t v, uint64_t pc)
{
  uint64_t off = a - start;
  if (off >= size || 4 > size - off) rt_bad_address(a, pc);
  v = __builtin_bswap32(v);
  memcpy(mem + off, &v, 4);
}
/* 10000ae8: str w2, [x0], #4; subs xzr, x1, x0; b.ne 10000ae8 */
void loop_a(uint64_t *x)
{
  unsigned char *mem = rt_mem;
  uint64_t st = rt_mem_start, sz = rt_mem_size, x0 = x[0], x1 = x[1], x2 = x[2];
  do {
    st32(mem, st, sz, x0, (uint32_t)x2, 0x10000ae8);
    x0 += 4;
  } while (x1 != x0);
  x[0] = x0;
}
/* 10000950: str w4, [x3, w0, uxtw #2]; add w0, w0, #1; subs wzr, w1, w0; b.ne 10000950 */
void loop_b(uint64_t *x)
{
  unsigned char *mem = rt_mem;
  uint64_t st = rt_mem_start, sz = rt_mem_size, x1 = x[1], x3 = x[3], x4 = x[4];
  uint32_t w0 = (uint32_t)x[0];
  do {
    st32(mem, st, sz, x3 + ((uint64_t)w0 << 2), (uint32_t)x4, 0x10000950);
    w0 += 1;
  } while ((uint32_t)x1 != w0);
  x[0] = w0;
}
```
