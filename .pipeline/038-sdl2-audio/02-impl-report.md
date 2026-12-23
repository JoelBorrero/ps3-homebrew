---
status: awaiting-owner
round: 1
---
# Implementation report

## Done (map to acceptance criteria)
- [x] The 22 functions are on `--sdl-list` (109 names) and in `docs/translator.md`, "SDL2 audio (038)", with the rules, D25's
      costs and every deviation. Text made untrue in 034's and 037's sections is corrected (what `SDL_Init` accepts,
      `SDL_QuitSubSystem`, the hooks' table), and so are the header comments of `sdl.c`, `main.c`, `guest.c` and the app's
      `Makefile`.
- [x] `tests/switch/sdlaudio` calls all 22, as the plan describes, for 120 frames; the offsets of `SDL_AudioSpec` are
      `_Static_assert`s.
- [x] `tests/switch-host/xlat_sdlaudio/audio.h` hashes the samples and prints the `audio` lines.
- [x] `xlat_sdlaudio.expected` and `sdlaudio_frames.expected` are byte-identical. Frame hashes:

      | Frame | Hash |
      |---|---|
      | 1 | `e50005c4f436d0e5` |
      | 2 | `8c66593b0e52f455` |
      | 30 | `2a23c06e4ae5c695` |
      | 60 | `71c6d66015d49da5` |
      | 120 | `5de65e0d41190e25` |

      Audio lines:

      ```
      audio 1 frames 40448 loud 25091 hash 90681d145c435cdd
      audio 2 frames 40448 loud 31769 hash 5f08cde4352011d5
      audio 3 frames 40448 loud 13071 hash 39ed5ae480990161
      ```
- [x] `apps/sdlrender` builds it with `SDLRENDER_PROGRAM=sdlaudio` (`HSDL00038`), with `source/audioport.c` and
      `source/audioblocks.h`; `rt_sdl_host_delay` counts its 100 ms across calls. `engine/` is unchanged.
- [x] `tests/host/sdl_audio_test.c` (119 checks) and `tests/host/sdl_audioblocks_test.c` (14), both also in the big-endian
      lane with the same expected files. Values worked out by hand; three slips in my own arithmetic and one wrong test
      set-up were found by the first run and corrected from the rules, not from the output.
- [x] Every existing expected output is unchanged but one line of `sdl_input_test`:
  - `an init of AUDIO, HAPTIC or SENSOR stops` is gone; in its place `an init of AUDIO, HAPTIC and SENSOR runs them, and
    EVENTS`;
  - new: `AUDIO on the default device: 48 frames a ms, 3584 held`, the only check of the runtime's own default device
    (see the deviations).
  - Its three lines about quitting `HAPTIC`, `SENSOR`, `AUDIO` and `SDL_INIT_EVERYTHING` still hold and did not change.

## Deviations from plan (and why)
- The simulated device's timing is one small struct and two inline functions in `guest.h` (`rt_sdl_sim_audio`), used by
  `sdl.c`'s default, by `audio.h` and by the unit test, so that "the default's timing" exists once.
- `sdl_audio_test.c` defines the hooks itself, to see the samples, so it cannot also use the default ones. It checks the
  timing through `rt_sdl_sim_audio`, `SDL_Delay(0)` included; `sdl_input_test.c` checks the real default device.
- The PS3 port's count, "gaps", also counts a reader that `audio_ring_due` finds past the last block written within 74 ms,
  since that is a gap too. The first ask after an open places the ring just after the reader and is not counted.
- The plan does not say whether an unsupported spec stops when the open would also fail on the name or an open device. It
  stops first; 9 or more channels fail before that. Written in `docs/translator.md`.
- `tone_next` in the test program is `noinline`: inlined, GCC finishes it with `SSHR` (vector) and `SCVTF` (scalar, from a
  vector register), which the translator does not support.
- `checks.sh` was not changed.

## Lanes run
In the lanes container, by one run of `PRIVATE_WORDS=<word list> bash .pipeline/038-sdl2-audio/checks.sh`, which ended with
`ALL CHECKS PASSED`:
- host: `bash tools/host-lane.sh` - 46 passed, 0 failed
- big-endian: `bash tools/big-endian-lane.sh` - 33 passed, 0 failed
- switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh` - 8 passed, 0 failed
- switch-ps3-emulator: `PS3_TESTS_DIR=tests/switch-ps3-emulator PS3_TIMEOUT=180 bash tools/ps3-emulator-lane.sh` with the
  five SDL programs - 5 passed, 0 failed
- The same run built the `sdlaudio` package and passed the scope and personal-data scans.
- After that run only three long lines of `tests/host/sdl_audio_test.c` were wrapped (that test passed again in the host and
  big-endian lanes), and this report was written.

Also, by hand: `sdl_audio_test.c` with GCC's address and undefined behaviour sanitizers (leaks not looked at) reported
nothing. The program's samples have no jump except where a device starts, stops, pauses or changes volume, and frame 120
looks as described.

## Known gaps / doubts
- The real port has never run: headless RPCS3 has no audio port. It is compiled, linked, and its arithmetic tested.
- A close ends only after the host wanted a frame past the sound's end. If a port's read index stopped for good, the close
  would never return. The plan's rule has no limit; I added none.
- Each close takes at least 80 ms, during which no frame is shown, and the last input frame is not heard (the converter
  has no next one to go to). Both follow from the rule and are in the docs.
- A program that waits with `SDL_Delay(0)` keeps the PS3's processor busy and gets no sysutil callback from the delay, as
  before.
- Not measured: the mixing and conversion time on a PS3.

## Owner's checklist and results
1. Optional: install `sdlaudio.pkg` in RPCS3 with the firmware (or on a PS3) and listen: three tones in turn, without
   crackle. The TTY then also says `sdlrender: audio closed after <n> gaps` three times; `<n>` should be 0.
   Result:
   Log or screenshot:
