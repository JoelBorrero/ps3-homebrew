# Kart Racer

Written by ticket 017. Kart Racer v0.1 (`HBKR00017`) is the project's own kart race: two original tracks, 3 laps, a
countdown, a race timer and positions, for 1 to 4 players in split-screen. Every race has 4 karts: since 047 the computer
drives those without a player ([Rivals](#rivals)). Since 049 the players choose one of two tracks ([Tracks](#tracks)). The tracks, the colours and the sounds were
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
tracks' geometry and colours, the small map, the karts' model matrix, the camera; `props.c`: the things beside the road; `packs.c`: the packs), the race in `game/kart/src`, the portable engine (`engine/src`), the PS3 video module
(`engine/ps3`) and the pad and audio back ends (`engine/ps3/extra`, `-laudio`), with
`-std=c11 -fasm -O2 -Wall -Wextra -Werror`. It uses Split-Screen's shaders in place (`apps/split/shaders`: `lit`
for the track, `sprite` for the text and portraits) and its own `apps/kart/shaders/kartlit` (textured and lit, for
the karts and the things beside the road). `source/packs.c` loads the packs. The default pack is built from `assets/packs/default` into
`build/default.kpk` by `python3 -B tools/make-pack.py` (so no `__pycache__` is written) and linked in with PSL1GHT's
`bin2o` (`default_kpk`, `default_kpk_size`).

