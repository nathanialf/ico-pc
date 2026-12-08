/* rd_replay.c: an RdFrame onto the RHI.
 *
 * One command list per replay.  The lists are walked in order 0..12 (11..12
 * for a keep frame) from the frame's start state; state commands update the
 * state block, actions draw:
 *
 *   RDC_CLEAR        a render pass with load-op clear on the target
 *   RDC_SCREEN       GS window-space prims through sprite_*_vs / sprite_ps;
 *                    sprites, fans and strips become triangle lists, points
 *                    become one-pixel sprites, line strips become line lists
 *   RDC_EXACT_BLEND  blend_int on RGBA8_UINT copies of source and
 *                    destination, written to a third RGBA8_UINT texture and
 *                    copied back into the destination (the exact GS blend
 *                    for feedback passes)
 *   RDC_COPY         texture copy (gif_MoveImage)
 *   RDC_MESH, RDC_SKINNED, RDC_GRID, RDC_PARTICLES
 *                    the VU1 program shaders (rd_replay_vu.c rd__replay_vu)
 *   RDC_SHADOW_RESET, RDC_SHADOW_STRIP, RDC_SHADOW_RESOLVE
 *                    the shadow count on the stencil (recorded by
 *                    rd_shadow.c; doShadow* below)
 *   RDC_POST_STUB    of kind RD_POST_FOG: doFog; of kinds RD_POST_REDUCTION
 *                    and RD_POST_MOTION_BLUR .. RD_POST_EYE_BLUR:
 *                    rd_blur_border.c rd__blur_post_sprite, the
 *                    reduction's and staticBlur.c's sprites (recorded by
 *                    rd_blur.c) through fx_sprite_ps (doBlurSpriteDraw)
 *   RDC_OVERLAY_TEXT nothing here: the present collects it (rd_present.c
 *                    rd__overlay_collect)
 *   RDC_WORLD_PRIMS and an RDC_POST_STUB of any other kind
 *                    no replay: rd__not_implemented logs it once and skips
 *                    it (the tests make it fatal)
 *
 * RDC_AA1 (PRIM.AA1) is a state command; doScreen draws the AA1 edge
 * pixels through the sprite_aa1_* shaders (aa1Expand).
 *
 * GS sampling rules.  The GS samples a pixel at its integer coordinate and
 * covers x0 <= x < x1 for a sprite; the GPU samples at x + 0.5 with the
 * top-left rule.  FrameCB.g_origin.zw = 0.5 moves GS coordinates half a
 * pixel right and down, so a GS integer lands on a GPU pixel centre and the
 * two rules select the same pixels; attributes interpolated at the GPU
 * centre are the GS attributes at the integer point.  The game's own -4
 * (quarter-pixel) corner nudges and +8 (half-texel) UV nudges stay in the
 * data.  Texel centres are at i + 0.5 on both, so UVs only need dividing by
 * the texture size.
 *
 * Consecutive RDC_SCREEN commands that bind the same things are one draw
 * (doScreen, joinsRun, flushScreenRun).
 *
 * Render passes stay open across draws to the same colour/depth pair and
 * are closed by a target change, a clear, a copy, or a draw that samples a
 * target whose state must change.  rd tracks every texture's RhiState
 * (backends do not).  A draw that samples its own render target samples a
 * copy taken just before it (the GS reads the live buffer).
 *
 * Before the first list the replay sizes and takes its slot's upload ring,
 * uploads the dirty textures and the static meshes, and clears the targets
 * with a new texture: rd_upload.c (rd__estimate_ring, rd__ensure_ring,
 * rd__upload_dirty_textures, rd__upload_meshes, rd__clear_new_targets).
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

/* the snapshots taken, copies and swaps alike (rd__blur_snapshot_count) */
static uint64_t s_blurSnapCount;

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
    "depth_down_ms_ps", "fx_glowblur_ps", "flick_tiles_ps"};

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
 * has it in this backend's form: OpenGL (and OpenGL ES) has no GLSL for the
 * input-attachment builds (fog_lut_local_ps, date_stencil_ps, fx_local_ps),
 * whose features need local read, which OpenGL has not */
static bool optionalBuilt(const char *name)
{
    return rd__shader_in_column(ico_find_shader(name), rhi_backend());
}

/* rhi_init succeeded: rd__gpu_shutdown has a device to tear down (without a
 * Vulkan loader rhi_init fails and there is nothing to wait on or destroy). */
static bool s_rhiUp;

/* the slots of every layout made here, so bindGroup can count a group that
 * leaves one without a binding (RdPerfRecord.unboundSlots) */
typedef struct LayoutSlots {
    uint32_t id, count;
    const RhiBindSlot *slots;
} LayoutSlots;

static LayoutSlots s_layoutSlots[9];
static uint32_t s_layoutSlotCount;

