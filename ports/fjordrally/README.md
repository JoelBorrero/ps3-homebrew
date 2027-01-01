# Fjordrally port (ticket 062)

Brings Fjordrally (`third_party/fjordrally/`, C and SDL2) to the PS3 through the translator.
[docs/fjordrally.md](../../docs/fjordrally.md) explains the game and the port.

| File | What it is |
|---|---|
| `fjordrally.patch` | the changes to upstream's files; its header says what each does and why |
| `screens.h` | the menus, the pause, the results, what is kept, the main loop |
| `input.h` | the controllers and which player has which |
| `draw.h` | a race's picture: sky, floor, karts and things, the signs over it |
| `mixer.h` | the sound: the tunes' files, the motors, the effects |
| `files.h`, `tune.h` | what is in the game's files, and how they are read |
| `make-files.c`, `make-files.sh`, `romfs.sha256` | make the pictures, tracks and tunes with upstream's code, and the list of their hashes |
| `source.sh` | puts upstream's files, the patch and these headers together in a build folder |
| `host/` | a small `SDL.h` and `maths.h`, for `make-files.c` and `tests/host/fjordrally_rules` |
| `CREDITS.txt` | the credits and the licence that go into the package |
| `Makefile` | builds the game with devkitA64 and devkitPro's SDL2 portlib |

- Upstream's source, commit, licence and what was left out: [third_party/fjordrally/UPSTREAM.md](../../third_party/fjordrally/UPSTREAM.md).
- Licence: the lines the patch keeps or takes away are upstream's, under MIT; everything else here is this project's.

`Makefile` turns GCC's vectoriser off (`-fno-tree-vectorize`), as Starfall's does: `recomp.py` does not translate all of its
instructions.

## The rules that change

The patch takes parts out of `main.c` and changes these rules. Everything else in a race is upstream's.

| Rule | Upstream | Here |
|---|---|---|
| The rivals' levels, `lev` | three, the middle one preset | three others, EASY preset; HARD is upstream's hardest |
| A fast start | Cross is held for less than 42 steps at GO | at most 60, so "CROSS AT 1" is true |
| Cross held through the countdown | the kart spins | not on EASY |
| A person's kart whose controller is out, `away` | - | the computer drives it at the level's speed; no rival waits for it; `helped` keeps its time and lap out of the records |
| Random numbers | the same at each start of a track | the clock is mixed in (`luck` in `screens.h`) |
| The end of a race | when every person has finished | also a minute after the first of them, if the person drove the kart in |
| A record | any, stored at the result | a race of 20 s or more, a lap of 5 s or more, stored at the person's finish |
| PLAYERS after TIME TRIAL | 1 | as before |

`FJ_DRIVE` lets the computer steer for the people, and writes a file `race-over` when a result comes. Only the ticket's counted races are built
with it.

## The picture

It differs from upstream's in these things:

- The sky does not widen with the turbo's zoom, and its columns are picked at a slightly other place.
- Small views have 13 speed lines instead of 26, and "GO!" stands lower in them, where it does not cover the item.
- There is no box for the item while there is none. In small views it is in the upper right corner.
- Upstream darkens the first column of a view twice in a kart's shadow; here it is once.
- On the driver screen the names stand inside all the frames. The result has "-:--.--" for a kart that still drives.
- P1 to P4 stand beside the lap and in the result, in the players' colours.

**No function with a hot loop may be longer than 4 KB.** The translator cuts code into chunks of 4 KB, and a jump from one to another
costs about 25 instructions. Upstream's `draw_world` was longer, and its inner loop crossed a border at each pixel. So the drawing is cut
into functions that are never inlined (`PART`).

## Controllers

Players sit in four places (`slot` in `input.h`). A controller that is pulled out leaves its place empty in a race, and the first one that
comes in takes the first empty place, whichever it was before. On the title and the driver screen the players behind move up.

A controller in a place behind the last player is a spare one, and so is that of a player who has finished. In a race and its pause it takes an empty player's place with its first button
(`spare_pad` in `screens.h`), not by itself: a controller that is out for a second gets its own place back, and the pause comes first.

## Changing something

- **The patch.** Edit a patched copy outside the repo (`git apply` does nothing inside it), then make the patch again from a clean copy `a` and the edited one `b`,
  side by side, and keep the header (the lines before the first `diff`):

  ```sh
  git diff --no-index --no-color --no-prefix a b | sed '/^index /d'
  ```
- **Colours** are written `0xffRRGGBB` everywhere, as upstream's. `source.sh` turns them round for the build, so a pixel's bytes are R, G, B, A.
- **A picture, a track or a tune.** `bash ports/fjordrally/make-files.sh --list` writes `romfs.sha256` again. clang on the Mac and GCC in the lanes
  container make the same bytes. Look at the pictures and listen before the hashes are renewed.
- **The rivals.** `lev` in the patch of `main.c` is a table of three lines. The rules test's `strength` prints how modelled players do
  against it, and `ticket_after` in 062's `checks.sh` has the limits.

After any of them the expected files change: `tests/host/fjordrally_rules.expected` for the rules and tracks, and
`tests/switch-host/xlat_fjordrally.expected` and `tests/switch-ps3-emulator/fjordrally_frames.expected`, which are equal, for everything.
