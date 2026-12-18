---
status: ready-for-review
round: 1
---
# Implementation report

## Done (map to acceptance criteria)
- [x] `tools/switch-build.sh <dir>` builds `hello.elf` and `hello.nro` from a copy of `tests/switch/hello`, by an
      absolute path and by a relative path, both in a folder named `hello world` (checks.sh section 2, and by hand in
      the scratchpad). The ELF is AArch64, `DYN`, little-endian, entry 0 (`_start`), `DT_RELR` present (17 entries,
      387 locations), `DT_RELASZ` 0, and has `main`, `consoleInit`, `padUpdate` and `appletMainLoop`. Measured
      readelf facts (segments, TLS, start-up) are in `docs/switch-toolchain.md`, Output.
- [x] Two clean builds give byte-identical `hello.elf` (and `hello.nro`): 2,940,240 bytes, SHA-256
      `6fca06b5097f2b940cd8157b223b4c53b30e896041591195db0493b8a88940f7`, recorded in the docs. `hello.nro` is
      215,237 bytes.
- [x] The script names the image only by digest and runs `docker run --rm --pull=never --platform linux/amd64
      --user "$(id -u):$(id -g)" -v "<dir>:/project" -w /project <image@digest> make`. With the digest altered it
      prints `switch-build: image not present; pull it with: docker pull --platform linux/amd64 <image@digest>` and
      exits 2 without pulling.
- [x] `checks.sh` ends `ALL CHECKS PASSED` on the owner's Mac.

Files: `tools/switch-build.sh`, `tests/switch/hello/Makefile`, `tests/switch/hello/source/main.c`,
`docs/switch-toolchain.md` (new); `docs/cross-toolchains.md` (Switch section now points to the new doc),
`docs/third-party.md` (6 rows: GCC/libgcc, binutils, newlib, libnx, switch-tools, switch-examples template),
`.gitignore` (`*.nacp`, `*.map`, `*.lst`).

Also tested by hand: no arguments (usage, exit 2), a missing folder (exit 2), `docker` not on `PATH` (exit 2,
message), a source that does not compile (exit 1). Outputs are owned by uid 501 (the caller), though on OrbStack that
is not evidence (see the plan review).

## Deviations from plan (and why)
- none. Small choices inside the plan: the Makefile drops the template's data, romfs, icon autodetection, C++/asm and
  JSON (sysmodule) branches and always uses libnx's `default_icon.jpg` (the template's own fallback);
  `tools/switch-build.sh` is mode 644 like the other `tools/*.sh` (run with `bash`). The script also exits 2 for a
  missing `Makefile` or a bad argument.

## Lanes run
- `lanes: none`, so no lane runs. Checks:
  `PRIVATE_WORDS=<private word list> bash .pipeline/005-switch-homebrew-toolchain/checks.sh` - `ALL CHECKS PASSED`.

## Known gaps / doubts
- Licences for GCC/libgcc, binutils, newlib and libnx come from the projects' upstream licences as known (no network
  fetch, as instructed) plus the packages' `dkp-pacman -Qi` metadata; only switch-tools' licence text and the
  switch-examples README (Public Domain Mark) were read inside the image. The libnx copyright line ("2017-2018 libnx
  Authors") is from upstream's `LICENSE.md` as known, not read here.
- A `<dir>` whose absolute path contains `:` would break `docker -v`'s `src:dst` syntax; not handled (none expected).
- The route for 024 (a Docker volume holding the image's `/opt/devkitpro`, mounted in the lanes container) is recorded
  only, as the plan says; nothing tested it.
- No build output is left in the repo; the scratch builds are in `/private/tmp/claude-501/s/537476007550/scratchpad/i005`.

## Owner's checklist and results
none
