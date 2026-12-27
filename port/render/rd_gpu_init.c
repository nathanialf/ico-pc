/* rd_gpu_init.c: the renderer's device start and end.
 *
 * rd__gpu_init (rhi_init, the bind group layouts, the shader modules of
 * the two tables) and rd__gpu_shutdown, with the tables' names
 * (rd__vs_name, rd__fs_name) and rd__make_shader: moved out of rd_replay.c
 * as they were (rd_replay.c is at the repo's file size gate,
 * tools/check_no_rom.sh).  The layouts' slots, which rd_replay.c's
 * bindGroup reads, are rd_gpu_init.h's.
 */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rd_internal.h"
#include "rd_hold.h"
#include "rd_start_checks.h"
#include "rd_upload_late.h"
#include "rd_jitter.h"
#include "rd_layer.h"
#include "rd_passring.h"
#include "rd_ring.h"
#include "rd_reduce_hw.h"
#include "rd_mblur_spec.h"
#include "rd_mblur_forms.h"
#include "rd_mblur_gather.h"
#include "rd_mblur_axis.h" /* the motion blur's source for its table */
#include "rd_fx_plain.h"
#include "rd_fx_blend.h"
#include "rd_fx_box.h"
#include "rd_fx_straight.h"
#include "rd_fog_straight.h" /* the fog's one case by its own entry (doFog) */
#include "rd_reduce_spec.h"
#include "rd_alpha_drop.h"
#include "rd_comp_spec.h"   /* rd__comp_spec_joined */
#include "rd_perf_hooks.h"  /* rd__perf_shadow_tris */
#include "rd_native.h"      /* rd_native_draw_on: vu_native_prelit_vs */
#include "rd_plain_draw.h"  /* rd_plain_draw_on: plain_corner_vs */
#include "rd_shader_plan.h" /* rd__shader_in_column: the backend's column */
#include "rd_drawjoin.h"
#include "rd_replay.h"
#include "rd_try_rows.h" /* the experiment rows' fog (rd_try_fog_half.c) */
#include "rd_fog_early.h"
#include "rd_fog_ro.h"
#include "rd_aura_move.h" /* the aura's small passes at the shadow break */
#include "rd_aa0_pairs.h" /* the softening's AA0 by bilinear pairs */
#include "rd_aa0_quads.h" /* and by bilinear quads */
#include "rd_aa0_rows.h"  /* and rows then column */
#include "rd_turn_all.h"  /* the overlay turned into the image */
#include "rd_shadow_box.h"
#include "rd_onepass_comp.h"
#include "rd_onepass_screen.h" /* the screen draws' and the fog's pairs */
#include "rd_fog_one.h"        /* the crack fill in the fog's pass (doFog) */
#include "rd_shadowres.h"
#include "rd_shadow_tile.h"
#include "rd_snap_tile.h"     /* the shadow tiles on the snapshot path */
#include "rd_shadow_rects.h"  /* the shadow composites over their rectangles */
#include "rd_soft_fold.h"     /* the softening in the reduction: the hooks */
#include "rd_post_cost.h"     /* the rc bench's blur and softening splits */
#include "rd_cost_split.h"    /* the rc bench's list 3, 0 and glow splits */
#include "rd_volume_bounds.h" /* the volumes' closed groups */
#include "rd_floor.h"         /* the rc bench's floor rows */
#include "rd_bench_skip.h"    /* the rc bench's pinned rows */
#include "rd_stencil_selftest.h"
#include "rd_submit.h"
#include "rd_upscale.h"
#include "rd_mesh.h"
#include "rd_tex.h"
#include "shader_consts.h"
#include "shaders_gen.h"
#include "rd_vu_skin_check.h"
#include "texpack.h"

#include "rd_adreno_rows.h" /* the rc bench's adreno rows */
#include "rd_tail_depth.h"  /* the last step without SCENE's dead depth */
#include "rd_later.h"       /* compiled after the start (OpenGL) */
#include "rd_sheet_half.h"
#include "rd_f2b.h" /* list 0 front to back */
#include "rd_cost_rows.h"
#include "rd_gpu_init.h"

