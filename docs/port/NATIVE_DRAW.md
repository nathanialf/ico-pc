# The native draw

The native draw of the world meshes (moved out of [PIPELINES.md](PIPELINES.md#the-native-draw) for its size).


The native draw is the way a world mesh command can be drawn the way a native port draws
world geometry: from the mesh's own stream on the GPU, one vertex shader invocation a vertex, the GPU's
own clipping and interpolation, and no per-triangle work anywhere: the prelit, lit, skinned and
grid meshes. It is on by default on every device in a release and a release candidate alike (the
owner's ruling: on in a release, held to its gate and its start-up check), where a device-table
row sets `NATIVE_DRAW` (the row `mali`: Arm's Mali GPUs under Vulkan), and with the tests' env
word `ICO_RD_NATIVE_DRAW=1`, and unlike every other path here it
is not held to the reference's bytes: it is held to a stated "looks the same" gate (below).

**What is static and what is not.** A static mesh's stream (the VIF payload's quadwords: position,
ST, colour for the prelit program), its index list (`ICO_VU_INDEX(kick, corner)`), its shared
vertices' list ([Shared vertices for clip mode none](PIPELINES.md#shared-vertices-for-clip-mode-none), made for
codes 32 and 36 too under the env word) and its marks are made once and live in the device arena
from the mesh's first upload. A picture changes only the command's VU memory (`VuCB`: the model to
GS screen matrix at 16..19, the clip matrix at 20..23, the UV offset), the draw's state and its
place in the lists.

**The vertex shader** (`port/shaders/vu_native.hlsl` `vu_native_prelit_vs`, `RD_VS_VU_NATIVE`, for
codes 32, 34 and 36 alike) reads the vertex the index value names (vertex `kick - 2 + corner`, for
the list and the shared list alike), runs the program's own vertex statements (`vu_prelit.hlsl`
`vu_prelit_vertex`: `M * pos`, the divide, ftoi4, the colour and ST) and outputs the position the
reference gives that vertex as a corner of a triangle the GPU clips (`vu_corner_cut_position`): its
GS position (the 12.4 X and Y, `gs_depth` of the ftoi4 Z) where it has one, else the homogeneous
form (`vu_homogeneous_position`, the GS Z linear in clip space), which the GPU clips against the
view volume and the target. Its outputs are the no-planes pixel shaders' input (`VuPSIn` under
`ICO_VU_NO_PLANES`: colour, STQ and the chain plane's distance, 36 bytes a vertex against
`VuVSOut`'s 148), and the draw's passes take `vu_np_ps` and `vu_texa_np_ps` (and their `_nodual`
and `_dstatt` twins) in place of `vu_ps` and `vu_texa_ps`; the discard-free twins' and the fast
build's bits are taken off the key (both read the planes). Everything else of the draw is the
reference's: the planned passes, blend and tests, `DrawCB`, textures, the pass and the place in the
list.

**The lit meshes** (normal_l: `RD_PROG_LIT` codes 32 and 36, `RD_PROG_LIT_SPEC` code 34,
`RD_PROG_REFLECT` code 38) take the same draw through `port/shaders/vu_native_lit.hlsl`
`vu_native_lit_vs` (`RD_VS_VU_NATIVE_LIT`) and its marks form `vu_native_lit_marks_vs`: the lit
program's own vertex statements (`vu_lit.hlsl` `vu_lit_vertex`: the two light matrices of VU memory
28..35 and the ambient column, the colour clamp, the specular pass's fourth power, the reflection's
ST), the variant in the native draw's `vu_rec.w` (0 normal_l, 1 its specular pass, 2 the
reflection: the VuCB word the triangle stage reads, unread in a native draw), the clip mode the
reference's (`vu_lit_mode`: codes 34 and 38 the region test, so they need the region proof as code
32). Their shared lists are made under the path as the prelit meshes'. Every native key carries the
prelit program (the native pipeline reads its vertex shader, not the program), so the start-up
set holds one set of keys a native vertex shader. The run's line counts the draws by kind (prelit, lit, skinned,
grid) and the commands of each kind the frame has, taken or not. Its last parts itemise what is not native:
`the pre-pass left a replay:` the entries and vertices the vertex pre-pass still records by kind
(prelit, lit, skinned, grid, particles) and why (velocity: its velocity is the record's; held: a
moment that holds the native draw; counted: the reference run; program: no native form, the
particles; or the verdict's refusal), and `kept on the reference path:` the draws and triangles by
kind and refusal. The same line is the game's 10 s line while the path draws. Its last part counts the late refusals:
a draw the native path refuses after its command was left out of the vertex pre-pass would be drawn
through the program's own entry (a pipeline made on first use in play, and a dearer draw than the
reference's record path), so every refusal a command can know is decided before the exclusion (the
verdict, a held moment, the skin check's candidates: a skinned command stays in the pre-pass while
the skin check is on), a pass with no no-planes build is avoided (`vu_texa_np_ps_dstatt` exists
for the attachment read), and a mesh (or the grids) refused late once keeps its commands in the
pre-pass from the next replay on (`late`); `rd_native_ab` holds the count to 0. Its very last part counts the
commands' verdicts a replay, computed and reused: the pre-pass's exclusion computes a command's
verdict once and its draw reuses it (`verdicts: C computed, R reused a replay`). A draw the native
path takes keeps the reference's plan until it is taken; then its colour and alpha pairs go to one
pass on its own keys where the one-pass blend's plain class is in use and the native draw's own
start-up check drew them byte for byte ([PIPELINES.md](PIPELINES.md#the-one-pass-blend), "The
native draws' pairs"; every corner at its GS position: `VU_NATIVE_EXACT`).

**The skinned meshes** (cluster: `RD_PROG_SKIN` code 20, `RD_PROG_SKIN_SPEC` codes 22 and 24) take
the same draw through `port/shaders/vu_native_skin.hlsl` `vu_native_skin_vs`
(`RD_VS_VU_NATIVE_SKIN`): the cluster program's own vertex statements (`vu_skin.hlsl`
`vu_skin_vertex`: two bones' points from `VuBoneCB` blended by the weights, VU memory 4..7, the
blended normal through the lights), the variant in `vu_rec.w`, the mesh's shared list's skinned
form where it is on, else its own list (the program reads no hide or later mark and has no chain
plane: [Shared vertices of the skinned and later-marked meshes](#shared-vertices-of-the-skinned-and-later-marked-meshes)). Its region test is against VU
memory 0 and 1, so a command is taken only where `rd__native_skin_proof` proves every vertex inside:
each used bone slot's box of the culler's skinned bound (`rd_vis.h` `RdVisSkin`) through its bone
and memory 4..7, eight corners a slot (weights in [0, 1] put a vertex's blended point between its
two bones' points; the weights' sum off 1 widens the tolerance), else the command keeps the
reference (`region`). The skin check's draws keep the reference.

**The grids** (mesh: `RD_PROG_GRID` code 20, `RD_PROG_GRID_LIT` codes 22 and 24, the procedural
grids of cloth, flags and the barrier) take the same draw through `port/shaders/vu_native_grid.hlsl`
`vu_native_grid_vs` (`RD_VS_VU_NATIVE_GRID`): the mesh program's own vertex statements
(`vu_grid.hlsl` `vu_grid_vertex`) from the draw's payload stream in the ring, through the list the
CPU writes for the draw (its shared values where they are on: [The position-only stream and the
grids' shared vertices](#the-position-only-stream-and-the-grids-shared-vertices)), the variant in
`vu_rec.w`. A grid has no facing data and is drawn
two-sided under the camera rule (`ICO_VU_TWO_SIDED`: every triangle its region rule drops is drawn
clipped), so there the GPU's clipping is the whole rule and no proof is asked for; elsewhere
(`[dev] region_rule = ps2`) the draw is taken where every vertex of its strips is proved inside the
region window (`rd__native_grid_command`).

**What keeps the reference, and why.** The region rule's drops are the one per-triangle decision
the GPU's clipping does not make: under the camera rule a dropped mesh triangle facing away from
the eye stays dropped (the inside of a cliff the camera clips into), and a skinned draw keeps the
PS2's drops (it is not under the camera rule). So a region-test command the CPU cannot prove
inside the window (an object at the picture's edge or at the eye) keeps the reference. Deciding
those triangles on the GPU is the reference program's rule itself (`vu_mesh_out` without the
attribute planes): about 46,000 to 50,000 SPIR-V words with the tick cameras (17,568 without), three
vertex evaluations an invocation, which costs more than the reference's record path for the same
draws. The lighting is the same statements on the same
words, so a lit vertex's colour is the reference's bit for bit; only its interpolation differs, as
the prelit colour's.

Consecutive native draws of one state are joined in the draw merge's run through its
merge build (`vu_native_prelit_merge_vs`: each draw's `VuCB` through the run's table, as the
programs' merge builds read theirs).

**The console's per-triangle rules are not reproduced**: they imitate what the console's
rasteriser did with triangles crossing its window, which the GPU clips exactly.
- Code 36's cut and kick: the reference draws a batch's triangles the VU cuts first, under the
  fans' PRIM (ABE on, so blended by As), then the kicked ones. A code 36 command takes one of three
  forms, decided per command and picture (`rd_replay_vu.c` `vuNativeVerdictSt`, in the pre-pass's
  exclusion or at the draw; the form adds no pipeline key):
  - **uncut**: every vertex of the mesh proved inside the clip window under the command's clip
    matrix (`rd_native.c` `rd__native_scissor_proof`: the culler's box of the stream with its pos.w
    range, sixteen corners through VU memory 20..23 in double, w and w plus or minus x, y and z held
    clear of the shader's float tolerance). No triangle has a clip flag, so the reference kicks
    every one at its GS position: the command is drawn once, every corner at its GS position
    (`VU_NATIVE_EXACT`), whatever its material: exactly the reference's kick draws where its plan is
    one pass or a colour and alpha pair; for an alpha-test split see "The alpha-test split over
    several batches" below;
  - **once**: the batch drawn once in strip order under its own state where that holds the gate
    (`rd__native_cut_verdict`): an order-free blending material (sums and differences clamped at
    each step) with Z write off, or a non-blending material whose ALPHA register is the lerp and
    whose As range (the draw's, the vertices' span modulated by the texture's scanned alpha, cut
    to what the alpha test lets through) is within 127 to 129, where max over d of |floor(d As /
    128) - d| is the gate's 2 levels at most (2 at 127 and 129, 4 at 126 and 130). A vertex alpha
    of 127 draws so. It is drawn through the marks form with the cut and kick flags both, each
    triangle by its own verdict, so a kicked corner takes its GS position as the reference's kick
    (a saturated Z near the eye included);
  - **the exact cut form** (`RD_NATIVE_FORM_CUT`) for every other command: the reference's own
    two draws a batch, the cut draw under the fans' state and then the kick draw (under the fans'
    state with `ICO_VU_FUSED` where `vuFuseVerdict` fuses the pair, else under its own), each drawn
    natively through the marks form on the mesh's own list. Each corner evaluates its two
    neighbours' clip flags (`vu_native_common.hlsli` `vu_native_clipf`: the program's own
    `vu_clipw` of VU memory 20..23 times (pos, pos.w), the same bits) and gives its triangle the
    reference's verdict (`vu_native_cut_fate`: cut where any corner has a flag, rejected where all
    three share one): a triangle is drawn only by the draw that draws it in the reference, a kicked
    one at its GS position and, in a fused kick, with the plane distance -1, so the no-planes
    pixel shaders write it unblended as the reference's fused kick; a rejected one is culled. The
    same triangles in the same order under the same states: the picture is the reference's but
    for the interpolation. A flag interpolated from the vertices would not do: a vertex shared by a
    cut and a kicked triangle has one value, and on a cut triangle with one flagged corner it is 0
    along the edge between the other two. The form costs three invocations a triangle in each of
    the two draws, each with two more clip products; it is taken where its pipelines are in the
    start-up set (no DATE, a Z test other than ALWAYS) and no destination read goes through
    storage, and a pair with a chain plane is not fused (the mark is the plane distance's sign).
    Within such a command a batch whose own box is proved inside the clip window this picture
    (`rd__native_scissor_proof` over the culler's per-batch box, `rd_vis.c`
    `rd__vis_mesh_batches_box`) has an empty cut draw and kicks every triangle, so a run of
    consecutive such batches is one native draw under the command's own state at the GS
    positions, through the shared list where it has one (`rd_vu_native_arm.c` `rd__vun_uncut_arm`):
    no clip flag read, the reference's order kept (but for an alpha-test split, below).
  - **the one fused draw** (`RD_NATIVE_C36_FUSED`), taken before the two-draw form wherever its
    own verdict holds (`rd_native.c` `rd__native_fuse_passes`, called by `rd_replay_vu.c` `vuNativeFuseVerdict`: `vuFuseVerdict`'s proof pass by
    pass, so the alpha test's split pair fuses too, and without the one-pass blend's unfusing,
    which a native draw never takes; without dual-source blending each colour and alpha pass
    pair of the cut joined before the comparison, the kicked pixel taking its colour pass at
    factor 1.0 and its alpha pass's As as the kick's own pass) and no velocity draw is noted. Marked: the whole command is
    one native draw in strip order under the fans' state with `ICO_VU_FUSED` alone. Under one
    plan already (the state's ABE on, or the alpha plan's blending off on the cut): one native
    draw under the state with the cut and kick flags both (no mark; a pair the reference never
    draws), also where its order can show (see "The one plan's order" below). Either way each corner gives its triangle
    the reference's verdict from its neighbours' clip flags: cut triangles blended as the fans,
    kicked ones written unblended, rejected ones culled. Not taken under the tests'
    `ICO_RD_NATIVE_TWICE=1` (`forced`: `rd_native_ab`'s twice runs draw the two-draw form), nor for
    a split plan under `ICO_RD_NATIVE_SPLIT_EXACT=1` (`split`). Without dual-source blending a cut's lerp is a colour and an alpha pass where its kick
    is one pass: there the batches proved uncut this picture are drawn apart under the kick's own
    pass (`the one fused draw's extra passes` on the line), and the fused draws take the runs of
    the other batches only. It is looks-the-same, not exact: a pixel differs only where a cut
    triangle and a kicked triangle of the same batch cover it in another order than the
    reference's (the batch's cut triangles before its kicks; an earlier batch's kicks come
    before a later batch's cuts in both), with the later one passing the depth test (a cut
    triangle in front of an earlier kick, or at an equal depth under GEQUAL). There the reference
    blends the cut pixel over what was behind the kick and the one draw over the kick, by (128 -
    As) / 128 of the difference between the two for the lerp; the start-up check holds its order
    case's largest difference to that bound. `rd_native_ab`'s gate judges it on every fixture and
    mode, and the start-up check carries the case inside the gate and, in a frame of its own,
    outside it (it must show there). A draw the native path refuses draws nothing
    (`rd_replay_vu.c` `s_nativeArm.only`) and the command takes the two-draw form.
  The run's line counts code 36 by form (`code 36 by form (commands, batches, triangles, vertex
  invocations): once by proof C B T I, once within the gate C B T I, once fused C B T I, twice C
  B T I, kept K commands`) and the one fused draw's verdicts on the exact cut form's commands
  (`the one fused draw's verdicts (commands): marked N, one plan N, velocity N, off N, build N,
  passes N, dst N, blend N, planes N, plans N, split N, forced N`).
    Elsewhere the command keeps the reference by the cut rule's arm: `cut-blend` (a lerp, or an
    order-free blend with Z write on), `cut-formula` (another ALPHA on a non-blending material),
    `cut-vertex-alpha` or `cut-texel-alpha`.
- Code 36's reject (all three corners past one of its clip planes) and its guard band: culled in
  the exact cut form, drawn and clipped by the GPU in the other two.
- Code 34's 16-bit wrap: not reproduced (the packet's box is inside the clip window).

**The decisions that change what is seen stay, per command on the CPU** (`port/render/rd_native.c`
`rd__native_command`, once a command in `rd_replay_vu.c` `doVuDraw`), never per triangle in the
shader:
- code 32 is taken where the CPU proved every vertex of the mesh inside the region window under
  the command's matrix (`rd__native_region_proof`: the culler's kept box of the stream, its eight
  corners through the matrix in double, each bound held clear by the float tolerance of the
  shader's `h` and a quarter GS pixel for the divide's rounding; then the rule draws every
  triangle exactly), else kept on the reference, whose camera rule leaves out a dropped triangle
  facing away (an open mesh seen from behind near the eye);
- the hide mark (the content table's triangles drawn nowhere) is made per mesh: under the env
  word the shared list gives a hidden triangle's three corners one value (zero area: no pixel), in
  the batches the record path never draws from that list;
- a command with a kick carrying the later mark (a triangle over an earlier coplanar one of its
  mesh: the railings' lattice), and a mesh with marks and no shared list (a sheet of the content
  table), are drawn in the marks form: the mesh's own list through `vu_native_prelit_marks_vs`.
  Each value of that list (`kick * 4 + corner`) is one corner of one triangle, so the invocation
  reads its triangle's marks (`vu_kick_marks`): a hidden triangle's corners are culled, and on a
  later triangle's corners it evaluates the other two vertices and adds the reference's own bias
  (`vu_later_bias` of the three GS vertices, where all three have their GS position and Z is below
  the top band, times `g_z.x` and w). The depth is the reference's bit for bit, so the later
  triangle orders against its base and every other draw as the reference's does. A rasteriser
  depth bias was not used: its slope is the clipped primitive's per pixel (the reference's is the
  sum of the GS gradients), its scale depends on the target's, its float form is relative to the
  depth where the reference adds 512 GS units, and its clamp is an optional Vulkan feature. The
  form costs three invocations a triangle on the mesh's own list and two more vertex evaluations
  on a later triangle's corners; outside code 36's cut and kick draws it takes the shared list's
  later form where that is on (one invocation a vertex of its plain triangles: [Shared vertices
  of the skinned and later-marked meshes](#shared-vertices-of-the-skinned-and-later-marked-meshes));
- a command the native draw takes is left out of the vertex pre-pass and its record (unless the
  record gives it a velocity), so its vertices are evaluated once, by the native draw.
A draw also keeps the reference in a self-test's replay, the pipelines' gathering, the loss
bisect's window, the skin check, a fused pair's kick outside the exact cut form, a probe, a pass whose pixel shader or
destination read has no no-planes build, or one whose pipeline was not made; each is counted by
why.

**Positions.** Where every triangle of a command is exact (clip mode none, or a region-test
command proved inside the window) the native draw outputs each corner's GS position itself
(`vu_native_common.hlsli` `vu_native_position`, the native draw's `vu_rec.w` bit 2), as the
reference does in every state: a saturated Z near the eye and a Z past 0 included, so the
Original preset at 4:3 and 1x draws those corners exactly too (`rd_native_ab`'s 4:3 fixture).
Elsewhere (code 36 not proved uncut, a grid drawn unproved) it takes the corner-cut position below,
but for a kicked triangle in the exact cut form, which takes its GS position as the reference's.

**Depth.** A corner with a GS position takes the reference's bits. One without takes the
homogeneous form the reference gives the same corner of a clipped triangle, and the GPU
interpolates both and makes the clip planes' new corners, as it does for the reference's clipped
triangles: the depth of every pixel the reference draws is the reference's, so the native draw
orders against every other draw of the frame (the effects, the sprites, the shadow volumes, the
fog's depth read, a coplanar pass of another program) as the reference does. The one exception: a
corner inside the region window without a GS position (its Z saturated within about 8 units of the
eye, or past GS Z 0) of a triangle the reference draws exactly takes the homogeneous form here.

**What it gives up besides.** The attribute planes made the colour and STQ inside a triangle the
same numbers at every frame width; the GPU's interpolation gives them to a few ulp, so a colour
level or a texel's filter weight can round the other way, and an alpha test whose alpha sits on
its reference can flip.

**The counts.** The replay tool's `--stats` line (`native draw: on: ...` or `native draw:
counted: ...`): the draws, triangles, index values and vertex invocations at most, the varying
bytes a vertex, the code 36 commands drawn once, the exact cut form's commands, cut and kick draws,
triangles and vertex invocations and the commands proved uncut (`X code 36 commands in the exact cut
form (C cut draws and K kick draws, T triangles, I vertex invocations, each corner reading its two
neighbours' clip flags), U proved uncut (every vertex inside the clip window: drawn once at its GS
positions)`), the pre-pass's entries, vertices, record bytes
and dispatches a replay and the commands and vertices left out of it, the uniform bytes a picture and the stream and
index bytes (none), the shared lists made for it, the vertex shader's SPIR-V words against
`vu_main_vs`'s, `vu_merge_main_vs`'s and `vu_prelit_vs`'s, the draws kept by why, the render
thread's time in its decisions a replay and a draw, and apart from it the time in its pipeline
lookups (a first use makes the pipeline).

## Shared vertices of the skinned and later-marked meshes

`port/render/rd_native_share.h`, `rd_native_share.c`; the lists in `rd_vu_share.c`. The native
draw's vertex shader runs once an index value the GPU does not reuse. The plain batches of the
prelit and lit meshes take the shared list (one value a vertex), but two forms named every corner
by its own value: a skinned mesh (it had no shared list) and a batch with a later mark (the marks
form reads the marks of the triangle its value names). A skinned vertex is the dearest the native
draw shades (two bones, their normals, the lights).

- **The lists.** Made once by the CPU at a mesh's first upload, beside the mesh's own list in the
  device arena, as the prelit meshes' shared list; never written by the GPU or again a picture.
  A skinned mesh's: each corner's value its vertex's canonical one, no filler (the cluster
  program reads no mark). A batch with a later mark: a plain triangle's corner (no hide, no later
  mark) takes a value of a plain triangle that has the same vertex, a later triangle keeps its
  own three values, a hidden one its own corner 0's three times.
- **Where they are drawn.** A skinned command's native draw (`rd_replay_vu.c` vuNativeVerdict),
  and a code 32, 34 or 36 command with a later batch drawn through its own VuCB (not code 36's
  cut, kick, once or fused draws, whose corners read their triangle's clip verdict): the form's
  bit `RD_NATIVE_FORM_SHARE_NEW`.
- **The same pixels.** The skinned shader's output at a value is its vertex's alone. The marks
  form's is the vertex's and, through the value's triangle, that triangle's marks: a value of a
  plain triangle gives the vertex's plain output whichever plain triangle it names, a later
  triangle's corners are its own values, a hidden triangle draws nothing either way.
- **The shapes the index compaction lost the Mali-G52's device on are avoided by construction.**
  The compaction's lists were written per picture (by the GPU in one form, by the CPU in the
  other) and had a draw's smallest value off a multiple of 4 and draws of fillers alone. These are
  static. A run of batches' smallest value is 4 k for its first kick k: a triangle's corner 0 value
  is its own kick's, and no value is below its triangle's kick times 4. A skinned list holds no
  filler, and a range of batches hidden whole (`RD_VU_SHARE_EMPTY`) is never drawn from the
  shared list: drawn as nothing where the native draw takes it (no triangle of it is drawn by the
  reference either), else by the marks form on the mesh's own list. `rd_vu_share_native` holds
  both over 2000 random meshes.
- **Contained.** Asked for where the native draw is on and the device table's `NATIVE_SHARE` says
  so (the row `mali`, as `NATIVE_DRAW`), by the build's default (on in a release and a release
  candidate alike), or by the tests' `ICO_RD_NATIVE_DRAW`; off with the tests' `ICO_RD_NATIVE_SHARE=0` and on a start after a lost one
  (the loss ladder: the native draw is off then too). Off, the native draw is as before them:
  every list byte it reads and every draw is the same. The native draw's start-up check draws its
  frame natively once more with them off (its skinned case a strip of four vertices, so a value is
  shared) and holds the two pictures to the same bytes; where they differ, or no draw took them,
  they are off for the run and the native draw stays on.
- **The lines.** At the start: `native draw: shared vertices of the skinned and later-marked
  meshes: on (the tests' ICO_RD_NATIVE_DRAW=1), held to the same bytes as without them by the
  native draw's start-up check` (or `on by the device table's row mali (NATIVE_SHARE)`, `off ...`
  with why), then the check's `...: on (start-up check: the same bytes through them as through
  each corner's own value: D draws through them, I vertex invocations of V index values)` or `...:
  off for the run (start-up check: the picture through them differs from the one through each
  corner's own value: N of M pixels; the native draw is not changed by it)`. The native draw's 10
  s line ends with `| shared vertices of the skinned and later-marked meshes: on: D draws (S
  skinned, L in the marks form), T triangles, I vertex invocations of V index values, F draws of
  hidden batches alone drawn as nothing (H triangles)`: V less I is the reduction on the player's
  own frames.
- **The bench.** A release candidate's bench prices them: the exact candidate `the native draw's
  skinned and later-marked shared vertices off` (`rd_bench.c`), its picture held to the
  baseline's bytes.

## The position-only stream and the grids' shared vertices

`port/render/rd_vtx_pos.h`, `rd_vtx_pos.c`, `rd_vtx_pos_lay.c`. On a tile-based GPU the vertex shader
runs first for its position alone, for every vertex of every draw, to bin the triangles; the rest
runs later for the vertices of the triangles that are seen. The native draw reads a mesh's stream
as the VIF unpacked it, a vertex's qwords together (prelit 48 bytes, lit 64, skinned 80), so that
first part's reads of the position touch the cache lines of every other qword between them. And a
grid's native draw shaded each corner by its own index value, three invocations a triangle, where
its vertex alone decides the output.

- **The position-only stream.** At a mesh's first upload where it is asked for, the CPU writes a
  copy of the mesh's position qwords (and of a skinned vertex's weight qword after each: the
  cluster program's position reads both) after the mesh's index lists in the same arena range: 16
  bytes a prelit or lit vertex, 32 a skinned one, the stream's own words. It is never written by
  the GPU or again a picture: a mesh written again (a morph) takes its lists, and the copy with
  them, into a fresh range (`rd_upload.c`). A native draw of the mesh from that range names it in
  its VuCB (`vu_rec.y` its qwords a vertex, `vu_rec.z` its first qword in the bound storage range:
  words nothing else reads in a native draw), and `vu_native_prelit_vs`, `vu_native_lit_vs`, their
  marks forms and `vu_native_skin_vs` read the position, the weights and the exact cut form's
  neighbours' positions there (`vu_common.hlsli` `VU_POS_QW`, `VU_WT_QW` under
  `ICO_VU_NATIVE_POS`), every other qword from the stream. `vu_rec.y` 0 reads the stream's own
  qwords: a mesh drawn from the ring, a range being written again, a copy past the bound storage
  range (counted by why). The reference's modules are not changed (the macros' default is the
  stream's own place), and no list, descriptor, pipeline or key is added.
- **The grids' shared vertices.** A grid the native draw takes is drawn through a second list the
  CPU writes into the ring for the draw, as it writes the grid's own: every value is its vertex's
  canonical one (vertex k: (k + 2) x 4, corner 0 of the triangle it would kick), so a strip of n
  vertices shades n of its 3 (n - 2) values where the GPU reuses them. The draw merge rewrites it
  from the grid's shape (`rd_replay_vu.c` `vuRunWrite`, `RD_VU_GRID_SHARED`). Every value is a
  multiple of 4, the smallest 8 as the own list's, and none is a filler: neither shape the index
  compaction lost the Mali-G52's device on.
- **The same pixels.** The copy holds the stream's words, so the shader computes the same floats.
  `vu_native_grid_vs`'s output at a value is its vertex's alone (no mark, no triangle, no flat
  output), so one invocation a vertex writes what each corner's own did; the triangles and their
  order are the list's.
- **What cannot share a vertex, and why.** The exact cut form's two draws, code 36 drawn once
  within the gate and the one fused draw: each corner reads its two neighbours' clip flags and
  gives its triangle the reference's verdict, which decides whether the triangle is drawn and
  whether the corner takes its GS position or the corner-cut position, so a vertex of a cut
  triangle and of a kicked one needs two outputs. A mesh's marks form without a shared list (a
  sheet of the content table: `rd_vu_share.c` refuses a tiled mesh's list): each value reads its
  triangle's marks. None of the fixtures here has a command with a chain plane, so a mesh only
  ever drawn with one (no shared list made for it, `rd__vu_share_candidate`) is left as it is.
- **Contained.** Asked for where the native draw is on and the device table's `NATIVE_VTXPOS` says
  so (no row sets it), by the build's default (on in a release and a release candidate alike,
  the owner's ruling), or by the tests' `ICO_RD_NATIVE_DRAW`; off with the tests' `ICO_RD_VTX_POS=0` and on a
  start after a lost one (the loss ladder: the native draw is off then too). The native draw's
  start-up check draws its frames with them off but once: the main frame natively again with them
  on, held to the native replay's bytes; where they differ, or a part of them drew nothing, they
  are off for the run and the native draw stays on (`ICO_RD_NATIVE_SELFTEST_SABOTAGE=vtxpos`
  takes that way: the copies written one vertex on, the grids' values a neighbour's).
- **The lines.** At the start: `native draw: the position-only stream and the grids' shared
  vertices: on (the tests' ICO_RD_NATIVE_DRAW=1), held to the same bytes as without them by the
  native draw's start-up check` (or `on: the build's default, on in a release`, `off ...` with
  why), then
  the check's `...: on (start-up check: the same bytes through them as through the whole vertex
  and each corner's own value: D draws through the position stream, G grid draws through shared
  values)` or `...: off for the run (start-up check: ...; the native draw is not changed by it)`.
  The native draw's 10 s line and `--stats` line end with `| the position-only stream and the
  grids' shared vertices: on: D draws through the position stream (I vertex invocations), W read
  the whole vertex (O off, N without a stream, R past the bound range; J vertex invocations): the
  position stage's reads P bytes a picture, Q through the whole vertex; G grid draws through
  shared values, K vertex invocations of V index values; M meshes with a position stream (B bytes
  once)`. P and Q are the invocations times the bytes a vertex the position stage reads (an upper
  bound, not a measurement: a GPU that reuses a vertex reads it once), so Q less P is the read the
  stream saves on the player's own frames, and V less K the grids' invocations saved.
- **The bench.** A release candidate's bench prices them: the exact candidate `the native draw's
  position-only stream and grids' shared vertices off` (`rd_bench.c`), its picture held to the
  baseline's bytes.

## The alpha-test split over several batches

The split (`rd_pipeline.c`, the alpha test of `rd__plan_screen_draw`, cut to the draw's As range by
`rd_alpha_plan.c`): pass A the fragments that pass ATST against AREF, with the state's Z write;
pass B the failing ones, AFAIL FB_ONLY (colour, no Z write) or RGB_ONLY (RGB, no Z). With Z write
off the alpha merge makes it one draw, so a split has Z write on. The reference draws code 36 a
batch at a time, A then B. Every native form that draws several batches in one draw (code 36
proved uncut, a run of uncut batches, the one fused draw) draws A over all of them, then B over all.

- **Where they differ.** B writes no Z, so every A meets the same Z in both orders: the passing
  fragments that survive and the final Z (Zf) are the same. A pixel whose reference last writer
  is a failing fragment, or nothing, is the same in both. They differ exactly where the
  reference's last writer is a passing fragment of batch j and a failing fragment of an earlier
  batch i of the same draw lies at Zf or nearer (GEQUAL: at or above it; GREATER: above): the
  joined order shows that failing fragment, the reference the passing one.
- **Its size.** Without blending (the kick's plan) the failing fragment is written whole, so the
  difference is the whole difference between the two texels' colours: there is no bound in the
  failing fragment's alpha. Blended by a lerp, the failing fragment's As (at most AREF) scales it:
  floor((Cb - Ca) As / 128), to a level.
- **Exact by proof**, counted as such: a draw of one batch, and a draw whose As range has no
  failing value (pass B draws nothing: `rd_native.c` `rd__native_split_b_empty`). No Z test state
  makes it impossible: GEQUAL and GREATER both let an earlier failing fragment in front win.
- **The default** is the joined order, under the owner's "looks the same" ruling: the joined order held
  the gate on every fixture in both blend modes; the exact order's shown pictures differed from the
  reference by at most 37 pixels at 1 level, as the joined order's, and cost the reference's own
  draw count (fx-mali-slow541 2630 GPU draws against 302). The tests' `ICO_RD_NATIVE_SPLIT_EXACT=1` draws such a command a batch at a
  time (`rd_native_ab`'s splitexact runs keep it tested). The line counts the split commands:
  `split plans (commands): joined exact by proof E, joined within the gate J, a batch at a time P`.
  `rd_native_proof` case s states the two orders on one pixel, inside the gate and past it. The
  start-up check draws two split frames of its own: a code 36 mesh of two batches, under ATE
  GREATER AREF 0x40 AFAIL RGB_ONLY with Z write, batch 0's failing triangle (As 0x20) in front of
  batch 1's passing one. With equal colours both orders agree and the frame must hold the gate;
  with batch 0 in another colour the joined order must differ beyond the gate's levels (and under
  `ICO_RD_NATIVE_SPLIT_EXACT=1` hold it).

What the owner sees by design: where two pieces of the same cut-out surface (leaves, railings)
overlap, a see-through pixel of the piece drawn first can show in front of a solid pixel of a
piece drawn after it, where the console shows the solid one. It needs the see-through pixel to lie
in front, so it shows only at such overlaps, and no fixture showed one.

## The one plan's order

Code 36 under one plan already (the state's ABE on, or the cut planned opaque) is one native draw in
strip order. The reference draws a batch's cut triangles, then its kicked ones.

- **Where they differ.** A cut triangle C and a kicked triangle K of the same batch, K before C in
  the strip, cover one pixel, and the blend depends on order (an earlier batch's kicks come before
  a later batch's cuts in both orders). Order-free, and so exact: the clamped sums and differences
  with Z write off (`rd_native.c` `rd__native_one_plan_free`).
- **Its size, for the lerp.** With Z write off the reference gives K over (C over D) and the one draw
  C over (K over D): they differ by Ak Ac (K - C) / 128^2. With Z write on and C nearer, the
  reference shows C over D (K then fails the Z test) and the one draw C over (K over D): by
  (128 - Ac) Ak / 128^2 of (K - D). Z write on never makes it exact, since two triangles at one
  depth both pass under GEQUAL in either order.
- **Exact by proof:** a command none of whose batches has a cut triangle this picture (every batch
  proved uncut).
- **The default** is the one draw, under the owner's "looks the same" ruling: drawn twice, 6 such
  commands on fx-mali-slow541 (242 batches) cost 1158 GPU draws more, and the joined draw held
  the gate on every fixture and mode. The tests' `ICO_RD_NATIVE_TWICE=1` draws them by the
  two-draw form. The line: `one plan's order (commands): joined exact by proof E, joined within
  the gate J`. The start-up check carries the case: the order case's pair under its lerp with ABE
  on (the blend order frame), which must differ beyond the gate's levels by at most its bound,
  never under the GS arithmetic's 48 and widened to the blend's rounding the check measures (see
  "The blend's rounding" below: 49 where the device's blend rounds to nearest, 50 within a level),
  and hold the gate under
  `ICO_RD_NATIVE_TWICE=1`; `rd_native_proof` checks the GS arithmetic inside the gate and past it,
  `rd_native_round` the bound in every rounding.

What the owner sees by design: where a see-through surface crosses the edge of the console's drawing
window and overlaps itself, an edge piece can blend over a neighbouring piece of the same surface
in another order than the console's, a small change of shade at that overlap. It is at most the
two pieces' transparencies times their colour difference, and appears only at such overlaps.

## The blend's rounding

The fixed-function blend draws the lerp as Cs F + Cd (1 - F) in float and most devices round the
result to nearest, where the GS floors ([DIVERGENCES.md](DIVERGENCES.md) VD-7: a level above the GS
on about half the channels of a lerp, on the reference path as on the native draw). The start-up
check's two order cases compare two replays drawn by that blend, so their bounds hold only in the
device's own arithmetic. In the GS's, the blend order case's worst is 48. Rounding to nearest on
both replays gives 48 too as long as each exact half rounds the same way in both; but the float's
last bit decides an exact half, and the gate already accepts a colour a level apart between the
two replays (an interpolated value on a rounding edge), which moves the cut's C / 4 onto or off a
half. Then the one draw's lerp and the reference's round apart and the case reaches 49: an Intel
HD 2500 on Mesa's Ivy Bridge Vulkan driver logged "the blend order case: 116 pixels beyond the
gate's levels, the largest by 49 of its bound 48", and the native draw was off for its run.

`port/render/rd_native_round.c` holds the arithmetic. The check draws 12 cells before its frame,
each a destination colour Cd drawn opaque and a lerp of Cs at As over it (the forest tint's eight
cells of the blend self-test at As 4, three at the order cases' As 0x20 and one at 0x60 with Cs
below Cd; exact halves, values under and over a half, both signs), once through the reference and
once through the native draw, and reads back every texel of each cell's interior (2 GS pixels in
from its edges, at whatever scale the target has). Each replay's 36 samples are judged against the
exact v = (Cs - Cd) As / 128 + Cd:

| kind | every sample | the blend order case's bound | the order case's |
| --- | --- | --- | --- |
| down | floor(v), the GS's | 48 | 192 |
| to nearest | within half a level of v, an exact half either way | 49 | 193 |
| within a level | floor(v) or the level above (a blender of 8-bit products) | 50 | 193 |
| otherwise | one further | the GS arithmetic's 48 | 192 |
| not measured | (the read failed, or a cell's texels not one colour) | the GS arithmetic's 48 | 192 |

The bounds are the worst over every value each lerp may take: its replay's kind or the GS's floor
(a replay can blend one draw in a shader and another in the fixed-function blend, so the fused
draw's kick and cut need not round alike), with the native draw's kick and cut colours anywhere
within the gate's 2 levels of the reference's (an interpolated colour or texture coordinate a level
apart, through the texture function's modulate), over every texel channel of the kick and of the
cut triangle apart (the two sample other texels). The table's numbers are for a native draw of
that kind; a reference within a level against a native draw to nearest gives 49 too, and every
pair gives at least 48 and 192.

The measure only widens what passes. Each case is held to the larger of the GS arithmetic's bound
(48 and 192, the check's bounds before the measure) and the measured rounding's. A device whose
rounding cannot be measured, or classifies as otherwise, or has a sample more than a level off, is
judged exactly as under the GS arithmetic's bounds, the class logged; it is not refused for the
class. A native draw rounding down against a reference rounding to nearest gives 47 and 191 alone,
and is held to 48 and 192.

How far 50 is from a real fault. The blend order case's residual is the kick blended under the cut
(3/16 of the kick, about 48 levels at a white kick). A real blend-order fault measures far more,
the least it can show in every pair of kinds with the inputs the gate's levels apart: the kick
blended over the cut instead of under it, 54; the kick drawn unblended, 189; the cut drawn
unblended, 178; the kick at twice its alpha, 94. A kick not drawn at all differs by nothing, which
the check refuses on its own ("did not differ"). `rd_native_round` holds each of these past the
largest bound held, 50.

The same at every size. A cell's corners carry one colour and one alpha, and the VU pixel shader
rounds the interpolated colour to whole levels (`vu_common.hlsli` `vu_col_int`), so every texel of
a cell blends the same inputs to the same result whatever the internal resolution, preset or
aspect. The read takes every texel whose centre lies in the cell's interior and requires them all
alike; a cell that is not (which a constant colour cannot give) leaves the rounding not measured,
so the class never depends on where a texel lands. `rd_native_round` reads synthetic targets at
nine sizes (1x to 4x, scales that are not whole, 4:3 to 32:9, the smallest target the check runs
on) and gets the same samples and class at each.

The size of it. Against a device that rounds down, a device that rounds to nearest draws each
blend of the reference path and of the native draw at most a level higher (the steps of several
blends on one pixel add up, as VD-7 measures), the same rounding VD-7 accepts for every blend;
between its own two replays the gate (2 levels, no wide pixel on SCENE) is unchanged. The blend
order case's residual, the one plan's order the owner accepted as looking the same (above), can
reach two levels more than in the GS's arithmetic: 50 of the 0..255 range where 48 was, at the same
pixels, from the rounding steps and the gate's accepted input difference.

In play nothing changes: code 36's cut rule (`rd__native_lerp_worst`'s closed form, 2 |As - 128|)
is a bound in every kind (`rd_native_round` checks every As), and the live check and the bench
hold the pictures to the gate's levels, not to these bounds.

The lines, the measure's before the check's own verdict and the bounds' after it:

    rd: native draw: the blend rounds to nearest in both replays (each: 36 samples, 19 a level above the GS's floor, the exact halves 2 down and 3 up): the blend order case's bound 49, the order case's 193
    rd: native draw: the blend rounds down in the reference's replay (...) and to nearest in the native draw's (...): the blend order case's bound 49, the order case's 193
    rd: native draw: the blend rounds otherwise in both replays (each: cell 0 R: 20 where the lerp gives 21 64/128, more than a level from it): no bound in that arithmetic, the GS arithmetic's held: the blend order case's bound 48, the order case's 192
    rd: native draw: the blend's rounding not measured: <why>: the GS arithmetic's bounds held: the blend order case's 48, the order case's 192
    rd: native draw: the blend's rounding: the reference's replay to nearest, the native draw's to nearest; the bounds held: the blend order case 49 (the GS arithmetic's 48), the order case 193 (192); under the GS arithmetic's bounds alone the check would have passed

The last says, for every start, each replay's class (or "not measured"), the bounds held next to
the GS arithmetic's, and whether the check passes under the GS arithmetic's bounds alone: a start
that says "would have passed" there could not be refused by the measure. `tools/report_read.py`
section 13 prints the measure's line and the bounds' line. The tests' `ICO_RD_NATIVE_ROUND_FAKE`
replaces the cells read back with a kind's values, or treats the read as failed
([TESTING.md](TESTING.md)); `rd_native_round_selftest` runs lavapipe's own blend with and without
dual-source blending, a fake rounding down, the kinds swapped, a blend of neither kind and a
rounding not measured, each passing as under the GS arithmetic's bounds.

## The native draw's start-up check

`port/render/rd_native_selftest.c`, run by `rd_vuprepass_selftest` after the other attempts'
checks (or alone where the pre-pass is off): a frame of prelit meshes on SCENE at its real size
and scale (codes 34, 32 inside the region window and 36 across its clip window; a code 36 cut
case, an opaque sliver of texel alpha 0x20 across the clip window beside a triangle inside it,
which the reference blends by As and writes, so it must be drawn in the exact cut form or the one
fused draw; an order case, a black kicked triangle before a cut one in front of it, within the
gate by either form, and the same pair with the kick bright in a frame of its own, whose pixels
must differ beyond the gate's levels where the one fused draw took it and hold the gate where the
two-draw form did; opaque, blended,
added, textured and Gouraud; a later case, a quad split along one diagonal in one colour and then
along the other in a far colour, so its mesh marks the second pair later and the native draw takes
it in the marks form; a general matrix (a rotation and every lane scaled by 1.37, so no product or
division is exact); two mixed cases, the same surface by both paths in one picture (a mesh whose
stream reaches past the region window keeps the reference at code 32, the same positions drawn
natively at code 34 over it at GEQUAL without Z write in a far colour, and the other way about), so
a one-bit depth difference between the two paths' modules shows in the colours; then a depth probe over every case) replayed through the reference
(every native draw held) and through the native draw (drawn though a self-test runs; every other
attempt held as in play's self-tests), SCENE read back after each and held to the gate below
(`rd_native_gate`, the header's numbers); the native replay must draw a native draw a case and the
reference replay none, SCENE holds the shown targets' rule (no wide pixel), and no pixel may show
the later pair on top in one replay and the earlier
in the other (R or G more than 100 levels apart: O, the pixels where the later triangles' order
against their coplanar base differs). Before its frame it measures the blend's rounding (above),
which gives the two order cases' bounds B and R, never under the GS arithmetic's 192 and 48. Its line says the numbers either way:

    rd: native draw: on (start-up check: N draws native, K in the marks form, L lit, S skinned, G grid, X in the exact cut form, U fused, the order case P pixels beyond the gate's levels, the largest by D of its bound B, the split case S beyond, the blend order case E beyond, the largest by Q of its bound R, the gate held: P of M pixels differ, the largest by D levels, W wide, no 2 x 2 block, O where the later triangles' order differs) on SCENE WxH at TWxTH texels in T ms
    rd: native draw: off for the run (start-up check: <why>: P of M pixels differ, ...) ...

A run that turned the path on other than by the tests' `ICO_RD_NATIVE_DRAW=1` holds every native
draw until the check passes, and a failed or skipped check turns only the native path off for the
run. While the path draws, its line (`native draw: on: ...`, the run's so far) is logged every 10
s. Its pipelines are in the start-up set where it is on (`rd_mesh.c` `enumerateVuDraws`), so its
first draws find them made: derived from the reference's VU keys the set holds (the same states,
the native vertex shader swapped in, the no-planes pixel shader), not from the state matrix, the
skinned, grid and marks forms without the Z ALWAYS and DATE states; the count is logged once
(`native draw: K keys in the start-up set from its R reference VU keys (by shader ...), the set N
keys of M at most`).

Without the tests' word the path is asked for by the device table's choice `NATIVE_DRAW`
([DEVICE_TABLE.md](DEVICE_TABLE.md)), which the row `mali` sets (Arm's Mali GPUs under Vulkan,
the real GPU's: the tests' vendor fake does not reach it), and its start line says so (`native
draw: on, held until its start-up check passes (on by the device table's row mali
(NATIVE_DRAW)): ...`). Every other device has it on by the build's default, in a release and a
release candidate alike (the owner's ruling), where neither the tests' word nor a row decides
(`native draw: on: the build's default, on in a release (no test word, no device-table row on
this GPU), held until its start-up check passes`), the same check, holds and loss rung in force.
`tools/check_rc_text.py` asks every program it checks for that line. A start after a lost one (the loss ladder's `ICO_LOSS_ROW`) draws
without it, nothing written to the settings. The attempt ledger's row `the native draw of the
prelit meshes` says which of these holds, and counts the draws drawn natively and those kept on
the reference path.

**On every backend.** The path asks nothing of a backend that the reference VU path does not: its
vertex shaders read the mesh's stream from the storage buffer at t0 of the VU group (the same
binding the reference's shaders read; the position-only copy in the same arena) by the vertex id
through the mesh's index list, write the reference's GS position or the homogeneous form the GPU
clips against 0 <= z <= w, and feed the pixel shaders' no-planes builds; no vertex buffer of its
own and no depth bias. So it runs on Vulkan (Android, Linux, Windows, and macOS through
MoltenVK), Direct3D 12, Direct3D 11 (its merge builds compiled at their first pipeline, as the
reference's) and OpenGL (storage buffers in the vertex stage and the zero-to-one clip depth are
the backend's own requirements on every driver it accepts). Where a backend cannot make one of
its pipelines the draw keeps the reference (`RD_NATIVE_NO_PIPE`), where a pass reads the
destination by a storage image (the opt-in exact blend) the pass keeps it (`RD_NATIVE_NO_PASS`),
and where a merge build fails to compile the VU merge falls back for both paths. Its start-up
check runs on every backend before play and requires every case drawn natively and the picture
within the gate, so a backend that cannot hold the gate has the path off for the run, its reason
in the start line and the attempt ledger. The host tests run it on Vulkan (lavapipe, under the
Arm and tile classes' fakes); none runs it on Direct3D or OpenGL.

## The live check against the reference

A release candidate's live picture check ([ANDROID_DIAGNOSTICS.md](ANDROID_DIAGNOSTICS.md#the-live-picture-check);
`port/render/rd_bench_live.c`) holds the native draw to its gate on the player's own pictures of
play, a tick's own or one between ticks (its blended frame kept with it). The pictures held cover
the run: every stage seen since the last check holds one where the places allow, the newest stages
first, and within a stage those with mesh ranges written again while the picture before may have
been unfinished, and a cutscene's, are kept over others; the check's end line names the stages
checked and any seen with none, and why:

- **The reference redraw.** At the next title or pause, inside the bench's held screen, the
  picture's frame is drawn quietly with the native draw held for every command
  (`rd__native_hold_only`: refused `held` at the command's verdict, `rd_replay_vu.c`
  vuNativeVerdict, before the pre-pass's exclusion, so the commands keep their record and no
  refusal is late).
- **The numbers.** The live picture, and the native quiet redraw, against the reference redraw by
  `rd_native_gate` (the gate below: the levels, no 2 x 2 block beyond them, the shares) with the
  box of the differing pixels: `bench: live N | the native draw against the reference path (...),
  the gate's numbers: the live picture (frame F, stage S, between ticks at alpha A) D of P pixels
  differ, the largest by L levels, W beyond 2, box x0,y0-x1,y1: inside the gate; the native draw's
  quiet redraw ...`. Every redraw of the picture starts from the held targets' bytes its picture
  read, written back at the replay's head (`rd_live_held.h`; [ANDROID_DIAGNOSTICS.md](ANDROID_DIAGNOSTICS.md#the-live-picture-check)).
  Where they could not be kept or written back, a frame that starts from a held target holds the
  native quiet redraw alone (`the live picture ... not held to it (it starts from a held target
  its dump does not carry)`): both redraws read the same stale bytes. A picture that depends on
  the picture before through a target not kept is not held to it at all (`the native draw
  against the reference path: not compared (its picture depends on the picture before: ...)`):
  each quiet redraw starts from what the one before it left, so the two redraws do not start
  alike.
- **The bisect.** Where the native quiet redraw is outside the gate too, the frame is drawn with
  only the first half of the remaining commands the path asks for native (`rd__native_frame_cmds`,
  in the lists' order): outside the gate, the command is in that half, else in the other; at most
  12 redraws, then the one left drawn alone native to confirm it: `bench: live N | the native
  draw's command: list L command C, MESH (KIND), code K (clip mode M), batches B from F; drawn
  natively through VS (KIND, FORM), T triangles in D draws; alone native against the reference:
  ...`. Where its quiet redraw holds the gate the bisect is not run: the difference needs the live
  timing.
- **The next picture's rewrites.** Both lines end with what the next picture wrote into the mesh
  arena again while this one may have been unfinished (read at the picture's own read, when the
  next picture's uploads are made and the one after it has not begun): `the meshes the next
  picture wrote into the arena again while it may have been unfinished: N (I of them in place over
  the range it drew from, K KB): NAME, ...`, and on the command's line `its mesh written into the
  arena again by the next picture: no` (or `yes, into a fresh range`, or `yes, in place ...`, which
  only the tests' word below makes). See [The arena's rewrites](#the-arenas-rewrites).
- **The file.** A picture outside the gate is saved in a `bench-pictures-*.zip` with the frame's
  dump (`frame.rddump`, which `rd_fixture_tool` makes a fixture of), the reference as
  `baseline.png` and the live picture as `variant.png`, at most 2 a run.
- **The bench's A/B.** The bench's candidates hold `the native draw off (the reference path; held
  to the native gate)` where the path draws (every command held), or `the native draw on` where it
  was asked for at the start (its modules made) and is off (its check failed): timed as every
  candidate, and its picture held to the gate against the baseline's after the picture check:
  `bench: frame F | the native draw off (...) | its picture against the baseline's by the native
  draw's gate: ...: inside the gate`.
- **The tests' fault.** `ICO_RD_NATIVE_FAULT=N` (tests alone): a native draw of N triangles or
  more draws nothing (`rd_replay_vu.c` vuDraw), so the check's detection, bisect and file run on the
  host (`rd_native_live_ab`). The same fault in some frames alone (`rd__native_fault_frames`,
  set by `rd_replay_tool`'s flicker sequence, `ICO_RD_LIVE_FLICK=fault`): three pictures of a
  sequence drawn wrong, so the flicker watch's event, its kept picture and its verdict run on
  the host (`rd_flick_ab`).
- **The flicker watch's pictures.** A fault that lasts a few pictures is rarely among the
  pictures the spacing keeps, so every presented picture of play is read into tile means on
  the GPU (16 taps a tile) and a still tile that jumps and comes back to where it was within 8
  pictures while its surroundings stay put is an event, logged at once; its jump arms the live check's picture, kept at the
  highest rank ([ANDROID_DIAGNOSTICS_FLICKER.md](ANDROID_DIAGNOSTICS_FLICKER.md#the-flicker-watch)). At the
  check its verdict line joins the two answers: `bench: live N | flicker event: event E: ...;
  its picture against its quiet redraw: the same bytes (the frame draws it so); the native draw
  against the reference path: OUTSIDE the gate in its quiet redraw too: the command: list L
  command C, ...` (the frame draws the fault: the command found), or `differs: ... (play's
  timing drew it)` with `OUTSIDE the gate in the live picture alone (its quiet redraw holds it:
  the difference needs play's timing)` (a fault that needs the pictures in flight, as the
  in-place rewrite of [The arena's rewrites](#the-arenas-rewrites) would be), or `inside the
  gate` (not the native draw's).

The 10 s line names the first 8 pipelines made in play with the path on by their shaders (`8
pipelines made in play with the path on (2 of the reference's VU entries; vu_main_vs +
vu_ps 4 samples blend 12 zwrite 0, ...)`). The lamps' 4-sample pass (list 7 on WORK2) draws its
meshes at 4 samples: their keys (opaque, Z GEQUAL, Z write off and on, the record's main shader
with `vu_ps`, and with the path on its two prelit forms with `vu_np_ps`) are in the start-up set
(`rd_mesh.c` enumerateVuDraws).

## The arena's rewrites

`port/render/rd_arena_guard.h`. The device arena (`rd_mesh.c`) holds each drawn VU mesh's stream,
mark bytes and lists. A mesh rewritten on the CPU (`rd_update_vu_mesh`, the morphs: it marks the
device copy dirty whether or not a byte changed; the joined and winding marks; a shared list made
after the first upload) is uploaded again at the next replay's start, before its first pass.

A copy over the range the pictures before drew from is ordered by the specification: the copy's
barrier names the vertex stage on its first side (`rhi/vk/vk_cmd.c` vkr_buf_earlier_stages). On the reference path a picture reads a mesh's stream once, in the VU
pre-pass at its start; the native draw reads it in every pass's vertex shaders, up to the
picture's last pass. A driver that ran an earlier picture's vertex work after a copy it took for
independent would draw a few of that picture's triangles from the next picture's vertices.

So no write lands in a range an unfinished picture may read, whatever a driver does with a
barrier:

- **A fresh range.** A rewrite takes a fresh span of the mesh's chunk for the stream and its marks
  (`rd__mesh_gpu_restream`). The lists stay where they are unless they changed (the shared list
  made later, or a new size); then the mesh takes a fresh block for both.
- **Retired, not freed.** A span a mesh lets go (a rewrite's old stream, a block that grew, a
  mesh freed) is retired with the newest replay begun, and freed again only at the first upload
  of a replay two replays later (`rd__mesh_gpu_reclaim`, RHI_FRAMES_IN_FLIGHT). That replay's
  frame slot wait (`rd_replay.c` rd__wait_frame, one a replay) waited for the GPU to finish the
  replay that retired it and every one before: the CPU has seen their end through a fence.
- **No room.** With no room for a fresh span (every chunk full), the mesh is drawn from that
  replay's upload ring, recycled only with its frame slot, and the next replay tries again;
  counted.
- **Cost.** A mesh rewritten every replay holds at most three stream spans at once (its own and
  the two retired in the last two replays). The lists are copied again only when they changed.
  A rewrite is one copy, the lists' copy apart only when they moved.

The native draw's line ends with the figures: `the arena's rewrites: N meshes written again, F into
a fresh range (L with their lists, K KB), 0 in place over a range a picture not yet past its frame
slot's fence drew (0 in place in all); spans retired and not yet free at most P KB; R meshes drawn
from the upload ring for want of a fresh range`. The gap in numbers
([RENDER_PERF.md](RENDER_PERF.md#the-gap-in-numbers)) ends with the same in-place count against the
pictures it saw unfinished: `mesh ranges written again in place while an earlier picture that may
read them through the vertex stage was unfinished 0 of 0 pictures (0 of 0 KB)`. Its `mesh ranges
again` part still counts the rewrites: they are into the same buffer, at other ranges.

The tests' word `ICO_RD_ARENA_IN_PLACE=1` writes a rewrite in place again, the old way.
`rd_arena_guard` and `rd_arena_guard_inplace` (`port/render/test/rd_arena_guard_test.c`) draw
three quads with the native draw on and the pictures between ticks through the renderer's own
thread:

- **The trace.** Every range a replay draws from and every copy into the arena are recorded. No
  copy may meet a range drawn by a replay its frame slot wait does not prove finished. In place, at
  least one does.
- **The fault model.** The picture before's draws are run after the next picture's copies
  (`rd__arena_late_read`: each mesh rewritten in the replay drawn from the spans it had before).
  With a fresh range that picture is the reference's byte for byte. In place it is outside the
  gate, showing the moved shape.

The host runs work in submission order, so this models a reordering and cannot show one. Whether
the phone's driver reorders this way is still unproved.

## The native draw's gate

The pictures of a frame drawn with the native draw against the reference's, target by target
(`port/render/rd_native.h` `RD_NATIVE_GATE_*`; `tools/png_dirs_diff.py --gate`; the test
`rd_native_ab` reads the numbers from the header). A pixel's difference is its largest channel
difference (R, G, B, A); a pixel beyond the level bound is wide.

| bound | value | why |
| --- | --- | --- |
| levels a pixel may differ by | 2 | measured 1 with the exact corners on the five Mali-G52 frames; a level of margin for the texture function's modulate and the blend |
| wide pixels | at most 10 a million of the picture, or 4 | measured none with the exact corners, one in a small shadow target with every corner's own position; single pixels where an alpha test flips on its edge |
| wide block | none 2 x 2 | a wide run is at most one pixel across either way: no missing, added or moved piece, no seam wider than a pixel |
| pixels differing at all | at most 5000 a million | about twice the largest share a device's own start-up check has measured, every pixel of it within the levels and none wide: the Mali-G31 on driver g29p1 624 of 229,376 pixels (2,720 a million; issue 253), the Mali-G52 MC2 66 of 262,144 (252 a million; issue 179); the host's fixtures at most 2 pixels of an image (9 a million). At a share of 500 a million, about 50 times the host's, the G31's check failed on the share alone (`port/render/rd_native.h` has the versions) |
| wide pixels in a shown target (DISPLAY, the presented picture, and SCENE, its source) | none | measured with every prelit kind native on fx-mali-17008: DISPLAY 11 of 233,472 pixels and SCENE 10 of 466,944 differ, by 1 level at most |

The wide allowance is the work targets' (the shadow counts, the aura, the work buffers): their
differences reach the screen only through the shown targets, which hold no wide pixel. On
fx-mali-17008 one texel of the shadow count in each of SHADOW0, SHADOW1 and SHADOW2 differs (by
41, 13 and 1 levels, from one draw in the marks form), and DISPLAY shows it as at most a level.
Each image's line of `png_dirs_diff.py --gate` names its class, and its last line gives each
class's numbers apart.

Above the numbers: no visible seam, no missing piece and no depth fighting. A difference the gate
passes and the eye could still see is a reason to tighten it.
