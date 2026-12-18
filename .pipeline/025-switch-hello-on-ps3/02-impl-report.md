---
status: ready-for-review
round: 1
---
# Implementation report

## Done (map to acceptance criteria)
- [x] **Hooks in the runtime (decisions 1, 2).** `guest.h` declares `rt_nx_host_buttons`, `rt_nx_host_running`,
      `rt_nx_host_present`, `rt_nx_host_exit` and `extern void (*rt_out_hook)(const unsigned char *, size_t)`.
      `nx.c`'s `padUpdate`, `appletMainLoop`, `consoleUpdate` and `consoleExit` call the hooks; unless
      `RT_NX_HOST_HOOKS` is defined, `nx.c` defines them as 024's behaviour (scripted pad, always running, no
      output). `runtime.c` defines `rt_out_hook` (NULL) and a static `rt_out`. The `write` syscall on fd 1 calls
      it, and so do `libc.c`'s `puts`, `putchar`, `fputs`, `fputc`, `fwrite` and the printf family (through two
      helpers, `c_write`/`c_putc`) when the stream is stdout. 024's `switch-host` test passes unchanged.
- [x] **Text console (decision 4, minor 7)** `apps/nxhello/source/console.{c,h}`: 80x45, printable ASCII, `\n`,
      `\r`, deferred wrap after column 80, scroll at row 45, `ESC[r;cH` (1-based, 0/missing = 1, clamped). Other ESC
      and CSI sequences, other bytes < 0x20 and bytes >= 0x7f are consumed and ignored. Parser state persists
      across calls.
- [x] **Host test** `tests/host/nx_console_test.c` covers these cases: the hello world's bytes in one call, byte by
      byte, and split inside both `ESC[4;1H`; rows 1/2/4 and the cursor after `frame 2`; wrap at 80 (and no blank
      row after exactly 80 + `\n`); scroll at 45; clamped `ESC[99;99H`, `ESC[5H` and `ESC[0;0H`; ignored `ESC[2J`,
      `ESC 7`, control and high bytes.
- [x] **The program** `apps/nxhello` ("Switch Hello", `HBKR00025`), per the triage:
  - `guest.c` is the only file that sees the runtime: it defines `RT_NX_HOST_HOOKS`, includes `runtime.c`, then
    `#define main nxhello_guest_main` / `#include "nxhello.c"` / `#undef main`.
  - `main.c` sets up video, `ioPad`, the sysutil callback, `atexit(done)` and `rt_out_hook`, then calls
    `nxhello_guest_main()`. It defines the four hooks:
    - buttons: START on any pad → bit 10, and with `NXHELLO_TEST_FRAMES=n`, + from the n-th `padUpdate`;
    - running: `sysUtilCheckCallback` and the exit flag;
    - present: `sysUtilCheckCallback`, draw, `video_flip`, frame count, frame-time line every 600 frames (not in
      the test build);
    - exit: nothing.
  - `done` prints `"\nnxhello: done after %u frames\n"`, then `video_finish` (once, guarded so no frame is drawn
    after it), `sysUtilUnregisterCallback` and `ioPadEnd`.
  - `draw.c` follows 016's counter. It uses `apps/sprites/shaders` (not copied) and uploads the atlas once. Two
    vertex buffers of 21,600 vertices are used in turn (`frames % 2`), with one `text_layout` per row at scale 2.
    The screen uniform is `{2/1280, -2/720, -1, 1}`.
- [x] **Makefile (decision 5, majors 2/3, minor 8, nits)** from `apps/split/Makefile`:
  - `DEVKITPRO ?= /opt/devkitpro`.
  - `$(BUILD)` depends on `$(CURDIR)/build/gen/nxhello.c`. That rule tests for
    `$(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-gcc`, stops with
    `nxhello: no devkitA64 at <path>: mount the devkitpro-opt volume at /opt/devkitpro`, then runs 024's
    `generate.sh` unchanged.
  - `translator/runtime` and the gen folder are on the include path only.
  - `-std=c11`; `SHADERS := .../apps/sprites/shaders`.
  - `NXHELLO_TEST_FRAMES` is supported.
