> Working note kept as the source that docs and code comments cite. Paths starting `scratch/`,
> `ico-dumps/` or `ico-pc-wt/` name the maintainer's local work files, frame dumps and
> worktrees, which are not in the repository (dumps hold disc content; logs describe testers'
> devices). The numbers quoted from them here are the record.

# DATEPROOF (v0.11.6): one DATE set-up for the three shadow composites, and what no-volume pictures draw for nothing

Nothing was configured, built or run as the game. All replays used the int-built tool
`build-host/int-linux-x64/port/render/rd_replay_tool` (v0.11.5's code), one at a time under
`flock scratch/replay.lock`, `nice -n 10`, `LP_NUM_THREADS=2`, lavapipe. Every output is under
`scratch/v0116/design/dateproof/` (called `dp/` below); each output file starts with its
command line (`cmd:`). Code citations are to the worktree `ico-pc-wt/DATEPROOF` (int/v0116
at 0488cc4ad).

Three kinds of claim are kept apart: **[proven]** from the code and the disc data, **[measured]** on
lavapipe from the dumps, **[inferred]** (not measured, not proven).

Profiles used:
- `mali`: `ICO_VK_FAKE_LIMITS=mali ICO_VK_FAKE_NO_DST=1 ICO_VK_FAKE_NO_DUAL=1` plus the tile-class
  switches the real Mali has and lavapipe does not (the fake leaves the class "immediate-mode":
  `ICO_RD_SHADOW_MERGE=1 ICO_RD_PASS_AREA=on ICO_RD_CLEAR_CARRY=on ICO_RD_CLEAR_SKIP=on
  ICO_RD_LAST_STORE=on ICO_RD_AURA_BOX=on ICO_RD_BLUR_FOLD=0 ICO_RD_GLOW_FOLD=0`), `--present 1612x720`
  (1x; `--aspect 21:9` is refused on the 848-wide Pixel dump: "a dump drawn at 2.189 cannot show 21:9",
  so no aspect is given anywhere). DATE by the R8 snapshot, two-pass blend, DATE cut on. Glow is not
  switched off (the tool has no switch; nothing here touches it). The fog path is "inplace" on
  lavapipe, "copy" on the device (log :73): it does not touch the composites.
- `pixel`: `ICO_VK_FAKE_LIMITS=moltenvk`, `--enhanced --resolution 2364x1080 --full-height --full-pixel
  --present 2364x1080`. DATE through the stencil bit (local read yes on lavapipe), DATE cut off.

A correction to the brief's background first: on the snapshot path there is **no stencil set-up**. The
R8 snapshot is drawn in a pass of its own (`rd_date_cut.c:307-385`, `rd__date_snapshot`) and the DATE
draw tests it in its fragment shader (`sprite.hlsl:354-357`, `common.hlsli:377-385`
`gs_date_discard`). The clear/set stencil set-up (`rd_replay_tiler.c:50-122`) exists only on the
stencil path (devices with local read: the Pixel, the Adreno 710, Turnip).

---

## Q1. NEXT_CUTS R2.3's shared set-up: **holds** (proven for every retail disc; the survey's refutation is wrong)

### The three things R2.3 asks for

1. **The composites' DATM is 0 [proven].** The game sets TEST 0x3400D for all three
   (`ico2/seki/src/Shadow.c:215-216`, `shadowHostCompositeBegin`; the PS2 packet's TEST 0x34000 at `:508`
   with ATE off there; the replay takes the host call): bit 14 (DATE) set, bit 15 (DATM) clear, ATE 1, ATST 6 (GREATER), AREF 0, AFAIL 0 (KEEP).
   `rd_state.h:139-141` decodes that to `RD_DATE_DEST_ALPHA_0` ("date 1" in the listing). Every DATE
   draw in the seven dumps is one of the three composites, all `ate 1 atst 6 aref 0 afail 0 ... blend 4
   fix 0 fba 0 ... date 1 ... mask f` (`dp/lists/*.txt`, grep "date [12] ": 21 lines, 3 per dump).
2. **The alpha a composite writes is As = min(255, (At x Av) >> 7) on every blend path [proven].**
   - The texture function: TCC 1, MODULATE (`common.hlsli:398-410`; `gs_math.hlsli:172-175`).
   - FBA is 0 (listing "fba 0"), so the stored alpha is As (`common.hlsli:851-855`, `:886-890`).
   - Dual-source: alpha blend factors ONE/ZERO whatever the colour equation (`rd_pipeline.c:631-633`),
     `c0.a = a / 255` (`common.hlsli:906`). An integer n / 255 is stored back as n.
   - Two-pass fallback (`rd__expand_no_dual`, `rd_pipeline.c:571-618`): the colour pass's mask is RGB
     only (`:597`), and its alpha pass writes `c0.a = As` with blending off (`:600-604`,
     `common.hlsli:859-861`).
   - The VD-7 one-level rounding is RGB only: the alpha never blends.
   - Nothing on any path reads the destination's alpha to make the written alpha.
   - Av is the composite's vertex alpha, `GlobalStageSetting.shadowBlend[i]` cast to a byte
     (`Shadow.c:514-517`, i = 3, 2, 1 for SHADOW2, SHADOW1, SHADOW0 in that order).
3. **The largest level alpha is shadowDepth (at most 80 on any disc) [proven].**
   - The count's alpha is 0x80 or 0 (`rd_shadow_one.c:99`, `:113`), and the box reduce is an average
     (`blit.hlsl:192-206`).
   - Each level is a copy sprite with vertex colour {128,128,128,shadowDepth}, MODULATE, TCC 1
     (`Shadow.c:454`, `:500-502`), so level k <= (level k-1 x D) >> 7.
   - The filters are convex, so a filtered texel is never above its sources' maximum: GS bilinear
     `common.hlsli:422-436`; above 1x, box and B-spline taps with non-negative weights,
     `sprite.hlsl:254-300`.
   - So SHADOW0 <= D, SHADOW1 <= (D x D) >> 7, SHADOW2 <= (D x SHADOW1) >> 7.

### The disc data (read-only, from the images in the main checkout's baserom/)
- `stageData[].shadowDepth`: 60 or 72 on all seven discs (`dp/shadow_depth.txt`, script
  `dp/scripts/shadow_depth.py`, through `tools/unused_content_audit.py`'s ELF reader; copied into
  `GlobalStageSetting` at `sceneManager.c:216`).
- `shadowBlend[1..3]` = 40, 80, 120 (`sceneManager.c:217-220`).
- The `.ssb` stage files overwrite the whole `GlobalStageSetting` (`charFileManager.c:1269`, `:1289`).
  Every `.ssb` in every pack on all seven discs (61 a disc, 8 on jun26; `dp/ssb.txt`, script
  `dp/scripts/ssb.py`): shadowDepth 45..80, shadowBlend[1..3] <= 128.
- The largest alpha any composite can write, over every tuple seen: **56 (0x38)**
  (`dp/bound.txt`, `dp/scripts/bound.py`). The top bit is never set.
- The one way past it is the stage-setting debug menu: shadowDepth and shadowBlend can be edited up to
  128 (`Shadow.c:2229-2236`). D = 128 with B[1] = 128 gives exactly 0x80 at the SHADOW0 composite
  (`dp/bound.txt`, last lines). So the build must check the bound at run time (see the brief below);
  it cannot assume it.

### Pixel evidence [measured]
Run `dp/scripts/run_states.sh` gave four states a dump: SCENE after 0, 1, 2 and 3 composites, with
every later command made a NOP (`--nop 3:<next>-99999,4:0-99999,...,12:0-99999`; the state commands
stay). Each state is written by `--pass-dump` into `dp/pass/<dump>/<profile>/S<k>/`, and
`dp/scripts/msb.py` compares their alpha (`dp/msb.txt`).

| dump (profile) | MSB set before | composite 1 changed / 0->1 / 1->0 / max alpha written | composite 2 | composite 3 |
|---|---|---|---|---|
| slow-195541 (mali) | 252594 of 466944 | 9893 / 0 / 0 / 20 | 8004 / 0 / 0 / 25 | 6794 / 0 / 0 / 22 |
| slow-195621 (mali) | 80069 | 42030 / 0 / 0 / 29 | 36019 / 0 / 0 / 31 | 31393 / 0 / 0 / 25 |
| slow-195651 (mali) | 0 | 37068 / 0 / 0 / 22 | 32832 / 0 / 0 / 22 | 30436 / 0 / 0 / 6 |
| v17565 (mali) | 170441 | 3247 / 0 / 0 / 20 | 2554 / 0 / 0 / 25 | 1998 / 0 / 0 / 22 |
| v1545 (pixel) | 0 of 2553120 | 1267410 / 0 / 0 / 20 | 1153100 / 0 / 0 / 25 | 1044457 / 0 / 0 / 22 |
| v2278 (pixel) | 0 | 1362809 / 0 / 0 / 20 | 1271620 / 0 / 0 / 25 | 1198614 / 0 / 0 / 22 |
| v746 (pixel) | 0 | 0 (no volume) | 0 | 0 |

- **The top bit flipped at 0 pixels**, in either direction, at any composite of any dump.
- The level maxima are exactly the formula's: SHADOW0/1/2 = 72/40/22 (D = 72) and 80/50/31 (slow-195621,
  D = 80) (`dp/levels.txt`).
