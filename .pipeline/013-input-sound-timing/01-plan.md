---
status: approved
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
   to -1000 to 1000 in integers only: 104 to 152 is 0 (dead zone), `raw >= 153` gives `(raw - 152) * 1000 / 103` and
   `raw <= 103` gives `-((104 - raw) * 1000 / 104)` (C integer division), so 0 is -1000 and 255 is 1000;
   `input_update` stores it for each axis (y down is positive, as the pad).
   `input_from_pad(uint8_t d1, uint8_t d2)` maps PSL1GHT's two digital button bytes (`button[2]`: SELECT bit 0, L3,
   R3, START, UP, RIGHT, DOWN, LEFT bit 7; `button[3]`: L2 bit 0, R2, L1, R1, TRIANGLE, CIRCLE, CROSS, SQUARE bit 7)
   to the `INPUT_*` bits, with a host test of every bit.
   **Pending presses:** `struct input_player` also has `pending_pressed` and `pending_released`, ORed with each
   update's edges; `input_take(p, &pressed, &released)` returns them and clears them. The logic step that runs first
   after a frame takes them, so a press read on a frame that runs no step reaches the next step (host-tested).
2. **Fixed step (portable).** `engine/src/fixedstep.c` and `engine/include/engine/fixedstep.h`:
   `fixedstep_init(&f, hz, max_steps)` (returns -1 unless `hz` is 1 to 1000 and `max_steps` 1 to 100),
   `int fixedstep_advance(&f, uint64_t now_us)` returns how many logic steps to
   run now. Time is kept as an exact remainder (`acc += dt_us * hz`, one step costs 1,000,000), so 60 Hz never
   drifts: 10 simulated seconds give exactly 600 steps at any frame rate. The first call only records the time and
   returns 0. A clock that goes backwards counts as no time. More than `max_steps` due at once runs `max_steps` and
   drops the rest of the backlog (whole steps; the fraction is kept), counting the dropped steps in `f.dropped`.
   `fixedstep_alpha(&f)` gives the fraction to the next step in thousandths (0 to 999), for drawing between steps.
3. **Mixer and sound (portable).** `engine/src/mixer.c` and `engine/include/engine/mixer.h`: 8 voices, each a
   pointer to mono 16-bit samples (native byte order, made in memory, never read from a file), a length and a gain
   (0 to 256, 256 = 1.0) with a pan (-256 left to 256 right): in `int32_t`, `l = gain * (256 - pan) / 512` and
   `r = gain * (256 + pan) / 512` per voice, each sample contributes `s * l` and `s * r`, the sums are clamped to
   `[-32768 * 256, 32767 * 256]`, and each output is `(float)sum / (32768.0f * 256.0f)`, converted once (exact on
   every compiler; built with `-std=c11`, never `gnu11`, so no fused multiply-add). `mixer_play` returns the voice
   number, or -1 when all 8 are busy (no stealing). `mixer_render(&m, float *out, frames)` writes interleaved stereo
   floats and frees a voice the moment its last sample is mixed; `m.finished` counts finished voices.
   **Audio ring (portable, in `mixer.c`):** `struct audio_ring { unsigned blocks, lead, next, underruns; }`,
   `audio_ring_init(&r, blocks, lead)` (blocks a power of two 2 to 32, lead 1 to blocks - 2) and
   `unsigned audio_ring_due(&r, unsigned read, unsigned out[32])`. `read` is the block being read now; the ring
   writes blocks `read + 1` up to `read + lead` (modulo `blocks`), never block `read`; `next` is the next block to
   write. When `next` is not among `read + 1 ... read + lead`, it was overtaken: `next` restarts at `read + 1` and
   `underruns` counts one. It returns how many block numbers it put in `out`, in order. Host-tested, including the
   wrap and the underrun. `synth_blip(int16_t *out, n, rate, f0_hz, f1_hz)` writes a square wave whose
   frequency slides from f0 to f1 with a linear fade-out, using an integer phase accumulator only, so its output is
   the same bytes on every compiler and host. The app makes two blips at start: 0.15 s, 880 to 440 Hz (X) and
   0.25 s, 220 to 110 Hz (O), at 48,000 Hz.
4. **PS3 pads.** `engine/ps3/extra/pad.c` and `pad.h` (a folder only apps that ask for it compile; the other apps
   compile `engine/ps3` alone and are not changed): `pad_init()` (`ioPadInit(7)`), `pad_read(struct input_player p[4])`
   (`ioPadGetInfo`, then `ioPadGetData` for each connected pad 0 to 3; a pad whose data read fails, or whose data has
   length 0, keeps its last state, since PSL1GHT returns length 0 when nothing changed; the plan review measured the
   first read after connecting as length 8, later ones as length 0). A pad that is not connected has its stored state
   cleared. Buttons go through `input_from_pad(button[2], button[3])`; sticks are read from the named fields
   `ANA_L_H`, `ANA_L_V`, `ANA_R_H`, `ANA_R_V`. `pad_end()`.
