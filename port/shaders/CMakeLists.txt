# port/shaders/CMakeLists.txt: the HLSL shaders, compiled by DXC at build
# time (cmake/IcoShaders.cmake) and embedded in ico_shaders. Tests are in test/.
include(${CMAKE_SOURCE_DIR}/cmake/IcoShaders.cmake)

# name, file, entry, stage
ico_add_shader(sprite_ui_vs sprite.hlsl sprite_ui_vs vertex)
ico_add_shader(sprite_world_vs sprite.hlsl sprite_world_vs vertex)
ico_add_shader(sprite_ps sprite.hlsl sprite_ps fragment)
# TEXA per texel before the bilinear filter (24- and 16-bit textures under AEM)
ico_add_shader(sprite_texa_ps sprite.hlsl sprite_texa_ps fragment)
ico_add_shader(date_snap_ps sprite.hlsl date_snap_ps fragment)
# PRIM.AA1 lines and triangles
ico_add_shader(sprite_aa1_ui_vs sprite.hlsl sprite_aa1_ui_vs vertex)
ico_add_shader(sprite_aa1_world_vs sprite.hlsl sprite_aa1_world_vs vertex)
ico_add_shader(sprite_aa1_ps sprite.hlsl sprite_aa1_ps fragment)
ico_add_shader(blit_vs blit.hlsl blit_vs vertex)
ico_add_shader(blit_ps blit.hlsl blit_ps fragment)
# the present's box blit with the scene's depth (rd_present.c)
ico_add_shader(blit_depth_ps blit.hlsl blit_depth_ps fragment)
# the same two with the colour adjustment (tone.hlsli; rd_present.c, a
# Picture tone row not 50)
ico_add_shader(blit_tone_ps blit.hlsl blit_tone_ps fragment)
ico_add_shader(blit_depth_tone_ps blit.hlsl blit_depth_tone_ps fragment)
# the present from SCENE: the box blit reading SCENE through the reduction's
# steps, and DISPLAY drawn from SCENE on demand (port/render/rd_present_scene.c)
ico_add_shader(blit_scene_ps blit.hlsl blit_scene_ps fragment)
# the reduction with the screen softening's composite applied to each SCENE texel it reads, and a
# SCENE owed its softening drawn again (port/render/rd_soft_fold.c, behind its start-up gate check)
ico_add_shader(soft_fold_ps blit.hlsl soft_fold_ps fragment)
# the shadow count box-reduced to the GS size (rd_replay.c doShadowResolve)
ico_add_shader(box_reduce_ps blit.hlsl box_reduce_ps fragment)
# supersampling: DISPLAY box-averaged to the present box (rd_present.c)
ico_add_shader(aa_reduce_ps blit.hlsl aa_reduce_ps fragment)
# a release candidate's flicker watch: DISPLAY through a fixed grid of taps,
# one texel a tile (port/render/rd_live_flick.c; made by the rc program and the
# replay tool's watch alone)
ico_add_shader(flick_tiles_ps blit.hlsl flick_tiles_ps fragment)
# MSAA: the multisampled scene depth resolved (smallest sample), the
# single-sampled one spread over the samples, and the colour and depth
# resolved together under the covered-majority rule (rd_replay.c, the MSAA
# epoch; docs/port/MSAA.md)
ico_add_shader(depth_resolve_ps blit.hlsl depth_resolve_ps fragment)
ico_add_shader(depth_upsample_ps blit.hlsl depth_upsample_ps fragment)
# the lamps' WORK2 depth at the GS frame's size above 1x (port/render/rd_lamps.c RD_LAMPS_LOWRES)
ico_add_shader(depth_down_ps blit.hlsl depth_down_ps fragment)
ico_add_shader(depth_down_ms_ps blit.hlsl depth_down_ms_ps fragment)
ico_add_shader(msaa_resolve_ps blit.hlsl msaa_resolve_ps fragment)
# tests only, rd__camera_probe
ico_add_shader(camera_probe_ps blit.hlsl camera_probe_ps fragment)
ico_add_shader(blend_int_vs blend_int.hlsl blend_int_vs vertex)
ico_add_shader(blend_int_ps blend_int.hlsl blend_int_ps fragment)
# the depth fog's CLUT lookup (rd_replay.c doFog)
ico_add_shader(fog_lut_ps fog_lut.hlsl fog_lut_ps fragment)
# the same, reading the depth from an R32_UINT copy of it (rd_fog_path.c)
ico_add_shader(fog_lut_buffer_ps fog_lut.hlsl fog_lut_ps fragment DEFINES FOG_BUFFER=1)
# the same per sample, reading the multisampled depth (MSAA with sample-rate
# shading)
ico_add_shader(fog_lut_ms_ps fog_lut.hlsl fog_lut_ps fragment DEFINES FOG_MS=1)
# R8 coverage textures (the font atlas) behind the sprite vertex shaders
ico_add_shader(font_ps font.hlsl font_ps fragment)
# sheet text, coverage strips drawn in the menu sheets' style
ico_add_shader(font_sheet_ps font.hlsl font_sheet_ps fragment)
# the same from a 1x sheet the renderer baked on the CPU (rd_tex.c
# rd__sheet_bake_rect): four reads of the finished texels
ico_add_shader(font_sheet_baked_ps font.hlsl font_sheet_baked_ps fragment)
# the VU1 microprograms
ico_add_shader(vu_prelit_vs vu_prelit.hlsl vu_prelit_vs vertex)
ico_add_shader(vu_ps vu_prelit.hlsl vu_ps fragment)
ico_add_shader(vu_texa_ps vu_prelit.hlsl vu_texa_ps fragment)
ico_add_shader(vu_lit_vs vu_lit.hlsl vu_lit_vs vertex)
ico_add_shader(vu_lit_spec_vs vu_lit.hlsl vu_lit_spec_vs vertex)
ico_add_shader(vu_reflect_vs vu_lit.hlsl vu_reflect_vs vertex)
ico_add_shader(vu_skin_vs vu_skin.hlsl vu_skin_vs vertex)
ico_add_shader(vu_skin_spec_vs vu_skin.hlsl vu_skin_spec_vs vertex)
ico_add_shader(vu_skin_debug_vs vu_skin.hlsl vu_skin_debug_vs vertex)
ico_add_shader(vu_grid_vs vu_grid.hlsl vu_grid_vs vertex)
ico_add_shader(vu_grid_lit_vs vu_grid.hlsl vu_grid_lit_vs vertex)
ico_add_shader(vu_grid_spec_vs vu_grid.hlsl vu_grid_spec_vs vertex)
ico_add_shader(vu_particle_vs vu_particle.hlsl vu_particle_vs vertex)
# the vertex pre-pass (docs/port/PIPELINES.md, "The vertex pre-pass";
# rd_replay_vu.c rd__vu_prepass): each mesh program's vertices once, as records
# (vu_X_pre_vs, vu_pre_ps into three RGBA32_UINT targets)
foreach(_v prelit:prelit lit:lit lit_spec:lit reflect:lit skin:skin skin_spec:skin skin_debug:skin
        grid:grid grid_lit:grid grid_spec:grid)
    string(REGEX REPLACE ":.*" "" _e "${_v}")
    string(REGEX REPLACE ".*:" "" _f "${_v}")
    ico_add_shader(vu_${_e}_pre_vs vu_${_f}.hlsl vu_${_e}_pre_vs vertex)
endforeach()
ico_add_shader(vu_pre_ps vu_tri.hlsl vu_pre_ps fragment)
# the ten mesh program entries' plain variants (ICO_VU_PLAIN, vu_common.hlsli):
# no card test and no tick cameras, the fallback's entries on a device of the
# table (rd_pipeline.c rd__vu_policy_init, g_rd.vsFallback; issue 107: the
# Adreno 740's compiler hung the device on the extended ones)
foreach(_v prelit:prelit lit:lit lit_spec:lit reflect:lit skin:skin skin_spec:skin skin_debug:skin
        grid:grid grid_lit:grid grid_spec:grid)
    string(REGEX REPLACE ":.*" "" _e "${_v}")
    string(REGEX REPLACE ".*:" "" _f "${_v}")
    ico_add_shader(vu_${_e}_plain_vs vu_${_f}.hlsl vu_${_e}_vs vertex DEFINES ICO_VU_PLAIN=1)
endforeach()
# the cluster entries' plain variants with the bones read through the ring
# (ICO_VU_BONES_RING, vu_common.hlsli: t5 from VuCB's mark lane instead of
# VuBoneCB at b3): issue 123's ladder, made only under [dev] vu_bones = ring
# (rd_pipeline.c rd__vu_policy_init) and by the skin check's ring-read probe
# and twin (rd_vu_bones.c); docs/port/VU_SKIN_CHECK.md "The ladder"
foreach(_e skin skin_spec skin_debug)
    ico_add_shader(vu_${_e}_ring_plain_vs vu_skin.hlsl vu_${_e}_vs vertex
                   DEFINES ICO_VU_PLAIN=1 ICO_VU_BONES_RING=1)
endforeach()
# the FMV picture (port/render/rd_video.c)
ico_add_shader(yuv_vs yuv.hlsl yuv_vs vertex)
ico_add_shader(yuv_ps yuv.hlsl yuv_ps fragment)
# a movie's field deinterlaced and converted at the picture's size
ico_add_shader(yuv_field_ps yuv.hlsl yuv_field_ps fragment)
# staticBlur.c's sprites in the GS integer arithmetic
# (port/render/rd_blur.c)
ico_add_shader(fx_rect_vs fx_sprite.hlsl fx_rect_vs vertex)
ico_add_shader(fx_sprite_ps fx_sprite.hlsl fx_sprite_ps fragment)
# COLCLAMP 0 screen prims (darkVolume.c)
ico_add_shader(wrap_acc_ps raw_wrap.hlsl wrap_acc_ps fragment)
ico_add_shader(wrap_resolve_ps raw_wrap.hlsl wrap_resolve_ps fragment)
# perspective-correct STQ on screen prims
ico_add_shader(sprite_stq_ui_vs sprite.hlsl sprite_stq_ui_vs vertex)
ico_add_shader(sprite_stq_world_vs sprite.hlsl sprite_stq_world_vs vertex)
ico_add_shader(sprite_stq_ps sprite.hlsl sprite_stq_ps fragment)
# the CRT filter (port/render/rd_crt.c)
ico_add_shader(crt_vs crt.hlsl crt_vs vertex)
ico_add_shader(crt_bloom_ps crt.hlsl crt_bloom_ps fragment)
ico_add_shader(crt_blur_ps crt.hlsl crt_blur_ps fragment)
ico_add_shader(crt_ps crt.hlsl crt_ps fragment)
# AMD FidelityFX Super Resolution 1.0 at the present (port/render/rd_fsr1.c;
# Options > Picture > Upscaling): EASU then RCAS, behind blit_vs. HLSL 2018:
# the vendored headers (port/third_party/fsr1) use the vector ?:
ico_add_shader(fsr1_easu_ps fsr1.hlsl fsr1_easu_ps fragment HLSL2018)
ico_add_shader(fsr1_rcas_ps fsr1.hlsl fsr1_rcas_ps fragment HLSL2018)
# tests only: the probe output of vu1_test (VU_F_PROBE)
ico_add_shader(vu_probe_ps vu_prelit.hlsl vu_probe_ps fragment)
# the entries that call gs_dual_out, without the second output,
# for a device without dual-source blending (rd_pipeline.c rd__expand_no_dual)
foreach(_e sprite_ps sprite_texa_ps sprite_aa1_ps sprite_stq_ps)
    ico_add_shader(${_e} sprite.hlsl ${_e} fragment DEFINES ICO_NO_DUAL=1 SUFFIX _nodual)
