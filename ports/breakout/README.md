# switch-breakout port (ticket 026)

`breakout.patch` ports switch-breakout (`third_party/switch-breakout/`, a Breakout clone for the Switch) to the pinned
libnx and to the translator: libnx's pad API instead of the removed HID calls, the game thread as a step in the main
loop, and no sockets, nxlink or threads. Its header says what each hunk does and why; [docs/breakout.md](../../docs/breakout.md)
explains the port.

- Upstream source, commit and what was left out: [third_party/switch-breakout/UPSTREAM.md](../../third_party/switch-breakout/UPSTREAM.md).
- Licence: MIT, [third_party/switch-breakout/LICENSE](../../third_party/switch-breakout/LICENSE). The patch's context
  lines are upstream's code under that licence; the lines it adds are this project's.
- `third_party/switch-breakout/` itself is never changed (decision D18).

## Making the patched source by hand

Outside the repo (the build carries newlib's build paths, which must not be committed), with `git` (the lanes
container has no `patch`):

```sh
mkdir -p /var/tmp/breakout-src
cp -R third_party/switch-breakout/. /var/tmp/breakout-src/
(cd /var/tmp/breakout-src && git apply -p1 "$OLDPWD/ports/breakout/breakout.patch")
make -C /var/tmp/breakout-src DEFINES=-fno-tree-vectorize    # with devkitPro at /opt/devkitpro
```

`git apply -p1 --check` tells whether the patch still applies. `tests/switch-host/xlat_breakout/generate.sh` does the
same in a build folder, then translates the ELF.

## Changing the patch

Edit a patched copy, then make the patch again from a clean copy and the edited one, with paths `a/source/...` and
`b/source/...`, and keep the header (the lines before the first `---`; none of them may start with `---`, `+++`,
`@@` or `diff`):

```sh
cd /var/tmp/clean && diff -u --label a/source/main.c --label b/source/main.c source/main.c /var/tmp/edited/source/main.c
```