- [x] **Lane `switch-ps3-emulator`** (`AGENTS.md` row) and test `tests/switch-ps3-emulator/nxhello_frames`
      (`NXHELLO_TEST_FRAMES := 4`, includes `$(PS3_REPO)/apps/nxhello/Makefile`). `nxhello_frames.expected` is
      byte for byte the planned output: `1 passed, 0 failed`.
- [x] **Reference tool** `tools/nxhello-reference.py`:
  - `draw <out.png> [<frame>]` draws the 1280x720 console after frame n. It reuses `sprites-reference.py`'s font
    reader and PNG code via importlib, with `sys.dont_write_bytecode`.
  - `check <png>` samples 13,600 points: every glyph pixel of rows 1–2 and every other row's cell centre, with row
    4 excluded. Points are mapped to the screenshot's size. Tolerance is 24.
  - `docs/images/nxhello-reference.png` (frame 0) was made in the lanes container. It checks against itself
    13600/0, and a frame-123 image also passes (the counter row is excluded).
- [x] **Docs:** `docs/nxhello.md` covers build, install, controls, TTY, what is translated and what is replaced,
      the lanes and privacy. `docs/translator.md` gains "Host hooks (025)" (the hook table and `rt_out_hook`), a
      note in the libnx section and a note in the `write` syscall row. `docs/third-party.md`: no new rows.
- [x] Nothing built or generated from a libnx program is in the repo. Every build ran in `/scratch/impl025` or in
      the lanes' temporary folders. No personal data (checks §6 passed).
- [ ] `checks.sh` ends `ALL CHECKS PASSED`: **not as committed** in this uncommitted working tree. One check fails
      by construction; see the first deviation. With the one-line fix below, the full script ends
      `ALL CHECKS PASSED`.
- [ ] RPCS3 picture check on the Mac: left to the main session. The normal build (no `NXHELLO_TEST_FRAMES`) is at
      `/scratch/impl025/nxhello.pkg` (host path
      `/private/tmp/claude-501/s/537476007550/scratchpad/impl025/nxhello.pkg`, 162,160 bytes).

## Deviations from plan (and why)
- **checks.sh §3 cannot pass before the files are committed.** The line
  `test -z "$(git status --porcelain --untracked-files=all apps/nxhello)" || bad "building apps/nxhello wrote files in the repo"`
  flags the implementation's own untracked sources (`?? apps/nxhello/Makefile`, `?? apps/nxhello/source/*`). The
  implementer may not commit, so this check always fails here, whatever the build does. Run as is, every other
  check passed, and the only output was `FAIL: building apps/nxhello wrote files in the repo`. Exact fix (compare
  before and after the builds; `--ignored` also catches a `build/` folder, which `.gitignore` would hide):
  ```
  -REPO=$PWD
  +REPO=$PWD
  +before=$(git status --porcelain --untracked-files=all --ignored apps/nxhello)
  ...
  -test -z "$(git status --porcelain --untracked-files=all apps/nxhello)" || bad "building apps/nxhello wrote files in the repo"
  +test "$(git status --porcelain --untracked-files=all --ignored apps/nxhello)" = "$before" || bad "building apps/nxhello wrote files in the repo"
  ```
  A copy with exactly this change (`/scratch/impl025/checks-fixed.sh`) printed `ALL CHECKS PASSED` in the lanes
  container with both volumes. The original should also pass once the files are committed. I did not edit
  `checks.sh`.
- **`asm` under `-std=c11`.** PSL1GHT's `sys/process.h`, `sys/systime.h` (LV2 syscall macros) and `ppu-asm.h`
  (`__gettime`) use the GNU keyword `asm`, which strict C11 lacks. `main.c` failed to compile with
  `'p7' undeclared` errors. `main.c` therefore wraps those includes and the `__gettime()` use in
  `#define asm __asm__` / `#undef asm`. The reviewer had measured only rsx, io/pad and sysutil (and `video.c`),
  which build without this; `-std=c11` stays for every file, as the plan says.
- **`main.c` includes `guest.h`** (header only: declarations and static inlines) so that the hook definitions and
  `rt_out_hook` are type-checked against the runtime's declarations. Only `guest.c` includes `runtime.c` and the
  generated C, which is how I read "the only file that sees the runtime". `main.c` declares
  `int nxhello_guest_main(void);` itself.
