---
round: 2
decision: close
---
# 033 triage, round 2

Review: `03-review.md`, APPROVE (round 2). The round-1 major is fixed at the root: `pthread.c:366` declares `self`
`volatile`, and the `-Wclobbered` pragma is gone. Both minors are documented as limits in `docs/translator.md`, and
the `runtime.c:9` nit is wrapped. checks.sh passed once in round 2 (449 s; RPCS3 runs 59, 58 and 58 s).

The owner's store-buffering run on a real PS3 is optional and does not block closing (plan, "Checks for the
owner"). It moves to the backlog.

Round 1, accepted as findings: `__lv2ppu__` instead of `__PPU__` (the plan was amended), and the `noreturn`
redeclaration of `longjmp`.
