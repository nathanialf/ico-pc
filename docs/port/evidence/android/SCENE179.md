> Working note kept as the source that docs and code comments cite. Paths starting `scratch/`,
> `ico-dumps/` or `ico-pc-wt/` name the maintainer's local work files, frame dumps and
> worktrees, which are not in the repository (dumps hold disc content; logs describe testers'
> devices). The numbers quoted from them here are the record.

# SCENE179 hand-back (issue 179, v0.11.13, phase 1: why the boat scene's scene pass is dear)

No repo edit, no commit, no build. Read from the W10 worktree (int/v01113, be2c74685). Ran only the built `build-host/int-linux-x64/port/render/rd_replay_tool` on the reporter's three dumps, one run at a time under `flock scratch/game-run.lock timeout 600 nice -n 10`, lavapipe, TMPDIR under scratch/tmpdir, with TESTING.md's `mali` fake row (`ICO_VK_FAKE_LIMITS=mali ICO_VK_FAKE_VENDOR=0x13B5 ICO_VK_FAKE_API=1.1 ICO_VK_FAKE_NO_DUAL=1 ICO_VK_FAKE_NO_VERTEX_STORES=1 ICO_RD_VU_RECORD=compute ICO_VK_FAKE_NO_DST=1 ICO_VK_FAKE_NO_DYNAMIC=1`, `--resolution 1x`, `--aspect 21:9` (stage 3: 16:9, its frame is 688 wide)). Lavapipe gave counts only; every millisecond below is from the phone's log. Read-only Python (`python3 -I`, scripts outside the dump folders) read the dumps' command lists, payload and VU meshes in rd_dump.c's layout.

Everything is under `scratch/v01113/scene179/`: `s42/`, `s43/` (the two slow-scene zips unpacked), `s3/` (copy of the manual capture), `run.sh` (the locked tool call), `tools/` (the loops and readers), `cov/*.tsv` (per-draw and per-block results), `s42_list.txt`/`s43_list.txt`/`s3_list.txt` (`--list --no-device`), `s42_stats.txt` etc. (`--stats --pass-times`), `s42_region.txt` (`--region-stats`), `s42_compact.txt` (`ICO_RD_VU_COMPACT=1 --stats`). PNG outputs deleted.

Labels: **measured** = a count from the dump or a figure from the log; **code** = read from the source; **inferred** = my reasoning, not measured.

## Verdict

1. **What makes stage 42's scene pass dear is the number of triangles that land on the screen, not pixels.** The frame (2661) has about 39,100 mesh triangles inside the 912x512 target in lists 0 and 2 (list 0 32,211, list 2 6,875; 92 % of list 0's mesh triangles), small ones (their screen boxes touch 2.5 16x16 tiles each in list 0), plus the skinned figures. Stage 43's slow frame has 9,688 on the target and stage 3's capture 2,283; the rest of those stages' triangles lie off the target or behind the eye, where a GPU drops them after the position work (measured, `tools/tris.py`). The same skinned figures are in the stage 42 and 43 frames, so they are not the difference.
2. **Pixels are not it.** Fragments that pass the depth test: stage 42 lists 0-2 2.25 frames, stage 43 at least 2.36 frames (both measured). The 19 full-screen fog sheets of list 5 change at least 7.55 frames of pixels with the same `vu_ps` pipeline (measured), and the log piece that holds them ("list 3", 6.3-7.4 ms in blocks 2-4, 15.5 ms in block 1) is no dearer than stage 3's, which has no fog (5.2-8.2 ms). So a frame of blended `vu_ps` fragments costs well under 1 ms on this GPU (inferred from those figures).
3. **Rate (inferred, two frames):** (43.8 ms - 19.4 ms) / (39.1k - 9.7k) is about 0.8 ms per thousand on-screen mesh triangles, about 1 µs each. Block 1592 holds the stage 42 frame and block 2118 the stage 43 frame. The stage 42 frame does more vertex work than its block's mean (log :1638: 135.8 against 95.2 thousand), so this is a rough figure. Which part of the geometry path takes the time on the Mali-G52 (3 vertex invocations a triangle with 11 vec4 outputs, the varyings written to memory, binning, set-up) is **not measured** and cannot be from this phone's log.
4. **Why "ms per thousand list-0 triangles" is 2-4 times other stages':** the denominator counts every triangle drawn, and in stages 3/43 most of them are off the target and cheap. Stage 42's are on it.

