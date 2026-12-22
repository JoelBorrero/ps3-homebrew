---
verdict: PLAN_CHANGES
round: 1
---
# Plan review: 037, SDL2 events, controllers and timers

Method: `libSDL2.a` (2.28.5) from the devkitpro volume, disassembled with `aarch64-none-elf-objdump -dr`; struct offsets
and event numbers compiled from its own headers; a draft program calling all 37 functions built with devkitA64 and
passed through a scratch copy of `recomp.py`. No lanes were run. Offsets like `+0x68` are inside the named function.

Four majors are behaviours the plan says were read from the library but which the library does differently (1 to 4).
Two more would let the ticket pass without what it promises, or hang on the PS3 (5, 6).

## Findings

### 1. [major] Combined init, then quitting one subsystem, ends EVENTS too early
- Where: Rules, "Subsystems", the counts.
- Library: `SDL_VideoInit` (+0x24) and `SDL_JoystickInit` (+0x18) each call `SDL_InitSubSystem(SDL_INIT_EVENTS)`
  themselves, and `SDL_VideoQuit` (+0x24) and `SDL_JoystickQuit` (+0x7c) give it back. A running `VIDEO` or `JOYSTICK`
  therefore holds one count of `EVENTS` of its own, on top of the implied one.
- Scenario: `SDL_Init(VIDEO | GAMECONTROLLER)`, later `SDL_QuitSubSystem(GAMECONTROLLER)`. SDL: `EVENTS` goes 3 to 1,
  and polling goes on. Plan: 1 to 0, so `EVENTS` ends under a running `VIDEO`, the queue is lost, and the next
  `SDL_PollEvent` stops the program.
- Change: replace the second bullet's first sentences with: "Each has a count. `SDL_Init` and `SDL_InitSubSystem` (the
  same function) add 1 to each named or implied subsystem; `SDL_QuitSubSystem` takes 1 off each, unless it is 0. Also,
  when `VIDEO` or `JOYSTICK` starts it adds 1 more to `EVENTS`, and when it ends it takes that 1 off again, so `EVENTS`
  cannot end while either runs because of a balanced quit." Add the scenario above to the unit test, with the counts.

### 2. [major] A button held at open or at init: the plan makes a release event SDL does not make
- Where: Rules, "Joysticks": "A button change makes `SDL_JOYBUTTONDOWN` or `UP`" and "`SDL_JoystickGetAxis` and
  `SDL_JoystickGetButton` give what the last update saw".
- Library: there are two states. The pad's last values (`state[]` in the Switch driver) decide whether
  `SDL_PrivateJoystickButton` or `SDL_PrivateJoystickAxis` is called. The joystick's own values (all 0 at open,
  `SDL_calloc`) decide the rest: `SDL_PrivateJoystickButton` returns without an event if its own state already equals
  the new one (+0x68 to +0x70). The getters read the joystick's own values (`SDL_JoystickGetButton` +0x68,
  `SDL_JoystickGetAxis` +0x68), not the pad's.
- Scenarios: (a) A held during `SDL_Init(JOYSTICK)`, joystick opened, A released. SDL: `GetButton` is 0 throughout and
  no event comes. Plan: `GetButton` 1, then a lone `UP`. (b) A stick moves by 300 after its first change: SDL's
  `GetAxis` stays at the old value (jitter rule); "what the last update saw" gives the new one, which also contradicts
  the plan's own rule 4. (c) Closed and opened again with the stick held: SDL's `GetAxis` is 0 until it moves.
- Change: "Each pad has its last values, and each open joystick its own: 28 button states and, for each axis, `value`,
  all 0 when opened. `SDL_JoystickGetButton` and `SDL_JoystickGetAxis`, and the controller getters through them, give
  the joystick's own. An update handles only what differs from the pad's last values, then stores those. For a button:
  if the joystick's own state is already the new one, nothing; otherwise it is stored, and an event is made if its type
  is enabled. For an axis: the rule below; `value` and the 'event was sent' mark change even when the type is disabled."
