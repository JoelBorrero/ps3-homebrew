---
status: draft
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
      rectangles of `value` in decimal (no leading zeros; `0` is one digit), centred on `(cx, cy)`, each digit
      `digit_h` tall and `digit_h / 2` wide, segments `digit_h / 10` thick (at least 1), digits `digit_h / 4` apart.
      It returns the number of rectangles, or -1 (writing nothing) when `max` is too small or `digit_h` is below 10.
      Segment sets per digit are the usual ones (`1` uses 2 segments, `8` uses 7, `7` uses 3). [2]
- [ ] **`tests/host/segments_test.c`** checks: counts for 0 to 9, 10, 300 and 4294967295; that every rectangle lies
      inside the digit's box and the boxes do not overlap; that the layout is centred (left and right margins differ
      by at most 1); that `max` too small and `digit_h` 9 return -1 and leave `out` untouched. It prints
      `segments_test: ok` and exits 0, or names the failed case and exits 1. [2]
- [ ] **`tools/host-lane.sh [test...]`**: tests are `tests/host/*.c` files or folders of `.c` files (or the ones
      given), each built with `${HOST_CC:-gcc} -std=c11 -O2 -Wall -Wextra -Werror -I engine/include` and run with a
      `${HOST_TIMEOUT:-10}` second timeout, with optional `<test>.expected` output. It prints `PASS <test>` or
      `FAIL <test> (<reason>)` (`missing`, `build`, `timeout`, `exit <n>`, `output` with a diff), then
      `host lane: N passed, M failed`, exits 0 only when all pass and there is at least one test, finds its default
      tests from its own folder, and leaves nothing behind. Problems start with `host-lane:`. [2]
- [ ] **`apps/hello/`** (`Makefile`, `source/main.c`, and `source/video.c` with `source/video.h` if the RSX setup is
      split out): the program in the Goal. [3, 4]
  - `make -C apps/hello` (after `source tools/ps3dev-env.sh`) builds `hello.self`; `make -C apps/hello pkg` builds
    `hello.pkg` and `hello.gnpdrm.pkg`, with `TITLE := Hello PS3`, `APPID := HBKR00010`,
    `CONTENTID := UP0001-HBKR00010_00-0000000000000000`.
  - The `Makefile` finds its sources from its own folder (`$(dir $(lastword $(MAKEFILE_LIST)))`) and builds
    `engine/src/segments.c` with them, so another `Makefile` can include it; the target is named after the folder
    `make` runs in. `HELLO_TEST_FRAMES` (exported, default empty) becomes `-DHELLO_TEST_FRAMES=<n>` when set.
  - Each frame: clear the whole screen to the background, clear the digits' rectangles (from `seg_layout`, digit
    height = screen height / 10, centred) to white, flip, and wait for the flip as `rsxtest` does.
  - It prints `hello: start`, then `hello: frame <n>` when `n` is a multiple of 60, then `hello: done after <n>
    frames`; then it waits for the RSX, unregisters the callback, ends the pads, flushes stdout and calls
    `sysProcessExit(0)`.
  - Built with `-Wall -Wextra -Werror` (plus PSL1GHT's own flags). Byte order: no data crosses machines here; say so
    in a comment.
- [ ] **`tests/ps3-emulator/hello_frames/Makefile`** (sets `HELLO_TEST_FRAMES := 300` and includes
      `$(PS3_REPO)/apps/hello/Makefile`) and **`tests/ps3-emulator/hello_frames.expected`** (`hello: start`, the five
      frame lines, `hello: done after 300 frames`). **`tools/ps3-emulator-lane.sh`** exports `PS3_REPO` (the repo's
      absolute path) to `make`. [3]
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
   `gcc -std=c11 -Wall -Wextra -Werror -c`.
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
1. **RPCS3 on the Mac** (firmware installed, see `docs/rpcs3.md`): File > Boot `hello.self`. Expected: a dark blue
   screen with a white frame count in the middle, counting up smoothly (about 60 a second). Report: shown or not,
   and whether the digits are readable.
2. **Exit in RPCS3:** press START on the controller (or the key RPCS3 maps to START). Expected: the program ends and
   RPCS3 returns to its game list. Report: ended or not.
3. **TTY in RPCS3:** the log window's TTY tab (or `~/Library/Caches/rpcs3/TTY.log`) shows `hello: start`, frame lines
   every 60 frames and `hello: done after <n> frames`. Report: the last line.
4. **Install in RPCS3:** File > Install Packages > `hello.pkg`; then start "Hello PS3" from the game list. Report:
   installed and started, or the error.
5. **Real PS3 (only if it runs HEN; otherwise write "skipped: no HEN"):** copy `hello.pkg` to the root of a FAT32
   USB stick, enable HEN, install it from Package Manager > Install Package Files > Standard, start it from the
   Game column, check 1 and 2 on the TV (exit with START and with PS button > Quit Game). If `hello.pkg` will not
   install, try `hello.gnpdrm.pkg`. Report: which package installed, what the screen showed, how it exited.
