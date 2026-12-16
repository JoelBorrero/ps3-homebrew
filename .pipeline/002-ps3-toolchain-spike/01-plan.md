---
status: approved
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
- **SDK:** ps3dev/ps3dev pre-release `nightly-2026-12-16`, asset `ps3dev-linux-X64.tar.gz`, 300,304,545 bytes,
  downloaded through `github.com` and `release-assets.githubusercontent.com` (both allowed by default). That nightly
  has no Linux ARM64 asset, but has a macOS ARM64 one.
- **GitHub API:** the API and release pages of repos not attached to the session answer 403; `git clone` and
  `git ls-remote` of public repos work. Nothing may depend on `api.github.com`.
- **Cg Toolkit:** 3.1 (April 2012, x86-64) from `developer.download.nvidia.com`, 24,829,131 bytes. That host is
  allowed by the "PS3 homebrew" cloud environment, which the owner approved and this session uses (D14).
- **Sample:** PSL1GHT's `samples/graphics/rsxtest` (at `17aa4365e5697663491f524bab9027ffa03ff74c`) has Cg shaders and
  a `pkg` target. Its Makefile includes `$(PSL1GHT)/ppu_rules`; `rsxtest.elf`, `.self` and `.pkg` land in the sample
  folder and `.vpo`/`.fpo` under `build/`. `PKG` and `SFO` are C tools; no Python is needed.

## Decisions (planner)
1. **The sample builds against the SDK's bundled PSL1GHT** (`PSL1GHT=$PS3DEV`). Its sources come from the PSL1GHT
   commit the SDK bundles, if the SDK records it, else from `17aa4365e5697663491f524bab9027ffa03ff74c` (noted as
   assumed). Nothing writes into the installed SDK after setup. If the sample does not build, stop and report.
2. **Setup runs on demand, not at every container start.** `AGENTS.md` tells sessions to run it before a PS3 build.
   At close the main session may propose it as the environment's setup script, wrapped so it can never stop a
   session from starting, and only if a first run takes under 3 minutes.
3. **Install prefix is configurable** (`PS3DEV_PREFIX`, default `/opt`), so the checks can test a fresh install, a
   failed download and a bad checksum in temporary folders without touching `/opt`.

## Plan review triage
The adversary's review (`00-plan-review.md`, PLAN_CHANGES) is folded in; every finding is accepted except F13.

| Finding | Severity | Change |
|---|---|---|
| F1 which PSL1GHT the sample uses | major | Decision 1; no install into the SDK. |
| F2 check 2 does not test its criteria | major | The 10-second claim is replaced by "no network on a second run, with skip lines". Check 2 now tests a fresh install, the second run, a failed download, a bad checksum (fake `curl`) and the host guard (fake `uname`). |
| F3 check 9 could print personal words | major | File names only (`grep -l`). The word list is this session's; a missing list fails. |
| F4 setup as a start-up hook | major | Decision 2. `AGENTS.md` must not say the environment runs it. A deleted nightly tag is a recorded risk with an update procedure. |
| F5 Done-when gaps | major | `Hosts` names who allowed each host (D14 for NVIDIA); the doc's sums, PSL1GHT commit and GCC version must match the scripts and the compiler; all five type rows are checked. |
| F6 type sizes | minor | All rows come from `ppu-gcc -dM -E`, the compiler's own report; the plan no longer suggests a value. |
| F7 weak output checks | minor | SELF and PKG magic bytes, non-empty shaders, the env script under `set -u`. |
| F8 email regex and ignored files | minor | Edge case: write `https://` URLs, never `git@` addresses. Ignored files cannot be committed by accident. F8's own two address-shaped examples were reworded (same meaning), so check 9 passes on this folder. |
| F9 Cg layout, packages from `ldd` | minor | Cg under `$PS3DEV_PREFIX/cg/usr/lib64`; packages only for libraries `ldd` reports missing; no Python. |
| F10 robustness | minor | Temporary download and unpack, `mv` into place, `trap` cleanup; full PSL1GHT SHA; record `nproc` and installed size; a used work folder is reused at the pinned commit or fails clearly. |
| F11 what 003 needs | minor | `build-sample.sh` takes a sample path and prints where outputs land; record the GCC version, samples that print to the TTY, and what the Cg licence says about compiled shaders. |
| F12 third-party rows | nit | Remove "No entries yet."; read licences from the files. |
| F13 check 10 after close | nit | Rejected: the checks run before close, and the folder is deleted at close. |

