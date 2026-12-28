# Culling

What the renderer leaves out because nothing of it is seen, and what that was measured to save. The
performance record and its lines are [RENDER_PERF.md](RENDER_PERF.md)'s.

**What the game culls.** Each object's box, then each part's box, goes through `gsb_ClipBox` against
the camera's frustum (`ico2/seki/src/RegistPacket.c` (the object at :606, every part at :1165),
`ico2/seki/src/GsBase.c` (`gsb_ClipBox`, :3107-3156)): the eight corners through the current matrix,
and a box is dropped only when every corner is outside one plane by the drop margin
(`gsbHostDropFlags`, :2892). The planes tested are +x, -x, +y, -y and the near side (`all & 0x2F`,
:3143: bit 4, the far side, is not in the mask), so nothing is dropped for its distance. A packet's
own box picks its clip program but never drops it: a packet wholly outside the view is drawn through
the clipping program and the GPU clips it away (`reg_clipPacketBoundingBox`, `RegistPacket.c`
:422-477). There is no occlusion test, no room, portal or visibility set, and one stage is resident.

**What the measurement finds.** `rd_replay_tool --occlusion` (below; `port/render/rd_occlusion.c`)
puts every GPU draw of list 0 inside an occlusion query of its own ([RHI.md](RHI.md#the-interface),
"Occlusion queries") during the picture's replay and maps each query to the command that drew it:
`g_rdStoreOrd`, the command the walk replays (its index in list 0, which the walk takes first), or
for a screen-prim run's draw, which `flushScreenRun` records after its command, the command that
opened the run (`ScreenRun.ord`, `g_rdDrawOwner`). The measurement runs under `ICO_RD_VU_MERGE=0`,
`ICO_RD_BLEND=fixed` and the screen-prim runs off (`rd__set_screen_merge`), so each draw command
makes its own GPU draws. A draw command (screen prims, mesh, skinned, grid, particles) whose draws
all passed 0 samples was hidden when it drew: left out of the replay (`--nop`) it changes no pixel,
the saving a culler that tests against the depth drawn so far could make. Hidden includes what draws
nothing for another reason: a packet outside the view (above), off the scissor, or with every
fragment discarded. The same measurement under `ICO_VK_DEPTH_ALWAYS=1` (every depth test passes,
[RHI.md](RHI.md#vulkan)) hides only those, so the commands hidden as drawn and not under the switch
are the ones the depth hid, the share an occlusion culler can take; `tools/occlusion_corpus.py`
separates the two from the tool's `--occlusion-csv` tables. Draws of other commands in list 0 (a
clear drawn as a quad, a fill) are counted apart and are not candidates. Only list 0 is measured:
the passes after it (the fog, glow, aura, fades, shadows and the present) draw the whole frame and
no test against the scene's depth leaves them out.

**The sweep.** The cull of every stage on the disc, not only st18a, is measured by `gsb_cull_test
--sweep` (ctest `gsb_cull_sweep.*`, main only: it needs the disc image): per stage and aspect, the
parts the box cull leaves out of a picture between the ticks, what the blend span saves, and the
triangles the region rule does not draw at the ticks and between them, against the stored counts
of `tools/sweep_baseline.txt` ([TESTING_PROGRAMS.md](TESTING_PROGRAMS.md), `gsb_cull_test.c`).

**The gate and the numbers.** `tools/occlusion_corpus.py` runs the dumps of
`tools/occlusion_corpus.txt` at Original 4:3 1x and Enhanced 4:3 2x: the measurement as drawn and
without the depth, then the plain replay and the replays with the hidden commands left out (`--nop`
`@FILE`) under `--pass-dump` (every target byte for byte) and `--stats --gpu-repeat K` (list 0's GPU
median of K warm replays on lavapipe). A culler of list 0 is built only when the median share the
depth hid is at least 15 % of the list-0 draws and 10 % of the list-0 triangles over the gameplay
dumps and leaving those commands out takes at least 10 % off list 0's GPU time, with every compared
pass dump identical. The report, a row a dump and setting with the medians and the verdict, is
written beside the run's logs (`--out`, by default under
`build-host/tmp/<release>/evidence/perf/occlusion.md` on the maintainer's machine; the corpus
run's report below is `docs/port/evidence/cull/occlusion.md`).

**What it found.** The corpus run (33 dumps of the list, each
at both settings: 66 rows, every one timed and every compared pass dump identical) failed the gate
by far. The median share of list 0's draw commands the depth hid was 1.6 % (1.9 % at Original, 1.5 %
at Enhanced 2x) and of its triangles 0.7 %; leaving those commands out took a median 1.3 % off list
0's GPU time (0.5 % and 3.4 %), inside lavapipe's noise (the 8-draw title dumps, which hide nothing,
move from -20 % to +25 % between replays). On the gameplay dumps of 368 to 1802 draws (the phone's
three, issues 164, 163, 173, 102, 91 and 146, the sandstorm sheets') the depth hid 0 to 4.9 % of the
draw commands and 0 to 18.8 % of the triangles (the 18.8 % is five commands of one dump, issue 163's,
9600 triangles); the godrays sequence's dumps 0 to 12.7 % and 0 to 9.7 %. Most of what draws nothing is hidden for another
reason: a median 54.2 % of the commands and 41.9 % of the triangles draw nothing under every depth
test too (outside the view, since the game drops only whole objects and parts and lets the GPU clip
the rest, above; off the scissor; or every fragment discarded), which a test against the depth
cannot save. On lavapipe those draws cost little (judged on that share the gate fails as well: no
measured GPU gain), but a tile-based GPU pays each draw's vertex and binning work whatever it
covers: 60 to 150 us a draw of list 0 on a Mali-G52, about 12 on the PowerVR phone, and issue 179's
frame (a Mali-G52 MC2) has 1068 of its 1381 list-0 draws (77 %) and 70 % of its triangles outside
the view. That share is the visibility test's below, on the CPU. The scene draws its far side
little, so an occlusion query or a depth pre-test per command would cost more than the 1-2 % the
depth hides; the measurement (`--occlusion`, `tools/occlusion_corpus.py`) is the ceiling any
occlusion test is judged against.

**The port's visibility test.** `port/render/rd_vis.c` (`rd_vis.h`) tests every mesh, skinned and
grid command of lists 0 to 10 on the CPU once a picture, before anything else reads the frame
(`replayFrame`, after `rd__diag_frame`: `f = rd__vis_frame(f, keep)`), and leaves out of the replay
those whose every vertex lies wholly beyond one side of the bound target or behind the eye, so they
cost no pre-pass entry, no VU draw, no ring bytes and no GPU work.

- *The bound.* A mesh's positions are qword 0 of each vertex of its stream (the `RD_VU_QW_*`
  layouts). The box of every vertex of the stream (the draws' batches and a sheet's tiles all lie in
  it) and the range of the w lane are kept per mesh by its id, its stream serial
  (`RdMeshRec.streamSerial`, new at every write of the stream: creation, `rd_update_vu_mesh`'s
  morphs, the interpolation's scratch copies and their blend), its vertex count and layout; a record
  whose serial is 0 is bounded at every draw. A skinned stream keeps a box per bone slot (the qwords
  `vu_skin.hlsl` reads for a weight's VU address, `min(a - 16, 236)`), only when every weight lies in
  [0, 1], with the largest `|w0 + w1 - 1|`. A grid's vertices are in the command's payload (the
  frame's copy of the Mesh3D buffer: per strip the VIF qword, the tag and the colour, the vertices,
  MSCNT), bounded at every draw.
- *The test.* Every program gives a vertex the homogeneous position `h = M (x, y, z, w)` in the VU's
  order (`vu_mat`; `M` VU memory 16..19, `w` 1, or `pos.w` under code 36; cluster
  `mem[4..7] (w0 B0 (p, 1) + w1 B1 (p, 1), 1)`), linear in the position, so every vertex's `h` is a
  convex combination of the box's corners' (8, or 16 over code 36's w range and 1), computed in
  double. The target's rectangle is its GS extent in the programs' coordinates: XYOFFSET
  (`2048 - gsW / 2`, `2048 - gsH / 2`, `frameRefresh`) to XYOFFSET plus the larger of the state's
  size and the target record's, a row more down for the frame head's half pixel. A side is passed
  when two planes through the eye, at 2 and at 1 GS pixel beyond the edge (left:
  `h.x - (x0 - 2) h.w` and `h.x - (x0 - 1) h.w`), are both negative at every corner by more than
  2^-18 of the sum of the absolute products (the shader's float rounding of `h` and of the
  clip-space mapping, with room for a GPU whose sums round to within an ulp); behind the eye when
  `h.w` is. For a skinned draw a corner is a slot's box corner through its bone and then `mem[4..7]`,
  and a vertex whose weights sum to `s` lies `1 - s` of the way to the blend's origin, so a plane's
  bound is `(1 - e) m + e |c|` (`m` the corners' largest value, `c` the plane at `mem[7]`, `e` the
  largest `|w0 + w1 - 1|`, kept below 0.5).
- *The early verdict.* A plane's largest value over the corners only grows as corners are added,
  and a plane whose largest value is not negative can never be passed. So once every side has a
  corner on the inner side of one of its two planes (and, outside code 36, a corner in front of the
  eye), or a corner is not finite, the draw is kept whatever the other corners give, and the test
  stops there (`accKept` in `rd_vis.c`). A skinned draw's corners come first, bone slot by bone
  slot, and its tolerance pass over the slots after them, only when no early verdict was reached:
  a bone not finite keeps the draw on either path. A draw inside the frame is decided at its first
  corner instead of its 8 or 16, a skinned one at its first slot's instead of 8 for each slot it
  reads. Skipped draws still take every corner. The verdicts are the full test's by construction;
  `rd_vis_cost_test` holds them equal on random draws (`rd__vis_every_corner` is its form with
  every corner, the tests' alone) and `rd_cull_ab` holds the pictures and the skip counts.
  The 10 s line `window: render CPU: the culler 0.45 ms a picture over 172 pictures, its bounds 2134
  corners worked out a picture of the full test's 11820 (9686 left out after a kept verdict); the
  render thread on core 7 at 905 MHz in the block; performance hints off (no session: the start's
  line says why)` (`rd_vis_cost.h`) says what the culler cost and what the early verdict left out on
  the player's frames, beside the render thread's clock and the hints in force; `the culler did not
  run in the block` when the cull is off or nothing was replayed, `its clock not sampled here` off
  Android, `performance hints on (actual CPU ... / GPU ... ms of the ... ms target over N reports)`
  with a session, `no performance hints on this system` off Android.
- *The box proof once a draw.* The discard-free twins and the one-pass blend each ask, for a prelit
  mesh draw of a clip mode other than none, whether every vertex keeps its GS position
  (`rd__vis_mesh_gs_proof`, the box under the draw's own matrix). It is one pure function of the
  command's mesh, matrix and clip mode, so `doVuDraw` works it out once where both ask and gives
  each its answer. The render CPU line ends `; the box proofs 140 of 280 asked worked out a
  picture` where any draw asked.
- *Why nothing it skips draws a pixel.* A corner the GPU gets at its GS position (every corner of a
  triangle drawn exactly, and a clipped triangle's corner in front of the eye with X and Y not
  saturated, `vu_vtx_position`) has `w > 0`: the region test needs `0 < w` (cluster: `mem[0].w < w`,
  and a draw whose `mem[0].w` is negative is not skipped), the GS position and the extended snap
  need `w > 0`, and code 36 is skipped only with every corner in front of the eye. So its `x / w`
  is left of `x0 - 2`, its ftoi4 X within 1/16 of that (a saturated X keeps its side), and it lies
  beyond the second plane. A corner in the homogeneous form (behind the eye, saturated, or below GS
  Z 0, `vu_homogeneous_position`) is `h` through a linear map: beyond the second plane at any `w`.
  The GPU draws the points of the clip-space triangle with `w > 0`, convex combinations of its
  corners, so left of `x0 - 1`, a pixel and more from the target's first sample (GS `x0` on the
  pixel-centre convention, `x0 - 0.5 / scale` at worst under MSAA or without the half-pixel origin).
  Behind the eye every vertex has `w < 0`: no GS position, and every homogeneous corner is clipped
  away. The chain plane, the later mark's depth bias, the card test, the tick cameras' rule and the
  content table only leave out or move depth, never a position. So the verdict depends only on the
  target's GS size and the payload, the same at every preset, scale and aspect.
- *The batches' box.* A draw reads the batches `firstBatch` to `firstBatch + batchCount - 1` of its
  mesh (all of them when `batchCount` is 0, as `doVuDraw` does), and a batch's indices lie in its
  own vertices (`RdVuBatchRec`). A draw of part of a mesh whose whole stream's box reaches the
  target is tested again with the union of its batches' boxes (kept per batch on the mesh's entry,
  made again with the stream's serial); a mesh carrying a sheet's tiles (`tiledFrom`, which a draw
  out of the box reads too) or a batch outside the stream keeps the whole stream's verdict. The
  same test on a subset of the vertices, so the same argument. `ICO_RD_CULL_RANGE=0` turns it off
  for a comparison (`rd_cull_ab` runs with it on).
- *Code 34.* A mesh or grid draw under clip mode none (X and Y wrap to 16 bits) is never skipped by
  the plane test. Under `full` it is a candidate for the occlusion test like any other mesh or grid
  draw, as an occludee (its box must lie in front of the eye and inside the GS region 1 to 4094,
  so no wrap can happen) and as an occluder (`rd__vis_hiz_mesh` admits it: a triangle counts only
  with all three corners accepted by the same vertex rule as code 32, which keeps them inside the
  region where the wrap changes nothing and the program draws them at their GS positions). A skinned
  draw under it stays exempt.
- *The batches of a kept command* (`port/render/rd_batch_cull.c`, whose header holds the argument).
  A room is a few meshes of many batches round the camera, so its commands are kept whole and most
  of their triangles lie behind the eye or beside the picture. Each batch of a code 36 mesh command
  the tests above keep, and of a code 32 one the native draw's region proof refuses (it goes through
  the vertex pre-pass and the slower shader), is tested by its own kept box under the command's own VU memory 16 to 23, the
  words its shaders read, and against the bound target's own rectangle, so a camera blended between
  two ticks, a wide frame and any scale are the picture's own. A batch is left out when
  - every vertex is past the same one of the clip window's six planes: the program itself rejects
    every such triangle (three corners with a flag in common), behind the eye too. Prelit and lit
    programs only (the others do not test the window), and not a command with a velocity record;
  - or every vertex is beyond the same side of the target, by the two planes above, where every
    vertex is in front of the eye or the command's box proves that each one that is not has a clip
    flag. Code 36 draws an unflagged triangle at its GS positions whatever `w` is; with that proof a
    triangle with a corner behind the eye is cut or rejected, never drawn that way, and a cut
    triangle's corners are code 32's, for which the sides hold at any `w`;
  - or, under code 32, every vertex is behind the eye.

  A code 32 command the native draw takes is not tested, and what is left of a refused one stays on
  its path: the native draw's pixels are within its gate, not the same bytes.

  A command with no batch left becomes a NOP like any other skipped one (`skipped batch by batch` in
  the tool's `cull why`). So counts one the occlusion test had hidden first: it is skipped either
  way, and the occlusion test saved nothing by it (`rd__bc_nothing_left`, the same question with
  nothing written, ended by the first batch that draws). Only a code 36 command past the clip
  planes meets this: one that reaches the picture's edge is never hidden (`rd__vis_hiz_raster`
  covers no cell there). Where the batches left follow one another, the command's range is
  narrowed, in the vertex pre-pass too. Where one between them is left out, the index lists of the
  batches left are copied by the CPU, in their order, into the upload ring and drawn from there. A
  command is therefore never more draws than it was, whatever the pattern of its batches, and there
  is no rule for when a gap is worth a draw. If the ring has no room, the narrowed range is drawn
  with its gaps, and counted. A mesh whose stream was written for this picture is not tested (its
  boxes would be made for one use); nor is a mesh with a sheet's tiles, code 34, or a draw the MSAA
  rule below keeps. A command with the same mesh, stream version, range, target and matrices as the
  picture before's takes its verdicts from there. Every 10 s the log says what it did and cost:
  `window: batch cull: 0.060 ms a picture over 41 pictures (52 boxes worked out, 9.0 of 17.0 commands
  as the picture before); code 36 a picture: 14.0 commands, 5.0 of them left out whole, 61.0 of 212.0
  batches and 1204 of 4110 triangles left, 2102 past a clip plane, 804 beside the picture; ...; 3.0
  lists written, 0 triangles drawn through a gap` (the numbers show the fields, not a measurement).
  `ICO_RD_CULL_BATCH=0` turns it off for a comparison; `rd_batch_cull` and `rd_batch_cull_room` are
  its tests.
- *Not tested.* Particles; a skinned draw under code 34; a whole code 36 command behind the eye by
  the plain test of `w` (its triangles without a clip flag are drawn at their GS positions whatever
  `w` is: its batches are tested by their flags instead, above); a draw with
  no target, a payload or a layout the test does not read, or a bound not finite; lists 11 and 12;
  a pass window (the bisect's and the tool's `--passes`: the passes as recorded) and a frame never
  recorded (number 0: the self-tests' frames).
- *Under MSAA.* With samples in force (`rd_aa_samples(rd__aa_mode()) > 1`) a draw whose state could
  close [the MSAA epoch](MSAA.md#where-the-epoch-closes) where the replay of every draw closes it is replayed as
  recorded (`rd__vis_msaa_may_close`; the reason `kept: may close the MSAA epoch` in the tool's
  `cull why`): DATE on (the snapshot reads SCENE), a texture that is a view of SCENE (texturing on
  or off), or a colour and depth pair touching SCENE other than SCENE's own pair (SCENE's colour with
  another depth, SCENE's depth with another colour). A NOP has no pass and no transition, so
  skipping such a draw would keep the epoch open past it and multisample the draws up to the real
  close, which the replay of every draw draws single-sampled (other edge pixels after the
  covered-majority resolve). The rule holds whether the epoch is open at that draw or not
  (conservative). `rd_vis` checks it on a recorded frame; `rd_cull_ab` compares byte for byte under
  MSAA 4x on the first fixture of its list and on the lines marked `msaa` (issue 102's gate, whose
  epoch closes at list 3 by a read of SCENE: no frame of the 2026-11-04 corpus closed it inside
  lists 0 to 2).
- *Under either region rule.* The argument above is about what the GPU draws of a triangle,
  exactly or clipped, so it holds for the triangles the camera rule draws where the PS2 dropped
  them ([VU1_PROGRAMS.md](VU1_PROGRAMS.md#the-camera-rule)): they are clipped triangles of the same
  draw, and a draw wholly beyond a side of its target or behind the eye draws none of them. The
  occlusion test's occluders are the exactly drawn triangles alone, which the rule does not change.
  The game's own box cull (above) is the camera's frustum and stays the visibility authority of
  whole objects and parts under either rule.
- *The shadow frame.* The skipped commands are left out as the replay tool's `--nop` leaves them:
  the type becomes `RDC_NOP` and every other field, every index and so every ordinal
  (`g_rdStoreOrd`, the pre-pass entries' commands) stays. `rd__vis_frame` returns a copy of the
  frame whose lists with a skipped command are copies (the payload and the other lists shared), and
  every scan of the lists after it (the store plan, the passes' areas and cuts, the crack fill's
  place, the ring's estimate, the meshes' upload, the vertex pre-pass, the blur fold, the constant
  reads, the list loop) treats an `RDC_NOP` as nothing. What decides across draws or across replays
  reads the frame as recorded (`rd__vis_source`, `rd__vis_culled`): the strip joining over a part's
  packets (`rd_join.c`: a skipped packet's strips still join the others', so the card verdicts are
  those of every replay), the fades fold's plan (its reads of SCENE's depth before the clear), the
  crack fill's two parts of a room without fog (`rd_crack_nofog.c`) and
  the store plan's carried read (a skipped draw's read of a depth before its clear keeps the stores
  from then on, as it does when the draw is replayed).
- *The occlusion test* (`[dev] cull = full`; `port/render/rd_vis_hiz.c`, whose header holds the
  argument). In list 0, after the frustum test, a mesh or grid draw whose every sample lies behind
  what the opaque draws before it wrote to its depth buffer fails its GEQUAL test at every sample
  and writes nothing (colour, depth, alpha, stencil), so it is skipped too. The measured ceiling is
  small (the depth hides a median 1.6 % of list 0's draws over the occlusion corpus, "What it
  found" above); the test is built exact, and is cheap only against what it could save (below).
  - *The record.* Cells of 2 x 2 GS pixels over the bound target (4 GS pixels round it), each a
    lower bound of the GS Z the depth buffer holds at every sample in it (0 nothing known; larger is
    nearer), in tiles of 8 x 8 cells keeping their least cell (worked out again when one of theirs
    rose). Larger is nearer and GEQUAL only raises the depth, so the bounds hold until something
    may lower it: the record starts at 0 at the head of list 0, and is reset to 0 (always a lower
    bound) when the colour target, the depth target or the frame size changes, at every clear,
    copy, exact blend, shadow command and post stub, and at every draw that writes Z under a test
    other than GEQUAL, GREATER or NEVER (ZTE off is ALWAYS). Only a PSMZ32 depth buffer (the 24-
    and 16-bit formats clamp at their top); off under `ICO_VK_DEPTH_ALWAYS`.
  - *The occluders.* An RDC_MESH of the prelit or lit program (codes 32 and 36) the frustum test
    keeps, with Z write on, Z test GEQUAL or ALWAYS, no blending, no DATE, no PABE, every colour
    channel written (`colorMask` 0xF, FBMSK 0), no chain plane, and an alpha test that passes at
    every pixel: none, ALWAYS, or the alpha plan's range of As for the draw (`rd_alpha_plan.c
    rd__alpha_range_of_draw`, what `doVuDraw` plans the same draw's passes with: the texture's
    alpha over every level the device holds, the function and every vertex's alpha) passing the
    test whole. The scene's opaque meshes draw under ATE GREATER 0x60 with AFAIL FB_ONLY (a
    failing pixel writes its colour but not its depth; every VU draw of list 0 in the corpus dumps
    v1700, v10103 and v5836), so without the range there would be no occluder; with it 63 of the
    65 prelit and lit code-32/36 meshes of v1700's list 0 and 99 of v5836's 132 have a texture
    whose alpha stays above it (`rd_replay_tool --list`). The walk runs before the replay's
    uploads (`replayFrame`: `rd__vis_frame`, then `rd__upload_dirty_textures`), so a texture not
    uploaded yet (dirty: every texture of a dump's first replay, a texture new or changed this
    picture in the game) has no scan for the plan; the occluder test then settles the decodes in
    flight (`rdtex_settle`, which the ring's estimate does right after anyway) and takes the scan the
    upload will make from the CPU copy (`rd__vis_hiz_pending_scan`: level 0 whole and the GS levels;
    a box chain's alpha stays inside level 0's range, the kept alpha coverage, `rd__mip_boost`,
    refused), composed with the vertices' range as the plan composes it, and the vertices' range
    itself as well (a failed upload draws untextured). Of
    its triangles in the index ranges `doVuDraw` draws, those drawn exactly in every state: all
    three vertices inside the program's region test (code 32: `0 < x, y < 4094`, `0 < w <
    16777214`; code 36: no clip flag in `mem[20..23]`'s space) with a margin the float rounding
    cannot cross, in front of the eye, GS Z inside ftoi4's range; not hidden by the content table,
    not raised by the later mark, not a sheet's tile. Such a triangle is `VU_RULE_EXACT` at its GS
    positions in every state: each corner lies within `r` of `x / w - 1/32` on each axis (ftoi4's
    truncation, the float product's error, the GPU's snap: 1/8 GS pixel covers a 4-bit sub-pixel
    grid on texels up to two GS pixels). A cell counts as covered when its square, grown by a GS
    pixel each way (a sample's depth may come from a sample up to a GS pixel away: a texel's
    samples about its centre, which the MSAA epoch loads from the scene and resolves into it, the
    epoch closing in the middle of list 0 when something reads SCENE) and by half a GS pixel more
    up and down (a draw with the frame head's half line puts a sample half a pixel lower in GS
    terms than one without), lies inside the triangle for every placement of its corners
    within `r` and by 0.25 GS pixel more: then the GPU rasterises every pixel or MSAA sample in it,
    at every scale (no face culling anywhere in the port). The cell rises to `floor(least corner
    Z) - 1` (the triangle's depth there interpolates its corners'). Only triangles whose screen box
    covers a 64th of the frame count, the largest first within `ICO_RD_CULL_HIZ_TRIS` (12000 a
    picture), inside the draw's scissor. A wall under ALWAYS resets the record first and counts
    only when every triangle it draws is exact, each cell at the least bound of them all (a sample
    holds whichever triangle came last).
  - *The occludees.* A mesh (prelit, lit, specular or reflection) or grid draw of list 0 under
    GEQUAL whose stream's bound (above) has every corner in front of the eye: every vertex is a
    convex combination of the corners, so its `x / w` and its `Z = 16 z / w` lie between the
    corners' (the mediant), and so do the GPU's points (exact corners within 1/16 plus the snap,
    homogeneous ones exactly, clipped points convex combinations). The corners' box, grown by
    those amounts, holds every sample the draw can touch, inside `(0, 4094)`; `Zmax` bounds every
    depth it can write, below 0xFFFF0000. It is hidden when every cell the box touches holds more
    than `Zmax + 4096 + Zmax / 2^17` (the depth buffer's steps: 256 GS Z units on D24, 2^-24 of the
    value on D32F; the interpolation's float error either way), with `max(Zmax / 256, 1024)` more
    for a mesh with the later mark (`vu_later_bias`'s cap). Then at every sample `depth >= cell >
    Zmax + margin`: GEQUAL fails at any rounding inside the margin. A coplanar decal or second pass
    is kept (strict compare and margin), and so is a draw touching a cell no single triangle covered
    whole (a cell is never the union of two triangles: a seam's samples may be neither's). Skinned
    draws and particles are not tested.
  - *Order and cost.* Before the walk, list 0 is read once for the occluders' triangles (the budget's
    sort over the whole list); the walk then tests each kept draw of list 0 against the record and
    puts its own triangles in after. The reset touches only the tiles written. The test's time is
    its own figure in the lines below (its target: 0.4 ms a picture on a phone's big core).
  - *Where the time goes, and the cheaper collect* (issue 179). Issue 179's Mali-G52 phone
    logged 14.4 to 16.1 ms of cull a picture, 12.8 to 14.7 of it the occlusion test, for 0 draws
    occluded in its scene blocks (the 10 s lines at L596, L634, L678 and L727 of the evidence
    log). The test's own split: the collect ran once a picture over every
    mesh draw of list 0, and for each candidate that passed the state, target, bound, program,
    alpha and box rules projected every vertex of the range it draws through
    `rd__vis_hiz_vertex` (in double: 32 multiplies and 6 divides a vertex, 32 more for code 36's
    clip matrix) and only then dropped nearly every triangle at the 64th of the frame; the
    rasterisation of the few kept and the occludees' tests are small beside it. On this machine
    the plain pass over the occlusion corpus (lavapipe, x86, the replay tool's `--stats`) takes a
    median 2.9 ms of cull a picture on a dump's first replay (2.1 the occlusion test; the textures
    not uploaded yet are scanned for the alpha proof) and 0.9 (0.75) on its third. With
    `ICO_RD_CULL_HIZ_FAST` on (the default; `0` the plain pass, a comparison) the collect makes
    the same occluders at less cost, each step exact:
    - *A batch's screen box.* For each batch of the draw, `rd__vis_hiz_screen_area` bounds the
      screen box of any triangle whose three corners lie in the batch's vertices and are accepted:
      the batch's box (kept per batch on the mesh's entry, as the frustum test's batches' box)
      through the matrix, every corner in front of the eye by the tolerance, so a vertex's exact
      `x / w` lies between the corners' (the mediant); the accepted corner `x = p - 1/32` is
      within 2^-32 of `p`'s exact value (its `w` and `x` clear their tolerances of 2^-18), far
      inside the 1/1024 GS pixel of room, and inside the region test's bounds, to which the box is
      cut. A batch whose box area is under `minArea` marks its vertices, and a triangle with all
      three corners in one marked batch is left unprojected: its own box lies in the batch's, each
      side at most the batch's and rounding monotone, so its area is under `minArea` too. A batch
      with a corner behind the eye is not marked; a sheet's tiles (`tiledFrom`) and a record of
      serial 0 have no batch boxes.
    - *A triangle's screen box.* Before the full projection, the corners' `x` and `y` exactly as
      `rd__vis_hiz_vertex` makes them (the same products in the VU's order, the same divide and
      offset: the same bits, under `-ffp-contract=off` and without excess precision,
      `cmake/IcoFlags.cmake`) and the area as `rd__vis_hiz_tri` takes it: under `minArea` the
      triangle is left, as the full pass would leave it at the area. Equal by construction, so no
      bound is needed. A later-marked triangle or a sheet's tile, never kept, is left unread too.
      A draw under Z test ALWAYS reads `lbAll` and whether every triangle is exact, so it takes
      the full pass.
    - *The walk's verdicts.* `cmdVerdict` of an occluder candidate in the collect is kept (its
      verdict, reason, counts and bound) and the walk takes it for the same command instead of
      working it out again (the same state at that command, the entries kept by stream version).
    - *The pending scans.* A texture not uploaded yet is scanned for the alpha proof once a
      collect, not once a draw (`rd__vis_hiz_scan_memo`). The decodes' settle before the collect
      (`rdtex_settle`, a wait for the decode workers) is timed apart, outside the occlusion
      figure.
    - *The collect cache* (`rd_vis_hiz_fast.c`). A draw's occluder triangles are a function of
      the mesh's stream, index list, batches and marks (new only with a new stream serial), the
      sheet's tile bounds, the draw's batch range and clip mode, VU memory 16..23, `minArea`, the
      extended state and the pass; a draw whose key is all of these byte for byte takes the
      triangles kept from an earlier picture (a still camera, a paused or re-shown picture): 512
      sets of 4 entries, at most 32768 triangles kept in all (past it the entries no draw of the
      picture read go).
    `ICO_RD_CULL_HIZ_CHECK=1` works out in full every triangle the fast collect leaves and every
    cache hit, and counts a difference. The proof: `rd_vis_hiz` (random meshes, cameras and frames
    against the plain pass, field for field), `rd_vis_hiz_corpus` (every row of the occlusion
    corpus at three settings, the third the cache's: the same 26 counts as the plain pass and the
    table, no check wrong) and `rd_cull_ab` on Vulkan and OpenGL (every picture byte for byte).
    Not taken: a triangle's box as the cells it covers (claims cells it does not), `1 / w`
    multiplies (other bits), coarser cells or fewer occluders (culls less), the vertex pass on
    other threads (measure first: the line below says what is left).
- *The numbers and the default.* Over the corpus of the gate (`rd_cull_ab`, 2026-11-03: 33 dumps,
  every run of them) the frustum test left out 3137 of 12470 scene draws, 25 % of them, and the
  occlusion test 3 more; 2838 targets of those runs equal the off run's byte for byte. The skipped
  share is the draws that put nothing on the screen (above: a median 54 % of the commands of list 0,
  77 % of the frame of issue 179: they cost a tile-based GPU 60 to 150 us each on a Mali-G52, whatever
  they cover), so the saving is the CPU's per-draw walk, the vertex pre-pass and the GPU's vertex and
  binning work of draws that cover nothing; it is largest on a phone that is draw-bound, and
  unmeasured on one until a phone log with the test on sits beside one with `[dev] cull = off`:
  `tools/cull_log_compare.py` reads list 0's GPU ms and the walk's ms from the two. The occlusion
  test is far smaller and costs more: after the alpha proof of the occluders (a texture not
  uploaded yet is scanned from the CPU copy), the replay tool's second replay on this machine
  (lavapipe, x86) found 0 to 1 draw hidden a dump, at 0.5 to 2.3 ms a picture, above the 0.4 ms a
  phone's big core can spare. The default is `full` on an immediate-mode GPU (the maintainer's call: the occlusion test
  ships on). The phone's log decided the other half (issue 179, a Mali-G52: the cull cost 7.49 ms of
  CPU a replay, 6.80 of it the occlusion test, for 0 occluded in the block): a tile-based
  profile (`RdProfile.tiler`) defaults to `frustum`; `[dev] cull = full` keeps the test there. The pictures
  are the same either way (the test only skips what the depth hides: `rd_cull_ab`, `rd_vis_hiz_corpus`;
  `rd_vis` checks the default per class). If it must pay, the next steps are
  a union rule over adjacent triangles (a cell is covered today only by one triangle whole, so the
  cells on a wall's internal diagonals never count) and the occludee's box per batch.
- *Measured in play: left out where it does not pay* (issue 230; `port/render/rd_occ_pay.h`,
  `rd_occ_pay.c` the decision, pure, `rd_occ_pay_run.c` the renderer's side). Under the default
  `full` (no `[dev] cull` set: a mode set by hand is kept as it is) the test is judged on the device
  that runs it. The Steam Deck's log at the Waterfall's bridge had it at 3.02 ms of the render
  thread a picture for 6 draws hidden, with the render thread at 17.4 ms against a 16.7 ms period;
  over that log's 648 blocks in play the test took 0.6 to 4.3 ms a picture and hid 0 to 56 draws
  (56 in the elevator, at most 17 elsewhere).
  - *The window* is the 10 s performance block: the records `rd_perf_pop` hands the window
    (`rd__occ_pay_add`), closed where the block's backend text is written
    (`rd_perf_backend_text`: `rd__occ_pay_block`). A window is measured when every replay in it
    was under the rule and began in play (the game's play layout: `rd_occ_pay_play` from
    `window_perf_rank.c`'s step, kept in the record, `RdPerfRecord.occPay`), all of one stage
    (`abStage`), the test ran in at least 30 of them and in three quarters of them, and some had
    GPU times with list 0 drawing.
  - *A stage's first windows are its own* (`rd_occ_pay_first`): until a measure has kept the test on
    there, the windows are 10 s long as the blocks are, but start 2 s into the stage's play (the fade
    in is not measured) and not where a block happens to end. A costly test goes 22 s into the
    stage at any picture rate; by the blocks alone it went after 20 to 30 s. They are of time and
    not of pictures, so a first view that hides nothing for a few seconds decides nothing. A test
    left out by them is looked at again after one window, not 18: where the stage begins to pay
    just after, the test is back within three windows. If that look finds it costly still, the
    blocks go on as below, its next measure no later than 18 windows from the first verdict.
  - *The measure*, over the replays the test ran in: the cost is its render-thread time a replay
    (`cullHizMs`: the collect, the raster and the occludees' test; the decodes' settle is not in
    it, the upload waits for them anyway); the saving is the draws it hid a replay
    (`cullOccluded`) times what a list-0 draw costs in this window on this device: list 0's and
    the VU pre-pass's GPU time over the timed replays divided by their list-0 VU draws drawn
    (`occList0Kept`), plus the render thread's walk of list 0 over every replay divided by its
    list-0 draws. The whole pre-pass and every command of list 0 are put on its VU draws, so the
    rate is if anything too high and the rule errs toward keeping the test. No device name and no
    table: every figure is the window's own. A draw the batch test would have dropped is not among
    those hidden (above).
  - *OpenGL's GPU times* hold the GPU's waits for the walk (a list runs while it is recorded), and
    the walk is in the rate already. There the GPU's part comes from the window's replays with a
    busy time ([RHI.md](RHI.md)). In a window with none (Mesa's virgl has no such clock) list 0's
    GPU time is the part of its span over the same replay's walk, so the rate is the larger of the
    two and not their sum: never over what the draws took, and never under half of it. The
    pre-pass's span stays whole, its render-thread time being counted nowhere else. The line then
    says `its waits for the walk taken out`.
  - *No GPU times*: no window is measured, so the test stays as it is. After 120 pictures of play in
    a row without one, a line says so, once a run: `cull: the occlusion test not measured in play:
    the graphics device gives no GPU times (120 pictures in a row): it stays on in stage 22, and as
    it is in every other`.
  - *The rule.* A window costs when the cost is over 10 times the saving, pays at 5 times or
    under, and is even between (no change either way): the per-draw rate is an average, and a
    hidden draw may be a large one. A stage not left out earlier in the run starts with the test on. On: 2 costly windows of
    play in a row leave it out in that stage (the line); a paying or even window ends the row, a
    window not measured neither adds to it nor ends it. Left out: after 18 windows of play in the
    stage (3 minutes; a pause's windows do not count) it runs for one window again (no line); if
    that window pays it is back on (the line), else it is left out again and the count starts
    over; a measure window not measured goes on into the next.
  - *Each stage's verdict is kept for the run* (`RdOccPay.kept`, a fixed table of 128 rows by stage
    number, no allocation and no file). The window that sees another stage writes the stage left
    into its row (left out, the windows of play towards its next measure, the measure it was made
    from) and the new stage takes its own: one left out earlier in the run is left out again at
    once (a line with the numbers it was made from), its count towards the next measure going on
    from where it was, so it is still measured every 18 windows of play in it and a verdict cannot
    go stale; a measure that was due when the stage was left is taken in its first window back.
    A stage never left out starts on with every count from 0, as a stage never seen. The render
    thread reads each stage's word (`rd__occ_pay_runs` with the replay's stage: the decision's
    stage and a bit for each kept stage, published at each window's end), so a stage taken again
    is left out from its first replay. A window over two stages that ends in the decision's stage
    (22, 23, 22) changes nothing. A stage number outside the table (128 and over; the discs have 104
    or 106) keeps nothing: it is decided as before the table, its decision forgotten when the stage
    changes and put back on by a window over two stages.
  - *What forgets every verdict* (`rd__occ_pay_forget`: the render thread runs the test in every
    stage from its next replay; at the next block's end every row is cleared, the decision is on
    with every count from 0, that block's window is not measured, and a line names the change when
    a stage was left out): the scene's resolution (the targets' scale changed, or brought down when
    they did not fit the GPU) and the preset or the anti-aliasing changed (`rd_core.c`
    `rd_begin_frame`), the scene's size changed (`rd_reset_scene`), a renderer made (`initCommon`:
    the start, a Graphics API switch, the device made again after a failed switch), the device lost
    or the GPU reset after a hang (`rd_ab_run.c`), and an exact save state loaded (`rd_mesh.c`
    `rd_drop_vu_meshes`, the load's renderer half). A save state continued from its checkpoint goes
    through the game's own load: its stages reach the rule as stage changes and keep their
    verdicts.
  - *No oscillation.* While on, a change needs 2 costly windows in a row, so windows that
    alternate cost and pay never leave it out; while left out, the only way back in a stage is a
    measure, at most one every 19 windows; so in one stage the decision changes at most twice in
    any 21 windows in a row, and twice more where the stage's own first windows left it out and its
    first look brought it back (`rd_occ_pay` checks the blocks' part it over 20000 random windows, and over 20000
    windows of three stages visited at random with their verdicts kept: a verdict taken again is
    not a change, and a stage's count goes on over its visits).
  - *The picture.* Left out, the walk is the frustum mode's: the same NOPs in the shadow, the same
    reasons; every draw the test would have hidden is drawn and writes nothing (`rd_vis` compares
    the shadow byte for byte, `rd_cull_ab` the frustum mode's and the test's targets with every
    draw replayed). What reads the result beyond the shadow are counters: the 10 s lines, the
    scene ledger's occluded rows, `stats: cull why`. The interpolation pairs the frames as recorded,
    before the culler; the store plan, the strip joining and the fades fold read the frame as
    recorded where they must (above).
  - *What the reporter's log says it would do* (the block lines read again with the rule's sums,
    list 0's draws taken as the cull's kept draws over every list, which makes the saving smaller
    than the rule's): of the 648 blocks in play 6 are at 10 times or under (the elevator's, 56
    draws hidden for 2.85 ms at about 6.6 times) and none at 5 or under, so on that device the
    test would be left out in every stage after its first two windows, the elevator too (its
    blocks of 0 to 3 hidden draws make the row of two), and measured again every 3 minutes. Over
    that log's blocks, fed in order through the decision itself, the test runs in 197 to 201 of the
    648 blocks in play (30 to 31 %) when a stage change forgets the verdict, and in 84 to 87 (13 %)
    with each stage's verdict kept: what is left is each stage's first two windows and its
    measures, 20 of them (11 when a stage change forgot the count).
  - *Tile-based phones* keep the profile's default (`frustum`: the test never runs, so the rule
    never applies). The rule could stand in for it, but on the Mali-G52 the test cost 6.8 ms a
    replay: two windows at the start of every stage and one window every 3 minutes at that cost is
    what the profile's default avoids, so the profile's rule stays.
- *The gate.* `rd_cull_ab` ([TESTING.md](TESTING.md)) replays the fixtures of
  `test/fixtures/lists/cull.txt` (frames whose list 0 is placed by `@scene place`:
  [TESTING_FIXTURES.md](TESTING_FIXTURES.md#the-placement-rules-opt-in)) with the test off, frustum and
  full at Original 4:3, Enhanced 4:3 2x, Enhanced 2x at a wide frame's own aspect and once with MSAA
  4x: every target's PNG of both byte for byte the off run's, the full run's frustum count the
  frustum run's, each fixture's declared frustum and occluded counts, and draws skipped and hidden
  over the list. The A/B is meant to run on both lavapipe backends, Vulkan and OpenGL (the OpenGL run waits on a
  fix to the cull path under that backend, to be written up when it lands). `rd_vis` holds the
  bounds, the planes under random cameras and the VU references (`vu1_ref`) as the oracle, and the
  occlusion test's vertex and occludee bounds against the float product, the rasterisation's
  inner rule against every corner placement, its verdicts and the frame cases.
- *The key and the lines.* `[dev] cull = off | frustum | full` (`ICO_RD_CULL`; full by default:
  the frustum skip with the occlusion test; frustum by default on a tile-based profile, where the start
  line adds `the profile's default: ...`, the profile line `cull frustum (the profile: ...)` and the 10 s
  line `(profile default)` in place of `([dev] cull)`). The start line `rd: cull: full ([dev] cull, ICO_RD_CULL): ...`
  (under full a second, `rd: cull: the occlusion test: up to N occluder triangles a picture
  (ICO_RD_CULL_HIZ_TRIS), cells of 2 GS pixels`), the summary's `cull frustum`, the backend's 10 s
  line `; cull: N of M scene draws skipped a replay (F frustum, O occluded), T ms (occlusion H)
  ([dev] cull)` and `rd_replay_tool --stats`'s `stats: cull frustum: N of M scene draws skipped (F
  frustum, O occluded), T ms; not tested: E exempt, U unbounded; skipped beyond the left ...;
  occlusion: K occluder triangles (B past the budget), C cells, D draws tested, R resets, H ms`
  (`--cull off|frustum|full` sets the variable; `--occlusion` replays with it off). Where the
  occlusion test ran, the 10 s line goes on after `([dev] cull)` (so `tools/cull_log_compare.py`'s
  `CULL_RE` reads the part before as it did), each figure the mean a replay: `; occlusion: collect
  C ms (settle S, alpha A, vertices V ms for Nv vertices, Nt triangles kept of Na; cache Hc of Dc
  draws), raster R ms (Nc cells), test X ms (Nd draws tested); occluders used U, refused:
  state/chain/target/bound/program/alpha/small/no-tri a/b/c/d/e/f/g/h; past the budget B`. `H` is
  `C + R + X` (and the walk's bookkeeping around them); `S` is the decodes' settle before the
  collect, in neither `H` nor `C` (in `T`); `A` the occluders' alpha proofs and `V` the vertex
  pass, both inside `C`; `Nv` the vertices projected (in full and for the screen box alone), `Na`
  the triangles read and `Nt` those kept as occluders before the budget; `Hc of Dc` the occluder
  draws that took their triangles from the collect cache of those that reached the vertex pass;
  `R` the rasterisation of the walk's occluders and `X` the occludees' tests; then the occluder
  candidates by the rule that refused them (`stats: cull occlusion:`'s names). A collect costing
  most of `T` with `V` most of it says the vertex pass is still the cost (`Nv` against `Na`: how
  much the screen boxes left); `S` large says the decode workers were behind; `Hc` near `Dc` on a
  still scene says the cache holds. `rd_replay_tool --stats` prints the same parts after the
  reasons: `stats: cull occlusion cost: collect C ms (settle S, alpha A, vertices V ms: F in full,
  B for the screen box alone; N triangles read, K kept, L left by their batch's box, M by their
  own; cache Hc of Dc draws), raster R ms, test X ms; fast on|off, check: N checked, W wrong`.
  Under the default `full` the 10 s line then gives the in-play rule's state (above) at the
  block's end: `; occlusion test: on in stage S (last measured C ms against V ms saved; K of 2
  costly windows in a row)`, `; occlusion test: left out in stage S (...; measured again after N
  more windows of play)` or `; occlusion test: measured again in stage S (left out; ...)`
  (`not measured yet` in place of the figures before a window was measured). A change of the
  decision is a line of its own: `rd: cull: the occlusion test left out in stage 22: it cost more
  than 10 times what it saved in 2 windows of play in a row; in the last it took 3.02 ms of the
  render thread a picture and hid 6.0 draws, worth about 0.044 ms (0.0036 ms a draw of the GPU's
  list 0 and pre-pass, 0.0037 of the render thread's walk); kept for the run, measured again after
  18 windows of play in this stage`, `rd: cull: the occlusion test back on in stage S: measured again it
  took ...: within 5 times what it saves`, `rd: cull: the occlusion test back on: stage T is
  another stage (stage S keeps its verdict, left out, for the run), measured again`, `rd: cull: the
  occlusion test left out in stage S again, the verdict kept from earlier in the run: when it was
  made it took C ms of the render thread a picture and hid H draws, worth about V ms (...); measured
  again after N more windows of play` (or `measured again in its next window of play`, with `; then
  the occlusion test back on in stage S: ...` when that window's measure pays), and `rd: cull: the
  occlusion test's verdicts forgotten (the preset changed): it was left out in N stages; every stage
  measured again from the next window`. A stage number of 128 or more keeps the words of before the
  table: `measured again in another stage or after 18 windows of play`, `back on: stage T is another
  stage (it was left out in stage S)`, and for a window that went over another stage and back, `rd:
  cull: the occlusion test back on: the window went over another stage and back to stage S (it was
  left out there), measured again`. The 10 s state gains `; kept for the run: left out in K other
  stages` while other stages keep a verdict. The summary's `cull full` says
  nothing of it: that line is written once, as the window opens, before any window is measured.
- *The skin check.* `rd_replay_tool --skin-check` checks every skinned command of the dump
  through the skinned draws' bone-block check and prints `<dump>: skin check: ...`
  ([VU_SKIN_CHECK.md](VU_SKIN_CHECK.md#switches)).
- *Why each command was or was not skipped.* `rd_replay_tool --stats` follows that line with
  `stats: cull why: <reason> <count>; ...`: one reason a scene draw command, the counts summing to
  M (`rd_vis.h`, `RD_VIS_WHY_*`). Skipped: by the stream's box, by the batches' box (what only the
  batches' box took). Not tested: particles, the 2D lists (11, 12), no target, a skinned draw under clip none (code 34).
  Occluded: by the occlusion test. A mesh or grid under code 34 is `code 34 reaches`.
  Not bounded: no payload, clip unknown, no mesh (no record, a program the layout does not fit, a
  batch range outside it), no bound (none or not finite), skinned refused, grid refused. Replayed
  because the bound reaches the target: skinned, grid, scissor mesh (code 36, which is never
  skipped behind the eye), mesh of several batches (a whole-mesh box too loose for the draw's
  packets where the batches' box does not help), one-batch mesh (the draw is partly or wholly in
  the rectangle, or its triangles are, through the box, outside it). `stats: cull occlusion:` follows
  (`RD_VIS_HZ_*`): list 0's mesh commands as occluder candidates by the first rule that refused
  them (state, chain plane, no PSMZ32 depth, skipped or unbounded, program, alpha test not proven,
  box under a 64th of the frame, no exact triangle) or `occluder used`, and the list-0 draws the
  frustum test kept by their outcome (occluded; not a mesh or grid under GEQUAL; no record; no
  occluder yet; box refused; box outside the record; a cell uncovered; within the margin).
  `tools/cull_corpus.py` runs
  the corpus under `--cull off|frustum|full` with `--occlusion`'s count of the draws that put no
  sample on the screen beside it, and writes `build-host/tmp/v0101/evidence/perf/cull.md`
  ([TESTING.md](TESTING.md)).