## Q1: what is in list 0's piece of the stage 42 frame, by cost driver

On the Mali the "list 0" figure is one tile-based pass piece from before list 0 to the shadow break. It holds lists 0, 1 and 2 **and list 3's shadow volumes**: the Mali profile draws the volumes in SCENE's open pass (log :118 "shadow volumes: drawn in the scene's open pass where it cleared the stencil"). Lists 4-7 (with list 5's fog) are in the "list 3" piece after the shadow composites' DATE snapshot (log :1607 "list 3 SCENE ... after DATE snapshot").

The tables below come from the windowed per-draw replays of the scene pass (pass 3 on lavapipe: the merge and fuse are off in a window, so the triangle counts include code 36's cut and kick lists twice and the two-pass blend's second draws). `cov/s42_p3.tsv` holds each draw alone on the cleared target, which gives raster pixels with no depth test against other draws. `cov/s42_cum1.tsv` holds the draws in order, which gives the pixels each one changes after depth test. Both are lower bounds, since a texel equal to the clear or a black additive texel counts as nothing.

| group (frame 2661) | windowed triangles | raster (frames of 912x512) | changed in order (frames) |
|---|---|---|---|
| list 0 dock geometry st24a_p2_demo (code 32/34/36, opaque) | 10,127 | 1.91 | 1.07 |
| list 0 dock geometry st24a_p1 (code 34, opaque) | 20,066 | 0.23 | 0.12 |
| list 0 st24a_saku2, boat, kai | 4,306 | 0.07 | 0.07 |
| lists 0-1 skinned figures (sinkan a/b/c, boy, hair, sword: lerp blended, two-pass) | about 28,400 (half of them the alpha passes) | 0.003 (1,360 px) | 0.0004 |
| list 2 sky_bg (lerp As, two-pass) | 1,104 | 1.56 (0.78 each pass) | **0** (hidden behind the cave) |
| list 2 sea st24aop_umi1/umi2 (Cs*As+Cd, one pass; code 36 + code 34) | 11,206+ | 0.90 | 0.61 |
| list 2 sea st24aop_umi3 (lerp As, two-pass; code 36) | 7,064 | 0.58 (0.29 a pass) | 0.38 (0.19 a pass) |
| list 3 shadow volumes, 9 strips (`tools/vol.py`, exact rasterisation of the dumped 12.4 vertices) | 6,448 | 0.26 (121,590 fragments, stencil only) | n/a: 2,709 px touched (0.6 %), deepest 248 |

- Discarding shaders: every `vu_ps` entry has `discard` (plane, beside band, DATE, alpha test: vu_common.hlsli `vu_pixel_tests`, `vu_pixel`; common.hlsli `GS_DISCARD`). The alpha plan makes 538 draws one-pass and 92 opaque in this frame (stats). Lists 0's draws are ATST GREATER 96 with AFAIL FB_ONLY, and their textures read 80..80, so the test always passes.
- Reads of the target: none (0 destination-read draws, stats).
- Passes and copies: tool stats for this frame: 333 draws, 36 passes on lavapipe (the immediate profile). On the phone (log :1608, :1682): 14.4-16.0 passes a picture, SCENE's pass ended twice a picture (shadow 0.9-1.0, 6.8-8.0 MB; aura 1.0-1.2, 5.8-6.6 MB: log :1591, :1665), 0.7-1.0 DATE snapshots, 6-8 copies, stores nothing dropped ("last touch in the last pass").
- Two-pass blend (no dualSrcBlend on the Mali, log :63, :119): this frame 177 draws drawn twice, 13,164 VU triangles (stats). The stage 43 frame has 708 / 26,256 and the stage 3 frame 748 / 24,700, so it is **not** what stage 42 has more of.
- Large here and small in stages 3 and 43: on-screen mesh triangles (39.1k vs 9.7k vs 2.3k, verdict above) and list 2 (sky plus four sea layers: log "boxes against triangles" list 2 14-17k triangles in stage 42 against 0.2-1.8k in stages 3/43; stage 43 frame list 2 changes 0.00 frames). Small differences: visible pixels (2.25 / 2.36 / 1.05 frames); the skinned figures (the same set in 42 and 43).

## Q2: why the per-triangle figure is 2-4x

- **Fragment area:** no. See verdict 2. The sky dome's 0.78 frames a pass are all rejected by depth (it is behind the cave walls), and early depth rejection is cheap.
- **Discard defeating hidden-surface removal:** possible on every stage alike (the same shader everywhere), so it is not what separates stage 42. Unmeasured.
- **Blended overdraw:** list 2 adds about 1 frame of visible blended fragments. The fog sheets show that is cheap here.
- **Binning load:** stage 42's on-screen triangles are small (2.5 tiles a box in list 0, 3.9 in list 2, 9.6 for list 5's sheets). It is the **count** of on-screen triangles that differs, about 4x stage 43's. Measured counts; the cost split between vertex shading, varyings and binning is unmeasured.
- **Pass breaks:** 2 a picture in every stage (stages 3, 42, 43 alike: compare lines "2.0 breaks"), so not the difference.
- **Vertex work for triangles later dropped:** small here. The region rule drops 0 of 29,375 region-mode triangles in this frame (`--region-stats`: exact 27,964, clip 1,410). The index compaction (the "keep-flag cull") would leave out 2,965 of 44,521 list-0 triangles (726 drops, 2,239 outside). Off-target triangles are a large share in stages 3/43, which is why they look cheap per triangle.
- **Log fit, for the record (measured, `tools/fit.py`, 22 blocks without keep frames):** list 0 piece ms against triangles of lists 0-2 R^2 0.29. Against list 2's triangles alone 10.8 + 2.0 ms a thousand, R^2 0.77. List 2 rises with list 5 (the opening's sea stages 1, 41, 42 have both), so the fit cannot tell them apart. List 2 stands for "the opening's on-screen scenery" here, not for a cost of its own.

