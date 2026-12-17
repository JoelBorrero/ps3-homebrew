---
decision: close
round: 1
---
# 012 triage

Review verdict: APPROVE, 3 nits, no blocker, major or minor.

| # | Finding | Decision | Why |
|---|---|---|---|
| 1 | The scene is written twice (`apps/sprites/source/scene.c`, `tools/sprites-reference.py`); nothing compares them | Deferred (`backlog.md`) | The owner's screenshot check catches a mismatch; 014's asset converter can generate both from one description |
| 2 | Block-centre samples would pass a picture shifted by one pixel | Deferred (`backlog.md`) | A whole-scene shift is harmless for this ticket; edge samples belong with a tighter check later |
| 3 | `average_us` divides by the time-base frequency without checking for 0 | Rejected | The PS3 and RPCS3 always report a non-zero frequency; the line is recorded only, never a gate |

Next: close after the owner's checks (RPCS3 on the Mac).
