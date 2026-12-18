---
status: ready-for-review
round: 1
---
# Implementation report

**Note from the main session (code triage):** `engine/ps3/io/` was renamed `engine/ps3/extra/` after this report, and
the `#include_next` workaround in `pad.h` was removed; the text below keeps the implementer's original wording.

The owner's checks are below with blank results, for the main session; the status is `ready-for-review`, as the
main session asked, because every agent check passes.

## Done (map to acceptance criteria)
- [x] `input_test`, `fixedstep_test` and `mixer_test` pass in the host lane: `host lane: 25 passed, 0 failed`.
  - `engine/src/input.c`, `engine/include/engine/input.h`: the 16 `INPUT_*` bits, `struct input_player` with the
    pending masks, `input_update`, `input_stick`, `input_from_pad`, `input_take` (decision 1).
  - `engine/src/fixedstep.c`, `engine/include/engine/fixedstep.h` (decision 2).
  - `engine/src/mixer.c`, `engine/include/engine/mixer.h`: 8 voices, the exact pan and mix formulas,
    `struct audio_ring` with `audio_ring_init` and `audio_ring_due`, and `synth_blip` (decision 3).
- [x] `mixer_test` also passes in the big-endian lane as `tests/big-endian/mixer_bytes.c`:
  `big-endian lane: 21 passed, 0 failed`. The checksums (blip X `d0a78d72`, blip O `10551cbf`, mix `0ec758f8`) are
  the same with the container's x86-64 gcc, PowerPC gcc under QEMU and the Mac's clang.
- [x] `input_frames` passes in the ps3-emulator lane: `ps3-emulator lane: 7 passed, 0 failed`.
- [x] `apps/input` builds (`make`, `make pkg`) with `-std=c11 -fasm -O2 -Wall -Wextra -Werror`; the normal build runs
  in RPCS3 headless until `rpcs3: timeout` and prints `input: start`, `input: error audio audioInit 80010002`,
  `input: pads 1`, `input: frame 60` ... `input: frame 600`, `input: ticks 597 frames 600 dropped 0`, and no other
  error line (measured with `tools/rpcs3-run.sh <copy>/apps/input/input.self 20`).
  - `engine/ps3/io/pad.{c,h}`, `engine/ps3/io/audio.{c,h}` (decisions 4 and 5), compiled only by `apps/input`.
  - `apps/input/Makefile`, `apps/input/source/main.c`, `apps/input/shaders/sprite.{vcg,fcg}` (copies of the
    sprite shaders with the first comment line changed) (decision 6, decision 9's clock).
  - `tests/ps3-emulator/input_frames/Makefile`, `tests/ps3-emulator/input_frames.expected` (decision 7).
  - `docs/input.md`, a Limits line in `docs/rpcs3.md`, 013 in the PSL1GHT row of `docs/third-party.md` (decision 8).
- [x] `.pipeline/013-input-sound-timing/checks.sh` ends `ALL CHECKS PASSED`.
- [ ] The owner's checks below are filled in (for the main session).

## Deviations from plan (and why)
- **`-fasm` beside `-std=c11`** in `apps/input/Makefile`. PSL1GHT's headers use the GNU `asm` keyword
  (`register u64 p1 asm("3")` in `ppu-lv2.h`), which ISO modes turn off: with `-std=c11` alone every file that
  includes them fails to compile. `-fasm` turns only that keyword back on; the language mode stays ISO C11, so
  floating-point contraction stays off as the plan wants. No `-std=gnu*` anywhere.
- **`engine/ps3/io/pad.h` shadows PSL1GHT's `<io/pad.h>` (a plan problem, worked around; please decide).** Every
  app's Makefile puts `engine/ps3` in the include path, so `#include <io/pad.h>` in hello, triangle, sprites,
  basics3d and split (and in apps/input) finds the planned file `engine/ps3/io/pad.h` before PSL1GHT's. The first
  checks.sh run with a plain header failed: all five other apps failed to build (`padInfo` unknown) and the
  emulator lane failed their tests. The file's path is fixed by the plan and checks.sh (file list and allowed
  paths), and the other apps must not change, so the header now starts with `#include_next <io/pad.h>` (PSL1GHT's
  header, the next folder on the path that has one) and only declares `struct input_player` (triangle has no
  `engine/include` in its path). The other apps get PSL1GHT's declarations as before plus three unused prototypes
  (`pad_init`, `pad_read`, `pad_end`; no name clashes). `pad.c` includes `<io/pad.h>`, not `"pad.h"`: found beside
  `pad.c`, `"pad.h"` would make `#include_next` start from the top of the path and miss PSL1GHT's header.
  `pad_read` takes `struct input_player *p` (4 players) instead of the plan's `struct input_player p[4]`, since
  `INPUT_PLAYERS` is not visible there. The cleaner fix is a name that does not collide (for example
  `engine/ps3/io/pads.h`, or a folder other than `io`), which needs the plan's file list and checks.sh's file list
  and allowed-paths regex changed; checks.sh was not edited.