The **replay build** is the same source with `KART_REPLAY=1` (title "Kart Racer Replay", same APPID, so installing
one package replaces the other): it skips the driver select and uses the default pack's drivers 1 to 4, never
scans for packs or prints pack lines, plays the committed replay with 4 players instead of reading pads, at exactly 8
logic ticks a frame and a fixed interpolation of 0, so it never depends on the machine's speed; it simulates the
audio port as Input and Sound's test build does, prints the race hash at the end and exits. The emulator lane builds
it from `tests/ps3-emulator/kart_frames/Makefile`. For the owner, both builds are made with `tools/package.sh` and share one version
counter ([toolchain.md](toolchain.md), "Packages for the owner"). The **rivals test build**, `KART_RIVALS_TEST=1` (title "Kart Racer
Rivals Test"), is the emulator lane's `kart_rivals_frames`. The **packs test build**, `KART_PACKS_TEST=1` (title "Kart Racer
Packs Test"), is the emulator lane's `kart_packs_frames` ([packs.md](packs.md), "Tests"). Run `make clean` before
building with another value.

## Driver select

Before each race every player picks a driver, from all packs (the built-in default pack first, then the installed
ones by folder name), and the players choose the track and the rivals' level together. Each player has a panel in its own view: the driver's portrait, `< name >` in the driver's
colour, the pack's name, `DRIVER n/N`, `CROSS: READY` or `READY  CIRCLE: CHANGE`, `TRIANGLE: HAYFIELD`, and with 1 to 3 players `UP DOWN: RIVALS EASY`. Beside the portrait is a small map
of the track, 72 dots with the finish line in yellow.

| Button | Does |
|---|---|
| Left and right (D-pad or left stick) | previous or next driver, across all packs (wraps round) |
| Up and down (D-pad or left stick) | the rivals' level: easy, normal or hard, one for all players; easy at first, kept between races. It stops at both ends: down on easy stays on easy |
| Square | the music off or on for all players, also after confirming; on at first, kept between races. Two players in one frame change it twice. Left of the portrait stands `SQUARE MUSIC ON` or `OFF` |
| Triangle | the next track, one for all players, also with 4 players; HAYFIELD at first, kept between races |
| Cross | confirm |
| Circle | un-confirm |

Of the stick only the larger axis counts, and a push counts only from the centre, so a diagonal push changes one thing. A player who has confirmed changes neither
the driver, the track nor the level. The track cannot change during a race. The countdown starts when every player has confirmed. Two players may pick the same driver. At the first select
player n starts on driver n (the default pack's four drivers, Bolt, Dulce, Vera Post and Basalt; see
[drivers.md](drivers.md)); after a race, START comes back to the
select with each player on its last choice, nobody confirmed. A pad that connects during the select joins as the
next player with the first driver; one that connects during the countdown joins too (see Players below). Rivals get the
first drivers that no player and no other rival has. With 3 or 4 views the select and the results need 720p: at 720x480 a
quadrant is too narrow for them. In a view under 340 pixels high (720x480 or 720x576 with 2 to 4 views) the
select has no map, the level stands in its place (`UP/DN RIVALS EASY`), and the track's name takes the pack's line. At 720x480 the lines below it do not fit; at 720x576 the
driver's number still fits, and the lines from Cross on do not. The
driver changes only the kart's mesh and texture, the HUD portrait and the name: every kart drives the same.

## Controls

| Button | Does |
|---|---|
| Cross | throttle |
| Square | brake; held from a stop, reverse |
| Left stick or D-pad left and right | steer (the D-pad steers fully) |
| START | pause and resume; when every player has finished, back to the driver select, also while rivals still drive |
| SELECT and START held together, any pad | exit |
| PS button menu, Quit | exit |

**Players:** every pad connected when the driver select starts is a player, in pad order (pads 1 to 4). A pad that connects
during the countdown joins after them and takes over the next rival's kart, so no player changes pad or view. The new
player keeps the driver it chose last when no other kart has that one, and else takes the rival's. A pad that drops during the countdown
changes nothing until the next race; one that connects after GO waits for the next race. With no pad connected, pad
1 stands in for player 1 until a pad connects. A pad pulled out mid-race leaves its kart with no input;
rivals drive round it. The views follow Split-Screen's layout: 1 whole
screen, 2 top and bottom, 3 or 4 in quadrants (with 3 the fourth quadrant is grey).

## Rules

- **Countdown:** 3 s (3, 2, 1, then GO), a beep at each number and a higher one at GO. Nothing moves before GO.
- **Grid:** 2 by 2 behind the finish line, facing forwards: player 1 front left, 2 front right, 3 and 4 behind; rivals take
  the places after the players.
- **Laps:** the lap is cut into 4 quarters by distance along the centre line. A kart passes a checkpoint when it moves
  forwards into the next quarter with the earlier checkpoints passed; a lap counts when it moves from the last
  quarter into the first with all 3 checkpoints passed. Crossing the line backwards counts and undoes nothing;
  driving back and forth over the line, or a whole lap backwards, gains no lap. The grid counts as having passed
  every checkpoint, so the first crossing starts lap 1, and the fourth counted crossing ends lap 3: the kart has
  finished, its own time stops, and it rolls on with no input.
- **Positions:** finished karts first, in the order they finished; then by progress, which is (lap - 1) times the lap
  length plus the distance since the line (negative behind the line, so a kart that reverses over the line drops
  back); then by player number.
- **Race over:** when every kart has finished, or 60 s after the first finisher, player or rival. From the first finish
  on, a player who still drives sees `TIME LEFT <seconds>`. Against rivals that is about 139 s after GO on easy, 124 s on
  normal and 119 s on hard (the mean time of the first rival, plus 60 s), and earlier when a player finishes first, as is common on easy. START goes back to the driver select as soon as
  every player has finished.
- **Pause:** no logic runs and the timer stops.

The HUD in each view shows the driver's 64x64 portrait, then `P<n>` and the driver's name in its colour,
`LAP <n>/3`, `TIME m:ss.cc` and `POS 1ST` (or `FINISHED 2ND`); the countdown and GO
are big in the middle of each view, with `RIVALS EASY` under them; when every player has finished, or the race is over, each view lists the 4 places with
driver and time (`-:--.--` for a kart that has not finished) under the rivals' level. With 4 players there are no rivals, and the level is not shown; the bottom-right corner of the screen shows the frame time (`FRAME 16.7 MS`).

## Tracks

| | HAYFIELD | COPPER QUARRY |
|---|---|---|
| Colours | grass, grey asphalt, red and white kerbs, a blue sky | sand at dusk, violet-grey asphalt, teal and cream kerbs, a violet sky |
| Way round | left | right |
| Shape | a long straight, a sweeping left, an S-bend, a hairpin, a second S, a long sweep back | a straight, one long fast right, a tight right-left, a fast sweep, a tight right-left-right, a fast way home |
| Lap | 626.8 units | 739.8 units |
| Closest parts, centre to centre | 21.5 units | 17.5 units |
| Tightest radius (circle through 3 neighbouring points) | 22.7 units | 19.3 units |
| Lap of a scripted driver without mistakes | 18.7 s | 22.6 s |
| Vertices of the road and the ground (room for 8,192) | 4,026 | 4,734 |
| Vertices of the things beside it (room for 8,192) | 7,320 | 7,296 |

No bend forces a player to brake: at top speed a kart turns with a radius of 14.3 units.

**A third track** is one more number and name, a row of points in `track.c`, a row of colours in `scene.c`, and in `props.c` a palette, four landmarks, the
objects in `choose` and the shape of its skyline ([Beside the road](#beside-the-road)). The rules, which the tests check, except for the straight:

- exactly 24 points in whole units, point 0 on the finish line, with a straight before it for the grid;
- parts that share no point are more than 16 units apart, so a piece between two bends is longer than that too;
- no corner turns more than 62 degrees. At a sharp corner the asphalt is drawn a little past where the grass starts, up to 1 unit at 62 degrees;
- a lap of 500 to 800 units, and no cut across the grass that beats the road;
- a name of 13 characters or fewer;
- the things beside the road fit: their vertices are about 90 % used on both tracks. HAYFIELD's shape at 1.2 times its size (a lap of about 750 units) needs 8,664 of 8,192: raise `PROPS_VERTICES` in `props.h` then;
- the skyline stays inside the far plane (500 units), which limits the size of the world: COPPER QUARRY at 1.2 times its size is too large.

Every track is built into its own vertex buffer (192 KiB) when the program starts.

## Beside the road

`apps/kart/source/props.c` makes everything that stands beside the road, in code. It is only seen: the race knows nothing of it, and karts pass through.

| | HAYFIELD | COPPER QUARRY |
|---|---|---|
| Near the road | 25 trees, 12 hay bales, 5 fences | 27 rocks, 9 ore heaps, 20 lamps |
| Boards before sharp bends | 18 | 13 |
| Landmarks: east, south, west, north on the map | barn with silo, windmill, water tower, hot-air balloon | crane, winding tower, chimney, rock arch |
| Skyline | hills | the quarry's steps |

- **Places come from rules, not from a list.** Every 6.5 units of the lap, left and right in turn, a fixed mix of numbers chooses an object. So they follow the road when a track's points change. Integers only, so
  every machine has the same objects in the same places.
- **A place stays empty** when the road is too near (9.5 units from its centre line plus the object's radius; a fence may stand at 11), when the object would hide any of the next 90 units of road (3 s at top speed) from
  a driver, or when another object is there.
- **Boards** stand on the outer side where 30 units of road turn by more than 55 degrees, up to three in a row, with arrows that point the way.
- **Landmarks and skyline** are outside the world rectangle, where no kart or camera comes. The skyline also hides the edge of the ground.
- **Off the road** a kart can drive into an object. A view does not draw an object that touches the strip from its camera to its kart (`props_in_the_way`). The other views still do.
- **Drawing:** one draw call a view, after the road and before the karts, and one more for each object left out in the middle. The nearest kinds come first, so that the RSX skips what they hide. The ground writes no depth,
  so nothing may go below y 0: it would show through.
- **Colours:** a texture of 16 texels for each track, with the karts' shader.
- **Memory:** 512 KiB of the RSX's for both tracks.
- **Limits:** 8,192 vertices, 160 objects and a lap of 1,024 units. The program prints `kart: error the things beside the road do not fit` and stops when one is passed; the host test sees it first.

After a change to the objects or to a track's points, copy the two lines that `kart_props_test` prints into `tests/host/kart_props_test.expected` and `tests/ps3-emulator/kart_frames.expected`.

## Rivals

`bot.c` drives the karts without a player. It writes the same input as a pad, so rivals have the same speed, grass and
contacts as players. They never slow down or speed up because of where a player is.

- **Line:** at the start of a race the centre line is pulled tight inside the asphalt, up to 5 units to either side. Each
  rival follows a share of that short way round, plus an offset that changes 8 times a lap.
- **Speed:** each rival has a pace above which it lifts the throttle. One part of it changes 8 times a lap, another once a
  lap, so rivals pass each other. They never brake.
- **Other karts:** a rival aims beside a kart that is near ahead or beside it, on the side that is free and closest.
- **Seed:** deals the three paces of a level to the karts and makes all the changes. It is the number of frames shown before
  the race, and the TTY prints it. The same seed, level and inputs give the same race.

The level table is at the top of `bot.c`, and it is the only place to tune. After a change, record the expected outputs of
`kart_bot_test`, `kart_levels_test`, `kart_bot`, the same three with `_track2`, `kart_sound_test`, `kart_sound` and `kart_rivals_frames` again, and print these tables with
`gcc -std=c11 -O2 tests/kart/levels.c -o /tmp/levels && /tmp/levels`. One table serves both tracks. Times in seconds, 60 races for each number.

HAYFIELD:

| Level | 1st, 2nd, 3rd rival, mean | Fastest to slowest | Flying laps |
|---|---|---|---|
| Easy | 78.6, 89.7, 101.3 | 72.9 to 114.3 | 22.6 to 41.2 |
| Normal | 63.5, 68.5, 75.7 | 60.6 to 82.0 | 19.5 to 28.3 |
| Hard | 59.0, 60.0, 61.4 | 57.6 to 64.1 | 18.9 to 21.7 |

| Model of a player | Its race on easy | Places 1 to 4 on easy | on normal | on hard |
|---|---|---|---|---|
| Expert | 57.9 | 60, 0, 0, 0 | 60, 0, 0, 0 | 60, 0, 0, 0 |
| Good | 60.0 | 60, 0, 0, 0 | 60, 0, 0, 0 | 15, 28, 15, 2 |
| Casual | 64.3 | 60, 0, 0, 0 | 16, 43, 1, 0 | 0, 0, 1, 59 |
| Beginner | 76.7 | 40, 20, 0, 0 | 0, 0, 17, 43 | 0, 0, 0, 60 |
| Beginner, slips of 0.5 s every 8 s | 86.8 | 4, 41, 14, 1 | 0, 0, 2, 58 | 0, 0, 0, 60 |
| Beginner, slips of 0.75 s every 5 s | 111.1 | 0, 0, 6, 54 | 0, 0, 0, 60 | 0, 0, 0, 60 |

COPPER QUARRY:

| Level | 1st, 2nd, 3rd rival, mean | Fastest to slowest | Flying laps |
|---|---|---|---|
| Easy | 93.5, 106.2, 120.1 | 87.0 to 135.3 | 26.3 to 49.6 |
| Normal | 75.9, 81.4, 89.9 | 72.5 to 97.3 | 23.4 to 34.3 |
| Hard | 71.0, 72.0, 73.4 | 69.7 to 76.5 | 22.8 to 26.2 |

| Model of a player | Its race on easy | Places 1 to 4 on easy | on normal | on hard |
|---|---|---|---|---|
| Expert | 69.6 | 60, 0, 0, 0 | 60, 0, 0, 0 | 60, 0, 0, 0 |
| Good | 71.5 | 60, 0, 0, 0 | 60, 0, 0, 0 | 25, 26, 8, 1 |
| Casual | 76.4 | 60, 0, 0, 0 | 27, 32, 1, 0 | 0, 0, 3, 57 |
| Beginner | 90.5 | 47, 13, 0, 0 | 0, 0, 25, 35 | 0, 0, 0, 60 |
| Beginner, slips of 0.5 s every 8 s | 102.9 | 2, 38, 20, 0 | 0, 0, 0, 60 | 0, 0, 0, 60 |
| Beginner, slips of 0.75 s every 5 s | 130.7 | 0, 0, 5, 55 | 0, 0, 0, 60 | 0, 0, 0, 60 |

Easy is for a first race: a beginner wins it or comes second. Normal is for a player who always wins on easy, who is usually third there at first; a beginner is third or last.

A slow player is cut off more often on COPPER QUARRY: its race is 18 % longer, and the 60 s after the first finisher are the same. Races of 60 that the
last model did not finish: 1 on easy, 23 on normal and 29 on hard; on HAYFIELD 0, 4 and 12. On easy the third rival can be the one without a time: on COPPER QUARRY
in about 1 race of 20 when the player drives like the expert.

The models are scripts that imitate a person (`tests/kart/models.h`). Trust their order more than their seconds: one real
first race is measured, 1:16.53 on HAYFIELD, and the beginner takes 76.7 s. Slips are moments in which the model holds its last input. A model's time is the mean of
the races it finished. The fastest race that a search found
on HAYFIELD is 56.9 s.

## The race logic

`game/kart` is portable C11 compiled by the app and by the tests (sources include their headers by relative path,
`../include/kart/<name>.h`). All race state is integers: Q16.16 positions and speeds, 16-bit angles (65536 per
turn), sine and cosine from a 1024-entry table. No float, no libm, no clock, no plain `char` (steer is `int8_t`), no
left shift of a negative value, every product that can pass 32 bits in `int64_t`. So x86-64, 64-bit big-endian
PowerPC and the PS3 give the same bits.

| File | What |
|---|---|
| `track.c` | each track's name and 24 control points, 12 units wide ([Tracks](#tracks)); per segment direction, length and cumulative distance; the world rectangle (the points' bounds plus 40 units); `track_locate`, which looks for a kart's segment only among its last segment and 2 either side; `kart_isqrt` |
| `kart.c` | one kart's tick: throttle, brake and reverse, drag, top speed 30 units/s, a hard slow-down to 8 units/s off the asphalt, steering scaled by speed, position clamped to the world rectangle; kart-to-kart contact (closer than 2 units: pushed apart along the line between them, along +x when at the same point, pairs in index order) |
| `race.c` | countdown, racing, finishing, race over; laps, checkpoints, progress, places; events for the sounds |
| `replay.c` | replay playback and `race_hash`, a 64-bit FNV-1a over every field, each written as 4 little-endian bytes by shifts |
| `bot.c` | the rivals (above); `struct bots` is apart from `struct race`, so `race_hash` does not see it |
| `lineup.c` | who drives which kart: players, pads, drivers, a pad that joins, who may change the track and the rivals' level; apart from the program so that the host can test it |
| `trig_table.c` | the sine table, written by `tools/kart-trig.py` (do not edit) |

Off the track's asphalt (on no segment's, the whole track checked) a kart is on the grass. When a kart cuts across
the grass and comes back onto the asphalt away from the segments its lap tracker was watching, the tracker moves
there without marking a checkpoint or counting a lap: the cut earns nothing, and the kart drives at full speed
again on the road. A cut so short that the tracker follows it counts as driven: on COPPER QUARRY from point 9 to 14, over the first tight part. It costs
time. `kart_cuts_test` tries about 3,000 straight cuts, and none beats the road.

`track_init` refuses a track whose segments that share no point are within 16 units (width 12 plus a margin of 4),
so a kart can never be found on the other side of the infield.

## Sounds

No sound file: `game/kart/src/sound.c` makes every sound at the start, and `music.c` both tunes. It reads the race after each tick and never changes it, so
the race's hashes do not depend on it. Integers only: the samples are the same on every machine. All of it plays through the mixer of [input.md](input.md): 8 voices for sounds that
play once, and 10 loops.

| Sound | What |
|---|---|
| Engine, one per kart | rises from 52 Hz standing still to 147 Hz at top speed. It drops by up to 6 % in a bend, is loud while the kart gains speed and half as loud at a steady speed. Each kart has its own pitch |
| Grass, sand | noise under a player's kart off the road, louder up to 8 units/s and higher with the speed; sand is higher than grass |
| Contact | a thump when a player's kart touches another, more than 20 ticks after the last touch of the two. One at a time; contacts between rivals are silent |
| Countdown, GO | 0.12 s at 660 Hz for 3, 2 and 1; 0.35 s at 1320 Hz |
| Lap, finish | 0.1 s rising from 990 to 1480 Hz; two notes together, 523 and 659 Hz, 0.5 s. Only for players |
| Tune | one per track, 32 bars: HAYFIELD 56 s in G major, COPPER QUARRY 68 s in A minor |

- **Where:** a player's sounds are on the side of the screen of its view. A rival is heard as its nearest player hears it: from its side, quieter with the distance, silent from 45 units.
  When several players touch karts in one tick, the thump is on the side of the first of them.
- **When there is music:** the select plays the chosen track's tune. The countdown has none. At GO the tune starts from its beginning. It is at half for 0.75 s after a lap or a finish, and
  at a third in a pause, which also silences the engines.
- **Square in the select** turns the music off and on.
- **Loudness:** gains get lower with more players, so that all sounds at once stay below full scale: 86 % with 1 player, 96 % with 4.
- **Limits:** the race says that karts touched, not which ones. `sound.c` finds them by their distance after the tick. When a third kart pushes the two apart in the same tick, the thump is missed: 2 of
  130,872 touches in 480 races, measured in 052 with the level table of that time. A touch that goes on is one thump.
- **The thread:** sound is written 75 ms ahead. In the normal build a thread does it every 4 ms (`engine/ps3/extra/ticker.c`), so a long frame makes no gap. `main.c` holds its lock around every call of
  `sound.c`, and prints nothing while it does. When the thread cannot be made, each frame writes the sound, as before. The test builds have no thread.
- The replay build also prints a hash of all its samples, the same as in `tests/host/kart_sound_test.expected`.

## TTY

`kart: start`, `kart: pack <folder> skipped: <rule>` for each pack folder that fails, `kart: packs <n>` and `kart: pack
<i> <folder>: <name>: <drivers>` per pack, `kart: audio port open` (or the audio back end's `audio: error ...`
line), `ticker: error <call> <code>` when the audio thread cannot be made, `kart: players <n>` and `kart: player <p> drives <driver> (<pack>)` at each race start, `kart: rivals <n> <level>
seed <s>` when there are any, all after `kart: track <name>`, the first two again when a pad joins in the countdown, `kart: go`, `kart: player <p> lap <n>` when lap n starts (from lap 2), `kart: player <p> finished
<place> <m:ss.cc>`, `kart: rival <kart> finished <place> <m:ss.cc>`, `kart: race over`, `kart: frame <n>` every 60 frames, `kart: frame time avg <us> us over 120
frames, dropped <d>` every 120 frames (ticks dropped by the fixed step after stalls), and at exit `kart: dropped <d>`
and `kart: done after <n> frames`. The replay build prints no timing lines. After `kart: start` it prints `kart: things <n> vertices <n> places <8 hex>` for each track: how many objects
stand beside the road, and a hash of the near ones' places. It ends with `kart: hash <16 hex>`,
`kart: replay ended after <ticks> ticks`, `kart: sounds finished <n>`, `kart: sound hash <16 hex>` and `kart: done after <n> frames`. When START ends a race early, after every player has
finished, there is no `kart: race over`.

## What is tested where

| Lane | Test | Checks |
|---|---|---|
| host | `tests/host/kart_replay_test.c` | plays the committed replay; the race ends at `KART_REPLAY1_TICKS` with `KART_REPLAY1_HASH`, all 4 karts finished 3 laps, karts touched |
| host | `tests/host/kart_laps_test.c` | the lap rule (grid start, full lap, back and forth, a lap backwards, a skipped segment at the line, reversing from the grid, the finish), two cuts across the grass and positions, on both tracks |
| host | `tests/host/kart_track_test.c` | integer square root, contact; for both tracks segment separation, corners, 10 minutes of full throttle staying in the world rectangle |
| host | `tests/host/kart_cuts_test.c` | no cut across the grass or sand beats the road, on both tracks |
| host | `tests/host/kart_scene_test.c` | both tracks' pictures: vertices, colours that can be told apart, the small map |
| host | `tests/host/kart_props_test.c` | the things beside the road, from their triangles: on the ground, away from the road, apart; they hide no road; boards point the right way; landmarks in view; what a view leaves out; the limits |
| host | `tests/host/kart_trig_test.c` | the table against `sin`, within 1 unit |
| host | `tests/host/kart_sound_test.c` | what is heard, from which side and how loud, in single ticks and in four modelled races; Square, the pause, the tune's start; nothing can clip; hashes of the waves, tunes, two races and the replay |
| big-endian | `tests/big-endian/kart_sound.c` | the same hashes on big-endian PowerPC |
| ps3-emulator | `tests/ps3-emulator/ticker_thread` | the audio thread's clock: it stands still while the lock is held, runs again after it, and stops |
| big-endian | `tests/big-endian/kart_replay.c` | the replay test built for big-endian PowerPC: the same hash |
| ps3-emulator | `tests/ps3-emulator/kart_frames` | the replay build in RPCS3: 4 views drawn every frame, the same race hash and sound hash, the same things beside the road as on the host, about 530 frames |
| host, big-endian | `tests/host/kart_bot_test.c`, `tests/big-endian/kart_bot.c` | whole races with 1 to 3 scripted players and their hashes; rivals finish against players who stand still, reverse, drive the wrong way, block or hunt them, from any place, and pushed |
| host | `tests/host/kart_levels_test.c` | easy, normal and hard are apart, a beginner can win on easy and is not always last on normal, no rival is too fast, rivals pass each other, few contacts |
| host, big-endian | `tests/host/kart_bot_track2_test.c`, `tests/host/kart_levels_track2_test.c`, `tests/big-endian/kart_bot_track2.c` | the same on COPPER QUARRY, shorter |
| host | `tests/host/kart_lineup_test.c` | pads, players and drivers in the select and the countdown, for every case; the seconds left; who may change the track and the level; the stick |
| ps3-emulator | `tests/ps3-emulator/kart_rivals_frames` | the races of `kart_bot` in RPCS3 with 1, 2 and 3 views, one player joining in the countdown, and the second race again on COPPER QUARRY: the same hashes, 411 frames |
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
4. Rivals (047): the level in the select; a race on each level, with place and time; rivals get round a player who stands still or
   drives the wrong way; the results; START after your own finish; a second pad that connects in the countdown.
5. Tracks (049): Triangle in the select, the name and the map; a race on COPPER QUARRY; its colours, also the dark tyres on the asphalt; back to
   HAYFIELD; the frame time on both.
6. Sound (052): the engine over three laps, a rival beside and behind; both tunes; beeps, laps and finish over the rest; a contact, grass and sand; Square in the
   select, the pause; no crackle, also in the first countdown after installing.
7. Beside the road (054): a race on each track: is anything ugly or in the way, are the boards seen in time, do the landmarks help, do thin things shimmer (fences, lamps, the crane,
   the thin lines on the quarry's wall); drive off the road into a tree, a rock and a board; the frame time on both tracks; the text at the top left over trees, hills, the balloon and the lamps' lights.
