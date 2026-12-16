---
verdict: PLAN_CHANGES
round: 1
---
# Plan review: 003 emulator lane spike

## Verdict
PLAN_CHANGES. The plan reaches a sensible answer (firmware blocks the cloud lane) and is well scoped on privacy. But
the run script's spec has two real defects: it assumes GNU `timeout` on macOS, and its "this run's TTY" rule is
undefined when RPCS3 truncates the log. Two claims about RPCS3 are wrong against the source. One check can fail on
a right implementation, and one writes outside its sandbox. The ticket also never tests whether the firmware gate
can be bypassed without firmware. Line numbers refer to `01-plan.md` unless a file is named.

Source checked: the RPCS3 tree in the scratchpad (`rpcs3/rpcs3.cpp`, `rpcs3/Emu/System.cpp`,
`Utilities/File.cpp`, `rpcs3/headless_application.cpp`). I did not run `checks.sh` and did not touch firmware.

## Findings

1. **[major] `timeout -k 5 <seconds>` does not exist on macOS, the lane's primary host (l.63, l.70).**
   The Mac has no `timeout` (only with Homebrew coreutils, as `gtimeout`). The script that is supposed to "work on
   macOS and Linux" (Decision 2) dies with "command not found" on the owner's machine. The checks run only on Linux,
   so nothing catches this. Separately, with `-k`, GNU `timeout` returns 137, not 124, when it had to send KILL
   after TERM. RPCS3 may ignore or slow-handle TERM, so "exit 124 = timeout" is not reliable. Exit 137 would
   currently be reported as `failed (exit 137)`.
   Fix: say how the script gets a timeout on both OSes. Options: use `timeout` or `gtimeout` if found, else a small
   pure-bash watchdog (background the command, `sleep`, `kill -TERM`, then `kill -KILL`). Map "the watchdog fired"
   to `rpcs3: timeout` and exit 124 regardless of the child's status (124 and 137). Add a check with a fake that
   traps TERM so the KILL path is exercised, and a PATH with no `timeout` at all.

2. **[major] "TTY output written during this run" has no defined algorithm, and the obvious one is wrong (l.66-68,
   l.103).** Source: `Emulator::Init` opens `TTY.log` with `fs::rewrite + fs::append`
   (`rpcs3/Emu/System.cpp:481-483`), and `rewrite` includes `trunc` (`Utilities/File.h:52`). So RPCS3 truncates the
   file in place on each boot (same inode, size drops to 0, then grows). The edge-case line says "whether the file
   grew or was replaced" but not how to tell. A size-offset approach fails: the old file is 100 bytes, the new run
   writes 150, the size after is 150 >= 100, and the script prints from byte 100 and loses the first 100 bytes.
   Another case: RPCS3 fails before `Init` (the temp-location refusal at `rpcs3.cpp:1000`, or a crash on start).
   The old `TTY.log` is not touched and the script prints a previous run's output as this run's.
   Fix: have the script remove (or move aside) the existing TTY log before starting RPCS3, then print the whole file
   afterwards. RPCS3 truncates it anyway, so nothing is lost. Add checks with fakes that (a) truncate then write
   fewer bytes, (b) truncate then write more bytes than the old content, (c) write nothing and leave a stale file,
   (d) leave no file. The current check (`checks.sh:110-113`) only tests the append case.

3. **[major] Check 3 sets `XDG_CACHE_HOME=''` and `XDG_CONFIG_HOME=''` (`checks.sh:96`), which sends RPCS3 to the
   filesystem root.** RPCS3 uses `getenv` and does not treat empty as unset (`Utilities/File.cpp:2744-2748` for the
   cache dir, `2704-2708` for the config dir). Empty values make it use `"" + "/rpcs3/"`, which is `/rpcs3/` at the
   root of the host. As root it will create it. That puts config and `TTY.log` outside `$L/home`, pollutes the
   machine, and means the real run is not isolated. The run script's own default `${XDG_CACHE_HOME:-$HOME/.cache}`
   treats empty as unset, so it would look in `$HOME/.cache/rpcs3/TTY.log` while RPCS3 wrote to `/rpcs3/TTY.log`.
   The spec also ignores RPCS3's Linux order: `XDG_CACHE_HOME`, then `XDG_CONFIG_HOME`, then `$HOME/.cache`
   (`File.cpp:2744-2748`).
   Fix: in the check use `env -u XDG_CACHE_HOME -u XDG_CONFIG_HOME ...` (and `-u RPCS3 -u RPCS3_TTY_LOG` rather than
   setting them empty). In the plan's TTY-path rule, mirror RPCS3: `XDG_CACHE_HOME` if set, else `XDG_CONFIG_HOME`
   if set, else `$HOME/.cache`, with "set" meaning set, as RPCS3 does. Better, let the script export a known
   `XDG_CACHE_HOME`/`HOME` for itself only when the user passes an override.

