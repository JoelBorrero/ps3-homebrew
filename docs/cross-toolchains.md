# Cross toolchains and the big-endian lane

How a cloud session (Linux x86-64, Ubuntu 24.04) gets the ARM64 and big-endian 64-bit PowerPC Linux cross compilers
and QEMU user mode, and how the big-endian lane uses them. Written by ticket 004. Nothing installed goes into the
repo: `bash tools/cross-setup.sh` installs five Ubuntu packages with `apt-get`. A second run makes no network request
and prints `cross: already installed`.

## Packages

Versions are recorded, not pinned: Ubuntu replaces package versions with security updates, so pinning exact versions
would break setup. The script installs by name on Ubuntu 24.04 only. These are the versions measured in the 004
session (`dpkg-query -W -f='${Version}' <package>`).

| Package | Version | What it gives |
|---|---|---|
| `gcc-powerpc64-linux-gnu` | 4:13.2.1-2ubuntu1 | `powerpc64-linux-gnu-gcc` 13.3.0, big-endian 64-bit PowerPC |
| `libc6-dev-ppc64-cross` | 2.39-0ubuntu8.2cross1 | glibc headers and static libraries for that compiler |
| `gcc-aarch64-linux-gnu` | 4:13.2.0-7ubuntu1 | `aarch64-linux-gnu-gcc` 13.3.0, little-endian ARM64 |
| `libc6-dev-arm64-cross` | 2.39-0ubuntu8cross1 | glibc headers and static libraries for that compiler |
| `qemu-user` | 1:8.2.2+ds-0ubuntu1.20 | `qemu-ppc64` and `qemu-aarch64` (QEMU 8.2.2) |

## Hosts

| Host | Used for | Result in the 004 session |
|---|---|---|
| archive.ubuntu.com, security.ubuntu.com | The five packages (`apt-get update` and `install`, plain `http://`) | Works with the default cloud network |
| pkg.devkitpro.org (also apt.devkitpro.org, downloads.devkitpro.org) | devkitA64 and libnx | HTTP 403 from devkitPro's own Cloudflare (`server: cloudflare`), even with the hosts allowed in the environment; `downloads.devkitpro.org` redirects (302) to `pkg.devkitpro.org` |
| Docker Hub (`registry-1.docker.io`) | The image `devkitpro/devkita64` | HTTP 429 (anonymous pull rate limit) |
| ghcr.io | Looked for the same image | 403: there is no such image |

How apt reaches the mirrors here: the container sets `https_proxy` (and `HTTPS_PROXY`) and no `http_proxy`, and
`/etc/apt/apt.conf.d/` has no proxy line. The mirrors are `http://` URLs, which apt fetches directly, with no proxy
involved (`curl http://archive.ubuntu.com/...` without the proxy variables also answers 200). `tools/cross-setup.sh`
runs `apt-get` directly as root; as another user it runs `sudo -n env <proxy variables> apt-get ...`, because `sudo`
drops the proxy variables. An `apt-get update` that exits non-zero, prints `Failed to fetch` or prints a line starting
`E:` stops setup. The devkitPro hosts and Docker Hub were not retried.

## Install time

A fresh install of the five packages in the 004 session's container took 133 s (`apt-get update` and `install`,
Ubuntu 24.04 mirrors). Installed size, from `dpkg-query -W -f='${Installed-Size}'` over the five packages and what
they pull in (64 packages from `apt-cache depends --recurse`): the 38 cross-named packages (`*-cross`,
`*-linux-gnu`, `qemu-user`) add up to about 377 MiB; all 64, including base libraries such as `libc6` that a fresh
machine may already have, about 405 MiB. For comparison, `du -sk` gives 58,864 KiB for `/usr/powerpc64-linux-gnu`
and 35,728 KiB for `/usr/aarch64-linux-gnu`. QEMU alone is `qemu-user`, 63,951 KiB (62 MiB).

## Type sizes

Read from each compiler's `-dM -E` output (`ppu-gcc` through `source tools/ps3dev-env.sh`; GCC 13.2.0 for the PS3's
`ppu-gcc`, 13.3.0 for the two Ubuntu cross compilers).