- The written maxima are the formula's to the unit: 20/25/22 and 29/31/25.
- The most common written values are 0x14/0x19/0x16, which is Av x 0x80 >> 7 at fully covered texels.

### Why the pixel survey's reading fails
`rd_shadow_one.c:113-114` writes 0x80 into the **count** target. That value is then scaled by
shadowDepth/128 at every level (at most 80/128) and by shadowBlend/128 at the composite. The resolve's
0x80 never reaches SCENE.

### Verdict
- Every composite draws only where the destination's top bit is 0 (DATM 0) and writes As <= 56. So the
  bit DATE tests is the same before and after each composite, at every texel.
- A retaken snapshot (or a retaken stencil set-up) would hold exactly the bits of the first one.
- Reusing the first is **exact**, whenever the run-time bound (below) holds.

---

## Q2. The stencil-companion alternative: exact where it applies, but **not needed**, and it costs more than Q1's route

### The proof (it applies to any DATE draw, not only these)
- On every path the alpha a fragment writes is computed from the source alone: As, or As | 0x80 under
  FBA. This holds for dual-source, the two-pass alpha pass, and the exact read (Q1 item 2), so
  "written alpha >= 0x80" is decidable in the shader.
- With DATM 0 and AFAIL KEEP, a drawn fragment's bit goes from 0 to MSB(As), so bits only go 0 -> 1.
- So a colour-mask-0 companion drawn **after** the colour draw(s) keeps stencil bit 6 equal to the
  destination's top bit. It has the same vertices, scissor, alpha test and stencil DATE test, it
  discards unless As >= 0x80, and it REPLACEs bit 6.
