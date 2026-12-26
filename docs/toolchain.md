# PS3 toolchain recipe

How a cloud session (Linux x86-64) builds a PSL1GHT sample into a `.pkg`. Written by ticket 002. Nothing from the SDK,
Cg or PSL1GHT is stored in this repo; the scripts download it.

## Hosts

| Host | Used for | What allows it |
|---|---|---|
| github.com | SDK download (first hop) and `git fetch` of PSL1GHT sources | Default cloud network |
| release-assets.githubusercontent.com | The SDK release asset, where github.com redirects to | Default cloud network |
| developer.download.nvidia.com | Cg Toolkit 3.1 tarball | The "PS3 homebrew" cloud environment, approved by the owner (D14) |

Do not use `api.github.com` or the GitHub release web pages: they answer 403 for repos not attached to the session.
`git clone`, `git fetch` and direct release-download URLs work. `apt-get` is used only when `ldd` reports a library
missing for the prebuilt tools; in the 002 session none was missing for the tools the recipe uses.

## Versions

| Part | Version | Where it is pinned |
|---|---|---|
| ps3dev SDK | `nightly-2026-12-16`, asset `ps3dev-linux-X64.tar.gz`, 300,304,545 bytes | `tools/ps3dev-setup.sh` |
| SDK SHA-256 | `9093810820d58b06f3d28bcce138962a3f84e9c825a60e6add3664a15cf1d700` | `tools/ps3dev-setup.sh` |
| Cg Toolkit | 3.1 (April 2012, x86-64), 24,829,131 bytes | `tools/ps3dev-setup.sh` |
| Cg SHA-256 | `e8ff01e6cc38d1b3fd56a083f5860737dbd2f319a39037528fb1a74a89ae9878` | `tools/ps3dev-setup.sh` |
| PSL1GHT sample sources | `17aa4365e5697663491f524bab9027ffa03ff74c` | `tools/build-sample.sh` |
| `ppu-gcc` | 13.2.0 (`ppu-gcc -dumpfullversion`) | inside the SDK |

- **The PSL1GHT commit is the SDK's own.** The SDK records what it bundles in `ps3dev/build.txt` (one line each for
  ps3dev, PSL1GHT and ps3libraries); the PSL1GHT line names `17aa4365e5697663491f524bab9027ffa03ff74c`
  ("Fix fself bug when reading out of bounds"). `build-sample.sh` fetches the sample sources at that commit, and
  builds them against the SDK's bundled PSL1GHT (`PSL1GHT=$PS3DEV`), so headers, libraries and sources match.
- **If the pinned nightly disappears** (the tag is deleted or replaced): pick a new nightly of
  https://github.com/ps3dev/ps3dev, download its `ps3dev-linux-X64.tar.gz`, and update `TAG` and `SDK_SHA256` in
  `tools/ps3dev-setup.sh` (take the sum with `sha256sum` of the file you downloaded). Unpack it, read
  `ps3dev/build.txt`, and put its PSL1GHT commit into `tools/build-sample.sh`. Then update this section, run
  `bash .pipeline/<ticket>/checks.sh` or build `rsxtest`, and record the new `ppu-gcc` version.
- The Cg 3.1 URL is stable but NVIDIA could remove it; the pinned sum shows whether a replacement is the same file.

## Build times

Measured in the 002 cloud session (4 cores, `nproc` = 4), default prefix `/opt`.

| Step | Time |
|---|---|
| Download SDK (300 MB) | 14 s in the setup script (4.5 s in a separate run: the network varies) |
| Download Cg (25 MB) | 1 s |
| Unpack SDK | 6 s |
| Unpack Cg | under 1 s |
| Whole first setup run | 56 s (it also ran `apt-get` once for a library the first version of the script scanned for; the final script does not need it) |
| Second setup run | no network, prints `ps3dev: already installed` and `cg: already installed` |
| Fetch PSL1GHT sources and build `rsxtest` to `.pkg` | 3 s (`make pkg` itself 2 s, printed as `elapsed:`) |

Installed size: `ps3dev` 900 MB, `cg` 98 MB (about 1 GB).

## Shaders

- Shaders are Cg (`.vcg`, `.fcg`). The SDK's `cgcomp` compiles them to `.vpo` and `.fpo` files during `make`; it
  calls NVIDIA's Cg compiler `cgc`, so Cg must be installed. `tools/ps3dev-env.sh` puts `cgcomp` and `cgc` on `PATH`
  and `Cg/usr/lib64` on `LD_LIBRARY_PATH`. Cg only ships as x86-64 Linux binaries here, so shaders are compiled in an
  x86-64 Linux container (this cloud session).
- Cg files are never committed. Cg's licence (`usr/local/Cg/docs/license.txt` in its tarball) lets the customer use,
  reproduce and distribute the software, but only with the compiler and runtime binaries unmodified, and with no
  reverse engineering. It says nothing about shaders compiled with it (the `.vpo`/`.fpo` output). It is proprietary,
  not open source, so this repo downloads it instead of storing it.
- On the owner's Apple silicon Mac: the nightly release also has a macOS ARM64 SDK asset, but that was not tried, and
  Cg 3.1's Linux tarball is x86-64 only. The safe fallback is an x86-64 Linux container (emulated) or this cloud
  session. Not verified in ticket 002.

