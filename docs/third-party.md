# Third-party files and libraries

Every third-party file or library added to the repo gets a row here, with its licence and the ticket that added it.

| Name | Version | Licence | Source | Files | Ticket |
|---|---|---|---|---|---|
| ps3dev SDK (prebuilt toolchain: GCC 13.2.0 for the PPU, PSL1GHT headers and libraries, `cgcomp`, `pkg`, `sfo`, `fself`) | `nightly-2026-12-16` | The ps3dev repo has no licence file; the parts are GPL (GCC, binutils, GDB, whose man pages and headers are in the SDK) or PSL1GHT's MIT licence; see the SDK's own files | https://github.com/ps3dev/ps3dev/releases/tag/nightly-2026-12-16 | Not in the repo; downloaded by `tools/ps3dev-setup.sh` | 002 |
| Cg Toolkit | 3.1 (April 2012) | NVIDIA "License For Customer Use of NVIDIA Software" (proprietary; `usr/local/Cg/docs/license.txt` in the tarball) | https://developer.download.nvidia.com/cg/Cg_3.1/Cg-3.1_April2012_x86_64.tgz | Not in the repo; downloaded by `tools/ps3dev-setup.sh` | 002 |
| PSL1GHT | `17aa4365e5697663491f524bab9027ffa03ff74c` | MIT (`LICENSE` in the repo, "Copyright (c) 2011 PSL1GHT Development Team") | https://github.com/ps3dev/PSL1GHT | Not in the repo; sample sources fetched by `tools/build-sample.sh` | 002 |
| Ubuntu cross toolchains: `gcc-powerpc64-linux-gnu` 4:13.2.1-2ubuntu1, `gcc-aarch64-linux-gnu` 4:13.2.0-7ubuntu1 (GCC 13.3.0) and glibc `libc6-dev-ppc64-cross` 2.39-0ubuntu8.2cross1, `libc6-dev-arm64-cross` 2.39-0ubuntu8cross1 | Ubuntu 24.04 packages | GCC: GPL (see `/usr/share/doc/cpp-powerpc64-linux-gnu/copyright`); glibc: LGPL 2.1 or later, with GPL-2 and other permissive parts (see `/usr/share/doc/libc6-dev-ppc64-cross/copyright`) | https://packages.ubuntu.com/noble/gcc-powerpc64-linux-gnu | Not in the repo; installed by `tools/cross-setup.sh` | 004 |
| QEMU user mode (`qemu-user`) | 1:8.2.2+ds-0ubuntu1.20 | GPL-2 as a whole, with LGPL, BSD and MIT parts (see `/usr/share/doc/qemu-user/copyright`) | https://packages.ubuntu.com/noble/qemu-user | Not in the repo; installed by `tools/cross-setup.sh` | 004 |
