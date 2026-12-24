# Kart Racer

Written by ticket 017. Kart Racer v0.1 (`HBKR00017`) is the project's own kart race: one original track, 3 laps, a
countdown, a race timer and positions, for 1 to 4 players in split-screen. The track, the colours and the sounds were
all made for this project, in code. Since 018 the drivers and karts come from packs
([packs.md](packs.md)): a default pack built into the game, and any packs installed on the PS3; each player picks a
driver before the race.

## Build

Needs the PS3 SDK (`bash tools/ps3dev-setup.sh` once, then `source tools/ps3dev-env.sh` in each shell) and Python 3
(the build makes the default pack with `tools/make-pack.py`).

```
source tools/ps3dev-env.sh
make -C apps/kart          # kart.self
make -C apps/kart pkg      # kart.pkg and kart.gnpdrm.pkg ("Kart Racer", HBKR00017)
make -C apps/kart clean    # removes build/ and every output
```

Build outputs land in `apps/kart/` and `apps/kart/build/` and are not committed. The build compiles
`apps/kart/source` (`main.c`: pads, the driver select, the fixed step, sounds, drawing, HUD; `scene.c`: the
track's geometry, the karts' model matrix, the camera; `packs.c`: the packs), the race in `game/kart/src`, the portable engine (`engine/src`), the PS3 video module
(`engine/ps3`) and the pad and audio back ends (`engine/ps3/extra`, `-laudio`), with
`-std=c11 -fasm -O2 -Wall -Wextra -Werror`. It uses Split-Screen's shaders in place (`apps/split/shaders`: `lit`
for the track, `sprite` for the text and portraits) and its own `apps/kart/shaders/kartlit` (textured and lit, for
the karts). `source/packs.c` loads the packs. The default pack is built from `assets/packs/default` into
`build/default.kpk` by `python3 -B tools/make-pack.py` (so no `__pycache__` is written) and linked in with PSL1GHT's
`bin2o` (`default_kpk`, `default_kpk_size`).