5. **PS3 audio.** `engine/ps3/extra/audio.c` and `audio.h` (needs `-laudio`, which only `apps/input` links):
   `audio_open(struct mixer *m)` calls `audioInit`, opens a 2-channel port with 16 blocks of 256 frames
   (`AUDIO_PORT_2CH`, `AUDIO_BLOCK_16`, `AUDIO_PORT_INITLEVEL`, level 1.0), zeroes the whole port buffer, sets up an
   `audio_ring` with lead 14 and starts the port. `audio_pump()`, called once per frame, reads the 64-bit read index
   at `config.readIndex` and renders each block `audio_ring_due` returns into the port buffer at
   `config.audioDataStart`. At 48,000 Hz a block is 5.3 ms, so 14 blocks cover 75 ms, enough for frames up to about
   70 ms (RPCS3 on the owner's Mac ran at 25 to 29 ms in 016). `audio_close()`
   stops and closes the port and calls `audioQuit`. Returns are checked; failure prints `input: error audio <call>
   <code>` (code in 8 hex digits) and the app continues without sound. **RPCS3 without firmware cannot open audio:**
   the plan review measured `audioInit` failing with `80010002` in the emulator lane, so the port is only checked by
   the owner in RPCS3 with firmware (owner's check 3); `docs/input.md` and `docs/rpcs3.md` (Limits) say so.
6. **The app** `apps/input` ("Input and Sound", `HBKR00013`, content ID
   `UP0001-HBKR00013_00-0000000000000000`):
   - **Screen:** four panels (the 4-viewport layout of `engine/src/viewport.c`, 1280x720, 4-pixel grey dividers,
     used only for positions), drawn with 012's sprite and text code (`engine/sprite.c`, copies of the sprite shaders,
     the 8x8 font). Each panel shows `P<n>` and `CONNECTED` or `NO PAD`, the names of the held buttons, the left
     and right stick values (`L -1000 0`, `R 0 1000`), and a 16x16 square that the D-pad and the left stick move at
     4 pixels per logic step (stick: speed scaled by the value), kept inside the panel. The top line shows
     `TICKS <n>` (logic steps since start) and `FRAME 16.7 MS`.
   - **Logic:** a 60 Hz fixed step (`fixedstep`, at most 5 steps per frame) runs the squares; input is read once per
     frame; its edges wait in the pending masks until a logic step takes them (decision 1).
   - **Sound:** X plays the high blip and O the low one, panned by player (P1 -192, P2 -64, P3 64, P4 192), gain 160.
   - **Exit:** SELECT and START held together on any pad (START alone is shown like any button).
   - **TTY:** `input: start`, `input: audio port open` (or the error line), `input: pads <n>` whenever the number of connected pads
     changes, `input: frame <n>` every 60 frames, `input: ticks <t> frames <f> dropped <d>` every 600 frames and
     `input: sound <player> <x|o>` per sound and `input: audio underruns <n>` every 600 frames when the port is
     open (normal build only), `input: done after <n> frames`.
   - **Test build** (`INPUT_TEST_FRAMES=<n>`): stops after n frames; prints no pad, tick or timing lines; never opens
     the audio port. Instead it renders into a 16-block buffer in RAM through `audio_ring_due` with a simulated read
     index that advances by 3 blocks each frame (16 ms of 48 kHz audio), so the mixer and the ring run on the Cell
     as they would with a port. It prints `input: audio simulated`; at frame 30 it plays the high blip by itself and
     prints `input: sound played`; the last line is `input: done after <n> frames, sound finished` when the mixer's
     `finished` count is 1 by then, otherwise `input: done after <n> frames, sound not finished`. The counter shows `FRAME --.- MS` and `TICKS --`.
7. **Emulator test** `tests/ps3-emulator/input_frames`: the test build with 300 frames. Expected TTY:
   `input: start`, `input: audio simulated`, `input: sound played`, `input: frame 60` to `input: frame 300` every 60,
   `input: done after 300 frames, sound finished` (the blip is 7,200 frames, about 29 blocks, 10 simulated frames).
8. **Docs** `docs/input.md` (Build, What it shows, Controls, Sound, Timing, Checklist); a Limits line in
   `docs/rpcs3.md` (no audio port without firmware); the PSL1GHT row of `docs/third-party.md` names 013 (audio and
   pad libraries). No other third-party file.
9. **Clock.** The app takes `now_us` from the timebase without overflow or rounding drift:
   `(ticks / freq) * 1000000 + (ticks % freq) * 1000000 / freq`, with `freq` from `sysGetTimebaseFrequency()`
   (80 MHz in RPCS3, 79.8 MHz on a PS3).

## Acceptance criteria (testable)
- [ ] `input_test`, `fixedstep_test` and `mixer_test` pass in the host lane: `host lane: 25 passed, 0 failed`.
- [ ] `mixer_test` also passes in the big-endian lane as `tests/big-endian/mixer_bytes.c` (the blip's bytes and a
      mix checksum equal fixed values on both byte orders): `big-endian lane: 21 passed, 0 failed`.
- [ ] `input_frames` passes in the ps3-emulator lane: `ps3-emulator lane: 7 passed, 0 failed`.
- [ ] `apps/input` builds (`make`, `make pkg`) with `-Wall -Wextra -Werror`; the normal build runs in RPCS3
      headless until `rpcs3: timeout` and prints `input: start`, `input: frame 60` and the measured
      `input: error audio audioInit 80010002`, and no other error line.
- [ ] `.pipeline/013-input-sound-timing/checks.sh` ends `ALL CHECKS PASSED`.
- [ ] The owner's checks below are filled in.

## Files in scope
- `engine/src/input.c`, `engine/include/engine/input.h` - button edges and sticks
- `engine/src/fixedstep.c`, `engine/include/engine/fixedstep.h` - fixed-step accounting
- `engine/src/mixer.c`, `engine/include/engine/mixer.h` - voices, mixing, `synth_blip`
- `engine/ps3/extra/pad.c`, `engine/ps3/extra/pad.h`, `engine/ps3/extra/audio.c`, `engine/ps3/extra/audio.h` - PS3 back ends,
  compiled only by `apps/input`
- `apps/input/` - `Makefile`, `source/*.c`, `source/*.h`, `shaders/*.vcg`, `shaders/*.fcg`
- `tests/host/input_test.c`, `tests/host/fixedstep_test.c`, `tests/host/mixer_test.c`
- `tests/big-endian/mixer_bytes.c`
- `tests/ps3-emulator/input_frames/Makefile`, `tests/ps3-emulator/input_frames.expected`
- `docs/input.md`, `docs/rpcs3.md`, `docs/third-party.md`

## Steps
1. `input`, `fixedstep` and `mixer` with their host tests; `mixer_bytes` for the big-endian lane.
2. `engine/ps3/extra/pad.c` and `engine/ps3/extra/audio.c`.
3. `apps/input` with its test build; `tests/ps3-emulator/input_frames`.
4. `docs/input.md`, the third-party row; `checks.sh` passes.

## Edge cases
- **Input:** both a press and a release in one frame are not seen (one sample per frame); a pad index above 3 is
  ignored; sticks at 0, 103, 104, 128, 152, 153 and 255 (the dead-zone edges and ends) are tested.
- **Fixed step:** `hz` outside 1 to 1000 or `max_steps` outside 1 to 100 is refused (`fixedstep_init` returns -1);
  a single gap longer than 10 s counts as 10 s, so `acc` stays below `10^7 * hz + 10^6` and cannot overflow.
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
3. Sound (RPCS3 with the firmware installed, where the port opens: the TTY prints `input: audio port open`): X plays a short high falling blip, O a lower longer one, from the left side for P1; pressing X quickly
   many times gives overlapping blips without crackles or gaps; the TTY's `input: audio underruns <n>` stays 0.
4. Timing: after a minute, the TTY's `input: ticks <t> frames <f>` lines show about 60 ticks per second of running
   time whatever the frame rate, and `dropped 0`.
5. SELECT and START together exit to the game list; the TTY ends `input: done after <n> frames`.
6. Four pads (the owner's controllers, or RPCS3 pad handlers if the owner sets them up): each panel shows
   `CONNECTED` and reacts only to its own pad; the TTY prints `input: pads <n>` as pads come and go.
7. Real PS3 (when HEN is available): checks 1 to 6 with real controllers.

## Plan review triage
The adversary's review (`00-plan-review.md`, verdict PLAN_CHANGES) was accepted in full:
- **Blocker, no audio in the lane:** the test build simulates the read index (decision 6, option b of the review);
  the normal-run check expects the measured `audioInit` error; the port is the owner's check 3; documented.
- **Blocker, `-laudio` in the other apps:** the PS3 back ends move to `engine/ps3/extra/`, compiled only by
  `apps/input`.
- **Major, lead and underrun:** 16 blocks, lead 14, a portable `audio_ring` with an exact rule and host tests.
- **Major, lost presses:** pending masks taken by the next logic step, host-tested.
- **Major, checks greps:** they start at the definition, strip comments and match whole words.
- **Minor:** exact stick, pan and mixing formulas, `-std=c11`; `input_from_pad` with a host test, sticks from the
  named fields, state cleared on disconnect; the clock conversion and the `hz` range.
- **At code triage:** the folder `engine/ps3/io/` would hide PSL1GHT's `<io/pad.h>` from every app (found by the
  implementer); renamed `engine/ps3/extra/` by the main session, replacing the implementer's `#include_next`
  workaround.
