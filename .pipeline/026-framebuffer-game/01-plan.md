---
status: draft
ticket: 026
base_sha: 349d095
lanes: host, switch-host, big-endian, ps3-emulator, switch-ps3-emulator
round: 1
---
# 026: Framebuffer game

## Goal
An existing open-source 2D Switch homebrew game, switch-breakout (MIT, kept unmodified in
`third_party/switch-breakout/` at commit `75747e7`, D18), is built with devkitA64 and libnx, translated by the
recompiler, and runs on the PS3 as "Switch Breakout" (`HBKR00026`) with controller input. Its frame rate is recorded.
This is the first program not written for this project to run through the translator.

## Non-goals
- Guest threads, sockets or nxlink in the translator (the port patch removes them; see Decision 1).
- Sound (the game has none), touch, more than one player, HD scaling options.
- Any change to the files in `third_party/switch-breakout/`.

## Decisions
1. **Port patch.** `ports/breakout/breakout.patch` (unified diff, applied to a copy in the build folder, never to
   `third_party/`) makes the smallest changes the game needs to build with the pinned libnx and to run without
   threads and sockets:
   - input: `hidScanInput` / `hidKeysHeld(CONTROLLER_P1_AUTO)` / `KEY_*` become libnx's pad API (`padConfigureInput`,
     `padInitializeDefault` or `padInitializeWithMask`, `padUpdate`, `padGetButtons`, `HidNpadButton_*`), with the
     same held-button meaning;
   - the game thread becomes a step in the main loop: `updateWorld` runs once every 3 frames (the upstream thread
     slept 50 ms, about 3 frames at 60 Hz), so play speed matches upstream;
   - `socketInitializeDefault`, `nxlinkStdio`, `socketExit`, `pthread_*` and the final `sleep(1)` are removed.
   The patch's header says what each hunk does and why. `ports/breakout/README.md` gives the upstream link, commit,
   licence and how to rebuild the patched source.
2. **Translator.** `translator/recomp.py`'s `NX_LIB` gains only the libnx functions the patched game calls and that
   are not inlined (expected: `nwindowGetDefault`, `framebufferCreate`, `framebufferMakeLinear`, `framebufferBegin`,
   `framebufferEnd`, `framebufferClose`, `padInitializeDefault` if used, plus any the map shows); every other libnx or
   newlib call the game reaches must already be translated code or the build stops with the existing "not supported"
   error. `translator/runtime/nx.c` implements them:
   - `framebufferCreate` accepts only 1280x720 `PIXEL_FORMAT_RGBA_8888` with 1 or 2 buffers (anything else: the
     existing error path), and allocates the buffers in guest memory;
   - `framebufferBegin` returns a guest pointer to the current buffer and the stride (1280 * 4); `framebufferEnd`
     calls a new host hook `rt_nx_host_framebuffer(const uint8_t *rgba, uint32_t stride)` and flips buffers;
   - the guest writes bytes R, G, B, A (little-endian `u32` stores of `RGBA8`); the runtime passes the bytes as they
     are, and the host side converts to the RSX's A8R8G8B8 (byte order explicit, AGENTS.md).