- **`audio_ring_due`'s overtaken rule.** Read literally, "when `next` is not among `read + 1 ... read + lead`" would
  call a full ring (everything written up to `read + lead`, so `next` is `read + lead + 1`) an underrun on every
  frame that has nothing due. The code treats `next == read + lead + 1` as full (nothing due, no underrun) and only
  `next` outside `read + 1 ... read + lead + 1` as overtaken. With 16 blocks and lead 14 that means `next == read`.
  Documented in `mixer.h` and host-tested (a full ring; the reader reaching `next`).
- **Clamp values.** The edge case says "8 voices at full scale clamp at exactly 1.0 and -1.0", but decision 3's
  formula clamps at `32767 * 256`, which gives `32767 / 32768` on the positive side. The code follows the formula;
  the host test checks `32767.0f / 32768.0f` and exactly `-1.0f`.
- **Small choices the plan left open:** `mixer_play` also returns -1 for a gain or pan out of range; a voice of
  length 0 is freed (and counted in `finished`) at the next `mixer_render`, even of 0 frames; after a clock goes
  backwards `fixedstep` keeps the new time; `audio_open` pumps once right after `audioPortStart` (the reader is at
  block 0, so blocks 1 to 14 are written before the first frame and the first frame does not count an underrun);
  `audio_open` also refuses a port config with no buffer or other than 16 blocks and 2 channels (printed as
  `audioGetPortConfig`). The squares, background and dividers are `video_clear_rect` clears; text uses the sprite
  code. In the test build the pads are still read but X and O play nothing, so `finished == 1` cannot depend on
  input.

## Lanes run
All inside the lanes container (`ps3-homebrew-lanes`, linux/amd64) from the repo root. The final run of all three
lanes is the one inside checks.sh (after the `pad.h` fix below), which requires these exact last lines; the lanes
were also run on their own while working.
- host: `bash tools/host-lane.sh` - `host lane: 25 passed, 0 failed` (PASS `fixedstep_test.c`, `input_test.c`,
  `mixer_test.c` among them).
- big-endian: `bash tools/big-endian-lane.sh` - `big-endian lane: 21 passed, 0 failed` (PASS `mixer_bytes.c`).
- ps3-emulator: `bash tools/ps3-emulator-lane.sh` - `ps3-emulator lane: 7 passed, 0 failed` (PASS `input_frames`
  and the six earlier tests).
- checks: `PRIVATE_WORDS=/scratch/private-words.txt bash .pipeline/013-input-sound-timing/checks.sh` -
  `ALL CHECKS PASSED`.

## Known gaps / doubts
- The real audio port (`audio_open`, `audio_pump`, `audio_close`) has never run: RPCS3 without firmware fails
  `audioInit`. Its block arithmetic is the host-tested `audio_ring_due`, and the test build runs that and the mixer
  on the Cell, but the port addresses, the 64-bit read index and the float layout are only checked by the owner
  (check 3).
- Pads in the lane: only "pad 0 connects, nothing is pressed" is seen (`input: pads 1` in the normal run). The bit
  mapping is host-tested through `input_from_pad`; that PSL1GHT's `button[2]` and `button[3]` hold those bits on a
  real pad, and that the stick fields are not swapped, is for the owner (checks 2 and 6).
