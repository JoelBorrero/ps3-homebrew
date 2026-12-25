---
status: draft
ticket: 050
base_sha: 0aa44bb9832d38a9e6d8a68f378324e9c6b9b2be
lanes: host, switch-host, big-endian, ps3-emulator, switch-ps3-emulator
round: 1
---
# 050: Pad buttons as keys for SDL2 games

## Goal
A port of an SDL2 game that reads the keyboard gives a table, `ports/<game>/keys.h`, of pad buttons and the keys they press. The game's input code
stays as it is. Two players on one keyboard each get a controller.

## Non-goals
- Text input, mouse, key repeat, and a table that changes with the game's state. Starfall keeps its patch for that last reason.
- `SDL_GetKeyName`, `SDL_GetScancodeName`, `SDL_GetScancodeFromName`, `SDL_GetKeyFromName`, `SDL_SetModState`, `SDL_StartTextInput`, `SDL_StopTextInput`,
  `SDL_PeepEvents`. A program that calls one stops at the translation, as today.
- A port of a game. No expected output of the base changes.

## What games read (counted in the sources of the probe's 12 games and Starfall)
| What | Games | Here |
|---|---|---|
| `SDL_KEYDOWN`, mostly with `keysym.sym`, sometimes `scancode` or `repeat` | 9, and Capture the Flag in SDL3's form | yes |
| `SDL_KEYUP` | 4 | yes |
| `SDL_GetKeyboardState` | 5, and Capture the Flag | yes |
| `keysym.mod` | 1, and Capture the Flag | yes |
| `SDL_GetScancodeFromKey` | 1 | yes: a loop over the key codes that the events need anyway |
| `SDL_GetModState`, `SDL_GetKeyFromScancode` | 0 | yes: a few lines each over the same state |
| Name calls | 2: a settings file and a key menu | no: a table of names for no port |
| Text input | 2: typing a name | no: a pad cannot type |
| `SDL_PeepEvents`, `SDL_FlushEvent` | 0 | the first no, the second exists |

**What it is worth.** Of the probe's five candidates only Biniax-2 fits a table as it is: arrows for one player, W A S D for the other, all by key presses.
Halloween Shooter's second player fits; its first aims with the mouse. Fjordrally has its own controllers and needs only `SDL_GetKeyboardState`. KłełeAtoms has
its own too, and Capture the Flag uses SDL3. So no port waits for the table today. The ticket is small, so it is neither split nor dropped.

## What SDL2 does (evidence)
**Measured:** the toolchain's own `libSDL2.a` (2.28.5) ran in QEMU with libnx's calls replaced, as in 048. A prototype of about 100 lines in a scratch copy of `sdl.c` ran
the same 300 random runs of 80 steps: two pads, polls, pumps, flushes, `SDL_EventState`, pushed events, windows made and closed, sizes, fullscreen, quits.
**All 76,640 lines are equal, 6,002 key events among them.** No Switch was used.

| Question | Result |
|---|---|
| Order in a pump | Keys first, by scancode, then the joysticks. **A pump that queues `SDL_QUIT` reads no keys**, only the joysticks |
| Event | Window id at 8, state 12, repeat 13 (always 0), scancode 16, key code 20, modifiers 24 (16 bits) with this key's own change in them |
| Without a window | No keys are read. A hidden window has them |
| The window's end | Every key goes up, with events that a later poll still gives |
| The next window | **A button still held does not press its key** until it was let go: the driver keeps its own list, also over `SDL_Quit` |
| Disabled `SDL_KEYDOWN` or `UP` | No event; the array and the modifiers change all the same. `SDL_FlushEvent` takes events away, not state. A pushed key event changes no state |
| `SDL_GetKeyboardState` | One block of 512 bytes for the whole run, also before `SDL_Init`; a pump changes it in place |
| Modifiers | Left and right each have a bit. Caps Lock, Num Lock and Scroll Lock change at each press, and stay over `SDL_Quit` |
| Key codes | Scancodes 4 to 56 and 76 are characters; the rest is the scancode with bit 30, with gaps. All are 0 before the first `SDL_INIT_VIDEO` |
| Highest key read | 230. The right GUI key (231) never arrives |
| Text events | None come from keys |

**Read in the disassembly only:** with `SDL_TEXTINPUT` enabled SDL reads neither keys nor joysticks, and Alt+Tab minimises a fullscreen window that grabbed the keyboard.
The runtime does neither; the docs list both as deviations.

**Also measured with the prototype:**
- The 300 runs give the same bytes on big-endian PowerPC in QEMU. The PS3's GCC accepts the table and refuses a wrong row.
- A draft `sdlkeys`, built with devkitA64 and translated, printed the right events for two pads.
- Without a table: no key event, no held key, and the 46,824 other lines are the same. The base's 9 `sdl_*` host tests and `picture_test`, and `xlat_sdlinput`, `xlat_sdlwindow` and
  `xlat_starfall`, pass unchanged. RPCS3 was not run.