- Also say: the pads' last button values are read again when `JOYSTICK` starts, but the last axis values are not (they
  sit outside the `PadState` that `SWITCH_JoystickInit` clears), so they outlive `SDL_Quit` as well as a close.
- Tests: "a held button at start" must check no event on the press, `GetButton` 0, and no event on the release.

### 3. [major] Both waits: wrong pump order, no sentinel queued, and `*event` is not untouched on a timeout
- Where: Rules, "Events", `SDL_WaitEvent` and `SDL_WaitEventTimeout`.
- Library (`SDL_WaitEventTimeout`; the Switch video driver sets no wait or wake-up function, so only the plain loop runs):
  1. If no sentinel is queued it pumps first, before looking (+0x34, +0x140), even with events already queued.
  2. That pump and every pump in the loop are the internal one, which queues a sentinel at the end, removing an old one.
  3. Looking with a non-NULL `event` copies and removes a sentinel it meets, then goes on
     (`SDL_PeepEventsInternal` +0x8c to +0x268). After a timeout `*event` holds a sentinel (type `0x7F00`).
- Scenarios: the common `SDL_WaitEvent(&e); do {...} while (SDL_PollEvent(&e));` gets 0 from the queued sentinel
  without a second pump in SDL; in the plan it pumps again. A unit test that counts pumps, or checks "untouched",
  would fix the wrong behaviour in the expected file.
- Change: "`SDL_WaitEvent(event)` is a timeout of -1. A timeout of 0 is `SDL_PollEvent`. Otherwise: if no sentinel is
  queued, pump and queue one. Look: remove events from the front, copying each into `*event`, until one is not a
  sentinel; that one gives 1. If there is none, for a positive timeout the end is `SDL_GetTicks` + `ms`. Then repeat:
  pump, remove any queued sentinel and queue a new one at the end; look, 1 if found; for a positive timeout, return 0
  if the end minus `SDL_GetTicks`, as a signed 32-bit number, is 0 or less; `SDL_Delay(1)`. Any negative timeout waits
  forever. After a timeout `*event` holds a sentinel, as in SDL. With NULL nothing is removed: 1 if any event that is
  not a sentinel is queued." `SDL_PumpEvents` itself queues no sentinel (checked): say so.

### 4. [major] `SDL_JoystickOpen` updates only the joystick it opens
- Where: Rules, "Joysticks": "An update (by a pump, `SDL_JoystickUpdate`, or the end of `SDL_JoystickOpen`) goes through
  the open joysticks".
- Library: `SDL_JoystickOpen` calls the driver's `Update` for the new joystick alone (+0x2cc to +0x2d4). Opening one
  that is already open returns before that (+0xb0 to +0xd4) and updates nothing.
- Scenario: joystick 0 is open and A goes down; the program opens joystick 1. SDL: no event for 0 until the next pump.
  Plan: a `JOYBUTTONDOWN` for 0 during the open, so a different event order and different timestamps.
- Change: "A pump and `SDL_JoystickUpdate` update every open joystick, the newest first. `SDL_JoystickOpen` updates only
  the joystick it has just opened, and nothing when it was open already."

### 5. [major] Criteria and checks that can pass without the behaviour
- Where: acceptance criteria 3 to 5; `checks.sh` sections 1 and 5.
- a) The two lanes share the same runtime and the implementer writes the expected file. `checks.sh` only compares the two
  files. If the script's changes were all swallowed by the axis rule, or the pad hook was never linked, a file with no
  events and five equal hashes would pass. `frames 120` is not checked either. Change: check that
  `xlat_sdlinput.expected` has one line `frames 120`, five `frame <n> hash` lines with five different hashes, and at
  least one line for each of: controller added, joystick axis, joystick button down and up, controller axis, controller
  button down and up, and quit; and that joystick buttons 0 to 15 each appear going down and up. Fix the line format in
  the plan so this can be matched.
