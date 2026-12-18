---
verdict: PLAN_CHANGES
round: 1
---
# 017 plan review (adversary, plan mode)

## What I verified
- **Lanes today (lanes container, branch 017-kart-racer at 39f0d92):** `host lane: 26 passed, 0 failed`,
  `big-endian lane: 21 passed, 0 failed`. The emulator lane's `split_frames` and `input_frames` pass (38 to 43 s each,
  build included).
- **Integer semantics on the three compilers** (one test program, printed values):

  | | host gcc 13.3 x86-64 | powerpc64-linux-gnu-gcc 13.3 + QEMU | ppu-gcc 13.2 |
  |---|---|---|---|
  | `long`, pointer | 8, 8 | 8, 8 | 8, 8 (`__LP64__`) |
  | plain `char` | **signed** | **unsigned** | **unsigned** (`__CHAR_UNSIGNED__`) |
  | `-7 >> 1`, `-7 / 2`, `-7 % 2` | -4, -3, -1 | -4, -3, -1 | (same GCC rules) |
  | `(int32_t)` of 2^40+5 | 5 | 5 | (GCC: modulo) |

  So the integer claim holds for `int32_t`/`int64_t` arithmetic, arithmetic right shift and truncating division, but
  **not for plain `char`** (finding 6). UBSan is in the container: `gcc -fsanitize=undefined` reports
  `left shift of negative value -1` on `n << 16`, the usual Q16.16 conversion.
- **`gcc -mgeneral-regs-only -c`** rejects `int f(int x) { return x * 0.5; }` (`SSE register return with SSE
  disabled`), which section 2's grep does not catch (finding 8).
- **RPCS3 headless frame rate:** `split_frames` (4 views) built with `SPLIT_TEST_FRAMES=300` ran in 16.8 s and with
  1800 frames in 41.1 s: about 62 frames a second (it is paced to 60 Hz) plus about 12 s of start-up (finding 1).
- **Lane conventions:** both `tools/host-lane.sh` and `tools/big-endian-lane.sh` add only `-I engine/include`, have no
  per-test flags, and run the program in the caller's working directory; the big-endian lane has no `generate.sh`
  support; `.expected` is optional in both (a test that prints its own failures and exits non-zero is enough), so
  `tests/big-endian/kart_replay.expected` is not needed. The emulator lane compares the **whole** TTY with the
  expected file and has one timeout for all tests (`PS3_TIMEOUT`, default 60 s).
- **Names the plan relies on exist:** `fixedstep_advance`/`fixedstep_alpha` (max 5 steps), `input_stick` (sticks
  -1000..1000), `pad_read`, `apps/split/shaders/{lit,sprite}.{vcg,fcg}`, `viewport_layout`. The `lit` vertex shader
  takes only position and normal; **colour is a uniform per draw** (finding 10). No `game/` folder exists yet. No
  object name in `game/kart/src` collides with `engine/src`, `engine/ps3` or `engine/ps3/extra` (PSL1GHT's `VPATH`
  build keys objects by file name), as long as `apps/kart/source` has no `kart.c`, `race.c`, `track.c` or `replay.c`.

## Findings

### 1. major: the emulator test cannot play a 3-lap race inside the lane's 60-second timeout (Decision 7)
At one tick per frame and ~62 frames a second, a run of 60 s holds about (60 - 12) x 62, roughly 2,900 frames, so
the countdown (180 ticks) plus 3 laps for all 4 karts must fit in about 45 s of race, about 12 s a lap, with no
margin. A real lap of an original track with a hairpin, an S-bend and a long straight at kart speeds is more like
20 to 30 s, which gives 4,000 to 5,500 frames, 75 to 100 s: `FAIL kart_frames (timeout)`. Raising `PS3_TIMEOUT`
changes the lane for everyone and checks.sh runs the lane with the default.
**Fix:** in the `KART_REPLAY` build run a fixed number of ticks per frame (for example 4 or 8: still independent of
speed, still deterministic, and it still draws every frame), and state the frame count it must end at. Write the
budget into the plan: frames = ceil(total ticks / k) and that it stays under ~2,000 (about 45 s with start-up).
Alternatively stop the emulator run at a fixed tick and have the host test print the hash at that tick too, but
then the emulator does not prove the finish; prefer k ticks a frame.

