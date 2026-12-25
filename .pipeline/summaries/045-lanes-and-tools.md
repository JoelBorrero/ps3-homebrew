---
status: done
base_sha: 0705835
rounds: 2 of 3
---
# 045: Package versions

**Goal:** the owner always knows which build of a program is installed: a package keeps its name and ids, and its version is higher than every one handed over before.

## What changed
- **`tools/package.sh <program> [VARIABLE=value]`** is the only way to make a package for the owner. `tools/package.sh starfall` gave 01.01, after 01.00. The number is one above
  the highest in the table on any local or remote branch and in any other worktree, also when it is not committed there.
- It builds in an empty folder, unpacks the package with the SDK's tools and compares both version fields, title, APPID and content id. Only then it writes the row and the
  package, with a `package.txt` (commit, SHA-256, variant). After a failure nothing is left behind.
- **`apps/versions.txt`** holds the last version of each of 19 programs. Plain `make pkg` still says 01.00: "not handed over".
- **`make -j pkg`** works in a clean folder and packs the new program after a change. Before, it failed, or kept the old package.
- A setting that changes nothing, such as a misspelt one, stops the script. The profiling build of Switch Breakout has its own title.

## Decisions
- The coordinator makes packages, one at a time, and commits and pushes the row at once (`AGENTS.md`). In a merge the higher number wins.
- The version is not in the programs themselves; RPCS3 shows it in its list.

## Deferred (backlog, "From 045")
- An old `build/` in Breakout's generator, and the time of `package_test.sh`.

## Lanes and results
- `tools/checks.sh 045-lanes-and-tools`, complete, ended ALL CHECKS PASSED in 56 minutes: host 55 passed, big-endian 40, ps3-emulator 13, switch-ps3-emulator 11, 0 failed;
  32 package cases and 17 package jobs passed. switch-host was not run: no test there reads a changed file.
- The run before it was stopped: two tests met their time limits on an overloaded Mac. Both passed alone.
- Not tested: a real PS3.

## Owner's checks and results
Open at the close, as in 044. Handed over 2026-12-24: Hello PS3, Sprites and Text, Kart Racer and Starfall, all 01.01, with 044 in them.
1. With Starfall 01.00 installed, install `starfall.pkg` 01.01. RPCS3 names version 01.01, replaces the old one and shows the version in its list, and the high score is still there:

## Plan doc update
The online doc gets the same changes as `docs/plan.md`: this ticket's row and "Where we are".
