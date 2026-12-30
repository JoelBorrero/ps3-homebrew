---
verdict: APPROVE
round: 1
---
# Code review

**No way was found in which the game hangs, gets stuck, or plays at another strength than the menu says.** 0 blockers, 0 majors, 3 minors, 5 nits.

"Measured" is mine, with my own seeds: native on the Mac with the committed program, or with the real `main.c`, `scene.c`, `cpu.c` and rules on a small stand-in for SDL2. A model is not a person.

## Lanes run again
Single tests in the lanes container with 3 processors. The three switch-host tests and the host tests ran side by side.
- host: `bash tools/host-lane.sh tests/host/capture_levels tests/host/capture_music_test.c` - 2 passed, 0 failed, 60 s for both.
- switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh tests/switch-host/<test>` - `xlat_capture`, `xlat_capture_match` and `xlat_capture_replays` passed, 1 each, 0 failed (135, 134 and 89 s).
- switch-ps3-emulator: `PS3_TIMEOUT=300 PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh tests/switch-ps3-emulator/<test>`, one after the other - `capture_frames` and `capture_replays` passed, 1 each, 0 failed (12 and 5.5 minutes, nearly all of it building). 300 s is the limit that `tools/checks.sh` uses, not the lane's own 60.
- Not run: `checks.sh`, its count program, and the replays and matches on a big-endian CPU. Those results are the report's.

## Plan conformance
- Acceptance criteria met / missed: none missed. Open are those that only the complete run shows again (big-endian, speed).
- Out-of-scope changes: none. All changed files are in the plan's list; `third_party/`, `translator/` and `apps/` are unchanged.
- Owner's checks: empty, so the ticket stays In review. That does not block the verdict.

## Findings
### [minor] Left on EASY gives HARD
- Where: `ports/capture/capture.patch`, `setup_menu` in `core/game.c`: `(g->skill + SKILL_COUNT - step) % SKILL_COUNT`
- Failing scenario, played on the real `main.c`: first start, EASY is preset. A player who wants it easier presses left once and START. The match is on HARD, and `capture-level` holds 0, so the next start is HARD too. Against HARD the model p3 wins
  1 of 951 rounds. The word HARD does show in the menu.
- Which is better: **stop at both ends.** STAGE, PLAYERS and TEAMS have no better or worse end, so going round is right there. CPU has an order, its preset is at one end, and 058 took the same trap out of the kart racer three days ago.
- Suggested fix, tried natively for all four kept states: return when `g->skill - step` is under 0 or not under `SKILL_COUNT`. Then left on EASY stays EASY and makes no sound.
- What it costs: about 3 lines in the patch. `xlat_capture_match/script.h` (150) and `count.c` (160) go left from EASY to HARD, so each needs two presses to the right; the sound's hash of `xlat_capture_match` is then made again.
  `xlat_capture` only goes right, and stays. `title_row` still draws both arrows at an end; hiding one is optional and would change picture hashes.

### [minor] A match on EASY or NORMAL can last 20 minutes and more, and no document says so
- Where: `docs/capture.md:71`; the table there and in the report counts rounds of matches that are cut off after ten minutes
- Failing scenario, measured with 10 matches a stage from seed 60000 and a limit of 60 minutes instead of 10. Mean minutes until somebody has three rounds:

  | Pair | Arena | Desert | Snow | Lava | Sky | Factory |
  |---|---|---|---|---|---|---|
  | HARD - p3 | 4 | 5 | 6 | 3 | 13 | 4 |
  | EASY - p3 | 9 | 9 | 13 | 17 | 35 | 12 |
  | EASY - p6 | 23 | 27 | 16 | 24 | 56, 7 of 10 not over | 19 |
  | NORMAL - p3 | 30 | 25 | 8 | 19 | 59, 9 of 10 not over | 16 |

  In 240 matches of EASY against p6 that end after ten minutes, 231 had no winner. The owner's last log was 90 seconds of play; "a new player can win the first match" may take them a quarter of an hour or more.
- It is no bug: the rules are upstream's, and two equal sides take each other's flags back. A person may be much faster or slower than the models.
- Suggested fix: one sentence in `docs/capture.md`, and the coordinator tells the owner before the test. The checklist already asks how long each match took. If it is too long, fewer rounds for a win is a change of the rules, so for the backlog.

### [minor] Three faults in when the level is saved pass every test
- Where: `ports/capture/main.c`, `if (menu && !g.title && g.skill != kept) keep_skill(kept = g.skill);`; `tests/switch-host/xlat_capture/main.c`, `level_kept`
- Failing scenario: with `keep_skill(g.skill)`, where `kept` is not updated, `xlat_capture` passes. A player on EASY plays a match on NORMAL, goes back to EASY and plays again: EASY is not saved, and the next start says NORMAL.
  A save at each press, and a save at every match's start, pass too (the report names the first). Those two only cost time on the disk.
- The code is right today: that same way through the menus ends with a 2 in the file, after two saves.
- Suggested fix: the third start could play two matches with two choices. For the backlog if no other round comes.

### [nit] A file that starts with 0 or 1 and goes on is not EASY
- `ports/capture/main.c`, `kept_skill` reads one character. A file `01` means HARD; plan and `docs/capture.md` say that everything else is EASY. The game never writes such a file, and `saves.h` leaves the whole old or the whole new one.

### [nit] After a failed save the choice is not tried again
- `kept` takes the new value also when `fopen` fails. With a full disk that is freed later, the choice is lost at the next start unless it is changed again. The game goes on, as the plan says. MUSIC does the same.

### [nit] The limit of 40% for EASY against p6 is inside the noise
- `checks.sh`, `share E6 40 100`. My seeds 11000, 22000, 33000 and 44000 give 46, 38, 49 and 50%. The check has a fixed seed (48%), so it does not flicker. But the next small change of the table can fail it by chance; 35 would say the same.

### [nit] No test compares EASY or NORMAL with two computers on one side
- `tests/host/capture_levels/program/matches.c` always has two players. With `cpu_play` stopping after place 2 it prints the same lines, and `xlat_capture` too, as its one computer is player 2. `xlat_capture_match` has two computers on one side, but on HARD.
  Two computers in one picture are covered on EASY, against each other, by the pair with a place given away. My random runs had up to three, without an error.

### [nit] The time of the new host test
- `generate.sh` has 120 s. It and the music test took 60 s together beside three other tests, on a Mac that also ran another ticket's container. The matches are 3 s of that natively, with 2 MB of memory; the rest is building and emulating x86-64. Enough, but the margin is about 2, not 10.

## The questions of the task
- **Every way through the game.** Random presses with address and undefined-behaviour checks: 24 seeds, 7.9 million pictures, 818 matches started, 1,961 changes of the level, 1,788 of the stage, 25,285 times a pad pulled out or put back.
  In every picture of play the strength was the one that the menu showed last. The level changed only in its row. After each START the file held what was played. 1,375 times all pads but one were taken away in a random state, and that one pad always got into play within 20 s.
  The only message is an old one: a shift of a negative number, upstream's `game.c:104`, not changed here.
- **Every kept state by hand:** no file, 0, 1, 2, x, 01 and an empty file, each with 0 to 3 presses right and one left; a stage change after the choice, pause, RESTART, QUIT TO TITLE, back to the title with Circle, a quit in the menu (not saved, as documented), no disk. One press is one step.
- **`seen`.** The static copy is safe. `bot_input` uses it only until it returns, and `Bot` holds indexes and no pointers. Each bot fills it anew: a planted copy shared by two bots in one picture changes 12 lines.
  A flag that is not seen counts as at home, where an own flag is no target, so its position is never used. It may kick the thief as any other enemy, near its home also as a guard. When the flag is dropped it sees it at once; the next theft starts a new wait.
- **The counters.** `unseen` is at most 5,400 of 65,535 and has a place for each of the 6 flags; `settle` at most 66 of 255. A new round and RESTART send the flags home, which clears `unseen` at the first picture of play. A match from the menu starts the bots over. `misses` may live through a RESTART, which does no harm; on HARD it can wrap round, and is not read.
- **The order of the random numbers** is fixed: each draw stands in a statement of its own or before `&&`.
- **HARD is upstream's:** 168 more matches with seed 77000, 84 with a place given away, print the same lines with upstream's own files.
- **407 s of standing, 16 falls.** 40 matches a stage against p3 or p6, about 110 hours of play: EASY never stood over 5 s, NORMAL twice, 7 s at most. In my other matches against a model the longest was 10 s, once.
  Five falls in a row at one ledge come at most about twice an hour, on Sky, Lava, Arena and Desert; eight at most once in 6 hours; twelve never. A person will not take that for broken. No remedy now: any rule against the block of two computers would change upstream's code there. For the backlog.
- **Strength**, 14 matches a stage, seeds 11000, 22000, 33000, 44000. The other side wins: EASY - p3 85, 84, 88, 90%; EASY - p6 46, 38, 49, 50%; NORMAL - p3 23, 20, 14, 15%; HARD - p3 0%; EASY - NORMAL 95 to 98%; NORMAL - HARD 99 to 100%.
  p6 wins rounds against EASY on every stage: 28% on Snow, 38% on Factory, 55 to 59% on Lava, Desert and Arena, and 8 of 13 on Sky. NORMAL is a real step: who wins nearly always on EASY wins a fifth there. For a p6 it would be a wall, and there is nothing between them. The owner's play decides, and it is one line.
- **Watched:** a strip of 12 pictures over 8 s against p3, on all seven stages for EASY and NORMAL, from picture 2400. The computer moves in nearly all of them, falls back to a lower ledge and tries again, loses a flag to a kick and carries on. It looks clumsy, not broken.
- **The changed hashes** fit their reasons: the menu pictures have the new row, 330 to 865 show other play (behind the dimmed screens too), and 1, 150 and 880 are unchanged. The match on HARD keeps its three pictures of play.
- **`capture_frames`.** It passed with 3 processors and the limit of 300 s that the complete run has. I did not time the run apart from the build, so whether it is only the 2 processors stays open. The report's five runs in turns, 52 to 59 s for the base and 53 to 59 s for this version, say that it is not this ticket. A single lane run with the limit of 60 s can fail on a busy Mac; use `PS3_TIMEOUT=300` there too.
- **`checks.sh`.** Not started. By the report it takes 8 minutes alone. The 49 speed runs could be fewer: NORMAL and EASY run the same code. I would keep them: they are part of 8 minutes in a run of over half an hour.
- **Size.** Nothing in the patch, the tests or the docs is without a use.

## Planted faults
Mine, different from the report's. Native ones are lines of `capture_levels.expected` that change; the others are `xlat_capture`.

| Fault | Found by |
|---|---|
| Longer pause also on the way to a platform | `capture_levels`, 7 lines |
| Longer pause also when it stands on a platform | `capture_levels`, 7 lines |
| EASY misses 35, not 70, of 100 into the goal | `capture_levels`, 25 lines |
| A lost flag that is placed is seen at once | `capture_levels`, 29 lines |
| The thief still counts as a carrier | `capture_levels`, 30 lines |
| `unseen` is not cleared when the flag is home | `capture_levels`, 30 lines |
| One copy a picture for all bots | `capture_levels`, 12 lines |
| Three misses in a row, not two | `capture_levels`, 44 lines |
| Longest pause 59, not 60 | `capture_levels`, 44 lines |
| The kept level is read again after a stage change | `xlat_capture`, 9 lines |
| Left makes it harder and right easier | `xlat_capture`, 22 lines |
| The menu's words NORMAL and EASY swapped | `xlat_capture`, 8 pictures |
| `cpu_play` stops after place 2 | not by `capture_levels` or `xlat_capture`; `xlat_capture_match` was not tried |
| `kept` is not updated after a save | **nothing** |
| Saved at each press | **nothing** |
| Saved at every match's start | **nothing** |

## Still open
- The one complete run of `checks.sh`, with the big-endian CPU, the speed and the package.
- The owner's play, in RPCS3 and on the PS3.
- How long `capture_frames` runs with 3 or more processors.
