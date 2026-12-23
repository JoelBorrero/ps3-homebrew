# Starfall port (tickets 040 and 041)

`starfall.patch` ports Starfall (`third_party/starfall/`, a space shooter in C and SDL2) to the PS3 through the
translator: a 1280x720 window with the picture in its middle, controllers instead of a keyboard, and texts that name the
controller's buttons. The high score is saved by upstream's own code, unchanged (041). Its header says what each hunk does and why;
[docs/starfall.md](../../docs/starfall.md) explains the port.

- Upstream source, commit, the one change made to it and what was left out:
  [third_party/starfall/UPSTREAM.md](../../third_party/starfall/UPSTREAM.md).
- Licence: MIT, [third_party/starfall/LICENSE](../../third_party/starfall/LICENSE). The lines the patch keeps or takes
  away are upstream's under that licence; the lines it adds, and `Makefile`, are this project's.

`Makefile` builds the patched source with devkitA64 and devkitPro's SDL2 portlib. `make` gives the released game, without
upstream's developer tools; `make STARFALL_DEV_TOOLS=1` is for the boss test only.

It turns GCC's vectoriser off (`-fno-tree-vectorize`). With it on, 10 instructions of the game are forms that `recomp.py`
does not translate (vector ORR, SCVTF, FCVTZS, FMLA, FADDP and others, checked in 040); with it off, all are.

## Making the patched source by hand

Outside the repo (the build carries library data and build paths, which must not be committed), with `git` (the lanes
container has no `patch`):

```sh
mkdir -p /var/tmp/starfall-src
cp -R third_party/starfall/. /var/tmp/starfall-src/
(cd /var/tmp/starfall-src && git apply -p1 "$OLDPWD/ports/starfall/starfall.patch")
cp ports/starfall/Makefile /var/tmp/starfall-src/
DEVKITPRO=/opt/devkitpro make -C /var/tmp/starfall-src
```

`git apply -p1 --check` tells whether the patch still applies. `tests/switch-host/xlat_starfall/generate.sh` does the
same in a build folder, then translates the ELF.

## Changing the patch

Edit a patched copy, then make the patch again from a clean copy and the edited one, with paths `a/...` and `b/...`, and
keep the header (the lines before the first `---`; none of them may start with `---`, `+++`, `@@` or `diff`). A new file
needs `diff --git a/<file> b/<file>` and `new file mode 100644` before its hunk, and `--label /dev/null`:

```sh
cd /var/tmp/clean && diff -u --label a/main.c --label b/main.c main.c /var/tmp/edited/main.c
```