4. **[major] The "temporary location" description is wrong, so the stated mitigation is incomplete (l.23-24,
   l.104).** The check is on the directory RPCS3 is installed in (`get_emu_dir()`), compared with Qt's `TempLocation`
   (`rpcs3/rpcs3.cpp:998-1011`). It is not about the config or cache folder. It also honours `TMPDIR`, not only
   `/tmp`. Consequences:
   - The `HOME` under `/var/tmp` trick does nothing for this rule. What makes the checks work is that
     `$RPCS3_PREFIX` is under `/var/tmp`.
   - If an agent session sets `TMPDIR=/var/tmp` (some do), every check install is refused and check 3 fails with an
     unrelated message.
   - The setup script allows any `$RPCS3_PREFIX`, including `/tmp/...`, and installs fine, but the result can never
     run.
   - RPCS3 has `--allow-any-location`, which the plan never mentions.
   Fix: correct the l.23-24 text and the doc's "temporary-location rule" in `docs/rpcs3.md`. Have setup refuse (or
   warn about) a prefix under `/tmp` or `$TMPDIR` before downloading. Have checks.sh use `TMPDIR=` explicitly for
   the real run, or a different `mktemp -d -p`.

5. **[major] Check 2a/3 can fail a correct implementation on a clean session: `apt-get` is a fake, so `libegl1` is
   never installed (`checks.sh:30-35`, `54-55`).** The plan requires setup to install `libegl1` when
   `dpkg-query` says it is missing. The checks replace `apt-get` with a recorder and the real `dpkg-query` is
   used in 2a. On a fresh agent container without `libegl1`, setup "installs" it into the fake, and check 3 then
   starts the real RPCS3, which cannot load `libEGL.so.1` and fails with a loader error (exit 127 or 1), not 3.
   This container happens to have `libegl1`, so the problem is hidden here. The plan also says in l.22 that
   `libegl1` was "the only library `ldd` reported missing", so this is exactly the fresh-container case.
   Fix: either run 2a with the real `apt-get` and `sudo`, or put a `dpkg-query` fake that says "installed" for 2a
   and make check 3 skip with a clear FAIL message ("libegl1 not installed, run apt-get install") when
   `ldd rpcs3/usr/bin/rpcs3` reports missing libraries. State in the plan which one is the rule.

6. **[major] Scope gap: the plan never tests whether the firmware gate can be passed without firmware.** The
   source's gate is narrower than "firmware is required". `System.cpp:2825-2846` returns `firmware_missing` only
   when `liblv2.sprx` is absent from `dev_flash` AND some library in `g_prx_list` is not forced to `:hle` (it
   returns missing if any entry would otherwise be LLE'd). Whether a PSL1GHT sample (all HLE modules, no firmware
   files) boots under a custom config with every library set to `:hle` is exactly the question the ticket asks, and
   it needs no Sony file. The plan tried only the default config. I have not run it and it may well still fail
   later (fonts, `liblv2` itself), but "cannot, because of firmware" is a stronger claim than the evidence shows.
   Fix: before declaring the blocker, run RPCS3 once with `--config <file>` (or an edited custom config under the
   throwaway `HOME`) setting `Libraries Control` to all-HLE. Record the result in `docs/rpcs3.md` Evidence either
   way. If it boots, the whole decision changes (a cloud lane exists). If it fails, the evidence is stronger and the
   doc can list the next error. This is cheap and fits "spike".