- The composite's own draw cannot set the bit, because its stencil op applies to every fragment that
  passes. The one exception is with `VK_EXT_shader_stencil_export`: the reference would come out per
  fragment as MSB(As) << 6.

### Where it breaks (counterexamples)
- **DATM 1:** bits go 1 -> 0. The companion would have to clear the bit where As < 0x80 (still
  computable, but it is a different draw).
- **AFAIL FB_ONLY:** failing fragments write alpha too. The companion must then cover every fragment
  that passes DATE, not only those that pass the alpha test.
- **A draw whose primitives overlap:** the colour draw tests the bits from before the draw (the
  snapshot's semantics), but a later primitive of the companion sees an earlier primitive's bit. If the
  last primitive at a texel writes As < 0x80 after an earlier one wrote >= 0x80, the companion leaves 1
  where the alpha's bit is 0.
- The composites are one sprite each (`n 2`), so none of these applies to them.

### Count on each profile [proven from code, MB derived from target sizes]
| profile | today a volume picture | Q2 companion | Q1 shared set-up |
|---|---|---|---|
| Mali (snapshot, 1x 912x512) | 3 snapshots, 3 R8 passes, 2 SCENE breaks, 6 composite draws (two-pass) | 1 snapshot, 1 R8 pass, 0 breaks; **+2 fill draws (clear + set bit 6 from the R8 snapshot), +3 companion draws, the composites tested by stencil (new pipeline keys)** | 1 snapshot, 1 R8 pass, 0 breaks; no new draw or key |
| Qualcomm Adreno 740 (snapshot, 3x 1728x1344) | the same counts | the same as Mali | the same as Mali |
| Pixel (stencil path) | 3 set-ups = 6 full-box draws + 6 local-read barriers | 1 set-up + 3 companions: -1 draw, -4 barriers | 1 set-up: **-4 draws, -4 barriers** |

Bytes Q1 saves on the snapshot classes, from the attachment sizes [derived]:
- One R8 pass = R8 load + store + SCENE sampled. One SCENE break = colour store + load. There is no
  depth on the two cut passes (DATE cut).
- **Mali 1x:**
  - each R8 pass: 0.45 + 0.45 + 1.78 MiB;
  - each break: 1.78 + 1.78 MiB;
  - 2 of each: **about 12.5 MiB a volume picture and 4 passes**.
  - The 10 s lines show 2.0 "an alpha write since" retakes a replay in most blocks (`evidence/179/ico-pc.log:879`, `:923`, `:1341`, ...).
- **Adreno 740 at 3x:** 2 x (2.21 + 2.21 + 8.86) + 2 x (8.86 + 8.86) = **about 62 MiB a picture**.
  At DATECUT's 0.02 ms a MB that is about 1.2 ms [inferred].

### Verdict
- Q2 is exact for the composites, but not needed: Q1 holds.
- Q2 adds new GPU work: stencil-tested composite keys and a fill from a sampled R8 texture. On the
  Mali-G52 that would need a self-test (rule 3).
- Q1 only removes passes. Build Q1 (DATEONE below). Keep Q2 written down for a DATM 1 or
  FB_ONLY DATE draw, if one ever shows up in a dump. None does today.

---

## Q3. No-volume pictures: **confirmed** — three whole-area DATE set-ups (Pixel) or three snapshots plus three empty SCENE passes (snapshot classes) for composites that draw nothing

Code [proven]:
- With an empty made box, `rd__shadow_box_screen` returns true with rect 0x0 (`rd_shadow_box.c:718-721`).
- Then `rectMeet(dateArea, sbox, &dsb)` fails, so `dateArea` stays the sprite's whole area
  (`rd_replay.c:3486-3489`).
- `prepareDrawEx` takes the snapshot there on the snapshot path (`:2734`, through `:3490`).
- `bindDrawEx` begins SCENE's pass (`:2851-2857`), and on the stencil path draws the set-up
  (`:2861-2862`, called at `:3606`).
- Only then does the empty box return (`:3611-3617`), moving the write serial "as the whole draw's"
  (`:3616`). That forces the next composite to take its own set-up again.

v746 has no `SHADOW_STRIP` (`dp/lists/frame-20261112-110824-v746.txt`: reset 3:6, resolve 3:13,
composites 3:42/47/52). Passes, from `--stats --pass-times`:

**Pixel profile** (`dp/stats/v746_pixel.txt`) [measured on lavapipe]:
| pass | what | effect on a picture target |
|---|---|---|
| 3 list 0 SCENE 2364x1080 | ends at the count's `rd__replay_end_pass` (`rd_shadow_one.c:223`) | the break NOVOLBREAK keeps |
| 4 shadow count 848x448 | CLEAR, 0 draws, stored 1.4 MB | none: zeros read only by the levels |
| 5-7 SHADOW0-2 | 1 sprite each, zeros in, zeros out | none: read only by the composites |
| 8 list 3 SCENE | **3 set-ups** ("DATE stencil draws 0 (3 setups)", `:96`): 6 draws (date_clear, date_stencil) + 6 local-read barriers over the whole 2364x1080, then 0 composite draws; fog, lists 4-6 | the set-ups write bit 6 only, which nothing reads afterwards: a later DATE draw takes its own, since its pass record no longer matches |

**Mali profile** (`dp/stats/v746_malitile.txt`) [measured on lavapipe]:
| pass | what | effect |
|---|---|---|
| 3 list 0 SCENE 848x448 | ends at the count | kept |
| 4 count, 5-7 levels | as above | none |
| 8, 10, 12 DATE snapshot (R8) | 1 draw each, reasons: the first 1, an alpha write since 2 (`:101`) | none: the R8 is read only by DATE draws, and these draw nothing |
| 9, 11, 13 list 3 SCENE | **0 draws each**: begun by the composite's `bindDrawEx`, ended by the next snapshot or the fog | none: a LOAD/STORE round trip of SCENE |
| 14 on | the fog, lists 4-6 | kept |

Without the merge switch (`dp/stats/v746_mali.txt`) a "stencil clear temporary" pass appears too. The
real Mali merges (log :472), so the tile-switched run is the Mali's shape.

### What NOVOLBREAK may skip and what it must keep (Pixel, stencil classes: NOVOL's scan takes the window only where `dateStencil` is on, `rd_no_volume.c:282`)
- **May skip:**
  - the count pass (pass 4);
  - the three level passes (5-7);
  - the three composites with their set-ups (6 draws, 6 barriers), through the existing `rd__no_volume_skip` (`rd_no_volume.c:619-639`).
- **Must keep:**
  1. SCENE's pass ended at the resolve's place, as `rd_shadow_one.c:223` ends it today. List 3's SCENE
     pass is then begun by its next SCENE draw (the fog), with LOAD.
  2. The owed zeros of the count (or the reduced count) and SHADOW0-2. They are recorded as CLEAR-only
     passes no later than the first foreign reader, or the replay's last `endPass` for readbacks
     (`rd__no_volume_flush`, `rd_no_volume.c:641-689`). They are not recorded where the target already
     holds zero (the "holds zero" flag HANDOFF_VERIFY item 1 names).
  3. For the first rc, the reset and the merge's stencil store as today, so that the only difference
     from today is the passes and draws above. NOVOL's skipped reset and dropped 2.4 MB stencil store
     are exact (NOVOL.md:93-98), but were part of the build that flickered; keep them for a second step.
- **Must not** keep SCENE's pass open across the window (NOVOL round 2's hypothesis 1).
- **Expected on v746 at the Pixel row:**
  - passes = today - 4 + the owed clears: 0 when the previous picture had no volume either, else up
    to 4 small ones, at the levels' sizes and the count's or reduced count's;
  - DATE set-ups 3 -> 0;
  - draws -6 -3 (the set-ups and the three level sprites);
  - every PNG byte-equal.

