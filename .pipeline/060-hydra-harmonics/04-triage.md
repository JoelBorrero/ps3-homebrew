# Triage

The review approves: 0 blockers, 0 majors, 4 minors, 8 nits. No new round. The first minor is mended now all the same, because every player who keeps the beat would meet it.

| Finding | Decision |
|---|---|
| A press on the beat is lost while the head chews the note before | Accepted, and mended in the game: see 1 |
| Nothing checks who wins, or what the result shows | Accepted |
| The left stick does not change the computer's level | Accepted: the document is corrected |
| `ticket_after` builds the package a second time | Accepted |
| A freed note would not be seen again | Accepted: the sanitizers in `ticket_after`, if the container's GCC has them |
| The rules test's notes are not as wide as the game's | Accepted, as the rounds are made again anyway |
| HOW TO PLAY does not say when to bite | Accepted |
| An empty line in "Cost" | Accepted |
| No test of a fifth controller, the stick downwards, HARD's text | Backlog |
| Two controllers pulled out in one picture | Backlog |
| The tune stops in one sample | Backlog, if the owner hears a click |
| The limit of 7.0 ms has 1 % left | No change. It is exact; who changes the tune or the drawing measures again |

## Fix plan
1. **Chewing.** Once the note is eaten and its points are counted, a new press ends the chewing and starts the next bite. A miss and a stun last as long as before, so that pressing all the time does not pay. Same rule for people and computers.
   Criterion: in the fast part, notes for one head on neighbouring beats: a press up to 6 steps before or after each heard beat bites both. The levels stay inside decision 9's targets; if not, only `bot_levels` changes.
   Measure a player who presses all the time before and after: no better than before by more than a few percent.
   If this needs more than a small change of the patch, stop, leave it out, say so in `docs/hydra.md`, and report why.
2. The rules test: set scores, also equal ones and ones below 0, and ask who wins. The count program: the hash of the whole result board of one round.
3. The rules test's note pictures as wide as the game's.
4. `ticket_after`: the second package build goes; the x86-64 rules also run with the address and undefined-behaviour sanitizers.
5. HOW TO PLAY says when to bite: at the lips, on the beat.
6. `docs/hydra.md`: the stick, the press window with the new rule, the empty line, the numbers that change. The plan and the report where they say otherwise.
7. Then make the expected lines again that this changes, look at the pictures first, and give the reason for each.
