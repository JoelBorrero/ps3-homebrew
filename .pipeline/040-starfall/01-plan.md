---
status: approved
ticket: 040
base_sha: 5303228
lanes: host, switch-host, big-endian, ps3-emulator, switch-ps3-emulator
round: 1
---
# 040: Starfall, a first SDL2 game

## Goal
An existing open-source SDL2 game, Starfall (MIT, C, a space shooter that makes all its pictures and sounds in code), runs on
the PS3 through the translator, from the title screen to game over, with a PS3 controller and sound.

## Non-goals
- Saving the high score to disk: it lasts until the program quits (the owner's choice).
- The Blue Danube title tune (CC BY-SA 4.0): left out; the title plays the game's boss theme (the owner's choice).
- PNG, `SDL_mixer`, keyboards, more than one player, `SDL_GetKeyboardState`, the C library's files.
- The rest of libm: only `sin`, `sinf` and `cosf`.
- A frame rate promise on a real PS3. This ticket measures; a later one speeds up if needed.

## What a probe found (main session, outside the repo)
Starfall at commit `f4f8f10175bcb095703e0ff30ce984ff3542a077`, with a small port patch, builds with devkitA64 and links with SDL2.
Its own code then needs, beyond today's lists:
- C library: `rand`, `sin`, `sinf`, `cosf`. (It never calls `srand`. `toupper` is inline and reads newlib's `_ctype_` data.)
- SDL: `SDL_GetRenderDrawBlendMode`, `SDL_memset` (from `SDL_zero`).
- 57 instruction words in five forms, by bits 31 to 10: `0x5e21d8` SCVTF Sd,Sn (46), `0x5ea1b8` FCVTZS Sd,Sn (6), `0x7e21d8`
  UCVTF Sd,Sn (2), `0x7ea1b8` FCVTZU Sd,Sn (1), `0x0f3f04` SSHR Vd.2S,Vn.2S,#1 (2).
- The runtime's `SDL_CreateWindow` takes 1280x720 only; the game asks for 640x480 with a logical size of 160x120.
The probe's patched copy is in `/private/tmp/claude-501/s/537476007550/scratchpad/p040/` (`up/` the vendored form, `w/` patched);
use it as a draft, not as reviewed code.

## Acceptance criteria (testable)
- [ ] `third_party/starfall/` holds upstream's `LICENSE`, `main.c`, `src/` and `include/` at that commit, plus `UPSTREAM.md`. The one
      change: `src/soundtrack.c` has no Blue Danube note tables, and `soundtrack_play_title` plays the Mountain King voices.
      `UPSTREAM.md` says so, and lists what is left out (README, `.cbp`, Makefile, `.gitignore`). A row in `docs/third-party.md`
      with the sources upstream states for the two tunes that stay (Mutopia 1888; Chopin's first edition).
      No note data of the tune is anywhere in the repo, the patch included.
- [ ] `ports/starfall/starfall.patch` holds every other change, applied in build folders only: 1280x720 window; the picture's placing
      (below); controller input; on-screen texts; the high score in memory. `ports/starfall/Makefile` (or the patch) builds it with devkitA64.
- [ ] `recomp.py` translates it with `unsupported: 0`. The new instruction forms: SCVTF, UCVTF, FCVTZS and FCVTZU, scalar
      SIMD&FP register to register, S and D; SSHR by immediate, `.2S` and `.4S`, shifts 1 to 32. Any other neighbour encoding (half
      precision, other lane sizes, the vector conversions) stays unsupported and is tested as such where the tests do that.
- [ ] A new assembly test `simd3` matches QEMU for them on x86-64 and big-endian, with NaNs, infinities, saturation, negative
      zero, the FPCR rounding modes for SCVTF and UCVTF, and the upper bits of the destination cleared.
- [ ] `rand` gives newlib's sequence (state 64 bits, start 1: `state = state * 6364136223846793005 + 1`, result
      `(state >> 32) & 0x7fffffff`; confirm the constant and the start value in the library's disassembly).
- [ ] `sin`, `sinf`, `cosf` are this project's own code in the runtime (`libc.c` or `rt_math.h`, never a file named `math.h`), using
      only IEEE double `+ - *` and integer operations, so every lane gives the same bits (no `libm`, no fused multiply-add: see
      "No maths library" in `docs/translator.md`). Range: |x| up to 2^27 * pi/2; a larger finite |x| stops with a message naming the
      function. `sin` within 1 ulp there, or within 2^-60 absolute near its zeros; `sinf` and `cosf` within 1 ulp of float.
      A NaN gives itself quieted, an infinity the AArch64 default NaN (`0x7ff8000000000000`, `0x7fc00000`), -0 gives -0.
      Coefficients and constants are derived here (the script or its method is in the docs), not copied from fdlibm.
- [ ] `libm_test` holds inputs and references as bit patterns made with Python `decimal` with digits to spare, includes inputs next to
      multiples of pi/2 and to the range's end, computes the errors itself, prints the worst and a pass or fail for the bound, a hash of
      the raw outputs (equal on x86-64 and big-endian), and the out-of-range stop from a child.
- [ ] `tests/switch-host/xlat_starfall` and `tests/switch-ps3-emulator/starfall_frames` run the same scripted game and print the
      same lines (byte-identical expected files): title, start, moving in all directions, firing, pause and resume, at least one
      kill and one hit taken, with frame hashes and the audio hash. At most 900 frames. Some of the input comes from pad 1. The script
      and the checkpoints are one header, `tests/switch-host/xlat_starfall/script.h`, which `apps/sdlrender/source/main.c` uses too.
- [ ] `tests/switch-host/xlat_starfall_boss` (host only) builds the game with its developer tools on and runs the boss wave, all
      three boss phases, the player's death, GAME OVER with a new high score, the
      return to the title, and quitting with SELECT; frame and audio hashes. It stays inside the lane's 10 s limit for a run.
- [ ] `apps/starfall` builds `starfall.self` and `starfall.pkg` (title "Starfall", APPID `HSTF00040`), by including
      `apps/sdlrender/Makefile`, whose prerequisites for this program are `third_party/starfall`, the patch, the port's Makefile and
      its `generate.sh`; the six existing programs build and print as before.
- [ ] Starfall's normal build (not the other six) prints on the TTY every 600 frames the mean and largest work time of a frame, and how
      many were over 16.7 ms. Work time: from one present's end to the next one's end, less the time inside `video_flip`'s wait and
      `rt_sdl_host_delay`.
- [ ] `docs/starfall.md` gives the controls, the build, the checks, and the cost: guest instructions per frame and helper and
      wrapper calls per frame (`--count`) for the title, play and boss, split into audio and the rest; the pixels the software renderer
      writes per frame (title, play, boss with a flash) and the conversion and upload; and an estimate for the PS3 with 027's method
      and a stated cost per pixel. It says plainly that it is an estimate, and that below 60 frames a second the game gets slower and
      harder, since things move by the frame but come and go by the clock.
- [ ] Every existing expected output is unchanged.

- [ ] The picture is centred: in every hashed frame, one of them during a screen shake, columns 0 to 159 and 1120 to 1279 are
      black and both halves of the middle show something. The game tests' `main.c` checks this and prints it.

## The picture (in the port patch)
Upstream's screen shake sets the viewport every frame, which drops the logical size's side bars on a 16:9 window: SDL does this
too, and the runtime copies it. So the port draws each frame into a 160x120 target texture, without a logical size, and then
clears the window to black and copies the texture to `{160, 0, 960, 720}`. The runtime's viewport rule does not change.

## Controls (in the port patch, `src/port_input.c` and `include/port_input.h`)
PS3 name (Switch name, by `padmap.h`'s positions):
- D-pad or left stick: move. Stick threshold 12,000 of 32,767.
- Cross or Circle (B or A): fire, held; on the title, start.
- START (+): title: start; playing: pause and resume; game over: back to the title.
- SELECT (-): on the title only: quit.
The runtime always reports 8 attached pads, plugged in or not, and never sends a removal event (docs/translator.md, 037). So the port
opens all 8 as they are added, takes a button press from any of them, and ORs what they hold. Pulling a pad out only lets its
buttons go. It turns button events into the key events upstream's `process_input_events` already handles, and gives the game a key
table of its own in place of `SDL_GetKeyboardState`.
Only under `STARFALL_DEV_TOOLS`, which the released build never defines: L1 (L) is key `5` for one frame (jump to the boss wave) and L2
(ZL) turns `player.dev_invulnerable` on or off. The build for the boss test adds `src/dev_tools.c`.
Texts: "PRESS START" for "PRESS SPACE" and "PRESS ENTER"; the two help lines name the D-pad and Cross, in words the game's font has.
The game's own rule stays: the press that starts a game does not fire until it is let go.

## Files in scope
- `third_party/starfall/`, `ports/starfall/`, `apps/starfall/Makefile`, `apps/sdlrender/{Makefile,source/main.c,source/guest.c}`
- `translator/recomp.py`, `translator/runtime/{guest.h,libc.c,sdl.c}` and, for `sin`, a new `translator/runtime/math.h` or `rt_math.h`
- tests: `tests/translator/src/simd3.S`, its generated C and expected file, `tests/{host,big-endian}/xlat_simd3*`,
  `tests/{host,big-endian}/libm_test.{c,expected}`, a case for the blend-mode getter and `SDL_memset` in an existing SDL unit test,
  the three game tests above, `tests/translator/regenerate.sh`
- docs: `docs/starfall.md`, `docs/translator.md`, `docs/sdlrender.md`, `docs/third-party.md`, `ports/starfall/README.md`
- `.pipeline/040-starfall/checks.sh` (written by the implementer from 039's: `git show 5303228^2~1:.pipeline/039-sdl2-files/checks.sh`)

## Steps
1. Vendor the game; scan it for notes of the tune, names outside the licence, and email addresses.
2. Instruction forms with `simd3`; then `rand`, `sin`, `sinf`, `cosf` and the two SDL wrappers with unit tests.
3. The port patch and the two switch-host tests; look at some frames as images to choose checkpoints that show something.
4. `apps/starfall` and `starfall_frames`.
5. Measure with `--count`; write the docs; run `checks.sh`.

## Edge cases
- GCC may merge `sinf` and `cosf` of one argument into a `sincosf` call: it did not in the probe. If it does, build with the flag
  that prevents it.
- The audio callback calls `rand`, as the game does: with the virtual clock its turns are fixed, so the scripted game repeats.
  On a real clock two games differ; that is upstream's behaviour too.
- The audio callback runs inside common SDL calls (D25): `soundtrack_*` calls lock the device around changes, never wait on it.
- FP helpers and `sin`: the PS3 build must not contract `a*b+c` (check `-ffp-contract` reaches the sine code in every lane).
- Expected values for `sin`, `sinf`, `cosf`: from an independent high-precision source (Python with `decimal` or integers), never
  from the code under test or the host's libm alone.
- The boss warning's sound phase keeps growing while the game is paused: the `sin` range covers about 30 hours of it.
- Two pads held at once; one let go while the other holds; START pressed in the death pause (upstream's `P` ignores it: check).
- `highscore_save` gives success, so upstream prints no warning.
- Nothing built from devkitPro (ELF, map, generated C, SELF, PKG) is committed or quoted.

## Lanes and checks
`PRIVATE_WORDS=<word list> bash .pipeline/040-starfall/checks.sh` in the lanes container ends with `ALL CHECKS PASSED`. It runs:
- host: `bash tools/host-lane.sh` - 0 failed, 039's 48 plus the new tests
- big-endian: `bash tools/big-endian-lane.sh` - 0 failed
- switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh` - 0 failed, 039's 9 plus 2
- ps3-emulator: `bash tools/ps3-emulator-lane.sh` with the names of its `xlat_*` tests; the others share no changed file - 0 failed
- switch-ps3-emulator: `starfall_frames`, the six SDL programs, `nxhello` and Breakout's - 0 failed
- the package of `apps/starfall`, the privacy scan, the scope check, existing expected files unchanged
Independent parts run side by side, within 5 processors, as in 039.

## Checks for the owner
1. In RPCS3 on the Mac (firmware installed) or a PS3: install `starfall.pkg`. The title shows moving stars and plays music; START
   starts; the ship moves, Cross fires, enemies explode with sound; START pauses. Say if it feels slow or the sound crackles, and
   copy the TTY's time lines.
