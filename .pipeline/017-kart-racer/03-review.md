---
verdict: CHANGES_REQUESTED
round: 1
---
# Code review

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
