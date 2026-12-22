---
status: approved
ticket: 038
base_sha: 857005d
lanes: host, big-endian, switch-host, switch-ps3-emulator
round: 1
---
# 038: SDL2 by symbol, audio

## Goal
Translated SDL2 programs play sound, from an audio callback or from `SDL_QueueAudio`. The lanes use a simulated sound
device, so x86-64 and RPCS3 give the same samples; on the PS3 the sound goes to a real audio port.

## Non-goals
- `SDL_LoadWAV_RW` and `SDL_FreeWAV` (with files, the next ticket), `SDL_AudioCVT`, `SDL_AudioStream`, `SDL_mixer`.
- Recording, `SDL_DequeueAudio`, `SDL_GetAudioDeviceSpec`, `SDL_GetDefaultAudioInfo`, `SDL_AudioInit`, `SDL_AudioQuit`.
- More than 2 channels. SDL's own resampler, sample for sample.
- A second host thread that feeds the port (backlog).

## New functions (22, added to `--sdl-list`; 109 in all)
- Devices: `SDL_GetNumAudioDrivers`, `SDL_GetAudioDriver`, `SDL_GetCurrentAudioDriver`, `SDL_GetNumAudioDevices`,
  `SDL_GetAudioDeviceName`.
- Open and close: `SDL_OpenAudio`, `SDL_OpenAudioDevice`, `SDL_CloseAudio`, `SDL_CloseAudioDevice`.
- State: `SDL_GetAudioStatus`, `SDL_GetAudioDeviceStatus`, `SDL_PauseAudio`, `SDL_PauseAudioDevice`, `SDL_LockAudio`,
  `SDL_LockAudioDevice`, `SDL_UnlockAudio`, `SDL_UnlockAudioDevice`.
- Queue: `SDL_QueueAudio`, `SDL_GetQueuedAudioSize`, `SDL_ClearQueuedAudio`.
- Mixing: `SDL_MixAudio`, `SDL_MixAudioFormat`.

## Decision for the log (D25)
**The audio callback runs on the program's own thread, at SDL calls, not on a second thread.** The runtime runs libnx
programs on one thread, and this keeps every lane's samples the same. SDL lets a callback run at any moment outside a
lock, so a correct program cannot tell, with these exceptions:
- a program that makes no serving call for more than about 75 ms hears its last 85 ms repeated on the PS3 until its next
  one (silence would need a second thread: backlog);
- one that waits for its callback without a serving call waits forever;
- one that guards data with a lock of its own, not SDL's, may hang if it makes a serving call while holding it.

## Rules (written in `docs/translator.md`, implemented exactly)
034 to 037's rules stay. The behaviour was read from devkitPro's `libSDL2.a` 2.28.5 (`SDL_audio.o`,
`SDL_switchaudio.o`, `SDL_mixer.o`, `SDL.o`).

**Errors.** Audio calls fail as SDL's do, with its return value, where a rule below says so (programs run without sound
after a failed open, and close twice). Unsupported requests stop with a message, as before. `SDL_GetError` stays empty.

**Subsystems.**
- `SDL_INIT_AUDIO` is accepted, with a real count. It implies `EVENTS`, in init and quit; it holds no extra `EVENTS`
  count. It starts after `VIDEO` and ends before it. Starting it makes one `SDL_AUDIODEVICEADDED` (`0x1100`, `which` 0,
  `iscapture` 0, at offsets 8 and 12, one byte) if that type is enabled. Ending it closes the open device.
- `SDL_INIT_HAPTIC` and `SDL_INIT_SENSOR` are accepted, with counts and nothing behind them: the Switch library's
  drivers are empty. So `SDL_INIT_EVERYTHING` works. `SENSOR` does not imply `EVENTS`, but while it runs it holds one
  extra count of it, as `VIDEO` does. Start order: events, timer, video, audio, joystick, controller, haptic, sensor.
  Quit order: sensor, controller, joystick, haptic, audio, video, timer, events.

