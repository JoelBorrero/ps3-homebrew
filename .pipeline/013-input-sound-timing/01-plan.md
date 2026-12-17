---
status: draft
ticket: 013
base_sha: a66f475
lanes: host, big-endian, ps3-emulator
round: 1
---
# 013: Input, sound, timing

## Goal
The engine reads up to 4 controllers, plays sound effects through a small software mixer, and runs game logic in a
fixed-step loop that does not depend on the frame rate. The input edges, the fixed-step accounting and the mixer are
portable C with host-lane tests; a PS3 app, "Input and Sound", shows all four pads and plays a sound on a button, for
the owner to check pads and sound in RPCS3.

## Non-goals
- Music, streaming, sound files or any audio asset: the one sound effect is synthesised at start-up by our own code.
- Rumble, motion sensors, the PlayStation Move, keyboards and mice.
- Configuring RPCS3's pad handlers on the owner's Mac (that is the owner's setting).
- The kart racer's controls (017).
- Changing the other apps (hello, triangle, sprites, basics3d, split).

## Decisions
1. **Input (portable).** `engine/src/input.c` and `engine/include/engine/input.h`: 16 button bits (`INPUT_UP`,
   `INPUT_DOWN`, `INPUT_LEFT`, `INPUT_RIGHT`, `INPUT_CROSS`, `INPUT_CIRCLE`, `INPUT_SQUARE`, `INPUT_TRIANGLE`,
   `INPUT_L1`, `INPUT_R1`, `INPUT_L2`, `INPUT_R2`, `INPUT_L3`, `INPUT_R3`, `INPUT_START`, `INPUT_SELECT`) and
   `struct input_player { int connected; uint16_t held, pressed, released; int16_t lx, ly, rx, ry; }` for 4 players.
   `input_update(struct input_player *p, int connected, uint16_t buttons, uint8_t lx, uint8_t ly, uint8_t rx,
   uint8_t ry)` sets `pressed = buttons & ~old_held` and `released = old_held & ~buttons`. A disconnected pad has
   `held = 0` and produces neither presses nor releases (a pad pulled out with X held does not fire X's release, and
   one plugged in with X held does fire X's press). `input_stick(uint8_t raw)` maps the pad's 0 to 255 (128 centre)
   to -1000 to 1000 in integers only: `|raw - 128| <= 24` is 0 (dead zone), beyond it the value grows linearly to
   exactly -1000 at 0 and 1000 at 255, and `input_update` stores it for each axis (y down is positive, as the pad).
2. **Fixed step (portable).** `engine/src/fixedstep.c` and `engine/include/engine/fixedstep.h`:
   `fixedstep_init(&f, hz, max_steps)`, `int fixedstep_advance(&f, uint64_t now_us)` returns how many logic steps to
   run now. Time is kept as an exact remainder (`acc += dt_us * hz`, one step costs 1,000,000), so 60 Hz never
   drifts: 10 simulated seconds give exactly 600 steps at any frame rate. The first call only records the time and
   returns 0. A clock that goes backwards counts as no time. More than `max_steps` due at once runs `max_steps` and
   drops the rest of the backlog (whole steps; the fraction is kept), counting the dropped steps in `f.dropped`.
   `fixedstep_alpha(&f)` gives the fraction to the next step in thousandths (0 to 999), for drawing between steps.
3. **Mixer and sound (portable).** `engine/src/mixer.c` and `engine/include/engine/mixer.h`: 8 voices, each a
   pointer to mono 16-bit samples (native byte order, made in memory, never read from a file), a length and a gain
   (0 to 256, 256 = 1.0) with a pan (-256 left to 256 right, linear). `mixer_play` returns the voice number, or -1
   when all 8 are busy (no stealing). `mixer_render(&m, float *out, frames)` writes interleaved stereo floats, adds
   the voices, clamps each sample to [-1, 1], and frees a voice the moment its last sample is mixed;
   `m.finished` counts finished voices. `synth_blip(int16_t *out, n, rate, f0_hz, f1_hz)` writes a square wave whose
   frequency slides from f0 to f1 with a linear fade-out, using an integer phase accumulator only, so its output is
   the same bytes on every compiler and host. The app makes two blips at start: 0.15 s, 880 to 440 Hz (X) and
   0.25 s, 220 to 110 Hz (O), at 48,000 Hz.
4. **PS3 pads.** `engine/ps3/pad.c` and `pad.h`: `pad_init()` (`ioPadInit(7)`), `pad_read(struct input_player p[4])`
   (`ioPadGetInfo`, then `ioPadGetData` for each connected pad 0 to 3; a pad whose data read fails, or whose data has
   length 0, keeps its last buttons for that frame, since PSL1GHT returns length 0 when nothing changed), `pad_end()`.
5. **PS3 audio.** `engine/ps3/audio.c` and `audio.h`: `audio_open(struct mixer *m)` calls `audioInit`, opens a
   2-channel port with 8 blocks of 256 frames (`AUDIO_PORT_2CH`, `AUDIO_BLOCK_8`, `AUDIO_PORT_INITLEVEL`, level 1.0)
   and starts it. `audio_pump()`, called once per frame, reads the 64-bit read index at `config.readIndex` and fills
   every block from the last one written up to 4 blocks ahead of the read index, with `mixer_render` into the port
   buffer at `config.audioDataStart`. At 48,000 Hz a block is 5.3 ms, so 4 blocks cover 21 ms, more than a 60 fps
   frame; at 30 fps or slower the audio may starve and repeat a block (recorded, not fixed here). `audio_close()`
   stops and closes the port and calls `audioQuit`. Returns are checked; failure prints `input: error audio <call>
   <code>` and the app continues without sound.
6. **The app** `apps/input` ("Input and Sound", `HBKR00013`, content ID
   `UP0001-HBKR00013_00-0000000000000000`):
   - **Screen:** four panels (the 4-viewport layout of `engine/src/viewport.c`, 1280x720, 4-pixel grey dividers,
     used only for positions), drawn with 012's sprite and text code (`engine/sprite.c`, copies of the sprite shaders,
     the 8x8 font). Each panel shows `P<n>` and `CONNECTED` or `NO PAD`, the names of the held buttons, the left
     and right stick values (`L -1000 0`, `R 0 1000`), and a 16x16 square that the D-pad and the left stick move at
     4 pixels per logic step (stick: speed scaled by the value), kept inside the panel. The top line shows
     `TICKS <n>` (logic steps since start) and `FRAME 16.7 MS`.
   - **Logic:** a 60 Hz fixed step (`fixedstep`, at most 5 steps per frame) runs the squares; input is read once per
     frame, and its `pressed` bits are handed to the first logic step of that frame only.
   - **Sound:** X plays the high blip and O the low one, panned by player (P1 -192, P2 -64, P3 64, P4 192), gain 160.
   - **Exit:** SELECT and START held together on any pad (START alone is shown like any button).
   - **TTY:** `input: start`, `input: audio port open`, `input: pads <n>` whenever the number of connected pads
     changes, `input: frame <n>` every 60 frames, `input: ticks <t> frames <f> dropped <d>` every 600 frames and
     `input: sound <player> <x|o>` per sound (normal build only), `input: done after <n> frames`.
   - **Test build** (`INPUT_TEST_FRAMES=<n>`): stops after n frames; prints no pad, tick or timing lines; at frame 30
     it plays the high blip by itself and prints `input: sound played`; the last line is
     `input: done after <n> frames, sound finished` when the mixer's `finished` count is 1 by then, otherwise
     `input: done after <n> frames, sound not finished`. The counter shows `FRAME --.- MS` and `TICKS --`.
7. **Emulator test** `tests/ps3-emulator/input_frames`: the test build with 300 frames. Expected TTY:
   `input: start`, `input: audio port open`, `input: sound played`, `input: frame 60` to `input: frame 300` every 60,
   `input: done after 300 frames, sound finished`. It proves the port opens and RPCS3's audio thread consumes
   blocks (the blip is 7,200 frames, about 29 blocks, and finishes only if the read index advances). Whether RPCS3
   headless (Null audio) advances the read index must be measured at plan review.
8. **Docs** `docs/input.md` (Build, What it shows, Controls, Sound, Timing, Checklist); the PSL1GHT row of
   `docs/third-party.md` names 013 (audio and pad libraries). No other third-party file.

## Acceptance criteria (testable)
- [ ] `input_test`, `fixedstep_test` and `mixer_test` pass in the host lane: `host lane: 25 passed, 0 failed`.
- [ ] `mixer_test` also passes in the big-endian lane as `tests/big-endian/mixer_bytes.c` (the blip's bytes and a
      mix checksum equal fixed values on both byte orders): `big-endian lane: 21 passed, 0 failed`.
- [ ] `input_frames` passes in the ps3-emulator lane: `ps3-emulator lane: 7 passed, 0 failed`.
- [ ] `apps/input` builds (`make`, `make pkg`) with `-Wall -Wextra -Werror`; the normal build runs in RPCS3
      headless until `rpcs3: timeout` and prints `input: start` and `input: audio port open`.
- [ ] `.pipeline/013-input-sound-timing/checks.sh` ends `ALL CHECKS PASSED`.
- [ ] The owner's checks below are filled in.

## Files in scope
- `engine/src/input.c`, `engine/include/engine/input.h` - button edges and sticks
- `engine/src/fixedstep.c`, `engine/include/engine/fixedstep.h` - fixed-step accounting
- `engine/src/mixer.c`, `engine/include/engine/mixer.h` - voices, mixing, `synth_blip`
- `engine/ps3/pad.c`, `engine/ps3/pad.h`, `engine/ps3/audio.c`, `engine/ps3/audio.h` - PS3 back ends
- `apps/input/` - `Makefile`, `source/*.c`, `source/*.h`, `shaders/*.vcg`, `shaders/*.fcg`
- `tests/host/input_test.c`, `tests/host/fixedstep_test.c`, `tests/host/mixer_test.c`
- `tests/big-endian/mixer_bytes.c`
- `tests/ps3-emulator/input_frames/Makefile`, `tests/ps3-emulator/input_frames.expected`
- `docs/input.md`, `docs/third-party.md`

## Steps
1. `input`, `fixedstep` and `mixer` with their host tests; `mixer_bytes` for the big-endian lane.
2. `engine/ps3/pad.c` and `engine/ps3/audio.c`.
3. `apps/input` with its test build; `tests/ps3-emulator/input_frames`.
4. `docs/input.md`, the third-party row; `checks.sh` passes.

## Edge cases
- **Input:** both a press and a release in one frame are not seen (one sample per frame); a pad index above 3 is
  ignored; sticks at 0, 103, 104, 128, 152, 153 and 255 (the dead-zone edges and ends) are tested.
- **Fixed step:** `hz` 0 or `max_steps` 0 is refused (`fixedstep_init` returns -1); `dt * hz` cannot overflow for
  any gap under 2^64 / 240 microseconds, and a single gap longer than 10 s counts as 10 s.
- **Mixer:** rendering 0 frames; a voice of length 0 finishes at once without writing; 8 voices at full scale clamp
  at exactly 1.0 and -1.0; gain 0 still runs the voice to its end; `mixer_play` with a null pointer returns -1.
- **Byte order:** samples and floats are written natively by the PPU, which is what the audio port reads; the
  big-endian test pins the blip's bytes through `int16_t` values, not memory images.
- **Determinism:** tests use simulated clocks only; the emulator test's output does not depend on timing (the sound
  line is printed at frame 30 by count, the finished state only at the end).

