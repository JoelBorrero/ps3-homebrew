---
round: 1
decision: close
---
# Triage, round 1

The implementation hit a hang in the emulator lane (`kart_frames`, 9 of 12 runs). The main session confirmed on the
owner's Mac that the same build finished, added `engine/ps3/video.c` to scope and had the cause fixed in a fix round
(a missing `rsxFlushBuffer` before `gcmSetFlip`; 10 of 10 runs after). The adversary then approved (`03-review.md`):
no blocker or major; checks.sh ALL CHECKS PASSED; `kart_frames` 9 of 9 more; Mac and container outputs identical.

| Finding | Severity | Decision |
|---|---|---|
| Colour rule implemented looser than the triage's text | minor | Accepted; plan triage corrected at close (Dulce/Vera 83.0 RGB, 22.5 degrees) |
| `engine/ps3/video.c` not recorded in the plan | minor | Fixed at close: triage line added |
| `docs/drivers.md` ban on rock creatures named after minerals catches Basalt | minor | Fixed at close |
| Bolt's key bow reads a bit like goggles; Basalt's crystals dark from behind; pennant counts as antenna | nit | Deferred to the owner's eye (backlog) |

## Usage
- Rounds used: 1 of 3 (with one fix round for the lane hang before review).
- Notes on quota cost: one plan review, one implementation plus a fix round, one code review, two RPCS3 sessions.
