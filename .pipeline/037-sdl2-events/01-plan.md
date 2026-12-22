---
status: draft
ticket: 037
base_sha: 6ca3ca4
lanes: host, big-endian, switch-host, switch-ps3-emulator
round: 1
---
# 037: SDL2 by symbol, events, controllers and timers

## Goal
Translated SDL2 programs read controllers, poll events, tell the time and wait, as they would on a Switch. The lanes
use a scripted pad and clock, so x86-64 and RPCS3 give the same events and frames; on the PS3 the pads and time are real.

## Non-goals
- `SDL_INIT_AUDIO`, `_HAPTIC` and `_SENSOR` (still stop), rumble, `SDL_AddTimer`, hats beyond a count of 0, mappings and
  GUIDs, event filters and watches, `SDL_PeepEvents`.
- Touch, keyboard, mouse, text input and window events: none is ever produced. Hot-plug events: SDL's Switch driver
  makes none either.
- Locking SDL calls from two threads (backlog, "From 036").

## New functions (37, added to `--sdl-list`; 87 in all)
- Subsystems: `SDL_InitSubSystem`, `SDL_QuitSubSystem`, `SDL_WasInit`.
- Time: `SDL_GetTicks`, `SDL_GetTicks64`, `SDL_GetPerformanceCounter`, `SDL_GetPerformanceFrequency`, `SDL_Delay`.
- Events: `SDL_PumpEvents`, `SDL_PollEvent`, `SDL_WaitEvent`, `SDL_WaitEventTimeout`, `SDL_PushEvent`,
  `SDL_FlushEvent`, `SDL_EventState`.
- Joysticks: `SDL_NumJoysticks`, `SDL_JoystickOpen`, `SDL_JoystickClose`, `SDL_JoystickUpdate`,
  `SDL_JoystickGetAttached`, `SDL_JoystickInstanceID`, `SDL_JoystickName`, `SDL_JoystickGetAxis`,
  `SDL_JoystickGetButton`, `SDL_JoystickNumAxes`, `SDL_JoystickNumButtons`, `SDL_JoystickNumHats`,
  `SDL_JoystickEventState`.
- Controllers: `SDL_IsGameController`, `SDL_GameControllerOpen`, `SDL_GameControllerClose`,
  `SDL_GameControllerGetAttached`, `SDL_GameControllerName`, `SDL_GameControllerGetJoystick`,
  `SDL_GameControllerGetAxis`, `SDL_GameControllerGetButton`, `SDL_GameControllerFromInstanceID`.

## Rules (written in `docs/translator.md`, implemented exactly)
034 to 036's rules stay: masked arguments; a stop with a message for anything unsupported or invalid, a NULL or closed
handle included unless a rule says otherwise. The behaviour below was read from devkitPro's `libSDL2.a` (2.28.5).

**Subsystems.** Accepted flags: `TIMER`, `VIDEO`, `JOYSTICK`, `GAMECONTROLLER`, `EVENTS`, and `NOPARACHUTE` (ignored).
- `GAMECONTROLLER` implies `JOYSTICK`; `VIDEO` and `JOYSTICK` imply `EVENTS`; the same for quitting.
- Each has a count: `SDL_Init` and `SDL_InitSubSystem` (the same function) add 1, `SDL_QuitSubSystem` takes 1 off unless
  it is 0. A subsystem starts at 0 to 1 and ends at 1 to 0. `SDL_Quit` ends all, whatever the counts.
- Ending `VIDEO` does what `SDL_Quit` did in 034. Ending `JOYSTICK` closes every joystick, `GAMECONTROLLER` every
  controller, whatever their counts. Ending `EVENTS` empties the queue and forgets `SDL_EventState`'s changes.
- `SDL_WasInit(flags)`: the running ones among `flags`; 0 asks for all.
- Starting `GAMECONTROLLER` queues 8 `SDL_CONTROLLERDEVICEADDED` events, `which` 0 to 7. No `SDL_JOYDEVICEADDED` is made.
- Event calls need `EVENTS`, joystick calls `JOYSTICK`, controller calls `GAMECONTROLLER`; otherwise they stop.

