---
status: draft
ticket: 003
base_sha: 65a8fd2
lanes: none
round: 1
---
# 003: Emulator lane spike

## Goal
Answer, with evidence, whether RPCS3 can run a PSL1GHT program without a screen in a cloud session. It cannot,
because RPCS3 refuses to boot without PS3 firmware, so the ticket delivers the blocker in one sentence, a checklist
for RPCS3 on the owner's Mac, and one script that runs a program headless in RPCS3 and prints its TTY output. That
script becomes the PS3 emulator lane's command.

## Found while planning (verified in this session)
- **RPCS3 is reachable.** Build `0.0.44-20772-5a561078` for Linux x86-64:
  `https://github.com/RPCS3/rpcs3-binaries-linux/releases/download/build-5a56107830e2331ec1907661adea9be0ec016ac5/rpcs3-v0.0.44-20772-5a561078_linux64.AppImage`,
  84,011,117 bytes, SHA-256 `ac9b944fb2a3ee8100410792a3331752a4d046d5bae6979061e08dac0895c615`. The name follows
  RPCS3's `.ci/deploy-linux.sh` (`rpcs3-v<tag>-<commit count>-<short hash>_linux64.AppImage`); the GitHub API is not
  needed. `--appimage-extract` unpacks it without FUSE. RPCS3 is GPL-2.0.