endforeach()
ico_add_shader(fog_lut_ps fog_lut.hlsl fog_lut_ps fragment DEFINES ICO_NO_DUAL=1 SUFFIX _nodual)
ico_add_shader(fog_lut_buffer_ps fog_lut.hlsl fog_lut_ps fragment
               DEFINES FOG_BUFFER=1 ICO_NO_DUAL=1 SUFFIX _nodual)
ico_add_shader(fog_lut_ms_ps fog_lut.hlsl fog_lut_ps fragment
               DEFINES FOG_MS=1 ICO_NO_DUAL=1 SUFFIX _nodual)
ico_add_shader(font_ps font.hlsl font_ps fragment DEFINES ICO_NO_DUAL=1 SUFFIX _nodual)
ico_add_shader(font_sheet_ps font.hlsl font_sheet_ps fragment DEFINES ICO_NO_DUAL=1 SUFFIX _nodual)
ico_add_shader(font_sheet_baked_ps font.hlsl font_sheet_baked_ps fragment DEFINES ICO_NO_DUAL=1
               SUFFIX _nodual)
ico_add_shader(vu_ps vu_prelit.hlsl vu_ps fragment DEFINES ICO_NO_DUAL=1 SUFFIX _nodual)
ico_add_shader(vu_texa_ps vu_prelit.hlsl vu_texa_ps fragment DEFINES ICO_NO_DUAL=1 SUFFIX _nodual)
# the same two with no discard at all (ICO_VU_NODISCARD: the clip plane's,
# the side bands', DATE's and the alpha test's left out), for the passes the
# renderer proved none of those can fire for (port/render/rd_nodiscard.h:
# made only once the discard-free twins are tried, on a device without
# dual-source blending)
ico_add_shader(vu_ps vu_prelit.hlsl vu_ps fragment DEFINES ICO_NO_DUAL=1 ICO_VU_NODISCARD=1
               SUFFIX _nodual_nd)
ico_add_shader(vu_texa_ps vu_prelit.hlsl vu_texa_ps fragment DEFINES ICO_NO_DUAL=1
               ICO_VU_NODISCARD=1 SUFFIX _nodual_nd)
# vu_ps_nodual's fast-set build (ICO_VU_FAST: textured, MODULATE with TCC,
# RGBA32, no GS levels, nearest, DATE, clip plane or alpha test held as
# constants, common.hlsli), for the passes whose DrawCB holds exactly those
# (port/render/rd_fastps.h: made only once the build is tried, on a device
# without dual-source blending); the side band's discard kept
ico_add_shader(vu_ps vu_prelit.hlsl vu_ps fragment DEFINES ICO_NO_DUAL=1 ICO_VU_FAST=1
               SUFFIX _nodual_fast)
# and its discard-free form (ICO_VU_NODISCARD too), for a pass that took the
# discard-free twin under that twin's own rule (port/render/rd_nodiscard.h)
# and whose DrawCB is in the fast set
ico_add_shader(vu_ps vu_prelit.hlsl vu_ps fragment DEFINES ICO_NO_DUAL=1 ICO_VU_FAST=1
               ICO_VU_NODISCARD=1 SUFFIX _nodual_fast_nd)

# the same entries computing the GS blend from the destination (the exact
# blend, port/render/rd_dst_read.c): _dstrov reads and writes the target
# as a rasterizer-ordered view (D3D12 ROV, Vulkan fragment shader
# interlock), _dstatt reads the colour attachment in rasterization order
# (Vulkan only; its DXIL is the ROV build, never used)
foreach(_e sprite_ps sprite_texa_ps sprite_aa1_ps sprite_stq_ps)
    ico_add_shader(${_e} sprite.hlsl ${_e} fragment DEFINES ICO_DST_READ=1 SUFFIX _dstrov)
    ico_add_shader(${_e} sprite.hlsl ${_e} fragment DEFINES ICO_DST_READ=2 SUFFIX _dstatt)
endforeach()
foreach(_v rov:1 att:2)
    string(REGEX REPLACE ":.*" "" _s "${_v}")
    string(REGEX REPLACE ".*:" "" _d "${_v}")
    ico_add_shader(fog_lut_ps fog_lut.hlsl fog_lut_ps fragment DEFINES ICO_DST_READ=${_d}
                   SUFFIX _dst${_s})
    ico_add_shader(fog_lut_buffer_ps fog_lut.hlsl fog_lut_ps fragment
                   DEFINES FOG_BUFFER=1 ICO_DST_READ=${_d} SUFFIX _dst${_s})
    ico_add_shader(font_ps font.hlsl font_ps fragment DEFINES ICO_DST_READ=${_d} SUFFIX _dst${_s})
    ico_add_shader(font_sheet_ps font.hlsl font_sheet_ps fragment DEFINES ICO_DST_READ=${_d}
                   SUFFIX _dst${_s})
    ico_add_shader(font_sheet_baked_ps font.hlsl font_sheet_baked_ps fragment
                   DEFINES ICO_DST_READ=${_d} SUFFIX _dst${_s})
    ico_add_shader(vu_ps vu_prelit.hlsl vu_ps fragment DEFINES ICO_DST_READ=${_d} SUFFIX _dst${_s})
    ico_add_shader(vu_texa_ps vu_prelit.hlsl vu_texa_ps fragment DEFINES ICO_DST_READ=${_d}
                   SUFFIX _dst${_s})
endforeach()

# The ids and names of the entries below are rd_internal.h's RD_VS_OPTIONAL_FIRST /
# RD_FS_OPTIONAL_FIRST on (rd_gpu_init.c s_vsNames, s_fsNames); a module missing
# from the table leaves its id empty (rd__gpu_init).
# The record stages (vu_main_vs, vu_particle_main_vs, vu_tri_rule_pre_vs,
# vu_tri_tick_pre_vs, vu_tri_planes_pre_vs, vu_particle_pre_vs)
# the triangle pre-pass's record stages and the sprites' (docs/port/RENDER.md,
# "The vertex and triangle pre-passes"; rd_replay_vu.c rd__vu_prepass) and
# the main vertex shaders drawing from the record (with vu_ps, as the
# programs' entries)
ico_add_shader(vu_main_vs vu_tri.hlsl vu_main_vs vertex)
ico_add_shader(vu_tri_rule_pre_vs vu_tri.hlsl vu_tri_rule_pre_vs vertex)
ico_add_shader(vu_tri_tick_pre_vs vu_tri.hlsl vu_tri_tick_pre_vs vertex)
ico_add_shader(vu_tri_planes_pre_vs vu_tri.hlsl vu_tri_planes_pre_vs vertex)
ico_add_shader(vu_particle_main_vs vu_particle.hlsl vu_particle_main_vs vertex)
ico_add_shader(vu_particle_pre_vs vu_particle.hlsl vu_particle_pre_vs vertex)
# The velocity pass (vu_velocity_main_vs, velocity_ps)
# a mesh or grid draw of list 0 again from the record with its motion
# between the two records of its vertices, into VELOCITY (docs/port/RENDER.md,
# "Velocity"; rd_replay_vu_passes.inc vuVelPass; made by rd_velocity.c only while the
# temporal upscaler's switch is on: no id in the tables)
ico_add_shader(vu_velocity_main_vs vu_velocity.hlsl vu_velocity_main_vs vertex)
ico_add_shader(velocity_ps vu_velocity.hlsl velocity_ps fragment)
# The pre-pass's batch builds (vu_X_batch_pre_vs)
# the ten pre-pass entries and the four record stages read their VuCB and
# VuBoneCB from the upload ring at t5 (ICO_VU_PRE_BATCH, vu_common.hlsli
# vu_pre_batch_entry), so one point draw records many entries
# (rd_replay_vu.c vuPrepassRun; [dev] vu_prepass_batch = false draws through
# the builds above, one an entry)
foreach(_v prelit:prelit lit:lit lit_spec:lit reflect:lit skin:skin skin_spec:skin skin_debug:skin
        grid:grid grid_lit:grid grid_spec:grid tri_rule:tri tri_tick:tri tri_planes:tri
        particle:particle)
    string(REGEX REPLACE ":.*" "" _e "${_v}")
    string(REGEX REPLACE ".*:" "" _f "${_v}")
    ico_add_shader(vu_${_e}_batch_pre_vs vu_${_f}.hlsl vu_${_e}_pre_vs vertex
                   DEFINES ICO_VU_PRE_BATCH=1)
endforeach()
# The record's store builds (vu_X_store_pre_vs, vu_X_batch_store_pre_vs)
# the same fourteen entries and their batch builds writing the record into
# the frame slot's record buffer from the vertex shader (ICO_VU_REC_STORES,
# vu_common.hlsli vu_rec_store: RWStructuredBuffer u6, a position outside
# the clip volume), drawn by pipelines without rasterization and without a
# fragment shader in a pass without attachments, wherever the device has
# vertex stores (RhiLimits.vertexStores; port/render/rd_vu_record.c, [dev]
# vu_record = targets keeps vu_pre_ps and the three RGBA32_UINT targets)
foreach(_v prelit:prelit lit:lit lit_spec:lit reflect:lit skin:skin skin_spec:skin skin_debug:skin
        grid:grid grid_lit:grid grid_spec:grid tri_rule:tri tri_tick:tri tri_planes:tri
        particle:particle)
    string(REGEX REPLACE ":.*" "" _e "${_v}")
    string(REGEX REPLACE ".*:" "" _f "${_v}")
    ico_add_shader(vu_${_e}_store_pre_vs vu_${_f}.hlsl vu_${_e}_pre_vs vertex
                   DEFINES ICO_VU_REC_STORES=1)
    ico_add_shader(vu_${_e}_batch_store_pre_vs vu_${_f}.hlsl vu_${_e}_pre_vs vertex
                   DEFINES ICO_VU_PRE_BATCH=1 ICO_VU_REC_STORES=1)
endforeach()
# The record's compute builds (vu_X_compute_pre_cs, vu_X_batch_compute_pre_cs)
# the same fourteen entries and their batch builds as compute entries
# (ICO_VU_REC_COMPUTE, vu_common.hlsli VU_PRE_CS: one invocation a point, 64
# to a group, the count in the DrawCB's aux0.z), storing the record words as
# the store builds do, dispatched where the vertex shaders cannot store and
# the device takes compute work (RhiLimits.computeStores; the Mali-G52 of
# issue 179; port/render/rd_vu_record.c, [dev] vu_record = compute). No
# GLSL (tools/spirv_to_glsl.py writes none for a compute module: OpenGL has
# no compute dispatches in this release)
foreach(_v prelit:prelit lit:lit lit_spec:lit reflect:lit skin:skin skin_spec:skin skin_debug:skin
        grid:grid grid_lit:grid grid_spec:grid tri_rule:tri tri_tick:tri tri_planes:tri
        particle:particle)
    string(REGEX REPLACE ":.*" "" _e "${_v}")
    string(REGEX REPLACE ".*:" "" _f "${_v}")
    ico_add_shader(vu_${_e}_compute_pre_cs vu_${_f}.hlsl vu_${_e}_pre_cs compute
                   DEFINES ICO_VU_REC_COMPUTE=1)
    ico_add_shader(vu_${_e}_batch_compute_pre_cs vu_${_f}.hlsl vu_${_e}_pre_cs compute
                   DEFINES ICO_VU_PRE_BATCH=1 ICO_VU_REC_COMPUTE=1)