## Type sizes

From `ppu-gcc -x c -dM -E - < /dev/null` (the compiler's own report, not memory):

| Type | ppu-gcc |
|---|---|
| pointer | 8 bytes |
| long | 8 bytes |
| int | 4 bytes |
| long long | 8 bytes |
| size_t | 8 bytes |
| byte order | big-endian |

The PPU is a 64-bit big-endian PowerPC (`powerpc64-ps3-elf`). The sample's ELF header says so too (class 64-bit,
big-endian, machine 0x15).

## Building a sample

```sh
bash tools/ps3dev-setup.sh            # once per container; installs to /opt/ps3dev and /opt/cg
source tools/ps3dev-env.sh            # in each shell: sets PS3DEV, PSL1GHT, PATH, LD_LIBRARY_PATH
bash tools/build-sample.sh /tmp/psl   # builds samples/graphics/rsxtest; second argument picks another sample
```

- `PS3DEV_PREFIX=<dir>` (default `/opt`) moves the install; set it for both setup and env.
- Outputs land in the sample's folder inside the work folder, here
  `/tmp/psl/PSL1GHT/samples/graphics/rsxtest/`: `rsxtest.elf`, `rsxtest.self`, `rsxtest.pkg`, and `.vpo`/`.fpo`
  under `build/`. The script ends with the lines `elapsed: <n> s`, `elf: <path>`, `self: <path>`, `pkg: <path>`.
- Re-running with the same work folder reuses the PSL1GHT clone if it is at the pinned commit, and fails with a clear
  message otherwise.
- For ticket 003 (RPCS3): `printf` and `stderr` go to the PS3's TTY (`sysTtyWrite` in PSL1GHT's `librt/write.c`), not
  to the screen, so a run only shows them on a TTY or debug console. By their sources, `rsxtest` and the other
  `graphics/rsxtest*` samples, `graphics/blitting`, `sys/msgdialog`, `sys/osk`, `sys/threadtest`, `sys/prxload` and most `audio`, `input`,
  `network` and `spu` samples call `printf` or `puts` (`input/padtest`, `input/kbtest` and `sys/save` do not).

## Packages for the owner

The owner must always know which build is installed. A package made for the owner keeps its file name, title, APPID and CONTENTID, and
its version is higher than that of every build handed over before. RPCS3 shows the version in its game list and logs it at each start.

```sh
git fetch                                   # so that the numbers given on other branches are known here
bash tools/package.sh starfall              # or: bash tools/package.sh kart KART_REPLAY=1
git commit -m "chore(apps): hand over Starfall 01.01" apps/versions.txt && git push
```

- Only the coordinator does this, at the hand-over, one package at a time. The row is committed and pushed at once: another clone sees
  the number only then, and a row that is reverted or stashed is seen by nobody.
- **[apps/versions.txt](../apps/versions.txt)** has one row per APPID, with the last version handed over. The new version is the highest one
  of that APPID in the tables of this folder, of every other worktree and of all local and remote branches, plus 0.01 (01.99 gives
  02.00). When a `git` command fails, the script stops. A clone with only one branch cannot see the versions of the others. When two
  rows conflict in a merge, the higher version wins.
- **Variants** share the counter of their APPID: `breakout BREAKOUT_PROFILE=1` ("Switch Breakout Profile"), `kart KART_REPLAY=1` ("Kart
  Racer Replay") and `xlat_cthreads CTHREADS_SB_REPORT=1`. A program of `apps/sdlrender` goes by its own name, such as `sdlview`.
  A setting that changes nothing, such as a misspelt one or `BREAKOUT_PROFILE=yes`, stops the script.
- **Where:** run it on the owner's Mac, from any worktree, or on Linux with the SDK installed. Without the SDK it builds in the lanes container,
  with no network, and the repo is mounted read-only. Do not start it inside that container: the other worktrees cannot be seen there.
- **Output:** `<program>-<version>/` with the `.pkg`, the `.gnpdrm.pkg` and `package.txt` (title, content id, the ELF's SHA-256, the commit,
  whether the tree had changes, the variant). It goes to `build/packages/` in the repo, which git ignores, or to the folder in `PACKAGE_OUT`.
- **What is checked:** the script builds in an empty folder, unpacks the `.pkg` and compares both version fields, title, APPID and content
  id with the table. The `.gnpdrm.pkg` cannot be unpacked: only its content id is read, not its version. After a failure there is no
  package, and the table is as before. It also stops when the commit or the list of changed files is another one after the build: leave
  the folder alone meanwhile.
- **Plain `make pkg`** always gives 01.00, the SDK's default. That means "not handed over".
- **`tools/checks.sh`** builds its packages with the same code, `tools/package.sh --build --keep <folder>`, so a build that fails only here fails
  there too. That part gives no version and says 01.00 as well.
- **A new program** gets a row with 01.00.
- **Going back to an older version:** RPCS3 may refuse a package with a lower version than the installed one. Then the game must be
  uninstalled first, which may delete what it saved. Copy the folder `dev_hdd0/game/<APPID>/USRDIR/save` before.
- The test is `bash tests/tools/package_test.sh`, in the lanes container.
