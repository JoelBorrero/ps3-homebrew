# RPCS3 and the PS3 emulator lane

Written by ticket 003. How a cloud session runs a PSL1GHT program in RPCS3 (an open-source PS3 emulator) without a
screen, and what that does and does not prove.

## Result

Agents can run PSL1GHT programs in RPCS3, headless, on Linux x86-64, with no firmware. RPCS3 ships its own
reimplementation (HLE, high-level emulation) of the PS3's firmware libraries; a config that forces all 76 of them to
HLE makes RPCS3 boot a `.self`, print the program's `printf` output to its TTY log and exit. No Sony file is involved.
That is the PS3 emulator lane: `bash tools/ps3-emulator-lane.sh` builds each test program, runs it and compares its
TTY output with an expected file. Limits are under "Limits": HLE is not the firmware, the Null renderer draws
nothing (graphics stay with the owner), and the guest's exit status is lost.

## Evidence

Build: RPCS3 `0.0.44-20772-5a561078`, commit `5a56107830e2331ec1907661adea9be0ec016ac5`, Linux x86-64 AppImage
`rpcs3-v0.0.44-20772-5a561078_linux64.AppImage`, 84,011,117 bytes, SHA-256
`ac9b944fb2a3ee8100410792a3331752a4d046d5bae6979061e08dac0895c615`. RPCS3 is GPL-2.0.

**The firmware gate.** With no `Libraries Control` list in the config, RPCS3 refuses to boot. It checks that
`dev_flash/sys/external/liblv2.sprx` exists and that every library in `g_prx_list` (`rpcs3/Emu/Cell/lv2/sys_prx.cpp`)
with value 0 is either installed or forced to HLE in the config. Real output of that run (config with only the
renderers and the exit setting, self-test program, exit code 134):

```
RPCS3: SYS: Missing Firmware
RPCS3: Booting '/var/tmp/<run folder>/lane_selftest.self' failed!

Reason: Firmware is missing
Title: "lane_selftest.self" (emulation is stopping)
```

The log line `Missing Firmware` also appears in runs that work; only the `Firmware is missing` boot failure, with a
non-zero exit, means RPCS3 refused.

**The config that works.** Written fresh by `tools/rpcs3-run.sh` for every run:

```yaml
Core:
  Libraries Control:
    - libaacenc.sprx:hle
    # ... 76 entries, one per value-0 entry of g_prx_list
Video:
  Renderer: "Null"
Audio:
  Renderer: "Null"
Miscellaneous:
  Exit RPCS3 when process finishes: true
```

RPCS3 fills in every other setting with its default.

**A real run.** The TTY of `tests/ps3-emulator/lane_selftest`, as printed by `tools/rpcs3-run.sh` (about 5 s from
build to result):

```
--- TTY ---
lane_selftest: bytes of 0x01020304: 01 02 03 04
lane_selftest: byte order: big-endian
lane_selftest: sizeof char=1 short=2 int=4 long=8 long long=8 pointer=8 long double=8
lane_selftest: char is unsigned
lane_selftest: done
--- end TTY ---
rpcs3: ok
```

Also seen while planning and implementing: PSL1GHT's `threadtest` sample prints all its output and then runs until
`timeout` ends it, because it never calls `sysProcessExit`; a probe that calls `sysProcessExit(3)` still makes RPCS3
exit 0; booting an `.elf` instead of a `.self` crashes (`Access violation executing location 0x7c0802a4`).

## How the lane works

- `tools/rpcs3-run.sh <program.self> [seconds]` makes a fresh `mktemp -d` folder under `/var/tmp`, writes the config
  above to `config/rpcs3/config.yml` there, and runs RPCS3 with `XDG_CONFIG_HOME` and `XDG_CACHE_HOME` pointing into
  that folder (so no state carries over and your own RPCS3 config is untouched), `QT_QPA_PLATFORM=offscreen`,
  `timeout -vk 5 <seconds>` (default 60) and `--headless <absolute path>`. RPCS3 writes the guest's `printf` output
  to `cache/rpcs3/TTY.log`; the script prints it between `--- TTY ---` and `--- end TTY ---`. The folder is removed
  at the end (`RPCS3_KEEP=1` keeps it and prints its path). `RPCS3` replaces the RPCS3 program to run.
