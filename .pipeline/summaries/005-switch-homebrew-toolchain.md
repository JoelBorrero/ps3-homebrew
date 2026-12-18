---
status: done
base_sha: a66f475
rounds: 1 of 3
---
# 005: Switch homebrew toolchain

**Goal:** a session on the owner's Mac builds a libnx hello world, written for this project, with devkitA64, by a
route devkitPro allows, and records the route, the versions and what a cloud agent can do alone.

## What changed
- **`tools/switch-build.sh <dir>`** (and `clean <dir>`): runs `make` in devkitPro's image pinned by digest
  (`devkitpro/devkita64@sha256:1fc388c3…`), with `--pull=never`, `--platform linux/amd64`, the caller's uid and gid,
  and the folder mounted at `/project`; prints the ELF, NRO and map file; exits 2 when Docker, the image or the
  folder is missing.
- **`tests/switch/hello/`**: a libnx console program written for this project (`consoleInit`, pad input,
  `appletMainLoop`, exits on +), Makefile from libnx's public-domain template with `TARGET := hello`.
- **`docs/switch-toolchain.md`**: route, versions (devkitA64 r29.2 with GCC 15.2.0, binutils 2.45.1, newlib
  4.6.0.20260123; libnx 4.12.0; switch-tools 1.13.1), build, what a cloud agent can do, and the ELF's layout.
- **`docs/third-party.md`**: rows for GCC/libgcc, binutils, newlib, libnx, switch-tools and the template;
  **`.gitignore`**: `*.nacp`, `*.map`, `*.lst`.

## Decisions
- The image was pulled on the owner's Mac with the owner's consent; the script never pulls and never uses a tag.
- The ELF is position-independent (`ET_DYN`, entry 0 at crt0's `_start`, RELR relocations only, soft TLS), and crt0
  applies the relocations and initialises libnx before `main`: 024 must do the same.
- Builds are byte-identical only with the fixed `/project` mount; hello.elf's SHA-256 is recorded for 024.
- No Switch binary is ever committed: devkitPro's prebuilt newlib carries build-machine paths with a developer's login
  name. 024 builds its programs in the lanes from a copy of the toolchain in a Docker volume (recorded, not tried).

## Deferred
- The lanes route for 024; paths containing `:`; two checks that cannot fail under OrbStack (`backlog.md`).

## Lanes and results
- No lane (no lane runs Switch code). The ticket's checks script, run on the Mac with Docker, printed
  `ALL CHECKS PASSED` for the implementer, the adversary and the main session after triage.

## Owner's checks and results
None.

## Plan doc update
The Claude Docs connector refused access from this session, so the doc was not updated. Make these changes there
(the same ones are in `docs/plan.md`): Status board: 005 Done. "Where we are": 005 added with a sentence; "Done": 005
closed after one round; "In progress": 013, waiting for the owner's sound, SELECT+START and four-controller checks;
"Next": 017 once 013 is closed, and 024. The changes listed in 016's and 020's to 023's summaries are also still to make.
