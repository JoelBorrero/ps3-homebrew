---
verdict: PLAN_CHANGES
round: 1
---
# 015 plan review (adversary, plan mode)

## What I verified
- **Matrix layout.** rsxtest uploads `transpose(<column-major vectormath Matrix4>)`, which is row-major, for
  `mul(M, v)` in its `.vcg` (`rsxtest/main.cpp:466,481-482`). Decision 2 uploads `m[r*4+c]` as is, which matches. The
  plan is right.
- **Depth.** `GCM_SURFACE_ZETA_Z24S8` is already bound (`engine/ps3/video.c:79`). In Z24S8 the clear value `0xffffff00`
  is depth 1.0 and stencil 0. `GCM_LESS` is `0x0201`, `GCM_CLEAR_Z` is 1 and `GCM_CLEAR_S` is 2. The viewport has a
  z scale and offset of 0.5/0.5 over the range 0..1 (`video.c:131-136`), so NDC z -1..1 maps to depth 0..1, as the
  plan says. `rsxSetZMinMaxControl(ctx, u8 cullNearFar, u8 zClampEnable, u8 cullIgnoreW)` exists, and
  (FALSE, TRUE, FALSE) is what rsxtest uses. All the geometry sits between about 3 and 8 units from the eye, well
  inside near 1 and far 20.
- **Attributes and indices.** `GCM_VERTEX_ATTRIB_NORMAL` is 2, which is Cg's `NORMAL` (rsxtest binds it the same
  way). Stride 32 matches `.pmsh`. `GCM_INDEX_TYPE_16B` is 1. The RSX reads the big-endian indices and floats as
  they are. In one block per mesh, the index data starts at 768 bytes (cube) or 512 bytes (pyramid), both aligned.
  `assetc header` arrays are `aligned(16)`.
- **Lane counts.** Host is 3 today (asset, segments, sprite), so 4 with `mat4_test` is right. The emulator has 4
  today (hello, lane_selftest, sprites, triangle), so 5 is right. The emulator lane prints `PASS <path>`, which
  check 3's `^PASS .*$t$` matches.
- **Build.** `apps/sprites/Makefile` already compiles all of `engine/src`, links `-lm` and makes
  `<name>_vpo.h`/`_fpo.h`, so a copy of it for basics3d builds `mat4.c` and exposes `basics3d_vpo`/`basics3d_fpo`.
- **Reference simulation.** I wrote my own float64 model of decisions 3 and 4: the scene, z-buffer and 7x7 sample
  rule. It is in the scratchpad and is not part of the repo. Results:

  | Size | Overlap (pixels) | Samples | Samples in the overlap |
  |---|---|---|---|
  | 1280x720 | about 2578 | about 3500 | 7 |
  | 960x1080 | about 5800 | — | 19 |
  | 720x480 | about 1150 | — | 2 |

  Every visible face got samples at every size. The darkest visible face, the cube's -x face, comes out near
  (49, 24, 11) against the background (16, 32, 64). That is outside 24 on R and B, so `blank` fails as it should.
  Each face's colour is constant, because all its vertices share one normal, so per-vertex lighting and RSX rounding
  stay well inside the tolerance of 24. The samples keep 3 pixels from every edge, which covers fill rules, float32
  versus float64, and the edges where the two objects cut into each other.

## Findings

