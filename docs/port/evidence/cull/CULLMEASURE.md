> Working note kept as the source that docs and code comments cite. Paths starting `scratch/`,
> `ico-dumps/` or `ico-pc-wt/` name the maintainer's local work files, frame dumps and
> worktrees, which are not in the repository (dumps hold disc content; logs describe testers'
> devices). The numbers quoted from them here are the record.

# CULLMEASURE (v0.11.6, package MEMCULL Part B): what an exact triangle cull would remove

Measured 2026-11-13 on lavapipe with a host-only build of the replay tool (no product code changed).
Everything here is a count over dumps, not a timing; nothing ran on a phone.

## Method

- Tool: `scratch/v0116/design/cull/cull_tool`, built by `cull/build.sh` from the int-linux-x64
  replay tool's own objects (snapshot of 2026-11-13 02:40, int/v0116 at 13df5cd6e) with
  `port/render/tools/rd_replay_region.c` replaced by `cull/cull_region.c` (a copy plus the cull
  classes). `--region-stats` then also prints `cull:` lines per list and per draw kind. The region
  rule's own lines are byte-identical to the stock tool's (checked on stage 42).
- Runs: `cull/run.sh` (one at a time under the replay lock, nice 10, LP_NUM_THREADS=2). Output in
  `cull/out/*.txt`.
  - Mali dumps (`ico-dumps/v0116-mali179/`, 4): `ICO_VK_FAKE_LIMITS=mali
    ICO_VK_FAKE_VENDOR=0x13B5 ICO_RD_VU_RECORD=compute`, `--aspect 21:9` (1x, half height).
  - Pixel opening dumps (`v0115-opening/`, 3): `ICO_VK_FAKE_LIMITS=moltenvk`, `--enhanced
    --resolution 2364x1080 --full-height --full-pixel --present 2364x1080`.
- What is counted: every kicked triangle of the index list of every mesh, skinned and grid command
  (the triangles `vu_main_vs` runs for, 3 invocations each), lists 0-12, per command once.
  Commands the culler (`rd_vis.c`) already skips cost nothing today and are counted apart
  ("skipped by the culler already"), not in the shares.
- Exact classes (conservative; nothing that could draw a sample is counted):
  - **drop**: the game's own drop, which `vu_main_vs` already sends to `VU_CULLED`:
    - code 32/38/cluster/grid (region rule): the rule's final drop under the camera rule as the
      region code computes it (back faces the camera rule keeps dropping, cards);
    - code 36 (scissor): the trivial reject, every corner sharing a `vu_clipw` flag of
      `mem[20..23] * pos` (`vu_common.hlsli:1866-1875`).
  - **outside**: drawn, but the triangle cut to 0 <= z <= w (GS positions where the corner has one,
    the homogeneous form otherwise: `regionCutZ`) reaches no pixel of the bound target's GS frame
    grown by one GS pixel on every side (`regionReaches`). Wholly behind the eye is here too.
  - **same**: drawn at GS positions (all corners inside the region box, or the scissor's
    unflagged/x-y-only case, or code 34 without a wrapped corner) with two corners on the same 12.4
    point: zero area through any transform.
  - **line** (reported, not counted as exact): three distinct collinear 12.4 points; the GPU's own
    vertex snap can open a sliver.
  - **hidden**: the content table's HIDE mark. 0 everywhere.
  - Not modelled (counted as drawn): the chain plane's past flag (`VU_TF_PAST`), code 34 corners
    that wrap at 16 bits (0 of them in these dumps), the fused scissor pair's KICK_ONLY / CUT_ONLY
    split (each scissor command is drawn twice; its triangles count once here).
- Cross-check of the geometry: with `CULL_CHECK=1` every command the culler skips was also
  classified; all 299 such commands over the seven dumps read 100 % outside or dropped (0
  mismatches). The culler's box test is independent code, so the frame rectangle and the cut agree
  with it.

## Results: list 0 (after the culler's skips)