| Type | ppu-gcc | powerpc64-linux-gnu-gcc | aarch64-linux-gnu-gcc |
|---|---|---|---|
| pointer | 8 bytes | 8 bytes | 8 bytes |
| long | 8 bytes | 8 bytes | 8 bytes |
| int | 4 bytes | 4 bytes | 4 bytes |
| long long | 8 bytes | 8 bytes | 8 bytes |
| size_t | 8 bytes | 8 bytes | 8 bytes |
| long double | 8 bytes | 16 bytes | 16 bytes |
| char | unsigned | unsigned | unsigned |
| byte order | big-endian | big-endian | little-endian |

Both PowerPC compilers use the ELFv1 ABI (`_CALL_ELF 1`). `long double` differs: it is 16 bytes (IBM double-double)
for `powerpc64-linux-gnu-gcc` against 8 bytes for the PS3's `ppu-gcc`, so lane tests avoid `long double`. Nothing
checks this automatically yet.

## Big-endian lane

Run `bash tools/cross-setup.sh` once, then `bash tools/big-endian-lane.sh`. With no arguments it runs every test
in `tests/big-endian/` (or `$BE_TESTS_DIR`), in sorted order; with arguments it runs just those tests.

- **A test** is a `*.c` file, or a folder whose `*.c` files are linked together. If `<test>.expected` exists next to
  it (`name.expected` for `name.c` or the folder `name`), the program's output must equal that file.
- **Build:** `powerpc64-linux-gnu-gcc -std=c11 -O2 -mcpu=cell -Wall -Wextra -Werror -static`, then `$BE_CFLAGS`,
  then the sources, then `$BE_LDLIBS`. Both are split on spaces, and `*` in them is not expanded. `BE_CFLAGS` comes
  after the defaults, so a later flag overrides them (for example `BE_CFLAGS="-std=gnu11 -Wno-error"`); `BE_LDLIBS`
  is for libraries such as `-lm`. Tests link statically because a dynamic binary needs `qemu-ppc64 -L <sysroot>`.
- **Run:** `qemu-ppc64 <program>` under `timeout -k 5 $BE_TIMEOUT` (default 60 s), with stdin from `/dev/null`.
  `BE_CC` and `BE_QEMU` replace the compiler and the emulator.
- **Output:** one line per test, `PASS <test>` or `FAIL <test> (<reason>)` with reason `build`, `exit <n>`,
  `timeout`, `output` or `missing`, then `big-endian lane: <n> passed, <m> failed`. A failing build or program
  prints its messages indented below the `FAIL` line, and a wrong output its `diff -u`. The exit code is non-zero
  when any test fails, when no test is found, or when the compiler or QEMU is missing (the message says to run `bash
  tools/cross-setup.sh`). The lane builds in a `mktemp -d` folder and removes it on exit; its output is the same on
  every run.
- **The self-test**, `tests/big-endian/lane_selftest.c`, exits 0 only on big-endian with LP64 types and unsigned
  `char`; built for x86-64 or ARM64 it fails and prints a `byte order:` line. That is how the lane proves it really
  runs big-endian.

What a pass proves: byte order, integer and pointer sizes, and C semantics on a big-endian 64-bit PowerPC, built with
`-mcpu=cell` so the compiler emits no instruction the PS3's CPU lacks. What it does not prove: QEMU's PowerPC CPU is
not a Cell, so nothing is learned about timing, SPU code, RSX, or the PS3's memory layout. AltiVec works under QEMU
on aligned buffers.

## ARM64 programs

For ticket 020 and later: build a static ARM64 program and run it with QEMU user mode.

```sh
aarch64-linux-gnu-gcc -std=c11 -O2 -static -o hello-a64 hello.c
qemu-aarch64 ./hello-a64
```

Static linking avoids needing `qemu-aarch64 -L /usr/aarch64-linux-gnu`. ARM64 is little-endian, so data crossing to
the PS3 (big-endian) needs explicit byte order.

The translator's test programs are ARM64 assembly with no C library, built with `-nostdlib -static -no-pie`. They are
translated into C, and `qemu-aarch64` is the oracle for their output: see [translator.md](translator.md).

## Switch homebrew toolchain

devkitA64 and libnx are not installed here. devkitPro's servers answer 403 to this cloud machine and its Docker image
is rate-limited on Docker Hub (see Hosts). Ticket 005 builds libnx programs instead with devkitPro's Docker image,
pinned by digest, on the owner's Mac: `bash tools/switch-build.sh <dir>`. The route, versions, what a cloud agent can
do and what the ELF looks like are in [switch-toolchain.md](switch-toolchain.md). Tickets 020 to 023 use plain ARM64
Linux programs, built as above.