7. **[major] The `ok` verdict is unreachable for most PSL1GHT samples, and the lane has no way to assert anything
   (l.69-70).** The default sample, `rsxtest`, loops until the pad quits. A program that never exits ends in
   `rpcs3: timeout`, exit 124, which is neither ok nor failure in the plan. Also, headless quit depends on RPCS3's
   `autoexit` setting (`System.cpp:4313`; `on_stop` in `headless_application.cpp:142` is a no-op), which the plan
   did not verify or set. As specified, the "lane command" cannot say pass for the two things it is meant to run
   (010 and later): a program that logs a result to TTY and then returns, and a program that logs and then idles.
   Fix: say what pass means for the lane. At minimum, add an optional `--expect <text>` or an `EXPECT` variable:
   exit 0 and print `rpcs3: ok` if the TTY output contains it, even if the program ran to timeout. Or state in
   the plan that a timeout is a lane failure and that test programs must call `exit`, and verify with a fake that
   the quit path works (config `autoexit`). Pick one, and put it in the acceptance criteria and check 3.

8. **[major] Firmware-missing detection reads "the output", which may include guest TTY text (l.69-70).** If the
   script greps the combined stdout/stderr and the TTY block for `Firmware is missing`, a guest that prints that
   string (or a fake in the checks) yields exit 3 for a run that booted. Meanwhile the real message goes to stderr
   through `report_fatal_error` and then `std::abort()` (`rpcs3.cpp:221-229`), giving a signal death, not an exit
   code. Under `timeout` that is 134; in a bash watchdog it is also 134; in other wrappers it differs.
   Fix: capture RPCS3's stdout and stderr to a temp file, separate from `TTY.log`; match on that file only, and
   require a non-zero exit as well. Say that the message goes to stderr. Add a check where a fake exits 0 and
   writes `Firmware is missing` into TTY: the verdict must be `rpcs3: ok`.

9. **[minor] Paths with spaces and relative paths.** The plan says "absolute program path" (l.63) but does not say
   how it is made absolute (`realpath` is absent on stock macOS older than 13; use `cd "$(dirname ...)" && pwd -P`).
   `$RPCS3`, `$RPCS3_PREFIX` and the program must be quoted; the Mac default path
   `/Applications/RPCS3.app/...` is fine, but `~/Library/Caches` under a user name with a space is not. Add one
   check: a program, RPCS3 fake and TTY log in a folder with a space in its name.

10. **[minor] macOS details not covered.** `LC_ALL=C.UTF-8` does not exist on macOS (the locale is unknown there,
    Qt falls back with a warning), so set it only on Linux. `QT_QPA_PLATFORM=offscreen` is also unverified on the
    macOS build. The plan marks the Mac run unverified, which is right; also say in the doc that the Mac default
    paths (`/Applications/RPCS3.app/Contents/MacOS/rpcs3`, `~/Library/Caches/rpcs3/TTY.log`) are unverified.
    macOS' cache dir comes from `$HOME/Library/Caches` in the source (`File.cpp:2744-2748`, Apple branch), so that
    path is right for the default config. A `portable/` folder next to the binary changes the config dir
    (`File.cpp:2643-2647`) but not the TTY log; say so only if the doc mentions portable mode.

11. **[minor] `rpcs3-setup.sh` drops conventions that `cross-setup.sh` has (l.56-57).** `cross-setup.sh` passes the
    proxy variables through `sudo -n env ...`, and treats `apt-get update` output containing `Failed to fetch` or
    `E:` as a failure, because `apt-get update` can exit 0 on a failed fetch. The plan says only "as root or through
    `sudo -n`". In a cloud session behind a proxy the non-root path will hang or fail, and the checks cannot see it
    (the sudo fake ignores its arguments). Fix: say "same apt handling as `tools/cross-setup.sh`" and add a check
    that, as non-root with a `sudo` fake, the proxy variables arrive in the recorded call. `build-sample.sh` also
    keeps `die()` with a script-name prefix; the plan should say messages are prefixed `rpcs3-setup:` and
    `rpcs3-run:`, since checks grep them.

