---
status: approved
ticket: 010
base_sha: e1e251a
lanes: host, ps3-emulator, real-ps3
round: 1
---
# 010: Hello PS3

## Goal
The first PS3 program of our own: it clears the screen every frame, shows the frame count on screen and prints it to
the TTY, and exits when START is pressed (or Quit is chosen from the PS button menu), or after 300 frames in a test
build. Agents check the test build in the PS3 emulator lane; the owner checks the real build in RPCS3 on the Mac and,
if HEN is possible, on the PS3. This ticket also sets the host lane, because it adds the first portable C code.

## Found while planning (verified in this session)
- **Frames advance in the PS3 emulator lane.** PSL1GHT's `rsxtest`, changed to print every 60 frames and stop at 300
  with `sysProcessExit(0)`, printed `probe: frame 60` ... `probe: frame 300` and ended `rpcs3: ok` in about 12 s with
  `tools/rpcs3-run.sh` (Null renderer: flips complete, nothing is drawn).
- **`rsxtest` shows the pieces:** video setup and double buffering (`source/rsxutil.cpp`: `videoGetResolution`,
  `rsxInit`, `gcmSetFlip`, `gcmSetWaitFlip`), pads (`ioPadInit(7)`, `ioPadGetInfo`, `ioPadGetData`), and the PS button
  menu's quit event (`sysUtilRegisterCallback`, `sysUtilCheckCallback`, `SYSUTIL_EXIT_GAME`). Libraries:
  `-lrsx -lgcm_sys -lio -lsysutil -lrt -llv2 -lm`.