**Devices.** One driver, `switch`. `SDL_GetAudioDriver` of any index but 0 is NULL. `SDL_GetCurrentAudioDriver` is NULL
unless `AUDIO` runs. `SDL_GetNumAudioDevices(0)` is 1, of any other argument 0, and -1 unless `AUDIO` runs.
`SDL_GetAudioDeviceName(0, 0)` is `System audio output device`; NULL for anything else, or unless `AUDIO` runs.

**Opening.** `SDL_OpenAudio(desired, obtained)` makes device 1, `SDL_OpenAudioDevice(name, iscapture, desired, obtained,
allowed)` device 2; only one device of either kind can be open.
- `SDL_OpenAudio` starts `AUDIO` (count 1) if it is not running. It returns 0, or -1 if a device is open.
- `SDL_OpenAudioDevice` returns 2; or 0 if `AUDIO` is not running, `iscapture` is not 0, `name` is neither NULL nor the
  device's name, or a device is open.
- `desired` is an `SDL_AudioSpec` of 32 little-endian bytes: freq 0, format 4, channels 6, silence 7, samples 8, size 12,
  callback 16, userdata 24. It is copied to `obtained` first; then 0 means a default: freq 22050, format `AUDIO_S16LSB`,
  2 channels, samples the power of two at or above `freq / 1000 * 46`.
- `desired` is read whole before anything is written: both pointers may be the same.
- `obtained` is written once `AUDIO` runs, `iscapture` is 0 and, for `SDL_OpenAudio`, device 1 is closed. The copy with its
  defaults, `silence` and `size` stays there when the open then fails on the name, an open device or the host (over 8
  channels: without the samples default, `silence` and `size`). A failed `SDL_OpenAudio` with `obtained` NULL leaves
  `desired` alone.
- Over 8 channels fails (0 or -1); 3 to 8 stop, and so do a freq outside 4,000 to 192,000, samples over 32,768, and a
  format that is not one of SDL's ten.
- The device itself is always `AUDIO_S16LSB`, at the program's freq and channels, with samples rounded up to a power of
  two. `obtained` shows the device's format only with `SDL_AUDIO_ALLOW_FORMAT_CHANGE` (2), and its samples only with
  `SDL_AUDIO_ALLOW_SAMPLES_CHANGE` (8). `SDL_OpenAudio` allows both when `obtained` is not NULL, none otherwise. What
  `obtained` says, or would say, is the callback's spec.
- `silence` is 0x80 for `AUDIO_U8`, `AUDIO_U16LSB` and `AUDIO_U16MSB`, else 0. `size` is bytes per sample * channels * samples.
  With `obtained` NULL, `SDL_OpenAudio` writes `silence` and `size` into `desired`; `SDL_OpenAudioDevice` writes nothing.
- If the host has no sound, the open fails like SDL's (0 or -1).
- A device starts paused. The buffer for the callback is one guest heap block of `size` bytes, freed at the close.
  A full guest heap stops the program.

**Making sound.** At each *service point* the runtime asks the host how many frames it wants, at 48,000 Hz stereo, and
writes exactly those. The service points: `SDL_RenderPresent` (at its end), each pump, `SDL_Delay`, `SDL_GetTicks`,
`SDL_GetTicks64`, `SDL_GetPerformanceCounter`, `SDL_GetQueuedAudioSize`, `SDL_GetAudioStatus`,
`SDL_GetAudioDeviceStatus`, and an unlock that brings the count to 0. Nothing happens at one if no device is open, the
device is locked, or a callback is running. With no device open every one of these calls is exactly what it was.
- Frames come from blocks of the callback's `samples`. When the last block is used up, the next one is made:
  - paused: `silence` bytes;
  - a queue device: bytes from the queue, then `silence` bytes;
  - otherwise the buffer is filled with `silence` bytes and the callback is called: x0 `userdata`, x1 the buffer, w2 `size`. It is
    a nested run like `qsort`'s comparator (x30 `RT_RET_NESTED`, the caller's sp); every guest register is restored after.
