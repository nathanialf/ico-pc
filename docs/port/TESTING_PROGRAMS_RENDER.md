# Test programs: port/render/test

The renderer's test programs, one entry each: what it checks and its ctest names. This is the
`port/render/test` section of [TESTING_PROGRAMS.md](TESTING_PROGRAMS.md) in a file of its own (the
repo keeps every file under 256 KiB); the entries read as that page's do
([Reading the entries](TESTING_PROGRAMS.md#reading-the-entries)). The framework, labels, shards and
the render gates are [TESTING.md](TESTING.md)'s. Continued in
[TESTING_PROGRAMS_RENDER_2.md](TESTING_PROGRAMS_RENDER_2.md) and
[TESTING_PROGRAMS_RENDER_3.md](TESTING_PROGRAMS_RENDER_3.md).


The tests whose pictures or counts are golden or are about something other than the region rule
(`rd_interp_test.c`, `rd_pixel_test.c`, `rd_filter_test.c`, `rd_state_test.c`, `rd_mesh_test.c`,
`rd_display_change_test.c`, and `rd_native_test.c` but for `checkStripCamera`) set
`ICO_RD_REGION_RULE=ps2` first: they hold the PS2's region rule's pictures. The camera rule, the
default, is tested by `vu1`, `rd_native` (`checkStripCamera`), `rd_region_stats`,
`rd_region_camera_ab` and `rd_sideband_cards`' camera half ([VU1_PROGRAMS.md](VU1_PROGRAMS.md#the-camera-rule)).

- `fog_lut_test.c`: the depth fog's game side, the same on every compiler (`fog_lut`;
  `fog_lut_arm64` under qemu).
- `gltf_test.c`: the glTF reader and writer, bit-exact round trips, GLB, a Blender-style file,
  refusals (`gltf`).
- `gsb_cull_test.c`: the game's cull against the blended pictures' cameras and the windows that
  scale with the width (the shadow volumes' edge clip under each disc among them: `GsBase.c`'s box
  is `port/include/ico_shadow_clip.h`'s, 768 by 672 at 4:3 on the North American disc and the two
  2001 previews); with the disc, a stage (`gsb_cull`, `gsb_cull_stage`), and the disc-wide
  sweep (`gsb_cull_sweep.1of8` .. `8of8`, 77 without the disc image). `--stage DISC` is st18a at
  the camera of the reporter's dump i76 and the 768 camera steps about it (every part a picture
  between the ticks shows is registered by this tick; the one-camera control leaves some out).
  `--sweep DISC` generalises it to every stage folder of the disc (`object/sdf/stNN?/model/`, the
  member index as the `rd_mesh` disc walk builds it, numbered in index order, shard q of 8 takes
  the stages numbered q mod 8) at the camera of every line of `tools/sweep_cameras.txt` (stage,
  `camera NAME`, the captured frame's view as 16 numbers and `zoom` and its zoom, read once from
  the dump's header with nine significant digits, so the test reads nothing from outside the
  repository; `builtin:i76` is the i76 camera of st18a; a local list may name a dump instead, a
  .rddump or an F12 zip, whose view and zoom are read and which is skipped when absent) and the 768 steps about each, every 4th pair
  by default (`--sweep-step N`, 1 is the whole sweep), at 16:9 (688 GS pixels wide) and 48:9
  (2048). Per stage and aspect it counts the mechanisms that leave an in-view part or triangle
  undrawn: the box cull (parts a picture between the ticks shows that this tick did not
  register: `box_gap` not drawn, `box_hidden` drawn as the tick before's), the blend span (parts
  registered by three cameras against one, and the one-camera control's losses), and the region
  rule's drops through the CPU oracle (`vu1ref_region_draw` with the corners' real region bits,
  `extended` on as at every aspect wider than 4:3, the strip joins as `rd_mesh.c` joinStrips and
  the card test): triangles dropped for a corner behind the eye (step 6) and cards (step 5), at
  the ticks (`tick_behind`, `tick_card`) and at the pictures between (t = 1/16 .. 15/16 through the
  blended camera, `between_behind` after the ticks' rescue, `between_card`), these four counting
  only the drops that stay dropped; and the drops the region rule's side bands draw beside the 4:3
  picture (`tick_beside`, `between_beside`: the rule's last step,
  `VU1REF_DRAW_BESIDE`, on both swept aspects): a drop faces the eye by `vu1ref_region_facing` of
  the corners' h (float) with the camera matrix's sign (`vu1ref_region_mirror`; the parts sit at the
  identity) and the triangle's winding against the p2o strip records' normals (index at +6, summed,
  against cross(b - a, c - a) in strip order: the EE's table); a part without normals is never
  beside; the ticks' rescue comes first and a tick's "shown" never counts a beside draw. The two
  beside counts are printed in the table and the BASELINE LINES and never held (the baseline's
  beside lines are read and ignored); `--eye` adds the rasteriser's hole pixels. The table prints at the end of each shard with its BASELINE LINES;
  `tools/sweep_baseline.txt` holds them (`STAGE ASPECT MECH COUNT`, `sweep_step N`): a count above
  its line fails, below prints "baseline can be lowered", a stage with no line is held to 0 once
  the file has any. `--out DIR` (the folder exists) writes the report to `DIR/sweep-KofN.txt`,
  `--only STAGE` runs one stage. The winding per stage is `rd_mesh`'s `winding_disc` cases
  (`winding stage NAME` lines), not repeated here. The part's strip joins use the p2o's
  strip records for the VU stream's strips and the models are placed at the identity; both are
  approximations the table's reader should know.
- `modelpack_test.c`: model packs end to end on synthetic models under the build tree
  (`modelpack`); also a line model built by `p2o_MakePacket` on a heap filled with a pattern: its
  records, the end mark in the record after the last line, and nothing written after the block
  ([DIVERGENCES.md](DIVERGENCES.md#game-logic), GL-21).
- `rd_alpha_plan_test.c`: the alpha/blend planner on the CPU ([RENDER.md](PIPELINES.md),
  the alpha plan): every ATST x AREF x As range under AFAIL KEEP and the FB_ONLY split against
  `gs_alpha_pass` over every As of the range, the other AFAIL shapes pixel by pixel, the blend
  identities over every Cs and Cd (`gs_blend_reg_ch`, `gs_dst_channel`), a model of the
  fixed-function path over every blend mode, PABE, FBA, COLCLAMP, FIX and range (the planned
  passes store the pixel the plan before stores), the ranges of screen prims, meshes, grids and
  particles (a mesh's span kept for its replay when its record has no stream serial, across
  replays while its serial holds, read again under a new one), and `rdtex_alpha_range` against
  every texel and two- and three-texel blends (`rd_alpha_plan`).
- `rd_blur_test.c`: `staticBlur.c`'s full-screen effects on rd (`rd_blur`, sharded; the glow
  blur in two passes pinned off in every case, `rd__lamps_glowblur_pin`: the CPU model is the
  game's exact chain, DIVERGENCES.md VD-33); its CPU
  part checks the open border's strips (`checkBorderStrips`: pixels 0, 1 and W - 2, W - 1 alone,
  each with column 2's or W - 3's U, plain and mirrored, the hardware sprite's S the same); the
  `above1x` shard runs the aura's chain at Enhanced 4x against the CPU model with the above-1x
  box (`above1x_ref.c`) for the decimations and the GS's bilinear at the finer grid for the work
  buffers drawn back over the frame, the `effects_scaled` shard the seven post modes (the glow's
  and the depth of field's pastes) at Enhanced 2x the same way, no B-spline in either, and every
  scale-1 comparison checks that no sprite took a kernel (`checkAbove1x`, `checkEffectsScaled`,
  `compareAll`); the `blur_fold` shard runs the seven post modes with the blur pairs folded
  (`RdProfile.blurFold`, `fx_blur2_ps`), every target against the CPU model of the two passes
  exactly, nine folds a chain, every pipeline created enumerated (`checkBlurFold`); the `fx_plan`
  shard runs the seven post modes and 40 motion blur frames with the frame-size sprites' plan
  (`rd_fx_plan.c`), every target against the CPU model exactly, the constant fold and the
  premultiplied paste counted, then with the scene passes readable and the destination by local
  read (`fx_local_ps`) where the device has local read, post mode 7's DATE subtract into SCENE among
  the local reads (`fxLocalDate` 1 or more, none without the local read), its self-test passing
  (`checkFxPlan`); the
  `fix128_skip` shard holds the plan off (it counts the skip's snapshots); the
  `motion_blur_smooth` shard (`rd_blur_smooth_test.inc`) runs Motion blur: Smooth against
  Original: a still picture within 1 at 1, 4 and 10 presents a tick, a moving bar's four presents
  a tick one DISPLAY under Original and four under Smooth with the ghost after the tick within 2,
  and the restart after a tick without the motion blur holding no ghost
  (`checkMotionBlurSmooth`); the `motion_blur_strength` shard (`rd_blur_strength_test.inc`)
  runs Motion blur strength over that bar under Original and Smooth: at 100 % the presents the
  bytes of the zeroed setting's, at 50 % of FIX 32 the bytes of the sprite recorded at FIX 16
  (every sprite counted, the last FIX 32 drawn as 16), Original's ghost after the tick within 1
  of the GS formula's at FIX 16 and 32 and Smooth's within 2 of Original's
  (`checkMotionBlurStrength`; `checkStrengthFix`, with the recording checks, the rounding's
  cases); `motion_blur_smooth_scaled` the accumulator and its target at
  SCENE's size at Enhanced 2x with the full-height scene, freed by `rd_shutdown`
  (`checkMotionBlurSmoothScaled`); the `aura_box` shard (`rd_blur_aura_box_test.inc`) draws the
  `above1x` shard's aura frames (the three feedback modes over hard edges, gradients and, every
  other frame, noise) at Enhanced 2x, at the phone's 2364 x 1080 scene (4.617 x 2.411 here, the
  box's edges off the texel grid by a fraction that moves from column to column) and at 1.5x, each
  from a fresh renderer with the aura's two-pass read forced off and on (`rd__aura_box_force`):
  every frame's FEED128 the same bytes, SCENE's and DISPLAY's hashes the same, reads in two passes
  counted with it on and none in one, none with it off, every pipeline created enumerated
  (`checkAuraBox`; [WORK_BUFFERS.md](WORK_BUFFERS.md#the-auras-feedback-read)); the `glow_edge_wide` shard runs the flare at 512, 848 and 2048
  GS pixels wide: one frame against the CPU model (which draws the replay's strip over the
  columns the blur's first pass leaves, `rd__glow_edge_strip`), ten strips a frame with the pairs
  the blur fold draws as one pass (which draw none) and none at 4:3, WORK1's left columns the bytes of its first drawn one, then a frame with nothing cleared
  in it replayed over magenta and over green work buffers (`rd__set_work_clear`): SCENE the same
  bytes both ways, and without the strip different in the left eighth of a wide frame alone
  (`checkGlowEdgeWide`; [WORK_BUFFERS.md](WORK_BUFFERS.md#the-glows-left-edge)). The
  `shrinks_wide_device` shard's model draws the strip too. The `blur_fold_wide` shard runs the
  flare at 512, 688, 2048 and 2560 GS pixels wide with the blur fold on: 9, 9, 8 and 8 pairs
  folded, every target against the CPU model (the strip in it), the same frame replayed with the
  fold off against the model again (the folded and unfolded chains the same bytes at every
  width), then with two pairs a pass forced (`rd__lamps_force(RD_LAMPS_FOLD4)`, its self-test
  run first and required to pass where `fx_blur4_ps` exists) against the model again, the same
  pairs folded, four passes of two where nine pairs fold, three or four where eight do, and
  with the strip off every target still the model's, the fold of two pairs still forced
  (`checkBlurFoldWide`;
  [WORK_BUFFERS.md](WORK_BUFFERS.md#the-blur-fold-on-a-wide-frame)). The `glow_fold` shard
  (`rd_blur_glow_fold_test.inc`) runs the seven post modes without the shine into WORK2 at
  Original, Enhanced 2x, the phone's 2364 x 1080 with the full height, and the phone's 848-pixel
  frame (NTSC, aspect 2.189) at 2364 x 1080 with Full pixel (WORK2's crop printed), each frame
  drawn without and with the sun's fans drawn into WORK2 before the mask (the test's fan stub, `s_fanWork2`), each with the glow's mask folded into its reduction (`rd__glow_fold_force(1)`) and the same
  frame replayed with it off: every target but WORK2 the same bytes both ways, at Original and 2x
  every target the CPU model's both ways (WORK2 too with the fold off), the fold counted in every
  frame that draws the glow and none kept, (e)'s frame with the shine kept for the lamps' reason,
  every pipeline created enumerated (`checkGlowFold`; [RENDER_POST.md](RENDER_POST.md#the-glows-mask-in-its-reduction));
  the recording part plans the chain without a device (`rd__glow_fold_plan` on post mode 7: the
  fill, the mask and the reduction in order, the fill's colour, the mask's test; with the fans the
  mask alone; the shine frame kept, `checkGlowFoldPlan`). At every setting post mode 7 runs once
  more without and with the fans with the switch not forced: folded exactly where the device
  profile's `glowFold` is on (off on the tile-based classes), the same bytes as the chain drawn.
  `rd_blur_glow_fold_tile` runs the case alone (`--only glow_fold`) under
  `ICO_VK_FAKE_LIMITS=moltenvk` (the Apple row) with `--glow-fold-default off`: the profile's glow
  fold off and the unforced frames drawn, not folded; `rd_blur_glow_fold_tile_on` the same with
  `ICO_RD_GLOW_FOLD=1` and `--glow-fold-default on` (the key folds them); the forced frames as in
  the shard both times. In every shard a replay that folded the mask leaves WORK2 out of
  `compareAll` (the fold does not draw it; WORK0, its reduction, is compared).
  Case glow_light (`rd_blur_glow_light_test.inc`): the glow drawn only where it can add light
  ([RENDER_POST.md](RENDER_POST.md#the-glow-where-it-adds-light)) at 1x, Enhanced 2x and the
  phone's 2364 x 1080 with the full height: each frame drawn with the plan off (at 1x and 2x
  against the CPU model) and replayed with it on (`rd__glow_light_force`), its targets read back
  (the plan's lazy clears drawn first): dark with the marked background (the scene's top band)
  and without it, the sun up with its fans off the picture (`s_fanWork2 = 2`: the fans' stand-in
  beside the frame), the fans on it (whole, the fans' reason), the shine drawn into WORK2 after
  the mask (lamps), post mode 4's grey fill (whole), a DATE sprite into SCENE after the paste
  (whole, SCENE's alpha read), each ending with a sprite that rewrites SCENE's alpha; the plan
  each frame takes checked, RGB of every target the chain's, the alpha too but on WORK1, WORK2,
  WORK3 and SCENE in frames with the marked background, under dark at most one pass begun by the
  chain (WORK1's zero draw, after the plan-off replay) and fewer glow passes than the chain's,
  then the frame replayed with the plan again: no pass begun by the chain (one with the sun's
  shrink) and the same bytes; one glow pass fewer under lamps; the grey fill refused for its own
  reason; at 1x the same plans and rules (the plan applies at every scale; the plan-off run is the
  CPU model's there, so the plan's RGB is the model's). Every other case runs with
  the plan off (`rd__glow_light_force(0)` in `main`): they compare the glow's buffers with the
  model in every channel.
- `rd_fx_frame_test.c`: the frame-size sprites' plan on the CPU against `gs_math.hlsli`: the
  constant fold's channels over every blend mode, FIX, COLCLAMP, PABE and a set of RGBAQ against
  `gs_dst_channel` for every Cd and Ad, the premultiplied term through the fixed-function add and
  reverse subtract against `gs_blend_reg_ch` for every Cs, C and Cd of the four forms, and the keys
  `rd__fx_enumerate` adds (none with the plan off, the constant fold's seven without the frame and
  local modules, one of them the depth attached under Z ALWAYS without Z write), with no draw made
  without a device (`rd_fx_frame`).
- `rd_later_test.c`: which VU modules OpenGL compiles after the start (`rd_later.c`,
  [RHI_GL_COMPILES.md](RHI_GL_COMPILES.md)), `rd_later.c` alone with stubs: the rule over every vertex shader of
  the start-up set and every merge build (the self-test's four kept, 14 after the start with the
  merge on), a start on OpenGL with the pre-pass asked for, with the merge off, with the pre-pass
  off and on Vulkan, and the flag false outside a module (`rd_later`).
- `rd_gl_lean_test.c` (`rd_gl_lean`; `rd_gl_lean.cmake`, CPU): which lean entries made under
  Vulkan OpenGL and OpenGL ES make too (`port/render/rd_gl_lean.c`,
  [RENDER_PERF_4.md](RENDER_PERF_4.md#the-lean-entries-on-opengl-and-opengl-es)): `ICO_RD_GL_LEAN`'s words (`paste`, `volumes`, `composites`, `all`,
  `none`, `off`, `0`, comma-separated, an unknown word ignored); Vulkan every unit, OpenGL and
  OpenGL ES every unit outside a release candidate's build whatever the word, the named units
  alone inside one, none for `none`, `off` or `0`, the default for a word naming none; Direct3D
  none.
- `rd_gl_lean_gl_selftest`, `rd_gl_lean_gles_selftest`, `rd_gl_lean_gles_selftest_sabotage`
  (labels gl; gl and gles; `rd_gl_lean.cmake`, `test/rd_shadow_selftest.cmake` through
  `rd_fog_selftest_test`, whose fog self-test's first run runs the volumes' and the composites'
  own): on OpenGL and on OpenGL ES 3.2 (llvmpipe) with no switch, the `gl lean` line naming all
  three units by the build's default, both self-tests passed and both units on by the build's
  default (the path ran); sabotaged on OpenGL ES (`ICO_RD_VOLUME_FS=sabotage`, and
  `ICO_GL_FAKE_DUAL_LOST=sprite_comp_ps`: the composites' entry with its second blend output
  lost), each refused by its own self-test and logged off.
- `rd_gl_lean_gles_paste_sabotage` (labels gl and gles; the same script and tool): on OpenGL ES
  with the paste's self-test sabotaged (`ICO_RD_PASTE_SPEC=sabotage`), its failure line (the
  texel, the case, `fx_frame_ps draws the paste`) and the `gl lean` line naming the paste.
- `rd_volume_fs_gles`, `rd_comp_spec_gles` (labels gl and gles; `rd_volume_fs_ab.cmake`,
  `rd_comp_spec_ab.cmake` with `-DBACKEND=opengles`): each unit's A/B at the phone's setting on
  OpenGL ES 3.2 (llvmpipe), `fx-shadow-wide` alone (`lists/volume_fs_gles.txt`; `comp_spec.txt`'s
  first): every PNG the same bytes, the same draws, passes and traffic, the self-test passed, the
  fixture's declared volume and composite draws and the ones by the entry (the path ran).
- `rd_paste_spec_gl`, `rd_paste_spec_gles` (labels gl; gl and gles; `rd_paste_spec_ab.cmake`): the
  glow's paste by `fx_paste_ps` on OpenGL (`lists/paste_spec.txt`) and on OpenGL ES 3.2 on
  llvmpipe (`lists/paste_spec_gles.txt`: `fx-lamps-novolume` with the cull off, one fixture), at
  the phone's setting: `ICO_RD_PASTE_SPEC=0` against `=1`, every PNG the same bytes, arm 1 on with
  its self-test passed, the declared `paste_spec_seen` and `paste_spec_taken` shown.
- `rd_gles_plan_test.c` (`rd_gles_plan`; `rd_gles.cmake`, CPU): OpenGL ES's start-up shader set
  (`rd__shader_plan_walk`, [PIPELINES.md](PIPELINES.md#opengl-es)) with the ES profile's limits and
  the plain and native draws asked, with and without dual-source blending: every name asked for in
  the table (an optional one may be absent), made exactly where it has ES text, one without ES text
  optional and without desktop GLSL, each ES text inflating to `#version 320 es`, a second blend
  output only with dual-source blending (and some with it), the set desktop OpenGL's name for name
  with the same count; the control: the interlock twins asked for are named as without ES text
  (77 for a table without the ES column).
- `rd_fades_fold_test.c`: the fades fold ([RENDER_POST.md](RENDER_POST.md#the-fades-fold)) on the CPU,
  without a device: `gs_fold_ch` (`gs_math.hlsli`) with no rounding term against `gs_blend_reg_ch`
  of ALPHA 0x44 and 0x64 for every Cs, Cd and factor 0 to 0x80 (a texel stepped at scale 1 is the
  texel the sprite stored under the exact blend), with the term 64 against the nearest level;
  `gs_fold_applies`'s rows (the count, a bar step on the bars' rows only, no bar); above 1x, a
  bilinear of four taps modelled as two lerps of 8-bit weights (rounded, then truncated): a step
  of factor 0 or 0x80 the same bytes before or after it (the count of channels two levels apart
  for a step between levels printed: the model's worst case; the plan takes one such step a row
  above 1x, and refuses a fade and bars both between levels on the bars' rows there);
  `rd__fades_fold_exact`'s
  table (the attachment read's usage bit under attachment, the storage read's under storage); the
  cases of `rd_gsbase` (the fade (200, 100, 7) at 50, the brightness at 12, the letterbox at 25 over
  rows 0 to 57 and from 455 on, and their chains) recorded through `rd_post`, planned, and every
  texel of rd_gsbase's gradient stepped as `fx_fold4` steps a tap against the sprites drawn in
  turn: byte for byte under the exact blend (the plan's rounding from `rd__fades_fold_exact` of
  the attachment mode), the nearest level under the fixed-function one, the chains of two steps
  between levels drawn there; and `rd__fades_fold_plan` on frames recorded as the game's
  post passes record them: the fade alone (its step, alpha, the nearest level under the
  fixed-function blend, the floor under an exact one, its command's ordinal), the fade and the
  letterbox (the bars one step, SCENE's rows 0 to 57 and from H - 57 on, under an exact blend;
  drawn under the fixed-function blend unless the bars are black; at scale 2 black bars and a
  black fade fold with the rows the replay's corner snap gives, 116 and 2H - 114, a fade between
  levels does not; at full height 1x black bars fold unless `rd__set_a1x_gs_keep` is off), the
  brightness, the fade and the letterbox (three steps in order, under an exact blend; the
  brightness and the fade drawn under the fixed-function one), and the frames it leaves alone: the keep
  sprite or a menu after the fade, text quads drawn into SCENE after it (the deferred text's
  quads leave it), a Z-testing sprite after the letterbox (one before it leaves the letterbox
  folding), the effects depth or a depth read by a later frame (the bars drawn, a fade after them
  folds), a draw into SCENE in list 12, MSAA, a factor above 0x80 (`rd_fades_fold`).
- `rd_present_scene_test.c`: the present from SCENE
  ([RENDER_POST.md](RENDER_POST.md#the-present-from-scene-off-by-default-until-measured)) on the
  CPU, without a device: `rd__present_scene_axis` on the reduction's own hardware pair at the
  corpus's settings (the PowerVR phone's 2364 x 1080 at full height: SCENE's texel x + 1, y for
  DISPLAY's x, y, as measured on its dump; mirrored x - 1; a 16:9 window and 4x x + 1; the same
  Full pixel crop on both x + 1; 2x, half height and a pair leaving a texel refused); the bound's
  model (one fold step between levels, the brightness, a fade, toward white and black, under the
  nearest-level and the floor rounding: the filter of the stepped texels and the step of the
  filtered texel at most one level apart for every pair of levels and weight, a bilinear's four
  taps at random weights too, steps of 0 and 128 the same level); `rd__present_scene_why` for
  every reader and condition; `rd__present_scene_settle` on recorded frames (a frame of play drops
  the debt, a keep frame and the motion blur's held copy draw DISPLAY first, a frame drawing on
  SCENE alone draws it, the still re-present's empty keep frame keeps it) (`rd_present_scene`).
- `rd_vis_test.c`: the scene draws' visibility test ([RENDER.md](RENDER_PERF.md#culling)) on the CPU,
  without a device (the discard-free twins' box proof, `checkGsProof`
  ([PIPELINES.md](PIPELINES.md#the-discard-free-twins)): on the self-tests' screen matrix boxes in
  front of the eye and past the frame's side proved, straddling the eye plane, behind it, at w = 0,
  below GS Z 0, at GS Z 0 exactly and saturating X refused, just past GS Z 0 and a large unsaturated
  X proved, code 36's pos.w range taken (a w that makes GS Z negative refused, the same box at w 1
  proved), an inverted, empty, NaN or infinite box and a NaN or infinite matrix refused, every
  corner of a proved box keeping its GS position by the program's float product; 4000 random
  cameras and boxes in both rounding modes, some proved, some refused, and every one of 64 points
  of each proved box keeping its GS position; the default mode per device class, `checkProfileDefault`: a tile-based profile takes `frustum`, every other `full`, `ICO_RD_CULL` rules on both, and the 10 s line says `(profile default)` or `([dev] cull)`; also the MSAA epoch, `checkMsaaEpoch`: `rd__vis_msaa_may_close` true for DATE,
  a texture of SCENE's depth (texturing off too), SCENE's colour with another depth and SCENE's
  depth with another colour, false for SCENE's own pair, SCENE without a depth and another target's
  pair; on a recorded frame of off-screen draws under `rd__vis_set_msaa(1)` the four that may close
  the epoch replayed (`MSAA_EPOCH`) and the plain one skipped, under `rd__vis_set_msaa(0)` all five
  skipped; also the reason counts `rd__vis_why` of the frame case, summing to the draws
  walked, and a two-batch mesh drawn by batch ranges: the draw of the batch left of the frame
  skipped by its own box and counted `SKIP_RANGE`, the draws of the other batch and of both kept,
  the moved stream measured again): `rd__vis_box` over synthetic prelit, lit (with a sheet's tiles past its own
  count) and skinned streams (x, y, z and the pos.w range; a position not finite refused),
  `rd__vis_grid_box` over a Mesh3D buffer (its header and MSCNT qwords left out, a buffer too short
  refused), `rd__vis_skin`'s boxes by bone slot and largest `|w0 + w1 - 1|` (a weight outside
  [0, 1] refused); an orthographic block: a box 2.5 GS pixels past each side of a 512 x 448 target
  skipped beyond it, 1.5 kept, code 36's pos.w range, a box crossing w = 0 kept, one behind the
  eye skipped under code 32 and kept under code 36; random perspective cameras and boxes at four
  frame sizes in both rounding modes: every verdict seen, and every corner and 64 points inside a
  skipped box through the program's float product beyond both planes of its side; two bones (the
  blend inside the frame kept though one bone's box is outside it, outside skipped, weights summing
  to 0.6 kept near the frame) and random bones and weights through `vu_skin.hlsl`'s product; the
  VU references as the oracle: where the test skips a strip inside its box, `vu1ref_normal_c`
  (code 32, and code 36 with `mem[16..19]` the viewport times `mem[20..23]`) puts every output
  vertex in front of the eye, and every fan vertex, beyond the side (behind the eye for the near
  verdict), in both rounding modes; and `rd__vis_frame` on a frame built with
  `rd__init_record_only`: the skipped commands RDC_NOPs of a shadow copy with every other byte and
  the lists without a skip shared, code 34, particles, no target and list 11 kept,
  `rd__vis_culled` and `rd__vis_source`, the counts in the performance record, a stream written
  again bounded again, and the frame itself returned with the mode off, a pass window, number 0 or
  nothing skipped; the occlusion test (`rd_vis_hiz.c`): random cameras' vertices through the float
  product in both rounding modes, every one `rd__vis_hiz_vertex` takes inside the region test (code
  36: without a clip flag) with its ftoi4 position and its unsnapped one within `r` of the centre
  and its GS Z above the bound; random boxes, every corner and 64 points inside within
  `rd__vis_hiz_occludee`'s box and under its Z bound; 300 random triangles rasterised, the two ends
  of each row's covered run (one run a row) inside every placement of the corners within `r` (the
  64 extremes and 16 inside) by 0.25 GS pixel, the square grown by a pixel each way and half a
  pixel more up and down; the inner rule at a cell's corner (a right angle on it: the cells on its
  legs not covered, the next in covered; a leg 0.3 pixel out of a cell's grown edge covers it, 0.2
  does not); through the
  orthographic block a wall then a box behind it hidden, one GS Z unit in front, coplanar, inside
  the margin, inside the later mark's room, reaching past the wall's edge (a part-covered tile) and
  beside it kept, nothing hidden by an empty or reset record; near 2^31 the margin 20480 and a box
  hidden exactly when its bound and the margin stay under the wall's; and on a recorded frame under
  full: the box behind an opaque wall an RDC_NOP, one in front kept, kept behind a wall under an
  alpha test its As may fail (GREATER 0, alpha 0), blending, Z write off or a chain plane, under
  its own Z test ALWAYS, after a clear or a draw that may lower the depth (particles under ALWAYS
  with Z write), a wall under ALWAYS hiding, a wall under ATE GREATER 0x40 with AFAIL FB_ONLY whose
  As is 127 at every vertex hiding (the alpha plan's range), the walls themselves drawn, list 5's
  box kept; the counts (3 occluded, 4 tested, 5 resets); frustum alone hiding nothing; `ICO_RD_CULL_HIZ_TRIS` 0 (none) and 1 (the first wall's
  first triangle alone); `ICO_VK_DEPTH_ALWAYS` hiding nothing; a wall under ATE GREATER 0x60 with
  AFAIL FB_ONLY whose texture is not uploaded yet (record-only: dirty) hiding the box behind it when
  the texture's alpha is 0x80 throughout (`rd__vis_hiz_pending_scan`'s scan 0x80..0x80), not when
  one texel is 0x40 (`rd_vis`).
- `rd_vis_hiz_test.c`: the occlusion test's cheaper collect ([RENDER.md](RENDER_PERF.md#culling), the
  occlusion test's cost) on the CPU, without a device (`rd__init_record_only`, 512 x 448): over
  3000 random perspective cameras and boxes (code 32, and code 36's pos.w range) every triangle of
  three random points of the box whose corners `rd__vis_hiz_vertex` accepts has an area at most
  `rd__vis_hiz_screen_area`'s bound; 400 random meshes of up to 12 batches (tiny clusters, wide
  ones, ones crossing the eye plane) under clip modes 32, 34 and 36 and random batch ranges: the
  fast pass (`rd__vis_hiz_mesh_ex` with every batch's box and the check) puts out the full pass's
  triangles field for field in its order, none left wrongly, both shortcuts taken over 100 times;
  60 random frames of list 0 (walls near the eye, boxes far behind, a wall square and a tiny box
  inside its first triangle that it hides, draws under Z test ALWAYS, clears, draws of part of a
  mesh) under `ICO_RD_CULL_HIZ_FAST=0` and then three times with the fast collect and
  `ICO_RD_CULL_HIZ_CHECK=1`: the same NOPs, `cull why` and `cull occlusion` reasons and counts, no
  check wrong, every occluder draw of the second and third walk from the collect cache; a wall and
  the box it hides drawn again (a cache hit), after the wall's stream was written (a new serial: a
  miss, the box kept), back (hidden again), under a moved matrix (a miss) and after
  `rd__vis_hiz_cache_clear` (`rd_vis_hiz`).
- `rd_boot_present_test.c`: a saved start-up through the presenter, present by present; needs
  `ICO_BOOT_DUMP_DIR` (`rd_boot_present`, local-only validation, label `local`: the nine
  consecutive frames 115 to 123 of a start-up dumped with `dump_every=1`, kept outside the
  repository; without them it skips saying how many it found).
- `rd_blend_selftest_test.c` with `rd_blend_selftest.cmake`: the exact blend's start-up self-test
  and the attachment read's Qualcomm rule; the mode left in force, the forest's tint under it, the
  targets without the attachment read where it is off, the self-test again at a new scene size;
  its log lines matched plain, sabotaged, under the fake Adreno, with each `ICO_RD_BLEND` and
  without a destination read (`rd_blend_selftest*`); its 22 samples include the after cell, an
  opaque cell drawn after the blended draws and read at an even and an odd texel column (`after
  cell, even column`, `after cell, odd column` in a failure line), which a driver that keeps a
  dual-source equation with blending off fails, and the overlap of two sprites of one LERP command
  (`one draw, second over first`: the read's rasterization order inside a draw). The glyph's
  shader is matched on both lines (`-DGLYPH`, issue 188): the 1x bake's `font_sheet_baked_ps` by
  default (`rd_blend_selftest`), `font_sheet_ps` under an exact mode asked
  (`rd_blend_selftest_blend_attachment`) and with `[dev] sheet_shader`
  (`rd_blend_selftest_sheet_shader`, `ICO_RD_SHEET_SHADER=1`). Under GS state as
  shader data (`ICO_RD_UBER=on`): the attachment read taken for it and kept
  (`rd_blend_selftest_uber`, the profile line's and the start line's words), kept when sabotaged
  (`rd_blend_selftest_uber_sabotage`: `[dev] uber = on` keeps it as `[dev] blend` does), and
  `ICO_RD_BLEND=fixed` turning it off (`rd_blend_selftest_uber_blend_fixed`). The fixed-function blend is the default
  everywhere, so the exact paths are covered by opt-in runs: `rd_blend_selftest_blend_attachment`,
  `_blend_exact` and `_blend_storage` name the mode, and `rd_pixel_attachment`,
  `rd_fog_attachment`, `rd_present_attachment`, `rd_crt_attachment` and `rd_perf_attachment` run
  `rd_pixel_test`, `rd_fog_test`, `rd_present_test`, `rd_crt_test` and `rd_perf_test` under
  `ICO_RD_BLEND=attachment` with the same expectations and hashes the exact blend had as the
  default (`port/render/CMakeLists.txt`). `rd_pixel_uber` runs `rd_pixel_test` under
  `ICO_RD_UBER=on` (GS state as shader data, [PIPELINES.md](PIPELINES.md#gs-state-as-data)): the
  attachment read's expectations, its exact-mode matrix leaving out and counting the cells the
  read draws its own way (the premultiplied subtracts' floor, DATE per primitive) and holding the
  subtracts within the blender's rounding of the fixed-function draw (each RGB channel the same or
  a level under, two where the two quads overlap; the alpha and the depth the same),
  `testUberSubtractOracle` (`port/render/test/rd_pixel_uber_test.inc`) comparing every pixel of
  the premultiplied subtracts (ALPHA modes 1 and 6: FIX 0x10, 0x55, 0x80 and 0xC0, or As; FBA off
  and on; a noise texture over another, both drawn 1:1 so every Cd, Cs and As is a texel the CPU
  holds) against a CPU oracle of the GS's blend, per channel `clamp(Cd + (((0 - Cs) F) >> 7), 0,
  255)` with the GS's arithmetic shift (`gs_blend_reg_ch`'s arithmetic, checked against the
  formula), COLCLAMP on, PABE off, the alpha As with FBA's MSB: through the colour read 0 pixels
  differ; on the blender (`rd_pixel`, `rd_pixel_attachment`, `rd_pixel_storage`, `rd_pixel_nodual`,
  `rd_pixel_stores`, `rd_pixel_targets` and `rd_pixel_compute`, the last three with the VU record
  stored by the vertex shaders, drawn into render targets and stored by compute dispatches,
  `ICO_RD_VU_RECORD`,
  where the subtracts stay there) every pixel is `clamp(Cd - ((Cs F) >> 7), 0, 255)`, one level
  above the oracle exactly where `Cs F` is not a multiple of 128 and never below (the first
  differing pixel is printed with its cell, Cd, Cs and F), `testDateStencil` checking the
  per-primitive DATE first, `testScreenRuns`' boundary case
  expecting its two DATE sprites in one draw (no snapshot to retake) and `testPipelines` looking
  each run-time key up as the read's normalised image. The pass-dump compare of the corpus
  under `ICO_RD_UBER=on` is made against baselines made with `ICO_RD_BLEND=attachment
  ICO_RD_UBER=off`: with `ICO_RD_UBER_PREMUL=0 ICO_RD_UBER_DATE=0` every target byte for byte at
  the whole scales, as shipped only the premultiplied subtracts and the overlapping DATE draws
  apart (a script of the release's evidence runs it; no ctest, the corpus is machine-local).
- `rd_vuprepass_selftest_test.c` with `rd_vuprepass_selftest.cmake`: the VU vertex and triangle
  pre-passes' start-up self-test at Enhanced, 16:9, scale 2 and at Original, 4:3, 1x: the
  pre-pass left on (it passes on lavapipe), turned off when its first command's vertex records are
  drawn a texel off (`ICO_RD_VU_PREPASS_SABOTAGE=1`), its triangles' slot A a slot off (`=tri`) or
  the tick stage's tick 1 at tick 0's camera (`=ticks`), or not tried when it is off by the
  settings (`ICO_RD_VU_PREPASS=0`); the summary text, the reachable set made after it (the main
  shaders', the pre-pass entries' and the five record stages' keys, or none of the pre-passes'),
  SCENE left to its clear; its log line matched (`rd_vuprepass_selftest`,
  `rd_vuprepass_selftest_plain`, `rd_vuprepass_selftest_sabotage`,
  `rd_vuprepass_selftest_sabotage_tri`, `rd_vuprepass_selftest_ticks`,
  `rd_vuprepass_selftest_off`); the device profile's class ends with the backend's name (`Vulkan):`,
  `OpenGL):`) and takes the desktop class's values on OpenGL and Direct3D 11. With the pre-pass on, its draws
  are batched (`g_rd.vuPreBatch`) unless `ICO_RD_VU_PREPASS_BATCH=0`, which
  `rd_vuprepass_selftest_unbatched` sets (the self-test one draw an entry and stage). The draw
  merge is on (`g_rd.vuMerge`, the summary's `VU merge on`) unless `ICO_RD_VU_MERGE=0`, which
  `rd_vuprepass_selftest_unmerged` sets (both sides of the self-test's comparison one GPU draw a VU
  draw), or on Direct3D 11. The self-test replays its frame four times, moved each time, across
  both frame slots; the passing line says `over 4 replays in both frame slots` and a failing one
  names the replay. `rd_vuprepass_selftest_sabotage_straddle` (`ICO_RD_VU_PREPASS_SABOTAGE=stale`:
  the record's copies left out from the second replay on) must fail in replay 2, 3 or 4, never 1:
  a self-test of one replay passes that sabotage, so the test shows the four replays see a record
  that straddles two pictures. `rd_vuprepass_selftest_mali` (`ICO_VK_FAKE_LIMITS=mali`,
  synchronisation validation with its submit-time checks) and
  `rd_vuprepass_selftest_mali_sabotage_straddle` are the desktop runs under a Mali's limits: the
  fake limits clamp sizes and alignments, `RhiLimits.tiler` stays the device's, and nothing reads
  `ICO_RD_VU_PREPASS=1`, so they take the path a desktop GPU takes. The real coverage under a
  phone's form is `rd_vuprepass_selftest_mali_vk11` (the same through VkRenderPass objects and
  all-static pipelines: `ICO_VK_FAKE_API=1.1`, `ICO_VK_FAKE_NO_DYNAMIC=1`). The tiler rule itself is
  step 6 of every run: `rd__vu_prepass_init` called again with the device's limits but
  `tiler = true` and no colour-target bound must leave the pre-pass on, and with
  `colorBytesPerPixel = 32` (below the record's 48) must leave it off with the bytes in its words
  (not in the `notrun` mode, where `ICO_RD_VU_PREPASS=0` keeps it off); then the device table's
  row (`RhiLimits.vuPrepassOff`, issue 123) leaves it off with the row's reason with
  `ICO_RD_VU_PREPASS` unset, `1` or `0` (the settings' words), on with `on` (`[dev] vu_prepass =
  true` written), and `on` does not pass the 32-byte bound (checked without vertex stores: the
  bound is the render targets'). `rd_vuprepass_selftest_devtable` (`ICO_VK_FAKE_NO_PREPASS=1`: the
  row on lavapipe) is the `notrun` mode with the start line `off by the device table
  (ICO_VK_FAKE_NO_PREPASS; ...)` and the summary's `off by the device table (...) (self-test not
  run)`; `rd_vuprepass_selftest_devtable_on` adds `ICO_RD_VU_PREPASS=on`: on, the self-test passed,
  the on line ending `; the record <why>; [dev] vu_prepass = true over the device table
  (ICO_VK_FAKE_NO_PREPASS)` (the override after the record's words).
  `rd_vuprepass_selftest_skincheck` runs the self-test with the skin check on for every skinned
  command (`ICO_RD_VU_SKIN_CHECK=2`, `ICO_RD_VU_SKIN_INTERVAL_MS=0`): no `VU skin check: frame` line
  and no end-of-run count (`NOT_`), the self-test's replays (both runs when the stores fail and the
  targets run again) left out of the check (issue 123).
  The record's two writes ([PIPELINES.md](PIPELINES.md#the-vertex-and-triangle-pre-passes)):
  lavapipe offers vertex stores, so the runs above judge the record stored by the vertex shaders
  (`[dev] vu_record = auto`, the shipped path) and their verdict lines end `, record stores`;
  `rd_vuprepass_selftest_stores` and `_stores_plain` (`ICO_RD_VU_RECORD=stores`) must say so,
  `rd_vuprepass_selftest_targets` (`=targets`) must end `, record targets`;
  `rd_vuprepass_selftest_stores_sabotage_straddle` (the stores with `=stale`: replays 2 to 4 store
  into a sink buffer) must log the stores' failure from replay 2 on (`the record stored by the
  vertex shaders failed the self-test (the pictures differ: in replay 2..4 ...`), then the compute
  dispatches' (`the record stored by compute dispatches failed the self-test ...`), and fail again
  with the targets in replay 2, 3 or 4, the verdict ending `, record targets, the stores and compute
  failed the self-test`; `rd_vuprepass_selftest_nostores_fallback`
  (`ICO_VK_FAKE_NO_VERTEX_STORES=1`) must name the missing feature on the start line, take the
  compute dispatches (`the record stored by compute dispatches into the frame slot's record buffer:
  no render targets, no copies (no vertex stores: ...`) and pass with `, record compute`;
  `rd_vuprepass_selftest_stores_mali` and `_stores_vk11` are the stores under the
  Mali limits with the submit-time synchronisation checks and through VkRenderPass objects (the
  record's passes without attachments as legacy subpasses). The existing expectations change only
  in the verdict line's `, record stores` end; the pipeline counts are the same (the same fifteen
  pre-pass and stage keys, `colorFmt` UNKNOWN under the stores).
  The record by compute dispatches (issue 179; `port/render/test/rd_vu_compute_tests.cmake`,
  included from the render CMakeLists): `rd_vuprepass_selftest_compute` and `_compute_plain`
  (`ICO_RD_VU_RECORD=compute`) end `, record compute`; `_compute_sabotage_straddle` (`=stale`)
  logs the compute dispatches' failure from replay 2 on and ends `, record targets, the compute
  failed the self-test`; `_nocompute_fallback` (`ICO_VK_FAKE_NO_VERTEX_STORES=1` and
  `ICO_VK_FAKE_NO_COMPUTE_STORES=1`) names both reasons on the start line (`(no vertex stores:
  ...; no compute stores: ICO_VK_FAKE_NO_COMPUTE_STORES)`) and passes with the targets;
  `_compute_mali` and `_compute_vk11` are the compute run under the Mali limits (the compute
  stage's three storage buffers of four) and on a Vulkan 1.1 device without dynamic rendering,
  with the submit-time checks. Step 6 of the test also checks the bound with compute stores alone:
  on, `record compute`. Every compute key is its own (`fs` `RD_FS_VU_PRE_CS`), so the pipeline
  counts of the other runs are unchanged.
- `rd_vu_skin_check_test.c` with `rd_vu_skin_check.cmake`: the skinned draws' bone-block check
  ([VU_SKIN_CHECK.md](VU_SKIN_CHECK.md)). `judge` (no device): a case of 60 bones and 120 vertices
  through `vu1_ref`, the CPU's positions as the probe all right; one vertex on address 200 moved to
  where a zero matrix at 200 puts it: one wrong, address 200 named, `gives it: yes`; one moved where
  no zero matrix puts it: no address; the 16/16 pixel bound; the byte windows (`equal`, `differs at
  qword 5`, `differs at qwords 184..187`); every row of the decision table's words; the trace
  (`rd_vu_skin_trace.c`, issue 123): the clear stamp read back as its replay, an earlier
  one's, none; the ring stamp's states and the stamp line's words; a differing copy searched (the
  slot's readback as before, zeros, nowhere, the other slot's ring at the draw's offset, the own
  ring at another offset, a block checked two replays before, the trace's last 64); skipped after a
  reset (`rd__skin_skip`, issue 123): the GPU's copy equal to the slot's previous check's and
  differing from the bytes kept, or the stamps unwritten, skipped; written again and differing
  judged; equal to both judged; a reset sign from the slot's previous check to 2 replays after the
  check skipped, one before it or 2 after judged; without a previous check 2 replays before
  (`rd_vu_skin_check_judge`); the default (`rd__skin_check_default`): on only for vendor 0x5143
  with a window, off on Mali, PowerVR, NVIDIA, lavapipe, through MoltenVK and headless,
  `ICO_RD_VU_SKIN_CHECK` 1/true on anywhere, 0/false/off off, 2 every command. On a device at
  Original 4:3 1x: the start-up probe's `ok` line and
  the check's start line once each; a frame of one skinned command (the same bones and vertices
  through code 20, the world origin in front of the eye) checked through `rd__vu_skin_check_frame`:
  right, the bytes equal, its box check run with no sample outside (`rd_vu_skin_check`; under
  `ICO_GPU_ROBUST=1` and `ICO_RD_VU_SKIN_CHECK=1` the c2 variant drawn where lavapipe offers
  `VK_EXT_pipeline_robustness`, `rd_vu_skin_check_robust`); with `ICO_RD_VU_SKIN_SABOTAGE=200` wrong
  at address 200, the bytes equal, c1 right, `reads as: H1, address-dependent`
  (`rd_vu_skin_check_probe`; under robust access c2 right too, the pipeline robustness chain read
  back, `rd_vu_skin_check_probe_robust`); with `=200,ring`
  wrong at 200, the GPU's copy and the CPU's re-read `differs at qwords 184..187`, `reads as: H2, a
  port race` and the copy found in the check's own ring at the draw's offset (`the GPU's copy of
  the bone block ...: the block at ring offset O of frame slot S's ring as it is now (replay R's, the
  draw's own offset)`) (`rd_vu_skin_check_ring`); every frame's stamps its replay's; no validation
  error. `stale` (issue 123, `ICO_RD_VU_SKIN_INTERVAL_MS=0`): first the careful compile rule
  (`rd_vu_skin_background` with a reason, as the window passes it after a start-up set stopped for
  memory on Qualcomm's own driver) still compiles the box check's pipeline in the background and
  draws a box check; then four replays under the game's mode with each slot's
  readback not written again (`rd__vu_skin_sabotage_copy`): four `the readback was not written by
  this replay's copies (the probe target's clear stamp: replay R's ...; the ring's stamp: replay
  R's)` lines, the four checks skipped after a reset and none wrong, then two replays without it
  with both stamps right (`rd_vu_skin_check_stale`); `reset` (issue 123,
  `ICO_RD_VU_SKIN_SABOTAGE=200`): the GPU's own sign of a reset faked at the check's replay
  (`rd__vu_skin_reset_seen`), the wrong probe skipped (`skipped after a reset: the GPU's own sign of
  a reset at replay S, ...`), not wrong, no capture asked; the sign forgotten, the same check wrong
  at 200 and the capture asked (`no sidecar written (no folder for it); asked for a frame dump`)
  (`rd_vu_skin_check_reset`); on Arm's phone GPU faked (`ICO_VK_FAKE_VENDOR=0x13B5`, `rd_vu_skin_check_stale_phone`) no box check is compiled or drawn, with the reason or without it (issue 217: the line once, the run's counts with nothing begun), and no readback is named unwritten (no stamps), and `rd_vu_skin_check_clean_phone` checks the clean frame right without the stamp's bytes, with no box check and no c2 in the frame check's mode either. `twin` (issue 123): the same frame
  under the game's mode with the twins on (`rd__vu_skin_twins_set`), the scheduled probe off
  (`ICO_RD_VU_SKIN_INTERVAL_MS=off`) and `ICO_RD_VU_SKIN_SABOTAGE=200,ring`, replayed three times
  through `rd__vu_skin_check_replays`: the first replay's twins differ with nothing probed (`twins
  differ: ... the probe of this command: not probed`), the next replay's probe, targeted at that
  command, wrong at address 200 (`the probe targeted after a twin event`), the twins' end line
  (`rd_vu_skin_check_twin`); the same with `=200,nan`, the probe's wrong vertices dropped and
  address 200 named by its non-finite matrix (`reads as non-finite / dropped`,
  `rd_vu_skin_check_twin_nan`); `capture FOLDER`: the twin run with the sidecar written to FOLDER,
  the capture asked once (`rd_vu_skin_capture_due`), the sidecar's header (magic, version, the
  command, the flags: the check's data, the twins' counts, wrong, differ, targeted; A != B) and
  sections read back, the CPU's bytes the bones and the GPU's copy differing at qwords 184..187
  alone (`rd_vu_skin_check_capture`). Issue 123's ladder ([VU_SKIN_CHECK.md](VU_SKIN_CHECK.md#the-ladder)),
  under the plain set (`ICO_RD_VU_SET=plain`): with `=200` the probe's column 3 (the bones through
  the ring at the draw's block) right where column 0 is wrong (`(c3) the bones through the ring:
  right (0 wrong); reads as: H1, address-dependent`, `rd_vu_skin_check_probe_c3`); the twin run
  with `=200,ring` drawing twin C and C differing from B as A does (`C (ring read) K samples`, the
  end line's `the ring read's twin (C) X drawn, Y read, Z differ from B`,
  `rd_vu_skin_check_twin_c`); the same with `ICO_RD_VU_BONES=ring`: the start line `rd: VU bones:
  through the ring (storage buffer) on the skinned entries ([dev] vu_bones = ring, set without the
  skin check's mark)`, the twins (both ring reads) differing with `A and B read the bones through
  the ring: step 1 of the ladder in force`, and `the ring read: not healed` at the end
  (`rd_vu_skin_check_twin_bones_ring`); `twin_c` runs with the pre-pass off (the entry path's C);
  the twin run with the pre-pass on (`ICO_RD_VU_PREPASS=1`, its batch builds): the record draw's
  twins through the entry's ring build, `(the program's own vertex entry's ring build: the draw read
  the pre-pass record and its batch builds read the bones through the ring)`, `A and B read the
  bones through the ring, as the pre-pass record did`, no C, still differing on the zeroed bone
  (`rd_vu_skin_check_twin_record`). `thin` (issue 123, the twins' cost): a frame of three skinned
  commands with the twins on, the scheduled probe off and the thinning's threshold 4
  (`rd__vu_skin_thin_set`): four clean replays twin 3 each, then one a replay
  (`rd__vu_skin_thinned`); the bone at 200 zeroed in the run (`rd__vu_skin_sabotage_set`): the one
  twin differs and re-arms the twins, the next replay twins all three; the sabotage off: thinned
  again after four; the lines `twins thinned to one a picture after 4 clean replays`, `twins
  re-armed by a twin event ... (re-armed 1 times)` and the end line's `thinned 2 times, re-armed 2
  times (thinned at the end)`; then the careful rule (`rd_vu_skin_background` with a reason,
  `rd__vu_skin_careful_rearm_set` 2): after one more event under the old rule (the second re-arm)
  the careful rule thins the twins at once, three replays twin one each; an event re-arms all three
  for two replays (the events in them do not lengthen it), then one a replay again; three more
  cycles use the four stretches, after which two replays under the sabotage twin one each
  (`rd_vu_skin_check_thin`). `thinphone` (`rd_vu_skin_check_thin_phone`, Arm's phone GPU faked,
  `ICO_VK_FAKE_VENDOR=0x13B5`): the window's rule without a reason (`rd_vu_skin_background(memory,
  NULL)`) thins the twins at once and says once that none of the check's own pipelines is compiled
  (issue 217); three replays pick one twin each and draw none (their form is the box check's
  pipeline: the frame's draws write Z), three counted not drawn, and the first twin's line says `at
  one skinned draw a picture from the start (a tile-based phone GPU: ... only through the draw's
  own pipeline ...`; the zeroed bone re-arms nothing (no twin read), and the run's counts
  (`rd_vu_skin_run_counts`) hold no twin, no box check and nothing begun.
- `rd_vustage_ab.cmake`: every fixture of `port/render/test/fixtures/lists/vustage.txt` (the
  2026-10-07 captures, issue 95's loss frame and the deja vu 48:9 frame:
  [TESTING_FIXTURES.md](TESTING_FIXTURES.md); `test/rd_vu_inputs.cmake` reads the list, or a list
  of the dumps the build writes for the `_pixel` twins and `tools/ci_d3d11_warp.sh`) replayed by
  `rd_replay_tool --pass-dump --stats` under `ICO_RD_BLEND=fixed` the
  old way (`ICO_RD_VU_PREPASS=0`: the programs' entries) and through the record
  (the pre-passes, the main shaders, `vu_ps`), at Original 4:3 1x and Enhanced 4:3 2x: every named
  target's PNG byte for byte, no VU draw the old way with the record, no Direct3D 11
  debug-layer error and no refused record copy (`rhi_cmd_copy_texture_to_buffer: ... skipped`) in
  either run, the stats lines printed, each fixture's declared `prepass_vertices` on the record's
  run (the path ran; every fixture checked); a dump with no VU command records no pre-pass and
  passes with 0 passes; the records' camera is the one each command's draw uses (the walk follows
  the field's half pixel as `replayFrame` does). SKIP without a device (`rd_vustage_ab`).
- `rd_replay_tool --stats` also prints two counting lines (no draw or record changes): `VU merge:
  N draws in M runs (mean R a run); blocked by ...; per list: L:N/M ...` and `VU pre-pass batches:
  B distinct (stage, frame, stream, bones) of D draws`. A run is consecutive VU draws of one pass
  that could be one GPU draw: equal pipeline, texture and stream groups, DrawCB bytes (FNV-1a),
  scissor, FrameCB and target, each a single planned pass with no DATE stencil, no storage or
  destination-read pass and no skin, with no other draw between them; a draw that cannot join (or
  cannot merge at all) starts a run of its own, and the first key that differed is added to the
  `blocked by` counts. N counts every VU draw, so the mean is draws per run. The batches are the
  distinct (stage key, FrameCB, stream buffer, bones zero or not) of the pre-pass's draws; 0 with
  the pre-pass off. What the draw merge drew is the line after them: `VU merge: N draws in M GPU
  draws (K merged into G, A alone; merge on)`, N the draws through the merge builds, K of them in
  runs of two or more drawn as G GPU draws, A drawn one a GPU draw (`merge off` and zeros with
  `ICO_RD_VU_MERGE=0`; [VU1_PROGRAMS.md](VU1_PROGRAMS.md#the-draw-merge)). Then code 36's pairs
  (one a batch): `VU fuse: N pairs fused, M kept apart (blend form K, plans differ L, passes P,
  dst/DATE D, no planes Q, no merge build B, fuse off F), S under one pipeline already; fuse on`, N
  the batches whose kick took its cut's pipeline, M those kept apart by the first reason that held,
  S those whose two draws had one plan without the fuse (`fuse off` and every pair with ABE off
  under `fuse off F` with `ICO_RD_VU_FUSE=0` or the merge off;
  [VU1_PROGRAMS.md](VU1_PROGRAMS.md#the-fused-scissor-pair)). And the store plan's: `stores: N
  depth and M colour stores dropped a replay of P passes (D with a depth; store plan on)`, N the
  passes whose depth (and stencil) was neither loaded nor stored, M the passes whose colour was
  (the shadow count's while it is made, about one a replay; every other colour is kept),
  P the passes the walk began and D those with a depth outside the MSAA epoch (`store plan off`
  and N 0 with `ICO_RD_STORE_PLAN=0`, `all` and N = D with `ICO_RD_STORE_PLAN=all`;
  [WORK_BUFFERS.md](WORK_BUFFERS.md#the-store-plan)).
  After the shadow count's line, `constant
  reads on: N sprites drawn in a cleared source's colour, M target reads kept (the source drawn since
  its clear, or not cleared this replay)`: N the post sprites drawn untextured in the colour of a
  source target that held only its last clear, M those reading another target that were not (`off`
  and N 0 with `ICO_RD_CONSTANT_READS=0`, every read then counted in M;
  [WORK_BUFFERS.md](WORK_BUFFERS.md#a-cleared-source-read-as-its-colour)).
- `rd_vubatch_ab.cmake`: the same dumps through the record twice, one point draw an entry and
  stage (`ICO_RD_VU_PREPASS_BATCH=0`) and in the pre-pass's batches, at Original 4:3 1x, Enhanced
  4:3 2x and Enhanced 16:9 2x under `ICO_RD_BLEND=fixed`: every named target's PNG byte for byte,
  every VU command through the record in both, the same vertices, no more pre-pass draws batched
  and fewer where one an entry made two or more, each fixture's `prepass_vertices` and
  `prepass_draws` on the batched run; each run's draws printed, and the totals
  (`rd_vubatch_ab`; [VU1_PROGRAMS.md](VU1_PROGRAMS.md#the-pre-passs-batches)). SKIP as
  `rd_vustage_ab`.
- `rd_vu_env_ab.cmake`: two runs of `rd_replay_tool --pass-dump --stats` over rd_pixel's dump and
  the fixtures of `lists/vustage.txt`, at Original 4:3 1x and Enhanced 16:9 2x under
  `ICO_RD_BLEND=fixed`, under two environments, every named target's PNG byte for byte, each
  run's stats matching its regex and each fixture's declared quantities the registration names
  (`-DFX_A`, `-DFX_B`: `prepass_vertices` on both runs, `vu_record_dispatches` on a run with the
  record by compute dispatches; every fixture checked): `rd_vurecord_ab` the VU record drawn into the render targets and
  copied (`ICO_RD_VU_RECORD=targets`) against stored by the vertex shaders (`=stores`), each
  drawing every VU command through the record and naming its write (`stats: VU record targets` /
  `stores`); `rd_vurecord_ab_compute` the targets against the compute dispatches (`=compute`: B's
  stats line counts `N dispatches` and names `stats: VU record compute: stored by compute
  dispatches`); `rd_vuprepass_min_ab` `[dev] vu_prepass_min` under every frame
  (`ICO_RD_VU_PREPASS_MIN=0`) against above every frame (2147483647: the pre-pass skipped, 0
  passes, every VU command the old way, `pre-pass skipped N frames under 2147483647 slots`)
  ([PIPELINES.md](PIPELINES.md#the-vertex-and-triangle-pre-passes)). SKIP without a device. The
  same script for the barrier scopes (issues 179 and 211, `port/rhi/rhi_tile_rule.h`;
  registered in `test/rd_vu_compute_tests.cmake`), over rd_pixel's dump and the fixtures of
  `lists/scope.txt` (the VU stage list's captures and loss frame and issue 179's two loss frames,
  `prepass_vertices` on both runs): `rd_scope_ab` the narrow scopes (`ICO_VK_FAKE_SCOPES=narrow`, the texture
  uploads after the VU pre-pass) against the wide ones with the uploads before it (Arm's
  phone GPU faked, `ICO_VK_FAKE_VENDOR=0x13B5`: the tile rule's default), the desktop
  profile; `rd_scope_ab_tiler` both on a tile-based profile (`ICO_VK_FAKE_LIMITS=moltenvk`), narrow
  faked (`ICO_VK_FAKE_SCOPES=narrow`) against the tile rule's wide (Arm faked too: a Mac is
  narrow): every named target byte for byte, and each run must print the backend's `rhi_vk:
  barriers: narrow (...` / `wide (...` line (stderr), so a switch that did nothing fails.
  `rd_vuprepass_selftest_lossrung` (the phones' loss rung: Arm faked and `ICO_LOSS_ROW=2`, the
  backend's and the renderer's lines, the pre-pass off for the start, the self-test not run),
  `_lossrung_kept` (Arm faked and `ICO_LOSS_ROW=1`, a loss in another attempt's self-test: the backend's
  kept line, the pre-pass on with its self-test passed, the index compaction off by the ladder) and
  `_lossrung_desktop` (lavapipe and `ICO_LOSS_ROW=1`: the wide scopes, the pre-pass on, no rung).
- `rd_vumerge_ab.cmake`: the same dumps twice, every VU draw a GPU draw of its own
  (`ICO_RD_VU_MERGE=0`) and with the draw merge, through the record and through the programs' own
  entries (`ICO_RD_VU_PREPASS=0`, the path after a failed self-test), at Original 4:3 1x, Enhanced 4:3 2x
  and Enhanced 16:9 2x under `ICO_RD_BLEND=fixed`: every named target's PNG byte for byte, `merge
  off` with nothing merged against `merge on`, the merged run's GPU draws (the first stats line's)
  exactly the other's less what its runs joined (K less G of the `VU merge` line), and fewer over
  the whole list, each fixture's declared `vu_merged_draws` (K) on the merged run through the
  record; each pair's draws printed (`rd_vumerge_ab`;
  [VU1_PROGRAMS.md](VU1_PROGRAMS.md#the-draw-merge)). SKIP as `rd_vustage_ab`.
- `rd_vufuse_ab.cmake`: the fixtures of `lists/vufuse.txt` (issue 95's loss frame, the deja vu
  frame, and marked `extra` a PowerVR phone frame and issue 164's Mali-G52 frame) twice
  with the draw merge on, code 36's kicks under their own pipelines
  (`ICO_RD_VU_FUSE=0`) and the fused scissor pair, at five settings under `ICO_RD_BLEND=fixed`: the
  phone's profile (`ICO_RD_VU_PREPASS=0`, `--enhanced --resolution 2x --aspect 2.189 --present
  2364x1080`; a narrower dump skips it) and the same at its Resolution Auto (`--resolution 2364x1080
  --full-height --full-pixel`, a fractional scale: the no-planes twins), the programs' entries at
  Enhanced 4:3 2x, and the record at
  Enhanced 4:3 and 16:9 2x: every named target's PNG (and `PRESENT.png`) byte for byte, `fuse off`
  with no pair fused against `fuse on`, the same pairs counted by both (the `VU fuse` line's fused,
  kept apart and one-pipeline counts), the fused run's GPU draws exactly the other's less the
  difference of what the merge joined (K less G of each run's `VU merge` line), no pair kept apart
  for the pixel shader (`no planes 0`: every pixel shader a pair draws with reads the mark), at
  every setting that counted pairs with ABE off some fused and fewer GPU draws in total, and on
  every phone frame some fused at both phone settings, each fixture's declared `vu_fuse_pairs` on
  every fused run; each pair's counts printed
  (`rd_vufuse_ab`; [VU1_PROGRAMS.md](VU1_PROGRAMS.md#the-fused-scissor-pair)). SKIP
  as `rd_vustage_ab`.
- `rd_vumerge_ab.cmake` and `rd_vufuse_ab.cmake` take `-DBLEND_ENV=` (the blend both runs draw
  with, `ICO_RD_BLEND=fixed` by default): `rd_vumerge_ab_uber`, `rd_vufuse_ab_uber` and their
  `_pixel` twins on `rd_pixel`'s frames run them under `ICO_RD_UBER=on`, the VU draws through the
  colour read, merged and fused (`port/render/rd_replay_vu.c` (`vuMergeDst`, `vuFuseVerdict`)).
- `rd_vumerge_mali.cmake` (label `mali`): the fixtures of `lists/vumerge_mali.txt` (the Mali-G52
  reporter's frame of issue 164, two PowerVR phone frames and a 2026-10-07 capture; a line is the
  fixture, `expect=IN/GPU` and the tool's setting arguments) on the plain device and under `ICO_VK_FAKE_LIMITS=mali
  ICO_VK_FAKE_NO_DUAL=1` (a phone's limits, every lerp draw two passes), under
  `ICO_RD_BLEND=fixed` and `ICO_RD_CULL=off` (the `expect=` figures count every VU draw of the
  frame; the visibility test would leave some out): every named target's PNG byte for byte, both
  fakes' lines in the faked run,
  the `VU merge` figures (draws, GPU draws, merged, into, alone) and the fused pairs the plain
  device's, `expect=` the plain run's merged figure (re-derived from a run of each fixture: 1012
  into 110 on the 164 frame's) and each fixture's declared `vu_merged_draws` on the plain run
  (`rd_vumerge_mali`; [VU1_PROGRAMS.md](VU1_PROGRAMS.md#the-draw-merge-without-dual-source-blending)).
  SKIP as `rd_vustage_ab`.
- `rd_noplanes_ab.cmake`: the fixtures of `port/render/test/fixtures/lists/noplanes.txt`
  ([TESTING_FIXTURES.md](TESTING_FIXTURES.md): the title's and the boot's frames, each drawing one
  screen-prim triangle key with planes, and a capture drawing none; a line is the fixture,
  `expect=same|fallback:N|report`, its `noplanes_fallback` and the tool's setting arguments) with the sprite
  planes builds and under `ICO_RD_NO_SPRITE_PLANES=1` (issue 161's fallback): the second run's line
  that the builds are off, `sprite no-planes 0` in the first; `expect=same` every named target's PNG
  byte for byte and no command through the fallback, `expect=fallback:N` byte for byte with N
  commands through it (the title's and the boot's dumps: 2), `expect=report` at least one command
  through it and the targets that differ listed; the path ran: each fixture's declared
  `noplanes_fallback` on the run without the builds (`rd_noplanes_ab`;
  [WORK_BUFFERS.md](WORK_BUFFERS.md#without-the-sprite-planes)). SKIP as `rd_vustage_ab`.
- `rd_occlusion_tool.cmake`: `rd_replay_tool --occlusion` ([RENDER.md](RENDER_PERF.md#culling)) on the
  fixture of `test/fixtures/lists/occlusion_tool.txt` (`fx-scene-boot0200`, cubes behind
  `@scene place`'s sheets), at Original 4:3
  1x: the line `occlusion: hidden N of M list-0 draws, T of U triangles (index count / 3); hidden
  commands: S` with M above 0, N above 0 (the path ran) and at most M, T at most U and S `none` or a `--nop` spec of list 0,
  the second line, the settings note, `--occlusion-out` holding S and `--occlusion-csv` its header
  and a line a command; then the plain replay and the replay with `--nop @SPEC`, each `--pass-dump`
  with `--present 640x480` under `ICO_RD_BLEND=fixed`: DISPLAY.png and PRESENT.png byte for byte
  (`rd_occlusion_tool`). SKIP without a device.
- `rd_vu_skin_check_dump.cmake`: `rd_replay_tool --skin-check`
  ([VU_SKIN_CHECK.md](VU_SKIN_CHECK.md)) at the tool's default settings, on committed fixtures
  ([TESTING_FIXTURES.md](TESTING_FIXTURES.md)): each test names its fixture by the word on its line
  of `test/fixtures/lists/skin_check.txt` and asserts the path ran (`-DREQUIRE`: the skin check's
  quantities read from the summary line, as the fixture or its line declares them). The fixtures
  keep the poses and generate the skinned vertices (half on two bones, which reach address 200 on
  both reporter frames), so the counts are the fixtures' and the mismatch line names the generated
  mesh (`m0001`...). On `fx-vu-3086` (46 skinned commands) every command the replay draws checked,
  none wrong, the bytes equal and no box sample outside (`rd_vu_skin_check_dump`); on issue 163's
  blended frame (`fx-163-blended`) clean the same, its 1448-vertex command (Ico's) past the probe's
  1,024 rows boxed over every batch it draws (`skin_past`, `skin_past_boxed`;
  `rd_vu_skin_check_163`), the deep dive's patched copy (`fx-163-patched`: the generated lanes on
  200 moved to 252 by `@skin lane 200 252`) checked right the same, the CPU and the GPU reading the
  same stream (`rd_vu_skin_check_163_patched`), with `ICO_RD_VU_SKIN_SABOTAGE=200` the probe's zero matrix at
  address 200 named with the bytes equal and `reads as: H1, address-dependent`
  (`rd_vu_skin_check_163_probe`), with `=200,ring` the bytes differing as the GPU copied them and as
  the CPU reads them and `reads as: H2, a port race` (`rd_vu_skin_check_163_ring`); on issue 123's
  blended frame (`fx-123-blended`, its blended VU textures clear: `skin_twins.rules.txt`) clean
  with every twin equal (`rd_vu_skin_check_123`) and with `=200,nan` wrong at address 200, H2, the
  twins differing and the wrong vertices dropped (`rd_vu_skin_check_123_nan`); the same two under
  the Turnip reporter's profile on lavapipe (the attachment read, GS state as shader data, the VU
  pre-pass off), where the twins of the draws whose first pass reads the attachment with Z writes
  off go through their own pipelines: every twin equal and at least one through the draw's own
  pipeline (`rd_vu_skin_check_123_attach`), and with `=200,nan` the same with the twins differing
  and a `twins differ` line (`rd_vu_skin_check_123_nan_attach`; the fixture's clear textures make
  the blended skinned draws' one pass fail the alpha test and write no Z, so both kinds of twin are
  drawn, and each line says which). The summary line ends `twins: T read (O through the draw's own
  pipeline), D differ (E of them through it); V wrong vertices dropped (non-finite); the ring read:
  c3 right K (c3 drawn in M), ring twins R read, E differ from B`. Issue 123's ladder on the same
  fixture under the plain set with the pre-pass off (`ICO_RD_VU_SET=plain ICO_RD_VU_PREPASS=0`):
  with `=200` H1 with column 3 right and every twin C equal to B (`rd_vu_skin_check_123_c3`); with
  `=200,nan` twin C differing from B (`rd_vu_skin_check_123_nan_c`); with `ICO_RD_VU_BONES=ring`
  clean, the `rd: VU bones: through the ring` start line and `the ring read: healed (0 of T ...)`
  (`rd_vu_skin_check_123_bones_ring`), and with the NaN too the twins (both ring reads) differing
  and `not healed` (`rd_vu_skin_check_123_bones_ring_nan`). SKIP without a device.
- `rd_vu_bones_ring_ab.cmake`: issue 123's ladder, step 1 ([VU_SKIN_CHECK.md](VU_SKIN_CHECK.md#the-ladder)):
  the fixtures of `test/fixtures/lists/bones_ring.txt` (issue 163's blended frame
  `fx-163-blended`, its patched copy `fx-163-patched`, issue 123's blended frame of 2026-11-06
  `fx-123-blended`) through `rd_replay_tool --pass-dump --present 640x480` under the
  plain set with the VU pre-pass off, `ICO_RD_VU_BONES=cbuffer` with the skin check off against
  `=ring` with it off, `cbuffer` with it on for every skinned command (`ICO_RD_VU_SKIN_CHECK=2`:
  column 3 and twin C drawn, at least one twin C over the fixtures) and `ring` with it on, at Original
  and with the attachment read and GS state as shader data: every PNG byte for byte, each run's
  start line (`rd: VU bones: through VuBoneCB`, `rd: VU bones: through the ring (storage buffer) on
  the skinned entries`) (`rd_vu_bones_ring_ab`). With `-DPREPASS=1` the same with the pre-pass on
  (`ICO_RD_VU_PREPASS=1`, its `rd: VU pre-pass: on:` line asked of every run) and a third setting
  with its batch builds off (`ICO_RD_VU_PREPASS_BATCH=0`: under the ring the skinned commands drawn
  the old way through the ring builds, the line `rd: VU pre-pass: the skinned commands are drawn the
  old way, through their entries' ring builds` asked of the ring runs), every PNG byte for byte, at
  least one twin drawn over the check runs (the record draws' twins read the bones through the ring,
  no C) (`rd_vu_bones_ring_ab_prepass`). The path ran, per fixture: on every check run its declared
  `skin_checks_drawn` and `skin_ring_twins_drawn` (with the pre-pass `skin_twins_drawn`). SKIP
  without a device.
- `rd_vu_skin_check_ab.cmake`: the skin check is designed not to change the picture
  ([VU_SKIN_CHECK.md](VU_SKIN_CHECK.md)); `rd_replay_tool --pass-dump` with it off
  (`ICO_RD_VU_SKIN_CHECK=0`) and on for every skinned command of every replay (`=2`: the probes,
  the box check inside the scene pass, the checked draw out of the draw merge) on the fixtures of
  `test/fixtures/lists/skin_check_ab.txt` (`fx-vu-3086`, 46 skinned commands, and issue 163's and
  issue 123's blended frames), at Original
  presented at 640x480, the same with the attachment read and GS state as shader data
  (`ICO_RD_BLEND=attachment`, `ICO_RD_UBER=on`, the interlock faked off, the VU pre-pass off as on
  a tile-based GPU; the on run must say `GS state as shader data: on`) and at Enhanced 4:3 2x with MSAA 4: every PNG byte for byte, each on
  run's `VU skin check: at the end of the run: N checks drawn` with N at least 1, at least one box
  check drawn over all, the twins drawn in every on run (`VU skin check: twins at the end of the
  run: T drawn (O through the draw's own pipeline with its attachment read)`) and O above 0 over the
  attach runs: the twins through the draws' own pipelines with the write mask cleared leave every
  picture byte for byte (`rd_vu_skin_check_ab`; on `fx-123-blended` with the twins through the
  draws' own pipelines). The path ran, per fixture: on every on run its declared `skin_checks_drawn`,
  `skin_twins_drawn` at Original and with the attachment read, `skin_twins_own_drawn` there where
  declared. SKIP without a device.
- `rd_region_stats.cmake`: `rd_replay_tool --region-stats`
  ([VU1_PROGRAMS.md](VU1_PROGRAMS.md#region-statistics)) on the fixtures of
  `test/fixtures/lists/region_stats.txt` (`fx-scene-boot0200`, `fx-scene-4657`), each at Original 4:3 1x and Enhanced 4:3 2x with a
  present: the frame's line (draws and triangles under the rule above 0, the draws drawing nothing a
  `--nop` spec of lists 0-6 or `none`, as many items as it counts, `--region-out` holding it), a
  draw's line and a list's in their shapes; then `--pass-dump` plain and with `--nop @SPEC`, every
  PNG byte for byte (the draws the CPU oracle says draw nothing draw no pixel); at Original the same
  spec with `--no-device` (`rd_region_stats`). The frame and draw lines' patterns include the side
  bands' group (`, beside N (behind-eye b, out-of-box x, card k)` after the drop's parenthesis) and
  the draw line's closing `; beside N, dropped back M`; at the test's 4:3 settings beside is always
  0. The patterns also hold `; back faces the card test drew F` inside the drop's
  parenthesis, the camera rule's group (`, drawn by the camera rule M (behind-eye b, out-of-box x,
  card k)`) and the draw line's closing `; drawn by the camera rule M`, and every step runs under
  each region rule (`ICO_RD_REGION_RULE` ps2 and camera: the camera rule's drawn drops make their
  draws draw, so each rule's spec is its own). On both fixtures (as on their source frames) no
  draw draws nothing at these settings, so the `--nop` spec is `none`. SKIP without a device.
- `rd_region_camera_ab.cmake` ([VU1_PROGRAMS.md](VU1_PROGRAMS.md#the-camera-rule),
  [DIVERGENCES.md](DIVERGENCES.md) VD-29): the camera rule against the PS2's region rule on the
  committed fixtures of `port/render/test/fixtures/lists/wide.txt` (a fixture and its frame's
  aspect a line, all made with `@scene drops`: `fx-drops-6818` the PowerVR phone's one 4:3 frame,
  the control; `fx-drops-4657` 2.189; `fx-drops-189` 16:10; `fx-drops-mali` 2.37, the Mali-G52
  frame at full height; `fx-drops-maingate` 48:9), at their own aspect. 1.
  `tools/region_camera_report.py` at the Original preset 1x and Enhanced 2x (presented at
  1280x960): `rd_replay_tool --pass-dump` under `ICO_RD_REGION_RULE=ps2` with `--region-mask` and
  under `camera` with `--stats`, both with `--feedback-off` (the draws that sample a render target
  left out, from `rd_replay_tool --list --no-device`: the shadows' pyramid and its composite, the
  glow's chain, the softening, the fog's depth read; they resample SCENE at another scale and move
  pixels up to their reach outside a drawn triangle: on `fx-drops-4657` Original 1x the shadow
  composite moved 108 pixels up to 8 GS rows above the card, 0 without it; the VU draws are never
  left out); every PNG compared; SCENE's differing pixels must all lie in the
  mask scaled to SCENE and grown by one GS pixel (red the triangles the PS2's rule drops, or draws
  beside the picture only, that the camera rule draws; green the back faces the card test drew that
  it drops; blue the sprites out of the box), and with an empty mask every target must be byte for
  byte the same; the other targets reported with how many of their changed pixels lie in the mask;
  the report in the build folder's `region_camera_ab/report.md`. The path ran: each camera rule
  replay's `region rule: the camera's: N VU draws` (`region_rule_draws`, the fixture's) at both
  settings, and a fixture whose drops the camera rule draws must change SCENE at one setting at
  least. 2. `--region-stats` under the camera rule at the Original preset 1x and Enhanced 1x, at the
  frame's aspect: the frame line's drawn (strip plus drawn by the camera rule), dropped and rescued
  counts the same in both presets, and `drawn by the camera rule N` (`camera_drawn_tris`) as the
  list line declares (at least 1 on every fixture: the facing floor and card). A fixture no setting
  checked fails; no device: SKIP (77). TIMEOUT 3600 (`rd_region_camera_ab`).
- `rd_plain_camera_ab.cmake` (issue 123's right wall; [VU1_PROGRAMS.md](VU1_PROGRAMS.md#the-camera-rule),
  [DIVERGENCES.md](DIVERGENCES.md) VD-21 and VD-29; `port/render/rd_plain_camera.cmake`): the
  camera rule for static meshes and grids on a device that keeps the VU plain set, on the
  fixtures of `port/render/test/fixtures/lists/plain_camera.txt` (the five `@scene drops`
  fixtures of `lists/wide.txt`, each drawing 16 to 50 skinned commands) at their own aspect, all
  under `ICO_RD_VU_PLAIN=row ICO_VK_FAKE_NO_PREPASS=1` (lavapipe on the plain set with the device
  table's row's drops, every VU draw through the plain program entries, as on the issue 123
  tablet). 1. `tools/region_camera_report.py` at the Original preset 1x and Enhanced 2x with
  `--feedback-off`, as `rd_region_camera_ab`: every SCENE pixel the camera rule changes against
  `region_rule = ps2` there lies in the CPU oracle's mask, which on the device's plain set holds no
  skinned triangle (`port/render/tools/rd_replay_region.c`, `rd__plain_keeps_drops`; the plain
  modules' rule: no card test, no tick re-test), so a changed skinned pixel fails. 2. The path ran:
  each camera replay's start line `rd: region rule: the camera decides for static meshes on this
  device's plain set; skinned draws keep the PS2's drops (issue 163); ...`, the stand-in's line
  `rd: VU shaders: ICO_RD_VU_PLAIN=row: ...`, `region_rule_draws`, and `--stats`' `stats: plain
  set: N static and grid draws by the camera rule, K skinned draws kept the PS2's drops` with N at
  least 1 and at most the camera rule's draws (which count the particles too) and K at least 1;
  `--region-stats` under the camera rule shows `camera_drawn_tris` as the list line declares, and
  a fixture whose oracle draws one must change SCENE at a setting. 3. `region_rule = ps2` on the
  row is the old flags': each fixture at both settings with `--pass-dump` under `ICO_RD_VU_PLAIN=row
  ICO_RD_REGION_RULE=ps2` and under `ICO_RD_VU_PLAIN=1 ICO_RD_VU_BESIDE=0 ICO_RD_REGION_RULE=ps2`
  (the plain set with every drop kept and no side band: the draw flags the row's draws had before), every
  target byte for byte; the first's start line `... dropped, with no side bands on this device's
  plain set (issue 163))` and its `stats: plain set: 0 static and grid draws ..., K skinned draws
  kept` (K at least 1). A fixture no setting checked fails; no device: SKIP (77). TIMEOUT 3600
  (`rd_plain_camera_ab`). The CPU half is `rd_plain_camera` (`test/rd_plain_camera_test.c`: the
  decision over every device, rule and draw; the counts and the attempt ledger's row, its states
  and block words; the 10 s line's words, empty without counts or replays, cut in a short buffer;
  the start line's words).
- `rd_sideband_ab.cmake` (issue 29; [VU1_PROGRAMS.md](VU1_PROGRAMS.md#the-region-rule), step 7):
  under the PS2's region rule (`ICO_RD_REGION_RULE=ps2` on both replays: the side bands are its),
  the region rule's side bands against the PS2's drop on the committed fixtures of
  `port/render/test/fixtures/lists/wide.txt` (the list `rd_region_camera_ab` reads). Every fixture
  at its own aspect, Original 1x and Enhanced 2x: `rd_replay_tool --pass-dump` with
  `ICO_RD_VU_BESIDE=0` (every VU draw keeps the PS2's drop) and without (with `--stats`), both
  with `--nop` of the draws that sample a render target (`tools/region_camera_report.py
  --feedback-nops`, as `rd_region_camera_ab`'s `--feedback-off`: on `fx-drops-189` the composites
  of lists 3, 7 and 10 carried the side columns' change one level into the band's two edge
  columns, a reach the PS2's composites have as well; the side bands' rule is exact on SCENE's
  geometry), then
  `tools/cmp_dirs_band.py A B --gs-width W --band-files SCENE.png --fog-from-a`, W the replay's
  `frame W GS wide`: SCENE's centre 512 GS pixels (512 x scale texels) identical byte for byte, the
  side columns reported (changed pixels, largest channel difference, bounding box), and every side
  pixel B changes one A left at its fog colour (A's most common side-column colour); the other
  targets are reported, not held (the post effects read across the band's edge). At 4:3 the band is
  the frame, so the whole SCENE must be identical. The path ran: the side bands' replay's `side
  bands: N draws with cards` (`side_band_card_draws`) as the list line declares (at least 1 on the
  wide fixtures, 0 at 4:3, where the mode is off); `--region-stats` under the PS2's rule (CPU only,
  `--no-device`) shows the drops (`region_drops`) and the triangles drawn beside the picture
  (`beside_tris`: at least 1 on the wide fixtures, the floor facing the eye; 0 at 4:3), and a
  fixture with triangles beside the picture must change SCENE's side columns at one setting at
  least. A fixture no setting checked fails; no device: SKIP (77). TIMEOUT 3600; serial like
  `rd_region_stats` (`rd_sideband_ab`).
- `rd_sideband_cards.cmake` (issue 189; [VU1_PROGRAMS.md](VU1_PROGRAMS.md#the-region-rule), step
  7): the committed fixtures of `port/render/test/fixtures/lists/sideband_cards.txt`:
  `fx-cards-189`, the reporter's frame near stage 32's exit (GS 624x448 at 16:10) made with
  `@scene cards`, whose only triangles the region rule drops are its two cards (a band across the
  picture's middle with every corner beyond the GS window, one facing the eye, one away; the
  reporter's own frame had three mist-quad cards). The list line gives the counts a run shows:
  `ps2drops=580 cameradrawn=476 camerakept=104`. At Original 4:3, Enhanced 4:3 2x, Enhanced 16:10
  1x and the reporter's settings (Enhanced 16:10 at 1920x1200, full height, Full pixel):
  `rd_replay_tool --pass-dump` with `ICO_RD_VU_BESIDE=0` and with the side bands, every target and
  the present byte for byte the same (a card keeps the drop beside the picture); `--stats`'s `side
  bands: N draws with cards` at least 1; `--region-stats`'s frame line `drop 580 (behind-eye 0,
  out-of-box 0, card 580; ...)` and `beside 0 (behind-eye 0, out-of-box 0, card 0)`; and on the two
  16:10 presents `tools/band_seam.py` (the mean luminance step across each edge of the picture,
  outside less inside, the edge's own column left out) within 1.5 levels, all of it under
  `ICO_RD_REGION_RULE=ps2`. Then the camera rule at each setting: `--pass-dump --stats
  --region-stats` with `ICO_RD_REGION_RULE=camera`, the frame line `drop 104 (behind-eye 0,
  out-of-box 0, card 104; ...)` and `drawn by the camera rule 476 (behind-eye 0, out-of-box 0, card
  476)` (the facing card drawn over the whole frame, the other's back faces kept), `--stats`'s
  `region rule: the camera's: N VU draws` with N at least 1, and on the 16:10 presents
  `band_seam.py` within 1.5 levels again. No device: SKIP. TIMEOUT 900 (`rd_sideband_cards`).
- `rd_vumerge_ab_pixel`, `rd_vufuse_ab_pixel` and `rd_vustage_ab_pixel`: the two scripts above and
  `rd_vustage_ab.cmake` on the frames `rd_pixel`
  leaves (fixture `rd_dump`; the list `rd_pixel_vu_dumps.txt` in the build folder):
  `rd_pixel_vu.rddump` (the VU seams' S4 at Original 1x: 64 code-32 draws of one prelit mesh
  under one state, a matrix each, which the merge joins), `rd_pixel_vu36.rddump` (S3's first
  case: a code-36 strip whose first triangle is cut and whose second is kicked) and
  `rd_pixel_frame.rddump` (no VU draw). Every machine has these, so unlike the two above they do
  not skip; the 16:9 and phone settings skip for the 4:3 frames by design. CI's Direct3D 11 job
  runs the same on WARP ([below](TESTING.md#the-render-suite-on-direct3d-11-warp)).
- `rd_vumerge_fallback.cmake` (ctest `rd_vumerge_fallback`, fixture `rd_dump`): `rd_replay_tool`
  on `rd_pixel_vu.rddump` with `--time 3` under `ICO_RD_BLEND=fixed`, with the merge, with
  `ICO_RD_VU_MERGE=0` and with `ICO_RD_FAKE_MERGE_FAIL=1` (the first pipeline made with a merge
  build kept as failed): the faked run logs one failure line naming the merge build and once
  `rd: VU merge: off: the driver could not compile <build> (<backend>); one GPU draw a VU draw
  from here`, and its timed replays draw what `ICO_RD_VU_MERGE=0` draws, more than the merge
  (`rd_replay_vu.c` `rd__vu_merge_fallback`).
- `rd_store_plan_test.c` to `rd_glow_light_ab.cmake` (the store plan, the pass cuts, the late pass, the lamps, the glow and shadow families, the pacing tests): [TESTING_PROGRAMS_RENDER_2.md](TESTING_PROGRAMS_RENDER_2.md).
- `rd_dst_usage_test.c`: the blend policy's footprint: by default only the fixed-function blend
  exists (`g_rd.dstModes` OFF, no destination-read layout, shader twin or target usage, no
  readable pass, both exact modes refused); with `ICO_RD_BLEND=attachment` only that mode's
  layout, twins and `SCENE` usage, and a start-up set that grows when the mode is switched on
  (`rd_dst_usage`; 77 without a Vulkan device).
- `rd_crack_test.c` with `rd_crack.cmake`: the crack filler above 1x
  ([RENDER_POST.md](RENDER_POST.md#crack-filling-above-1x)). A 640 x 448 frame under Enhanced, two flat
  triangles sharing a long diagonal edge, the second one's edge one 12.4 step (1/16 GS pixel) to
  the right, two sprites 1.5 GS pixels apart, below them a concave fold (two strips whose depth
  falls steeply towards their shared line) and the fog, replayed with the filler off and then
  as the environment has it, SCENE read back: at 2x, 4x and 1800 x 1080 texels (2.8125 x 2.41;
  `rd_crack`, `rd_crack_4x`, `rd_crack_frac`) the edge shows texels of the clear's fog without
  the filler and none with it, each filled texel the colour of a drawn texel within the reach on
  its row or column after the fog (the fill drawn after lists 4-6) and its depth unchanged, the slit keeps every texel of the clear's fog, nothing
  the first replay drew changes (the fold among it), one fill pass is drawn and its count equals
  the texels changed; with `backdrop` (`rd_crack_backdrop`, `rd_crack_backdrop_4x`,
  `rd_crack_backdrop_frac`) a far plane writes Z over the frame first and the two triangles lie
  near each other in depth, so the cracks hold the plane's depth and colour and are filled the
  same (the discontinuity form) while the slit keeps the plane;
  Where the reach is 1 on both axes (`rd_crack`, `rd_crack_backdrop`, the 2x cases and their `_gl` twins) the
  frame is also replayed with the general shader (`rd__crack_fill_force_general`): every byte of colour and
  depth and the count are the reach-1 shader's (`crack_fill1_ps`), and the `rd: crack fill: the reach-1 shader`
  line is matched (`EXPECT2`).
  Wherever the filler draws (every mode but MSAA), `checkWork` runs the crack fill's swap self-test
  (`rd__crack_swap_selftest`: passed) and replays the frame with the swap and the early leave forced
  on and forced off (`rd__crack_swap_force`, `rd__crack_tap2_force`): SCENE's colour and depth byte
  for byte against each other and the first replay, the same render passes, fill passes and count,
  one snapshot by the swap (none where the late pass holds the fill: copied, `crackSwapCopied`), one
  early-leave draw where the general shader draws at a reach of at most 2 (`crackTap2`); at a reach of
  1 on both axes the general shader forced with both on, the same bytes and one early-leave draw.
  at 1x, under Original, under MSAA4 and with `ICO_RD_CRACK_FILL=0` (`rd_crack_1x`,
  `rd_crack_original`, `rd_crack_msaa`, `rd_crack_off`) no fill pass and the same bytes (under
  MSAA4 the frame has no shadow, so the epoch is still open at the fog and the skip line says so); under
  MSAA4 the frame is replayed again without anti-aliasing and the filler: along the edge the
  MSAA4 picture holds at most 5 % of its texels with the clear's depth (colours without a depth
  readback) and the slit keeps the clear's fog on every texel; the same
  2x run on the depth copy, the buffer path, D24S8 (no depth readback: colours only) and the
  two-pass blend (`rd_crack_depth_copy`, `rd_crack_buffer`, `rd_crack_d24s8`, `rd_crack_nodual`).
  Under the MoltenVK report (`ICO_VK_FAKE_LIMITS=moltenvk`, a tile-based profile) `rd_crack_tiler`
  and `rd_crack_tiler_on` (`ICO_RD_CRACK_FILL=1`) find the filler on by default, as on every
  class (the old `off on this tile-based GPU` line denied). `rd_crack_tiler_fold` (`rd_crack_test
  2 fold`, 77 without local read; the name is the old fold's) checks the fog's local read: one fill,
  drawn after lists 4-6 (`RdCrackCounts.late`), the fog by the local read in the same replay
  (`fogLocalDraws`), one render pass more than without the filler besides the count's (the fill's
  own: nothing breaks the scene pass at the fog), and SCENE's colour and depth byte-identical to a
  replay on the depth copy path; `rd_crack_tiler_fold_mali` the same under
  `ICO_VK_FAKE_LIMITS=mali` with `ICO_RD_FOG_PATH=local`. Both deny the old state line's `drawn
  inside the scene pass with the local fog`. The fill's place under the MoltenVK report:
  `rd_crack_glow` (`rd_crack_test 2 glow`) adds the glow's `cleanUpFB` after the fog (list 7: two
  untextured sprites into SCENE, Cs * As + Cd with RGBAQ 0, 0, 0, 0 under Z ALWAYS, then alpha 192
  at Z 1 under Z GEQUAL), so the fill is drawn after them with RGB alone (`RdCrackCounts.afterAlpha`
  1; the filled texel's RGB its neighbour's, its alpha `cleanUpFB`'s); `rd_crack_aura` (`2 aura`)
  adds the aura's paste (list 8: one colour into WORK0 by a sprite, then WORK0 over SCENE through
  (Cs - Cd) * As + Cd at As 32), so the fill is the first draw of the paste's pass (`pasted` 1, no
  fill pass of its own). Each replays the frame with the place pinned to the start of list 7
  (`rd__crack_fill_set_place(1)`): SCENE's colour and depth the same bytes, one fill pass there,
  and two render passes fewer (glow, on the fog's local read; at least one otherwise) or one (aura)
  with the place; the once lines are matched (`EXPECT2`), and `rd_crack_aura` denies the line that
  says the paste could not take the fill.
  Each run's `rd: crack fill:` state line is matched (`-DEXPECT`, `-DEXPECT2`; `-DDENY` must not
  match); `rd_replay_tool_crack` runs the tool on `rd_pixel`'s dump with `--enhanced --resolution
  2x --stats --no-crack-fill` and matches `crack fill: off (the replay tool's --no-crack-fill)`
  and the `stats: crack fill off: 0 passes, 0 pixels filled` line. `rd_crack_resolved_msaa2` and
  `rd_crack_resolved_msaa4` run the tool on the corpus room's fixture `fx-lightning-0300`
  ([TESTING_FIXTURES.md](TESTING_FIXTURES.md), expanded by the script) with `--enhanced
  --resolution 2x --aa msaa2|msaa4 --stats`: its MSAA epoch closes at the shadow count's pass in
  list 3, before the fog, so the filler draws on the resolved picture: the state line ends `(drawn
  after the MSAA resolve)`, the stats line reads `crack fill on: 1 passes, M pixels filled` with M
  above 0, no replay left unfilled, `1 fills after lists 4-6` and `1 fills after the MSAA resolve`, and no `not drawn` line;
  the fixture's declared `crack_pixels` and `crack_msaa_fills` (the path ran: the cracks are where
  the generated geometry leaves gaps)
  `rd_crack_model` runs the tool on the title's fixture `fx-title-0300` with `--enhanced
  --resolution 2x --stats --crack-model 2x`: the model's first line with VU draws and triangles
  above 0 (the path ran), its unsnapped line, and the fixture's declared `crack_pixels` from the
  GPU's fill in the same run
  (`-DNEED=rd: msaa: N samples`: SKIP where the device does
  not offer the count, which it then draws as off: lavapipe offers 4 only)
  ([MSAA.md](MSAA.md#the-crack-filler-after-the-resolve)).
- `rd_crt_test.c`: the CRT filter's options and its shader (`rd_crt`, `rd_crt_fixed`); downsampling
  changes no byte under the filter (`checkOff`); the colour adjustment before the filter
  (`checkTone`): every mode at both sizes with the four rows at 50 is the recorded hash (on
  llvmpipe; elsewhere the present with the rows at 0), Scanlines at saturation 1 greys a flat
  (150, 130, 110) to within a level a channel over the box (and keeps its hue at 50), the box's
  mean luma grows with brightness and with gamma (1 < 50 < 100), contrast 1 cuts the luma's
  spread along a row to under a quarter, and with the filter off a moved row changes the plain
  present.
- `rd_debug_test.c`: `debug.c` on the host, recorded (`rd_debug`); with the game variants' bind
  (`debug_VariableInit` hands `ico_variants_bind_debug` the five switches and `debug_MenuOpen`)
  and the menu opened through that opener drawn on each of three ticks with no pad (title and bug
  list), nothing while closed, Triangle closing it; the rows on every disc (`checkMenuRows`: 27 on
  the European family, the USA disc's and the August 2001 preview's own 26 with Tsuresari Time Zero
  and no Hint Start, the June 2001 demo's own 25, the separator line and Tsuresari Time Zero; Up from
  the first row then Circle runs Tsuresari Time Zero on each disc, and on the demo the cursor steps
  over the line both ways); Debug Mode's switches and option file on every disc (`checkModeRows`).
- `rd_display_change_test.c`: a display change while the game runs (`rd_display_change`, and
  `rd_display_change_gl`): a frame of VU meshes under linear filters, strips, sprites and the
  reduction; a fresh start at Original (1x), then a second start at Original with the start-up
  set, switched to Enhanced at an output whose box gives a fractional scale and back to Original.
  At each state two frames are recorded and replayed: neither replay makes a pipeline
  (`RdPerfRecord.pipelineCreates` 0, `rd__pipeline_count` unchanged after the frame's
  `rd_begin_frame`), the switch to Enhanced makes the no-planes twins at its `rd_begin_frame` and
  its second replay draws VU passes through `vu_np_ps` (where the twin is loaded and the blend is
  fixed-function), and back at Original the second replay's draws, render passes, pipeline binds,
  blur folds, glow passes, no-planes passes, above-1x draws and crack fill passes are the fresh
  start's and DISPLAY is the fresh start's, byte for byte
  ([DISPLAY.md](DISPLAY.md#video-options-and-presets), run-time changes). The switch runs with the
  renderer's own thread on (not on OpenGL) and a display progress function that presents a blank
  frame as the window's screen does: every call of it is on the test's thread, none inside a
  render-thread job, and it is called when the change made pipelines; `rhi_call_guard_settle`
  makes a busy guard's wait. The window's half (the
  present allowance started again) has no test: the window is not run in the tests.
- `rd_display_change_2x_test.c`: a live switch from Original 1x to Enhanced at a whole 2x
  (`rd_display_change_2x`, `_legacy` with `ICO_VK_LEGACY_PASSES=1`: a Vulkan 1.3 device with its
  passes as `VkRenderPass` objects, the Intel driver row's path; `_vk11` with `ICO_VK_FAKE_API=1.1`,
  label `vk11`; `_sinks` with `ICO_VK_LEGACY_PASSES=1` and `ICO_VK_SUBPASS_READ=1`, where the store
  passes begin on their two throwaway targets, `RhiLimits.storePassTarget`; the other three without
  an attachment, no target made, `ICO_TEST_SINK_WANT` naming which), the case of the issue 123 report's Intel HD 530 crash inside `vkCmdBeginRendering`
  ([RHI.md](RHI.md#vulkan), **Render passes**). The frame: VU meshes through the vertex pre-pass
  with its record stored by the vertex shaders (`ICO_RD_VU_PREPASS=1`, `ICO_RD_VU_RECORD=stores`),
  triangles writing the alpha and a DATE-tested sprite, the shadow count (reset, volume, resolve),
  the fog over SCENE's depth, UI sprites and the reduction. With the renderer's own thread: three
  frames at 1x after the start-up set, then the switch (scene scale 2, output 960x720) and eight
  frames. After the switch at least two replays are recorded, the scene is 2x2, and each part is
  drawn (pre-pass passes, a DATE snapshot or stencil draw, a shadow count resolve, a crack fill
  pass; none of the last at 1x); where the record is stored by the vertex shaders every store pass
  began on the throwaway targets where they are wanted (`rd_vu_rec_sink.h`, none without them; the
  two targets made and distinct), else without an attachment with no target made, and the barriers that held later vertex work behind fragment work after the switch
  are printed (`2x: N barriers holding ...`, `RhiStats.fragmentHolds`); the render pass breadcrumb
  (`rhi_pass_crumb.h`) names the last pass ended, with a pass ring marker and the path asked, every
  target with a view; under the validation layer no validation error from the first frame to the
  end. 77 without a Vulkan device.
- `rd_set_resume_test.c`: the start-up set resumed after a low-memory stop (`rd_set_resume`; issue
  123, `rd_set_pipeline_resume`, `rd_pipeline_set_stop`; [PIPELINES.md](PIPELINES.md#stop-and-resume)):
  each start a fresh `rd_init` at Original with a low-memory function that says yes after the
  set's first batch. The whole set stops past its first key in a batch of 32 (1 to 32 made, the
  rest on first use, the stop's words kept); resumed there with batch 0 (half: 16) and the keys
  before the place made after the rest, the progress counts the whole set and the stop's place
  moves on in the set's own order; resumed in batches of 8 with the keys before it left to the
  cache, the progress counts the rest only and the stop lands past the place; a place past the
  set's end starts from its first key, a batch of 2 is made 4; the whole set with no stop reports
  none. 77 without a device. The window's half (the activity file's line across starts) is
  `diag_test`'s and `pipe_resume_test`'s.
- `rd_filter_test.c`: the model viewer's draw filter on synthetic keys (`rd_filter`).
- `rd_icon_pass_test.c`: the title's icon pass (`rd_set_icon_pass`) recorded without a device: on,
  the UI and full-frame screen prims (also a world prim drawn as UI space) and the deferred text are
  not recorded while the world draws are, and both copies of the frame head clear to the pass's
  colour over the flip's (also when the flip sends no clear, and when the pass comes on inside the
  open frame); off again, a frame byte-identical (every list's commands and the payload) to one
  recorded with the pass never on, and no clear without one from the flip; on, the fog, a flare
  sprite and the motion blur (`rd_post`) record nothing and are counted as three post effects, the
  fade's full-frame sprite is counted as a screen prim, and the reduction's two sprites are recorded;
  off, the same calls record their commands; the kinds `rd__icon_pass_drops_post` leaves out
  (`rd_icon_pass`).
- `rd_icon_hold_test.c`: the title's picture held on screen during the icon capture
  (`rd_icon_hold`, `rd_icon_hold.h`): the rule `rd__icon_hold_tainted` (no pass, frames before it,
  the pass's frames while on and after its off, a blend with its last, the frames past it); on a
  Vulkan device (77 without one), frames drawn into DISPLAY and presented to a 1024 x 768 output in
  the Original preset: a pass frame with no hold presents as drawn; with the hold on and a title
  frame presented (`rd_icon_hold_ready` only then) both pass frames (black, then white clear)
  present the title frame's picture byte for byte while the state picture armed in the first
  (`rd_capture_shot`) is the pass frame's own picture, the next title frame past the pass presents
  live, and after the release too; the hold and the pass on with no present between present black;
  a pass frame with the game's fade sprite over it (`RD_POST_FADE`, a full-frame lerp of the
  title's pale colour) presents the letter alone byte for byte under the pass and the fade without it;
  no validation errors (`rd_icon_hold`, and `rd_icon_hold_gl` on OpenGL).
- `rd_fog_ro_narrow_ab.cmake` (`rd_fog_ro_narrow_ab`; `rd_fog_early.cmake`): the fog's depth read in
  place by the narrowed tests ([RENDER_PERF_2.md](RENDER_PERF_2.md#two-of-its-tests-judged-as-the-draw-is-drawn))
  on `fx-lightning-0300` at the Pixel 4 XL's Enhanced window under the tile fakes without the local
  read, fog early on, `ICO_RD_FOG_RO=wide` (today's tests) against `=1`, `--repeat 2`, the presented
  picture: the same bytes, the same draws, no more passes, a copy fewer; arm 0 by a copy for `a
  stencil write`, arm 1 held with the narrowed tests' line; no Z-writing pass planned inside the
  read-only pass and no draw meeting it. About 43 s on lavapipe. Its CPU cases are in `rd_fog_ro`.
- `rd_fog_ztest_test.c` (`rd_fog_ztest`; `rd_fog_ztest.cmake`): the fog's Z test by the depth test's
  pure parts ([RENDER_PERF_4.md](RENDER_PERF_4.md#the-fog-by-the-depth-test)): the switch's words; the
  gate (`fog_straight_ps`'s key in the early form, held or here, with the two-pass build's bit, taken;
  the fog in its own pass refused as not bound; `fog_lut_ps`'s and the local read's keys, no depth
  bound, a test or write in the key, a stencil, MSAA, a destination read, Z GREATER or ALWAYS refused
  as the key); the twin (its slot, GEQUAL, GREATER sabotaged, every other field kept); a C mirror of
  the depth test GEQUAL at `gs_z_to_depth` of the sprite's Z against `fog_straight_ps`'s `ds >= d`
  and its Z bound over 2,000,000 depths (the top band, the sprite's own depth and its neighbours,
  sprite Zs past 0xFFFF0000): the same verdict and Z everywhere, GREATER apart at the equal depths
  alone; the shader's text (the `FOG_ZTEST` arm without a discard, `z = min(z, zs)` kept, two builds
  registered with `FOG_ZTEST=1`); the 10 s line's words, the entry's name; without a device and not
  asked (the default) the draw left as it is, uncounted, and no key of it in the start-up set; asked
  by the bench's row the draw left as it is and counted as kept for its self-test; the default off
  (`RD_FOG_ZTEST_DEFAULT` 0) and the start's state line off by the build's default with its self-test
  not run (stderr into the log its argument names).
- `rd_fog_ztest_ab.cmake` (`rd_fog_ztest_ab`, `rd_fog_ztest_sabotage`, `rd_fog_ztest_default`;
  `rd_fog_ztest.cmake`):
  `fx-lightning-0300` at a 960x672 window, full height (1.5x the GS frame: above 1x as
  on the Pixel 4 XL, a seventh of its Enhanced texels) under the tile fakes without the local read
  (`p4xl`) and the same without dual-source blending (`nodual`), fog early and `fog_straight_ps` on in
  both arms, `ICO_RD_FOG_ZTEST=0` against `=1`, `--pass-dump --repeat 2`: every target the same bytes,
  the same draws, passes and fogs seen, arm 0 off with none by the depth test, arm 1 on, passed and
  some fogs drawn by it (the path ran); `_sabotage` (`p4xl`): refused with the form drawn in its
  check, none drawn by it in play, the same bytes; `_default` (`p4xl`, no word set, the game's
  start-up checks by `--game-selftests`): the state line off by the build's default with its
  self-test not run, no self-test line, none drawn or counted by it, while `fog_straight_ps` draws
  the fog. About 3 s a run on lavapipe (two replays of one frame an arm and setting):
  `rd_fog_ztest_ab` four runs, `_sabotage` two, `_default` one, each under 20 s.
- `rd_fog_selftest_test.c` with `rd_fog_selftest.cmake`: the fog's self-test and probe (its first
  run's twelve self-test names to `rd_set_selftest_fn` in order, issue 215); its log line
  matched for each path (`<path>/<path after>` and `-DFOG_PATH_AFTER`: another path at the
  second size), MSAA counts, odd widths and [Full pixel](ARCHITECTURE.md#terms)
  (`rd_fog_selftest*`; the local read's first under `ICO_RD_FOG_PATH=local`,
  `rd_fog_selftest_local`). With `rd_date_selftest.cmake` and `ICO_RD_DATE_PATH=stencil`, DATE's
  self-test, which the fog's first run runs first: `DATE: stencil path (self-test: stencil ok 5,
  snapshot ok 5)` matched once (`rd_date_selftest`; the fifth sample a DATM 1 command's own
  overlap, the alpha before the draw), and under `ICO_RD_UBER=on` `DATE: colour read path
  (self-test: colour read ok 5, stencil ok 5, snapshot ok 5)` (`rd_date_selftest_uber`: the
  colour read's fifth sample the GS's per-primitive one). The failure paths, under
  `ICO_VK_FAKE_LIMITS=moltenvk` (the profile's Apple row: `fogLocal` and `dateStencil` the
  profile's own, not `[dev]`'s): with `ICO_RD_DATE_SABOTAGE=1`, `DATE: snapshot path (self-test:
  stencil fail ...` and `profile: DATE stencil off (self-test)` (`rd_date_selftest_sabotage`);
  with `ICO_RD_FOG_SABOTAGE=local`, `local fail N, copy ok N`, the copy taken at the first size,
  the depth read in place at the next (the tile-based order without the local read, in place
  first: `inplace ok N, copy not tried`) and `profile: fog local off (self-test)`
  (`rd_fog_selftest_local_sabotage`). On the Vulkan
  `VkRenderPass` path's subpass read ([RHI.md](RHI.md#local-read); `test/rd_date_subpass.cmake`):
  each with `ICO_VK_SUBPASS_READ=1` (the read forced on without its probe):
  `rd_date_selftest_vk11` (`ICO_VK_FAKE_API=1.1`) and `_vk10` (`=1.0`, all-static pipelines) with
  `ICO_RD_DATE_PATH=stencil`, stencil and snapshot ok 5 and the lines `render passes: the subpass
  read: ...` and `local read yes (the subpass read: ...)`; `rd_date_selftest_tiler_vk11` under
  `ICO_VK_FAKE_LIMITS=moltenvk` at 1.1, the stencil path the profile's own and `fog local off` (on
  that class with dynamic rendering it is on); `rd_date_selftest_sabotage_vk11`, the same with
  `ICO_RD_DATE_SABOTAGE=1`: the stencil fails and `profile: DATE stencil off (self-test)`; and
  `rd_date_subpass_ab` (`test/rd_date_subpass_ab.cmake`, the fixtures of
  `test/fixtures/lists/date_subpass.txt`, [TESTING_FIXTURES.md](TESTING_FIXTURES.md), issue 179's
  Mali frame first; the path ran: each fixture's declared `date_stencil_draws` through the bit and
  `date_snapshots` on the snapshot run): each frame through the bit and
  through the snapshot on that 1.1 tile-based profile with `--pass-dump` (the stencil run with the
  read on, the snapshot run with it off, as shipped), every named target byte for byte, no DATE
  snapshot and fewer passes through the bit where the snapshot run drew some, no validation error;
  `rd_pixel_vk11_subpass`, `rd_pixel` on the 1.1 profile with the read on: its DATE stencil case
  runs (`DATE stencil: skipped` fails it) and equals the snapshot's (labels vk11, vk10). Both scripts take
  `-DEXTRA` and `-DEXTRA2`, regexes that must each match the log at least once. With
  `rd_shadow_selftest.cmake`, the shadow count's self-test, which the fog's first run and its run
  at the second scene size run: every `shadow count: one draw (self-test: equal to the seven draws
  over WxH, 142 band centres ok)` line matched, at least one, and the line saying how the stencil
  is read, `four texels a gather, equal to the seven draws byte for byte` or `a texel a load, as
  the gathers' count ...` (`rd_shadow_selftest`; `rd_shadow_selftest_cropped` and
  `rd_shadow_selftest_wide` the same lines at 624 wide with the display at 16:10, exact 614.40, and
  at 2048 with 48:9, through `-DARGS` and the tool's aspect argument); with
  `ICO_RD_SHADOW_SABOTAGE=1`, `shadow count: seven draws (self-test: one draw differs ...)` and
  `profile: shadow count one draw off (self-test)` (`rd_shadow_selftest_sabotage`); both with
  `_gl` twins. The desktop's
  local-read probe after the first self-tests (`ICO_RD_LOCAL_PROBE=1`, lavapipe being the desktop
  class with local read): with `ICO_RD_LOCAL_PROBE_SABOTAGE=fast` the local reads kept, the fog
  local at both sizes and `profile: local read on the desktop: kept (probe x vs y ms)`
  (`rd_local_probe_kept`); with `slow` turned off, `DATE stencil off (probe)`, every target made
  again and the fog in place at both sizes (`rd_local_probe_off`)
  ([WORK_BUFFERS.md](WORK_BUFFERS.md#the-desktops-local-read-and-its-probe)).
- `rd_local_probe_test.c`: the local-read probe's verdict on synthetic times, no device: kept up to
  5 % slower, off above, kept with a time missing (`rd_local_probe_rule`).
- `rd_subpass_probe_test.c` (`rd_subpass_probe.cmake`): the subpass read's probe rule
  (`rd__subpass_probe_keep`) on synthetic least times, no device: kept with the read's frame up to 5 %
  above the snapshot's and the shaped plain pass up to the larger of 5 % and the twin's own spread
  above the twin's, the read judged first, a time missing (0, negative, NaN, infinite) untimed; the
  after-self-test hook doing nothing without a renderer (`rd_subpass_probe_rule`). On lavapipe
  (`test/rd_subpass_probe.cmake` through `rd_fog_selftest_test`, `ICO_VK_FAKE_API=1.1`,
  `ICO_VK_FAKE_LIMITS=moltenvk`, Arm's class by `ICO_VK_FAKE_VENDOR=0x13B5`, off by default this
  release, with the tests' switch over it, `ICO_VK_SUBPASS_PROBE_CLASS=1`, the verdict file named by `ICO_VK_SUBPASS_VERDICT` and absent at the
  start, so the first run is the probe's start, then a second run decided by the file):
  `rd_subpass_probe_kept` (`ICO_RD_SUBPASS_PROBE_SABOTAGE=fast`: `subpass read: kept (probe: the
  read X vs the snapshot Y ms, a plain pass Z vs W ms without the shape)`, the file `kept: probe:
  ...`, the second run `kept by the probe of an earlier start (probe: ...` and no probe),
  `rd_subpass_probe_refused` (`slow`: `refused (probe: the read slower, ...`, `profile: DATE stencil
  off (probe)`, the second run off `refused by the probe of an earlier start`),
  `rd_subpass_probe_plain` (`plain`: `refused (probe: a plain pass slower with the shape, ...`),
  `rd_subpass_probe_selftest` (`ICO_RD_DATE_SABOTAGE=1`: `refused (DATE's self-test on the read:
  stencil fail ...`), `rd_subpass_probe_end` (`end`: the first run ends inside the probe with exit 86
  and the file `probing`, the second off `refused for good: the start that probed it ended before
  its verdict` and the file so rewritten); no validation error in any run (label vk11).
  `rd_subpass_ab` (`test/rd_subpass_ab.cmake`): the read on against off byte for byte over the
  fixtures of `test/fixtures/lists/subpass.txt` ([TESTING_FIXTURES.md](TESTING_FIXTURES.md); each
  line a fixture and its profiles), at issue 179's setting under the Arm fakes
  (`ICO_VK_FAKE_LIMITS=mali`, `ICO_VK_FAKE_VENDOR=0x13B5`, `ICO_VK_FAKE_NO_DUAL=1`,
  `ICO_RD_VU_RECORD=compute`, 21:9) and at the Pixel's under the MoltenVK fakes, both at
  `ICO_VK_FAKE_API=1.1`: every target the same, no DATE snapshot with the read on and the passes fewer
  by at least the off run's snapshots; the path ran: each fixture's declared `date_stencil_draws`
  on the on run and `date_snapshots` on the off run (the window with no volume, `nodate` in the
  list, draws no DATE either way and is checked for that); a listed fixture that is absent fails
  (label vk11).
- `rd_fog_test.c`: the depth fog of `fog_DrawFog` on the CPU and on the device, every depth path
  (`rd_fog`, `rd_fog_*`; the local read from the start in `rd_fog_local`, the other paths' replays
  the same bytes); at 2x a depth ramp's fog alpha equals the above-1x formula (the table
  interpolated, the ordered dither) texel for texel, and the 1x cases count no above-1x draw
  (`checkRamp`); case j (`checkJitter`, issue 203): a flat quad at a Z between two differing table
  entries at a fraction whose dither has period 8 in both axes at it and one below (chosen on the
  CPU by `jitterFixtureOk` with `a1x_fog` over the Bayer sheet: a fraction near 1/2 gives a
  checkerboard that shifts of 2 and 4 cells leave as it was), fogged at 2x with the scene
  jittered by 0, 0 (SCENE byte for byte as without a jitter) and by real jitters (0.25, 0), (0.125, 0), (-0.25, 0) and (0, 0.25): every interior texel is the
  0, 0 picture's 4, 2, -4 texels over in x and 4 down, its alpha the formula's at that cell (the
  dither's phase moves by the jitter in sixteenths of a texel), and the 0, 0 pattern differs from
  itself moved 2 and 4 texels; the outer columns' probe: its count of GS Z 0 rows on D32F and D24 words, the texel
  each GS column is read at (1x, 2.8125x, and Full pixel's window with GS column 0 left out) and
  the line of the first 8 and last 8 GS columns on the CPU with each of the places those columns
  go (open, cropped, closed at 512 and at a wide 832, Full pixel's window with its `-` columns:
  `checkEdgeLine`), then with Full pixel on at 4:3 the cells' scene, two cells left at Z 0 at the
  frame's edges, gives 32 rows in each of the 16 columns and the left's run (`checkEdgeProbe`; on
  Vulkan and OpenGL, which copy a region of a depth to a buffer, else only on the buffer path), and
  with it off a line, if one was logged, says the border is closed.
- `rd_gsbase_test.c`: `GsBase.c`'s host path driving a synthetic scene (`rd_gsbase`; Stage
  Setting's rows on every disc, `checkStageSettingRows`: the European family's 11, the 2001 discs'
  own 6, a grey separator line the cursor skips and UnLock Quit, drawn as
  `gsb_StageSettingRowLabel` lists them, UnLock Quit reading the lock file, loading the .ssb and
  writing the lock file, Load Settings reading the .ssb alone, and Other Settings' 17 rows on the
  USA disc ending Motion Blur, AntiLevel0, AntiLevel1 with Triangle's AntiLevel default 24; its post
  checks read SCENE back, so it draws list 11's last sprites whatever `ICO_RD_FADES_FOLD` says:
  the fold's DISPLAY is `rd_fades_fold`'s and `rd_fades_fold_ab`'s); photo mode's
  Deja vu draws the stage's sandstorm object once a frame with the vision's two nodes, gives back
  what it borrowed, adds no film grain, and draws nothing in stage 40, with the effect off or with
  photo mode closed (`checkDejaVeil`); its film reel on a row of `film_noise_l4.bga`'s shape: the
  first photo tick starts the row, each later tick runs it once on the filter's own frames, the
  game's frames and node records are the same after every tick and draw, the noise objects are
  drawn in model order before the veil with the evaluated nodes, their fade following the
  envelope's own frame tick by tick and wrapping at its length, nothing with the effect off, in
  stage 40 or with photo mode closed, the veil alone without the row (`checkDejaReel`; the
  evaluator there stands in for the game's). The wall test's flip hook on every disc's
  `gsb_UpdateGSSystem` copy, the check scripted: each flip passes `+0x380`'s translation, the stage
  and whether a game cut is pending since the flip before; a crossing marks the frame that flip
  closes (`RdCamera.cut` 2, `RD_SNAP_WALL` against the frame before), not the next;
  `gsb_ResetGSSystem` forgets the eye (`checkCameraWall`).
- `rd_reduce_float_test.c` (`rd_reduce_float`, `rd_reduce_float_sabotage`; `rd_reduce_hw.cmake`;
  [RENDER_PERF_2.md](RENDER_PERF_2.md#the-reductions-texel-function-in-float)): the reduction's
  texel function in float (`port/shaders/reduce_float.hlsli`) mirrored in C float against the uint
  form of `gs_math.hlsli`: one fold step for every source, texel, factor 0..128 and both roundings,
  MODULATE for every texel and tint, each step's factor against `gs_fold_applies`, 2^20 drawn
  chains with the edges, the body's choice (the identity's copy) and the switch's words; with
  `--sabotage` the float step's floor is made a rounding and the program must find a case that
  differs. CPU only.
- `rd_reduce_float_ab.cmake` (`rd_reduce_float_ab`, `rd_reduce_float_ab_sabotage`): the fixtures of
  `lists/reduce_float.txt` at the Pixel 4 XL's Enhanced window with the reduction's draw by its float
  bodies (`ICO_RD_REDUCE_FLOAT=1`) against today's entry (`=0`): the same draws and passes, the
  presented picture byte for byte, the self-test's pass line, a body named (the path ran); the sabotage twin
  draws every taken draw by the copy and a picture must differ.
- `rd_hold_test.c`: the paused scene's hold, its CPU half (`rd_hold`, no device;
  [RENDER.md](RENDER.md#the-paused-scenes-hold)): the change counters (a texture made, given the same
  texels and new ones, a rectangle of each, destroyed; a mesh made, morphed to the same stream and to
  another, destroyed: one change each, none for the same bytes), the lists key (another menu and the
  menu recorded first keep it; one scene colour word, one state command, one command more change it; a mesh draw's live mesh written again keeps it,
  the interpolation's scratch mesh rewritten with the same bytes keeps it and one byte of its stream,
  an index, a batch word, its tiles or the draw's payload changes it),
  the state key (a setting), the frame's rules (a plain frame, the aura's FEED128 carried, the motion
  blur's DISPLAY, list 11 under a Z test, reading WORK0 or drawn into WORK0, a keep frame) and
  `rd__hold_why` for every input; the copy while the scene moves (`rd__hold_motion_step` over
  recorded frames' keys: a still sequence copies at every picture, a moving one leaves 4 of 9 out
  and copies again once the key repeats, a picture without a key forgets); what moved the key
  (`rd__hold_moved_where`: another menu nothing, one colour word a command at the sprite's index, one
  command more list 0's length, parts over the cap not recorded); a picture shown again (a keep frame
  with no command) not counted as the pause's end, a keep frame with a command counted (the sabotage
  twin). `rd_hold_ab.cmake` (`rd_hold_ab`): the fixtures of
  `port/render/test/fixtures/lists/hold.txt` replayed with `--repeat 8`, every tick taken as paused
  (`ICO_RD_SCENE_HOLD=paused`) against `=0`, at the tablet's 3x path with and without the late pass
  and at Enhanced 2x 4:3: every target after the last tick, the last picture, and that picture under
  `ICO_RD_WORK_CLEAR=FF00FF`, byte for byte; a `held` fixture's run holds 3 pictures or more with its
  self-test `equal`, a `refused` one none with its reason counted. `rd_gles_hold_ab` and
  `rd_gl_hold_ab` (`rd_hold.cmake`, llvmpipe): the same script at `gles` (OpenGL ES 3.2 as the
  Pixel 4 XL's Qualcomm path, `ICO_GL_FAKE_VENDOR_ID=5143`: the local read, the fx plan, list 11's
  draws joined to the aura's paste pass, Enhanced 3x, Full height, Full pixel at 3040x1440: the
  targets and the work clear) and `gl` (desktop OpenGL, Enhanced 2x 4:3: the targets).
- `rd_still_test.c`: the still re-present's hash and decision (`rd_still`, no device): two ticks with
  the same sprites and a still camera hash the same at alpha 0.25, 0.5, 0.75 and 0.999 (the presenter's top), as a first and as
  a later present (the head copies are not in it); one colour word of the second tick, a sprite that
  moves, a moving camera and Motion blur: Smooth change or withhold it; `rd__reshow_why` for every
  input. The pictures: `rd_replay_tool DUMP out.png --interp 0.9 DUMP --interp-any --presents 3
  --present WxH` (a dump as its own tick before: nothing moves) writes the same PNGs with and without
  `ICO_RD_STILL_REPRESENT=0`, and its lines say which presents were `shown again`.
- `rd_traffic_ledger.cmake` (`rd_traffic_ledger`): the traffic ledger (`rd_replay_tool --traffic`,
  `port/rhi/rhi_ledger.h`; RENDER_PERF_3.md, "The traffic ledger") on the fixtures of
  `port/render/test/fixtures/lists/traffic_ledger.txt` (`fx-shadow-wide`) at the Pixel 4 XL's device fakes on the
  VkRenderPass path, Enhanced at 1280x960: a total line with 8 passes or more, list 0's pass on SCENE storing its colour
  and depth each with a reader named (not `none`), a stencil store read by the shadow count's sampling, a SCENE colour
  load read by a blend, the present's store presented. The path ran: those lines exist only where the ledger recorded
  the replay's passes and draws.
- `rd_replay_tool_still.cmake` (`rd_replay_tool_still`): the still re-present on the fixtures of
  `port/render/test/fixtures/lists/replay_still.txt` (the title's castle, `fx-boot-0200`), each as its own tick
  before, 4 presents at Enhanced 4:3 2x at 1280x960: presents 1 to 3 end `; shown again`, and all four pictures are the same bytes
  as with `ICO_RD_STILL_REPRESENT=0`. The path ran: those lines, and the list line's `draws>=1` on the run's `--stats`.
- `rd_replay_tool_glow_hold.cmake`: the glow held between ticks (`port/render/rd_glow_hold.c`)
  against its chain drawn at every present (`ICO_RD_GLOW_REDRAW=1`), on the fixtures of
  `port/render/test/fixtures/lists/glow_hold.txt` (the still case `fx-boot-0200`, the title's castle at 512 GS pixels with the sun's
  fans: the chain drawn whole; the moving case `fx-adreno-prev` then `fx-adreno`, two consecutive ticks, with
  `ICO_RD_CULL=off`: the generated lamps in the chain) at Enhanced 4:3 2x, `--presents 2` with
  `ICO_RD_STILL_REPRESENT=0` (every present rendered) (`rd_replay_tool_glow_hold`). The path ran:
  each fixture replayed alone at its case's setting shows its list line's `glow_chains>=1` and
  `glow_plan`. A still tick (the frame as its own tick before): the lines
  say `glow drawn (the tick's first present)` for present 0 and `glow held` (or, with the switch,
  `glow redrawn ([dev] glow_redraw)`) for present 1, and SCENE and the presented picture of both
  presents are the same bytes held and redrawn. A moving tick (the tick before, then the tick): present 0
  the same bytes both ways, and every pixel of present 1's SCENE that differs lies within 128
  texels of the glow's mask (WORK2 not at its fill level, either run's) (with Python and Pillow).
  `docs/port/evidence/perf/v2-ab.sh` is the A/B over more pairs (statistics, crops, the region
  at 32, 64 and 128 texels, lavapipe timings).
- `rd_replay_tool_save_blended.cmake`: the blended present's frame F12 saves
  (`rd_dump_blended_arm`) replays alone as drawn: `rd_replay_tool CUR --interp T PREV
  --save-blended B` writes the frame built between the two after its replay, `rd_replay_tool B`
  replays it without `--interp`, and SCENE and the presented picture (1280x960) are the same bytes
  as the `--interp` run's. `rd_replay_tool_save_blended`: the fixtures of
  `port/render/test/fixtures/lists/save_blended.txt` (`fx-gate-prev` then `fx-gate`, the main gate's two
  ticks) at alpha 0.5, Enhanced 4:3 2x; `rd_replay_tool_save_blended_163`: those of `save_blended_163.txt`
  (`fx-adreno-prev` then `fx-adreno`, a tablet's two ticks with the ticks' cameras) at issue 163's
  present alpha 0.999000013, 2x, full height, Full pixel. The path ran: the `--interp` run's
  `--stats` show the list line's `interp_keyed_blended>=1` (and on the second
  `interp_tick_cam_draws>=1`: VU draws with the ticks' cameras). Both run the `--interp` again with `--render-thread
  sync` and `on` (`-DRT`): the interpolation and the replays on the render thread give the same
  picture and the same saved blended frame, byte for byte (the payload's alignment gaps are zeroed
  for this: the first threaded run's dump differed in 3 padding bytes the main thread's heap left).
- `rd_velocity_test.c`: the scene's motion vectors (`rd_velocity`; [RENDER.md](RENDER.md#velocity)).
  Without a device: a prelit mesh moved 8 GS pixels between two ticks (interpolation off) carries
  a VuPrevCB that is the tick before's VU block, its vertex 0's delta current to previous -8 GS
  pixels; a draw of a key the tick before did not draw and a particle batch carry none, and the
  stats count them; a frame after `rd_camera_cut` begins a new history (the stats' `reset`); that
  frame given again after `rd__velocity_forget` keeps no `RD_VU_PREV` on any draw (the tick
  cameras' bit kept); the switch off leaves every VU draw's `u[3]` 0; two presents between the ticks (alpha 0.25 then 0.75)
  pair the second with the first's blended block (x 1794, its own 1798). On a device (Original 1x,
  under the validation layer): VELOCITY inside the moving mesh is (-8, 0) with w 1, outside every
  mesh and on the new mesh 0 with w 0, the draw drawn into VELOCITY and none left at 0, SCENE the
  same bytes with the switch on and off; the frame is written as `rd_velocity_moving.rddump` for
  `rd_replay_tool_velocity` (fixture `rd_velocity_dump`). Must pass under the asan preset.
- `rd_interp_test.c`: presentation between [ticks](ARCHITECTURE.md#terms) on two synthetic frames
  (`rd_interp`); the feedback head copies (`testFeedback`: `DISPLAY_HELD` and `FEED_HELD` at a
  tick's first present and the later ones, none for DISPLAY under Motion blur: Smooth, FEED128's
  unchanged, the motion blur's record as recorded; FIX' of 32 at 1, 2, 4 and 10 presents and at
  the ends; FIX' from time, `testSmoothFixDt` in `rd_interp_clock_test.inc` (`rd__blur_smooth_fix_dt`): at dt = tick / k equal to the k form for
  every FIX 0..128 and k 1..64, at 1.7 presents a tick FIX 32 drawn as 57 and the share a tick
  within 2 % of the game's for FIX 8..96, over the uneven gaps of issue 193's log (a 0.5 ms
  present among 14..20 ms ones) the trail's share within 5 % of the game's for that span, dt held
  to [tick / 64, tick], no tick or FIX 0 / 128 as recorded); its rotation cases live in `rd_interp_turn_test.inc` and its seams cases in
  `rd_interp_seams_test.inc`, included where they stood, and its bars case in
  `rd_interp_bars_test.inc` (`testBars`: the same screen sprite under another key in each tick is
  drawn once, whole; a taller one or another blend FIX still cross-fades,
  [WORK_BUFFERS.md](WORK_BUFFERS.md#screen-sprites-redrawn-under-a-new-key-between-ticks)), and
  its keeps in `rd_interp_memo_test.inc` (`testStreamMemos`, `port/render/rd_interp_mesh.c`: two
  meshes of the same bytes compared once and the answer kept, a rewrite compared again, one
  buffer the same shape uncompared, a record with no serial compared at every ask; a skinned
  bone's pivot its bound vertices' centroid, the same at the next present and after another
  mesh's, moved by a rewrite; a shadow volume paired at 0.75, then drawn at 0.25 and 0.75 from the
  kept pairs, the 0.75 volume byte for byte the one paired anew);
  rotation continuity (`testRotationContinuity`): a rigid draw and a bone turning
  170 then 190 degrees a tick stand at 265 degrees half way (on forward the long way, not back to
  85), at 217.5 at alpha 0.25 and at the tick's pose at alpha 1; 190 degrees with no turn before
  keeps the tick's pose; a 20 degree turn after another blends bit for bit as without one. Across
  a gap (`testRotationGap`): after a pair with no present, a camera cut or a discarded frame the
  wheel turning 200 degrees a tick continues the long way from the turn two ticks before, a turn
  8 ticks old serves and 9 does not, a pose the memory does not carry to keeps the tick's, a turn
  under the snap blends the short way. The trolley's wheels (`testRotationWheels`): two draws, of
  one key and of two, at 185 degrees a tick with their places in the list changing every tick,
  both forward the long way; the ride of `box.c` (0.5 a tick of push, 0.98 friction, radius 10)
  up to 125 degrees a tick blended every pair, then a camera cut, and each pair after it forward.
  The seams (`testStillSeams`, drawn through the game's screen and clip matrices): two still prelit
  parts with different model to world matrices, the camera orbiting 28 degrees, are still draws at
  alpha 0.5, each bit for bit the same part unmatched (the tick's block re-based, `camCurDraw`);
  their shared vertex at a cell's middle lands in the expected cell through `vu1_ref` (placement);
  two meshes of one model matrix with other centroids have bit-equal camera and model rows, and a
  point a quarter of an ulp from a cell's edge lands in one cell in both (the mechanism); at alpha 0
  the frame's view is the tick before's bit for bit and each part's rows lie within the still bound
  of the tick before's. The seams at alpha 0 (`testStillSeamsAlpha0`): the same two parts, their
  shared vertex at a cell's middle through the tick before's camera, (1) both matched, (2) both
  unmatched, (3) A matched and B unmatched (the wedge's case); in each the frame's view is the tick
  before's, both parts' camera and model rows are those of (2) bit for bit (the tick's block
  through the tick before's camera, `camCurDraw`), no picture is mixed, and the vertex lands in the
  same cell in both; B through the tick's own block and camera lands over 16 pixels away, so (3) fails on a renderer without the alpha 0 camera; frames
  without a camera count a mixed picture (`mixed` 1). The size flap (`testSeamsSizeTail`, Enhanced):
  B drawn with the region code at one tick and the scissor code at the other, so one payload
  carries a card section and the other not, at alpha 0 and 0.5: both parts blend (none mismatched
  by size, `sizeTailBlended` 1), both are still draws with the shared vertex in one cell, and B's
  card section is the tick's. The present clock (`testPresentClock`) notes
  its value before the clamp (`rd__present_clock_raw`), below 0 for a present before the tick's
  time, and `rd__alpha_bin` sorts the alphas into the 10 s line's bins. The present clock's step
  (`testPresentClockStep` in `rd_interp_clock_test.inc`, issue 193): a steady 60 Hz cadence with one present 0.5 ms after its
  neighbour keeps the step within 10 % of the cadence (the doubled present is not taken as the
  step), at most 2 resets for it, `rd__present_clock_k` 2 against a 30 Hz tick and the time since
  the present before and the tick noted once (`rd__present_clock_take`); the reporter's timing
  (presents 18..22 ms apart, a 0.5 ms one every 7th, every 50th a 120 ms one followed by a 0.5 ms
  one: the reset that, taking the 0.5 ms as the step, holds k at 64) gives k 2 at every tick's
  first present, the step in the cadence and at most 2 resets in a row; a step already stuck at
  0.5 ms is learnt again at the next present (18 ms, k 2) with the Frame rate's gap and without
  one (Uncapped); a 500 ms pause keeps the step, and without a clock value k is the counted
  presents. The clock within a frame pair (`testPresentClockPair`, 120 Hz mailbox's 7.8125 ms
  nominal): a steady 14.8 ms cadence, then two presents 2.5 ms apart in one pair (the first pulls
  the clock 10.09 ms ahead, the second resets): the clock held at its value (alpha not lower), one
  hold counted in the clock and in the evenness line (7.5 to 7.7 ms, one reset back); 30 s of bursty
  presents (a quarter 2 to 4 ms apart, the rest 12 to 20): no step back within a pair, the clock
  within 7/16 of a tick of the measured time, a step at most its interval plus 7/8 of a tick, over
  every span of a second or more the content within 7/8 of a tick of real time; time gone back in a
  pair: the clock at the measured time. The alpha from the hand-over with pictures as made
  (`testPresentRebase`, `rd_rebase.c`): a 30 s model of the window's loop (a frame every 33.37 ms,
  its closing step 0 to 12 ms late and 7 ms long, presents only between that close and the next
  closing deadline, hand-overs every 13 to 20 ms, drains of 1 to 2.2 ms before a frame's first
  picture and 5 to 9 ms before a further one): no step back within a frame, no repeat, between two
  unclamped pictures the content's step within (the largest drain - the smallest) / 16 of the
  hand-overs' interval (across a frame's switch too), with a clamp within that plus twice the
  largest drain, over every span of a second or more within the drains' range plus that; the
  present clock's alpha over the same asks printed beside it; the edges (no clock value unchanged,
  a drain over a tick and the quarter-tick cap, the hold, the clamp). The ticks' eyes
  (`testEyeTicks`, on a device): alpha 0 carries the ticks' cameras as every present between the
  ticks, alpha 1 none.
- `rd_layout_test.c`: the layout frame from the game's layout calls (`rd_layout`).
- `rd_mesh_test.c`: the mesh path from `Packet.c` to the VU shaders (`rd_mesh`, sharded), each
  device case's frame replayed again with the VU vertex pre-pass switched, the picture byte for
  byte the same, and every pipeline created in the set of either setting (`gpuCase`); the
  `mesh_gen` shard: a save state load's generation floor (`rd_drop_vu_meshes`) applies once a
  slot, so a slot wraps through the full 16-bit cycle after it (0xFFF1..0xFFFF, 1, 2, ...); the
  content table's four sandstorm sheets and the tiles appended to them (`sheetTableChecks`), one
  sheet on the device at 4:3 byte for byte the same with and without the tiles and at 16:9 the
  columns beside it drawn (`sheetPixels`), and the `photo_veil` shard: the veil's two layers at
  60:9 drawing every pixel with the tiles (`photoVeilPixels`), and the `photo_reel` shard: the film
  reel's four specks of the deja dump at their places on the 16:9 frame, none tiled, every pixel
  inside a speck's own place and in the 4:3 picture's columns (`photoReelPixels`); in the
  recording phase the winding marks (`windingMarkChecks`, `ICO_VU_MARK_FLIP`,
  [VU1_PROGRAMS.md](VU1_PROGRAMS.md#the-winding-mark)): a prelit mesh without the EE's facing
  table unmarked (`facingFrom` none), with one marked on its kicks as the table says (the bits back
  through `rd__mesh_facing_bits`, a table of another vertex count refused, a copy taking the marks
  and their source), a lit strip wound one way marked at k - s = 2 and 4 from its normals, one of
  mixed normals triangle by triangle, a morph keeping the creation's marks, a table replacing a lit
  stream's own marks, the EE's builder (`rd_vu_facing_begin`, `_vertex`, `_attach`: a strip's
  bits, the table kept under the stream's hash and found again, a vertex without a normal voiding
  it, two tables under one hash leaving none), no other mark made; and the `winding_disc_0` ..
  `winding_disc_3` shards (77 without the disc image): the disc's strips' winding, a quarter of the
  models each, one line `winding: L lit triangles, A %, B %, C %; P prelit parts, E % edges
  consistent` and a line a stage in counts, each also feeding the parts' strips through the EE's
  builder and counting `facing marks M of N agree with the normals`, every one of them the check
  (`windingDiscChecks`).
- `rd_mip_test.c`: the Enhanced mip chain's size and its builder staying inside it (`rd_mip`).
- `rd_mirror_test.c`: mirror mode's flag and the flipped presenter output (`rd_mirror`).
- `rd_upscale_test.c`: the upscale point (`rd_upscale`, its OpenGL twin `rd_upscale_gl`; [RENDER.md](RENDER.md#the-upscale-point)). Without a device: `rd__upscale_render_scale` (d over the ratio, not below 1 nor d / 3, the ratio clamped to 1..3, Auto's cap on the vertical scale with the window's pixel shape kept) and the switch's ratio. On a device: the reduction's frame carries `RDC_UPSCALE_POINT` in list 12 right before the reduction's `RDC_TARGET` of DISPLAY, naming SCENE and DISPLAY, a state command `rd__apply_state` leaves the state unchanged at; with the upscaler off (Enhanced 2x, a fade) the closed frame replayed with the marker an `RDC_NOP` gives DISPLAY and the present byte for byte, nothing counted; the test's upscale at Enhanced 3x over 1.5: SCENE 1024 x 1024, DISPLAY 1536 x 768, UPSCALED 1536 x 1536 within 3 levels of a CPU bilinear upscale of SCENE at all but 0.1 % of its texels, one dispatch and one remapped reduction a frame, the fades fold 0 under it; the edge guard at ratio 2 over 2x (the scene at 1x) with a full-frame sprite: a jitter (0.25, 0.25) makes column 0 column 1's and row 0 row 1's everywhere (one copy each), (-0.25, -0.25) copies nothing; the phase count 8: ten presents take Halton (2, 3) at i % 8, a keep present takes none and is counted, the next present takes the next term, off clears it; the window resolution at 4:3 in 1024 x 768 (display 2 x 1.5): the scene 1 down at 1.5, and at 1.25 with Auto's cap 1 the scene 1 down and DISPLAY the window's 384 rows; the history reset: four frames at a settled split, the third after `rd_camera_cut`, are given the reset at the third alone (its marker's `u[2]` `RD_UPSCALE_NO_HISTORY`, the others 0), and the frame after `rd__velocity_forget` is given it too; F12's upscaler pictures (`rd_capture_upscale`, issue 203) under the test's upscaler at Enhanced 3x over 1.5: the next frame's dispatch writes `-scene.png` 1024 x 1024, `-velocity.png` 1024 x 1024, `-composite.png` 1536 x 1536 and `-depth.png` 1024 x 1024 when SCENE's depth was given (else counted 0 wide), one taken and one written, DISPLAY byte for byte the frame's without the capture; with a width limit of 1000 the composite 768 x 768 and the scene 512 x 512 (halved); with the upscaler off the request dropped at the next present and nothing written (`rd_upscale_capture_state` NO_UPSCALER); the wait: armed, three presents without a dispatch keep it armed (`rd__upscale_capture_armed`, the still re-present refused meanwhile) and pending, the next frame's dispatch writes it (WRITTEN, disarmed); the bound (`rd__upscale_capture_wait_over`) needs both 60 presents and 2 s; the display layer ([DISPLAY_LAYER.md](DISPLAY_LAYER.md)): (layer) at Enhanced 3x a 64 x 64 nearest-filtered opaque UI sprite in list 11 with the brightness and a fade (both of level 0) over a scene: the sprite's inside on DISPLAY (2 texels in from its edges) byte for byte with the upscaler off and with the test's upscaler at 1.5, while the rows above it differ; one dispatch, one layer frame and at least 3 layer draws (`RdPerfRecord.layerDraws` too), none begun late; (keep) after two pictures under the upscaler (Enhanced 3x, 1.5), ten game-shaped keep frames (the head's clear, the brightness, the keep sprite, a fade, the reduction): no dispatch, one keep frame held and one keep copy each, none refused, DISPLAY each tick within 2 levels of floor(the tick before's x 112 / 128) at every texel (a failure prints the count and the worst texel); the picture after them dispatched with the reset counted as a keep run; again at 688 x 448 (16:9) in a 1280 x 720 window with Full pixel, the composite cropped (`ox` > 0); (carried) a keep frame whose sprites write Z (`rd_z_write` before them, as the game's ZWRITE 1): held, none refused, and planned again with SCENE's depth carried and with an effects program reading depth, the keep copy still at the keep sprite (`RdLayerPlan.keepZFree` printed); (resets) at a settled split, the picture after three keep frames counted keep run, after a keep frame with a camera cut and after a discarded frame with one counted cut (the cut carried), after the wall's cut and after `rd__velocity_forget_as(RD_UPSCALE_RESET_CAMERA)` (the interpolator's camera snap) camera, after `rd__velocity_forget` forgotten, none at the picture after each, the last marker's `u[2]` 0; (feedback) with the interpolation on, three ticks of a frame whose list 7 samples DISPLAY, each presented twice: one dispatch and one pre-upscale reduction a present, and from the second tick the head copies PRE_DISPLAY into PRE_HELD (the first present) and back (the second), the plan reads DISPLAY without copying it, DISPLAY's record lends PRE_DISPLAY's (one a present), and both presents of a tick leave the same DISPLAY; the off case also replays a game-shaped keep frame with its marker an `RDC_NOP` from the same DISPLAY, the same bytes, no layer frame or keep frame held; the test case's comparison is made on a frame without list 11 (the composite is then the upscale alone). No validation error. `rd_upscale_test off` runs the scales, marker and off cases alone: `rd_upscale_off_mali` under `ICO_VK_FAKE_LIMITS=mali` (a phone's limits) and `rd_upscale_off_tiler` under `ICO_VK_FAKE_LIMITS=moltenvk` (the tile-based device profile's class: pass areas, the aura box, no glow fold), the marker's Off identity on the list walkers no corpus dump with a marker covers; `rd_upscale_layer_tiler` runs the whole program under `ICO_VK_FAKE_LIMITS=moltenvk`: the store plan, pass areas, pass cuts and folds plan SCENE's passes before the walk while the layer lends SCENE's record to the composite mid-walk. Must pass under the asan preset.
- `rd_jitter_test.c`: the scene's sub-pixel jitter (`rd_jitter`; [RENDER.md](RENDER.md#jitter)). Without a device: `rd__jitter_halton`'s first 8 terms of base 2 and base 3 exact (each less 0.5), 1000 more inside -0.5..0.5; `rd__frame_jitter_parse` taking `x,y` with each -0.5..0.5 and refusing the rest; set, get and clear. On a device: SCENE at Original 1x and Enhanced 2x with 24 rows of quads whose left edges step 1/16 GS pixel a row and 24 columns whose top edges do: with a jitter (0.25, -0.25), then (-0.25, 0.25), every row's first lit texel is the unjittered run's of row f + 16 jx / s (the columns' of f + 16 jy / s), and a GS pixel on is s texels on; 0, 0 SCENE byte for byte as without; a Gouraud triangle (the screen planes), a nearest and a bilinear textured sprite: with a whole-texel jitter (1, 1) SCENE is the picture moved one texel right and down at every texel (the planes evaluated at the jittered position) and WORK1 (a work buffer) unchanged; with (1, 0) DISPLAY moved one texel right (the reduction not jittered) and the present at 1024 x 768 two pixels right (the present not jittered); no validation error.
- `rd_early_plan_test.c` (ctest `rd_early_plan`): what the renderer makes at start-up instead of in
  the first 3D pictures (`rd_early_plan.c`; [RENDER.md](RENDER.md#made-at-start-up)), pure: the
  Mali of issue 179 (815 MB available, floor 641 MB: 512 rows and the arena's chunk, 80 MB within
  the 87 MB bound), the Adreno 710 of issue 211 (968 and 978 MB, floor 908 MB: 256 rows, no chunk),
  a desktop without a measure (1,024 rows and the chunk), half of Direct3D's free video memory,
  the targets' larger rows, under the floor, at it, 1 MB above it and after the system's signal
  (nothing), the pre-pass off (the chunk alone), the chunk made already, a record already at its
  largest; the record's size from need (`rd_early_start_rows`: 512 rows without the tick cameras
  and the velocity, 1,024 with either or both, the minimum and maximum held), the plan held to it
  (issue 179's Mali at its last report's start, 1175 MB available, floor 641 MB: the bound alone
  1,024 rows, the need's 512 and the chunk, 80 MB; without a need 128 MB as before; a bound under the
  need keeps the bound's; a record already at the need makes none) and the window's
  `VU record memory` line word for word and cut short. `rd_vu_rec_early_ab`,
  `rd_vu_rec_early_ab_compute`, `rd_vu_rec_early_ab_targets`
  (`rd_early.cmake`, through `test/rd_vu_env_ab.cmake`): the fixtures of `lists/vustage.txt`
  with the record grown by the frame (`ICO_RD_EARLY_PREPARE=0`) and made at start at 1,024 rows
  with the arena's chunk (`=1` with `ICO_RD_EARLY_ROWS=1024`: the replay tool calls
  `rd_vu_record_prepare` as the game window does and prints `early: record 1024 rows, arena
  made`), under lavapipe's own record write, the compute dispatches and the render targets: every
  named target byte for byte at Original 4:3 1x and Enhanced 16:9 2x, each fixture's
  `prepass_vertices` on both runs (and `vu_record_dispatches` under the compute record).
  `rd_vu_rec_size_ab`, `rd_vu_rec_size_ab_mali` (`rd_early.cmake`): the fixtures of
  `lists/vu_rec_size.txt` (issue 179's Mali slow-scene capture and manual frame, the Pixel's three
  opening frames, the corpus's largest pre-pass record) with the record made at start at 1,024 rows
  (`ICO_RD_EARLY_PREPARE=1`, `ICO_RD_EARLY_ROWS=1024`) against the run's need (`=1` alone: `early:
  record 512 rows`): every named target byte for byte at the two settings, and no `grown in play
  past` line in the need's run (`FORBID_B`), each fixture's `prepass_vertices` on both runs;
  `_mali` under the Arm fakes and the compute record (and `vu_record_dispatches`).
  `ICO_RD_EARLY_ROWS=N` (a power of two from 16 to 1,024; anything else is said and ignored) takes
  N as the run's need at start-up; tests only.
- `rd_log_line_test.c` (ctest `rd_log_line`, `rd_early.cmake`): a log line handed to an
  unbuffered stream in one write (`rd_log_line.c`, `rd__log`; [RENDER_POST.md](RENDER_POST.md#start-up)),
  pure: a short line, one with `rd__log_once`'s suffix, one of 10,000 characters (formatted on the
  heap), one at the stack buffer's edge and one past it, one without a prefix: the bytes whole and,
  where glibc lets the test count them (`fopencookie`, the stream unbuffered), one write each.
- `rd_made_outside_test.c` (ctest `rd_made_outside`, `rd_early.cmake`): the line naming what
  play makes outside the key cache (`rd_made_outside_text.c`; [RENDER_POST.md](RENDER_POST.md#start-up)),
  pure: the limiter (a name's first 8, then every 100th), a pipeline's and a buffer's line word for
  word (the size in KB rounded up, the 8th's "from here every 100th"), the ordinals (1st, 2nd, 3rd,
  11th to 13th, 21st, 102nd, 111th), an unnamed buffer, and a cut output that does not overrun.
- `rd_loss_pick_test.c` (ctest `rd_loss_pick`): which frames the device-loss dump writes
  (`rd_loss_pick.c`), pure, with a fake submission history. The two reporters' cases: a Mali
  phone's loss (replay 148 / frame 129 lost its wait while the ring held 130..132: without a copy the
  lost frame is not held and the nearest is written, with the copy the lost frame and the one
  before are) and the Adreno 710's failed `vkQueueSubmit` with every numbered submission finished
  (a submit outside a picture: the newest picture and the one before; with a replay recorded and never
  numbered, that one). Two pictures in flight (the next picture submitted ahead,
  `rd_submit_thread.h` "ahead"): a failed wait names the one waited for, the older (its frame
  and the one before); the older seen finished and the wait for the newer failing names the
  newer; no wait failed, the first open one, the older; a wait answered with the loss for the
  older although the newer faulted names the older (pinned: the newer held, not written). The
  order of the sources (the wait
  that failed, the first open submission, the newest numbered, the newest held, none), the frame
  before from the pass ring's table else the newest held below it, a lost frame older than
  everything held, and a tie taking the newer. The copy rules: needed when the first open frame is
  that frame or an older one, released two frames behind it, made only while a slot wait has
  blocked 100 ms or more (an open frame without a long wait, steady play, never copies; 43.2 and
  90 ms no, 150 ms yes), at most 4
  attempts in any 64 recycled frames (a 1,024-frame stalled stretch never more in any window, the
  fifth a window after the first), none for 600 recycled frames after one too big, its slot an
  empty one else the oldest; and a recycle run over a fake history (the GPU a frame or two behind
  with no copy, then stuck at frame 129 with the wait stalled: the lost frame survives the ring
  moving on, at most four copies are ever held, a GPU that finishes everything frees them all).
  A frame no picture of which was handed to a replay (`rd__frame_sent`) is never needed, decided
  after the stall's test and before the throttle (no attempt counted; under the pause still "not
  sent"); the Mali reporter's 8 copies (each frame newer than the newest submission) are 8 "not
  sent" with the flag off and the same 8 taken with it on. The loss report's choice is unchanged by
  a copy of a never-sent frame when the lost frame and the one before are held, the stalled
  history's copies are the same when only frames up to the stalled one were sent, and over a stall
  longer than the throttle's window the lost frame is still held where copies of never-sent frames
  had pushed it out. The head's time (`rd_loss_keep_decide_head`, `RhiGpuProgress.headNs`): the
  time counted is the wait's, at most the head's; the same 100 ms; a wait queued behind the picture
  before is `RD_LOSS_KEEP_NOT_HEAD` with no attempt counted; the head unknown decides as before; a
  stuck head (and one stuck since before the wait) copies; the title and menus' two pictures in
  flight (waits of 105-110 ms, heads of 40-55 ms, each frame behind the open one) copy none of 256
  where the old rule took 16, and a hang after them still holds the hung frame; the frame that is
  the first open one counts the whole wait: a wait queued behind the picture before whose head
  then hangs (130 ms of wait, 70 ms of head at that frame's one recycle) is copied and held; a
  wait seen by several recycles counts once (`rd_loss_keep_wait_new`).
- `rd_loss_keep_block_test.c` (ctest `rd_loss_keep_block`): the block a loss-keep copy is made into
  (`rd_loss_keep_block.c`), pure, over a fake host: the size asked (the last copy, an eighth and 1
  MiB, at most 16 MiB); steady play asks nothing and reads no memory; the first copy measured, a
  block asked for at the next tick, the measured copy again while it is made, taken once made, a
  copy into it and the next asked at once of the new size; a block too small given back; one the
  worker could not make asked again; under the floor (read at most once a second) the block given
  back and an ask withdrawn, nothing asked while under, asked again above it, the signal the same;
  the end giving everything back; every fake block freed.
- `rd_dump_reads_test.c` (ctest `rd_dump_reads`): the game thread's dumps that wait for the reads
  alone (`rd_dump.c` `dumpFrame`'s reads-only mode, `rd_thread_reads_wait`), on frames recorded
  without a device and a host of the test's own whose render thread is a thread per picture handed
  over. With no picture handed over the slow-scene dump's three calls
  (`rd_dump_retained_frame_bytes`, `_into`, `_mem_reads`) make no drain and the drained dump's
  bytes (`rd_dump_retained_frame_mem` still drains: the control); with a picture handed over whose
  job starts 150 ms after the call is asked for, each call waits for its reads (the read waits
  grow, the job ran) and makes no drain, with the same bytes; `rd__frame_sent` is false for a frame
  never handed over, true once one is, false again after its slot is recycled. The order is
  checked, not a time.
- `rd_passring_test.c`: the pass ring the device-loss report prints: order, wrap, the replay table, the
  replays printed (the last three, whole at 430 passes a replay), the line format (the VU
  vertex pre-pass's entry among them, `testVuPre`) and the loss bisect's line; the pipeline
  note's hold (`testHold`: the shadow reduce's order, its pipeline looked up held leaving the
  seven draws' entry alone, its own entry at the GS size taking it when asked again); pure
  (`rd_passring`).
- `rd_ssaa_shadow_test.c`: the shadow count under supersampling (`rd_ssaa_shadow`, and
  `rd_ssaa_shadow_4096` under `ICO_VK_FAKE_LIMITS=min`, the 4096 render-target limit a tile-based
  GPU takes; `port/render/rd_msaa_shadow.cmake`; issue 209's log :923): a 688 x 448 frame with a
  ground and Shadow.c's count at 2x 16:9 Full height and Full pixel, then with 4x supersampling
  (SCENE 4096 x 2667 at 5.95349 under the limit), 3x with 2x supersampling and 4:3 with 4x: the
  count drawn once, read back, the volume's centre the count 1, the count target's texels SCENE's;
  a live switch to 4x supersampling with the renderer's own thread (every replay after it draws
  its count) and across between-tick presents; the shadow commands' size rule
  (`rd__shadow_size_agree`): a scene-sized temporary made at 2x and kept across the switch is made
  again at SCENE's texels (the rule before skipped the shadow commands on it), a named target of
  another size is refused; no validation error.
- `rd_msaa_test.c`: the anti-aliasing's MSAA against the frame without it (`rd_msaa`); with
  `msaa_resolve_ps` or `depth_resolve_ps` cleared for one call (a backend that cannot make one)
  the supported mask holds the supersampling values only; `testShadowEpoch` (issue 209): with
  MSAA4 the MSAA shadow self-test (`rd__msaa_shadow_selftest`: a ground, volumes in front of and
  behind it under GEQUAL, counts 2, 1 and 0) passes and keeps the count in the epoch, the frame's
  count is drawn on SCENE_MS's own depth and stencil (`rd__msaa_shadow_counts` 1), no one draw
  reads SCENE's stencil, the epoch closes at list 3; under `ICO_RD_MSAA_SHADOW=0` (the old
  sequence: the volumes tested against the resolve shader's depth) it fails;
  `rd_msaa_shadow_sabotage` (`ICO_RD_MSAA_SHADOW_SABOTAGE=1`: the epoch's stencil cleared to 1)
  must see the self-test choose the count after the resolve, with the counts still right;
  `rd_msaa_tiler` runs the program under issue 209's profile bits on lavapipe
  (`ICO_RD_BLEND=attachment ICO_RD_UBER=on ICO_RD_FOG_PATH=copy ICO_RD_DATE_PATH=stencil
  ICO_RD_SHADOW_MERGE=1 ICO_RD_CLEAR_CARRY=on ICO_RD_CLEAR_SKIP=on ICO_RD_LAST_STORE=on
  ICO_RD_PASS_AREA=on ICO_RD_STORE_POISON=1 ICO_VK_FAKE_NO_DYNAMIC=1`) and `rd_msaa_mvk` under the
  tile-based class (`ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DYNAMIC=1 ICO_RD_STORE_POISON=1`),
  each under the validation layer with its synchronisation checks
  (`port/render/rd_msaa_shadow.cmake`); `testShadowReset`: a frame whose list 3
  holds the shadow count with a reset on SCENE's depth resolves once a replay
  (`RdPerfRecord.msaaResolves` 1, two when the reset's stencil clear closes the epoch again from
  inside `msaaEnd`), closes at list 3 (`msaaCloseAt` 4), records no shadow reset as a pass of its
  own under MSAA (`passKinds[RD_PERF_PASS_STENCIL]` 0: the volumes' pass takes it, issue 182) and
  leaves SCENE byte for byte as the same frame without the reset; `testShadowCount`: that frame's
  count (`rd__shadow_count_read`) by the seven draws, the one draw's gathers and its loads,
  without anti-aliasing and with MSAA4 (where every form is the count in the epoch, the seven
  draws on SCENE_MS, unless its self-test chose otherwise): the forms' counts byte for byte one
  count, MSAA4's equal
  to the count without anti-aliasing wherever the frame without it is one colour and one count
  over a 3x3, the epoch closed at list 3, no stencil reset pass, and gathers counted
  (`shadowGathered`) only where the stencil view takes them (`RhiLimits.stencilGather`; never on
  Direct3D, whose debug layer fails `rd_msaa` on a gather of the stencil plane); `rd_msaa_nvpath`
  runs the program with the reporter's NVIDIA profile of issue 182 forced
  (`ICO_RD_FOG_PATH=local`, `ICO_RD_DATE_PATH=stencil`, `ICO_RD_FX_DST_LOCAL=1`,
  `ICO_RD_SHADOW_ONE=0`) under the validation layer with its synchronisation checks; `testSkySlit`: two triangles of one surface over the clear with a 1/16
  pixel crack along their shared edge, the shadow count, then `cleanUpFB`'s glow mask (a sprite
  at GS Z 1, alpha 192, alpha only, GEQUAL without Z writes): MSAA4 marks no more texels along the
  crack than the frame without anti-aliasing (the covered-majority resolve,
  [MSAA.md](MSAA.md)) and some silhouette pixels' colours still differ; on any device, `testSuspend` (Options > Graphics >
  Apply's renderer switch): `rd_suspend` with a frame open, `rd_resume` carrying the scene size,
  the frame counter, the mirror mode and the GS state (its texture cleared), a texture id from
  before naming nothing, the DATE self-test's flag cleared, no frame open until
  `rd_resume_frame` opens one (once), whose temporary target is freed and which closes without
  a picture.
- `rd_native_test.c`: the native frame's centre rule on a synthetic frame at five widths, and in
  case s the region rule's strip test with the side bands (a behind-the-eye strip with the EE's
  facing table turned to the eye: pixels beside the 4:3 picture at W 688 and 2048, the picture's
  columns the frame without it, nothing at 512; turned away: nothing; a card across the picture's
  left edge turned to the eye: nothing at any width, issue 189), all under the PS2's region rule
  (`ICO_RD_REGION_RULE=ps2`, as every check but the next, the hashes included); the camera rule
  (`checkStripCamera`, `ICO_RD_REGION_RULE=camera`, at W 512 out of the box and Enhanced, 688
  Enhanced and Original, 2048 Enhanced): the wall's triangle with a vertex above the window, the
  card, the card across the picture's left edge and the behind-the-eye strip across it, each with
  the EE's table turning it to the eye, drawn clipped inside the picture and (wider than 4:3)
  beside it; turned away, nothing; without a table nothing, counted no-table at every width
  (`rd_native`).
- `rd_perf_test.c`: the renderer's CPU cost per replay (under 20 ms of the calling thread's own CPU time a replay, `cpuNowMs`: no wait and no time off a core is in it, so it does not move with the machine's load; 60 ms where the `CI` variable is set, the runners' cores being slower) and its steady state, the note a replay leaves for the slow-scene dump (`rd_perf_last_replay_work`: that replay's frame and VU counts, with the pre-pass its vertices not 0), and the start-up set
  through `rhi_create_pipelines`: its progress calls (from 0, never back, the total once at the
  end), a stop after the first batch and the rest made by the next call; last, the background
  finisher (`checkBackgroundSet`): the set stopped after its first batch by the low-memory function
  is offered, `rd_pipelines_background_start` takes it once (a second start returns 0), the memory
  function is asked once before the first batch, one batch adds at most 32 pipelines, the system's
  signal (the function's 2) ends the finisher with nothing more made, and a second stopped set run
  to the end leaves every key of the reachable set with a pipeline and none made on first use
  after it (the test ticks until the finisher ends, with no limit on the whole set's time: the
  compiles are the software rasteriser's work and as slow as the machine is busy; it gives up
  only on a hang, 600 s by the machine's clock with not one compile ended, by the backend's
  count `RhiGpuProgress.bgPipesDone`, and no batch taken); off Vulkan (`rd_perf_gl`, `rd_perf_attachment_gl`: no background creation) the start
  returns 0 with the finisher off and the memory never asked, and every key is made on first use;
  the prepass phase's compute sub-phase (`checkCompute`, where the run took the stores and the
  device offers compute stores): the record turned one rung down to the compute dispatches
  (`rd__vu_record_fall_back`), the frame replayed again: DISPLAY byte for byte, every replay the
  same dispatches (one a record draw of the stores), the record's render passes gone (two a replay,
  or one a record draw under the validation layer), the barriers a replay equal to the stores',
  one uniform group more than without the pre-pass, nothing created after the first two replays;
  the line `prepass (compute): N replays, passes a..b (stores c..d, r record passes), barriers ...`
  gives the numbers; the stores restored after;
  the exact blend's
  counters (`RdPerfRecord.dstDraws`, `storagePasses`, `dstSwitches`) under each blend path the
  device has (none under the fixed-function blend, no storage pass or switch under the attachment
  read) and, under the storage read, the storage pass merge's DISPLAY bytes equal to the unmerged
  ones with no more passes or switches; the replay and record phases run without the VU vertex
  pre-pass (their barrier counts), a `prepass` phase replays the frame with it (the records still
  pending from before the switch dropped by replay number, since a record is pushed
  `RHI_FRAMES_IN_FLIGHT` replays after its own; nothing created after the phase's first two
  replays, one pre-pass a replay with the same vertices, every mesh command through it, steady
  barriers, DISPLAY byte for byte the picture without it), a `passes` phase times the record
  phase's last frame pass by pass (`rd__set_perf_passes`): each timed record's pieces begin with
  the uploads (the pre-pass second where the device takes it) and end with the display wait and
  the present (the present's own list, issue 179; the record's display wait within its GPU time),
  the pieces the pass ring also notes are its entries of that replay one for one and in order (a
  render pass at the ring's size), the pieces' draws and pipeline binds add up to the record's,
  their counts by kind are the record's `passKinds`, every piece has a GPU time, and the pieces
  partition the replay's GPU work, asserted on the stamps themselves (`rd__perf_passes_stamps`:
  the four stamps the record's and the pieces' times were read from): the pieces' times add up to
  the span from the first piece's stamp to the stamp after the last piece (no gap and no overlap
  between two pieces, to the float each is kept in), the record's GPU time is its first stamp to
  its last, and the four come in the order written (the record's first, the first piece's, the
  record's last, the pieces' end). The two steps between neighbouring stamps (the record's first
  to the first piece's, the record's last to the pieces' end) are printed and not bounded: no work
  is recorded between them, but lavapipe's stamps are the wall clock's, and a runner that takes
  the thread away between two neighbours puts the pause into one sum and not the other (the
  pieces' sum 24 % over the record's time on a CI runner, when the two sums were compared as two
  measured lengths); without the key a replay is timed only
  250 ms after the last timed one (`RD_PERF_PASS_EVERY_MS`), an untimed one has no pieces, and
  every replay counts one upload, one display wait and one present; without the list and effect stamps
  (`rd__set_perf_list_stamps`) the lists' times are 0, the GPU total is there and the pieces add
  up to it; before any device, the CSV header and line,
  the top-passes text (with a cut to a short buffer) and the passes-by-kind text, to the byte;
  the window's top-passes line (`rd_perf_pass_agg_text_ex`: the shadow count after list 0's
  full-size pass in 2 of 2; on a tile-based GPU the uploads joined to list 0 as `before list 0 +
  list 0`, 12.00 ms over 2.0 passes; the old text without either);
  issue 123's stalled replay against the block's (`rd_perf_pass_grow_text`: a piece 3.1x its
  mean, one 1.3x, one under 0.05 ms, one new to the block, one not timed; an empty block; every
  piece over; no GPU span; a cut; and issue 179's display wait named instead of the first pass,
  against no block mean and against its block's, shown without draws among the top passes and
  left out of the passes' counts; the GPU time pacing reads, the span less the display wait,
  `rd_perf_pace_gpu_ms`, never below 0, 0 without GPU times), the block's mean of a piece (`rd_perf_pass_agg_mean`) and the
  arm line with its backend (and its end: one replay every 250 ms again), the arm's backend gate (`rd_perf_passes_arm_backend`: Vulkan and MoltenVK
  with a present split only, never OpenGL or Direct3D), a failure of these counted without a device (`checkPassTexts`). The reachable set is made with the pre-pass (`rd_perf`, `rd_perf_mali`). The log name of a pass kind (`rd_perf_pass_kind_display`: the uploads print `before list 0` on a tile-based GPU, `uploads` elsewhere, every other kind and the CSV's `rd_perf_pass_kind_name` unchanged, issue 179).
- `rd_pixel_test.c`: rd through the Vulkan [RHI](ARCHITECTURE.md#terms), pixel by pixel; leaves the
  dump the tool tests replay (`rd_pixel`), and after it `rd_pixel_keep.rddump`, a game-shaped keep
  frame (the head's clear at 512 x 512 4:3, list 11's brightness, keep sprite and fade, list 12's
  reduction; `rd_end_frame(1)`) for the keep loop's tests. Its pipelines case holds the reachable set under
  `RD_PIPELINE_REACHABLE_MAX` with both blends, the tile-based GPU's set too (its profile with
  local read and the fx plan, the pre-pass off, every state static, Enhanced at 2.8125 x 2.41071:
  1153 keys), that one also inside the RHI's pipeline pool
  less its headroom, and every pipeline the run made in that set (a `font_sheet_ps` key in the set
  `[dev] sheet_shader` makes: the sheet case draws its 1x frame through it under the switch; the
  failure names the key's pixel shader) (`testPipelines`). Its DATE case replays one frame through the stencil bit
  and through the snapshot (where the device has local read): one DATE command of two overlapping
  sprites over cells of alpha 0x80 and 0, SCENE the same bytes both ways and the snapshot's
  semantics within the draw (`testDateStencil`; it skips under `ICO_RD_BLEND=storage` and prints
  why: the storage read has no colour attachment to read, so DATE takes the snapshot there). Its alpha plan case replays one frame with the
  alpha/blend planner off and on: prelit quads of vertex alpha 0x80, 0x70 and 0x40 under the
  railing's state, a LERP FIX 0x80 sprite and a LERP sprite of As 0, SCENE's colour and depth the
  same bytes, three draws counted one-pass (`testAlphaPlan`); the railing keeps its split. Both
  replays run with the fixed-function blend (the mode forced off for them): under the storage read
  the unplanned quads stay on that blend while the planned ones take the exact read, a rounding
  apart, so under a mode asked a third replay (the plan on, that mode) must stay within 3 per
  channel of the planned fixed-function one with the depth equal; a mismatch prints the first
  differing pixel and both values.
  Its AA1 wedge case (`testAa1Wedge`, `rd_pixel_aa1_test.inc`) draws the drained room's ripple
  state (PRIM.AA1, ABE, `Cs * FIX + Cd` with FIX 0x60, Z write, DATE DATM 1, a flat colour of 64,
  so every fragment adds 48) over SCENE: a four-vertex strip with an acute corner and an
  octagonal ring of eight quads, at alpha 0xFF and again at 0x80, and checks every pixel's red is
  48 times the fragments a C model of PCSX2's `DrawTriangle` and `DrawEdgeTriangle` draws there
  (the GS's fill for the interiors) and its DATE keeps, the destination alpha tested as each
  fragment is written (`GSDrawScanline.cpp`), the alpha 0xFF wherever one lands, the As of the
  single edge pixels at 0x80 and the alpha of the last kept fragment within 1, and that the
  model's DATE rejects more than 400 fragments at 0x80 (473 at 450 pixels; DIVERGENCES.md VD-17:
  the port draws the strips primitive by primitive through DATE's stencil bit). It runs on the
  device's own DATE path and, where the device has local read and the blend is not the storage
  read, again through the stencil bit (SCENE made with DATE's local read, setups counted, no
  snapshot), the DATE stencil draws counted both times; it prints the pixels with 1, 2 and 3 or
  more fragments and the fragments the model's DATE rejects and keeps. Under GS state as shader
  data (`rd_pixel_uber`) the device's own path is the colour read: no stencil pair and no
  snapshot, the DATE draws counted as reading the alpha and the Z-writing strips drawn triangle by
  triangle, two draws each (at least 72 screen draws for the 36 triangles;
  `port/render/rd_replay_aa1.inc` (`aa1OrderDraw`)), the same bytes; the stencil cell then holds
  the colour read's DATE off (`g_rd.uberDate`), as `testDateStencil` does.
  `rd_state`'s `aa1 DATE pairs` case checks the ripple state's pairs are enumerated: TEST0 and
  TEST0_SET (Z write on and off) in the screen set, TEST1 and TEST1_CLR in DATE's set with
  `dateStencil` and not without; its tiler set allows DATE's screen twins 224 + 12 and counts one
  setup key of its own (the CLEAR key is the desktop set's).
  Its VU seams case (`testVuSeams`, at Original 1x and 4x and Enhanced 2.25x and 4x) counts the
  clear's pixels along edges two draws share: S1 a code-32 triangle beside a GIF one, S2 two
  meshes 0.01 GS pixel apart, S3 a code-36 cut triangle beside a kicked one, S4 8 x 8 quads under
  a matrix each, none in any mode; S5 a code-32 triangle the region test drops, drawn clipped
  beside an exact one, their shared vertex's GS Z saturated and its X and Y off the 1/16 grid:
  none above Original 1x, where the clipped triangle is drawn, and at Original 1x not drawn
  (`vu_corner_cut_position`). S6 (the main gate's bottom rail beside the 48:9 picture) draws a
  code-36 triangle with an x flag only and a corner whose GS Z saturates, then a GIF triangle at a
  depth between the cut's true depth and the saturated one: the VU's surface wins at the probe in
  every mode (`vu_triangle_out_pos`: such a triangle is GPU-clipped with the corner in the
  homogeneous form, where it was drawn as it is at Z 0x7FFFFFFF).
  Its present case (`testPresent`: the presenter's output pixel at the centre between its two
  DISPLAY neighbours) runs right after the reduction, before `testReductionUint` makes the
  targets again: a target made again holds whatever the driver's memory held until the next
  replay clears it (lavapipe hands the freed DISPLAY's memory back, llvmpipe's OpenGL gives
  zeros), so DISPLAY read after that is not the frame the presenter showed.
- `rd_present_test.c`: the display options through `GsBase.c` and the presenter (`rd_present`;
  the save state's picture, `checkShot`: the box of the open frame's present, CRT off and on, a
  later frame's present dropping it, one copy with the photo capture, replaced, cancelled and
  dropped at the shutdown; `checkShotDeferred`: the state host's deferred answer
  (`rd_capture_shot_arm`, `rd_capture_shot_take`) taken once with the box, no answer for a
  replaced or a cancelled request, a later frame's present dropping it as NULL, here and with the
  renderer's own thread presenting (not on OpenGL); the state picture read at its slot's recycle
  (`rd_shot_late.h`, `ICO_RD_SHOT_LATE=1` on Vulkan): no answer at its own present, one within the
  frames in flight, byte for byte the read with a wait, and a pending one replaced told NULL;
  `checkOverlayThread`: both overlay layers
  (the main one drawing through port/ui's font in overlay mode) of a picture `rd_present_post`
  hands over are collected on the test's thread before it returns, never in a render-thread job,
  once a layer a present; the test's own text in the font's overlay mode while the picture may
  still run gives all its quads; the output equals the one without the thread byte for byte;
  `rd_present_blank`'s layers are collected on the test's thread too (not on OpenGL);
  `checkFailedPresent`: with a host of the test's own that runs each picture handed over at the
  next drain, a present that presents is not counted by `rd_thread_failed_presents` and one that
  fails there (a movie shown by then) is, once; `checkWaitSplit`: with a host of the test's own
  whose picture ends at the next drain (5 ms), `rd_present_post`'s waits for the picture before
  are counted by whose (`RdThreadBlock` `freshWaits`/`furtherWaits`: one new frame's present of
  5 ms, two further presents' of 10 ms), another drain in neither, and `rd_frame_close_take`
  counts the frames closed since its last take and starts again;
  the scene limit's fallback checks drive the Vulkan backend's `vkr_test_fail_texels_above` and
  are skipped on Direct3D 12, OpenGL and Direct3D 11, which have no such hook);
  the colour adjustment (`rd_present_tone_test.inc`): `checkToneSettings` (0 and 50 neutral,
  the factors value / 50 in `tone.hlsli`'s order); `checkTone`: every row at 50 presents the rich
  frame as `checkOriginal` did, byte for byte; the exact window at 4:3 (Full pixel, one texel a
  pixel) at 1280x720 with one row moved (gamma 25 and 80, brightness 25 and 80, contrast 25 and
  80, saturation 1 and 80) puts every box pixel within a level of PCSX2's shade boost computed in
  double precision on the neutral present, the bars black; `blit_tone_ps` on both outputs is in
  the reachable set in both blend modes; `checkToneDepth`: with the effects depth forced the toned
  present is the toned present without it, byte for byte, and not the neutral one;
  Upscaling: FSR 3.1 (`rd_present_fsr3_rows_test.inc`, `checkFsr3Rows`): the ratios 1.0 / 1.5 / 1.7 / 2.0, Native AA only under Original and at 1x; with FSR 3.1 turned off by the test's switch (`rd__fsr3_test_unsupported`), the display line's words (not available: the reason, the CRT filter, Downsampling) and their change flag, anti-aliasing not turned off, the present `checkOriginal`'s byte for byte with FSR 3.1 asked for; on a device that runs it (`rd_upscale_temporal_supported`; else the reason is printed and these are skipped, as on the OpenGL twin, except that a build with FSR 3.1 on a Vulkan 1.2 device that refuses it fails, `rd__fsr3_not_expected`): Enhanced 2x with Downsampling, FSR 3.1 asked is not in force and the present and DISPLAY are Upscaling Off's byte for byte, no context made; Enhanced 2x at Quality, three rich frames dispatched by FSR 3.1 (the hook's name), one context, SCENE about 683 texels a side into UPSCALED 1024 x 1024, DISPLAY 1024 wide, UPSCALED and the present not black, the phase count 16..20 and the jitter's, GPU memory above 0 and FidelityFX's 3.x version, the anti-aliasing off for it; the targets made again at the same sizes (`rd_reset_scene(512, 512)`) keep the context (`RdFsr3Stats.kept` up one, none made, one dispatch) and its create time is above 0; at 3x a second context (UPSCALED 1536 x 1536) and the first destroyed a few replays later; after `rd_shutdown` as many destroyed as made (asan: FidelityFX's memory given back); no validation error;
  Upscaling: FSR 1.0 (`rd_present_fsr1_test.inc`, `checkFsr1`): the constants against hand-worked
  values (`rd__fsr1_easu_con` at 512 x 512 into 960 x 720 and with a 7.5 offset, `rd__fsr1_rcas_con`
  at 0, 1, 2, 0.4, 20 and 30 stops with AMD's truncated halves, `rd__fsr1_stops`); off with a
  sharpness set, the rich frame's present is `checkOriginal`'s byte for byte with no pass noted; on
  at 1280 x 720 the pass is noted 512x512 -> 960x720, the pillars stay black, a quarter or more of
  the box changes and the box is the RCAS output (`rd__read_fsr1`) one texel a pixel, mirrored its
  flip; with a tone row moved the box changes and the pillars stay black; sharpness 0 and 100
  differ; under the CRT filter and at the window resolution on is off byte for byte; after
  Downsampling at 2x the 512 x 512 picture is upscaled; at 16:9 with Full pixel off (688 GS
  pixels) the pass takes the frame's 688 columns into the box and everything outside the border
  mask is black; both keys in the start-up set at Upscaling FSR 1.0 in both blend modes, neither with Upscaling
  Off, in the CRT family;
  the open border's outer columns (`rd_present_border_test.inc`, `checkOpenBorderEdges`): at
  2340x1080 (832 columns, the frame its exact width) and 4:3, 1x and 2x, the mirror on and off,
  SCENE red with green over GS columns 1 .. W - 2 presents green outer columns, byte for byte the
  present of SCENE green everywhere, and without the strips (`rd__set_blur_border_repeat`) only the
  outer columns differ; at 16:9 (cropped) and with Full pixel off the strips change no byte;
  DISPLAY's strips are their neighbour columns' bytes at 1x and one value a row at 2x; SCENE's
  own outer columns (`checkSceneBorderRepeat`): a fogged frame whose SCENE leaves GS columns 0, 1,
  W - 2, W - 1 at the clear (the fog paints them white) and a glow-like post sprite spreading SCENE
  eight GS pixels in from each edge presents, at 16:9 Enhanced 2x with Full pixel off (the border
  mask), at 16:9 2x with it on (whole scale: cropped), at 2340x1080 with it on (open) and off
  (closed on a wide frame), and in Full pixel's window at 2560x1080 (the window's scale 2.8125,
  `ox` 1.5: texels of columns 0 and 1 in it), byte for byte the frame drawn over every column,
  with one repeat a replay, and without the repeat (`rd__set_scene_border_repeat`) differs within
  14 GS pixels of the box's edges alone; each run's `rd__scene_border_state` is the one expected;
  at 4:3 with it off (the border closed on the PS2's frame) SCENE is kept as drawn; the 48:9 strips (`checkExactEdges`) are checked one
  value a row over the texels they cover by a whole texel (from 0 to below 2k - 0.75 and from
  k (W - 2.25) + 1 on, k texels a GS pixel); the present pins hold without the strips, and with
  them differ in the outer columns alone (`checkFullPixelOnPin`),
  an old file's `window_size` among them (ignored, kept as written);
  the targets' scales include the work buffers and shadow levels at their GS sizes at every scale
  and the water's reflection block: the scene's scale (4x at 4x), its GS size under
  `g_rd.waterPs2` (`ICO_RD_WATER_SCALE=0`), both the GS size at 1x (`checkScales`); downsampling in force with a scale or a fixed size,
  not at the `window` resolution or under the CRT filter, and the supersampling measured against
  the GS grid (4x + SSAA2 is 4x, 2x + SSAA4 is 4x, 1x + SSAA2 is 2x; `checkScales`); without
  anti-aliasing 4x into 640 x 480 and into 1600 x 1200 both take the window's reduce, byte for byte
  the CPU's box average (`cpuReduce`), and 1x into 320 x 240 keeps the plain blit
  (`checkAaOffReduce`); with downsampling at 2x and 4x into 640 x 480 and 2x into 512 x 384,
  DISPLAY is the run's without it byte for byte, the downsampled DISPLAY
  (`rd__read_present_downsample`) is `cpuReduce` of it byte for byte with the same passes and no
  window reduce (`rd__last_present_reduce`), 4x + SSAA2 and 1x + SSAA2 present the downsampled 4x
  and 2x byte for byte, and on smooth gradients the downsampled presents are within 4 LSB of the
  1x present (`checkDownsample`).
- `rd_raw_test.c`: the raw packet builders outside `seki` (`rd_raw`).
- `weapon_draw_test.c`: the insect net of Gameplay's Stick row through the game's own
  `ico2/sugipon/src/weapon.c` (with `lineManager.c`, `matrixDrive.c` and the 2D layer, the rest of the
  game stubbed; recording only, no device), one run per disc for its copies of `InitWeaponGeo`,
  `WeaponGeo` and `WeaponDL`: at Insect net the layout stick is the net's kind with no torch, the boy
  beside it finds it (`CheckSwapableWeapon`) and picks it up (`PickupWeapon`: his `pickedWeapon`, the
  weapon signal's kind), and held it records `dispInsectNet`'s 17 Gouraud lines in list 11, grey
  (128, 128, 128, 128), at his hand, and no model; at Original the stick with its torch draws its
  model and no line; nothing undecoded (`weapon_draw`, `weapon_draw_<disc>`).
- `rd_replay_tool_list.cmake`: `--list --no-device` on `rd_pixel`'s dump (`rd_replay_tool_list`).
- `rd_replay_tool_keep.cmake` (`rd_replay_tool_fsr3_keep`, `rd_replay_tool_upscale_keep`; fixture
  `rd_dump`): the keep loop of a stage switch's fade under a temporal upscaler
  ([DISPLAY_LAYER.md](DISPLAY_LAYER.md#keep-frames)): `rd_pixel_keep.rddump` at `--enhanced
  --present 1280x960 --prev rd_pixel_frame.rddump --repeat 20 --stats` under `--fsr3 quality` or
  `--upscale-test 1.5` (every backend): the picture before dispatched once and nothing more
  (`dispatched 1, refused 0`), 20 keep frames held as 1:1 copies with no layer refused (`keep
  frames held 20 (keep copies 20, no keep sprite 0) ..., refused 0`), and under FSR 3.1 one present
  run with no validation error (`upscale: fsr3 ran 1 presents (... refused 0, failed 0, ...),
  validation errors 0`). A script, not a pass regex: ctest passes on any one of a list. Skips
  without the dump, and as `rd_replay_tool_fsr3` does without FSR 3.1 (exit 77).
- `rd_replay_tool_pass_dump.cmake`: `--pass-dump`, `--target` and `--aspect` on that dump
  (`rd_replay_tool_pass_dump`).
- `rd_replay_tool_velocity.cmake`: `--velocity-dump` on `rd_velocity`'s dump of a mesh moved 8
  pixels writes a PNG with moving texels, the largest motion 8 pixels, and the line names the
  moved draw's previous transform and its draw into VELOCITY; every target and the present are the
  same bytes with and without `--velocity` there and on `rd_pixel`'s dump
  (`rd_replay_tool_velocity`; fixtures `rd_velocity_dump` and `rd_dump`).
- `rd_replay_tool_fsr3_dump.cmake`: `--fsr3-dump DIR` (issue 203; `rd_upscale_capture.h`, the
  pictures F12 saves under an upscaler, from a dump) on `rd_pixel`'s dump at Enhanced in the
  1280x960 box at FSR 3.1 Quality: the line names `<dump>-scene.png`, `-velocity.png`,
  `-depth.png` and `-composite.png` with their sizes, the four are PNGs of those sizes (SCENE,
  VELOCITY and the depth at the context's render size, the composite at its display size, both from
  `--stats`), the present is the same bytes with and without `--fsr3-dump`, and without an upscaler
  the flag fails (exit 1, "no dispatch of the upscale point"), and the dispatch line says FSR 3.1
  runs in full precision by default (`fp16 off (the port's default; ...)`); SKIP where FSR 3.1
  cannot run (`rd_replay_tool_fsr3_dump`; fixture `rd_dump`). `rd_replay_tool_fsr3_fp16`: the
  same run as `rd_replay_tool_fsr3` under `ICO_RD_FSR3_FP16=on` (`[dev] fsr3_fp16 = on`, the
  half-precision path) dispatches and says `fp16 on (dev)`. The flag itself: with `--fsr3` or
  `--upscale-test`, the last replay's dispatch (the last of `--repeat`, of `--presents`), full size;
  under the display layer `--target SCENE` reads the composite, so this is the way to the
  pre-upscale SCENE at its render size. `ICO_RD_FOG_JITTER=0` (the environment) holds the fog
  dither's phase at 0 while the scene is jittered, an A/B for the same issue ([DISPLAY.md](DISPLAY.md#fsr-31-upscaling)).
- `rd_replay_tool_loss_bisect.cmake`: `--loss-bisect` on that dump runs clean on the device with one
  replay per pass and one to count them, `--passes 1-P` (the whole frame) draws the plain replay's
  picture and `--passes 1` stops the walk at pass 2; the second level's draw window: `--passes 1-P
  --draws 1-N` (every draw of the last pass) draws the plain picture, and one step with `--draws
  1-2` and one with `--mask-marks` run clean and name their last draw (`rd_replay_tool_loss_bisect`).
- `rd_replay_tool_pass_split.cmake`: that dump with `ICO_RD_PASS_SPLIT=8` draws the plain replay's
  DISPLAY picture byte for byte (`rd_replay_tool_pass_split`).
- `rd_replay_tool_prerotate.cmake`: the present into a turned swapchain through its headless twin
  (`ICO_VK_FAKE_TRANSFORM=90`, `180`, `270`: the picture turned into a texture of the turned size
  by the swapchain path's own pass and read back turned back on the CPU, `port/render/rd_prerotate.c`)
  is the identity present byte for byte, and each turned run names its twin; that dump at 640x480,
  1280x720, with `--overlay-test` (the port's UI layer) and with `--crt pvm`, and the fixtures of
  `port/render/test/fixtures/lists/prerotate.txt` (the PowerVR phone's frame, the title's castle;
  the path ran: `prerotate_turned` on every turned run) at 640x480 and 2400x1080
  ([DISPLAY.md](DISPLAY.md#the-turned-swapchain)) (`rd_replay_tool_prerotate`).
- `rd_replay_tool_pass_merge.cmake`: that dump under `ICO_RD_BLEND=storage` with the storage pass
  merge draws `ICO_RD_PASS_MERGE=0`'s DISPLAY picture byte for byte at 1x and 2x, with no more
  passes or pass switches; skips without the storage read, as on a lavapipe before Mesa 25.2,
  which has no interlock; from 25.2 lavapipe has it and the test runs
  (`rd_replay_tool_pass_merge`).
- `rd_replay_tool_snap_swap.cmake`: that dump on each blend path the device has, at 1x and 2x:
  the staticBlur sprites' snapshot swap draws `ICO_RD_SNAP_SWAP=0`'s (the copy's) DISPLAY picture
  byte for byte, and its copies plus swaps are the copy's snapshots (`rd_replay_tool_snap_swap`).
- `rd_replay_tool_keys.cmake`: every dump of `ICO_DUMPS` (a list or a folder; skips without it)
  through `rd_replay_tool --keys` at 1x, `--enhanced --resolution 2x` and `--enhanced --resolution
  2340x1080`, on the fake phone limits (`ICO_VK_FAKE_LIMITS=mali`) and again with the tile-based
  GPU's paths forced (`ICO_RD_DATE_PATH=stencil`, `ICO_RD_FOG_PATH=local`, `ICO_RD_BLUR_FOLD=1`;
  the fake limits drop the local read, so the two cannot be combined, and a device without local
  read compares the desktop set again, which the test's output says), and with those paths under
  GS state as shader data (`ICO_RD_UBER=on`: the collapsed set, config `uber`). `--keys` walks the replay
  with nothing drawn (`rd__pipeline_gather`), makes the keys it names and compares them with
  `rd__enumerate_reachable`; the test fails on a key the set lacks, which on a device is one
  first-use stall (`firstUseLine`), never a wrong picture. The union of the asked keys is left in
  `rd_replay_tool_keys/keys-<config>-<size>.txt` (`rd_replay_tool_keys`).
- `rd_perf_clock_test.c`: a replay's GPU clock against the CPU's (`port/render/rd_perf_clock.h`, issue 123), from made-up slot clocks: the issue 123 stall (the previous use's stamps at the wait's start, nothing for 250 ms, the replay's stamps written and reset again, a restarted counter, the calibrated clocks: 296.0 ms after its first submit) word for word; a trace point of the replay's own names its last stamp; without calibration the start from the wait's end (297.0 ms); calibrated clocks older than the stamps fall back to it; with no wait either, not placed; two recorded stamps unwritten (the first named, with the last written before it), none written; a list with stamps recorded and never submitted (its stamps not recorded, `listsUnsubmitted` said apart, none unwritten); a replay that had finished with an index the backend did not record (no line due); the single submission wait's long wait (340 ms, no trace) reported with its work done 378.0 ms after its last submit, word for word, a 30 ms one not reported and in the old words, a wait that found the work finished bounded by the wait's start (38.0 ms); a short buffer; the two limiters (eight idle restarts, then a stalled replay still written as its kind's first; the stalls' 32 then every 10th, the restarts' 8 then every 100th, each on its own count; a 150 ms wait a stall, a restart alone not); the GPU's own sign of a reset by kind (a stamp unwritten first, then a second run, then a restart, which a span with no GPU work makes idle and not counted) and the idle test (issue 123's stall: queued 19.5 ms after the replay before, whose wait blocked to 365 ms, busy whatever the notes; a submit after the exact end or after the bound idle by the gap; a bound past the submit, a replay before not adjacent, or no end known: the notes alone); a replay's submissions (`rd_perf_subs_judge`: the scene's submission holding list 0's end, the first unwritten, its lists, pieces and stamps, the present's list with its stamps written; the times alone without a stall's verdict; one kept; the first unwritten in the second) (`rd_perf_clock`).
- `rd_perf_more_test.c`: the cost counters' block sums and lines (`port/render/rd_perf_more.h`;
  the draws' invocations after the index compaction: 3 a triangle, 1 a triangle it left out, at
  most every triangle, 9 a triangle without the pre-pass,
  issue 179): the breaks of SCENE's pass by the first piece between (a DATE snapshot, the shadow
  count and a level, a shadow reset's stencil pass, the aura, the reduction, the crack fill, the
  glow, a lamps work buffer, a snapshot, the present, another pass; the words), a VU draw's screen
  box (inside 800 px, clipped 450, outside 0, the scissor mode's w range 1250, behind the eye the
  whole target), the costs and compare lines word for word from two made-up records of stage 42's
  shape (the two-pass blend, two DATE breaks and an aura break with their MB, three snapshots by
  why, list 0's boxes against its triangles and a list without boxes, the GPU ms a picture with
  list 11's own bucket (the pause menu's list), the pre-pass's and the draws' vertex invocations,
  the glow plans, robust access's words), a dual-source device (no two-pass clause) without the
  pre-pass (9 a triangle), a short buffer
  (`rd_perf_more`).
- `rd_perf_split_test.c`: the 10 s block's split lines (`port/render/rd_perf_split.h`), word for
  word from made-up records and pieces: the VU pre-pass's end at the compute stage (two of three
  records read against the replay before ended before it, 1.00 ms on average; one without the
  stamp and one without GPU times left out; none before: no average clause; no record: no line);
  the shadow levels by pass (each level's step and tent a picture over two timed replays, a
  missing stamp counted with no time, the count's check on SHADOW0 left out; no levels: no line);
  the stores by class and target (the stretch before list 0, list 0's SCENE over both replays,
  SHADOW0's, a piece storing nothing left out, the largest first, the whole; more entries than
  kept: the first 64, the rest in the whole); the reset (`rd_perf_split`).
- `rd_perf_rare_test.c`: a stalled replay's list 0 named by its pipelines (`port/render/rd_perf_rare.h`, issue 123): one replay's distinct pipelines and lookups (id 0 ignored, the 65th distinct one dropped and counted), the block's replays each pipeline was seen in (a replay's many lookups once; the block's table full), and the line word for word: 99 ordinary replays and a stalled one with a pipeline seen in 2 of the 100 named first with its shaders, the most used after it; none rare (numbers without names); nothing asked for in list 0; a short buffer (`rd_perf_rare`).
- `rd_perf_rank_test.c`: the 10 s block's performance lines and the run's profile (`port/render/rd_perf_rank.h`, issues 179, 211 and 123), from made-up records and timed pieces of issue 179's stage 3 play shape (16.8 of 25 fps, 59 ms of GPU work, list 3 and list 0, the aura, the reduction, three DATE snapshots, a copy, the present): GPU-bound; the byte-bound passes' fit recovering its made-up 0.10 ms a pass + 0.40 ms a MB (R^2 1.00, 36 pieces), the copies' 0.25 ms a MB, the vertex fit's 36.0 ms + 0.500 ms a thousand over 40k to 52k invocations, refused for an estimate (under the 2x spread); the ranked line word for word (list 3, list 0, the DATE breaks, the vertex estimate's refusal said); the tile loads (12.0 MB at 0.40 ms: 4.8 ms), depth stores, pass count and DATE breaks estimates; the Pixel 10 Pro Fold's stage 4 block (277 pictures, 23.0k to 36.6k invocations with the work barely following them, the copies' 0.01 ms a MB, no byte-bound fit): the vertex estimate refused with both reasons, the glow ranked first, no traffic estimate with no rate, an earlier block's 0.10 ms a MB taken (`the rate of an earlier block of this run`), the block's own good fit before it; a perfect vertex fit over a 3x spread with keep frames far off the line left out, the estimate the invocations times the slope, capped at the measured 4.2 ms VU pre-pass with the pre-pass on, a fit under 8 pictures said; the submit thread's submit not the render thread's CPU (42.4 ms, the scene line's two threads word for word, half the pictures each); 34 classes and the estimates all kept and sorted; the block in progress's profile line (10.0 s, 277 pictures, about 27.7 of 120.0 fps, the glow first; no target before the first block; nothing with no records) and the lifecycle's one-second gate; the scene, classes, rates and slowest lines' parts word for word; a render-thread-bound block ranking the walk first, a game-thread-bound one its step alone, one at the rate with no bound, one with no presents not measured; the classes of a piece (a list, an effect, the shadow count, a kind); the profile by scene (3 blocks, the median and worst picture, the median and lowest rate, the bounds, the worst block's ranking kept), a scene at the rate with no ranking, a full table of 32 scenes counting the 5 past it on its last line; the histogram's median and worst, a picture in its top bin `worst 256 ms or more`; on a tile-based GPU list 0 with the stretch before it as one entry in the ranked line (`before list 0 + list 0`, never `uploads`; every class its own entry otherwise) and in the classes line; each class after the piece before it (list 3 after list 0's full-size pass in 12 of 12); the per-pass stamps' cost line from two sets' medians (67.4 against 64.0 ms: +3.4 ms), none under 5 pictures; the scene line's draws' own vertex work beside the pre-pass's (`85k vertex invocations (the VU pre-pass's; the draws' own 156k more, 3 a triangle)`, none without the pre-pass or without triangles); a short buffer; issue 179's repairs: the vertex fit's spread rule from its own conditioning (x 1-3 against y 1, 3, 2: the base's error sqrt(3.5) under the mean 2; the same at x 101-103: 88.34, not enough spread; an exact line 0; one x for every point and under three points none) and the reporter's shape (190 pictures at 62.70k-62.74k invocations: `not enough spread`, no line), the stamps' cost paired with each stamped picture's plain neighbours (`+10.0 ms (the median of 5 pairs)`; a stamped picture between stamped ones no pair; none under five), a keep frame block bound by waits elsewhere (the pictures drawn anew 49.0 ms, the keep frames 24.0 ms, the GPU idle 10.0 ms a picture, and its candidate); the per-list VU triangles, those drawn again by a draw's later passes and the shadow volumes' summed over every record, one without GPU times included (the where table's rate card line) (`rd_perf_rank`).
- `rd_perf_gap_test.c`: the GPU's time between two timed replays (`port/render/rd_perf_gap.h`, issue 123): the first timed replay has none; a consecutive one's gap; a 340 ms idle GPU across a stall kept; 1.5 s kept with nothing skipped; two replays without timestamps between kept and counted (skipped 2); 61 s and 60 s refused (the replay the last all the same), just under 60 s kept; a first stamp before the one before ended (under 0) kept; a replay number not after the last (a restart) without one, measured from it after (`rd_perf_gap`).
- `rd_submit_queue_test.c`: the submit thread's queue (`port/render/rd_submit_queue.h`): jobs run in the order posted, numbered from 1, an empty one refused; at most `RD_SUBMIT_DEPTH` queued and running, the running job counted until it finishes (one at a time, a third post refused meanwhile); the finished jobs' times taken oldest first, once, the oldest dropped and counted past the depth, the present timed apart (`presentSplit`, the lock, the driver's call, the poll, the end: issue 123) with them; the longest present since the last take, once (1 ns for a 0 ms present, 0 for a job that presents nothing); the block's means, longest, depth, waits by the render thread and the others, lists submitted on the render thread, cleared by the take with the depth carried for the jobs still queued; the jobs queued and running of each frame slot (a running job counted until it finishes, the other slot's queued job not counted for this one) and the pictures begun beside the other slot's job (`testSlots`); a presenting picture's two lists carried through the queue (`RdSubmitJob.cl2`) and its tail's steps in order, the scene's list ended and submitted, then the present's own, then the present, a one-list job's end and submit with a present only when asked (`testTail`, `rd__sq_tail_steps`, issue 179); the GPU's end first's timed presents (`testGpuFirst`, `rd__sq_gf_class`): the issue 179 reporter's log line 562 (a 140.3 ms call, the picture before then found ended at once) and a present back at its own end read at the end of GPU work, a 5 ms call while the picture before ran 20 ms more early, the owner's Pixel's 0.6 ms calls short (no wait, not counted), the round's first long call not counted (no picture before), a long call whose picture before had already finished not counted and a failed read leaving it eligible, the 2 ms and 1 ms edges, a failed wait (VK_NOT_READY, VK_TIMEOUT, a loss, `RHI_WAIT_NONE`) unknown whatever the times, and the block's count of each finished job's sample with the last unknown's result, none where no job had one, a post clearing what a job brought; the next picture submitted ahead (`testAhead`, `rd_submit_thread.h` "ahead"): two jobs submitted at once (`rd__sq_take_unsent`), none run one at a time while either is unfinished, a third post refused, each finished in the order posted (`rd__sq_finish_sent`) with its slot's count, one at a time again once none is submitted; the present-call guard's classes (`rd__sq_guard_class`: 1.99 ms short, 2.0 ms long; begun with the later picture's work ended; a failed read or wait counted; found ended at the return or within 1.0 ms of it, 0.99 counted and 1.0 slow; half the later picture's GPU span, 20.0 of 40 ms counted and 19.99 brief, a 6 ms call at the end of 33 ms of work brief) and window (`rd__sq_guard_note`: the 4th counted call of the last 16 turns it, old counted calls leaving the window, 6 slow calls of every 16 never turning it); the GPU's idle gap's parts (`rd__sq_gap_parts`: wake-up, present call, finish, waiting for the next picture, list end, submit) summing to the gap in both shapes, the block's sums, "p of q" and the guard's counts, the 10 s clause (`rd__sq_ahead_text`) with and without its off reason and empty where nothing ran; the checks that turn the order off (a submit that moved no number, a failed wait, a loss first) (`rd_submit_queue`).
- `rd_pipe_finish_test.c`: the background finisher's choices (`rd_pipe_finish.h`): a set of 1196 keys stopped after 33 gives its batches from key 33 in the set's order, 32 a batch, the keys made meanwhile and the failed ones skipped, a batch never mixing keys with and without a destination read (the other kind's key starts the next), every key not made taken exactly once, 37 batches for 1163 keys of one kind (the last of 11), none past the end; the step after a picture: a batch in flight waits, then is taken whatever the memory or a hold; the system's signal ends the finisher, no key left ends it, a hold (late step, slow picture) and a reading under the floor wait until their time, the memory is read only when nothing else holds the batch, then a batch begins; every step's words (`rd_pipe_finish`).
- `rd_cache_name_test.c`: the Vulkan pipeline cache file's name (`rd_cache_name.h`): two builds' tables of the same modules, each in its own memory, name the same file (no build in the name); one byte of a module changed (its first, a middle one, its last), a module a word longer or shorter, renamed, its stage changed, two swapped, one dropped or added, or `RD_PIPELINE_CACHE_FORMAT` raised each name another; names joined differently do not collide; the form `pipelines-<16 hex digits>.vkcache` (34 characters), a 35-byte buffer taken, 34 and NULL refused; an empty table still names a file (`rd_cache_name`).
- `rd_bisect_plan_test.c`: the loss bisect's second-level planner against oracles: a draw that
  faults with every draw before it (1, 731 and 1,312 of 1,312) found within 12 steps, the masked
  step's verdict, a killed step counted as lost, a step without a verdict planned again,
  contradicting prefixes ending the plan, 1,000 random oracles ending within 16 steps
  (`rd_bisect_plan`).
- `rd_depth_copy_dump.cmake`: the fixtures of `port/render/test/fixtures/lists/fog_depth_copy.txt`
  (`fx-adreno`: list 4's fog on SCENE reading SCENE's depth, list 8's aura on that depth after it)
  replayed with the depth in place, copied and through a buffer, SCENE byte for byte the same
  (`rd_fog_depth_copy_dump`; `_d24s8` on `ICO_VK_FAKE_D24S8=1` without the buffer). The path ran:
  each run's `--stats` name the path asked for (`fog path inplace`, `copy`, `buffer`), the copy's run
  shows the list line's `draws>=1` and `aura_pastes_whole>=1`, and a run through the copy with
  `ICO_RD_FOG_SABOTAGE=copy` (the depth reads give 0) gives a SCENE that differs from the copy's.
- `rd_shadow_test.c`: the shadow count on the stencil (`rd_shadow`); at scene scale 4 each
  composite, not flagged above 1x, against the float bilinear of its level within 3 LSB, then with
  `RdProfile.shadowBspline` ([dev] `shadow_bspline`) against the CPU B-spline within 3 (4 on the
  fixed-function blender) and a row across the shadow falling and rising once, the softening's AA0 (at its GS size) the area box of SCENE and its composite back the
  bilinear between AA0's texels, not counted above 1x (`checkComposite4x`, `checkSoftening4x`).
  Case m (with each case o run): the shadow volumes in the scene's open pass
  (`rd__shadow_merge_force` off and on) under `ICO_RD_STORE_POISON=1`, the synthetic volumes
  through both paths and Shadow.c's model through the one draw: the count, SHADOW0-2 and SCENE
  byte for byte, list 0's pass armed and the reset taken with it on (`shadowMergeArmed`,
  `shadowMerged` 1), one render pass fewer, the count target's new-target clear left undrawn
  (`shadowClearSkipped` 1; drawn as 0x5A under the poison), nothing armed, taken or left off.
  Case o: the count resolved in one draw from the stencil view against the seven stencil-tested
  draws (`RdProfile.shadowOne` flipped between two recordings of one frame), the count at its GS
  size (`rd__shadow_count_read`), SHADOW0-2 and SCENE byte for byte for the synthetic volumes,
  Shadow.c's model and a rectangle at four sub-pixel offsets, at 1x, at scale 2 and at 1931 x 1093
  texels (fractional on both axes), each recording resolved by the path asked
  (`g_rdPerf.shadowOne`, `shadowSeven`), the one draw with its stencil read four texels a gather
  and again a texel a load (`g_rd.shadowLoad`, counted by `shadowGathered`); the one draw's table for n = 0, 1, 63, 64, 128 and 255
  against 4 n mod 256 (`checkTable`, no device). Case p, with each case o run: the count target's
  colour neither loaded nor stored between the reset and the resolve
  (`rd__store_plan_count_color`), the synthetic volumes through the one draw and the seven draws
  under `ICO_RD_STORE_POISON=1` (the dropped load clears the colour to 0x5A) with the store plan
  off and on: the count, SHADOW0-2 and SCENE byte for byte, the colour dropped only with the plan
  (`shadowColorDropped`, `storeColorDropped`), and above 1x on the one draw the scaled count
  target poisoned at every texel (`poisonFrame`;
  [WORK_BUFFERS.md](WORK_BUFFERS.md#the-shadow-counts-colour)). Its `_gl` twin compares OpenGL's
  stencil view the same way; without the view the comparison prints a line and is skipped. Case x
  (`rd_shadow_test edges`, ctest `rd_shadow_edges` and its `_gl` twin): the shadow composites'
  two kernels at scale 2, the same frames (the synthetic volumes, Shadow.c's model, a rectangle at
  +7/16) recorded with one bilinear tap (the default) and with the B-spline (`shadowBspline`
  flipped between two recordings): SHADOW0-2 byte for byte, no pass above 1x with the bilinear and
  the three composites with the B-spline, SCENE byte for byte except within N of a shadow edge (a
  composited level not constant over level texels i0 - 2 to i0 + 3, the kernels' joint support and
  a tie: N = 3 level texels), some texels differing; the |d| histogram printed (`checkEdges2x`;
  [WORK_BUFFERS.md](WORK_BUFFERS.md#the-shadow-edges-above-1x)).
- `rd_state_test.c`: the recording half of rd without a GPU: the retained-frame lookup of the slow-scene dump (`rd__retained_frame` and `rd_frame_retained`: the last closed and the one before by number, other numbers none; `rd_dump_retained_frame` writes nothing for a number outside the ring; the slow-scene dump's two steps of `rd_dump_mem.h`: the frame measured with nothing copied is the memory dump's size, copied into a block of exactly that size it is the memory dump byte for byte, a block one byte short refused, a frame outside the ring neither measured nor copied; the loss keep's copy (`rd__loss_keep_test_copy` over a fake host) the file's bytes with no host, into a block once asked and made, and with a block too small (given back), the end withdrawing the ask; the reads-only dump, `rd_dump_retained_frame_mem_reads`, the drained dump byte for byte: with no host both waits return at once, so this shows only that the mode serialises the same frame the same way; that it waits for the reads alone beside a running render thread is `rd_dump_reads_test.c`'s), the payload arena's alignment gap
  zeroed over a reused buffer's bytes (`testPayloadPad`), the sheet shader's keys in the set
  (`testSheetSet`, issue 188: no `font_sheet_ps` key on a tile-based profile at 1x and 2x with a
  1008-line output, the frame's 8 at a 3x scene, the overlay's 4 at 1080 lines, 10 with `[dev]
  sheet_shader`, a desktop profile's at 2x; `font_sheet_baked_ps`'s 10 in each; the family line's
  words), the VU fallback's set
  (`rd__vu_set_choose`, `testVuSetPolicy`: the stock Adreno 740's table row and two Turnip driver
  texts take the plain set with the start line's words, Qualcomm's driver without a row, lavapipe,
  RADV and NVIDIA the extended one, `[dev] vu_set = plain` (`ICO_RD_VU_SET=plain` or
  `ICO_RD_VU_PLAIN=1`) and the host's reason the plain one, `vu_set = extended` the extended one
  over each), the aura's measurement switch (`rd__aura_kernel_pick`, `testAuraKernelPick`: `[dev]
  aura_kernel = gs` drops the box of the aura's read of SCENE into FEED128 alone; unset, empty or
  `box` keeps it), the aura's two-pass switch (`rd__aura_box_pick`, `testAuraBox`: unset, empty,
  `auto` or another word the profile's, the on and off words over it, never on and no key of it in
  the set without a device, the pass list's name `ROWBOX`), the shadow count's colour
  (`rd__store_plan_count_color`, `testShadowCountColor`: under the plan the temporary count
  target's loaded colour goes DONT_CARE at its load and store, counted; a CLEAR, SCENE as the
  count, the plan off and no replay keep their ops; the pass list's `shadow count`), dump version 14's ticks' cameras (none in a
  the set without a device, the pass list's name `ROWBOX`), the pass area (`testPassArea`,
  `rd_state_pass_area_test.inc`: `rd__pass_area_cmd`'s boxes for a screen sprite and the aura's
  sprite on SCENE at 1x, at the phone's 848 x 448 GS frame in 2364 x 1080 texels and under Full
  pixel's crop hold every texel they cover and reach at most the pad past them; a VU grid, a draw
  on FEED128 and the sprite under DATE the whole target, a clear the end of a pass's commands; the
  pass begun at the sprite holds its box and the aura's, ends before the FEED128 draw, and its area
  is their union out to whole 32 x 32 tiles; none for a pass begun at a sprite the grid follows;
  `rd__pass_area_why`: none at the sprite, a 3D draw at the sprite before the grid and at the grid;
  the phone's paste (the aura's sprite over the frame's rect, FEED128's UVs) and list 11's
  full-frame fade, at 1x, the phone's frame and Full pixel: boxes of the whole target, the paste's
  run ending before the next FEED128 sprite, both kept whole because their draws cover the picture;
  `rd_perf_why_text`'s words for one replay and a mean over two, and cut to a small buffer; the
  switch's words), dump version 14's ticks' cameras (none in a
  tick's frame, a blended frame's round-trip), list order, defaults, state leakage,
  the alpha test's plan for every Z write, AFAIL, ATE and alpha mask (one draw where the test decides
  nothing, `testAlphaMerge`), the start-up set's VU keys by variant and with the VU vertex
  pre-pass (`testEnumerationVu`, `testEnumerationPrepass`: every program entry's key without the
  pre-pass has its `vu_main_vs` or `vu_particle_main_vs` twin with it, and the keys a phone made on
  first use, blend 4 and 12 under Z ALWAYS (as `vu_main_vs` keys) and the UI sprite under Z GEQUAL, are in the set), the tile-based
  profile's set against the desktop one, static, with dynamic depth and with dynamic depth and
  blend, with and without local read (`testTilerSet`: the desktop keys and exactly DATE's, the fog's
  local key and the fold key, none twice; printed beside the careful-set target; each set under
  `RD_PIPELINE_REACHABLE_MAX` and inside the RHI's pipeline pool less its headroom), the tile
  class's largest set (its profile with local read and the fx plan, stand-in modules), the
  pre-pass off and every state static at 2.8125 x 2.41071, 1153 keys: the 2x set
  and the `vu_np_ps` keys (the DATE pass's twins of them too), each with its `vu_ps` key in the
  set, under the same two bounds (`testTilerFracSet`), GS state as shader data's planner and set
  (`testUberSet`: a LERP, a premultiplied subtract, an unblended mask-7 pass and a DATE pass one
  key through the read; the tiler set at the phone's fractional scale at least four times smaller
  than the fixed-function one, no DATE key, the VU family at most a third, no plain twin of a key
  the read draws, the counts and families printed), and a dump's menu text sheets loading as the renderer makes them, a sheet with
  The profile line's Turnip note (`rd__turnip_note`): "; turnip: Mesa 26.3.0-devel" when `RhiLimits.mesa` holds the version, "; turnip: Mesa version not named by the driver" when it does not, nothing on Qualcomm's own driver or with no limits.
- `diag_test.c`: the crash report (also from a worker thread under a batch's pipeline note), assert, watchdog, progress (with the heartbeat's start-up set count), start-up activity file (the batch notes), device-loss restart and loss bisect (the loss noted in the activity file, the bisect stubbed: once, before the game, never again after a start ended inside it) cases, each in a child process; the symbolizer, the report file and `ico_log_limited` (above)
- `rd_tex_test.c`: the texture cache and `Texture.c` on synthetic TIM2 files, and a text texture
  that could not be uploaded named once in the log, the game's own textures never
  (`textUploadLogChecks`) (`rd_tex`). `slotReloadChecks` (issue 174): a slot `tex_Init` hands the
  next stage, loaded with a picture of the same size and format, gets a new texture (one create,
  no in-place update) and the old texture keeps its texels for one frame tick and is destroyed
  after two. `threadPixels`: thirty replays handed to the renderer's own
  thread without waiting (`rd__replay_frame_async`) while the test's thread, the game's side,
  records the next frame through the texture cache and updates a texture of its own (each change
  waiting for the replay's reads, `rd__texlock_wait`): every replay run there and SCENE as drawn on
  one thread; the counts printed (not on OpenGL). On lavapipe the frame slots are apart (the
  timeline sync), so each replay's walk runs while the submit thread ends and submits the one
  before (RHI.md "Frame slots and the submit thread"): the race check for that partition. `threadSync`: in the sync mode a picture is
  waited for and not counted as handed over (`rd_submit_async` false), with the thread on it is
  until the drain (not on OpenGL). `threadRoomAhead` (not on OpenGL; with
  `ICO_RD_SUBMIT_THREAD=0`, the output given a size so the pictures present): the
  display's wait ahead through `rd__thread_room_hook` in place of `rhi_wait_present_room`, a
  picture handed over that presented ends by making the next one's wait for room; held there, the
  test's `rd_update_texture` and `rdtex_find` make no read wait; the next picture takes it (none
  inside its reads), a picture after one that made none is counted inside; the 10 s clause's
  text; SCENE byte for byte across the pictures; with `ICO_RD_ACQUIRE_AHEAD=0` the seam is never
  asked. `threadOriginal` (not on OpenGL; run last, after `threadRoomAhead` so the pictures
  present): Frame rate Original with a gate recording where it ran; without the render thread
  thirty frames replayed inside the step (the reference SCENE and DISPLAY, the presents' records
  `RD_PRESENT_IN_STEP`); with it each frame `rd_end_frame` closes is handed over
  (`rd_submit_async` true after it, `rd_last_present_info` naming it at once), the gate on the
  test's thread every time, the frames it presented while told busy counted as waits for the
  picture before, the presents on the submit thread, the 10 s clause's words, and SCENE and
  DISPLAY byte for byte the reference's; the gate leaving out every second frame: 15 pictures of
  30, the same pixels; under `ICO_RD_ORIGINAL_ASYNC=0` every frame replayed inside the step
  (`rd_submit_async` false), the same pixels; and the busy skip made certain where there is a
  submit thread: one frame handed over, its submit job held unfinished inside the submit
  thread's hook (`rd__submit_test_hook`: after the job's submit, before its present, so
  `rd_thread_submit_unfinished` stays true; the harness's output is offscreen with no swapchain,
  so the job has no present of its own, and the held job is what the busy rule reads), as a
  driver's present that blocks (released after at most 120 s, a hang's bound: a wait for it fails
  rather than hangs); with the render thread's part of busy idle (`rd__thread_picture_busy_render`),
  `rd__thread_picture_busy` true (deleting the submit thread's part of it fails here); a gate
  answering `RD_GATE_BUSY` when told busy as `window_orig_gate` does: four frames while held are
  left out, and after the release one more is handed over, so the gate runs 6 times, `busySkips`
  is 4, 2 are handed over and run on the render thread, the clause says "skipped: render thread
  busy", and SCENE is the handed-over frames'. The GPU's end first (`threadPresentFree`,
  `rd_submit_thread.h`; issue 179), wanted or not at the thread's start
  (`rd__submit_test_gpu_first`; the device table wants it only on Android), on a faked GPU and
  driver (`rd__submit_test_gpu`: a job's GPU time begins after its faked submit and after the
  job before's; the driver's present call waits for that end, returns 0.3 ms before it, returns
  at once, waits every second time, returns at the end of the submission before the newest (with
  one picture at a time the job before's GPU time, line 562 of the issue 179 reporter's log; with
  the next submitted ahead the presented job's own), or lasts 5 ms while the job before runs; the verdict's one
  wait after a call of 2 ms or more waits for the job before's faked end, except in one of the
  two cases of the job before's end: there it is lavapipe's own, `rhi_last_submitted` and
  `rhi_wait_value_ns`, the phone's path; the two times the verdict reads, the call's length and
  the wait's, are the fake's own by arithmetic on its stamps, `RdSubmitTestGpu.callMs` and
  `waitMs`, so a pause the machine puts into the test's threads is in neither) with the walk faked
  (`rd__thread_test_hook` at `RD_READ_WALK`), the test's thread closing a frame every tick with
  the window's busy rule. These cases run on a simulated clock, not the machine's
  ([TESTING.md](TESTING.md#time-in-tests)): the fake's waits, the ticks, the walk and the submit
  thread's own clock (`RdSubmitTestGpu.nowMs`) are the test's, the clock moves only when every
  thread is at rest (the thread layer's test hooks, `ico_thread_test_hooks`), to the earliest
  time waited for, so the pictures a second below are counted in simulated seconds and are the
  same on any machine under any load (the whole test takes about 35 s where it took 115).
  Wanted, the ticks run first until the verdict is taken
  (`rd_thread_submit_gpu_first_verdict`; a case that takes none, until its jobs are made: a
  condition, with 4000 ticks as the hang's bound), then 50 measured ticks; each case also runs
  without the rule. Before these cases the verdict's exact counts are asserted with no clock at
  all (`pfScripts`): through the same render and submit threads, each present's call length, the
  read of the picture before, the wait's success and its length come from a script
  (`RdSubmitTestGpu.prevFinished`, `callMs`, `sampleWait`, `waitMs`), every tick's picture is
  drained before the next, and the tally must be the script's arithmetic to the count: the first
  present not counted (no picture before it) and the short ones not, on at the 16th sample; on
  with exactly `RD_GPU_FIRST_NEED` of `RD_GPU_FIRST_SAMPLES` at the end of GPU work and off with
  one fewer, at the boundaries of `RD_GPU_FIRST_CALL_MS` and `RD_GPU_FIRST_NEAR_MS`; still on
  with one sample displaced past 1 ms (what a loaded runner's wall clock once did to one of 16);
  off with every call early; no verdict from long calls that begin with the picture before
  finished; a window of `RD_GPU_FIRST_LATE` that ends undecided cleared and the verdict from the
  next window's samples alone; failed waits unknown and not counted; a failing read of the
  picture before leaving the call eligible; and the same with the wait the backend's own on
  lavapipe's counter (none unknown). The rule's own behaviour, its verdict forced on at the start
  (`rd__submit_test_gpu_first(2)`): a present that waits for its own GPU end, 45 ms pictures at
  40 ms, at least three quarters of 1000/45 a second and 1.3 times the rule-off rate, 20 ms
  pictures and the presents that wait every second time or return 0.3 ms early every tick less a
  fifth, 45 ms keep frames every one, every job's wait made (`rd__submit_gpu_first_waits`),
  frames handed over beside it (`rd_thread_gpu_wait_posts_take`), every backend wait returning
  true (`rd__submit_gpu_first_waited`) and the faked GPU time waited out (the driver's present
  call after the wait finds nothing owed, by the faked clock), the GPU holding one
  picture at a time (each job's recorded submit at or after the job before's faked GPU end, a
  check shown first to find a broken order; the backend's `rhi_gpu_progress` showing the job
  before finished by each submit). The verdict, with the witness (the picture before read just
  before each call, by the faked clock): the own-end present sampled never counts (the picture
  before always finished) and makes no wait; a present that returns at once (the owner's Pixel)
  makes only short calls, no verdict, no rule wait, no sample wait, none counted; 1 ms pictures at
  10 ms with a 5 ms call one in eight reach no verdict after 300 presents, no sample wait, the long
  calls counted as the picture before already finished (the fake's submit waits that 1 ms of work
  out, so the premise holds however the machine runs two jobs back to back); a present back at the
  end of the job before's work, 45 ms at 40 ms (on lavapipe's counter, on the faked GPU, with the
  witness's read failing every time, and after 280 light jobs whose first window of 256 ends
  undecided with every call short), gets it on with every counted sample at the end of GPU work
  (the fake's wait after such a call is 0) and none unknown, then at least three quarters of
  1000/45 a second and the rule-off posts less a fifth; 5 ms calls while the job before runs (60
  ms GPU) get it off, 16 counted, fewer than `RD_GPU_FIRST_NEED` of them at the end of the GPU
  work. Every case whose verdict is wanted reaches it, `RD_GPU_FIRST_SAMPLES` counted, inside one
  window of `RD_GPU_FIRST_LATE` timed presents with none unknown (`rd__submit_gpu_first_tally`),
  and no sample wait is made after it. How many presents come before a verdict in these cases is
  the machine's (the short calls while the faked GPU is not yet a picture behind): printed, and
  exact only in `pfScripts`. `ICO_TEST_SCHED_MS=n` puts a pause of n ms after every third faked
  present and sample wait (a machine that takes the thread away there): the same checks hold. The cases with the verdict forced on above run one picture at a time
  (`rd__submit_test_ahead(0)`), the order the ways back return to; the sampled present back at the
  end of the job before's work runs ahead after its verdict (`rd_submit_thread.h` "ahead"): every
  measured job submitted in that order and waited for by the waiter (`rd__submit_ahead_tally`, the
  fake's `waitValue` at that job's faked end), none by the submit thread, no skip for the submit
  thread's sake, no present call waiting for GPU work (by the faked clock nothing owed as any
  call's wait began: exact; the call's times by the wall clock are printed, not bound: a loaded
  runner stretches them). The ahead order's rate requirements (the verdict on
  from the start, a 1.5 ms present call, an 8 ms walk, 40 ms ticks, the present back at the end
  of the job before's work): 33 ms pictures 48 of 50 presented and 37.5 ms pictures 98 of 100 (25
  a second less two ticks), both with the one-at-a-time chain's cost of issue 179's reporter's
  log (2.4 to 4.7 ms from a GPU end to the next submit: a 1.0 ms wake-up after each GPU end the
  fake's waits return at, the call, a 2.2 ms submit); the 37.5 ms case is run a third time in the
  same run one picture at a time (the verdict on, `rd__submit_test_ahead(0)`: the order before the ahead one),
  which must present at most 97 of 100 and fewer than the ahead order (its chain passes the tick:
  the phone's loss in ordinary play reproduced), with no job submitted ahead and every job's GPU end waited for by
  the submit thread (at 33 ms the chain fits inside the tick in either order, so no twin is run);
  48 ms at least 20.0 a second with the faked GPU busy at least 97 % of the measured span and, in
  the same check, every job submitted ahead, at least three quarters before the picture before's
  GPU end, no submit thread wait and no way back taken (the counts that tell the orders apart on a
  loaded runner, where the busy share alone does not); 60 ms at least 16.0; each less what the
  machine took from the case's run without the rule (its control: that run keeps the faked GPU
  fed too), none skipped for the
  submit thread, no present call waiting for GPU work as above, no long call counted by the
  guard as waiting for the later picture; the 37.5 and 48 ms cases again with 6 of every 16
  present calls 6 ms long while the later picture's work runs on keep the order (some calls
  classed slow, none counted) and the same rate requirements, half of the jobs, not three
  quarters, submitted before the picture before's GPU end. The ways back: a
  present that waits for all the work submitted (`PF_BLOCK`, ahead from the start) turns the
  order off by the guard within its window (4 to 16 presents with a later picture submitted, at
  least 4 of them counted as waiting for the later picture's work and none as slow: the fake's
  reads of that work, `laterFinished`),
  then one picture at a time with no present call waiting for GPU work (as above) and the rates
  above; the waiter's
  wait forced to fail (`vkr_test_force_wait_result`, VK_NOT_READY, the device not lost) turns it
  off, then one at a time; a start after a lost one (`ICO_LOSS_ROW=1`) never runs it (no waiter
  wait). Every case without the rule, and every case whose verdict is not on, makes no waiter
  wait, no present ahead and no job submitted ahead; where such a case made none of the rule's waits and
  nothing of the ahead order, yet its pair's counts differ by more than a fifth of the ticks, the
  pair is measured once more and the same bound read on it (the two runs come one after the other:
  a stretch the machine takes from one is not in the other). SCENE and DISPLAY are byte for byte the runs'
  without the rule. It is the render thread's program to run under
  ThreadSanitizer, as `audio_pull_test`: the `asan` preset with `-DICO_SANITIZE=thread` into a
  build folder of its own (`build-host/linux-x64-tsan`), `--target rd_tex_test`, run with
  `TSAN_OPTIONS=halt_on_error=1` under `setarch x86_64 -R`; a report is a failure.
- `rd_tex_pool_test.c`: the texture decode pool against the game thread's decode, 200 textures of
  every format and TEXA mode with levels and queued updates, the bounded queue's fallback, and on a
  device the uploads' alpha scans, byte for byte (`rd_tex_pool`; 77 without a device;
  [TEXTURES.md](TEXTURES.md#tests)).
- `rd_vu_frac_test.c`: the pixel side at a fractional scale, CPU only (`rd_vu_frac`): the truth
  table of `rd__vu_pixel_fs`, `rd__planes_dropped` and `rd__screen_planes_want` over the profile
  flag, the preset, the exact blend, nine scales (whole and fractional on either axis), the two
  filters, a texture with and without GS levels, the chain clip plane and the entries; the
  start-up set at 2.8125 x 2.41071 being the 2x set and one `vu_np_ps` twin per `vu_ps` key; the
  `vuNoPlanes` count; with a device, the twin taken where either build of `vu_np_ps` is made (the
  `_nodual` one alone being a device without dual-source blending: `rd__vu_np_made`) and the
  planes kept where neither is; and in the embedded SPIR-V every input of `vu_np_ps`, `vu_texa_np_ps` and
  their `_nodual` builds at location 0, 1 or 2 with `vu_ps`'s type and interpolation there, and
  `vu_ps`'s inputs matching the outputs of every VU vertex shader that draws (the main shaders,
  the programs' entries and their plain builds).
- `rd_count_straight_test.c` (`rd_count_straight`, CPU): the window (floor(f) + 2, 3 to 6) and the
  gate; both entries' sums written out in C (`shadow_count_ps`'s loops with their skips and held
  texel, the window's N x N terms) over random stencils at the Pixel 4 XL's scales (with its bars
  and with Full pixel's crop), the PowerVR phone's, 2x and 1x: every GS pixel the same bits, no box
  wider than its window; the words. `rd_count_straight_ab.cmake` (`rd_count_straight_ab`,
  `rd_count_straight_sabotage`): the fixtures of `lists/count_straight.txt` with
  `ICO_RD_COUNT_STRAIGHT=0` and `1` at the Pixel 4 XL's and the PowerVR phone's settings: the self-test
  passed, every PNG byte for byte, the same draws and passes, at least one count by the window over
  the list; `_sabotage`: refused, none by the window, the same bytes
  ([WORK_BUFFERS.md](WORK_BUFFERS.md#the-shadow-count-by-a-fixed-window)). No device: SKIP.
- `rd_depth_alone_test.c` (`rd_depth_alone`, CPU): the gate (asked, Vulkan, the self-test passed),
  `ICO_RD_DEPTH_ALONE`'s words, a copy picked without a device (both aspects, counted), the
  `--stats` words. `rd_depth_alone_ab.cmake` (`rd_depth_alone_ab`, `rd_depth_alone_sabotage`): the
  fixtures of `lists/depth_alone.txt` with `ICO_RD_DEPTH_ALONE=0` and `1` (the fog inside SCENE's
  pass asked) at the Pixel 4 XL's setting and at 2x with the fog's copy path: the self-test passed,
  every PNG byte for byte, the same draws and passes, at least one copy without its stencil over the
  list; `_sabotage` (the list's first fixture alone): refused, none without the stencil, the same
  bytes ([WORK_BUFFERS.md](WORK_BUFFERS.md#the-depth-copied-without-its-stencil)). No device: SKIP.
- `rd_snap_tile_test.c` (`rd_snap_tile`, CPU): the gate (asked, Vulkan, the self-test passed),
  `ICO_RD_SNAP_TILE`'s words, and the live quads' arithmetic (`rd__snap_tile_span`,
  `rd__snap_tile_copies`, `snap_tile_quad_vs`'s in C) over 4000 random maps, clamped and
  repeated: every pixel centre `shadow_tile_mark_ps`'s rule keeps live lies under its block's
  quad at one of the copies. `rd_snap_tile_selftest` (`frames`, `ICO_RD_SNAP_TILE=1`,
  `ICO_RD_DATE_PATH=snapshot`, a 640x448 scene at 2x, 16:9, Full pixel): the start-up self-test
  passed, then its three frames (a shadow in a corner, shadows at the edges, no shadow) with the
  B-spline composites off and on, SCENE byte for byte with the tiles off and on, no validation
  error; `rd_snap_tile_sabotage` (`ICO_RD_SNAP_TILE=sabotage`): the self-test refused, the unit
  off. `rd_snap_tile_ab.cmake` (`rd_snap_tile_ab`, `rd_snap_tile_ab_sabotage`): the fixtures of
  `lists/snap_tile.txt` at the Pixel 4 XL's setting with DATE by the snapshot,
  `ICO_RD_SNAP_TILE=0` and `1`: the self-test passed, every PNG byte for byte, no fewer passes, at
  least one composite over the live tiles over the list; `_sabotage`: refused, none tiled, the same
  bytes ([RENDER_POST.md](RENDER_POST.md#the-shadow-tiles-on-the-snapshot-path)). No device: SKIP.
- `rd_date_area_test.c` (`rd_date_area`, CPU): the gate; `ICO_RD_DATE_AREA`'s words; the pass's
  area and load op (`rd__date_area_form`) over the Pixel 4 XL's play take, the whole target and the
  last texel, refused (the pass unchanged) for empty takes, takes past an edge and a pass with no
  colour, the sabotage's area one texel right and cut to the pass; without a device a pass kept
  whole and counted, the self-test asking nothing, the `--stats` words. `rd_date_area_selftest`
  (`selftest`, `ICO_RD_DATE_AREA=1`, a 640x448 scene at 2x): the start-up self-test passed, the
  unit on, no validation error; `rd_date_area_sabotage` (`ICO_RD_DATE_AREA=sabotage`): the
  self-test refused, the unit off. `rd_date_area_ab.cmake` (`rd_date_area_ab`,
  `rd_date_area_ab_sabotage`): the fixtures of `lists/date_area.txt` at the Pixel 4 XL's setting
  with DATE by the snapshot, `ICO_RD_DATE_AREA=0` and `1`: the self-test passed, every PNG byte for
  byte, the same draws and passes, at least one snapshot over its area that is a part of the target
  over the list; `_sabotage`: refused, none over its area, the same bytes
  ([WORK_BUFFERS.md](WORK_BUFFERS.md#the-date-snapshots-pass-over-its-area)). No device: SKIP.
- `rd_sheet_half_test.c` (`rd_sheet_half`, CPU, `ICO_RD_SHEET_HALF=0`): the gate's every reason
  and the first that holds; the target's size (3042x1440 to 1521x720, odd sizes up); the sheets
  target's blend (a lerp's colour SCENE's own and its T `T (1 - f)`, an add's T kept, A written)
  and no other key's (SCENE's, the overlay's, a subtractive mode); the composite's (ONE,
  SRC_ALPHA, RGB); `ICO_RD_SHEET_HALF`'s words; off, the hooks take nothing (the temporaries'
  slots as before, no depth kept, no key added, the replay's state as it was) and the `--stats`
  words. `rd_sheet_half_selftest` (`selftest`, `ICO_RD_SHEET_HALF=1`, a 640x448 scene at 2x): the
  start-up self-test passed, the slot reserved, the unit on, no validation error;
  `rd_sheet_half_sabotage` (`ICO_RD_SHEET_HALF=sabotage`): the self-test refused, the unit off.
  `rd_sheet_half_ab.cmake` (`rd_sheet_half_ab`, `rd_sheet_half_ab_sabotage`): the fixtures of
  `lists/sheet_half.txt` at the Pixel 4 XL's setting with DATE by the snapshot,
  `ICO_RD_SHEET_HALF=0` and `1`: the self-test passed, each fixture's sheets reduced and refused
  and its picture's largest level difference and pixels over 2 levels printed
  (`tools/png_level_diff.py`), at least one sheet reduced over the list; `_sabotage`: refused,
  none reduced, every PNG the same bytes, the same draws and passes. `png_level_diff_selftest`:
  the measure on three known pictures; `png_level_diff_sabotage` (`WILL_FAIL`): the count over 1
  level instead of 2 must fail ([WORK_BUFFERS.md](WORK_BUFFERS.md#lists-4-6s-sheets-at-reduced-size)).
  No device: SKIP.
- `rd_shadow_rects_test.c` (`rd_shadow_rects`, CPU): `ICO_RD_SHADOW_RECTS`'s words; the bands
  (`rd_srect_bands`) over 600 random grids: at most the cap asked, every marked pixel inside one,
  no pixel in two; their texels (`rd_srect_texels`) at the Pixel 4 XL's scale, 2x, 1x and 3x with a
  Full pixel crop: no texel in two rectangles, every texel whose centre lies in a band drawn; the
  per-copy map (`rd_sb_map_axis_n`) over 20000 maps, each interval inside `rd_sb_map_axis`'s and
  their hull its. `rd_shadow_rects_selftest` (`frames`, `ICO_RD_SHADOW_RECTS=1`,
  `ICO_RD_DATE_PATH=snapshot`, a 640x448 scene at 2x, 16:9, Full pixel) and
  `rd_shadow_rects_selftest_stencil` (`ICO_RD_DATE_PATH=stencil`): the start-up self-test passed,
  then the shadow tiles' three frames (one caster in a corner, two casters apart, none) with the
  B-spline composites off and on, SCENE byte for byte with the rectangles off and on, the two
  casters' count and composite over rectangles of fewer texels than their box, no validation error;
  `rd_shadow_rects_sabotage` (`ICO_RD_SHADOW_RECTS=sabotage`): the self-test refused, the unit off.
  `rd_shadow_rects_ab.cmake` (`rd_shadow_rects_ab`, `rd_shadow_rects_ab_sabotage`): the fixtures of
  `lists/shadow_rects.txt` at the Pixel 4 XL's setting with DATE by the snapshot,
  `ICO_RD_SHADOW_RECTS=0` and `1`: the self-test passed, every PNG byte for byte, the same passes,
  at least one count and one composite over rectangles over the list; `_sabotage`: refused, none
  over rectangles, the same bytes
  ([WORK_BUFFERS.md](WORK_BUFFERS.md#the-shadows-over-the-volumes-rectangles)). No device: SKIP.
- `rd_tail_depth_test.c` (`rd_tail_depth`, CPU): the dead point (the last kept touch, an unknown
  command, list 10's first ordinal), the writes-off key and every field that refuses it, the
  depth-off state and scale rules, `ICO_RD_TAIL_DEPTH`'s words, a replay's verdict without a device
  (kept for the self-test), the `--stats` words, list 11 apart (the menu's draw without the depth,
  a Z write, DATE, PRIM.AA1 or depth view keeping today's pass, a Z test taking the read-only form,
  a textured draw at a fractional scale taking the form without the depth only where its check
  passed, the verdict taken only where the depth is read after the replay, `ICO_RD_L11_NODEPTH`'s
  words). `rd_l11_pass_test.c` (`rd_l11_pass`, `rd_l11_pass_sabotage`): three synthetic paused
  frames with SCENE's depth read after the step (the effects depth forced), list 11 apart off and
  on: SCENE's colour and depth byte for byte, the form without the depth and the read-only form
  each ran, a list that writes the depth kept; `_sabotage`: that list taken without the depth and
  its depth apart ([WORK_BUFFERS.md](WORK_BUFFERS.md#the-last-step-without-scenes-dead-depth)). No
  device: skipped. `rd_tail_depth_ab.cmake` (`rd_tail_depth_ab`,
  `rd_tail_depth_sabotage`): the fixtures of `lists/tail_depth.txt` with the fades fold off, the
  store plan and its poison, `ICO_RD_TAIL_DEPTH=0` against `1` (and `writes` at the Pixel 4 XL's
  setting) at the Pixel 4 XL's setting, Enhanced 2x and without dual-source blending: the self-test
  passed, every PNG byte for byte, the same draws, no more passes, the replays each fixture
  declares, over the list at least one draw changed and one dead Z write left out with the writes
  alone; `_sabotage`: refused, nothing changed, the same bytes
  ([WORK_BUFFERS.md](WORK_BUFFERS.md#the-last-step-without-scenes-dead-depth)). No device: SKIP.
  `rd_release_on_default.cmake` (`rd_release_on_default`, registered from `rd_tail_depth.cmake`):
  the five exact units on in every build behind their start-up self-tests (the VU passes' early
  twins, the shadows over the volumes' rectangles, the DATE snapshot's pass over its area, the
  depth copied without its stencil, this one) held to the build's default on `fx-lightning-0300`
  at a 640x448 window under `--game-selftests` (the checks their frames draw through alone): with
  no word of the five, each first ask names
  "the build's default, on in a release" and each self-test passed; with each word at 0 and the
  five checks alone (`ICO_RD_CHECKS_ONLY`), each state line off by its word and no self-test
  passed. No device: SKIP.
  `rd_check_record_runs.cmake` (`rd_check_record_runs`, registered from `rd_tail_depth.cmake`):
  the start-up self-tests' record (`rd_check_record.h`) for every recorded unit asked in the build
  through five `--game-selftests` runs of their checks alone (`ICO_RD_CHECKS_ONLY`) on
  `fx-lightning-0300` at a 640x448 window with `ICO_CHECKS_FILE` and `ICO_RATECARD_VERSION` set:
  no file, none taken and each pass written; the same key, each verdict taken ("not rerun");
  `ICO_RATECARD_SKIP` set, each record not taken with its words; the lean entries' and the
  rectangles' lines edited to failed with `ICO_RD_FLAT_HW=1`, both off ("failed on ..., not
  rerun"), the last step's taken, the flat draws' record not taken for the word; another build,
  each test run again and written under it. No device: SKIP.
- `rd_glow_box_ab.cmake` (`rd_glow_box_ab`, `rd_glow_box_sabotage`, `rd_glow_box_checksabotage`): the fixtures of
  `lists/glow_box.txt` with `ICO_RD_GLOW_BOX=0` and `1` (the glow's WORK2 into WORK0 in one pass,
  in two) at the Pixel 4 XL's and the PowerVR phone's settings: every PNG byte for byte, one pass
  more a reduction in two passes and at most one draw more, at least one in two passes over the
  list, the start-up check passed in run B; `_sabotage`: `=sabotage` (the rows pass one GS texel
  of U on) must change a target; `_checksabotage`: `=checksabotage` (the same in the check alone)
  fails the check, no reduction in two passes, every target the same bytes
  ([WORK_BUFFERS.md](WORK_BUFFERS.md#the-glows-reduction-in-two-passes)). No device: SKIP.
- `rd_glow_cleanup_ab.cmake` (`rd_glow_cleanup_ab`): `lists/glow_cleanup.txt`,
  `ICO_RD_GLOW_CLEANUP_SKIP=0` against `=1` at the Pixel 4 XL's window with the start-up checks:
  the skip's self-test passed, at least one clean-up sprite not drawn over the list, the same
  presented bytes ([RENDER_PERF_2.md](RENDER_PERF_2.md#the-glows-clean-up-skipped-in-a-lamps-picture)).
  No device: SKIP.
- `rd_glow_band_test.c` (`rd_glow_band`, CPU): the verdict from each input (the switch, each of the
  lamps' answers, the source's format, an empty band, a band of every row, rows past the target),
  `ICO_RD_GLOW_BAND`'s words, a rows pass asked without a device (over every row, counted), the
  `--stats` words. `rd_glow_band_ab.cmake` (`rd_glow_band_ab`, `rd_glow_band_sabotage`): the
  fixtures of `lists/glow_band.txt` with the reduction in two passes (`ICO_RD_GLOW_BOX=1`) and
  `ICO_RD_GLOW_BAND=0` against `1` at the Pixel 4 XL's and the PowerVR phone's settings: the
  self-test passed, every PNG byte for byte, the same passes, no more draws, at least one rows pass
  over the lamps' rows alone that leaves a row out over the list; `_sabotage`: refused (failed at
  texel), none banded, the same bytes
  ([WORK_BUFFERS.md](WORK_BUFFERS.md#the-glows-rows-over-the-lamps-band)). No device: SKIP.
- `rd_ro_stencil_test.c` (`rd_ro_stencil`, CPU): the rule that leaves a read-only pass's stencil
  untouched (`rd__ro_stencil_rule`) against a model of the stencil's users over 20000 synthetic
  frames (the shadow window's volumes and resolve tests, DATE's bit and the shadow tiles' marks set
  and tested in one pass, read-only passes inside a live window): no untouched pass holds a draw
  with a stencil mode (the guard's test, `rd__ro_stencil_violates`), some passes untouched, none
  without the load op or off, the sabotage twin (a live window untouched too) caught; the guard's
  truth table and the why texts; the form's table (`rd__ro_stencil_form`: the load op NONE, else the
  layout, `ICO_RD_RO_STENCIL=layout` the layout alone). `rd_ro_stencil_ab.cmake` (`rd_ro_stencil_ab`): the fixtures of
  `lists/ro_stencil.txt` (the shadow window's) at the Pixel 4 XL's setting on the VkRenderPass
  path (`ICO_VK_LEGACY_PASSES=1`, the phone's; dynamic rendering's read-only pass takes the cut in
  `rd_fog_ro_ab`), the fog read in place,
  `ICO_RD_RO_STENCIL=0` against the default (the load op NONE) and against
  `ICO_RD_RO_STENCIL=layout` (the Vulkan 1.1 form, forced): every pass-dump PNG and the picture
  byte for byte, the same passes and draws, no guard hit, the third run's form "layout", at each
  setting at least one read-only pass with its stencil not loaded in each form
  ([RENDER_PERF_3.md](RENDER_PERF_3.md#the-shadow-breaks-stencil)). No device, or neither form:
  SKIP.
- `rd_glow_rows_test.c` (`rd_glow_rows`, CPU): the glow's paste rows bound (`rd__glow_rows_bound`)
  against a row model of the chain on 3000 synthetic lamp sets (lamps at the top and the bottom
  edge, one row, none, WORK2 whole; CLAMP, and REPEAT on a period at, above or not known; the
  blur's taps with stale WORK1 rows past WORK0's, or none; WORK0 at 96, 128 and 256 rows): every
  model-lit SCENE row inside the bound, rows left out in more than a third of the cases, the
  sabotage twin (every window one source texel narrower, no row of slack) caught in more than a
  tenth; a lamps case at the phone's shape, the forms refused, `ICO_RD_GLOW_ROWS`'s words.
  `rd_glow_rows_ab.cmake` (`rd_glow_rows_ab`, `rd_glow_rows_sabotage`): the fixtures of
  `lists/glow_rows.txt` at the Pixel 4 XL's setting with the pass area on (`ICO_RD_PASS_AREA=1`;
  the opening's with list 11's dim and fade left out, `--nop 11:26,11:61`, so its paste's pass
  ends at the paste),
  `ICO_RD_GLOW_ROWS=0` against `1`: every pass-dump PNG and the picture byte for byte (SCENE in RGB: its alpha after the
  paste is dead), the same
  passes and draws, at least one paste over its rows that kept fewer SCENE rows than SCENE holds;
  `_sabotage`: the bound's first half dropped, some picture apart
  ([RENDER_PERF_3.md](RENDER_PERF_3.md#the-glows-paste-over-its-rows)). No device: SKIP.
- `rd_aura_alpha_test.c` (`rd_aura_alpha`, CPU): `fx_frame_ps`'s above-1x box on the aura's
  AURA_WORK into WORK0 (two loops under CLAMP with a crop and TEX0 sizes, each row's rounding,
  MODULATE with TCC, FBA) against `fx_aura_alpha_ps`'s 9 x 14 window with clamped weights, written
  out in C, at random steps, sample points, sizes and alphas and texel by texel at the phone's
  geometry; the window holds the box; the gate and each refusal; the shader's tap lists.
  `rd_aura_alpha_ab.cmake` (`rd_aura_alpha_ab`, `rd_aura_alpha_sabotage`): the fixtures of
  `lists/aura_alpha.txt` with `ICO_RD_AURA_ALPHA=0` against `1` at the Pixel 4 XL's setting and at
  2x: the self-test passed, every PNG byte for byte, the same passes and draws, at least one sprite
  by the entry over the list; `_sabotage`: refused (failed at texel), none by the entry, the same
  bytes ([RENDER_PERF_2.md](RENDER_PERF_2.md#the-auras-alpha-into-work0-at-fixed-taps)). No device:
  SKIP.
- `rd_aura_lerp_test.c` (`rd_aura_lerp`, CPU): `fx_frame_ps`'s path for the aura's moved paste
  (the coverage, U and V by `gs_div_trunc_rcp`, LINEAR or nearest, `fx_axis` under CLAMP or REPEAT
  with a crop and TEX0 sizes, TEXA, `fx_tfx`, the alpha test, the As factor) against
  `fx_aura_lerp_ps`'s, written out in C with `gs_math.hlsli` itself: the phone's sprite over a grid
  of SCENE and its last rows, 400 random sprites (sizes, scales, UVs before and past the texture,
  TEX0 sizes short of it and past it, colours) texel by texel, the same output; the gate's twelve
  refusals each counted by its reason and each refused form but FBA's, the key's and the size's shown to differ
  somewhere; the shader's statements and no loop. `rd_aura_lerp_ab.cmake` (`rd_aura_lerp_ab`,
  `rd_aura_lerp_sabotage`): the fixtures of `lists/aura_move.txt` at the Pixel 4 XL's setting
  without the local read, the move on, `ICO_RD_AURA_LERP=0` against `1`: the self-test passed,
  every PNG byte for byte, the same passes and draws, at least one moved paste by the entry over
  the list; `_sabotage`: refused (failed at texel), none by the entry, the same bytes
  ([RENDER_PERF.md](RENDER_PERF.md#the-auras-moved-paste-by-its-own-entry)). No device: SKIP.
- `rd_post_lean_test.c` (`rd_post_lean`, CPU): `ICO_RD_POST_LEAN`'s words, the slots, the gate
  (the phone's paste and motion blur taken with PABE, FBA and CLAMP either way where the entry
  allows; another RGBAQ, the paste's FIX 100 or FBA, the motion blur's FIX 129 and the straight-line
  gate's refusals refused with their reasons), the entries' float arithmetic against the integers
  it stands for over every value (the GS bilinear's step, the motion blur's lerp by FIX 0..128,
  MODULATE by 128, the premultiplied add by 128, the alpha with PABE and FBA), no branch keyword in
  either entry. `rd_post_lean_ab.cmake` (`rd_post_lean_ab`, `rd_post_lean_sabotage`): the fixtures
  of `lists/post_lean.txt` with `ICO_RD_POST_LEAN=0` and `1` at the Pixel 4 XL's setting with and
  without the local read, Enhanced 2x and without dual-source blending: every PNG byte for byte,
  the same passes and no fewer draws, the same insides seen, at least one inside of each entry
  drawn lean over the list; `_sabotage`: refused (failed at texel), none lean, the same bytes
  ([RENDER_PERF_2.md](RENDER_PERF_2.md#the-pastes-and-the-motion-blurs-lean-entries)). No device:
  SKIP.
- `rd_fold_dead_test.c` (`rd_fold_dead`, `rd_fold_dead_sabotage`, CPU): list 11's dead last sprites
  (`rd_fold_dead.c`) against a model of the run drawn: 400,000 random runs of up to 8 full-frame or
  bar lerps (factor 0, 0x80 or between) over a texel on each kind of row, applied under the GS's
  floor and the blender's nearest level, whole and without the sprites the rule calls dead; colour
  and alpha must match, and the letterboxed cutscene's own run (dim, brightness, fade, bars) must
  give the dim alone. `--sabotage` takes every factor-0 sprite and must differ.
- `rd_reduce_window_test.c` (`rd_reduce_window`, `rd_reduce_window_sabotage`, CPU): the reduction
  into the window's image (`rd_reduce_window.c`): its map of the image's pixel to the reduction's
  SCENE texel against the box blit's own read (the pixel centre's place in the turned viewport,
  `rd__turn_rect`, blit_vs's turn of it, the source window, nearest) over every quarter turn, four
  picture sizes (the Pixel 4 XL's 3040x1440 among them), whole and inset boxes, source crops,
  mirrored or not and whole offsets (327,905,664 pixels, none may differ), and the present's rule
  against its model over every combination of its facts. `--sabotage` reads the turn the wrong way
  round and must differ.
- `rd_reduce_window_ab.cmake` (`rd_reduce_window_ab`): the fixtures of
  `test/fixtures/lists/reduce_window.txt` at the Pixel 4 XL's setting on the VkRenderPass path,
  upright and turned (`ICO_VK_FAKE_TRANSFORM=90`, the present turned in one pass):
  `ICO_RD_REDUCE_WINDOW=0` against the default, the presented picture byte for byte, the traffic
  ledger at least one pass fewer where the form was taken (the reduction's pass, and a black clear of
  DISPLAY flushed as a pass of its own with it); at least one take in each form; the sabotage on
  the first take must change the picture; on the first fixture in each form,
  `ICO_RD_REDUCE_WINDOW=0` with `--present-linear` (the present of one texel a pixel read with the
  settings' linear filter, as before the nearest read) the same bytes as without it, and the tool's
  `present: N read linear at one texel a pixel` with N above 0.
- `rd_sheet_price_test.c` (`rd_sheet_price`, CPU): the rc bench's sheet fold rows' run finder on
  synthetic command streams: the boat's shape (a list 5 run of 21 members with a state command
  between each pair, a shorter run of another texture before it) found at its indices; runs split
  by another action, a texture change and a list change, the longest taken; each condition of
  the member's rule broken alone refuses it; fewer than 4 members no run; the rows' names, taps
  and depth words ([RENDER_PERF_3.md](RENDER_PERF_3.md#the-boats-stacked-sheets-priced)).
- `rd_try_rows_test.c` (`rd_try_rows`, CPU): the rc bench's experiment rows (`rd_try_rows.h`):
  the rows' names (under 96 bytes, distinct, beginning "tryrev:", "v124:" or "v125:", priced, or exact and saying so: the fog by the
  depth test's pair, the flat entry's row over a refused self-test and the second-source guard's
  four levels, seven in all; "no second-source guard" a priced bound); with no row in force no scene factor, the aura
  row off and the fade not taken; the fog's flat tint's test (list 4 under the fog's effect, an
  untextured full-frame sprite; another list, effect, texturing, primitive or space refused) and no
  tint skipped without its row or a replay; the one-draw passes' rule (the pass's first draw under
  the one-pixel scissor, the rest left out, another pass or none as it is); the bench's switch
  without a device puts each row in force and back; the "v125:" rows on frames it builds (a mesh
  table of its own, no device): lists 1 and 2's knock-out offered where either has an action,
  list 2's walk offering the blended second passes' row where a list 2 VU command has the alpha
  test and blending on and choosing the largest blended draw (no box measured: the most vertices;
  list 1's larger mesh and a skinned command not taken; none without blending), the blended
  second pass's rule (split 2 with its blend on taken out, the rest in order) and nothing taken
  or skipped outside a replay's list 2, the frame rate counter's rows offered only with a drawer
  and counted only under their row; the flat entry's row over a refused self-test not offered
  where no self-test failed, in force by the switch (the entry still off without a refusal), its
  draws counted under it; the second-source guard's rows not offered without a guard in force.
- `rd_l0_price_test.c` (`rd_l0_price`, CPU): the rc bench's list 0 price rows (`rd_l0_price.h`):
  the rows' names (under 96 bytes, distinct, beginning "list 0", priced) and their DrawCB words
  (0 to 3, the words `vu_pixel_price` reads); the price entry of every fragment slot (the lean
  nd entries the discard-free one, the s, a and b entries the discarding one, the lean entries'
  early twins the early one, every other slot none); the entries' slot names; the fragment slots
  within 232 (`rd_list_draws.h` `RD_LIST_DRAWS_FS`) ([RENDER_PERF_3.md](RENDER_PERF_3.md#list-0s-fragment-work-priced)).
- `rd_vtx_price_test.c` (`rd_vtx_price`, CPU): the rc bench's vertex price rows (`rd_vtx_price.h`):
  the rows' names (under 96 bytes, distinct, beginning "list 0's" or "list 3's" but never the cost
  split rows' "list 0: " or "list 3: ", ending "(vertex price)"), which are exact and which SCENE
  pass each changes; the half count and the split point (whole triangles, a split only from 6
  triangles, its halves the draw); the vertex shaders that draw a VU mesh (`vu_main_vs`, the
  native draw's six, the plain path's, the program entries but the particles'); no account line
  before it is armed; the passes' count under list 3's empty row without a device (list 0's draw
  kept, list 3's left out, a pass begun on no target, as the crack fill's own pass is, or on
  another target ends the count, so their draws are drawn) ([RENDER_PERF_3.md](RENDER_PERF_3.md#the-vertex-and-binning-side-of-the-big-passes-priced)).
- `rd_vfetch_rows_test.c` (`rd_vfetch_rows`, CPU): the rc bench's vertex fetch rows
  (`rd_vfetch_rows.h`): the rows' names (under 96 bytes, distinct, each beginning "vfetch" and its
  letter), the scene's counts (34220 triangles, 290 draws of 118); every triangle's words (each a
  finite float's bits, the verdict word drawing it, its corners inside the target, the grid's
  areas summing to the target's); the picture hash; the ranking line from synthetic results
  ([ANDROID_DIAGNOSTICS_BENCH.md](ANDROID_DIAGNOSTICS_BENCH.md#the-vertex-fetch-rows)).
- `rd_gpuclock_test.c` (`rd_gpuclock`, CPU): the rc bench's calibration pass (`rd_gpuclock.h`):
  the span of its two stamps and what it takes out of the picture's GPU time and display wait
  (a wait shorter than the span held at 0; a missing stamp or one out of order changes nothing),
  the stamps' indices, the GPU clock files' line (every kgsl file named, read once) and the
  sample that reads nothing where no file read at the probe
  ([ANDROID_DIAGNOSTICS_BENCH.md](ANDROID_DIAGNOSTICS_BENCH.md#the-calibration-pass)).
- `rd_pass_order_test.c` (`rd_pass_order`, CPU): a picture's pieces in their order with their
  median GPU times (`rd_pass_order.h`) from three synthetic timed replays: each piece's median,
  two like pieces of one replay (the glow's WORK0 passes) kept apart by their rank, a piece one
  replay lacks ("in 1 of 3"), the order by mean place, the bytes a piece asked for, the line's
  words and its sum of medians, an even count's median, a short buffer ending in "...", and the
  line with nothing timed ([RENDER_PERF_3.md](RENDER_PERF_3.md#where-the-gpus-time-sits-by-pass)).
  Then the VU pre-pass's two passes with the record's rows changing from replay to replay, and a
  DATE snapshot of changing area: one row each (not one a size), the sizes as a range
  (`record 1024x7-15`), no "in K of N"; and the twin: a full pass of another size is another row.
- `rd_vu_pp_rows_test.c` (`rd_vu_pp_rows`, CPU): the VU pre-pass records' content key
  (`rd_vu_pp_rows.h`): equal inputs one key, a float of the matrix, the stream's place or the
  vertex count changed another, a byte moved from one part to the next another (the sabotage twin
  without the parts' lengths collides there), an empty part not a missing one; the unchanged
  count between two pictures' keys as a multiset (one key recorded three times against two: two
  unchanged; the twin that reuses a key counts three), a still picture all unchanged, a moved view
  none; the rows' words and names, the default sweep's rows (every row but compute and stores), no
  row without a device
  ([RENDER_PERF_3.md](RENDER_PERF_4.md#the-vu-pre-passs-passes)).
- `rd_mblur_axis_test.c` (`rd_mblur_axis`, CPU): `ICO_RD_MBLUR_AXIS`'s words, every reason's words,
  the slot's name; the table's values against `fx_mblur_ps`'s statements in C floats at every texel
  of the Pixel 4 XL's play (3.75 x 3.214 with and without Full pixel's crop), its title (5.9375 x
  2.8125), the self-test's cases, 3042 x 1440 and 40 random geometries (every texel proven at the
  phone's and the self-test's), and again with the divide two ulps either way and the add and the
  product rounded the other way; the crop's round; the refusals (scale 0, an empty rect, a quotient
  past the division's proof); the play's table bytes, its shift and a table past 4096 refused; no
  branch keyword in the entry. `rd_mblur_axis_ab.cmake` (`rd_mblur_axis_ab`,
  `rd_mblur_axis_sabotage`): the fixtures of `lists/mblur_axis.txt`, each replayed after itself
  (`--prev`), with `ICO_RD_MBLUR_AXIS=0` and `1` at the Pixel 4 XL's setting (Full pixel) with and
  without the local read, Enhanced 2x and without dual-source blending: every PNG byte for byte, the
  same passes and no fewer draws, the same insides seen, at least one inside by `fx_mblur_axis_ps`
  over the list; `_sabotage`: refused (failed at texel), none by it, the same bytes
  ([RENDER_PERF_2.md](RENDER_PERF_2.md#the-motion-blurs-axis-table)). No device: SKIP.
- `rd_shadow_clip_ab.cmake` (`rd_shadow_clip_ab`, `rd_shadow_clip_sabotage`; with
  `rd_shadow_box_test.c`'s clip cases in `rd_shadow_box`): the fixtures of `lists/shadow_box.txt`
  with `ICO_RD_SHADOW_CLIP=0` and `1` (the shadow count's box from the volumes' vertices, from their
  triangles clipped to the picture) at the Pixel 4 XL's setting (`ICO_VK_FAKE_LIMITS=moltenvk`,
  `ICO_VK_FAKE_NO_DST=1`, Enhanced 3040x1440, Full height) and the PowerVR phone's: every PNG byte
  for byte, the same draws and passes, `stats: shadow clip on` with the box no larger than the
  vertices', a count boxed on the fixture with volumes; `_sabotage`: `=sabotage` (the box cut at
  the middle column) must change a target of a fixture with volumes
  ([WORK_BUFFERS.md](WORK_BUFFERS.md#the-shadows-over-the-volumes-box)). No device: SKIP.
- `rd_water_test.c`: the surfaces that render to and sample from textures (`rd_water`).
- `texpack_disc_test.c`: the PCSX2 names of every texture on the disc (the walk of
  `port/render/texpack_walk.h`), and how many of a pack's files they reach (`texpack_disc`).
- `texpack_e2e_test.c`: the texture pack end to end on the real pieces (`texpack_e2e`).
- `texpack_export_test.c`: the texture export's core on TIM2 files it makes: the names written are
  the level-alone candidates, each PNG at the padded size, a file already there kept, short and
  24-bit CLUTs refused, a repeated texture one file and a duplicate, the manifest's counts and
  flags, a second run writing nothing, a stopped and a dry run (`texpack_export`); `--disc` a dry
  export of the disc against `texpack_names.txt` and a cancel (`texpack_export_disc`).
- `texpack_load_test.c`: the DDS and PNG loaders on files built in memory; with a pack, its files
  (`texpack_load`, `texpack_pack_files`).
- `texpack_name_test.c`: XXH3, the swizzle and the names against PCSX2's rules (`texpack_name`).
- `texpack_test.c`: the pack's index and loader on fake files (`texpack`).
- Helpers: `mesh_env.h` (the mesh tests' game stubs), `vu_models.h` (synthetic models),
  `sheet_ref.c`/`.h` (the sheet-text shader on the CPU; its constants also as data, `SheetLook`,
  for candidate looks the shader does not have, the default look the constants:
  `rd_sheet_bake`'s looks section), `above1x_ref.c`/`.h` (the above-1x
  kernels and the fog's formula on the CPU, written from their definitions).

- `rd_draw_pattern.cmake` (`rd_draw_pattern_mali`, `rd_draw_pattern_powervr`,
  `rd_draw_pattern_adreno`, `rd_draw_pattern_desktop`; `rd_draw_pattern.cmake`; issue 179): the
  draw pattern gate ([TESTING.md](TESTING.md#the-draw-pattern-gate)): the fixtures of
  `test/fixtures/lists/draw_pattern.txt` ([TESTING_FIXTURES.md](TESTING_FIXTURES.md)) once each
  under the profile's fakes with `rd_replay_tool --stats --game-selftests`, every count of each
  fixture's line in `test/draw_pattern/<profile>.txt` equal (the GPU draws and passes, the VU draw
  merge's draws, GPU draws, merged and alone, code 36's pairs fused, kept apart and each reason,
  under one pipeline already, the two-pass blend's draws drawn twice, their VU triangles and its
  colour pass alone, the pipelines made); a change fails with each count's old and new value and
  the sentence to update the table and name the change in the release's device checklist; a table
  marked `ungenerated` fails with the command that writes it (the target `rd_draw_pattern_tables`,
  `-DWRITE=1`). The path ran: the profile's fakes in each run's log, the game self-tests' line,
  every count's line, each fixture's declared `prepass_vertices` under `mali` and `desktop`, the
  two-pass blend's draws over the list under `mali`; SKIP without a device.

- `rd_diag_notes_test.c` (`rd_diag_notes`; `rd_diag_notes.cmake`, CPU): the display line's width
  note and the upload ring's grow words (`rd_diag_notes.c`, issue 179): the line at the start, the
  frame's width changed alone written once more with ` (written again: the frame's width changed
  from 512)`, later changes alone not, a change with another reason written without the words;
  the ring's words with no ring before, made and never used, made and used (`; the 32 MB ring it
  replaces was made 41.2 s before, last used 0.08 s before for 31 MB`), a new ring's note; short
  buffers cut and ended.
- `rd_ledger_test.c` (`rd_ledger`; `rd_ledger.cmake`, CPU; [SCENE_LEDGER.md](SCENE_LEDGER.md)):
  the scene ledger's tally and text from synthetic scenes. A model left out by each reason in
  ten ticks, twice in each, five of them between ticks: its row reads `never drawn; left out by
  <the reason's words> in 10 ticks (5 with the cameras between ticks), 20 draws or parts` (the
  port's tests in pictures, between ticks; the whole object's box `times`), and the header's
  counts. A model built and never drawn nor left out reads `never drawn, no reason recorded, 1
  mesh built`, before the drawn rows, counted in the header; carried into the next stage it reads
  `built before the stage began` while a drawn or left out row is not carried. A drawn row reads
  back with `sscanf` as put in (831 ticks, 1662 draws, two a tick counted as one tick). The
  replay's half added into the game's (one row a name). The table full: 256 rows in order, five
  names past it counted, a known name still found, stray rows and reasons ignored; a long name cut
  to 23 bytes, no name `(no name)`. The effects line (`none`; fog's last strength, shadow
  volumes' triangles). The text's bounds: 58 rows, 48 listed and `10 more models not listed`,
  every line the ledger's and under 1500 bytes, a 40-byte buffer cut and ended, no buffer
  nothing. The kept stages: the last four, oldest first, then the stage in play. The cost: a
  draw's tally over 4 million calls under 40 ns on average or within six times a control loop of
  the same additions in the same run. One model one row from the call sites' name sources (the
  mesh's name cut to 23 bytes, a model pack's `<model> part 12` cut inside `part`, the box cull's
  and the hide's whole name, for names of 10, 18 and 30 bytes); the row cache looked up only at a
  new id or epoch. A row hidden by the game's flag reads `hidden by the game's flag (its display
  flag off) in 3 ticks` and the header counts it apart from rows with no reason; a drawn row's
  triangles hidden by the content table and drawn over an overlap; an unnamed `(a grid)` row of
  the draw filter. The rows listed (issue 221): past 60 rows the game hid, a model built in the
  stage and never drawn (10790 triangles, then one of 12) and a model left out at times are
  listed, in that order before the hidden ones, and 15 rows counted. Textures: the counts line, the failed ones by name with why, the replaced ones
  by name, the table bounded at 256. The cost of a busy tick (3000 draws of 300 meshes, 60 box
  drops, 100 skips) over 2000 ticks, printed and under 250 us.
- `rd_shape_test.c` (ctest `rd_shape`; [CRASH_LOGS.md](CRASH_LOGS.md)): the draw shape audit's pure
  part with the shapes of issue 179's start: the compaction's own test (one merged compacted draw a
  pass at 0) and its coverage line word for word with nothing play drew that it did not; the
  twins' test's replay 28 (seven compacted draws in one pass at 0, 15 .. 90, five not a multiple
  of 4, two fillers alone read back, twin draw passes); play's frames (two passes of four draws,
  three misaligned each, one filler-only, zero-area cull draws) and the 10 s line word for word,
  emptied after; the ring's pass line word for word, the oldest of 37 passes dropped; the fillers
  from counts texels (a call keeping nothing counted, calls past the texels not read); replays of
  other frames numbered 0 in no tally; a test drawing a class makes it covered; every text cut
  at its buffer.
- `rd_loss_test_pick_test.c` (ctest `rd_loss_test_pick`; [CRASH_LOGS.md](CRASH_LOGS.md)): which
  start-up check copy a loss names: the wait's submission before the first open one, the newest
  stamped copy when the backend names none (an unstamped one never), none when it names another
  replay or there is no copy.

- `rd_volume_pairs_test.c` (`rd_volume_pairs`, `rd_volume_pairs_selftest`, `rd_volume_pairs_sabotage`; `rd_volume_pairs.cmake`): the shadow volumes' shared side quads left out (`rd_volume_pairs.c`, `rd_volume_pairs_plan.c`; [RENDER_PERF_2.md](RENDER_PERF_2.md#the-shadow-volumes-shared-side-quads)). `cpu`: hand-made pairs (two prisms on one edge: one pair, four triangles left out; none with a sign flipped, a corner's z or x one unit off, a thin quad, an untagged strip), the cut over 300 random grid meshes (every kept triangle once, in its list's order, four triangles a pair), the same meshes on a CPU rasterizer with the GPU's rules (corners snapped at 0.5x to 3.75x, one owner a shared edge, interpolated depth, GEQUAL, `INCR` and `DECR` mod 64): the stencil drawn whole and cut the same where every fragment passes or every one fails, and where the stored depth lies across the volumes every differing sample lies under left-out triangles of which some pass and some fail (a sliver); the sabotaged cut (the increments alone) differs in most scenes; all of this the earlier form (every shared pair); then the exact form: hand-made pairs (the same primitives: one pair; a far corner one unit off: no match; the other diagonal, and the same diagonal with a triangle's corners in another order: refused and counted while the earlier form pairs them; a corner outside the limit: no candidate; the sabotage twin: the increment alone) and 200 random meshes of mixed winding (a third of the caster triangles clockwise, extruded with the opposite sign) with the stored depth across the volumes: the stencil drawn whole and cut by the exact form the same byte for byte in all 200 scenes, the earlier form differing in most, the sabotage differing; the cut's time on five lamps-size strips (the quickest of 200, held under 5 ms outside sanitizer builds). `frames`: the renderer at Enhanced 2x, the start-up self-test passed (the exact pairs the same in every band) and the unit on, the bench's force off, its earlier form, and back; `sabotage` (`ICO_RD_VOLUME_PAIRS=sabotage`): refused, off. 77 (SKIP) without a device.
