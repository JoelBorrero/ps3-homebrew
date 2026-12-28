---
status: done
base_sha: 044f2bb
rounds: 1 of 3
---
# 053: Capture the Flag, playable

**Goal:** a translated game for two or more players: Capture the Flag, an open-source game for 1 to 4 players, installs as a package and plays with PS3 controllers.

## What changed
- **The game:** upstream's rules, seven stages and computer players, unchanged, with this project's own part for pictures, pads and sound (`ports/capture/main.c`). `apps/capture` makes
  the package, HCTF00053. See `docs/capture.md`.
- **Players:** a pad joins with a press, also in a match, and takes a place over from the computer. A pad that is pulled out pauses the game and names its player. TEAMS puts two people
  together or against each other.
- **`translator/runtime/sdl.c`:** `SDL_JoystickGetAttached` and `SDL_GameControllerGetAttached` say 0 for a pad that was pulled out. SDL's Switch driver always says 1.
- **Pictures and sounds** are made at build time with upstream's own tools and a small stand-in for Pillow.

## Decisions
- The owner chose the game on 2026-12-25 and accepts CC BY 4.0 art with credit. In: code, levels and sounds (MIT), Rocky Roads (CC0), Dino Characters (CC BY 4.0, recoloured).
  Left out: the Roundabout font, Tiny Adventure Forest, two background packs and the N64 controller pictures. Their licences do not allow this use or are not clear.
- Still scenery is drawn once a stage, and the sky a quarter at a time. The slowest picture is estimated at 14.3 ms of 16.7.
- No music here: ticket 056.

## Deferred (backlog, "From 053")
- With three or four people TEAMS shows no change (056). The strength of the computer players and the volume wait for the owner's play.

## Lanes and results
- `tools/checks.sh 053-capture-the-flag`, complete, ended ALL CHECKS PASSED in 45 minutes on 9daf2ad: host 68 passed, switch-host 18, big-endian 46, ps3-emulator 15, switch-ps3-emulator 15, 0 failed.
- Upstream's 33 recorded matches (62,594 steps) end on its own hashes on x86-64, on a big-endian CPU and in RPCS3.
- **After the run** `tests/switch-host/xlat_capture/generate.sh` changed by one word: `tools/package.sh` builds with `make -j3`, and the inner make then printed a warning that ended the build. The complete run
  builds packages without `-j` and did not see it. The three capture tests of switch-host and `capture_frames` in RPCS3 ran again and passed, and the package was made. `capture_replays` in RPCS3 did not run again.
- The review played 3.7 million random pictures with 1 to 7 pads and found no hang and no crash.
- Not tested: a real PS3, the time of a picture, the sound to an ear, real Pillow.

## Owner's checks and results
Open at the close. Handed over 2026-12-25: Capture the Flag 01.01. In RPCS3 with the keyboard as one pad, then on the PS3 with up to four pads:
1. Title, match menu, one match against the computer to the winner screen, and a second match. Is it fun, and is the computer too strong? The game "works perfect". The computer is hard: it almost never falls when it climbs (2026-12-28, 01.02, RPCS3). Ticket 059.
2. The picture: right shape, black bars at the sides, sharp pixels, nothing cut off on the TV:
3. All seven stages: movement stays smooth, and the dark blue player 4 is easy to see on Desert, Lava and Factory:
4. Effects sound at the right moment and at a good volume: "sound is good" (2026-12-28, 01.02).
5. PS3 only: two to four pads join; one switched off pauses the game and names its player; Cross takes the place back. Two people together against the computer (TEAMS):
6. CONTROLS and CREDITS are readable from the sofa. SELECT on the title goes back to the XMB:
7. The work-time lines from the log:

## Plan doc update
The online doc gets the same changes as `docs/plan.md`: this ticket's row and "Where we are".