- **Packaging:** PSL1GHT's `%.pkg` rule (`$PSL1GHT/ppu_rules`) needs `TITLE`, `APPID` and `CONTENTID`, takes
  `ICON0 ?= $(PS3DEV)/bin/ICON0.PNG` (the SDK's default icon, not copied into the repo), and makes `<name>.pkg` and
  `<name>.gnpdrm.pkg`.

## Decisions (planner)
1. **The frame count is drawn as seven-segment digits made of rectangles**, each cleared with the RSX's scissored
   clear (`rsxSetScissor`, `rsxSetClearColor`, `rsxClearSurface`). No font, no shaders, no assets. Which segments a
   number needs, and where, is portable C in `engine/` with host tests; the PS3 code only clears the rectangles.
2. **Colours:** a dark blue background, the digits in white, centred, each digit 1/10 of the screen height tall.
3. **START exits** (on any of up to 7 pads), as does Quit from the PS button menu. CROSS is left for games.
4. **The test build** is the same source with `HELLO_TEST_FRAMES=300`: it stops after 300 frames. Both builds print
   `hello: frame <n>` every 60 frames and `hello: done after <n> frames` at the end, so the emulator lane checks the
   loop, the exit path and the count.
5. **The host lane** (`bash tools/host-lane.sh`) builds each test in `tests/host/` with the host's `gcc` and runs it,
   like the big-endian lane. A test includes the engine `.c` files it tests.
6. **Owner's results** come back in the chat; the main session writes them into this ticket's report on the branch
   and the pull request stays open (In review) until they are in (decided at 003's close, `backlog.md`).
7. **The owner gets the builds** (`hello.self`, `hello.pkg`, `hello.gnpdrm.pkg`) as files sent in the chat, never in
   the repo.

## Non-goals
- No shaders, triangles, text rendering, sound or timing (011 to 013). No resolution choice beyond what `rsxtest`
  does. No icon of our own.

## Acceptance criteria (testable)
Numbers in brackets are the checks in `checks.sh`.
- [ ] **`engine/include/engine/segments.h`, `engine/src/segments.c`**: portable C11 (no PS3 headers, fixed-width
      types). `typedef struct { int32_t x, y, w, h; } seg_rect;` and
      `int seg_layout(uint32_t value, int32_t cx, int32_t cy, int32_t digit_h, seg_rect *out, int max)`: the
      rectangles of `value` in decimal, no leading zeros (`0` is one digit). It returns the number of rectangles, or
      -1, writing nothing, when `digit_h` is below 10 or above 10000, `out` is NULL, or `max` is smaller than the
      count. The geometry is exact (checks.sh compares every rectangle with its own copy of these rules):
  - With `h = digit_h`: digit width `w = h / 2`, thickness `t = h / 10` (at least 1, so always), gap `g = h / 4`,
    middle `m = (h - t) / 2` (integer division throughout).
  - Segments, relative to a digit's top-left corner, in this order: a `(0, 0, w, t)`; b `(w - t, 0, t, m + t)`;
    c `(w - t, m, t, h - m)`; d `(0, h - t, w, t)`; e `(0, m, t, h - m)`; f `(0, 0, t, m + t)`; g `(0, m, w, t)`.
    Segments may overlap at corners.
  - Digits use: 0 abcdef, 1 bc, 2 abdeg, 3 abcdg, 4 bcfg, 5 acdfg, 6 acdefg, 7 abc, 8 abcdefg, 9 abcdfg.
  - With `n` digits, total width `W = n * w + (n - 1) * g`; the first digit's corner is `(cx - W / 2, cy - h / 2)`,
    and digit `i` (0 is the most significant) is `i * (w + g)` to its right.
  - Rectangles come out digit by digit, most significant first, each digit's segments in the order a to g. [2]
- [ ] **`tests/host/segments_test.c`** checks exact rectangles for 0, 1, 8, 47 and 300 at `digit_h` 72 (written out
      by hand in the test from the rules above), counts for 0 to 9 and 4294967295, and that `max` one too small,
      `digit_h` 9 and 10001, and `out` NULL return -1 and leave `out` untouched. It prints
      `segments_test: ok` and exits 0, or names the failed case and exits 1. [2]
- [ ] **`tools/host-lane.sh [test...]`**: tests are `tests/host/*.c` files or folders of `.c` files (or the ones
      given), each built with `${HOST_CC:-gcc} -std=c11 -O2 -Wall -Wextra -Werror -I engine/include` and run with a
      `${HOST_TIMEOUT:-10}` second timeout (the default tests folder can be changed with `HOST_TESTS_DIR`), with optional `<test>.expected` output. It prints `PASS <test>` or
      `FAIL <test> (<reason>)` (`missing`, `build`, `timeout`, `exit <n>`, `output` with a diff), then
      `host lane: N passed, M failed`, exits 0 only when all pass and there is at least one test, finds its default
      tests from its own folder, and leaves nothing behind. Problems start with `host-lane:`. [2]
- [ ] **`apps/hello/`** (`Makefile`, `source/main.c`, and `source/video.c` with `source/video.h` if the RSX setup is
      split out): the program in the Goal. [3, 4]
  - `make -C apps/hello` (after `source tools/ps3dev-env.sh`) builds `hello.self`; `make -C apps/hello pkg` builds
    `hello.pkg` and `hello.gnpdrm.pkg`, with `TITLE := Hello PS3`, `APPID := HBKR00010`,
    `CONTENTID := UP0001-HBKR00010_00-0000000000000000`.
  - The `Makefile` finds its sources from its own folder and builds `engine/src/segments.c` with them, so another
    `Makefile` can include it; the target is named after the folder `make` runs in. It records its own folder with
    `HELLO_DIR := $(abspath $(dir $(lastword $(MAKEFILE_LIST))))` before including `ppu_rules`, lists `SOURCES` and
    `INCLUDES` as absolute paths under it, and builds `VPATH` and `INCLUDE` with `$(abspath ...)` instead of the
    template's `$(CURDIR)/$(dir)` (which turns an absolute path into `<cwd>//<path>`; found by the plan review).
    `HELLO_TEST_FRAMES` (default empty) becomes `-DHELLO_TEST_FRAMES=<n>` when set. `make clean` removes `build/`,
    the `.elf`, `.self`, `.fake.self`, `.pkg` and `.gnpdrm.pkg` files.
  - Each frame: set the render target (`rsxSetSurface`, as `rsxtest`); set the scissor to the whole screen; clear
    with colour `0xff102040` (dark blue, `rsxSetClearColor`) and mask `GCM_CLEAR_R | GCM_CLEAR_G | GCM_CLEAR_B |
    GCM_CLEAR_A`; then for each rectangle from `seg_layout` (digit height = screen height / 10, centred on the
    screen, `value` = frames shown so far), clip it to the screen, set the scissor to it (`u16` arguments) and clear
    it with `0xffffffff` (white) and the same mask; then flip and wait for the flip as `rsxtest` does. The scissor is
    reset to the whole screen before the background clear every frame.
  - The frame count `n` starts at 0 and goes up by one after each flip. After the increment it prints
    `hello: frame <n>` when `n` is a multiple of 60 (so never `frame 0`). It prints `hello: start` before the first
    frame and `hello: done after <n> frames` at the end; then it waits for the RSX, unregisters the callback, ends the pads, flushes stdout and calls
    `sysProcessExit(0)`.
  - Built with `-Wall -Wextra -Werror` (plus PSL1GHT's own flags). Byte order: no data crosses machines here; say so
    in a comment.
- [ ] **`tests/ps3-emulator/hello_frames/Makefile`** (stops with a clear `$(error ...)` when `PS3_REPO` is unset,
      sets and exports `HELLO_TEST_FRAMES := 300`, and includes `$(PS3_REPO)/apps/hello/Makefile`) and **`tests/ps3-emulator/hello_frames.expected`** (`hello: start`, the five
      frame lines, `hello: done after 300 frames`). **`tools/ps3-emulator-lane.sh`** exports `PS3_REPO` (the repo's
      absolute path) to `make`, and its comments say a test is any PSL1GHT project folder with a `Makefile`. [3]
- [ ] **`docs/hello-ps3.md`**: how to build the program and its test build, what it shows, how to run `hello.self`
      in RPCS3 on the Mac (File > Boot) and install `hello.pkg` in RPCS3 (File > Install Packages) and on a PS3 with
      HEN (from a USB stick, through Package Manager), and the owner's checklist (the same as below). [5]
- [ ] **`AGENTS.md`**: the Host row's command is `bash tools/host-lane.sh`; the Toolchain section stays at most 5
      non-empty lines. **`docs/third-party.md`**: the PSL1GHT row says `apps/hello` follows its `rsxtest` sample, and
      notes the SDK's default `ICON0.PNG` used by the package (not in the repo). [5]
- [ ] No personal data, email addresses, binaries or build output in the repo; only files in scope changed. [6, 7]

## Files in scope
- `engine/include/engine/segments.h`, `engine/src/segments.c`, `tests/host/segments_test.c`, `tools/host-lane.sh`
- `apps/hello/Makefile`, `apps/hello/source/main.c`, `apps/hello/source/video.c`, `apps/hello/source/video.h`
- `tests/ps3-emulator/hello_frames/Makefile`, `tests/ps3-emulator/hello_frames.expected`
- `docs/hello-ps3.md` (new); `tools/ps3-emulator-lane.sh`, `AGENTS.md`, `docs/third-party.md` (edit)
- `.pipeline/010-hello-ps3/02-impl-report.md`

## Steps
1. `segments` and its host test; `tools/host-lane.sh`; run the host lane.
2. `apps/hello`, starting from `rsxtest`'s video setup (`$WORK/PSL1GHT/samples/graphics/rsxtest` after
   `bash tools/build-sample.sh $WORK`), written for this project. Build both targets and the package.
3. The emulator lane test and the `PS3_REPO` export; run `bash tools/ps3-emulator-lane.sh` until both tests pass.
4. Run `hello.self` (the normal build) with `bash tools/rpcs3-run.sh apps/hello/hello.self 20`: it must end
   `rpcs3: timeout` with frame lines in the TTY (no START press is possible there). Remove the build outputs from the
   repo folder afterwards (`make -C apps/hello clean`).
5. Docs, `AGENTS.md`, third-party row; then `checks.sh` until `ALL CHECKS PASSED`; then the report.

## Edge cases
- `seg_layout` with `value` 0, with the largest `uint32_t`, with `max` exactly the count (succeeds) and one less (-1).
- Odd digit heights: integer division must not leave gaps that make the digits unreadable; thickness at least 1.
- Pads that connect or disconnect mid-run: read status every frame, as `rsxtest` does.
- A held START at launch exits at once: acceptable (said in the doc).
- Determinism: the test build's TTY output does not depend on time or resolution.

## Lanes and checks
`lanes: host, ps3-emulator, real-ps3`. The implementer runs `checks.sh` (with `PRIVATE_WORDS` set) and the adversary
runs it again; it must end with `ALL CHECKS PASSED`. Its checks:
1. The new files exist and are not empty; the scripts pass `bash -n`.
2. Host lane: `bash tools/host-lane.sh` ends `host lane: 1 passed, 0 failed`, twice the same, from the repo root and
   from `/`; temporary tests give `(exit 1)`, `(build)`, `(timeout)` (`HOST_TIMEOUT=2`), `(output)` with a diff and
   `(missing)`; an empty folder exits non-zero. `segments.c` includes no PS3 header and builds alone with
   `gcc -std=c11 -Wall -Wextra -Werror -c`. A reference copy of the geometry rules in `checks.sh` compares every
   rectangle for 20 values, 7 digit heights and 3 centres, and the error cases.
3. Emulator lane: `bash tools/ps3-emulator-lane.sh` ends `ps3-emulator lane: 2 passed, 0 failed`.
4. The app: `make` and `make pkg` in a copy of the repo's `apps/hello` and `engine` (under `/var/tmp`) give
   `hello.self`, `hello.pkg` and `hello.gnpdrm.pkg`; the normal `hello.self` run with `tools/rpcs3-run.sh ... 20`
   ends `rpcs3: timeout` with `hello: start` and `hello: frame 60` in its TTY; the source registers the sysutil
   callback, checks `BTN_START` and calls `sysProcessExit(0)`.
5. `docs/hello-ps3.md` has `## ` headings `Build`, `What it shows`, `RPCS3 on the Mac`, `On a PS3 with HEN` and
   `Checklist`; `AGENTS.md`'s Host row has `bash tools/host-lane.sh` and not "set by the first ticket"; Toolchain at
   most 5 lines; `docs/third-party.md`'s PSL1GHT row names `rsxtest` and `ICON0`.
6. No personal data (file names only, from `$PRIVATE_WORDS`) or email address in the repo; no binaries or build
   output (`*.elf`, `*.self`, `*.pkg`, `build/`, ELF files).
7. Only files in scope changed since `base_sha` (this folder excluded).

## Checks for the owner
The main session sends `hello.self`, `hello.pkg` and `hello.gnpdrm.pkg` in the chat. Results go back in the chat.
1. **RPCS3 on the Mac** (RPCS3 installed with firmware, as in `docs/rpcs3.md`'s checklist): File > Boot
   (S)ELF / SELF and choose `hello.self`. Expected: a dark blue screen with a white number in the middle that goes up
   by about 60 a second; the last digit changes too fast to read, the others are clear. Report: shown or not, and
   whether the digits look like digits.
2. **Exit in RPCS3:** press START on a controller, or the key RPCS3 maps to Start (see Configuration > Pads).
   Expected: the program ends and RPCS3 goes back to its game list. Report: ended or not.
3. **TTY in RPCS3:** the log window's TTY tab (or `~/Library/Caches/rpcs3/TTY.log`) shows `hello: start`, frame lines
   every 60 frames and `hello: done after <n> frames`. Report: the last line.
4. **Install in RPCS3:** File > Install Packages > `hello.pkg`; then start "Hello PS3" from the game list. Report:
   installed and started, or the error.
5. **Real PS3 (only if it runs HEN; otherwise write "skipped: no HEN"):** copy `hello.pkg` to the root of a FAT32
   USB stick, enable HEN, install it from Package Manager > Install Package Files > Standard, start it from the
   Game column, check 1 and 2 on the TV (exit with START and with PS button > Quit Game). If `hello.pkg` will not
   install, try `hello.gnpdrm.pkg`. Report: which package installed, what the screen showed, how it exited.

## Plan review triage
The review (`00-plan-review.md`) gave PLAN_CHANGES: 1 blocker, 5 major, 8 minor. Approved by the main session after
these changes, as the owner asked ("Approve plans and continue working yourself").
- Fixed: the included `Makefile` (own folder with `:=`, `$(abspath ...)` in `VPATH` and `INCLUDE`; the reviewer's
  probe built all three outputs this way); exact geometry and segment table, with a reference copy in `checks.sh`;
  `HOST_TESTS_DIR` named; scissor reset, clear mask, colours, `u16` clipping and an upper bound on `digit_h`; no
  `frame 0`; `make clean` removes packages; a clear error when `PS3_REPO` is unset; the lane's comment; the owner's
  checklist (menu names, firmware, Start mapping, readable digits).
- Kept: the exit path (START, Quit) is checked by the owner only, because RPCS3 headless takes no input; the code
  checks stay greps. `HELLO_TEST_FRAMES` from the environment also makes a test build: said in the doc instead of
  guarded. The packages embed the SDK's default icon: they go to the owner privately, not published. The repo-wide
  email scan stays, as in earlier tickets. `segments_test` runs in the host lane only for now.