- The squares are drawn at the last logic step's position, with no interpolation through `fixedstep_alpha` (the
  plan did not ask the app to use it), so above 60 fps they still move in 60 Hz steps.
- The test build's `TICKS --` and `FRAME --.- MS` text is drawn but no screenshot is compared (the plan has none).

## Owner's checklist and results
1. Install `input.pkg` in RPCS3 and start Input and Sound: four panels, P1 `CONNECTED` (RPCS3's keyboard pad or a
   controller), the others `NO PAD`, `TICKS` counting up.
   Result: pass (main session, RPCS3 with firmware on the owner's Mac, 2026-12-17): four panels with grey dividers,
   `P1 CONNECTED` (RPCS3's keyboard pad), P2 to P4 `NO PAD`, `TICKS` counting, `FRAME 25.0` to `32.9 MS`.
   Log or screenshot: TTY `input: start`, `input: audio port open`, `input: pads 1`.
2. On P1, each button shows its name while held; the D-pad and the left stick move the square; the stick values
   change and read 0 at rest.
   Result: partly checked. The D-pad moved P1's square right and down and it stopped at the panel's edge; the left
   stick (keyboard A) moved it left; stick values read `L 0 0`, `R 0 0` at rest. Button names while held were not
   seen: my tools release a key before they take a screenshot. Left to the owner: the held-button names and the
   stick values while moved.
   Owner, 2026-12-18 (RPCS3 on the Mac, keyboard pad): pass, "first player shows buttons pressed".
   Log or screenshot: screenshots in the session only.
3. Sound (RPCS3 with the firmware installed, where the port opens: the TTY prints `input: audio port open`): X plays
   a short high falling blip, O a lower longer one, from the left side for P1; pressing X quickly many times gives
   overlapping blips without crackles or gaps; the TTY's `input: audio underruns <n>` stays 0.
   Result: not checked by the main session (it cannot hear). The port opened (`input: audio port open`); X and O
   each played (`input: sound 1 x`, `input: sound 1 o`); underruns: 2 during start-up and 3 more while the game's
   window was being switched between desktops (a stall), none otherwise. The owner listens.
   Owner, 2026-12-18: pass, "Sound works". The TTY of that run printed `input: audio underruns 0` throughout (no
   non-zero count at all), with 47 `input: sound` lines.
   Log or screenshot: TTY lines above.
4. Timing: after a minute, the TTY's `input: ticks <t> frames <f>` lines show about 60 ticks per second of running
   time whatever the frame rate, and `dropped 0`.
   Result: pass for the rate: `TICKS` went from 11036 to 11658 (622) in about 10.3 s, about 60 per second, while
   frames took 25 to 33 ms (30 to 40 fps). `dropped` was 13 after start-up (shader compilation) and 189 after the
   window switch, not 0: both are stalls longer than 5 steps, where the plan's rule drops the backlog.
   Log or screenshot: TTY `input: ticks 739 frames 600 dropped 13` ... `input: ticks 11988 frames 9000 dropped 189`.
5. SELECT and START together exit to the game list; the TTY ends `input: done after <n> frames`.
   Result: not checked: my tools cannot hold two keys at once. The owner's check. RPCS3 was closed instead.
   Owner, 2026-12-18: pass, "The space return combination works"; the TTY ended `input: done after 51425 frames`.
   That run's timing: `input: ticks 56859 frames 51000 dropped 110` (dropped rose in steps, 0 to 110, at stalls).
   Log or screenshot: TTY lines above.
6. Four pads (the owner's controllers, or RPCS3 pad handlers if the owner sets them up): each panel shows
   `CONNECTED` and reacts only to its own pad; the TTY prints `input: pads <n>` as pads come and go.
   Result: not checked: needs the owner's controllers (or pad handlers the owner sets up). The owner has no
   controllers to hand (2026-12-18); deferred to 017, which needs four players (backlog).
   Log or screenshot: none.
7. Real PS3 (when HEN is available): checks 1 to 6 with real controllers.
   Result: not run: needs HEN.
   Log or screenshot: none.
