---
status: done
base_sha: e9c1067
rounds: 1 of 3
---
# 018: Asset packs

**Goal:** Kart Racer loads drivers and karts from packs anyone can make from their own PNG and glTF files and install
as their own PS3 package; a built-in default pack; a driver select before each race. Packs are cosmetic only.

## What changed
- **`game/kart/src/pack.c`** (portable, float-free): opens a `.kpk` (header, sorted entry table, `pack.txt` manifest,
  `.pmsh`/`.ptex` entries) and refuses anything outside the rules: sizes and offsets without wrap-around, no
  overlaps, a strict manifest grammar, 1 to 4 drivers, texture and mesh limits, and kart-space bounds with every
  vertex inside them.
- **Tools:** `tools/make-pack.py` (deterministic `.kpk`, `--c-array`, `--pkg` writing a `GD` game-data package for
  APPIDs KPAK00001 to KPAK99999; refuses paths outside the folder); `tools/default-pack.py` writes the default,
  example and test packs' art from code.
- **Packs:** `assets/packs/default` (Ember, Tide, Sunny, Moss in 017's colours, built into the game),
  `assets/packs/example` (Comet, Blaze), `tests/kart/pack_test` plus the committed `pack_test.kpk` and `.h`.
- **Game (`apps/kart`):** `packs.c` scans `/dev_hdd0/game/KPAK*` (first 16), skipping bad packs with a TTY line;
  a textured lit shader (`kartlit`); karts and HUD portraits from each player's driver; a driver select before
  each race. The replay build skips both, so 017's hash and `kart_frames` are unchanged.
- **Tests:** host `kart_pack_test` (92 cases, every 16-byte truncation, 10,000 seeded corruptions, ASan and UBSan),
  big-endian `kart_pack`, emulator `kart_packs_frames` (good, empty, missing, damaged, oversized and non-pack folders).
- **Docs:** `docs/packs.md` (format, model space, making and installing a pack, art you have the right to use),
  `docs/kart.md`, `docs/asset-converter.md`.

## Decisions
- One file per pack, read whole and checked before use; mesh and texture data stay big-endian for the RSX.
- Pack packages are game data (`GD`), not bootable; the APPID prefix `KPAK` marks them.
- No tool, format support or guide aimed at importing another game's assets (D17).

## Deferred
- Disconnect during the select, symlinks in `make-pack.py`, RSX memory on a failed upload, normal/UV checks, real-PS3
  and XMB checks (`backlog.md`).

## Lanes and results
- host 31 passed; big-endian 23 passed; ps3-emulator 9 passed. `checks.sh`: ALL CHECKS PASSED (implementer,
  adversary). Adversary fuzzing: 300,000 hostile packs, none out of range, no sanitizer report.

## Owner's checks and results
- RPCS3 on the owner's Mac (main session, at the owner's go-ahead): the example pack installed ("DLC" in RPCS3's
  installer); `kart: packs 2` with both packs' drivers; the select showed 6 drivers; Blaze from the example pack was
  picked and raced with its winged orange kart and HUD portrait, about 17 ms a frame.
- Real PS3 and the XMB's Game Data Utility: not run (HEN).

## Plan doc update
The Claude Docs connector cannot be reached from this session, so the doc was not updated. Make these changes there
(the same ones are in `docs/plan.md`): add the 018 and 019 rows and D17 (from the plan commit); Status board: 018
Done. "Where we are": 018 added with a sentence, 010 to 018 done; "Done": 018 closed after one round with a pack race
in RPCS3; "Next": 019, then 026 and 027. The changes listed in 005's, 013's, 016's, 017's and 020's to 025's
summaries are also still to make.