static RhiBindGroupLayout makeLayout(const RhiBindSlot *slots, uint32_t count, const char *name)
{
    const RhiBindGroupLayout l =
        rhi_create_bind_group_layout(&(RhiBindGroupLayoutDesc){slots, count, name});
    if (l.id && s_layoutSlotCount < sizeof(s_layoutSlots) / sizeof(s_layoutSlots[0])) {
        s_layoutSlots[s_layoutSlotCount++] = (LayoutSlots){l.id, count, slots};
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

    s_layoutSlotCount = 0;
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

/* ------------------------------------------------------------- helpers */

static RhiCommandList s_cl;

static uint32_t s_slot;

static uint64_t s_ringOff;

RhiCommandList rd__replay_cl(void)
{
    return s_cl;
}

/* ------------------------------------------------------ the pass window
 * rd_window.c (rd_internal.h g_rdWin): the replay numbers its passes 1, 2,
 * ... as they begin (passPush) and records the draws and copies of the
 * window's passes only (rd__win_muted, rd__win_take). */

/* a pass begins: its pass ring entry and its number in the window */
static const void *passPush(RdPassKind kind, uint32_t color, uint32_t cw, uint32_t ch,
                            uint32_t depth, uint32_t dw, uint32_t dh, int storage, int post)
{
    const void *m = rd__passring_push(kind, color, cw, ch, depth, dw, dh, storage, post);
    if (g_rdWin.first && !g_rdWin.noCount) {
        g_rdWin.passes++;
        if (g_rdWin.passes == g_rdWin.last) {
            g_rdWin.lastSeq = (uint64_t)(uintptr_t)m;
        } else if (g_rdWin.last && g_rdWin.passes == g_rdWin.last + 1u) {
            g_rdWin.nextSeq = (uint64_t)(uintptr_t)m;
            g_rdWin.stop = true;
        }
    }
    return m;
}

/* every GPU draw through rd_occlusion.c: the pass window's take and the
 * occlusion measurement */
#define drawCmd rd__replay_draw
#define drawIndexedCmd rd__replay_draw_indexed

static void copyCmd(RhiCommandList cl, RhiTexture src, RhiRect srcRegion, RhiTexture dst,
                    int32_t dstX, int32_t dstY)
{
    if (!rd__win_muted()) {
        rhi_cmd_copy_texture(cl, src, srcRegion, dst, dstX, dstY);
    }
}

uint32_t rd__ring_slot(void)
{
    return s_slot;
}

/* the clear doClear has not recorded yet (RdPendingClear),
 * with the replay it belongs to and its textures */
static struct {
    RdPendingClear p;
    struct Replay *r;
    uint32_t colorTex, depthTex; /* RhiTexture ids */
    bool lazy;                   /* an earlier replay's clear left undrawn (rd__clear_skip_due) */
} s_pend;

/* The stencil's shadow window (RdStencilWindow, by depth texture id), with
 * the colour target of the reset not recorded yet and its textures */
static struct {
    RdStencilWindow w;
    uint32_t color, depth;       /* the reset's target ids */
    uint32_t colorTex, depthTex; /* their RhiTexture ids, 0 when no reset is pending */
} s_stencil;

RdStencilWindow *rd__replay_stencil(void)
{
    return &s_stencil.w;
}

/* The MSAA epoch's state (RdSettings.antiAlias MSAA; the section "the MSAA
 * epoch" below says what it does) */
static struct {
    RhiTexture color, depth; /* SCENE_MS: RGBA8 and D32F_S8, samples each */
    RhiState colorState, depthState;
    uint32_t w, h, samples;          /* the pair's size and count (0: none made) */
    uint32_t want;                   /* this replay's count; 1 = no MSAA */
    uint32_t sceneColor, sceneDepth; /* SCENE's single-sampled textures (ids) */
    bool active;                     /* the epoch is open: SCENE's picture is in the pair */
    bool ended;                      /* it closed this replay (no re-entry) */
    bool internal;                   /* the epoch's own transitions of SCENE (no hook) */
    bool colorLive, depthLive;       /* the pair's colour / depth hold the picture */
    /* msaaEnd is recording the close (the open pass, a pending clear or
     * shadow reset, the resolve): a transition of SCENE's textures meanwhile
     * does not close the epoch again (the hook) */
    bool closing;
    /* the epoch cleared SCENE_MS's depth (a pass into it with the depth's
     * load op CLEAR; the last such clear's value): the resolve's
     * covered-majority rule tells an uncovered sample by that depth
     * (msaa_resolve_ps); without one the rule is off */
    bool hasClear;
    float clearDepth;
    bool failLogged;
    struct Replay *r;
} s_ms;

static void msaaEnd(struct Replay *r, int cause); /* cause: RD_MSAA_CLOSE_* */

static bool s_fogResolvedForced; /* rd__msaa_test_fog_resolved */

void rd__msaa_test_fog_resolved(bool on)
{
    s_fogResolvedForced = on;
}

static void flushClear(void);
static void flushStencilClear(void);

void rd__transition(RhiCommandList cl, RhiTexture t, RhiState *cur, RhiState want)
{
    rd__shadow_count_touch(cl, t.id); /* the count's guard (rd_shadow_one.c) */
    /* the MSAA epoch: SCENE's own colour or depth touched outside a pass
     * into SCENE_MS (read, copied, drawn single-sampled) closes it first,
     * resolving the picture into them (msaaEnd); even a transition to the
     * state they are in (the epoch put them in their attachment states) */
    if (s_ms.active && !s_ms.internal && !s_ms.closing && t.id != 0 &&
        (t.id == s_ms.sceneColor || t.id == s_ms.sceneDepth) && cl.id == s_cl.id) {
        msaaEnd(s_ms.r, RD_MSAA_CLOSE_READ);
    }
    if (!t.id || *cur == want) {
        return;
    }
    /* a pending clear's target leaves its attachment state (read,
     * copied): the clear is recorded first.  A pending clear or reset
     * belongs to the replay's list (s_cl), so only a transition in that list
     * records it; any other list finds nothing pending (the replay's last
     * endPass records both before it ends its list). */
    if (s_pend.p.target && (t.id == s_pend.colorTex || t.id == s_pend.depthTex)) {
        assert(cl.id == s_cl.id && "a pending clear's target moved in another list");
        if (cl.id == s_cl.id) {
            flushClear();
        }
    }
    /* the same for a pending shadow reset's targets */
    if (s_stencil.depthTex && (t.id == s_stencil.colorTex || t.id == s_stencil.depthTex)) {
        assert(cl.id == s_cl.id && "a pending shadow reset's target moved in another list");
        if (cl.id == s_cl.id) {
            flushStencilClear();
        }
    }
    RhiTextureBarrier b = {t, *cur, want};
    rhi_cmd_barrier(cl, &b, 1);
    *cur = want;
}

/* the slots of layout (one of rd__gpu_init's) that b[0..n) leaves without a
 * binding (matched by slot and type); 0 for a layout made elsewhere */
static uint32_t unboundSlots(RhiBindGroupLayout layout, const RhiBinding *b, uint32_t n)
{
    for (uint32_t i = 0; i < s_layoutSlotCount; i++) {
        const LayoutSlots *l = &s_layoutSlots[i];
        if (l->id != layout.id) {
            continue;
        }
        uint32_t missing = 0;
        for (uint32_t k = 0; k < l->count; k++) {
            bool found = false;
            for (uint32_t j = 0; j < n && !found; j++) {
                found = b[j].slot == l->slots[k].slot && b[j].type == l->slots[k].type;
            }
            missing += found ? 0u : 1u;
        }
        return missing;
    }
    return 0;
}

/* every transient bind group of the replay goes through here, timed into
 * the record's bind phase and counted by kind (texture or uniform: the
 * uniform layouts' groups are the frame, draw and VU ones) */
static RhiBindGroup bindGroup(RhiBindGroupLayout layout, const RhiBinding *b, uint32_t n)
{
    const double t0 = rd__now_ms();
    const RhiBindGroup g = rhi_create_bind_group(&(RhiBindGroupDesc){layout, b, n});
    g_rdPerf.bindMs += rd__now_ms() - t0;
    g_rdPerf.unboundSlots += unboundSlots(layout, b, n);
    if (g.id) {
        rd__dj_group_note(layout.id, b, n); /* the groups alike (rd_drawjoin.h) */
        /* the exact blend's group (dstBind: the pass's target as a storage
         * texture or input attachment) is a texture group too */
        if (layout.id == g_rd.layoutTex.id || layout.id == g_rd.layoutInt.id ||
            (g_rd.layoutTex3.id && layout.id == g_rd.layoutTex3.id) ||
            (g_rd.layoutDstStorage.id && layout.id == g_rd.layoutDstStorage.id) ||
            (g_rd.layoutDstAttach.id && layout.id == g_rd.layoutDstAttach.id)) {
            g_rdPerf.textureGroups++;
        } else {
            g_rdPerf.uniformGroups++;
        }
    }
    return g;
}

/* the stretch of the ring rd__ring_window reserved: taken first while it
 * holds the allocation (rd_upload_late.h) */
static uint64_t s_winOff, s_winEnd;

uint64_t rd__ring_window(uint64_t off, uint64_t end)
{
    const uint64_t was = s_winOff;
    s_winOff = off;
    s_winEnd = end;
    return was;
}

uint64_t rd__ring_alloc(uint64_t size, uint64_t align)
{
    const uint64_t w = (s_winOff + align - 1) / align * align;
    if (s_winEnd && w + size <= s_winEnd) {
        s_winOff = w + size;
        return w;
    }
    uint64_t off = (s_ringOff + align - 1) / align * align;
    if (off + size > g_rd.ringCap[s_slot]) {
        rd__log("upload ring overflow (%llu + %llu > %llu)", (unsigned long long)off,
                (unsigned long long)size, (unsigned long long)g_rd.ringCap[s_slot]);
        return ~0ull;
    }
    s_ringOff = off + size;
    /* the ring is append-only within a replay: Direct3D 11 writes no byte
     * past this to the GPU at a submit (rhi.h; a no-op elsewhere) */
    rhi_buffer_note_written(g_rd.ring[s_slot], s_ringOff);
    return off;
}

/* Bind groups are transient (rhi.h: valid in the frame slot
 * they were made in), so the caches below are tagged with the epoch, which
 * every rhi_wait_frame of the renderer starts anew (rd__wait_frame). */
static uint32_t s_bindEpoch = 1;

void rd__wait_frame(void)
{
    if (rd__slot_ahead_take()) {
        rd__submit_drain_kept(); /* the slot waited for ahead (rd_thread.h) */
    } else {
        rd__thread_phase(RD_READ_FENCE);
        rd__submit_drain(); /* the last replay's submit, before its slot's fence (rd_submit.h) */
        const double w0 = rd__now_ms();
        rhi_wait_frame();
        rd__overlap_waited(w0); /* the gap in numbers (rd_overlap.h) */
    }
    rd__overlap_recording();
    rd__vu_skin_harvest(); /* a skin check its fence let go */
    rd__thread_phase(RD_READ_UPLOAD);
    s_bindEpoch++;
}

void rd__bind_epoch_next(void)
{
    s_bindEpoch++;
}

/* The uniform layouts' groups.  FrameCB, DrawCB, VuCB and
 * VuBoneCB are RHI_BIND_UNIFORM_BUFFER_DYNAMIC slots: a group binds the
 * ring at offset 0 with the block's size, and each draw passes its block's
 * ring offset when it binds the group (rd__bind_uniform).  So the frame and
 * draw layouts have one group per replay (per ring buffer, which does not
 * change within one, and per block size), whatever the number of draws. */
#define RD_DYN_GROUPS 6

/* keyed by the binding's size too: the CRT pass binds IcoCrtCB through the
 * draw layout, so one layout can carry blocks of two sizes in one replay */
typedef struct DynEntry {
    uint32_t epoch, layout, buffer, size;
    RhiBindGroup group;
} DynEntry;

static DynEntry s_dynGroups[RD_DYN_GROUPS];

static RhiBindGroup dynamicGroup(RhiBindGroupLayout layout, uint32_t slot, uint32_t size)
{
    const RhiBuffer ring = g_rd.ring[s_slot];
    DynEntry *free = NULL;
    for (int i = 0; i < RD_DYN_GROUPS; i++) {
        DynEntry *e = &s_dynGroups[i];
        if (e->epoch == s_bindEpoch && e->layout == layout.id && e->buffer == ring.id &&
            e->size == size) {
            return e->group;
        }
        if (!free && e->epoch != s_bindEpoch) {
            free = e;
        }
    }
    RhiBinding b;
    memset(&b, 0, sizeof(b));
    b.slot = slot;
    b.type = RHI_BIND_UNIFORM_BUFFER_DYNAMIC;
    b.buffer = ring;
    b.offset = 0;
    b.size = size;
    const RhiBindGroup g = bindGroup(layout, &b, 1);
    if (g.id && free) {
        free->epoch = s_bindEpoch;
        free->layout = layout.id;
        free->buffer = ring.id;
        free->size = size;
        free->group = g;
    }
    return g;
}

void rd__bind_uniform(RhiCommandList cl, uint32_t group, RdUniform u)
{
    rhi_cmd_set_bind_group_offsets(cl, group, u.group, &u.offset, 1);
}

/* uniform blocks by content: the same DrawCB in one replay is written once
 * (uniformOffset, ~0ull: ring full; the offset already bound records nothing) */
#define RD_UNIFORM_CACHE 512
#define RD_UNIFORM_CACHE_BYTES 256

typedef struct UniformEntry {
    uint32_t epoch, hash, layout, size;
    uint32_t offset; /* in the ring */
    uint8_t data[RD_UNIFORM_CACHE_BYTES];
} UniformEntry;

static UniformEntry s_uniformCache[RD_UNIFORM_CACHE];

static uint64_t uniformOffset(RhiBindGroupLayout layout, const void *data, uint32_t size)
{
    UniformEntry *e = NULL;
    uint32_t h = 0;
    if (size <= RD_UNIFORM_CACHE_BYTES) {
        h = rd__hash_words(data, size, layout.id); /* a slot only (rd_hash.c) */
        e = &s_uniformCache[h % RD_UNIFORM_CACHE];
        g_rdCpu.uniformLookups++;
        if (e->epoch == s_bindEpoch && e->hash == h && e->layout == layout.id && e->size == size &&
            memcmp(e->data, data, size) == 0) {
            g_rdCpu.uniformHits++;
            return e->offset;
        }
    }
    const uint64_t off = rd__ring_alloc(size, rhi_limits()->uniformAlign);
    if (off == ~0ull) {
        return off;
    }
    memcpy(g_rd.ringMap[s_slot] + off, data, size);
    g_rdPerf.uploadUniformBytes += size;
    if (e) {
        e->epoch = s_bindEpoch;
        e->hash = h;
        e->layout = layout.id;
        e->size = size;
        e->offset = (uint32_t)off;
        memcpy(e->data, data, size);
    }
    return off;
}

static RdUniform uniformGroup(RhiBindGroupLayout layout, uint32_t slot, const void *data,
                              uint32_t size)
{
    RdUniform u = {dynamicGroup(layout, slot, size), 0};
    if (!u.group.id) {
        return u;
    }
    const uint64_t off = uniformOffset(layout, data, size);
    return off == ~0ull ? (RdUniform){{0}, 0} : (RdUniform){u.group, (uint32_t)off};
}

/* The camera of the frame being replayed: the frame's own, else the
 * last one a replayed frame carried (the VU keeps its matrices until the
 * game uploads new ones). */
static RdCamera s_replayCam;

static int s_hasReplayCam;

void rd__set_replay_camera(const RdCamera *cam)
{
    if (cam) {
        s_replayCam = *cam;
        s_hasReplayCam = 1;
        g_rd.frameAspect = cam->aspect; /* the frame's exact width (rd__frame_wexact) */
    }
}

RdUniform rd__frame_group(uint32_t targetW, uint32_t targetH, float originX, float originY)
{
    return rd__frame_group_z(targetW, targetH, originX, originY, 1.0f / 16777216.0f);
}

RdUniform rd__frame_group_z(uint32_t targetW, uint32_t targetH, float originX, float originY,
                            float zScale)
{
    return rd__frame_group_ex(targetW, targetH, originX, originY, zScale, 1.0f, 1.0f, 1.0f);
}

/* the MSAA epoch's expanded sprites (msaaFrame): integer GS coordinates on
 * texel edges instead of texel centres */
static bool s_frameNoHalf;

/* The exact viewport (RENDER.md "Screen planes").  With the viewport the target
 * itself, the 4:3 columns of a frame changed with its width (rd_native_test
 * measured up to 160 pixels at 1x, 600 at 2x):
 *  - the GPU clips a triangle at the viewport (the clip volume), and the
 *    corners it makes there are float results off the GS's 1/16 grid, so
 *    a triangle reaching past the target had its edges inside it moved by
 *    a rounding, and a pixel centre on such an edge (a tie the fill rule
 *    decides) went the other way; the target's edge is at another GS
 *    column at every width (at W 512 it is the 4:3 band's own edge);
 *  - the positions went to clip space through 1 / the target's size and
 *    back through the GPU's multiply by half of it, exact only at a power
 *    of two (the GPU's sub-pixel snap absorbs that for a corner on the 1/16
 *    grid, not for a corner the GPU clipped at the eye);
 *  - the colours and STs the GPU interpolates depend on the pixel's place
 *    in the target (vu_common.hlsli vu_attr_planes, the VU programs' fix).
 * Every pass the replay records instead has one viewport size, the largest
 * power of two the GPU takes (vpExtent; it reaches far past the target and
 * the scissor, always set within the target, bounds the drawing), centred
 * on the target, and FrameCB maps positions to it (rd__frame_group_ex,
 * common.hlsli gs_px_to_ndc): offset from the target's centre, times the
 * scale, plus the half texel, times 2 / the size, then the GPU's multiply
 * by half the size: every step exact for a GS position at an integer
 * scale, and the same clip-space numbers at every width (a frame-wide
 * target's centre is GS 2048), so the GPU clips the same corners the same
 * way whatever the width (and almost never at the sides).
 * On while replayFrame records its lists; the present, the films and the
 * camera probe keep the plain mapping (FrameCB vp 0). */
static bool s_vpExact;

/* The exact viewport's size for a target n texels across: the largest
 * power of two the GPU's viewport takes (maxRenderTargetSize is at most its
 * viewport limit; 16384 at most, D3D12's viewport bounds), the same for
 * every target, so the clip-space positions, and the GPU's clipping of a
 * triangle that reaches past the viewport, are the same at every frame
 * width; n itself where that is smaller than n */
static uint32_t vpExtent(uint32_t n)
{
    const uint32_t lim = g_rd.hasDevice ? rhi_limits()->maxRenderTargetSize : 16384u;
    uint32_t p = 16384u;
    while (p > lim) {
        p >>= 1;
    }
    return p >= n ? p : n;
}

/* a replay pass's viewport for a target w x h texels: the exact one while
 * replayFrame records, else the target */
void rd__replay_vp_exact(bool on)
{
    s_vpExact = on;
}

static void setViewport(uint32_t w, uint32_t h)
{
    RhiViewport vp = {0.0f, 0.0f, (float)w, (float)h, 0.0f, 1.0f};
    if (s_vpExact) {
        const uint32_t pw = vpExtent(w), ph = vpExtent(h);
        /* on a whole texel (an odd-sized target's centre is half a texel
         * past the viewport's: FrameCB vpo carries it) */
        vp.x = floorf(((float)w - (float)pw) * 0.5f);
        vp.y = floorf(((float)h - (float)ph) * 0.5f);
        vp.w = (float)pw;
        vp.h = (float)ph;
    }
    rhi_cmd_set_viewport(s_cl, &vp);
}

/* the camera's picture of the frame group being made (Replay.picture), and
 * the height of the frame it is drawn on (0: the native height) */
static uint32_t s_framePicture, s_framePictureFrameH;

/* the bound target of the frame group being made when it is a Full pixel
 * crop of the frame (RdTargetRec.ox), else NULL: its texture is narrower
 * than its GS width times its scale (frameGroupOf) */
static const RdTargetRec *s_frameCrop;
/* frameGroupOf's jitter (rd_jitter.h), else NULL */
static const float *s_frameJitter;

RdUniform rd__frame_group_ex(uint32_t targetW, uint32_t targetH, float originX, float originY,
                             float zScale, float regionScale, float scaleX, float scaleY)
{
    IcoFrameCB cb;
    memset(&cb, 0, sizeof(cb));
    rd__fill_camera_cb(&cb, s_hasReplayCam ? &s_replayCam : NULL);
    cb.target[0] = (float)targetW;
    cb.target[1] = (float)targetH;
    cb.target[2] = 1.0f / (float)targetW;
    cb.target[3] = 1.0f / (float)targetH;
    cb.origin[0] = originX;
    cb.origin[1] = originY;
    const RdTargetRec *crop =
        s_frameCrop && s_frameCrop->ox > 0.0f && s_frameCrop->w == targetW ? s_frameCrop : NULL;
    if (crop && !s_vpExact) {
        /* the plain mapping over the texels the target holds: its GS width
         * tw / sx from ox / sx GS pixels in (the exact viewport's form
         * below keeps the frame's centre instead) */
        cb.origin[0] = originX + crop->ox / scaleX;
        cb.target[0] = (float)crop->tw / scaleX;
        cb.target[2] = scaleX / (float)crop->tw;
    }
    /* GS integer coordinates on GPU pixel centres; on a scaled target, on
     * the centre of the block's first texel (0.5 texel = 0.5 / s GS
     * pixels), so integer edges are block edges (expand) */
    cb.origin[2] = scaleX > 1.0f ? 0.5f / scaleX : 0.5f;
    cb.origin[3] = scaleY > 1.0f ? 0.5f / scaleY : 0.5f;
    if (s_frameNoHalf) {
        cb.origin[2] = cb.origin[3] = 0.0f;
    }
    /* The native frame: no position is transformed (a GS X is drawn where
     * the game put it, at every aspect; the mirror is applied to the
     * vertices, mirrorDraw).  frame[0] the region scale (rd__region_scale:
     * exactly 1 at 4:3 and on every target that is not frame-wide; no
     * shader reads it) */
    cb.frame[0] = regionScale;
    /* frame[1], frame[2]: the drawing camera's picture, half-width and
     * half-height in GS pixels about (2048, 2048), which the VU programs'
     * rule for the triangles their region test drops reads
     * (vu_common.hlsli vu_picture_half): a reflection camera's from its
     * draw's command (rd.h RdCamera.pictureW/H), else the full screen's,
     * 256 (gsb_SetVSMatrix's 512-pixel screen) by half the native height
     * (never less than half the frame drawn on: at 4:3 the picture is the
     * whole frame, so a triangle wholly beside it is off the frame) */
    const uint32_t pw = s_framePicture & 255u, ph = (s_framePicture >> 8) & 255u;
    const uint32_t fh = s_framePictureFrameH > g_rd.gsH ? s_framePictureFrameH : g_rd.gsH;
    cb.frame[1] = pw ? (float)pw : 256.0f;
    cb.frame[2] = ph ? (float)ph : (float)(fh >> 1);
    /* the GS Z scale of the bound depth buffer: 2^-32 for the game's PSMZ32
     * so UI Z values above 2^24 keep their order */
    cb.z[0] = zScale;
    cb.z[1] = scaleX; /* the bound target's texels per GS pixel */
    cb.z[2] = scaleY;
    /* the meshes' vertices off the 12.4 grid where the target is finer
     * than it, only under the developer switch ICO_RD_VU_OFFGRID (Enhanced
     * only).  Off the grid, a VU vertex does not land where the
     * GIF path or another mesh puts the same point, and the crack between
     * them showed the clear as a bright dot through the fog; every preset
     * keeps the GS's quantisation. */
    cb.z[3] = rd__vu_off_grid() && g_rd.settings.preset == RD_PRESET_ENHANCED &&
                      (scaleX > 1.0f || scaleY > 1.0f)
                  ? 1.0f
                  : 0.0f;
    cb.misc[0] = (float)g_rd.replayCounter;
    cb.misc[1] = (float)g_rd.settings.preset;
    if (s_vpExact && targetW && targetH) {
        /* the viewport setViewport gives the target: its texture size is
         * rd_core.c rd__target_scale_of's (scaled), the target's texels per
         * GS pixel that over the GS size (the scale itself at an integer
         * scale) */
        uint32_t tw = scaleX == 1.0f ? targetW : (uint32_t)((float)targetW * scaleX + 0.5f);
        const uint32_t th = scaleY == 1.0f ? targetH : (uint32_t)((float)targetH * scaleY + 0.5f);
        float kx = (float)tw / (float)targetW;
        if (crop) {
            /* Full pixel: the texture holds the frame's exact width (tw),
             * centred on the frame's centre (GS 2048, c in gs_px_to_ndc),
             * at the target's own scale; vpo.z the texels of the GS frame
             * left out at its left (common.hlsli gs_plane_offset, fx_sprite) */
            tw = crop->tw;
            kx = scaleX;
            cb.vpo[2] = crop->ox;
        }
        const uint32_t pw = vpExtent(tw ? tw : 1), ph = vpExtent(th ? th : 1);
        cb.vp[0] = 2.0f / (float)pw;
        cb.vp[1] = 2.0f / (float)ph;
        cb.vp[2] = kx;
        cb.vp[3] = (float)th / (float)targetH;
        cb.frame[3] = s_frameNoHalf ? 0.0f : 0.5f;
        cb.misc[2] = (float)tw / (float)pw;
        cb.misc[3] = (float)th / (float)ph;
        /* the target's centre less the viewport's (setViewport: its origin
         * floor((w - P) / 2)): 0, or 0.5 for an odd size */
        cb.vpo[0] = (float)tw * 0.5f - (floorf(((float)tw - (float)pw) * 0.5f) + (float)pw * 0.5f);
        cb.vpo[1] = (float)th * 0.5f - (floorf(((float)th - (float)ph) * 0.5f) + (float)ph * 0.5f);
        if (crop) {
            /* Full pixel: the frame's centre on texel edge floor(tw / 2),
             * the viewport's own (rd__target_scale_of's ox); the
             * fullscreen triangle a texel wider at an odd width so it
             * still covers the last column */
            cb.vpo[0] = 0.0f;
            cb.misc[2] = (float)(tw + (tw & 1u)) / (float)pw;
        }
        for (int k = 0; s_frameJitter && k < 2; k++) {
            cb.vpo[k] += s_frameJitter[k]; /* past the GS's snap */
            cb.jitter[k] = s_frameJitter[k];
        }
    }
    const RdUniform u = uniformGroup(g_rd.layoutFrame, 0, &cb, sizeof(cb));
    /* what fx_straight.hlsl reads of it (rd_fx_straight.c) */
    rd__fx_straight_frame_note(
        u, &(RdFxsView){cb.origin[0], cb.origin[1], cb.z[1], cb.z[2], cb.vpo[2]});
    return u;
}

/* FrameCB of a draw on target tc with XYOFFSET (ox, oy): its GS size,
 * scale and region scale, and its texture's own width where Full pixel
 * crops it (s_frameCrop) */
static RdUniform frameGroupOf(const RdTargetRec *tc, float ox, float oy, float zScale)
{
    s_frameCrop = tc->ox > 0.0f ? tc : NULL;
    s_frameJitter = rd__frame_jitter_of(tc);
    const RdUniform u =
        rd__frame_group_ex(tc->w, tc->h, ox, oy, zScale, rd__region_scale(tc), tc->sx, tc->sy);
    s_frameCrop = NULL;
    s_frameJitter = NULL;
    return u;
}

RdUniform rd__draw_group(const void *drawCB)
{
    return uniformGroup(g_rd.layoutDraw, 1, drawCB, sizeof(IcoDrawCB));
}

uint64_t rd__draw_cb_offset(const void *drawCB)
{
    return uniformOffset(g_rd.layoutDraw, drawCB, sizeof(IcoDrawCB));
}

RdUniform rd__crt_group(const void *crtCB)
{
    return uniformGroup(g_rd.layoutDraw, 1, crtCB, sizeof(IcoCrtCB));
}

/* texture groups cached by (texture, sampler, DATE snapshot) */
#define RD_TEX_CACHE 512

typedef struct TexEntry {
    uint32_t epoch, tex, sampler, date;
    RhiBindGroup group;
} TexEntry;

static TexEntry s_texCache[RD_TEX_CACHE];

RhiBindGroup rd__tex_group_date(RhiTexture t, RhiSampler s, RhiTexture date)
{
    const uint32_t h = (t.id * 2654435761u) ^ (s.id * 40503u) ^ (date.id * 2246822519u);
    TexEntry *e = &s_texCache[(h >> 7) % RD_TEX_CACHE];
    if (e->epoch == s_bindEpoch && e->tex == t.id && e->sampler == s.id && e->date == date.id) {
        return e->group;
    }
    RhiBinding b[3];
    memset(b, 0, sizeof(b));
    b[0].slot = 1;
    b[0].type = RHI_BIND_SAMPLED_TEXTURE;
    b[0].texture = t;
    b[1].slot = 1;
    b[1].type = RHI_BIND_SAMPLER;
    b[1].sampler = s;
    b[2].slot = 2;
    b[2].type = RHI_BIND_SAMPLED_TEXTURE;
    b[2].texture = date;
    const RhiBindGroup g = bindGroup(g_rd.layoutTex, b, 3);
    if (g.id) {
        e->epoch = s_bindEpoch;
        e->tex = t.id;
        e->sampler = s.id;
        e->date = date.id;
        e->group = g;
    }
    return g;
}

RhiBindGroup rd__tex_group(RhiTexture t, RhiSampler s)
{
    return rd__tex_group_date(t, s, g_rd.dummy);
}

RhiSampler rd__sampler(RdFilter mag, RdFilter min, RdWrap s, RdWrap t)
{
    int i = (mag ? 1 : 0) | (min ? 2 : 0) | (s ? 4 : 0) | (t ? 8 : 0);
    return g_rd.samplers[i];
}

/* The sampler of a game texture.  With the Enhanced filter
 * on and the texture mipmapped, a linearly minified texture is sampled
 * trilinear (or anisotropic); textures authored nearest stay nearest, and
 * everything is the Original sampler otherwise.  Texture packs: a
 * replacement is drawn as PCSX2 draws a pack, minified linearly and
 * trilinear between its levels even under the Original filter
 * (anisotropic when the option says so); mag stays as TEX1 has it. */
static int texSamplerUpgraded(RdFilter min, int mipmapped, int replacement)
{
    return mipmapped && (replacement || (min == RD_FILTER_LINEAR && g_rd.filterUpgrade));
}

static RhiSampler texSampler(RdFilter mag, RdFilter min, RdWrap s, RdWrap t, int mipmapped,
                             int replacement)
{
    if (replacement) {
        min = RD_FILTER_LINEAR;
    }
    int m = (int)mag, n = (int)min, aniso = g_rd.filterUpgrade >= RD_FILTER_UPGRADE_ANISOTROPIC;
    rd__cost_split_sampler(&m, &n, &mipmapped, &aniso); /* the rc bench's list 0 rows */
    rd__reduce_nearest_filter(&m, &n); /* the reduction one texel a pixel (rd_present_scene.h) */
    if (mipmapped == 0) {
        replacement = 0; /* a cost split row's first level alone */
    }
    int i = (m ? 1 : 0) | (n ? 2 : 0) | (s ? 4 : 0) | (t ? 8 : 0);
    if (texSamplerUpgraded((RdFilter)n, mipmapped, replacement)) {
        i += RD_SAMPLER_COUNT * (aniso ? 2 : 1);
    }
    return g_rd.samplers[i];
}

/* ---------------------------------------------------------------- passes */

static void flushScreenRun(Replay *r);

static void beginPass(Replay *r, RdTargetRec *c, RdTargetRec *d, uint32_t cid, uint32_t did,
                      RhiLoadOp colorLoad, const float clear[4], RhiLoadOp depthLoad,
                      float clearDepth, bool storage);

static bool msaaPass(Replay *r, RdTargetRec *c, RdTargetRec *d, uint32_t cid, uint32_t did);

static void msaaAttach(RdTargetRec *c, RdTargetRec *d, RhiLoadOp colorLoad, RhiLoadOp depthLoad,
                       float clearDepth, RhiTexture *colorTex, RhiTexture *depthTex);

static bool depthWantsReadable(const RdTargetRec *c, const RdTargetRec *d);

static void endPass(Replay *r)
{
    flushScreenRun(r);      /* the run's draw goes before anything after it */
    rd__replay_vu_flush(r); /* and the VU draw merge's (never both open) */
    if (r->passOpen) {
        rd__last_store_end(); /* a dropped store's promise kept (rd_pass_cut.c) */
        rhi_cmd_end_render_pass(s_cl);
        r->passOpen = 0;
        /* a storage pass's target goes back to its attachment state, so a
         * later storage pass on it starts behind a barrier (rd_dst_read.c) */
        RdTargetRec *tc = r->passStorage ? rd__target_rec(r->passColor) : NULL;
        if (tc) {
            rd__transition(s_cl, tc->color, &tc->colorState, RHI_STATE_RENDER_TARGET);
        }
    }
    r->passStorage = r->passReadable = r->passDepthReadable = 0;
    g_rd.passSamples = 1;
    /* whoever ends a pass is about to record something else (a copy,
     * another pass): a pending clear goes first, unless beginPass took it */
    flushClear();
    flushStencilClear();   /* and a pending shadow reset (never both pending) */
    rd__no_volume_flush(); /* a window's zeros (rd_no_volume.c) */
}

/* endPass before texture tex is made readable outside a pass: a pending
 * clear of another target stays pending for the next pass on its target
 * to take as its load op (rd_pass_cut.c, the clear carry) */
static void endPassFor(Replay *r, uint32_t tex)
{
    if (!s_pend.p.target || tex == s_pend.colorTex || tex == s_pend.depthTex ||
        s_stencil.depthTex || s_ms.want > 1u || !rd__pass_cut_on(RD_CUT_CARRY)) {
        endPass(r);
        return;
    }
    const RdPendingClear p = s_pend.p;
    const uint32_t colorTex = s_pend.colorTex, depthTex = s_pend.depthTex;
    s_pend.p.target = 0;
    endPass(r);
    s_pend.p = p;
    s_pend.colorTex = colorTex;
    s_pend.depthTex = depthTex;
    rd__clear_carry_note(p.target);
}

bool rd__take_pending_clear(const RdPendingClear *p, uint32_t cid, uint32_t did,
                            RhiLoadOp *colorLoad, RhiLoadOp *depthLoad)
{
    if (!p->target || cid != p->target || *colorLoad != RHI_LOAD_LOAD) {
        return false;
    }
    if (p->depth && (did != p->target || *depthLoad != RHI_LOAD_LOAD)) {
        return false; /* the cleared depth not in this pass, or not loaded */
    }
    *colorLoad = RHI_LOAD_CLEAR;
    if (p->depth) {
        *depthLoad = RHI_LOAD_CLEAR;
    }
    return true;
}

/* A shadow reset no pass took, recorded as a pass of its own: the colour
 * and depth loaded and kept, the stencil cleared to 0 and stored (the
 * depth is live: only the end of a resolve's pass leaves the window, and
 * that pass took or flushed the reset first). */
static void flushStencilClear(void)
{
    if (!s_stencil.depthTex) {
        return;
    }
    const uint32_t depthTex = s_stencil.depthTex;
    s_stencil.w.clearFor = 0;
    s_stencil.colorTex = s_stencil.depthTex = 0;
    RdTargetRec *tc = rd__target_rec(s_stencil.color);
    RdTargetRec *td = rd__target_rec(s_stencil.depth);
    if (!tc || !td || td->depth.id != depthTex) {
        return;
    }
    const bool readable = rd__pass_wants_readable(tc); /* the state of its passes */
    const bool depthRead = depthWantsReadable(tc, td);
    rd__transition(s_cl, tc->color, &tc->colorState,
                   readable ? RHI_STATE_RENDER_TARGET_READ : RHI_STATE_RENDER_TARGET);
    rd__transition(s_cl, td->depth, &td->depthState,
                   depthRead ? RHI_STATE_RENDER_TARGET_READ : RHI_STATE_DEPTH_WRITE);
    RhiRenderPassDesc p;
    memset(&p, 0, sizeof(p));
    p.color[0].texture = tc->color;
    p.color[0].load = RHI_LOAD_LOAD;
    p.color[0].readable = readable;
    rd__store_plan_count_color(tc, &p.color[0]); /* nothing reads it */
    p.colorCount = 1;
    p.depth.texture = td->depth;
    p.depth.readable = depthRead;
    p.depth.depthLoad = RHI_LOAD_LOAD;
    p.depth.stencilLoad = RHI_LOAD_CLEAR;
    p.depth.clearStencil = 0;
    p.depth.stencilStore = rd__stencil_cut_forced() || rd__stencil_live(&s_stencil.w, depthTex)
                               ? RHI_STORE_STORE
                               : RHI_STORE_DONT_CARE;
    p.width = tc->tw;
    p.height = tc->th;
    rd__perf_pass(s_cl, RD_PERF_PASS_STENCIL, s_stencil.color, tc->tw, tc->th, -1);
    rhi_cmd_begin_render_pass(s_cl, &p);
    rhi_cmd_end_render_pass(s_cl);
}

/* the pending clear recorded as a pass of its own */
static void flushClear(void)
{
    if (!s_pend.p.target) {
        return;
    }
    const RdPendingClear p = s_pend.p;
    Replay *r = s_pend.r;
    s_pend.p.target = 0;
    s_pend.colorTex = s_pend.depthTex = 0;
    s_pend.lazy = false;
    RdTargetRec *t = rd__target_rec(p.target);
    if (!t || !r || rd__clear_skip(p.target, t, p.color, p.depth != 0)) {
        return; /* rd_pass_cut.c: a clear nothing reads, drawn later if read */
    }
    beginPass(r, t, p.depth ? t : NULL, p.target, p.depth ? p.target : 0, RHI_LOAD_CLEAR, p.color,
              RHI_LOAD_CLEAR, p.clearDepth, false);
    endPass(r);
}

/* the passes begun readable: rd_uber.c rd__exact_readable, rd__pass_wants_readable */
#define exactReadable rd__exact_readable

/* The depth begun readable (RhiDepthAttachment.readable, the texture in
 * RHI_STATE_RENDER_TARGET_READ): every pass on a target with its own depth,
 * the depth made for the fog's local read (RD_DST_USAGE_LOCAL_DEPTH), while
 * the fog's path is RD_FOG_LOCAL: the pass the fog lands in is not known
 * when a pass begins */
static bool depthWantsReadable(const RdTargetRec *c, const RdTargetRec *d)
{
    return d && c == d && g_rd.fogPath == RD_FOG_LOCAL && g_rd.profile.fogLocal &&
           (d->dstUsage & RD_DST_USAGE_LOCAL_DEPTH) != 0;
}

static void beginPass(Replay *r, RdTargetRec *c, RdTargetRec *d, uint32_t cid, uint32_t did,
                      RhiLoadOp colorLoad, const float clear[4], RhiLoadOp depthLoad,
                      float clearDepth, bool storage)
{
    /* the MSAA epoch: whether this pass draws into SCENE_MS (msaaPass may
     * close the epoch instead, recording what is open first).  A storage
     * pass (the exact blend, rd_dst_read.c) is never in it: its draws come
     * from a single-sampled pass */
    bool ms = !storage && s_ms.want > 1u && msaaPass(r, c, d, cid, did);
    const bool wantReadable = !storage && rd__pass_wants_readable(c);
    /* the pending clear as this pass's load op when it can take it
     * (the same clear values, the same render area: the whole target); a
     * storage pass has no colour attachment and the exact blend's readable
     * one does not read the attachment a load op cleared (rd_dst_read.c):
     * their clear is a pass of its own (endPass below records it).  DATE's
     * stencil setup and GS state as shader data (rd_uber.c: a COLOR
     * barrier after the pass begins) read it after a barrier that holds
     * the load op's write (vk_cmd.c rhi_cmd_local_read_barrier), so their
     * readable passes take the clear */
    float pendColor[4];
    const bool uber = rd__uber_on();
    if (s_pend.p.target && !storage && !(wantReadable && exactReadable(c) && !uber) &&
        rd__take_pending_clear(&s_pend.p, cid, d ? did : 0, &colorLoad, &depthLoad)) {
        memcpy(pendColor, s_pend.p.color, sizeof(pendColor));
        clear = pendColor;
        if (s_pend.p.depth) {
            clearDepth = s_pend.p.clearDepth;
        }
        rd__clear_taken(cid); /* rd_pass_cut.c */
        s_pend.p.target = 0;
        s_pend.colorTex = s_pend.depthTex = 0;
        s_pend.lazy = false;
    }
    /* the stencil: a pending shadow reset of this depth as its load op when
     * the pass covers the whole depth (the clear the reset's own pass made,
     * before any draw of this pass), else loaded and stored inside the
     * shadow window only (RdStencilWindow) */
    RhiLoadOp stencilLoad = depthLoad;
    RhiStoreOp stencilStore = RHI_STORE_STORE;
    /* SCENE_MS's stencil is not the shadow window's (the shadow commands
     * close the epoch): a pass into it neither takes nor keeps a reset */
    if (!ms && d &&
        rd__stencil_ops_packed(&s_stencil.w, d->depth.id, c->tw == d->tw && c->th == d->th,
                               depthLoad, &stencilLoad, &stencilStore)) {
        s_stencil.colorTex = s_stencil.depthTex = 0;
    }
    endPass(r);
    if (d && !storage && !ms && !s_ms.active && s_ms.want <= 1u) {
        rd__fog_early_take(r, d, did, depthLoad, stencilLoad); /* the fog's copy or read */
    }
    if (ms && s_ms.ended) {
        /* what endPass recorded closed the epoch: single-sampled */
        ms = false;
        if (d && rd__stencil_ops_packed(&s_stencil.w, d->depth.id, c->tw == d->tw && c->th == d->th,
                                        depthLoad, &stencilLoad, &stencilStore)) {
            s_stencil.colorTex = s_stencil.depthTex = 0;
        }
    }
    RhiTexture colorTex = c->color, depthTex = d ? d->depth : (RhiTexture){0};
    const bool readable = wantReadable && !ms;
    const bool depthRead = !ms && !storage && depthWantsReadable(c, d);
    if (ms) {
        msaaAttach(c, d, colorLoad, depthLoad, clearDepth, &colorTex, &depthTex);
        /* SCENE_MS's stencil is never read after its pass (the shadow
         * window's stencil is SCENE's own, the epoch closed before it) */
        stencilStore = RHI_STORE_DONT_CARE;
    } else {
        rd__transition(s_cl, c->color, &c->colorState,
                       storage    ? RHI_STATE_STORAGE
                       : readable ? RHI_STATE_RENDER_TARGET_READ
                                  : RHI_STATE_RENDER_TARGET);
        if (d) {
            rd__transition(s_cl, d->depth, &d->depthState,
                           depthRead ? RHI_STATE_RENDER_TARGET_READ : rd__fog_ro_depth_state(did));
        }
    }
    RhiStoreOp depthStore = RHI_STORE_STORE; /* the store plan (rd_store_plan.c) */
    uint8_t clearStencil = 0;
    rd__store_plan_pass(ms ? NULL : d, did, &depthLoad, &stencilLoad, &depthStore, &stencilStore,
                        &clearDepth, &clearStencil);
    RhiRenderPassDesc p;
    memset(&p, 0, sizeof(p));
    p.color[0].texture = colorTex;
    p.color[0].load = colorLoad;
    p.color[0].readable = readable;
    if (clear) {
        memcpy(p.color[0].clear, clear, sizeof(p.color[0].clear));
    }
    if (cid == s_stencil.color && d && rd__stencil_live(&s_stencil.w, d->depth.id)) {
        rd__store_plan_count_color(c, &p.color[0]); /* the shadow count's colour */
    }
    /* a storage pass: the target is the shaders' storage texture, no
     * attachment (its contents are kept: they are the texture's) */
    p.colorCount = storage ? 0u : 1u;
    if (d) {
        p.depth.texture = depthTex;
        p.depth.depthLoad = depthLoad;
        p.depth.stencilLoad = stencilLoad;
        p.depth.store = depthStore;
        p.depth.stencilStore = stencilStore;
        p.depth.clearDepth = clearDepth;
        p.depth.clearStencil = clearStencil;
        p.depth.readable = depthRead;
    }
    p.width = c->tw;
    p.height = c->th;
    const RdPerfSceneDesc pd = {
        c->color.id, d ? did : 0u,
        storage,     ms,
        depthRead,   colorLoad == RHI_LOAD_CLEAR || (d && depthLoad == RHI_LOAD_CLEAR)};
    rd__perf_hooks_scene(&pd); /* a break's names */
    rd__perf_pass(s_cl, RD_PERF_PASS_RENDER, cid, c->tw, c->th, r->perfPost);
    rd__pass_area_begin(&p, c, cid, r->passSerial + 1u, ms, storage); /* rd_pass_area.c */
    rd__shadow_merge_arm(&p, cid, d ? did : 0u, r->passSerial + 1u, ms, storage);
    rd__stencil_cut_pass(&p, ms);         /* rd_stencil_selftest.c: counted, poisoned for tests */
    rd__fog_ro_pass(r, d ? did : 0u, &p); /* the fog's read in place: read-only */
    rhi_cmd_checkpoint(s_cl, passPush(RD_PASSK_PASS, cid, c->tw, c->th, d ? did : 0, d ? d->tw : 0,
                                      d ? d->th : 0, storage, r->perfPost));
    rhi_cmd_begin_render_pass(s_cl, &p);
    if (uber && readable && colorLoad == RHI_LOAD_CLEAR) {
        rhi_cmd_local_read_barrier(s_cl, RHI_LOCAL_READ_COLOR); /* the clear, then reads */
    }
    setViewport(c->tw, c->th);
    if (storage) {
        g_rdPerf.storagePasses++;
    }
    if (r->perfPost == RD_PERF_POST_GLOW) {
        g_rdPerf.glowPasses++;
    }
    r->passOpen = 1;
    r->passColor = cid;
    r->passDepth = did;
    r->passSerial++;
    r->passStorage = storage;
    r->passReadable = readable;
    r->passDepthReadable = depthRead;
    g_rd.passSamples = ms ? (uint8_t)s_ms.samples : rd__lamps_pass_samples();
    rd__lamps_pass_begun(r); /* the lamps' per-sample depth (rd_lamps.c) */
}

/* ------------------------------------------------------------ the MSAA epoch
 * RdSettings.antiAlias MSAA2/4/8 (rd__aa_mode: never under the Original
 * preset, only for a count rd_aa_supported_mask lists).  SCENE has a
 * multisampled twin, SCENE_MS (s_ms: RGBA8 and D32F_S8 at SCENE's texture
 * size, N samples).  Per replay:
 *  - the epoch opens at the first pass whose colour is SCENE and whose depth
 *    is SCENE's or none (beginPass, msaaPass): that pass and every such pass
 *    after it draw into SCENE_MS, their pipelines with N samples
 *    (g_rd.passSamples, rd__get_pipeline).  A pass that loads an
 *    attachment the epoch has not drawn yet first spreads SCENE's own
 *    texels over the samples (msaaUpsample: the colour by blit_ps, the depth
 *    by depth_upsample_ps); a cleared one starts from the clear;
 *  - it closes (msaaEnd) at the first command that reads or writes SCENE's
 *    single-sampled colour or depth outside such a pass: every such access
 *    goes through rd__transition, which closes the epoch first (the hook;
 *    SCENE's textures are put in their attachment states when the epoch
 *    opens, so a read always transitions): a texture read of SCENE (a draw
 *    sampling it, a block or feedback copy, the reduction), a DATE snapshot,
 *    the fog's depth read (unless the fog runs per sample, below), a copy
 *    or exact blend (blend_int: its ping-pong never runs on SCENE_MS), the
 *    COLCLAMP 0 wrap's snapshot, a pass binding SCENE's depth with another
 *    colour (the shadow count) or SCENE with another depth, and the end of
 *    the replay (dumps and readbacks then read the resolved SCENE);
 *    in gameplay the shadow count's pass in list 3 (rd__msaa_close_note);
 *  - closing (msaaEnd, once: s_ms.closing) records what is open into
 *    SCENE_MS (a shadow reset stays pending), then resolves (MSAA.md):
 *    colour and depth by msaa_resolve_ps (the covered-majority rule against
 *    the epoch's clear depth), the colour alone by rhi_cmd_resolve_color,
 *    the depth alone by depth_resolve_ps.  Everything after draws
 *    single-sampled; the epoch does not open again in the replay.  The
 *    depth is the smallest (covered) sample because the
 *    sample patterns are centred on the pixel centre: on a plane it is at
 *    or below the centre's depth, so a surface the game draws again after
 *    the close with GEQUAL against SCENE's depth (the flare mask's and the
 *    aura's re-draws of the glowing meshes) passes on every
 *    pixel it passed at 1x; the largest sample lies above the centre on
 *    any slope and failed nearly all of them.  The cost is on silhouettes:
 *    a pixel shared by a near and a far surface resolves to the far one,
 *    so a pass after the close treats it as the far surface (the largest
 *    made it the near one: the same one-pixel error on the other side);
 *    inside a surface every pass after the close sees the 1x depth or
 *    below it by under a pixel's slope;
 *  - the fog inside the epoch, with sample-rate shading and the depth drawn
 *    in it, runs per sample (fog_lut_ms_ps reading SCENE_MS's depth at
 *    SV_SampleIndex) and keeps the epoch open; otherwise its depth read
 *    closes it and it fogs the resolved picture;
 *  - integer-aligned sprites drawn inside it cover whole pixels (doScreen:
 *    msaaSpriteExpand), so clears and backdrops keep full coverage; the
 *    per-sample fog's sprite too (doFog);
 *  - the stencil of SCENE_MS is not the shadow window's: the shadow
 *    commands draw on SCENE's own depth after the epoch closed, so the
 *    passes into SCENE_MS do not store it. */
static void msaaFree(void)
{
    if (s_ms.color.id) {
        rhi_destroy_texture(s_ms.color);
    }
    if (s_ms.depth.id) {
        rhi_destroy_texture(s_ms.depth);
    }
    s_ms.color = s_ms.depth = (RhiTexture){0};
    s_ms.w = s_ms.h = s_ms.samples = 0;
    rd__msaa_shadow_free();
    s_ms.active = s_ms.ended = false;
}

void rd__msaa_free(void)
{
    msaaFree();
}

/* At the start of a replay: the count in force and SCENE_MS at SCENE's
 * size (made or remade here); the epoch closed. */
static void msaaFrameBegin(Replay *r)
{
    s_ms.active = s_ms.ended = s_ms.internal = s_ms.closing = false;
    s_ms.colorLive = s_ms.depthLive = s_ms.hasClear = false;
    s_ms.r = r;
    s_ms.want = 1;
    s_ms.sceneColor = s_ms.sceneDepth = 0;
    const uint32_t n = rd_aa_samples(rd__aa_mode());
    RdTargetRec *ts = rd__target_rec(RD_TARGET_SCENE + 1);
    if (n <= 1u || !ts || !ts->color.id || !ts->withDepth || !ts->depth.id ||
        ts->format != RHI_FMT_RGBA8_UNORM) {
        if (s_ms.samples) {
            msaaFree(); /* anti-aliasing turned off: the pair goes */
        }
        return;
    }
    if (s_ms.samples != n || s_ms.w != ts->tw || s_ms.h != ts->th) {
        msaaFree();
        s_ms.color = rhi_create_texture(&(RhiTextureDesc){ts->tw, ts->th, 1, RHI_FMT_RGBA8_UNORM,
                                                          RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED,
                                                          "rd scene ms", n});
        s_ms.depth = rhi_create_texture(&(RhiTextureDesc){ts->tw, ts->th, 1, RHI_FMT_D32F_S8,
                                                          RHI_TEX_DEPTH_STENCIL | RHI_TEX_SAMPLED,
                                                          "rd scene ms depth", n});
        s_ms.colorState = s_ms.depthState = RHI_STATE_UNDEFINED;
        if (!s_ms.color.id || !s_ms.depth.id) {
            msaaFree();
            if (!s_ms.failLogged) {
                s_ms.failLogged = true;
                rd__log("msaa: the %u-sample scene (%ux%u) could not be made: drawn without", n,
                        ts->tw, ts->th);
            }
            rd__note_scene_pressure(); /* the scale comes down at the next frame */
            return;
        }
        s_ms.w = ts->tw;
        s_ms.h = ts->th;
        s_ms.samples = n;
        rd__log("msaa: %u samples, scene %ux%u", n, ts->tw, ts->th);
    }
    s_ms.want = n;
    s_ms.sceneColor = ts->color.id;
    s_ms.sceneDepth = ts->depth.id;
    g_rdPerf.msaaSamples = n;
}

/* A fullscreen draw into the open pass of SCENE_MS: blit_vs with fs, src
 * bound at t1 (aspect); t2, which none of these shaders reads, holds the
 * dummy as in rd__tex_group, so every slot of the layout has its texture */
static void msaaFullscreen(RdFsId fs, RhiFormat colorFmt, RhiTexture src, RhiViewAspect aspect,
                           uint32_t w, uint32_t h)
{
    RdPipeKeyInt k = rd__post_key(RD_VS_BLIT, fs, colorFmt);
    if (colorFmt == RHI_FMT_UNKNOWN) {
        k.depthFmt = RHI_FMT_D32F_S8;
        k.gs.ztst = RD_ZTST_ALWAYS;
        k.gs.zwrite = RD_ZWRITE_ON;
    }
    const RhiPipeline pipe = rd__get_pipeline(&k);
    if (!pipe.id) {
        return;
    }
    const RhiRect all = {0, 0, w, h};
    rhi_cmd_set_scissor(s_cl, &all);
    IcoDrawCB cb;
    memset(&cb, 0, sizeof(cb));
    for (int i = 0; i < 4; i++) {
        cb.col[i] = 0x80; /* blit_ps: modulate by 1.0 */
    }
    cb.mode[0] = ICO_DF_TEXTURED | ICO_DF_TCC_RGBA;
    cb.uvRect[2] = (float)w;
    cb.uvRect[3] = (float)h;
    cb.tex[0] = (float)w;
    cb.tex[1] = (float)h;
    cb.tex[2] = 1.0f / (float)w;
    cb.tex[3] = 1.0f / (float)h;
    cb.param[0] = (float)s_ms.samples; /* depth_resolve_ps's count */
    RhiBinding b[3];
    memset(b, 0, sizeof(b));
    b[0].slot = 1;
    b[0].type = RHI_BIND_SAMPLED_TEXTURE;
    b[0].texture = src;
    b[0].aspect = aspect;
    b[1].slot = 1;
    b[1].type = RHI_BIND_SAMPLER;
    b[1].sampler = rd__sampler(RD_FILTER_NEAREST, RD_FILTER_NEAREST, RD_WRAP_CLAMP, RD_WRAP_CLAMP);
    b[2].slot = 2;
    b[2].type = RHI_BIND_SAMPLED_TEXTURE;
    b[2].texture = g_rd.dummy;
    const RhiBindGroup g2 = bindGroup(g_rd.layoutTex, b, 3);
    if (!g2.id) {
        return;
    }
    rd__set_pipeline(s_cl, pipe, &k);
    rd__bind_uniform(s_cl, 0, rd__frame_group(w, h, 0.0f, 0.0f));
    rd__bind_uniform(s_cl, 1, rd__draw_group(&cb));
    rhi_cmd_set_bind_group(s_cl, 2, g2);
    drawCmd(s_cl, 3, 0, 1);
}

/* SCENE's colour (depth 0) or depth (1) spread over SCENE_MS's samples, in
 * a pass of its own (no pass is open) */
static void msaaUpsample(RdTargetRec *ts, int depth)
{
    s_ms.internal = true;
    RhiRenderPassDesc p;
    memset(&p, 0, sizeof(p));
    if (!depth) {
        rd__transition(s_cl, ts->color, &ts->colorState, RHI_STATE_SHADER_READ);
        rd__transition(s_cl, s_ms.color, &s_ms.colorState, RHI_STATE_RENDER_TARGET);
        p.color[0].texture = s_ms.color;
        p.color[0].load = RHI_LOAD_DONT_CARE;
        p.colorCount = 1;
    } else {
        rd__transition(s_cl, ts->depth, &ts->depthState, RHI_STATE_SHADER_READ);
        rd__transition(s_cl, s_ms.depth, &s_ms.depthState, RHI_STATE_DEPTH_WRITE);
        p.depth.texture = s_ms.depth;
        p.depth.depthLoad = RHI_LOAD_DONT_CARE;
        p.depth.stencilLoad = RHI_LOAD_CLEAR;
        p.depth.clearStencil = 0;
    }
    p.width = s_ms.w;
    p.height = s_ms.h;
    rd__perf_pass(s_cl, RD_PERF_PASS_MSAA, RD_TARGET_SCENE + 1u, s_ms.w, s_ms.h,
                  s_ms.r ? s_ms.r->perfPost : -1);
    rhi_cmd_begin_render_pass(s_cl, &p);
    setViewport(s_ms.w, s_ms.h);
    g_rd.passSamples = (uint8_t)s_ms.samples;
    if (!depth) {
        msaaFullscreen(RD_FS_BLIT, RHI_FMT_RGBA8_UNORM, ts->color, RHI_ASPECT_COLOR, s_ms.w,
                       s_ms.h);
    } else {
        msaaFullscreen(RD_FS_DEPTH_UPSAMPLE, RHI_FMT_UNKNOWN, ts->depth, RHI_ASPECT_DEPTH, s_ms.w,
                       s_ms.h);
    }
    g_rd.passSamples = 1;
    rhi_cmd_end_render_pass(s_cl);
    /* back in the attachment states, so a later read of SCENE transitions
     * (and closes the epoch through the hook) */
    rd__transition(s_cl, depth ? ts->depth : ts->color, depth ? &ts->depthState : &ts->colorState,
                   depth ? RHI_STATE_DEPTH_WRITE : RHI_STATE_RENDER_TARGET);
    s_ms.internal = false;
}

/* Whether the pass beginPass is about to open (colour c, depth d) draws into
 * SCENE_MS, opening the epoch if need be; a pass on SCENE's colour or depth
 * that cannot closes it */
static bool msaaPass(Replay *r, RdTargetRec *c, RdTargetRec *d, uint32_t cid, uint32_t did)
{
    if (s_ms.want <= 1u || s_ms.ended || s_ms.internal) {
        return false;
    }
    const uint32_t scene = RD_TARGET_SCENE + 1u;
    const bool cScene = cid == scene && c->color.id == s_ms.sceneColor;
    const bool dScene = d && did == scene && d->depth.id == s_ms.sceneDepth;
    if (cScene && (!d || dScene)) {
        return true; /* opened (msaaAttach) once the pass before has ended */
    }
    if (s_ms.active && (cScene || (d && did == scene))) {
        msaaEnd(r, cScene ? RD_MSAA_CLOSE_DEPTH : RD_MSAA_CLOSE_SHADOW);
    }
    return false;
}

/* Closes the epoch: the open pass (and a clear pending on SCENE) recorded
 * into SCENE_MS, then the colour and depth the epoch drew resolved into
 * SCENE's own textures, once (s_ms.closing) */
static void msaaEnd(struct Replay *r, int cause)
{
    if (!s_ms.active || s_ms.internal || s_ms.closing) {
        return;
    }
    s_ms.closing = true;
    /* a pending shadow reset stays pending past the resolve: the volumes'
     * pass takes it as its stencil clear, as without MSAA (issue 182) */
    const uint32_t sc = s_stencil.colorTex, sd = s_stencil.depthTex;
    s_stencil.colorTex = s_stencil.depthTex = 0;
    endPass(r); /* the run, the pass, a pending clear: still into SCENE_MS */
    s_stencil.colorTex = sc;
    s_stencil.depthTex = sd;
    s_ms.active = false;
    s_ms.ended = true;
    RdTargetRec *ts = rd__target_rec(RD_TARGET_SCENE + 1);
    if (!ts || ts->color.id != s_ms.sceneColor || ts->depth.id != s_ms.sceneDepth) {
        s_ms.closing = false;
        return;
    }
    s_ms.internal = true;
    g_rdPerf.msaaCloseAt = rd__msaa_close_note(cause);
    const bool rule = s_ms.colorLive && s_ms.depthLive && g_rd.fs[RD_FS_MSAA_RESOLVE].id;
    rd__perf_pass(s_cl, RD_PERF_PASS_MSAA, RD_TARGET_SCENE + 1u, ts->tw, ts->th, RD_PERF_POST_MSAA);
    rd__perf_post(s_cl, RD_PERF_POST_MSAA); /* the resolves' GPU time */
    /* the rule's pass, or (its pipeline or group not made: rd__msaa_resolve
     * logs it once and records nothing) the colour resolve and the depth
     * resolve */
    if (!rule ||
        !rd__msaa_resolve(s_cl, ts, s_ms.color, &s_ms.colorState, s_ms.depth, &s_ms.depthState,
                          s_ms.samples, s_ms.hasClear, s_ms.clearDepth)) {
        if (s_ms.colorLive) {
            rd__transition(s_cl, s_ms.color, &s_ms.colorState, RHI_STATE_COPY_SRC);
            rd__transition(s_cl, ts->color, &ts->colorState, RHI_STATE_COPY_DST);
            rhi_cmd_resolve_color(s_cl, s_ms.color, ts->color);
        }
        if (s_ms.depthLive) {
            rd__transition(s_cl, s_ms.depth, &s_ms.depthState, RHI_STATE_SHADER_READ);
            rd__transition(s_cl, ts->depth, &ts->depthState, RHI_STATE_DEPTH_WRITE);
            RhiRenderPassDesc p;
            memset(&p, 0, sizeof(p));
            p.depth.texture = ts->depth;
            p.depth.depthLoad = RHI_LOAD_LOAD; /* every texel is written; the stencil kept */
            p.depth.stencilLoad = RHI_LOAD_LOAD;
            p.width = ts->tw;
            p.height = ts->th;
            rhi_cmd_begin_render_pass(s_cl, &p);
            setViewport(ts->tw, ts->th);
            msaaFullscreen(RD_FS_DEPTH_RESOLVE, RHI_FMT_UNKNOWN, s_ms.depth, RHI_ASPECT_DEPTH,
                           ts->tw, ts->th);
            rhi_cmd_end_render_pass(s_cl);
        }
    }
    rd__perf_post(s_cl, r ? r->perfPost : -1);
    s_ms.internal = false;
    s_ms.closing = false;
    g_rdPerf.msaaResolves++;
}

/* beginPass's attachments for a pass into SCENE_MS: the pair in its
 * attachment states, an attachment the epoch has not drawn and the pass
 * loads first spread from SCENE (msaaUpsample) */
static void msaaAttach(RdTargetRec *c, RdTargetRec *d, RhiLoadOp colorLoad, RhiLoadOp depthLoad,
                       float clearDepth, RhiTexture *colorTex, RhiTexture *depthTex)
{
    if (!s_ms.active) {
        /* the epoch opens: SCENE's textures in their attachment states, so
         * any later read transitions them, which closes it (rd__transition) */
        s_ms.internal = true;
        rd__transition(s_cl, c->color, &c->colorState, RHI_STATE_RENDER_TARGET);
        RdTargetRec *ts = rd__target_rec(RD_TARGET_SCENE + 1);
        if (ts && ts->depth.id) {
            rd__transition(s_cl, ts->depth, &ts->depthState, RHI_STATE_DEPTH_WRITE);
        }
        s_ms.internal = false;
        s_ms.active = true;
        s_ms.colorLive = s_ms.depthLive = s_ms.hasClear = false;
    }
    if (!s_ms.colorLive && colorLoad == RHI_LOAD_LOAD) {
        msaaUpsample(c, 0);
    }
    s_ms.colorLive = true;
    rd__transition(s_cl, s_ms.color, &s_ms.colorState, RHI_STATE_RENDER_TARGET);
    *colorTex = s_ms.color;
    if (d) {
        if (!s_ms.depthLive && depthLoad == RHI_LOAD_LOAD) {
            msaaUpsample(d, 1);
        }
        s_ms.depthLive = true;
        if (depthLoad == RHI_LOAD_CLEAR) {
            /* the whole depth cleared: the resolve's "uncovered" (the last
             * clear's value, as the hardware stores it: a float) */
            s_ms.hasClear = true;
            s_ms.clearDepth = clearDepth;
        }
        rd__transition(s_cl, s_ms.depth, &s_ms.depthState, RHI_STATE_DEPTH_WRITE);
        *depthTex = s_ms.depth;
    }
}

/* doScreen: inside the epoch, a sprite command whose corners all lie on
 * whole GS pixels (after the scaled target's snapping) would leave the
 * outer half of its edge pixels' samples uncovered (its edges lie on pixel
 * centres: the half-pixel rule).  Its quads are drawn half a texel up and
 * left instead, with the origin's half texel dropped from FrameCB
 * (msaaFrame), so the edges lie on pixel boundaries and every sample of
 * the pixels the single-sampled draw covers is covered; the UVs move with
 * them, so each pixel centre keeps its attribute.  False (nothing changed)
 * for any other command. */
static bool msaaSpriteExpand(const Replay *r, const RdTargetRec *tc, uint8_t prim,
                             IcoSpriteVertex *o, uint32_t n)
{
    if (g_rd.passSamples <= 1 || prim != RD_PRIM_SPRITES || r->mirror || n == 0 || n % 6 != 0) {
        return false;
    }
    for (uint32_t i = 0; i < n; i++) {
        if ((o[i].x & 15u) != 0u || (o[i].y & 15u) != 0u) {
            return false;
        }
    }
    const float hx = 0.5f / (tc->sx > 0.0f ? tc->sx : 1.0f); /* half a texel, in GS pixels */
    const float hy = 0.5f / (tc->sy > 0.0f ? tc->sy : 1.0f);
    for (uint32_t i = 0; i < n; i += 6) {
        IcoSpriteVertex *q = &o[i]; /* q0 q1 q2 q2 q1 q3 (expand) */
        const float wx = (float)((int32_t)q[1].x - (int32_t)q[0].x) * (1.0f / 16.0f);
        const float wy = (float)((int32_t)q[2].y - (int32_t)q[0].y) * (1.0f / 16.0f);
        const float du = wx != 0.0f ? (q[1].u - q[0].u) / wx * hx : 0.0f;
        const float dv = wy != 0.0f ? (q[2].v - q[0].v) / wy * hy : 0.0f;
        for (int k = 0; k < 6; k++) {
            q[k].u -= du;
            q[k].v -= dv;
        }
    }
    return true;
}

/* ---------------------------------------------------------------- actions */

/* A clear of target t (id), its colour col and with depth its depth at GS
 * Z z.  It is not recorded yet: the next pass on the target takes it as its
 * load op (beginPass), else it is recorded as its own pass before anything
 * else touches the target (endPass, rd__transition).  The pass open now and
 * an earlier pending clear go first. */
static void pendClear(Replay *r, uint32_t id, RdTargetRec *t, const float col[4], int depth,
                      uint32_t z)
{
    r->writeSerial++;
    if (s_pend.lazy && s_pend.p.target == id && !s_pend.p.depth && !depth &&
        s_pend.colorTex == t->color.id) {
        /* overwritten whole before anything touched the target */
        s_pend.p.target = s_pend.colorTex = 0;
        rd__clear_skip_overwritten(id);
    }
    s_pend.lazy = false;
    endPass(r);
    /* inside the MSAA epoch a clear of SCENE goes to SCENE_MS (the pass
     * that takes it, beginPass): SCENE's own textures are not touched */
    if (!(s_ms.active && t->color.id == s_ms.sceneColor)) {
        /* the state of the pass that records it (beginPass): one transition */
        rd__transition(s_cl, t->color, &t->colorState,
                       rd__pass_wants_readable(t) ? RHI_STATE_RENDER_TARGET_READ
                                                  : RHI_STATE_RENDER_TARGET);
        if (depth) {
            rd__transition(s_cl, t->depth, &t->depthState,
                           depthWantsReadable(t, t) ? RHI_STATE_RENDER_TARGET_READ
                                                    : RHI_STATE_DEPTH_WRITE);
        }
    }
    s_pend.r = r;
    s_pend.p.target = id;
    s_pend.p.depth = (uint8_t)(depth != 0);
    memcpy(s_pend.p.color, col, sizeof(s_pend.p.color));
    s_pend.p.clearDepth = rd__gs_depth(z, rd__target_z_scale(id));
    s_pend.colorTex = t->color.id;
    s_pend.depthTex = depth ? t->depth.id : 0;
    rd__const_note_clear(id, t, col); /* rd_const_read.c */
}

static void doClear(Replay *r, const RdCmd *c)
{
    RdTargetRec *t = rd__target_rec(c->u[0]);
    if (!t) {
        return;
    }
    float col[4];
    for (int i = 0; i < 4; i++) {
        col[i] = t->format == RHI_FMT_RGBA8_UINT ? (float)c->b[i] : (float)c->b[i] / 255.0f;
    }
    pendClear(r, c->u[0], t, col, c->b[4] && t->withDepth, c->u[1]);
}

/* Built in a local and stored whole, so writing straight into
 * the upload ring never reads it back (the ring may be write-combined
 * device memory, where a read is an uncached bus transaction). */
static void convVtx(const RdScreenVtx *s, int uvFixed, float tw, float th, const float uvOff[2],
                    IcoSpriteVertex *out)
{
    IcoSpriteVertex v, *o = &v;
    int32_t x = s->x < 0 ? 0 : (s->x > 0xFFFF ? 0xFFFF : s->x);
    int32_t y = s->y < 0 ? 0 : (s->y > 0xFFFF ? 0xFFFF : s->y);
    o->x = (uint16_t)x;
    o->y = (uint16_t)y;
    o->z = s->z;
    memcpy(o->rgba, s->rgba, 4);
    if (uvFixed) {
        o->u = s->s * (1.0f / 16.0f);
        o->v = s->t * (1.0f / 16.0f);
    } else {
        /* STQ: the per-vertex divide; a textured triangle command with Q != 1
         * is drawn by the STQ shaders instead (doScreen), which divide per
         * pixel from the same S, T and Q */
        float q = s->q != 0.0f ? s->q : 1.0f;
        if (q != 1.0f) {
            rd__log_once(RD_ONCE_STQ, "screen prim with Q != 1 (divided per pixel when it is a "
                                      "textured triangle command, else per vertex)");
        }
        o->u = s->s / q * tw;
        o->v = s->t / q * th;
    }
    o->u += uvOff[0] * tw;
    o->v += uvOff[1] * th;
    *out = v;
}

/* Screen prims are expanded here, flipped for the mirror if
 * need be, and then copied into the ring in one go (expand reads what it
 * wrote: flat colours, the mirror's gradients) */
static IcoSpriteVertex *s_vx;

static uint32_t s_vxCap;

static IcoSpriteVertex *vxScratch(uint64_t n)
{
    if (n > s_vxCap) {
        const uint32_t cap = (uint32_t)(n < 4096 ? 4096 : n * 2);
        IcoSpriteVertex *p = realloc(s_vx, (size_t)cap * sizeof(*p));
        if (!p) {
            return NULL;
        }
        s_vx = p;
        s_vxCap = cap;
    }
    return s_vx;
}

/* Sprites on a scaled target.  The rasteriser puts GS
 * integer coordinates on the left/top edge of their s x s texel block
 * (FrameCB g_origin.zw = 0.5 / s).  A sprite's corners are snapped up to
 * whole GS pixels first (the letterbox's bars sit a quarter pixel off), so
 * it covers exactly the blocks of the pixels the GS covers, and the UVs are
 * moved by k = (s - 1) / (2s) GS pixels so that a texel's sample is taken
 * where its own centre lies in the GS pixel (the block's centre is the GS
 * pixel centre): nearest-sampled sprites then fill whole blocks with the
 * texel the GS samples, and bilinear ones interpolate between them.
 * Neither happens at scale 1 (Original). */
static float s_uvShiftX, s_uvShiftY;

/* one axis: the corners snapped up to whole GS pixels (the GS covers the
 * pixels whose integer coordinates lie in [min, max), so ceil keeps exactly
 * those), the UVs moved along, then the sample shift */
static void snapAxis(uint16_t *pa, uint16_t *pb, float *ua, float *ub, float shift)
{
    const int32_t a = *pa, b = *pb;
    if (a == b) {
        return;
    }
    const float dudp = (*ub - *ua) / ((float)(b - a) * (1.0f / 16.0f));
    const int32_t ca = (a + 15) & ~15, cb = (b + 15) & ~15;
    *ua += (float)(ca - a) * (1.0f / 16.0f) * dudp - shift * dudp;
    *ub += (float)(cb - b) * (1.0f / 16.0f) * dudp - shift * dudp;
    *pa = (uint16_t)(ca > 0xFFFF ? 0xFFF0 : ca);
    *pb = (uint16_t)(cb > 0xFFFF ? 0xFFF0 : cb);
}

static void spriteUvShift(IcoSpriteVertex *a, IcoSpriteVertex *b)
{
    if (s_uvShiftX != 0.0f) {
        snapAxis(&a->x, &b->x, &a->u, &b->u, s_uvShiftX);
    }
    if (s_uvShiftY != 0.0f) {
        snapAxis(&a->y, &b->y, &a->v, &b->v, s_uvShiftY);
    }
}

static void setUvShift(float sx, float sy)
{
    s_uvShiftX = sx > 1.0f ? (sx - 1.0f) / (2.0f * sx) : 0.0f;
    s_uvShiftY = sy > 1.0f ? (sy - 1.0f) / (2.0f * sy) : 0.0f;
}

/* The mirror mode's UI flip.  The presenter flips the whole picture
 * (rd_present.c step 2), so an RD_SPACE_UI prim drawn into SCENE or
 * DISPLAY (the targets the present shows) is flipped here about the
 * target's centre and reads normally after it.  Everything else (WORLD
 * and FULLSCREEN prims, the meshes, the posts) is drawn as recorded and
 * flips with the present.
 *
 * Exact at scale 1: a pixel p of a target w pixels wide is shown at
 * w - 1 - p.  The GS covers pixel p when x0 <= p < x1 and samples it at p;
 * reflected, pixel q = w - 1 - p would need w - 1 - x1 < q <= w - 1 - x0,
 * the open and closed ends swapped.  On the GS's 1/16 grid that is
 * w - 1 - x1 + 1/16 <= q < w - 1 - x0 + 1/16, so a triangle's x is
 * reflected as X' = C - 1 + 1/16 - X about C = 2 (ox + w / 2), which covers
 * exactly the mirrored pixels for any 12.4 edge, and the attributes taken
 * at q are then the original's at p + 1/16: each triangle's UVs are moved
 * back by a sixteenth of a pixel's worth of their x gradient (sprites and
 * quads of the layout and the font: exact UVs), and then on by
 * kMirrorUvBias where they have one, so a sample on a texel's edge stays in
 * the texel the GS takes.  Colours and Z are not
 * moved (1/16 of a pixel's step of a gradient).  Points are drawn as
 * one-pixel quads, so they follow the triangles.  Lines are reflected about
 * the pixel centre, X' = C - 1 - X.  On a scaled target "1" is one texel,
 * 1 / (sx wide) GS pixels.  The scissor is mirrored with them
 * (gsRectToTexels). */
static int mirrorUi(const Replay *r, uint8_t space)
{
    return space == RD_SPACE_UI && rd__mirror_on() &&
           (r->st.color == (uint32_t)RD_TARGET_SCENE + 1u ||
            r->st.color == (uint32_t)RD_TARGET_DISPLAY + 1u);
}

static uint16_t mirrorX(int32_t c16, float x)
{
    const float m = (float)c16 - x;
    const int32_t i = (int32_t)(m < 0.0f ? m - 0.5f : m + 0.5f);
    return (uint16_t)(i < 0 ? 0 : (i > 0xFFFF ? 0xFFFF : i));
}

/* 1/512 texel: above the float error of an interpolated UV, under the
 * GS's own steps (1/16 texel at a vertex), and not lost to a GPU's 8-bit
 * subtexel nearest (it rounds onto the edge, which is the GS's texel) */
static const float kMirrorUvBias = 1.0f / 512.0f;

static void mirrorVerts(IcoSpriteVertex *o, uint32_t n, uint8_t topo, int32_t c16, float texel16)
{
    if (topo == RD_PRIM_LINES) {
        for (uint32_t i = 0; i < n; i++) {
            o[i].x = mirrorX(c16, (float)o[i].x + texel16);
        }
        return;
    }
    for (uint32_t i = 0; i + 2 < n; i += 3) {
        IcoSpriteVertex *t = &o[i];
        const float x0 = (float)t[0].x, y0 = (float)t[0].y;
        const float ax = (float)t[1].x - x0, ay = (float)t[1].y - y0;
        const float bx = (float)t[2].x - x0, by = (float)t[2].y - y0;
        const float det = ax * by - bx * ay;
        float dudx = 0.0f, dvdx = 0.0f; /* per 1/16 GS pixel */
        if (det != 0.0f) {
            dudx = ((t[1].u - t[0].u) * by - (t[2].u - t[0].u) * ay) / det;
            dvdx = ((t[1].v - t[0].v) * by - (t[2].v - t[0].v) * ay) / det;
        }
        /* the mirrored samples run against the gradient, so a GS sample on
         * a texel's left edge (a 2x sprite's u = 0.5 + 0.5 k) can come out
         * a hair under it where the target's NDC is not exact (688 wide)
         * and the nearest texel is the one before: kMirrorUvBias moves
         * the sample that much into the texel the GS takes (floor) */
        const float bu = dudx != 0.0f ? kMirrorUvBias : 0.0f;
        const float bv = dvdx != 0.0f ? kMirrorUvBias : 0.0f;
        for (int k = 0; k < 3; k++) {
            t[k].u += bu - dudx;
            t[k].v += bv - dvdx;
            t[k].x = mirrorX(c16, (float)t[k].x + texel16 - 1.0f);
        }
    }
}

/* the reflection's C (12.4) for the bound target: 2 (ox + w / 2) GS pixels,
 * ox = 2048 - gsW / 2 as bindDraw puts the origin */
static void mirrorDraw(Replay *r, const RdTargetRec *tc, IcoSpriteVertex *o, uint32_t n,
                       uint8_t topo)
{
    const int32_t ox = 2048 - (int32_t)(r->st.gsW >> 1);
    const int32_t c16 = 32 * ox + 16 * (int32_t)tc->w;
    const float texels = tc->sx;
    mirrorVerts(o, n, topo, c16, 16.0f / (texels > 0.0f ? texels : 1.0f));
    r->mirror = 1;
}

/* Expands a screen-prim command into a triangle or line list.  Returns the
 * vertex count; *topo is RD_PRIM_TRIANGLES or RD_PRIM_LINES. */
static uint32_t expand(const RdScreenVtx *v, uint32_t n, uint8_t prim, int uvFixed, float tw,
                       float th, const float uvOff[2], IcoSpriteVertex *o, uint8_t *topo,
                       int gouraud)
{
    uint32_t k = 0;
    *topo = RD_PRIM_TRIANGLES;
    switch (prim) {
    case RD_PRIM_POINTS:
        /* one pixel: the sprite [x - 0.5, x + 0.5) covers the pixel whose
         * integer coordinate is nearest (ties to the left/top) */
        for (uint32_t i = 0; i < n; i++) {
            IcoSpriteVertex c;
            convVtx(&v[i], uvFixed, tw, th, uvOff, &c);
            IcoSpriteVertex q[4] = {c, c, c, c};
            q[0].x = q[2].x = (uint16_t)(c.x > 8 ? c.x - 8 : 0);
            q[1].x = q[3].x = (uint16_t)(c.x + 8);
            q[0].y = q[1].y = (uint16_t)(c.y > 8 ? c.y - 8 : 0);
            q[2].y = q[3].y = (uint16_t)(c.y + 8);
            o[k++] = q[0];
            o[k++] = q[1];
            o[k++] = q[2];
            o[k++] = q[2];
            o[k++] = q[1];
            o[k++] = q[3];
        }
        break;
    case RD_PRIM_LINES:
    case RD_PRIM_LINE_STRIP:
        *topo = RD_PRIM_LINES;
        for (uint32_t i = 0; i + 1 < n; i += (prim == RD_PRIM_LINES ? 2 : 1)) {
            convVtx(&v[i], uvFixed, tw, th, uvOff, &o[k++]);
            convVtx(&v[i + 1], uvFixed, tw, th, uvOff, &o[k++]);
        }
        break;
    case RD_PRIM_TRIANGLES:
        for (uint32_t i = 0; i + 2 < n; i += 3) {
            for (int j = 0; j < 3; j++) {
                convVtx(&v[i + j], uvFixed, tw, th, uvOff, &o[k++]);
            }
        }
        break;
    case RD_PRIM_TRIANGLE_STRIP:
        for (uint32_t i = 0; i + 2 < n; i++) {
            for (int j = 0; j < 3; j++) {
                convVtx(&v[i + j], uvFixed, tw, th, uvOff, &o[k++]);
            }
        }
        break;
    case RD_PRIM_TRIANGLE_FAN:
        for (uint32_t i = 1; i + 1 < n; i++) {
            convVtx(&v[0], uvFixed, tw, th, uvOff, &o[k++]);
            convVtx(&v[i], uvFixed, tw, th, uvOff, &o[k++]);
            convVtx(&v[i + 1], uvFixed, tw, th, uvOff, &o[k++]);
        }
        break;
    case RD_PRIM_SPRITES:
        /* two corners; colour and Z from the second vertex (flat) */
        for (uint32_t i = 0; i + 1 < n; i += 2) {
            IcoSpriteVertex a, b;
            convVtx(&v[i], uvFixed, tw, th, uvOff, &a);
            convVtx(&v[i + 1], uvFixed, tw, th, uvOff, &b);
            /* port UI text (RD_UV_FIXED_CONTINUOUS) is not GS content:
             * its glyph quads keep their sub-pixel edges and UVs */
            if ((s_uvShiftX != 0.0f || s_uvShiftY != 0.0f) && uvFixed != RD_UV_FIXED_CONTINUOUS) {
                spriteUvShift(&a, &b); /* a scaled target */
            }
            IcoSpriteVertex q[4] = {b, b, b, b};
            q[0].x = q[2].x = a.x;
            q[0].u = q[2].u = a.u;
            q[0].y = q[1].y = a.y;
            q[0].v = q[1].v = a.v;
            o[k++] = q[0];
            o[k++] = q[1];
            o[k++] = q[2];
            o[k++] = q[2];
            o[k++] = q[1];
            o[k++] = q[3];
        }
        break;
    default:
        break;
    }
    if (!gouraud && *topo != RD_PRIM_TRIANGLES) {
        /* flat lines (PRIM.IIP 0): the second vertex's colour */
        for (uint32_t i = 0; i + 1 < k; i += 2) {
            memcpy(o[i].rgba, o[i + 1].rgba, 4);
        }
    } else if (!gouraud && prim != RD_PRIM_SPRITES && prim != RD_PRIM_POINTS) {
        /* flat triangles: the last vertex's colour (sprites and points are
         * one colour already) */
        for (uint32_t i = 0; i + 2 < k; i += 3) {
            memcpy(o[i].rgba, o[i + 2].rgba, 4);
            memcpy(o[i + 1].rgba, o[i + 2].rgba, 4);
        }
    }
    return k;
}

static RdScratch *scratchGet(uint32_t w, uint32_t h, int which)
{
    int seen = 0;
    for (int i = 0; i < RD_SCRATCH_COUNT; i++) {
        RdScratch *s = &g_rd.scratch[i];
        if (s->tex.id && s->w == w && s->h == h && seen++ == which) {
            return s;
        }
    }
    for (int i = 0; i < RD_SCRATCH_COUNT; i++) {
        RdScratch *s = &g_rd.scratch[i];
        if (!s->tex.id) {
            s->tex = rhi_create_texture(&(RhiTextureDesc){w, h, 1, RHI_FMT_RGBA8_UINT,
                                                          RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED |
                                                              RHI_TEX_COPY_SRC | RHI_TEX_COPY_DST,
                                                          "rd exact scratch", 0});
            s->state = RHI_STATE_UNDEFINED;
            s->w = w;
            s->h = h;
            return s->tex.id ? s : NULL;
        }
    }
    /* pool full: recycle a slot of another size, never one of this size,
     * which may hold this operation's lower `which` (not every slot is of
     * this size, or the first loop would have found the which-th) */
    RdScratch *s = NULL;
    for (int i = RD_SCRATCH_COUNT - 1; i >= 0 && !s; i--) {
        if (g_rd.scratch[i].w != w || g_rd.scratch[i].h != h) {
            s = &g_rd.scratch[i];
        }
    }
    if (!s) {
        return NULL;
    }
    rhi_destroy_texture(s->tex);
    s->tex = (RhiTexture){0};
    return scratchGet(w, h, which);
}

/* the box-reduced shadow count (doShadowResolve) */
static RhiTexture s_shadowRed;

static RhiState s_shadowRedState;

static uint32_t s_shadowRedW, s_shadowRedH;

static uint32_t s_shadowRedFor; /* the count target (RdTarget id) s_shadowRed holds; 0 none */

static uint32_t s_shadowCountFor; /* the count target the last resolve wrote; 0 none */

/* Whether a draw blends by As (PRIM.ABE with C = As): its
 * texture's alpha is opacity, which the Enhanced mips must not raise. */
static int blendsByAs(const RdDrawState *d)
{
    if (!d->abe) {
        return 0;
    }
    switch (d->blend) {
    case RD_BLEND_LERP_AS:
    case RD_BLEND_LERP_AS_ALT:
    case RD_BLEND_CS_AS_ADD_CD:
    case RD_BLEND_CD_SUB_CS_AS:
    case RD_BLEND_CD_AS_ADD_CD:
        return 1;
    default:
        return 0;
    }
}

/* The alpha coverage the Enhanced mips of t keep: on (with
 * *ref) only for a texture that unblended draws alpha-test and no draw
 * blends by As.  A blended cut-out (the stair railings' lattice: ALPHA
 * 0x44, holes of alpha 0) fades out by its averaged alpha as the GS's own
 * blend would; raising that alpha turned its distant holes into an opaque
 * dark sheet. */
int rd__mip_boost(const RdTexRec *t, uint8_t *ref)
{
    *ref = t->mipRef;
    return (t->mipUse & RD_MIPUSE_TESTED) && !(t->mipUse & RD_MIPUSE_BLEND_AS);
}

/* Note what draw state d does with the alpha of t (a game
 * texture with Enhanced mips); when that changes the coverage its mips
 * should keep, t is uploaded again on the next replay (a few times per
 * texture at most: the bits only accumulate and the reference only
 * rises). */
static void noteMipUse(RdTexRec *t, const RdDrawState *d)
{
    if (t->mipLevels < 2 || t->replacement || t->gsLevels > 1 || d->tcc != RD_TCC_RGBA) {
        return; /* GS levels are uploaded as they are: no coverage to keep */
    }
    uint8_t use = t->mipUse, ref = t->mipRef;
    if (blendsByAs(d)) {
        use |= RD_MIPUSE_BLEND_AS;
    } else if (d->test.ate &&
               (d->test.afail == RD_AFAIL_KEEP || d->test.afail == RD_AFAIL_ZB_ONLY) &&
               (d->test.atst == RD_ATST_GREATER ||
                (d->test.atst == RD_ATST_GEQUAL && d->test.aref > 0))) {
        const uint8_t r = d->test.atst == RD_ATST_GEQUAL ? d->test.aref - 1 : d->test.aref;
        if (!(use & RD_MIPUSE_TESTED) || r > ref) {
            ref = r;
        }
        use |= RD_MIPUSE_TESTED;
    }
    if (use == t->mipUse && ref == t->mipRef) {
        return;
    }
    t->mipUse = use;
    t->mipRef = ref;
    uint8_t want;
    const int boost = rd__mip_boost(t, &want);
    if (boost == t->mipBuiltBoost && (!boost || want == t->mipBuiltRef)) {
        return;
    }
    rd__hold_tex_changed(t, RD_HOLD_TEX_LEVELS); /* its levels made again (rd_hold.h) */
    if (!t->dirty) {
        g_rd.texDirtyCount++;
    }
    t->dirty = 1;
    t->dirtyX0 = t->dirtyY0 = 0;
    t->dirtyX1 = t->w;
    t->dirtyY1 = t->h;
}

/* The target's snapshot texture, made on first use; false when it cannot be */
static bool snapEnsure(RdTargetRec *tc)
{
    if (!tc->snap.id) {
        /* made as the target's colour is (rd__target_create_gpu): a
         * staticBlur sprite that covers the whole target draws into it and
         * the two change places (blurSwapTarget) */
        const uint32_t usage = RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED | RHI_TEX_COPY_SRC |
                               RHI_TEX_COPY_DST | rd__dst_target_usage(tc->format, NULL) |
                               (tc->uintView ? (uint32_t)RHI_TEX_UINT_VIEW : 0u);
        tc->snap = rhi_create_texture(
            &(RhiTextureDesc){tc->tw, tc->th, 1, tc->format, usage, "rd snap", 0});
        tc->snapState = RHI_STATE_UNDEFINED;
    }
    if (!tc->snap.id) {
        rd__note_target_pressure(tc);
        return false;
    }
    return true;
}

/* The target's colour copied into its snapshot texture (created on first
 * use) at the same texels, area only: the copy ends the open pass and
 * leaves the snapshot readable.  The rest of the snapshot is older content:
 * a caller copies an area that holds every texel its draw reads (the whole
 * target, or blurSnapArea's bound for a staticBlur sprite), so no draw reads
 * a stale texel.  False when there is no snapshot texture. */
static bool takeSnap(Replay *r, RdTargetRec *tc, RhiRect area)
{
    rd__crack_fill_snap(r, tc); /* a held fill first (rd_late_pass.c) */
    endPass(r);
    if (!snapEnsure(tc)) {
        return false;
    }
    rd__perf_pass(s_cl, RD_PERF_PASS_SNAP, (uint32_t)(tc - g_rd.targets) + 1u, area.w, area.h,
                  r->perfPost);
    g_rdPerf.snapshots++;
    s_blurSnapCount++;
    rd__transition(s_cl, tc->color, &tc->colorState, RHI_STATE_COPY_SRC);
    rd__transition(s_cl, tc->snap, &tc->snapState, RHI_STATE_COPY_DST);
    rhi_cmd_checkpoint(s_cl, passPush(RD_PASSK_SNAP, (uint32_t)(tc - g_rd.targets) + 1u, tc->tw,
                                      tc->th, 0, area.w, area.h, 0, r->perfPost));
    copyCmd(s_cl, tc->color, area, tc->snap, area.x, area.y);
    rd__transition(s_cl, tc->snap, &tc->snapState, RHI_STATE_SHADER_READ);
    return true;
}

/* The texture a draw samples, after any state change it needs.  Returns the
 * RhiTexture and its size and TEXFMT; dummy when untextured. */
static RhiTexture resolveTexture(Replay *r, RdTargetRec *drawTarget, uint32_t drawTargetId,
                                 uint32_t *w, uint32_t *h, uint32_t *fmt, int *textured,
                                 int *mipmapped)
{
    *textured = 0;
    *mipmapped = 0;
    *w = *h = 1;
    *fmt = 0;
    if (!r->st.ds.texEnabled) {
        return g_rd.dummy;
    }
    RdTexRec *t = rd__tex_rec(r->st.tex);
    if (!t) {
        rd__log_once(RD_ONCE_BAD_TEX, "draw with a destroyed or unknown texture: untextured");
        return g_rd.dummy;
    }
    *fmt = t->src;
    if (t->kind == RD_TEXKIND_IMAGE) {
        if (!t->rhi.id || t->state != RHI_STATE_SHADER_READ) {
            return g_rd.dummy;
        }
        *w = t->w;
        *h = t->h;
        *textured = 1;
        *mipmapped = t->mipLevels > 1;
        noteMipUse(t, &r->st.ds);
        return t->rhi;
    }
    RdTargetRec *src = rd__target_rec(t->target);
    if (!src) {
        return g_rd.dummy;
    }
    if (t->view == RD_VIEW_DEPTH) {
        /* only RD_POST_FOG reads a depth view (doFog, through
         * its LUT); a draw that finds the view still bound (the fog's TEX0
         * leaking, as on the GS) samples nothing */
        rd__log_once(RD_ONCE_DEPTH_VIEW, "a draw samples a depth view outside the fog: untextured");
        return g_rd.dummy;
    }
    *w = src->w;
    *h = src->h;
    *textured = 1;
    rd__block_read(src);
    if (s_shadowRedFor && t->target == s_shadowRedFor && s_shadowRed.id &&
        t->target != drawTargetId) {
        return s_shadowRed; /* the shadow count at the GS size */
    }
    const RhiTexture fine = rd__shadow_fine(t->target, drawTargetId); /* rd_shadowres.c */
    if (fine.id) {
        return fine;
    }
    if (t->target == drawTargetId && src == drawTarget) {
        /* the GS reads the buffer it is drawing into: sample a copy, whole
         * (the sampler, the mip choice and a perspective STQ leave the
         * texels it reads unbounded here) */
        if (!takeSnap(r, src, (RhiRect){0, 0, src->tw, src->th})) {
            *textured = 0;
            *w = *h = 1;
            return g_rd.dummy; /* no snapshot texture: untextured */
        }
        return src->snap;
    }
    if (src->colorState != RHI_STATE_SHADER_READ) {
        endPassFor(r, src->color.id);
        rd__transition(s_cl, src->color, &src->colorState, RHI_STATE_SHADER_READ);
    }
    return src->color;
}

/* The target the draw samples when it is a Full pixel crop of the frame
 * and tex its colour or its snapshot (the texture resolveTexture gave), else
 * NULL (an image, the shadow count's GS-size reduction, an uncropped
 * target) */
static const RdTargetRec *texCropOf(const Replay *r, RhiTexture tex)
{
    const RdTexRec *t = r->st.ds.texEnabled ? rd__tex_rec(r->st.tex) : NULL;
    if (!t || t->kind != RD_TEXKIND_TARGET || t->view == RD_VIEW_DEPTH || !tex.id) {
        return NULL;
    }
    const RdTargetRec *src = rd__target_rec(t->target);
    if (!src || !(src->ox > 0.0f) || (tex.id != src->color.id && tex.id != src->snap.id)) {
        return NULL;
    }
    return src;
}

/* TEST.DATE: the R8 snapshot (rd_date_cut.c rd__date_snapshot) */
static RhiTexture dateSnapshot(Replay *r, RdTargetRec *tc, uint32_t tcId, const RhiRect *area)
{
    return rd__date_snapshot(r, tc, tcId, area, s_ms.active && !s_ms.internal, s_ms.ended);
}

/* ------------------------------------------------------- scale and frame
 * A target's texture is tw x th texels for its w x h GS pixels (sx, sy
 * texels per pixel; 1 in Original).  FrameCB keeps the GS size (g_target),
 * so every vertex lands where it did and the viewport, the scissor and the
 * copies are what scale; g_z.yz carries the scale for the shaders that
 * address a target by texel (fx_sprite_ps, fog_lut_ps).
 *
 * The native frame: the scene-class targets are as wide in GS pixels as the
 * display aspect asks (gsW, GsBase.c gsFrame.w; 512 at 4:3), the origin
 * 2048 - gsW / 2, and nothing is squeezed or stretched: a world draw, a UI
 * prim and a full-screen pass are each drawn at the GS X the game gave
 * (the 2D layer's 640 grid lands on the frame's centre 2048 -+ 256; the
 * game draws a full-frame item at the frame's width).  The only aspect term
 * left is the region scale of the PS2's 4:3 window test (rd__region_scale). */

static int32_t floorDiv16(int32_t v)
{
    return v >= 0 ? v / 16 : -((-v + 15) / 16);
}

/* A target of the native frame's GS size (SCENE, WORK2, AURA_WORK, the
 * shadow count, a render-to-texture block the game sizes as the frame). */
static int frameSized(const RdTargetRec *tc)
{
    return tc->w == g_rd.gsW && tc->h == g_rd.gsH;
}

float rd__region_scale(const RdTargetRec *tc)
{
    if (!tc || g_rd.gsW == ICO_FRAME_BASE_W || g_rd.gsW == 0 || !frameSized(tc)) {
        return 1.0f;
    }
    return (float)ICO_FRAME_BASE_W / (float)g_rd.gsW;
}

/* GS pixels to texels, and the scissor in texels: rd_pass_area.c
 * (rd__gs_rect_texels, rd__scissor_texels; rd__screen_area is there too) */
#define gsRectToTexels rd__gs_rect_texels
#define scissorTexels rd__scissor_texels

/* the scissor of the draw being bound, in texels */
static bool scissorRect(const Replay *r, const RdTargetRec *tc, RhiRect *sc)
{
    return scissorTexels(tc, &r->st, r->mirror, sc);
}

static bool rectMeet(RhiRect a, RhiRect b, RhiRect *out)
{
    const int64_t x0 = a.x > b.x ? a.x : b.x, y0 = a.y > b.y ? a.y : b.y;
    const int64_t ax1 = (int64_t)a.x + a.w, bx1 = (int64_t)b.x + b.w;
    const int64_t ay1 = (int64_t)a.y + a.h, by1 = (int64_t)b.y + b.h;
    const int64_t x1 = ax1 < bx1 ? ax1 : bx1, y1 = ay1 < by1 ? ay1 : by1;
    if (x1 <= x0 || y1 <= y0) {
        return false;
    }
    *out = (RhiRect){(int32_t)x0, (int32_t)y0, (uint32_t)(x1 - x0), (uint32_t)(y1 - y0)};
    return true;
}

static bool rectHolds(RhiRect outer, RhiRect inner)
{
    return inner.x >= outer.x && inner.y >= outer.y &&
           (int64_t)inner.x + inner.w <= (int64_t)outer.x + outer.w &&
           (int64_t)inner.y + inner.h <= (int64_t)outer.y + outer.h;
}

bool rd__date_retake(uint32_t heldFor, uint32_t heldSerial, const RhiRect *held, uint32_t tcId,
                     uint32_t serial, const RhiRect *want, uint32_t tw, uint32_t th, RhiRect *take)
{
    const RhiRect whole = {0, 0, tw, th};
    RhiRect need = whole;
    if (want && !rectMeet(*want, whole, &need)) {
        need = whole;
    }
    if (heldFor == tcId && heldSerial == serial) {
        if (held && rectHolds(*held, need)) {
            return false;
        }
        /* nothing changed the target's alpha since the snapshot: what it
         * holds is still right, and the whole target ends the retakes */
        *take = whole;
        return true;
    }
    *take = need;
    return true;
}

/* The reduction's border open: Full pixel on, or off in the game on a
 * cropped frame (rd_present.c rd__frame_cropped: 16:9 and the other aspects
 * whose exact width is under gsW, where step 2's crop cuts the game's own
 * border away), where the presenter masks the border over the same picture
 * (RdSettings.borderMask, rd__border_mask), so the picture inside the mask
 * is Full pixel on's.  Off at 4:3 and wherever the frame is its exact width
 * (48:9), and in a zeroed RdSettings: the reduction's own scissor, the GS's
 * own DISPLAY with its border (the PS2's picture) */
static bool borderOpen(void)
{
    return g_rd.settings.fullPixel || (g_rd.settings.borderMask && rd__frame_cropped());
}

bool rd__border_open(void)
{
    return borderOpen();
}

/* Full pixel: a sprite the game tags RD_SPACE_FULLFRAME (a bar or fade that
 * spans the frame: layout_texture.c's spanning items and primary sprite,
 * the posts' rects) that ends one pixel short of the target's edge is moved
 * to the edge, so the strip the option shows beside it is not a column of
 * the picture under the bar.  "One pixel short" is the first and last pixel
 * it covers (ceil(x0), ceil(x1) - 1 in the target's pixels) within tol of
 * the target's two edges; tol is 1 and grows by one per 640 pixels of the
 * target's width (the layout bars are inset 0.75 of a 640-grid unit on the
 * right, which is more than a pixel on a wide frame).  Only the sprite's x
 * moves; its u stays, so the added pixel reads the sprite's own end texel
 * and the texture is never extrapolated.  Returns v, or a copy with the
 * bands moved (the recorded frame is never written).  Off, a space that is
 * not FULLFRAME, a target that is not frame-sized or no short band: v
 * itself.  The tag is the whole rule: nothing is detected from the pixels. */
static const RdScreenVtx *extendFullFrame(const Replay *r, const RdTargetRec *tc,
                                          const RdScreenVtx *v, uint32_t n, uint8_t prim,
                                          uint8_t space)
{
    static RdScreenVtx *s_wv;
    static uint32_t s_wvCap;
    if (!borderOpen() || !tc || !frameSized(tc) || space != RD_SPACE_FULLFRAME ||
        prim != RD_PRIM_SPRITES || n < 2) {
        return v;
    }
    const RdScreenVtx *src = v;
    const int32_t ox = 2048 - (int32_t)(r->st.gsW >> 1);
    const int32_t tol = 1 + ((int32_t)tc->w - 1) / 640;
    for (uint32_t i = 0; i + 1 < n; i += 2) {
        int32_t a = v[i].x, b = v[i + 1].x;
        if (a > b) {
            const int32_t t = a;
            a = b;
            b = t;
        }
        const int32_t first = -floorDiv16(-a) - ox;
        const int32_t last = -floorDiv16(-b) - 1 - ox;
        if (first > tol || last < (int32_t)tc->w - 1 - tol ||
            (first <= 0 && last >= (int32_t)tc->w - 1)) {
            continue;
        }
        if (src == v) {
            if (n > s_wvCap) {
                RdScreenVtx *p = realloc(s_wv, (size_t)n * sizeof(*p));
                if (!p) {
                    return v;
                }
                s_wv = p;
                s_wvCap = n;
            }
            memcpy(s_wv, v, (size_t)n * sizeof(*v));
            src = s_wv;
        }
        /* the smaller x is the left edge; the pixel 0 starts at ox * 16,
         * the one past the last at (ox + w) * 16 */
        RdScreenVtx *lo = &s_wv[i], *hi = &s_wv[i + 1];
        if (lo->x > hi->x) {
            RdScreenVtx *t = lo;
            lo = hi;
            hi = t;
        }
        if (first > 0) {
            lo->x = ox * 16;
        }
        if (last < (int32_t)tc->w - 1) {
            hi->x = (ox + (int32_t)tc->w) * 16;
        }
    }
    return src;
}

/* Whether a screen prim is a screen-space pass rather than geometry: a
 * sprite whose texture is a render target (the shadow pass's and the
 * softening's composites into SCENE, the reduction's fallback sprite), or a
 * sprite the game marks full-screen (the fog's fogOffsetA sheet, rd_post.c's
 * passes).  Such a sprite maps target texels onto screen pixels one for
 * one, or covers the whole target, so it keeps the offset its target was
 * recorded with (sceneKeepsHalf).  Triangles and lines that sample a target
 * are geometry and take the half pixel. */
static int screenCopy(const Replay *r, const DrawSetup *ds, uint8_t prim, uint8_t space)
{
    if (prim != RD_PRIM_SPRITES) {
        return 0;
    }
    if (space == RD_SPACE_FULLFRAME) {
        return 1;
    }
    if (!ds->textured || !r->st.ds.texEnabled) {
        return 0;
    }
    const RdTexRec *t = rd__tex_rec(r->st.tex);
    return t && t->kind == RD_TEXKIND_TARGET;
}

/* The draw offset a draw is positioned with (RD_TARGET_OFFSET,
 * RD_TARGET_HALF_Y): the target's, without the half pixel sceneKeepsHalf
 * added when the draw is a screen-space pass (DrawSetup.screenCopy). */
static uint32_t drawOffset(const Replay *r, const DrawSetup *ds)
{
    if (r->halfAdded && ds->screenCopy) {
        return r->st.useOffset & ~(uint32_t)RD_TARGET_HALF_Y;
    }
    return r->st.useOffset;
}

/* Texture packs: a replacement's UVs are normalised by the GS size of the
 * texture it replaces (RdTexRec.uvW/uvH), not by its own: the game's UVs
 * address the original's texels, and a 4x replacement covers the same
 * place.  The only use of uvW/uvH: everything else (levels, uploads,
 * readbacks) is the replacement's own size. */
static void replacementUv(uint32_t tex, DrawSetup *ds)
{
    const RdTexRec *t = ds->textured ? rd__tex_rec(tex) : NULL;
    if (!t || t->kind != RD_TEXKIND_IMAGE || !t->replacement || ds->tex.id != t->rhi.id) {
        return;
    }
    ds->replacement = 1;
    if (t->uvW && t->uvH) {
        ds->tw = t->uvW;
        ds->th = t->uvH;
    }
}

/* The GS levels the draw's texture has on the device (RdTexRec.gsLevels,
 * uploaded: mipLevels), 0 for every other texture.  A pack replacement
 * keeps the pack's own levels and its sampling (texSampler), whatever the
 * TIM2 it replaces had. */
static int drawGsLevels(const Replay *r, const DrawSetup *ds)
{
    const RdTexRec *t = ds->textured && r->st.ds.texEnabled ? rd__tex_rec(r->st.tex) : NULL;
    if (!t || t->kind != RD_TEXKIND_IMAGE || t->replacement || ds->tex.id != t->rhi.id ||
        t->mipLevels < 2) {
        return 0;
    }
    if (t->gsLevels < 2) {
        /* the Original preset: a texture whose TIM2 levels are reductions of
         * its base (RdTexRec.gsLevels 0) at the GS's level too, over the
         * chain built from the base (rd_upload.c texLevels).  PCSX2 draws the title's
         * castle (TEX1 MXL 1 to 3, K -10.3 to -11.9) at levels 1 to 3, where
         * level 0 had every brick sharp */
        return g_rd.settings.preset == RD_PRESET_ORIGINAL && rd_tex1_mipmapped(r->st.tex1Lod)
                   ? t->mipLevels
                   : 0;
    }
    return t->mipLevels < t->gsLevels ? t->mipLevels : t->gsLevels;
}

/* DATE through the stencil bit for a draw into tc with the depth of td
 * (RdProfile.dateStencil; docs/port/RENDER.md, "The replay"): the target
 * made for DATE's local read (rd_core.c: RGBA8 of the scene class), a
 * depth of its size bound (the bit lives in its stencil, which then covers
 * every texel of the draw), the setup's pipelines, no MSAA epoch open or
 * able to open (SCENE_MS is no readable target) and no exact blend's
 * storage pass (no colour attachment to read).  Otherwise the R8 snapshot */
static bool dateStencilFor(const RdTargetRec *tc, const RdTargetRec *td)
{
    if (!g_rd.profile.dateStencil || !td || !g_rd.layoutLocal.id ||
        !(tc->dstUsage & RD_DST_USAGE_LOCAL_DATE) || tc->format != RHI_FMT_RGBA8_UNORM ||
        td->tw != tc->tw || td->th != tc->th || s_ms.active || (s_ms.want > 1u && !s_ms.ended) ||
        g_rd.dstMode == RD_BLEND_EXACT_STORAGE) {
        return false;
    }
    const RdPipeKeyInt kc = rd__date_setup_key(RD_STENCIL_DATE_CLEAR, tc->format);
    const RdPipeKeyInt ks = rd__date_setup_key(RD_STENCIL_DATE_SET, tc->format);
    const bool made = rd__get_pipeline(&kc).id != 0 && rd__get_pipeline(&ks).id != 0;
    /* gathering (rd__pipeline_gather): the keys are only named, so the
     * draw's twins are named too */
    return made || rd__pipeline_gathering();
}

/* The target, the DATE snapshot and the texture (each may end the open
 * pass: they run before the draw's pass begins).  dateArea: the texels the
 * draw can touch, for the DATE snapshot (NULL: the whole target).
 * dateStencil: the caller draws its passes through expandPasses and
 * bindDrawEx (doScreen, the VU draws), so DATE may take the stencil bit
 * instead of the snapshot (dateStencilFor; r->dateStNow) */
static bool prepareDrawEx(Replay *r, DrawSetup *ds, const RhiRect *dateArea, bool dateStencil)
{
    memset(ds, 0, sizeof(*ds));
    r->mirror = 0; /* likewise */
    r->dateStNow = 0;
    r->tileNow = 0;     /* rd_shadow_tile.c */
    r->snapTileNow = 0; /* rd_snap_tile.c */
    ds->tc = rd__target_rec(r->st.color);
    if (!ds->tc || !ds->tc->color.id) {
        return false;
    }
    RdTargetRec *td = rd__target_rec(r->st.depth);
    if (td && !td->withDepth) {
        td = NULL;
    }
    ds->dateTex = g_rd.dummy;
    r->dateDstNow = 0;
    if (r->st.ds.test.date != RD_DATE_OFF) {
        if (dateStencil && rd__uber_date(ds->tc, s_ms.active || (s_ms.want > 1u && !s_ms.ended))) {
            r->dateDstNow = 1; /* rd_uber.c: the shader reads the alpha */
            g_rdPerf.dateDstDraws++;
        } else if (dateStencil && dateStencilFor(ds->tc, td)) {
            ds->dateStencil = 1;
            ds->dateWantAll = dateArea == NULL;
            ds->dateWant = dateArea ? *dateArea : (RhiRect){0, 0, ds->tc->tw, ds->tc->th};
            r->dateStNow = 1;
        } else {
            ds->dateTex = dateSnapshot(r, ds->tc, r->st.color, dateArea);
        }
    }
    rd__date_cut_depth(r, ds, td); /* tdId, depthFmt: none in a DATE pass not using it */
    rd__late_pass_join(r, ds);     /* list 11's in the open pass without it (rd_late_pass.c) */
    rd__tail_depth_draw(r, ds);    /* the last step without SCENE's dead depth */
    rd__lamps_lowres_depth(r, ds); /* WORK2's own depth above 1x (rd_lamps.c) */
    ds->tex = resolveTexture(r, ds->tc, r->st.color, &ds->tw, &ds->th, &ds->tfmt, &ds->textured,
                             &ds->mipmapped);
    ds->texCrop = texCropOf(r, ds->tex);
    replacementUv(r->st.tex, ds);
    ds->gsLevels = rd__cost_split_gs_levels(drawGsLevels(r, ds)); /* the rc bench's list 0 rows */
    rd__fill11_draw(r, ds); /* a held crack fill's landing (rd_fill11.c) */
    return true;
}

static bool prepareDraw(Replay *r, DrawSetup *ds, const RhiRect *dateArea)
{
    return prepareDrawEx(r, ds, dateArea, false);
}

/* A texture with GS levels: the level is the shader's (DF_GS_LOD, given to
 * SampleLevel), the sampler the TEX1 filters within a level, linear between
 * levels for MMIN 3 and 5 (RD_SAMPLER_SET_MIP_LINEAR), nearest for the
 * others (RD_SAMPLER_SET_MIP_NEAREST), never the Enhanced filter's.  In the
 * Original preset (rd__gs_filter_int) always nearest between levels: the
 * shader samples each level on the GS's grid and blends the two itself
 * (ICO_DF_GS_BILINEAR_GRID), or loads the texels (the TEXA entries). */
static RhiSampler gsLodSampler(const Replay *r, const DrawSetup *ds);

/* Full pixel: a draw that samples a render target (a screen-space lookup,
 * such as the mirror floors' copy of the scene and the reflections) clamps
 * at the target's edges.  The game leaves those draws on REPEAT, and at the
 * frame's outer columns the lookup wraps to the far side of the picture,
 * which the PS2's black border hid; with the border open it showed as a
 * strip of the far edge's colour.  Image textures keep their wrap, and so
 * does a screen prim reading a block smaller than the frame
 * (rd__block_keeps_repeat: the puddle's ripples, issue 106). */
static RdWrap drawWrap(const Replay *r, const DrawSetup *ds, RdWrap w)
{
    if (w == RD_WRAP_CLAMP || !borderOpen() || !ds->textured || !r->st.ds.texEnabled) {
        return w;
    }
    const RdTexRec *t = rd__tex_rec(r->st.tex);
    if (!t || t->kind != RD_TEXKIND_TARGET) {
        return w;
    }
    return ds->screenPrim && rd__block_keeps_repeat(rd__target_rec(t->target)) ? w : RD_WRAP_CLAMP;
}

/* FrameCB of the draw (r->frameBG), made again when the target, the frame
 * size, the offset, the pass or the camera's picture changed since the last
 * draw */
static void frameRefresh(Replay *r, const DrawSetup *ds)
{
    const RdTargetRec *tc = ds->tc;
    const uint32_t useOffset = drawOffset(r, ds);
    const uint32_t fk[6] = {r->st.color, r->st.gsW,     r->st.gsH,
                            useOffset,   r->passSerial, r->picture};
    if (memcmp(fk, r->frameKey, sizeof(fk)) != 0) {
        /* XYOFFSET = (2048 - w/2, 2048 - h/2), w the native frame's width
         * (+ the preset's field offset when useOffset; zero in Original) */
        float ox = 2048.0f - (float)(r->st.gsW >> 1);
        float oy = 2048.0f - (float)(r->st.gsH >> 1);
        if (useOffset & RD_TARGET_HALF_Y) {
            oy += 0.5f; /* the flip's sceGsSetHalfOffset */
        }
        s_framePicture = r->picture;
        s_framePictureFrameH = r->st.gsH;
        r->frameBG = frameGroupOf(tc, ox, oy, rd__target_z_scale(ds->tdId));
        s_framePicture = s_framePictureFrameH = 0;
        memcpy(r->frameKey, fk, sizeof(fk));
    }
}

RdUniform rd__replay_vu_frame(const RdStateBlock *st, uint32_t picture)
{
    /* frameRefresh's FrameCB for a VU draw (no screen copy: the target's
     * own offset) under the state st, prepareDraw's target and depth */
    const RdTargetRec *tc = rd__target_rec(st->color);
    if (!tc || !tc->color.id) {
        return (RdUniform){{0}, 0};
    }
    const RdTargetRec *td = rd__target_rec(st->depth);
    const uint32_t tdId = td && td->withDepth ? st->depth : 0u;
    const float ox = 2048.0f - (float)(st->gsW >> 1);
    float oy = 2048.0f - (float)(st->gsH >> 1);
    if (st->useOffset & RD_TARGET_HALF_Y) {
        oy += 0.5f;
    }
    s_framePicture = picture;
    s_framePictureFrameH = st->gsH;
    const RdUniform u = frameGroupOf(tc, ox, oy, rd__target_z_scale(tdId));
    s_framePicture = s_framePictureFrameH = 0;
    return u;
}

/* The scissor, the pass and FrameCB; returns the texture group, id 0 when
 * the scissor leaves nothing to draw.  With scOut the scissor is returned
 * (doScreen sets it when it draws) instead of set, and the sampler's id
 * with it. */
/* the colour a swap just made the target's (blurSwapTarget), until the
 * next bind: the pass begun for the sprite that covers it loads nothing
 * (its colour DONT_CARE, the swapped texture's old bytes never read); 0
 * none.  ICO_RD_SWAP_LOAD=1 (the tests' A/B, no config key) loads it as
 * before; the passes it cut since rd_init: rd__swap_loads_cut */
static uint32_t s_swapFresh;
static uint64_t s_swapLoadsCut;

static bool swapLoadCut(void)
{
    static int s_on = -1;
    if (s_on < 0) {
        const char *e = getenv("ICO_RD_SWAP_LOAD");
        s_on = !(e && strcmp(e, "1") == 0);
    }
    return s_on == 1;
}

uint64_t rd__swap_loads_cut(void)
{
    return s_swapLoadsCut;
}

static RhiBindGroup bindDrawEx(Replay *r, const DrawSetup *ds, RhiRect *scOut, uint32_t *smpOut,
                               bool keepStorage)
{
    const uint32_t fresh = s_swapFresh;
    s_swapFresh = 0; /* the next pass after a swap alone */
    RdTargetRec *tc = ds->tc;
    /* scissor (SCISSOR_1, inclusive) clipped to the target, in texels */
    RhiRect sc;
    if (!scissorRect(r, tc, &sc)) {
        return (RhiBindGroup){0};
    }
    RhiSampler smp =
        ds->gsLevels
            ? gsLodSampler(r, ds)
            : texSampler((RdFilter)r->st.ds.magFilter, (RdFilter)r->st.ds.minFilter,
                         drawWrap(r, ds, (RdWrap)r->st.ds.wrap.s),
                         drawWrap(r, ds, (RdWrap)r->st.ds.wrap.t), ds->mipmapped, ds->replacement);
    RhiBindGroup g2 = rd__tex_group_date(ds->tex, smp, ds->dateTex);

    /* a storage pass (the exact blend) stays open for the callers that
     * choose the pass kind per draw (keepStorage: doScreen, the VU draws,
     * the fog); every other draw needs the colour attachment */
    if (!r->passOpen || r->passColor != r->st.color || r->passDepth != ds->tdId ||
        (r->passStorage && !keepStorage) || (ds->dateStencil && !r->passReadable) ||
        rd__fog_ro_breaks(r, ds)) {
        rd__last_store_arm(r->st.color, ds->tdId); /* a draw's own pass (rd_pass_cut.c) */
        /* the first draw after a swap writes every texel (blurSwapTarget):
         * its colour need not be loaded, outside the MSAA epoch */
        const RhiLoadOp cl0 =
            fresh && fresh == tc->color.id && ds->screenCopy && s_ms.want <= 1u && swapLoadCut()
                ? RHI_LOAD_DONT_CARE
                : RHI_LOAD_LOAD;
        s_swapLoadsCut += cl0 == RHI_LOAD_DONT_CARE;
        beginPass(r, tc, ds->tdId ? rd__target_rec(ds->tdId) : NULL, r->st.color, ds->tdId, cl0,
                  NULL, RHI_LOAD_LOAD, 0.0f, false);
        rd__last_store_arm(0, 0);
    }
    if (ds->dateStencil &&
        !(ds->shadowTile ? rd__shadow_tile_take(r, ds) : rd__replay_date_take(r, ds))) {
        return (RhiBindGroup){0}; /* the bit could not be written: nothing drawn */
    }
    if (ds->snapTile && !rd__snap_tile_take(r, ds)) {
        r->snapTileNow = 0; /* drawn whole: its passes keep no stencil test */
    }
    frameRefresh(r, ds);
    if (scOut) {
        *scOut = sc;
        *smpOut = smp.id;
    } else {
        r->sc = sc;
        rhi_cmd_set_scissor(s_cl, &sc);
    }
    return g2;
}

static RhiBindGroup bindDraw(Replay *r, const DrawSetup *ds)
{
    return bindDrawEx(r, ds, NULL, NULL, false);
}

/* bindDraw for a draw that picks its pass kind per pass (dstPassMode) */
static RhiBindGroup bindDrawKeep(Replay *r, const DrawSetup *ds)
{
    return bindDrawEx(r, ds, NULL, NULL, true);
}

/* ------------------------------------------------- the exact blend's passes
 * rd_dst_read.c.  The destination-read mode a draw into the open pass takes:
 * the one in force, on a single-sampled RGBA8 target made for it, and for
 * the attachment read a pass begun readable; RD_BLEND_EXACT_OFF otherwise
 * (the fixed-function blend). */
static int dstModeFor(const Replay *r)
{
    const int m = g_rd.dstMode;
    if (m == RD_BLEND_EXACT_OFF || !r->passOpen || g_rd.passSamples > 1) {
        return RD_BLEND_EXACT_OFF;
    }
    const RdTargetRec *tc = rd__target_rec(r->passColor);
    if (!tc || tc->format != RHI_FMT_RGBA8_UNORM) {
        return RD_BLEND_EXACT_OFF;
    }
    if (m == RD_BLEND_EXACT_ATTACHMENT) {
        return r->passReadable ? m : RD_BLEND_EXACT_OFF;
    }
    return (tc->dstUsage & 1u) ? m : RD_BLEND_EXACT_OFF;
}

/* The planned passes as drawn into the open pass: the exact blend's images
 * (rd__expand_dst), then the two-pass fallback's (rd__expand_no_dual); at
 * most 4 for a plan of 2 (each pass becomes at most two).  merge: the open
 * pass is a storage pass and the storage pass merge is on (expandPasses):
 * a pass rd__dst_merge_ok takes is drawn through the destination-read
 * shader in it (rd__dst_merge) instead of in a pass with the colour
 * attached. */
static int expandPassesMode(const RdDrawPass *in, int n, int mode, bool merge, RdDrawPass out[8])
{
    if (mode == RD_BLEND_EXACT_OFF && g_rd.dstMode != RD_BLEND_EXACT_OFF) {
        for (int i = 0; i < n; i++) {
            if (in[i].dstWant) {
                rd__log_once(RD_ONCE_DST_FIXED,
                             "blend: a draw in the MSAA epoch or on a target of another format "
                             "keeps the fixed-function blend");
            }
        }
    }
    RdDrawPass dx[4];
    int m = 0;
    for (int i = 0; i < n && i < 2; i++) {
        if (merge && mode == RD_BLEND_EXACT_STORAGE && rd__dst_merge_ok(&in[i])) {
            out[m++] = rd__dst_merge(&in[i]); /* no second pass: blending off */
            continue;
        }
        const int nd = rd__expand_dst(&in[i], 1, mode, dx);
        m += rd__expand_no_dual(dx, nd, out + m);
    }
    return m;
}

static int expandPasses(const Replay *r, const RdDrawPass *in, int n, RdDrawPass out[8])
{
    const int mode = dstModeFor(r);
    const int m = expandPassesMode(
        in, n, mode, g_rd.passMerge && r->passStorage && mode == RD_BLEND_EXACT_STORAGE, out);
    if (r->dateStNow) {
        /* DATE through the stencil bit (prepareDrawEx): each pass as drawn
         * tests the bit with DF_DATE off (the exact blend's and the
         * two-pass fallback's images alike) */
        for (int i = 0; i < m; i++) {
            if (rd__date_stencil_pass(&out[i]) && r->tileNow) {
                rd__shadow_tile_test_key(&out[i].key); /* over the tile mask */
            }
        }
    }
    if (r->snapTileNow) {
        /* DATE by the snapshot over the live tiles (rd_snap_tile.c): each
         * pass as drawn tests bit 7 */
        for (int i = 0; i < m; i++) {
            rd__snap_tile_test_key(&out[i].key);
        }
    }
    return m;
}

/* The open pass as the kind a pass's key draws in: a storage pass for a
 * storage destination read, else one with the colour attached.  Begun
 * again on the same targets (loaded) when it is the other kind, the
 * scissor set again. */
static void dstPassMode(Replay *r, const RdPipeKeyInt *k)
{
    const bool storage = k->dst == RHI_DST_READ_STORAGE;
    if (!r->passOpen || (r->passStorage != 0) == storage) {
        return;
    }
    const uint32_t cid = r->passColor, did = r->passDepth;
    RdTargetRec *c = rd__target_rec(cid);
    if (!c) {
        return;
    }
    /* the draw's scissor (a screen run the switch draws first sets its own) */
    const RhiRect sc = r->sc;
    beginPass(r, c, did ? rd__target_rec(did) : NULL, cid, did, RHI_LOAD_LOAD, NULL, RHI_LOAD_LOAD,
              0.0f, storage);
    r->sc = sc;
    rhi_cmd_set_scissor(s_cl, &sc);
    g_rdPerf.dstSwitches++;
}

/* group 3 of a destination-read key: the open pass's target, as a storage
 * texture or as its input attachment; nothing for the other keys */
static void dstBind(Replay *r, const RdPipeKeyInt *k)
{
    if (rd__date_draw_stencil(k->gs.stencil)) {
        /* DATE's stencil bit (every caller draws right after) */
        rhi_cmd_set_stencil_ref(s_cl, RD_DATE_STENCIL_BIT);
        g_rdPerf.dateStencilDraws++;
    }
    if (k->gs.stencil == RD_STENCIL_TILE_TEST7) {
        /* the live tiles' bit on the snapshot path (rd_snap_tile.c) */
        rhi_cmd_set_stencil_ref(s_cl, (uint8_t)RD_TILE_STENCIL_BIT);
    }
    if (k->dst == RHI_DST_READ_NONE || !r->passOpen) {
        return;
    }
    g_rdPerf.dstDraws++; /* every caller draws right after */
    if (!r->dstGroup.id || r->dstGroupSerial != r->passSerial) {
        RdTargetRec *c = rd__target_rec(r->passColor);
        RhiBinding b;
        memset(&b, 0, sizeof(b));
        b.slot = 0;
        b.type =
            k->dst == RHI_DST_READ_STORAGE ? RHI_BIND_STORAGE_TEXTURE : RHI_BIND_INPUT_ATTACHMENT;
        b.texture = c ? c->color : (RhiTexture){0};
        r->dstGroup = bindGroup(
            k->dst == RHI_DST_READ_STORAGE ? g_rd.layoutDstStorage : g_rd.layoutDstAttach, &b, 1);
        r->dstGroupSerial = r->passSerial;
    }
    rhi_cmd_set_bind_group(s_cl, 3, r->dstGroup);
}

static RhiSampler gsLodSampler(const Replay *r, const DrawSetup *ds)
{
    const uint32_t mmin = RD_TEX1_MMIN(r->st.tex1Lod);
    const int set = (mmin == 3u || mmin == 5u) && !rd__gs_filter_int(&r->st)
                        ? RD_SAMPLER_SET_MIP_LINEAR
                        : RD_SAMPLER_SET_MIP_NEAREST;
    const int i = (r->st.ds.magFilter ? 1 : 0) | (r->st.ds.minFilter ? 2 : 0) |
                  (drawWrap(r, ds, (RdWrap)r->st.ds.wrap.s) ? 4 : 0) |
                  (drawWrap(r, ds, (RdWrap)r->st.ds.wrap.t) ? 8 : 0);
    return g_rd.samplers[set * RD_SAMPLER_COUNT + i];
}

/* DrawCB.blend[3] for a draw with GS levels: the state's TEX1 mipmap
 * fields (rd_tex1_lod) with MXL no further than the levels the texture
 * has, and none at all (level 0) when TEX1 asks for no mipmapping. */
static uint32_t gsLodWord(const Replay *r, const DrawSetup *ds)
{
    uint32_t p = r->st.tex1Lod;
    uint32_t mxl = RD_TEX1_MXL(p);
    if (!rd_tex1_mipmapped(p)) {
        mxl = 0;
    } else if (mxl > (uint32_t)ds->gsLevels - 1u) {
        mxl = (uint32_t)ds->gsLevels - 1u;
    }
    return (p & ~(7u << 3)) | (mxl << 3);
}

/* font_sheet_ps's style in DrawCB.param (the rim's weight, rimLevel,
 * fillLevel, dither), the sheet texture's at replay time, and the strip's
 * scale above the dither bit (dither | (scale - 1) << 1, shader_consts.h
 * ICO_SHEET_SCALE_MAX), so a 1x sheet's param[3] is the dither alone. */
static void sheetParam(const RdTexRec *t, float param[4])
{
    if (!t || t->kind != RD_TEXKIND_IMAGE || t->format != RD_TEXEL_SHEET) {
        return;
    }
    for (int k = 0; k < 4; k++) {
        param[k] = (float)t->sheet[k];
    }
    if (t->sheetScale > 1) {
        param[3] += (float)((t->sheetScale - 1) << 1);
    }
}

/* DrawCB for one planned pass: sprite_ps and vu_ps read the same fields. */
static void fillDrawCB(const Replay *r, const RdDrawPass *dp, const DrawSetup *ds, IcoDrawCB *cb)
{
    memset(cb, 0, sizeof(*cb));
    cb->mode[0] = dp->flags;
    if (ds->textured) {
        cb->mode[0] |= ICO_DF_TEXTURED;
        if (r->st.ds.texFn == RD_TEXFN_DECAL) {
            cb->mode[0] |= ICO_DF_DECAL;
        }
        if (r->st.ds.tcc == RD_TCC_RGBA) {
            cb->mode[0] |= ICO_DF_TCC_RGBA;
        }
    }
    cb->mode[1] = r->st.ds.texa | (ds->tfmt << 8);
    /* GS levels filtered as the GS filters (rd__gs_filter_int): per texel
     * where TEXA changes the texels first (rd__texa_per_texel: the TEXA
     * entries, and sprite_stq_ps through the same four-tap filter), else
     * the sampler on the GS's grid (common.hlsli gs_sample_gs_bilinear) */
    const int gsInt = ds->textured && ds->gsLevels && rd__gs_filter_int(&r->st);
    const int fs = dp->key.fs;
    const int stqTexa = (fs == RD_FS_SPRITE_STQ || fs == RD_FS_SPRITE_STQ_PLANES) &&
                        rd__gs_filter_int(&r->st) && rd__texa_per_texel(&r->st);
    const int perTexel =
        fs == RD_FS_SPRITE_TEXA || fs == RD_FS_VU_TEXA || fs == RD_FS_SPRITE_TEXA_PLANES || stqTexa;
    if (perTexel) {
        /* the sampler state the TEXA shaders' four-tap filter reproduces
         * (and sprite_stq_ps's, for GS levels under such a TEXA);
         * minified pixels of a texture texSampler upgrades (the Enhanced
         * trilinear or anisotropic filter) keep the sampler */
        const RdDrawState *d = &r->st.ds;
        cb->mode[0] |= (d->magFilter == RD_FILTER_LINEAR ? ICO_DF_TEXA_MAG_LINEAR : 0u) |
                       (d->minFilter == RD_FILTER_LINEAR ? ICO_DF_TEXA_MIN_LINEAR : 0u) |
                       (d->wrap.s != RD_WRAP_REPEAT ? ICO_DF_TEXA_CLAMP_S : 0u) |
                       (d->wrap.t != RD_WRAP_REPEAT ? ICO_DF_TEXA_CLAMP_T : 0u);
        if (!ds->gsLevels &&
            texSamplerUpgraded((RdFilter)d->minFilter, ds->mipmapped, ds->replacement)) {
            cb->mode[0] |= ICO_DF_TEXA_MIN_SAMPLED;
        }
    }
    if (ds->textured && ds->gsLevels) {
        cb->mode[0] |= ICO_DF_GS_LOD;
        cb->blend[3] = gsLodWord(r, ds);
    }
    if (gsInt && !perTexel) {
        static bool logged;
        cb->mode[0] |= ICO_DF_GS_BILINEAR_GRID;
        g_rdPerf.gridDraws++;
        if (!logged) {
            logged = true;
            rd__log("GS levels (Original): a texture without TEXA per texel is sampled on the "
                    "GS's 12.4 grid of each level, nearest between levels, the two levels "
                    "blended in 256ths (reported once)");
        }
    }
    if (perTexel && ds->textured) {
        g_rdPerf.texaDraws++;
    }
    if (ds->textured && !ds->replacement && r->st.ds.magFilter == RD_FILTER_NEAREST &&
        r->st.ds.minFilter == RD_FILTER_NEAREST) {
        /* nearest both ways (on the one-level sampler texSampler binds, or
         * at the GS's level): the GS's texel at a texel boundary
         * (common.hlsli gs_nearest_texel), not whichever side the
         * interpolated UV's rounding falls on, which depends on the pixel's
         * place in the target (a 4:3 column of a wide frame took other
         * texels than the 4:3 frame).  At the GS's level the shader loads
         * the texels itself (gs_sample_lod_nearest), wrapped as the sampler
         * (gsLodSampler) wraps */
        cb->mode[0] |= ICO_DF_NEAREST;
        if (ds->gsLevels) {
            cb->mode[0] |= (drawWrap(r, ds, (RdWrap)r->st.ds.wrap.s) ? ICO_DF_TEXA_CLAMP_S : 0u) |
                           (drawWrap(r, ds, (RdWrap)r->st.ds.wrap.t) ? ICO_DF_TEXA_CLAMP_T : 0u);
        }
    }
    if (rd__sprite_above1x(r, dp, ds, s_shadowRed.id)) {
        /* above 1x: the step's kernel (sprite.hlsl sprite_above1x), the
         * wrap its loads reproduce */
        cb->mode[0] |=
            ICO_DF_ABOVE1X |
            (drawWrap(r, ds, (RdWrap)r->st.ds.wrap.s) != RD_WRAP_REPEAT ? ICO_DF_TEXA_CLAMP_S
                                                                        : 0u) |
            (drawWrap(r, ds, (RdWrap)r->st.ds.wrap.t) != RD_WRAP_REPEAT ? ICO_DF_TEXA_CLAMP_T : 0u);
        cb->scale[3] = (float)ds->a1xSteps; /* the steps from the CPU, 0 the footprint's */
        g_rd.above1xDraws++;
        if (rd__aa0_pairs_due(ds->tc, ds->tfmt)) {
            cb->mode[0] |= ICO_DF_A1X_PAIRS; /* the box's x by pairs (rd_aa0_pairs.c) */
        }
        /* the quads and the fixed taps: their own entries, bound by the
           draw's form (rd_a1x_form.c, which counts them) */
    }
    cb->mode[2] = dp->modeZ;
    cb->mode[3] = dp->aref;
    /* a pass the storage pass merge draws through the destination read
     * without GS blending: Cs (rd__dst_merge) */
    cb->blend[0] = dp->csOnly ? 0x00u : rd__alpha_register(r->st.ds.blend);
    cb->blend[1] = dp->fix;
    cb->blend[2] = r->st.ds.colclamp;
    cb->tex[0] = (float)ds->tw;
    cb->tex[1] = (float)ds->th;
    cb->tex[2] = 1.0f / (float)ds->tw;
    cb->tex[3] = 1.0f / (float)ds->th;
    if (ds->texCrop) {
        /* Full pixel: a GS texel u of the target is texel u sx - ox of its
         * texture (common.hlsli gs_uv_norm) */
        cb->tex[2] = ds->texCrop->sx / (float)ds->texCrop->tw;
        cb->scale[2] = ds->texCrop->ox / (float)ds->texCrop->tw;
    }
    if (dp->key.fs == RD_FS_FONT_SHEET) {
        sheetParam(rd__tex_rec(r->st.tex), cb->param);
    }
    rd__fill_draw_cb_extra(r, dp, ds, cb); /* rd_pixel_plan.c */
}

/* Perspective-correct STQ.  A triangle command with texture
 * coordinates in STQ (not uvFixed) whose vertices all have Q > 0 and some
 * Q != 1 takes the STQ shaders: Q goes with the vertex and the pixel shader
 * divides.  qOrder gives each of expand()'s output vertices its source
 * vertex's Q (same order) and returns their count, 0 for a command that
 * keeps the per-vertex divide. */
static float *s_qv;

static uint32_t s_qvCap;

static uint32_t qOrder(const RdScreenVtx *v, uint32_t n, uint8_t prim, float **q)
{
    if (prim != RD_PRIM_TRIANGLES && prim != RD_PRIM_TRIANGLE_STRIP &&
        prim != RD_PRIM_TRIANGLE_FAN) {
        return 0;
    }
    int differs = 0;
    for (uint32_t i = 0; i < n; i++) {
        if (!(v[i].q > 0.0f) || !isfinite(v[i].q)) {
            return 0;
        }
        differs |= v[i].q != 1.0f;
    }
    if (!differs) {
        return 0;
    }
    const uint64_t cap = (uint64_t)n * 3;
    if (cap > s_qvCap) {
        float *p = realloc(s_qv, (size_t)cap * sizeof(*p));
        if (!p) {
            return 0;
        }
        s_qv = p;
        s_qvCap = (uint32_t)cap;
    }
    uint32_t k = 0;
    if (prim == RD_PRIM_TRIANGLES) {
        for (uint32_t i = 0; i + 2 < n; i += 3) {
            for (uint32_t j = 0; j < 3; j++) {
                s_qv[k++] = v[i + j].q;
            }
        }
    } else if (prim == RD_PRIM_TRIANGLE_STRIP) {
        for (uint32_t i = 0; i + 2 < n; i++) {
            for (uint32_t j = 0; j < 3; j++) {
                s_qv[k++] = v[i + j].q;
            }
        }
    } else {
        for (uint32_t i = 1; i + 1 < n; i++) {
            s_qv[k++] = v[0].q;
            s_qv[k++] = v[i].q;
            s_qv[k++] = v[i + 1].q;
        }
    }
    *q = s_qv;
    return k;
}

static void doScreenWrap(Replay *r, const RdFrame *f, const RdCmd *c);

/* the staged vertices of the open run and the STQ vertices of one command
 * (local, copied into the ring whole, as convVtx explains) */
static uint8_t *s_runVx;

static uint64_t s_runCap;

static IcoSpriteStqVertex *s_sq;

static uint32_t s_sqCap;

static bool s_screenMerge = true;

void rd__set_screen_merge(bool on)
{
    s_screenMerge = on;
}

/* the run's vertices drawn: once, or once a shadow composite's rectangle
 * scissored to it (rd_shadow_rects.c: disjoint, each pixel drawn once) */
static void runDraws(const ScreenRun *q)
{
    if (!q->nRects) {
        drawCmd(s_cl, q->count, 0, 1);
        return;
    }
    for (unsigned i = 0; i < q->nRects; i++) {
        rhi_cmd_set_scissor(s_cl, &q->rects[i]);
        drawCmd(s_cl, q->count, 0, 1);
    }
}

/* the open run's one draw */
static void flushScreenRun(Replay *r)
{
    ScreenRun *q = &r->run;
    if (!q->count) {
        return;
    }
    g_rdDrawOwner = q->ord + 1u; /* the command that opened the run draws it */
    const uint64_t bytes = (uint64_t)q->count * q->stride;
    const uint64_t off = rd__ring_alloc(bytes, 16);
    if (off != ~0ull) {
        memcpy(g_rd.ringMap[s_slot] + off, s_runVx, (size_t)bytes);
        /* the open pass is the kind the run was recorded in (doScreen
         * switches before it records a run of the other kind) */
        r->sc = q->sc;
        rhi_cmd_set_scissor(s_cl, &q->sc);
        rhi_cmd_set_vertex_buffer(s_cl, 0, g_rd.ring[s_slot], off);
        rd__set_pipeline(s_cl, q->pipe, &q->key);
        rd__bind_uniform(s_cl, 0, q->frame);
        rd__bind_uniform(s_cl, 1, rd__draw_group(&q->cb));
        rhi_cmd_set_bind_group(s_cl, 2, q->g2);
        dstBind(r, &q->key);
        runDraws(q);
        if (q->passes == 2 && q->pipe2.id) {
            /* the two-pass fallback's alpha pass over the same vertices */
            rd__set_pipeline(s_cl, q->pipe2, &q->key2);
            rd__bind_uniform(s_cl, 0, q->frame);
            rd__bind_uniform(s_cl, 1, rd__draw_group(&q->cb2));
            rhi_cmd_set_bind_group(s_cl, 2, q->g2);
            dstBind(r, &q->key2);
            runDraws(q);
        }
        if (q->nRects) {
            rhi_cmd_set_scissor(s_cl, &q->sc); /* r->sc as recorded */
            rd__shadow_rects_comp_drawn(q->nRects);
        }
        g_rdPerf.screenDraws++; /* one draw of the run, however many passes */
    }
    q->count = g_rdDrawOwner = 0;
    if (r->perfPending) {
        r->perfPending = 0;
        rd__perf_post(s_cl, r->perfPendingPost);
    }
}

/* The GPU work recorded from here on belongs to effect post (RD_PERF_POST_*,
   -1 none); with a screen-prim run open, from its draw on.  Timestamps only:
   nothing drawn changes. */
static void perfPost(Replay *r, int post)
{
    if (r->run.count) {
        r->perfPending = 1;
        r->perfPendingPost = post;
        return;
    }
    r->perfPending = 0;
    rd__perf_post(s_cl, post);
}

/* The field's half pixel on SCENE (the old bridge's sea).  The
 * frame head's draw environment carries the flip's half offset (GsBase.c
 * sceGsSetHalfOffset, RD_TARGET_HALF_Y): XYOFFSET.y + 0.5 pixel for the
 * scenery drawn first.  The shadow pass sets SCENE again with
 * gif_SetDrawEnviroment(useoffset = 1) (GifPacket.c), whose XYOFFSET is the
 * screen offset alone: the game's own register write drops the field's half
 * offset for every later list (on a PS2 in one field of two).  Two surfaces
 * drawn on either side of that write, the sea's grey layer umi (list 2,
 * writing Z) and the wave layers over it (list 5, testing it), stand half
 * a pixel apart on the screen, and on that grazing water half a pixel is
 * some 800 GS Z units, more than the 5 units between them: umi won over the
 * waves in a band that shifted with every sub-pixel step of the camera.  So
 * a SCENE target set with the screen offset (RD_TARGET_OFFSET) in lists 0
 * to 10 takes the half offset the frame head's SCENE target has: every
 * later list moves half a pixel to match the first ones.  At replay, so the
 * dumps recorded before show it too.  Targets set without the screen offset
 * (the full-target passes: the shadow maps, the aura's copies into SCENE)
 * and the UI's lists 11 and 12 keep what they recorded.
 *
 * The half pixel moves geometry only.  A screen-space copy of a render
 * target keeps the plain offset its target was recorded with (drawOffset,
 * DrawSetup.screenCopy): the fog sprite (list 4), which reads the depth
 * texel under each pixel by its UVs, and its full-screen fogOffsetA sheet;
 * the softening's composite (list 10) and the shadow pass's composite
 * (list 3), sprites that sample a target; the post sprites
 * (doBlurSpriteDraw).  Moved half a pixel, their lookups fall half a texel
 * off the target's grid: at 2x the fog's edge stood one row above the
 * geometry's, two rows at 4x.  On a PS2 these passes have no half offset
 * either.  VU draws (meshes, skinned, grids, particles),
 * shadow strips, and screen triangles and lines take the half pixel even
 * when they sample a target: their positions are projected geometry. */
static uint32_t sceneHeadHalf(const RdFrame *f)
{
    const uint32_t scene = rd_target(RD_TARGET_SCENE).id;
    const RdCmdList *l0 = &f->lists[0];
    for (uint32_t i = 0; i < l0->count; i++) {
        const RdCmd *c = &l0->cmds[i];
        if (c->type == RDC_TARGET && c->u[0] == scene) {
            return c->b[0] & RD_TARGET_HALF_Y;
        }
    }
    return 0;
}

static int sceneKeepsHalf(RdStateBlock *st, int list, uint32_t headHalf)
{
    if (headHalf && list <= 10 && st->color == rd_target(RD_TARGET_SCENE).id &&
        (st->useOffset & RD_TARGET_OFFSET) && !(st->useOffset & RD_TARGET_HALF_Y)) {
        st->useOffset |= RD_TARGET_HALF_Y;
        return 1;
    }
    return 0;
}

uint32_t rd__replay_scene_head_half(const RdFrame *f)
{
    return sceneHeadHalf(f);
}

int rd__replay_scene_keeps_half(RdStateBlock *st, int list, uint32_t headHalf)
{
    return sceneKeepsHalf(st, list, headHalf);
}

/* The effect a TARGET command's pass belongs to by its colour target: the
   screen softening's AA0 and AA1 and its composite (the pass into SCENE
   that follows them, rd_post.c AA_COMPOSITE), the aura's own targets;
   otherwise the effect the next post sprite names, or none */
static int perfTargetPost(const Replay *r, const RdCmd *c)
{
    const uint32_t col = c->u[0];
    const uint32_t aa0 = rd_target(RD_TARGET_AA0).id, aa1 = rd_target(RD_TARGET_AA1).id;
    if (col == aa0 || col == aa1 ||
        (col == rd_target(RD_TARGET_SCENE).id && (r->st.color == aa0 || r->st.color == aa1))) {
        return RD_PERF_POST_SOFTEN;
    }
    if (col == rd_target(RD_TARGET_AURA_WORK).id || col == rd_target(RD_TARGET_AURA_TAP).id ||
        col == rd_target(RD_TARGET_FEED128).id) {
        return RD_PERF_POST_AURA;
    }
    return -1;
}

/* whether a command drawing with these bindings joins the open run: the
 * same pass, prim type, vertex format, pipeline (key), FrameCB, DrawCB,
 * texture, sampler and DATE snapshot, scissor and state block, and nothing
 * but the run's own draws changed the write serial (a DATE draw after an
 * alpha write in the run retook the snapshot, which flushed the run) */
static bool joinsRun(const Replay *r, const ScreenRun *n)
{
    const ScreenRun *q = &r->run;
    return q->count && !q->nRects && !n->nRects && s_screenMerge && r->passOpen &&
           q->passSerial == r->passSerial && q->writeSerial == r->writeSerial &&
           q->prim == n->prim && q->stride == n->stride && q->pipe.id == n->pipe.id &&
           memcmp(&q->key, &n->key, sizeof(q->key)) == 0 && q->passes == n->passes &&
           memcmp(&q->key2, &n->key2, sizeof(q->key2)) == 0 &&
           q->frame.group.id == n->frame.group.id && q->frame.offset == n->frame.offset &&
           memcmp(&q->cb, &n->cb, sizeof(q->cb)) == 0 && q->g2.id == n->g2.id && q->tex == n->tex &&
           q->sampler == n->sampler && q->dateTex == n->dateTex &&
           (r->st.ds.test.date == RD_DATE_OFF ||
            (q->dateSerial == r->dateSerial && q->dateFor == r->dateFor)) &&
           memcmp(&q->sc, &n->sc, sizeof(q->sc)) == 0 && memcmp(&q->st, &r->st, sizeof(q->st)) == 0;
}

/* One planned screen pass as the device draws it
 * (rd__expand_no_dual: itself, or the two-pass fallback's colour and alpha
 * passes), count vertices from first of the bound vertex buffer; count 0
 * binds nothing.  False when no pipeline of it could be made. */
static bool drawExpanded(Replay *r, const RdDrawPass *pass, const DrawSetup *ds, RhiBindGroup g2,
                         uint32_t count, uint32_t first)
{
    RdDrawPass ex[8];
    const int ne = expandPasses(r, pass, 1, ex); /* the exact blend, the two-pass fallback */
    bool any = false;
    for (int j = 0; j < ne; j++) {
        RhiPipeline p = rd__get_pipeline(&ex[j].key);
        if (!p.id) {
            continue;
        }
        any = true;
        if (count == 0) {
            continue;
        }
        IcoDrawCB cb;
        fillDrawCB(r, &ex[j], ds, &cb);
        dstPassMode(r, &ex[j].key); /* a storage pass for a storage destination read */
        rd__set_pipeline(s_cl, p, &ex[j].key);
        rd__bind_uniform(s_cl, 0, r->frameBG);
        rd__bind_uniform(s_cl, 1, rd__draw_group(&cb));
        rhi_cmd_set_bind_group(s_cl, 2, g2);
        dstBind(r, &ex[j].key);
        drawCmd(s_cl, count, first, 1);
    }
    return any;
}

/* PRIM.AA1's edge geometry (aa1Prim, axScratch, aa1Expand) and its draws
 * under DATE (aa1DatePlan, aa1DateDraw) */
#include "rd_replay_aa1.inc"

/* The DATE snapshot only where a screen-prim command can draw: its box with
 * the full-screen, UI and mirror decisions doScreen makes after
 * prepareDraw.  False (the whole target) when the draw does not test DATE
 * or the area cannot be had. */
static bool dateAreaFor(const Replay *r, const RdCmd *c, const RdScreenVtx *v, uint32_t n,
                        RhiRect *area)
{
    const RdTargetRec *tcA = rd__target_rec(r->st.color);
    return r->st.ds.test.date != RD_DATE_OFF && tcA &&
           rd__screen_area(tcA, &r->st, v, n, mirrorUi(r, c->b[1]), r->st.aa1 && aa1Prim(c->b[0]),
                           area);
}

/* FrameCB of an expanded sprite in the MSAA epoch (msaaSpriteExpand): the
 * draw's, without the half texel */
static RdUniform msaaFrame(const Replay *r, const DrawSetup *ds)
{
    const RdTargetRec *tc = ds->tc;
    float ox = 2048.0f - (float)(r->st.gsW >> 1);
    float oy = 2048.0f - (float)(r->st.gsH >> 1);
    if (drawOffset(r, ds) & RD_TARGET_HALF_Y) {
        oy += 0.5f;
    }
    s_frameNoHalf = true;
    const RdUniform u = frameGroupOf(tc, ox, oy, rd__target_z_scale(ds->tdId));
    s_frameNoHalf = false;
    return u;
}

static void doScreen(Replay *r, const RdFrame *f, const RdCmd *c)
{
    DrawSetup ds;
    if ((g_rd.deferText && c->b[3] == RD_SCREEN_TEXT_QUADS) || rd__glow_light_skip(g_rdStoreOrd) ||
        rd__no_volume_skip(r)) {
        flushScreenRun(r); /* a skipped text item (a folded fade) ends the run */
        return;            /* the item is drawn on the output (the reduction) instead */
    }
    if (rd__wrap_applies(&r->st)) {
        flushScreenRun(r);
        if (r->st.aa1 && aa1Prim(c->b[0])) {
            rd__log_once(RD_ONCE_AA1_WRAP,
                         "PRIM.AA1 under COLCLAMP 0: drawn without edge coverage");
        }
        doScreenWrap(r, f, c); /* COLCLAMP 0 */
        return;
    }
    const uint32_t n = c->u[1];
    const RdScreenVtx *v = (const RdScreenVtx *)(f->payload + c->u[0]);
    v = rd__layer_keep_verts(r, c, v); /* a keep frame's 1:1 hold (rd_layer.c) */
    v = extendFullFrame(r, rd__target_rec(r->st.color), v, n, c->b[0], c->b[1]);
    RhiRect dateArea, sbox, dsb;
    const RhiRect *dateAt = dateAreaFor(r, c, v, n, &dateArea) ? &dateArea : NULL;
    /* a shadow composite over the volumes' box (rd_shadow_box.c) */
    const bool sb = rd__shadow_box_screen(&r->st, c, v, n, &sbox);
    if (rd__cost_split_levels_off(r->st.color)) {
        flushScreenRun(r); /* the rc bench's row: the level not drawn, its box kept */
        rd__shadow_box_drawn(&sbox, NULL);
        r->writeSerial++;
        return;
    }
    if (sb && dateAt && rectMeet(dateArea, sbox, &dsb)) {
        dateArea = dsb;
    }
    if (!prepareDrawEx(r, &ds, dateAt, true)) {
        return;
    }
    rd__shadow_tile_prepare(r, &ds, v, n); /* a composite over the tile mask */
    rd__snap_tile_prepare(r, &ds, v, n);   /* or over the live tiles on the snapshot path */
    ds.screenCopy = screenCopy(r, &ds, c->b[0], c->b[1]);
    ds.screenPrim = 1; /* drawWrap's block rule */

    /* geometry */
    setUvShift(ds.tc->sx, ds.tc->sy);
    uint8_t topo;
    IcoSpriteVertex *out = vxScratch((uint64_t)n * 6);
    if (!out) {
        return;
    }
    const uint32_t nv = expand(v, n, c->b[0], c->b[2], (float)ds.tw, (float)ds.th, r->st.uvOffset,
                               out, &topo, r->st.gouraud != 0);
    if (nv == 0) {
        return;
    }
    if (mirrorUi(r, c->b[1])) {
        mirrorDraw(r, ds.tc, out, nv, topo); /* the mirror mode's UI flip */
    }
    ds.a1xSteps = rd__a1x_sprite_steps(r, &ds, out, nv, c->b[0]); /* rd_fx_plan.c */
    /* PRIM.AA1 on a line or triangle command */
    const int aa1 = r->st.aa1 && aa1Prim(c->b[0]);
    RdDrawPass dp[2];
    int np = rd__plan_screen_draw_ex(&r->st, topo, aa1, c->b[1], ds.tc->format, ds.depthFmt, dp);
    RdAlphaRange as; /* the alpha/blend planner (rd_alpha_plan.c) */
    rd__alpha_range_of_draw(
        &r->st, &(RdAlphaSrc){RD_ALPHA_SRC_SCREEN, .f = f, .c = c, .v = v, .n = n}, &as);
    rd__plan_screen_draw_alpha(&r->st, as, dp, &np);
    if (np == 0) {
        return;
    }
    rd__tail_depth_key(&ds, dp, np); /* its dead Z writes off (rd_tail_depth.c) */
    /* the vertices the draw reads (built locally, copied into the ring
     * whole when drawn) */
    const void *vb = out;
    uint32_t stride = sizeof(IcoSpriteVertex);
    /* a textured STQ triangle command with Q != 1 draws with
     * the STQ shaders, its vertices rewritten (24 bytes each) */
    if (!aa1 && !c->b[2] && ds.textured) {
        float *qv = NULL; /* set wherever nq != 0 (qOrder) */
        const uint32_t nq = qOrder(v, n, c->b[0], &qv);
        RdDrawPass sp[2];
        int stq = nq == nv;
        memcpy(sp, dp, sizeof(sp));
        for (int i = 0; i < np && stq; i++) {
            stq = rd__stq_pass(&sp[i]);
        }
        if (stq && nv > s_sqCap) {
            IcoSpriteStqVertex *p = realloc(s_sq, (size_t)nv * 2 * sizeof(*p));
            if (!p) {
                return;
            }
            s_sq = p;
            s_sqCap = nv * 2;
        }
        if (stq) {
            memcpy(dp, sp, sizeof(sp));
            for (uint32_t i = 0; i < nv; i++) {
                s_sq[i].v = out[i];
                s_sq[i].v.u *= qv[i]; /* S and T, not divided: out holds S / Q */
                s_sq[i].v.v *= qv[i];
                s_sq[i].q = qv[i];
            }
            vb = s_sq;
            stride = sizeof(IcoSpriteStqVertex);
        }
    }
    /* the exact viewport: a triangle command's triangles with their planes
     * (rd_screen_planes.c); sprites and points keep their axis-aligned path */
    if (!aa1 && s_vpExact && topo == RD_PRIM_TRIANGLES && c->b[0] != RD_PRIM_SPRITES &&
        c->b[0] != RD_PRIM_POINTS && nv % 3 == 0 && rd__screen_planes_want(&r->st, ds.tc, dp)) {
        RdDrawPass pp[2];
        int planes = 1;
        memcpy(pp, dp, sizeof(pp));
        for (int i = 0; i < np && planes; i++) {
            planes = rd__plane_pass(&pp[i]);
        }
        const IcoSpritePlaneVertex *pv = planes ? rd__screen_planes(vb, stride, nv) : NULL;
        if (pv) {
            memcpy(dp, pp, sizeof(pp));
            vb = pv;
            stride = sizeof(IcoSpritePlaneVertex);
        }
    }
    uint32_t nDraw = nv, nFirst = nv, nPrim = 0;
    /* aa1Date: under DATE, primitive by primitive (aa1DatePlan); aa1Order:
     * DATE through the colour read, a split draw triangle by triangle
     * (aa1OrderPlan) */
    int split = 0, aa1Date = 0, aa1Order = 0;
    IcoSpriteAa1Vertex *ax = NULL;
    uint32_t *ends = NULL;
    if (aa1) {
        for (int i = 0; i < np; i++) {
            split |= topo == RD_PRIM_TRIANGLES && dp[i].key.gs.zwrite == RD_ZWRITE_ON;
            const int date = r->st.ds.test.date != RD_DATE_OFF && (dp[i].key.gs.colorMask & 8);
            aa1Date |= date && !r->dateDstNow;
            aa1Order |= date && r->dateDstNow;
        }
        aa1Order &= split; /* one draw in the command's order is the GS's already */
        ax = axScratch((uint64_t)nv * 7);
        ends = aa1Date || aa1Order ? aa1Ends(nv) : NULL;
        aa1Date = aa1Date && ends != NULL;
        aa1Order = aa1Order && ends != NULL;
        if (!ax) {
            return;
        }
        nDraw = aa1Expand(out, nv, topo, split && !aa1Date && !aa1Order, ax, &nFirst, ends, &nPrim);
        if (nDraw == 0) {
            return;
        }
        vb = ax;
        stride = sizeof(*ax);
    }
    /* the softening's decimation in two steps (rd_aa0_rows.c): its rows
     * drawn into ROWS before AA0's pass, ROWS bound at t2 for the column */
    if (vb == (const void *)out) {
        rd__aa0_rows_before(r, &ds, out, nv, c->b[0], aa1);
    }
    ScreenRun nr;
    nr.g2 = bindDrawEx(r, &ds, &nr.sc, &nr.sampler, true);
    if (!nr.g2.id) {
        return;
    }
    const RhiRect scAll = nr.sc;
    if (sb && !rectMeet(scAll, sbox, &nr.sc)) {
        nr.sc.w = nr.sc.h = 0;
    }
    rd__shadow_box_drawn(&scAll, sb ? &nr.sc : NULL);
    /* a boxed composite over its rectangles (rd_shadow_rects.c): not the
     * shadow tiles' forms, not the MSAA epoch */
    nr.nRects = 0;
    if (sb && nr.sc.w && nr.sc.h) {
        if (ds.shadowTile || ds.snapTile || g_rd.passSamples > 1u) {
            rd__shadow_rects_whole(RD_SRECT_WHY_FORM);
        } else {
            nr.nRects = (uint8_t)rd__shadow_rects_comp_scissors(ds.tc, &nr.sc, nr.rects);
        }
    }
    if (sb && nr.sc.w == 0) {
        r->writeSerial += (dp[0].key.gs.colorMask & 8) != 0; /* as the whole draw's */
        return;
    }
    /* the MSAA epoch: integer-aligned sprites cover whole pixels */
    const bool msExpand = g_rd.passSamples > 1 && vb == (const void *)out &&
                          msaaSpriteExpand(r, ds.tc, c->b[0], out, nv);
    const RdUniform frame = msExpand ? msaaFrame(r, &ds) : r->frameBG;

    /* one pass drawn whole joins a run (the AFAIL split and AA1's split
     * interior and fringes are two draws, which do not join a run: merged,
     * the second pass of one command would follow the first pass of the
     * next) */
    if (np == 1 && !aa1Date && !aa1Order && (!aa1 || nFirst == nDraw || nFirst == 0)) {
        RdDrawPass one = dp[0];
        if (aa1 && nFirst == 0) {
            /* AA1 lines: all fringe, drawn with Z write off */
            one.key.gs.zwrite = RD_ZWRITE_OFF;
        }
        /* the exact blend's pass and the two-pass fallback's colour and
         * alpha passes; a run draws its passes in one pass kind, so the
         * storage path's split (a storage colour pass and a depth pass
         * with the colour attached) draws below, as the split passes do */
        RdDrawPass ex[8];
        int ne = expandPasses(r, &one, 1, ex);
        rd__opc_take(ex, &ne);   /* a shadow composite in one pass (rd_onepass_comp.c) */
        rd__adrop_take(ex, &ne); /* or its alpha pass not drawn (rd_alpha_drop.c) */
        /* any other screen draw's pair in one pass (rd_onepass_screen.c) */
        rd__ops_take(ex, &ne, as.hi, RD_OPS_SCREEN);
        const bool runnable = ne == 1 || (ne == 2 && (ex[0].key.dst == RHI_DST_READ_STORAGE) ==
                                                         (ex[1].key.dst == RHI_DST_READ_STORAGE));
        if (!runnable) {
            if (nr.nRects) {
                rd__shadow_rects_whole(RD_SRECT_WHY_FORM); /* drawn over its box */
            }
            goto immediate;
        }
        RhiPipeline p = rd__get_pipeline(&ex[0].key);
        if (!p.id) {
            return;
        }
        /* the open pass of the kind the run draws in (a run of the other
         * kind is drawn by the switch, in its own) */
        dstPassMode(r, &ex[0].key);
        /* a switch to the storage pass began a new pass: the draw's FrameCB
         * is the one the next command of the run finds (else every run
         * under the storage blend broke after its first command) */
        frameRefresh(r, &ds);
        nr.key = ex[0].key;
        nr.count = nDraw;
        nr.stride = stride;
        nr.prim = c->b[0];
        nr.pipe = p;
        nr.frame = msExpand ? frame : r->frameBG;
        fillDrawCB(r, &ex[0], &ds, &nr.cb);
        nr.passes = (uint8_t)ne;
        memset(&nr.key2, 0, sizeof(nr.key2));
        memset(&nr.cb2, 0, sizeof(nr.cb2));
        nr.pipe2 = (RhiPipeline){0};
        if (ne == 2) {
            nr.key2 = ex[1].key;
            nr.pipe2 = rd__get_pipeline(&ex[1].key);
            fillDrawCB(r, &ex[1], &ds, &nr.cb2);
        }
        nr.tex = ds.tex.id;
        nr.dateTex = ds.dateTex.id;
        if (!joinsRun(r, &nr)) {
            flushScreenRun(r);
            nr.count = 0;
            nr.passSerial = r->passSerial;
            nr.dateSerial = r->dateSerial;
            nr.dateFor = r->dateFor;
            nr.ord = g_rdStoreOrd;
            memcpy(&nr.st, &r->st, sizeof(nr.st));
            r->run = nr;
        } else {
            rd__comp_spec_joined(r->run.ord); /* drawn with its owner (rd_comp_spec.c) */
        }
        ScreenRun *q = &r->run;
        const uint64_t need = ((uint64_t)q->count + nDraw) * stride;
        if (need > s_runCap) {
            const uint64_t cap = need < 65536 ? 65536 : need * 2;
            uint8_t *b = realloc(s_runVx, (size_t)cap);
            if (!b) {
                return;
            }
            s_runVx = b;
            s_runCap = cap;
        }
        memcpy(s_runVx + (uint64_t)q->count * stride, vb, (size_t)nDraw * stride);
        q->count += nDraw;
        g_rdPerf.screenCmds++;
        if (dp[0].key.gs.colorMask & 8) {
            r->writeSerial++;
        }
        q->writeSerial = r->writeSerial;
        return;
    }
    if (nr.nRects) {
        rd__shadow_rects_whole(RD_SRECT_WHY_FORM); /* a split draw: over its box */
    }

immediate:
    flushScreenRun(r);
    if ((aa1Date && !aa1DatePlan(r, dp, np, &ds, dateAt, topo == RD_PRIM_LINES)) ||
        (aa1Order && !aa1OrderPlan(r, dp, np, &ds))) {
        aa1Date = aa1Order = 0; /* drawn as before: the triangles, then their fringes */
        nDraw = aa1Expand(out, nv, topo, split, ax, &nFirst, NULL, NULL);
    }
    const uint64_t drawOff = rd__ring_alloc((uint64_t)nDraw * stride, 16);
    if (drawOff == ~0ull) {
        return;
    }
    memcpy(g_rd.ringMap[s_slot] + drawOff, vb, (size_t)nDraw * stride);
    r->sc = nr.sc; /* a pass begun again for the exact blend takes it back */
    rhi_cmd_set_scissor(s_cl, &nr.sc);
    rhi_cmd_set_vertex_buffer(s_cl, 0, g_rd.ring[s_slot], drawOff);
    if (aa1Date || aa1Order) {
        g_rdPerf.screenCmds++;
        g_rdPerf.screenDraws +=
            aa1Date ? aa1DateDraw(r, nr.g2, ends, nPrim) : aa1OrderDraw(r, nr.g2, ends, nPrim);
        for (int i = 0; i < np; i++) {
            r->writeSerial += (dp[i].key.gs.colorMask & 8) != 0;
        }
        return;
    }
    const RdUniform frameKept = r->frameBG;
    r->frameBG = frame; /* drawExpanded binds it */
    for (int i = 0; i < np; i++) {
        if (!drawExpanded(r, &dp[i], &ds, nr.g2, (!aa1 || nFirst == nDraw) ? nDraw : nFirst, 0)) {
            continue;
        }
        if (!aa1 || nFirst == nDraw) {
            g_rdPerf.screenCmds++;
            g_rdPerf.screenDraws++;
        } else {
            /* AA1: the triangles with the pass's Z write, then
             * their fringes without (edge pixels write no Z) */
            if (nFirst) {
                g_rdPerf.screenCmds++;
                g_rdPerf.screenDraws++;
            }
            RdDrawPass ep = dp[i];
            ep.key.gs.zwrite = RD_ZWRITE_OFF;
            if (drawExpanded(r, &ep, &ds, nr.g2, nDraw - nFirst, nFirst)) {
                g_rdPerf.screenCmds++;
                g_rdPerf.screenDraws++;
            }
        }
        if (dp[i].key.gs.colorMask & 8) {
            r->writeSerial++;
        }
    }
    r->frameBG = frameKept;
}

/* ------------------------------------------------ the presentation overlay
 * One rd_overlay_prims batch (rd.h; rd_present.c overlayRecord opens the
 * pass on the output and makes FrameCB): expanded as a screen-prim command
 * (sprites to quads, uvFixed texels), no sprite snapping or UV shift (the
 * output has no GS pixel grid), never mirrored, drawn with sprite_ui_vs /
 * sprite_ps under rd__overlay_state's block: the blend given, no Z, no
 * alpha test, no DATE, MODULATE with TCC RGBA when textured. */
void rd__overlay_draw(RhiCommandList cl, RhiFormat fmt, RdUniform frame, uint8_t prim,
                      const RdScreenVtx *v, uint32_t n, uint32_t tex, uint8_t blend)
{
    RhiTexture t = g_rd.dummy;
    uint32_t tw = 1, th = 1, tfmt = 0;
    int textured = 0;
    if (tex) {
        const RdTexRec *r = rd__tex_rec(tex);
        if (!r || r->kind != RD_TEXKIND_IMAGE || !r->rhi.id || r->state != RHI_STATE_SHADER_READ) {
            rd__log_once(RD_ONCE_BAD_TEX, "overlay prims with an unknown or unready texture");
            return;
        }
        t = r->rhi;
        tw = r->w;
        th = r->h;
        if (r->replacement && r->uvW && r->uvH) {
            /* a texture pack's replacement: the UVs address the original's
             * texels (replacementUv's rule) */
            tw = r->uvW;
            th = r->uvH;
        }
        tfmt = r->src;
        textured = 1;
    }
    setUvShift(1.0f, 1.0f);
    IcoSpriteVertex *out = vxScratch((uint64_t)n * 6);
    if (!out) {
        return;
    }
    static const float noOff[2] = {0.0f, 0.0f};
    uint8_t topo;
    const uint32_t nv = expand(v, n, prim, 1, (float)tw, (float)th, noOff, out, &topo, 1);
    if (nv == 0) {
        return;
    }
    rd__turn_all_overlay_apply(out, nv, topo); /* drawn into a turned image (rd_turn_all.h) */
    const uint64_t vOff = rd__ring_alloc((uint64_t)nv * sizeof(*out), 16);
    if (vOff == ~0ull) {
        return;
    }
    memcpy(g_rd.ringMap[s_slot] + vOff, out, (size_t)nv * sizeof(*out));
    RdStateBlock st;
    rd__overlay_state(&st, blend);
    st.tex = tex; /* the planner picks font_ps for an R8 coverage texture */
    st.ds.texEnabled = (uint8_t)textured;
    RdDrawPass pl[2], dp[4];
    /* the two-pass fallback's passes */
    const int np = rd__expand_no_dual(
        pl, rd__plan_screen_draw(&st, topo, RD_SPACE_UI, fmt, RHI_FMT_UNKNOWN, pl), dp);
    const RhiBindGroup g2 = rd__tex_group(
        t, rd__sampler(RD_FILTER_LINEAR, RD_FILTER_LINEAR, RD_WRAP_CLAMP, RD_WRAP_CLAMP));
    rhi_cmd_set_vertex_buffer(cl, 0, g_rd.ring[s_slot], vOff);
    for (int i = 0; i < np; i++) {
        RhiPipeline p = rd__get_pipeline(&dp[i].key);
        if (!p.id) {
            continue;
        }
        IcoDrawCB cb;
        memset(&cb, 0, sizeof(cb));
        cb.mode[0] = dp[i].flags | (textured ? ICO_DF_TEXTURED | ICO_DF_TCC_RGBA : 0u);
        cb.mode[1] = st.ds.texa | (tfmt << 8);
        cb.mode[2] = dp[i].modeZ;
        cb.mode[3] = dp[i].aref;
        cb.blend[0] = rd__alpha_register(st.ds.blend);
        cb.blend[1] = dp[i].fix;
        cb.blend[2] = st.ds.colclamp;
        cb.tex[0] = (float)tw;
        cb.tex[1] = (float)th;
        cb.tex[2] = 1.0f / (float)tw;
        cb.tex[3] = 1.0f / (float)th;
        if (dp[i].key.fs == RD_FS_FONT_SHEET) {
            sheetParam(rd__tex_rec(tex), cb.param);
        }
        rd__set_pipeline(cl, p, &dp[i].key);
        rd__bind_uniform(cl, 0, frame);
        rd__bind_uniform(cl, 1, rd__draw_group(&cb));
        rhi_cmd_set_bind_group(cl, 2, g2);
        drawCmd(cl, nv, 0, 1);
    }
}

/* the COLCLAMP 0 wrap (rd__wrap_applies, doScreenWrap), the exact
 * blend's copy (doExact) and the copies (doCopy) */
#include "rd_replay_wrap.inc"

/* --------------------------------------------------------------- shadows
 * rd_shadow.c says what the three commands stand for.  All three work on
 * the state block's colour target and the depth-stencil of its depth
 * target, which must have the colour's size (shadow_Reset binds the
 * per-frame count target with SCENE's). */

/* The colour and depth-stencil the state block names, of one size; NULL
 * (reported once) otherwise. */
static RdTargetRec *shadowTargets(Replay *r, RdTargetRec **depth)
{
    RdTargetRec *tc = rd__target_rec(r->st.color);
    RdTargetRec *td = rd__target_rec(r->st.depth);
    if (!tc || !tc->color.id || !td || !td->withDepth || !td->depth.id ||
        !rd__shadow_size_agree(tc, td)) {
        rd__log_once(RD_ONCE_SHADOW, "shadow command without a depth-stencil target of the colour "
                                     "target's size: skipped");
        return NULL;
    }
    *depth = td;
    return tc;
}

static void doShadowReset(Replay *r)
{
    RdTargetRec *td;
    RdTargetRec *tc = shadowTargets(r, &td);
    if (!tc) {
        return;
    }
    s_shadowRedFor = 0; /* a new count starts */
    s_shadowCountFor = 0;
    rd__shadow_box_reset(r->st.color); /* the volumes' box (rd_shadow_box.c) */
    if (rd__no_volume_reset(r)) {
        return; /* a window with no volume (rd_no_volume.c): nothing, the pass open */
    }
    if (rd__msaa_shadow_reset(r, tc, td)) {
        return; /* in the MSAA epoch (rd_msaa_shadow.c) */
    }
    /* the volumes in the scene's open pass, whose stencil is the reset's
     * (rd_shadow_merge.c): no pass of their own, nothing pending */
    if (rd__shadow_merge_take(r->passOpen, r->passSerial, r->passColor, r->passDepth, &r->st,
                              s_pend.p.target || s_stencil.depthTex    ? "a clear or reset pending"
                              : r->passStorage || g_rd.passSamples > 1 ? "a storage or MSAA pass"
                                                                       : NULL)) {
        rd__stencil_open(&s_stencil.w, td->depth.id);
        s_stencil.color = r->st.color;
        s_stencil.depth = r->st.depth;
        return;
    }
    endPass(r);
    /* The stencil clear is not recorded yet: the next pass on the depth
     * takes it as its stencil load op (beginPass), else it is recorded as
     * its own pass (flushStencilClear) at the next endPass or transition
     * of either target.  Nothing
     * reads or writes the stencil before the next pass on the depth (only
     * the volumes and the resolve use it, each in a pass on it), so the
     * clear is in place before its first user either way.  The window
     * opens: the depth's stencil is loaded and stored until the resolve. */
    rd__stencil_open(&s_stencil.w, td->depth.id);
    s_stencil.w.clearFor = td->depth.id;
    s_stencil.color = r->st.color;
    s_stencil.depth = r->st.depth;
    s_stencil.colorTex = tc->color.id;
    s_stencil.depthTex = td->depth.id;
}

/* RDC_SHADOW_STRIP: rd_shadow_tris's two triangle lists, or rd_shadow_strip's
 * float strip with one sign. */
static void doShadowStripIn(Replay *r, const RdFrame *f, const RdCmd *c)
{
    RdTargetRec *td;
    if (!shadowTargets(r, &td)) {
        return;
    }
    DrawSetup ds;
    if (!prepareDraw(r, &ds, NULL) || !ds.tdId) {
        return;
    }
    (void)rd__msaa_shadow_pass(r);
    uint32_t count[2];
    uint64_t vOff;
    static const float noOff[2] = {0.0f, 0.0f};
    if (c->b[0] == RD_SHADOW_TRIS) {
        count[0] = c->u[0];
        count[1] = c->u[3];
        const uint32_t n = count[0] + count[1];
        vOff = rd__ring_alloc((uint64_t)(n ? n : 1) * sizeof(IcoSpriteVertex), 16);
        if (vOff == ~0ull) {
            return;
        }
        const RdScreenVtx *v = (const RdScreenVtx *)(f->payload + c->u[1]);
        rd__shadow_box_strip_v(v, n, &r->st);
        /* closed groups under the depth bounds: rd_volume_bounds.c */
        IcoSpriteVertex *o =
            rd__volume_bounds_in(&r->st, count, (IcoSpriteVertex *)(g_rd.ringMap[s_slot] + vOff));
        for (uint32_t i = 0; i < n; i++) {
            convVtx(&v[i], 1, 1.0f, 1.0f, noOff, &o[i]);
        }
        rd__volume_bounds_out();
    } else {
        const uint32_t n = c->u[0];
        const uint32_t nt = n >= 3 ? n - 2 : 0;
        vOff = rd__ring_alloc((uint64_t)(nt ? nt : 1) * 3 * sizeof(IcoSpriteVertex), 16);
        if (vOff == ~0ull) {
            return;
        }
        const float (*fv)[4] = (const float (*)[4])(f->payload + c->u[1]);
        rd__shadow_box_strip_f(fv, n, &r->st);
        IcoSpriteVertex *o = (IcoSpriteVertex *)(g_rd.ringMap[s_slot] + vOff);
        for (uint32_t t = 0; t < nt; t++) {
            for (uint32_t j = 0; j < 3; j++) {
                RdScreenVtx sv;
                memset(&sv, 0, sizeof(sv));
                sv.x = (int32_t)fv[t + j][0];
                sv.y = (int32_t)fv[t + j][1];
                sv.z = fv[t + j][2] <= 0.0f ? 0u : (uint32_t)fv[t + j][2];
                convVtx(&sv, 1, 1.0f, 1.0f, noOff, &o[t * 3 + j]);
            }
        }
        count[0] = c->f[0] > 0.0f ? nt * 3 : 0;
        count[1] = c->f[0] > 0.0f ? 0 : nt * 3;
    }
    if (rd__cost_split_volumes_off()) {
        return; /* the rc bench's row: the box took the vertices, nothing drawn */
    }
    RhiBindGroup g2 = bindDraw(r, &ds);
    if (!g2.id) {
        return;
    }
    if (rd__cost_split_volumes_pixel()) {
        /* the rc bench's diagnostic row: every vertex and draw kept, the
         * fill left out (the next draw's bindDraw sets its own scissor) */
        const RhiRect px = {0, 0, 1u, 1u};
        rhi_cmd_set_scissor(s_cl, &px);
    }
    rhi_cmd_set_vertex_buffer(s_cl, 0, g_rd.ring[s_slot], vOff);
    IcoDrawCB cb;
    memset(&cb, 0, sizeof(cb));
    cb.tex[0] = cb.tex[1] = cb.tex[2] = cb.tex[3] = 1.0f;
    RdUniform g1 = rd__draw_group(&cb);
    if (c->b[0] == RD_SHADOW_TRIS &&
        rd__volume_bounds_draw(s_cl, &r->st, ds.tc->format, r->frameBG, g1, g2)) {
        return;
    }
    uint32_t first = 0;
    for (int decr = 0; decr < 2; decr++) {
        if (count[decr] == 0) {
            continue;
        }
        const RdPipeKeyInt k = rd__shadow_volume_key(&r->st, ds.tc->format, decr);
        RhiPipeline p = rd__get_pipeline(&k);
        if (p.id) {
            rd__set_pipeline(s_cl, p, &k);
            rd__bind_uniform(s_cl, 0, r->frameBG);
            rd__bind_uniform(s_cl, 1, g1);
            rhi_cmd_set_bind_group(s_cl, 2, g2);
            rhi_cmd_set_stencil_ref(s_cl, 0);
            drawCmd(s_cl, count[decr], first, 1);
            rd__perf_shadow_tris(count[decr] / 3u);
            rd__stats_here()->draws++;
        }
        first += count[decr];
    }
}

/* in the scene's open pass when the reset was taken there (rd_shadow_merge.c):
 * the strip drawn on its colour target, which it never writes */
static void doShadowStrip(Replay *r, const RdFrame *f, const RdCmd *c)
{
    const uint32_t keep = r->st.color,
                   in = rd__shadow_merge_color(r->passOpen, r->passSerial, &r->st);
    r->st.color = in ? in : keep;
    doShadowStripIn(r, f, c);
    r->st.color = keep;
}

void rd__shadow_shutdown(void)
{
    if (s_shadowRed.id) {
        rhi_destroy_texture(s_shadowRed);
    }
    s_shadowRed = (RhiTexture){0};
    s_shadowRedW = s_shadowRedH = 0;
    s_shadowRedFor = 0;
    s_shadowCountFor = 0;
    rd__shadow_one_shutdown(); /* the one draw's table */
}

/* The count at the GS size: rd_shadowres.c's header says why.
 * s_shadowRed at tc's GS size; false when it cannot be made */
static bool shadowRedMake(const RdTargetRec *tc)
{
    if (!s_shadowRed.id || s_shadowRedW != tc->w || s_shadowRedH != tc->h) {
        if (s_shadowRed.id) {
            rhi_destroy_texture(s_shadowRed);
        }
        s_shadowRed = rhi_create_texture(
            &(RhiTextureDesc){tc->w, tc->h, 1, RHI_FMT_RGBA8_UNORM,
                              RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED | RHI_TEX_COPY_SRC,
                              "rd shadow count reduced", 0});
        s_shadowRedState = RHI_STATE_UNDEFINED;
        s_shadowRedW = tc->w;
        s_shadowRedH = tc->h;
    }
    return s_shadowRed.id != 0;
}

static void shadowReduce(Replay *r, RdTargetRec *tc)
{
    s_shadowRedFor = 0;
    RdPipeKeyInt k = rd__shadow_reduce_key(); /* RGBA8, like the count */
    RhiPipeline pipe = rd__get_pipeline_held(&k);
    if (!shadowRedMake(tc) || !pipe.id) {
        return;
    }
    endPass(r);
    rd__transition(s_cl, tc->color, &tc->colorState, RHI_STATE_SHADER_READ);
    rd__transition(s_cl, s_shadowRed, &s_shadowRedState, RHI_STATE_RENDER_TARGET);
    if (rd__cost_split_count_off()) { /* the rc bench's row: the pass left out */
        rd__transition(s_cl, s_shadowRed, &s_shadowRedState, RHI_STATE_SHADER_READ);
        s_shadowRedFor = r->st.color;
        return;
    }
    RhiRenderPassDesc p;
    memset(&p, 0, sizeof(p));
    p.color[0].texture = s_shadowRed;
    p.color[0].load = RHI_LOAD_DONT_CARE;
    p.colorCount = 1;
    p.width = tc->w;
    p.height = tc->h;
    rd__perf_pass(s_cl, RD_PERF_PASS_RENDER, RD_PERF_ID_SHADOW_COUNT, tc->w, tc->h, r->perfPost);
    /* the ring as the one draw's, before the begin (the crash report's) */
    rhi_cmd_checkpoint(s_cl,
                       passPush(RD_PASSK_PASS, r->st.color, tc->w, tc->h, 0, 0, 0, 0, r->perfPost));
    rhi_cmd_begin_render_pass(s_cl, &p);
    (void)rd__get_pipeline(&k);
    setViewport(tc->w, tc->h);
    const RhiRect all = {0, 0, tc->w, tc->h};
    rhi_cmd_set_scissor(s_cl, &all);
    IcoDrawCB cb;
    rd__shadow_reduce_cb(tc, &cb);
    rd__set_pipeline(s_cl, pipe, &k);
    rd__bind_uniform(s_cl, 0, rd__frame_group(tc->w, tc->h, 0.0f, 0.0f));
    rd__bind_uniform(s_cl, 1, rd__draw_group(&cb));
    rhi_cmd_set_bind_group(
        s_cl, 2,
        rd__tex_group(tc->color, rd__sampler(RD_FILTER_NEAREST, RD_FILTER_NEAREST, RD_WRAP_CLAMP,
                                             RD_WRAP_CLAMP)));
    drawCmd(s_cl, 3, 0, 1);
    rhi_cmd_end_render_pass(s_cl);
    rd__transition(s_cl, s_shadowRed, &s_shadowRedState, RHI_STATE_SHADER_READ);
    s_shadowRedFor = r->st.color;
}

/* The count in one draw (rd_shadow_one.c): into the count target at
 * scale 1, else into s_shadowRed (the scaled target is left undrawn: the
 * levels read s_shadowRed, resolveTexture).  False: the seven draws run. */
static bool shadowCountOne(Replay *r, RdTargetRec *tc, RdTargetRec *td, uint32_t step)
{
    const bool scaled = tc->tw != tc->w || tc->th != tc->h;
    if (scaled && !shadowRedMake(tc)) {
        return false;
    }
    IcoDrawCB cb;
    rd__shadow_reduce_cb(tc, &cb);
    if (!rd__shadow_one_draw(r, tc, td, step, scaled ? s_shadowRed : tc->color,
                             scaled ? &s_shadowRedState : &tc->colorState, &cb)) {
        return false;
    }
    rd__shadow_box_count_done(r->st.color);
    if (scaled) {
        rd__transition(s_cl, s_shadowRed, &s_shadowRedState, RHI_STATE_SHADER_READ);
        s_shadowRedFor = r->st.color;
    }
    return true;
}

static void doShadowResolve(Replay *r, const RdCmd *c)
{
    RdTargetRec *td;
    RdTargetRec *tc = shadowTargets(r, &td);
    if (!tc) {
        return;
    }
    s_shadowRedFor = 0;
    if (rd__no_volume_active()) {
        const bool red = (tc->tw != tc->w || tc->th != tc->h) && shadowRedMake(tc);
        rd__no_volume_resolve(r, tc, red ? &s_shadowRed : NULL, &s_shadowRedState);
        s_shadowRedFor = red ? r->st.color : 0;
        s_shadowCountFor = r->st.color;
        return;
    }
    const uint32_t step = rd__shadow_step(c); /* rd_shadow.c "The step" */
    const bool ms = rd__msaa_shadow_pass(r);  /* the count in the MSAA epoch */
    if (g_rd.profile.shadowOne && !ms && shadowCountOne(r, tc, td, step)) {
        rd__stencil_close(&s_stencil.w, td->depth.id);
        s_shadowCountFor = r->st.color;
        return;
    }
    rd__shadow_box_count_whole(r->st.color, ms);
    static const float zero[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    r->writeSerial++;
    const bool off = rd__cost_split_count_off(); /* the rc bench's row: no pass, no draw */
    if (!ms && !off) {
        beginPass(r, tc, td, r->st.color, r->st.depth, RHI_LOAD_CLEAR, zero, RHI_LOAD_LOAD, 0.0f,
                  false);
    }
    const RhiRect all = {0, 0, tc->tw, tc->th};
    rhi_cmd_set_scissor(s_cl, &all);
    RdUniform g0 = rd__frame_group(tc->tw, tc->th, 0.0f, 0.0f);
    RhiBindGroup g2 = rd__tex_group(g_rd.dummy, rd__sampler(RD_FILTER_NEAREST, RD_FILTER_NEAREST,
                                                            RD_WRAP_CLAMP, RD_WRAP_CLAMP));
    for (int pass = 0; pass < RD_SHADOW_RESOLVE_PASSES && !off; pass++) {
        RdPipeKeyInt k;
        IcoDrawCB cb;
        uint8_t ref;
        if (!rd__shadow_resolve_pass(step, pass, &k, &cb, &ref)) {
            continue;
        }
        RhiPipeline p = rd__get_pipeline(&k);
        if (!p.id) {
            continue;
        }
        rd__set_pipeline(s_cl, p, &k);
        rd__bind_uniform(s_cl, 0, g0);
        rd__bind_uniform(s_cl, 1, rd__draw_group(&cb));
        rhi_cmd_set_bind_group(s_cl, 2, g2);
        rhi_cmd_set_stencil_ref(s_cl, ref);
        drawCmd(s_cl, 3, 0, 1);
    }
    endPass(r);
    if (ms) {
        rd__msaa_shadow_done(r, tc);
    }
    /* the count has been read: the window closes, and later passes on the
     * depth neither load nor store its stencil until the next reset */
    rd__stencil_close(&s_stencil.w, td->depth.id);
    s_shadowRedFor = 0;
    if (tc->tw != tc->w || tc->th != tc->h) {
        shadowReduce(r, tc);
    }
    g_rdPerf.shadowSeven++;
    s_shadowCountFor = r->st.color;
}

bool rd__shadow_count_read(uint32_t color, void *dst, size_t dstSize, uint32_t *w, uint32_t *h)
{
    RdTargetRec *t = rd__target_rec(color);
    if (!g_rd.hasDevice || !color || color != s_shadowCountFor || !t) {
        return false;
    }
    if (w) {
        *w = t->w;
    }
    if (h) {
        *h = t->h;
    }
    if (t->tw != t->w || t->th != t->h) {
        return s_shadowRedFor == color && s_shadowRed.id &&
               rd__read_rhi_texture(s_shadowRed, &s_shadowRedState, t->w, t->h, dst, dstSize);
    }
    return rd__read_rhi_texture(t->color, &t->colorState, t->tw, t->th, dst, dstSize);
}

RhiTexture rd__shadow_red_of(uint32_t color) /* rd_shadowres.c's empty-area mask */
{
    return s_shadowRedFor == color && s_shadowRed.id ? s_shadowRed : (RhiTexture){0};
}

void rd__shadow_count_forget(void)
{
    s_shadowRedFor = 0;
    s_shadowCountFor = 0;
}

/* ------------------------------------------------------------------- fog
 * RD_POST_FOG (fog_DrawFog, ZFog.c).  The GS
 * copies the Z buffer to 0x2800, copies byte 2 of every word into byte 3
 * through a PSMT4 view, and draws one sprite reading the copy as PSMT8H
 * through the fog CLUT, Z-tested GEQUAL at the sprite's Z under ZMSK.  Here:
 * the Z source's depth (the target of the bound depth view, else the state's
 * depth target) is read the way g_rd.fogPath says (rd__fog_source): sampled
 * where it is, in RHI_STATE_DEPTH_READ, through a whole copy of it
 * (rd__sampled_depth: tile-based GPUs and D24S8 by default; the same
 * values, ctest rd_fog_depth_copy_dump), or as words copied out through a
 * buffer into an R32_UINT texture (fog_lut_buffer_ps), whichever passed
 * the fog's self-test (rd_fog_selftest); the LUT is uploaded into
 * s_fogLut, and the sprite is drawn through the sprite vertex shader and
 * fog_lut_ps, which reconstructs the GS Z, takes bits 16..23 as the index,
 * applies the texture function and the Z test, and blends with the state
 * block's ALPHA.  No depth attachment is bound (ZMSK: nothing to write), so
 * the depth is never sampled while it is an attachment; the next pass that
 * binds it takes it back to DEPTH_WRITE (beginPass). */
static RhiTexture s_fogLut;

RhiTexture rd__fog_lut_tex(void)
{
    return s_fogLut;
}

static RhiState s_fogLutState;

static RdDepthCopy s_fogDepth; /* the depth's copy on the RD_FOG_COPY path */

RdDepthCopy *rd__replay_fog_depth(void)
{
    return &s_fogDepth;
}

void rd__scene_caches_free(void)
{
    if (s_wrapAcc.id) {
        rhi_destroy_texture(s_wrapAcc);
    }
    s_wrapAcc = (RhiTexture){0};
    s_wrapW = s_wrapH = 0;
    rd__depth_copy_free(&s_fogDepth);
    rd__fog_buffer_free();
    msaaFree(); /* the MSAA scene pair (remade at SCENE's size) */
}

void rd__fog_shutdown(void)
{
    if (s_fogLut.id) {
        rhi_destroy_texture(s_fogLut);
    }
    s_fogLut = (RhiTexture){0};
    rd__depth_copy_free(&s_fogDepth);
    rd__fog_path_shutdown(); /* the buffer path's objects and the probe's */
}

/* the table the replay's upload phase copied into s_fogLut
 * (rd__fog_lut_upload): the replay (g_rd.replayCounter after it began),
 * the frame and the payload offset it holds; doFog copies another one */
static struct {
    uint32_t replay;
    const RdFrame *f;
    uint32_t lutOffset;
} s_fogLutHeld;

static bool fogLutMake(void)
{
    if (!s_fogLut.id) {
        s_fogLut = rhi_create_texture(&(RhiTextureDesc){
            256, 1, 1, RHI_FMT_RGBA8_UNORM, RHI_TEX_SAMPLED | RHI_TEX_COPY_DST, "rd fog lut", 0});
        s_fogLutState = RHI_STATE_UNDEFINED;
    }
    return s_fogLut.id != 0;
}

/* the LUT at payload offset lutOffset of f into s_fogLut (outside a pass) */
static bool fogLutCopy(const RdFrame *f, uint32_t lutOffset)
{
    const uint32_t pitchA = rhi_limits()->copyRowPitchAlign;
    const uint32_t lutPitch = (256 * 4 + pitchA - 1) / pitchA * pitchA;
    const uint64_t lOff = rd__ring_alloc(lutPitch, rhi_limits()->copyOffsetAlign);
    if (lOff == ~0ull || !fogLutMake()) {
        return false;
    }
    memcpy(g_rd.ringMap[s_slot] + lOff, f->payload + lutOffset, 256 * 4);
    rd__transition(s_cl, s_fogLut, &s_fogLutState, RHI_STATE_COPY_DST);
    rhi_cmd_copy_buffer_to_texture(s_cl, g_rd.ring[s_slot], lOff, lutPitch, s_fogLut, 0,
                                   (RhiRect){0, 0, 256, 1});
    rd__transition(s_cl, s_fogLut, &s_fogLutState, RHI_STATE_SHADER_READ);
    s_fogLutHeld.replay = g_rd.replayCounter;
    s_fogLutHeld.f = f;
    s_fogLutHeld.lutOffset = lutOffset;
    return true;
}

void rd__fog_lut_upload(const RdFrame *f, int keep)
{
    for (int l = rd__first_list(keep); l < RD_LIST_COUNT; l++) {
        const RdCmdList *list = &f->lists[l];
        for (uint32_t i = 0; i < list->count; i++) {
            const RdCmd *c = &list->cmds[i];
            if (c->type != RDC_POST_STUB || c->b[0] != RD_POST_FOG) {
                continue;
            }
            RdPostRec p;
            memcpy(&p, f->payload + c->u[1], sizeof(p));
            if (p.lutOffset != ~0u) {
                (void)fogLutCopy(f, p.lutOffset);
            }
            return; /* the first fog's: a frame fogs once */
        }
    }
}

/* The fog's local read (RD_FOG_LOCAL; fog_lut_local_ps): its depth is the
 * colour target's own (SCENE's, zid == the colour's, the same size: every
 * fogged game frame; the depth made for it, RD_DST_USAGE_LOCAL_DEPTH), the
 * shader and the group there, no MSAA epoch open or able to open (the
 * probe then copies its texels from the depth itself), the fixed-function
 * blend (an exact blend opted into draws the fog's LERP through its own
 * twins, which have no local build: the copy then).  Then the fog
 * draws in the scene pass with the depth readable (begun so by beginPass,
 * depthWantsReadable), and nothing ends the pass or copies the depth */
static bool fogLocalFor(const Replay *r, uint32_t zid, const RdTargetRec *tz, const RdTargetRec *tc)
{
    return g_rd.fogPath == RD_FOG_LOCAL && zid == r->st.color && tz == tc &&
           depthWantsReadable(tc, tz) && g_rd.layoutLocal.id &&
           (g_rd.noDual ? g_rd.fsNoDual[RD_FS_FOG_LOCAL].id : g_rd.fs[RD_FS_FOG_LOCAL].id) &&
           !s_ms.active && !(s_ms.want > 1u && !s_ms.ended) && g_rd.dstMode == RD_BLEND_EXACT_OFF;
}

static void doFog(Replay *r, const RdFrame *f, const RdCmd *c)
{
    r->dateStNow = 0; /* no DATE here: the passes keep their own tests */
    RdPostRec p;
    memcpy(&p, f->payload + c->u[1], sizeof(p));
    uint32_t zid = r->st.depth;
    const RdTexRec *tv = r->st.ds.texEnabled ? rd__tex_rec(r->st.tex) : NULL;
    if (tv && tv->kind == RD_TEXKIND_TARGET && tv->view == RD_VIEW_DEPTH) {
        zid = tv->target;
    }
    RdTargetRec *tz = rd__target_rec(zid);
    RdTargetRec *tc = rd__target_rec(r->st.color);
    if (p.lutOffset == ~0u || !tz || !tz->withDepth || !tz->depth.id || !tc || !tc->color.id) {
        rd__log_once(RD_ONCE_FOG, "fog without a LUT, a depth source or a colour target: skipped");
        return;
    }
    RdDrawPass pl[2], dp[8];
    const int buffer = g_rd.fogPath == RD_FOG_BUFFER;
    const bool local = fogLocalFor(r, zid, tz, tc);
    /* in SCENE's pass with its depth bound, from a copy (rd_fog_early.h):
     * held (the copy taken at an earlier pass's begin) or here */
    int feWhy = RD_FE_WHY_DRAWN;
    const int fe =
        rd__fog_early_at_fog(tz, tc, zid, local, s_ms.active || s_ms.want > 1u,
                             g_rd.dstMode != RD_BLEND_EXACT_OFF || rd__uber_on(), &feWhy);
    /* its pass kept to the end of the fog: no probe, no edge read (rd_pass_cut.c) */
    rd__last_store_fog((local || fe != RD_FE_NONE) && !rd__fog_probe_wanted() &&
                       !rd__fog_edge_may_be_due());
    const int npl = rd__fog_plan(
        &r->st, tc->format, local ? RD_FOG_LOCAL : (buffer ? RD_FOG_BUFFER : RD_FOG_INPLACE), pl);
    if (npl == 0) {
        return;
    }
    if (fe != RD_FE_NONE) {
        rd__fog_early_keys_of(pl, npl); /* SCENE's depth bound: ALWAYS, no write */
    }

    /* the sprite as the GS gets it: corners (12.4), UVs (12.4), RGBAQ, Z */
    RdScreenVtx v[2];
    memset(v, 0, sizeof(v));
    for (int i = 0; i < 2; i++) {
        v[i].x = (int32_t)p.rect[i * 2];
        v[i].y = (int32_t)p.rect[i * 2 + 1];
        v[i].s = p.uv[i * 2];
        v[i].t = p.uv[i * 2 + 1];
        v[i].z = p.z;
        v[i].q = 1.0f;
        memcpy(v[i].rgba, p.rgba, 4);
    }
    static const float noOff[2] = {0.0f, 0.0f};
    const uint64_t vOff = rd__ring_alloc(6 * sizeof(IcoSpriteVertex), 16);
    if (vOff == ~0ull) {
        return;
    }
    uint8_t topo;
    IcoSpriteVertex out[6];     /* expanded here, copied into the ring */
    setUvShift(tc->sx, tc->sy); /* the fog sprite on a scaled target */
    const uint32_t nv = expand(v, 2, RD_PRIM_SPRITES, 1, (float)tz->w, (float)tz->h, noOff, out,
                               &topo, r->st.gouraud != 0);
    /* the table: the one the upload phase copied (rd__fog_lut_upload), or
     * copied here, outside a pass */
    const bool lutHeld = s_fogLut.id && s_fogLutHeld.replay == g_rd.replayCounter &&
                         s_fogLutHeld.f == f && s_fogLutHeld.lutOffset == p.lutOffset;

    if (!local && fe != RD_FE_HELD) {
        endPass(r);
    }
    if (!lutHeld) {
        endPass(r);
        if (!fogLutCopy(f, p.lutOffset)) {
            return;
        }
    }
    /* above 1x the pixels no draw covered between drawn ones: armed here,
     * drawn after lists 4-6 (rd_crack_fill.c); not while the MSAA epoch is
     * open, on the resolved picture once it closed (list 3's shadow count) */
    rd__crack_fill(r, tc, tz,
                   s_ms.active  ? RD_CRACK_MSAA_OPEN
                   : s_ms.ended ? RD_CRACK_MSAA_RESOLVED
                                : RD_CRACK_MSAA_NONE);
    /* the GS's BITBLT of the Z buffer to 0x2800: the depth in place, its
     * copy, its words or the pass's own depth attachment (g_rd.fogPath);
     * the pass below binds the colour target alone but on the local read,
     * where it is the scene pass with the depth.  Inside the MSAA epoch,
     * with sample-rate shading and SCENE's depth drawn in it, the fog runs
     * per sample on SCENE_MS reading its depth (fog_lut_ms_ps) and the
     * epoch stays open; otherwise the read below closes it (the fog of the
     * resolved picture) */
    RdFogSource src;
    const uint32_t scene = RD_TARGET_SCENE + 1u;
    /* a fog on SCENE while the MSAA epoch is open blends fixed-function
     * whichever depth it reads: per sample it draws in the epoch (no
     * destination read there, rd_dst_read.c), and the fog of the resolved
     * picture stands in for that one on a device without sample-rate
     * shading, so it blends the same way rather than exactly */
    const bool fogEpoch = s_ms.active && zid == scene && r->st.color == scene;
    /* the depth read made ready (the copy path's copy, the buffer path's
     * transfers), a piece of its own; none on the local read */
    if (!local && fe != RD_FE_HELD) {
        rd__perf_pass(s_cl, RD_PERF_PASS_FOG_COPY, zid, tz->tw, tz->th, r->perfPost);
    }
    const bool fogMs = !local && !s_fogResolvedForced && s_ms.active && s_ms.depthLive &&
                       zid == scene && r->st.color == scene && !buffer &&
                       rhi_limits()->sampleRateShading && g_rd.fs[RD_FS_FOG_MS].id &&
                       (!g_rd.noDual || g_rd.fsNoDual[RD_FS_FOG_MS].id) && !rd__fog_probe_wanted();
    if (local) {
        rd__fog_source_local(tz, &src);
    } else if (fe == RD_FE_HELD) {
        src = *rd__fog_early_src(); /* taken at the pass's begin: the same depth */
    } else if (fogMs) {
        memset(&src, 0, sizeof(src));
        rd__transition(s_cl, s_ms.depth, &s_ms.depthState, RHI_STATE_SHADER_READ);
        src.tex = s_ms.depth;
        src.state = &s_ms.depthState;
        src.aspect = RHI_ASPECT_DEPTH;
        for (int i = 0; i < npl; i++) {
            pl[i].key.fs = RD_FS_FOG_MS;
        }
    } else if (!rd__fog_source(s_cl, tz, &s_fogDepth, &src) || src.buffer != buffer) {
        return;
    }
    if (fogEpoch) {
        /* which depth the fog of an MSAA frame read, once a run each
         * (DIVERGENCES.md VD-22): per sample, or the resolve's, each
         * pixel's smallest covered sample unless more than half its samples
         * were uncovered (the clear's depth: then the fog table's entry 0
         * over the whole pixel; msaa_resolve_ps) */
        static bool loggedMs, loggedResolved; /* rd__log_once's flags are full */
        bool *logged = fogMs ? &loggedMs : &loggedResolved;
        if (!*logged) {
            *logged = true;
            rd__log("fog: in the MSAA epoch %s",
                    fogMs ? "per sample (each sample's own depth)"
                          : "on the resolved picture (each pixel's smallest covered sample unless "
                            "more than half its samples were uncovered: only those take full "
                            "fog)");
        }
    }

    /* the crack fill drawn first in the fog's own pass, the fog after it by
     * fog_crack_ps (rd_fog_one.c: not on the local read, MSAA, the buffer) */
    uint32_t fillAux[4];
    const bool fogFill = rd__fog_fill_take(
        r, tc, tz, local || fogMs || fogEpoch || buffer || fe != RD_FE_NONE, pl, npl, fillAux);

    /* the pass on the colour target alone (on the local read the scene pass
     * with its depth, readable), FrameCB and the scissor */
    DrawSetup ds;
    memset(&ds, 0, sizeof(ds));
    ds.tc = tc;
    ds.tdId = local || fe != RD_FE_NONE ? zid : 0;
    ds.depthFmt = local || fe != RD_FE_NONE ? RHI_FMT_D32F_S8 : RHI_FMT_UNKNOWN;
    ds.tex = g_rd.dummy;
    ds.dateTex = g_rd.dummy;
    ds.tw = tz->w;
    ds.th = tz->h;
    ds.textured = 1;
    ds.screenCopy = 1;                      /* it reads the depth texel under each pixel */
    ds.texCrop = tz->ox > 0.0f ? tz : NULL; /* Full pixel (fog_lut.hlsl) */
    /* no prepareDraw here: the per-draw flags it resets are reset here, so
     * the previous draw's mirror (scissorRect) is not inherited.  The fog
     * sprite covers the native frame as drawn */
    r->mirror = 0;
    if (local && r->passOpen && r->passColor == r->st.color && r->passDepth == zid &&
        !r->passDepthReadable) {
        endPass(r); /* begun before the path was the local read's: begun again readable */
    }
    if (!bindDrawKeep(r, &ds).id) {
        return;
    }
    if (local && !r->passDepthReadable) {
        static bool logged; /* once a run */
        if (!logged) {
            logged = true;
            rd__log("fog: the scene pass did not bind its depth readable: the fog is skipped "
                    "(reported once)");
        }
        return;
    }
    /* the planned passes as drawn in this pass: the exact blend's (the fog
     * is a LERP, ALPHA 0x44), the two-pass fallback's */
    int np = fogEpoch ? expandPassesMode(pl, npl, RD_BLEND_EXACT_OFF, false, dp)
                      : expandPasses(r, pl, npl, dp);
    /* its pairs in one pass where the table bounds As (rd_onepass_screen.c) */
    rd__ops_take(dp, &np, rd_ops_fog_hi(f->payload + p.lutOffset, p.rgba[3]), RD_OPS_FOG);
    /* per sample in the epoch the sprite covers whole pixels, as doScreen's
     * integer-aligned sprites (msaaSpriteExpand): drawn as is, its top and
     * left edges would lie on the pixel centres of the frame's first row
     * and column, leaving half their samples unfogged */
    const bool msExpand =
        fogMs && g_rd.passSamples > 1 && msaaSpriteExpand(r, tc, RD_PRIM_SPRITES, out, nv);
    const RdUniform frame = msExpand ? msaaFrame(r, &ds) : r->frameBG;
    memcpy(g_rd.ringMap[s_slot] + vOff, out, (size_t)nv * sizeof(out[0]));
    RhiBinding b[3];
    memset(b, 0, sizeof(b));
    RhiBindGroup g2;
    if (local) {
        /* the pass's depth as its input attachment (the depth-only view),
         * the table at t2 (rd's layoutLocal) */
        b[0].slot = 1;
        b[0].type = RHI_BIND_INPUT_ATTACHMENT;
        b[0].texture = src.tex;
        b[0].aspect = RHI_ASPECT_DEPTH;
        b[1].slot = 2;
        b[1].type = RHI_BIND_SAMPLED_TEXTURE;
        b[1].texture = s_fogLut;
        g2 = bindGroup(g_rd.layoutLocal, b, 2);
    } else {
        b[0].slot = 1;
        b[0].type = RHI_BIND_SAMPLED_TEXTURE;
        b[0].texture = src.tex;
        b[0].aspect = src.aspect;
        b[1].slot = 1;
        b[1].type = RHI_BIND_SAMPLER;
        b[1].sampler =
            rd__sampler(RD_FILTER_NEAREST, RD_FILTER_NEAREST, RD_WRAP_CLAMP, RD_WRAP_CLAMP);
        b[2].slot = 2;
        b[2].type = RHI_BIND_SAMPLED_TEXTURE;
        b[2].texture = s_fogLut;
        g2 = bindGroup(g_rd.layoutTex, b, 3);
    }
    if (!g2.id) {
        return;
    }
    /* the rc bench's fixed-cost rows (rd_cost_rows.h): no draw, or one pixel */
    if (rd__cost_rows_fog() != RD_CR_FOG_DRAWN && !fogFill) {
        rd__cost_rows_note();
        if (rd__cost_rows_fog() == RD_CR_FOG_NO_DRAW) {
            return;
        }
        rhi_cmd_set_scissor(s_cl, &(const RhiRect){0, 0, 1, 1});
    }
    rhi_cmd_set_vertex_buffer(s_cl, 0, g_rd.ring[s_slot], vOff);
    /* the local read: the pass's depth writes so far visible to the reads */
    if (local) {
        rhi_cmd_local_read_barrier(s_cl, RHI_LOCAL_READ_DEPTH);
    }
    /* above 1x: the colour or the depth target scaled (never at scale 1);
     * the self-test's and the probe's fog read the exact entry
     * (rd_fog_path.c rd__fog_exact): they measure the depth read */
    const bool fogAbove1x =
        (tc->sx != 1.0f || tc->sy != 1.0f || tz->sx != 1.0f || tz->sy != 1.0f) && !rd__fog_exact();
    for (int i = 0; i < np; i++) {
        if (fogFill) {
            rd__fog_fill_key(&dp[i].key); /* fog_crack_ps after the fill */
        }
        RhiPipeline pipe = rd__get_pipeline(&dp[i].key);
        if (!pipe.id) {
            continue;
        }
        IcoDrawCB cb;
        fillDrawCB(r, &dp[i], &ds, &cb);
        if (dp[i].key.fs == RD_FS_FOG_CRACK) {
            rd__fog_fill_cb(&cb, fillAux);
        }
        cb.mode[1] = 0; /* the LUT is PSMCT32: no TEXA */
        cb.col[0] = p.z;
        cb.col[1] = r->st.ds.test.zte ? r->st.ds.test.ztst : RD_ZTST_ALWAYS;
        cb.param[0] = rd__target_z_scale(zid);
        cb.param[1] = rd__depth_unorm_steps();
        cb.param[2] = src.sabotaged ? 1.0f : 0.0f; /* ICO_RD_FOG_SABOTAGE: reads give 0 */
        cb.scale[0] = tz->sx;                      /* the depth's texels per GS pixel */
        cb.scale[1] = tz->sy;
        if (fogAbove1x) {
            /* above 1x: the table read between its entries and dithered
             * from the target's centre texel (fog_lut.hlsl) */
            cb.param[3] = 1.0f;
            cb.uvRect[0] = (float)(tc->tw / 2u);
            cb.uvRect[1] = (float)(tc->th / 2u);
            if (!rd__no_dual_second(dp, i)) {
                g_rd.above1xDraws++;
            }
        }
        /* fog_lut_ps's one case by fog_straight_ps where its gate takes the
         * draw: the twin key's pipeline, nothing else changed (rd_fog_straight.c) */
        RdPipeKeyInt useKey = dp[i].key;
        pipe = rd__fog_straight_pipe(&useKey, &cb, pipe);
        dstPassMode(r, &dp[i].key); /* a storage pass for a storage destination read */
        rd__set_pipeline(s_cl, pipe, &useKey);
        rd__bind_uniform(s_cl, 0, frame);
        rd__bind_uniform(s_cl, 1, rd__draw_group(&cb));
        rhi_cmd_set_bind_group(s_cl, 2, rd__tr_fog_group(r, g2, &useKey, &cb, out, nv, &src, zid));
        dstBind(r, &dp[i].key);
        drawCmd(s_cl, nv, 0, 1);
        if (!rd__no_dual_second(dp, i)) {
            rd__stats_here()->draws++;
            if (local) {
                g_rdPerf.fogLocalDraws++;
            }
        }
        if (dp[i].key.gs.colorMask & 8) {
            r->writeSerial++;
        }
    }
    /* the reads before the next draws' depth and colour writes */
    if (local) {
        rhi_cmd_local_read_barrier(s_cl, RHI_LOCAL_READ_BACK);
    }
    rd__fog_early_drawn(fe, feWhy, tc->tw, tc->th);
    /* the first fogged replay after start or a new scene size: what the
     * fog read and what it drew, for the log (after the draw, so the read
     * itself is the frame's own) */
    if (rd__fog_probe_wanted()) {
        endPass(r);
        rd__fog_probe_record(s_cl, tz, zid, &src, tc,
                             p.lutOffset != ~0u ? f->payload + p.lutOffset : NULL);
    }
    /* the outer columns' depth, at every aspect (rd_fog_path.c
     * rd__fog_edge_due: every 32nd fogged replay, read back without a wait) */
    if (rd__fog_edge_due(!fogMs, &src, tz)) {
        endPass(r);
        rd__fog_edge_record(s_cl, tz, zid, &src,
                            p.lutOffset != ~0u ? f->payload + p.lutOffset : NULL);
    }
    rd__fog_ro_resume(zid);  /* the read-only pass those reads ended begun again */
    rd__scene_border_arm(r); /* SCENE's outer columns repeated (rd_blur_border.c) */
    (void)topo;
}

static RhiRect rectJoin(RhiRect a, RhiRect b)
{
    const int32_t x0 = a.x < b.x ? a.x : b.x, y0 = a.y < b.y ? a.y : b.y;
    const int64_t ax1 = (int64_t)a.x + a.w, bx1 = (int64_t)b.x + b.w;
    const int64_t ay1 = (int64_t)a.y + a.h, by1 = (int64_t)b.y + b.h;
    const int64_t x1 = ax1 > bx1 ? ax1 : bx1, y1 = ay1 > by1 ? ay1 : by1;
    return (RhiRect){x0, y0, (uint32_t)(x1 - x0), (uint32_t)(y1 - y0)};
}

/* The snapshot texels a staticBlur sprite reads (texels of tc, the whole
 * target until narrowed).  The destination (dstRead: blend, DATE, AFAIL
 * RGB_ONLY) is read at the fragment's own texel, and fragments are the
 * pixels with x0 <= X < x1 of the sprite's rect (fx_sprite_ps's coverage)
 * inside the scissor bindDraw sets:
 * that box padded by two GS pixels (the half-line offset, rounding), in
 * texels.  Sampling itself (selfSample), the texture is read at the UVs:
 * rd__blur_uv_axis on each axis (rd_blur_texels.c), the whole target
 * under REPEAT; above 1x (steps, blurAbove1xSteps) each axis widened by its
 * kernel's reach past the GS's taps (rd__blur_kernel_reach).  Both: the
 * box holding the two. */
static void blurSnapArea(const Replay *r, const RdTargetRec *tc, const RdPostRec *p,
                         const float uv[4], int dstRead, int selfSample, uint32_t steps,
                         RhiRect *need)
{
    const RhiRect whole = {0, 0, tc->tw, tc->th};
    const int32_t x0 = (int32_t)p->rect[0], y0 = (int32_t)p->rect[1];
    const int32_t x1 = (int32_t)p->rect[2], y1 = (int32_t)p->rect[3];
    RhiRect dst = whole, tex = whole;
    if (dstRead) {
        const int32_t ox = 16 * (2048 - (int32_t)(r->st.gsW >> 1));
        const int32_t oy = 16 * (2048 - (int32_t)(r->st.gsH >> 1));
        RhiRect box, sc;
        if (x1 > x0 && y1 > y0 &&
            gsRectToTexels(tc, floorDiv16(x0 - ox) - 2, floorDiv16(y0 - oy) - 2,
                           -floorDiv16(-(x1 - ox)) + 2, -floorDiv16(-(y1 - oy)) + 2, 0, &box) &&
            scissorRect(r, tc, &sc) && !rectMeet(box, sc, &dst)) {
            dst = whole; /* nothing covered: kept as it was */
        }
    }
    if (selfSample) {
        const RdDrawState *d = &r->st.ds;
        int32_t a, b, e, g;
        if (rd__blur_uv_axis(x0, x1, (int32_t)uv[0], (int32_t)uv[2], tc->sx, p->scalar[0],
                             d->wrap.s == RD_WRAP_CLAMP, tc->tw,
                             (int32_t)floorf(tc->ox * 16.0f + 0.5f), &a, &b)) {
            const int32_t k = steps ? rd__blur_kernel_reach(steps >> 12) : 0;
            a = a - k < 0 ? 0 : a - k;
            b = b + k > (int32_t)tc->tw - 1 ? (int32_t)tc->tw - 1 : b + k;
            tex.x = a;
            tex.w = (uint32_t)(b - a + 1);
        }
        if (rd__blur_uv_axis(y0, y1, (int32_t)uv[1], (int32_t)uv[3], tc->sy, p->scalar[1],
                             d->wrap.t == RD_WRAP_CLAMP, tc->th, 0, &e, &g)) {
            const int32_t k = steps ? rd__blur_kernel_reach(steps & 4095u) : 0;
            e = e - k < 0 ? 0 : e - k;
            g = g + k > (int32_t)tc->th - 1 ? (int32_t)tc->th - 1 : g + k;
            tex.y = e;
            tex.h = (uint32_t)(g - e + 1);
        }
    }
    *need = dstRead && selfSample ? rectJoin(dst, tex) : (dstRead ? dst : tex);
}

/* Whether a staticBlur sprite stores every texel of its target (issue 103):
 * fx_sprite_ps's coverage holds every GS pixel the target's texels stand
 * for (texel blocks 0 .. w - 1 across and 0 .. h - 1 down at the origin
 * FrameCB gets, the half line included), the scissor is the whole target,
 * nothing can discard a fragment (the alpha test but for FB_ONLY and
 * RGB_ONLY, DATE, a Z test other than ALWAYS) and every channel is
 * written.  Such a sprite needs no copy of what it reads: it draws into the
 * snapshot texture, which becomes the target's colour, reading the old
 * colour, which becomes the snapshot (blurSwapTarget).  ICO_RD_SNAP_SWAP=0
 * keeps the copy (the A/B for the picture: the same bytes either way). */
static bool blurCoversTarget(const Replay *r, const RdTargetRec *tc, const RdPostRec *p,
                             const RdDrawState *d, const RdPipeKeyInt *key, int useDepth)
{
    static int s_swap = -1;
    if (s_swap < 0) {
        const char *e = getenv("ICO_RD_SNAP_SWAP");
        s_swap = !(e && strcmp(e, "0") == 0);
    }
    if (!s_swap || key->gs.colorMask != 15u || d->test.date != RD_DATE_OFF ||
        (useDepth && key->gs.ztst != RD_ZTST_ALWAYS)) {
        return false;
    }
    if (d->test.ate && d->test.atst != RD_ATST_ALWAYS && d->test.afail != RD_AFAIL_FB_ONLY &&
        d->test.afail != RD_AFAIL_RGB_ONLY) {
        return false;
    }
    RhiRect sc;
    if (!scissorRect(r, tc, &sc) || sc.x != 0 || sc.y != 0 || sc.w != tc->tw || sc.h != tc->th) {
        return false;
    }
    /* the origin frameRefresh gives a post sprite (drawOffset, screenCopy) */
    const uint32_t use =
        r->halfAdded ? r->st.useOffset & ~(uint32_t)RD_TARGET_HALF_Y : r->st.useOffset;
    const int64_t ox = 16 * (2048 - (int64_t)(r->st.gsW >> 1));
    const int64_t oy = 16 * (2048 - (int64_t)(r->st.gsH >> 1)) + ((use & RD_TARGET_HALF_Y) ? 8 : 0);
    const int64_t x0 = (int64_t)p->rect[0], y0 = (int64_t)p->rect[1];
    const int64_t x1 = (int64_t)p->rect[2], y1 = (int64_t)p->rect[3];
    return tc->w > 0 && tc->h > 0 && x0 <= ox && x1 > ox + 16 * ((int64_t)tc->w - 1) && y0 <= oy &&
           y1 > oy + 16 * ((int64_t)tc->h - 1);
}

/* The target's colour and its snapshot change places: the snapshot holds
 * the picture before the sprite (all of it, as a whole copy would), the
 * colour is the texture the sprite draws into.  The pass ends first and
 * the old colour leaves its attachment state (closing the MSAA epoch on
 * SCENE, recording a pending clear) before it is the snapshot. */
static bool blurSwapTarget(Replay *r, RdTargetRec *tc)
{
    rd__crack_fill_snap(r, tc);
    rd__crack_fill_swapping() ? endPassFor(r, tc->color.id) : endPass(r); /* rd_late_pass.h */
    if (!snapEnsure(tc)) {
        return false;
    }
    rd__transition(s_cl, tc->color, &tc->colorState, RHI_STATE_SHADER_READ);
    const RhiTexture old = tc->color;
    const RhiState oldState = tc->colorState;
    tc->color = tc->snap;
    tc->colorState = tc->snapState;
    tc->snap = old;
    tc->snapState = oldState;
    if (s_ms.sceneColor == old.id) {
        s_ms.sceneColor = tc->color.id; /* SCENE's colour for the epoch's checks */
    }
    g_rdPerf.snapSwaps++;
    s_blurSnapCount++;
    /* the sprite stores every texel of its new colour (blurCoversTarget),
     * so the pass bindDraw begins for it need not load what was there */
    s_swapFresh = tc->color.id;
    return true;
}

/* fx_sprite_ps's flags (DrawCB.mode.x) for a staticBlur sprite: the texture
 * function and sampling, ABE, PABE, FBA, DATE and the destination read */
static uint32_t blurFlags(const RdDrawState *d, uint32_t lines, int textured, int dstRead)
{
    uint32_t fl = 0;
    if (textured) {
        fl |= RD_FXF_TEXTURED | ((lines & 3u) << RD_FXF_TFX_SHIFT);
        if (d->texFn == RD_TEXFN_DECAL && (lines & 3u) == 0) {
            fl |= 1u << RD_FXF_TFX_SHIFT; /* a DECAL bound through rd_texture */
        }
        if (d->tcc == RD_TCC_RGBA) {
            fl |= RD_FXF_TCC;
        }
        if (d->magFilter == RD_FILTER_LINEAR) {
            fl |= RD_FXF_LINEAR;
        }
        if (d->wrap.s == RD_WRAP_CLAMP) {
            fl |= RD_FXF_CLAMP_S;
        }
        if (d->wrap.t == RD_WRAP_CLAMP) {
            fl |= RD_FXF_CLAMP_T;
        }
    }
    if (d->abe) {
        fl |= RD_FXF_ABE;
    }
    if (d->pabe) {
        fl |= RD_FXF_PABE;
    }
    if (d->fba) {
        fl |= RD_FXF_FBA;
    }
    if (d->test.date != RD_DATE_OFF) {
        fl |= RD_FXF_DATE | (d->test.date == RD_DATE_DEST_ALPHA_1 ? RD_FXF_DATM : 0u);
    }
    if (dstRead) {
        fl |= RD_FXF_DST;
    }
    return fl;
}

/* Whether a staticBlur sprite writes its own colour into every texel of
 * its target and touches nothing else: untextured, without blend, alpha
 * test, DATE, destination read or depth, all four channels written whole,
 * and its rect and the scissor holding the whole target.  fx_sprite_ps then
 * returns RGBAQ (alpha with FBA's bit) / 255 at every texel, which a clear
 * to the same value stores byte for byte.  The aura's buffer is cleared
 * this way every frame (auraInspireBefore: a black sprite over AURA_WORK,
 * a scene-sized target).  Coverage as fx_sprite_ps has it: texel px stands
 * for GS pixel floor(px / s), at window coordinate origin + 16 that, kept
 * when inside [x0, x1); the last texel's GS pixel is held a hundredth of
 * a pixel inside the target so the GPU's division cannot round it out. */
static bool blurSpriteClears(const Replay *r, const RdTargetRec *tc, const RdPostRec *p,
                             const RdDrawState *d, int textured, int dstRead, int useDepth)
{
    if (textured || dstRead || useDepth || d->abe || d->test.date != RD_DATE_OFF ||
        (d->test.ate && d->test.atst != RD_ATST_ALWAYS) || d->colorMask != 0xF || d->fbmsk != 0 ||
        r->st.useOffset != 0 || r->st.gsW != tc->w || r->st.gsH != tc->h || tc->w == 0 ||
        tc->h == 0 || tc->tw == 0 || tc->th == 0 || !(tc->sx > 0.0f) || !(tc->sy > 0.0f)) {
        return false;
    }
    if ((float)(tc->tw - 1) / tc->sx + 0.01f >= (float)tc->w ||
        (float)(tc->th - 1) / tc->sy + 0.01f >= (float)tc->h) {
        return false;
    }
    const int32_t ox = 16 * (2048 - (int32_t)(r->st.gsW >> 1));
    const int32_t oy = 16 * (2048 - (int32_t)(r->st.gsH >> 1));
    if ((int32_t)p->rect[0] > ox || (int32_t)p->rect[1] > oy ||
        (int32_t)p->rect[2] <= ox + 16 * ((int32_t)tc->w - 1) ||
        (int32_t)p->rect[3] <= oy + 16 * ((int32_t)tc->h - 1)) {
        return false;
    }
    RhiRect sc;
    return scissorRect(r, tc, &sc) && sc.x == 0 && sc.y == 0 && sc.w == tc->tw && sc.h == tc->th;
}

/* ------------------------------------------------------------ staticBlur
 * RD_POST_MOTION_BLUR .. RD_POST_EYE_BLUR and the reduction's sprites
 * (RD_POST_REDUCTION): one GS sprite through fx_rect_vs and fx_sprite_ps
 * (rd_blur.c says what is modelled).  The state block's
 * colour target is drawn into; its depth target is bound when the Z test or
 * Z write needs it and has the colour target's size; the texture is the
 * state's (a target view or an image), read with Load.  When the sprite
 * blends, tests DATE or keeps the destination alpha, or samples the target
 * it draws into, the target is first copied into its snapshot, which the
 * shader reads as the destination (t2) and, sampling itself, as the
 * texture: the GS reads both before it writes. */
/* rd__blur_snapshot_count (rd_internal.h): the snapshots taken, copies and
   swaps alike (tests) */
uint64_t rd__blur_snapshot_count(void)
{
    return s_blurSnapCount;
}

/* rd__set_blur_fix128_skip (rd_internal.h) */
static bool s_blurFix128Skip = true;

void rd__set_blur_fix128_skip(bool on)
{
    s_blurFix128Skip = on;
}

/* rd__set_a1x_gs_keep (rd_internal.h) */
static bool s_a1xGsKeep = true;

void rd__set_a1x_gs_keep(bool on)
{
    s_a1xGsKeep = on;
}

bool rd__a1x_gs_keep(void)
{
    return s_a1xGsKeep;
}

/* Above 1x (fx_sprite.hlsl FXF_ABOVE1X): a sprite sampling target src into
 * tc when a scaled target is involved (either target's scale not 1, the
 * predicate rd__blur_screen_fallback takes): the steps, src texels per tc
 * texel in 1/32 (rounded), packed step32x * 4096 + step32y for
 * DrawCB.scale[3].  0, and the flag left off, when every scale is 1 (the
 * GS's own arithmetic, whatever the step: the PS2's 4:1 and 3.5:1 chain
 * steps stay its point samples), when neither axis leaves the GS's
 * filter (RD_FX_BOX_MIN32, RD_FX_BSPLINE_MAX32) or src is a work buffer. */
static uint32_t blurAbove1xSteps(const RdTargetRec *tc, const RdTargetRec *src, const float uv[4],
                                 const float rect[4], int linear)
{
    if (!src || (((tc->sx == 1.0f && tc->sy == 1.0f && src->sx == 1.0f && src->sy == 1.0f) ||
                  rd__work_class(src)) &&
                 !rd__lamps_lowres_box(src))) {
        return 0; /* rd__lamps_lowres_box: the GS-size WORK2's box (rd_lamps.c) */
    }
    const double dx = fabs((double)rect[2] - (double)rect[0]);
    const double dy = fabs((double)rect[3] - (double)rect[1]);
    if (!(dx > 0.0) || !(dy > 0.0) || !(tc->sx > 0.0f) || !(tc->sy > 0.0f)) {
        return 0;
    }
    const double kx = fabs((double)uv[2] - (double)uv[0]) / dx * src->sx / tc->sx * 32.0;
    const double ky = fabs((double)uv[3] - (double)uv[1]) / dy * src->sy / tc->sy * 32.0;
    const uint32_t sx = kx >= RD_FX_STEP_MAX ? RD_FX_STEP_MAX : (uint32_t)floor(kx + 0.5);
    const uint32_t sy = ky >= RD_FX_STEP_MAX ? RD_FX_STEP_MAX : (uint32_t)floor(ky + 0.5);
    const int leaves =
        sx > RD_FX_BOX_MIN32 || sy > RD_FX_BOX_MIN32 ||
        (linear && ((sx > 0 && sx < RD_FX_BSPLINE_MAX32) || (sy > 0 && sy < RD_FX_BSPLINE_MAX32)));
    return leaves ? sx * 4096u + sy : 0;
}

#include "rd_replay_blur_uint.inc"

/* fx_sprite_ps's DrawCB.aux1 from the fields doBlurSpriteDraw filled
 * (fx_sprite.hlsl): x, y the UV divides' reciprocals 1 / (x1 - x0),
 * 1 / (y1 - y0) as float bits, correctly rounded (IEEE single, round to
 * nearest: gs_math.hlsli gs_div_trunc_rcp), 0 for an empty span, which
 * covers no pixel; z, w fx_texel's REPEAT and CLAMP size,
 * max(1, round(TEX0 size * t1's scale)) with the shader's float product and
 * its round half to even (DXC's RoundEven, D3D's round_ne), so the same
 * integers the shader computed per pixel. */
static void blurAux1(IcoDrawCB *cb)
{
    const int32_t dx = (int32_t)cb->param[2] - (int32_t)cb->param[0];
    const int32_t dy = (int32_t)cb->param[3] - (int32_t)cb->param[1];
    const float rx = dx > 0 ? 1.0f / (float)dx : 0.0f;
    const float ry = dy > 0 ? 1.0f / (float)dy : 0.0f;
    memcpy(&cb->aux1[0], &rx, sizeof(rx));
    memcpy(&cb->aux1[1], &ry, sizeof(ry));
    for (int k = 0; k < 2; k++) {
        const float sc = cb->scale[k] > 0.0f ? cb->scale[k] : 1.0f;
        const float l = rintf(cb->tex[k] * sc);
        cb->aux1[2 + k] = l >= 1.0f ? (uint32_t)l : 1u;
    }
}

static void doBlurSpriteDraw(Replay *r, const RdFrame *f, const RdCmd *c)
{
    RdPostRec p;
    memcpy(&p, f->payload + c->u[1], sizeof(p));
    const uint32_t screenVtx = rd__blur_screen_fallback(c->b[0], &p, &r->st);
    if (screenVtx != ~0u) { /* the reduction on a scaled target: a hardware sprite */
        RdCmd sc = *c;
        sc.type = RDC_SCREEN;
        sc.b[0] = RD_PRIM_SPRITES;
        sc.b[1] = RD_SPACE_FULLFRAME;
        sc.b[2] = 1;
        sc.u[0] = 0;
        sc.u[1] = 2;
        /* S moved to a whole scene texel (rd_blur.c rd__blur_snap_verts), in
         * a frame of its own: the recorded pair stays as it is */
        RdScreenVtx snap[2];
        memcpy(snap, f->payload + screenVtx, sizeof(snap));
        float clr[4]; /* the black sprite as its clear (rd_fx_plan.c) */
        if (rd__fx_reduction_clears(r, snap, clr)) {
            pendClear(r, r->st.color, rd__target_rec(r->st.color), clr, 0, 0);
            return;
        }
        rd__blur_snap_verts(&r->st, snap);
        if (rd__soft_fold_draw(r, c)) {
            return; /* the softening and the reduction in one pass (rd_soft_fold.c) */
        }
        RdFrame sf = *f;
        sf.payload = (uint8_t *)snap;
        /* the GS's filter on both axes at the sprite's steps (one SCENE
         * row a DISPLAY row at full height, scale 1): the flag left off,
         * as sprite_above1x would take the GS's path at every pixel */
        const RdTexRec *tr = r->st.ds.texEnabled ? rd__tex_rec(r->st.tex) : NULL;
        const RdTargetRec *dst = rd__target_rec(r->st.color);
        const RdTargetRec *src =
            tr && tr->kind == RD_TEXKIND_TARGET ? rd__target_rec(tr->target) : NULL;
        const int gs =
            s_a1xGsKeep && dst && src && blurAbove1xSteps(dst, src, p.uv, p.rect, 1) == 0;
        if (gs) {
            flushScreenRun(r); /* the run before keeps its own flags */
        }
        r->a1xGs = gs;
        flushScreenRun(r);                          /* nothing before it in its run */
        rd__reduce_hw_begin();                      /* its own entry's window (rd_reduce_hw.c) */
        rd__reduce_nearest_begin(&r->st, snap, gs); /* nearest at one texel a pixel */
        doScreen(r, &sf, &sc);
        rd__reduce_nearest_end();
        flushScreenRun(r); /* the fallback sprite is a run of its own */
        rd__reduce_hw_end();
        r->a1xGs = 0;
        return;
    }
    RdTargetRec *tc = rd__target_rec(r->st.color);
    if (!tc || !tc->color.id || tc->format != RHI_FMT_RGBA8_UNORM) {
        rd__log_once(RD_ONCE_BLUR, "staticBlur sprite without an RGBA8 colour target: skipped");
        return;
    }
    RdDrawState draw = r->st.ds;
    /* GS FIX 128: ((Cs - Cd) * 128 >> 7) + Cd is Cs, even with PABE.
     * Normalize this draw only; later packets still inherit the GS state. */
    draw.abe =
        draw.abe && !(s_blurFix128Skip && draw.blend == RD_BLEND_LERP_FIX && draw.blendFix == 128);
    if (c->b[0] == RD_POST_MOTION_BLUR && rd__post_cost_mblur_state(&draw)) {
        return; /* the rc bench's row (rd_post_cost.h): the motion blur off */
    }
    const RdDrawState *d = &draw;
    RdTargetRec *td = rd__target_rec(r->st.depth);
    if (td && (!td->withDepth || !td->depth.id || td->tw != tc->tw || td->th != tc->th)) {
        td = NULL;
    }
    int useDepth = 0;
    const RdPipeKeyInt key =
        rd__blur_key(&r->st, tc->format, td ? RHI_FMT_D32F_S8 : RHI_FMT_UNKNOWN, &useDepth, 0);
    if (d->test.ate && d->test.atst != RD_ATST_ALWAYS && d->test.afail == RD_AFAIL_FB_ONLY &&
        useDepth && d->zwrite == RD_ZWRITE_ON) {
        rd__log_once(RD_ONCE_BLUR, "staticBlur sprite with AFAIL FB_ONLY and Z write: failing "
                                   "fragments write Z");
    }

    /* the texture */
    RdTargetRec *src = NULL;
    RhiTexture srcTex = g_rd.dummy;
    uint32_t tw = 1, th = 1, tfmt = 0;
    float ssx = 1.0f, ssy = 1.0f; /* t1 texels per GS texel */
    int textured = 0;
    if (d->texEnabled) {
        RdTexRec *t = rd__tex_rec(r->st.tex);
        if (t && t->kind == RD_TEXKIND_IMAGE && t->rhi.id && t->state == RHI_STATE_SHADER_READ) {
            srcTex = t->rhi;
            /* texture packs: a replacement's UVs as replacementUv has them */
            tw = t->replacement && t->uvW && t->uvH ? t->uvW : t->w;
            th = t->replacement && t->uvW && t->uvH ? t->uvH : t->h;
            tfmt = t->src;
            textured = 1;
        } else if (t && t->kind == RD_TEXKIND_TARGET && t->view != RD_VIEW_DEPTH) {
            src = rd__target_rec(t->target);
            if (src && src->color.id && src->format == RHI_FMT_RGBA8_UNORM) {
                tw = src->tw;
                th = src->th;
                ssx = src->sx;
                ssy = src->sy;
                tfmt = t->src;
                textured = 1;
            } else {
                src = NULL;
            }
            if (src && rd__const_read(tc, r->st.color, src, t->target, d, &p, tfmt)) {
                src = NULL; /* drawn untextured in its clear's colour (rd_const_read.c) */
                textured = 0;
            }
        }
    }
    const int dstRead = (d->abe && !(r->st.ds.blend == RD_BLEND_COUNT)) ||
                        d->test.date != RD_DATE_OFF ||
                        (d->test.ate && d->test.afail == RD_AFAIL_RGB_ONLY);
    const int selfSample = src == tc;
    /* as doFog: prepareDraw's other per-draw flags, not the previous draw's
     * (the scissor and blurSnapArea read mirror); fx_rect_vs covers the
     * target in its own GS pixels */
    r->mirror = 0;
    if (blurSpriteClears(r, tc, &p, d, textured, dstRead, useDepth)) {
        /* a clear instead of a full-target draw (blurSpriteClears) */
        const uint32_t a = p.rgba[3] | (d->fba ? 0x80u : 0u);
        const float col[4] = {(float)p.rgba[0] / 255.0f, (float)p.rgba[1] / 255.0f,
                              (float)p.rgba[2] / 255.0f, (float)(a & 0xFFu) / 255.0f};
        pendClear(r, r->st.color, tc, col, 0, 0);
        return;
    }
    float uv[4];
    rd__blur_uv_rect(c->b[0], &p, uv); /* the reduction's UVs under the mirror */
    /* above 1x: a target source and a scaled target (blurAbove1xSteps) */
    const uint32_t steps = rd__aura_kernel_steps(
        tc, src,
        textured ? blurAbove1xSteps(tc, src, p.uv, p.rect, d->magFilter == RD_FILTER_LINEAR) : 0);
    /* the frame-size post sprites' plan (rd_fx_plan.c): drawn without the snapshot */
    if (rd__fx_plan_draw(r, &(RdFxDraw){f, c, &p, d, tc, td, src, srcTex, &key, uv, tw, th, tfmt,
                                        steps, useDepth, textured, dstRead, selfSample})) {
        return;
    }
    RhiRect need = {0, 0, tc->tw, tc->th};
    if (dstRead || selfSample) {
        /* the texels the sprite reads from the snapshot: the destination
         * at its own fragments, the texture at its UVs and its kernel's
         * reach (blurSnapArea) */
        blurSnapArea(r, tc, &p, uv, dstRead, selfSample, steps, &need);
        /* the rc bench's rows (rd_post_cost.h): the copy for the swap, the
         * swap's pass loaded, the draw left out after the swap */
        if (blurCoversTarget(r, tc, &p, d, &key, useDepth) &&
            !rd__post_cost_mblur_is(c->b[0], RD_PC_MB_COPY)) {
            if (!blurSwapTarget(r, tc)) {
                return;
            }
            s_swapFresh = rd__post_cost_mblur_is(c->b[0], RD_PC_MB_LOAD) ? 0u : s_swapFresh;
        } else if (!takeSnap(r, tc, need)) {
            return;
        }
        if (rd__post_cost_mblur_is(c->b[0], RD_PC_MB_NO_DRAW)) {
            s_swapFresh = 0; /* the next pass on SCENE loads its colour */
            return;
        }
    }
    if (src) {
        if (selfSample) {
            srcTex = tc->snap;
        } else {
            if (src->colorState != RHI_STATE_SHADER_READ) {
                endPassFor(r, src->color.id);
                rd__transition(s_cl, src->color, &src->colorState, RHI_STATE_SHADER_READ);
            }
            srcTex = src->color;
        }
    }
    /* fx_sprite_u_ps when every texture the sprite reads has the RGBA8_UINT
     * view (RdTargetRec.uintView): its source target, or the snapshot it
     * samples itself through, and the snapshot it reads the destination
     * from; an image never has it.  The same bytes as fx_sprite_ps */
    const int srcView = textured && src && (selfSample ? tc->uintView : src->uintView);
    /* the motion blur by its own entry (rd_mblur_spec.c) reads the UNORM
     * views on every device: fx_sprite_u_ps writes fx_sprite_ps's bytes, so
     * where the entry is on the UINT twin is not taken for it */
    const int useUint = (textured || dstRead) && (!textured || srcView) &&
                        (!dstRead || tc->uintView) &&
                        !(c->b[0] == RD_POST_MOTION_BLUR && rd__mblur_spec_on());
    const RdPipeKeyInt pkey =
        useUint
            ? rd__blur_key(&r->st, tc->format, td ? RHI_FMT_D32F_S8 : RHI_FMT_UNKNOWN, &useDepth, 1)
            : key;

    IcoDrawCB cb;
    memset(&cb, 0, sizeof(cb));
    uint32_t fl = blurFlags(d, p.lines, textured, dstRead);
    if (steps) {
        fl |= RD_FXF_ABOVE1X;
    }
    memcpy(cb.col, (const uint32_t[4]){p.rgba[0], p.rgba[1], p.rgba[2], p.rgba[3]}, sizeof(cb.col));
    cb.mode[0] = fl;
    cb.mode[1] = d->texa | (tfmt << 8);
    cb.mode[2] =
        d->test.atst | ((uint32_t)(d->test.ate != 0) << 8) | ((uint32_t)d->test.afail << 16);
    cb.mode[3] = d->test.aref;
    cb.blend[0] = rd__alpha_register(d->blend < RD_BLEND_COUNT ? d->blend : RD_BLEND_LERP_AS);
    cb.blend[1] = d->blendFix;
    cb.blend[2] = d->colclamp;
    cb.blend[3] = p.z;
    memcpy(cb.uvRect, uv, sizeof(cb.uvRect));
    cb.tex[0] = p.scalar[0];
    cb.tex[1] = p.scalar[1];
    cb.tex[2] = (float)tw;
    cb.tex[3] = (float)th;
    cb.scale[0] = ssx;
    cb.scale[1] = ssy;
    if (src && src->ox > 0.0f) {
        cb.scale[2] = src->ox / (float)src->tw; /* Full pixel (fx_sprite.hlsl fx_src_crop16) */
    }
    cb.scale[3] = (float)steps; /* below 2^24: exact */
    memcpy(cb.param, p.rect, sizeof(cb.param));
    blurAux1(&cb);
    DrawSetup ds;
    memset(&ds, 0, sizeof(ds));
    ds.tc = tc;
    ds.tdId = useDepth ? r->st.depth : 0;
    ds.depthFmt = useDepth ? RHI_FMT_D32F_S8 : RHI_FMT_UNKNOWN;
    ds.tex = srcTex;
    ds.dateTex = dstRead ? tc->snap : g_rd.dummy;
    ds.tw = tw;
    ds.th = th;
    ds.textured = textured;
    ds.screenCopy = 1; /* a post sprite: target texels onto screen pixels */
    if (useUint) {
        ds.tex = ds.dateTex = g_rd.dummy; /* bindDraw's group unused: the UINT one */
    }
    /* the aura's read of SCENE in two passes (rd_aura_box.c) */
    if (steps && rd__aura_box_draw(r, &ds, &key, &cb, src, srcTex, steps, dstRead || selfSample)) {
        return;
    }
    RhiBindGroup g2 = bindDraw(r, &ds);
    if (g2.id && useUint) {
        const RhiTexture t1 = textured ? srcTex : tc->snap;
        g2 = blurUintGroup(t1, dstRead ? tc->snap : t1);
    }
    if (!g2.id) {
        return;
    }
    RhiPipeline pipe = rd__get_pipeline(&pkey);
    if (!pipe.id) {
        return;
    }
    g_rd.above1xDraws += steps != 0;
    rd__fades_fold_fx(&cb, c->b[0], src); /* rd_fades_fold.c (never the aura's) */
    g_rdPerf.uintDraws += useUint != 0;
    RdPipeKeyInt rk;
    const RdPipeKeyInt *uk = &pkey;
    pipe = rd__reduce_spec_pipe(&cb, c->b[0], &pkey, pipe, &rk, &uk); /* rd_reduce_spec.c */
    RdPipeKeyInt ak; /* the rc bench's adreno row: the motion blur by fx_frame_ps */
    pipe = rd__adreno_frame_pipe(&cb, c->b[0], &pkey, pipe, &ak, &uk); /* rd_adreno_rows.c */
    RdPipeKeyInt mk;
    pipe = rd__mblur_spec_pipe(&cb, c->b[0], &pkey, pipe, &mk, &uk); /* rd_mblur_spec.c */
    RdPipeKeyInt fk;
    pipe = rd__mblur_forms_pipe(&cb, c->b[0], pipe, &fk, &uk); /* rd_mblur_forms.c */
    RdPipeKeyInt gk;
    pipe = rd__mblur_gather_pipe(&cb, c->b[0], pipe, &gk, &uk); /* rd_mblur_gather.c */
    RdPipeKeyInt xk;
    pipe = rd__fx_plain_pipe(&cb, &pkey, pipe, &xk, &uk); /* rd_fx_plain.c */
    RdPipeKeyInt bk;
    pipe = rd__fx_blend_pipe(&cb, &pkey, pipe, &bk, &uk); /* rd_fx_blend.c */
    const RdUniform du = rd__draw_group(&cb);
    /* the glow's reduction at fixed taps where fx_plain_ps took it (rd_fx_box.c) */
    /* and the aura's paste or the motion blur by a straight-line entry over
     * its inside (rd_fx_straight.c; the motion blur's source for its table's
     * group, rd_mblur_axis.c) */
    rd__mblur_axis_note_src(srcTex);
    if (!rd__adreno_mb_draw(r, &cb, c->b[0], tc, src) && /* an adreno row's probe in its place */
        !rd__fx_box_draw(r, s_cl, &cb, uk, pipe, tc, du, g2) &&
        !rd__fx_straight_draw(r, s_cl, &cb, uk, pipe, tc, du, g2)) {
        rd__set_pipeline(s_cl, pipe, uk);
        rd__bind_uniform(s_cl, 0, r->frameBG);
        rd__bind_uniform(s_cl, 1, du);
        rhi_cmd_set_bind_group(s_cl, 2, g2);
        drawCmd(s_cl, 3, 0, 1);
        rd__stats_here()->draws++;
    }
    if (key.gs.colorMask & 8) {
        r->writeSerial++;
    }
}

/* rd_replay.h, for rd_blur_border.c (rd__blur_post_sprite, which the list
 * loop calls for every post sprite): doBlurSpriteDraw and borderOpen */
void rd__replay_blur_sprite_draw(Replay *r, const RdFrame *f, const RdCmd *c)
{
    doBlurSpriteDraw(r, f, c);
}

bool rd__replay_border_open(void)
{
    return borderOpen();
}

void rd__replay_viewport(uint32_t w, uint32_t h)
{
    setViewport(w, h);
}

/* ----------------------------------------------------------------- frame */

bool rd__begin_own_frame(uint64_t ringBytes)
{
    rd__wait_frame();
    s_slot = g_rd.replayCounter % RHI_FRAMES_IN_FLIGHT;
    g_rd.replayCounter++;
    s_ringOff = 0;
    return rd__ensure_ring(ringBytes);
}

void rd__upload_textures(RhiCommandList cl)
{
    const RhiCommandList prev = s_cl;
    s_cl = cl;
    rd__upload_dirty_textures();
    s_cl = prev;
}

static const char *stubName(uint8_t type)
{
    switch (type) {
    case RDC_WORLD_PRIMS:
        return "rd_world_prims";
    case RDC_POST_STUB:
        return "an rd_post kind without a replay";
    default:
        return "unknown command";
    }
}

static bool replayFrame(const RdFrame *f, int keep, bool present);

/* the longest replay (CPU side: recording, pipeline creation, the
 * submit and present) since rd_replay_time_max last reset it, in ms */
static double s_replayMaxMs;

static uint32_t s_replayCount;

/* rd_hold.h: what lists 0-10 left owed at list 11 (1 a clear, 2 a shadow reset) */
uint32_t rd__replay_owed(void)
{
    return (s_pend.p.target ? 1u : 0u) | (s_stencil.colorTex || s_stencil.depthTex ? 2u : 0u);
}

bool rd__replay_frame_here(const RdFrame *f, int keep, bool present)
{
    /* the first held picture of a run: made held first, then this one in
       full, and the two compared (rd_hold.c) */
    const bool selftest = rd__hold_selftest_due(f, keep, present);
    if (selftest) {
        (void)rd__replay_frame_here(f, keep, false);
        rd__hold_selftest_mid();
    }
    const double t0 = rd__now_ms(), made0 = rd__pipeline_create_ms();
    rd__perf_begin(f, keep, present);
    rd__upscale_replay_begin(keep, present); /* the jitter, between replays (rd_upscale.c) */
    const bool ok = replayFrame(f, keep, present);
    rd__blur_smooth_replay_end(keep); /* the trail ends where no sprite drew */
    if (selftest) {
        rd__hold_selftest_end(ok);
    }
    g_rdPerf.uploadBytes = s_ringOff;
    rd__perf_end();
    const double ms = rd__now_ms() - t0;
    if (ms > s_replayMaxMs) {
        s_replayMaxMs = ms;
    }
    s_replayCount++;
    if (present) {
        /* the stopped set's background batch (rd_pipeline.c), after the
           picture: its time less the pipelines made in it */
        rd__submit_pipe_tick(ms - (rd__pipeline_create_ms() - made0)); /* rd_submit.h */
    }
    return ok;
}

double rd_replay_time_max(int reset, uint32_t *count)
{
    const double m = s_replayMaxMs;
    if (count) {
        *count = s_replayCount;
    }
    if (reset) {
        s_replayMaxMs = 0.0;
        s_replayCount = 0;
    }
    return m;
}

/* One command of a replayed list (replayFrame's walk; rd_aura_move.c runs the
 * aura's small passes early through it): c is list l's command i, ord its
 * ordinal as the store plan counts.  Returns the commands a fold consumed
 * after it (their state applied). */
static uint32_t replayCmd(Replay *r, const RdFrame *f, int l, uint32_t i, uint32_t ord,
                          uint32_t headHalf)
{
    const RdCmd *c = &f->lists[l].cmds[i];
    g_rdStoreOrd = ord;
    rd__sheet_half_cmd(r, c); /* the reduced sheets onto SCENE first (rd_sheet_half.h) */
    if (r->passOpen && rd__pass_area_due(g_rdStoreOrd, r->passSerial)) {
        rd__perf_hooks_end_note(RD_BREAK_SUB_AREA);
        endPass(r); /* past the open pass's area commands (rd_pass_area.c) */
    }
    rd__replay_fold_at(i);
    rd__crack_fill_at(r, f, c, l, s_ms.active); /* armed by the fog (rd_crack_fill.c) */
    if (g_rdWin.first) {
        /* the draw note's place (rd__replay_set_window_draws) */
        g_rdWin.list = (int8_t)l;
        g_rdWin.cmd = i;
        g_rdWin.tex = r->st.tex;
    }
    if (c->type == RDC_TARGET) {
        /* before the state takes the new target */
        r->perfPost = r->perfTargetEffect = perfTargetPost(r, c);
    }
    /* the marker, or the display layer's boundary (rd_layer.c) */
    if (rd__layer_due(g_rdStoreOrd) || (c->type == RDC_UPSCALE_POINT && rd__upscale_point_on())) {
        flushScreenRun(r); /* SCENE's last draws before the upscaler reads it */
        rd__replay_vu_flush(r);
        rd__perf_hooks_end_note(RD_BREAK_SUB_LAYER);
        endPass(r);
        /* the plain FrameCB mapping: the hook's passes set their own
         * viewports, as the present's do (the exact one shrank its
         * fullscreen triangle to tw / 16384 of UPSCALED) */
        s_vpExact = false;
        rd__upscale_point(r, f, c, s_ms.active); /* rd_upscale.c */
        s_vpExact = true;
    }
    if (rd__apply_state(&r->st, c)) {
        rd__floor_state(l, c, &r->st); /* the rc bench's floor row: list 0's form (rd_floor.h) */
        /* the rc bench's adreno row (rd_adreno_rows.h) */
        rd__adreno_state(l, c, &r->st);
        if (c->type == RDC_TARGET) {
            r->halfAdded = sceneKeepsHalf(&r->st, l, headHalf);
        }
        return 0;
    }
    if (rd__cost_split_break(l, i, c->type, r->passOpen != 0, r->passColor, r->st.color,
                             r->st.ds.test.date != RD_DATE_OFF)) {
        rd__perf_hooks_end_note(RD_BREAK_SUB_BENCH);
        endPass(r); /* the rc bench's extra break: this draw begins SCENE again (rd_cost_split.h) */
    }
    if (c->type != RDC_SCREEN && c->type != RDC_NOP && c->type != RDC_OVERLAY_TEXT) {
        flushScreenRun(r); /* the run's draw before this action's */
    }
    if (c->type < RDC_MESH || c->type > RDC_PARTICLES) {
        if (c->type != RDC_NOP && c->type != RDC_OVERLAY_TEXT) {
            rd__replay_vu_flush(r); /* the VU draw merge's run likewise */
        }
    } else {
        rd__replay_vu_flush_post(r, r->perfPost); /* its draw before a new effect's */
    }
    if (c->type == RDC_POST_STUB && rd__perf_post_of_kind(c->b[0]) >= 0) {
        r->perfPost = rd__perf_post_of_kind(c->b[0]);
    }
    if (c->type != RDC_NOP && c->type != RDC_OVERLAY_TEXT) {
        perfPost(r, r->perfPost); /* the GPU timing's effect for this action */
    }
    uint32_t lazyId = 0; /* pended before its first touch (rd_pass_cut.c) */
    float lazyCol[4];
    if (rd__clear_skip_due(g_rdStoreOrd, &lazyId, lazyCol)) {
        pendClear(r, lazyId, rd__target_rec(lazyId), lazyCol, 0, 0);
        s_pend.lazy = true;
        rd__const_note_before(); /* before this action, not by it */
    }
    if (rd__adreno_probe_due(l, c)) {
        rd__adreno_draw(r, l); /* the rc bench's adreno row: its draw (rd_adreno_rows.h) */
    }
    switch (c->type) {
    case RDC_NOP:
        rd__glow_hold_nop(r, c); /* a held glow's mask: SCENE's repeat */
        break;
    case RDC_OVERLAY_TEXT: /* collected by the present */
        break;
    case RDC_CLEAR:
        doClear(r, c);
        break;
    case RDC_SCREEN:
        doScreen(r, f, c);
        break;
    case RDC_EXACT_BLEND:
        doExact(r, c);
        break;
    case RDC_COPY:
        doCopy(r, f, c);
        break;
    case RDC_MESH:
    case RDC_SKINNED:
    case RDC_GRID:
    case RDC_PARTICLES:
        rd__replay_vu(r, f, c);
        break;
    case RDC_SHADOW_RESET:
        doShadowReset(r);
        break;
    case RDC_SHADOW_STRIP:
        doShadowStrip(r, f, c);
        break;
    case RDC_SHADOW_RESOLVE:
        doShadowResolve(r, c);
        break;
    case RDC_POST_STUB:
        if (c->b[0] == RD_POST_FOG) {
            rd__fog_jitter_in(true); /* ICO_RD_FOG_JITTER=0 */
            doFog(r, f, c);
            rd__fog_jitter_in(false);
            break;
        }
        if (rd__is_blur_kind(c->b[0])) {
            rd__blur_post_sprite(r, f, c); /* rd_blur_border.c */
            break;
        }
        endPass(r);
        rd__not_implemented(stubName(c->type));
        break;
    default:
        endPass(r);
        rd__not_implemented(stubName(c->type));
        break;
    }
    return rd__replay_fold_skip();
}

/* rd_aura_move.c: list 8's commands [0, plan->count) replayed at the shadow
 * break (after list l's last resolve) with the state block the walk has at
 * list 8's start, through replayCmd at their own ordinals (their lazy
 * clears and store plans as in place; the depth's last touch lies after
 * them, so no pass of theirs drops SCENE's depth); the walk's state, its
 * effect and its fold list restored after */
static void auraMoveRun(Replay *r, const RdFrame *f, const RdAuraMovePlan *plan, int l,
                        uint32_t headHalf)
{
    flushScreenRun(r);
    rd__replay_vu_flush(r);
    const RdStateBlock st = r->st;
    const int post = r->perfPost, effect = r->perfTargetEffect;
    const int half = r->halfAdded;
    const uint32_t ord = g_rdStoreOrd;
    const RdCmdList *al = &f->lists[RD_AURA_LIST];
    r->st = plan->st;
    r->perfPost = r->perfTargetEffect = -1;
    rd__passring_list(RD_AURA_LIST);
    rd__replay_fold_list(al->cmds, al->count, RD_AURA_LIST, headHalf);
    uint32_t end = plan->count; /* past the last command drawn here (a fold may read on) */
    for (uint32_t i = 0; i < plan->count; i++) {
        if (rd__bench_skip(RD_AURA_LIST, i) || rd__aura_cost_skip_small()) {
            continue; /* the rc bench's pinned row here as in place (rd_bench_skip.h) */
        }
        i += replayCmd(r, f, RD_AURA_LIST, i, plan->base + i, headHalf);
        end = i + 1u > end ? i + 1u : end;
        if (g_rdWin.stop) {
            break;
        }
    }
    flushScreenRun(r); /* the range's draws in its own passes */
    rd__replay_vu_flush(r);
    rd__replay_fold_list(f->lists[l].cmds, f->lists[l].count, l, headHalf);
    rd__passring_list(l);
    r->st = st;
    r->perfPost = post;
    r->perfTargetEffect = effect;
    r->halfAdded = half;
    g_rdStoreOrd = ord;
    rd__aura_move_ran(r, end);
}

/* a command rd_aura_move.c drew at the shadow break: its state alone */
static void auraMovedState(Replay *r, const RdFrame *f, int l, uint32_t i, uint32_t ord,
                           uint32_t headHalf)
{
    const RdCmd *c = &f->lists[l].cmds[i];
    g_rdStoreOrd = ord;
    rd__replay_fold_at(i);
    rd__crack_fill_at(r, f, c, l, s_ms.active); /* the fill's place may be here */
    if (c->type == RDC_TARGET) {
        r->perfPost = r->perfTargetEffect = perfTargetPost(r, c);
    }
    if (rd__apply_state(&r->st, c) && c->type == RDC_TARGET) {
        r->halfAdded = sceneKeepsHalf(&r->st, l, headHalf);
    }
}

static bool replayFrame(const RdFrame *f, int keep, bool present)
{
    if (!g_rd.hasDevice || !f) {
        return false;
    }
    double t = rd__now_ms(), t1;
    rd__wait_frame();
    if (rhi_device_lost()) {
        /* nothing more reaches the GPU: no recording, so the pass ring
         * ends at the last replay submitted (rd_passring.h) */
        return false;
    }
    rd__perf_collect_gpu();  /* the timestamps of the slot just recycled */
    rd__vu_merge_fallback(); /* PC port: a refused merge build (rd_replay_vu.c) */
    g_rdPerf.waitMs = (t1 = rd__now_ms()) - t;
    t = t1;
    s_slot = g_rd.replayCounter % RHI_FRAMES_IN_FLIGHT;
    g_rd.replayCounter++;
    rd__passring_frame(g_rdPerf.replay, f->number, keep); /* the loss report's names */
    rd__diag_frame(NULL, 0);
    rd_cpu_start();                       /* the upload's phases (rd_cpu_phase.c) */
    f = rd__hold_frame(f, keep, present); /* the paused scene's hold (rd_hold.c) */
    f = rd__vis_frame(f, keep);           /* the scene draws off the target: NOPs (rd_vis.c) */
    f = rd__f2b_frame(f, keep);           /* list 0's opaque runs front to back (rd_f2b.c) */
    rd_cpu_mark(RD_CPU_U_CULL);
    /* the pass window's count starts again (rd__replay_set_window) */
    g_rdWin.passes = g_rdWin.lastDraws = g_rdWin.drawn = 0;
    memset(&g_rdWin.note, 0, sizeof(g_rdWin.note));
    g_rdWin.lastSeq = g_rdWin.nextSeq = 0;
    g_rdWin.stop = false;
    rhi_set_submit_tag(g_rdPerf.replay, f->number);
    s_ringOff = 0;
    g_rd.deferText = false;
    if (present) {
        /* the overlay before the ring and the uploads (it adds to the
         * ring's size), and the deferred text first (sets g_rd.deferText) */
        rd__overlay_collect(f, keep);
    }
    if (!rd__ensure_ring(rd__estimate_ring(f, keep) + rd__overlay_ring_bytes())) {
        rd__log("could not allocate the upload ring");
        return false;
    }
    rd_cpu_mark(RD_CPU_U_RING);
    g_rdPerf.uploadMs = (t1 = rd__now_ms()) - t;
    t = t1;
    const bool doPresent = present && rd__present_acquire();
    g_rdPerf.acquireMs = (t1 = rd__now_ms()) - t;
    t = t1;
    s_cl = rhi_begin_commands();
    if (!s_cl.id) {
        return false;
    }
    s_vpExact = true; /* the lists' passes: the exact viewport (setViewport) */
    rd__perf_stamp(s_cl, RD_PERF_TS_BEGIN);
    /* no shadow window from another replay (rd__clear_new_targets reads it) */
    memset(&s_stencil, 0, sizeof(s_stencil));
    rhi_cmd_checkpoint(s_cl, rd__passring_push(RD_PASSK_UPLOAD, 0, 0, 0, 0, 0, 0, 0, -1));
    rd__perf_pass(s_cl, RD_PERF_PASS_UPLOAD, 0, 0, 0, -1);
    /* the texture uploads and the fog's table after the pre-pass (here on
       the wide scopes), their ring bytes here, before t5's base
       (rd_upload_late.h) */
    const uint64_t lateWin = rd__upload_late_reserve(f, keep);
    rd_cpu_mark(RD_CPU_U_BEGIN);
    rd__join_parts(f, keep); /* the card test over a part's packets (rd_join.c) */
    rd_cpu_mark(RD_CPU_U_JOIN);
    rd__upload_meshes(f, keep);
    rd_cpu_mark(RD_CPU_U_MESHES);
    rd__passring_bytes(s_ringOff);
    rd__store_plan_scan(f, keep); /* before the new targets' clears */
    rd__aura_move_plan(f, keep);  /* the aura's small passes at the shadow break (rd_aura_move.c) */
    rd_cpu_mark(RD_CPU_U_SCANS);
    rd__present_scene_begin(f, keep);
    rd__soft_fold_begin(f, keep); /* SCENE's owed softening (rd_soft_fold.c) */
    rd_cpu_mark(RD_CPU_U_PRESENT);
    rd__clear_new_targets();
    rd_cpu_mark(RD_CPU_U_CLEARS);
    g_rdPerf.uploadMs += (t1 = rd__now_ms()) - t;
    t = t1;
    const double bind0 = g_rdPerf.bindMs;
    /* the walk from here: the vertex pre-pass, then the lists */
    rd__thread_phase(RD_READ_WALK);
    rd__perf_stamp(s_cl, RD_PERF_TS_PREPASS);
    rd__vu_prepass(f, keep); /* each mesh and grid vertex once (rd_replay_vu.c) */
    rd_cpu_mark(RD_CPU_W_PREPASS);
    rd__upload_late(f, keep, lateWin);
    rd_cpu_mark(RD_CPU_W_LATE);
    rd__perf_stamp(s_cl, RD_PERF_TS_LISTS);

    g_rd.frameWExact = f->wExact; /* the present's exact width (rd__frame_wexact) */
    if (f->hasCamera) {
        rd__set_replay_camera(&f->camera);
    }
    Replay r;
    memset(&r, 0, sizeof(r));
    r.st = f->startState;
    r.perfPost = r.perfTargetEffect = -1;
    memset(&s_pend, 0, sizeof(s_pend)); /* no clear pending from another replay */
    msaaFrameBegin(&r);                 /* the MSAA epoch's count and scene pair */
    const uint32_t headHalf = sceneHeadHalf(f);
    uint32_t planBase = 0; /* the list's first command, counted as the store plan counts */
    for (int l = rd__first_list(keep); l < RD_LIST_COUNT; l++) {
        const RdCmdList *list = &f->lists[l];
        if (l == RD_HOLD_LIST) {
            rd__hold_list(&r, l); /* the paused scene's copy, or its copy back (rd_hold.c) */
        }
        rd__floor_list(l, &r.st); /* the rc bench's floor row (rd_floor.h) */
        /* the rc bench's adreno row (rd_adreno_rows.h): its state, its draw */
        rd__adreno_list(l, &r.st);
        if (rd__adreno_probe_due(l, NULL)) {
            rd__adreno_draw(&r, l); /* its draw at a list's start */
        }
        rd__passring_list(l);
        /* the list for the blur fold's look-ahead (rd_replay_tiler.c) */
        rd__replay_fold_list(list->cmds, list->count, l, headHalf);
        for (uint32_t i = 0; i < list->count; i++) {
            if (rd__aura_move_moved(l, i)) {
                auraMovedState(&r, f, l, i, planBase + i, headHalf);
                continue; /* drawn at the shadow break: its state alone here */
            }
            if (rd__bench_skip(l, i)) {
                continue; /* the rc bench's pinned row: not drawn, every plan the baseline's */
            }
            const uint32_t at = i;
            i += replayCmd(&r, f, l, i, planBase + i, headHalf);
            if (g_rdWin.stop) {
                break; /* the pass window's end: this command began the next pass */
            }
            const RdAuraMovePlan *am = NULL;
            if (rd__aura_move_due(l, at, &am)) {
                auraMoveRun(&r, f, am, l, headHalf);
            }
        }
        rd__replay_fold_list(NULL, 0, l, headHalf);
        g_rdStoreOrd = planBase += list->count;
        flushScreenRun(&r); /* a run does not cross a list (its timestamp) */
        rd__replay_vu_flush(&r);
        rd__sheet_half_list_end(&r, l);
        rd__perf_stamp(s_cl, RD_PERF_TS_LIST0 + (uint32_t)l);
        /* the next list's work is the effect of the target in force, not
         * of this list's last post sprite: the motion blur, the last sprite
         * of list 7, would otherwise take every list up to the next TARGET
         * (list 12's) with it */
        r.perfPost = r.perfTargetEffect;
        if (g_rdWin.stop) {
            break;
        }
    }
    if (!g_rdWin.stop) {
        rd__crack_fill_late(&r, s_ms.active); /* held to the end */
        rd__late_pass_defer_end(&r);          /* a glow paste deferred (rd_late_pass.c) */
    }
    msaaEnd(&r,
            RD_MSAA_CLOSE_END); /* an epoch still open: SCENE resolved before anything reads it */
    endPass(&r);
    rd__layer_end(&r);      /* SCENE's record its own again (rd_layer.c) */
    rd__floor_walk_end(&r); /* the rc bench's floor row: its extra pass, the walk's end */
    if (rd__adreno_probe_due(-1, NULL)) {
        rd__adreno_draw(&r, -1); /* the rc bench's adreno row: its pass after the walk */
    }
    rd__gpuclock_draw(&r); /* the rc bench's calibration pass (rd_gpuclock.h) */
    rd__store_plan_end();
    rd_cpu_picture(f->number); /* the walk's end: the picture's phases folded */
    rd__vu_skin_end();         /* outside every pass */
    s_ms.r = NULL;
    rd__fog_ro_walk_end(&r); /* the unit's pointer to this walk's record dropped (rd_fog_ro.c) */
    rd__diag_frame(f, s_ms.want);
    s_vpExact = false; /* the present sets its own viewports */
    rd__stats_here()->pipelines = rd__pipeline_count();
    rd__submit_frame(s_cl, doPresent, t, bind0); /* the present's pass, the submit, the present */
    return true;
}

/* ---------------------------------------------------------- camera probe */

bool rd__camera_probe(const RdCamera *cam, const float p[4], float out[3][4])
{
    if (!g_rd.hasDevice || !cam) {
        return false;
    }

    /* one pixel per float: column = component, row = mul(g_view, p),
     * mul(g_proj, mul(g_view, p)), mul(g_viewProj, p) */
    enum { PW = 4, PH = 3 };

    RhiTexture t = rhi_create_texture(&(RhiTextureDesc){PW, PH, 1, RHI_FMT_RGBA8_UNORM,
                                                        RHI_TEX_RENDER_TARGET | RHI_TEX_COPY_SRC,
                                                        "rd camera probe", 0});
    RhiState ts = RHI_STATE_UNDEFINED;
    if (!t.id) {
        return false;
    }
    rd__wait_frame();
    s_slot = g_rd.replayCounter % RHI_FRAMES_IN_FLIGHT;
    g_rd.replayCounter++;
    s_ringOff = 0;
    bool ok = rd__ensure_ring(64 * 1024);
    s_cl = ok ? rhi_begin_commands() : (RhiCommandList){0};
    ok = ok && s_cl.id;
    if (ok) {
        const RdCamera saved = s_replayCam;
        const int savedHas = s_hasReplayCam;
        rd__set_replay_camera(cam);
        rd__upload_dirty_textures(); /* the dummy texture group 2 binds */
        rd__transition(s_cl, t, &ts, RHI_STATE_RENDER_TARGET);
        RhiRenderPassDesc pd;
        memset(&pd, 0, sizeof(pd));
        pd.color[0].texture = t;
        pd.color[0].load = RHI_LOAD_CLEAR;
        pd.colorCount = 1;
        pd.width = PW;
        pd.height = PH;
        rhi_cmd_begin_render_pass(s_cl, &pd);
        RhiViewport vp = {0.0f, 0.0f, (float)PW, (float)PH, 0.0f, 1.0f};
        rhi_cmd_set_viewport(s_cl, &vp);
        const RhiRect sc = {0, 0, PW, PH};
        rhi_cmd_set_scissor(s_cl, &sc);
        RdPipeKeyInt k = rd__post_key(RD_VS_BLIT, RD_FS_CAMERA_PROBE, RHI_FMT_RGBA8_UNORM);
        RhiPipeline pipe = rd__get_pipeline(&k);
        if (pipe.id) {
            IcoDrawCB cb;
            memset(&cb, 0, sizeof(cb));
            memcpy(cb.param, p, sizeof(cb.param));
            cb.uvRect[2] = cb.uvRect[3] = 1.0f;
            cb.tex[0] = cb.tex[1] = cb.tex[2] = cb.tex[3] = 1.0f;
            rd__set_pipeline(s_cl, pipe, &k);
            rd__bind_uniform(s_cl, 0, rd__frame_group(PW, PH, 0.0f, 0.0f));
            rd__bind_uniform(s_cl, 1, rd__draw_group(&cb));
            rhi_cmd_set_bind_group(
                s_cl, 2,
                rd__tex_group(g_rd.dummy, rd__sampler(RD_FILTER_NEAREST, RD_FILTER_NEAREST,
                                                      RD_WRAP_CLAMP, RD_WRAP_CLAMP)));
            drawCmd(s_cl, 3, 0, 1);
        }
        rhi_cmd_end_render_pass(s_cl);
        rhi_end_commands(s_cl);
        rhi_submit(s_cl);
        s_replayCam = saved;
        s_hasReplayCam = savedHas;
        ok = pipe.id != 0;
    }
    uint8_t px[PW * PH * 4];
    ok = ok && rd__read_rhi_texture(t, &ts, PW, PH, px, sizeof(px));
    rhi_wait_idle();
    rhi_destroy_texture(t);
    if (ok) {
        for (int r = 0; r < PH; r++) {
            for (int c = 0; c < PW; c++) {
                const uint8_t *b = &px[(r * PW + c) * 4];
                const uint32_t bits = (uint32_t)b[0] | ((uint32_t)b[1] << 8) |
                                      ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
                memcpy(&out[r][c], &bits, 4);
            }
        }
    }
    return ok;
}

/* ------------------------------------------------- for rd_replay_vu.c
 * The replay's own helpers the VU draws call (rd_replay.h). */
void rd__replay_begin_pass(Replay *r, RdTargetRec *c, RdTargetRec *d, uint32_t cid, uint32_t did,
                           RhiLoadOp colorLoad, const float clear[4], RhiLoadOp depthLoad,
                           float clearDepth, bool storage)
{
    beginPass(r, c, d, cid, did, colorLoad, clear, depthLoad, clearDepth, storage);
}

RhiBindGroup rd__replay_bind_draw_keep(Replay *r, const DrawSetup *ds)
{
    return bindDrawKeep(r, ds);
}

RhiBindGroup rd__replay_bind_group(RhiBindGroupLayout layout, const RhiBinding *b, uint32_t n)
{
    return bindGroup(layout, b, n);
}

uint32_t rd__replay_bind_epoch(void)
{
    return s_bindEpoch;
}

const void *rd__replay_pass_push(RdPassKind kind, uint32_t color, uint32_t cw, uint32_t ch,
                                 uint32_t depth, uint32_t dw, uint32_t dh, int storage, int post)
{
    return passPush(kind, color, cw, ch, depth, dw, dh, storage, post);
}

void rd__replay_dst_bind(Replay *r, const RdPipeKeyInt *k)
{
    dstBind(r, k);
}

void rd__replay_dst_pass_mode(Replay *r, const RdPipeKeyInt *k)
{
    dstPassMode(r, k);
}

int rd__replay_expand_passes(const Replay *r, const RdDrawPass *in, int n, RdDrawPass out[8])
{
    return expandPasses(r, in, n, out);
}

void rd__replay_fill_draw_cb(const Replay *r, const RdDrawPass *dp, const DrawSetup *ds,
                             IcoDrawCB *cb)
{
    fillDrawCB(r, dp, ds, cb);
}

bool rd__replay_prepare_draw(Replay *r, DrawSetup *ds, const RhiRect *dateArea)
{
    return prepareDrawEx(r, ds, dateArea, true); /* the VU draws: DATE may take the stencil */
}

uint32_t rd__replay_msaa_want(void)
{
    return s_ms.want;
}

bool rd__msaa_pair(RhiTexture t[2], RhiState *st[2], uint32_t *samples)
{
    t[0] = s_ms.color;
    t[1] = s_ms.depth;
    st[0] = &s_ms.colorState;
    st[1] = &s_ms.depthState;
    *samples = s_ms.samples;
    return s_ms.active && s_ms.depthLive && !s_ms.closing && !s_ms.internal;
}

void rd__msaa_close(Replay *r)
{
    msaaEnd(r, RD_MSAA_CLOSE_COUNTED);
}

/* rd_replay_tiler.c's and rd_fx_plan.c's helpers (rd_replay.h): the
 * functions of this file named beside them */
void rd__replay_flush_run(Replay *r)
{
    flushScreenRun(r);
    rd__replay_vu_flush(r); /* the VU draw merge's run (rd_replay_vu.c) */
}

void rd__replay_end_pass(Replay *r)
{
    rd__perf_hooks_end_note(RD_BREAK_SUB_ENDED);
    endPass(r);
}

void rd__replay_end_pass_for(Replay *r, uint32_t tex)
{
    rd__perf_hooks_end_note(RD_BREAK_SUB_ENDED);
    endPassFor(r, tex);
}

RhiBindGroup rd__replay_bind_draw(Replay *r, const DrawSetup *ds)
{
    return bindDraw(r, ds);
}

bool rd__replay_scissor(const Replay *r, const RdTargetRec *tc, RhiRect *sc)
{
    return scissorRect(r, tc, sc);
}

uint32_t rd__replay_blur_flags(const RdDrawState *d, uint32_t lines, int textured, int dstRead)
{
    return blurFlags(d, lines, textured, dstRead);
}

void rd__replay_blur_aux1(IcoDrawCB *cb)
{
    blurAux1(cb);
}

bool rd__replay_blur_covers(const Replay *r, const RdTargetRec *tc, const RdPostRec *p,
                            const RdDrawState *d, const RdPipeKeyInt *key, int useDepth)
{
    return blurCoversTarget(r, tc, p, d, key, useDepth);
}

bool rd__replay_blur_swap(Replay *r, RdTargetRec *tc)
{
    return blurSwapTarget(r, tc);
}

void rd__replay_swap_fresh_clear(void)
{
    s_swapFresh = 0;
}

bool rd__replay_take_snap(Replay *r, RdTargetRec *tc, RhiRect area)
{
    return takeSnap(r, tc, area);
}

int rd__replay_perf_target_post(const Replay *r, const RdCmd *c)
{
    return perfTargetPost(r, c);
}

void rd__replay_perf_post(Replay *r, int post)
{
    perfPost(r, post);
}

bool rd__replay_blur_fix128_skip(void)
{
    return s_blurFix128Skip;
}

bool rd__replay_exact_readable(uint32_t target)
{
    const RdTargetRec *c = rd__target_rec(target);
    return c && exactReadable(c);
}

RdUniform rd__replay_frame_of_target(const RdTargetRec *tc, float ox, float oy, float zScale,
                                     bool exact)
{
    const bool was = s_vpExact;
    s_vpExact = exact;
    const RdUniform u = frameGroupOf(tc, ox, oy, zScale);
    s_vpExact = was;
    return u;
}

RhiViewport rd__replay_exact_viewport(uint32_t w, uint32_t h)
{
    /* setViewport's exact form */
    const uint32_t pw = vpExtent(w), ph = vpExtent(h);
    const RhiViewport vp = {floorf(((float)w - (float)pw) * 0.5f),
                            floorf(((float)h - (float)ph) * 0.5f),
                            (float)pw,
                            (float)ph,
                            0.0f,
                            1.0f};
    return vp;
}
