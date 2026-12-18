---
verdict: APPROVE
round: 2
---
# Code review

Round 1 (verdict CHANGES_REQUESTED) is kept below; round 2 is at the end.

Reviewed `git diff d446f52 -- . ':(exclude).pipeline/017-kart-racer'` (empty: no tracked file changed) and the 27
untracked files, against `01-plan.md` with its triage, `00-plan-review.md` and `02-impl-report.md`.

## Lanes run again
- all lanes and checks: `PRIVATE_WORDS=/scratch/private-words.txt bash .pipeline/017-kart-racer/checks.sh` in the
  lanes container: `ALL CHECKS PASSED`. That run includes the host lane (`n passed, 0 failed` with all kart tests),
  the big-endian lane (`kart_replay` PASS), the ps3-emulator lane (`kart_frames` PASS), gcc UBSan on the replay and
  laps tests, `-mgeneral-regs-only` on every `game/kart/src/*.c`, and the regenerated replay compared with the
  committed one. It took about 25 minutes because a second container was running at the same time.
- Replay generator, twice in the container (gcc x86-64): byte-identical output both times, and identical to
  `tests/kart/replay1.h` and `replay1_hash.h` (`918beea687f5881f`, 4254 ticks, 2690 events, 91 contacts).
- The same generator on the Mac (`HOST_CC=cc`, clang, arm64): byte-identical too. That is a third architecture and
  a second compiler.
- `kart_replay_test` natively on arm64 with clang at `-O0`, `-O2` and `-O3 -funsigned-char`, and under
  `-fsanitize=address,undefined` and `-fsanitize=undefined,integer,implicit-conversion` (with
  `unsigned-integer-overflow` excluded, because FNV-1a wraps on purpose). Every build gives the same hash and runs
  clean. `kart_laps_test` and `kart_track_test` are clean under the same sanitizers.

## Plan conformance
- Acceptance criteria:
  - Met: host, big-endian and emulator tests, with the same hash everywhere.
  - Met: no float or libm in `game/kart/src`.
  - Met: `checks.sh` passes.
  - Not checked here: RPCS3 on the Mac (the main session does that).
- Determinism: no defect found.
  - No plain `char` for numbers, and no shift of a negative value (`kart_sin` shifts a `uint16_t`).
  - Every product that can pass 32 bits is made in `int64_t`.
  - The hash is written field by field through shifts of a `uint32_t`.
  - `race_init` fills all 4 karts, so nothing uninitialised is read or hashed.
- Lap rule against crafted paths: the rule along the centre line is correct.
  - I checked a backwards lap, back and forth over the line, the grid reversing, a skipped segment, and crossing the
    line on the grass at the world clamp. Crossing at the clamp counts, which is fine because the grass is slow.
  - I swept all 231 straight-line shortcuts between control points with a harness built on the real `race.c` and
    `track.c`. None earns a lap faster than driving the track: every chord that keeps the tracker is slower at grass
    speed, and every chord that loses it earns no lap. See the major finding for what losing the tracker does.
- Deviations in the report:
  - Finished karts rank first: accepted.
  - The `lap` field semantics: accepted, and consistent with the HUD clamp and `race_events`.
  - Pads join during the countdown: accepted (but see the minor finding).
  - `kart_track_test.c` and `fixed.h`: accepted; both are in the allowed patterns.
- Main loop:
  - While paused, `fixedstep_advance` still runs and its steps are thrown away, so nothing catches up after a resume.
  - Restart, SELECT+START and the audio-failure path are fine: `audio_pump` and `audio_close` check `is_open`.
  - A pulled pad reads as zero input (`pad.c` `clear`).
  - RSX buffers:
    - The text buffer index is `frames % 2`, and `video_flip` waits for the previous flip, so a buffer is rewritten
      only after the RSX finished with it.
    - The lit meshes are written once.
    - Per-view matrices are inline constants.
