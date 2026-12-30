# Triage

The review approves: 0 blockers, 0 majors, 3 minors, 5 nits. No new round; small fixes, then the complete run.

| Finding | Decision |
|---|---|
| Left on EASY gives HARD | Accepted. The row stops at both ends, as in the kart racer |
| A match can last 20 minutes and more | Accepted for the docs. Fewer rounds for a win is a change of the rules: backlog, after the owner's play |
| Three faults in when the level is saved pass every test | Accepted for the one that a player would notice: `kept` not updated |
| A file `01` means HARD | Rejected. The game never writes such a file |
| After a failed save the choice is not tried again | Rejected. MUSIC does the same, and the game goes on |
| The limit of 40 % for EASY against p6 is inside the noise | No change. The seed is fixed, so it does not flicker; who changes the table measures again |
| No test compares EASY or NORMAL with two computers on one side | Backlog |
| The time of the new host test | No change. The margin is about 2 |

## Fix plan
1. `setup_menu` in `capture.patch`: the CPU row stops at EASY and at HARD, without a sound there. Both arrows may stay.
2. The scripts that go left from EASY to HARD (`xlat_capture_match/script.h`, `count.c`) go right twice. Make only the expected lines again that this changes, and give the reason in the report.
3. `xlat_capture`, third start: play two matches with two choices, so that a level that is not saved the second time fails the test.
4. `docs/capture.md`: one or two sentences on the ends of the row and on how long an even match can last.
5. The owner's checks in `01-plan.md` and `02-impl-report.md`: the row stops at its ends; an even match can last a quarter of an hour or more.
