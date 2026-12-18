---
round: 1
decision: close
---
# Triage, round 1

The adversary approved round 1 (`03-review.md`): no blocker or major; 300,000 hostile packs fuzzed under ASan and
UBSan with none out of range; checks.sh ALL CHECKS PASSED. The RPCS3 check on the owner's Mac passed (report: the
example pack found, Blaze picked and raced with its kart and HUD portrait).

| Finding | Severity | Decision |
|---|---|---|
| A pad that disconnects during the select before confirming blocks the start | minor | Deferred (backlog): drop or auto-ready disconnected players |
| `docs/packs.md` states the XMB behaviour of GD packages as fact | minor | Fixed at close: worded as expected, with what RPCS3 showed |
| `make-pack.py` follows symlinks out of the folder | nit | Deferred (backlog) |
| RSX memory not returned when a pack fails mid-upload | nit | Deferred (backlog) |
| Normals and UVs not checked for NaN | nit | Deferred (backlog) |
| `docs/asset-converter.md` "no PS3 program loads these files" | nit | Fixed at close |

## Usage
- Rounds used: 1 of 3.
- Notes on quota cost: one plan review, one implementation (resumed once after the session ended), one code review,
  one RPCS3 session on the Mac.
