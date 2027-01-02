# Mallard port (ticket 063)

Brings Mallard (`third_party/mallard/`, C, for the Nintendo 64) to the PS3 through the translator.
[docs/mallard.md](../../docs/mallard.md) explains the game and the port.

| File | What it is |
|---|---|
| `main.c`, `main.h` | the SDL2 part: screens, pictures and buttons around upstream's rules |
| `round.c`, `round.h` | a round: its start, its steps, its end, and the computer's three levels. No SDL, so `tests/host/mallard_rules` uses them too |
| `match.c`, `match.h` | a match: the points of its rounds, and who wins |
| `pads.c`, `pads.h` | controllers: who plays with which, joining, pulling out |
| `sound.c`, `sound.h` | the tune, the sounds, MUSIC OFF |
| `text.c`, `text.h` | letters |
| `port.h` | what upstream's files get in place of the game jam's core |
| `draw.py` | draws all the pictures |
| `synth.c` | makes three tunes and nine sounds, on the machine that builds, with whole numbers only |
| `make-files.sh`, `romfs.sha256` | make all these files, and the list of their hashes |
| `ICON0.PNG` | the icon in the PS3's menu; `apps/sdlrender/Makefile` names it |
| `mallard.patch` | the changes to upstream's files; its header says what each does and why |
| `CREDITS.txt` | the credits and the licence that go into the package |
| `Makefile` | builds the game with devkitA64 and devkitPro's SDL2 portlib |

- Upstream's source, commit, licence and what was left out: [third_party/mallard/UPSTREAM.md](../../third_party/mallard/UPSTREAM.md).
- The drawing calls: [ports/libdragon/README.md](../libdragon/README.md).
- Licence: the lines the patch keeps or takes away are upstream's, under MIT; everything else here is this project's.
- **Shared with Hydra Harmonics**: `synth.c` includes `ports/hydra/synth.c` for its instruments, and `draw.py` uses the marks of
  `ports/hydra/sheets.py`. A change there changes this game's files too. `match`, `pads`, `sound` and `text` hold nothing of the game. They are
  rewritten from `ports/hydra/main.c` and `match.c`, so that one copy can serve both games later.

`Makefile` turns GCC's vectoriser off (`-fno-tree-vectorize`), as Starfall's does: `recomp.py` does not translate all of its
instructions.

`tests/switch-host/xlat_mallard/generate.sh` puts it all together in a build folder: it copies upstream's files, applies the patch, makes
the pictures, tunes and sounds, builds and translates.

## Another picture, tune or sound

1. Change `draw.py` or `synth.c`. The order of a duck's rows in its sheet is also in `main.c` (`A_WALK` and so on).
   `round` has to last 50.0 s, and `last` 10.0 s: `main.c` starts them by the round's steps.
2. `bash ports/mallard/make-files.sh --list` makes the files and writes `romfs.sha256` again. To look at them and listen:
   `mkdir /tmp/files && bash ports/mallard/make-files.sh /tmp/files`.
3. Renew the expected lines that depend on it: `tests/host/mallard_match.expected` (`mallard_match <folder>` writes the pictures, to look
   at), and `tests/switch-host/xlat_mallard.expected` and `tests/switch-ps3-emulator/mallard_frames.expected`, which are equal.
4. `ONE_PICTURE` and `MATCH_PICTURE` in the ticket's `count/count.c`, for pictures that are on the last board.

A change of the rules or the levels also changes `tests/host/mallard_rules.expected`, and may move the ducks in `xlat_mallard/script.h`'s game.

## The icon

`ICON0.PNG` is 320x176, 8-bit RGB: the park, the ducks and the letters, drawn by this game's own code. It was made once, and is not made
again by the build.

## The hashes

`generate.sh` compares the files with `romfs.sha256` and stops when they differ. clang on the Mac and GCC 13 in the lanes container make
the same bytes.

## Changing the patch

As in [ports/hydra/README.md](../hydra/README.md), "Changing the patch", with `third_party/mallard/`.