- Each sample becomes a 16-bit one, `s`, as SDL's converters do: S16, itself; U8 and S8, `v * 32767 / 128` (toward 0) with v
  centred on 0; U16, `(v - 32768) * 32767 / 32768`, toward 0; F32, limited to -1..1, then `x * 32767.0f` as one float
  product, cut toward 0, NaN 0; S32, `(float)(v >> 8) * (1.0f / 8388607.0f)`, then as F32. Mono goes to both sides.
- Rate conversion is linear interpolation in integers: `a` starts as silence and `b` as the first frame. Each output is
  `a + (b - a) * r / 48000` (64-bit product, toward 0), with r starting at 0; then r grows by freq, and while r is at
  least 48000 it drops by 48000, `a` takes `b`, and `b` the next frame.
- `SDL_Delay(ms)` with a device open: pieces of at most 10 ms, each `rt_sdl_host_delay(piece)` and then a service (which
  does nothing while locked or in a callback); `ms` 0 is one piece of 0.
- **Deviations:** the Switch keeps one block ahead of the callback, this runtime as many frames as the host wants (about
  75 ms). SDL gives the callback a buffer with an old block in it. SDL's converters give -32768 or -32767 for a sample of
  exactly -1.0, depending on its place in the buffer; here it is always -32767. Rate conversion differs in quality.

**State.** Calls with an id that is not the open device's do nothing: status 0 (`SDL_AUDIO_STOPPED`), queued size 0,
`SDL_QueueAudio` -1. `SDL_CloseAudio`, `SDL_PauseAudio`, `SDL_LockAudio`, `SDL_UnlockAudio` and `SDL_GetAudioStatus` are for device 1.
- Status: 2 paused, 1 playing. Pause: any value but 0 pauses.
- Lock adds 1 to a count, unlock takes 1 off, not below 0. While it is over 0 no callback runs and the queue does not
  drain. Inside a callback both do nothing.
- Close, and ending `AUDIO`: the device takes no new block. In a loop: ask the host how many frames it wants; write exactly
  that many, from the frames of the last block still unused (through the converter, until it needs an input frame that does
  not exist), then zeros; `rt_sdl_host_delay(10)`. The loop ends 80 ms (8 pieces) after the first ask that wrote a zero, so
  the host is still fed silence while it plays what it holds. Then the host's device closes. The lock count is ignored
  here. This replaces the real library's own wait of two blocks.
- Inside a callback, a close of the open device, `SDL_Quit`, and an `SDL_QuitSubSystem` that ends `AUDIO` stop: SDL waits
  forever there.
- `SDL_QueueAudio(dev, data, len)`: -1 if the device has a callback; else 0 for a `len` of 0, without reading
  `data`; else copies `len` bytes and returns 0. `SDL_GetQueuedAudioSize` is the bytes not yet taken into a block, 0 for a callback device.
  `SDL_ClearQueuedAudio` empties the queue. The queue is host memory; if there is none left, the program stops.

**Mixing.** `SDL_MixAudioFormat(dst, src, format, len, volume)`: volume 0 does nothing. For each whole sample of `len`:
- U8: `s = (uint8_t)((src - 128) * volume / 128 + 128)`, `dst` = `dst + s - 128` limited to 0..255.
- S8, S16, S32: `src * volume / 128` cut to the sample's type (S32 in 64 bits, not cut), plus `dst`, limited to the type.
- U16: as S16 after taking 32768 off both, and back.
- F32: `(double)dst + (double)((src * (float)volume) * 0.0078125f)`, limited to plus and minus `FLT_MAX`, as a float. A
  result that is not a number is stored as `0x7fc00000`: its sign would differ between the lanes.
- `volume` is a signed 32-bit number, not limited. Division is toward 0; products wrap at 32 bits. Both byte orders of each format; any other format stops.
- `SDL_MixAudio` uses the format of device 1's callback spec, and does nothing if device 1 is not open.