### Major
1. **The depth-order proof is weak (Lanes and checks 2, decision 4's overlap rule).** The `--no-depth` image fails
   `check`, but almost entirely because of each object's own faces. With culling off and no z-buffer, the cube's
   and the pyramid's back faces paint over their front faces. In my model, 299 samples differ at 1280x720, and only
   7 of those 299 samples fall in the overlap.

   As planned, the checks would still pass for an app where depth works inside each mesh but not between the meshes.
   Two ways that can happen: the depth buffer is cleared per mesh, or the cube always lands on top. In both cases
   only the few overlap samples would fail. The 500-pixel overlap rule allows as few as 0 samples there, which is
   2 at 720x480 in my model. So nothing ensures the headline claim ("only the depth test keeps the cube from
   covering it") is ever tested.

   Fix:
   - (a) `make` asserts at least about 20 samples where the cube also covers the pixel and the pyramid wins.
     Adjusting the translations, which the plan already allows, can reach that number.
   - (b) Add a second test-only image, for example `make --cube-over`, with depth inside each object and the cube
     painted over the pyramid wherever they overlap. `check` must exit 1 on it, and its FAIL lines must fall in the
     overlap.
   - (c) Keep `--no-depth` as the gross check.

### Minor
2. **`video_clear_depth` runs while depth writes are off (decision 7).** `video_begin_frame` turns depth write off
   (`video.c:147`), and decision 6 calls the clear after it. rsxtest clears with depth write already on. RPCS3 ignores
   the mask on clears, but I have no evidence either way for a real RSX, and if the mask applies, the clear does
   nothing on the `real-ps3` lane. Fix: `video_clear_depth` calls `rsxSetDepthWriteEnable(ctx, GCM_TRUE)` before
   `rsxClearSurface`, and its header says depth write is left on.
3. **Check 2's `.pmsh` leak check does nothing before the commit (checks.sh, `git status --porcelain -- apps/basics3d
   | grep '^??.*\.pmsh'`).** While `apps/basics3d/` is wholly untracked, and it always is when the implementer and
   adversary run the checks, `git status` prints only `?? apps/basics3d/`. Fix: `git status --porcelain
   --untracked-files=all`, or `find apps/basics3d -name '*.pmsh'`.
4. **Vertex bindings per mesh (decision 6).** The plan lists the bindings once, then "per mesh the four uniforms and
   `rsxDrawIndexArray`". Each mesh has its own block, so both `rsxBindVertexArrayAttrib` calls must be repeated per
   mesh with that mesh's offsets. If they are bound once, the cube is drawn with the pyramid's vertices. Fix: say so
   in decision 6.
5. **`M_PI` under `-std=c11` (decision 2, host lane).** The host lane compiles with `-std=c11 -Werror`. glibc hides
   `M_PI` in strict C11, so `mat4.c` or `mat4_test.c` would fail to build if it uses `M_PI`. Fix: the plan says to
   define the project's own constant, or to take radians only and let callers convert.

### Nit
6. Check 3's `-lm` test (`grep -qE '"\$CC".*-lm|-lm'`) is satisfied by the header comment the plan asks for. Match
   the compile line instead, for example `grep -qE '"\$\{srcs\[@\]\}".*-lm'`.
7. Decision 8's usage line leaves out `--no-depth`, and the plan never says where the flag goes. The wording in
   Lanes and checks 2 ("draw order reversed ... draws in order") contradicts itself. Fix: state
   `make [--no-depth] <out.png> [<w> <h>]` and "pyramid then cube, no z-buffer".
8. "Each face visible in the picture has at least one sample" could trip on a 1-pixel silhouette sliver at another
   size. Making it "each face with at least 200 visible pixels" is sturdier. My model shows no such sliver today.
9. Decision 2 does not give the argument types for `mat4_look_at` and `mat4_mul_vec4`, for example `const float
   eye[3]`.
10. `lanes:` leaves out `big-endian`. `mat4` is portable and nothing about byte order changes, so this is acceptable.
    Running `bash tools/big-endian-lane.sh` (3 passed) as a regression check costs little, since `engine/src` changes.

## Scope
The scope fits the ticket: one new app, `mat4`, one new function in the video module, the reference script, docs.
Check 7's list of allowed files matches "Files in scope", and check 6 already allows `$REF` and 014's test inputs. No
commercial content. The models and shaders are made for this project.

## Verdict
PLAN_CHANGES. Fix the depth-order proof (finding 1), and preferably findings 2 to 5. Everything else in the plan
holds up against the SDK headers, rsxtest and the repo.