- b) "The normal build compiles the real pad and clock hooks" passes if the normal build silently uses the defaults
  (no pads, virtual clock). Change: after the package build, require `ioPadGetData` and `sysUsleep`'s caller, for
  example the names of the two hooks' own functions in `main.o`, with `ppu-nm` or the link map; and check that `guest.o`
  leaves `rt_sdl_host_pad` and `rt_sdl_host_ns` undefined in the normal build.

### 6. [major] PS3 hooks: the rules leave out four things that break on a console
- Where: Rules, "On the PS3".
- a) Quit. `apps/sdlrender` calls `sysUtilCheckCallback` only in the framebuffer hook. A program in `SDL_WaitEvent`, or
  polling without presenting, never sees the XMB's quit request and cannot be closed. Change: "`rt_nx_host_running`
  calls `sysUtilCheckCallback` itself, then gives 0 once `SYSUTIL_EXIT_GAME` came", as `apps/breakout` does.
- b) Linking. That hook has no define of its own: `guest.c` must define `RT_NX_HOST_HOOKS`, and then `main.c` must
  define all four hooks (`rt_nx_host_buttons`, `_running`, `_present`, `_exit`), in both builds. Say so; `xlat_sdlinput`
  has the same duty.
- c) Clock. The time base runs at about 79.8 MHz from power-on, so `ticks * 1000000000` passes 64 bits after about
  231 seconds: time would jump on nearly every console. Change: "nanoseconds are `t / f * 10^9 + t % f * 10^9 / f`".
  `sysUsleep` takes a `u32` of microseconds, so `ms * 1000` wraps from 4,294,968 ms: "the delay hook sleeps in pieces of
  at most 1,000,000 ms."
- d) Pads. `ioPadGetData` reports `len` 0 when nothing changed since the last read. With several updates a frame, a hook
  that reads that as "nothing pressed" makes a down and an up for every held button. Change: "the hook keeps each pad's
  last data and uses it when `len` is 0, and forgets it when the pad is unplugged; `ioPadInit(7)` runs before the
  program."

### 7. [minor] No rule for a joystick closed under its controller
- Where: Rules, "Controllers"; the criterion "a controller and its joystick closed in both orders".
- Scenario: `c = SDL_GameControllerOpen(0); SDL_JoystickClose(SDL_GameControllerGetJoystick(c));` takes the only count.
  SDL frees the joystick, and later uses of `c` read freed memory. The same happens with
  `SDL_Init(GAMECONTROLLER); SDL_QuitSubSystem(JOYSTICK)`. The test asks for a result the rules do not give.
- Change: "An `SDL_JoystickClose` that would close a joystick an open controller holds stops, and so does ending
  `JOYSTICK` while a controller is open and `GAMECONTROLLER` goes on running." Also make the counts exact: "Only the open
  that makes the controller opens the joystick (one count); opening it again adds 1 to the controller's count alone. The
  close that brings the controller to 0 closes the joystick once."

### 8. [minor] `SDL_IsGameController` needs only `JOYSTICK`
- Where: "controller calls `GAMECONTROLLER`; otherwise they stop".
- Library: the mappings are loaded by `SDL_JoystickInit` (+0x34, `SDL_GameControllerInitMappings`), so a program that
  starts only `JOYSTICK` and asks `SDL_IsGameController(i)` before choosing an API gets 1.
- Change: "`SDL_IsGameController` needs `JOYSTICK`."

### 9. [minor] The run's length: say how the program ends at exactly 120 frames
- Where: acceptance criteria 2 and 3.
- Scenario: the hook gives 0 once 120 frames were presented. If the program sets a flag on `SDL_QUIT` and still finishes
  its frame, it draws 121. If it calls `SDL_WaitEvent` with nothing queued before that, it never returns: the virtual
  clock moves but no event is ever made, and the lane times out.
