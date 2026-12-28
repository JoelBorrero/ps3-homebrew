---
status: done
base_sha: 0aa44bb
rounds: 1 of 3
---
# 049: A second track, and a choice of track

**Goal:** the kart racer has two original tracks, and the players choose one before the race.

## What changed
- **COPPER QUARRY**, an old quarry at dusk: a straight, one long fast bend, a tight right-left, a sweep, and a tight left-right on the way home. A lap is 740 units and takes a
  scripted driver 22.6 s; the first track, now named HAYFIELD, has 627 units and 18.7 s.
- **Triangle in the driver select** goes to the next track, for all players. The select shows its name and a small map. A player who has confirmed cannot change it. After a
  race the same track stays chosen.
- **The rivals** race on both tracks with the same level table, and pass each other as often.
- HAYFIELD is byte for byte as before, and so are the race's rules, the replay and the older hashes.

## Decisions
- Every track has 24 points: a third one is a row of points, a name and a row of colours. Both tracks are built at the start, each in its own vertex buffer.
- The rule for the choice is `lineup_next_track` in `lineup.c`, where the host can test it.
- Below 340 pixels of height (480p and 576p with 2 to 4 views) the select has no map.
- No cut across the grass or sand beats the road (`kart_cuts_test`, about 3,200 cuts). One over the first tight part of COPPER QUARRY counts as a lap, but costs time.

## Deferred (backlog, "From 049")
- Things beside the road, slow players who are cut off more often on the longer lap, and `main.c`'s drawing, which no lane sees.

## Lanes and results
- `tools/checks.sh 049-second-track`, complete, ended ALL CHECKS PASSED in 18 minutes: host 63 passed, big-endian 43, ps3-emulator 3 (the kart racer's), 0 failed. The other 11
  emulator tests and the switch lanes were not run: none reads a changed file.
- Not tested: the pictures on a real screen, real pads, the frame time, a real PS3.

## Owner's checks and results
Open at the close, as in 044. Handed over 2026-12-25: Kart Racer 01.03. RPCS3 with the keyboard is enough for 1 to 4.
1. In the select, Triangle changes the track, and the name and the map can be read:
2. One race on COPPER QUARRY: does it feel different, are the two tight parts fun or too hard, is the rest dull: driven for one lap and a part of the second, nothing said about it (2026-12-28, 01.05, RPCS3).
3. The road, the kerbs, all four karts with their dark tyres, and the text can be seen well:
4. After the race the same track is chosen; HAYFIELD looks and drives as before; the frame time on both:
5. Real PS3 (HEN), one race on the new track:

## Plan doc update
The online doc gets the same changes as `docs/plan.md`: this ticket's row and "Where we are".
