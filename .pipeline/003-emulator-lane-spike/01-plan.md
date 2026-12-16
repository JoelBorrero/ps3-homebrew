---
status: approved
ticket: 003
base_sha: 65a8fd2
lanes: none
round: 1
---
# 003: Emulator lane spike

## Goal
Answer, with evidence, whether RPCS3 can run a PSL1GHT program without a screen in a cloud session, and turn the
answer into the PS3 emulator lane. It can: with RPCS3's own HLE versions of every firmware library, a PSL1GHT `.self`
boots, prints to the TTY and exits, with no Sony file anywhere. The ticket delivers RPCS3 setup for Linux, a script
that runs one program and prints its TTY output, the lane (build each test program, run it, compare its TTY output
with an expected file), one self-test, and a doc with the evidence, the limits and a checklist for RPCS3 on the
owner's Mac.

## Found while planning (verified in this session)
- **RPCS3 is reachable.** Build `0.0.44-20772-5a561078` for Linux x86-64:
  `https://github.com/RPCS3/rpcs3-binaries-linux/releases/download/build-5a56107830e2331ec1907661adea9be0ec016ac5/rpcs3-v0.0.44-20772-5a561078_linux64.AppImage`,
  84,011,117 bytes, SHA-256 `ac9b944fb2a3ee8100410792a3331752a4d046d5bae6979061e08dac0895c615`. The name follows
  RPCS3's `.ci/deploy-linux.sh` (`rpcs3-v<tag>-<commit count>-<short hash>_linux64.AppImage`). `--appimage-extract`
  unpacks it without FUSE. RPCS3 is GPL-2.0. It needs `libegl1` (the only library `ldd` reported missing).
- **With the default config it refuses to boot**: `Booting '<path>' failed!`, `Reason: Firmware is missing`, exit 134
  (abort). The gate (`rpcs3/Emu/System.cpp`, `firmware_missing`) fires only when `dev_flash/sys/external/liblv2.sprx`
  is absent **and** some library in `g_prx_list` (`rpcs3/Emu/Cell/lv2/sys_prx.cpp`) with value 0 is not forced to HLE
  in the config's `Core: Libraries Control` list. Found by the plan review.
- **With all 76 of those libraries set to `<name>:hle`, it runs.** Config used (a fresh folder, nothing else in it):
  `Core: Libraries Control:` with the 76 `<name>:hle` entries, `Video: Renderer: "Null"`, `Audio: Renderer: "Null"`,
  `Miscellaneous: Exit RPCS3 when process finishes: true`. RPCS3 fills in every other default. With
  `XDG_CONFIG_HOME` and `XDG_CACHE_HOME` pointing at fresh folders, it reads the config from `$XDG_CONFIG_HOME/rpcs3/`,
  writes `TTY.log` and `RPCS3.log` to `$XDG_CACHE_HOME/rpcs3/`, and creates nothing in `HOME`.
  - PSL1GHT's `samples/sys/threadtest`, booted as `threadtest.self`: its full TTY output (`sysThreadCreate: 0` ...
    `sysThreadJoin: 0 - 0`), then RPCS3 keeps running because the guest never calls `sys_process_exit`; `timeout`
    ends it (124).
  - Booted as `threadtest.elf` it crashes (`Access violation executing location 0x7c0802a4`): boot the `.self`.
  - A probe that prints two lines and calls `sysProcessExit(0)`: both lines in `TTY.log`, RPCS3 exits 0 in about 7 s.
    With `sysProcessExit(3)` RPCS3 still exits 0: **the guest's exit status is not passed on.**
  - The 76 names are the same in RPCS3's source at the pinned build's commit `5a56107830e2331ec1907661adea9be0ec016ac5`.
- **RPCS3's temporary-location rule is about the install folder**, not the config: it compares the folder RPCS3 runs
  from with Qt's temporary location, which follows `TMPDIR` (`rpcs3/rpcs3.cpp`; `--allow-any-location` skips it).
  So the install must not be under `/tmp` or `$TMPDIR`. Found by the plan review.
- **Firmware stays out.** Nothing in this ticket downloads, needs or mentions a download of Sony's firmware.