### A smaller exact cut for every class (found here, not in the plan)
A composite whose source level's made box is empty draws nothing at all.
`madeFind(src, prod)` returns `RD_SB_WHY_COUNT` with an empty box, and
`rd_sb_map_sprite` returns empty for an empty source (`rd_shadow_box.c:193-196`).
`rd__no_volume_skip` (`rd_no_volume.c:619`), already called at the top of `doScreen`
(`rd_replay.c:3466`), could also return true for such a composite: it flushes the run and moves
the write serial, as today's empty return does. That costs **0 bytes in rd_replay.c**.

It needs a query in rd_shadow_box.c: is this ordinal a `ROLE_COMPOSITE` whose made box is empty, with
the target's scale >= 1 (`:693-694`)? It removes:
- on the snapshot classes: the 3 R8 passes and 3 empty SCENE passes of a no-volume picture (-6 passes);
- on the stencil path: the 3 set-ups.

It also covers what NOVOL leaves out: the snapshot classes (refused for DATE, "not taken (DATE 1)" in
`dp/stats/v746_mali.txt:101`), and windows with strips that are all off-screen (NOVOL.md open item).
It changes no pass break that exists for a draw. Exact by the same argument as Q3's table: nothing
skipped has an effect on any target. It belongs in NOVOLBREAK or DATEONE (the coordinator's choice).

---

## Q4. The subpass read as the other route

- **What it gives [proven]:**
  - `RhiLimits.localReadSubpass` (`vk_device.c:3247`) makes `localRead` true and `dateStencil` on
    (`rd_profile.c:462-476`).
  - DATE then goes through the stencil set-up inside the pass (`rd_replay_tiler.c:50-122`), with no R8
    snapshot and no SCENE break. **DATEONE's pass savings (2 R8 passes, 2 breaks, about 12.5 MiB on the
    Mali) are moot there.**
  - What DATEONE still saves on that route: 2 of the 3 set-ups (4 draws, 4 by-region barriers) in
    volume pictures. The empty-box cut saves all 3 in no-volume pictures. The two compose.
