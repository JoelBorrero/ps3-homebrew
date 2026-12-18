---
round: 1
decision: fix
---
# Triage

| Finding | Severity | Decision (accept/reject/defer) | Reason |
|---|---|---|---|
| A kart that cuts across the infield keeps a stale segment and is slowed to grass speed on asphalt | major | accept | Fix as suggested: whole-track `on_track` for physics; resync the segment without checkpoints |
| Pads changing during the countdown rewrite `pad_of` (two players on one pad, reordering) | minor | accept | Count into a local array; copy to `pad_of` only in `start_race` |
| `kart_laps_test` only uses the centre line | nit | accept | Add off-line cases (the hairpin cut from point 9 to 14, and 1 to 15) |
| The audio error line says `input:` | nit | defer | Shared 013 code; already in the backlog |

## Fix plan (if decision = fix)
1. `game/kart`: physics decides `on_track` with a whole-track check (any segment within half the track width). When
   the kart is on the asphalt of a segment outside the tracker's ±2 window, move the tracker there without marking
   any checkpoint (segments that share no point are more than 16 apart and the track is 12 wide, so this cannot
   jump across the infield). No lap or checkpoint may be gained by a cut: the existing shortcut sweep must still
   hold.
2. `kart_laps_test`: off-line cases: the hairpin cut 9 to 14 and the cut 1 to 15 — after the cut, the kart on
   asphalt is not slowed (its `on_track` is true) and no lap or checkpoint is gained; then a normal lap still counts.
3. `apps/kart/source/main.c`: `choose_players` counts into a local array; `pad_of` changes only in `start_race`.
4. Regenerate `tests/kart/replay1.h` and `replay1_hash.h` with `tools/kart-replay.py` if the hash changes, and
   update `tests/ps3-emulator/kart_frames.expected`.
5. checks.sh must end ALL CHECKS PASSED; update 02-impl-report.md (round 2), keeping the owner's results section
   the main session added.

## Usage
- Rounds used: 1 of 3.

# Round 2
---
round: 2
decision: close
---
The adversary approved round 2 (`03-review.md`, Round 2): the off-line tracker and the countdown pads are fixed, no
cut gains a checkpoint or a lap (2694 cuts swept), and the replay hash is unchanged (`918beea687f5881f`), so the
round-1 RPCS3 replay result still holds for the logic. The `input:` audio prefix stays deferred (backlog).

## Usage
- Rounds used: 2 of 3.
- Notes on quota cost: one plan review, two implementation rounds, two code reviews, two RPCS3 sessions on the Mac.