## Decisions (planner)
1. **Agents run the PS3 emulator lane**, headless on Linux x86-64, with RPCS3's HLE libraries. This is the first branch
   of the ticket's Done-when (agents run it in the cloud), with limits written down: HLE is not the firmware, the Null
   renderer draws nothing, and the exit status is lost.
2. **A test passes on its TTY output.** The program prints what it checks, ends by calling `sysProcessExit(0)`, and
   the lane compares the whole TTY output with an `.expected` file, like the big-endian lane. A timeout, a crash or any
   difference fails.
3. **Each run gets a fresh config and cache** in a `mktemp -d` folder, so no state carries over and the user's own
   RPCS3 config is never touched.
4. **Scripts are Linux x86-64 only.** The owner's Mac gets a by-hand checklist (RPCS3's window, with firmware the owner
   installs if they choose); macOS headless runs are out of scope. Visual checks stay with the owner (RPCS3 on the Mac,
   then the real PS3).
5. **No owner checks in 003.** 010 is the first ticket with something to look at.

## Non-goals
- No firmware download, install or download URL anywhere; no firmware in the repo, in tests or in a session.
- No RPCS3 build from source, no GPU, no screenshots, no macOS or ARM64 scripts.
- No change to the cloud environment's setup script in this ticket (a later close may propose it).

## Acceptance criteria (testable)
Numbers in brackets are the checks in `checks.sh`. Every message a script prints about a problem starts with its name
(`rpcs3-setup:`, `rpcs3-run:`, `ps3-emulator-lane:`).
- [ ] **`tools/rpcs3-setup.sh`** installs the pinned AppImage, unpacked, to `$RPCS3_PREFIX/rpcs3` (default `/opt`). [1, 2]
  - First, `uname -s` must be `Linux` and `uname -m` `x86_64`, else it stops naming Linux x86-64. Then it refuses a
    prefix under `/tmp` or `${TMPDIR}` (RPCS3 would refuse to run from there).
  - Then, on every run, it makes sure `libegl1` is installed: when `dpkg-query -W -f='${Status}' libegl1` does not say
    `install ok installed`, it runs `apt-get update` (failing on `Failed to fetch` or `E:` lines), then
    `apt-get install -y --no-install-recommends libegl1`, as root or through `sudo -n env` with the proxy variables,
    like `tools/cross-setup.sh`.
  - When `rpcs3/.stamp` holds the pinned SHA-256 it prints `rpcs3: already installed` and makes no network request. An
    `rpcs3/` folder with no stamp or another SHA-256 stops it, naming the folder.
  - Otherwise it downloads with `curl -fsSL -o <file> <url>` into a `mktemp -d` folder, checks the SHA-256 with
    `sha256sum` before unpacking, unpacks with `--appimage-extract` in a temporary folder inside the prefix, writes
    the stamp, moves the folder into place as `rpcs3/`, and prints `rpcs3: installed <version>`. Any failure exits
    non-zero and leaves nothing new in the prefix (a trap removes the temporary folders).
- [ ] **`tools/rpcs3-run.sh <program.self> [seconds]`** runs one PS3 program headless and reports. [3]
  - RPCS3 is `$RPCS3` when set, else `${RPCS3_PREFIX:-/opt}/rpcs3/AppRun`. A missing RPCS3 exits 2 naming
    `tools/rpcs3-setup.sh`; a missing program exits 2. Paths with spaces work.
  - It makes a fresh `mktemp -d` folder, writes `config/rpcs3/config.yml` as found above (the 76 names in the script,
    with a comment naming their source file and commit), and runs
    `env XDG_CONFIG_HOME=<dir>/config XDG_CACHE_HOME=<dir>/cache QT_QPA_PLATFORM=offscreen LC_ALL=C.UTF-8
    timeout -k 5 <seconds> <rpcs3> --headless <absolute program path> < /dev/null`, default 60 seconds, keeping
    RPCS3's stdout and stderr in a file. The folder is removed at the end (`RPCS3_KEEP=1` keeps it and prints its path).
  - It prints the run's `TTY.log` (empty if there is none) between the lines `--- TTY ---` and `--- end TTY ---`.
  - It ends with one line and exit code: `rpcs3: ok` (exit 0 before the timeout; exit 0), `rpcs3: timeout` (124 or
    137; exit 124), `rpcs3: firmware missing` (non-zero exit and RPCS3's own output, not the TTY, says
    `Firmware is missing`; exit 3), or `rpcs3: failed (exit <n>)` (exit `<n>`). On anything but ok it first prints the
    last 20 lines of RPCS3's output.