endforeach()
# The zero-area cull's rule stage (vu_tri.hlsl with ICO_VU_ZERO=1;
# port/render/rd_vu_zero.h, docs/port/ZERO_AREA_CULL.md "The zero-area cull"): the
# rule stage's six builds again with the test, under names of their own, so
# every module above is the build without the cull byte for byte; the
# renderer makes the one its record and batches take only once it tries the
# cull (rd_vu_zero_run.c), never at its start
ico_add_shader(vu_tri_rule_zero_pre_vs vu_tri.hlsl vu_tri_rule_pre_vs vertex DEFINES ICO_VU_ZERO=1)
ico_add_shader(vu_tri_rule_zero_batch_pre_vs vu_tri.hlsl vu_tri_rule_pre_vs vertex
               DEFINES ICO_VU_ZERO=1 ICO_VU_PRE_BATCH=1)
ico_add_shader(vu_tri_rule_zero_store_pre_vs vu_tri.hlsl vu_tri_rule_pre_vs vertex
               DEFINES ICO_VU_ZERO=1 ICO_VU_REC_STORES=1)
ico_add_shader(vu_tri_rule_zero_batch_store_pre_vs vu_tri.hlsl vu_tri_rule_pre_vs vertex
               DEFINES ICO_VU_ZERO=1 ICO_VU_PRE_BATCH=1 ICO_VU_REC_STORES=1)
ico_add_shader(vu_tri_rule_zero_compute_pre_cs vu_tri.hlsl vu_tri_rule_pre_cs compute
               DEFINES ICO_VU_ZERO=1 ICO_VU_REC_COMPUTE=1)
ico_add_shader(vu_tri_rule_zero_batch_compute_pre_cs vu_tri.hlsl vu_tri_rule_pre_cs compute
               DEFINES ICO_VU_ZERO=1 ICO_VU_PRE_BATCH=1 ICO_VU_REC_COMPUTE=1)
# The index compaction's keep stage (vu_tri.hlsl vu_tri_keep_cs; port/render/
# rd_vu_compact.c, docs/port/PIPELINES.md "The index compaction"): after the
# compute record's pass T, a draw's index list written again into the
# record's fourth plane with each triangle that provably draws nothing as a
# clipped filler, one invocation a triangle; compute alone (no GLSL, as the
# record's compute builds)
ico_add_shader(vu_tri_keep_compute_cs vu_tri.hlsl vu_tri_keep_cs compute
               DEFINES ICO_VU_REC_COMPUTE=1)
# The draw merge's builds (vu_X_merge_vs, vu_X_merge_plain_vs, vu_merge_main_vs)
# the mesh and grid programs' entries (both variants) and vu_main_vs read
# every draw's VuCB and VuBoneCB from the upload ring at t5 through the run's
# table (ICO_VU_MERGE, vu_common.hlsli vu_merge_entry), so consecutive draws
# with the same state are one indexed draw (rd_replay_vu.c vuDraw; [dev]
# vu_merge = false draws through the builds above, one draw a command)
foreach(_v prelit:prelit lit:lit lit_spec:lit reflect:lit grid:grid grid_lit:grid
        grid_spec:grid)
    string(REGEX REPLACE ":.*" "" _e "${_v}")
    string(REGEX REPLACE ".*:" "" _f "${_v}")
    ico_add_shader(vu_${_e}_merge_vs vu_${_f}.hlsl vu_${_e}_vs vertex DEFINES ICO_VU_MERGE=1)
    ico_add_shader(vu_${_e}_merge_plain_vs vu_${_f}.hlsl vu_${_e}_vs vertex
                   DEFINES ICO_VU_MERGE=1 ICO_VU_PLAIN=1)
endforeach()
ico_add_shader(vu_merge_main_vs vu_tri.hlsl vu_main_vs vertex DEFINES ICO_VU_MERGE=1)
# The plain path's vertex shader (port/render/rd_plain_draw.c): a prelit
# draw's corners as the CPU evaluated them (rd_plain_corner.c), fetched from
# the ring at t5 and passed on; made only under the tests' ICO_RD_PLAIN_DRAW=1
ico_add_shader(plain_corner_vs plain_corner.hlsl plain_corner_vs vertex DEFINES ICO_VU_MERGE=1)
# The native draw's vertex shader (port/render/rd_native.c): a prelit
# command's vertices from the mesh's own stream through its index list, the
# reference's corner position (the GS position, else the homogeneous form
# the GPU clips), the GPU's interpolation into the pixel shaders' no-planes
# builds; made only under the tests' ICO_RD_NATIVE_DRAW=1
ico_add_shader(vu_native_prelit_vs vu_native.hlsl vu_native_prelit_vs vertex)
# its draw merge's build (the run's table of VuCBs, as vu_X_merge_vs)
ico_add_shader(vu_native_prelit_merge_vs vu_native.hlsl vu_native_prelit_vs vertex
               DEFINES ICO_VU_MERGE=1)
# the same draw of a command with the hide or later mark, through the mesh's
# own list: the triangle's marks, the later triangle's depth as the
# reference's (vu_later_bias); and its merge build
ico_add_shader(vu_native_prelit_marks_vs vu_native.hlsl vu_native_prelit_marks_vs vertex)
ico_add_shader(vu_native_prelit_marks_merge_vs vu_native.hlsl vu_native_prelit_marks_vs vertex
               DEFINES ICO_VU_MERGE=1)
# the same two forms for the lit meshes (normal_l, codes 32 to 38: the
# variant in the native draw's vu_rec.w), and their merge builds
ico_add_shader(vu_native_lit_vs vu_native_lit.hlsl vu_native_lit_vs vertex)
ico_add_shader(vu_native_lit_merge_vs vu_native_lit.hlsl vu_native_lit_vs vertex
               DEFINES ICO_VU_MERGE=1)
ico_add_shader(vu_native_lit_marks_vs vu_native_lit.hlsl vu_native_lit_marks_vs vertex)
ico_add_shader(vu_native_lit_marks_merge_vs vu_native_lit.hlsl vu_native_lit_marks_vs vertex
               DEFINES ICO_VU_MERGE=1)
# the same draw for the skinned meshes (cluster, codes 20 to 24: the
# variant in vu_rec.w, the bones from VuBoneCB), and its merge build
ico_add_shader(vu_native_skin_vs vu_native_skin.hlsl vu_native_skin_vs vertex)
ico_add_shader(vu_native_skin_merge_vs vu_native_skin.hlsl vu_native_skin_vs vertex
               DEFINES ICO_VU_MERGE=1)
# the same draw for the grids (mesh, codes 20 to 24: the payload's stream,
# the variant in vu_rec.w), and its merge build
ico_add_shader(vu_native_grid_vs vu_native_grid.hlsl vu_native_grid_vs vertex)
ico_add_shader(vu_native_grid_merge_vs vu_native_grid.hlsl vu_native_grid_vs vertex
               DEFINES ICO_VU_MERGE=1)
# The main shader's twins before its flat outputs moved to the provoking
# corner and before its drop verdict came first (vu_all_main_vs,
# vu_merge_all_main_vs)
# vu_main_vs and vu_merge_main_vs with ICO_VU_FLAT0=0 (vu_tri.hlsl): every
# corner computing the planes, as before v0.11.6, and ICO_VU_EARLY=0: a
# culled triangle's corners computed in full, as before v0.11.12; made only
# under the tests' ICO_RD_VU_FLAT0=0 (port/render/rd_vu_flat0.c, the A/B
# rd_vu_flat0_ab); no id in the tables
ico_add_shader(vu_all_main_vs vu_tri.hlsl vu_main_vs vertex
               DEFINES ICO_VU_FLAT0=0 ICO_VU_EARLY=0)
ico_add_shader(vu_merge_all_main_vs vu_tri.hlsl vu_main_vs vertex
               DEFINES ICO_VU_MERGE=1 ICO_VU_FLAT0=0 ICO_VU_EARLY=0)
# The 2D plane builds (sprite_*_ps_planes and their twins)
# the screen-prim triangles with their planes (rd_screen_planes.c): the
# planes build of sprite.hlsl (ICO_SPRITE_PLANES), whose SpriteVSOut and
# SpriteStqVSOut carry the planes; every other sprite entry is the plain
# build (pos, colour, uv or stq)
foreach(_e sprite_plane_ui_vs sprite_plane_world_vs sprite_stq_plane_ui_vs
        sprite_stq_plane_world_vs)
    ico_add_shader(${_e} sprite.hlsl ${_e} vertex DEFINES ICO_SPRITE_PLANES=1)
endforeach()
# their pixel shaders (rd__plane_pass), with the _nodual, _dstrov and
# _dstatt twins of the plain entries
foreach(_e sprite_ps sprite_texa_ps sprite_stq_ps)
    ico_add_shader(${_e}_planes sprite.hlsl ${_e} fragment DEFINES ICO_SPRITE_PLANES=1)
    ico_add_shader(${_e}_planes sprite.hlsl ${_e} fragment
                   DEFINES ICO_SPRITE_PLANES=1 ICO_NO_DUAL=1 SUFFIX _nodual)
    ico_add_shader(${_e}_planes sprite.hlsl ${_e} fragment
                   DEFINES ICO_SPRITE_PLANES=1 ICO_DST_READ=1 SUFFIX _dstrov)
    ico_add_shader(${_e}_planes sprite.hlsl ${_e} fragment
                   DEFINES ICO_SPRITE_PLANES=1 ICO_DST_READ=2 SUFFIX _dstatt)
endforeach()
# The tiler passes (fog_lut_local_ps, fx_blur2_ps, date_clear_ps, date_stencil_ps)
# the fog's depth read inside the scene pass by local read (RD_FOG_LOCAL,
# rd_replay.c doFog), with its two-pass twin; DATE through the stencil bit's
# setup (rd_replay_tiler.c rd__replay_date_take); a staticBlur pair folded into one pass
# (rd_replay_tiler.c rd__replay_blur_fold). The fold is on every backend (RdProfile.blurFold:
# every class but Mali), so fx_blur2_ps's DXIL and GLSL are used; the other three are
# Vulkan only in use, their DXIL a plain build, never used
ico_add_shader(fog_lut_local_ps fog_lut.hlsl fog_lut_ps fragment DEFINES FOG_LOCAL=1)
ico_add_shader(fog_lut_local_ps fog_lut.hlsl fog_lut_ps fragment
               DEFINES FOG_LOCAL=1 ICO_NO_DUAL=1 SUFFIX _nodual)
ico_add_shader(date_clear_ps sprite.hlsl date_clear_ps fragment)
ico_add_shader(date_stencil_ps sprite.hlsl date_stencil_ps fragment DEFINES ICO_DATE_STENCIL=1)
ico_add_shader(fx_blur2_ps fx_sprite.hlsl fx_blur2_ps fragment)
# two staticBlur pairs in one pass (port/render/rd_replay_tiler.c, the lamps' RD_LAMPS_FOLD4):
# Vulkan only in use (rd_replay.c makes the module on Vulkan alone), its DXIL and GLSL plain
# builds, never used; no OpenGL ES text
ico_add_shader(fx_blur4_ps fx_sprite.hlsl fx_blur4_ps fragment NO_GLSL_ES "Vulkan only")
# The glow's blur chain in two passes (port/render/rd_glow_blur.c, the lamps' RD_LAMPS_GLOWBLUR):
# a few hardware-bilinear taps a texel across, then down, behind fx_rect_vs; used on every
# backend where it is asked for
ico_add_shader(fx_glowblur_ps fx_glowblur.hlsl fx_glowblur_ps fragment)
# The shadow's levels above 1x (port/render/rd_shadowres.c): the game's level step at every texel of a
# level at the scene's scale, and one axis of the tent its magnification supplied, behind
# blit_vs; made only once a scene above 1x draws a shadow, on every backend
ico_add_shader(shadowres_step_ps shadowres.hlsl shadowres_step_ps fragment)
ico_add_shader(shadowres_tent_ps shadowres.hlsl shadowres_tent_ps fragment)
ico_add_shader(shadowres_tent2_ps shadowres.hlsl shadowres_tent2_ps fragment)
# the first level's step reading the count from the depth-stencil's stencil
# through the count's table (SHADOWRES_FROM_STENCIL: no full-size count pass;
# rd_shadowres.c "The count from the stencil"), the same bytes; on every
# backend with the stencil view
ico_add_shader(shadowres_step_stencil_ps shadowres.hlsl shadowres_step_ps fragment
               DEFINES SHADOWRES_FROM_STENCIL=1)