**Time.** The clock is a host hook in nanoseconds.
- `SDL_GetTicks64` is whole milliseconds since the first init or the first time call, whichever came first; `SDL_Quit`
  makes the next one start again. `SDL_GetTicks` is its low 32 bits.
- `SDL_GetPerformanceCounter` is the clock at 19,200,000 Hz (`ns * 12 / 625`, without overflow), and
  `SDL_GetPerformanceFrequency` 19200000, as on a Switch.
- `SDL_Delay(ms)` calls a second hook.

**Events.** An `SDL_Event` is 56 little-endian guest bytes; fields at the header's offsets, every other byte 0.
- The queue holds 65,535 events. Each gets `timestamp` = `SDL_GetTicks` when it is queued. When it is full, a new event
  is dropped, and `SDL_PushEvent` returns -1.
- `SDL_PumpEvents`: with `VIDEO` running, one `SDL_QUIT` if `rt_nx_host_running` gives 0, at every pump. Then it updates
  the joysticks, if at least one of the event types `0x600` to `0x607` is enabled.
- `SDL_PollEvent(event)`: SDL's sentinel. If no sentinel is queued, it pumps and queues one (type `0x7F00`) at the end.
  Then it takes the first event into `*event`. If that is the sentinel it returns 0 (`*event` holds the sentinel, as in
  SDL), otherwise 1. So one drain of the queue pumps once. With NULL it takes nothing: 1 if an event is first; if the
  sentinel is, it removes that and returns 0.
- `SDL_WaitEvent(event)` and `SDL_WaitEventTimeout(event, ms)`: a timeout of 0 is `SDL_PollEvent`. Otherwise take the
  first event that is not a sentinel (dropping sentinels); if there is none, pump, look again, and `SDL_Delay(1)`, until
  there is one (1) or, for a positive timeout, `SDL_GetTicks` has reached the end (0, `*event` untouched). A negative
  timeout waits forever. NULL takes nothing.
- `SDL_PushEvent(event)`: writes the timestamp into the program's event, queues a copy and returns 1. Types `0x600` to
  `0x606` and `SDL_SYSWMEVENT` stop. It does not look at `SDL_EventState`.
- `SDL_FlushEvent(type)` removes every queued event of a type.
- `SDL_EventState(type, state)`: returns the old state, 1 or 0. State 0 disables the type and flushes it, 1 enables it,
  anything else only asks. `SDL_TEXTEDITING`, `SDL_TEXTINPUT` and `SDL_SYSWMEVENT` start disabled. Joystick and
  controller events of a disabled type are not made.
- `SDL_JoystickEventState(state)`: -1 returns 1 if any of `0x600` to `0x607` is enabled; anything else is passed to
  `SDL_EventState` for each and returned.

**Joysticks.** Always 8 (`SDL_NumJoysticks`, which needs no init), whether pads are plugged in or not: 4 axes, 28
buttons, 0 hats, name `Switch Controller`, instance id = index, always attached.
- Buttons 0 to 15: A, B, X, Y, left stick, right stick, L, R, ZL, ZR, +, -, left, up, right, down. 16 to 23: the left
  then the right stick pushed left, up, right, down. 24 to 27 (SL, SR) are never pressed.
- Axes 0 to 3: left x, left y, right x, right y, -32767 to 32767, down positive.
- `SDL_JoystickOpen(index)`: 0 to 7. Opening an open one returns the same handle and adds 1 to its count;
  `SDL_JoystickClose` takes 1 off and closes it at 0. NULL closes nothing. `SDL_JoystickGetAttached(NULL)` is 0.
- `SDL_JoystickGetAxis` and `SDL_JoystickGetButton` give what the last update saw, and 0 for an axis or button out of
  range.