### 2. major: how the replay and its hash reach the tests and the PS3 is not decided (Decisions 6 and 7)
RPCS3 in the lane has no file for the program to open, and the host and big-endian lanes run the test in the
caller's working directory (checks.sh runs from the repo root, but `cd tests && bash ../tools/host-lane.sh` would
break a relative `fopen`). Neither lane can generate C from the text (the big-endian lane has no `generate.sh`), and
`tests/big-endian/kart_replay.c` "including the same file" is ambiguous.
**Fix:** decide that the replay is compiled in. Simplest: `tools/kart-replay.py` writes `replay1.txt` as C
initialiser lines (`{tick, player, throttle, brake, steer},` with a comment header), and `replay1.hash` as a C literal
(`0x1234abcdu`). The host test does `#include "../kart/replay1.txt"` inside an array (quote includes are relative to
the including file, so it works in both lanes), the big-endian test `#include "../host/kart_replay_test.c"`, and
`apps/kart/Makefile` adds `tests/kart` to `INCLUDES` for the `KART_REPLAY` build. Fix one printed form (for example
`kart: hash 1234abcd` from `%08x`) and make checks.sh section 5 strip `0x`/`u` before its grep. If another file
form is chosen (bin2o, a `.h`), widen section 9's regex to it.

### 3. major: the replay generator, as written, needs a second copy of the physics in Python (Decision 6, Step 2)
"A script ... from a simple steering rule that follows the centre line" can only steer from the kart's state, which
the script knows only if it runs the same simulation. So either `tools/kart-replay.py` re-implements track, kart,
contact and race bit-for-bit in Python (a second source of truth; and Python's `//` floors where C's `/` truncates,
`%` differs for negatives, and Python never wraps), or it writes open-loop inputs, which drift off the track and do
not finish 3 laps. Nothing in the plan says which, and checks.sh section 3 requires the script alone to reproduce
the committed file.
**Fix:** put the steering rule in C (a small `kart_autopilot(const struct race *, int player)` in the test sources,
or `tools/kart-replay-gen.c`), and have `tools/kart-replay.py` compile it with the host `gcc` against
`game/kart/src` into a temporary folder and print its recorded input changes. Then section 3 still holds, there is
one physics, and a physics change is regenerated by one command (`docs/kart.md`). Add the new file to "Files in
scope" and section 9's regex. Also give the 4 autopilots different lines or throttle (offset from the centre line,
different speed caps) so they actually meet, and make the replay test assert that kart-to-kart contact happened at
least a few times (a counter in the race state, or a test-only count), otherwise the hash may never cover the
contact code.

### 4. major: the lap rule can be gamed and can miss laps (Decision 2, Laps)
- **Driving a whole lap backwards counts a lap.** From just past the line, reverse over it (nothing counted), drive
  backwards around the track: the kart passes the halfway segment (flag set), reaches segment 0, crosses backwards
  to the last segment, turns round and crosses forwards: a lap is counted. The rule only needs "passed halfway",
  not "passed it going forwards".
- **The exact "last segment to segment 0" transition is fragile.** Progress is "the kart's segment index"; if it
  is found by nearest segment over the whole track, a kart on the grass inside a corner near the line can move from
  segment 22 straight to 0 (or 1) in one tick, and no lap is counted although it crossed. With no walls, cutting
  across the infield of the hairpin can also jump the nearest segment to the other leg of the hairpin, setting or
  missing the halfway flag.
- **The start is unspecified:** where the grid is (behind the line, in the last segment?), what the halfway flag
  starts as, and whether the first forward crossing from the grid counts. With the flag false at start the first
  crossing counts nothing, which is right, but write it down and test it (lap shown as 1/3 until the first counted
  crossing, 3 counted crossings to finish).
**Fix:** keep a per-kart "next checkpoint" index over N checkpoints (for example 4 or 6 segments spread around the
lap), advanced only when the kart's segment reaches that checkpoint going forwards, reset when a lap counts; a lap
counts when the kart crosses from the second half of the lap into the first half (by distance along the lap, not by
exact segment numbers) with every checkpoint taken. Find the segment locally (search from the last segment, a few
either side) rather than globally, and add a host test asserting the track's non-adjacent segments are farther apart
than width + margin. Add cases to `kart_laps_test`: a full lap backwards (0 laps), a line approach that skips
segment 23/0 between ticks (1 lap), and a grid start (first crossing 0 laps).

### 5. major: positions rank a kart that has just reversed over the line, or sits on the grid, first (Decision 2, Positions)
"By laps done, then by distance along the lap": a kart in the last segment has distance close to a full lap. A kart
that backs over the line keeps its lap count ("crossing backwards undoes nothing") and so jumps to 1st place; on the
grid (behind the line, laps 0) every kart ranks ahead of any kart that has already crossed. The HUD's 1st..4th is in
the acceptance criteria.
**Fix:** rank by a continuous progress value, `laps_done * lap_length + distance`, where distance is taken relative
to the kart's last counted line crossing: a kart that is behind the line (grid, or after reversing) has negative
progress for that lap (distance - lap_length), not almost a full lap. Add a positions case to `kart_laps_test`:
reversing over the line must not improve the position.