- **Console details the plan left open:** wrapping is deferred (a character arriving with the cursor past column 80
  wraps first, as libnx does), and bytes >= 0x7f are ignored. Both are documented in `console.h` and tested.
- `tools/nxhello-reference.py`'s draw command is `draw <out.png> [<frame>]`. checks.sh uses `draw`; the plan text
  did not name the mode.

## Lanes run
All were run in the lanes container (`ps3-homebrew-lanes`, `ps3dev-opt` at /opt, `devkitpro-opt` at /opt/devkitpro).
- switch-ps3-emulator: `PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh`:
  `PASS .../nxhello_frames`, `ps3-emulator lane: 1 passed, 0 failed`.
- switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh`: `host lane: 1 passed, 0 failed`.
- host (regression and the new test): `bash tools/host-lane.sh`: `host lane: 23 passed, 0 failed`, including
  `PASS ... nx_console_test.c`.
- ps3-emulator (regression): `bash tools/ps3-emulator-lane.sh`: `ps3-emulator lane: 6 passed, 0 failed`; no nxhello
  test in it.
- No-volume build: `DEVKITPRO=/nonexistent make` in a wrapper folder fails, naming `devkitpro-opt` (checks.sh §3).
- Normal `make pkg` in `/scratch/impl025/nxhello`: rc 0, no warnings (`-Werror`); `nxhello.pkg` was copied to
  `/scratch/impl025/nxhello.pkg`.
- checks.sh: as is, `CHECKS FAILED` with only the §3 git-status line (see Deviations). With the one-line fix:
  `ALL CHECKS PASSED`.

Final lines of a separate run of the four lanes after the checks (same container):
`host lane: 23 passed, 0 failed` (host), `host lane: 1 passed, 0 failed` (switch-host),
`ps3-emulator lane: 6 passed, 0 failed` (basics3d, hello, lane_selftest, split, sprites, triangle),
`ps3-emulator lane: 1 passed, 0 failed` (switch-ps3-emulator, `PASS tests/switch-ps3-emulator/nxhello_frames`).

## Known gaps / doubts
- The picture has not been checked on a screen yet (headless RPCS3 only proves the TTY and that frames are
  flipped). The main session's Mac run is the check.
- `check` samples each 2x2 glyph block at its centre, so a whole-picture shift by one virtual pixel would pass. This
  is the same known gap as 012's `sprites-reference.py` (backlog).
- At video modes other than 1280x720, glyph pixels are not whole screen pixels (16 px cells scaled by the shader).
  Text stays readable, but `check` there is approximate. 720p is what RPCS3 and the owner's PS3 use.
- A START held while the program starts exits it at the first frame (`buttons_down` = cur & ~old, with old = 0).
- The frame-time line and the done line start with `\n`, because the guest's counter line has no newline. In the
  TTY each appears on its own line.
- Building with `make -C apps/nxhello` in place would put the generated C under `apps/nxhello/build/gen`. That
  folder is ignored by git, and the docs say to build in a folder outside the repo or `make clean`. I never did
  this.

## Owner's checklist and results
1. Real PS3 (HEN): install `nxhello.pkg`, see the two lines and the counting frame line, press START to exit.
   (Waits for the HEN question, like 010 to 016.) The RPCS3 check on the Mac is done by the main session.
   Result:
   Log or screenshot:

### RPCS3 on the owner's Mac (main session, 2026-12-18)
- The normal-build package installed through RPCS3's package installer as "Switch Hello" (HBKR00025), with cache
  precompiling off.
- The program drew `hello from libnx`, `press + to exit` and a counting `frame <n>` line on row 4; the TTY log held the
  guest's exact bytes (the escape sequences included) and the frame-time lines.
- RPCS3's own screenshot (F12, 1280x720): `tools/nxhello-reference.py check` gave `13600 passed, 0 failed`.
- START (the Return key on RPCS3's keyboard pad) exited: `nxhello: done after 180980 frames`, and the game window
  closed. (The program had run about an hour while the screen takeover was approved.)
- Frame time: 301 averages of 600 frames each; median 20,296 µs (about 49 frames per second), minimum 18,841, maximum
  32,969 µs (the first window includes start-up, review nit 3; the highs came while other windows were in front).
- Real PS3: not run (waits for the HEN question).
