---
status: approved
ticket: 025
base_sha: 8fcb17b
lanes: switch-host, switch-ps3-emulator
round: 1
---
# 025: Switch hello world on PS3

## Goal
The hello world 024 translates (005's `tests/switch/hello`) runs on the PS3 as a PSL1GHT program, "Switch Hello"
(HBKR00025): its console text is drawn on screen with the engine's 8x8 font, START stands in for the Switch's +, and
+ exits the program as its source says. The C is generated while the program is built and is never committed, as in
024. Agents check its text output in RPCS3 without a screen; the main session checks the picture in RPCS3 on the
owner's Mac.

## Non-goals
- Speed work on the dispatch loop (backlog, from 021 and 022): this program is tiny; its frame time is recorded.
- Other libnx functions than the 7 024 replaces; other Switch programs (026 picks a game).
- Colours, other ANSI sequences than those listed in decision 4, and sound.
- Changing what the host-lane test (024) checks: the scripted pad stays the host default.

## Decisions
1. **Host hooks in the runtime.** `translator/runtime/nx.c` stops deciding the platform's behaviour itself: its
   wrappers call four hooks declared in `guest.h`: `rt_nx_host_buttons(void)` (the Switch button bits for this
   `padUpdate`), `rt_nx_host_running(void)` (for `appletMainLoop`), `rt_nx_host_present(void)` (for
   `consoleUpdate`) and `rt_nx_host_exit(void)` (for `consoleExit`). Unless `RT_NX_HOST_HOOKS` is defined, `nx.c`
   defines them as today's behaviour (the scripted pad, always running, no output), so 024's test is unchanged.
2. **One output hook.** Every byte the runtime writes for the guest's stdout (the `write` system call and 023's
   `printf`, `puts`, `putchar`, `fputs`, `fputc`, `fwrite` wrappers when they go to stdout) also goes through
   `rt_out_hook`, a function pointer in `runtime.c`, NULL by default (no change on the host). The PS3 program sets
   it to feed its text console; the bytes still go to stdout too, which RPCS3 prints to its TTY log.
3. **The program** `apps/nxhello`: `source/main.c` sets up video (`engine/ps3/video.c`), the pad (PSL1GHT `ioPad`,
   as `apps/hello`), the sysutil exit callback and `atexit` clean-up, sets `rt_out_hook`, and calls the generated
   program's entry (`rt_start`, as 023 and 024's `main.c` do through the generated file). Its hooks:
   `rt_nx_host_present` draws the text console and flips one frame; `rt_nx_host_buttons` maps pad 0 (and any pad)
   START to `HidNpadButton_Plus` (bit 10), nothing else; `rt_nx_host_running` returns 0 after the XMB's exit
   request. When the guest's `main` returns, the runtime calls `exit`, and the `atexit` handler finishes video and
   ends the pad, printing `nxhello: done after <n> frames` first.
4. **Text console** (`apps/nxhello/source/console.c`, portable, with a host test): 80 columns by 45 rows, as libnx's
   default console on a 1280x720 screen; each glyph is the engine's 8x8 font at scale 2 (16x16 pixels), white on
   black, drawn with `text_layout` per row. It handles printable ASCII, `\n` (next row, column 1), `\r`, wrapping at
   column 80, scrolling at row 45, and the CSI sequence `ESC [ <row> ; <col> H` (1-based, clamped); other escape
   sequences are consumed and ignored, and other bytes below 0x20 are ignored. The screen is drawn at the video
   mode's size scaled to fit 1280x720 (720p is what RPCS3 and the owner's PS3 use).