## What a port author writes
```c
/* ports/<game>/keys.h: pad (0 to 7, or ANY), button, key */
PAD_KEY(ANY, START, RETURN)
PAD_KEY(0, UP, W)
PAD_KEY(0, LSTICK_UP, W)
PAD_KEY(1, UP, UP)
```
- **Buttons** have the PS3's names: `CROSS`, `CIRCLE`, `SQUARE`, `TRIANGLE`, `L1` to `R3`, `START`, `SELECT`, `UP` and so on, and `LSTICK_UP` to `RSTICK_RIGHT`.
- **Keys** have SDL's names without `SDL_SCANCODE_`: scancodes 4 to 99 and 224 to 230.
- A key is down while any of its rows is: down with the first button, up with the last. One button may press several keys.
- Pads are the PS3's ports, so player 2 needs the second port. Rows for `ANY` suit menus.
- `apps/sdlrender/Makefile` finds the file by the program's name. A host test names it with `#define RT_SDL_KEYS "<path>"`.

**Mistakes stop the build:** an unknown pad, button or key, the right GUI key, a missing part, the same row twice, no rows. Each was tried.
The build cannot know that a key is one the game never reads, or that a game with its own controllers gets both.

## Acceptance criteria (testable)
- [ ] `sdl_keys_test` gives the same output on the host and on a big-endian CPU. It checks each row of the evidence table; all 512 key codes and the way back; **all seven modifier keys and the three
      locks**; two pads on one key; both sticks at 16383 and 16384; an unplugged pad, whose keys go up.
- [ ] `sdlkeys` prints the same lines in switch-host and in headless RPCS3: two players with their own keys, one key shared, the array, and a key let go by the window's end.
- [ ] Each key name in the runtime has the value of SDL's own header, checked when `sdlkeys` is compiled.
- [ ] Each mistake above fails to compile, and its message names the wrong word. A good table compiles.
- [ ] 154 SDL calls: `SDL_GetKeyboardState`, `SDL_GetModState`, `SDL_GetKeyFromScancode` and `SDL_GetScancodeFromKey` are new.
- [ ] No expected file of the base changes.
- [ ] The random runs are repeated with the final code against SDL's own (once, outside the repo), with Left Alt in the table.

## Files in scope
- `translator/runtime/keynames.h` (new) - the names of pads, buttons and keys, as lists that both the runtime and `sdlkeys` read
- `translator/runtime/sdl.c`, `translator/runtime/guest.h`, `translator/recomp.py` - the keys, the 4 calls, the list
- `apps/sdlrender/Makefile`, `apps/sdlrender/source/main.c`, `apps/sdlrender/source/guest.c` - the table by name; `sdlkeys` ("SDL2 keys test", `HSDL00050`)
- `apps/versions.txt` - its row, 01.00
- `docs/translator.md`, `docs/sdlrender.md`
- tests: `tests/switch/sdlkeys/`, `tests/switch-host/xlat_sdlkeys*`, `tests/switch-ps3-emulator/sdlkeys_frames*`, `tests/host/sdl_keys_test*`, `tests/big-endian/sdl_keys_test*`,
  `tests/tools/keys_test.sh` (the mistakes)

## Steps
1. `keynames.h`, and in `sdl.c` the key codes, SDL's key state, the modifiers and the 4 calls. These exist without a table too: the array is then all 0.
2. With `RT_SDL_KEYS` only: include the table twice, once for its checks and once for its rows. At a pump that queues no `SDL_QUIT`, with a window, read the pads, work out which keys are
   down, and send what differs from the driver's list, by scancode. Keep the driver's list apart from SDL's state.
3. When a window ends, let every key go before the handle dies.
4. The unit test, `sdlkeys` in both Switch lanes, `keys_test.sh`, the Makefile.
5. Docs: how to write a table, the rules, the deviations. Correct "keyboard events are never made" in 037's part.

## Edge cases
- One button up and another down for the same key in one pump: nothing happens.
- A press and release between two pumps is not seen, as with a real keyboard on a Switch.
- A key held over a resize, a fullscreen change or a disabled event type stays down.
- `SDL_GetKeyboardState(NULL)`; key codes of -1 and 512 give 0.
- Byte order: event fields are written little-endian; the array is bytes.
- The keys and the joysticks each read the pad in a pump. `main.c` keeps the last data, so the second read loses nothing.

## Lanes and checks
Each test ends with exit code 0 and its expected output.
- host, big-endian: `sdl_keys_test` and all others. switch-host, switch-ps3-emulator: `sdlkeys`, one expected file for both, and all others.
- ps3-emulator: all, unchanged; they compile `sdl.c`.
- `tests/tools/run.sh`: `keys_test.sh`.

**Faults to plant,** each of which must fail a test in the repo. Groups 1 to 4 were tried on the prototype. The random runs caught
all of them but Left Alt's bit, for their table has no Left Alt:
1. A repeat event; a key up with the first of two pads; keys left down at the window's end.
2. Keys after the joysticks; keys not in the order of the scancodes; keys read in a pump that quits; keys read without a window.
3. Left Alt with Right Alt's bit; right Shift with left Shift's bit; Caps Lock that never goes off; an event without its own modifier.
4. The driver's list cleared with the window; a disabled event type that also stops the state; the array not updated; a fixed window id; the state byte left out; the scancode as key code.
5. Not tried yet: a row for pad 1 that reads pad 0; the locks cleared by `SDL_Quit`; a big-endian scancode; two key names swapped.

## Checks for the owner
None, and no package. The pads reach the table through the code that Starfall already uses. The first port with a table is what the owner can play.

## Risks
1. **Games that count on key repeat.** On a PC a held key repeats; on a Switch, and here, it does not. In Biniax-2 each step then needs its own press. That is for its port to settle.
2. **Double input.** A game that reads controllers and keys gets both from one button. The docs say so.
3. The evidence is SDL's code with a simulated keyboard, not a Switch.