- Out-of-scope changes: none. No build outputs and no `__pycache__`. `docs/third-party.md` needs no rows.
- Owner's checks: still empty. That keeps the ticket In review but does not affect this verdict.

## Findings
### major: a kart that cuts across the infield loses its tracker and is then slowed to grass speed on the asphalt
- Where:
  - `game/kart/src/track.c:111-130` (`track_locate`, the search window and `on_track`)
  - `game/kart/src/race.c:68-71` (the progress update)
  - `game/kart/src/kart.c:45` (the grass slow-down)
- Failing scenario: the local search (hint ±2) can stop at a local minimum. After that, `on_track` is measured
  against the wrong segment, so the kart is on the asphalt but is still capped at `KART_GRASS_TOP` (8 units/s, a
  quarter of top speed). My harness moved kart 0 in 0.5-unit steps and called `race_update_progress` after each.
  - Hairpin: from point 9 (142,-104) straight across the grass to point 14 (86,-96), about 57 units, which a player
    who spins out at the hairpin could easily drive. The tracker stays at segment 7.
    - Driving on along the centre line, the next 243 units of asphalt (points 14 to 23, about 30 s) all have
      `on_track == 0`.
    - The tracker only comes back near the line, and then counts that lap's crossing as backwards, so that lap
      gives nothing.
  - The same happens from points 4, 5 and 6 to 14 or 15 (219 to 243 units) and from 8 to 18 (143 units).
  - From point 1 to 15 the tracker stays on the straight, at segment 2 (59 units).
  - Nothing in the HUD explains it. To the player the kart is simply crippled on the road, which is exactly what
    owner check 3 ("did any kart get stuck") asks about.
  - Not giving the shortcut a lap is correct. The slow-down on the asphalt is not.
- Suggested fix: separate the physics question from lap tracking.
  1. Compute `on_track` for `kart_step` with a whole-track test: any segment within `half_width`. That is safe, since
     no global search is needed for laps.
  2. When the local window's best distance is more than `half_width` but some segment in the whole track holds the
     kart on its asphalt, move `seg` there. Segments that share no point are more than 16 units apart and the track
     is 12 wide, so this cannot jump across the infield while the kart is on the asphalt.
  3. Set `quarter` and `dist` from the new segment without marking any checkpoint, so the shortcut still earns
     nothing. A jump backwards over the line must also not count as a forward crossing.
  4. Add cases to `kart_laps_test`: the point 9 to 14 cut, where `on_track` should be 1 at point 14 and on the way to
     point 23, then a full lap that counts exactly once. Also add one cut that must not gain a lap.
  5. Regenerate the replay if the hash changes.

### minor: during the countdown, a pad that disconnects rewrites `pad_of` and two players share one pad
- Where: `apps/kart/source/main.c:515-519` (`choose_players`), called every countdown frame from `main.c:638`
- Failing scenario: pads 1 and 2 are connected at start, so `players = 2` and `pad_of = {0, 1}`. Pad 1 drops (or
  RPCS3 reports it late) during the countdown. `choose_players` writes `pad_of[0] = 1` and returns 1, which is not
  more than `players`, so no restart happens. `pad_of` is now `{1, 1}`: pad 2 drives both karts until pad 1 comes
  back. Similarly, a lower-numbered pad that connects late reorders the players: the person who was P1 becomes P2,
  with a different view and kart.
- Suggested fix: count the connected pads into a local array, and copy it into `pad_of` only when `start_race` is
  called.

### nit: the laps test drives karts only along the centre line
- Where: `tests/host/kart_laps_test.c`
- Failing scenario: the major above passes every current check, because `place` always uses `track_point_at(..., 0,
  ...)`. Add off-line paths, as in the fix above.

### nit: the audio error line still says `input:` (as reported)
- Where: `engine/ps3/extra/audio.c` (013, out of scope)
- Suggested fix: the backlog item the report already proposes.

## Round 2

