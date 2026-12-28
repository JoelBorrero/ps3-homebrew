---
status: done
base_sha: a4e30fa
rounds: 1 of 3
---
# 056: Music for Capture the Flag

**Goal:** Capture the Flag has music in the menus and in a match, a way to turn it off, and player names that match the controllers.

## What changed
- **Music:** "Napping on a cloud" by congusbongus (CC0) in the menus, and the same tune at 122 instead of 81 beats a minute in a match. The build makes both from the module file
  (`ports/capture/make-music.sh`, with libxm, WTFPL). The game unpacks a simple 4-bit form while it plays. See `docs/capture.md`.
- **MUSIC ON / MUSIC OFF** in the pause menu. The choice is kept when the game is left (`capture-music-off`).
- **Names go by controller:** "P1" is the first controller, wherever its player stands, and "CPU" is the computer. TEAMS now shows a change with three or four people too.

## Decisions
- The owner heard both tunes and keeps them as they are (2026-12-26). The match's speed is one number, `match_bpm`.
- Upstream's own tune, "Which Brand Of Mustard", is left out: nobody knows where its samples come from.
- libxm's author lines are cut from the five files taken; `UPSTREAM.md` names the account and the licence.
- The slowest picture is estimated at 14.5 ms of 16.7.

## Deferred (backlog, "From 056")
- One build for two tests, a slow console disk, names in a checked picture, the third way to pair four people.

## Lanes and results
- `tools/checks.sh 056-capture-music`, complete, ended ALL CHECKS PASSED in 37 minutes on f8a3625: host 69 passed, switch-host 18, switch-ps3-emulator 15, 0 failed. ps3-emulator and big-endian were not
  in the plan's lanes: nothing they test changed. The replays also ran on a big-endian CPU in the ticket's own checks.
- An earlier complete run was stopped for the owner's test in RPCS3 and has no result.
- 16 planted faults were caught, one of them only after a new check; so were the 5 that the review planted, after the fixes. The review played 4 million random pictures and found no wrong tune, no wrong volume and no crash.
- Not tested: a real PS3, and the sound of the running game to an ear.

## Owner's checks and results
Open at the close. Handed over 2026-12-26: Capture the Flag 01.02.
1. The two tunes fit: yes, use both as they are (2026-12-26, from the sound files). After ten minutes of play:
2. The effects are clear over the music, on the TV's own speakers too: "sound is good" in RPCS3 (2026-12-28). A TV: open.
3. No crackle and no gap: at a stage change, at the start of a match, after the PS menu. The log says `audio closed after <n> gaps`: 1 gap in 5,407 pictures; the owner heard nothing wrong (2026-12-28, RPCS3).
4. The music ends well when a match is won, and is right in the pause:
5. MUSIC OFF, leave the game, start it again: it stays silent, and MUSIC ON brings it back:
6. PS3 with three or four pads: the names in TEAMS match the lights on the pads:
7. The start is not noticeably longer than before the music:
8. The work-time lines from the log: RPCS3 on the owner's Mac: mean 3.5 to 3.9 ms after the start; largest 40.7 ms in the first 600 pictures, then at most 9.9 ms. A PS3: open.

## Plan doc update
The online doc gets the same changes as `docs/plan.md`: this ticket's row and "Where we are".
