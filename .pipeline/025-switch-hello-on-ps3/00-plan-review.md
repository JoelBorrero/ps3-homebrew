---
verdict: PLAN_CHANGES
round: 1
---
# 025 plan review (round 1)

The plan's direction holds up. I measured the risky parts in the lanes container (both volumes mounted) and they
work: the runtime and the generated C build with `ppu-gcc` into a SELF, run in RPCS3 headless, and give
`nxhello_frames.expected` byte for byte. Three gaps remain. Two are in how the program is built and drawn, and the
third is in `checks.sh` section 3, which fails for a Makefile written the way the plan says.

## What was measured (experiments in /scratch/pr025, nothing in the repo)
- **Build and link.** `generate.sh` → `nxhello.c`, then one PSL1GHT translation unit (`#include "runtime.c"`, then
  `#define main nxhello_guest_main` / `#include "nxhello.c"` / `#undef main`) and a real `main`. Built with
  `-std=c11 -O2 -Wall -Wextra -Werror -mcpu=cell`: no warnings. Without `-std=c11` it stops at `guest.h:21: #error
  "guest.h needs an ISO C mode such as -std=c11"`.
- **RPCS3 run and TTY.** The `main` does `atexit(done)` and calls the guest. `done` prints
  `"\nnxhello: done after %d frames\n"`. The current scripted pad presses + on the 4th `padUpdate`. Run through
  `tools/ps3-emulator-lane.sh` (copied test folder, `PS3_REPO`), the result was `PASS`, and the TTY equals
  `printf 'hello from libnx\npress + to exit\n\033[4;1Hframe 0…frame 2\nnxhello: done after 3 frames\n'`. ESC bytes
  survive, lines without a newline are kept, and the order is preserved through the `atexit` print. `exit()` from
  inside `rt_start` (via `c_exit_status`) ends RPCS3 cleanly (`rpcs3: ok`) with no `sysProcessExit`.
- **Memory and video.** Same program, adding `video_init` (its 128 MiB host buffer), `ioPadInit`,
  `sysUtilRegisterCallback`, 3 cleared and flipped frames, then the guest (34 MiB arena calloc + 2 MiB heap map). The
  `atexit` handler runs `video_finish`, `sysUtilUnregisterCallback` and `ioPadEnd`. Built with `video.c` and the
  PSL1GHT headers (rsx, io/pad, sysutil) under `-std=c11 -Werror`. Result: `PASS`.
- **Generating inside the PSL1GHT make.** `generate.sh` runs as a prerequisite of the PSL1GHT top-level `$(BUILD)`
  target, with the PSL1GHT Makefile's exported `OUTPUT`, `VPATH`, `DEPSDIR`, `LD`, `INCLUDE` and others in its
  environment. The devkitA64 build is not disturbed: `PASS`, with `DEVKITPRO` set and unset (generate.sh defaults
  to /opt/devkitpro). The lanes image itself sets no `DEVKITPRO`.
- **Volumes.** `ps3dev-opt` at /opt and `devkitpro-opt` at /opt/devkitpro mount together. /opt holds cg, devkitpro,
  ps3dev and rpcs3.
- **Font and layout limits.** `font8x8.c` covers ASCII 32–126, so every character the program prints (`+` included)
  is there. `text_layout` has no built-in limit: `max` is the caller's. The plan's numbers work: 80×6 = 480 vertices
  per row and 21,600 vertices (691,200 bytes) for a full 80×45 screen. 45 rows × 16 px = 720.
- **Copying the app.** A copy of `apps/sprites` (the pattern the plan names) built in `/var/tmp/...`: `make pkg`
  fails with `engine/sprite.h: No such file or directory`. A folder whose Makefile is just
  `include /src/apps/sprites/Makefile` builds `sprites.pkg`.

## Findings

### 1. major: the drawing path is not in the plan, and the shaders are out of scope (Decisions 3–5; checks.sh §7)
Drawing `text_layout` vertices needs four things. The Cg shaders (`apps/sprites/shaders/sprite.vcg`, `sprite.fcg`),
a font-atlas texture in RSX memory, a vertex buffer in RSX memory and the vertex-attribute binding. None of this is
in the engine: it lives in `apps/sprites/source/main.c` and again in `apps/split/source/main.c`. Decision 5's
Makefile "builds source/, the engine and the runtime" and has no shaders. Files in scope and the §7 regex list no
`apps/nxhello/shaders/*`. So copying the shaders fails `files outside scope`, and leaving them out cannot draw.

The console also changes every frame. `video_flip` waits only for the previous flip, not the frame just queued.
Rewriting one vertex buffer each frame therefore races the RSX. 016's counter uses `COUNTER_BUFFERS` separate
buffers for this reason.

**Suggested change:** say where the shaders come from. Either `SHADERS := $(NXHELLO_DIR)/../sprites/shaders` (no
copy, nothing added to scope), or copy them to `apps/nxhello/shaders/` and add them to Files in scope and the §7
regex. Name the pattern to follow (016's counter: atlas once, at least 2 vertex buffers of 21,600 vertices used in
turn), so the implementer does not reinvent it.