5. **The build.** `apps/nxhello/Makefile` (from `apps/sprites/Makefile`'s pattern) first runs
   `tests/switch-host/xlat_nxhello/generate.sh build/gen` (024's script, unchanged) to make `nxhello.c`, then builds
   `source/`, the engine and the runtime with `ppu-gcc`, adding `-I build/gen`. It needs devkitPro at
   `$DEVKITPRO` (the `devkitpro-opt` volume mounted at `/opt/devkitpro`, next to `ps3dev-opt` at `/opt`) and fails
   with a message naming the volume when it is missing. `NXHELLO_TEST_FRAMES=<n>` builds a program whose
   `rt_nx_host_buttons` presses + from the n-th `padUpdate` (RPCS3 without a screen has no pad).
6. **A new lane `switch-ps3-emulator`** (`AGENTS.md` table: agents, in the lanes container with both volumes;
   command `PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh`), so the `ps3-emulator` lane
   never needs devkitPro, as 024 did for `host`. Test `tests/switch-ps3-emulator/nxhello_frames` (built with
   `NXHELLO_TEST_FRAMES=4`), expected TTY output in `nxhello_frames.expected`: `hello from libnx`, `press + to exit`,
   then the three frame lines with their escape bytes and no newlines, then `nxhello: done after 3 frames` on its
   own line (`\n` before it), exactly as written in the file.
7. **Console test on the host** `tests/host/nx_console_test.c` (plain host lane, no devkitPro): feeds the console
   the hello world's exact bytes and checks the grid (row 1 `hello from libnx`, row 2 `press + to exit`, row 4
   `frame 2` after three frames, cursor after it), plus wrap at 80, scroll at 45, a clamped `ESC[99;99H`, and an
   ignored `ESC[2J`.
8. **Picture check.** `tools/nxhello-reference.py` draws the expected 1280x720 screen after frame n from the same
   font data (`engine/src/font8x8.c`, read as text, as `tools/sprites-reference.py` does) and compares an RPCS3
   screenshot at sample points (`check` mode, as 012 and 016). The reference PNG is committed
   (`docs/images/nxhello-reference.png`, frame 0, all our own pixels; it contains no libnx bytes).
9. **Nothing from a libnx build is committed**: not the generated C, the SELF, the PKG or a screenshot's raw
   memory. Screenshots show only our font's pixels and the program's own text, so the reference PNG is fine.
10. **Docs.** `docs/nxhello.md`: build, install, controls, what is translated and what is replaced, the lanes and
    the privacy rule. `docs/translator.md`: the host hooks and output hook. `docs/third-party.md`: no new rows.

## Acceptance criteria (testable)
- [ ] `PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh` in the lanes container with both
      volumes ends with 1 passed, 0 failed (`PASS ... nxhello_frames`).
- [ ] The `switch-host` lane (024's test) and the `host` lane (with the new console test) still pass; the
      `ps3-emulator` lane's existing tests pass unchanged.
- [ ] Without the devkitPro volume, `make` in `apps/nxhello` fails with a message naming `devkitpro-opt`.
- [ ] In RPCS3 on the owner's Mac (main session): the program installs as a package, its screenshot after start
      matches `docs/images/nxhello-reference.png` at every sample point of `tools/nxhello-reference.py check`
      (frame counter rows excluded), the counter visibly counts, START exits, and the frame time is recorded.
- [ ] Nothing built or generated from a libnx program is in the repo; no personal data.
- [ ] `.pipeline/025-switch-hello-on-ps3/checks.sh` ends `ALL CHECKS PASSED`.

## Files in scope
- `translator/runtime/nx.c`, `translator/runtime/guest.h`, `translator/runtime/runtime.c`,
  `translator/runtime/libc.c` (the output hook only)
- `apps/nxhello/Makefile`, `apps/nxhello/source/{main.c,guest.c,draw.c,draw.h,console.c,console.h}`
- `tests/switch-ps3-emulator/nxhello_frames/Makefile`, `tests/switch-ps3-emulator/nxhello_frames.expected`
- `tests/host/nx_console_test.c`
- `tools/nxhello-reference.py`, `docs/images/nxhello-reference.png`
- `docs/nxhello.md`, `docs/translator.md`, `AGENTS.md`

## Steps
1. Hooks in the runtime; 024's test and 023's tests unchanged.
2. The console and its host test.
3. The program, its Makefile and the emulator test.
4. The reference script and image; docs; checks pass. The main session then runs the RPCS3 check on the Mac.

## Edge cases
- The guest writes the frame line without a newline: the console must show it without waiting for one.
- The XMB exit request arrives while the guest is inside `printf`: it is seen at the next `appletMainLoop`.
- Byte order: the runtime's guest memory is little-endian on the big-endian PS3 (`guest.h`); the console receives
  host bytes only.
- Memory: the arena (about 34 MiB, measured in 024) and the guest heap fit in the PS3's 256 MiB main memory with the
  video buffers.
- `exit` from inside translated code: the `atexit` handler must not draw another frame after video is finished.

## Lanes and checks
- switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh` passes (024's test unchanged).
- switch-ps3-emulator: `PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh` passes.
- host and ps3-emulator, as regressions (checks.sh runs them).

## Checks for the owner
1. Real PS3 (HEN): install `nxhello.pkg`, see the two lines and the counting frame line, press START to exit.
   (Waits for the HEN question, like 010 to 016.) The RPCS3 check on the Mac is done by the main session.

## Plan review triage
The adversary's review (`00-plan-review.md`, PLAN_CHANGES) was accepted in full. These amendments override the
decisions above where they differ:
- **Drawing (major 1):** `apps/nxhello/source/draw.c` follows 016's counter: the sprite shaders are
  `apps/sprites/shaders` (`SHADERS := $(NXHELLO_DIR)/../sprites/shaders`, nothing copied), the font atlas is
  uploaded to RSX memory once, and two vertex buffers of 21,600 vertices (80x45 glyphs) are used in turn, so the
  CPU never rewrites a buffer the RSX may still read.
- **Compile layout (major 2):** `apps/nxhello/source/guest.c` is the only file that sees the runtime: it defines
  `RT_NX_HOST_HOOKS`, includes `runtime.c`, then `#define main nxhello_guest_main`, `#include "nxhello.c"`,
  `#undef main`, and exposes one function that `main.c` calls. `translator/runtime` and `build/gen` are on the
  include path only, never in `SOURCES`; the Makefile adds `-std=c11`.
- **checks.sh section 3 (major 3):** both builds go through a wrapper folder whose Makefile is
  `include <repo>/apps/nxhello/Makefile`, as the lane's test folder does.
- **Frame time (minor 4):** the program prints an average frame time every 600 frames when `NXHELLO_TEST_FRAMES` is
  unset, as 012 and 016 do; the main session records it from the RPCS3 run.
- **Sysutil (minor 5):** `sysUtilCheckCallback` runs in `rt_nx_host_running` and `rt_nx_host_present`.
- **Screen size (minor 6):** the console is laid out on a fixed 1280x720 virtual screen and that size goes to the
  shader, which maps it to the video mode; no whole-number fitting.
- **Console state (minor 7):** the console keeps its parser state between calls; the host test feeds the bytes one
  at a time too, with a split inside `ESC[4;1H`.
- **DEVKITPRO (minor 8):** `DEVKITPRO ?= /opt/devkitpro`; the Makefile tests for the compiler file and stops with a
  message naming `devkitpro-opt`.
- **Nits:** the atexit handler prints the `\n` before the done line; generated files go to `$(CURDIR)/build/gen`,
  never next to the sources; the reference PNG is made in the lanes container (zlib version).