## Q3: what the port does that the PS2 picture does not need (this frame)

- Draws that put nothing on the target: 31 of 162 commands, 5,217 windowed triangles (6.2 %). The three dumps' per-batch boxes (`tools/batchcull.py`, the culler's test per batch, code 34 only where no corner wraps) leave out 486 triangles of the stage 42 frame (0.9 %), 1,314 of stage 43's (5.6 %) and 3,153 of stage 3's (18.8 %). Code 34 commands with no pixel: 0 of 73 (the culler never tests code 34: rd_vis.c :964-976).
- Surfaces drawn twice: the two-pass blend's alpha passes (177 draws, 13,164 triangles). Code 36 cut/kick pairs are fused on the phone (log :1609 "53 pairs a replay fused, 0 kept apart").
- Zero-alpha / no-op blends: 2 of the 19 fog1 sheets have FIX 0 (Cs*0 + Cd) and 8 window_fog3 sheets change nothing in RGB. They still write As to the alpha channel (mask f), so none is provably a no-op.
- Shadow chain over the whole picture: the volumes touch 2,709 px (0.6 %). The count, three levels and three full-frame composites (each two-pass on the Mali) run over the whole picture because the volumes' union box is the whole picture (stats "1400832 of 1400832 texels"). 32x32 tiles holding a volume pixel, widened by 32 px: 53 of 464 tiles (11.6 %).
- Clears / copies / stores: nothing dropped by the store plan (log :1609); AURA_WORK's clear already cut (log :1622); no whole-target copy except the DATE snapshot (0.7-1.0 a picture).

## Q4: candidates, ranked

