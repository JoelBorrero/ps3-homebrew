# Capture the Flag port (ticket 053)

Brings Capture the Flag (`third_party/capture/`, C, for the Nintendo 64 and PCs) to the PS3 through the translator.
[docs/capture.md](../../docs/capture.md) explains the game and the port.

| File | What it is |
|---|---|
| `main.c` | the SDL2 part, in place of upstream's programs: files, pictures, pads and sound around upstream's rules and scene |
| `capture.patch` | the changes to upstream's files; its header says what each does and why |
| `tools/controls.py` | our own drawing of a PS3 controller, for the CONTROLS screen |
| `PIL/` | a stand-in for Pillow, which the lanes container does not have: only what upstream's tools use |
| `romfs.sha256` | the hashes of the sheets and sounds that the tools make (below) |
| `levels/` | the seven levels and the computer players' routes, made by upstream's tools (below) |
| `CREDITS.txt` | the credits and licences that go into the package |
| `Makefile` | builds the game, or the replay test, with devkitA64 and devkitPro's SDL2 portlib |

- Upstream's source, commit, licences and what was left out: [third_party/capture/UPSTREAM.md](../../third_party/capture/UPSTREAM.md).
- Licence: the lines the patch keeps or takes away are upstream's, under MIT; everything else here is this project's. The levels are
  upstream's.

`Makefile` turns GCC's vectoriser off (`-fno-tree-vectorize`), as Starfall's does: `recomp.py` does not translate all of its
instructions.

The stand-in was never compared with Pillow itself. The pictures it makes were looked at, and they are the same from macOS and from the
lanes container.

`tests/switch-host/xlat_capture/generate.sh` puts it all together in a build folder: it copies upstream's files, applies the patch,
makes the sheets and sounds, builds and translates. It sets `PYTHONDONTWRITEBYTECODE`, so that Python leaves no `__pycache__` in
the repo; set it too when you run a tool by hand.

## Making the levels again

The routes take about 25 seconds, so levels and routes are in the repo. `make-levels.sh` makes them with the host's `gcc` in an **empty**
folder, because `navbuild` keeps a route file that still fits:

```sh
mkdir /var/tmp/levels && bash ports/capture/make-levels.sh /var/tmp/levels && diff -r /var/tmp/levels ports/capture/levels
```

The ticket's checks do the same. Do it after any change to `core/`, `tools/ldtk_import.py` or `arena.ldtk`: the game stops with a
message when a route file does not fit its level.

## The hashes of the sheets and sounds

The tests do not show every stage and player, so the ticket's checks compare all sheets and sounds with `romfs.sha256`. After a change
that is meant to alter them, look at the pictures and make the list again:

```sh
cd <out dir of generate.sh>/romfs && find sheets audio -type f | LC_ALL=C sort | xargs sha256sum > <repo>/ports/capture/romfs.sha256
```

## Changing the patch

Edit a patched copy (`git apply -p1` on a copy of `third_party/capture/`), then make the patch again from a clean copy `a` and the
edited one `b`, side by side, and keep the header (the lines before the first `diff`):

```sh
git diff --no-index --no-color --no-prefix a b | sed '/^index /d'
```