- Its last line and exit code: `rpcs3: ok` (0), `rpcs3: timeout` (124; `timeout -v` says that it
  stopped RPCS3), `rpcs3: crashed` (4; the same, but `RPCS3.log` has a fatal line, which starts with `·F`),
  `rpcs3: firmware missing` (3; non-zero exit and RPCS3's own output, not the TTY, says `Firmware is missing`),
  `rpcs3: failed (exit <n>)` (`<n>`). A missing RPCS3 or program, a failed `mktemp` or `seconds` below 1 exits 2. The lane reads the result from this last line, not from the exit code. On anything but ok it first prints the last
  20 lines of RPCS3's output.
- HUP, INT and TERM to the script end RPCS3 as well and remove the folder; the exit code is 129, 130 or 143, with no last
  line. RPCS3 gets TERM first. KILL follows after 5 seconds, or at once when `timeout` is gone and RPCS3 is not.
  `tools/ps3-emulator-lane.sh` does not pass a signal on.
- `tools/ps3-emulator-lane.sh [test...]` runs every folder in `tests/ps3-emulator` (`PS3_TESTS_DIR`) or the folders
  given. A test is a PSL1GHT project (`Makefile`, `source/`) with `<folder>.expected` beside it. The lane copies the
  folder to a temporary folder of the same name (PSL1GHT's Makefiles name the target after the folder), runs `make`,
  runs `<folder>.self` with `PS3_TIMEOUT` seconds (default 60) and compares the whole TTY output with the `.expected`
  file. It prints `PASS <test>` or `FAIL <test> (<reason>)` (`missing`, `build`, `timeout`, `firmware`, `exit <n>`,
  `no expected file`, `output` with a `diff -u`; before `PASS` the seconds of the run), then `ps3-emulator lane: N passed, M failed`, and exits 0 only when
  all pass and there is at least one test.
- When the time ran out, the output so far decides. If it is not the start of the expected file, the reason is `output`; a newline that the run script added does not count. Otherwise it is `timeout`, and the next line says
  `time limit: RPCS3 <seconds> s, <n> of <m> lines`, or that the whole output was there and the program did not end. `tools/checks.sh` reads the `time limit:` line (see
  `AGENTS.md`, Lanes).
- The TTY is compared exactly as the guest wrote it, with one rule: when the guest's last line has no final newline,
  the run script adds one and says `--- the last newline was added ---` after the end marker, so an `.expected` file always ends with a newline. The lane takes the lines between the
  first `--- TTY ---` and the last `--- end TTY ---`; a guest line equal to one of the markers is not supported.
  Test folder names must not contain spaces (PSL1GHT's `make` rules fail on them).
- A test program prints what it checks, then calls `fflush(stdout)` and `sysProcessExit(0)`. (The translated threaded
  tests `xlat_cthreads` and `xlat_cthreads_lse`, ticket 033, end with the C library's `exit()` from the generated
  `main`, which ends the run as cleanly; see `docs/translator.md`, "On the PS3 (033)".) A program that never
  exits runs into the timeout and fails. Because the exit status is lost, a failing check must show in the output,
  which then differs from `.expected`.

## Limits

- HLE is not the firmware: RPCS3's own versions of the system libraries behave like the real ones only as far as
  RPCS3's authors have matched them. A pass here is not a pass on a real PS3.
- The Null renderer draws nothing and the Null audio plays nothing. Anything about how a frame looks or sounds needs
  the owner (RPCS3 on the Mac, then the real PS3).
- No audio port without the firmware: the guest's `audioInit` fails with `80010002` (`CELL_EINVAL`), so
  `audioPortOpen` fails too. Tests simulate the port's read index instead (013, `docs/input.md`); the real port is
  checked by the owner in RPCS3 with the firmware.
- A guest that crashes does not end RPCS3: it stands still until the time runs out. A write to address 0 left the line
  `·F ... VM: Access violation writing location 0x0 (unmapped memory)` in `RPCS3.log` (064). A wrong line of a guest that then never ends does
  reach `TTY.log`, also without `fflush`, when the line is complete.
- The guest's exit status is lost: RPCS3 exits 0 whatever `sysProcessExit` is given.
- Programs must not run threads whose output order is not fixed: the expected file is compared whole.
- Booting an `.elf` crashes; always boot the `.self`. (The `.fake.self` also boots and gives the same TTY, but the lane uses `.self`.)
- Linux x86-64 only: the scripts stop on any other machine. macOS headless runs are out of scope.
- The run folder must not be under `/tmp` or `$TMPDIR`: RPCS3 refuses to start when its config folder is in a
  temporary location, so `tools/rpcs3-run.sh` makes its folder under `/var/tmp`. Do not set `TMPDIR=/var/tmp`.
- A run takes a few seconds; RPCS3 compiles the program's code with LLVM before running it (`RPCS3.log` shows `PPU: LLVM: Compiled module ...` lines during a run).

## Checklist for the Mac

Visual and audio checks need RPCS3's window, so the owner does them on the Mac. Firmware is never in the repo or in a
cloud session.

1. Download RPCS3 for macOS (Apple silicon) from RPCS3's official website and open it.
2. Download the PS3 system software update file from Sony's official PS3 system software update page (search for it
   by that name; this repo does not link it). Keep the file outside the repo.
3. In RPCS3 choose File > Install Firmware and pick that file. Wait until it finishes.
4. Build a `.self` (`bash tools/build-sample.sh <workdir>` on a machine with the PS3 SDK) and copy it to the Mac.
5. Choose File > Boot and pick the `.self`. Boot the `.self`, not the `.elf`.
6. Find the TTY log under `~/Library/Caches/rpcs3/` (`TTY.log`) and compare it with the program's `.expected` file.
7. Look for: a window that shows what the program draws, no crash dialog, no `Firmware is missing` message, and
   the TTY lines in the order the program prints them.

## Linux setup

Run `bash tools/rpcs3-setup.sh` once. It installs the pinned build above, unpacked (`--appimage-extract`, no FUSE
needed), to `/opt/rpcs3` (`RPCS3_PREFIX` changes the prefix). It checks the SHA-256 before unpacking, leaves nothing
new in the prefix when it fails, and prints `rpcs3: already installed` on later runs without any network request. On
every run it also makes sure the Ubuntu package `libegl1` is installed (`apt-get update`, then
`apt-get install -y --no-install-recommends libegl1`), the one library RPCS3 needed here. The install folder must not
be under `/tmp` or `$TMPDIR`: the script refuses such a prefix. It stops with a message naming the folder when
`rpcs3/` already exists without this build's stamp. The lane also needs the PS3 SDK (`bash tools/ps3dev-setup.sh`).

## Updating RPCS3

1. Pick a build from RPCS3's `rpcs3-binaries-linux` releases on GitHub. The tag is `build-<full commit hash>`; the
   AppImage is named `rpcs3-v<version>-<commit count>-<short hash>_linux64.AppImage`, as in RPCS3's
   `.ci/deploy-linux.sh`. Download it, and take its size and SHA-256.
2. Put the new version, commit, URL and SHA-256 in `tools/rpcs3-setup.sh` and in `docs/rpcs3.md`.
3. Regenerate the 76 names: fetch `rpcs3/Emu/Cell/lv2/sys_prx.cpp` at that commit from `raw.githubusercontent.com`,
   take the entries of `g_prx_list` whose second value is 0 (`{ "libname.sprx", 0 }`), and put them in
   `tools/rpcs3-run.sh` with the new commit in its comment. The count may change.
4. Run `bash tools/ps3-emulator-lane.sh` and the ticket checks again, then update `docs/third-party.md`.