# the tent's empty skip (rd_shadowres.c "The tent's empty skip"): a level's
# mask of nonzero cells and the one-pass tent that returns 0 at once where
# every cell it reads is 0, the same bytes; made only where the skip is asked
ico_add_shader(shadowres_mask_ps shadowres.hlsl shadowres_mask_ps fragment)
ico_add_shader(shadowres_tent2_skip_ps shadowres.hlsl shadowres_tent2_ps fragment
               DEFINES SHADOWRES_TENT_SKIP=1)
# the first step with its columns' weights and indices once a texel
# (rd_shadowres.c "The first step's columns once"), from the count and from
# the stencil, the same bytes; made only where it is asked
ico_add_shader(shadowres_step_hoist_ps shadowres.hlsl shadowres_step_ps fragment
               DEFINES SHADOWRES_STEP_HOIST=1)
ico_add_shader(shadowres_step_stencil_hoist_ps shadowres.hlsl shadowres_step_ps fragment
               DEFINES SHADOWRES_FROM_STENCIL=1 SHADOWRES_STEP_HOIST=1)
# Motion blur: Smooth's accumulator (port/render/rd_blur_smooth.c): its step
# and its resolve into the RGBA8 target the motion blur's sprite reads, behind
# blit_vs; used on both backends
ico_add_shader(fx_acc_ps fx_sprite.hlsl fx_acc_ps fragment)
ico_add_shader(fx_acc_resolve_ps fx_sprite.hlsl fx_acc_resolve_ps fragment)
# The crack filler above 1x (port/render/rd_crack_fill.c): the pixels no
# draw covered between two drawn ones take the nearer one's colour after
# lists 4-6, and the filled pixels counted a 16 x 16 block a texel,
# behind blit_vs; used on both backends
ico_add_shader(crack_fill_ps blit.hlsl crack_fill_ps fragment)
ico_add_shader(crack_count_ps blit.hlsl crack_count_ps fragment)
# the same fill for a reach of at most 1 texel on each axis (2x on a whole
# scale): the four neighbours first (CRACK_REACH_1), the same bytes
ico_add_shader(crack_fill1_ps blit.hlsl crack_fill_ps fragment DEFINES CRACK_REACH_1=1)
# the fill's straight-line entries, one a reach (crack_straight.hlsl: crack_at with every depth a
# load at a constant offset, one branch, the early leave), over the texels a reach and one from
# every edge (port/render/rd_crack_straight.c, crack_fill_ps beside them, behind its start-up
# self-test); used on every backend
ico_add_shader(crack_straight_22_ps crack_straight.hlsl crack_straight_22_ps fragment
               DEFINES CRACK_STRAIGHT_RX=2 CRACK_STRAIGHT_RY=2)
ico_add_shader(crack_straight_32_ps crack_straight.hlsl crack_straight_32_ps fragment
               DEFINES CRACK_STRAIGHT_RX=3 CRACK_STRAIGHT_RY=2)
# The shadow count read from the stencil in one draw (port/render/rd_replay.c
# shadowCountOne: the stencil view and the count's table, box_reduce_ps's
# average above 1x), behind blit_vs; used on every backend with the view
ico_add_shader(shadow_count_ps blit.hlsl shadow_count_ps fragment)
# the same read a texel a load, with no gather in the module
# (SHADOW_COUNT_LOAD): Direct3D's stencil view takes no gather
# (RhiLimits.stencilGather), and the loads in force elsewhere
# (rd_shadow_one.c); the same bytes
ico_add_shader(shadow_count_load_ps blit.hlsl shadow_count_ps fragment DEFINES SHADOW_COUNT_LOAD=1)
# The shadow tiles (port/render/rd_shadow_tile.c): a shadow level's tile mask
# (integer loads of the level's alpha) and the composite's dead tiles marked
# in the stencil's bit 7 from it, behind blit_vs; made on Vulkan alone (the
# path needs DATE through the stencil bit; no OpenGL ES text)
ico_add_shader(shadow_tile_mask_ps blit.hlsl shadow_tile_mask_ps fragment NO_GLSL_ES "Vulkan only")
ico_add_shader(shadow_tile_mark_ps blit.hlsl shadow_tile_mark_ps fragment NO_GLSL_ES "Vulkan only")
# The blur sprite's UINT-view build (fx_sprite_u_ps)
# fx_sprite_ps reading its textures through their RGBA8_UINT views
# (RHI_TEX_UINT_VIEW; rd_replay.c doBlurSpriteDraw)
ico_add_shader(fx_sprite_u_ps fx_sprite.hlsl fx_sprite_ps fragment DEFINES ICO_UINT_SRC=1)
# The aura's feedback read in two passes (port/render/rd_aura_box.c): the
# box's rows into ROWBOX (RGBA16_UINT), then FEED128's draw summing them
# (the UINT build: t1 ROWBOX read as integers), behind fx_rect_vs; the same
# bytes as fx_sprite_ps; used on every backend where it is on
ico_add_shader(fx_aura_rows_ps fx_sprite.hlsl fx_aura_rows_ps fragment)
ico_add_shader(fx_aura_sum_ps fx_sprite.hlsl fx_aura_sum_ps fragment DEFINES ICO_UINT_SRC=1)
# The pixel-diet builds (vu_np_ps, vu_np_ps_dstatt, vu_texa_np_ps, fx_frame_ps, fx_local_ps)
# vu_ps and vu_texa_ps without the planes' inputs, for a target at a
# fractional scale (ICO_VU_NO_PLANES; port/render/rd_pixel_plan.c
# rd__vu_pixel_fs), with their two-pass twins; fx_sprite_ps's frame-size
# forms (ICO_FX_FRAME: the alpha-only and premultiplied outputs) and its
# destination read by local read (ICO_FX_DST_LOCAL; port/render/rd_fx_plan.c
# rd__fx_plan_draw). vu_np_ps and vu_texa_np_ps also have the attachment
# read's twin (vu_np_ps_dstatt, vu_texa_np_ps_dstatt: GS state as shader
# data at a fractional scale, port/render/rd_uber.c, and the native draw;
# the storage read has none); no other exact-blend twins
ico_add_shader(vu_np_ps vu_prelit.hlsl vu_ps fragment DEFINES ICO_VU_NO_PLANES=1)
ico_add_shader(vu_np_ps vu_prelit.hlsl vu_ps fragment DEFINES ICO_VU_NO_PLANES=1 ICO_NO_DUAL=1
               SUFFIX _nodual)
ico_add_shader(vu_np_ps vu_prelit.hlsl vu_ps fragment DEFINES ICO_VU_NO_PLANES=1 ICO_DST_READ=2
               SUFFIX _dstatt)
ico_add_shader(vu_texa_np_ps vu_prelit.hlsl vu_texa_ps fragment DEFINES ICO_VU_NO_PLANES=1)
ico_add_shader(vu_texa_np_ps vu_prelit.hlsl vu_texa_ps fragment DEFINES ICO_VU_NO_PLANES=1
               ICO_NO_DUAL=1 SUFFIX _nodual)
# and its attachment read's twin, as vu_np_ps's (the native draw's textured
# passes under GS state as shader data: a 24- or 16-bit texture under AEM)
ico_add_shader(vu_texa_np_ps vu_prelit.hlsl vu_texa_ps fragment DEFINES ICO_VU_NO_PLANES=1
               ICO_DST_READ=2 SUFFIX _dstatt)
# the light sources with the glow off drawn into the picture by the glow's weight (ICO_VU_SOURCE;
# port/render/rd_glow_source.c): vu_source_ps any state's, vu_source_lean_ps the state every marked
# surface of the disc has (textured, MODULATE with TCC, an RGBA32 texel, no alpha test, no GS
# levels; the factor FIX, or As under PABE for its cut triangles), its depth tested before the
# shader; no planes and no destination read in either
ico_add_shader(vu_source_ps vu_prelit.hlsl vu_ps fragment DEFINES ICO_VU_NO_PLANES=1 ICO_VU_SOURCE=1)
ico_add_shader(vu_source_ps vu_prelit.hlsl vu_ps fragment DEFINES ICO_VU_NO_PLANES=1 ICO_VU_SOURCE=1
               ICO_NO_DUAL=1 SUFFIX _nodual)
ico_add_shader(vu_source_lean_ps vu_prelit.hlsl vu_ps fragment
               DEFINES ICO_VU_NO_PLANES=1 ICO_VU_SOURCE=1 ICO_VU_LEAN=1 ICO_VU_LEAN_FORM=1
               ICO_VU_LEAN_FBA=0 ICO_VU_LEAN_PM=2 ICO_VU_LEAN_LOD=0 ICO_VU_EARLY=1)
ico_add_shader(vu_source_lean_ps vu_prelit.hlsl vu_ps fragment
               DEFINES ICO_VU_NO_PLANES=1 ICO_VU_SOURCE=1 ICO_VU_LEAN=1 ICO_VU_LEAN_FORM=1
               ICO_VU_LEAN_FBA=0 ICO_VU_LEAN_PM=2 ICO_VU_LEAN_LOD=0 ICO_VU_EARLY=1 ICO_NO_DUAL=1
               SUFFIX _nodual)
# vu_np_ps's lean entries for list 0's world (ICO_VU_LEAN: textured, MODULATE with TCC, an RGBA32
# texel, no GS levels, nearest, DATE, clip plane, Full pixel crop, PABE, FIX factor or premultiplied
# form; port/render/rd_vu_lean.c, behind its start-up self-test against vu_np_ps), one module a
# state combination, each compiled alone: the alpha test's form (ICO_VU_LEAN_FORM: nd no test and no
# discard with early fragment tests, s no test with the side band's discard, a and b the GREATER
# split's two passes) and FBA (ICO_VU_LEAN_FBA), each with its two-pass twin; made on every backend
# where it is asked
foreach(_v nd:0 s:1 a:2 b:3)
    string(REGEX REPLACE ":.*" "" _n "${_v}")
    string(REGEX REPLACE ".*:" "" _f "${_v}")
    set(_x "")
    if(_n STREQUAL "nd")
        set(_x ICO_VU_NODISCARD=1)
    endif()
    foreach(_fba 0 1)
        set(_e vu_np_lean_${_n}_ps)
        if(_fba)
            set(_e vu_np_lean_${_n}_fba_ps)
        endif()
        ico_add_shader(${_e} vu_prelit.hlsl vu_ps fragment DEFINES ICO_VU_NO_PLANES=1 ICO_VU_LEAN=1
                       ICO_VU_LEAN_FORM=${_f} ICO_VU_LEAN_FBA=${_fba} ${_x})
        ico_add_shader(${_e} vu_prelit.hlsl vu_ps fragment DEFINES ICO_VU_NO_PLANES=1 ICO_VU_LEAN=1
                       ICO_VU_LEAN_FORM=${_f} ICO_VU_LEAN_FBA=${_fba} ${_x} ICO_NO_DUAL=1
                       SUFFIX _nodual)
        # the two-pass blend's alpha pass, one module a form and FBA (ICO_VU_LEAN_ROLE 2: its
        # mask A alone, its RGB not computed; the base _nodual build above is the single pass)
        string(REGEX REPLACE "_ps$" "_alp_ps" _ea "${_e}")
        ico_add_shader(${_ea} vu_prelit.hlsl vu_ps fragment DEFINES ICO_VU_NO_PLANES=1 ICO_VU_LEAN=1
                       ICO_VU_LEAN_FORM=${_f} ICO_VU_LEAN_FBA=${_fba} ${_x} ICO_NO_DUAL=1
                       ICO_VU_LEAN_ROLE=2 SUFFIX _nodual)
    endforeach()
    # its colour pass and the one-pass blend's carry, one module a form (ICO_VU_LEAN_ROLE 1: the
    # factor in c0.a, FBA never read)
    ico_add_shader(vu_np_lean_${_n}_col_ps vu_prelit.hlsl vu_ps fragment DEFINES ICO_VU_NO_PLANES=1
                   ICO_VU_LEAN=1 ICO_VU_LEAN_FORM=${_f} ICO_VU_LEAN_FBA=0 ${_x} ICO_NO_DUAL=1
                   ICO_VU_LEAN_ROLE=1 SUFFIX _nodual)
