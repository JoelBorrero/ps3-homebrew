---
decision: close-after-owner-checks
round: 1
---
# 015 triage

Review verdict: APPROVE, 2 nits, no blocker, major or minor.

| # | Finding | Decision | Why |
|---|---|---|---|
| 1 | Aspect is frame width / height, so 960x1080 and 480/576 on a 16:9 TV look stretched (`apps/basics3d/source/main.c`) | Deferred (`backlog.md`) | 720p is the default and what RPCS3 and the target use; display aspect belongs to the engine's video module later |
| 2 | An unlit pyramid face is within tolerance of the background (`tools/basics3d-reference.py`) | Deferred (`backlog.md`) | No such face has a sample in this scene; `make` should assert it when the scene changes |