**Host hooks** (`guest.h`), one define, `RT_SDL_HOST_AUDIO`:
- `int rt_sdl_host_audio_open(void)`: 1, or 0 when there is no sound.
- `uint32_t rt_sdl_host_audio_wanted(void)`: how many frames to write now. The runtime writes them all before it asks again.
- `void rt_sdl_host_audio_write(const int16_t *lr, uint32_t frames)`: left, right, in the host's byte order; at most 256 frames a call.
- `void rt_sdl_host_audio_close(void)`.
- Default, for the lanes: a simulated device that throws the samples away. It reads `rt_sdl_host_ns`, plays 48,000 frames
  a second (`ns * 3 / 62500`) from what it holds, never below 0, and wants whole blocks of 256 until it holds 3,584.
  It reads the clock once in `open` and once in each `wanted`, never in `write` or `close`.

**On the PS3 (`apps/sdlrender`).** `source/audioport.c` opens one 2-channel port of 16 blocks, as `engine/ps3/extra/audio.c`
does (`audioInit`, `audioPortOpen`, `audioGetPortConfig`, `audioPortStart`, each failure undone, one TTY line, 0 returned).
- Wanted: `audio_ring_due` (`engine/src/mixer.c`, lead 14) for the port's read index, times 256.
- If more than 74 ms of the time base passed since the last ask, the ring starts again just after the read index
  (`audio_ring_init`, then `next` = read + 1): the index alone is only known modulo 16. These are counted, and one TTY line
  gives the count at close. The arithmetic is in `audioblocks.h`.
- The first successful open registers an `atexit` that stops and closes the port if it is still open, without a drain.
- `audioport.c` is empty under `SDLRENDER_TEST_FRAMES`; `guest.c` defines `RT_SDL_HOST_AUDIO` in both builds; `main.c`
  includes `audio.h` in the test build, with `tests/switch-host/xlat_sdlaudio` on the include path. `xlat_sdlaudio/main.c`
  uses `xlat_sdlinput/input.h`'s pads and quit script, as every PS3 test build does.
- `source/audioblocks.h`, with no PS3 calls, keeps the due blocks and a cursor, and stores each sample as a float, `v / 32768`.
- `rt_sdl_host_delay` calls `sysUtilCheckCallback` after each 100 ms it has slept in total, across calls: pieces of 10 ms must not lose 037's
  answer to "Quit game".
- Links `-laudio`. `engine/` does not change. The test build uses the simulated device below.

## Acceptance criteria (testable)
- [ ] The 22 functions are on `--sdl-list`, documented by name in `docs/translator.md`, and follow the rules above.
- [ ] A new Switch program written for this project, `tests/switch/sdlaudio`, calls all 22, with tones of its own made in
      integers. It starts with `SDL_INIT_EVERYTHING`, runs a callback device (44,100 Hz, mono, `AUDIO_S16SYS`, 1,024),
      then a queue device (48,000 Hz, stereo, `AUDIO_F32SYS`), then `SDL_OpenAudio` (`AUDIO_U8`, 22,050 Hz); it pauses, locks,
      mixes, asks the status and the queued size, prints them, prints how often its callback ran, and draws a level
      meter for 120 frames. Checked with `_Static_assert`: the offsets of `SDL_AudioSpec`.
- [ ] `tests/switch-host/xlat_sdlaudio/audio.h` is a simulated device with the default's timing that keeps an FNV-1a 64 hash of
      the samples (little-endian bytes) and their count. Both lanes' hosts print `audio <n> frames <f> loud <k> hash <16 digits>` at each
      close: k is the frames in which either side's magnitude is over 1,000, and is over 0 on every line.
