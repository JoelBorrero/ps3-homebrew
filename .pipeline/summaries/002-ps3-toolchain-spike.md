---
status: done
base_sha: 7570b6f
rounds: 1 of 3
---
# 002: PS3 toolchain spike

**Goal:** a cloud session builds a PSL1GHT sample into a `.pkg` from the prebuilt ps3dev SDK, with shaders compiled
by NVIDIA's Cg Toolkit, and records what later tickets need.

## What changed
- **Setup.** `bash tools/ps3dev-setup.sh` installs the ps3dev SDK `nightly-2026-12-16` to `/opt/ps3dev` and Cg 3.1 to
  `/opt/cg` (`PS3DEV_PREFIX` moves both), checking both SHA-256 sums before unpacking. The first run took 56 s; a second
  run prints `ps3dev: already installed` and `cg: already installed` with no network. Any failure leaves nothing
  half-installed, and on a host other than Linux x86-64 it stops before downloading.
- **Environment.** `source tools/ps3dev-env.sh` sets `PS3DEV`, `PSL1GHT=$PS3DEV`, `PATH` and `LD_LIBRARY_PATH`.
- **Sample build.** `bash tools/build-sample.sh <workdir> [sample]` fetches PSL1GHT at
  `17aa4365e5697663491f524bab9027ffa03ff74c` (the commit the SDK bundles, per its `build.txt`) and runs `make pkg`.
  `rsxtest` builds in about 3 s into a 64-bit big-endian PowerPC ELF, a SELF and a PKG, with compiled `.vpo`/`.fpo`
  shaders. The script ends with `elapsed:`, `elf:`, `self:` and `pkg:` lines for 003 to read.
- **`docs/toolchain.md`.** Hosts and what allows each (NVIDIA's host: D14), pinned versions and sums, build times,
  the shader approach and Cg's licence, PPU type sizes (`ppu-gcc` 13.2.0: pointer, long, long long and size_t 8 bytes,
  int 4 bytes, big-endian), and how to build a sample.
- **Rules.** `AGENTS.md` has a `## Toolchain` section; `.pipeline/README.md` step 1 pushes a new branch with `-u`;
  `docs/third-party.md` has rows for the ps3dev SDK, the Cg Toolkit and PSL1GHT, none of them stored in the repo.

## Decisions
- Samples build against the SDK's bundled PSL1GHT; nothing writes into the installed SDK.
- Setup runs on demand before a PS3 build, not at every container start. The environment's setup script may call
  it, wrapped so it can never stop a session from starting.
- Cg's licence allows sharing its unmodified binaries but says nothing about compiled shaders; the repo stores no Cg
  files and downloads Cg instead.
- The implementation was committed on the branch before close so it would survive the end of the cloud session.

## Deferred
- Setup hardening: a fuller soname map for `apt-get`, no silent abort when an SDK folder is missing, and the
  review's nits. Details in `backlog.md`.
- The SDK's `portlibs` licences and `build-sample.sh` trusting a partial environment (`backlog.md`).

## Lanes and results
- No code lanes (`lanes: none`). The ticket's checks script (fresh install, second run with no network, failure
  paths with no network, a bad checksum and another host, the sample build, docs against the compiler, licence rows,
  rules, privacy and scope) printed `ALL CHECKS PASSED` for the implementer and for the adversary.

## Owner's checks and results
none

## Plan doc update
none