- Change: "The running hook gives 0 from the moment 120 frames were presented. The program polls at the top of its loop
  and leaves on `SDL_QUIT` before drawing. It calls `SDL_WaitEvent` only after pushing an event of its own." The script
  must depend on the frame number only, since the pad hook is called a varying number of times a frame.

### 10. [minor] Which events ignore `SDL_EventState`
- Library: `SWITCH_PumpEvents` queues `SDL_QUIT` with `SDL_PushEvent` directly (+0x6c), and `SDL_GameControllerInit`
  does the same with the 8 added events (+0x84). Neither asks `SDL_EventState`. The other events do.
- Change: add "`SDL_QUIT` and the 8 `SDL_CONTROLLERDEVICEADDED` events are made even when their type is disabled", and
  test both. The plan does not contradict this, but an implementer would guess the other way.

### 11. [minor] The virtual clock's first value and order
- Where: "a virtual clock from 0. Reading adds 1,000 ns".
- Whether the first read gives 0 or 1,000 changes every expected timestamp near a millisecond's edge. Change: "a read
  returns the clock, then adds 1,000 ns". "The first time call" should be "`SDL_GetTicks` or `SDL_GetTicks64`":
  `SDL_GetPerformanceCounter` and `SDL_Delay` do not start the ticks in SDL.

### 12. [nit] The test program must not use `SDL_zero`
- It calls `SDL_memset`, which is on no list, so `recomp.py --lib-calls` refuses the program ("library function
  SDL_memset ... is not replaced"; seen with the draft). Use `= {0}`. Keep `-fno-tree-vectorize` in its Makefile, as
  036's program does.

### 13. [nit] Pushed sentinels and window events
- `SDL_PushEvent` with type `0x7F00`, or `SDL_EventState(0x7F00, 0)`, changes SDL's own polling. Let both stop.
- On a Switch `SDL_CreateWindow` queues window events (shown, focus gained). The plan leaves them out; list that under
  deviations in `docs/translator.md`, not only under non-goals, since a program may wait for one.

## Checked against the library and right
- The axis start-up rule: first change stored without an event; repeated for -32768, -32767 and 32767 with `|v|` at most
  8190; the 409 bound; the event with `initial` first; `value` kept inside the jitter bound.
- `SDL_PollEvent` with its sentinel, one pump a drain, the sentinel left in `*event`, and NULL.
- The queue limit of 65,535, sentinel included; `SDL_PushEvent` returns 1 or -1 and ignores `SDL_EventState`; the
  timestamp is written into the caller's event.
- `SDL_JoystickEventState`'s 8 types are `0x600` to `0x607`, and its results are as written. The pump skips the update
  only when all 8 are disabled. `SDL_TEXTEDITING`, `SDL_TEXTINPUT` and `SDL_SYSWMEVENT` start disabled.
- **The mapping.** The GUID built from the name (CRC `0xf838`) matches the built-in entry
  `a:b1,b:b0,x:b3,y:b2,back:b11,start:b10,...,lefttrigger:b8,righttrigger:b9`. The entry has no `hint:` field, and
  nothing in the open, event or getter code swaps A/B or X/Y, so the button-labels hint has no effect. The plan's
  table is right.
- The controller event is queued before its joystick event: the watcher runs inside `SDL_PushEvent` before the add.
- Pad bits 0 to 27 in the plan's order; both y axes negated; 4 axes, 28 buttons, 8 joysticks always.
- Event offsets: `timestamp` 4, `which` 8, `axis` and `button` 12, `state` 13, `value` 16, size 56.
- Ticks, the 19.2 MHz arithmetic, and `SDL_Quit` restarting the ticks.
- The keyboard-focus test in the joystick code never drops an event here: `SWITCH_CreateWindow` takes the focus.
- `base_sha` exists; the list has 50 names now and the plan names 37. The draft program gives `unsupported: 0`, with and
  without the vectoriser, so an unsupported instruction is unlikely, and `checks.sh` would catch one.
- New default hooks in `sdl.c`, each behind its own define, link with every existing program: all of them include
  `runtime.c`, and none defines the new names.