- An update (by a pump, `SDL_JoystickUpdate`, or the end of `SDL_JoystickOpen`) goes through the open joysticks, the
  newest first. For each it reads the pad, then handles the axes that differ from the last update in order 0 to 3, then
  the buttons that differ in order 0 to 27. The last update's values belong to the pad: they outlive a close. Starting
  `JOYSTICK` reads the 8 pads' buttons, so a button already held makes no event.
- A button change makes `SDL_JOYBUTTONDOWN` or `UP`.
- An axis change to `v` follows SDL's start-up rule. For each axis of an open joystick, all 0 when opened:
  1. The first change sets `initial = value = v` and makes no event.
  2. The second change, if `initial` is -32767, -32768 or 32767 and `|v|` is at most 8190, is a first change again.
  3. If `v == value`, nothing.
  4. Until an event was sent: if `|v - value|` is at most 409, nothing (`value` stays); otherwise an event with
     `initial` comes first.
  5. `value = v`, and an `SDL_JOYAXISMOTION`.
- **Deviation:** an unplugged pad reads as nothing pressed and sticks at 0, so releases arrive. SDL keeps the last state.

**Controllers.** SDL's mapping for this joystick, by position: SDL's A is button 1 (Switch B), B is 0, X is 3, Y is 2;
back 11, start 10, stick clicks 4 and 5, shoulders 6 and 7, D-pad up 13, down 15, left 12, right 14. Axes 0 to 3 are the
joystick's; the triggers (4, 5) are buttons 8 and 9 as 0 or 32767. Guide and the rest read 0.
- `SDL_IsGameController(index)` is 1 for 0 to 7 and 0 otherwise. `SDL_GameControllerOpen` counts as `SDL_JoystickOpen`
  does, and opens the joystick (one count more); closing gives that back. `SDL_GameControllerClose(NULL)` does nothing,
  `SDL_GameControllerGetAttached(NULL)` is 0. `SDL_GameControllerFromInstanceID` is the open controller or NULL.
- While a controller is open, each joystick event made for it first queues the mapped controller event (button down, up,
  or axis motion), then itself. Joystick buttons 16 to 27 have none. A joystick event that is not made, because its type
  is disabled or by the axis rule, makes no controller event either.
- The update inside `SDL_GameControllerOpen` comes before the controller counts as open.