### 6. minor: determinism rules are incomplete (Decision 1, Edge cases)
Measured above: plain `char` is signed on x86-64 and unsigned on both PowerPC compilers, so a steer of -128..127
kept in `char`, or a replay byte read into `char`, gives different hashes (the big-endian lane would catch it, after
some debugging). Q16.16 code commonly writes `n << 16` with negative `n` and `int32_t` products that overflow; both are
undefined behaviour that GCC happens to treat the same today, and it may not at -O2 after a refactor.
**Fix:** add to Decision 1: only `<stdint.h>` types for state and inputs (`int8_t` steer, never plain `char`), no
left shift of a negative value (multiply by 65536 or use a macro on `int64_t`), every product of two Q16.16 values
in `int64_t` and every narrowing explicit. Add to checks.sh one run of the replay and laps tests built by the host
`gcc` with `-fsanitize=undefined -fno-sanitize-recover=all` (it is in the container; measured).

### 7. minor: the trig check picks the wrong file (checks.sh section 3)
`grep -l 'kart_sin_table' game/kart/src/*.c ... | head -1` returns the first file that mentions the name, in name
order. `kart.c` (or `race.c`) using the table directly comes before a `trig.c`, so `cmp` compares the script's output
with `kart.c` and fails. `2>&1` also puts any stderr warning into the compared output. The plan does not name the
table, its file or the identifier.
**Fix:** name it in the plan, for example `game/kart/src/trig_table.c`, whole file written by `tools/kart-trig.py`
(header comment "generated, do not edit"), add it to section 1's list, and compare that path with stdout only
(`2> "$L/trig.err"`).

### 8. minor: the "no float" grep misses float literals (checks.sh section 2)
`x * 0.5`, `1e3` or `3.f` make floating-point arithmetic with none of the grepped words, and `<tgmath.h>` or
`__builtin_sin` are missed too.
**Fix:** keep the grep and add: each `game/kart/src/*.c` compiles with
`gcc -std=c11 -O2 -mgeneral-regs-only -I game/kart/include -c -o /dev/null` (measured: a float literal makes it
fail).

### 9. minor: include paths for `game/kart` are not decided (Decision 2, Files in scope)
Both lanes pass only `-I engine/include`, and changing the lane scripts is outside section 9's allowed list. A
source that writes `#include "kart/track.h"` does not build in the lanes.
**Fix:** state that `game/kart/src/*.c` include their headers as `"../include/kart/<name>.h"` and tests include
`"../../game/kart/src/<name>.c"`, while `apps/kart/Makefile` adds `game/kart/src` to `SOURCES` and
`game/kart/include` to `INCLUDES`. Note that `apps/kart/source` must not reuse a `game/kart/src` file name.

### 10. minor: drawing details that the plan's wording does not fit (Decisions 3 and 4)
- The `lit` shader colours a draw with one uniform, so the ribbon, kerbs, finish line and grass "in one vertex
  buffer" need one draw per colour range (asphalt, white, black, kerb colours, green), and the kart's darker top is a
  second draw. That is fine (about 14 draws per view, 56 for 4 views, fewer than 016's 68), but say so; a new
  per-vertex-colour shader would be outside scope.
- Boxes must be built at kart size in model space, not scaled (016: no scale matrix; the shader does not normalise).
- The HUD text changes every frame in 4 views; keep 016's rule of one sprite vertex buffer per colour buffer so the CPU
  never rewrites vertices the RSX may still read.
- In the `KART_REPLAY` build, drawing interpolation should use a fixed alpha (0), so the drawn picture does not
  depend on the clock either.

### 11. minor: world bounds are claimed, not enforced (Edge cases)
"Positions stay within the track's bounds plus margin" is not true with no walls: a player holding throttle on the
grass keeps going. Q16.16 overflows at 32,768 units; at a few units a second on grass that takes hours, so a 10-minute
test cannot show it.
**Fix:** clamp position to a fixed world rectangle (track bounds plus a margin) in `kart.c`, and make the
10-minute test assert the clamp holds. Also define the contact push when two karts are at exactly the same position
(fixed axis, lower index first) and the integer square root it needs (and test that it is exact for squares).

### 12. minor: 013's backlog items for 017 are not picked up
013 asked 017 to count how often stalls drop ticks and to judge sound latency (75 ms), and to do the 4-pad check.
**Fix:** print `kart: dropped <n>` at exit in the normal build and record it in the owner's checks; add "does the
sound feel late" to owner check 1. For 4 views without 4 pads, the `KART_REPLAY` build run on the owner's Mac shows
4 views and gives the 4-view frame time; add that to the owner's checks.

### Note: one ticket or two?
The plan is large (portable game, generator, program, emulator test, docs), but its steps hand over cleanly and the
risky parts (findings 1 to 5) are all in steps 1 and 2. I would keep one ticket if those are fixed in the plan; if
the implementer's first round stalls on the program, split the program and emulator test into 017b.

## Verdict
PLAN_CHANGES: findings 1 to 5 must be resolved in the plan (and checks.sh where noted) before implementation.