3. **The PS3 program** `apps/breakout` ("Switch Breakout", `HBKR00026`), built like 025's `apps/nxhello`: its Makefile
   copies the upstream source into `$(BUILD)/src`, applies the patch, builds it with devkitA64 (`generate.sh` under
   `tests/switch-host/xlat_breakout/`, as 024's), translates it, and compiles the C with the runtime and the engine.
   The host hook uploads each finished frame into one 1280x720 RSX texture (a converting copy, then the sprite
   shader draws it over the whole screen), and prints `breakout: frame time avg <us> over 120 frames` every 120
   frames. START is +, SELECT is - (the game's pause/attract key), the D-pad and left stick are left/right; SELECT +
   START held together exits, as in 013.
4. **Tests.**
   - switch-host `xlat_breakout`: builds and translates the patched game, runs it on the host with a scripted
     input (a fixed list of `(frame, buttons)` in `tests/switch-host/xlat_breakout/input.h`, written for this
     project: start a game, move left and right, let the ball drop) for 900 frames, and prints the FNV-1a 64 hash of
     the framebuffer at frames 1, 300, 600 and 900 plus the score and balls left; `.expected` holds those lines.
   - switch-ps3-emulator `breakout_frames`: the PS3 build with `BREAKOUT_TEST_FRAMES` uses the same input script,
     prints the same lines (the hash is computed on the guest's RGBA bytes, before conversion) and exits; its
     `.expected` equals the switch-host one, so x86-64 and the PS3 (big-endian) agree bit for bit.
   - host `nx_framebuffer_test.c`: the RGBA-to-A8R8G8B8 conversion and the framebuffer bookkeeping on hand-made
     buffers (no libnx involved).
5. **Reference image.** `tools/breakout-reference.py` writes `docs/images/breakout-reference.png` from the
   switch-host run's frame 300 (dumped by the test into the lane's temp folder, PNG written with stored deflate), so
   the owner can compare the PS3's picture. The image shows the game's own MIT-licensed graphics.
6. **Nothing built from libnx is committed** (as 024 and 025): no ELF, map, generated C, SELF or PKG; the patched copy
   lives only in build folders.
7. **Docs.** `docs/breakout.md`: what runs, the patch and why, controls, build, tests, frame rate, the reference
   image. `docs/third-party.md`: the switch-breakout row gains the patch.

## Acceptance criteria (testable)
- [ ] switch-host `xlat_breakout` and switch-ps3-emulator `breakout_frames` pass, and their `.expected` files are
      identical.
- [ ] host `nx_framebuffer_test` and all other lanes' tests pass (024's and 025's included).
- [ ] `third_party/switch-breakout/` is unchanged since base_sha; the patch applies cleanly with `patch -p1 --dry-run`
      to a fresh copy.
- [ ] `docs/images/breakout-reference.png` is what `tools/breakout-reference.py` makes from the lane's dump.
- [ ] RPCS3 on the owner's Mac (main session, with the owner's go-ahead for the screen): the game shows, the paddle
      moves with the D-pad, a game can be started, played and lost, and the frame rate is recorded.
- [ ] No personal data outside `third_party/` (D18); nothing built from libnx in the repo.
- [ ] `.pipeline/026-framebuffer-game/checks.sh` ends `ALL CHECKS PASSED`.

## Files in scope
- `ports/breakout/breakout.patch`, `ports/breakout/README.md`
- `translator/recomp.py`, `translator/runtime/nx.c`, `translator/runtime/*.h` (only the hook declaration and what
  the new functions need)
- `apps/breakout/Makefile`, `apps/breakout/source/*`
- `tests/switch-host/xlat_breakout/{main.c,generate.sh,input.h}`, `tests/switch-host/xlat_breakout.expected`,
  `tests/switch-ps3-emulator/breakout_frames/Makefile`, `tests/switch-ps3-emulator/breakout_frames.expected`,
  `tests/host/nx_framebuffer_test.c`
- `tools/breakout-reference.py`, `docs/images/breakout-reference.png`, `docs/breakout.md`, `docs/third-party.md`,
  `docs/nxhello.md` and `docs/switch-toolchain.md` (cross-references only)

## Steps
1. Port patch; the patched game builds with devkitA64; list the libnx calls it needs.
2. Translator and runtime support; switch-host test with its hash lines.
3. The PS3 program and its emulator test; the reference image.
4. Docs; checks pass; the main session plays it in RPCS3.

## Edge cases
- `framebufferBegin` may be called before the previous frame was shown: the runtime's flip order must match libnx's
  (2 buffers, the guest never writes the buffer being shown).
- The game reads uninitialised framebuffer memory? It clears the whole frame each `render`; the runtime zeroes new
  buffers anyway, so hashes are deterministic.
- Byte order: the hash is over the guest's bytes in guest order on both lanes.
- The game's update runs every third frame; on the PS3 a dropped frame must not change the game state's sequence in
  the test build (the test drives frames, not time).

## Lanes and checks
- host, switch-host, big-endian, ps3-emulator, switch-ps3-emulator: all tests, as `checks.sh` runs them.

## Checks for the owner
1. RPCS3 or a real PS3: play a game of Switch Breakout with a controller; note the frame rate line in the TTY.
2. Real PS3 (HEN): the same.