12. **[minor] Setup checks leave gaps.**
    - A stamp that exists but holds a different SHA is not tested. The plan says "matching stamp" (l.55) but only a
      missing stamp is checked (`checks.sh:83-87`).
    - A failed `curl` (non-zero exit) and an interrupted run (kill between extract and `mv`) are not tested. The
      "leaves nothing in the prefix" promise is only checked for a bad checksum.
    - A fake `uname` for macOS (`Darwin x86_64`) is not tested; only aarch64 Linux is.
    - Disk space: 84 MB download plus an unpack of the same size; the temp folder is under `mktemp -d` (probably
      `/tmp`, on a small tmpfs). Say where the download goes if `/tmp` is small.
    - The `-o` fake parses only `-o <file>` as separate words, which matches the spec; keep the spec literal.

13. **[minor] Acceptance l.71-81 and check 4 verify structure, not truth.** Check 4 greps for `Firmware is missing`
    and the SHA, but nothing proves the "log lines quoted above" are real output from the run. The report should
    paste the unedited script output and the doc quote should be a verbatim copy; say so, and check that the quoted
    block equals a line range of the saved real log, or at least that the `Evidence` section contains the
    `Reason:` line RPCS3 prints (l.25-26) as well. The checklist also says to boot a `.self` while the only
    evidence is for `.elf`; state that `.self` booting is untested, or run the `.self` that `build-sample.sh`
    already produces through the same script (it prints the same missing-firmware line either way).

14. **[minor] Check 5 enforces a rule the plan never states (`checks.sh:150`).** "AGENTS.md Toolchain section has at
    most 5 lines" is a hidden criterion. Add it to the acceptance list, or drop the line from the check.
    The Toolchain section currently has 4 non-empty lines, so a one-line addition passes, but a right
    implementation that adds two lines would fail with no explanation in the plan.

15. **[minor] Check 6 and 7 details.**
    - The email regex scans the whole repo, including `.pipeline/` of other tickets. Any `an address of the form name, at sign, host`-shaped
      text there fails this ticket for something it did not touch. The plan's own rule ("no email-shaped strings")
      is fine; just scope the check or say it is repo-wide.
    - `PRIVATE_WORDS` makes the check unrunnable for anyone who does not hold the file, and the plan's step 4 says
      "path the main session gives". Say what the implementer does if the main session gives none (stop and ask,
      not skip).
    - Check 7 compares the working tree to `base_sha`, so the base must be an ancestor; `65a8fd2` is a commit here,
      so it is fine. It excludes only the `003` folder. After close, `docs/plan.md` changes in the close commit,
      which is not an issue now, but note it.

16. **[minor] Decision 2 overstates "the same command serves both" (l.34-36).** The setup half is Linux-only and the
    run half is unverified on macOS. The honest statement is: tested on Linux against a fake and the real
    missing-firmware path; the macOS run is unverified. Make the unverified list explicit: macOS timeout,
    macOS TTY path, `LC_ALL`, offscreen platform. The doc's "Headless from a session on the Mac" already says
    unverified; mirror this in AGENTS.md's row so a future ticket does not rely on it.

## Notes
- Verified against source: `--headless` exists (`rpcs3.cpp:391`, `816`). `Booting '%s' failed!\n\nReason: %s` is the
  message (`rpcs3.cpp:1356`) and the reason text `Firmware is missing` is `System.cpp:159`. Headless failure goes to
  stderr then `std::abort()` (exit 134 under a shell). TTY and logs both land in the cache dir on Linux and macOS
  (`get_log_dir()` returns `get_cache_dir()` off Windows), so `~/.cache/rpcs3/` in l.27 is right for the default
  environment. It is `$XDG_CACHE_HOME/rpcs3/` or the config-home fallback otherwise.
- `AppRun` ends in `exec AppRun.wrapped`, so `timeout` signals reach RPCS3 and not a wrapper shell. Fine as planned.
- Privacy: the plan keeps Sony's URL out of the files and checks for it, which is good. The checks do not stop
  someone adding a firmware file with an unlisted extension (for example a renamed `.PUP`). The ELF-magic and
  extension test is a reasonable floor; consider also failing on any file over 5 MB.
- Determinism: fakes cover ok, timeout and failed. The real run depends on the network (84 MB, PSL1GHT clone) and the
  SDK at `/opt`, so `checks.sh` is not runnable offline; say so in the plan's "Lanes and checks".
- I did not run `checks.sh`, did not download RPCS3 or anything from Sony, and did not edit the plan or the checks.