The **replay build** is the same source with `KART_REPLAY=1` (title "Kart Racer Replay", same APPID, so installing
one package replaces the other): it skips the driver select and uses the default pack's drivers 1 to 4, never
scans for packs or prints pack lines, plays the committed replay with 4 players instead of reading pads, at exactly 8
logic ticks a frame and a fixed interpolation of 0, so it never depends on the machine's speed; it simulates the
audio port as Input and Sound's test build does, prints the race hash at the end and exits. The emulator lane builds
it from `tests/ps3-emulator/kart_frames/Makefile`. For the owner, both builds are made with `tools/package.sh` and share one version
counter ([toolchain.md](toolchain.md), "Packages for the owner"). The **packs test build**, `KART_PACKS_TEST=1` (title "Kart Racer
Packs Test"), is the emulator lane's `kart_packs_frames` ([packs.md](packs.md), "Tests"). Run `make clean` before
building with another value.

## Driver select

Before each race every player picks a driver, from all packs (the built-in default pack first, then the installed
ones by folder name). Each player has a panel in its own view: the driver's portrait, `< name >` in the driver's
colour, the pack's name, `DRIVER n/N`, and `CROSS: READY` or `READY  CIRCLE: CHANGE`.

| Button | Does |
|---|---|
| Left and right (D-pad or left stick) | previous or next driver, across all packs (wraps round) |
| Cross | confirm |
| Circle | un-confirm |

The countdown starts when every player has confirmed. Two players may pick the same driver. At the first select
player n starts on driver n (the default pack's four drivers, Bolt, Dulce, Vera Post and Basalt; see
[drivers.md](drivers.md)); after a race, START comes back to the
select with each player on its last choice, nobody confirmed. A pad that connects during the select joins as the
next player with the first driver; one that connects during the countdown joins too, with the first driver. The
driver changes only the kart's mesh and texture, the HUD portrait and the name: every kart drives the same.

## Controls

| Button | Does |
|---|---|
| Cross | throttle |
| Square | brake; held from a stop, reverse |
| Left stick or D-pad left and right | steer (the D-pad steers fully) |
| START | pause and resume; after the race, back to the driver select |
| SELECT and START held together, any pad | exit |
| PS button menu, Quit | exit |

**Players:** every pad connected when the driver select starts is a player, in pad order (pads 1 to 4). A pad that connects
during the countdown joins after them, so no player changes pad or view; a pad that drops during the countdown
changes nothing until the next race; one that connects after GO waits for the next race. With no pad connected, pad
1 stands in for player 1 until a pad connects. A pad pulled out mid-race leaves its kart with no input. The views follow Split-Screen's layout: 1 whole
screen, 2 top and bottom, 3 or 4 in quadrants (with 3 the fourth quadrant is grey).

## Rules

- **Countdown:** 3 s (3, 2, 1, then GO), a beep at each number and a higher one at GO. Nothing moves before GO.
- **Grid:** 2 by 2 behind the finish line, facing forwards: player 1 front left, 2 front right, 3 and 4 behind.
- **Laps:** the lap is cut into 4 quarters by distance along the centre line. A kart passes a checkpoint when it moves
  forwards into the next quarter with the earlier checkpoints passed; a lap counts when it moves from the last
  quarter into the first with all 3 checkpoints passed. Crossing the line backwards counts and undoes nothing;
  driving back and forth over the line, or a whole lap backwards, gains no lap. The grid counts as having passed
  every checkpoint, so the first crossing starts lap 1, and the fourth counted crossing ends lap 3: the kart has
  finished, its own time stops, and it rolls on with no input.
- **Positions:** finished karts first, in the order they finished; then by progress, which is (lap - 1) times the lap
  length plus the distance since the line (negative behind the line, so a kart that reverses over the line drops
  back); then by player number.
- **Race over:** when every kart has finished, or 60 s after the first finisher. START goes back to the driver
  select.
- **Pause:** no logic runs and the timer stops.

The HUD in each view shows the driver's 64x64 portrait, then `P<n>` and the driver's name in its colour,
`LAP <n>/3`, `TIME m:ss.cc` and `POS 1ST` (or `FINISHED 2ND`); the countdown and GO
are big in the middle of each view; the bottom-right corner of the screen shows the frame time (`FRAME 16.7 MS`).

## The race logic

`game/kart` is portable C11 compiled by the app and by the tests (sources include their headers by relative path,
`../include/kart/<name>.h`). All race state is integers: Q16.16 positions and speeds, 16-bit angles (65536 per
turn), sine and cosine from a 1024-entry table. No float, no libm, no clock, no plain `char` (steer is `int8_t`), no
left shift of a negative value, every product that can pass 32 bits in `int64_t`. So x86-64, 64-bit big-endian
PowerPC and the PS3 give the same bits.

| File | What |
|---|---|
| `track.c` | the 24 control points (a long straight with the line, a sweeping left, an S-bend, a hairpin, a second S, a long sweep back; about 627 units a lap, 12 wide); per segment direction, length and cumulative distance; the world rectangle (the points' bounds plus 40 units); `track_locate`, which looks for a kart's segment only among its last segment and 2 either side; `kart_isqrt` |
| `kart.c` | one kart's tick: throttle, brake and reverse, drag, top speed 30 units/s, a hard slow-down to 8 units/s off the asphalt, steering scaled by speed, position clamped to the world rectangle; kart-to-kart contact (closer than 2 units: pushed apart along the line between them, along +x when at the same point, pairs in index order) |
| `race.c` | countdown, racing, finishing, race over; laps, checkpoints, progress, places; events for the sounds |
| `replay.c` | replay playback and `race_hash`, a 64-bit FNV-1a over every field, each written as 4 little-endian bytes by shifts |
| `trig_table.c` | the sine table, written by `tools/kart-trig.py` (do not edit) |

Off the track's asphalt (on no segment's, the whole track checked) a kart is on the grass. When a kart cuts across
the grass and comes back onto the asphalt away from the segments its lap tracker was watching, the tracker moves
there without marking a checkpoint or counting a lap: the cut earns nothing, and the kart drives at full speed
again on the road.

`track_init` refuses a track whose segments that share no point are within 16 units (width 12 plus a margin of 4),
so a kart can never be found on the other side of the infield.

## Sounds

Made at start by `synth_blip` (013), no sound file: the countdown beep (0.12 s at 660 Hz), GO (0.35 s at 1320 Hz), a
lap (0.1 s rising from 990 to 1480 Hz) and a finish (two notes together, 523 and 659 Hz, 0.5 s). Lap and finish
sounds are panned to the side of the screen the player's view is on.

## TTY

`kart: start`, `kart: pack <folder> skipped: <rule>` for each pack folder that fails, `kart: packs <n>` and `kart: pack
<i> <folder>: <name>: <drivers>` per pack, `kart: audio port open` (or the audio back end's `input: error audio ...`
line), `kart: players <n>` and `kart: player <p> drives <driver> (<pack>)` at each race start, `kart: go`, `kart: player <p> lap <n>` when lap n starts (from lap 2), `kart: player <p> finished
<place> <m:ss.cc>`, `kart: race over`, `kart: frame <n>` every 60 frames, `kart: frame time avg <us> us over 120
frames, dropped <d>` every 120 frames (ticks dropped by the fixed step after stalls), and at exit `kart: dropped <d>`
and `kart: done after <n> frames`. The replay build prints no timing lines; it ends with `kart: hash <16 hex>`,
`kart: replay ended after <ticks> ticks`, `kart: sounds finished <n>` and `kart: done after <n> frames`.

## What is tested where

| Lane | Test | Checks |
|---|---|---|
| host | `tests/host/kart_replay_test.c` | plays the committed replay; the race ends at `KART_REPLAY1_TICKS` with `KART_REPLAY1_HASH`, all 4 karts finished 3 laps, karts touched |
| host | `tests/host/kart_laps_test.c` | the lap rule (grid start, full lap, back and forth, a lap backwards, a skipped segment at the line, reversing from the grid, the finish), cuts across the grass (points 9 to 14 at the hairpin, 1 to 15) and positions |
| host | `tests/host/kart_track_test.c` | integer square root, segment separation, contact, 10 minutes of full throttle staying in the world rectangle |
| host | `tests/host/kart_trig_test.c` | the table against `sin`, within 1 unit |
| big-endian | `tests/big-endian/kart_replay.c` | the replay test built for big-endian PowerPC: the same hash |
| ps3-emulator | `tests/ps3-emulator/kart_frames` | the replay build in RPCS3: 4 views drawn every frame, the same hash, about 530 frames |
| host, big-endian | `tests/host/kart_pack_test.c`, `tests/big-endian/kart_pack.c` | the pack reader ([packs.md](packs.md)) |
| ps3-emulator | `tests/ps3-emulator/kart_packs_frames` | pack discovery under `/dev_hdd0/game`, skip lines, the select screen and karts drawn from packs |

`.pipeline/017-kart-racer/checks.sh` also builds each `game/kart/src` file with `gcc -mgeneral-regs-only` (no float at
all) and the replay and laps tests with UBSan.

## Making a new replay

The committed replay is made by driving the real race: `tests/kart/autopilot.c` runs `game/kart/src` with 4 karts,
each steering every 4 ticks towards a point ahead on the centre line (each kart with its own look-ahead, line and
top speed), and prints its input changes. After any change to the race logic, run

```
python3 tools/kart-replay.py tests/kart
```

It builds the autopilot with the host `gcc` in a temporary folder, runs it, fails if a kart did not finish, and
writes `tests/kart/replay1.h` (lines `{tick, player, throttle, brake, steer},`) and `tests/kart/replay1_hash.h`
(`KART_REPLAY1_HASH`, `KART_REPLAY1_TICKS`, `KART_REPLAY1_EVENTS`, `KART_REPLAY1_CONTACTS`). Then update
`tests/ps3-emulator/kart_frames.expected`: its hash, lap, finish and frame lines come from the same race (the frame
count is the ticks divided by 8, rounded up). Commit all three. The sine table is remade with
`python3 tools/kart-trig.py > game/kart/src/trig_table.c`.

## Checklist

For the owner (from the plan's "Checks for the owner"); the main session runs 1 in RPCS3 on the owner's Mac.

1. RPCS3 on the Mac: play a 1-player race with the keyboard pad: the track and karts, the countdown and its beeps,
   laps counting on the HUD and with a blip, the finish, START to pause and to race again, SELECT and START to exit;
   does the sound feel late; record the frame time and the `dropped` count. The replay package shows 4 views and
   their frame time without 4 pads.
2. Four controllers, when the owner has them: a 4-player race in RPCS3; each view follows its own kart; the TTY
   prints `kart: players 4`; frame time recorded.
3. Real PS3 (HEN): a 4-player race: did it hold 30 fps, did laps count right, did any kart get stuck.
