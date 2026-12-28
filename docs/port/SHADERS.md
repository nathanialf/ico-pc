# Shaders

The port's shaders are HLSL in `port/shaders`, compiled at build time by DXC to SPIR-V for Vulkan
and signed DXIL for Direct3D 12 and embedded in the program as byte arrays; the one compiler at
run time is Direct3D 11's, which compiles the embedded sources
([Direct3D 11: run-time compile](#direct3d-11-run-time-compile)). This document covers the build, every source file, the binding scheme, the constant
layouts shared with C and the tests. Which entry the [replay](ARCHITECTURE.md#terms) binds for what
is [RENDER.md](RENDER.md); the VU programs' rules are [VU1_PROGRAMS.md](VU1_PROGRAMS.md); the
interface that loads the blobs is [RHI.md](RHI.md).

## Files

| path | what it holds |
| --- | --- |
| `cmake/IcoShaders.cmake` | `ico_add_shader`, `ico_shaders_library`, the DXC flags |
| `port/shaders/CMakeLists.txt` | every entry: name, file, entry point, stage, defines, suffix |
| `port/shaders/embed_shaders.py` | the manifest to `shaders_gen.c`/`.h`, with the blob checks |
| `port/shaders/common.hlsli` | what every shader shares: FrameCB, DrawCB, the `DF_*` flags, sampling, outputs, the destination read, vertex helpers |
| `port/shaders/gs_math.hlsli` | the GS integer arithmetic, scalar, valid HLSL and C |
| `port/shaders/sheet_text.hlsli` | the sheet texel arithmetic of `font_sheet_ps`, mirrored on the CPU (the tests' oracle and the renderer's bake at 1x and 2x) |
| `port/shaders/vu_common.hlsli` | what the VU program shaders share ([VU1_PROGRAMS.md](VU1_PROGRAMS.md)) |
| `port/shaders/crack_test.hlsli` | the crack filler's test (`crack_at` and its parts), read by `blit.hlsl`'s crack fill and count and by `fog_lut.hlsl`'s `fog_crack_ps` ([RENDER_POST.md](RENDER_POST.md#crack-filling-above-1x)) |
| `port/shaders/box_fixed.hlsli` | the area box above 1x over a fixed window of taps at immediate offsets from one base texel, the rows written out (`GS_BOX_WINDOW_9X13`), for a lean entry that reduces a scaled target by the box on both axes: `fx_box9x13_ps` ([RENDER_PERF.md](RENDER_PERF.md#the-glows-reduction-at-fixed-taps)) |
| `port/shaders/tone.hlsli` | the colour adjustment (Options > Picture's Gamma, Picture brightness, Contrast, Saturation): PCSX2's shade boost arithmetic, `tone_adjust` ([DISPLAY.md](DISPLAY.md#presentation)) |
| `port/shaders/shader_consts.h` | the C side of the byte layouts and constants |
| `port/shaders/*.hlsl` | the families, below |
| `port/third_party/fsr1/` | AMD FidelityFX Super Resolution 1.0's `ffx_a.h` and `ffx_fsr1.h` with their `LICENSE` (MIT), vendored unmodified, included by `fsr1.hlsl` ([Vendored shader code](#vendored-shader-code)) |
| `port/shaders/test/` | the shader tests and `hlsl_shim.h` |
| `port/test/gs_blend_test.c` | a standalone CPU program on the GS blender's drift |

## The build

`cmake/IcoShaders.cmake` runs one DXC invocation per entry and target.
`ico_add_shader(<name> <file.hlsl> <entry> <stage>)` registers an entry (stage `vertex` or
`fragment`, `vs` or `ps` accepted; profiles `vs_6_0` and `ps_6_0`); `DEFINES <D=V>... SUFFIX <s>`
compiles the same entry with macros (DXC `-D`) under the key `<name><s>`.
`ico_shaders_library(<target>)`, after the last entry, writes the manifest and builds the static
library holding `shaders_gen.c` with `shaders_gen.h` on its public include path
(`cmake/IcoShaders.cmake`, header comment).

**Flags.** SPIR-V: `-spirv -fspv-target-env=vulkan1.0` with `-fvk-b-shift 0`, `-fvk-t-shift 16`,
`-fvk-s-shift 32`, `-fvk-u-shift 48` (all spaces), so a register number is the
[RHI](ARCHITECTURE.md#terms) slot and the Vulkan binding is the slot plus 0, 16, 32 or 48. Both
targets: `-O3 -WX -I port/shaders` and `-I` each directory of `ICO_SHADER_THIRD_PARTY_DIRS`
(`port/third_party/fsr1`) (a shader warning fails the build; no `-Zi`, no debug info in the blobs)
(`cmake/IcoShaders.cmake` (`ICO_DXC_SPIRV_FLAGS`, `ICO_DXC_COMMON_FLAGS`)). An entry registered
with `HLSL2018` (`ico_add_shader(... HLSL2018)`) is compiled with `-HV 2018` for both targets: the
FSR 1.0 entries, whose vendored headers use the vector `?:` that HLSL 2021, DXC's default, refuses
("condition for short-circuiting ternary operator must be scalar").

The SPIR-V target is Vulkan 1.0 (SPIR-V 1.0) so the blobs load on Vulkan 1.0 drivers (Android 8,
issue 158). The shaders use only Vulkan 1.0
capabilities: `Shader`, `InputAttachment`, `SampleRateShading` and `ImageQuery`, the built-ins
`Position`, `PointSize`, `VertexIndex`, `FragCoord`, `FragDepth` and `SampleId`, dual-source
`Index`, `EarlyFragmentTests`, structured buffers as `Uniform` + `BufferBlock`, storage images
with an explicit format, and the interlock pair through `SPV_EXT_fragment_shader_interlock` (no
draw parameters, wave operations, 8/16-bit types, push or specialization constants, variable
pointers, demote or memory model). DXC 1.9.2609.5 emits the same instruction stream at 1.0 as at
1.1, so only the module header's version word differs: one set serves every Vulkan version.
`tools/spirv_header_diff.py OLD NEW` compares two blob sets with that word masked (the check run
when the target moved), and the `spirv_check` test (`tools/check_spirv.py`, gate `version`) holds
every module's header to 1.0. Contingency: if a future shader needs a later SPIR-V, add a second
blob column (the 1.0-targeted blob beside it) to the manifest and an `RhiLimits.spirvMax`, and
pick the column at pipeline creation; do not raise the single target.

**Outputs.** Each entry writes `<build>/shaders/<name>.spv` and, with `ICO_SHADERS_DXIL` on (the
default), `<name>.dxil`. With Ninja or Makefiles a second DXC command writes a `-MF` dependency
file, so a header edit rebuilds only the shaders that include it; other generators depend on every
`.hlsli` (`ico_add_shader`). `ICO_SHADERS_DXIL=OFF` compiles SPIR-V only, recording `-` for the DXIL
file; the presets without the D3D12 backend set it (`linux-arm64`, `android-arm64`, `ios-moltenvk`,
`macos-moltenvk`) and the library then defines `ICO_SHADERS_NO_DXIL` for its users
(`cmake/IcoShaders.cmake`; `CMakePresets.json`).

**Embedding.** `ico_shaders_library` writes `manifest.txt` (one `name|stage|entry|spirv|dxil` line
per entry, replaced only when it changed) and runs
`embed_shaders.py MANIFEST OUTDIR "DXC <version>"` (the version from `dxc --version`), which writes
`shaders_gen.h` and `shaders_gen.c`: the byte arrays and the table `g_icoShaders` of `IcoShaderBlob`
(name, stage, SPIR-V and its length, DXIL and its length or NULL and 0, the entry point),
`g_icoShaderCount`, and `ico_find_shader(name)` (NULL for an unknown name). It also checks the
blobs: SPIR-V must be a whole number of words starting with the magic `0x07230203`; DXIL must be a
DXBC container whose hash is not zero, since D3D12 refuses an unsigned container without
experimental shader models (`port/shaders/embed_shaders.py`). The stage values equal
`RhiShaderStage`; the entry name is what Vulkan's `RhiShaderDesc.entryPoint` takes.

**No compiler.** DXC is a build tool from `tools/fetch_deps.sh` (`tools/toolchain/deps/dxc`), or the
path in `ICO_DXC`. Without it (or without Python) `ICO_SHADERS_AVAILABLE` is false, every
`ico_add_shader` does nothing, and `ico_shaders_library` logs `shaders not built: no DXC at ...`
(`cmake/IcoShaders.cmake`).

## The families

Every source in `port/shaders`, one line each (entries from `port/shaders/CMakeLists.txt`; detail in
each file's header comment):

| file | entries | what it draws |
| --- | --- | --- |
| `sprite.hlsl` | `sprite_ui_vs`, `sprite_world_vs`, `sprite_ps` and its `ICO_SPRITE_COMP` build (`sprite_comp_ps`, and `sprite_comp_ps_nodual` for the two-pass blend, with its DATE form `sprite_comp_date_ps` and `sprite_comp_date_ps_nodual` under `ICO_SPRITE_COMP_DATE`: the shadow composites' and levels' path alone, [RENDER_POST.md](RENDER_POST.md#the-shadow-composites-by-their-own-entry)), its `ICO_SPRITE_REDUCE` build (`sprite_reduce_ps` and `sprite_reduce_ps_nodual`: the reduction's hardware sprite above 1x without DATE, the above-1x kernel and the GS's levels, [RENDER_PERF.md](RENDER_PERF.md#the-reduction-above-1x-by-its-own-entry)), its `ICO_SPRITE_FLAT` build (`sprite_flat_ps` and `sprite_flat_ps_nodual`: an untextured screen draw, the vertex colour, the alpha test and the outputs alone, the pause menu's dim among them, [RENDER_PERF.md](RENDER_PERF.md#untextured-screen-draws-by-their-own-entry)), its `ICO_SPRITE_A1X` build (`sprite_a1x_ps` and `sprite_a1x_ps_nodual`: a textured screen draw above 1x without DATE, the GS's levels and the fades fold, the softening's SCENE into AA0, [RENDER_PERF.md](RENDER_PERF.md#screen-draws-above-1x-by-their-own-entry)), its `ICO_A1X_FORM` builds of `sprite_a1x_form_ps` (`sprite_a1x_loads_ps`, `sprite_a1x_pairs_ps`, `sprite_a1x_quads_ps`, `sprite_a1x_fixed_240x206_ps`, `sprite_a1x_fixed_239x180_ps`, `sprite_a1x_fixed_380x161_ps`, each with its `_nodual`: the softening's SCENE into AA0 by one form of the area box alone, [RENDER_PERF_2.md](RENDER_PERF_2.md#one-entry-a-form)), `sprite_texa_ps`, `date_snap_ps`, `sprite_aa1_*`, `sprite_stq_*`; the planes build: `sprite_plane_*_vs`, `sprite_stq_plane_*_vs`, `sprite_ps_planes`, `sprite_texa_ps_planes`, `sprite_stq_ps_planes` | screen-space prims in GS window coordinates: TEXA per texel before the filter, the DATE snapshot, PRIM.AA1 lines and triangles with a coverage attribute, perspective-correct STQ, and screen-prim triangles evaluated from their planes the same at every frame width |
| `blit.hlsl` | `blit_vs`, `blit_ps`, `blit_depth_ps`, `blit_tone_ps`, `blit_depth_tone_ps`, `blit_scene_ps`, `soft_fold_ps`, `box_reduce_ps`, `aa_reduce_ps`, `depth_resolve_ps`, `depth_upsample_ps`, `depth_down_ps`, `flick_tiles_ps`, `camera_probe_ps`, `crack_fill1_ps` (`CRACK_REACH_1`: the crack fill for a reach of 1 texel, [WORK_BUFFERS.md](WORK_BUFFERS.md)) | the present's box blit, the MSAA resolve's colour copy and the shadow count's resolve passes (`blit_ps`); the present's blit with the scene's depth (`blit_depth_ps`); the two with the colour adjustment (`blit_tone_ps`, `blit_depth_tone_ps`, `tone.hlsli`: the present's box blit while a Picture tone row is not 50); the present's box blit from SCENE through the reduction's steps where the reduction was not drawn, and DISPLAY drawn from SCENE on demand (`blit_scene_ps`, [RENDER_POST.md](RENDER_POST.md#the-present-from-scene-off-by-default-until-measured)); the reduction with the screen softening's composites applied to each SCENE texel it reads, and a SCENE owed its softening drawn again (`soft_fold_ps`, group 2 t1, s1, t2 and t3, [RENDER_POST.md](RENDER_PERF.md#the-softening-in-the-reduction)); the shadow count box-reduced to the GS size; the supersampled DISPLAY box-averaged; the MSAA depth resolved (smallest sample) and spread over samples; SCENE's depth at the GS frame's size for the lamps' WORK2 above 1x (`depth_down_ps`, the depth at the texel nearest each GS pixel's sample point less a slope bias, or the farthest of the four around it, [RENDER_LAMPS.md](RENDER_LAMPS.md#the-lamps-glow-for-less) `RD_LAMPS_LOWRES`); a release candidate's flicker watch, the presented picture (DISPLAY, or SCENE through the reduction's steps) through a fixed grid of bilinear taps into one texel a tile (`flick_tiles_ps`, made only in the rc program's start-up set and by `rd_replay_tool`'s watch, [ANDROID_DIAGNOSTICS_FLICKER.md](ANDROID_DIAGNOSTICS_FLICKER.md#the-flicker-watch)); a test probe |
| `blend_int.hlsl` | `blend_int_vs`, `blend_int_ps` | the GS integer blend between two RGBA8 UINT textures for feedback passes, no hardware blending |
| `fx_sprite.hlsl` | `fx_rect_vs`, `fx_sprite_ps` and its `ICO_UINT_SRC` (`fx_sprite_u_ps`), `ICO_FX_FRAME` (`fx_frame_ps`), `ICO_FX_FRAME` with `ICO_FX_PASTE` (`fx_paste_ps`), `ICO_FX_REDUCE` (`fx_reduce_ps`), `ICO_FX_MBLUR` (`fx_mblur_ps`: the motion blur alone, [RENDER_PERF.md](RENDER_PERF.md#the-motion-blur-by-its-own-entry); with `ICO_FX_DST_LOCAL` too, `fx_local_mblur_ps`: the same on the local read, [RENDER_PERF.md](RENDER_PERF.md#the-motion-blur-by-its-own-entry-on-the-local-read); with `ICO_FX_MB_FORMS`, `fx_mblur_forms_ps`: its forms, DISPLAY's taps addressed directly or by hardware bilinear taps, [RENDER_PERF.md](RENDER_PERF_2.md#the-motion-blurs-forms); with `ICO_FX_MB_FORM` too, each form alone: `fx_mblur_direct_ps`, `fx_mblur_two_ps`, `fx_mblur_one_ps`), `ICO_FX_CONST` (`fx_const_ps`), `ICO_FX_FRAME` with `ICO_FX_MASK` (`fx_mask_ps`: the glow's mask alone, [RENDER_PERF.md](RENDER_PERF.md#the-glows-mask-by-its-own-entry)), `ICO_FX_PLAIN` (`fx_plain_ps`: a sprite without a blend or a destination read, [RENDER_PERF.md](RENDER_PERF.md#sprites-without-a-blend-by-their-own-entry)), `ICO_FX_BLEND` (`fx_blend_ps`: a sprite blended over its destination read from the snapshot, [RENDER_PERF.md](RENDER_PERF.md#blended-sprites-by-their-own-entry)), `ICO_FX_BOX` (`fx_box9x13_ps`: `fx_plain_ps` with the area box over 9 x 13 taps at immediate offsets, `box_fixed.hlsli`, [RENDER_PERF.md](RENDER_PERF.md#the-glows-reduction-at-fixed-taps)) and `ICO_FX_DST_LOCAL` (`fx_local_ps`) builds, `fx_blur2_ps`, `fx_blur4_ps`, `fx_aura_rows_ps` and `fx_aura_sum_ps` (`ICO_UINT_SRC`) | one GS sprite of `staticBlur.c`'s passes in the GS integer arithmetic (`port/render/rd_blur.c`): through the RGBA8_UINT views; the frame-size forms the open pass draws (the alpha alone, `FXF_ALPHA_ONLY`; the premultiplied term for the fixed-function add or subtract, `FXF_OUT_PREMUL`; Cs with the factor min(As, 128) / 128 as its alpha for the aura's paste by the SRC_ALPHA blend, `FXF_AS_FACTOR`, [RENDER_PERF.md](RENDER_PERF.md#the-aura-at-the-shadow-break); the glow's reduction computing its mask, `FXF_GLOW_MASK`); the glow's paste alone, the words it never changes held as constants (`port/render/rd_paste_spec.c`); the reduction at scale 1 alone, the same way (`port/render/rd_reduce_spec.c`); the constant fold's alpha alone, the same way (`port/render/rd_const_spec.c`); the destination by local read (`port/render/rd_fx_plan.c`); two blur passes folded; the aura's read of SCENE into FEED128 above 1x in two passes, the box's row sums into ROWBOX (RGBA16_UINT, `fx_kernel_row`) then FEED128's column sum, the same bytes as `fx_sprite_ps` (`port/render/rd_aura_box.c`) |
| `fx_straight.hlsl` | `fx_straight_aura_ps` (`ICO_FX_BLEND=1 ICO_FX_STRAIGHT=1`) and `fx_straight_mblur_ps` (`ICO_FX_MBLUR=1 ICO_FX_STRAIGHT=2`), and `fx_local_straight_aura_ps` (`ICO_FX_DST_LOCAL=1 ICO_FX_STRAIGHT=3`: the first on the local read, [RENDER_POST.md](RENDER_POST.md#the-auras-paste-on-the-local-read)), behind `fx_rect_vs`, over `fx_sprite.hlsl`'s functions | the aura's paste drawn whole and the motion blur by straight-line entries, each for its one DrawCB form: one block, no loop, no branch, the GS bilinear's four taps as loads at constant offsets, over the texels whose taps lie inside the source, the replaced entry beside them; the same bytes as `fx_blend_ps` and `fx_mblur_ps` (`port/render/rd_fx_straight.c`, [RENDER_PERF_2.md](RENDER_PERF_2.md#straight-line-entries)) |
| `crack_straight.hlsl` | `crack_straight_22_ps` (`CRACK_STRAIGHT_RX=2 CRACK_STRAIGHT_RY=2`) and `crack_straight_32_ps` (`CRACK_STRAIGHT_RX=3 CRACK_STRAIGHT_RY=2`), behind `blit_vs`, over `blit.hlsl`'s textures | the crack fill's straight-line entries, one a reach: `crack_test.hlsli`'s `crack_at` with every depth a load at a constant offset, the loops unrolled, every test a select, one branch (the early leave), over the texels a reach and one from every edge, `crack_fill_ps` beside them; the same bytes (`port/render/rd_crack_straight.c`, [RENDER_PERF_2.md](RENDER_PERF_2.md#the-crack-fills-inside)) |
| `try_fog_half.hlsl` | `try_fog_up_ps` (`FOG_STRAIGHT=1`), over `fog_lut.hlsl`'s declarations | the rc bench's experiment rows only ("the fog at half size" and "at quarter size", never in play): the fog's colour and factor drawn into a small target applied in the fog's place, its Z test at the pixel, a depth-aware upsample (the bilinear mean where four depths agree, else the nearest depth) (`port/render/rd_try_fog_half.c`, [RENDER_PERF_3.md](RENDER_PERF_3.md#experiments-priced-by-rows)) |
| `fog_straight.hlsl` | `fog_straight_ps` (`FOG_STRAIGHT=1`) and its `_nodual` build (the colour pass and the one-pass carry by the DrawCB's `DF_NODUAL_FACTOR` as a select), behind the fog sprite's vertex shaders, over `fog_lut.hlsl`'s declarations | `fog_lut_ps` for the one case the game's fog draws above 1x on a float depth with dual-source blending: every per-draw choice the CPU's gate, FBA and Full pixel's crop as selects, one branch (the Z test's discard); the same bytes (`port/render/rd_fog_straight.c`, [RENDER_PERF_2.md](RENDER_PERF_2.md#the-fog-by-one-entry-for-its-one-case)); `fog_straight_zt_ps` (`FOG_ZTEST=1`) and its `_nodual` build: the same statements without the Z test's discard, the pipeline's depth test GEQUAL at the sprite's depth on SCENE's depth bound in the fog's pass doing the compare, so the pixels behind the scene are not shaded; the same bytes; a test switch, off by default (`port/render/rd_fog_ztest.c`, [RENDER_PERF_4.md](RENDER_PERF_4.md#the-fog-by-the-depth-test)) |
| `sprite_straight.hlsl` | `sprite_straight_ps` built once a case (`SS_IN` the input: 1 the texel MODULATE with TCC, 2 the same under DATE by the snapshot and ATST GREATER, 3 untextured; `SS_OUT` the output: 0 As or c0 alone, 1 FIX, 2 the two-pass colour pass of LERP As) as `sprite_straight_tex_ps`, `sprite_straight_tex_fix_ps`, `sprite_straight_date_gt_ps`, `sprite_straight_flat_ps`, `sprite_straight_flat_fix_ps`, each with its `_nodual` twin, and `sprite_straight_date_gt_asf_ps_nodual`, `sprite_straight_flat_asf_ps_nodual`, behind the sprite vertex shaders, over `sprite.hlsl`'s functions | the reduction above 1x, the shadow levels and composites, the softening's composites and the untextured full-picture sprites by straight-line entries, one a per-draw case chosen by the pipeline key: one block, no loop, no branch on a DrawCB word; the same bytes as `sprite_reduce_ps`, `sprite_comp_ps`, `sprite_comp_date_ps` and `sprite_flat_ps` for those cases (`port/render/rd_sprite_straight.c`, [RENDER_PERF_2.md](RENDER_PERF_2.md#straight-line-entries)) |
| `snap_tile.hlsl` | `snap_tile_quad_vs`, behind `date_clear_ps`; with it `snap_tile_comp_ps` and its `_nodual` twin, `sprite_straight.hlsl`'s `sprite_straight_ps` with `SS_IN=2 SS_OUT=0 SS_EARLY=1` (`[earlydepthstencil]`) | the shadow tiles on DATE's snapshot path: one quad a texel of a shadow level's tile mask (the mask copied into a vertex buffer, an instance a texel), a live texel's quad covering the target texels whose UV under the composite's map falls in its block (one level texel and two target texels wider), a dead texel's with no area, marking the stencil's bit 7; and the composite's straight-line entry with its depth and stencil tests before it runs, over that bit (`port/render/rd_snap_tile.c`, [RENDER_POST.md](RENDER_POST.md#the-shadow-tiles-on-the-snapshot-path)) |
| `blit_straight.hlsl` | `blit_copy_ps`, `blit_copy_tone_ps`, `soft_fold_one_ps`, `soft_fold_two_ps`, `soft_fold_one_fades_ps`, `soft_fold_two_fades_ps` (`BS_ENTRY` 1 to 6), behind `blit_vs`, over `blit.hlsl`'s functions | the present's box blit (with and without the colour adjustment) and the softening in the reduction (one composite, two; without and with the fades fold, its at most four steps written out, each by a select) by straight-line entries for the one DrawCB form each draws: the same bytes as `blit_ps`, `blit_tone_ps` and `soft_fold_ps` there (`port/render/rd_sprite_straight.c`) |
| `glow_straight.hlsl` | `fx_paste_straight_ps` (`ICO_FX_FRAME=1 ICO_FX_PASTE=1 GLOW_STRAIGHT=1`), `fx_mask_straight_ps` (`ICO_FX_FRAME=1 ICO_FX_MASK=1 GLOW_STRAIGHT=2`) and `fx_const_straight_ps` (`ICO_FX_CONST=1 GLOW_STRAIGHT=3`), behind `fx_rect_vs`, over `fx_sprite.hlsl`'s functions | the glow's paste, its mask and the constant fold by straight-line entries, each for the one case the fixtures draw: no loop, no per-draw branch (the mask's alpha test the one branch), the GS bilinear's taps as loads at constant offsets, over the texels the sprite covers with its taps inside the source, the spec entry beside them; the same bytes as `fx_paste_ps`, `fx_mask_ps` and `fx_const_ps` (`port/render/rd_glow_straight.c`, [RENDER_PERF_2.md](RENDER_PERF_2.md#the-glows-paste-its-mask-and-the-constant-fold)) |
| `aa0_rows.hlsl` | `aa0_rows9_ps` and `aa0_rows13_ps` (`ICO_AA0_ROWS_WX` 9 or 13) behind `fx_rect_vs`; `aa0_col8_ps` and `aa0_col13_ps` (`ICO_AA0_COL_WY` 8 or 13) and their `_nodual` twins | the softening's SCENE into AA0 in two steps: the area box's rounded rows into ROWS (RGBA16F), then AA0's column of them, loads at immediate offsets, no loop, no branch on a DrawCB word ([RENDER_PERF_2.md](RENDER_PERF_2.md#the-softenings-decimation-in-two-steps)) |
| `adreno_probe.hlsl` | `adreno_const_ps` (`ICO_ADRENO_PROBE=1`), `adreno_point_ps` (`=2`), `adreno_bilinear_ps` (`=3`), `adreno_mb_d1_ps` (`=4`), `adreno_mb_d4_ps` (`=5`), `adreno_mb_s1_ps` (`=6`), `adreno_mb_full_ps` (`=8`), behind `fx_rect_vs`, with `fx_sprite.hlsl`'s bindings and DrawCB | the rc bench's probe draws (`port/render/rd_adreno_rows.c`, [ANDROID_DIAGNOSTICS_BENCH.md](ANDROID_DIAGNOSTICS_BENCH.md#the-adreno-rows)): one full-target draw of a constant colour, one point load at the fragment's texel or one bilinear sample, its output scaled by the DrawCB's `blend.x / 255` (0 under the bench's exact blend); and in the motion blur's pass in place of its draws: one load of the source, four at constant offsets, one of the snapshot, the motion blur's arithmetic at constant offsets and weights (the GS bilinear, the lerp by FIX) (the one-of-each and no-lerp probes were retired to free their slots for the list 0 price entries); one block each, made at their first use, never in a release's play |
| `vfetch_probe.hlsl` | `vf_attr_vs` (`ICO_VFETCH_ATTR`), `vf_gather_vs` (`ICO_VFETCH_GATHER`), `vf_btex_vs` (`ICO_VFETCH_BTEX`: the gather with `vu_main_vs`'s block names, so `ICO_RHI_GL_RECORD_TEX=1` reads its record block through a buffer texture), `vf_inst_vs` (`ICO_VFETCH_INST`), `vf_dead_vs` (`ICO_VFETCH_DEAD`), `vf_wide_vs` (`ICO_VFETCH_WIDE`), `vf_ps` (`ICO_VFETCH_PS`), `vf_wide_ps` (`ICO_VFETCH_WIDE_PS`); a uniform block at b0 and two storage blocks at t0 and t4 (space 1) | the rc bench's vertex fetch rows (`port/render/rd_vfetch_rows.c`, [ANDROID_DIAGNOSTICS_BENCH.md](ANDROID_DIAGNOSTICS_BENCH.md#the-vertex-fetch-rows)): one synthetic scene's words read by plain attributes, by `vu_main_vs`'s gather from storage blocks, through a buffer texture, as per-instance attributes, with the blocks bound but their reads dead at run time, and with `vu_main_vs`'s ten outputs; made at their first use, never in a release's play |
| `aura_rows.hlsl` | `fx_aura_rows16_ps` and `fx_aura_rows24_ps` (`ICO_AURA_ROWS_WX` 16 or 24) behind `fx_rect_vs`, over `fx_sprite.hlsl`'s functions | the aura's SCENE into ROWBOX (the first of its two passes) by a fixed window of loads at immediate offsets, each texel weighted by its clamped overlap with the box: no loop, no branch on a DrawCB word; the same bytes as `fx_aura_rows_ps` ([RENDER_PERF_2.md](RENDER_PERF_2.md#the-auras-rows-at-fixed-taps)) |
| `aura_alpha.hlsl` | `fx_aura_alpha_ps` behind `fx_rect_vs`, over `fx_sprite.hlsl`'s functions | the aura's AURA_WORK into WORK0 above 1x (the premultiplied add of the alpha alone, RGBAQ's RGB 0) by a window of 9 x 14 loads at immediate offsets, each texel weighted on each axis by its clamped overlap with the box: no loop, one branch (the coverage's discard) besides the shared sample point's; the same bytes as `fx_frame_ps` there ([RENDER_PERF_2.md](RENDER_PERF_2.md#the-auras-alpha-into-work0-at-fixed-taps)) |
| `menu_lean.hlsl` | `menu_tex_ps` (`ML_KIND=1`) and `menu_sheet2_ps`, `menu_sheet3_ps`, `menu_sheet4_ps` (`ML_KIND=2`, `ML_SCALE` 2 to 4), each with its `_nodual` twin, behind the sprite vertex shaders, over `sprite.hlsl`'s and `font.hlsl`'s functions | the pause menu's textured screen draws by straight-line entries of their own: `sprite_ps`'s image texture and `font_sheet_ps`'s scaled strips at one scale each, MODULATE with TCC, no DATE, alpha test or special output: one basic block, no loop, no branch on a DrawCB word; the same bytes as `sprite_ps` and `font_sheet_ps` for that DrawCB form ([RENDER_PERF_2.md](RENDER_PERF_2.md#the-pause-menus-draws-by-their-own-entries)) |
| `shadow_count_straight.hlsl` | `shadow_count_straight3_ps` to `shadow_count_straight6_ps` (`SCS_N` 3 to 6) behind `blit_vs`, over `blit.hlsl`'s bindings | the shadow count at its GS size by a fixed window of N x N stencil texels from the box's first one, their stencil by gathers at constant offsets, each term's weight its overlap inside the box and +0.0 past it: no loop, no branch; the same bytes as `shadow_count_ps` (`port/render/rd_count_straight.c`, [WORK_BUFFERS.md](WORK_BUFFERS.md#the-shadow-count-by-a-fixed-window)) |
| `post_lean.hlsl` | `fx_paste_lean_ps` (`ICO_FX_FRAME=1 ICO_FX_PASTE=1 POST_LEAN=1`) and `fx_mblur_lean_ps` (`ICO_FX_MBLUR=1 POST_LEAN=2`), behind `fx_rect_vs`, over `fx_sprite.hlsl`'s functions | the glow's paste and the motion blur for RGBAQ 128 128 128 128 (the paste's FIX 128, the motion blur's at most 128), where MODULATE, the premultiplied add, PABE and COLCLAMP are the identity: the straight-line entries' position statements, the GS bilinear and the blend's lerp in floats (exact: every value an integer or a sixteenth within 255); one block, no branch; over the straight-line entries' inside, the same bytes as `fx_paste_straight_ps` and `fx_straight_mblur_ps` (`port/render/rd_post_lean.c`, [RENDER_PERF_2.md](RENDER_PERF_2.md#the-pastes-and-the-motion-blurs-lean-entries)) |
| `mblur_axis.hlsl` | `fx_mblur_axis_ps` (`ICO_FX_MBLUR=1`), behind `fx_rect_vs`, over `fx_sprite.hlsl`'s functions; t3 the table | the motion blur's inside with its sample points read from a table the CPU proves (AXIS, RGBA8 4096 x 2: row 0 c.x by column, row 1 c.y by row): `fx_mblur_lean_ps`'s float bilinear and lerp without the position's divide, integer multiplies and rounds; one block, no branch, two table loads, four DISPLAY loads and the snapshot's; over the straight-line entry's inside, the same bytes as `fx_mblur_ps` (`port/render/rd_mblur_axis.c`, [RENDER_PERF_2.md](RENDER_PERF_2.md#the-motion-blurs-axis-table)) |
| `fx_mblur_gather.hlsl` | `fx_mblur_gather_ps` (behind `fx_rect_vs`; `ICO_FX_MBLUR=1` over `fx_sprite.hlsl`'s functions) | the motion blur with DISPLAY's GS bilinear by three gathers at the corner its four taps share, the same bytes as `fx_mblur_ps` (`port/render/rd_mblur_gather.c`, [RENDER_PERF.md](RENDER_PERF_2.md#the-motion-blurs-three-gathers)) |
| `fx_glowblur.hlsl` | `fx_glowblur_ps` (behind `fx_rect_vs`) | the glow's ten blur pairs drawn as two passes of float filtering (`port/render/rd_glow_blur.c`, on by default, [DIVERGENCES.md](DIVERGENCES.md) VD-33): at each texel 7 hardware-bilinear taps of the chain's own kernel for its column (across, WORK0 into WORK1) or its row (down, WORK1 into WORK0, with the chain's gains and its truncations' loss model), the taps and losses read from a small RGBA8 table (t2) the CPU composes from the recorded passes; no GS integer arithmetic ([RENDER_POST.md](RENDER_POST.md#the-glows-blur-in-two-passes)) |
| `fog_lut.hlsl` | `fog_lut_ps` and its `FOG_BUFFER` (`fog_lut_buffer_ps`), `FOG_MS` (`fog_lut_ms_ps`) and `FOG_CRACK` (`fog_crack_ps`, with its `_nodual` twin) builds | the depth fog: bits 16..23 of the 32-bit Z through the fog CLUT, from the depth, an R32 UINT copy of it, or per sample; `fog_crack_ps` after the crack fill in the fog's own pass, a crack drawn at its end's depth texel and dither cell (`crack_test.hlsli`, [RENDER_PERF.md](RENDER_PERF.md#the-fog-in-one-pass)) |
| `raw_wrap.hlsl` | `wrap_acc_ps`, `wrap_resolve_ps` | COLCLAMP 0 prims (`darkVolume.c`): an RGBA16F accumulation, then the sum modulo 256 |
| `font.hlsl` | `font_ps`, `font_sheet_ps`, `font_sheet_baked_ps` | R8 coverage textures (the port's font atlas) read as sprite_ps reads a texel; sheet text in the menu sheets' style, rebuilt from the coverage (above 1x) or read from the texels the renderer baked (1x) |
| `yuv.hlsl` | `yuv_vs`, `yuv_ps`, `yuv_field_ps` | the FMV picture, 4:2:0 planes to RGB with the [IPU](ARCHITECTURE.md#terms)'s conversion; a field deinterlaced at the picture's size (`port/render/rd_video.c`) |
| `fsr1.hlsl` | `fsr1_easu_ps`, `fsr1_rcas_ps` (behind `blit_vs`; `HLSL2018`) | Upscaling: FSR 1.0 at the present, AMD's EASU and RCAS on their 32-bit path over the vendored `ffx_a.h` and `ffx_fsr1.h`; the file supplies only the callbacks (three gathers, a clamped load) ([DISPLAY.md](DISPLAY.md#fsr-10-upscaling)) |
| `crt.hlsl` | `crt_vs`, `crt_bloom_ps`, `crt_blur_ps`, `crt_ps` | the CRT filter ([DISPLAY.md](DISPLAY.md)); the colour adjustment on its source reads under a uniform branch (`toneOf`, `tone.hlsli`) |
| `vu_prelit.hlsl` | `vu_prelit_vs`, `vu_prelit_pre_vs`, `vu_ps`, `vu_texa_ps`, `vu_probe_ps` | `normal_c` (codes 32, 34, 36); the pixel shader of every VU draw, through the main shaders and the programs' own entries alike (the planes as flat varyings); the tests' probe output |
| `vu_lit.hlsl` | `vu_lit_vs`, `vu_lit_spec_vs`, `vu_reflect_vs` and their `_pre_vs` | `normal_l` (codes 32/36, 34, 38) |
| `vu_skin.hlsl` | `vu_skin_vs`, `vu_skin_spec_vs`, `vu_skin_debug_vs` and their `_pre_vs` | `cluster`, skinned (codes 20, 22, 24) |
| `vu_grid.hlsl` | `vu_grid_vs`, `vu_grid_lit_vs`, `vu_grid_spec_vs` and their `_pre_vs` | `mesh`, the procedural grids (codes 20, 22, 24) |
| `vu_tri.hlsl` | `vu_main_vs`, `vu_tri_rule_pre_vs`, `vu_tri_tick_pre_vs`, `vu_tri_planes_pre_vs`, `vu_pre_ps`, `vu_tri_keep_cs` (and the tests' twins `vu_all_main_vs`, `vu_merge_all_main_vs`, `ICO_VU_FLAT0=0 ICO_VU_EARLY=0`) | the main vertex shader of every mesh program, the triangle pre-pass's record stages, the record targets' pixel shader and the index compaction's keep stage ([RENDER.md](PIPELINES.md#the-vertex-and-triangle-pre-passes), [the index compaction](PIPELINES.md#the-index-compaction)) |
| `vu_velocity.hlsl` | `vu_velocity_main_vs`, `velocity_ps` | the velocity pass ([RENDER.md](RENDER.md#velocity)): `vu_main_vs`'s position, the corner's motion from its two vertex records (this picture's and the VuPrevCB's, previous less current in NDC, every lane written: no `OpUndef`) as one noperspective float4; the motion in texels of the target, current to previous, +y down, into VELOCITY (RGBA16F). Made by `rd_velocity.c` only while the temporal upscaler's switch is on; no `RdVsId` / `RdFsId` |
| `plain_corner.hlsl` | `plain_corner_vs` | the plain path's draw ([PIPELINES.md](PIPELINES.md#the-plain-path), `port/render/rd_plain_draw.c`): a prelit draw's corners as the CPU evaluated them (`rd_plain_corner.c`, `vu_main_vs`'s outputs but the flat planes), fetched from the upload ring at t5 by the index value (a record's first qword there times four plus its form: 0 a GS record, GS X, Y, Z and flags, then STQ with the colour's bytes, the position `vu_gs_position`'s; 1 a raw record, the position, STQ and colour, the plane; 2 a GS record whose triangle's flat planes this shader makes from it and the two records after it with `vu_attr_planes` and `vu_plane_out`'s statements; 3 a triangle's qword naming its corner's record and its first GS record) and passed on to the existing pixel shaders; built with the merge builds' declarations (`ICO_VU_MERGE`); `RD_VS_VU_PLAIN`, made only under the tests' `ICO_RD_PLAIN_DRAW=1` |
| `vu_native.hlsl` | `vu_native_prelit_vs` | the native draw ([PIPELINES.md](PIPELINES.md#the-native-draw), `port/render/rd_native.c`): a prelit command's vertex (codes 32, 34 and 36) from the mesh's own stream by the index value (vertex `kick - 2 + corner`, the list's and the shared list's values alike), `vu_prelit.hlsl` `vu_prelit_vertex`'s statements, the position a corner of a clipped triangle takes (`vu_corner_cut_position`: the GS position, else the homogeneous form the GPU clips), the colour, STQ and the chain plane's distance as the no-planes pixel shaders' input (`VuPSIn` under `ICO_VU_NO_PLANES`, 36 bytes); `RD_VS_VU_NATIVE`, made only under the tests' `ICO_RD_NATIVE_DRAW=1` |
| `vu_native.hlsl` | `vu_native_prelit_marks_vs` | the native draw's marks form ([PIPELINES.md](PIPELINES.md#the-native-draw)): the same vertex through the mesh's own list (`kick * 4 + corner`, one corner of one triangle), its triangle's marks read (`vu_kick_marks`): a hidden triangle culled, a later triangle's depth raised by the reference's `vu_later_bias` of its three GS vertices (evaluated on its corners only); also the exact cut form's shader for code 36's cut and kick draws (`VU_F_CUT_ONLY`, `VU_F_KICK_ONLY`: each corner reads its two neighbours' clip flags, `vu_native_common.hlsli` `vu_native_cut_fate`, and draws its triangle only where the reference's draw of that pass does, a kicked one at its GS position and unblended in a fused kick); `RD_VS_VU_NATIVE_MARKS`, made with `vu_native_prelit_vs`; its merge build `vu_native_prelit_marks_merge_vs` (`ICO_VU_MERGE`) |
| `vu_native_lit.hlsl` | `vu_native_lit_vs`, `vu_native_lit_marks_vs` | the native draw of a lit mesh command ([PIPELINES.md](PIPELINES.md#the-native-draw)): `vu_lit.hlsl` `vu_lit_vertex`'s statements (normal_l's lights, its specular pass, the reflection's ST; the variant in the native draw's `vu_rec.w`), the same position and outputs as `vu_native_prelit_vs`, and the marks form as `vu_native_prelit_marks_vs`; `RD_VS_VU_NATIVE_LIT`, `RD_VS_VU_NATIVE_LIT_MARKS`, their merge builds `vu_native_lit_merge_vs`, `vu_native_lit_marks_merge_vs` |
| `vu_native_skin.hlsl` | `vu_native_skin_vs` | the native draw of a skinned command ([PIPELINES.md](PIPELINES.md#the-native-draw)): `vu_skin.hlsl` `vu_skin_vertex`'s statements (two bones of `VuBoneCB`, memory 4..7, the lights; the variant in `vu_rec.w`), the same position and outputs as `vu_native_prelit_vs`; `RD_VS_VU_NATIVE_SKIN`, its merge build `vu_native_skin_merge_vs` |
| `vu_native_grid.hlsl` | `vu_native_grid_vs` | the native draw of a grid command ([PIPELINES.md](PIPELINES.md#the-native-draw)): `vu_grid.hlsl` `vu_grid_vertex`'s statements from the payload stream (the variant in `vu_rec.w`), the same position and outputs as `vu_native_prelit_vs`; `RD_VS_VU_NATIVE_GRID`, its merge build `vu_native_grid_merge_vs` |
| `vu_native.hlsl` | `vu_native_prelit_merge_vs` | `vu_native_prelit_vs` built with `ICO_VU_MERGE` (each draw's `VuCB` through the draw merge's table at t5), so consecutive native draws of one state are one GPU draw; made under the tests' `ICO_RD_NATIVE_DRAW=1` with the merge on |
| `vu_particle.hlsl` | `vu_particle_vs`, `vu_particle_pre_vs`, `vu_particle_main_vs` | `particle`, six vertices a particle, non-indexed; the sprite's record stage and main shader |
| `common.hlsli`, `gs_math.hlsli`, `sheet_text.hlsli`, `tone.hlsli`, `vu_common.hlsli` | none | included headers, below |

The vertex shaders of the VU programs are one per [microprogram](ARCHITECTURE.md#terms) family; the
CPU references they are tested against are `port/render/vu1_ref/` (`port/shaders/vu_common.hlsli`,
header comment). Each mesh program also has a pre-pass entry, `vu_X_pre_vs`: its own vertex
function on vertex `vu_rec.z + SV_VertexID`, the result written as a record (`vu_pre_out`: twelve
flat `uint` words at the vertex's texel, `PointSize` 1 under SPIR-V) that `vu_pre_ps` stores in
three `RGBA32_UINT` targets. The record stages (`vu_tri_rule_pre_vs`, `vu_tri_tick_pre_vs`,
`vu_tri_planes_pre_vs`, `vu_particle_pre_vs`) read it back (`vu_rec_vertex`) and write a
triangle's or sprite's verdict and attribute planes as records the same way; `vu_main_vs` and
`vu_particle_main_vs` draw from the two records, the program's clip mode, chain and HIDE rule and
region bounds from VuCB, and output `VuVSOut` as the programs' own entries do (position, colour,
STQ, plane distance and the planes as 28 flat floats: the main shaders read the planes' words from
the record once a vertex, `vu_rec_planes`, where the planes hold), which `vu_ps` and `vu_texa_ps`
take from either ([RENDER.md](PIPELINES.md#the-vertex-and-triangle-pre-passes)).

**Variants.** The same entries are built again under defines (`port/shaders/CMakeLists.txt`):

- `_nodual` (`ICO_NO_DUAL=1`): the entries that call `gs_dual_out` without the second output, for a
  device without dual-source blending: `sprite_ps`, `sprite_texa_ps`, `sprite_aa1_ps`,
  `sprite_stq_ps`, the three fog builds, `font_ps`, `font_sheet_ps`, `font_sheet_baked_ps`, `vu_ps`,
  `vu_texa_ps`.
  [rd](ARCHITECTURE.md#terms) draws a lerp as two passes with them (`port/render/rd_pipeline.c`
  (`rd__expand_no_dual`)).
- `_nodual_nd` (`ICO_NO_DUAL=1 ICO_VU_NODISCARD=1`): `vu_ps` and `vu_texa_ps` without the second
  output and with no discard at all (the clip plane's, the side bands', DATE's and the alpha
  test's left out), the discard-free twins: made only once they are tried, for the passes where
  none of those discards can fire, by the renderer's rule for clip mode none and, on a device
  whose start-up clipper check measured clean, for the camera rule's passes too
  ([ZERO_AREA_CULL.md](ZERO_AREA_CULL.md#the-discard-free-twins)).
  Without the define every module is the same byte for byte.
- `_nodual_fast` (`ICO_NO_DUAL=1 ICO_VU_FAST=1`) and `_nodual_fast_nd` (with
  `ICO_VU_NODISCARD=1` too): `vu_ps` with the DrawCB words of the boat's VU passes held as
  constants (`common.hlsli`), the fast pixel build: made only once it is tried, for a pass whose
  DrawCB holds exactly those words; the discard-free form only for a pass the twins' rule gave its
  twin ([PIPELINES.md](PIPELINES.md#the-fast-pixel-build)). Without the define every module is the
  same byte for byte.
- `_dstrov` (`ICO_DST_READ=1`) and `_dstatt` (`ICO_DST_READ=2`): the exact blend computed from the
  destination (`port/render/rd_dst_read.c`), for the sprite entries, `fog_lut_ps`,
  `fog_lut_buffer_ps`, the font entries and `vu_ps`, `vu_texa_ps`. `_dstrov` reads and writes the
  target as a rasterizer-ordered view; `_dstatt` reads the colour attachment in rasterization order
  (Vulkan only; its DXIL is the ROV build, never used). `vu_np_ps` has a `_dstatt` twin alone, for
  GS state as shader data at a fractional scale ([PIPELINES.md](PIPELINES.md#gs-state-as-data)).
  In the `_dstatt` builds DATE reads the attachment's alpha under `DF_DATE_DST` (`GS_DATE_SNAP`,
  `common.hlsli`), and `vu_ps`'s, `vu_texa_ps`'s and `vu_np_ps`'s give a fused pair's kick pixels
  the ALPHA register `0x00` (`VU_RETURN`, `vu_common.hlsli`).
- the planes build (`ICO_SPRITE_PLANES=1`): `sprite.hlsl` with the screen-prim triangles' planes in
  `SpriteVSOut` and `SpriteStqVSOut` (`SPRITE_PLANES`, six `nointerpolation float4`). The four
  plane vertex entries exist only in it, and `sprite_ps`, `sprite_texa_ps` and `sprite_stq_ps` are
  built again with it as `sprite_ps_planes`, `sprite_texa_ps_planes` and `sprite_stq_ps_planes`,
  each with its `_nodual`, `_dstrov` and `_dstatt` twin (the define and the twin's together). Every
  other sprite entry is the plain build: the position, the colour and uv or stq, two input
  locations, the layout `font.hlsl`, `fog_lut.hlsl` (`FogPSIn`) and `raw_wrap.hlsl` (`WrapAccIn`)
  declare, since D3D12 refuses a pixel input the vertex shader does not write. A pass takes both
  halves of the planes build together (`port/render/rd_screen_planes.c` (`rd__plane_pass`)). A
  device whose driver stopped creating them runs without the planes build (`[dev] pipeline_skip`,
  issue 161): those passes take the plain build, which was byte-identical on every dump measured
  (the title's and the boot's, 2 commands each, 0 of 18 targets differ); a level's difference is
  possible in principle at a fractional scale, not seen
  ([WORK_BUFFERS.md](WORK_BUFFERS.md#without-the-sprite-planes)).
- the lean entries of `vu_np_ps` (`ICO_VU_LEAN=1` with `ICO_VU_LEAN_FORM` and `ICO_VU_LEAN_FBA`,
  `common.hlsli`): `vu_np_lean_nd_ps` (with `ICO_VU_NODISCARD=1`: no discard, early fragment
  tests), `vu_np_lean_s_ps`, `vu_np_lean_a_ps` and `vu_np_lean_b_ps`, each with its `_fba` form and
  each of the eight with its `_nodual` twin (the single pass), and the two-pass blend's role entries
  (`ICO_VU_LEAN_ROLE`, `_nodual` builds alone): `vu_np_lean_<form>_col_ps_nodual` (the colour pass and
  the one-pass carry) and `vu_np_lean_<form>[_fba]_alp_ps_nodual` (the alpha pass, its RGB not
  computed): one module a state combination and role of list 0's world passes, the set's DrawCB
  words held as constants (`port/render/rd_vu_lean.c`,
  [RENDER_PERF_2.md](RENDER_PERF_2.md#the-scenes-own-fragments-by-lean-entries)).
- the rc bench's list 0 price entries (`ICO_L0_PRICE=1` with `ICO_VU_LEAN_FORM=4` and
  `ICO_VU_LEAN_FBA=2`: the alpha test's words and FBA read at run time, `vu_common.hlsli`
  `vu_pixel_price`): `vu_np_price_nd_ps` (no discard, early fragment tests), `vu_np_price_ps` and
  `vu_np_price_early_ps` (`ICO_VU_EARLY=1`), dual-source alone: the lean entries' pixel with one
  part changed by the row's DrawCB word (a constant colour, a constant texel, no side band test
  and no integer rounding), made at their first use, priced rows only
  (`port/render/rd_l0_price.c`,
  [RENDER_PERF_3.md](RENDER_PERF_3.md#list-0s-fragment-work-priced)).
- the premultiplied lean entries of `vu_np_ps` (the same build with `ICO_VU_LEAN_PM` 1, the factor
  As, or 2, the factor FIX, and `ICO_VU_LEAN_LOD` 0 or 1, the GS levels): `vu_np_pm[fix][_lod]_<form>_ps`
  for the forms `nd`, `s`, `a` and `b`, sixteen modules, each with its `_nodual` build (an add or a
  subtract is one pass without dual-source blending; the device without the feature): the additive
  and subtractive VU draws (the lamps' light, the effects' meshes) with their words held as
  constants (`port/render/rd_vu_pm.c`,
  [RENDER_PERF_2.md](RENDER_PERF_2.md#the-premultiplied-vu-draws-by-lean-entries)); and `vu_ps`'s
  build of the same on the GS levels (the planes kept: `ICO_VU_LEAN_LOD` 1 without
  `ICO_VU_NO_PLANES`), `vu_pm[fix]_lod_<form>_ps` for `s`, `a` and `b`, six modules and their
  `_nodual` builds: a reference pass on a texture with GS levels, which keeps its planes at every
  scale.
- their early builds (`ICO_VU_EARLY`: `[earlydepthstencil]` on an entry that keeps its discard):
  the `s`, `a` and `b` forms of the sixteen above as `vu_early_pm[fix][_lod]_<form>_ps` and of
  `vu_ps`'s six as `vu_early_planes_pm[fix]_lod_<form>_ps`, eighteen modules, dual-source blending
  only, and of the lean entries above as `vu_early_lean_<form>[_fba]_ps` (six: list 0-2's world,
  the title's list 2 splits' second passes among them), for the passes that write no depth and no
  stencil, each its entry's SPIR-V but one `OpExecutionMode EarlyFragmentTests` (`port/render/rd_vu_early.c`,
  [RENDER_PERF_2.md](RENDER_PERF_2.md#the-premultiplied-passes-depth-test-before-their-pixels)).
- the no-planes build (`ICO_VU_NO_PLANES=1`): `vu_ps` and `vu_texa_ps` built again as `vu_np_ps`
  and `vu_texa_np_ps`, each with its `_nodual` twin, for a target at a fractional scale
  (`port/render/rd_pixel_plan.c` (`rd__vu_pixel_fs`), [RENDER.md](RENDER.md#screen-planes)). Their
  input is `VuPSIn` (`vu_common.hlsli`): locations 0 to 2 of `VuVSOut` alone (the colour, S, T, Q,
  the plane distance and the side bands' mark, `plane.y`, so the twins discard a beside triangle's
  pixels in the 4:3 picture as `vu_ps` does; 13 input components with the position, against 41), a prefix of every
  VU vertex shader's output, so the main shaders and the programs' own entries feed it unchanged
  (DXC packs the prefix as the whole signature packs it: the same D3D12 registers). No
  destination-read twins: under an exact blend the draws keep `vu_ps`. A fused scissor pair's kick
  is marked for them by the plane distance's sign (-1 where the draw has no clip plane, which every
  twin's draw is), not by `r.w`
  ([VU1_PROGRAMS.md](VU1_PROGRAMS.md#the-fused-scissor-pair)).
- the frame-size sprite builds (`port/render/rd_fx_plan.c`): `fx_sprite_ps` built again with
  `ICO_FX_FRAME=1` as `fx_frame_ps` (the open pass's forms: `FXF_ALPHA_ONLY`, the alpha alone;
  `FXF_OUT_PREMUL`, the premultiplied term for the fixed-function add or subtract; `FXF_GLOW_MASK`,
  the glow's reduction with SCENE as its texture and each WORK2 texel it loads computed as the mask
  stored it, `fx_glow_texel` and `fx_glow_mask`, its taps in one loop each
  ([RENDER_POST.md](RENDER_POST.md#the-glows-mask-in-its-reduction)); no blend and no destination
  read of its own), with `ICO_FX_FRAME=1 ICO_FX_PASTE=1` as `fx_paste_ps` (`fx_frame_ps` for the
  glow's paste alone: `FX_FLAGS`, `FX_TEXA_WORD`, `FX_ATEST_WORD`, `fx_src_scale` and
  `fx_src_crop16` constants, so the branches the paste never takes and their loads are not in the
  module; the other builds read those words as before, their SPIR-V and DXIL unchanged byte for
  byte; made on Vulkan alone, behind a start-up self-test against `fx_frame_ps`:
  [RENDER_POST.md](RENDER_POST.md#the-glows-paste-by-its-own-entry)), the default build with
  `ICO_FX_REDUCE=1` as `fx_reduce_ps` (`fx_sprite_ps` for the reduction alone at scale 1: the same
  five words constants, `TEXTURED` set and `ABOVE1X`, `ABE`, `PABE`, `DATE`, `DATM` and `DST`
  clear, so the above-1x kernel's loops, the destination read, DATE, the blend and the alpha test
  are not in the module; `FOLD` and the reduction's own bits read at run time; made on Vulkan
  alone, behind a start-up self-test against `fx_sprite_ps`:
  [RENDER_POST.md](RENDER_PERF.md#the-reduction-by-its-own-entry)), the default build with
  `ICO_FX_CONST=1` as `fx_const_ps` (`fx_sprite_ps` for the constant fold's alpha alone: `TEXTURED`,
  `ABE`, `DST` and `DATE` clear and no alpha test, so of the module the coverage test and the colour
  with `FBA` are left; made on every backend whose table holds it, behind a start-up self-test
  against `fx_sprite_ps`: [RENDER_PERF.md](RENDER_PERF.md#the-constant-fold-by-its-own-entry)) and
  with `ICO_FX_DST_LOCAL=1`
  as `fx_local_ps` (the destination by
  `SubpassLoad` of the input attachment, `layoutLocal`: slot 1 the attachment, slot 2 the texture).
  Neither has a `_nodual` or destination-read twin: `fx_local_ps` is in `rd__fs_local_read`, and
  an exact blend keeps the snapshot ([RENDER_POST.md](RENDER_POST.md#post-passes)).

The replay looks entries up by the names in `s_vsNames` and `s_fsNames` (`port/render/rd_gpu_init.c`).

## Adding a shader

1. Write the entry in the family's `.hlsl` (or a new file) with `common.hlsli`'s bindings; a new
   constant block gets its C struct and offset asserts (`_Static_assert`) in `shader_consts.h`.
2. Register it with `ico_add_shader` in `port/shaders/CMakeLists.txt`, and its `_nodual` and
   `_dstrov`/`_dstatt` builds when it calls `gs_dual_out` or takes the destination read.
3. Give rd a name for it: an `RD_VS_*` or `RD_FS_*` value (`port/render/rd_internal.h` (`RdVsId`,
   `RdFsId`)) and the same position in `s_vsNames` or `s_fsNames` (`port/render/rd_gpu_init.c`); add
   its pipeline keys to the reachable enumeration (`port/render/rd_pipeline.c`
   (`rd__enumerate_reachable`)) so `rd_precreate_pipelines` creates them.
4. Add the name to the expected lists of `port/shaders/test/shaders_table_test.c` (`expected`, or
   the list of its kind: `expectedPlanes`, `expectedAa`, `expectedVariants`, `expectedNoDual`,
   `expectedNoDiscard`, `expectedDst`, `expectedPlain`, `expectedPrepass`).
5. Run `shaders_table`, `shaders_opaque_store`, `gs_math`, `shaders_pixel*`, `vu1*` (a VU entry), `rhi_d3d12_plan` (every
   vertex shader's DXIL inputs against its SPIR-V locations) and `rhi_d3d11_shader_plan`, and build
   `shaders_d3d11_check` (the entry under `ICO_D3D11`), then the render tests
   ([TESTING_PROGRAMS.md](TESTING_PROGRAMS_RENDER.md)).

## Vendored shader code

Shader code from elsewhere (AMD's FSR 1.0 headers, `port/third_party/fsr1/`) is kept as it came:

- **Unmodified, with its licence.** The files as downloaded at a pinned commit, their `LICENSE`
  beside them, a row in [THIRD_PARTY.md](../THIRD_PARTY.md) with the commit and each file's SHA-256,
  and an entry in `tools/notices/manifest.json` (the notice ships in `NOTICES.txt`).
- **Included by base name.** The directory is in `ICO_SHADER_THIRD_PARTY_DIRS`
  (`cmake/IcoShaders.cmake`): DXC takes it with `-I`, the Ninja and Makefile depfiles track its
  headers, other generators depend on its `*.h`, and the Direct3D 11 sources embed them by base name
  (no base name may repeat one of `port/shaders`'). A wrapper in `port/shaders` (`fsr1.hlsl`)
  supplies the callbacks and the bindings (`ICO_REG`) and is the only file that includes them.
- **The gates on it.** `hlsl_fxc_check` names the vendored files explicitly (a directory scan
  takes only `.hlsl` and `.hlsli`); a finding that is a false positive goes in
  `tools/check_hlsl_fxc_allow.txt` with its reason. A DXC warning under `-WX` is silenced in the
  wrapper (`#pragma dxc diagnostic`), never by editing the vendored file; a language difference
  (HLSL 2021's scalar `?:`) is the entry's `HLSL2018` flag. AMD's FSR 1.0 headers draw no
  warning and no FXC finding at the pinned commit.
- **No C build of them.** A header that is C and shader code through macros (`ffx_a.h`) is not
  compiled as C: its CPU half is written again in the renderer (`port/render/rd_fsr1.c`) with a
  unit test against hand-worked values.

## The binding scheme

`common.hlsli` fixes it for every program: the register space is the RHI bind group and the register
number the RHI slot (`port/shaders/common.hlsli`, header comment; `port/rhi/rhi.h`, bind groups):

| group | registers | holds |
| --- | --- | --- |
| 0 | `b0` | FrameCB, once per frame |
| 1 | `b1` | DrawCB, per draw or post pass (crt.hlsl's CrtCB and fsr1.hlsl's FsrCB take the same slot) |
| 1 | `b2`, `b3`, `t0`, `t4` | the VU programs' VuCB and VuBoneCB (bones, card bits; `uint4 vu_bone[240]`), the VU vertex stream (`vu_stream`, `StructuredBuffer<uint4>`), and the pre-passes' record (`vu_rec_buf`, `StructuredBuffer<uint4>`, three planes), every one declared `uint4` so integer lanes are read as integers ([Integer lanes](#integer-lanes-never-through-a-float-load)); VuCB and the record are visible to the pixel stage too (`vu_ps` reads the planes) |
| 1 | `u6` | the store builds' record (`vu_rec_out`, `RWStructuredBuffer<uint4>`, vertex stage; `ICO_VU_REC_STORES`: `vu_X_store_pre_vs`, `vu_X_batch_store_pre_vs`; compute stage in the compute builds, `ICO_VU_REC_COMPUTE`: `vu_X_compute_pre_cs`, `vu_X_batch_compute_pre_cs`), the frame slot's record buffer written by the pre-pass's points and read by pass T's stages in place of `t4` (`vu_rec_buf` is a name of it in those builds), in group 1's store layout (`rd_vu_record.c` `layoutVuPre`: t0, b1, b2, b3, t5, u6, each visible to the vertex and compute stages) ([PIPELINES.md](PIPELINES.md#the-vertex-and-triangle-pre-passes), the record's three writes) |
| 1 | `t5` | the upload ring from the replay's VU base on (`vu_ring`, `StructuredBuffer<uint4>`, vertex stage; `rd_replay_vu.c` `s_ringBase`, 256-aligned, after the uploads): the pre-pass's batch builds (`vu_X_batch_pre_vs`, `ICO_VU_PRE_BATCH`) read each entry's VuCB and VuBoneCB and the batch's table there, the table found through DrawCB's `aux0` ([VU1_PROGRAMS.md](VU1_PROGRAMS.md#the-pre-passs-batches)); the draw merge's builds (`vu_X_merge_vs`, `vu_X_merge_plain_vs`, `vu_merge_main_vs`, `ICO_VU_MERGE`) read each draw's VuCB and VuBoneCB and the run's table there, the table found through b2's `mark.w` ([VU1_PROGRAMS.md](VU1_PROGRAMS.md#the-draw-merge)); every VU group binds it (Direct3D 11's leave it unbound only with the pre-pass's batches, the merge and the ring builds off), the cluster entries' ring builds (`vu_X_ring_plain_vs`, `ICO_VU_BONES_RING`: issue 123's ladder, under `[dev] vu_bones = ring` or the skin check's column 3 and twin C) read the bones there from b2's `mark.w`, the other builds do not read it |
| 2 | `t1`..`t4`, `s1`..`s4` | textures and samplers |
| 3 | `u0` | the destination read's target (`_dstrov`); `_dstatt` reads binding 16 of set 3 as an input attachment |

Clip space is D3D's: x and y in -1..1 with +y up, depth 0..1, reversed (near 1, far 0, depth test
GEQUAL). Vulkan-only attributes (`[[vk::location]]`, `[[vk::index]]`) are behind `__spirv__`
(`VK_LOC`, `VK_DUAL`), since DXC warns on them for DXIL and warnings are errors
(`port/shaders/common.hlsli`).

## common.hlsli

**FrameCB** (b0): view, projection and their product (column-major, used as `mul(M, v)`), the eye (w
1 on a camera cut [tick](ARCHITECTURE.md#terms)), near, far, zoom and aspect, the bound target's
size in [GS](ARCHITECTURE.md#terms) pixels, its GS origin, `g_frameRegs[0]` (`g_frame`: the region
scale, the drawing camera's picture half-width and half-height about 2048, the exact viewport's half
texel) and `g_frameRegs[1]` (`g_vp`: the exact viewport, a power of two centred on the target, so
positions on the GS's 1/16 grid map to the same texel at every frame width), `g_z` (the Z scale,
texels per GS pixel), `g_misc` (frame counter, preset), `g_vpo` (the exact viewport's centre
offset; the texels a [Full pixel](ARCHITECTURE.md#terms) target leaves out at its left) and
`g_jitter` (xy: the sub-pixel jitter in texels of a jittered frame's scene-class passes, already
added to `g_vpo.xy` so every position the exact viewport maps takes it after the GS's snap;
`gs_plane_offset`, `vu_pixel_in_picture` and `fullscreen_triangle` subtract it, so a pixel is
evaluated at its jittered GS position and a full-target pass keeps its texels; 0 in every other
frame group, where the subtraction leaves every value as it was:
[RENDER.md](RENDER.md#jitter)). Nothing transforms a position: a GS X is drawn where the game put
it, at every aspect (`port/shaders/common.hlsli`, FrameCB).

**DrawCB** (b1, 144 bytes): `g_col` (a constant colour), `g_mode` (the `DF_*` flags,
[TEXA](ARCHITECTURE.md#terms) mode and texel format, alpha test and AFAIL split, AREF), `g_blend`
(the ALPHA register, FIX, COLCLAMP, and TEX1's mipmap fields with `DF_GS_LOD`), `g_uvRect`, `g_tex`
(t1's size), `g_param` (per entry) and `g_scale` (t1 texels per GS texel; a Full pixel crop)
(`port/shaders/common.hlsli`, DrawCB).

**`DF_*` flags** (DrawCB `g_mode.x`): textured, DECAL, TCC, FBA, PABE, the FIX factor, the
premultiplied additive forms, DATE and DATM, the AA1 coverage alpha, the TEXA sampler state,
`Cd * c1` pipelines, the two `_nodual` passes, `DF_GS_LOD` (sampling at the GS's level from Q), the
destination read's write mask (bits 19..22), `DF_PLANE` (a clip plane), `DF_NEAREST`, and
`DF_AA1_MSB_SET` / `DF_AA1_MSB_CLEAR` (bits 27 and 28: `sprite_aa1_ps` keeps only the fragments
whose written alpha, As with FBA's MSB, has its MSB set, or only those whose MSB is clear: the two
draws of a PRIM.AA1 primitive under DATE, `port/render/rd_replay_aa1.inc` `aa1DatePlan`; a
uniform, so no key of its own) (`port/shaders/common.hlsli`).

**Functions.** Vector forms of the GS arithmetic (`gs_texture_function`, `gs_texa_expand`,
`gs_bilerp`, `gs_texa_texture`: the GS's bilinear filter with TEXA applied per texel first,
`gs_blend_int`); GS mipmapping (`gs_lod`, `gs_sample_lod_nearest`, `gs_sample`); DATE
(`gs_date_discard`). `ICO_SELECT(c, a, b)` and `ICO_AND(a, b)` choose and join without a branch
([Branches from && and ?:](#branches-from--and-)). **Outputs**: `gs_dual_out` fills `DualOut`
with the colour and the stored GS alpha and, on the second output, the blend factor As/128 or FIX/128 in all four lanes; a factor
above 1.0 does not survive the blender, so `DF_PREMUL` moves the multiply into the shader for the
additive and subtractive forms. **The destination read** (`gs_dst_pixel`, `gs_dst_out`): the GS's
`((A - B) * C >> 7) + D` computed exactly from the fragment's own pixel, with COLCLAMP, PABE, FBA
and the write mask, written with blending off; `_dstrov` runs under `[earlydepthstencil]` with a
globally coherent view. `GS_PS_OUT`, `GS_PS_ATTR`, `GS_RETURN` and `GS_DISCARD` pick the output
per build. In `_dstrov` a `GS_DISCARD` marks the fragment (`g_dstKill`) instead of ending it, and
`gs_dst_out` stores the pixel it read back unchanged: Vulkan's interlock requires every invocation
to execute `OpBeginInvocationInterlockEXT` and `OpEndInvocationInterlockEXT` exactly once, in that
order (SPV_EXT_fragment_shader_interlock, validation rules), and DXC puts an
`OpEndInvocationInterlockEXT` before each `OpKill`, on paths that never began the section. The depth
and stencil tests run before the shader and the pass has no colour attachment, so the unchanged store
is the whole of a discard there. Each `_dstrov` entry compiles to one begin, one end, no kill, and a
critical section of one load, the blend arithmetic (no loop) and one store
(`port/shaders/common.hlsli`, gs_dst_out).
**Vertex helpers**: `gs_px_to_ndc`, `gs_xy_to_ndc`, `gs_uv_norm`, `gs_stq_norm`, `gs_depth`,
`fullscreen_triangle` (`port/shaders/common.hlsli`).

## shader_consts.h

The C side of the byte layouts; rd fills these, and static asserts pin every offset to the HLSL
packing (each member a 16-byte register or a 64-byte matrix, so the packing is unambiguous)
(`port/shaders/shader_consts.h`, header comment):

| struct | register | bytes | notes |
| --- | --- | --- | --- |
| `IcoFrameCB` | b0 space0 | 352 | view, proj, viewProj, cameraPos, clip, target, origin, frame, vp, z, misc, vpo, jitter |
| `IcoDrawCB` | b1 space1 | 144 | col, mode, blend, uvRect, tex, param (the tone blits: the colour adjustment's factors), scale |
| `IcoCrtCB` | b1 space1 | 144 | the CRT filter's block in DrawCB's place: src, box, beam, mask, glow, tone, pass; pad[0..3] the colour adjustment's factors (`c_toneAdj`), pad[4] 1 with it on (`c_toneOn`) |
| `IcoFsrCB` | b1 space1 | 144 | FSR 1.0's block in DrawCB's place and size (`blit_vs` reads it as DrawCB: pad[11], aux1.w, the quarter turns, is 0): con0..con3 (AMD's `FsrEasuConOffset`), rcas (`FsrRcasCon`), last (RCAS's load clamp), pad |
| `IcoSpriteVertex` | vertex | 20 | XY 12.4 (U16x2), Z (U32), RGBA (U8x4, 0x80 = 1.0), UV in texels (F32x2) |
| `IcoSpriteAa1Vertex` | vertex | 40 | plus the AA1 coverage and a triangle edge's clip, flat: the sorted first vertex (U16x2), the other two less it (two int16 in a U32 each) and the flags (U32) |
| `IcoSpriteStqVertex` | vertex | 24 | plus Q |
| `IcoSpritePlaneVertex` | vertex | 120 | the STQ vertex plus the triangle's colour and STQ planes |
| `IcoVuCB` | b2 space1 | 832 | VU1 data memory 0..35, draw, batch, the card test's bits' place, the two ticks' camera matrices, the marks' place (`vu_mark`), the vertex record's place and the program's triangle rule (`vu_rec`), its region bounds (`vu_lo`, `vu_hi`), the triangle record's slots and a stage draw's tick (`tri`) |
| `IcoVuBoneCB` | b3 space1 | 3840 | VU memory 16..255, the cluster bones; the card bits after them |

**VuPrevCB** is not a block of its own: the velocity's second vertex record binds an ordinary
VuCB and VuBoneCB filled from the draw's VuPrevCB (the picture before's `RdVuPayload`, VU block,
bones and grid stream in the frame's payload, `port/render/rd_velocity.h`), and the velocity draw's
VuCB is the draw's own with `mark.w` (`IcoVuCB.mark[3]`, a lane no cbuffer build of `vu_main_vs`
reads) the second record's texel distance. FrameCB is the draw's own: its eye's w (1 on a camera
cut) is what the upscaler's history reset follows on the CPU side (`RdCamera.cut`, the marker's
`RD_UPSCALE_NO_HISTORY`)
([RENDER.md](RENDER.md#velocity)).

Constants mirrored from the HLSL keep the same values: `ICO_DF_*` (`common.hlsli`),
`ICO_DF_WMASK_SHIFT` (19), `ICO_TEXFMT_*` (`gs_math.hlsli`, asserted in `gs_math_test.c`),
`ICO_SHEET_*` (`sheet_text.hlsli`, asserted in `port/render/test/sheet_ref.c`), `ICO_VU_*` and the
triangle marks `ICO_VU_MARK_LATER`, `_HIDE`, `_JOINED` (`VU_MARK_*` in `vu_common.hlsli`), the vertex
pre-pass's `ICO_VU_REC_SHIFT` (`VU_REC_SHIFT`), `ICO_VU_TRI_CHAIN` and `_HIDE` (`VU_TRI_*`), and `ICO_SH_FRAME_*`, the
[native frame](ARCHITECTURE.md#terms)'s constants, which `rd_present_test` asserts equal
`port/include/ico_frame.h`'s (`port/shaders/shader_consts.h`).

## gs_math.hlsli

The [GS](ARCHITECTURE.md#terms) integer arithmetic, scalar only, written to be valid HLSL and valid
C (scalar int, uint and float, `min`/`max`/`clamp`, `?:` and constants), so `gs_math_test.c`
compiles it through `hlsl_shim.h` (which defines `ICO_GS_MATH_C`, the `uint` type and `min`, `max`,
`clamp` as macros) and `common.hlsli` wraps it in vector forms. Conventions: colours and alpha are
0..255 with alpha 0x80 = 1.0; the texture function is `min((tex * col) >> 7, 255)`; the blend is
`((A - B) * C >> 7) + D` with an arithmetic shift (`port/shaders/gs_math.hlsli`, header comment).
Functions: `gs_tfx_mod`, `gs_texa_alpha` (the alpha of a 24- or 16-bit texel under TEXA,
`TEXA_80_80`, `TEXA_7F_81_AEM`, `TEXA_80_80_AEM`), `gs_alpha_pass` (the `ATST_*` tests),
`gs_blend_term`, `gs_blend_factor`, `gs_blend_ch` (with COLCLAMP clamping or wrapping),
`gs_blend_reg_ch` (from the ALPHA register), `gs_dst_channel` (one channel of the destination read),
`gs_z_to_depth` (a GS Z to a depth that grows with it), `gs_wrap_repeat` (REPEAT's residue) and
`gs_div_trunc` (an integer division) ([Integer forms](#integer-forms)) (`port/shaders/gs_math.hlsli`).

## sheet_text.hlsli

The texel arithmetic of `font_sheet_ps`: the menu sheets' text style as integer steps, so the GPU
and `port/render/test/sheet_ref.c` (the tests' oracle, which includes the file with
`ICO_SHEET_TEXT_C`) agree exactly. The rim is a weighted dilation of the coverage: the largest
`c(p + d) * WX[|dx|] * WY[|dy|]` (per mille) within `SHEET_RX` (6) texels across and `SHEET_RY` (4)
down. The tables are the outline the user picked (WX 1000 1000 1000 1000 90 0 0, WY 1000 1000
700 350 100: a solid dark band that fades out quickly, like the lettering at the foot of the title
screen; [UI.md](UI.md#the-menus-look)), not the English sheets' soft halo. Opacity and the
rim-to-fill mix are quantised to `SHEET_LEVELS` (8) with a 4x4 Bayer threshold, except that a texel
whose alpha (the larger of its coverage and its rim) is at least `SHEET_SOLID_ABOVE` (32) is
rounded (`sheet_solid_threshold`): the band is solid and only its faint fringe dithers. A strip
drawn at a scale of 2..`ICO_SHEET_SCALE_MAX` (4) keeps the 1x rim magnified as blocks, each texel
the level of the sheet texel it lies in (`font.hlsl` `sheet_scaled`: a bilinear blend of the four
round its centre would turn the band and the grain into a soft gradient at 4K). Functions: `sheet_wx`, `sheet_wy`, `sheet_rim`, `sheet_threshold`, `sheet_quantise`,
`sheet_solid_threshold`, `sheet_texel`, `sheet_rim_level`, `sheet_texel_scaled`
(`port/shaders/sheet_text.hlsli`;
`port/shaders/shader_consts.h`, the sheet constants). What a sheet texture is: `port/render/rd.h`
(`rd_create_texture_sheet`).

**The 1x bake.** At scale 1 the rim and `sheet_texel` are the same for every pixel that reads a
texel, so the renderer computes them once on the CPU when it uploads a sheet: `rd__sheet_bake_rect`
(`port/render/rd_tex.c`) runs this file's arithmetic (the separable rim as `rd_sheet_rim` makes it,
the Bayer threshold at the page texel, the same clamps and rounding) into an RGBA8 texture, `(grey,
grey, grey, alpha)` a texel, with an apron of `SHEET_BAKE_AX` (7) texels across and `SHEET_BAKE_AY`
(5) down round the page for the texels `font_sheet_ps` rebuilds outside it; the outermost apron
texel is past the rim's reach, so it is every texel beyond. `font_sheet_baked_ps` reads the four
texels around the sample, its read clamped to the texture, and blends them with `font_sheet_ps`'s
float lerp and `floor(m + 0.5)`, so its output is `font_sheet_ps`'s at scale 1 byte for byte, for
four loads where `font_sheet_ps` gathers a 14 x 10 coverage grid and runs the dilation per pixel
(about 40 ms a picture of menu text on a Mali-G52 at 1x, issue 173). A change uploads the changed rectangle grown by the apron, a style change
the whole page (`port/render/rd_upload.c` (`rd__upload_dirty_textures`)); `ICO_RD_SHEET_SHADER=1`
(`[dev] sheet_shader = true`) draws every scale through `font_sheet_ps` instead, the A/B
(`port/render/rd_core.c` (`rd_init`)).
`ctest rd_sheet_bake` checks the bake against `sheet_ref.c` at every texel of pages of glyphs and
words, and that a texel of alpha `SHEET_SOLID_ABOVE` or more bakes the same bytes with the dither
on and off while one under it dithers (its solid section), and `rd_pixel` the two shaders' pictures
byte for byte
([UI.md](UI.md#the-menus-look) for the pages).

**The 2x bake.** Above 1x the pixel's four strip texels come from font.hlsl `sheet_scaled`: the
texel's own coverage, the rim level of the sheet texel q = floor(p / s) it lies in (read at texel
q s of the bottom half, magnified as blocks), then `sheet_texel_scaled`. Each texel's value again
depends on the texel alone, so the renderer bakes pages of strip scale 2 and 3 the same way
(`rd__sheet_bake_scaled_rect`, `port/render/rd_tex.c`, in integers): every value the shader holds
in a float is a whole number below 256, so its floats are those integers on any device.
The baked texture covers both halves' rows ((w + 2 AX) x (h + 2 AY) for the w x h texture, coverage
and rim), so `font_sheet_baked_ps`'s page size is `font_sheet_ps`'s texture size and the shader is
the 1x one unchanged; past the apron every texel is the blank one (no coverage, the rim 0: the
rim level's grey, alpha 0). A changed rectangle bakes again with the texels that read it
(`rd__sheet_bake_grow`: 2 s round the coverage rows, and the top-half rows 2 s round a changed rim
row, wider than the s rows a rim row's blocks cover). s = 4 is exact the same way but not baked:
its pages are 4096 x 2048, 34 MB baked, a 4K desktop's. The phone at Resolution
Auto or 2x has a scene 2.1 times the PS2's height, so its menus' strips are at s = 2
(`port/ui/menu_font.c` (`mfScale`)): the pause menu's and the Options pages' words, which the
PowerVR phone's 10 s lines show as list 11 at 5.4 to 9.6 ms a picture there (its pass timing: list
11 with the menus' 7 or 8 draws 9.3 to 10.0 ms, with the fades' 2 to 4 draws 1.0 to 3.0 ms;
[WORK_BUFFERS.md](WORK_BUFFERS.md#the-menus-on-the-phone)), drop from the shader's gather and rim reads a pixel to four
loads. Only the tile-based classes bake s = 2 and 3
(`RdProfile.sheetBake2x`, `port/render/rd_profile.c`): on the others the bake was a 4 to 18 MB upload
on the render thread whenever new text appeared (10 to 111 ms on a GTX 750 Ti, issue 126), and
`font_sheet_ps` costs nothing one sees there, for the same bytes. `ctest rd_sheet_bake` checks the 2x, 3x and 4x
bake at every texel (both halves and the apron) against a transcription of `sheet_scaled` and
against `sheet_ref.c`, and `rd_pixel` the 2x and 3x frames through both shaders byte for
byte.

**The 3x bake** (`port/render/rd_sheet_pages.c`). The same phone at the window's own resolution
(1440 lines) has strips at s = 3, and drew them by `menu_sheet3_ps`: four sheet texels rebuilt a
pixel, with integer divisions. On a Pixel 4 XL the viewer's list 11 took 7.4 to 8.9 ms a picture
there and 0.7 to 1.0 ms at 2x from baked pages, for a third of the pixels. The rim is
magnified as blocks, so every value is a whole number at 3 as at 2. A page is 3086 x 1546 texels, 18.2 MB where its coverage is 4.5 MB, so each asks for
its room when it is made (`rd__sheet_page_ask`): all such pages together, with what the upload rings
would grow by if one picture uploaded all of them (`rd__ring_growth`, from the rings' sizes and the
last picture's need), at most an eighth of the memory available without them. The log line gives each
figure. A page refused, or where the system does not say (desktops that are
tile-based, a dump's replay), is drawn by the shader, whose pipelines therefore stay in the start-up
set at 3x. Each page says so: `rd: text: a page of menu text at 3x (WxH) baked (four reads a pixel):
B MB on the graphics side ...` or `... drawn by the sheet shader ...`; every 10 s with menu text
`window: menu text: N draws from baked pages (N at 3x), M by the sheet shader; P pages of 3x baked,
B MB`.

What a baked page uploads: the rows its strips can read, the coverage half and the apron
(`rd__sheet_bake_rows`), 9.2 MB for a new 3x page; then a strip's own rectangle. A strip is written
in two rectangles, its coverage and its rim half a page below; the rim's rows are counted where they
show (`rd__sheet_dirty_row`), so the two are one rectangle and not the half page between them. The
upload ring is sized by that rectangle too. A change of language that alters the ink changes every
texel of the light and faint pages: a picture uploads those it draws, and a page that is not drawn
waits for the picture that draws it (`port/render/rd_tex_need.h`). The pages one picture draws go up
together: a page left for a later picture would show the ink of the language before.

**A baked page refused** (`rd__sheet_page_refused`, any scale). The memory the system calls available
is no promise of the graphics driver's. Where it refuses the baked texture, or the page's upload finds
no room in the ring, or the bake no memory, the page is made again in the same picture as its
coverage and drawn by the sheet shader, the same bytes, for its life: it is not asked for again until
a page is made anew. Where the upload ring itself cannot grow for it, that picture is not drawn (as for
any refused ring) and the next one takes the coverage. `rd: text: a page of menu text at 3x (WxH):
the graphics card refused its texture, B MB baked: drawn by the sheet shader from its C MB of coverage
instead`. At scales 1 and 2 the shader's pipeline is not in the start-up set and is made then.
`rd_sheet_page` holds the bytes and the uploads.

## Bounded loops

No vertex shader has a loop ([The envelope](#the-envelope)). Every loop in the pixel shaders stops
within a compile-time constant number of iterations, whatever its inputs: a GPU computing a wrong
value (an unstable overclock) gives a wrong pixel, never a loop that runs until the driver resets
the device. Loops with constant bounds: the B-spline's two axes (`port/shaders/common.hlsli`,
gs_bspline_bilinear4), the CRT's blur taps and channels (`port/shaders/crt.hlsl`, crt_bloom_ps,
crt_blur_ps, gainFadeOf) and the deinterlacer's seven columns (`port/shaders/yuv.hlsl`,
field_sample). Loops whose count comes from a constant buffer or arithmetic are clamped to a
constant that valid inputs never reach, so every picture is unchanged:

| loop | clamp | valid inputs need at most |
| --- | --- | --- |
| above 1x taps (`port/shaders/sprite.hlsl`, sprite_above1x; `port/shaders/fx_sprite.hlsl`, fx_sprite_ps) | `GS_RS_TAPS_MAX` = 33 a side (`common.hlsli`) | 33: a 32-texel box over a texel boundary (gs_rs_count) |
| shadow count reduce (`port/shaders/blit.hlsl`, box_reduce_ps) | `BLIT_SPAN_MAX` = 258 texels an axis | 148 (a 32768-texel scene over 224 rows) |
| supersampling reduce (`blit.hlsl`, aa_reduce_ps) | `BLIT_SPAN_MAX` = 258 texels an axis | 258 where its 32-bit sums are exact (256 texels a pixel) |
| flicker watch taps (`blit.hlsl`, flick_tiles_ps) | `FLICK_TAPS_MAX` = 8 taps an axis | 4 (`flick_watch.h` ICO_FLICK_TAPS, DrawCB.aux1.x) |
| MSAA depth resolve (`blit.hlsl`, depth_resolve_ps) | 8 samples | 8 (`port/render/rd_core.c`, rd_aa_samples) |
| CRT triad gain (`crt.hlsl`, triadGain) | `CRT_TRIAD_REACH_MAX` = 128 | 65 (a 32768-pixel box over 512 columns) |

No shader waits on memory, spins on an atomic or uses recursion; the one ordered section is
`gs_dst_out`'s (above).

## Float to integer

`vu_ftoi` (`port/shaders/vu_common.hlsli`; `vu_ftoi4` is it of `x * 16`, the VU's `ftoi0` and
`ftoi4`) truncates and saturates: a value at or above 2^31 gives `0x7FFFFFFF`, one below -2^31 and a
NaN `0x80000000`, the conversion `OpConvertFToS` only for a value in range. Its last select is
`x >= -2^31 ? r : 0x80000000`, an ordered compare, so a NaN fails it and takes the saturated value
instead of the conversion's: SPIR-V leaves the conversion of a NaN undefined, and the compilers
differ (LLVM's, lavapipe on x86-64, gives `0x80000000`; Mesa's ir3 on Turnip most likely 0, a GS
position on the frame; issue 163). A saturated X, Y or Z fails `vu_gs_ok`, so such a corner has no
GS position. Every number converts as it did, -2^31 itself exactly to `0x80000000`. The CPU mirror
(`port/math/ps2float.h` (`ps2_ftoi`), through `vu1_ref`) saturates a NaN by its sign bit, also a
saturated value. The probe layout's position (`vu_probe_out`) is `precise` like the drawing
positions.

## Integer forms

**Never a hex literal in signed arithmetic.** FXC (Direct3D 11) types `0x68` as `uint`, DXC as `int`:
`(-0x68 * Cr) >> 6` is an arithmetic shift of a negative product under DXC (Vulkan) and an unsigned
multiply with a logical shift under FXC, whose product of about 2^26 saturates a channel (the purple
movie, `yuv.hlsl`; FXC says `X3092: unary negate of unsigned value is still unsigned`). A constant
that is negated, multiplied by a signed value or shifted right is written as a signed decimal, the
hex in a comment. A search of `port/shaders` found no other such use. Masks and bit patterns of
`uint` values may stay hex; a hex literal compared with or masked into an `int` (`gx != 0x7FFFFFFF`,
`gx & 0xFFFF`) draws `X3203: signed/unsigned mismatch` and is written as a decimal too. The backend
logs each distinct FXC warning text once, and `tools/ci_d3d11_warp.sh` fails the job on any FXC
warning in a test's log except two FXC-only hints the WARP picture tests prove harmless: `X3556`
(an integer divide or modulus "may be much slower": the GS arithmetic is signed by design) and
`X4000` ("potentially uninitialized" on a function that returns from every branch; DXC's `-WX`
covers real cases).

Integer division and remainder by a value that is not a compile-time constant (`OpSDiv`, `OpSRem`,
`OpUDiv`, `OpUMod`) have no instruction on the GPUs the port runs on: the driver expands each into
a reciprocal and correction steps, tens of instructions. A pixel shader on a hot path writes them
in these forms instead, each the same value for every input it can be given, with the argument in
the code and a CPU sweep against the plain operator in `gs_math_test`:

- **REPEAT addressing** is `gs_wrap_repeat(c, n)` (`port/shaders/gs_math.hlsli`): `c & (n - 1)`
  when `n` is a power of two, else `((c % n) + n) % n`. In two's complement the low bits of `c`
  are its residue modulo a power of two, negative `c` included, so the two sides agree for every
  `int`; the test is on a texture's size, kept a branch (`GS_BRANCH`, SPIR-V `DontFlatten`) so the
  modulo runs only for a size that is not a power of two. The size is the draw's, except on the mip
  paths, which take the size at the pixel's level (`gs_sample_lod_nearest`, `gs_texa_level` in
  `common.hlsli`), so there the test is per pixel: every level of a 2^TW x 2^TH texture is a power
  of two, and only a replacement chain whose size is not can take both sides within a wave, with
  the same values. Users:
  `gs_texa_load` and `gs_load_lv` (`common.hlsli`), `fx_texel` (`fx_sprite.hlsl`).
- **Integer division** is `gs_div_trunc(n, d)` (`gs_math.hlsli`): `n / d` truncated toward zero
  as `OpSDiv` gives it, from the float quotient of `|n|` and `d` and one integer correction each
  way, exact for `1 <= d <= 2^24` and `|n| < d * 2^21`. There the float quotient is within 0.57
  of the exact one (the conversion within one ulp, the divide within 2.5 ulp: Vulkan's `OpFDiv`
  precision, which the proof assumes of the other APIs' divides too), so its integer
  part is the floor or one off, and the remainder `|n| - q * d` (exact modulo 2^32) says which.
  The function's comment carries the bounds of `fx_sprite_ps`'s UV step
  (`(X - x0) * (u1 - u0) / (x1 - x0)`: `|n| <= (d + 30) * 65543`); a new user proves its own.
  `gs_math_test` sweeps it against `/` with the float quotient moved to the corners of those
  bounds.
- **Integer division by a per-draw divisor** is `gs_div_trunc_rcp(n, d, rd)` (`gs_math.hlsli`),
  `gs_div_trunc` with the quotient taken as `float(|n|) * rd` (`precise`), `rd` the correctly
  rounded `1.0f / d` the CPU computes once a draw, and the same correction: the conversion, `rd`
  and the product each within half an ulp, so below `2^21` the quotient is within 0.375 of the
  exact one. `fx_sprite_ps`'s UV step is its user, the reciprocals in `DrawCB.aux1.xy`
  (`port/render/rd_replay.c` (`blurAux1`)), with `fx_texel`'s wrap size in `aux1.zw` (the
  `max(1, round(size * scale))` it computed per pixel, `rintf` for the shader's `RoundEven`).
  `gs_math_test` sweeps it over `gs_div_trunc`'s operands with the conversion, `rd` and the
  product each moved a whole ulp either way (the bound there 0.9375).
- **A divide by a per-draw float that is often 1** is skipped in a branch when it is 1
  (`fx_sprite_ps`'s coverage, `fp / ts` at scale 1): the reciprocal of 1.0 is 1.0 and `x * 1.0`
  is `x`.

## Branches from && and ?:

DXC compiles HLSL 2021 (its default, and the build's): `&&` and `||` short-circuit and `?:`
evaluates only the side it chooses, so each becomes an `OpBranchConditional`, a block per side, an
`OpSelectionMerge` and an `OpPhi`, even between two constants and even inside a loop that `[unroll]`
writes out (the branches are made before the unrolling and stay after it). `font_sheet_ps` had
them in its hottest helpers: `sheet_cov4`'s bounds test (`q.x >= 0 && q.x < size.x`, four per
gather) and its four `in0x && in0y ? c.x : 0u`, 35 gathers a pixel; `sheet_wx`/`sheet_wy`'s `?:`
chains, one for each of the dilation's 296 weights (10 rows x 2 columns x 13 taps across, 4 x 9
down), which therefore never became constants; `sheet_threshold`'s `if (dither == 0)` and its row
chain; `sheet_texel`'s `a != 0u ? (...) / a : 0u`. Issue 188: a PowerVR BXM-8-256 (driver
1.15@6133110) did not finish compiling `font_sheet_ps_nodual` written with
those operators, 70,549 words in 5,337 blocks, within the pre-game limit of 10 s (1.3 to 1.5 s on a PowerVR DXT-48, 0.5 s on an RTX 3090).

The forms that evaluate both sides are `select(c, a, b)` (one `OpSelect`) and `and(a, b)` /
`or(a, b)` (one `OpLogicalAnd` / `OpLogicalOr`), HLSL 2021 intrinsics. `common.hlsli` wraps them as
`ICO_SELECT(c, a, b)` and `ICO_AND(a, b)`: under HLSL 2018 (FXC for Direct3D 11, and the
`shaders_d3d11_check` target's `-HV 2018`) neither intrinsic exists and the macros are the
operators, which FXC evaluates on both sides anyway (a `movc`). Both sides run, so neither may
divide by a value that can be 0 (integer division by 0 is undefined in SPIR-V): `sheet_texel`
divides by `max(a, 1u)` and selects 0 where `a` is 0. A range test `0 <= v && v < n` with `n >= 0`
is one unsigned comparison, `(uint)v < (uint)n` (a negative `v` wraps above any such `n`). A
`style.x != 0u ? max(c, (r * style.x + 32u) / 64u) : c` whose other side is already the value
when the condition fails (`(r * 0 + 32) / 64` is 0) needs no choice at all. Each rewrite is the
same integer or float on every input, so the pixels are the same bytes (`rd_pixel`, `rd_sheet_bake`
and the menu text tests compare them against `sheet_ref.c` and the baked shader).

The text sheet entries (DXC v1.9.2609, the build's flags; `tools/check_spirv.py --sizes`; GLSL is
`tools/spirv_to_glsl.py`'s translation, the OpenGL backend's text):

| module | with `&&` and `?:`: words / instructions / blocks / phis | with `ICO_SELECT` | GLSL bytes, the two forms |
| --- | --- | --- | --- |
| `font_sheet_ps` | 70,468 / 19,533 / 5,331 / 1,829 | 20,811 / 4,052 / 63 / 21 | 487,712 / 59,418 |
| `font_sheet_ps_nodual` | 70,549 / 19,556 / 5,337 / 1,830 | 20,892 / 4,075 / 69 / 22 | 488,272 / 59,957 |
| `font_sheet_ps_dstrov` | 71,441 / 19,799 / 5,395 / 1,853 | 21,784 / 4,318 / 127 / 45 | 494,998 / 66,269 |
| `font_sheet_ps_dstatt` | 71,497 / 19,815 / 5,399 / 1,852 | 21,840 / 4,334 / 131 / 44 | none (input attachment) |
| `font_sheet_baked_ps` (and its three variants) | 2,255 to 3,276 | the same bytes | the same |

Most of what remains is the 1x path written out (35 gathers, 296 multiplies and maxima); the
scaled path (`sheet_scaled`, scales 2 to 4) is about 5,500 words of it: without it
`font_sheet_ps_nodual` measures 15,397 words. Those figures are of the scaled rim blended
bilinearly (nine rim reads for the four texels); magnified as blocks (one rim read a texel) and
with the solid threshold the entries measure 17,783 words (`font_sheet_ps`), 17,864 (`_nodual`),
18,771 (`_dstrov`) and 18,812 (`_dstatt`), the baked entries the same (DXC v1.9.2609, the build's
flags). The macros change no other module: every other
one of the 181 is the same bytes either way (`tools/spirv_header_diff.py`).

## Integer lanes: never through a float load

The VU kept integers in its float registers, and the port's buffers mix the two the same way: the
cluster's weight qword carries two bone addresses (`bone * 4 + 16`, 16..252) beside two weights
(`port/shaders/vu_skin.hlsl`), the mark bytes follow a mesh's vertices in the stream
(`vu_kick_marks`), the card bits follow the bones in VuBoneCB (`vu_strip_card`), and the pre-pass
batches' and the draw merge's tables and each entry's VuCB `uint4` vectors (`vu_draw`, `vu_batch`,
`vu_strip`, `vu_mark`, `vu_rec`, `vu_tri`) lie in the upload ring (`vu_ring`). Read through a
`float4` load, those words are floats whose bits are denormals (16 is 2.2e-44, 252 is 3.5e-43; a
table index or a flags word is one too) until `asuint` turns them back. Vulkan leaves fp32 denormal
handling to the implementation (`VK_KHR_shader_float_controls`: `shaderDenormFlushToZeroFloat32`,
`shaderDenormPreserveFloat32`), and a driver's compiler may move a loaded float through a path that
flushes it before the bitcast: then the address, mark, table index or flags word reads 0. A driver
may flush them (the Mali-G52 of issue 164 is the suspected case; its float-controls properties are
not in the reporter's log); lavapipe (LLVM) keeps them, which is why every replay on the build host
was clean while a Mali-G52 drew merged runs as giant polygons and stripes (issue 164: the merge
builds were the only path reading the ring's tables and records through float loads, the draws alone
through VuCB's typed `uint4` fields drew right). A skinned vertex whose bone address reads 0 takes
the last bone slot's matrix (`vu_bone_mat` clamps `0 - 16` to 236), a vertex thrown across the
picture: the shape of issue 163's sliver, which reads its addresses through `asuint(wt.x)` (not
proven on the device: one vertex a frame is odd for a flush that does not depend on the data).

So every buffer a VU shader reads words from is declared `uint4`: `vu_stream` (t0) and `vu_ring`
(t5) as `StructuredBuffer<uint4>`, VuBoneCB's `vu_bone` as `uint4[240]`
(`port/shaders/vu_common.hlsli`, "Integer lanes"). An integer lane is read as loaded
(`vu_stream_u`, `VU_BONE_BITS`, the tables and VuCB vectors straight from `vu_ring`); a float lane
through `asfloat` (`vu_stream_f`, `VU_MEM`, `VU_TICK`, `VU_BONE`, `vu_lo`, `vu_hi`). An `OpBitcast`
from an integer to a float is free and keeps the bits; no integer lane passes through a float value.
The particle's alpha test (`(bits & 0x7F800000) == 0`, a zero or denormal alpha skips the sprite)
reads the bits as loaded too. The buffers' bytes are unchanged (the CPU writes the same words:
`port/render/rd_replay_vu.c`, `port/render/rd_mesh.c`), and on a device that keeps denormals every
word computed is the same, so the pictures are byte-identical there. The `asfloat` of the float
lanes costs up to 316 words a module (`vu_lit_merge_vs` 52,266), the record stages and main
shaders are smaller for it (a bitcast less per table read), and the pixel modules are the same word
for word.

The values passed from the vertex to the pixel stage are floats with float meaning: `VuVSOut.r.w`,
the fused scissor pair's mark, is 1.0 or 0.0 on a `nointerpolation` varying, and the no-planes
twins' mark is the plane distance -1.0 (`vu_fused_out`); the record's words go between stages as
`nointerpolation uint4` (`VuPreOut`). The 2D vertex shaders read their integer inputs through
integer vertex formats (`port/render/rd_pipeline.c` `pipelineDesc`: `RHI_VTX_U16x2_UINT`,
`RHI_VTX_U32x1`, `RHI_VTX_U8x4_UINT` into `uint` inputs of `sprite.hlsl`).

`tools/check_spirv.py`'s `intlane` gate holds every `vu_*` module to it: no `OpBitcast` of a float
scalar or vector that an `OpLoad` of a float type produced from a storage or uniform buffer,
directly or through `OpCompositeExtract`, `OpVectorShuffle`, `OpCopyObject`,
`OpCompositeConstruct`, `OpCompositeInsert`, `OpPhi` or `OpSelect`. Over the same shaders with
those lanes read through `float4` loads it reports 84 findings in 56 modules (the ring's tables
and VuCB vectors, the stream's bone addresses, marks and particle alpha, VuBoneCB's card bits);
over the current shaders, none.

## The envelope

The vertex shaders are written in the forms of a set proven on every device the port has failed on
(the VU vertex shaders that built on an NVIDIA GeForce 10-series card, a Qualcomm Adreno 740 and a
PowerVR DXT-48-1536; the tree is named in `tools/check_spirv.py`), and `spirv_check` holds every
compiled vertex shader to them:

- **The shape.** No vector of booleans (`OpTypeVector` of `OpTypeBool`), no `any()` or `all()`
  (`OpAny`, `OpAll`) and no select whose result is a boolean or a vector of booleans. The PowerVR
  driver compiled every VU vertex shader written as scalar comparisons, branches and selects
  between numbers, and crashed (SIGSEGV inside its compiler, on the first pipeline with a VU vertex
  shader, and on `vu_particle_vs` alone) on a set with the same opcodes but 1,476 comparisons of
  float vectors, 1,660 selects of boolean vectors and 116 `any()`.
- **The opcodes.** Only the opcodes of that set's vertex shaders and of every 2D vertex shader,
  compiled with the pinned DXC and the build's flags, less `OpUndef` (`VS_OPCODES`). Four
  constructs lie outside it that the GeForce and Adreno drivers' compilers crash or hang on in a
  vertex shader: loops with run-time trip counts (`OpLoopMerge`), `dot()` (`OpDot`), a comparison of
  two booleans (`OpLogicalNotEqual`) and undefined values (`OpUndef`), named in the finding
  (`DENIED`).
- **Arrays.** No shader builds, copies or carries a whole array as a value, and no vertex shader
  keeps a local array (one in SPIR-V's Function storage class); an array in a constant buffer, a
  storage buffer or a stream is read one element at a time, and the pixel shaders with a local
  array indexed at run time (`font.hlsl`, font_sheet_ps; `yuv.hlsl`) build on those drivers and are
  allowed.

**How the code is written** (`port/shaders/vu_common.hlsli`, header comment). Boolean logic is
scalar comparisons joined with `&&`, `||` and `!`, which DXC makes branches; a choice is an `if` or
a `?:` between numbers; flags combined after they are computed are uints, 1 or 0 (`vu_clipw`'s
bits, `VuVtx.inside`, `vu_has_gs_position`), joined with `&`. No vector is chosen after it is
computed: DXC's optimiser makes a phi of two vectors that exist before the branch into a select on
a vector of booleans, so a vector is chosen value by value (`vu_pick`, the triangle's position in
`vu_triangle_out_pos`, the culled position in `vu_plane_out`) or computed inside its branch, and
the GS integers are three scalars in `VuVtx`. A struct is initialised whole (`(VuVtx)0`) and no
vector is built with a lane nothing reads (the optimiser leaves an `OpUndef` there); an unsigned
comparison is written with `<`, `>=`, `==` or `!=`. A mesh program evaluates its three vertices in
full, and the tests' probe vertex is the first of them (`vu_mesh_out`, the programs' `*_vs`).

**The GPU's work.** One cut a vertex, at the blended camera, for a triangle not all inside the
region (and not under the free camera); the two ticks' tests only under `VU_F_TICKS` and only for a
triangle the blended camera dropped, tick 0 then tick 1, the second skipped when the first showed
it ([VU1_PROGRAMS.md](VU1_PROGRAMS.md#the-region-rule); `vu_region_rule`, `vu_tick_shown`).

**The cut** (`vu_cut_z`, `vu_cut_rows`). The region rule asks whether what the GPU draws of a
triangle reaches a rectangle: the triangle cut to `0 <= z <= w` and to the rectangle's rows
(Sutherland-Hodgman, plane by plane), its `x / w` extent met with the columns. A corner is four
scalars (three after the z planes); a plane's corners are registers, the polygon the last `n` of
them; a corner is appended by moving the registers down one and writing the last, each a `?:`
between numbers on the step's flag, and a plane's steps are written out for the most corners it
can be given (3, 4, 5, 6: a convex polygon cut by a plane gains at most one corner; one that
rounding has made gain more keeps its first ones, as the cut always kept its first seven). The
distance to a plane is its dot product in the VU's order with the plane's zero and unit products
folded, exact for a finite corner: `z`, `w - z`, `top w - y`, `y - bottom w`, each `precise`; the
crossing is `lerp(a, b, da / (da - db))`; the sign change a comparison of the two signs' flags. The
z planes and the rows are apart, so a tick's picture test and frame test share its z cut. The cut
is 1,073 instructions without a branch; the corner-array form with a loop over the corners was
3,098 instructions in 260 blocks, executed in part.

**The size.** Each module has a budget in 32-bit words, `VS_BUDGET` (56,000, a tripwire about a
tenth above the largest) for a vertex shader, `VS_PLAIN_BUDGET` (25,700) for a VU vertex shader's
plain variant ([The variants](#the-variants)), `PS_BUDGET` (52,392, the largest pixel shader,
`yuv_ps`'s 47,629, and a tenth) for a pixel shader and `SHEET_BUDGET` (24,024, `font_sheet_ps_dstatt`'s 21,840 and a tenth) for the
sheet text entries `font_sheet_*` ([Branches from && and ?:](#branches-from--and-)), and
`spirv_check` fails a module over it; `--sizes` prints
each module's words, instructions, basic blocks, phis, loops, dot products, vector comparisons,
boolean selects and `any()`. A phone's driver compiles the start-up set in a time about
proportional to the modules' size (the renderer logs the largest at start and the compile time per
vertex shader after the set, [RENDER.md](PIPELINES.md)).

| module | words | instructions | blocks | phis |
| --- | --- | --- | --- | --- |
| `vu_prelit_vs` | 50,092 | 10,692 | 861 | 327 |
| `vu_lit_vs` | 51,005 | 10,887 | 861 | 327 |
| `vu_skin_vs` | 48,846 | 10,307 | 707 | 261 |
| `vu_grid_vs` | 46,470 | 9,801 | 716 | 264 |
| `vu_particle_vs` | 10,000 | 2,344 | 232 | 103 |

(the other entries of each file within 2,200 words of their family's; DXC v1.9.2609). More than
half of a mesh program is the two ticks' tests written out (each tick's three vertices, its z cut
and its picture and frame rows), a seventh the blended camera's cut. The same rule written with corner
arrays, loops and `dot()` compiles to 91,686 words, 19,920 instructions and 2,431 blocks in
`vu_prelit_vs`.

**The size against the Adreno 740** (issue 107). Five shipped sets of VU vertex shaders, each
compiled again from its release tag with the pinned DXC and the build's flags and measured with
`tools/check_spirv.py --sizes` (the table by tag is in that script's header), against what the
Adreno 740 (driver 512.676.53, compiler E031.41.03.47: the AYN Thor of issue 107, the AYN Odin 2
Portal of issue 93) did with the start-up set: words per module, and in brackets `vu_prelit_vs`'s
instructions and blocks (the first VU vertex shader of the set).

| set | `vu_prelit_vs` | `vu_lit_vs` | `vu_skin_vs` | `vu_grid_vs` | `vu_particle_vs` | Adreno 740 |
| --- | --- | --- | --- | --- | --- | --- |
| the PS2's rule, no cut | 15,537 (3,870 / 604) | 16,268 | 10,884 | 8,427 | 5,448 | built (issue 93) |
| the cut with loops, `dot()` and local arrays | 30,988 (7,699 / 1,180) | 32,709 | 26,530 | 20,975 | 8,200 | built (issue 107) |
| the cut and the tick cameras with loops | 47,535 (11,826 / 1,837) | 49,256 | 42,298 | 36,668 | 10,840 | hung (issue 93) |
| the same written out as select chains | 91,686 (19,920 / 2,431) | 93,407 | 86,449 | 80,819 | 10,840 | hung (issue 107) |
| the envelope's forms, no loop | 50,092 (10,692 / 861) | 51,005 | 48,846 | 46,470 | 10,000 | hung (issue 107) |

The modules that built are at most 32,709 words and 8,062 instructions; the sets that hung the
device start at 46,470 words and 9,801 instructions. Size tracks the outcome; the opcodes do not
(the second set had the loops, `dot()` and local arrays the envelope refuses and built; the last
has none of them and hung), nor do the blocks (861 in the last set's `vu_prelit_vs` against the
second's 1,180).

**The card test** is decided on the CPU ([VU1_PROGRAMS.md](VU1_PROGRAMS.md#the-card-test)): the
vertex shader reads two bits a vertex from `VuBoneCB` (`vu_strip_card`) instead of walking the
strip.

### The variants

The record path's modules have one build each, on every device; where they cannot be trusted the
device table turns the record path off rather than building plain record modules (the Adreno 740
under Qualcomm's own driver, issue 123: `RhiLimits.vuPrepassOff`,
[PIPELINES.md](PIPELINES.md#the-vertex-and-triangle-pre-passes)). The ten mesh program entries,
which only the fallback draws through, have two (issue 107): the extended one, `vu_X_vs`, the file
as it reads, and the plain one, `vu_X_plain_vs`, the same entry compiled with `ICO_VU_PLAIN=1`
(`port/shaders/CMakeLists.txt`, the ten mesh entries only), which leaves out the card test's step
of the region rule (`vu_region_rule_cut`'s `VU_F_EXTENDED` branch) and the two tick cameras
(`vu_tick_shown`). Both have the region rule's last step (`vu_rule_beside`, `vu_drop_fate`: the
camera rule, `VU_F_CAMERA`, and the side bands), so under the camera rule
([VU1_PROGRAMS.md](VU1_PROGRAMS.md#the-camera-rule)), which has no card test either, the plain and
the extended set give the same verdict on a draw without the tick cameras. The renderer takes the plain ones for the fallback on a device of the device table (its
`VU_FALLBACK_PLAIN`: the rows `adreno-740-qualcomm` and `turnip`,
[DEVICE_TABLE.md](DEVICE_TABLE.md)), so on the Adreno 740 under Qualcomm's own driver and
under Mesa's Turnip driver, and the extended ones everywhere else, once a run
([RENDER.md](PIPELINES.md#the-fallback-entries));
`vu_particle_vs` has the one build. The cut against the camera's picture stays in
both: at 4:3 a triangle wholly beside the picture is drawn, clipped, as in the extended one.

The start-up line names the set and why, first (`rd_pipeline.c` `rd__vu_policy_init`, the choice
`rd__vu_set_choose`): `rd: VU shaders: extended set (no device-table row, no Turnip driver, no lost
start, no [dev] setting asks for the plain one): the program entries (largest vu_lit_vs <words>
words) and the mesh and grid draws' merge builds of the same set; the record path's modules ...`,
or `plain set by the device table on this device (<row's reason>)`, `plain set (Turnip driver: the
extended set's clipped triangles showed a stray vertex there, issue 163; [dev] vu_set = extended
asks for the extended one)`, `plain set after a lost start (<the host's reason>)`, `plain set by
[dev] (vu_set = plain: ICO_RD_VU_SET=plain or ICO_RD_VU_PLAIN=1)`, `extended set by [dev] (vu_set
= extended, ICO_RD_VU_SET=extended or ICO_RD_VU_EXTENDED=1)`. `[dev] vu_set = auto|plain|extended`
(CONFIG.md) is the switch a player's device takes, as the table's row would: the A/B of the two
sets' vertex cost on a device without a row (the PowerVR phone draws the extended set). The draw merge's own line
(`rd: VU merge: ...`) follows; with the merge on, its builds (`vu_X_merge_vs` or
`vu_X_merge_plain_vs`) are what the mesh and grid draws run.

What the plain set hides (issues 163 and 164): a triangle that fails the region test and reaches
into the picture is dropped by the plain set (`VU_RULE_DROP`), as on the PS2, and drawn clipped by
the extended one (`VU_RULE_STRIP`) unless it is a card, under `[dev] region_rule = ps2`; under the
camera rule both sets draw it when it faces the eye, which is why such a device keeps the PS2's
drops on its skinned draws (`g_rd.vuNoBeside`: no camera rule on them and no side bands on any
draw; its static meshes and grids, which read no bone, take the camera rule,
`port/render/rd_plain_camera.h`, issue 123). So a vertex placed far off the screen, in
front of the eye, by anything the two sets share (the program's arithmetic, the stream, VuCB,
VuBoneCB) is invisible through the plain set and drawn as a long sliver through the extended one;
a clean picture through the plain set does not place a fault in the extended-only code. The
Turnip rule rests on this: issue 163's tablet (Turnip on an Adreno 740) drew such a sliver from
Ico's leg in a picture between two ticks that lavapipe draws clean from the same two dumps, so
under Turnip the fallback takes the plain set, which hides the vertex as the stock driver's row
does; it does not remove whatever placed it. What Turnip gives up is the card test (a wide picture's edge at
the old 4:3 border may open) and the tick cameras' re-test (the pictures between two ticks take the
blended camera's rule alone) on the fallback's draws; the record path's modules, which every device runs while its pre-pass is on
(tile-based GPUs too), keep both. Turnip has a row of its own in the device table (`turnip`,
whatever the vendor; the Adreno 740's row matches Qualcomm's own driver alone and wins where both
hold): the renderer applies it (`rd__driver_is_turnip`, the table's Turnip test, which the
device profile's Turnip class shares, `port/render/rd_device_rows.c`), and the summary line's VU
shaders read `one set, fallback plain (Turnip driver, issue 163)` (the table's row `(Adreno 740,
issue 107)`; `port/render/rd_core.c` (`rd_summary_text`)). `[dev] vu_set = extended`
(`ICO_RD_VU_EXTENDED=1`) gives the extended set back, for a comparison. The card and tick steps only choose
drop or clip; they never move a vertex. The VU vertex modules hold no Function or Private
variable and no `OpUndef` (`tools/spirv_poison.py --list`, every `vu_*_vs` of the build: none), so
a value read before it is written is not in the SPIR-V the drivers get.

| module | plain words | instructions | blocks | extended words | instructions | blocks | the set that built on the Adreno 740 (words) |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `vu_prelit_vs` | 22,286 | 4,992 | 502 | 50,219 | 10,727 | 870 | 30,988 |
| `vu_lit_vs` | 23,199 | 5,187 | 502 | 51,132 | 10,922 | 870 | 32,709 |
| `vu_lit_spec_vs` | 21,088 | 4,664 | 417 | 49,021 | 10,399 | 785 | 25,494 |
| `vu_reflect_vs` | 21,584 | 4,803 | 426 | 49,517 | 10,538 | 794 | 26,406 |
| `vu_skin_vs` | 20,935 | 4,586 | 348 | 49,018 | 10,351 | 716 | 26,530 |
| `vu_skin_spec_vs` | 20,998 | 4,599 | 348 | 49,081 | 10,364 | 716 | 26,601 |
| `vu_skin_debug_vs` | 21,087 | 4,616 | 348 | 49,170 | 10,381 | 716 | 26,872 |
| `vu_grid_vs` | 18,476 | 4,052 | 346 | 46,409 | 9,787 | 714 | 20,975 |
| `vu_grid_lit_vs` | 19,293 | 4,227 | 346 | 47,226 | 9,962 | 714 | 22,576 |
| `vu_grid_spec_vs` | 19,344 | 4,237 | 346 | 47,277 | 9,972 | 714 | 22,659 |
| `vu_particle_vs` | 6,216 | 1,438 | 134 | 10,044 | 2,352 | 232 | 8,200 |

The vertex pre-pass's entries have one build each, without the triangle rule the variants differ
in: `vu_prelit_pre_vs` 2,120 words (483 instructions, 36 blocks), `vu_lit_pre_vs` 2,518 (568, 36),
`vu_lit_spec_pre_vs` 2,171 (487, 29), `vu_reflect_pre_vs` 2,356 (539, 32), `vu_skin_pre_vs` 2,729
(611, 29), `vu_skin_spec_pre_vs` 2,744 (614, 29), `vu_skin_debug_pre_vs` 2,811 (627, 29),
`vu_grid_pre_vs` 1,820 (416, 32), `vu_grid_lit_pre_vs` 2,184 (493, 32), `vu_grid_spec_pre_vs`
2,203 (497, 32); `vu_pre_ps` 183. The record stages and the main shaders have one build each
(words, instructions, blocks; this DXC and the build's flags): `vu_tri_rule_pre_vs` 16,515
(3,600, 305), `vu_tri_tick_pre_vs` 16,614 (3,462, 212), `vu_tri_planes_pre_vs` 4,269 (972, 90),
`vu_particle_pre_vs` 8,801 (2,071, 200), `vu_main_vs` 6,277 (1,481, 174), `vu_particle_main_vs`
4,249 (986, 102); `vu_ps` 5,512 (1,311, 191) and `vu_texa_ps` 11,655 (2,804, 477), the one pixel
shader of both ways, and the no-planes builds `vu_np_ps` 4,927 (1,187, 189) and `vu_texa_np_ps`
11,063 (2,679, 475), and their `_nodual` twins `vu_np_ps_nodual` 4,952 (1,196, 193) and
`vu_texa_np_ps_nodual` 11,088 (2,688, 479). The frame-size sprite modules (words, instructions,
blocks): `fx_sprite_ps` 8,557 (2,087, 360), `fx_frame_ps` 17,973 (4,401, 810, with the glow's
mask in its reduction), `fx_paste_ps` 3,430 (765, 72), `sprite_ps` 9,942 (2,377, 378) and its
composites' build `sprite_comp_ps` 1,014 (246, 31, no DATE code) and its DATE form `sprite_comp_date_ps` 1,198 (291, 37: DATE by the snapshot a module of its own, never a run-time arm; the two forms as one module were 1,216 (297, 39) for every draw), against `sprite_ps_nodual`'s 10,030 (2,401, 384)
`sprite_comp_ps_nodual` 1,127 (275, 37) and `sprite_comp_date_ps_nodual` 1,297 (317, 43), `fx_local_ps` 8,561
(2,088, 360), `fx_blur2_ps` 14,883 (3,491, 558). By the live-path walk (the SPIR-V executed for one pixel, its arithmetic
weighted by components) an opaque textured pixel of `vu_ps` runs 168 instructions and 127
lane-operations, of `vu_np_ps` 124 and 80. The pixel side's colour arithmetic runs on the GS's
integers held as floats (`vu_common.hlsli` `vu_col_int`, `vu_texel_int`,
`vu_texture_function_f`, `vu_dual_out_f`): every value an integer under 2^16, so each step is exact
and the result is the integer form's (`gs_texture_function`, `gs_dual_out`) bit for bit, without
the conversions between the two. A NaN texel (sampled at a NaN UV, where Q is 0) and a NaN colour
of the planes become 0, as the integer form's conversion gives them (`max(., 0)`; HLSL's `min`
would pass a NaN as its other operand, 255). `spirv_check` holds the pre-pass entries, the record stages (`_pre_vs`) and the main
shaders (`_main_vs`) to the plain budget and asks a plain variant only of the ten mesh programs'
entries (`tools/check_spirv.py` `PROGRAM_ENTRIES`, gates `size per variant` and `variants`). With
the pre-passes a device compiles the two main shaders, the ten pre-pass entries and the five
record stages in place of the program entries, none over 16,515 words.

The store builds (`ICO_VU_REC_STORES`, [PIPELINES.md](PIPELINES.md#the-vertex-and-triangle-pre-passes),
the record's two writes) of the fourteen pre-pass entries and record stages and of their batch
builds store the record from the vertex shader: `OpAccessChain` into the `u6` buffer and `OpStore`,
both in the envelope's set already (a vertex shader's stores were never outside it: the 2D and VU
shaders store their outputs), three `uint4` stores a point, the tick stage one 32-bit store of its
lane in a branch (the other lane is the other tick's draw in the same pass). They have no flat
varyings (the position, outside the clip volume, and `PointSize`) and a few dozen words fewer than
the targets' builds (this DXC and the build's flags; words): `vu_prelit_store_pre_vs` 2,095,
`vu_lit_store_pre_vs` 2,497, `vu_lit_spec_store_pre_vs` 2,150, `vu_reflect_store_pre_vs` 2,331,
`vu_skin_store_pre_vs` 2,735, `vu_skin_spec_store_pre_vs` 2,750, `vu_skin_debug_store_pre_vs`
2,817, `vu_grid_store_pre_vs` 1,795, `vu_grid_lit_store_pre_vs` 2,163, `vu_grid_spec_store_pre_vs`
2,182, `vu_tri_rule_store_pre_vs` 17,229, `vu_tri_tick_store_pre_vs` 16,535,
`vu_tri_planes_store_pre_vs` 4,185, `vu_particle_store_pre_vs` 8,805; the batch store builds
1,795 to 17,589 (`vu_tri_rule_batch_store_pre_vs`), within the plain budget (25,700). The targets'
builds are unchanged word for word. `tools/check_spirv.py`'s envelope passes them unchanged.

The compute builds (`ICO_VU_REC_COMPUTE`, which implies `ICO_VU_REC_STORES`; issue 179: the record
by compute dispatches where the vertex shaders cannot store) are the same entries called by a
compute entry each (`vu_common.hlsli` `VU_PRE_CS(cs, vs)`: `[numthreads(64, 1, 1)]`, invocation
`t.x` runs the entry as the point `t.x` when `t.x < g_aux0.z`, the dispatch's point count),
`VuPreOut` a plain struct there; the stores are the store builds'. 28 modules, `cs_6_0`
(`ico_add_shader` takes `compute`/`cs`; `embed_shaders.py` stage 2 = `RHI_STAGE_COMPUTE`), SPIR-V
and DXIL, no GLSL (`tools/spirv_to_glsl.py` writes an empty file for a `GLCompute` module: OpenGL
has no compute dispatches in this release). They read descriptor sets 0 (FrameCB) and 1 only.
`tools/check_spirv.py` holds them to the vertex shaders' gates but the envelope (class `compute`:
shape, localarray, precise, intlane; `VS_PLAIN_BUDGET`): 0 findings; words (this DXC and the
build's flags): `vu_prelit_compute_pre_cs` 2,229, `vu_lit_compute_pre_cs` 2,631,
`vu_lit_spec_compute_pre_cs` 2,284, `vu_reflect_compute_pre_cs` 2,465, `vu_skin_compute_pre_cs`
2,869, `vu_skin_spec_compute_pre_cs` 2,884, `vu_skin_debug_compute_pre_cs` 2,951,
`vu_grid_compute_pre_cs` 1,929, `vu_grid_lit_compute_pre_cs` 2,297, `vu_grid_spec_compute_pre_cs`
2,316, `vu_tri_rule_compute_pre_cs` 17,359, `vu_tri_tick_compute_pre_cs` 16,669,
`vu_tri_planes_compute_pre_cs` 4,311, `vu_particle_compute_pre_cs` 8,939; the batch compute builds
2,296 to 17,589 (`vu_tri_rule_batch_compute_pre_cs`), each about 130 words over its store twin. The
store and targets builds are unchanged byte for byte.

The index compaction's keep stage (`vu_tri_keep_compute_cs`, entry `vu_tri_keep_cs` of
`vu_tri.hlsl` with `ICO_VU_REC_COMPUTE`; [PIPELINES.md](PIPELINES.md#the-index-compaction)) is a
compute entry of its own, 64 invocations a workgroup, one a triangle: the same sets and slots as
the compute builds (FrameCB; t0 the stream's buffer, where it reads the draw's index list, b1 the
DrawCB's `g_aux0` and `g_aux1`, b2 VuCB, u6 the record it reads slots A and C and the vertices
from and writes the fourth plane's lists and counts into), no atomics on a buffer (one on a
groupshared count), 15,360 words of `VS_PLAIN_BUDGET`, class `compute`, 0 findings; no GLSL.

The draw merge's builds (`ICO_VU_MERGE`: `vu_X_merge_vs` and `vu_X_merge_plain_vs` of the seven
mesh and grid programs but the skinned ones, `vu_merge_main_vs`;
[VU1_PROGRAMS.md](VU1_PROGRAMS.md#the-draw-merge)) are the same entries reading VuCB and VuBoneCB
from t5 through a four-step search, about 500 words above each: `vu_lit_merge_vs` 52,266 of
`VS_BUDGET`, `vu_lit_merge_plain_vs` 24,124 and `vu_merge_main_vs` 6,755 of the plain budget (a
`_merge_plain_vs` and a `_main_vs` are held to it), none with a finding. With the merge on (every
device but Direct3D 11) a device compiles them in place of the plain builds of the same entries,
whose modules the merge leaves unchanged word for word (`VU_MERGE_ENTRY(vid)` is `vid` there).
The merge builds of `prelit`, `lit` and the main shader also set `VuVSOut.r.w` on the kick
triangles of a fused scissor pair, and the plane distance to -1 where the draw has no clip plane
(`vu_fused_out`, 93 to 108 words; the others pass a literal clip mode and are unchanged), which
`vu_ps` and `vu_texa_ps` read (`r.w`: `vu_dual_out_fused`, 142 words each) and the no-planes twins
`vu_np_ps` and `vu_texa_np_ps` (the plane's sign: one more argument of `vu_dual_out_f`, 44 words
each); their no-dual and destination-read twins are unchanged word for word
([VU1_PROGRAMS.md](VU1_PROGRAMS.md#the-fused-scissor-pair)).

The main shader's flat outputs at the provoking corner (`ICO_VU_FLAT0`, `vu_tri.hlsl`;
[PIPELINES.md](PIPELINES.md#flat-outputs-at-the-provoking-corner)): `vu_main_vs` 6,850 words (1,624
instructions, 199 blocks), `vu_merge_main_vs` 7,201 and `vu_velocity_main_vs` 6,542 (it calls
`vu_main_vs` for the position), each about 150 words over the build before (the corner test on
the planes, the later bias's three corners in branches), no finding; the twins
`vu_all_main_vs` and `vu_merge_all_main_vs` (`ICO_VU_FLAT0=0`, the tests' A/B alone) are the
builds before the change word for word (6,693 and 7,044). The main shader's drop verdict now
comes first (`ICO_VU_EARLY`, [PIPELINES.md](PIPELINES.md#the-drop-verdict-first)): the figures
above were measured without it, and the twins also carry `ICO_VU_EARLY=0` (the shader before both
changes, its statements through the shared verdict helper, so the same statements but not the same
words).

Every plain module is smaller than the same module of the last set that built on the Adreno 740 in
words, instructions and blocks.
The plain variant's budget is its own, `VS_PLAIN_BUDGET` (25,700, a tenth above `vu_lit_plain_vs`);
the extended ones keep `VS_BUDGET`, and `spirv_check` fails a build directory where a `vu_X_vs`
has no `vu_X_plain_vs` (`tools/check_spirv.py`, gates `size per variant` and `variants`). The
cut is about 9,500 of a plain mesh program's words (`vu_prelit_vs` without it: 12,866); it stays,
because at 4:3 it decides whether a triangle wholly beside the picture is drawn, and the plain
variant must give the extended one's picture.

The cluster entries have a third build each, the ring build (`vu_skin_ring_plain_vs`,
`vu_skin_spec_ring_plain_vs`, `vu_skin_debug_ring_plain_vs`: the plain variant with
`ICO_VU_BONES_RING=1`): `VU_BONE(i)` and `VU_BONE_BITS(i)` read `vu_ring[vu_mark.w + i]` (t5, the
VuBoneCB block's qword index in the mark lane, which no cbuffer build reads) instead of VuBoneCB at
b3, `uint4` and `asfloat` as before (the intlane gate holds). 22,340, 22,403 and 22,492 words, 240
above the plain ones, inside `VS_PLAIN_BUDGET`. They are issue 123's ladder's step 1 and the skin
check's ring read beside the picture ([VU_SKIN_CHECK.md](VU_SKIN_CHECK.md#the-ladder)); `vu1_test`
holds their probe and pictures to the plain variant's byte for byte.

## Direct3D 11: run-time compile

The Direct3D 11 backend takes no blob from the table: shader model 5.0's compiler, FXC, exists only
on Windows, and the build hosts are Linux, so the program compiles the HLSL itself at run time with
`d3dcompiler_47.dll` and keeps the results on disk. FXC at build time (no Linux FXC), SPIR-V
translated to HLSL (still FXC) and committed DXBC (stale with no Windows tester) were the
alternatives; each needs a Windows machine in the build.

**What the table carries.** With `ICO_SHADERS_HLSL_SOURCE` (on where `ICO_RHI_D3D11` is) every
`*.hlsl`, `*.hlsli` and `*.h` of `port/shaders`, and every `*.h` of the vendored shader directories
(`ICO_SHADER_THIRD_PARTY_DIRS`), is embedded by base name in `g_icoShaderSources`, and
every entry names its file (`hlslFile`) and its macros (`defines`, `"A=1,B=2"`, the entry's
`DEFINES`); `rd__make_shader` hands them to the backend in `RhiShaderDesc` (`hlslFile`, `defines`,
`sources`, `sourceCount`, `entryPoint`) instead of a blob (`port/shaders/embed_shaders.py`;
`port/render/rd_replay.c`).

**Flat registers.** FXC has no register spaces. Every declaration goes through `ICO_REG(r, s)`
(`port/shaders/reg.hlsli`): `register(r, space s)` for DXC, `register(r)` under `ICO_D3D11`. The
register numbers are distinct across the groups (`b0`; `b1`..`b3`, `t0`, `t4`, `t5`; `t1`..`t4`,
`s1`..`s4`; `u0`), so the flat namespace has no collision. A source line that names a space in
`register(...)` outside a comment, a string, a preprocessor line or `reg.hlsli` breaks the rule
(`d3d11_shader_check_sources`).

**The compile.** `d3d11_shader_compile` (`port/rhi/d3d11/d3d11_shader.c`) runs on the backend's
pipeline workers, concurrently: it loads `d3dcompiler_47.dll` once (System32 first, then the usual
search; `InitOnceExecuteOnce`), resolves `hlslFile` among the sources, and calls `D3DCompile` on
that text with the target `vs_5_0` or `ps_5_0`, `D3DCOMPILE_OPTIMIZATION_LEVEL3`, the entry's
macros plus `ICO_D3D11=1`, and an `ID3DInclude` written as a C vtable whose `Open` hands out the
embedded text of the file named (by name, else by its last path component) and whose `Close` does
nothing. Warnings do not fail the compile; each distinct warning text is logged once (32 at most). The DXBC is
`malloc`'d for the caller.

**The cache.** One file per shader, `<dir>/<key>.dxbc` (16 hex digits), read before compiling (a
hit skips the compile) and written after (`<path>.<n>.tmp` renamed over the file, so workers that
compile the same key at once leave one whole file). The key is FNV-1a 64 over the entry, the stage,
the file name, the macros, every embedded source's name and text in the table's order, the
compiler's file version and the cache folder's key (the shader set's, `pipelines-<key>.d3d11`,
[RHI.md](RHI.md#direct3d-11)), each field length-prefixed
(`d3d11_shader_cache_key`); FNV, not xxh3, because `port/rhi` does not depend on `port/render`.
The file:

| offset | bytes | holds |
| --- | --- | --- |
| 0 | 8 | `ICODXBC1` |
| 8 | 8 | the key, little-endian |
| 16 | 8 | the DXBC's length, little-endian (at most 16 MiB) |
| 24 | 8 | FNV-1a 64 of the DXBC, little-endian |
| 32 | length | the DXBC container (`DXBC` ...) |

A file with another magic or key, a length that does not match the file, a wrong hash or a body
that is not a DXBC container is a miss, and the compile writes over it
(`d3d11_shader_cache_read`, `d3d11_shader_cache_write`).

**Log lines** (`stderr`, so `ico-pc.log`):

| line | when |
| --- | --- |
| `rhi_d3d11: shader compiler d3dcompiler_47.dll loaded (<file version>) from <path>` | the first compile; `version unknown` when the file carries none |
| `rhi_d3d11: d3dcompiler_47.dll not found or without D3DCompile (error <n>): the Direct3D 11 renderer cannot compile its shaders` | once, instead |
| `rhi_d3d11: shader <name>: <file> <entry> (<target>) failed to compile (HRESULT 0x...): <compiler message>` | the first eight failures (a shader with no source or malformed macros says so instead) |
| `rhi_d3d11: <n> shaders failed so far` | every 100th failure after them |
| `rhi_d3d11: shader compiler warnings (<name>): <text>` | once per distinct text, with the first shader that drew it; 32 at most, then `more shaders warned with other texts than the 32 shown` once |
| `rhi_d3d11: shader cache <dir> could not be written: the shaders are compiled at every start` | once |
| `rhi_d3d11: shader cache <dir>: <n> hits, <m> compiles, <k> failed` | `d3d11_shader_stats(dir, &stats, true)`, for the backend to call after the start-up set and at shutdown |

**The DXC check.** `shaders_d3d11_check` (option `ICO_SHADERS_D3D11_CHECK`, on; outside `all`)
compiles every entry again with DXC, `-HV 2018 -D ICO_D3D11=1` and its own macros, to blobs under
`<build>/shaders/d3d11_check` that nothing embeds; CI's first `linux-x64` test shard builds it. It proves the
D3D11 preprocessing compiles on the build hosts. Only Windows runs FXC itself, so an FXC-only
error (shader model 5.0 limits, FXC's own warnings) shows first in a Windows player's log
(`cmake/IcoShaders.cmake`).

The commonest FXC-only error is a word FXC reserves used as a name (`bool pass` failed every
Direct3D 11 shader): `hlsl_fxc_check` (`tools/check_hlsl_fxc.py`) scans the HLSL for them.
It cannot catch FXC's X4000 "potentially uninitialized variable" errors.

## GLSL for the OpenGL backend

The OpenGL backend takes GLSL 4.30 text, translated from the SPIR-V the build already has, not
written by hand: the HLSL stays the only source. `ico_add_shader` adds one more custom command per
entry under `ICO_SHADERS_GLSL` (on by default when `ICO_RHI_OPENGL` is on and
`tools/toolchain/deps/spirv-cross/bin/spirv-cross` exists; `ICO_SPIRV_CROSS` names another
executable): `tools/spirv_to_glsl.py` runs
`spirv-cross --version 430 --no-es --combined-samplers-inherit-bindings <name>.spv` and writes
`<name>.glsl`. SPIRV-Cross is a build tool like DXC (`tools/fetch_deps.sh` section 9,
`SKIP_SPIRV_CROSS=1`; [THIRD_PARTY.md](../THIRD_PARTY.md)); nothing of it is linked or shipped.
`embed_shaders.py` deflates each file (zlib) into the table's `glsl` column, with the text length in
`glsl_text_len`; the backend inflates it with `rhi_gl_inflate_glsl` (`port/rhi/gl/gl_glsl.c`, miniz)
when it creates the shader. The deflated GLSL of the 423 translatable modules (475 entries, less the 21 below and the 31
compute builds) is about 2.0 MB.

**The binding map** (observed on the compiled modules; the SPIR-V numbers carry over unchanged):

| HLSL | GLSL |
| --- | --- |
| `b#` constant buffer | `layout(binding = #, std140) uniform`, uniform buffer binding # |
| `t#` structured buffer | `layout(binding = 16 + #, std430) readonly buffer`, shader storage binding 16 + # |
| `t#` texture with `s#` sampler | `layout(binding = 16 + #) uniform sampler2D`: SPIRV-Cross's combined sampler inherits the texture's binding, so the texture unit is 16 + # whatever the sampler (the `s#` slot has no GLSL object) |
| `t#` texture read only with `Load` | the same combined sampler, built with a dummy sampler, at unit 16 + # |
| `u#` storage image | `layout(binding = #, rgba8) uniform image2D`, image unit # (`tools/spirv_to_glsl.py` takes the SPIR-V's 48 off: OpenGL 4.3 guarantees only 8 image units) |
| dual-source output | `layout(location = 0, index = 0)` and `layout(location = 0, index = 1)` |

Two combined samplers of one texture (one with the dummy sampler, one with `g_sampler`) get the
same binding: one unit, bound once. The vertex inputs keep their SPIR-V `location`s.

**What GLSL cannot express.** An input attachment (SPIR-V `OpTypeImage` with Dim SubpassData) has
no GLSL, so the script writes an empty file for such a module and `embed_shaders.py` reads an empty
file as none (glsl NULL, glsl_len 0). That is 22 entries: the `_dstatt` builds of the sprite, texa,
aa1, stq, font, font_sheet, font_sheet_baked, fog_lut, fog_lut_buffer, vu, vu_texa, vu_np and
vu_texa_np pixel shaders (and the planes variants), `fog_lut_local_ps`, `fog_lut_local_ps_nodual`, `date_stencil_ps`,
`fx_local_ps`, `fx_local_mblur_ps` and `fx_local_straight_aura_ps`. The
`_dstrov` builds (a storage image under fragment-shader interlock) translate.
A backend without fragment-shader interlock has no blend path from these modules (see the
extensions below).

**The extensions** the GLSL asks for (`#extension` lines): `GL_EXT_control_flow_attributes` behind an
`#if defined` guard (optional) in 46 modules; in the 14 `_dstrov` modules
`GL_ARB_fragment_shader_interlock` or `GL_INTEL_fragment_shader_ordering` behind a guard that ends in
`#error` (one of the two is required: Mesa's llvmpipe has neither); `GL_ARB_texture_query_samples`
(required) in `depth_resolve_ps`. No module needs `GL_ARB_enhanced_layouts` (no `layout(offset`).

**The gates** (`tools/spirv_to_glsl.py`): the text starts with `#version 430` (`#version 450` for a module that queries a multisampled texture's sample count, `textureSamples()`: the MSAA depth resolve, `depth_resolve_ps`; a driver below OpenGL 4.5 refuses it and the renderer treats it as missing); every NoContraction
decoration of the SPIR-V surfaces as `precise` in the GLSL (a module with the decoration and no
`precise` fails the build; the counts differ by a few where SPIRV-Cross folds a decoration into one
declaration); an image uniform still at a binding of 48 or more after the u-register remap (a
declaration form the remap does not match) fails the build; `embed_shaders.py` checks a non-empty file starts with `#version`;
`shaders_table` requires that with GLSL on exactly the entries of `expectedNoGlsl` have none.
`spirv_to_glsl.py --spirv-cross <exe> --list --in <spv>...` prints name, bytes, extensions and the
two counts per module. `port/rhi/test/shaders/gen_shaders.sh` writes the RHI test shaders' GLSL
the same way into `rhi_test_glsl.h`.

### The OpenGL ES column

The OpenGL ES backend takes a second text per entry, translated from the same SPIR-V:
`ico_add_shader` adds one more custom command under `ICO_SHADERS_GLSL_ES` (the same default as
`ICO_SHADERS_GLSL`; each column is on or off by itself), where `tools/spirv_to_glsl.py --es` runs
`spirv-cross --version 320 --es --combined-samplers-inherit-bindings <name>.spv` and writes
`<name>.es.glsl` beside `<name>.glsl`. The text is ESSL 3.20 only: at 310 SPIRV-Cross drops every
`precise` without a word (`vu_lit_merge_vs`: 1022 at 320, none at 310). On an ES 3.1 context the
backend rewrites the version line instead (`rhi_gl_glsl_es_for_version`, `port/rhi/gl/gl_glsl.c`):
`#version 310 es`, then `#extension GL_EXT_gpu_shader5 : require` when the text uses `precise` and
`#extension GL_OES_sample_variables : require` when it reads `gl_SampleID` (or another sample
variable), then the rest byte for byte; on ES 3.2 the text is used as it is. Those two are the only
ESSL 3.20 constructs the texts use (a survey of every module: no texture buffers, geometry or
tessellation, `sample` qualifiers, `interpolateAt*`, `fma`, multisample arrays or image atomics;
`textureGatherOffset` and `texelFetchOffset` take constant offsets, ESSL 3.10's own forms).
`embed_shaders.py` deflates each file into the table's `glsl_es` column, with the text length in
`glsl_es_text_len` and in `glsl_es_noperspective` the locations of its `noperspective` varyings (bit
n for location n); `rhi_gl_inflate_glsl_es` inflates it and refuses a text that does not start
`#version 320 es`. The column holds 444 texts of 511 entries, 14.1 MB of text and 2.3 MB deflated
(the desktop column: 459 texts, 15.1 MB and 2.4 MB).

What the translation step changes in SPIRV-Cross's ES output:

| ES output | the column |
| --- | --- |
| `precision mediump float;` in a fragment module, `mediump` on SPIRV-Cross's row-major matrix helper | `highp` (the desktop GLSL computes at full precision); any `mediump` or `lowp` left, a fragment module without `precision highp float;`, or a sampler or image declared without `highp` fails the build |
| storage blocks at 16 + t (read) and 48 + u (written) | the points of `port/rhi/gl/gl_es_bind.h` (`GL_ES_STORAGE_POINTS`: t0 at 0, t4 at 1, t5 at 2, u6 at 3; OpenGL ES 3.1 guarantees 4 storage binding points), which the script reads; a block at a register the table lacks fails the build |
| a dual-source output (`layout(location = 0, index = 1)`), no extension line | `#extension GL_EXT_blend_func_extended : require` as the second line (113 modules) |
| `noperspective` with `#extension GL_NV_shader_noperspective_interpolation : require` | kept (190 modules); the device decides what to do where the extension is missing |

The six input-attachment builds of the local read (`fog_lut_local_ps` and its `_nodual`,
`date_stencil_ps`, `fx_local_ps`, `fx_local_mblur_ps`,
`fx_local_straight_aura_ps`: `rd__fs_local_read`) have ES texts and no
desktop GLSL: each attachment read becomes the driver's framebuffer fetch, coherent. The depth
(`g_fogDepthIn`) is read as `gl_LastFragDepthARM` through SPIRV-Cross's `--remap g_fogDepthIn
gl_LastFragDepthARM 1 --extension GL_ARM_shader_framebuffer_fetch_depth_stencil`; a colour
(`g_dateIn`, `g_destIn`) as colour output 0 made `inout` through
`--glsl-remap-ext-framebuffer-fetch 0 0` (`GL_EXT_shader_framebuffer_fetch`). `date_stencil_ps`
has no colour output for that remap to read through, so the script replaces SPIRV-Cross's sampler
and its `texelFetch` at `gl_FragCoord` with an `inout` output 0 of its own that nothing writes (the
variable holds the attachment's value, so the colour stays). `embed_shaders.py` sets
`glsl_es_local_read` on these texts, and `rd__shader_in_column` makes them only where the device
reports the local read ([BACKENDS.md](BACKENDS.md#opengl-es)). The `_dstatt` builds' input
attachment (`g_dstIn`, the destination read in rasterization order) stays Vulkan's alone.

An entry gets no ES text (an empty file, none in the table) when: it is one of the 16 `_dstatt`
builds or the 31 compute builds; its `ico_add_shader` says
`NO_GLSL_ES "Vulkan only"` (`snap_tile_quad_vs`, whose instance base ESSL cannot give, and
`shadow_tile_mask_ps`, `shadow_tile_mark_ps`, `fx_blur4_ps`, `snap_tile_comp_ps` and its `_nodual`
twin, which the renderer makes on Vulkan alone); it uses fragment-shader interlock (the 14 `_dstrov` builds: their `rgba8` image is read and
written, which ESSL allows only for the `r32` formats). The 30 `_store_pre_vs` builds have ES
texts, their written block at u6's point (the renderer makes them where the device reports vertex
stores: [PIPELINES.md](PIPELINES.md#opengl-es)). The script also leaves out
a module that reads an instance base or asks a texture for its sample count (none besides those
above). `--es --list` prints each module's line or its reason.

## Tests

| test | checks |
| --- | --- |
| `shaders_table` (`port/shaders/test/shaders_table_test.c`) | every embedded entry: SPIR-V with its magic, DXIL a signed DXBC container (none with `ICO_SHADERS_DXIL=OFF`), a known stage and entry, unique names, the expected names present, and with GLSL on a zlib stream for every entry but the 21 of `expectedNoGlsl` and the compute builds; the table's count (475 entries, 31 of them compute) from its lists |
| `shaders_opaque_store` (`port/shaders/test/shaders_opaque_store_test.c`) | every embedded entry's SPIR-V through `vkr_spirv_opaque` (`port/rhi/vk/vk_spirv_scan.c`): no store through a pointer to an image, a sampler or a sampled image (`OpStore`, `OpCopyMemory`) and no `Function` or `Private` variable of one, the form a compiler gives a texture or sampler handed to a helper by value, which Vulkan forbids (`VUID-StandaloneSpirv-OpTypeImage-06924`) and through which a Mali GPU has been seen to sample garbage (one reference port's comment); the image and sampler types met counted, so a table where the scan met none fails; CPU only. DXC legalises the HLSL's texture and sampler parameters away: a helper that takes `Texture2D` or `SamplerState` stays allowed while this passes |
| `gs_math` (`gs_math_test.c`) | `gs_math.hlsli` as C against `port/test/gs_blend_test.c`'s formulas and the GS rules for TEXA, the alpha test and the Z mapping: exhaustive where the domain is small; the shared constants pinned; the [integer forms](#integer-forms) against the operators they replace |
| `shaders_pixel` (`shaders_pixel_test.c`) | `sprite.hlsl`, `blit.hlsl` and `blend_int.hlsl` through the Vulkan RHI, texel by texel against `gs_math.hlsli` as C: untextured, modulate, the alpha test, dual-source lerps, additive with `DF_PREMUL`, PABE, FBA, tinted blits, three integer blends, `blit_vs`'s quarter turns against hand-written corners (`checkTurns`, the pre-rotated present's direction); `shaders_pixel_nodual` (`--nodual`, `ICO_VK_FAKE_NO_DUAL=1`) the two-pass fallback; `shaders_pixel_mali` under `ICO_VK_FAKE_LIMITS=mali` |
| `spirv_check` (`tools/check_spirv.py --sizes`) | every compiled SPIR-V module under the build's `shaders/`: a vertex shader without a vector of booleans, `OpAny`/`OpAll` or a boolean select, its opcodes inside the envelope's set (`OpLoopMerge`, `OpDot`, `OpLogicalNotEqual`, `OpUndef` named), every module within its size budget (a VU vertex shader's plain variant, a pre-pass entry or record stage `_pre_vs` and a main shader `_main_vs` within the plain one, the sheet text entries `font_sheet_*` within `SHEET_BUDGET`), every mesh program's entry with its `vu_X_plain_vs` (`PROGRAM_ENTRIES`), the largest module of each budget class printed last, no array-typed value (OpLoad, OpStore, OpCompositeConstruct, OpCompositeInsert, OpPhi, OpSelect, OpCopyObject, OpCopyLogical of an array type) and no local array in a vertex shader ([The envelope](#the-envelope)); the sizes and the shape census printed; the module's binary form decoded in Python, no SPIR-V tool needed |
| `shaders_d3d11_check` (a build target, `cmake/IcoShaders.cmake`) | every entry compiled by DXC under `ICO_D3D11=1` and HLSL 2018 ([Direct3D 11: run-time compile](#direct3d-11-run-time-compile)) |
| `rhi_gl_glsl` (`port/rhi/test/rhi_gl_glsl_test.c`) | the OpenGL backend's GLSL inflate: a miniz-deflated text round-trips NUL-terminated, a wrong text length, a corrupt, truncated or missing stream give none; the 4.2 context's version line (`rhi_gl_glsl_for_version`, [BACKENDS.md](BACKENDS.md#opengl-42)) on made-up texts |
| `shaders_glsl_rewrite` (`shaders_glsl_test.c --rewrite`) | that version line over every entry of the table: `#version 420`, exactly the extension lines found, the rest byte for byte, untouched on 4.3 and later |
| `rhi_gl_glsl_es` (`port/rhi/test/rhi_gl_glsl_es_test.c`) | the ES column's inflate (a desktop text refused), the ESSL 3.10 needs (`precise`, the sample variables; nothing for a word in a comment, on a preprocessor line or inside a longer name), the ES 3.1 version line on made-up texts, untouched on 3.2 and for any other first line; `gl_es_bind.h`'s four points |
| `shaders_glsl_es_table` (`port/shaders/test/shaders_glsl_es_table_test.c`) | the [ES column](#the-opengl-es-column) over every entry of the table: an ES text exactly where one is expected, a written storage block (at u6's point) in the `_store_pre_vs` builds alone, `#version 320 es`, no `mediump` or `lowp`, the blend extension line exactly with an `index = 1` output, storage blocks only at `gl_es_bind.h`'s points and each at the point of its desktop block, the desktop text's `precise` count, `glsl_es_noperspective` against the text, the five local-read texts alone with `glsl_es_local_read` and the fetch's form (an `inout` output 0 under `GL_EXT_shader_framebuffer_fetch` for a colour, `gl_LastFragDepthARM` under the ARM extension for the depth, no sampler of the attachment left), no ESSL 3.20 construct the 3.1 rewrite does not know, and the 3.1 version line byte for byte (77 for a table without the column) |
| `rhi_d3d11_shader_plan` (`port/rhi/test/rhi_d3d11_shader_plan_test.c`) | the Direct3D 11 route's portable part: macros, include lookup, the flat-register rule over the game's sources and the RHI test shader, the cache key over every table entry, the cache file |
| `vu1` (`vu1_test.c`) | the VU program shaders against `port/render/vu1_ref/`: hand traces through the `.vsm` code on the CPU, then on Vulkan every vertex shader's probe output, strips drawn through the shipped entries, and the region rule's clipping with the card verdicts handed over as the renderer does; every case whose draw has neither `VU_F_EXTENDED` nor `VU_F_TICKS` drawn again through the plain variants, its probe and pictures byte for byte the extended ones' ([The variants](#the-variants)); the CPU's card test against the reference on every vertex and strip; every case through the record (a mesh case's vertices through its pre-pass entry and its triangles through the record stages, the tick stage under the tick cameras; a particle case's sprites through `vu_particle_pre_vs`), its probe and pictures through `vu_main_vs` or `vu_particle_main_vs` and `vu_ps`, byte for byte the program entry's with `vu_legacy_ps`, the mesh, particle and tick-camera cases counted (none may be zero); the plain variants for the mesh programs' entries; `vu1_mali` under the Mali limits |
| `port/test/gs_blend_test.c` | not a ctest: a CPU program (`cc -O2`) printing how far a float blender with round-to-nearest drifts from the GS integer blender under feedback |

The Vulkan tests exit 77 (skipped) without a device (`port/shaders/test/CMakeLists.txt`; each test's
header comment). `port/rhi/test/shaders/` holds the RHI tests' own shader, compiled ahead and
committed ([RHI.md](RHI.md)).

## DXC

**The pin.** `tools/fetch_deps.sh` installs DXC at `tools/toolchain/deps/dxc/{bin,lib}`: on x86-64
Microsoft's Linux release `DXC_VERSION` v1.9.2609 (`DXC_LINUX_FILE`, checked against
`DXC_LINUX_SHA256`); on arm64, where Microsoft publishes no Linux build, the same tag built from
source at `DXC_COMMIT`, checked by the commit id and the SHA-256 of its `git archive`, with no
`libdxil.so` (the arm64 presets compile no DXIL). `SKIP_DXC=1` skips it; each value can be
overridden from the environment (`tools/fetch_deps.sh`, section 4).

**The Mac build.** `.github/workflows/apple-build.yml` (the Apple builds of `ci.yml` and `ios.yml`)
builds a host DXC on `macos-15` for the iOS and macOS jobs: v1.9.2602 at commit
`21d28f727ad395b59394815ef76012e432f7e4e5` (`ICO_MAC_DXC_TAG`, `ICO_MAC_DXC_COMMIT`), cloned with
its submodules, the `dxc` target alone in Release with SPIR-V code generation, cached under
`tools/toolchain/deps/dxc-build`; the `ios-app` and `macos-app` presets point `ICO_DXC` at
`tools/toolchain/deps/dxc-build/bin/dxc` (`.github/workflows/apple-build.yml`; `CMakePresets.json`).