- **The cost:**
  - Every RGBA8 render target is created with input-attachment usage and kept in GENERAL
    (`vk_device.c:1683-1701`). Whether the Mali-G52 r32 keeps its framebuffer compression then is not
    known [inferred risk; no citation found].
  - The read never ran on a device. Its self-test is `rd_date_selftest.c` (five samples, sabotage mode).
  - It is a new kind of GPU work on a driver that lost the device before (rule 3): it needs the
    self-test plus the probe.
- **Who can take which route** (DEVICES.md table 2, and the logs' "render passes:" lines):
  - **Subpass route** (VkRenderPass path, no local read):
    - M1 Mali-G52 r32p1, Vulkan 1.1 (`evidence/179/ico-pc.log:39`, "the subpass read off");
    - P1 PowerVR BXM, 1.1.170 (VkRenderPass, `v0111/evidence/204/ico-pc-v0110.log`);
    - I1 Intel HD 530 (the Intel driver row's VkRenderPass, a desktop).
  - **In-pass already** (dynamic-rendering local read):
    - P2 Pixel, Q3 Adreno 710 (DATE stencil);
    - T1/T2 Turnip: local read and raster order, so DATE goes through GS state as shader data where
      `rd_uber` takes it. Nothing to share there.
  - **Neither route, DATEONE only:**
    - Q1/Q2 Adreno 740 and Q4 Adreno 810 (Qualcomm, dynamic rendering, local read no). Forcing
      `legacy_passes` would allow the subpass, but Qualcomm's attachment read returned wrong colours
      (issue 89), so only its self-test could say.
    - M2 Mali-G52 r38p1, Vulkan 1.3: dynamic rendering, so not on the VkRenderPass path.
    - D3D11, OpenGL, and the Windows desktops without local read.
- **What a first-start probe must measure** (model `rd_local_probe.c`):
  - Order: after `rd_date_selftest` passes on the subpass path.
  - The frame:
    - list 0 with full-frame layers (Z GEQUAL, Z write, half the cells alpha 0x80), enough fill for a
      compression loss to show;
    - list 3: the three composites' shape (DATM 0, the shadow-box form);
    - the fog, and the reduction reading SCENE.
  - The two arms:
    - (a) the subpass read, every RGBA8 target remade with the usage and layout;
    - (b) the snapshot path **with DATEONE on**, the real alternative once DATEONE ships. Targets are
      remade without the usage (`rd__targets_remake`).
  - The timing:
    - SCENE at its real size;
    - blocks alternated (a, b, a, b) against clock ramps;
    - the least GPU time of each arm, from timestamps.
  - The rule: keep (a) only when it is not slower, within `RD_LOCAL_PROBE_TOLERANCE`.
  - Without timestamps (P1 has none), no probe and keep the snapshot path.
  - Log both times and the verdict on one line.
  - Lavapipe cannot answer this: the decision is the device's.

---

## Build brief: DATEONE (the verdict is yes)

**Rule, exact by Q1:**
- A DATE draw D does not make the next DATE draw on the same target retake its snapshot or stencil
  set-up when D is **top-bit-preserving**.
- "Top-bit-preserving" means, at every texel, D either writes no alpha, or draws only where the bit is
  0 and writes alpha < 0x80.

**Files:**
- New `port/render/rd_date_one.c/.h/.cmake`, included from `rd_date_cut.cmake` or `rd_perf_clock.cmake`.
- Hooks: `rd_date_cut.c` (`rd__date_snapshot`'s `rd__date_retake` call, `:323-324`, and the DATE
  cut's run rule) and `rd_replay_tiler.c` (`rd__replay_date_take`'s call, `:56-58`).
- `rd_store_plan.c`'s walk calls the new scan next to `rd__date_cut_scan_cmd`.
- One query in `rd_shadow_box.c` for the chain (`rd__shadow_box_role`, `madeFind`'s source and producer).
- **No byte in rd_replay.c.**

**The scan** (per replay, in the store plan's walk, beside the DATE cut's scan):
- Mark composite C_k (k >= 2) "shared" when:
  - the commands from C_(k-1) up to C_k are state commands, NOPs, or DATE draws of the group, all on
    the same colour target;
  - every C_j, j < k, of the group is top-bit-preserving.
- C_j is top-bit-preserving when it is in `compositeForm` (`rd_shadow_box.c:416-425`) and all of these
  hold:
  - test.date == `RD_DATE_DEST_ALPHA_0`;
  - `st->ds.fba == 0` (compositeForm does not check FBA);
  - and either the colour mask has no A, or Amax(C_j) < 0x80.
- Amax(C) is:
  - DECAL: Lmax(src);
  - otherwise: min(255, (Lmax(src) x the largest vertex alpha of C's vertices) >> 7).
- Lmax is worked down the box scan's chain:
  - Lmax(count target written by the resolve) = 0x80;
  - Lmax(level L in `levelForm` from S) = DECAL ? Lmax(S) : min(255, (Lmax(S) x L's largest vertex alpha) >> 7);
  - any other source: 255, which refuses unless its vertex alpha is <= 64.
- The source's content must be the chain's: the box scan's ROLE_COMPOSITE/`prod` pairing, which
  already refuses a source written since (`RD_SB_WHY_CHAIN`).

**The walk:**
- Snapshot path: in `rd__date_snapshot`, when `g_rdStoreOrd` is marked shared and the last snapshot was
  taken at the group's earlier composite, pass `r->writeSerial` as `heldSerial`. Then
  `rd__date_retake`'s existing tests (same target, area held, `sn->colorState` SHADER_READ) decide; an
  area not held still retakes the whole target, exactly as today.
- Stencil path: the same in `rd__replay_date_take`. Its `samePass` condition stays, so a pass break
  between composites still retakes.
- The DATE cut's scan: a shared composite does **not** close a run (`rd_date_cut.c`'s "DATE draw after
  an alpha write" close). The run from C_1 then reaches list 4's VU draws and closes undecided, so the
  composites draw in pass C with the depth. Without this, the cut mispredicts ("begun again", one extra
  pass, never a byte).

**State of the new draws:** none. Every draw keeps its key. On integer-scale snapshot rows, composites
1 and 2 move from the DATE cut's no-depth pipeline twin into the with-depth one, which composite 3 and
every fractional-scale row use today. DATECUT round 3 found that the twins differ at tie texels at
**fractional** scales on lavapipe (`v0115/handbacks/DATECUT.md:331-349`). At integer scales they were
byte-equal on 18 dumps. So the A/B must have integer and fractional rows.

**Self-test:** none needed by rule 3. There is no new kind of GPU work: fewer passes, existing pipelines
and pass shapes. It may ship on for the Mali-G52 and every snapshot class, and the stencil classes too.

**Switch and logs:**
- `ICO_RD_DATE_ONE=0|1` (tests), plus a `force` word that ignores the bound, for the sabotage test.
- Once-line, on: `rd: DATE one set-up: on: the shadow composites share one DATE snapshot or stencil
  set-up where none can set the alpha's top bit (level alpha at most L x vertex alpha A: at most X
  written); the same picture`
- Refusal line (first 8 then every 100th): `rd: DATE one set-up: a composite could write alpha X (level
  alpha up to L x vertex alpha A, frame F, command C): retaken as before`
- `RdPerfRecord.dateShared`, in the 10 s "DATE:" clause (`; S shared`) and in `--stats`.

**Tests:**
- `rd_date_one`, CPU cases:
  - retail tuples share: D 72 with B 40/80/120; D 80 with B 90/100/128;
  - D = B = 128 refuses at the SHADOW0 composite;
  - DATM 1, FBA 1, AFAIL FB_ONLY each refuse;
  - a non-state command between composites closes the group;
  - another target closes the group.
- Device frame (lavapipe, `ICO_RD_DATE_PATH=snapshot ICO_RD_BLEND=fixed`, the composites' shape):
  - on against off: SCENE byte for byte;
  - snapshots 3 -> 1;
  - passes -4.
  - The 128/128 frame: refused (3 and 3), and with `force` the bytes **differ**. This proves the test
    can see a wrong share.
- `rd_date_one_ab` over `tools/date_cut_dumps.txt` plus the three opening dumps and the four Mali dumps.
  A listed dump that is absent FAILS where `ico-dumps` exists. Rows:
  - mali: as `rd_date_cut_ab`'s plus `ICO_VK_FAKE_NO_DUAL=1`; integer 1x;
  - adreno: 3x, integer;
  - phone-snapshot: phone + `ICO_VK_FAKE_NO_DST=1`; fractional, DATE cut off;
  - phone: the stencil path;
  - plus the `_gl` twin.

  Expectations, derived from the code and today's counters in `dp/`:
  - Every PNG byte-equal, on against off.
  - The 6 volume dumps (four Mali dumps, v1545, v2278), snapshot rows:
    - snapshots 3 (the first 1, an alpha write since 2) -> 1 (the first 1), shared 2;
    - passes off - 4;
    - DATE cut passes 2 -> 0 at the integer rows, 0 -> 0 at phone-snapshot;
    - colour MB loaded and stored each lower by 2 x (SCENE W x H x 4 + R8 attachment bytes). The builder
      checks how the traffic counter counts the R8 pass's attachment under its scissor.
    - Depth MB: equal at the integer rows (the two cut passes had none). Lower by 2 x W x H x 5 each
      way at phone-snapshot (there they had the depth).
  - Stencil row (v1545, v2278): set-ups 3 -> 1; passes equal; draws -4, if `rd__replay_draw` counts the
    set-up draws (check `--stats`' draw counter).
  - v746 (no volume), DATEONE alone:
    - snapshot rows: snapshots 3 -> 1, passes -4;
    - stencil row: set-ups 3 -> 1.
  - v746 with the empty-box cut as well: snapshots 0 and passes -6 at the snapshot rows; set-ups 0 at
    the stencil row.
  - Off: nothing shared.

**Expected gain:**
- Mali, a volume picture: 4 passes and about 12.5 MiB of attachment traffic [derived]. In ms: not
  claimed (the Mali's log has no byte rate).
- Adreno 740: about 62 MiB, about 1.2 ms at DATECUT's rate [inferred].
- Pixel: 4 draws and 4 barriers over the box.

---

## Unverified

- That the run-time bound and the DATE cut's run rule build as described: nothing was built.
- That a texel reached by the box-reduced count is <= 0x80 under float rounding. Read from
  `blit.hlsl:192-206`: an average of values <= 0x80, rounded to the nearest unorm.
- The "draws -4" on the stencil row depends on how the stats count set-up draws.
- Whether the subpass route costs the Mali its framebuffer compression.
- The ms figures.
- How often the Mali draws a no-volume picture: the 10 s line has no empty-composite count. COUNTERS
  could add `shadowBoxEmpty` to it (the record already has it, `rd_shadow_box.c:774`).
- The lavapipe "mali" profile is the immediate-mode class with tile switches forced. The device's own
  passes (fog copy, wide barriers) differ outside the composites.

## Premises the code or data contradicted

- SURVEY_PIXEL §4 / plan: "the resolve writes alpha 0x80 so a composite can set the MSB". The 0x80 is
  the count target's. Composites write at most 56 (retail data) and 31 in the dumps. R2.3 holds.
- The brief's background: on the snapshot path there is no stencil set-up. The R8 snapshot is tested
  in the shader.
- NEXT_CUTS R2.3's "the count averages stencil bits": the one-draw count writes 0x80 / 0 per texel
  from the table (`rd_shadow_one.c:96-100`). Only the box reduce averages.