endforeach()
ico_add_shader(fx_frame_ps fx_sprite.hlsl fx_sprite_ps fragment DEFINES ICO_FX_FRAME=1)
# fx_frame_ps for the glow's paste alone (ICO_FX_PASTE: the words the paste never changes held as
# constants, the branches it never takes left out; port/render/rd_paste_spec.c, behind its
# start-up self-test against fx_frame_ps): Vulkan only in use (rd_paste_spec.c makes the module
# on Vulkan alone), its DXIL and GLSL plain builds, never used
ico_add_shader(fx_paste_ps fx_sprite.hlsl fx_sprite_ps fragment DEFINES ICO_FX_FRAME=1
               ICO_FX_PASTE=1)
ico_add_shader(fx_local_ps fx_sprite.hlsl fx_sprite_ps fragment DEFINES ICO_FX_DST_LOCAL=1)
# fx_sprite_ps for the reduction alone at scale 1 (ICO_FX_REDUCE: the words the reduction never
# changes held as constants, the above-1x loops, the destination read, DATE, the blend and the
# alpha test left out; port/render/rd_reduce_spec.c, behind its start-up self-test against
# fx_sprite_ps): Vulkan only in use (made on Vulkan alone), its DXIL and GLSL plain builds, never used
ico_add_shader(fx_reduce_ps fx_sprite.hlsl fx_sprite_ps fragment DEFINES ICO_FX_REDUCE=1)
# fx_sprite_ps for the motion blur alone (ICO_FX_MBLUR: TEXTURED, ABE and the destination read
# held set, the above-1x loops, the fades fold, DATE and the alpha test left out, every other word
# read at run time; port/render/rd_mblur_spec.c, behind its start-up self-test against
# fx_sprite_ps), on every backend
ico_add_shader(fx_mblur_ps fx_sprite.hlsl fx_sprite_ps fragment DEFINES ICO_FX_MBLUR=1)
# and fx_mblur_ps with the motion blur's forms (ICO_FX_MB_FORMS: DISPLAY's taps addressed directly,
# by two or one hardware bilinear taps, chosen by DrawCB.aux0.x; port/render/rd_mblur_forms.c,
# behind its start-up self-test against fx_mblur_ps), on every backend; fx_mblur_ps unchanged
ico_add_shader(fx_mblur_forms_ps fx_sprite.hlsl fx_sprite_ps fragment DEFINES ICO_FX_MBLUR=1
               ICO_FX_MB_FORMS=1)
# and each form of it alone, the word a constant (ICO_FX_MB_FORM: the direct taps, with two hardware
# taps, with one; rd_mblur_forms.c binds them by the pipeline key, fx_mblur_forms_ps keeping the rc
# bench's rows)
foreach(_mbf IN ITEMS "direct;1" "two;3" "one;5")
    list(GET _mbf 0 _mbf_name)
    list(GET _mbf 1 _mbf_word)
    ico_add_shader(fx_mblur_${_mbf_name}_ps fx_sprite.hlsl fx_sprite_ps fragment
                   DEFINES ICO_FX_MBLUR=1 ICO_FX_MB_FORMS=1 ICO_FX_MB_FORM=${_mbf_word})
endforeach()
# and the motion blur's entry with DISPLAY's GS bilinear by three gathers (fx_mblur_gather.hlsl,
# fx_mblur_ps's build of fx_sprite.hlsl with an entry of its own; port/render/rd_mblur_gather.c,
# behind its start-up self-test against fx_mblur_ps), on every backend
ico_add_shader(fx_mblur_gather_ps fx_mblur_gather.hlsl fx_mblur_gather_ps fragment DEFINES
               ICO_FX_MBLUR=1)
# and its twin on fx_local_ps (ICO_FX_DST_LOCAL: the destination by local read in the open pass,
# where the device has it; port/render/rd_mblur_local.c, behind its start-up self-test against
# fx_local_ps): no GLSL (an input attachment), its DXIL never used (no local read on D3D12)
ico_add_shader(fx_local_mblur_ps fx_sprite.hlsl fx_sprite_ps fragment DEFINES ICO_FX_DST_LOCAL=1
               ICO_FX_MBLUR=1)
# fx_sprite_ps for the constant fold alone (ICO_FX_CONST: the untextured sprite of the colour mask A
# without its blend, the aura's paste over the rows proven alpha 0 among them; the texture's path,
# the destination read, DATE, the blend and the alpha test left out; port/render/rd_const_spec.c,
# behind its start-up self-test against fx_sprite_ps): made on every backend whose table holds it
ico_add_shader(fx_const_ps fx_sprite.hlsl fx_sprite_ps fragment DEFINES ICO_FX_CONST=1)
# fx_frame_ps for the glow's mask alone (ICO_FX_MASK: SCENE's alpha into WORK2 at SCENE's scale, the
# alpha alone; the kernels' paths, the texture function, the destination read, DATE and the blend
# left out; port/render/rd_mask_spec.c, behind its start-up self-test against fx_frame_ps), on
# every backend
ico_add_shader(fx_mask_ps fx_sprite.hlsl fx_sprite_ps fragment DEFINES ICO_FX_FRAME=1 ICO_FX_MASK=1)
# fx_sprite_ps for a sprite that neither blends nor reads its destination (ICO_FX_PLAIN: the
# destination read, the blend's arithmetic, DATE and the fades fold left out; the glow's WORK2 into
# WORK0 above 1x; port/render/rd_fx_plain.c, behind its start-up self-test against fx_sprite_ps),
# on every backend
ico_add_shader(fx_plain_ps fx_sprite.hlsl fx_sprite_ps fragment DEFINES ICO_FX_PLAIN=1)
# fx_sprite_ps for a sprite that blends over its destination read from the snapshot (ICO_FX_BLEND:
# the unblended paths, DATE and the fades fold left out; the aura's paste drawn whole, its
# AURA_WORK into WORK0, the glow's blended WORK sprites; port/render/rd_fx_blend.c, behind its
# start-up self-test against fx_sprite_ps), on every backend
ico_add_shader(fx_blend_ps fx_sprite.hlsl fx_sprite_ps fragment DEFINES ICO_FX_BLEND=1)
# fx_plain_ps for a sprite drawn by the area box on both axes from an RGBA32 source over a window of
# 9 x 13 taps at immediate offsets (ICO_FX_BOX, box_fixed.hlsli: the glow's WORK2 into WORK0 at the
# Pixel 4 XL's 3.75 x 3.214; port/render/rd_fx_box.c, over the fragments whose taps lie inside the
# source, behind its start-up self-test against fx_plain_ps), on every backend
ico_add_shader(fx_box9x13_ps fx_sprite.hlsl fx_sprite_ps fragment DEFINES ICO_FX_BOX=1)
# the straight-line entries (fx_straight.hlsl: one block, no loop, no branch, every texel load at a
# constant offset): fx_blend_ps for the aura's paste drawn whole and fx_mblur_ps for the motion blur,
# each for its one DrawCB form, over the texels whose taps lie inside the source
# (port/render/rd_fx_straight.c, the replaced entry beside them, behind its start-up self-test), on
# every backend
ico_add_shader(fx_straight_aura_ps fx_straight.hlsl fx_straight_aura_ps fragment
               DEFINES ICO_FX_BLEND=1 ICO_FX_STRAIGHT=1)
ico_add_shader(fx_straight_mblur_ps fx_straight.hlsl fx_straight_mblur_ps fragment
               DEFINES ICO_FX_MBLUR=1 ICO_FX_STRAIGHT=2)
# and the aura's paste with its destination by the local read, beside fx_local_ps in the open pass
# (port/render/rd_aura_local.c, behind its start-up self-test): no desktop GLSL (an input
# attachment), its DXIL never used (no local read on D3D12)
ico_add_shader(fx_local_straight_aura_ps fx_straight.hlsl fx_local_straight_aura_ps fragment
               DEFINES ICO_FX_DST_LOCAL=1 ICO_FX_STRAIGHT=3)
# the straight-line entries of the screen sprites the lean sprite entries draw over the whole
# picture (sprite_straight.hlsl: one entry a per-draw case, SS_IN the input, SS_OUT the output; no
# loop, no branch on a DrawCB word; port/render/rd_sprite_straight.c, chosen by the pipeline key,
# behind its start-up self-test against sprite_ps), on every backend, and their two-pass twins
# (ICO_NO_DUAL: made in their place on a device without dual-source blending); the two colour
# passes of LERP As (SS_OUT 2) only as _nodual twins
ico_add_shader(sprite_straight_tex_ps sprite_straight.hlsl sprite_straight_ps fragment
               DEFINES SS_IN=1 SS_OUT=0)
ico_add_shader(sprite_straight_tex_ps sprite_straight.hlsl sprite_straight_ps fragment
               DEFINES SS_IN=1 SS_OUT=0 ICO_NO_DUAL=1 SUFFIX _nodual)
ico_add_shader(sprite_straight_tex_fix_ps sprite_straight.hlsl sprite_straight_ps fragment
               DEFINES SS_IN=1 SS_OUT=1)
ico_add_shader(sprite_straight_tex_fix_ps sprite_straight.hlsl sprite_straight_ps fragment
               DEFINES SS_IN=1 SS_OUT=1 ICO_NO_DUAL=1 SUFFIX _nodual)
ico_add_shader(sprite_straight_date_gt_ps sprite_straight.hlsl sprite_straight_ps fragment
               DEFINES SS_IN=2 SS_OUT=0)
ico_add_shader(sprite_straight_date_gt_ps sprite_straight.hlsl sprite_straight_ps fragment
               DEFINES SS_IN=2 SS_OUT=0 ICO_NO_DUAL=1 SUFFIX _nodual)
ico_add_shader(sprite_straight_date_gt_asf_ps sprite_straight.hlsl sprite_straight_ps fragment
               DEFINES SS_IN=2 SS_OUT=2 ICO_NO_DUAL=1 SUFFIX _nodual)
ico_add_shader(sprite_straight_flat_ps sprite_straight.hlsl sprite_straight_ps fragment
               DEFINES SS_IN=3 SS_OUT=0)
ico_add_shader(sprite_straight_flat_ps sprite_straight.hlsl sprite_straight_ps fragment
               DEFINES SS_IN=3 SS_OUT=0 ICO_NO_DUAL=1 SUFFIX _nodual)
ico_add_shader(sprite_straight_flat_fix_ps sprite_straight.hlsl sprite_straight_ps fragment
               DEFINES SS_IN=3 SS_OUT=1)
ico_add_shader(sprite_straight_flat_fix_ps sprite_straight.hlsl sprite_straight_ps fragment
               DEFINES SS_IN=3 SS_OUT=1 ICO_NO_DUAL=1 SUFFIX _nodual)
ico_add_shader(sprite_straight_flat_asf_ps sprite_straight.hlsl sprite_straight_ps fragment
               DEFINES SS_IN=3 SS_OUT=2 ICO_NO_DUAL=1 SUFFIX _nodual)