| dump (settings) | triangles drawn today | drop | outside | same | exact in all | in batches wholly outside | in batches wholly exact | skipped by the culler already |
|---|---|---|---|---|---|---|---|---|
| Mali stage 42 `slow-195541` | 22169 | 3370 (15.2 %) | 6452 (29.1 %) | 44 | **9866 (44.5 %)** | **2010 (9.1 %)** | 6177 (27.9 %) | 268 |
| Mali stage 43 `slow-195621` | 24138 | 1659 (6.9 %) | 4917 (20.4 %) | 29 | 6605 (27.4 %) | 2082 (8.6 %) | 4001 (16.6 %) | 4998 |
| Mali stage 45 `slow-195651` | 30742 | 10404 (33.8 %) | 6043 (19.7 %) | 73 | 16520 (53.7 %) | 3456 (11.2 %) | 15676 (51.0 %) | 11574 |
| Mali stage 3 `frame-v17565` | 24618 | 5816 (23.6 %) | 6592 (26.8 %) | 38 | 12446 (50.6 %) | 2399 (9.7 %) | 8377 (34.0 %) | 1441 |
| Pixel lamps `v746` | 6757 | 15 (0.2 %) | 2526 (37.4 %) | 0 | 2541 (37.6 %) | 1028 (15.2 %) | 1044 (15.5 %) | 2382 |
| Pixel dark `v1545` | 18425 | 0 | 10730 (58.2 %) | 18 | 10748 (58.3 %) | 8370 (45.4 %) | 8370 (45.4 %) | 3129 |
| Pixel sun `v2278` | 10105 | 69 (0.7 %) | 8193 (81.1 %) | 0 | 8262 (81.8 %) | 6440 (63.7 %) | 6509 (64.4 %) | 6109 |

Stage 42 by draw kind (all lists, after the culler): mesh code 32/38 13727 triangles, 9156 outside;
code 34 723, 13 outside; code 36 15249, 9137 trivially rejected and 4173 outside; skinned 10627,
none outside (66 same); grid 104, none. Whole commands wholly exact in list 0: 2 (998 triangles).
The other dumps' kinds are in `cull/out/`.

The log's "52-77k triangles" in stage 42 (`window: VU: 801 draws, 59k triangles`) is the draws'
index counts summed over every draw the GPU runs (`rd_replay_vu.c:1170`), with each scissor command
drawn twice (the fused pair) and the other passes; the counts above are per command once, so the
shares are of the same work but the absolute figures are lower.

## What the classes cost today, and what removing them saves

- **drop** and **outside** triangles already produce no fragments: the shader culls a drop, the
  clipper discards an outside one. Removing them saves only their 3 `vu_main_vs` invocations each
  (the corner's record reads, the flags, the planes; about 20 loads under `gpu_robust`) and their
  primitive set-up. On Mali's index-driven vertex shading the varying part already runs only for
  triangles that survive culling, so the saving there is the position part, which is the part with
  the search and the record loads (SURVEY_VERTEX.md section 3).
- No tile-list memory is saved by these classes: culled triangles never enter the tile lists. So
  this does not touch the memory-pressure hypothesis for the stalls.
- How much of list 0's 47-77 ms is vertex position work on the Mali is not measured (no pipeline
  statistics on that driver). The shares above bound the vertex work removed, not the time.

## Verdicts

**(a) Order-preserving index compaction in the compute record: BUILD (behind its own self-test,
off on the Mali-G52 class until a device log confirms it, per the release's rule for new GPU work on
drivers that lost the device).** It removes 44.5 % of list 0's drawn triangles in stage 42 and
27-54 % over the four Mali dumps (38-82 % on the Pixel's opening, where list 0 is 3 ms and the
gain is small in time). Well above the 10 % line.