- [ ] **`tools/ps3-emulator-lane.sh [test...]`** is the lane. [4]
  - Tests are the folders in `$PS3_TESTS_DIR` (default `tests/ps3-emulator`), each a PSL1GHT project (`Makefile`,
    `source/`) with `<folder>.expected` beside it; or the folders given as arguments.
  - For each test it copies the folder to `<mktemp -d folder>/<folder name>/` (so a `Makefile` that names its target
    after its folder, as PSL1GHT's samples do with `$(notdir $(CURDIR))`, builds `<folder name>.self`), builds it with `make` after
    `source tools/ps3dev-env.sh` (when `ppu-gcc` is not on `PATH`), runs `tools/rpcs3-run.sh` on the `.self` named
    after the folder with `$PS3_TIMEOUT` (default 60), and compares the TTY lines with the `.expected` file.
  - It prints `PASS <test>` or `FAIL <test> (<reason>)` with reasons `missing`, `build`, `timeout`, `firmware`,
    `exit <n>`, `no expected file`, `output` (with a `diff -u` of expected and actual), then
    `ps3-emulator lane: N passed, M failed`, and exits 0 only when all pass and there is at least one test. It leaves
    nothing behind.
- [ ] **`tests/ps3-emulator/lane_selftest/`** (`Makefile`, `source/main.c`) and `tests/ps3-emulator/lane_selftest.expected`:
      a single-threaded PSL1GHT program that prints lines showing big-endian byte order (a `uint32_t` read through its
      bytes), the sizes of `char`, `short`, `int`, `long`, `long long`, a pointer and `long double`, and whether `char`
      is signed, then `lane_selftest: done`, then calls `sysProcessExit(0)`. The `.expected` holds what the PS3 should
      print (ppu-gcc's sizes from `docs/cross-toolchains.md`). The `Makefile` names its target after its folder. It is written for this project; if it
      follows PSL1GHT's sample Makefiles, `docs/third-party.md`'s PSL1GHT row says so. [4]
- [ ] **`docs/rpcs3.md`** has these `## ` headings: [5]
  - `Result`: agents run PSL1GHT programs in RPCS3 headless, with HLE libraries and no firmware, and its limits.
  - `Evidence`: the RPCS3 version and SHA-256, the firmware gate, the config, and output from real runs in this ticket
    (the missing-firmware message with the default config, and the self-test's TTY).
  - `How the lane works`: the fresh config, TTY, `sysProcessExit(0)`, `.expected`, exit codes.
  - `Limits`: HLE is not the firmware; the Null renderer draws nothing (graphics need the owner); the exit status is
    lost; programs must not run threads whose output order is not fixed; booting `.elf` crashes; Linux x86-64 only.
  - `Checklist for the Mac`: numbered steps to install RPCS3 on Apple silicon from its official site, install the
    firmware through RPCS3's File menu from a file the owner downloads from Sony's official PS3 system software update
    page (named in words, no URL), boot a `.self` from File > Boot, and find the TTY log under
    `~/Library/Caches/rpcs3/`; what to look for; and that firmware never goes into the repo or a cloud session.
  - `Linux setup`: `tools/rpcs3-setup.sh`, the pinned build, `libegl1`, and the install-folder rule.
  - `Updating RPCS3`: how to find a newer build's URL from RPCS3's tags and commit count, and how to regenerate the 76
    names from `rpcs3/Emu/Cell/lv2/sys_prx.cpp` at that build's commit.
- [ ] **`AGENTS.md`**: the PS3 emulator row: who runs it is agents (RPCS3 headless, HLE libraries) and the owner for
      anything visual, its command is `bash tools/ps3-emulator-lane.sh`, and `docs/rpcs3.md` is named. The Toolchain
      section gains `For the PS3 emulator lane, run \`bash tools/rpcs3-setup.sh\` once first.` and stays at most 5
      non-empty lines. [6]
- [ ] **`docs/third-party.md`** gets an RPCS3 row (GPL-2.0, from its `LICENSE`, "not in the repo"). [6]
- [ ] No personal data, no email address, no firmware, binaries or build output in the repo, and only files in scope
      changed. [7, 8]

## Files in scope
- `tools/rpcs3-setup.sh`, `tools/rpcs3-run.sh`, `tools/ps3-emulator-lane.sh`, `docs/rpcs3.md` (new)
- `tests/ps3-emulator/lane_selftest/Makefile`, `tests/ps3-emulator/lane_selftest/source/main.c`,
  `tests/ps3-emulator/lane_selftest.expected` (new)
- `AGENTS.md`, `docs/third-party.md` (edit)
- `.pipeline/003-emulator-lane-spike/02-impl-report.md` (the report)

## Steps
1. Write `tools/rpcs3-setup.sh`; run it with the default prefix; run it again to see the skip line.
2. Write `tools/rpcs3-run.sh`. Build PSL1GHT's default sample with `bash tools/build-sample.sh <workdir>` and run its
   `rsxtest.self` with a short timeout to see it start. To capture the missing-firmware output for the doc, run RPCS3
   by hand once with a config that has no `Libraries Control` list.
3. Write the self-test and the lane; run the lane until it passes; run it twice and compare the output.
4. Write `docs/rpcs3.md`, the `AGENTS.md` row and Toolchain line, and the third-party row.
5. Run `PRIVATE_WORDS=<path the main session gives> bash .pipeline/003-emulator-lane-spike/checks.sh` until it prints
   `ALL CHECKS PASSED`, then write the report. If something in this plan proves wrong, stop and say so in the report.

## Edge cases
- The guest's exit status is lost: a test that fails must say so in its TTY output, which then differs from `.expected`.
- `timeout -k` returns 137 when it has to kill: both 124 and 137 mean timeout.
- Firmware-missing is read from RPCS3's own output only, never the TTY, and only on a non-zero exit.
- A program that never calls `sysProcessExit` times out: that is a failure.
- `TMPDIR` set to a folder: the run folder may be there (only the install folder matters to RPCS3).
- Determinism: one thread, fixed output; the checks use fake RPCS3 programs for the timeout and failure paths.
- Write `https://` URLs only, never `git@` addresses, and no Sony or PlayStation URL.

## Lanes and checks
No code lanes (`lanes: none`): this ticket creates the PS3 emulator lane, and check 4 runs it. The implementer runs
`checks.sh` (with `PRIVATE_WORDS` set) and the adversary runs it again; it must end with `ALL CHECKS PASSED`. It needs
the network (one RPCS3 download, PSL1GHT and one RPCS3 source file from GitHub) and the PS3 SDK. Its checks:
1. The new files exist, are not empty, and the scripts pass `bash -n`.
2. Setup, in temporary prefixes under `/var/tmp`: a fresh install leaves only `rpcs3/` in the prefix, with
   `rpcs3/AppRun`; a second run with a recording fake `curl` prints `rpcs3: already installed` and never calls `curl`;
   with a fake `dpkg-query` saying `libegl1` is missing it runs `apt-get update`, then installs `libegl1` (fakes); a
   failing `apt-get update` stops it before the install; a fake `curl` writing junk, a fake `curl` that fails, a fake
   `uname` (aarch64), an `rpcs3/` folder with no stamp, a stamp with another SHA-256, and a prefix under `TMPDIR` each
   exit non-zero and leave nothing new in the prefix, and all but the two `curl` cases never call `curl`. The pin and
   `sha256sum` are in the script.
3. Run script: with the real RPCS3 and PSL1GHT's `rsxtest.self` (built by `build-sample.sh`, 20 seconds) it does not
   end with `rpcs3: firmware missing`. The 76 names in the script equal the value-0 entries of `g_prx_list` in
   `rpcs3/Emu/Cell/lv2/sys_prx.cpp`, fetched from raw.githubusercontent.com at the pinned commit. With fake RPCS3
   programs: one that writes two lines to `$XDG_CACHE_HOME/rpcs3/TTY.log` and exits 0 gives exactly those lines between
   the markers and `rpcs3: ok`; one that writes nothing gives empty markers and `rpcs3: ok`; one that sleeps gives
   `rpcs3: timeout`, exit 124 (2 seconds); one that ignores `TERM` gives the same; one that exits 7 gives
   `rpcs3: failed (exit 7)` and exit 7; one that prints `Firmware is missing` to stderr and exits 134 gives
   `rpcs3: firmware missing` and exit 3; one that writes `Firmware is missing` only to the TTY and exits 0 gives
   `rpcs3: ok`; one that checks its environment exits 9 unless `$XDG_CONFIG_HOME/rpcs3/config.yml` has the 76
   `<name>:hle` entries, `Exit RPCS3 when process finishes: true` and two `Renderer: "Null"` lines,
   `QT_QPA_PLATFORM=offscreen` is set, and its arguments are `--headless` and an absolute path. A missing RPCS3 exits
   2 naming `tools/rpcs3-setup.sh`; a missing program exits 2; a program path with a space works with the fake.
4. Lane: `bash tools/ps3-emulator-lane.sh` with the real RPCS3 ends with `ps3-emulator lane: 1 passed, 0 failed`,
   twice with the same output, leaving nothing in `TMPDIR`. With temporary tests: a program whose output differs
   from its `.expected` fails with `(output)`; one with a C error fails with `(build)`; one that never calls
   `sysProcessExit` fails with `(timeout)` (`PS3_TIMEOUT=20`); a missing folder fails with `(missing)`; a test with no
   `.expected` fails with `(no expected file)`; an empty `PS3_TESTS_DIR` exits non-zero. The self-test's source calls
   `sysProcessExit(0)`.
5. `docs/rpcs3.md` has the seven headings, the build and SHA-256 from the setup script, `Firmware is missing` and
   `lane_selftest: done` in Evidence, a numbered checklist, and no URL on a Sony or PlayStation host in any new file.
6. `AGENTS.md`: the PS3 emulator row has the lane command and not "set by 003"; `docs/rpcs3.md` and
   `tools/rpcs3-setup.sh` are named; the Toolchain section has at most 5 non-empty lines. `docs/third-party.md` has an
   RPCS3 row with GPL-2.0 and "not in the repo".
7. No personal data (file names only, from `$PRIVATE_WORDS`) or email address in the repo; no binaries, firmware
   (`*.PUP`), AppImages or build output (`*.elf`, `*.self`, `*.pkg`, `build/`).
8. Only files in scope changed since this plan's `base_sha` (this folder excluded).

## Checks for the owner
none. 010's checks are the first time the owner runs the checklist.

## Plan review triage
The review (`00-plan-review.md`) gave PLAN_CHANGES with 8 major and 8 minor findings. Its finding 6 changed the answer:
I tried an all-HLE config and it runs (above).
- Fixed in this plan: macOS `timeout` (scripts are Linux only now, decision 4), 124 and 137 (run script), TTY
  truncation and stale logs (fresh cache per run), empty `XDG_*` polluting `/` (the scripts set both to fresh folders;
  the checks no longer blank them), the temporary-location rule (corrected; setup refuses `/tmp` and `$TMPDIR`), the
  fake `apt-get` hiding a missing `libegl1` (the fresh install uses the real one), the all-HLE config (tried; now the
  core of the ticket), no pass criterion (`.expected` and `sysProcessExit`), firmware detection from guest output (RPCS3
  output only, non-zero exit), paths with spaces, `LC_ALL` on macOS (Linux only), the sudo and fetch-failure handling,
  message prefixes, more setup failure cases, real output in the doc, `.self` versus `.elf` (verified: `.elf` crashes),
  the Toolchain limit (now in the plan), overclaiming the Mac (no macOS script).
- Reworded: one example address in the review (line 161) that the email scan would flag, same meaning.
- Kept: the repo-wide email scan (the same as 002 and 004; a hit is a real problem); `PRIVATE_WORDS` with no fallback
  (unset is a failure by design, never a pass); `checks.sh` needs the network (stated above).
- Approved by the main session, as the owner asked ("Approve plans and continue working yourself").