# and the reduction above 1x with the fades fold (SS_IN 4: sprite_fold's steps written out, each by
# a select, the bars' row split its one branch; rd_sprite_straight.c's TEX_FADES, its own self-test)
ico_add_shader(sprite_straight_tex_fades_ps sprite_straight.hlsl sprite_straight_ps fragment
               DEFINES SS_IN=4 SS_OUT=0)
ico_add_shader(sprite_straight_tex_fades_ps sprite_straight.hlsl sprite_straight_ps fragment
               DEFINES SS_IN=4 SS_OUT=0 ICO_NO_DUAL=1 SUFFIX _nodual)
# the straight-line entries of the softening in the reduction (soft_fold_ps for one composite and
# for two) and of the present's box blit (blit_ps and blit_tone_ps for its one DrawCB), behind
# blit_vs (blit_straight.hlsl; port/render/rd_sprite_straight.c, behind its start-up self-test), on
# every backend
ico_add_shader(blit_copy_ps blit_straight.hlsl blit_copy_ps fragment DEFINES BS_ENTRY=1)
ico_add_shader(blit_copy_tone_ps blit_straight.hlsl blit_copy_tone_ps fragment DEFINES BS_ENTRY=2)
ico_add_shader(soft_fold_one_ps blit_straight.hlsl soft_fold_one_ps fragment DEFINES BS_ENTRY=3)
ico_add_shader(soft_fold_two_ps blit_straight.hlsl soft_fold_two_ps fragment DEFINES BS_ENTRY=4)
# and with the fades fold on (its steps written out, each by a select: rd_sprite_straight.c's
# fades cases, on in a release candidate)
ico_add_shader(soft_fold_one_fades_ps blit_straight.hlsl soft_fold_one_fades_ps fragment
               DEFINES BS_ENTRY=5)
ico_add_shader(soft_fold_two_fades_ps blit_straight.hlsl soft_fold_two_fades_ps fragment
               DEFINES BS_ENTRY=6)
# sprite_ps for the shadow composites and levels alone (ICO_SPRITE_COMP: the flags they draw with
# held as constants, every other branch left out; port/render/rd_comp_spec.c, behind its start-up
# self-test against sprite_ps): Vulkan only in use (rd_comp_spec.c makes the module on Vulkan
# alone), its DXIL and GLSL plain builds, never used
ico_add_shader(sprite_comp_ps sprite.hlsl sprite_comp_ps fragment DEFINES ICO_SPRITE_COMP=1)
# and its two-pass twin (ICO_NO_DUAL: c0 alone, the DrawCB's pass bits; rd_comp_spec.c makes it
# in place of sprite_comp_ps on a device without dual-source blending, behind the same self-test
# drawn through the two-pass blend against sprite_ps_nodual)
ico_add_shader(sprite_comp_ps sprite.hlsl sprite_comp_ps fragment DEFINES ICO_SPRITE_COMP=1
               ICO_NO_DUAL=1 SUFFIX _nodual)
# the DATE form (ICO_SPRITE_COMP_DATE: sprite_ps's DATE test by the snapshot first; the shadow
# composites under DATE where there is no local read): a module of its own, so sprite_comp_ps holds
# no DATE code (rd_comp_spec.c picks one by the DrawCB's DATE flag), and its two-pass twin
ico_add_shader(sprite_comp_date_ps sprite.hlsl sprite_comp_ps fragment DEFINES ICO_SPRITE_COMP=1
               ICO_SPRITE_COMP_DATE=1)
ico_add_shader(sprite_comp_date_ps sprite.hlsl sprite_comp_ps fragment DEFINES ICO_SPRITE_COMP=1
               ICO_SPRITE_COMP_DATE=1 ICO_NO_DUAL=1 SUFFIX _nodual)
# sprite_ps for the reduction's hardware sprite above 1x (ICO_SPRITE_REDUCE: DATE, the above-1x
# kernel and the GS's levels left out, every other word read at run time; port/render/rd_reduce_hw.c,
# behind its start-up self-test against sprite_ps), on every backend, and its two-pass twin
# (ICO_NO_DUAL: made in its place on a device without dual-source blending)
ico_add_shader(sprite_reduce_ps sprite.hlsl sprite_reduce_ps fragment DEFINES ICO_SPRITE_REDUCE=1)
ico_add_shader(sprite_reduce_ps sprite.hlsl sprite_reduce_ps fragment DEFINES ICO_SPRITE_REDUCE=1
               ICO_NO_DUAL=1 SUFFIX _nodual)
# sprite_ps for an untextured screen draw (ICO_SPRITE_FLAT: the vertex colour, the alpha test and
# the outputs alone, every word read at run time; the pause menu's dim over the whole picture;
# port/render/rd_flat_hw.c, behind its start-up self-test against sprite_ps), on every backend,
# and its two-pass twin (ICO_NO_DUAL: made in its place on a device without dual-source blending)
ico_add_shader(sprite_flat_ps sprite.hlsl sprite_flat_ps fragment DEFINES ICO_SPRITE_FLAT=1)
ico_add_shader(sprite_flat_ps sprite.hlsl sprite_flat_ps fragment DEFINES ICO_SPRITE_FLAT=1
               ICO_NO_DUAL=1 SUFFIX _nodual)
# sprite_ps for a textured screen draw above 1x (ICO_SPRITE_A1X: DATE, the GS's levels and the fades
# fold left out, the above-1x kernels and their pairs kept, every word read at run time; the
# softening's SCENE into AA0; port/render/rd_a1x_hw.c, behind its start-up self-test against
# sprite_ps), on every backend, and its two-pass twin
ico_add_shader(sprite_a1x_ps sprite.hlsl sprite_a1x_ps fragment DEFINES ICO_SPRITE_A1X=1)
ico_add_shader(sprite_a1x_ps sprite.hlsl sprite_a1x_ps fragment DEFINES ICO_SPRITE_A1X=1
               ICO_NO_DUAL=1 SUFFIX _nodual)
# the softening's SCENE into AA0 by one form of the area box alone, each its own entry with the
# other forms' code absent (ICO_A1X_FORM; port/render/rd_a1x_form.c binds them by the pipeline key):
# the loads, the x pairs, the quads (the rc bench's), and the loads at fixed offsets at the Pixel 4
# XL's three logged steps (the window and the steps constants), each with its two-pass twin
foreach(_a1xf IN ITEMS "loads;1;" "pairs;2;" "quads;3;"
                       "fixed_240x206;4;A1XF_SX=240 A1XF_SY=206 A1XF_WX=9 A1XF_WY=8"
                       "fixed_239x180;4;A1XF_SX=239 A1XF_SY=180 A1XF_WX=9 A1XF_WY=7"
                       "fixed_380x161;4;A1XF_SX=380 A1XF_SY=161 A1XF_WX=13 A1XF_WY=6")
    list(GET _a1xf 0 _a1xf_name)
    list(GET _a1xf 1 _a1xf_form)
    list(GET _a1xf 2 _a1xf_more)
    separate_arguments(_a1xf_more)
    ico_add_shader(sprite_a1x_${_a1xf_name}_ps sprite.hlsl sprite_a1x_form_ps fragment
                   DEFINES ICO_A1X_FORM=${_a1xf_form} ${_a1xf_more})
    ico_add_shader(sprite_a1x_${_a1xf_name}_ps sprite.hlsl sprite_a1x_form_ps fragment
                   DEFINES ICO_A1X_FORM=${_a1xf_form} ${_a1xf_more} ICO_NO_DUAL=1 SUFFIX _nodual)
endforeach()
# fog_lut_ps drawn in the fog's own pass after the crack fill (FOG_CRACK: a texel the fill gave its
# nearer end's colour takes that end's depth texel and dither cell, crack_test.hlsli's test; every
# other texel fog_lut_ps's arithmetic; port/render/rd_fog_one.c, behind its start-up self-test
# against the fill drawn after the fog), on every backend, and its two-pass twin (ICO_NO_DUAL)
ico_add_shader(fog_crack_ps fog_lut.hlsl fog_lut_ps fragment DEFINES FOG_CRACK=1)
ico_add_shader(fog_crack_ps fog_lut.hlsl fog_lut_ps fragment DEFINES FOG_CRACK=1 ICO_NO_DUAL=1
               SUFFIX _nodual)
# fog_lut_ps for the one case the game's fog draws above 1x on a float depth with dual-source
# blending (fog_straight.hlsl: every per-draw choice the CPU's gate, one branch, the Z test's
# discard; port/render/rd_fog_straight.c, behind its start-up self-test against fog_lut_ps), on
# every backend
ico_add_shader(fog_straight_ps fog_straight.hlsl fog_straight_ps fragment DEFINES FOG_STRAIGHT=1)
# and its two-pass build (the colour pass, the one-pass blend's carry and the alpha pass by the
# DrawCB's DF_NODUAL_FACTOR as a select), for a device without dual-source blending
ico_add_shader(fog_straight_ps fog_straight.hlsl fog_straight_ps fragment DEFINES FOG_STRAIGHT=1
               ICO_NO_DUAL=1 SUFFIX _nodual)
# fog_straight_ps without its Z test's discard (FOG_ZTEST: the pipeline's depth test GEQUAL at the
# sprite's depth does the compare, on SCENE's depth bound read-only in SCENE's open pass;
# port/render/rd_fog_ztest.c, behind its start-up self-test against fog_straight_ps), on every
# backend, and its two-pass build
ico_add_shader(fog_straight_zt_ps fog_straight.hlsl fog_straight_ps fragment
               DEFINES FOG_STRAIGHT=1 FOG_ZTEST=1)
ico_add_shader(fog_straight_zt_ps fog_straight.hlsl fog_straight_ps fragment
               DEFINES FOG_STRAIGHT=1 FOG_ZTEST=1 ICO_NO_DUAL=1 SUFFIX _nodual)
# the rc bench's experiment rows' fog upsample (try_fog_half.hlsl; port/render/rd_try_fog_half.c):
# the fog drawn at half or a quarter of SCENE's size applied in the fog's place, depth-aware
ico_add_shader(try_fog_up_ps try_fog_half.hlsl try_fog_up_ps fragment DEFINES FOG_STRAIGHT=1)
# the glow's paste, its mask and the constant fold by straight-line entries (glow_straight.hlsl: no
# loop, no per-draw branch, the GS bilinear's taps as loads at constant offsets), each for its one
# case, over the texels the sprite covers with its taps inside the source
# (port/render/rd_glow_straight.c, the replaced entry beside them, behind its start-up self-test)
ico_add_shader(fx_paste_straight_ps glow_straight.hlsl fx_paste_straight_ps fragment
               DEFINES ICO_FX_FRAME=1 ICO_FX_PASTE=1 GLOW_STRAIGHT=1)
ico_add_shader(fx_mask_straight_ps glow_straight.hlsl fx_mask_straight_ps fragment
               DEFINES ICO_FX_FRAME=1 ICO_FX_MASK=1 GLOW_STRAIGHT=2)
ico_add_shader(fx_const_straight_ps glow_straight.hlsl fx_const_straight_ps fragment
               DEFINES ICO_FX_CONST=1 GLOW_STRAIGHT=3)