static const char *const s_vsNames[RD_VS_COUNT] = {
    "sprite_ui_vs" /* indexed by RD_VS_* */, "sprite_world_vs", "blit_vs", "blend_int_vs",
    "vu_prelit_vs", "vu_lit_vs", "vu_lit_spec_vs", "vu_reflect_vs", "vu_skin_vs", "vu_skin_spec_vs",
    "vu_skin_debug_vs", "vu_grid_vs", "vu_grid_lit_vs", "vu_grid_spec_vs", "vu_particle_vs",
    "fx_rect_vs", "sprite_aa1_ui_vs", "sprite_aa1_world_vs", "sprite_stq_ui_vs",
    "sprite_stq_world_vs", "crt_vs", "sprite_plane_ui_vs", "sprite_plane_world_vs",
    "sprite_stq_plane_ui_vs", "sprite_stq_plane_world_vs", "vu_prelit_pre_vs", "vu_lit_pre_vs",
    "vu_lit_spec_pre_vs", "vu_reflect_pre_vs", "vu_skin_pre_vs", "vu_skin_spec_pre_vs",
    "vu_skin_debug_pre_vs", "vu_grid_pre_vs", "vu_grid_lit_pre_vs", "vu_grid_spec_pre_vs",
    /* RD_VS_OPTIONAL_FIRST on */
    "vu_main_vs", "vu_particle_main_vs", "vu_tri_rule_pre_vs", "vu_tri_tick_pre_vs",
    "vu_tri_planes_pre_vs", "vu_particle_pre_vs", "vu_tri_rule_zero_pre_vs", "plain_corner_vs",
    "vu_native_prelit_vs", "vu_native_prelit_marks_vs", "vu_native_lit_vs",
    "vu_native_lit_marks_vs", "vu_native_skin_vs", "vu_native_grid_vs", "snap_tile_quad_vs"};

const char *rd__vs_name(uint8_t vs)
{
    return vs < RD_VS_COUNT ? s_vsNames[vs] : "?";
}

static const char *const s_fsNames[RD_FS_COUNT] = {
    "sprite_ps" /* indexed by RD_FS_* */, "blit_ps", "blend_int_ps", "date_snap_ps",
    "camera_probe_ps", "vu_ps", "fog_lut_ps", "fx_sprite_ps", "wrap_acc_ps", "wrap_resolve_ps",
    "font_ps", "font_sheet_ps", "font_sheet_baked_ps", "sprite_aa1_ps", "box_reduce_ps",
    "sprite_stq_ps", "crt_bloom_ps", "crt_blur_ps", "crt_ps", "sprite_texa_ps", "vu_texa_ps",
    "blit_depth_ps", "fog_lut_buffer_ps", "aa_reduce_ps", "fog_lut_ms_ps", "depth_resolve_ps",
    "depth_upsample_ps", "msaa_resolve_ps", "vu_pre_ps", "blit_tone_ps", "blit_depth_tone_ps",
    /* RD_FS_OPTIONAL_FIRST on */
    "sprite_ps_planes", "sprite_texa_ps_planes", "sprite_stq_ps_planes", "fog_lut_local_ps",
    "fx_sprite_u_ps", "fx_blur2_ps", "date_clear_ps", "date_stencil_ps", "vu_np_ps",
    "vu_texa_np_ps", "fx_frame_ps", "fx_local_ps", "fx_acc_ps", "fx_acc_resolve_ps",
    "crack_fill_ps", "crack_count_ps", "shadow_count_ps", "crack_fill1_ps", "fx_aura_rows_ps",
    "fx_aura_sum_ps", "shadow_count_load_ps", "fsr1_easu_ps", "fsr1_rcas_ps", "vu_pre_cs",
    "blit_scene_ps", "shadow_tile_mask_ps", "shadow_tile_mark_ps", "fx_blur4_ps", "depth_down_ps",
    "depth_down_ms_ps", "fx_glowblur_ps", "flick_tiles_ps", "vu_source_ps", "vu_source_lean_ps"};

const char *rd__fs_name(uint8_t fs)
{
    return fs < RD_FS_COUNT ? s_fsNames[fs] : "?";
}

/* ------------------------------------------------------------------ init */

/* g_icoShaderSources (shaders_gen.h) as RhiShaderSource rows, for the
 * Direct3D 11 backend's run-time compile; empty without
 * ICO_SHADERS_HLSL_SOURCE; 33 or more files cut the includes sorted last */
