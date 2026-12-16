---
status: draft
ticket: 002
base_sha: 7570b6f
lanes: none
round: 1
---
# 002: PS3 toolchain spike

## Goal
A cloud session builds a PSL1GHT sample into a `.pkg` from the prebuilt ps3dev SDK, with its shaders compiled by
NVIDIA's Cg Toolkit, and records what later tickets need: hosts, build times, the shader approach and the PPU
compiler's type sizes. The recipe is saved where new sessions get it (the plan doc's 002 row).

## Found while planning (verified in this session)
- **SDK:** ps3dev/ps3dev pre-release `nightly-2026-12-16`, asset `ps3dev-linux-X64.tar.gz`, 300,304,545 bytes. It
  downloads through `github.com` and `release-assets.githubusercontent.com`, both allowed. That nightly has no Linux
  ARM64 asset, but has a macOS ARM64 one.
- **GitHub API:** the API and release web pages for repos not attached to the session are refused (HTTP 403), but
  `git clone` and `git ls-remote` of public repos work. So nothing may depend on `api.github.com`.
- **Cg Toolkit:** 3.1 (April 2012, x86-64) from `developer.download.nvidia.com`, 24,829,131 bytes. That host is
  allowed since the owner approved the new "PS3 homebrew" cloud environment, which this session now uses.
- **Sample:** PSL1GHT's `samples/graphics/rsxtest` has Cg shaders (`.vcg`/`.fcg`) and a `pkg` target in its Makefile.
  PSL1GHT's own CI builds samples with the same SDK and Cg (`.github/workflows/build.yml` at `17aa436`).

## Non-goals
- No RPCS3 or real-PS3 runs (003 and 010), no engine code, no CI workflows, no Docker.
- No toolchain build from source. If the prebuilt SDK cannot build the sample, stop and report: a source build needs
  hosts this environment does not allow.
- No macOS setup: the macOS ARM64 asset is only noted for 003.
- Nothing from the SDK, Cg or PSL1GHT goes into the repo. Cg cannot be redistributed.

## Acceptance criteria (testable)
Numbers in brackets are the checks in `checks.sh`.
- [ ] **`tools/ps3dev-setup.sh`** installs the SDK to `/opt/ps3dev` and Cg to `/opt/cg`. It pins the SDK tag and both
      downloads' SHA-256 and verifies them before use. It is idempotent (a second run skips the downloads and takes
      under 10 seconds), fails with a clear message on hosts other than Linux x86-64, and installs any system
      packages the prebuilt tools need (`apt-get`). [1, 2, 3]
- [ ] **`tools/ps3dev-env.sh`**, sourced, sets `PS3DEV`, `PSL1GHT`, `PATH` and `LD_LIBRARY_PATH` so that
      `ppu-gcc` and PSL1GHT's `cgcomp` work. [4]
- [ ] **`tools/build-sample.sh <workdir>`** fetches PSL1GHT at a pinned commit into `<workdir>/PSL1GHT` (git only)
      and runs `make pkg` in `samples/graphics/rsxtest`. It prints the elapsed time. The result has `rsxtest.elf`
      (64-bit big-endian PowerPC), `rsxtest.self`, `rsxtest.pkg`, and `.vpo`/`.fpo` shaders under `build/` that
      `cgcomp` compiled. If the sample needs PSL1GHT built from the same commit first, as PSL1GHT's CI does, the
      script does that and the report says so. [5]
- [ ] **`docs/toolchain.md`** records, under these `## ` headings:
  - `Hosts`: each host the recipe uses and whether the environment allows it by default.
  - `Versions`: the SDK tag, both SHA-256 sums, Cg 3.1 and the PSL1GHT commit.
  - `Build times`: download, unpack and sample build, measured.
  - `Shaders`: how they are compiled (`cgcomp` with Cg in an x86-64 Linux container); that Cg files are never
    committed; and what the owner's Apple silicon Mac can do instead (no Cg build for it).
  - `Type sizes`: a table with the header `| Type | ppu-gcc |` and rows such as `| pointer | 8 bytes |`, for `pointer`,
    `long`, `int`, `long long` and `size_t`, plus `| byte order | big-endian |` (or what `ppu-gcc` reports).
  - `Building a sample`: the commands, from setup to `.pkg`. [6]
