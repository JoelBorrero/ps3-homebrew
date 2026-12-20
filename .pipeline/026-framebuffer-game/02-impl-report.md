---
status: awaiting-owner
round: 1
---
# Implementation report

The work follows `01-plan.md` and its "Plan review triage", which overrides the plan where they differ. The
reviewer's scratch port (`/scratch/pr026`) was used for reference only: its patched sources and harness. Everything
in the repo was written again for the repo.

## Done (map to acceptance criteria)
- [x] switch-host `xlat_breakout` and switch-ps3-emulator `breakout_frames` both pass, and their `.expected` files
      are identical: 5 lines, `frame <n> hash <FNV-1a 64>` for frames 1, 150, 300, 450 and 600, all different.
      x86-64 and the PS3 (RPCS3) agree bit for bit.
  - The input script is in `tests/switch-host/xlat_breakout/input.h`. Frame 1 is the attract screen. `-` starts a
    game, the first ball is lost, then the paddle moves left under the second ball, and later right. Two bricks are
    broken, and the game is still in play at frame 600.
  - The script was designed with a Python model of `updateWorld`, kept in scratch only, and then checked against
    the real run.
- [x] host `nx_framebuffer_test` and every other lane's tests pass. That includes 024's `xlat_nxhello`, 025's
      `nxhello_frames` and `nx_console_test`.
- [x] `third_party/switch-breakout/` is unchanged since base_sha. The patch applies to a fresh copy with
      `git apply -p1 --check`, both in the container and on the Mac.
  - It also applies with `git apply` in a build folder inside the repo: this was tested, and the paths are
    adjusted as they should be.
- [x] `docs/images/breakout-reference.png` is `tools/breakout-reference.py`'s output from the frame-300 dump.
  - It is an RGB PNG of 7.6 KB, written with zlib level 9.
  - `--check` compares decoded pixels and reports `0 pixels differ`. checks.sh runs that check itself.
- [ ] RPCS3 on the owner's Mac: this is for the main session. The normal build is at `/scratch/impl026/breakout.pkg`
      (`/private/tmp/claude-501/s/537476007550/scratchpad/impl026/breakout.pkg`, 186,352 bytes).
- [x] No personal data outside `third_party/`, and nothing built from libnx is in the repo. checks.sh section 7
      passes. `git status --ignored` shows no build outputs. The word list was never printed or copied.
- [x] `PRIVATE_WORDS=/scratch/private-words.txt bash .pipeline/026-framebuffer-game/checks.sh` in the lanes
      container ends with `ALL CHECKS PASSED`.

What was built:
- **Port**
  - `ports/breakout/breakout.patch`: a header that explains each hunk, then 2 hunks in `gamelogic.c` and 6 in
    `main.c`.
  - `ports/breakout/README.md`: points to `third_party/switch-breakout/UPSTREAM.md` and `LICENSE`, and shows how to
    apply and remake the patch with `git apply`.
- **Translator**
  - `recomp.py`: `NX_LIB` gains `nwindowGetDefault`, `framebufferCreate`, `framebufferMakeLinear`,
    `framebufferBegin`, `framebufferEnd` and `framebufferClose`. `LIB_COMMON` gains `itoa`. These are exactly the
    calls `--lib-calls` shows that were not already handled.
  - `libc.c`: `rt_c_itoa`, which behaves as newlib's `__itoa`: bases 2 to 36, `""` and NULL for any other base.
  - `nx.c`: the six wrappers, as the triage's m5 describes, plus a default `rt_nx_host_framebuffer`.
  - `guest.h`: the declarations.
- **PS3 program** (`apps/breakout`: Makefile, `main.c`, `guest.c`, `frame.c/.h`, `rgba.c/.h`)
  - It is built like nxhello: `generate.sh` runs into `build/gen`.
  - Each frame is converted (`rgba.c`, portable) into one of two linear A8R8G8B8 textures of pitch 5120, used in
    turn. One full-screen quad is drawn with the sprite shaders.
  - The main loop is paced at 59.94 Hz from the time base. A frame that is late by more than one period is skipped,
    but never two in a row, and the timing is rebased after 4 periods of lag.
  - The frame-time line comes every 120 iterations and gives the shown and skipped counts.
  - The pads are read with PSL1GHT's io library. A pad that reports no change (`len == 0`) keeps its last state.
- **Tests**
  - `tests/switch-host/xlat_breakout/{generate.sh,main.c,input.h}` and `.expected`.
  - `tests/switch-ps3-emulator/breakout_frames/Makefile` and `.expected`.
  - `tests/host/nx_framebuffer_test.c`: the conversion, the wrappers (including 8 stop cases run in a forked child)
    and `itoa`.
  - `tests/big-endian/nx_framebuffer.c`.