## Non-goals
- No RPCS3 or real-PS3 runs (003 and 010), no engine code, no CI workflows, no Docker, no macOS setup.
- No toolchain or PSL1GHT build from source.
- Nothing from the SDK, Cg or PSL1GHT goes into the repo. Cg cannot be redistributed.

## Acceptance criteria (testable)
Numbers in brackets are the checks in `checks.sh`.
- [ ] **`tools/ps3dev-setup.sh`** installs the SDK to `$PS3DEV_PREFIX/ps3dev` and Cg to `$PS3DEV_PREFIX/cg`
      (`PS3DEV_PREFIX` defaults to `/opt`). [1, 2, 3]
  - It pins the SDK tag and both SHA-256 sums, downloads with `curl -fsSL -o <file> <url>` into a temporary folder
    made with `mktemp -d` (so `TMPDIR` is honoured), verifies with `sha256sum` before unpacking, unpacks into a
    temporary folder and moves the result into place.
  - It writes a stamp (the pinned version and sum) inside each folder before moving it into place, so a second run
    prints `ps3dev: already installed` and `cg: already installed` and makes no network request. If `ps3dev/` or
    `cg/` is there without a matching stamp, it stops and names the folder to remove; it never deletes it.
  - Any failure exits non-zero and leaves no partial `ps3dev/` or `cg/`, and nothing else in the prefix or in
    `TMPDIR`. Before any download it checks `uname -s` and `uname -m`; on any host but Linux x86-64 it exits non-zero
    with a message naming Linux x86-64.
  - It installs with `apt-get` only libraries that `ldd` shows missing for the prebuilt tools, and only when missing.
- [ ] **`tools/ps3dev-env.sh`**, sourced (also under `set -u`), sets `PS3DEV`, `PSL1GHT=$PS3DEV`, `PATH` and
      `LD_LIBRARY_PATH` from `PS3DEV_PREFIX`, so that `ppu-gcc` and `cgcomp` work. [4]
- [ ] **`tools/build-sample.sh <workdir> [sample]`** (sample defaults to `samples/graphics/rsxtest`) fetches PSL1GHT
      at a pinned 40-character commit into `<workdir>/PSL1GHT` with git only, reuses that folder when it is at the
      pinned commit (else fails clearly), runs `make pkg` in the sample, and ends with the lines `elapsed: <n> s`
      (whole seconds), `elf: <path>`, `self: <path>` and `pkg: <path>` (absolute paths, so 003 can read them). The
      result: a 64-bit big-endian PowerPC ELF, a SELF and a PKG with their magic bytes, and non-empty `.vpo` and
      `.fpo` files under `build/`. A second run on the same folder exits 0. [5]