#define RD_SHADER_SOURCES_MAX RHI_SHADER_SOURCES_MAX

static const RhiShaderSource *shaderSources(unsigned *count)
{
    static RhiShaderSource s_rows[RD_SHADER_SOURCES_MAX];
    static unsigned s_count;
    static bool s_made;

    if (!s_made) {
        s_made = true;
        for (unsigned i = 0; i < g_icoShaderSourceCount && i < RD_SHADER_SOURCES_MAX; i++) {
            s_rows[i].name = g_icoShaderSources[i].name;
            s_rows[i].text = g_icoShaderSources[i].text;
            s_rows[i].len = g_icoShaderSources[i].len;
            s_count = i + 1;
        }
        if (g_icoShaderSourceCount > RD_SHADER_SOURCES_MAX) {
            rd__log("shader sources: %u embedded, %u kept", g_icoShaderSourceCount,
                    RD_SHADER_SOURCES_MAX);
        }
    }
    *count = s_count;
    return s_rows;
}

RhiShader rd__make_shader(const char *name)
{
    const IcoShaderBlob *b = ico_find_shader(name);
    if (!b) {
        rd__log("shader %s missing from the table", name);
        return (RhiShader){0};
    }
    RhiShaderDesc d;
    memset(&d, 0, sizeof(d));
    d.later = rd__later_now();
    d.stage = (RhiShaderStage)b->stage; /* ICO_SHADER_STAGE_* equal RhiShaderStage */
    const bool es = rhi_backend() == RHI_BACKEND_OPENGL_ES;
    switch (rhi_backend()) {
    case RHI_BACKEND_D3D12:
        d.bytecode = b->dxil;
        d.bytecodeSize = b->dxil_len;
        break;
    case RHI_BACKEND_OPENGL:
    case RHI_BACKEND_OPENGL_ES:
        /* the GLSL translated from the SPIR-V (OpenGL ES: its own column,
         * ESSL 3.20); an entry without one (the input-attachment builds,
         * Vulkan only; on OpenGL ES also the interlock and vertex-store
         * builds) is missing on this backend and its feature stays off, as
         * a name not in the table (rd_shader_plan.h rd__shader_in_column) */
        if (!rd__shader_in_column(b, rhi_backend())) {
            rd__log("shader %s has no %s build", name, es ? "OpenGL ES" : "GLSL");
            return (RhiShader){0};
        }
        d.bytecode = es ? b->glsl_es : b->glsl;
        d.bytecodeSize = es ? b->glsl_es_len : b->glsl_len;
        d.textSize = es ? b->glsl_es_text_len : b->glsl_text_len;
        break;
    case RHI_BACKEND_D3D11:
        /* compiled by the backend from the embedded HLSL (the sources table
         * copied once into the RHI's own type) */
        d.hlslFile = b->hlslFile;
        d.defines = b->defines;
        d.sources = shaderSources(&d.sourceCount);
        break;
    default:
        d.bytecode = b->spirv;
        d.bytecodeSize = b->spirv_len;
        break;
    }
    d.entryPoint = b->entry;
    d.debugName = b->name;
    rd__checks_note_module(name); /* the start-up checks' turns (rd_start_checks.h) */
    return rhi_create_shader(&d);
}

/* an optional module (RD_VS/FS_OPTIONAL_FIRST on) is made when the table
 * has it in this backend's form: no GLSL for the local read's builds
 * (fog_lut_local_ps, date_stencil_ps, fx_local_ps), ES texts made where
 * the device has the read (rd__shader_in_column) */
static bool optionalBuilt(const char *name)
{
    return rd__shader_in_column(ico_find_shader(name), rhi_backend());
}

/* rhi_init succeeded: rd__gpu_shutdown has a device to tear down (without a
 * Vulkan loader rhi_init fails and there is nothing to wait on or destroy). */
static bool s_rhiUp;

/* the slots of every layout made here (rd_gpu_init.h), so rd_replay.c's
 * bindGroup can count a group that leaves one without a binding
 * (RdPerfRecord.unboundSlots) */
RdLayoutSlots rd__layout_slots[RD_LAYOUT_SLOTS_MAX];
uint32_t rd__layout_slot_count;

