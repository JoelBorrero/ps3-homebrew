# Hydra Harmonics port (tickets 060 and 061)

Brings Hydra Harmonics (`third_party/hydra/`, C, for the Nintendo 64) to the PS3 through the translator.
[docs/hydra.md](../../docs/hydra.md) explains the game and the port.

| File | What it is |
|---|---|
| `main.c` | the SDL2 part: files, controllers, sound, text and screens around upstream's rules and pictures |
| `round.c`, `round.h` | a round: its clock, its notes, its steps and its end. No SDL, so `tests/host/hydra_rules` uses them too |
| `match.c`, `match.h` | a match: the points of its rounds, and who wins. No SDL either |
| `bot.c` | the computer players and their three levels |
| `floor.c` | the floor's boards, the one thing that upstream draws with triangles |
| `port.h`, `audio.h` | what upstream's files get in place of the game jam's core and sound |
| `score.h` | the tune: melody, chords, speed. The sound and the notes both come from it |
| `synth.c` | makes the two tunes and nine sounds, on the machine that builds, with whole numbers only |
| `sheets.py` | makes the sprites from upstream's pictures, and draws the heads' marks on their notes |
| `make-files.sh`, `romfs.sha256` | make all these files, and the list of their hashes |
| `ICON0.PNG` | the icon in the PS3's menu; `apps/sdlrender/Makefile` names it |
| `hydra.patch` | the changes to upstream's files; its header says what each does and why |
| `CREDITS.txt` | the credits and the licence that go into the package |
| `Makefile` | builds the game with devkitA64 and devkitPro's SDL2 portlib |

- Upstream's source, commit, licence and what was left out: [third_party/hydra/UPSTREAM.md](../../third_party/hydra/UPSTREAM.md).
- The drawing calls: [ports/libdragon/README.md](../libdragon/README.md).
- Licence: the lines the patch keeps or takes away are upstream's, under MIT; everything else here is this project's.

`Makefile` turns GCC's vectoriser off (`-fno-tree-vectorize`), as Starfall's does: `recomp.py` does not translate all of its
instructions.

`tests/switch-host/xlat_hydra/generate.sh` puts it all together in a build folder: it copies upstream's files, applies the patch, makes
the sprites, tunes and sounds, builds and translates.

## Another tune

1. Change `score.h`. The rules are in its comments: a note that the players see starts on a beat, and the melody has as many half beats
   as the parts together. `tests/host/hydra_rules` checks them.
2. `bash ports/hydra/make-files.sh --list` makes the sounds and writes `romfs.sha256` again. To listen to them:
   `mkdir /tmp/tune && bash ports/hydra/make-files.sh /tmp/tune`, then `/tmp/tune/audio/round.wav`.
3. Renew the expected lines that depend on it:
   - `tests/host/hydra_rules.expected`: all but the lines on the clock and on a device without sound;
   - `tests/host/hydra_match.expected`: the points of `three-rounds`, the longest step of `cuts`, and pictures that change;
   - `tests/switch-host/xlat_hydra.expected` and `tests/switch-ps3-emulator/hydra_frames.expected`, which are equal: the `audio` line and
     the pictures of play. With other notes the script (`xlat_hydra/script.h`) may miss them: look at the pictures.
4. `EASY_PICTURE` and `MATCH_PICTURE` in 061's `count/count.c`: the last board of a single round and of a match. Its comment says how to look at
   them.
5. `ticket_after` in 061's `checks.sh` tells whether the computer players still have the right strength.

The game stops with "not the tune of the notes" when the length of `round.wav` is not that of `score.h`.

A change of `synth.c` or of a picture needs step 2 and the lines of step 3 that change.

## The icon

`ICON0.PNG` is 320x176, 8-bit RGB: the upper part of the title screen, drawn by this game's own code from upstream's pictures and our letters, with
the game's name and "EAT YOUR NOTES IN TIME!" moved to fit. No other picture is in it. It was made once, and is not made again by the build.

## The hashes

`generate.sh` compares the files with `romfs.sha256` and stops when they differ. clang on the Mac and GCC 13 in the lanes container make
the same bytes.

## Changing the patch

Edit a patched copy (`git apply -p1` on a copy of `third_party/hydra/`), then make the patch again from a clean copy `a` and the
edited one `b`, side by side, and keep the header (the lines before the first `diff`):

```sh
git diff --no-index --no-color --no-prefix a b | sed '/^index /d'
```