- [ ] **`docs/toolchain.md`** has these `## ` headings: [6]
  - `Hosts`: a table of each host the recipe uses and what allows it (default network, or the PS3 homebrew
    environment with the owner's OK, D14).
  - `Versions`: the SDK tag, both SHA-256 sums as in the script, Cg 3.1, the PSL1GHT commit as in
    `build-sample.sh` (and whether it is the SDK's own), the `ppu-gcc` version, and how to move to a newer nightly
    if the pinned one disappears.
  - `Build times`: download, unpack and sample build, measured, with `nproc` and the installed size.
  - `Shaders`: `cgcomp` with Cg in an x86-64 Linux container; Cg files never committed; what Cg's licence (read from
    its tarball) says about compiled shaders; what the owner's Apple silicon Mac can do instead.
  - `Type sizes`: a table with the header `| Type | ppu-gcc |` and the rows `pointer`, `long`, `int`, `long long` and
    `size_t` as `| <type> | <n> bytes |`, plus `| byte order | big-endian |` (or what `ppu-gcc` reports).
  - `Building a sample`: the commands from setup to `.pkg`, where outputs land, and which samples print to the TTY
    (from their sources), for 003.
- [ ] **`docs/third-party.md`** gets rows for the ps3dev SDK, the Cg Toolkit and PSL1GHT, with licences read from
      their files and "not in the repo" under Files; the "No entries yet." line goes. [7]
- [ ] **`AGENTS.md`** gets a `## Toolchain` section after `## Lanes`, at most 4 lines: before a PS3 build, run
      `bash tools/ps3dev-setup.sh` and `source tools/ps3dev-env.sh`; details in `docs/toolchain.md`. It does not say
      that an environment runs setup at start. [8]
- [ ] **`.pipeline/README.md`**, Flow step 1 says to push the new branch with `git push -u origin <branch>` right away
      (backlog item from 001). [8]
- [ ] No personal data, no email address, no SDK, Cg, PSL1GHT or build output in the repo, and only files in scope
      changed. [9, 10]

## Files in scope
- `tools/ps3dev-setup.sh`, `tools/ps3dev-env.sh`, `tools/build-sample.sh`, `docs/toolchain.md` (new)
- `docs/third-party.md`, `AGENTS.md`, `.pipeline/README.md` (edit)
- `.pipeline/002-ps3-toolchain-spike/02-impl-report.md` (the report)

## Steps
1. Write the setup and env scripts. Run setup with the default prefix, recording download and unpack times and the
   SHA-256 sums, then pin the sums.
2. Write `build-sample.sh`; build `rsxtest` and record the time.
3. Read the type sizes and the GCC version from `ppu-gcc`; read the licences from the tarballs and repos.
4. Write `docs/toolchain.md`, the third-party rows, the `AGENTS.md` section and the README step-1 line.
5. Run `bash .pipeline/002-ps3-toolchain-spike/checks.sh` until it prints `ALL CHECKS PASSED` (it installs into
   temporary folders and downloads about 325 MB per run), then write the report.

## Edge cases
- Disk: delete tarballs after unpacking (the `trap` also does on failure); record the installed size. The checks
  install a second copy in a temporary prefix and delete it at the end (60 GB was free while planning).
- Write `https://` URLs, never `git@` addresses (the email check would flag them).
- Type sizes and byte order come from the compiler, never from memory.
- No commands that need the GitHub API.

## Lanes and checks
No code lanes (`lanes: none`): this ticket adds a toolchain recipe and docs. The implementer runs
`bash .pipeline/002-ps3-toolchain-spike/checks.sh` and the adversary runs it again; it must end with
`ALL CHECKS PASSED`. Its checks:
1. The new files exist, are not empty, and the scripts pass `bash -n`.
2. In temporary prefixes: a fresh install leaves nothing in the prefix but `cg/` and `ps3dev/`, and nothing in
   `TMPDIR`; a second run with the network cut off exits 0 and prints both skip lines; a run with the network cut
   off, one with a fake `curl` (bad checksum) and one with a fake `uname` (other host, network cut off, so the guard
   must come first) each exit non-zero and install nothing.
3. The setup script pins `nightly-2026-12-16` and two SHA-256 sums, and calls `sha256sum`.
4. With `PS3DEV`, `PSL1GHT` and `LD_LIBRARY_PATH` unset and under `set -u`, the env script sets `PS3DEV` and
   `PSL1GHT` to the prefix's `ps3dev/`, makes `ppu-gcc` run and puts `cgcomp` on `PATH`.
5. `build-sample.sh` builds `rsxtest` in a fresh folder (ELF header, SELF and PKG magic, non-empty shaders, the
   `elapsed:`, `elf:`, `self:` and `pkg:` lines) and a second run on the same folder exits 0.
6. `docs/toolchain.md` has the six headings; under `## Hosts`, table rows for the three hosts, and D14; under
   `## Versions`, the tag, the script's sums, the PSL1GHT commit and the GCC version; under `## Type sizes`, the
   `| Type | ppu-gcc |` header and five rows plus byte order equal to what `ppu-gcc` reports.
7. `docs/third-party.md` has the three rows and no "No entries yet.".
8. `AGENTS.md` has the `## Toolchain` section as described; `.pipeline/README.md` step 1 has the `-u` push.
9. No personal data (file names only) or email address in the repo; no tracked SDK, Cg, PSL1GHT or build files.
10. Only files in scope changed since `base_sha` (this folder excluded).

## Checks for the owner
none. At close the main session may propose the environment setup script (Decision 2), which shows the owner an
approval card.