static RhiBindGroupLayout makeLayout(const RhiBindSlot *slots, uint32_t count, const char *name)
{
    const RhiBindGroupLayout l =
        rhi_create_bind_group_layout(&(RhiBindGroupLayoutDesc){slots, count, name});
    if (l.id && rd__layout_slot_count < sizeof(rd__layout_slots) / sizeof(rd__layout_slots[0])) {
        rd__layout_slots[rd__layout_slot_count++] = (RdLayoutSlots){l.id, count, slots};
    }
    return l;
}

bool rd__gpu_init(void *sdlWindow)
{
    RhiDeviceDesc dd;
    memset(&dd, 0, sizeof(dd));
    dd.sdlWindow = sdlWindow;
    dd.vsync = g_rd.settings.vsync != 0;
    dd.appName = "ico";
    if (!rhi_init(&dd)) {
        return false;
    }
    rd__perf_reset(); /* the new device's counters start at 0 */
    s_rhiUp = true;
    const RhiLimits *lim = rhi_limits();
    if (!lim->stencilWrap) {
        rd__log("device lacks stencil wrap");
        return false;
    }

    /* CS: the VU record's compute builds read FrameCB (rd_vu_record.h) */
    enum {
        VS = 1u << RHI_STAGE_VERTEX,
        FS = 1u << RHI_STAGE_FRAGMENT,
        CS = 1u << RHI_STAGE_COMPUTE
    };

    rd__layout_slot_count = 0;
    /* FrameCB, DrawCB, VuCB and VuBoneCB take dynamic offsets into the
     * ring, so each of these layouts has one group a replay (uniformGroup,
     * rd_replay_vu.c vuGroup) */
    if (lim->maxDynamicUniforms < 4) {
        rd__log("device has %u dynamic uniform buffers, 4 needed", lim->maxDynamicUniforms);
        return false;
    }
    static const RhiBindSlot s0[1] = {{0, RHI_BIND_UNIFORM_BUFFER_DYNAMIC, VS | FS | CS}};
    static const RhiBindSlot s1[1] = {{1, RHI_BIND_UNIFORM_BUFFER_DYNAMIC, VS | FS}};
    /* t2: sprite_ps's DATE snapshot */
    static const RhiBindSlot s2[3] = {{1, RHI_BIND_SAMPLED_TEXTURE, FS},
                                      {1, RHI_BIND_SAMPLER, FS},
                                      {2, RHI_BIND_SAMPLED_TEXTURE, FS}};
    static const RhiBindSlot s3[2] = {{1, RHI_BIND_SAMPLED_TEXTURE, FS},
                                      {2, RHI_BIND_SAMPLED_TEXTURE, FS}};
    g_rd.layoutFrame = makeLayout(s0, 1, "rd frame");
    g_rd.layoutDraw = makeLayout(s1, 1, "rd draw");
    g_rd.layoutTex = makeLayout(s2, 3, "rd tex");
    g_rd.layoutInt = makeLayout(s3, 2, "rd int");
    /* t1, s1 and two more textures (rhi.h: group 2 holds t1..t4, s1..s4 on
     * every backend): the softening in the reduction (rd_soft_fold.c); a
     * backend that refuses it leaves that alone off, not the renderer */
    static const RhiBindSlot s5[4] = {{1, RHI_BIND_SAMPLED_TEXTURE, FS},
                                      {1, RHI_BIND_SAMPLER, FS},
                                      {2, RHI_BIND_SAMPLED_TEXTURE, FS},
                                      {3, RHI_BIND_SAMPLED_TEXTURE, FS}};
    g_rd.layoutTex3 = makeLayout(s5, 4, "rd tex3");
    /* the VU programs' group 1 (vu_common.hlsli): the stream, DrawCB,
     * VuCB, VuBoneCB, the vertex pre-pass's record (vu_rec_buf) and the
     * upload ring as a storage buffer (vu_ring: the pre-pass's batches read
     * their entries' VuCB and VuBoneCB there, rd_replay_vu.c vuPrepassRun) */
    static const RhiBindSlot s4[6] = {{0, RHI_BIND_STORAGE_BUFFER, VS},
                                      {1, RHI_BIND_UNIFORM_BUFFER_DYNAMIC, VS | FS},
                                      /* VuCB and the record also to the pixel side: the
                                       * per-triangle planes are read there */
                                      {2, RHI_BIND_UNIFORM_BUFFER_DYNAMIC, VS | FS},
                                      {3, RHI_BIND_UNIFORM_BUFFER_DYNAMIC, VS},
                                      {4, RHI_BIND_STORAGE_BUFFER, VS | FS},
                                      {5, RHI_BIND_STORAGE_BUFFER, VS}};
    g_rd.layoutVu = makeLayout(s4, 6, "rd vu");
    bool ok = g_rd.layoutFrame.id && g_rd.layoutDraw.id && g_rd.layoutTex.id && g_rd.layoutInt.id &&
              g_rd.layoutVu.id;
    /* the exact blend's group 3 (rd_dst_read.c): the target as a storage
     * texture (interlock, ROV) or as the pass's input attachment; made only
     * for the mode [dev] blend / ICO_RD_BLEND opted into, where the device
     * has that destination read (the default fixed-function blend makes
     * neither; a missing piece leaves the mode out, rd__dst_init, never the
     * renderer) */
    const int dstAsked = rd__dst_asked_env();
    const bool dstStorage =
        dstAsked == RD_BLEND_EXACT_STORAGE && (lim->fragmentInterlock || lim->rov);
    const bool dstAttach = dstAsked == RD_BLEND_EXACT_ATTACHMENT && lim->rasterOrderAttachment;
    if (dstStorage) {
        static const RhiBindSlot sd[1] = {{0, RHI_BIND_STORAGE_TEXTURE, FS}};
        g_rd.layoutDstStorage = makeLayout(sd, 1, "rd dst storage");
    }
    if (dstAttach) {
        static const RhiBindSlot sa[1] = {{0, RHI_BIND_INPUT_ATTACHMENT, FS}};
        g_rd.layoutDstAttach = makeLayout(sa, 1, "rd dst attachment");
    }
    /* group 2 of the passes' own reads by local read (rd__fs_local_read:
     * the fog's depth, DATE's colour), wherever the device has local read */
    if (lim->localRead) {
        static const RhiBindSlot sl[2] = {{1, RHI_BIND_INPUT_ATTACHMENT, FS},
                                          {2, RHI_BIND_SAMPLED_TEXTURE, FS}};
        g_rd.layoutLocal = makeLayout(sl, 2, "rd local read");
    }
    {
        /* the embedded modules' size, once a run (a phone's driver
           compiles the start-up set in time about proportional to it;
           tools/check_spirv.py holds each to a budget) */
        static bool logged;
        uint32_t largest = 0;
        const char *name = "";
        for (unsigned i = 0; i < g_icoShaderCount && !logged; i++) {
            if (g_icoShaders[i].spirv_len / 4u > largest) {
                largest = (uint32_t)(g_icoShaders[i].spirv_len / 4u);
                name = g_icoShaders[i].name;
            }
        }
        if (!logged) {
            rd__log("shaders: %u modules, largest %s %u words", g_icoShaderCount, name, largest);
            logged = true;
        }
    }
    rd__later_start(lim);
    rhi_plan_shaders(rd__shader_plan(lim, dstStorage, dstAttach)); /* the screens' count */
    for (int i = 0; i < RD_VS_COUNT; i++) {
        /* a module from RD_VS_OPTIONAL_FIRST on that is missing from the
         * table leaves its id empty (its draws take their fallback) */
        if ((i >= RD_VS_OPTIONAL_FIRST && !optionalBuilt(s_vsNames[i])) ||
            rd__vs_is_vu_zero((uint8_t)i) || (i == RD_VS_VU_PLAIN && !rd_plain_draw_on()) ||
            (rd__vs_is_native((uint8_t)i) && !rd_native_draw_on()) ||
            i == RD_VS_SNAP_TILE_QUAD /* rd_snap_tile.c: made by its self-test */) {
            continue; /* the zero-area cull's: made only when it is tried (rd_vu_zero.h) */
        }
        rd__later_begin(s_vsNames[i], false);
        g_rd.vs[i] = rd__make_shader(s_vsNames[i]);
        rd__later_end();
        ok = ok && g_rd.vs[i].id;
    }
    ok = rd__vu_policy_init(lim) && ok; /* the plain variants, rd_pipeline.c */
    for (int i = 0; i < RD_FS_COUNT; i++) {
        /* the per-sample fog reads SV_SampleIndex: only a device with
         * sample-rate shading takes it (else it is never asked for) */
        if (i == RD_FS_FOG_MS && !lim->sampleRateShading) {
            continue;
        }
        if (i >= RD_FS_OPTIONAL_FIRST && !optionalBuilt(s_fsNames[i])) {
            continue;
        }
#if !(defined(ICO_RC_TOOLS) && ICO_RC_TOOLS && defined(__ANDROID__))
        if (i == RD_FS_FLICK_TILES) {
            continue; /* the rc program's flicker watch's; elsewhere made on its first use */
        }
#endif
        /* Vulkan's alone: the shadow tiles (DATE's stencil bit), two blur pairs a pass */
        if ((i == RD_FS_SHADOW_TILE_MASK || i == RD_FS_SHADOW_TILE_MARK || i == RD_FS_FX_BLUR4) &&
            rhi_backend() != RHI_BACKEND_VULKAN) {
            continue;
        }
        /* without dual-source blending the gs_dual_out entries are not
         * created (their second output needs the feature); their *_nodual
         * twins always are (rd_set_no_dual) */
        /* the exact blend's twins (rd_dst_read.c), for the opted-in
         * destination read alone; their absence only leaves the mode out */
        rd__make_dst_twins((uint8_t)i, s_fsNames[i], dstStorage, dstAttach);
        if (rd__fs_has_no_dual((uint8_t)i)) {
            char name[64];
            snprintf(name, sizeof(name), "%s_nodual", s_fsNames[i]);
            g_rd.fsNoDual[i] = rd__make_shader(name);
            ok = ok && g_rd.fsNoDual[i].id;
            if (!lim->dualSourceBlend) {
                continue;
            }
        }
        g_rd.fs[i] = rd__make_shader(s_fsNames[i]);
        /* the MSAA epoch's resolves (blit.hlsl: Texture2DMS read at each
         * sample): a backend that cannot make one leaves MSAA out of
         * rd_aa_supported_mask, the supersampling values stay */
        const bool msaaResolve = i == RD_FS_DEPTH_RESOLVE || i == RD_FS_MSAA_RESOLVE;
        ok = ok && (g_rd.fs[i].id || msaaResolve);
        if (msaaResolve && !g_rd.fs[i].id) {
            rd__log("msaa: %s was not made on this device (the line above says why): no MSAA "
                    "value is offered, the supersampling ones are",
                    s_fsNames[i]);
        }
    }
    /* set 0: the Original samplers (one level); sets 1 and 2: the Enhanced
     * filter's trilinear and anisotropic ones over the generated mips
     * (rd__upload_dirty_textures); set 1 is also the GS's linear-between-levels
     * mipmapping (gsLodSampler), set 3 its nearest-level one */
    for (int i = 0; i < RD_SAMPLER_COUNT * RD_SAMPLER_SETS; i++) {
        const int set = i / RD_SAMPLER_COUNT, k = i % RD_SAMPLER_COUNT;
        RhiSamplerDesc sd;
        memset(&sd, 0, sizeof(sd));
        sd.mag = (k & 1) ? RHI_FILTER_LINEAR : RHI_FILTER_NEAREST;
        sd.min = (k & 2) ? RHI_FILTER_LINEAR : RHI_FILTER_NEAREST;
        sd.mip = set == 1 || set == 2 ? RHI_FILTER_LINEAR : RHI_FILTER_NEAREST;
        sd.s = (k & 4) ? RHI_WRAP_CLAMP : RHI_WRAP_REPEAT;
        sd.t = (k & 8) ? RHI_WRAP_CLAMP : RHI_WRAP_REPEAT;
        sd.maxAnisotropy = 1.0f;
        if (set) {
            sd.maxLod = 16.0f;
        }
        if (set == 2) {
            const float a = lim->maxAnisotropy;
            sd.maxAnisotropy = a > 16.0f ? 16.0f : (a < 1.0f ? 1.0f : a);
        }
        g_rd.samplers[i] = rhi_create_sampler(&sd);
        ok = ok && g_rd.samplers[i].id;
    }
    g_rd.dummy = rhi_create_texture(&(RhiTextureDesc){
        1, 1, 1, RHI_FMT_RGBA8_UNORM, RHI_TEX_SAMPLED | RHI_TEX_COPY_DST, "rd dummy", 0});
    g_rd.dummyState = RHI_STATE_UNDEFINED;
    rd__vu_prepass_init(lim); /* the vertex pre-pass: on or off, why */
    rd__perf_passes_init();   /* the per-pass timing: every replay or sampled */
    return ok && g_rd.dummy.id;
}

