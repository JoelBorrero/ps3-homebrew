---
verdict: APPROVE
round: 1
---
# Code review

The game does not hang, crash or get stuck, and no point, round or match is lost or given away. 0 blockers, 0 majors, 4 minors, 8 nits.
"Measured" is mine, on copies in the scratch folder. The Mac was loaded all the time (load 9 to 30).

## Lanes run again
- host: `bash tools/host-lane.sh tests/host/mallard_rules tests/host/mallard_match`, one processor - 2 passed, 0 failed, 31 s with building.
- switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh tests/switch-host/xlat_mallard`, one processor - 1 passed, 0 failed, 95 s with its translation.
  `generate.sh --count` alone took 26 s with three processors. So its limit of 120 s has room.
- switch-ps3-emulator: **not run by me.** Another ticket's complete run had begun, and no emulator test may run beside it.
- The rules on a big-endian CPU (QEMU): the same lines. Natively with filled memory (`MallocPreScribble`): the same lines in both host tests.
- The 19 files of `romfs.sha256`: the same on ARM (clang) and x86-64 (GCC).
- Open: the one complete run of `checks.sh`, with the emulator lane, the package and the other tests. The owner's play.

My count run overlapped the start of that other complete run by about three minutes, with three processors. It may have slowed that run.

## Plan conformance
- Acceptance criteria met / missed: met, as far as I ran them. Not checked by me: the picture and sound in RPCS3, its time, and the unpacked package.
- Out-of-scope changes: none. `ports/hydra`, `ports/libdragon`, `translator`, `engine` and Hydra's tests have no difference from the base.
- Upstream's 10 files are upstream's, byte for byte, by `upstream.blobs` and by the copy of the earlier probe.
- Owner's checks: open. They do not block the verdict.

## What I tried

**Random presses**, with the game's own `main.c`: 8 controllers that come and go, all out at once, buttons and sticks at random, all screens, 1, 3 and 5 rounds, with and without a sound device, at 60 and 59.94 pictures a second.
8.4 million pictures in play, 657 rounds and 105 matches to the end, 0.8 million of these pictures with the address and undefined-behaviour sanitizers. Checked after each picture, and never broken:
- No pad has two ducks. A round without people is paused. A round has 3,855 steps.
- The points grow by 2 for a snowman only, never before GO, in a pause or after TIME!. The match gets each round once, and the last one doubled.
- The right tune plays, and it is held exactly in a pause. Ducks stay in the park. Nothing is drawn from outside a sheet.

**Ducks in ducks**: 300 rounds with 0 to 4 people who walk at random and chase each other. The deepest overlap is 2 pixels, no duck got through another one. The longest overlap was 348 steps, while both pushed: each can walk away.
Nobody can hold another one for ever: a slapped duck cannot be slapped again for a second, and snowmen in the way can be slapped.

**Strength.** The report's table came out to the last digit. My own models see the park late, keep a target and go round what is in the way:

| My model, first place against three computers, 200 rounds | EASY | NORMAL | HARD |
|---|---|---|---|
| New: thinks 1 s, presses 0.5 s late, never runs | 34 % | 0 % | 0 % |
| Casual: 0.6 s, 0.33 s, never runs | 79 % | 0 % | 0 % |
| Plays often: 0.3 s, 0.17 s, runs | 100 % | 27 % | 0 % |
| The same three, tap 3 times a second all the time (100 rounds) | 2, 2, 7 % | 0 % | 0 % |
| The same three, tap 3 times a second near a snowman (100 rounds) | 21, 21, 49 % | 2, 1, 8 % | 0, 0, 2 % |

Aiming stays better than tapping. Somebody quite new may lose the first rounds on EASY (21 points to 24), and can win there. The step to NORMAL is large, as the plan says. Only the owner's play tells more.

**The miss.** It is free when the slap touches a snowman that somebody else has just broken or felled, a duck without points, or one that cannot be slapped yet. In the countdown it costs nothing. A snowman that fell is gone after 12 steps; who presses later pays.

**Sound**: 8 rounds each of four kinds, taken sample by sample. One sample of 46 million was clipped. At most 8 voices; a new sound cut an old one 47 times in all, with a step of at most 4,366 of 32,768.

**Speed**: the count gives the report's numbers again. My worst case, four people who never slap, so that the snowmen fill the park, and a pause near the end: 4.3 ms at most, 4.2 ms in play. The limit is 8 ms.

**Pictures**: I looked at all 51 of `mallard_match` and 14 of my own: corners, four ducks in one place, 60 snowmen, 100, 1,000 and 12,345 points. All can be read, but for the nits below. I compared a duck, the snowman and the park with upstream's: other drawings.
I could not listen to the tunes. Whether they recall another tune is the owner's check 4.

## Planted faults: 30 in copies, 27 caught by the two host tests

| Faults | Result |
|---|---|
| A touch without effect counts as a miss (duck; snowman); a slapped duck keeps its miss; computers walk before GO; fewer snowmen at the end; a wider park; slower run; `is_inside` without y; no sliding at corners; a snowman read after it is freed | caught (`mallard_rules`, and the last with the address sanitizer) |
| A named place is given away; a pad forgets its duck; the tune goes round at 59.94; buttons of the last board too early; who joins on a board stays CPU; a slap repeats; a slap of a pause counts; the menu keeps named players; a tune starts in its middle; a click at a cut; no sounds in MUSIC OFF; no pause for a pad pulled at a board; equal points do not share; a single round doubled; a level above HARD; a sign keeps its old name; a fixed seed | caught (`mallard_match`) |
| The computer stands still for the rest of a person's miss | **not caught**, see the third minor |
| The fast tune twice as loud; the sound of a hit for a fallen snowman | **not caught** by the host tests. I did not try `xlat_mallard`, which hashes the sound of a short game. It never reaches the fast tune |

## Findings

### [minor] Two people who press START start the round in a pause
- Where: `ports/mallard/main.c:643`, with `press_who` and `RESULT` above and below it
- Failing scenario: after a match the board says "START: AGAIN". Two players press START, the second one 6 pictures later. The first press begins the match, the second pauses it at step 6 (measured). The same on WHO PLAYS? and on a board between rounds. START again goes on, and nothing is lost. Hydra's code has the same order.
- Suggested fix: START does not pause in the first 30 steps of a round. A pad that is pulled out still does.

### [minor] Two people who press START skip HOW TO PLAY
- Where: `ports/mallard/main.c:636`
- Failing scenario: first start of the program, two players on WHO PLAYS?. Both press START, 6 pictures apart. HOW TO PLAY is there for 6 pictures, and the round begins (measured). New players have not read that a miss costs time. It does not come by itself again.
- Suggested fix: when it comes by itself, its buttons wait for about 30 pictures, as those of the boards do.

### [minor] A test says more than it checks
- Where: `tests/host/mallard_rules/main.c:201`
- Failing scenario: the comment says that a computer's duck which takes over does not go on with a person's miss. The code below it plays a round with computers only, so nobody takes over. With `simulate_input` returning there for ever, both tests stay green, and the duck of a player whose controller was pulled out in a miss stands still for the rest of the round.
- Suggested fix: miss with a person, set `port_human` to false, and check that the duck walks.

### [minor] Who joins pays for the computer's miss
- Where: `ports/mallard/mallard.patch:744` (`process_input`)
- Failing scenario: a computer's duck slaps, and the snowman is gone. In these 12 steps somebody joins and takes the duck. It shakes its head and stands for 24 steps, though this player has slapped nothing (measured). Rare, and 0.4 s.
- Suggested fix: a computer's slap counts as touched, for example `duck->slap_touched = !port_human[duck->id] || ...` in `duck_slap`.

### [nit] "A slap holds the feet" is true for people only
- Where: `docs/mallard.md:29`. The computer's ducks walk on in a slap: in 58 of 427 such steps in one round on EASY. The code is upstream's, and the levels are measured with it. Only the sentence is wrong.

### [nit] The name is cut at the right edge
- Where: `ports/mallard/main.c:206`. At x 294 "P2" and "P4" lose their digit. The mark and the colour are there, and nobody starts so far to the right.

### [nit] "ROUND 1 OF 3" lies over ducks at the upper edge
- Where: `ports/mallard/main.c:465`. Only for who walks up there in the countdown.

### [nit] Two people who press Circle once each end the match
- Where: `ports/mallard/main.c`, `press`, `sure`. On a board and with SELECT in a pause. `mallard_match` has it as wanted, and the line says AGAIN.

### [nit] The loudness of the fast tune is in no check
- Where: `ports/mallard/main.c:69`. Twice as loud stays green.

### [nit] The report still has the old time limit
- Where: `02-impl-report.md:28`. It says "not met" for 60 s. The plan now has 100 s (`01-plan.md:124`), and its 74 to 82 s are under that.

### [nit] Upstream's unused names stay in the patched files
- `display_ducks`, `display_snowmen`, `DUCK_TIME_SEEKING_TARGET_*`, and the sprites in each duck. Nothing runs them. Leaving them keeps the patch small.

### [nit] The list order decides when two ducks slap each other in one step
- The duck that is higher on the screen wins, always. Upstream's rule, and written nowhere.

## Licence and origin
The MIT text and the credits are in `CREDITS.txt`, and `docs/third-party.md` has its row. I found no name of a person and no email address in the new files. The private word list was not at hand.