# the softening's SCENE into AA0 in two steps (aa0_rows.hlsl: the area box's rounded rows into ROWS,
# RGBA16F, behind fx_rect_vs, a window of 9 or 13 taps at immediate offsets; then AA0's own draw
# summing 8 or 13 of them at immediate offsets, with its two-pass twin; no loop, no branch on a
# DrawCB word; port/render/rd_aa0_rows.c, behind its start-up self-test against sprite_a1x_ps), on
# every backend
ico_add_shader(aa0_rows9_ps aa0_rows.hlsl aa0_rows_ps fragment DEFINES ICO_AA0_ROWS_WX=9)
ico_add_shader(aa0_rows13_ps aa0_rows.hlsl aa0_rows_ps fragment DEFINES ICO_AA0_ROWS_WX=13)
foreach(_a0c 8 13)
    ico_add_shader(aa0_col${_a0c}_ps aa0_rows.hlsl aa0_col_ps fragment DEFINES ICO_AA0_COL_WY=${_a0c})
    ico_add_shader(aa0_col${_a0c}_ps aa0_rows.hlsl aa0_col_ps fragment
                   DEFINES ICO_AA0_COL_WY=${_a0c} ICO_NO_DUAL=1 SUFFIX _nodual)
endforeach()
# the rc bench's reduction rows (reduce_rows.hlsl, port/render/rd_reduce_rows.c, made at their
# first use): the reduction's sprite by the plain copy, in its state, by Load, and with the tint and
# the fades fold in float (reduce_float.hlsli)
ico_add_shader(reduce_row_copy_ps reduce_rows.hlsl reduce_row_copy_ps fragment DEFINES RR_ENTRY=1)
ico_add_shader(reduce_row_copy_dual_ps reduce_rows.hlsl reduce_row_copy_dual_ps fragment
               DEFINES RR_ENTRY=2)
ico_add_shader(reduce_row_load_ps reduce_rows.hlsl reduce_row_load_ps fragment DEFINES RR_ENTRY=3)
ico_add_shader(reduce_row_float_ps reduce_rows.hlsl reduce_row_float_ps fragment
               DEFINES RR_ENTRY=4)
# and by one constant texel's sample, and by a constant colour (no texture read)
ico_add_shader(reduce_row_const_uv_ps reduce_rows.hlsl reduce_row_const_uv_ps fragment
               DEFINES RR_ENTRY=5)
ico_add_shader(reduce_row_const_ps reduce_rows.hlsl reduce_row_const_ps fragment
               DEFINES RR_ENTRY=6)
# the reduction's draw at one SCENE texel a DISPLAY texel in float (reduce_float.hlsl,
# port/render/rd_reduce_float.c: made at start-up, held to the general entry by its self-test):
# the TEX case, the TEX_FADES case and the identity's plain copy; dual-source only
ico_add_shader(reduce_float_tex_ps reduce_float.hlsl reduce_float_tex_ps fragment DEFINES RF_ENTRY=1)
ico_add_shader(reduce_float_fades_ps reduce_float.hlsl reduce_float_fades_ps fragment
               DEFINES RF_ENTRY=2)
ico_add_shader(reduce_float_copy_ps reduce_float.hlsl reduce_float_copy_ps fragment
               DEFINES RF_ENTRY=3)
# the reduction drawn straight into the window's image in the present's pass (reduce_window.hlsl,
# port/render/rd_reduce_window.c: the reduction's float arithmetic at the box blit's texel)
ico_add_shader(reduce_window_ps reduce_window.hlsl reduce_window_ps fragment)
# the rc bench's probe draws (adreno_probe.hlsl: one block each, no loop, branch or discard): a
# full-target draw behind fx_rect_vs with a constant colour, one point load or one bilinear sample,
# for the bench's adreno rows (port/render/rd_adreno_rows.c, made at their first use)
ico_add_shader(adreno_const_ps adreno_probe.hlsl adreno_const_ps fragment
               DEFINES ICO_ADRENO_PROBE=1)
ico_add_shader(adreno_point_ps adreno_probe.hlsl adreno_point_ps fragment
               DEFINES ICO_ADRENO_PROBE=2)
ico_add_shader(adreno_bilinear_ps adreno_probe.hlsl adreno_bilinear_ps fragment
               DEFINES ICO_ADRENO_PROBE=3)
# and in the motion blur's pass in place of its draws (the adreno rows MB_*): DISPLAY's loads, the
# snapshot's, the motion blur's arithmetic at fixed offsets (the one-of-each and no-lerp probes
# retired for the list 0 price entries' slots, port/render/rd_l0_price.h)
ico_add_shader(adreno_mb_d1_ps adreno_probe.hlsl adreno_mb_d1_ps fragment DEFINES ICO_ADRENO_PROBE=4)
ico_add_shader(adreno_mb_d4_ps adreno_probe.hlsl adreno_mb_d4_ps fragment DEFINES ICO_ADRENO_PROBE=5)
ico_add_shader(adreno_mb_s1_ps adreno_probe.hlsl adreno_mb_s1_ps fragment DEFINES ICO_ADRENO_PROBE=6)
ico_add_shader(adreno_mb_full_ps adreno_probe.hlsl adreno_mb_full_ps fragment
               DEFINES ICO_ADRENO_PROBE=8)
# the rc bench's vertex fetch rows (vfetch_probe.hlsl; port/render/rd_vfetch_rows.c, made at their
# first use): one synthetic scene, its words read a different way in each entry (plain attributes,
# vu_main_vs's storage-block gather, the same under vu_main_vs's block names for the buffer
# texture, per-instance attributes, blocks bound with their reads dead, the gather with
# vu_main_vs's outputs), with their own pixel entries; none in the renderer's own tables
ico_add_shader(vf_attr_vs vfetch_probe.hlsl vf_attr_vs vertex DEFINES ICO_VFETCH_ATTR=1)
ico_add_shader(vf_gather_vs vfetch_probe.hlsl vf_gather_vs vertex
               DEFINES ICO_VFETCH_GATHER=1 ICO_VFETCH_ENTRY=vf_gather_vs)
ico_add_shader(vf_btex_vs vfetch_probe.hlsl vf_btex_vs vertex
               DEFINES ICO_VFETCH_BTEX=1 ICO_VFETCH_ENTRY=vf_btex_vs)
ico_add_shader(vf_inst_vs vfetch_probe.hlsl vf_inst_vs vertex DEFINES ICO_VFETCH_INST=1)
ico_add_shader(vf_dead_vs vfetch_probe.hlsl vf_dead_vs vertex DEFINES ICO_VFETCH_DEAD=1)
ico_add_shader(vf_wide_vs vfetch_probe.hlsl vf_wide_vs vertex DEFINES ICO_VFETCH_WIDE=1)
ico_add_shader(vf_ps vfetch_probe.hlsl vf_ps fragment DEFINES ICO_VFETCH_PS=1)
ico_add_shader(vf_wide_ps vfetch_probe.hlsl vf_wide_ps fragment DEFINES ICO_VFETCH_WIDE_PS=1)
# the aura's SCENE into ROWBOX by a fixed window of loads (aura_rows.hlsl over fx_sprite.hlsl's
# functions, behind fx_rect_vs: 16 or 24 loads at immediate offsets, no loop; the same bytes as
# fx_aura_rows_ps; port/render/rd_aura_rows.c, behind its start-up self-test), on every backend
ico_add_shader(fx_aura_rows16_ps aura_rows.hlsl fx_aura_rows_fixed_ps fragment
               DEFINES ICO_AURA_ROWS_WX=16)
ico_add_shader(fx_aura_rows24_ps aura_rows.hlsl fx_aura_rows_fixed_ps fragment
               DEFINES ICO_AURA_ROWS_WX=24)
# vu_np_ps's premultiplied lean entries (ICO_VU_LEAN with ICO_VU_LEAN_PM: the additive and
# subtractive blends, the factor As (pm) or FIX (pmfix), and with ICO_VU_LEAN_LOD the GS levels
# (lod); the lamps' light, the effects' meshes; port/render/rd_vu_pm.c, behind its start-up
# self-test against vu_np_ps), one module a state combination by the alpha test's form (nd, s, a,
# b as the lean entries'), each with its _nodual build (an add or subtract is one pass without
# dual-source blending: vu_dual_out_f's premultiplied c0 alone, the device without the feature)
foreach(_pm pm:1 pmfix:2)
    string(REGEX REPLACE ":.*" "" _pn "${_pm}")
    string(REGEX REPLACE ".*:" "" _pv "${_pm}")
    foreach(_lod 0 1)
        set(_ln "")
        if(_lod)
            set(_ln "_lod")
        endif()
        foreach(_v nd:0 s:1 a:2 b:3)
            string(REGEX REPLACE ":.*" "" _n "${_v}")
            string(REGEX REPLACE ".*:" "" _f "${_v}")
            set(_x "")
            if(_n STREQUAL "nd")
                set(_x ICO_VU_NODISCARD=1)
            endif()
            ico_add_shader(vu_np_${_pn}${_ln}_${_n}_ps vu_prelit.hlsl vu_ps fragment
                           DEFINES ICO_VU_NO_PLANES=1 ICO_VU_LEAN=1 ICO_VU_LEAN_FORM=${_f}
                           ICO_VU_LEAN_FBA=0 ICO_VU_LEAN_PM=${_pv} ICO_VU_LEAN_LOD=${_lod} ${_x})
            ico_add_shader(vu_np_${_pn}${_ln}_${_n}_ps vu_prelit.hlsl vu_ps fragment
                           DEFINES ICO_VU_NO_PLANES=1 ICO_VU_LEAN=1 ICO_VU_LEAN_FORM=${_f}
                           ICO_VU_LEAN_FBA=0 ICO_VU_LEAN_PM=${_pv} ICO_VU_LEAN_LOD=${_lod} ${_x}
                           ICO_NO_DUAL=1 SUFFIX _nodual)
        endforeach()
    endforeach()
endforeach()
# vu_np_ps's premultiplied lean entries with FBA (ICO_VU_LEAN_FBA 1 with ICO_VU_LEAN_PM 1, no GS
# levels: Cs As + Cd and Cd - Cs As with the alpha's MSB set, the boat scene's sea in list 2;
# port/render/rd_vu_pm.c, behind the same start-up self-test against vu_np_ps), one module a form
# (vu_np_pm_fba_<form>_ps), each with its _nodual build as above
foreach(_v nd:0 s:1 a:2 b:3)
    string(REGEX REPLACE ":.*" "" _n "${_v}")
    string(REGEX REPLACE ".*:" "" _f "${_v}")
    set(_x "")
    if(_n STREQUAL "nd")
        set(_x ICO_VU_NODISCARD=1)
    endif()
    ico_add_shader(vu_np_pm_fba_${_n}_ps vu_prelit.hlsl vu_ps fragment
                   DEFINES ICO_VU_NO_PLANES=1 ICO_VU_LEAN=1 ICO_VU_LEAN_FORM=${_f} ICO_VU_LEAN_FBA=1
                   ICO_VU_LEAN_PM=1 ICO_VU_LEAN_LOD=0 ${_x})
    ico_add_shader(vu_np_pm_fba_${_n}_ps vu_prelit.hlsl vu_ps fragment
                   DEFINES ICO_VU_NO_PLANES=1 ICO_VU_LEAN=1 ICO_VU_LEAN_FORM=${_f} ICO_VU_LEAN_FBA=1
                   ICO_VU_LEAN_PM=1 ICO_VU_LEAN_LOD=0 ${_x} ICO_NO_DUAL=1 SUFFIX _nodual)
