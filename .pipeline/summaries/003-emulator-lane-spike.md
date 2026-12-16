---
status: done
base_sha: 65a8fd2
rounds: 2 of 3
---
# 003: Emulator lane spike

**Goal:** find out whether RPCS3 can run a PSL1GHT program without a screen in a cloud session, and turn the answer
into the PS3 emulator lane.

## What changed
- **The answer: yes, without firmware.** With RPCS3's default config a program fails with `Firmware is missing`. With
  all 76 firmware libraries RPCS3 can replace with its own versions forced to HLE (the value-0 entries of
  `g_prx_list` in RPCS3's `sys_prx.cpp`), plus Null video and audio, a PSL1GHT `.self` boots, prints to the TTY and
  exits. No Sony file is downloaded or needed.
- **Setup.** `bash tools/rpcs3-setup.sh` installs RPCS3 `0.0.44-20772-5a561078` (the Linux AppImage, pinned by
  SHA-256, unpacked) to `/opt/rpcs3`, and `libegl1` when missing. A second run prints `rpcs3: already installed`.
  It refuses an install folder under `/tmp` or `$TMPDIR`, which RPCS3 would refuse to run from.
- **Run one program.** `bash tools/rpcs3-run.sh <program.self> [seconds]` runs it headless with a fresh config and
  cache under `/var/tmp`, prints its TTY output between `--- TTY ---` and `--- end TTY ---`, and ends with
  `rpcs3: ok`, `rpcs3: timeout`, `rpcs3: firmware missing` or `rpcs3: failed (exit <n>)`.
- **The lane.** `bash tools/ps3-emulator-lane.sh` builds each PSL1GHT project in `tests/ps3-emulator/`, runs it, and
  compares its TTY output with `<test>.expected`. It ends with `ps3-emulator lane: 1 passed, 0 failed` in about 7 s.
  `AGENTS.md` names it as the PS3 emulator lane's command, for agents.
- **Self-test.** `tests/ps3-emulator/lane_selftest` prints the byte order and the C type sizes as the PS3 sees them,
  then `lane_selftest: done`, and calls `sysProcessExit(0)`.
- **`docs/rpcs3.md`.** The result, real output as evidence, how the lane works, its limits, a checklist for RPCS3 on
  the owner's Mac (with firmware the owner installs from Sony's site, never in the repo), Linux setup, and how to
  update RPCS3 and the library list.

## Decisions
- Agents run the PS3 emulator lane; the owner still checks anything visual, first in RPCS3 on the Mac, then on the PS3.
- A test passes on its TTY output and must call `sysProcessExit(0)`: RPCS3 does not pass on the guest's exit status.
- Each run gets a fresh config and cache, so no state carries over and the user's own RPCS3 config is never touched.
- The scripts are Linux x86-64 only; the Mac gets a by-hand checklist.
- RPCS3 refuses its config under `/tmp` as well as its install folder there, so run folders live in `/var/tmp`.

## Deferred
- Killing `rpcs3-run.sh` with TERM or INT leaves RPCS3 running; two parallel setups could nest the install
  (`backlog.md`).
- Test folder names cannot contain spaces (a PSL1GHT `make` limit), to be said by the lane (`backlog.md`).
- The cloud environment's setup script does not install RPCS3 yet; a session runs `bash tools/rpcs3-setup.sh` once.

## Lanes and results
- ps3-emulator: `bash tools/ps3-emulator-lane.sh` printed `ps3-emulator lane: 1 passed, 0 failed` for the
  implementer, the adversary and the main session, and gave the same output twice.
- The ticket's checks script printed `ALL CHECKS PASSED` for all three.

## Owner's checks and results
none

## Plan doc update
none