Verdict: **APPROVE**. Every finding from round 1 is fixed or deferred by the triage, and I found no new blocker or
major. I reviewed the round-2 working tree: `race_update_progress` and the new `track_on_asphalt`, the off-line
cases in `kart_laps_test`, and `choose_players`, `join_players` and `start_race` in `main.c`. The deferred `input:`
prefix nit stays in the backlog.

### Lanes run again
- checks.sh: `PRIVATE_WORDS=/scratch/private-words.txt bash .pipeline/017-kart-racer/checks.sh` in the lanes container
  ends `ALL CHECKS PASSED`. That run includes the host, big-endian and ps3-emulator lanes, gcc UBSan, the
  `-mgeneral-regs-only` build and the regenerated replay.
- Native arm64 clang, built with `-fsanitize=address,undefined,integer` (unsigned wrap excluded):
  - `kart_replay_test`: all passed;
  - `kart_laps_test`: 47 checks, 0 failed;
  - `kart_track_test`: 19 checks, 0 failed.
- `tools/kart-replay.py` with `HOST_CC=cc` on arm64: byte-identical to the committed headers. The hash is unchanged,
  `918beea687f5881f`.

### Cut and resync probes (the round-2 code, with harnesses that drive the real `race.c` and `track.c`)
- **Round 1's lost-tracker cuts are fixed.** I re-ran 9 to 14, 10 to 14, 6 to 14, 5 to 15, 1 to 15 and 8 to 18.
  - In each, the tracker lands on the segment the kart reached (14, 15 or 18).
  - No asphalt is ever flagged as grass (round 1 had up to 243 units).
  - Each cut gains nothing: 9 to 14 ends at quarter 2 with checkpoint 1, so the next crossing counts no lap.
- **New sweep of 2694 straight cuts.** Each cut runs from one point on the centre line to another, sampled every 4
  units (20 units of track to half a lap apart, chord up to 70 units), then follows the centre line on through the
  line. Results:
  - Throughout, `on_track` agrees with the whole-track check at every step on the centre line.
  - No credited cut saves time even under a generous grass model: an average of 15 units/s on the grass, more than
    the 8 units/s cap.
  - The credited cut that saves the most distance is 120 units of track for a 51-unit chord (d 202 to 322). The
    local window follows it in order, as in round 1, so the resync is not involved, and it is about 1.4 s slower
    than driving.
  - A separate estimate over every pair of points on the track found only one cut that might save time, from d 193
    to d 347. It crosses the quarter-2 checkpoint at 313, so with the resync it loses the lap.
- **The resync cannot jump across the infield.**
  - It runs only when the kart is on some segment's asphalt (`track_on_asphalt`, within `half_width`).
  - `track_init` keeps segments that share no point more than 16 units apart (21.5 at the closest) and the asphalt
    is 12 wide, so the asphalt the kart is on belongs to one place on the track.
  - A resync sets only `seg`, `dist` and `quarter`: no checkpoint and no lap.
  - A kart left in a quarter above its checkpoint count ranks as behind the line. That is the right outcome for a
    lap it will not get credit for.

### Pads (`apps/kart/source/main.c`)
- `pad_of` is now written only in `start_race`.
- `join_players` keeps the current players' pads in order and appends newly connected pads after them. I walked
  through these cases:
  - A pad drops with 2 or more players: nothing changes.
  - The single player's pad drops: nothing happens, unless another pad connects and takes over player 1.
  - The pad 1 stand-in is replaced by the first pad to connect.
  - A late lower-numbered pad is added after the existing players instead of reordering them.
  - `n` is bounded by `RACE_MAX_KARTS`.
- The round-1 minor is fixed.

### Findings (round 2)
- None at blocker, major or minor level.
- The `input:` audio prefix nit stays deferred by the triage.
- The owner's checks still have a gap: four controllers and the real PS3 are not done. That keeps the ticket In
  review but does not affect this verdict.