endforeach()
# vu_ps's premultiplied lean entries on the GS levels (the same build with the attribute planes: a
# reference pass on a texture with GS levels keeps them at every scale, port/render/rd_pixel_plan.c),
# one module a state combination by the alpha test's form (s, a, b: never a native draw's, so no
# nd); port/render/rd_vu_pm.c, behind its start-up self-test against vu_ps; each with its _nodual
# build, as above
foreach(_pm pm:1 pmfix:2)
    string(REGEX REPLACE ":.*" "" _pn "${_pm}")
    string(REGEX REPLACE ".*:" "" _pv "${_pm}")
    foreach(_v s:1 a:2 b:3)
        string(REGEX REPLACE ":.*" "" _n "${_v}")
        string(REGEX REPLACE ".*:" "" _f "${_v}")
        ico_add_shader(vu_${_pn}_lod_${_n}_ps vu_prelit.hlsl vu_ps fragment
                       DEFINES ICO_VU_LEAN=1 ICO_VU_LEAN_FORM=${_f} ICO_VU_LEAN_FBA=0
                       ICO_VU_LEAN_PM=${_pv} ICO_VU_LEAN_LOD=1)
        ico_add_shader(vu_${_pn}_lod_${_n}_ps vu_prelit.hlsl vu_ps fragment
                       DEFINES ICO_VU_LEAN=1 ICO_VU_LEAN_FORM=${_f} ICO_VU_LEAN_FBA=0
                       ICO_VU_LEAN_PM=${_pv} ICO_VU_LEAN_LOD=1 ICO_NO_DUAL=1 SUFFIX _nodual)
    endforeach()
endforeach()
# the pause menu's textured screen draws by straight-line entries of their own (menu_lean.hlsl:
# sprite_ps's image texture and font_sheet_ps's scaled strips at scale 2, 3 and 4, MODULATE with TCC,
# one basic block each; the same bytes; port/render/rd_menu_lean.c, behind its start-up self-test),
# on every backend, and their _nodual twins (the two-pass blend's pass bits from the DrawCB)
ico_add_shader(menu_tex_ps menu_lean.hlsl menu_tex_ps fragment DEFINES ML_KIND=1)
ico_add_shader(menu_tex_ps menu_lean.hlsl menu_tex_ps fragment DEFINES ML_KIND=1 ICO_NO_DUAL=1
               SUFFIX _nodual)
foreach(_mls 2 3 4)
    ico_add_shader(menu_sheet${_mls}_ps menu_lean.hlsl menu_sheet_ps fragment
                   DEFINES ML_KIND=2 ML_SCALE=${_mls})
    ico_add_shader(menu_sheet${_mls}_ps menu_lean.hlsl menu_sheet_ps fragment
                   DEFINES ML_KIND=2 ML_SCALE=${_mls} ICO_NO_DUAL=1 SUFFIX _nodual)
endforeach()
# the shadow count by a fixed window of stencil gathers (shadow_count_straight.hlsl over
# blit.hlsl's bindings, behind blit_vs: N x N terms from (N + 1) / 2 squared gathers at constant
# offsets, no loop, no branch; the same bytes as shadow_count_ps; port/render/rd_count_straight.c,
# behind its start-up self-test), on every backend whose stencil view takes a gather
foreach(_scs 3 4 5 6)
    ico_add_shader(shadow_count_straight${_scs}_ps shadow_count_straight.hlsl
                   shadow_count_straight_ps fragment DEFINES SCS_N=${_scs})
endforeach()
# the glow's paste and the motion blur by lean entries (post_lean.hlsl over fx_sprite.hlsl's
# functions, behind fx_rect_vs: the straight-line entries' statements for RGBAQ 128 128 128 128,
# where MODULATE, the paste's premultiplied add, PABE and COLCLAMP are the identity, the GS
# bilinear and the blend's lerp in exact floats; one block, no branch; the same bytes as
# fx_paste_straight_ps and fx_straight_mblur_ps; port/render/rd_post_lean.c, over their inside,
# behind its start-up self-test), on every backend
ico_add_shader(fx_paste_lean_ps post_lean.hlsl fx_paste_lean_ps fragment
               DEFINES ICO_FX_FRAME=1 ICO_FX_PASTE=1 POST_LEAN=1)
ico_add_shader(fx_mblur_lean_ps post_lean.hlsl fx_mblur_lean_ps fragment
               DEFINES ICO_FX_MBLUR=1 POST_LEAN=2)
# the rc bench's list 0 price entries (port/render/rd_l0_price.c, made at their first use; priced
# rows only): the lean entries' pixel with one part changed by the row's DrawCB word (vu_common.hlsli
# vu_pixel_price), FBA and the alpha test's words read at run time; the discard-free form with early
# fragment tests, the discarding form, and the discarding form with early fragment tests (the passes
# that write no depth and no stencil); dual-source only
ico_add_shader(vu_np_price_nd_ps vu_prelit.hlsl vu_ps fragment
               DEFINES ICO_VU_NO_PLANES=1 ICO_VU_LEAN=1 ICO_VU_LEAN_FORM=0 ICO_VU_LEAN_FBA=2
               ICO_VU_NODISCARD=1 ICO_L0_PRICE=1)
ico_add_shader(vu_np_price_ps vu_prelit.hlsl vu_ps fragment
               DEFINES ICO_VU_NO_PLANES=1 ICO_VU_LEAN=1 ICO_VU_LEAN_FORM=4 ICO_VU_LEAN_FBA=2
               ICO_L0_PRICE=1)
ico_add_shader(vu_np_price_early_ps vu_prelit.hlsl vu_ps fragment
               DEFINES ICO_VU_NO_PLANES=1 ICO_VU_LEAN=1 ICO_VU_LEAN_FORM=4 ICO_VU_LEAN_FBA=2
               ICO_VU_EARLY=1 ICO_L0_PRICE=1)
# the motion blur's inside with its sample points from a table (mblur_axis.hlsl over
# fx_sprite.hlsl's functions, behind fx_rect_vs; t3 the table the CPU proves, AXIS): fx_mblur_lean_ps
# without the position's divide, integer multiplies and rounds; one block, no branch; the same
# bytes as fx_mblur_ps over the straight-line entry's inside (port/render/rd_mblur_axis.c, behind
# its start-up self-test), on every backend
ico_add_shader(fx_mblur_axis_ps mblur_axis.hlsl fx_mblur_axis_ps fragment DEFINES ICO_FX_MBLUR=1)
# the premultiplied lean entries' s, a and b forms again with early fragment tests (ICO_VU_EARLY:
# vu_prelit.hlsl VU_PS_ATTR, [earlydepthstencil]; nothing else in the module changes): vu_np_ps's
# twelve as vu_early_pm[fix][_lod]_<form>_ps, vu_ps's six as vu_early_planes_pm[fix]_lod_<form>_ps,
# for the passes that write no depth and no stencil (port/render/rd_vu_early.c, behind its start-up
# self-test against the entries); dual-source blending only, as the entries
foreach(_pm pm:1 pmfix:2)
    string(REGEX REPLACE ":.*" "" _pn "${_pm}")
    string(REGEX REPLACE ".*:" "" _pv "${_pm}")
    foreach(_lod 0 1)
        set(_ln "")
        if(_lod)
            set(_ln "_lod")
        endif()
        foreach(_v s:1 a:2 b:3)
            string(REGEX REPLACE ":.*" "" _n "${_v}")
            string(REGEX REPLACE ".*:" "" _f "${_v}")
            ico_add_shader(vu_early_${_pn}${_ln}_${_n}_ps vu_prelit.hlsl vu_ps fragment
                           DEFINES ICO_VU_NO_PLANES=1 ICO_VU_LEAN=1 ICO_VU_LEAN_FORM=${_f}
                           ICO_VU_LEAN_FBA=0 ICO_VU_LEAN_PM=${_pv} ICO_VU_LEAN_LOD=${_lod}
                           ICO_VU_EARLY=1)
        endforeach()
    endforeach()
    foreach(_v s:1 a:2 b:3)
        string(REGEX REPLACE ":.*" "" _n "${_v}")
        string(REGEX REPLACE ".*:" "" _f "${_v}")
        ico_add_shader(vu_early_planes_${_pn}_lod_${_n}_ps vu_prelit.hlsl vu_ps fragment
                       DEFINES ICO_VU_LEAN=1 ICO_VU_LEAN_FORM=${_f} ICO_VU_LEAN_FBA=0
                       ICO_VU_LEAN_PM=${_pv} ICO_VU_LEAN_LOD=1 ICO_VU_EARLY=1)
    endforeach()
endforeach()
# list 0-2's lean entries' s, a and b forms (vu_np_lean_<form>[_fba]_ps) again with early fragment
# tests, as vu_early_lean_<form>[_fba]_ps: the title's list 2 splits' second passes (no Z write) and
# every other pass of those entries that writes no depth and no stencil (port/render/rd_vu_early.c);
# the entry's own defines with ICO_VU_EARLY, dual-source blending only
foreach(_v s:1 a:2 b:3)
    string(REGEX REPLACE ":.*" "" _n "${_v}")
    string(REGEX REPLACE ".*:" "" _f "${_v}")
    foreach(_fba 0 1)
        set(_e vu_early_lean_${_n}_ps)
        if(_fba)
            set(_e vu_early_lean_${_n}_fba_ps)
        endif()
        ico_add_shader(${_e} vu_prelit.hlsl vu_ps fragment DEFINES ICO_VU_NO_PLANES=1 ICO_VU_LEAN=1
                       ICO_VU_LEAN_FORM=${_f} ICO_VU_LEAN_FBA=${_fba} ICO_VU_EARLY=1)
    endforeach()
endforeach()
# the shadow tiles on DATE's snapshot path (port/render/rd_snap_tile.c, behind its start-up
# self-test): the live mask texels' quads into the stencil's bit 7 (snap_tile.hlsl, behind
# date_clear_ps), and the composite's straight-line entry sprite_straight_date_gt_ps with early
# fragment tests (sprite_straight.hlsl SS_EARLY), its _nodual twin with it
ico_add_shader(snap_tile_quad_vs snap_tile.hlsl snap_tile_quad_vs vertex NO_GLSL_ES "Vulkan only")
# (the composite's two are made only on Vulkan as well, rd_snap_tile.c snSelftestRun: no ES text)
ico_add_shader(snap_tile_comp_ps sprite_straight.hlsl sprite_straight_ps fragment
               DEFINES SS_IN=2 SS_OUT=0 SS_EARLY=1 NO_GLSL_ES "Vulkan only")
ico_add_shader(snap_tile_comp_ps sprite_straight.hlsl sprite_straight_ps fragment
               DEFINES SS_IN=2 SS_OUT=0 SS_EARLY=1 ICO_NO_DUAL=1 SUFFIX _nodual
               NO_GLSL_ES "Vulkan only")
# the aura's AURA_WORK into WORK0 above 1x by a fixed window of loads (aura_alpha.hlsl over
# fx_sprite.hlsl's functions, behind fx_rect_vs: 9 x 14 loads at immediate offsets, the alpha
# alone, no loop; the same bytes as fx_frame_ps's premultiplied add there;
# port/render/rd_aura_alpha.c, behind its start-up self-test), on every backend
ico_add_shader(fx_aura_alpha_ps aura_alpha.hlsl fx_aura_alpha_ps fragment)
# the aura's moved paste (FEED128 over SCENE in its open pass by the As blend) by its own entry
# (aura_lerp.hlsl over fx_sprite.hlsl's functions, behind fx_rect_vs: the GS bilinear's four loads,
# MODULATE with TCC and the As factor, no loop; the same bytes as fx_frame_ps's FXF_AS_FACTOR
# form; port/render/rd_aura_lerp.c, behind its start-up self-test), on every backend; and the rc
# bench's fx_frame_ps with no texture read (ICO_FX_NOLOAD: the addresses computed, the texel 0;
# port/render/rd_aura_cost.h RD_AC_NOLOAD, made at its row's first draw)
ico_add_shader(fx_aura_lerp_ps aura_lerp.hlsl fx_aura_lerp_ps fragment)
ico_add_shader(fx_frame_noload_ps fx_sprite.hlsl fx_sprite_ps fragment DEFINES ICO_FX_FRAME=1
               ICO_FX_NOLOAD=1)

# the table of every entry above, the fences included (ico_shaders_library reads
# the manifest where it is called: it must come after every ico_add_shader)
ico_shaders_library(ico_shaders)

if(TARGET ico_shaders)
    add_subdirectory(test)
endif()