1. **Shared vertices for clip-mode-none (code 34) strips** (new; aimed at the verdict's cost: on-screen triangles).
   - *Mechanism.* Today an index value is kick*4 + corner, so every triangle runs 3 vertex invocations (PIPELINES.md; shader_consts.h :578). For code 34 the corner's position and interpolated outputs depend only on that vertex: `vu_triangle_out_pos` takes `at` from `me` alone under `VU_CLIP_NONE` (vu_common.hlsli :1824 on). The flat planes are read only from the provoking vertex k-2 of triangle k, and each vertex provokes at most one triangle. So a code 34 strip can be drawn with indices k-2, k-1, k into one invocation per vertex. The invocation for vertex v writes its own position and colour/STQ plus the planes of the triangle it provokes, as the corner-0 invocation does today.
   - *Evidence.* Stage 42 frame: list 0 code 34 = 24,644 triangles in 1,079 batches (measured). Vertex invocations for them would go from 73,932 to about 26,800, which is 47k of the picture's 156k draw invocations (log :1596). This is the stage-42-specific group: st24a_p1 is code 34 and on screen.
   - *Exact.* By construction: the same per-vertex values, rasterised from the same positions, and flat outputs from the same provoking vertex. Excluded:
     - triangles with the LATER mark (`vu_later_out` moves a triangle's depth);
     - HIDE marks and the chain plane (a per-triangle cull that today sets VU_CULLED positions);
     - code 32/36 (positions depend on the triangle's verdict);
     - any draw where a vertex would provoke two triangles.
   - *Devices.* Every one: fewer vertex invocations, and on IDVS / tile-based GPUs fewer varying writes. A desktop GPU gains vertex time it rarely lacks.
   - *Files.* rd_replay_vu.c doVuDraw / vuDraw index source (:4155-4224) and the merge's index rewrite; the record reads in vu_tri.hlsl `vu_main_vs` (a shared mode by a DrawCB flag or entry); rd_mesh.c (eligibility per mesh: no LATER/HIDE).
   - *Tests.* Byte A/B on repo fixtures with code 34 strips (the rd_vu_flat0_ab pattern, Mali fakes compute record, merged and not). The draw-pattern tables (PATTERNGATE): the same GPU draws, fewer invocations. A count in the 10 s VU line of shared triangles (needs the brief's leave). The vu1 / prepass self-tests unchanged.
   - *Risk.* Medium: index/merge rework on the draw path of every mesh. The Mali has history with index changes (issue 95's span sizing: this lowers spans; v0.11.6's compaction blackout was a compute-written index list, this is CPU-written).
   - *Gain on the phone.* **Unmeasured.** If the vertex invocations are most of the ~1 µs per on-screen triangle, it is several ms in stage 42 (inferred).
2. **Constant-blend one-pass** (the two-pass blend's alpha pass carried by a blend constant).
   - *Numbers for this frame.* 177 draws / 13,164 triangles drawn twice (stats). In the windowed run the alpha passes are lists 0-1 14,422 triangles and list 2 4,978. Their raster is 0.5 Mpx, almost all sky_bg (hidden) and umi3 (0.19 frames visible).
   - *Who qualifies.* All 61 lerp commands of lists 0-2 have texture alpha <= 0x80, FBA 0 and PABE 0 (`tools/lerps.py`; the vertex alpha is not in the listing, so this is an upper bound).
   - *Common to every stage.* Stages 3/43 have 2x the repeats (24.7k / 26.3k) and are cheap, so it does not explain stage 42 and its ms there is unknown.
   - *Risk.* v0.11.8's version unfused code 36 pairs and changed the phone's draw pattern; it was removed in v0.11.11 after glitches whose cause is unproven (v01111 plan :18-27).
   - *If rebuilt.* Leave fusion and merging untouched (exclude code 36). Put the constant 128/255 in the pipeline, not in a dynamic state, since the Mali runs with no dynamic state (log :92). The pattern gate should show only alpha passes removed.
   - *Status.* The owner excluded it on 2026-11-19.
3. **Per-batch frustum cull of kept commands** (rd_vis.c `batchBoxes` / `rangeBox` exist; extend the verdict to a batch mask and split the draw's index range; admit code 34 where every box corner has w > 0 and lies inside GS 0..4095, the occlusion test's own no-wrap argument).
   - *Numbers.* Stage 42 486 triangles (0.9 %), stage 43 1,314 (5.6 %), stage 3 3,153 (18.8 %) (measured, my box test without rd_vis's rounding tolerances).
   - *Exact.* The same per-vertex argument as rd_vis.c's head comment.
   - *Devices.* All devices gain a little vertex work. Low risk.
   - *Fit for the boat.* Nothing in stage 42.
4. **Shadow chain over a CPU tile mask** (count, levels' areas, composites and their DATE snapshot over the tiles the volumes' triangles touch, widened by the levels' reach).
   - *Numbers.* Touched 0.6 %, tiles 11.6 % vs 100 % today (measured, `tools/vol.py`).
   - *Exact.* As rd_shadow_tile.c's argument (1): zero levels outside give As 0, and AFAIL KEEP writes nothing. Needs scissored draws per rectangle (raises the draw count) or a stencil mask that works with the R8 DATE snapshot. rd_shadow_tile.c today needs the stencil DATE and is off on the Mali.
   - *Gain.* Small by verdict 2 (fill is cheap). It sits in the "list 3" piece, not list 0.
5. **Index compaction ("keep-flag cull") on the Mali-G52**.
   - *Numbers.* List 0 2,965 of 44,521 triangles. List 2 9,373 of 16,251 and list 5 2,280 of 9,160 (measured by `--nop` isolation). The list 2 figure is inflated by code 36's pair lists, which VSEARLY already returns early.
   - *Risk.* New compute-written index work on the chip it blacked out in v0.11.6 (RD_VU_COMPACT_ARM_DEFAULT 0).
6. **Code 34 whole-command cull.** 0 commands in this frame (subsumed by 3).
7. **Planes out of the varyings** (a flat triangle index; the pixel shader reads or recomputes the 7 flat vec4 from the record). It cuts 7 of 11 vec4 outputs per vertex for every on-screen triangle on every device. Exactness across shader stages (float contraction) is a risk, and it is a large change. Unmeasured.

Not candidates here: the shadow-volume scissor (SHADOWBOX: zero), the sky dome (hidden by depth), the fog sheets (cheap), pass breaks (equal across stages).

## Q5: recommendation

- **Build now (one agent): candidate 1, shared vertices for code 34 strips**, scoped to MESH and SKIN-free draws with no LATER/HIDE/chain-plane triangles, merged and unmerged paths.
  - It is the only exact candidate aimed at what the dumps show stage 42 has more of (on-screen triangles, 71 % of list 0's mesh triangles in code 34). It removes about 47k of 156k draw vertex invocations in this frame, and it is CPU-written indices with no new kind of GPU work.
  - Its millisecond gain is unproven. The reporter's next log judges it from the existing lines: stage 42 "list 0" piece, 36.5-54.7 ms now, and the VU line's invocations.
- **Second, independent: candidate 3 (per-batch cull)** for the stages where batches lie off the target (stage 3's frame 18.8 %). It is small, exact, all devices, and nothing for the boat. It touches rd_vis.c plus the same draw site in rd_replay_vu.c (:4155-4224) as candidate 1, so merge them in order or give both to one agent.
- Candidate 2 only on the owner's word, and only rebuilt as described.

## What remains unproven, and the one measurement

- Unproven: how the ~1 µs per on-screen triangle splits on the Mali-G52 between vertex invocations, varying memory and binning. Every ms estimate above is inferred.
- The measurement: the rc build's on-device bench (ANDROID_DIAGNOSTICS.md "The bench in a release candidate": a paused picture is kept and replayed with parts left out) on a paused boat-scene picture.
  - Each list knocked out, plus one new variant "list 0's code 34 draws left out", would give the list 0/2 split and the on-screen-triangle rate.
  - On the Mali-G52 it needs the reporter to run an rc build, which the owner's rule (v0.7.7: no probes for reporters) rules out. On the owner's Pixel it measures a different tile-based GPU (PowerVR), which still answers "is it triangles or pixels on a tiler".
  - No log line can split it: lists 1-2 have no pass of their own on a tiler (log :1605 "0.00"), and the Mali offers no pipeline statistics (log :62).

## Premises the evidence contradicted

1. Brief: "per thousand list-0 triangles 1.1-1.95 ms there against 0.3-0.7 in every other stage".
   - Stage 42's last block is 0.79 (37.0 ms / 47k, log :1904-1905).
   - Stages 1 (title/logo) and 41 (op2) are also 1.1-2.6 (e.g. 42.3 ms / 16k at :699-700; 16.6 / 9.7k at :1221-1222).
   - Only stages 3, 43 and 45 are 0.3-0.7.
2. SHADOWBOX hand-back: "List 3 (the shadow list: volumes, count, levels, composites)". On this Mali the volumes are drawn in SCENE's open pass (log :118), so their GPU time is in the **list 0** piece. They are cheap here: 6,448 triangles, 0.12 Mpx stencil-only.
3. SURVEY_VERTEX (v0116) "nothing can split vertex from fragment work on this phone". It still holds for the log. The dumps plus the fog sheets' piece show it is not fragment work in this scene (inferred from measured counts and ms).
4. The plan's 21:9 note: the slow-scene dumps are 912x512 as stated. The stage 3 manual capture is 688x512 (16:9), not 21:9.
5. The s43 dump belongs to log block 2118 (list 0 19.4 ms; log :2158 names frame 4387), not the first stage 43 block.

## Open items

- `tools/batchcull.py` and `tools/tris.py` use the stream boxes and VU memory 16..19 without rd_vis.c's rounding tolerances, snapping or GS clamps. The counts are close, not the culler's own. Skinned and grid draws are not in `tris.py` (the skinned figures are in the windowed coverage instead).
- The tool's "drawn twice" counts for stages 3/43 (24.7k / 26.3k) are larger than their lerp MESH commands explain. I did not trace which draws they are.
- Nothing was compiled or run on a device; every gain is unmeasured.
