---
verdict: APPROVE
round: 1
---
# Code review

## Lanes run again
In the lanes container (`ps3-homebrew-lanes`, `ps3dev-opt` at `/opt`), from the repo root:
- all lanes and checks: `PRIVATE_WORDS=/scratch/private-words.txt bash .pipeline/018-asset-packs/checks.sh` printed
  `ALL CHECKS PASSED`. That run covers host (`host lane: <n> passed, 0 failed`, `kart_pack_test` included), big-endian
  (`kart_pack` included), ps3-emulator (`kart_frames` and `kart_packs_frames`), ASan+UBSan on `kart_pack_test`, the
  `-mgeneral-regs-only` compile of `pack.c`, regeneration byte for byte, `pkg -l`/`sfo -l`, the APPID refusal, the
  clean-repo build and scope. checks.sh deletes its logs on success, so this run left no per-lane counts.
- own probe 1 (hostile packs): `/scratch/rev018/fuzz.c` linked with `pack.c` and `asset.c` under
  `-fsanitize=address,undefined`. 300,000 mutations of `pack_test.kpk`, each in an exact-size `malloc` buffer. The
  mutations: random byte flips; aligned words set to special float and size bit patterns (+-0, NaN both signs, +-inf,
  +-denormal, +-1.5 and +-1.0 and the next float past each, FLT_MAX, 0xFFFFFFFF, 0xFFFFFFF8); entry-table
  offset/size rewrites; truncation at every length with the header size patched. Every pack that opened was checked
  independently: each vertex position finite and inside kart space, every index below the vertex count, all pointers
  inside the buffer, texture and portrait sizes, name lengths. Result: `opened 166707 refused 133293 bad 0`, with no
  sanitizer report.
- own probe 2 (`make-pack.py` escapes):
  - `driver1.texture=../secret.png` refused: "must name a file in the pack folder";
  - `/etc/secret.png` refused, with the same message;
  - a glTF buffer `uri` of `../secret.bin` refused by `assetc.py`: "not a plain relative file name";
  - a symlink inside the folder that points outside it is followed (see nit N1).
- The repo was left unchanged apart from this file (`git status --ignored` before and after).

## Plan conformance
- Acceptance criteria:
  - host and big-endian tests: met.
  - `kart_frames`: 017's hash is unchanged (checks.sh diffs `replay1*.h` and `kart_frames.expected` against
    base_sha).
  - `kart_packs_frames`: met, and it matches the triage's M4 fixture list.
  - `.kpk` round trip and `--pkg`: met. The SFO has `CATEGORY GD` and `KPAK00001`, and APPIDs outside the range are
    refused.
  - No personal data, nothing built in the repo: met.
  - checks.sh passes: met.
  - RPCS3 on the Mac: pending (main session).
- Triage M1 (format rules) and M2 (kart space, float bits compared as integers): implemented in `pack.c` as written.
  - `ordered()` maps -0.0 to 0.
  - Negative denormals map below 0, so `y` bounds of -denormal are refused.
  - NaN and Inf are refused by the exponent test.
  - `offset > size` is checked before `size - offset`, so nothing wraps.
  - The overlap test cannot overflow, since everything is at most 2 MiB.
  - The asset readers check the index range (`ASSET_E_INDEX`).
- The shader and drawing:
  - `draw_kart` binds position at offset 0, normal at 12 and UV at 24, stride 32, matching the `.pmsh` vertex.
  - Floats and texels are passed to the RSX unswapped (big-endian on the PS3), and the A8R8G8B8 layout matches
    `.ptex`.
  - Indices are 16-bit, at `block + vbytes`, which is 32-byte aligned.
- `packs.c`:
  - It stats each file before reading, refusing empty files and files over 2 MiB.
  - The read loop stops on error or a zero-length read, frees the buffer when the read is short, and always closes
    the file.
  - The path buffer of 96 bytes is ample for `%.15s`.
  - File buffers are freed after the upload.
- Select screen:
  - restart keeps each player's choices, and a pad that joins gets the first driver;
  - the replay build skips the select and scan;
  - `choice` is always kept modulo `packs_driver_count`.
- Art: `default-pack.py` draws everything from code (boxes, quadrant textures, badge plus initial in the project's
  own font). The driver names are generic words, so D17 is respected.
- Out-of-scope changes: none. The `docs/plan.md` diff since base_sha is the main session's ticket-adding commit
  `2a10ff6`, not the implementer's.
- Owner's checks: open. An empty owner result keeps the ticket In review. It does not block this verdict.

## Findings
### [minor] A pad that drops during the select, unconfirmed, blocks the race from starting
- Where: `apps/kart/source/main.c:742-767` (`select_step`), via `join_players` (`main.c:682-697`), which always
  keeps existing players.
- Failing scenario: two players are at the select, and player 2's wireless pad turns off before they press Cross.
  `ready[1]` stays 0 and `all` is never 1, so player 1 cannot start a race until that pad reconnects or someone quits
  with SELECT+START. In 017 the next race simply counted the connected pads.
- Suggested fix: in `select_step`, drop players whose pad is disconnected, compacting `pad_of`, `choice` and
  `ready` as `begin_select` would. Alternatively, treat a disconnected player as ready.

### [minor] docs state XMB behaviour of the GD package that nobody has observed
- Where: `docs/packs.md`, "Installing a pack". The sentences: "it does not appear as something to start, and the
  XMB's Game Data Utility shows and deletes it".
- Failing scenario: the report's "Known gaps" says it is not yet known whether RPCS3 and the XMB install and show a
  GD package with no `ICON0.PNG`. If they do not, the docs mislead the owner. AGENTS asks for no RPCS3 or PS3 claims
  without evidence.
- Suggested fix: word the sentences as expected behaviour until the RPCS3 or owner check confirms them, or confirm
  them in the main session's RPCS3 run and cite the log or screenshot.

### [nit] make-pack.py follows symlinks out of the pack folder
- Where: `tools/make-pack.py:150` (`convert`, `open(path)`); `SAFE_FILE` checks only the name.
- Failing scenario: `alpha.png` is a symlink to `../secret.png`. The tool packs it without complaint (probe 2). The
  impact is low, since it is the user's own folder and machine.
- Suggested fix: refuse a file when `os.path.realpath(path)` is not inside `os.path.realpath(folder)`, or document
  that symlinks are followed.

### [nit] RSX memory taken by a pack that fails partway is not returned
- Where: `apps/kart/source/packs.c:58-77` (`add_pack`). The author knows about it.
- Failing scenario: none realistic at the limits: about 2 MiB per pack, 17 packs, against the RSX heap.
- Suggested fix: `rsxFree` the blocks taken for this pack on the error path.

### [nit] Normals and UVs are not checked for NaN or zero length
- Where: `game/kart/src/pack.c:139-155` (`open_mesh` checks positions only), and
  `apps/kart/shaders/kartlit.vcg` (`normalize`).
- Failing scenario: a hand-made pack with a zero or NaN normal draws that kart's pixels with an undefined light
  factor. This is cosmetic only, and the race is unaffected.
- Suggested fix: optional. Refuse non-finite normals and UVs in `open_mesh`, as positions are refused.

### [nit] docs/asset-converter.md "Limits" is now out of date
- Where: `docs/asset-converter.md`: "No PS3 program loads these files from disk yet". The report flags it.
- Failing scenario: packs now load `.pmsh` and `.ptex` from disk inside a `.kpk`, so the docs mislead.
- Suggested fix: the main session updates the line at close. The file is listed in the plan's scope.