- [ ] `xlat_sdlaudio` and `sdlaudio_frames` print the same lines and frame hashes (034's checkpoints, `frames 120`). The two
      expected files are byte-identical, with 3 `audio` lines whose hashes differ.
- [ ] `apps/sdlrender` builds it with `SDLRENDER_PROGRAM=sdlaudio` (`APPID` `HSDL00038`); the normal build links the real port.
- [ ] Host unit test `tests/host/sdl_audio_test.c` checks values worked out by hand from the rules:
  - counts, order, `EVERYTHING`, the added event and its disabled type, a device closed by its subsystem;
  - each open failure and default; `obtained` byte by byte for each allowed flag; `desired` after `SDL_OpenAudio(d, NULL)`;
  - the callback's arguments, sp, every register restored, how often it runs for the frames wanted, silence in the buffer;
  - every service point serves; none does while locked, inside a callback or with no device; the virtual clock unchanged with no device;
  - all ten formats at their ends and centre, mono and stereo; NaN and infinity; rates 48,000, 44,100, 22,050 and 96,000 against a table;
  - pause in mid-block, the lock count, the queue's size, a short queue, a clear; a close: every ask answered in full, the frames left, then at
    least 3,000 zeros; `SDL_Delay(0)` in a loop reaching a second callback on the default device;
  - the simulated device: wants, a long gap; delay in pieces: `rt_sdl_host_delay` gets the same total, and the virtual
    clock moves on by that plus 1 us a service;
  - each mixing format (values by hand, never from SDL run under QEMU, whose vector results were wrong), infinities, volumes 0, 1, 64, 128, 255 and -1, limits at both ends, a part sample left alone;
  - each stop in a child process.
- [ ] `tests/host/sdl_audioblocks_test.c` checks `audioblocks.h` with `audio_ring` and a simulated read index: order over the
      ring's end, writes split anywhere, floats at both ends, a reader that overtook, a restart after a long gap.
- [ ] Both unit tests also pass in the big-endian lane (they include the host sources), with the same expected files.
- [ ] Every existing expected output is unchanged, the four SDL programs' hashes included, except the lines of
      `sdl_input_test` about `AUDIO`, `HAPTIC` or `SENSOR`, which now work. The report lists each.

## Plan review triage
Round 1 (`00-plan-review.md`, PLAN_CHANGES: 3 majors, 9 minors, 7 nits). All accepted:
- 1 to 3: the close feeds zeros while the host drains; D25 states its real costs, and the port restarts its ring after a
  stall; `SDL_Delay(0)` serves.
- 4 to 12: exact converter rules, the queue's check order, `obtained` after a failure, clock reads, `loud`, one definition
  of the hooks a build, the port closed at exit, a narrower `checks.sh` exclusion, one NaN.
- 13 to 19: wording, offsets, deviations and stops named.

## Files in scope
- `translator/recomp.py` (the list only), `translator/runtime/sdl.c`, `translator/runtime/guest.h`.
- `tests/switch/sdlaudio/`, `tests/switch-host/xlat_sdlaudio/`, `tests/switch-ps3-emulator/sdlaudio_frames/`,
  `tests/host/` and `tests/big-endian/` `sdl_audio_test.c` and `sdl_audioblocks_test.c`, each with its `.expected`.
- `tests/host/sdl_input_test.*`, `tests/big-endian/sdl_input_test.*`: only the cases above.
- `apps/sdlrender/`, `docs/translator.md`, `docs/sdlrender.md`.
- At close, the main session: `.pipeline/backlog.md`, the summary, `docs/plan.md`.

## Steps
1. Subsystems, devices, open, close and state, with the unit test growing alongside.
2. Blocks, conversion, service points, the queue, mixing.
3. The program and its two lane tests; the app's fifth program and its port.
4. Docs, then `checks.sh` once.

## Edge cases
- Byte order: guest samples are read as the format says, whatever the host; `lr` and the port's floats are the host's own.
- A callback may call SDL: `SDL_PauseAudioDevice`, `SDL_LockAudioDevice`, `SDL_GetTicks`, `SDL_MixAudioFormat`, `SDL_PushEvent`. No nested service.
- A wrapper that serves reads its arguments before, and sets its result after, the service. `SDL_RenderPresent` returns nothing.
- The callback's block is allocated once an open, so opening and closing forever uses bounded memory.

## Lanes and checks
`checks.sh` runs once in the lanes container and must end with "ALL CHECKS PASSED": files; unchanged outputs and
`regenerate.sh`; the program's library calls; the host, switch-host and big-endian lanes; RPCS3 headless for all five
SDL programs; the normal package build; personal-data and scope scans.

## Checks for the owner
Optional: install `sdlaudio.pkg` in RPCS3 with the firmware (or on a PS3) and listen: three tones in turn, without
crackle. Headless RPCS3 has no audio port, so the real port is only compiled, linked and tested with a simulated reader.
