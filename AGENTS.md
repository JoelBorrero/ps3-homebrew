# Engineering rules (agents)

## Project
Two tracks share one engine. Track A is an original C engine on PSL1GHT, the open-source PS3 SDK: it draws with the
RSX graphics chip, reads up to 4 controllers and plays sound. Track B is a research translator: a static recompiler
that turns the ARM64 code of Switch homebrew we compile ourselves into C, which the PS3 toolchain's GCC builds.

The first game is an original kart racer with 4-player split-screen. Characters, tracks, art and music are our own.

## Sources of truth
- The plan doc, a Claude Doc that needs the owner's account: https://claude.ai/artifact/ByDhQi7gtK4ugJXEtyXbg3
- [docs/plan.md](docs/plan.md) is its public copy, refreshed at every ticket close.
- If `docs/plan.md` differs from the doc, trust the doc.
- If the doc and the repo disagree about a ticket, the repo wins: a summary in `.pipeline/summaries/` on `main`
  means Done, and an open pull request means In review.

## Invariants
- No commercial game code, dumps, keys, firmware files or copied assets. No characters, tracks, art or music from
  existing games.
- Every third-party file or library added gets a row in [docs/third-party.md](docs/third-party.md).
- Byte order is explicit wherever data crosses between the PS3 (big-endian) and anything little-endian: Switch guest
  memory, file formats, assets.
- Tests are deterministic. No wall clock or unseeded randomness decides a result.
- Never skip, disable or weaken a failing check. Fix it at the root.
- No personal data in the repo: no names of people (say "the owner"), no email addresses.

## Lanes
The checks are the test lanes. A plan names the lanes its ticket must pass, in its `lanes:` line.

| Lane | Name in `lanes:` | Who runs it | Command |
|---|---|---|---|
| Host | `host` | Agents, Linux x86-64: the host's `gcc` | `bash tools/host-lane.sh` |
| Switch host | `switch-host` | Agents, in the lanes container with devkitPro's volume (see [docs/switch-toolchain.md](docs/switch-toolchain.md)): the host's `gcc` | `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh` |
| Big-endian | `big-endian` | Agents: 64-bit PowerPC GCC and QEMU user mode | `bash tools/big-endian-lane.sh` |
| PS3 emulator | `ps3-emulator` | Agents: RPCS3 headless with HLE libraries (see [docs/rpcs3.md](docs/rpcs3.md)); the owner for anything visual | `bash tools/ps3-emulator-lane.sh` |
| Switch PS3 emulator | `switch-ps3-emulator` | Agents, in the lanes container with `ps3dev-opt` and devkitPro's volume (see [docs/nxhello.md](docs/nxhello.md)): RPCS3 headless, as `ps3-emulator` | `PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh` |
| Real PS3 | `real-ps3` | The owner, on a PS3 running HEN | a checklist in each plan, first in 010 |

- `lanes:` is a comma-separated list of those names, or `none` for a ticket with no code.
- `tools/checks.sh` runs a ticket's lanes and the common checks. The ticket's scope and own checks are in
  `.pipeline/<NNN-slug>/checks.sh`, copied from [the template](.pipeline/templates/checks.sh). From any worktree:
  `PRIVATE_WORDS=<word list> bash tools/lanes-container.sh --whole 'bash tools/checks.sh <NNN-slug>'`. Only a whole
  run that ends `ALL CHECKS PASSED` counts.
- A test whose `generate.sh` ran out of time, or a `switch-ps3-emulator` test whose RPCS3 did, gets one second try, alone, at the end of the run. A line near the end names it.
  The implementation report explains each such line before the ticket closes: the load of those minutes, and how far the first try came (its log is in `checks/first/`).
  Without an explanation, or when the same job is named in two runs of a ticket, it counts as a hang and is looked into.
  With second tries a run can take over 90 minutes, so a container that old may still work.
- The script needs `origin/main` in git, and a `base_sha` that is a commit of it. Every new or changed test must run,
  so the plan's `lanes:` line names its lane.
- Logs are in `/tmp/ps3-homebrew-logs-<user id>/<worktree>-<number>/`, a folder for each run; `last` is the newest.
  Nothing removes old ones: delete them by hand.
- While working, run one test at a time: `bash tools/lanes-container.sh 'bash tools/host-lane.sh tests/host/<test>'`.
  A whole lane needs `--whole`: one such run at a time on a machine, the next one waits.
- `bash tests/tools/run.sh [<name>_test.sh ...]` tests `tools/` itself, in the lanes container. `tools/checks.sh` runs each file as a job of its own.
- Checks only a person can do (screens, sound, controllers, a real console) go in the plan's "Checks for the owner".
  Their results go in the implementation report. Until they are in, the ticket stays In review.

## Toolchain
Before a PS3 build, run `bash tools/ps3dev-setup.sh` once, then `source tools/ps3dev-env.sh` in each shell.
Build a sample with `bash tools/build-sample.sh <workdir>`.
For the big-endian lane, run `bash tools/cross-setup.sh` once first.
For the PS3 emulator lane, run `bash tools/rpcs3-setup.sh` once first.
For the switch-host lane, run `bash tools/devkitpro-volume.sh` once on a machine with Docker and devkitPro's pinned
image (the owner's Mac), then mount the volume in the lanes container with
`--mount type=volume,src=devkitpro-opt,dst=/opt/devkitpro,volume-subpath=devkitpro`; the full command is in
[docs/switch-toolchain.md](docs/switch-toolchain.md), "The lanes".
Details, hosts and versions: [docs/toolchain.md](docs/toolchain.md), [docs/cross-toolchains.md](docs/cross-toolchains.md).

## Packages for the owner
- A package for the owner is made only with `bash tools/package.sh <program>`, never with `make pkg`. The coordinator (the main
  session) makes it at the hand-over, one at a time, after `git fetch`. An implementer or a reviewer never does.
- `tools/checks.sh` builds its packages with `tools/package.sh --build`, which gives no version. Any agent may run such a command when a
  failed run prints it. What it makes is never handed over.
- Commit and push its row in `apps/versions.txt` at once, before the next package. The report and the message to the owner name the
  version.
- When two rows conflict in a merge, the higher version wins.
- How it works: [docs/toolchain.md](docs/toolchain.md), "Packages for the owner".

## Git
- Lifecycle: plan, implement, test, review, fix at the root.
- Run `git pull --ff-only` before starting.
- Use Conventional Commits.
- From ticket 002 on, each ticket gets one branch and one pull request. Ticket 001 went straight to `main`. The
  main session creates the ticket's branch from the latest `main` before planning (or uses the branch the session
  was given), records that commit as `base_sha` in the plan, pushes the branch with `git push -u origin <branch>`
  so later sessions can `git pull --ff-only`, and opens the pull request at close.
- Push the ticket's `.pipeline/<NNN-slug>/` files after each step, in `docs(pipeline): ...` commits that touch only
  that folder. A cloud session's files are lost when it ends.
- The implementer never commits and never creates branches.
- Before closing, review `git status` for build outputs, logs and temp files.
- Never commit secrets, keys, firmware or dumps.

## Pipeline
Non-trivial work follows [.pipeline/README.md](.pipeline/README.md). The main session plans, triages and closes. The
`adversary` agent reviews the plan and later the code. The `implementer` agent builds. They hand work over through
files in `.pipeline/<NNN-slug>/`.