- **Tools and docs**
  - `tools/breakout-reference.py`.
  - `docs/breakout.md`.
  - A new "Framebuffer (026)" section in `docs/translator.md`. Its `--lib-list` and `--nx-list` blocks are updated
    and checked against the tool's output.
  - The patch added to the `docs/third-party.md` row.
  - Cross-references in `docs/nxhello.md` and `docs/switch-toolchain.md`.
  - A "From 026" backlog entry for the four SIMD forms (the triage's M1).

## Deviations from plan (and why)
- **The default framebuffer hook has its own macro, `RT_NX_HOST_FRAMEBUFFER`.**
  - The triage (m5/m11) put the default inside the `#ifndef RT_NX_HOST_HOOKS` block.
  - `apps/nxhello` defines `RT_NX_HOST_HOOKS` and only 025's four hooks. With the default in that block, the
    reference in `rt_nx_framebufferEnd` would be undefined, and 025's program would no longer link. The triage
    requires that it still links, and `apps/nxhello` is out of scope.
  - So the default is guarded by its own macro. `xlat_breakout/main.c` and `apps/breakout/source/guest.c` define
    both macros and all five hooks.
- **`itoa`'s host test is in `tests/host/nx_framebuffer_test.c`.**
  - The existing libc tests (`xlat_cstr` and others) are compiled against glibc, which has no `itoa`.
  - The only new host test file in scope (checks.sh section 8) is `nx_framebuffer_test.c`.
- **`framebufferCreate` and the other wrappers stop on unsupported use.** They stop with exit 3, through the
  runtime's existing error path, rather than returning an error `Result`. This is the plan's "the existing error
  path".
- **Button mapping, beyond the plan's list.** Cross also maps to `-`, so a game can be started with Cross or SELECT
  (START is `+` and quits). The left stick maps to `StickLLeft` and `StickLRight`, which the game reads through
  `AnyLeft` and `AnyRight`.
- **checks.sh section 4's hand-compile command is correct as written**
  (`gcc -std=c11 -O1 -I engine/include -I translator/runtime -I <gen> main.c -lm`). `main.c` includes the runtime
  and `input.h` by relative path, so the command works. No fix is needed.

## Lanes run
All were run in the lanes container with both volumes, from the repo root, after the final edits:
- host: `bash tools/host-lane.sh`: `host lane: 33 passed, 0 failed` (`PASS tests/host/nx_framebuffer_test.c`).
- switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh`: `host lane: 2 passed, 0 failed`
  (`xlat_breakout`, `xlat_nxhello`). The breakout run takes about 3.5 s of the 10 s `HOST_TIMEOUT`, and
  `generate.sh` about 4.5 s.
- big-endian: `bash tools/big-endian-lane.sh`: `big-endian lane: 24 passed, 0 failed` (`PASS ... nx_framebuffer.c`).
- ps3-emulator: `bash tools/ps3-emulator-lane.sh`: `ps3-emulator lane: 9 passed, 0 failed`.
- switch-ps3-emulator: `PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh`:
  `ps3-emulator lane: 2 passed, 0 failed` (`breakout_frames`, `nxhello_frames`). The RPCS3 run of `breakout_frames`
  takes about 28 s of the 60 s `PS3_TIMEOUT`, with the build about 38 s on top.
- checks: `PRIVATE_WORDS=/scratch/private-words.txt bash .pipeline/026-framebuffer-game/checks.sh`:
  `ALL CHECKS PASSED`.
- Extra: the normal build was run in headless RPCS3 inside the container for 30 s, with no pad, until the timeout.
  Its TTY printed `breakout: frame time avg` 23.7 to 25.5 ms over 120 frames, with about 70 shown and 50 skipped.
  That headless run under x86-64 emulation is not a measurement of the owner's RPCS3.

## Known gaps / doubts
- **Frame rate.** RPCS3 cannot run the loop at 60 Hz: the plan review measured 19.1 ms per frame for the guest's
  work alone. So the game plays slower than upstream there, and frame skip only partly makes up for it. The owner's
  RPCS3 and real-PS3 numbers are still to be recorded.
- **Display of skipped frames.** When the loop is slower than 60 Hz, at most every other frame is skipped. That
  shows about 30 to 40 frames a second, not fewer.
- **Two-texture reuse.** Writing a texture only after the previous flip has completed relies on the same assumption
  as nxhello's vertex buffers: video_flip waits for the previous flip.
- **Timeout margin.** The emulator test's 28 s run leaves about half of the 60 s timeout. A slower machine could get
  close to it.
- **The picture has not been seen on a screen.** It has only been checked through the reference image. The PS3's
  picture still has to be checked by eye in RPCS3.

## Owner's checklist and results
1. RPCS3 or a real PS3: play a game of Switch Breakout with a controller, and note the frame rate line in the TTY.
   The package for RPCS3 is `/scratch/impl026/breakout.pkg`. Start a game with SELECT or Cross; START quits.
   Result:
   Log or screenshot:
2. Real PS3 (HEN): the same.
   Result:
   Log or screenshot:

## Owner's checks: RPCS3 on the owner's Mac (main session, with the owner's go-ahead)
- Installed `breakout.pkg` ("Switch Breakout", HBKR00026). The attract screen showed the bricks, "GAME OVER" and
  "PRESS [-] TO START"; Cross started a game; Left and Right moved the paddle across the screen; missed balls took
  the count from 3 to 0 and the game ended on "GAME OVER"; START quit (`breakout: done after 1207 frames (802 shown)`).
- **Frame rate:** ten lines of `breakout: frame time avg 44156 to 51675 us over 120 frames (79 to 80 shown, 40 to 41
  skipped)`: about 46 ms per guest loop iteration, so about 22 iterations a second against upstream's 60. The game
  plays at roughly a third of upstream's speed, and about 14 frames a second are shown. Frame skip (never two in a
  row) cannot catch up at this cost. Recorded for 027's assessment; not measured on a real PS3.
- Not checked here: a real PS3 (HEN).