## Lanes and checks
- host: `bash tools/host-lane.sh` ends `host lane: 25 passed, 0 failed`.
- big-endian: `bash tools/big-endian-lane.sh` ends `big-endian lane: 21 passed, 0 failed`.
- ps3-emulator: `bash tools/ps3-emulator-lane.sh` ends `ps3-emulator lane: 7 passed, 0 failed`.

## Checks for the owner
1. Install `input.pkg` in RPCS3 and start Input and Sound: four panels, P1 `CONNECTED` (RPCS3's keyboard pad or a
   controller), the others `NO PAD`, `TICKS` counting up.
2. On P1, each button shows its name while held; the D-pad and the left stick move the square; the stick values
   change and read 0 at rest.
3. Sound: X plays a short high falling blip, O a lower longer one, from the left side for P1; pressing X quickly
   many times gives overlapping blips without crackles or gaps.
4. Timing: after a minute, the TTY's `input: ticks <t> frames <f>` lines show about 60 ticks per second of running
   time whatever the frame rate, and `dropped 0`.
5. SELECT and START together exit to the game list; the TTY ends `input: done after <n> frames`.
6. Four pads (the owner's controllers, or RPCS3 pad handlers if the owner sets them up): each panel shows
   `CONNECTED` and reacts only to its own pad; the TTY prints `input: pads <n>` as pads come and go.
7. Real PS3 (when HEN is available): checks 1 to 6 with real controllers.
