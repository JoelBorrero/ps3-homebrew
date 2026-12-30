---
verdict: APPROVE
round: 1
---
# Code review

A match cannot hang, lose or give away points, or name a wrong winner in anything I tried, and one press does not end it. 0 blockers, 0 majors, 2 minors, 5 nits.

## Lanes run again
In the lanes container with 3 processors, only the tests of changed files. The Mac was very busy with other work (load up to 570), so the times are high.
- host: `bash tools/host-lane.sh tests/host/hydra_rules tests/host/hydra_match` - 2 passed, 0 failed (23 s with the generated files).
- switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh tests/switch-host/xlat_hydra` - 1 passed, 0 failed (1 min 26 s).
- switch-ps3-emulator: `PS3_TIMEOUT=300 PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh tests/switch-ps3-emulator/hydra_frames` - 1 passed, 0 failed.
  **The program itself took 219 s of its 300**, inside 060's 186 to 272 s. The whole call took 17 min 19 s, nearly all of it the build on the busy Mac.
- `ticket_after`: not run by me. The implementer's log says 3 min 25 s, with one failure that was mended and run again alone.

Open: the one complete run of `tools/checks.sh`, and with it `ticket_after` as a whole on the final code. The other tests of the lanes were not run.

## Plan conformance
- Acceptance criteria met / missed: none missed in what I ran. The speed check and the package's icon rest on the implementer's logs. I compared the icon in their unpacked package with the committed file: equal.
- Out-of-scope changes: none. The deviations in the report are sound.
- Owner's checks: open. They keep the ticket In review and do not block the verdict.

## How the match was attacked
**Random presses**, natively, the real `main.c` with the address and undefined-behaviour sanitizers: 30 seeds, 4.5 million pictures, 1,989 rounds, 373 whole matches of 1, 3 and 5 rounds, 29,201 controllers pulled out, 8 controllers, half of
the seeds with several presses in one picture, some without a sound device or with one that stops. Many rounds were moved close to their end to save time. After each picture an own model compared:
- the points, the round and the length; that points change only at a round's end, and scores never on a board or in a pause;
- that a match ends only by two equal presses in a row, and a board is left only after its waiting time and by a button that it names;
- that a pulled controller pauses the round and is named, no stranger takes a named head, and nothing is named outside a round or board;
- `person_won` at each end, the winners' grin, and each sign's pixels against all other signs (a stale one would show).

207 times all controllers were taken out, four put back, and START and Cross had to lead to the next last board: always.
Two faults of my own model came up and were mended there: "THE MATCH" takes START only, and SELECT, SELECT, START within one picture is a new match. The stopped seeds were run again to their end.
The model sees faults: 5 of 5 planted ones were found (`out` kept in the menu, stale `person_won`, one press ends, a stranger takes the head, a stale sign).

**By hand:** a pull in the same picture as the press that begins a round, and in each of the last pictures before the end; a pull in the picture in which START goes on; four back in the order 3, 4, 1, 2; SELECT, a pull, SELECT; the board's Circle, a joining player, 3,000 pictures, Circle;
a pull at a board, then the menu, HOW TO PLAY and a new match. Heads, points and names were right each time.

**The cut:** 108,297 random cuts (pause, MUSIC, tune, jumps) with sanitizers: the first sample is always the last one, the tune's counter never moves, nothing clips, the largest step is 8,238 (the tune's own reach 8,249), silent after 15.3 ms. All writes to `music` are under the lock.

**The pictures:** I looked at all 39 of `hydra_match`, and at my own: points of -120 to 594, three winners with P and CPU, the curtain going up, play and swaps with four people, and play in simulated deuteranopia and protanopia. The marks can be told apart on notes, necks and signs. The icon is the title's scene, with no text inside the file.

## Findings
### [minor] When all four players' controllers are out, a fifth person can do nothing
- Where: `ports/hydra/main.c:766-771`
- Failing scenario: four people play and all four controllers go off. Controller 5, 6, 7 or 8 is connected and presses Cross, START and SELECT: no head, the pause stays, and SELECT does not end the match. The same on a board. It goes on when one of the four numbers is back (tried).
  The report names it. It needs four pulls at once and a number above 4, so it does not block.
- Suggested fix: when nobody plays, START of an unnamed controller frees the named heads, as START of a player does.

### [minor] Faults that no test sees
- Where: `tests/host/hydra_match/main.c:431`, `:469`, `:609`
- Failing scenario: I planted 27 faults of my own. `hydra_match` caught 16. Of the other 11, two change nothing that can happen in play, and the short script catches two (no cut when the tune changes; a mark on a head that is down in a swap). The other seven (six rows) pass. The short script was run with the last one only; it never reaches a board or a second match, so it cannot see the others:

  | Fault | What a player would see |
  |---|---|
  | `to_who` does not clear `out` (`main.c:697`) | a new match begins with a pause that names somebody of the old one |
  | `person_won` keeps an old "P2" (`main.c:743`) | a computer's head is called P2 on the board |
  | a controller with the head's own number cannot take the named head (`main.c:766`) | the plan's m9: only "the one it had" is tested |
  | the board of all points also after round 1 (`main.c:544`) | the same board twice, 2.3 s more |
  | no jingle for the match's winner; the menus' tune comes too early (`main.c:915-916`) | the winner's sound is missing or cut |
  | `music.last` holds the effects too (`main.c:129`) | a click when a pause comes in a bite; the short script passes too |

  The code is right in all of them today.
- Suggested fix: the first four are a few lines in existing cases. For example `pulled-at-a-board`: Circle twice, then START, and `!round_paused()`.

### [nit] `hydra_match` can pass 10 s on a very busy machine
- Where: `tools/host-lane.sh` (its limit), `tests/host/hydra_match/main.c`
- Alone it takes 2.3 s in the container and 1.0 s on the Mac (2.9 s at a load of 380). With 9 busy loops beside it on 3 processors it took 15.0 s. The complete run gives it 60 s, so only a lane started by hand beside such work can fail.

### [nit] "AFTER 2 OF 3" shows the match, and the heads still show the round
- Where: `ports/hydra/main.c:907`
- In the test's own picture `after-2` P2 leads with a star, and P1 grins. The last board does change the grin. Ask the owner whether it confuses.

### [nit] Two people's presses count as the two presses
- Where: `ports/hydra/main.c:786`
- SELECT of P1 and P2, also in the same picture, ends the match. The plan says "two presses", so this conforms.

### [nit] Four characters do not fit on the board
- Where: `ports/hydra/main.c:613-615`
- -120 runs over the board's right edge. I set those points by hand; the lowest in my random rounds was -1. No change needed.

### [nit] The report's time of `hydra_frames`
- Where: `02-impl-report.md`, "Known gaps"
- It is known now: 219 s. The 300 s leave room for about a third more, so the script should not grow.

## The size
`hydra_match` is 700 lines and its SDL2 415. I found nothing in it that is not used. It proves the screens, the points and the controllers of the real `main.c`; it does not prove the runtime's drawing, the PS3's sound or its controller numbers.
Docs: `docs/hydra.md` and the README agree with the code where I compared them (buttons, waits, who takes which head, the last round).

## Not done
A real PS3, sound by ear, a TV, and a person with a red-green weakness.