**Host hooks** (`guest.h`; docs' "Host hooks"), each pair with its own define, so existing programs still link:
- `RT_SDL_HOST_PAD`: `int rt_sdl_host_pad(int index, rt_sdl_pad *pad)` returns whether a pad is plugged in, and gives its
  buttons 0 to 15 (bits) and four axes. The runtime makes buttons 16 to 23 from the axes (at least 16384 from the centre:
  this project's choice), masks other bits, and limits axes to -32767. Default: no pads.
- `RT_SDL_HOST_CLOCK`: `uint64_t rt_sdl_host_ns(void)` and `void rt_sdl_host_delay(uint32_t ms)`. Default, for the lanes:
  a virtual clock from 0. Reading adds 1,000 ns, `SDL_Delay` its milliseconds, each `SDL_RenderPresent` 16,666,667 ns.
  So a loop that waits for `SDL_GetTicks` ends, and every lane sees the same times.

**On the PS3 (`apps/sdlrender`).** Real pads and the time base in the normal build; the script and the virtual clock in
the test build. `rt_nx_host_running` gives 0 once the XMB asks the program to quit.
- Buttons by position: Circle is Switch A, Cross B, Triangle X, Square Y; L1, R1 are L, R; L2, R2 are ZL, ZR; L3, R3;
  START +; SELECT -; the D-pad. So SDL's controller A is Cross.
- Sticks: the engine's dead zone (`input_stick`), times 32767 / 1000. 7 pads; the 8th is never plugged in.
- The conversion is a header with no PS3 calls (`padmap.h`), tested on the host.

## Acceptance criteria (testable)
- [ ] The 37 functions are on `--sdl-list`, documented by name in `docs/translator.md`, and follow the rules above.
- [ ] A new Switch program written for this project, `tests/switch/sdlinput`, calls all 37. It prints every event it
      polls (fields by SDL's own header) and `_Static_assert`s the offsets it relies on. It draws the state of two
      controllers and a bar moved by `SDL_GetTicks`, until `SDL_QUIT`.
- [ ] A pad script written for this project, `tests/switch-host/xlat_sdlinput/input.h`, keyed on the frame number, drives
      it: every button of one pad, both sticks slowly and in jumps, a second pad plugged in late and pulled out with a
      button held, and the quit request after 120 frames.
- [ ] `xlat_sdlinput` and `sdlinput_frames` print the same lines and frame hashes (034's checkpoints, `frames 120`). The
      two expected files are byte-identical.
- [ ] `apps/sdlrender` builds it with `SDLRENDER_PROGRAM=sdlinput` (`APPID` `HSDL00037`); the default is unchanged, and
      the normal build compiles the real pad and clock hooks.
- [ ] Host unit test `tests/host/sdl_input_test.c` checks values worked out by hand from the rules:
  - counts and implied flags, `SDL_WasInit`, each ending, `SDL_Quit` then init again, ticks starting again;
  - ticks past 32 bits, the counter for large `ns`, the virtual clock's steps;
  - the bytes of each event type; the sentinel: one pump a drain, an event pushed in mid-drain, NULL, the sentinel left
    in `*event`; both waits; a full queue; flush; `SDL_EventState` old values, disabled types, a disabled joystick type
    stopping its controller event, all joystick types disabled stopping the update;
  - each axis rule, with 409 and 410, 8190 and 8191, 32767 and -32767; a held button at start; close and open again;
  - every button and trigger through both APIs, and the order of events, newest joystick first;
  - open counts, a controller and its joystick closed in both orders, handles after a close;
  - an unplugged pad's releases; a second `SDL_QUIT` at the next pump;
  - each stop in a child process.
- [ ] `tests/host/sdl_padmap_test.c` checks every PS3 button and the sticks' ends, centre and dead zone.
- [ ] The input test passes in the big-endian lane as `tests/big-endian/sdl_input_test.c` (it includes the host source),
      with the same expected file.
- [ ] Every existing expected output is unchanged, the three SDL programs' hashes included.

## Files in scope
- `translator/recomp.py` (the list only), `translator/runtime/sdl.c`, `translator/runtime/guest.h`.
- `tests/switch/sdlinput/`, `tests/switch-host/xlat_sdlinput/`, `tests/switch-ps3-emulator/sdlinput_frames/`,
  `tests/host/sdl_input_test.c`, `tests/host/sdl_padmap_test.c`, `tests/big-endian/sdl_input_test.c`, each with its
  `.expected`.
- `tests/host/sdl_wrappers_test.c` and `.expected`: only where a case tested a stop that is now supported. The report
  lists each such change.
- `apps/sdlrender/`, `docs/translator.md`, `docs/sdlrender.md`.
- At close, the main session: `.pipeline/backlog.md`, the summary, `docs/plan.md`.

## Steps
1. Subsystem counts, hooks and time, with the unit test growing alongside.
2. The queue and events, then joysticks and controllers.
3. The program, its script and two lane tests; the app's fourth program, its pads and clock.
4. Docs, then `checks.sh` once.

## Edge cases
- Byte order: events are built with `g_st32` style little-endian stores on both hosts; axis values are 16-bit signed.
- Overflow: `|v - value|` in 32 bits; the wait's end time compares as SDL's signed difference of 32-bit ticks.
- `SDL_Init` in the three existing programs makes no new events and changes no frame.

## Lanes and checks
`checks.sh` runs once in the lanes container and must end with "ALL CHECKS PASSED": files; unchanged outputs and
`regenerate.sh`; the program's library calls; the host, switch-host and big-endian lanes; RPCS3 headless for all four
SDL programs; the normal package build; personal-data and scope scans.

## Checks for the owner
Optional: install `sdlinput.pkg` and press buttons. A pad cannot be tested in headless RPCS3, so the real pad hook is
only compiled and its conversion tested on the host.