void rd__gpu_shutdown(void)
{
    if (!s_rhiUp) {
        return;
    }
    rhi_wait_idle();
    for (int i = 0; i < RD_SCRATCH_COUNT; i++) {
        if (g_rd.scratch[i].tex.id) {
            rhi_destroy_texture(g_rd.scratch[i].tex);
        }
    }
    for (int i = 0; i < RHI_FRAMES_IN_FLIGHT; i++) {
        if (g_rd.ring[i].id) {
            rhi_destroy_buffer(g_rd.ring[i]);
        }
    }
    rd__ring_shutdown(); /* those a growth kept, the notes (rd_ring.h) */
    rd__pipeline_cache_clear();
    rd__mesh_gpu_shutdown();    /* the mesh arena */
    rd__vu_prepass_shutdown();  /* the vertex pre-pass's record (rd_replay_vu.c) */
    rd__fog_shutdown();         /* the fog LUT */
    rd__shadow_shutdown();      /* the box-reduced shadow count */
    rd__wrap_shutdown();        /* the COLCLAMP 0 wrap's pipelines and accumulator */
    rd__blur_smooth_shutdown(); /* Motion blur: Smooth's (rd_blur_smooth.c) */
    rd__scene_border_free();    /* SCENE's outer columns' copies (rd_blur_border.c) */
    rd__msaa_free();            /* the MSAA scene pair */
    if (g_rd.dummy.id) {
        rhi_destroy_texture(g_rd.dummy);
    }
    for (int i = 0; i < RD_SAMPLER_COUNT * RD_SAMPLER_SETS; i++) {
        if (g_rd.samplers[i].id) {
            rhi_destroy_sampler(g_rd.samplers[i]);
        }
    }
    for (int i = 0; i < RD_VS_COUNT; i++) {
        if (g_rd.vs[i].id) {
            rhi_destroy_shader(g_rd.vs[i]);
        }
        if (g_rd.vsPlain[i].id) {
            rhi_destroy_shader(g_rd.vsPlain[i]);
        }
    }
    for (int i = 0; i < RD_FS_COUNT; i++) {
        if (g_rd.fs[i].id) {
            rhi_destroy_shader(g_rd.fs[i]);
        }
        if (g_rd.fsNoDual[i].id) {
            rhi_destroy_shader(g_rd.fsNoDual[i]);
        }
        if (g_rd.fsDstRov[i].id) {
            rhi_destroy_shader(g_rd.fsDstRov[i]);
        }
        if (g_rd.fsDstAtt[i].id) {
            rhi_destroy_shader(g_rd.fsDstAtt[i]);
        }
    }
    RhiBindGroupLayout ls[9] = {g_rd.layoutFrame,     g_rd.layoutDraw,  g_rd.layoutTex,
                                g_rd.layoutInt,       g_rd.layoutVu,    g_rd.layoutDstStorage,
                                g_rd.layoutDstAttach, g_rd.layoutLocal, g_rd.layoutTex3};
    for (int i = 0; i < 9; i++) {
        if (ls[i].id) {
            rhi_destroy_bind_group_layout(ls[i]);
        }
    }
    g_rd.layoutTex3 = (RhiBindGroupLayout){0};
    for (int i = 0; i < RHI_FRAMES_IN_FLIGHT; i++) {
        g_rd.ring[i] = (RhiBuffer){0};
        g_rd.ringMap[i] = NULL;
        g_rd.ringCap[i] = 0;
    }
    memset(g_rd.scratch, 0, sizeof(g_rd.scratch));
    rhi_shutdown();
    s_rhiUp = false;
}
