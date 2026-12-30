---
status: done
base_sha: 33bab78
rounds: 1 of 3
---
# 059: The computer's strength in Capture the Flag

**Goal:** a new player can win against the computer, and who wants today's opponent can still have it.

## Why
The owner played 01.02 on 2026-12-28: the game and its sound are good, but the computer is hard, because it almost never falls when it climbs.

## What changed
- **A fourth row in the match menu, CPU:** EASY, NORMAL or HARD, for all computer players on both sides. EASY is preset. The row stops at both ends, and the choice is kept in a file when a match starts.
- **EASY and NORMAL miss jumps**, wait longer before some of them, and notice late that their flag was taken. HARD is upstream's computer, bit for bit.
- All of it is in `ports/capture/capture.patch` and `ports/capture/main.c`; `third_party/`, `translator/` and `apps/`' programs are unchanged.
- New test `tests/host/capture_levels`: matches on each level, and HARD against upstream's own `bot.c`.

## Decisions
- The models of a player are HARD with late hands: 0 to 3 pictures (p3) or 0 to 6 (p6). Over six seeds p3 wins 84 to 89 % of the rounds on EASY, 17 to 25 % on NORMAL and none on HARD; p6 wins 43 to 52 % on EASY. They put the levels in order and do not say how often a person wins.
- At most two deliberate misses in a row. A setting with longer pauses was as strong and stood still for 30 % of the time, so it was not taken.
- The rules stay upstream's: three rounds win. An even match took the models 16 to 30 minutes on most stages, and most on Sky were not over after an hour.

## Deferred (backlog, "From 059")
- Shorter matches, a way out when two computers block each other, and a test with two computers on one side below HARD.

## Lanes and results
- `tools/checks.sh 059-capture-levels`, complete, ended ALL CHECKS PASSED after 47 minutes on d421ed5, on the first try: host 70 passed, switch-host 18, switch-ps3-emulator 15, tools' tests 4 of 4, 0 failed.
  big-endian and ps3-emulator were not run as lanes: they compile no changed file. The ticket's own check plays the 33 recorded matches on a big-endian CPU.
- Estimated speed: at most 14.5 ms for the slowest picture, 3.5 to 4.7 ms in play.
- The review sent random presses through 7.9 million pictures of the real program: no hang, and never another strength than the menu's.
- Not tested: a real PS3, and a person against EASY and NORMAL.

## Owner's checks and results
Open at the close. Handed over 2026-12-30: Capture the Flag 01.03. RPCS3 with the keyboard is enough for all but the last.
1. The match menu has CPU with EASY, and all rows are easy to read. Left on EASY stays EASY:
2. One match on EASY, one on NORMAL. Can you win on EASY? Is NORMAL a good fight? How long did each take?
3. Does the computer look like a player who makes mistakes? Look for standing still, the same jump again and again, and falling without end:
4. One match on Sky and one on Factory on EASY: the computer scores there too:
5. Choose NORMAL, start a match, leave the game, start it again: it still says NORMAL:
6. On the PS3 the same, with two or more controllers:

## Plan doc update
The online doc gets the same changes as `docs/plan.md`: this ticket's row and "Where we are".