**(b) Per-batch cull in `rd_vis.c`: DO NOT BUILD.** Its upper bound is the batches whose every
triangle is outside: 9.1 % of list 0 in stage 42, 8.6-11.2 % over the Mali dumps; a box test
finds fewer (a batch's box is larger than its triangles, and skinned and grid draws are exempt from
the culler's boxes). It also cannot see the game's drops (15-34 % of these dumps), which only a
per-triangle pass can. Under about 10 % on the device it is aimed at: not worth splitting draws
for. (On the Pixel's dark and sun frames it would reach 45-64 %, but list 0 is about 3 ms there.)

## Build brief for (a): CULL (compaction in the compute record)

Files:
- `port/shaders/vu_tri.hlsl` and `vu_common.hlsli`: a compaction stage after pass T (the kicks'
  slots, where slot A's flags are written, `vu_tri.hlsl:215` reads them): per drawn command a
  compute dispatch over its index list that keeps index triple i when its triangle is in none of
  the exact classes, writing the kept triples in order into a per-slot compacted index buffer and
  the count into a `VkDrawIndexedIndirectCommand`.
- `port/render/rd_replay_vu.c`: `vuDraw` / the merge (`rd_replay_vu.c:720-738, 818-828`: the merged
  index lists are rewritten on the CPU every picture) to draw from the compacted buffer through
  `rhi_cmd_draw_indexed_indirect` (RHI: an indirect draw on Vulkan; the other backends keep the
  plain draw); a merged draw's ranges become one indirect command per merged member or one
  compacted list for the run.
- A new `rd_vu_compact.c/.h` for the plan (which commands, the buffers per frame slot, sized like
  the record from need), its self-test (model `rd_vuprepass_selftest.c`: a synthetic scene with
  each class present, the compacted draw's targets byte for byte against the plain draw's over
  several replays in both slots) and its start line; `attempt_ledger.c` `ICO_ATT_COMPACTION`
  (state from the self-test's decider, count the triangles dropped per block).

The exactness argument (each class must be decided in the shader with the same arithmetic the
draw uses, or the cull is not exact):
- **drop**: the same flags `vu_main_vs` reads (`VU_TF_HIDDEN`, the region verdict with the tick
  cameras' slot C, the card and beside rules, the scissor trivial reject, `VU_TF_PAST` where the
  chain plane culls value by value), evaluated from the record exactly as `vu_main_vs` does; a
  triangle whose three corners would all be `VU_CULLED` is dropped. Any branch that can draw is
  kept.
- **outside**: from the three corners' final clip positions as `vu_corner_position` computes them
  (the same function, so the same floats): all three with x > w, or all x < -w, or y, or z < 0,
  or z > w (the GPU's clip volume; a guard of zero width, since equal values are clipped the same
  way) for one plane. This is the GPU's own trivial reject, so it is exact by construction; do not
  use the GS frame test of this measurement (it is a host approximation). Mind the side bands'
  discard plane (`o.plane.y`) and the depth bias of the later pass: neither can make an outside
  triangle draw, but check the cut-only draws' positions.
- **same**: two corners with identical final positions (bitwise equal float4s) after
  `vu_corner_position`: zero area for the rasteriser whatever its snap. Collinear distinct corners
  are NOT exact (the snap can open a sliver): keep them.
- Order: the kept triples keep their order (a prefix sum per command, or a per-workgroup ballot and
  an atomic per command with the workgroup's results stitched in order); the picture depends on
  draw order within a command (GEQUAL ties, blending), so an unordered append is not exact.
- MSAA and the upscaled targets change nothing above: the classes are decided in clip space.
- The fused scissor pair (KICK_ONLY / CUT_ONLY): compact each pass's list with its own pass's rule
  (a triangle drawn by the other pass is a drop for this one), which removes the duplicate half of
  the scissor work too.

Tests:
- The self-test's byte comparison, run at start-up per device, with a refusal line and the ledger
  state `refused by its self-test`.
- A lavapipe A/B over the four Mali dumps (the Arm fakes, compute record), the three opening dumps
  (the Pixel's settings) and `tools/vu_flat0_dumps.txt`'s corpus: every named target byte for byte
  compaction on against off; the counts of the `cull:` classes from `cull/run.sh` as the expected
  minimum of triangles dropped per dump (derive the expectation from the shader's own classes, not
  from this host tool: write the expected numbers only after the first run, from its counters).
- A test that a command with every triangle dropped issues an indirect draw of 0 (no draw left in
  the plain path).

Risks:
- New GPU work on the Mali-G52 class (compute writes into index and indirect buffers read by the
  vertex input stage in the same submission): needs the barrier from compute write to
  index/indirect read, which the wide barriers include on tilers, but it is a new access pattern on
  a driver that lost the device in v0.11.3. Off on that class until a log confirms it.
- The merge (16 draws in one) reads its members' index ranges from the CPU-written list; an
  indirect form needs either one indirect command per member (more draws) or a compacted list for
  the whole run with the merge table rebased.
- `gpu_robust` on the reporter's phone bounds-checks the new loads too.