- [ ] **`docs/third-party.md`** gets rows for the ps3dev SDK, the Cg Toolkit and PSL1GHT, each with its licence,
      with "not in the repo" under Files. [7]
- [ ] **`AGENTS.md`** gets a `## Toolchain` section (after `## Lanes`) of at most 4 lines: run `tools/ps3dev-setup.sh`
      (the PS3 homebrew environment runs it at start), `source tools/ps3dev-env.sh`, and see `docs/toolchain.md`. [8]
- [ ] **`.pipeline/README.md`**, Flow step 1 says to push the new branch with `git push -u origin <branch>` right away
      (backlog item from 001). [8]
- [ ] No personal data, no email address, no SDK, Cg, PSL1GHT or build output in the repo, and only files in scope
      changed. [9, 10]

## Files in scope
- `tools/ps3dev-setup.sh`, `tools/ps3dev-env.sh`, `tools/build-sample.sh`, `docs/toolchain.md` (new)
- `docs/third-party.md`, `AGENTS.md`, `.pipeline/README.md` (edit)
- `.pipeline/002-ps3-toolchain-spike/02-impl-report.md` (the report)

## Steps
1. Write `tools/ps3dev-setup.sh` and `tools/ps3dev-env.sh`. Run setup, recording download and unpack times and the
   SHA-256 sums, then pin the sums in the script.
2. Write `tools/build-sample.sh` and build `rsxtest`, recording the build time.
3. Read the type sizes from `ppu-gcc -dM -E - </dev/null`.
4. Write `docs/toolchain.md`, the `docs/third-party.md` rows, the `AGENTS.md` section and the README step-1 line.
5. Run `bash .pipeline/002-ps3-toolchain-spike/checks.sh` until it prints `ALL CHECKS PASSED`, then write the report.

## Edge cases
- Disk: the SDK is 300 MB packed. Delete the tarballs after unpacking and record the installed size.
- Verify each SHA-256 before unpacking. On a mismatch, leave nothing half-installed and exit non-zero.
- Prebuilt binaries may need shared libraries (`libelf`, `libgmp`, ...) and the pkg tools may need Python modules:
  install them in the setup script and list them in `docs/toolchain.md`.
- Type sizes and byte order come from the compiler itself, never from memory.
- Re-running `build-sample.sh` with a used work directory must still work, or fail with a clear message.

## Lanes and checks
No code lanes (`lanes: none`): this ticket adds a toolchain recipe and docs. The implementer runs
`bash .pipeline/002-ps3-toolchain-spike/checks.sh` and the adversary runs it again; it must end with
`ALL CHECKS PASSED`. Its checks:
1. The new files exist, are not empty, and the scripts pass `bash -n`.
2. Setup runs and exits 0; a second run exits 0 in under 10 seconds.
3. The setup script pins `nightly-2026-12-16` and two SHA-256 sums, and calls `sha256sum`.
4. After `source tools/ps3dev-env.sh`, `ppu-gcc --version` and `cgcomp` run.
5. `build-sample.sh` builds `rsxtest` in a fresh temporary directory: the ELF header says 64-bit, big-endian,
   PowerPC64; `.self` and `.pkg` are not empty; the build has `.vpo` and `.fpo` files.
6. `docs/toolchain.md` has the six headings, the hosts, the tag, and pointer and `long` sizes equal to what
   `ppu-gcc` reports.
7. `docs/third-party.md` has the three rows.
8. `AGENTS.md` has `## Toolchain` naming both tools; `.pipeline/README.md` step 1 has the `-u` push.
9. No personal data or email address in the repo (this session's private word list), no tracked SDK, Cg, PSL1GHT or
   build files.
10. Only files in scope changed since `base_sha` (this folder excluded).

## Checks for the owner
none. At close the main session also proposes saving the setup as the PS3 homebrew environment's setup script,
which shows the owner an approval card.