- **It starts headless** with `--headless <program>`, `QT_QPA_PLATFORM=offscreen` and `LC_ALL=C.UTF-8`, once
  `libegl1` is installed (the only library `ldd` reported missing). It refuses a config folder under `/tmp` ("should
  never be run from a temporary location").
- **It does not boot without firmware.** Booting PSL1GHT's `samples/sys/threadtest` (`threadtest.elf`) prints
  `Booting '<path>' failed!` and `Reason: Firmware is missing`, aborts (exit 134), and its log says "PS3 firmware is
  not installed". `TTY.log` stays empty. Logs are in `~/.cache/rpcs3/` on Linux.
- **Firmware stays out.** The firmware is Sony's (`PS3UPDAT.PUP`), served by Sony's update servers, and `AGENTS.md`
  keeps firmware out of the project. The owner installs it on their own Mac, from Sony's site, if they choose to.

## Decisions (planner)
1. **The answer is the blocker branch** of the ticket's Done-when: firmware, not the lack of a screen, blocks
   RPCS3 in the cloud. Headless mode itself works.
2. **The lane runs where the firmware is:** the owner's Mac, by hand or from a session attached to it. The run script
   works on macOS and Linux, so the same command serves both. Whether an attached session can run it is unverified
   until the owner tries (010's checks).
3. **Linux setup still ships**, pinned like 002's, so the missing-firmware path is tested here and a Linux machine
   with firmware installed could use the lane.
4. **No owner checks in 003.** The checklist is the deliverable; the owner first runs it in 010, the first ticket
   with something to look at.

## Non-goals
- No firmware download, install or mention of a download URL in scripts; no firmware in the repo or in tests.
- No RPCS3 build from source, no GPU, no screenshots.
- No macOS setup script (the owner installs RPCS3 from its site by hand; the checklist says how).

## Acceptance criteria (testable)
Numbers in brackets are the checks in `checks.sh`.
- [ ] **`tools/rpcs3-setup.sh`** (Linux x86-64 only, checked with `uname -s` and `uname -m` before any download)
      installs the pinned AppImage, unpacked, to `$RPCS3_PREFIX/rpcs3` (default `/opt`). [1, 2]
  - It downloads with `curl -fsSL -o <file> <url>` into a `mktemp -d` folder, checks the SHA-256 before unpacking,
    unpacks with `--appimage-extract` in a temporary folder inside the prefix, writes a stamp holding the SHA-256
    inside the unpacked folder, and moves the folder into place as `rpcs3/`.
  - A second run prints `rpcs3: already installed` and makes no network request. Any failure exits non-zero and
    leaves nothing in the prefix. A `rpcs3/` folder without a matching stamp stops it, naming the folder.
  - First, on every run, it makes sure `libegl1` is installed: when `dpkg-query` says it is missing, it runs
    `apt-get update`, then `apt-get install -y --no-install-recommends libegl1`, as root or through `sudo -n`.
- [ ] **`tools/rpcs3-run.sh <program> [seconds]`** runs a PS3 program (`.elf` or `.self`) headless in RPCS3 and
      reports. [3]
  - RPCS3 is `$RPCS3` when set; else `/Applications/RPCS3.app/Contents/MacOS/rpcs3` on macOS, else
    `${RPCS3_PREFIX:-/opt}/rpcs3/AppRun` on Linux. A missing RPCS3 or program exits 2 with a message (for Linux,
    naming `tools/rpcs3-setup.sh`; for macOS, naming `docs/rpcs3.md`).
  - It runs `<rpcs3> --headless <absolute program path>` with `QT_QPA_PLATFORM=offscreen` and `LC_ALL=C.UTF-8`,
    stdin from `/dev/null`, under `timeout -k 5 <seconds>` (default 60). It uses the user's own RPCS3 config, where
    the firmware lives.
  - The TTY log is `$RPCS3_TTY_LOG` when set; else `~/Library/Caches/rpcs3/TTY.log` on macOS, else
    `${XDG_CACHE_HOME:-$HOME/.cache}/rpcs3/TTY.log`. It prints the TTY output written during this run between the
    lines `--- TTY ---` and `--- end TTY ---`.
  - It ends with one line: `rpcs3: ok` (RPCS3 exited 0 before the timeout), `rpcs3: firmware missing` (the output
    says `Firmware is missing`; exit 3), `rpcs3: timeout` (exit 124) or `rpcs3: failed (exit <n>)` (that exit code).
- [ ] **`docs/rpcs3.md`** has these `## ` headings: [4]
  - `Result`: the blocker in one sentence, and what does work (headless start).
  - `Evidence`: the RPCS3 version and SHA-256, the command, the sample, and the log lines quoted above.
  - `Checklist for the Mac`: numbered steps to install RPCS3 on Apple silicon from its official site, install the
    firmware through RPCS3's File menu from a file the owner downloads from Sony's official PS3 update page, boot a
    `.self` from File > Boot, and find `TTY.log`; what to look for; and that firmware never goes into the repo or a
    cloud session.
  - `Headless from a session on the Mac`: the `tools/rpcs3-run.sh` command for a session attached to the Mac, marked
    unverified until the owner tries it.
  - `Linux setup`: `tools/rpcs3-setup.sh`, the pinned build, `libegl1`, and the temporary-location rule.
  - `Updating RPCS3`: how to compute a newer build's URL from RPCS3's tags and commit count, as found here.
- [ ] **`AGENTS.md`**: the PS3 emulator row's command is `bash tools/rpcs3-run.sh <program>` (no longer "set by 003"),
      run by the owner on their Mac (or a session attached to it), with `docs/rpcs3.md` named. [5]
- [ ] **`docs/third-party.md`** gets an RPCS3 row (GPL-2.0, from its `LICENSE`, "not in the repo"). [5]
- [ ] No personal data, no email address, no firmware, binaries or build output in the repo, and only files in scope
      changed. [6, 7]

## Files in scope
- `tools/rpcs3-setup.sh`, `tools/rpcs3-run.sh`, `docs/rpcs3.md` (new)
- `AGENTS.md`, `docs/third-party.md` (edit)
- `.pipeline/003-emulator-lane-spike/02-impl-report.md` (the report)

## Steps
1. Write `tools/rpcs3-setup.sh`; run it with the default prefix; run it again to see the skip line.
2. Write `tools/rpcs3-run.sh`; build the default sample with `bash tools/build-sample.sh <workdir>` (rsxtest) and
   run the script on its `rsxtest.elf`: it must end with `rpcs3: firmware missing`. Quote the real output in the doc.
   (`threadtest`, used while planning, has no `pkg` target, so `build-sample.sh` cannot build it.)
3. Write `docs/rpcs3.md`, the `AGENTS.md` row and the third-party row.
4. Run `PRIVATE_WORDS=<path the main session gives> bash .pipeline/003-emulator-lane-spike/checks.sh` until it prints
   `ALL CHECKS PASSED`, then write the report.

## Edge cases
- RPCS3 may rewrite `TTY.log` at each boot: print what this run wrote whether the file grew or was replaced.
- A config or cache folder under `/tmp` makes RPCS3 refuse: the checks use `mktemp -d` under `/var/tmp` for `HOME`.
- Determinism: the checks use fake RPCS3 programs for the ok, timeout and failure paths; only the firmware-missing
  path runs the real RPCS3.
- No firmware URL in any file: the doc names Sony's official PS3 system software update page in words only.
- Write `https://` URLs only, never `git@` addresses.

## Lanes and checks
No code lanes (`lanes: none`): this ticket adds tools and docs. The implementer runs `checks.sh` (with
`PRIVATE_WORDS` set) and the adversary runs it again; it must end with `ALL CHECKS PASSED`. Its checks:
1. The new files exist, are not empty, and the scripts pass `bash -n`.
2. Setup, in temporary prefixes: a fresh install leaves only `rpcs3/` in the prefix with `rpcs3/AppRun`; a second run
   with a recording fake `curl` prints `rpcs3: already installed` and never calls `curl`; with a fake `dpkg-query`
   saying `libegl1` is missing, it runs `apt-get update` and then installs `libegl1`; a `rpcs3/` folder with no stamp
   stops it; a fake `curl` (bad checksum) and a fake `uname`
   (aarch64) each exit non-zero and install nothing. The pin and `sha256sum` are in the script.
3. Run script: on the real RPCS3 (the fresh install) with the rsxtest ELF that `build-sample.sh` builds, it ends `rpcs3: firmware missing` and exits
   3. With fake RPCS3 programs: one that writes two lines to the TTY log and exits 0 gives both lines between the
   markers and `rpcs3: ok`; one that sleeps gives `rpcs3: timeout` (with 2 seconds) and exit 124; one that exits 7
   gives `rpcs3: failed (exit 7)`; a missing RPCS3 exits 2 naming `tools/rpcs3-setup.sh`; a missing program exits 2.
4. `docs/rpcs3.md` has the six headings, the build and SHA-256 from the setup script, the words `Firmware is missing`,
   a numbered checklist, and no URL on a Sony or PlayStation host.
5. `AGENTS.md` has the run command in the PS3 emulator row; `docs/third-party.md` has an RPCS3 row saying "not in the
   repo".
6. No personal data (file names only, from `$PRIVATE_WORDS`) or email address in the repo; no binaries, firmware
   (`*.PUP`) or build output.
7. Only files in scope changed since this plan's `base_sha` (this folder excluded).

## Checks for the owner
none. 010's checks are the first time the owner runs the checklist.