### 2. major: how the runtime and the generated C are compiled is unspecified, and the obvious reading fails (Decisions 3, 5)
The generated `nxhello.c` defines `int main(void)`, and its `guest_program` is `static`. `libc.c` and `nx.c` have
no includes of their own: they only compile inside `runtime.c`. `guest.h` refuses to compile without an ISO mode
(`-std=c11`). With the sprites pattern every `.c` in `SOURCES` is compiled on its own. Adding `translator/runtime`
to `SOURCES` therefore compiles `libc.c` and `nx.c` alone, which fails. Linking `nxhello.c` beside `source/main.c`
gives two `main`s. "Calls `rt_start`" is not possible from another file, because `guest_program` is static.

**Suggested change:** state the measured layout. One source file (for example `source/guest.c`, added to scope, or
`main.c` itself) does these steps in order:
1. `#define RT_NX_HOST_HOOKS`
2. `#include "runtime.c"`
3. `#define main nxhello_guest_main` / `#include "nxhello.c"` / `#undef main`

The program's own `main` calls `nxhello_guest_main()`. `translator/runtime` goes on the include path only, never in
`SOURCES`. The PS3 build uses `CFLAGS += -std=c11`, which I measured to work with `video.c` and the PSL1GHT headers
under `-Werror`.

### 3. major: checks.sh §3 builds a copy of `apps/nxhello`, which cannot build (checks.sh §3)
Decision 5 follows `apps/sprites/Makefile`, whose sources are `$(DIR)/../../engine/...`. 024's `generate.sh` path
would be found the same way. In `$L/pkg` (under /var/tmp), `../..` is not the repo. I measured this with a copy of
`apps/sprites`: `make pkg` fails on `engine/sprite.h`. A correct implementation would fail `make pkg failed`. The
no-volume half passes only because of the order of the Makefile's tests.

**Suggested change:** build both cases the way the lane does. Use
`mkdir -p "$L/nxhello"; printf 'include %s/apps/nxhello/Makefile\n' "$PWD" > "$L/nxhello/Makefile"`, then
`make -C "$L/nxhello" pkg`, and `DEVKITPRO=/nonexistent make -C ...` in a second such folder. I measured that this
builds `sprites.pkg` for sprites. The package is then named after the folder (`nxhello.pkg`).

### 4. minor: no way to record the frame time (Non-goals, Acceptance "the frame time is recorded")
Nothing in the program measures or prints a frame time. The test build's expected TTY leaves no room for one.
**Suggested change:** as in 012, print an average frame time every N frames (or in the done line) only when
`NXHELLO_TEST_FRAMES` is unset, and say so in Decision 3.

### 5. minor: where `sysUtilCheckCallback` runs (Decision 3, Edge cases)
The guest owns the loop, so the XMB exit request only arrives if a hook polls for it. **Suggested change:** say that
`rt_nx_host_running` (and `rt_nx_host_present`) call `sysUtilCheckCallback()`.

### 6. minor: "scaled to fit 1280x720" with an integer-scale layout (Decision 4)
`text_layout` takes an integer `scale`. At 720x480, 80 columns of 16 px do not fit. **Suggested change:** lay out
on a fixed 1280x720 virtual screen and pass `screen = {2/1280, -2/720, -1, 1}` to the sprite shader. The viewport
then scales to any mode, and `check` samples at any screenshot size as 012's does.

### 7. minor: the console's state must survive across hook calls (Decisions 2, 4, 7)
`printf` hands the hook pieces (the literal `\x1b[4;1Hframe ` and then the number), and `write` can split
anywhere. **Suggested change:** the host test should feed the hello world's bytes one at a time, and also split
inside `ESC[4;1H`, and expect the same grid.

### 8. minor: `DEVKITPRO` default (Decision 5, AGENTS.md command)
The lane command in Decision 6 sets no `DEVKITPRO`, and the lanes image has none, as measured. A Makefile that
fails on an empty `$(DEVKITPRO)` would fail the lane. **Suggested change:** `DEVKITPRO ?= /opt/devkitpro`, as
`generate.sh` does. Test for `$(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-gcc`, and fail naming `devkitpro-opt`.

### 9. nit: small clarifications
- The `\n` before the done line: say the `atexit` handler prints `"\nnxhello: done after %u frames\n"`. That is what
  I measured to match the expected file.
- `build/gen` is relative to `$(CURDIR)` (the lane's copy), never `$(NXHELLO_DIR)`. Otherwise the lane writes
  generated libnx C into the repo.
- §4's byte comparison of the PNG depends on zlib's version: make the committed image in the lanes container.

## Verdict
PLAN_CHANGES. Findings 1–3 need plan changes, and 3 also needs a `checks.sh` change. Everything else that was
asked about measured fine: runtime on PSL1GHT, `exit`/`atexit`, TTY bytes, memory, both volumes, generating inside
make, and font coverage.
