/* rd_fx_plan.c: the frame-size post sprites' plan (rd_replay.h RdFxDraw,
 * rd__fx_plan_draw; rd_internal.h rd__fx_enumerate; RdProfile.fxPlan,
 * fxDstLocal; docs/port/RENDER_POST.md "Post passes").
 *
 * A staticBlur sprite (rd_replay.c doBlurSpriteDraw) that reads its
 * destination takes a snapshot of its target, or swaps it, and draws in a
 * pass of its own through fx_sprite_ps.  Where the same bytes come another
 * way, the plan draws it in the open pass, without the snapshot:
 *   constant  an untextured sprite whose blend leaves every colour channel
 *             either the destination for every Cd and Ad (identity) or one
 *             value for every Cd and Ad (constant), proved on the CPU over
 *             the 256 values of each (rd__fx_fold): drawn through
 *             fx_sprite_ps without the blend and the destination read, the
 *             constant channels as its colour and the identity ones masked
 *             (the colour mask A alone, or the whole one: cleanUpFB's two
 *             sprites and the glow's WORK0 fill, alpha written over a
 *             picture the blend keeps).  The alpha is As (with FBA's bit)
 *             either way; DATE and AFAIL RGB_ONLY, which read the
 *             destination's alpha, are not taken.  A sprite of the alpha
 *             alone without a Z test draws in the open pass on its target
 *             with that pass's depth attached, its test ALWAYS and no
 *             write (fxAttachDepth), instead of ending the pass for one
 *             without the depth: cleanUpFB's two sprites stay in the fog's
 *             pass on SCENE (on the PowerVR phone two of the glow's three
 *             full-size SCENE passes, each the picture loaded and stored)
 *   additive  the four premultiplied forms Cs * FIX + Cd, Cs * As + Cd,
 *             Cd - Cs * FIX, Cd - Cs * As under COLCLAMP 1 without PABE
 *             (the glow's paste, WORK3 into SCENE through FIX 128):
 *             fx_frame_ps writes |(A - B) C >> 7| (FXF_OUT_PREMUL) and the
 *             pipeline adds it to Cd (ONE, ONE) or takes it from Cd
 *             (reverse subtract), alpha ONE, ZERO.  The UNORM8 blender's
 *             sum of two k / 255 is the integer sum, clamped at 255 (at 0
 *             for the subtract), the GS's clamp; the subtract's term is the
 *             GS's ceil(Cs C / 128) (an arithmetic shift of the negative
 *             product), not the truncation the screen prims' fixed-function
 *             subtract carries (rd_dst_read.c)
 *   local     a sprite that reads its destination but not itself as a
 *             texture (the motion blur, DISPLAY's LERP FIX into SCENE),
 *             where the profile has fxDstLocal and the target's passes are
 *             readable (rd_replay.c rd__pass_wants_readable: the scene
 *             class under DATE's stencil path): fx_local_ps reads the
 *             destination as an input attachment inside the open pass
 *             after a by-region barrier (RHI_LOCAL_READ_COLOR), and a
 *             second (RHI_LOCAL_READ_BACK) orders its reads before the
 *             draws after it.  fx_rect_vs draws one triangle, so no
 *             fragment of the sprite reads a texel another wrote: the
 *             value SubpassLoad returns is the snapshot's
 *   alpha     a sprite that reads no destination, MODULATE with RGBAQ's RGB
 *             0 and no blend (the glow's mask, SCENE's alpha into WORK2):
 *             fx_frame_ps computes the alpha alone (FXF_ALPHA_ONLY), RGB 0
 *             as (t * 0) >> 7 is.  Not counted (it had no snapshot)
 * A sprite whose source target is still an attachment ends the open pass
 * for its read keeping a pending clear of another target
 * (rd__replay_end_pass_for, rd_replay.c endPassFor, as doBlurSpriteDraw):
 * the glow's WORK2 fill (fillWork2's sprite, a clear) is the load op of the
 * mask's pass, not a full-size pass of its own.
 * A sprite that samples the target it draws into keeps doBlurSpriteDraw's
 * path, and so does every sprite that reads its destination in a frame
 * with the MSAA epoch or under an exact blend the player opted into
 * (g_rd.dstMode).  The pipeline is looked up
 * before anything is recorded: a key that cannot be had leaves the sprite
 * to that path too.
 *
 * The above-1x composite's steps (rd__a1x_sprite_steps, sprite.hlsl
 * sprite_above1x), the reduction's black sprite as a clear
 * (rd__fx_reduction_clears) and the local read's self-test
 * (rd__fx_local_selftest) are here too: the frame-size draws' CPU side.
 *
 * Counters (rd.h RdPerfRecord.fxConstant, fxAdditive, fxLocal): the sprites
 * drawn each way (the black sprite's clear counts as a constant);
 * fxLocalDate those of fxLocal under DATE.
 *
 * DATE on a post sprite: fx_sprite_ps and its local twin test the
 * destination alpha's MSB against DATM in the shader (FXF_DATE), from the
 * snapshot or, by local read, from the attachment at the fragment's own
 * texel before the sprite writes it (one triangle: no other fragment of
 * the draw wrote it), the same value at the same point in the order.  So
 * a post sprite never takes DATE's stencil bit (rd_replay.c prepareDrawEx
 * with dateStencil is doScreen's and the VU draws' only), and with
 * fxDstLocal a DATE sprite needs no snapshot and no depth or stencil
 * bound for it: the pass binds the depth only for the sprite's Z test or
 * Z write (rd__blur_key).  The store plan counts a post sprite's DATE as
 * no touch of the depth (rd_store_plan.c planPost). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_adreno_rows.h"
#include "rd_aura_alpha.h" /* the aura's AURA_WORK into WORK0 at fixed taps */
#include "rd_const_spec.h"
#include "rd_mblur_pass.h" /* the motion blur by the constant blend in the open pass */
#include "rd_aura_move.h"  /* the aura's paste by the As blend in the open pass */
#include "rd_aura_cost.h"  /* the rc bench's splits of the move's paste */
#include "rd_aura_lerp.h"  /* the moved paste by its own entry */
#include "rd_mask_spec.h"
#include "rd_mblur_local.h"
#include "rd_glow_straight.h" /* the paste, the mask, the constant fold over their inside */
#include "rd_paste_spec.h"
#include "rd_perf_hooks.h"
#include "rd_post_cost.h" /* the rc bench's one-tap row (rd__sprite_above1x) */
#include "rd_replay.h"
#include "rd_shadowres.h" /* rd__shadow_fine_tex */

/* gs_math.hlsli gs_blend_term / gs_blend_factor: 0 Cs, 1 Cd, 2 (and 3) 0;
 * the factor 0 As, 1 Ad, 2 FIX */
static int fxTerm(uint32_t sel, int cs, int cd)
{
    return sel == 0u ? cs : (sel == 1u ? cd : 0);
}

static int fxFactor(uint32_t sel, int as, int ad, int fix)
{
    return sel == 0u ? as : (sel == 1u ? ad : fix);
}

/* gs_math.hlsli gs_blend_reg_ch: ((A - B) C >> 7) + D of the ALPHA register
 * reg on one channel (the shift arithmetic: the floor of the quotient),
 * clamped to 0..255 by COLCLAMP 1, wrapped to 8 bits by 0 */
static int fxBlendCh(uint32_t reg, int cs, int cd, int as, int ad, int fix, int clampMode)
{
    const int p = (fxTerm(reg & 3u, cs, cd) - fxTerm((reg >> 2) & 3u, cs, cd)) *
                  fxFactor((reg >> 4) & 3u, as, ad, fix);
    const int q = p >= 0 ? p / 128 : -((-p + 127) / 128);
    const int v = q + fxTerm((reg >> 6) & 3u, cs, cd);
    return clampMode ? (v < 0 ? 0 : (v > 255 ? 255 : v)) : (v & 255);
}

bool rd__fx_fold(const RdDrawState *d, const uint8_t rgba[4], uint8_t *identity, uint8_t rgb[3])
{
    const uint32_t reg =
        rd__alpha_register(d->blend < RD_BLEND_COUNT ? d->blend : RD_BLEND_LERP_AS);
    const int as = rgba[3];
    /* PABE: an As without its MSB writes Cs unblended (fx_sprite_ps pabeOff) */
    const bool pabeOff = d->pabe && (as & 0x80) == 0;
    const int adMax = ((reg >> 4) & 3u) == 1u ? 255 : 0; /* C = Ad: every Ad as well */
    *identity = 0;
    for (int ch = 0; ch < 3; ch++) {
        bool ident = true, constant = true;
        const int k =
            pabeOff ? rgba[ch] : fxBlendCh(reg, rgba[ch], 0, as, 0, d->blendFix, d->colclamp);
        for (int ad = 0; ad <= adMax && (ident || constant); ad++) {
            for (int cd = 0; cd < 256 && (ident || constant); cd++) {
                const int v = pabeOff
                                  ? rgba[ch]
                                  : fxBlendCh(reg, rgba[ch], cd, as, ad, d->blendFix, d->colclamp);
                ident = ident && v == cd;
                constant = constant && v == k;
            }
        }
        if (!ident && !constant) {
            return false;
        }
        if (ident) {
            *identity |= (uint8_t)(1u << ch);
        }
        rgb[ch] = (uint8_t)k;
    }
    return true;
}

/* the four premultiplied forms fx_frame_ps's FXF_OUT_PREMUL writes for
 * (A Cs or 0, B 0 or Cs, C As or FIX, D Cd): 1 the add, 2 the reverse
 * subtract, 0 none */
static int fxPremulForm(uint8_t blend)
{
    switch (blend) {
    case RD_BLEND_CS_FIX_ADD_CD: /* 0x68 */
    case RD_BLEND_CS_AS_ADD_CD:  /* 0x48 */
        return 1;
    case RD_BLEND_CD_SUB_CS_FIX: /* 0x62 */
    case RD_BLEND_CD_SUB_CS_AS:  /* 0x42 */
        return 2;
    default:
        return 0;
    }
}

enum {
    FX_CONSTANT = 0,
    FX_ADDITIVE = 1,
    FX_LOCAL = 2,
    FX_ALPHA = 3,
    FX_GLOW = 4,
    FX_SNAP = 5,
    FX_CLERP = 6, /* the motion blur by the constant blend (rd_mblur_pass.c) */
    FX_ALERP = 7  /* the aura's paste by the As blend in the open pass (rd_aura_move.c) */
};

/* once a run each: what the plan drew, for a reporter's log */
static void fxNote(int kind)
{
    static bool said[4];
    static const char *const kWhat[4] = {
        "the constant fold (a masked draw in the open pass)",
        "the premultiplied blend (the fixed-function ONE/ONE or reverse subtract in the open pass)",
        "the destination by local read (fx_local_ps in the open pass)",
        "the alpha alone (fx_frame_ps)",
    };
    if (kind >= 0 && kind < 4 && !said[kind]) {
        said[kind] = true;
        rd__log("fx plan: a staticBlur sprite drawn by %s, without its snapshot (reported once)",
                kWhat[kind]);
    }
}

/* The pass the draw lands in is readable (local read): the one open on its
 * target and depth, or the one bindDraw begins (no MSAA epoch: the caller
 * checked) */
static bool fxPassReadable(const Replay *r, const RdFxDraw *x)
{
    const uint32_t tdId = x->useDepth ? r->st.depth : 0u;
    if (r->passOpen && r->passColor == r->st.color && r->passDepth == tdId && !r->passStorage) {
        return r->passReadable != 0;
    }
    return rd__pass_wants_readable(x->tc);
}

/* The glow's paste deferred to the aura's paste pass (rd_late_pass.c,
 * RD_LATE_DEFER): its fxDraw arguments and every input they point at,
 * copied when the premultiplied add would have drawn it (fxDeferTake), and
 * drawn by rd__fx_defer_draw under its own state, the command order taken
 * back to its own (g_rdStoreOrd: the pass area and the store plan read the
 * pass the draw begins, or joins, as begun at the paste) */
/* the aura's paste split (rd_aura_paste.c): the draw's texel rows, the
 * scissor fxDraw sets just before it draws (the sprite's own scissor is the
 * whole target there: rd_aura_paste.c planPaste) */
static struct {
    bool on;
    RhiRect rect;
} s_clip;

/* the aura's paste split without the local read (fxAuraSplitSnap): the
 * band's draw reads its destination from the target's snapshot (s_snapDst),
 * and the command draws more than one sprite into the pass (s_many: no
 * last-store promise, rd_pass_cut.c rd__last_store_post) */
static bool s_snapDst, s_many;

static struct {
    bool on, drawing;
    uint32_t replay, ord;
    RdFxDraw x;
    RdPostRec p;
    RdDrawState d;
    RdPipeKeyInt key, xkey;
    float uv[4];
    RdStateBlock st;
    uint32_t set, clear;
} s_def;

static bool fxDraw(Replay *r, const RdFxDraw *x, const RdPipeKeyInt *key, uint32_t set,
                   uint32_t clear, const uint8_t *col, int local, int kind, const uint32_t *words,
                   RdTargetRec *t2);

/* the paste x copied (its source made readable: nothing touches it until
 * it is drawn, rd_late_pass.c's class) instead of drawn: true when taken */
static bool fxDeferTake(Replay *r, const RdFxDraw *x, const RdPipeKeyInt *key, uint32_t set,
                        uint32_t clear)
{
    if (s_def.drawing || s_def.on || !rd__late_pass_defer_wanted(r, x->f, x->c) ||
        key->depthFmt != RHI_FMT_UNKNOWN) {
        return false;
    }
    s_def.on = true;
    s_def.replay = g_rd.replayCounter;
    s_def.ord = g_rdStoreOrd;
    s_def.p = *x->p;
    s_def.d = *x->d;
    s_def.key = *key;
    s_def.xkey = *x->key;
    memcpy(s_def.uv, x->uv, sizeof(s_def.uv));
    s_def.st = r->st;
    s_def.set = set;
    s_def.clear = clear;
    s_def.x = *x;
    s_def.x.p = &s_def.p;
    s_def.x.d = &s_def.d;
    s_def.x.key = &s_def.xkey;
    s_def.x.uv = s_def.uv;
    if (key->gs.colorMask & 8) {
        r->writeSerial++; /* SCENE's alpha changes here in the order (DATE's snapshot) */
    }
    rd__crack_fill_unarm_glow(); /* a held fill waits on to the aura's paste with it */
    rd__late_pass_deferred_taken();
    return true;
}

uint32_t rd__fx_defer_ord(void)
{
    return s_def.ord;
}

bool rd__fx_defer_on(void)
{
    return s_def.on && s_def.replay == g_rd.replayCounter;
}

const RdTargetRec *rd__fx_defer_src(void)
{
    return s_def.on ? s_def.x.src : NULL;
}

void rd__fx_defer_draw(Replay *r, bool landed)
{
    if (!s_def.on) {
        return;
    }
    s_def.on = false;
    if (s_def.replay != g_rd.replayCounter) {
        return; /* taken in another replay (none reaches here: the walk's end draws it) */
    }
    const RdStateBlock st = r->st;
    const int mirror = r->mirror, half = r->halfAdded;
    const uint32_t ord = g_rdStoreOrd;
    r->st = s_def.st;
    r->mirror = 0;
    g_rdStoreOrd = s_def.ord;
    s_def.drawing = true;
    const bool clip = s_clip.on; /* the aura's split's rows are not the glow paste's */
    s_clip.on = false;
    const bool drawn =
        fxDraw(r, &s_def.x, &s_def.key, s_def.set, s_def.clear, NULL, 0, FX_ADDITIVE, NULL, NULL);
    s_def.drawing = false;
    s_clip.on = clip;
    g_rdStoreOrd = ord;
    r->st = st;
    r->mirror = mirror;
    r->halfAdded = half;
    rd__late_pass_deferred_drawn(landed, drawn);
}

/* The sprite drawn as doBlurSpriteDraw draws it, through key, without the
 * snapshot: its flags with set added and clear taken away, RGB col (NULL:
 * RGBAQ's), and, with local, the destination as the input attachment.
 * False when the pipeline is not there or the pass is not readable
 * (nothing recorded: doBlurSpriteDraw draws it); true when drawn or when
 * the scissor leaves nothing to draw. */
static bool fxDraw(Replay *r, const RdFxDraw *x, const RdPipeKeyInt *key, uint32_t set,
                   uint32_t clear, const uint8_t *col, int local, int kind, const uint32_t *words,
                   RdTargetRec *t2)
{
    RhiPipeline pipe = rd__get_pipeline(key);
    if (!pipe.id || (local && !fxPassReadable(r, x))) {
        return false;
    }
    RhiTexture srcTex = x->srcTex;
    if (x->src) {
        if (x->src->colorState != RHI_STATE_SHADER_READ) {
            /* as doBlurSpriteDraw: a pending clear of the target (the glow's
             * WORK2 fill before its mask) stays the load op of the pass the
             * draw begins, not a full-size pass of its own */
            rd__replay_end_pass_for(r, x->src->color.id);
            rd__transition(rd__replay_cl(), x->src->color, &x->src->colorState,
                           RHI_STATE_SHADER_READ);
        }
        srcTex = x->src->color;
    }
    if (t2 && t2->colorState != RHI_STATE_SHADER_READ) {
        /* the glow fold's WORK2 (t2: fx_glow_mask's kept texels), made
         * readable as the source is */
        rd__replay_end_pass_for(r, t2->color.id);
        rd__transition(rd__replay_cl(), t2->color, &t2->colorState, RHI_STATE_SHADER_READ);
    }
    DrawSetup ds;
    memset(&ds, 0, sizeof(ds));
    ds.tc = x->tc;
    /* the depth the key has: the draw's own (x->useDepth), or the open
     * pass's that the constant fold draws in without using it
     * (fxDepthAttached) */
    ds.tdId = key->depthFmt != RHI_FMT_UNKNOWN ? r->st.depth : 0;
    ds.depthFmt = (RhiFormat)key->depthFmt;
    ds.tex = local ? g_rd.dummy : srcTex;
    ds.dateTex = t2 ? t2->color : s_snapDst ? x->tc->snap : g_rd.dummy;
    ds.tw = x->tw;
    ds.th = x->th;
    ds.textured = x->textured;
    ds.screenCopy = 1; /* a post sprite: target texels onto screen pixels */
    /* the last store (rd_pass_cut.c): without the local read the pass this
     * bindDraw begins records the sprite's draw and nothing else of the
     * command (every return below the bind is true, the source made
     * readable above); not for a kind whose caller may draw again in the
     * command (rd_blur_border.c: the reduction's strips, a textured flare's
     * or bloom's glow edge; rd_blur_smooth.c: Motion blur: Smooth) */
    const uint8_t post = x->c->b[0];
    const bool alone = post != RD_POST_REDUCTION && post != RD_POST_MOTION_BLUR &&
                       !(r->st.ds.texEnabled && (post == RD_POST_FLARE || post == RD_POST_BLOOM));
    if (kind == FX_ADDITIVE && fxDeferTake(r, x, key, set, clear)) {
        return true; /* the glow's paste deferred to the aura's paste pass (rd_late_pass.c) */
    }
    if (kind == FX_ADDITIVE && rd__crack_fill_glow_due()) {
        /* a crack fill the late pass held for the glow's paste
         * (rd_late_pass.c): its first draw, the pass (SCENE's colour alone)
         * begun here as bindDraw would begin it */
        rd__crack_fill_in_pass(r, ds.tdId);
    }
    rd__last_store_post(!local && alone && !s_many);
    if (local) {
        /* the crack fill armed for this pass (the aura's paste): its first
         * draw, the pass begun here as bindDraw would begin it */
        rd__crack_fill_in_pass(r, ds.tdId);
        /* the glow's paste deferred to it (rd_late_pass.c), after the fill:
         * the paste's order in the frame */
        if (rd__fx_defer_on() && rd__late_pass_defer_lands()) {
            rd__fx_defer_draw(r, true);
            rd__last_store_post(false);
        }
    }
    RhiBindGroup g2 = rd__replay_bind_draw(r, &ds);
    rd__last_store_post(false);
    if (!g2.id) {
        return true; /* the scissor leaves nothing: nothing drawn, as doBlurSpriteDraw */
    }
    RhiCommandList cl = rd__replay_cl();
    if (local) {
        if (!r->passOpen || !r->passReadable || r->passColor != r->st.color) {
            static bool logged; /* fxPassReadable said otherwise: the snapshot draws it */
            if (!logged) {
                logged = true;
                rd__log("fx plan: the pass a sprite landed in is not readable: drawn through "
                        "its snapshot (reported once)");
            }
            return false;
        }
        RhiBinding b[2];
        memset(b, 0, sizeof(b));
        b[0].slot = 1;
        b[0].type = RHI_BIND_INPUT_ATTACHMENT;
        b[0].texture = x->tc->color;
        b[1].slot = 2;
        b[1].type = RHI_BIND_SAMPLED_TEXTURE;
        b[1].texture = x->textured ? srcTex : g_rd.dummy;
        g2 = rd__replay_bind_group(g_rd.layoutLocal, b, 2);
        if (!g2.id) {
            return false;
        }
    }
    /* doBlurSpriteDraw's DrawCB (fx_sprite.hlsl) */
    const RdDrawState *d = x->d;
    const RdPostRec *p = x->p;
    IcoDrawCB cb;
    memset(&cb, 0, sizeof(cb));
    uint32_t fl = rd__replay_blur_flags(d, p->lines, x->textured, x->dstRead);
    if (x->steps) {
        fl |= RD_FXF_ABOVE1X;
        g_rd.above1xDraws++;
    }
    fl = (fl | set) & ~clear;
    cb.col[0] = col ? col[0] : p->rgba[0];
    cb.col[1] = col ? col[1] : p->rgba[1];
    cb.col[2] = col ? col[2] : p->rgba[2];
    cb.col[3] = p->rgba[3];
    cb.mode[0] = fl;
    cb.mode[1] = d->texa | (x->tfmt << 8);
    cb.mode[2] =
        d->test.atst | ((uint32_t)(d->test.ate != 0) << 8) | ((uint32_t)d->test.afail << 16);
    cb.mode[3] = d->test.aref;
    cb.blend[0] = rd__alpha_register(d->blend < RD_BLEND_COUNT ? d->blend : RD_BLEND_LERP_AS);
    cb.blend[1] = d->blendFix;
    cb.blend[2] = d->colclamp;
    cb.blend[3] = p->z;
    memcpy(cb.uvRect, x->uv, sizeof(cb.uvRect));
    cb.tex[0] = p->scalar[0];
    cb.tex[1] = p->scalar[1];
    cb.tex[2] = (float)x->tw;
    cb.tex[3] = (float)x->th;
    cb.scale[0] = x->src ? x->src->sx : 1.0f;
    cb.scale[1] = x->src ? x->src->sy : 1.0f;
    if (x->src && x->src->ox > 0.0f) {
        cb.scale[2] =
            x->src->ox / (float)x->src->tw; /* Full pixel (fx_sprite.hlsl fx_src_crop16) */
    }
    cb.scale[3] = (float)x->steps; /* below 2^24: exact */
    memcpy(cb.param, p->rect, sizeof(cb.param));
    rd__replay_blur_aux1(&cb);
    if (words) {
        /* FXF_GLOW_MASK's words (rd_glow_fold.c, fx_sprite.hlsl
         * fx_glow_mask), in fields fx_sprite_ps reads only for what the
         * sprite does not do (no FXF_FOLD, FXF_ABE or FXF_OUT_PREMUL; TEX0's
         * size in aux1.zw, computed above) */
        memcpy(cb.aux0, words, sizeof(cb.aux0));
        memcpy(cb.blend, &words[4], 3 * sizeof(uint32_t));
        memcpy(cb.tex, &words[7], 2 * sizeof(float));
    }
    if (local) {
        rd__replay_flush_run(r); /* the run's draws before the read */
        rhi_cmd_local_read_barrier(cl, RHI_LOCAL_READ_COLOR);
    }
    if (s_clip.on) {
        rhi_cmd_set_scissor(cl, &s_clip.rect); /* the aura's split: these rows alone */
    }
    /* the premultiplied add through fx_paste_ps where its gate takes the
     * DrawCB (rd_paste_spec.c: fx_frame_ps's paste path alone, the same
     * bytes); else fx_frame_ps as looked up above */
    RdPipeKeyInt specKey;
    const RdPipeKeyInt *drawKey = key;
    if (kind == FX_ADDITIVE) {
        /* the aura's AURA_WORK into WORK0 above 1x through fx_aura_alpha_ps
         * where its gate takes the DrawCB (rd_aura_alpha.c: fx_frame_ps's
         * alpha alone at fixed taps, the same bytes); else the paste's */
        if (!rd__aura_alpha_pipe(&cb, key, &pipe, &specKey, &drawKey)) {
            pipe = rd__paste_spec_pipe(&cb, key, pipe, &specKey, &drawKey);
        }
    } else if (kind == FX_CONSTANT) {
        /* the alpha alone through fx_const_ps where its gate takes the
         * DrawCB (rd_const_spec.c: fx_sprite_ps's coverage test and colour
         * alone, the same bytes) */
        pipe = rd__const_spec_pipe(&cb, key, pipe, &specKey, &drawKey);
    } else if (kind == FX_ALPHA) {
        /* the glow's mask through fx_mask_ps where its gate takes the DrawCB
         * (rd_mask_spec.c: fx_frame_ps's alpha alone, the same bytes) */
        pipe = rd__mask_spec_pipe(&cb, key, pipe, &specKey, &drawKey);
    } else if (kind == FX_LOCAL) {
        /* the motion blur on the local read through fx_local_mblur_ps where
         * its gate takes the DrawCB (rd_mblur_local.c: fx_local_ps's motion
         * blur alone, the same bytes) */
        pipe = rd__mblur_local_pipe(&cb, x->c->b[0], key, pipe, &specKey, &drawKey);
    } else if (kind == FX_ALERP) {
        /* the aura's moved paste through fx_aura_lerp_ps where its gate takes
         * the DrawCB (rd_aura_lerp.c: fx_frame_ps's As factor form alone, the
         * same bytes); else the rc bench's fx_frame_noload_ps row where in
         * force (rd_aura_cost.h RD_AC_NOLOAD), else fx_frame_ps */
        if (rd__aura_lerp_pipe(&cb, key, &pipe, &specKey, &drawKey)) {
            (void)rd__aura_cost_take(RD_AC_LEAN);
        } else {
            rd__aura_cost_kept(RD_AC_LEAN, "fx_aura_lerp_ps not taken (its \"aura lerp:\" "
                                           "line says why)");
            (void)rd__aura_noload_pipe(key, &pipe, &specKey, &drawKey);
        }
    }
    rd__set_pipeline(cl, pipe, drawKey);
    if (kind == FX_CLERP) {
        rd__mblur_pass_bind(cl, d->blendFix); /* the blend constant FIX / 128 */
    }
    rd__bind_uniform(cl, 0, r->frameBG);
    const RdUniform du = rd__draw_group(&cb);
    rd__bind_uniform(cl, 1, du);
    rhi_cmd_set_bind_group(cl, 2, g2);
    /* the paste, the mask and the constant fold with their inside by a
     * straight-line entry where its gate takes the sprite, the rest by the
     * entry bound above (rd_glow_straight.c) */
    if (local || !rd__glow_straight_draw(r, cl, &cb, drawKey, x->tc,
                                         s_clip.on ? s_clip.rect : r->sc, du, g2)) {
        rd__replay_draw(cl, 3, 0, 1);
    }
    if (local) {
        rhi_cmd_local_read_barrier(cl, RHI_LOCAL_READ_BACK);
    }
    rd__stats_here()->draws++;
    if (key->gs.colorMask & 8) {
        r->writeSerial++;
    }
    if (kind == FX_CONSTANT) {
        g_rdPerf.fxConstant++;
    } else if (kind == FX_ADDITIVE) {
        g_rdPerf.fxAdditive++;
    } else if (kind == FX_LOCAL) {
        g_rdPerf.fxLocal++;
        /* DATE tested in fx_local_ps against the alpha it reads (FXF_DATE) */
        g_rdPerf.fxLocalDate += d->test.date != RD_DATE_OFF;
    }
    fxNote(kind);
    return true;
}

/* The constant fold's key in a pass with a depth it does not use: the
 * depth attached, its test ALWAYS and its write off (rd_pipeline.c
 * pipelineDesc: the test on with compare ALWAYS, which passes every
 * fragment and writes nothing), so the same colour bytes as the key
 * without the depth.  rd__fx_enumerate lists it. */
static void fxDepthAttached(RdPipeKeyInt *k)
{
    k->depthFmt = (uint8_t)RHI_FMT_D32F_S8;
    k->gs.ztst = RD_ZTST_ALWAYS;
    k->gs.zwrite = RD_ZWRITE_OFF;
}

/* once a run: the constant fold drawn in the open pass with its depth
 * attached (a reporter's log says the glow's SCENE passes went) */
static void fxAttachedNote(const Replay *r)
{
    static bool said;
    if (!said) {
        said = true;
        rd__log("fx plan: a staticBlur sprite without a Z test drawn by the constant fold in the "
                "open pass on %s with its depth attached and unused, not in a pass of its own "
                "(the glow's cleanUpFB in the fog's pass; reported once)",
                rd__target_name(r->st.color));
    }
}

/* Whether a sprite that uses no depth draws in the open pass with its
 * depth attached (fxDepthAttached) instead of ending it and beginning one
 * without the depth: the open pass is on the sprite's colour target with
 * the state's depth (of the target's size: x->td), single-sampled, not a
 * storage pass.  cleanUpFB's two sprites into SCENE after the fog
 * (staticBlur.c: the first without the Z test, the second under GEQUAL)
 * then stay in the fog's pass: on a tile-based GPU two passes fewer, each a
 * load and a store of the whole picture (10 MB each way at 2364 x 1080) */
static bool fxAttachDepth(const Replay *r, const RdFxDraw *x)
{
    return !x->useDepth && x->td && r->st.depth != 0 && r->passOpen &&
           r->passColor == r->st.color && r->passDepth == r->st.depth && !r->passStorage &&
           g_rd.passSamples <= 1u;
}

/* the constant fold of an untextured blending sprite: -1 not taken, else
 * whether it was drawn (1) */
static int fxConstantDraw(Replay *r, const RdFxDraw *x)
{
    uint8_t ident = 0, rgb[3];
    if (!rd__fx_fold(x->d, x->p->rgba, &ident, rgb)) {
        return -1;
    }
    RdPipeKeyInt k = *x->key;
    const uint8_t mask = (uint8_t)(k.gs.colorMask & ~ident);
    if (mask == 0 && !(x->useDepth && k.gs.zwrite == RD_ZWRITE_ON)) {
        g_rdPerf.fxConstant++; /* it writes nothing that changes: no draw */
        fxNote(FX_CONSTANT);
        return 1;
    }
    if (mask != 8u && mask != 0xFu) {
        return -1; /* a mask the start-up set has no key of */
    }
    k.gs.colorMask = mask;
    /* the alpha alone in the open pass with its depth (the start-up set
     * has that key: rd__fx_enumerate) */
    const bool attached = mask == 8u && fxAttachDepth(r, x);
    if (attached) {
        fxDepthAttached(&k);
    }
    if (fxDraw(r, x, &k, 0, RD_FXF_ABE | RD_FXF_DST | RD_FXF_PABE, rgb, 0, FX_CONSTANT, NULL,
               NULL)) {
        if (attached) {
            fxAttachedNote(r);
        }
        return 1;
    }
    return -1;
}

/* The way fxPlanDraw takes for a sprite that reads its destination is the
 * local read (the constant fold and the premultiplied blend not before
 * it): the crack fill armed for the aura's paste is then drawn first in
 * that pass (fxDraw, rd_crack_fill.c rd__crack_fill_in_pass) */
static bool fxLocalNext(const RdFxDraw *x)
{
    const RdDrawState *d = x->d;
    const bool rgbOnly = d->test.ate && d->test.afail == RD_AFAIL_RGB_ONLY;
    const bool dstAlpha = d->test.date != RD_DATE_OFF || rgbOnly;
    if (!g_rd.profile.fxPlan || !g_rd.hasDevice || x->selfSample || !x->dstRead ||
        g_rd.dstMode != RD_BLEND_EXACT_OFF || rd__replay_msaa_want() > 1u) {
        return false;
    }
    uint8_t ident = 0, rgb[3];
    if (!x->textured && d->abe && !dstAlpha && rd__fx_fold(d, x->p->rgba, &ident, rgb)) {
        return false; /* the constant fold first */
    }
    const int form = d->abe ? fxPremulForm(d->blend) : 0;
    if (form && !d->pabe && d->colclamp && !dstAlpha && g_rd.fs[RD_FS_FX_FRAME].id) {
        return false; /* the premultiplied blend first */
    }
    return g_rd.profile.fxDstLocal && g_rd.fs[RD_FS_FX_LOCAL].id && g_rd.layoutLocal.id;
}

/* The way fxPlanDraw takes for the glow's paste a held crack fill is armed
 * for (rd_late_pass.c) is the premultiplied add (the constant fold not
 * before it): the fill is drawn first in that pass (fxDraw) */
static bool fxAdditiveNext(const RdFxDraw *x)
{
    const RdDrawState *d = x->d;
    const bool rgbOnly = d->test.ate && d->test.afail == RD_AFAIL_RGB_ONLY;
    const bool dstAlpha = d->test.date != RD_DATE_OFF || rgbOnly;
    if (!g_rd.profile.fxPlan || !g_rd.hasDevice || x->selfSample || !x->dstRead ||
        g_rd.dstMode != RD_BLEND_EXACT_OFF || rd__replay_msaa_want() > 1u) {
        return false;
    }
    uint8_t ident = 0, rgb[3];
    if (!x->textured && d->abe && !dstAlpha && rd__fx_fold(d, x->p->rgba, &ident, rgb)) {
        return false; /* the constant fold first */
    }
    const int form = d->abe ? fxPremulForm(d->blend) : 0;
    return form && !d->pabe && d->colclamp && !dstAlpha && g_rd.fs[RD_FS_FX_FRAME].id;
}

static bool fxPlanDraw(Replay *r, const RdFxDraw *x);

bool rd__fx_plan_draw(Replay *r, const RdFxDraw *x)
{
    rd__aura_paste_observe(r, x); /* the aura's paste's proof (rd_aura_paste.c) */
    /* the crack fill armed for this sprite's pass (rd_crack_fill.c: the
     * aura's paste, or the glow's for a fill the late pass held): taken by
     * the local read's pass or the premultiplied add's; drawn any other
     * way the sprite comes after the fill's own pass */
    const bool paste = rd__crack_fill_paste_due();
    if (paste && !fxLocalNext(x) && !(rd__crack_fill_glow_due() && fxAdditiveNext(x))) {
        rd__crack_fill_paste_late(r, "the paste reads its destination through a snapshot");
    }
    /* the glow's paste deferred to this paste's pass (rd_late_pass.c) and
     * the pass taken another way: the glow's paste first, in its order */
    const bool defer = rd__fx_defer_on() && rd__late_pass_defer_lands();
    if (defer && !fxLocalNext(x)) {
        rd__fx_defer_draw(r, false);
    }
    const bool drawn = fxPlanDraw(r, x);
    if (paste) {
        rd__crack_fill_paste_late(r, "the paste's local read was not taken");
    }
    if (defer && rd__fx_defer_on()) {
        rd__fx_defer_draw(r, false); /* not drawn in the pass: before the paste's own draw */
    }
    return drawn;
}

/* The glow's reduction WORK2 -> WORK0 with its mask computed in its box
 * (rd_glow_fold.c): the sprite as doBlurSpriteDraw has it, SCENE its
 * texture instead of WORK2 (WORK2 has SCENE's size, scale and crop, so the
 * DrawCB's t1 fields are the same), through fx_frame_ps with
 * FXF_GLOW_MASK and the mask's words.  False: not this sprite, or the fill
 * and the mask drawn first after all (rd__glow_fold_undo) for
 * doBlurSpriteDraw to read WORK2 as before */
static bool fxGlowFold(Replay *r, const RdFxDraw *x)
{
    uint32_t words[RD_GLOW_FOLD_WORDS];
    RdTargetRec *scene = NULL, *kept = NULL;
    if (!rd__glow_fold_due(r, x, words, &scene, &kept)) {
        return false;
    }
    RdFxDraw y = *x;
    y.src = scene;
    y.srcTex = scene->color;
    RdPipeKeyInt k = *x->key;
    k.fs = RD_FS_FX_FRAME; /* the alpha alone's key (rd__fx_enumerate) */
    if (g_rd.fs[RD_FS_FX_FRAME].id &&
        fxDraw(r, &y, &k, RD_FXF_GLOW_MASK | (kept ? RD_FXF_GLOW_KEPT : 0u), 0, NULL, 0, FX_GLOW,
               words, kept)) {
        rd__glow_fold_drawn();
        return true;
    }
    rd__glow_fold_undo(r, "fx_frame_ps's pipeline is not there");
    return false;
}

/* fxDraw under the split's rows [y0, y1) of x's target (none: no draw) */
static bool fxDrawRows(Replay *r, const RdFxDraw *x, const RdPipeKeyInt *key, uint32_t set,
                       uint32_t clear, const uint8_t *col, int local, int kind, uint32_t y0,
                       uint32_t y1)
{
    if (y1 <= y0) {
        return true;
    }
    s_clip.on = true;
    s_clip.rect = (RhiRect){0, (int32_t)y0, x->tc->tw, y1 - y0};
    const bool drawn = fxDraw(r, x, key, set, clear, col, local, kind, NULL, NULL);
    s_clip.on = false;
    return drawn;
}

/* The aura's paste split (rd_aura_paste.c): its rows [c0, c1) of SCENE as
 * the alpha alone (the constant fold of the sprite untextured with RGBAQ's
 * alpha 0: rd_aura_paste.c proved every tap there alpha 0, so the paste's
 * As is 0, its RGB Cd and its alpha 0), the other rows as the paste by the
 * local read (kl), scissored.  The paste's first local draw takes the pass's
 * first draws (a held crack fill, a deferred glow paste: rd_late_pass.c),
 * as the whole paste's does; with no band they are drawn first here.  -1:
 * not planned or not drawable (the whole paste as before) */
static int fxAuraSplit(Replay *r, const RdFxDraw *x, const RdPipeKeyInt *kl)
{
    uint32_t c0, c1;
    if (!rd__aura_paste_due(x, &c0, &c1)) {
        return -1;
    }
    RdPipeKeyInt kc = *x->key;
    kc.gs.colorMask = 8; /* the constant fold's key: the alpha alone (rd__fx_enumerate) */
    const uint32_t th = x->tc->th;
    if (c1 > th || !rd__get_pipeline(kl).id || !rd__get_pipeline(&kc).id || !fxPassReadable(r, x)) {
        rd__aura_paste_kept(RD_AP_WHY_LOCAL);
        return -1;
    }
    if (c0 > 0 && !fxDrawRows(r, x, kl, 0, 0, NULL, 1, FX_LOCAL, 0, c0)) {
        rd__aura_paste_kept(RD_AP_WHY_LOCAL);
        return -1; /* nothing drawn: the whole paste's path */
    }
    if (c1 < th && !fxDrawRows(r, x, kl, 0, 0, NULL, 1, FX_LOCAL, c1, th) && c0 == 0) {
        rd__aura_paste_kept(RD_AP_WHY_LOCAL);
        return -1;
    }
    if (c0 == 0 && c1 == th) {
        /* no band: the pass's first draws, as the paste's local draw takes them */
        rd__crack_fill_in_pass(r, 0);
        if (rd__fx_defer_on() && rd__late_pass_defer_lands()) {
            rd__fx_defer_draw(r, true);
        }
    }
    /* the alpha alone: the sprite untextured, RGBAQ's alpha 0 */
    RdFxDraw y = *x;
    RdPostRec p = *x->p;
    p.rgba[3] = 0;
    y.p = &p;
    y.textured = 0;
    y.src = NULL;
    y.srcTex = g_rd.dummy;
    y.steps = 0;
    uint8_t ident = 0, rgb[3];
    const bool fold = rd__fx_fold(x->d, p.rgba, &ident, rgb) && (ident & 7u) == 7u;
    if (!fold || !fxDrawRows(r, &y, &kc, 0, RD_FXF_ABE | RD_FXF_DST | RD_FXF_PABE, rgb, 0,
                             FX_CONSTANT, c0, c1)) {
        /* not drawn so after all: those rows as the paste, in the same pass */
        fxDrawRows(r, x, kl, 0, 0, NULL, 1, FX_LOCAL, c0, c1);
        rd__aura_paste_kept(RD_AP_WHY_FORM);
        return 1;
    }
    rd__aura_paste_split(c0, c1, th);
    return 1;
}

/* The aura's paste split without the local read (RdProfile.auraBand;
 * rd_aura_paste.c planned it, rd__aura_paste_snap_form): the band's rows of
 * SCENE (those outside [c0, c1), their bounding rows in one copy) copied
 * into SCENE's snapshot at their own place (takeSnap, which ends the open
 * pass first), then in one pass the band drawn as doBlurSpriteDraw draws
 * the whole paste on this device (its key, its DrawCB, fx_sprite_ps
 * reading the destination from the snapshot at the fragment's own texel:
 * the copy holds every texel the band reads, as the swap's old colour
 * held them), scissored to its rows, and the rows [c0, c1) as the alpha
 * alone (fxAuraSplit's constant fold, its key in the start-up set).  The
 * rows are disjoint, so their order leaves the same bytes; the band is
 * drawn first so that FEED128 is made readable before the pass begins.
 * -1: not planned or not drawable (nothing drawn: the whole paste as
 * before) */
static int fxAuraSplitSnap(Replay *r, const RdFxDraw *x)
{
    uint32_t c0, c1;
    if (!rd__aura_paste_due(x, &c0, &c1)) {
        return -1;
    }
    RdTargetRec *tc = x->tc;
    const uint32_t th = tc->th;
    RdPipeKeyInt kc = *x->key;
    kc.gs.colorMask = 8; /* the constant fold's key: the alpha alone (rd__fx_enumerate) */
    RdFxDraw y = *x;
    RdPostRec p = *x->p;
    p.rgba[3] = 0;
    y.p = &p;
    y.textured = 0;
    y.src = NULL;
    y.srcTex = g_rd.dummy;
    y.steps = 0;
    uint8_t ident = 0, rgb[3];
    const bool fold = rd__fx_fold(x->d, p.rgba, &ident, rgb) && (ident & 7u) == 7u;
    if (c1 > th || c0 >= c1 || !fold || !rd__aura_paste_snap_form(x) ||
        !rd__get_pipeline(x->key).id || !rd__get_pipeline(&kc).id) {
        rd__aura_paste_kept(RD_AP_WHY_SNAP);
        return -1;
    }
    uint64_t bytes = 0;
    if (c0 > 0 || c1 < th) {
        const uint32_t b0 = c0 > 0 ? 0u : c1, b1 = c1 < th ? th : c0;
        if (!rd__replay_take_snap(r, tc, (RhiRect){0, (int32_t)b0, tc->tw, b1 - b0})) {
            rd__aura_paste_kept(RD_AP_WHY_SNAP);
            return -1;
        }
        bytes = (uint64_t)tc->tw * (b1 - b0) * 4u; /* RGBA8 (doBlurSpriteDraw's target) */
    }
    s_many = true;
    s_snapDst = true;
    fxDrawRows(r, x, x->key, 0, 0, NULL, 0, FX_SNAP, 0, c0);
    fxDrawRows(r, x, x->key, 0, 0, NULL, 0, FX_SNAP, c1, th);
    s_snapDst = false;
    fxDrawRows(r, &y, &kc, 0, RD_FXF_ABE | RD_FXF_DST | RD_FXF_PABE, rgb, 0, FX_CONSTANT, c0, c1);
    s_many = false;
    rd__aura_paste_split(c0, c1, th);
    rd__aura_paste_split_snap(c0, c1, th, bytes);
    return 1;
}

/* The rc bench's split of the moved paste (rd_aura_cost.h RD_AC_SPLIT): the
 * rows rd_aura_paste.c proved read only alpha 0 of FEED128 as the alpha
 * alone (fxAuraSplit's constant fold: a' 0 there, so the move's blend keeps
 * Cd and stores alpha 0, the bytes the fold writes), the band's rows by
 * the move's key k, in the open pass.  -1: not taken (no split planned, a
 * pipeline missing: the whole paste as the move draws it), else whether
 * anything was drawn (1) */
static int fxAuraMoveCost(Replay *r, const RdFxDraw *x, const RdPipeKeyInt *k)
{
    uint32_t c0, c1;
    if (rd__aura_cost_mode() != RD_AC_SPLIT) {
        return -1;
    }
    if (!rd__aura_paste_due(x, &c0, &c1)) {
        /* the row's line says it priced nothing here (rd_aura_cost.h) */
        rd__aura_cost_kept(RD_AC_SPLIT, "no split planned for the moved paste (rd_aura_paste.c: "
                                        "no row of its source proven alpha 0, or another form)");
        return -1;
    }
    const uint32_t th = x->tc->th;
    RdPipeKeyInt kc = *x->key;
    kc.gs.colorMask = 8; /* the constant fold's key: the alpha alone (rd__fx_enumerate) */
    RdFxDraw y = *x;
    RdPostRec p = *x->p;
    p.rgba[3] = 0;
    y.p = &p;
    y.textured = 0;
    y.src = NULL;
    y.srcTex = g_rd.dummy;
    y.steps = 0;
    uint8_t ident = 0, rgb[3];
    const bool fold = rd__fx_fold(x->d, p.rgba, &ident, rgb) && (ident & 7u) == 7u;
    if (c1 > th || c0 >= c1 || !fold || !rd__get_pipeline(k).id || !rd__get_pipeline(&kc).id) {
        rd__aura_cost_kept(RD_AC_SPLIT, c1 > th || c0 >= c1 ? "its rows outside the target"
                                        : !fold ? "its blend does not keep RGB at alpha 0"
                                                : "a pipeline not made");
        return -1;
    }
    (void)rd__aura_cost_take(RD_AC_SPLIT);
    const uint32_t set = rd__aura_move_flags();
    const uint32_t clear = RD_FXF_ABE | RD_FXF_DST | RD_FXF_PABE | RD_FXF_FBA;
    s_many = true; /* more than one sprite into the pass: no last-store promise */
    fxDrawRows(r, x, k, set, clear, NULL, 0, FX_ALERP, 0, c0);
    fxDrawRows(r, x, k, set, clear, NULL, 0, FX_ALERP, c1, th);
    fxDrawRows(r, &y, &kc, 0, RD_FXF_ABE | RD_FXF_DST | RD_FXF_PABE, rgb, 0, FX_CONSTANT, c0, c1);
    s_many = false;
    rd__aura_paste_split(c0, c1, th);
    return 1;
}

static bool fxPlanDraw(Replay *r, const RdFxDraw *x)
{
    if (fxGlowFold(r, x)) {
        return true;
    }
    if (!g_rd.profile.fxPlan || !g_rd.hasDevice || x->selfSample) {
        return false;
    }
    const RdDrawState *d = x->d;
    const bool rgbOnly = d->test.ate && d->test.afail == RD_AFAIL_RGB_ONLY;
    const bool dstAlpha = d->test.date != RD_DATE_OFF || rgbOnly; /* the destination's alpha */
    if (x->dstRead) {
        /* the snapshot's semantics under the MSAA epoch and an opted-in
         * exact blend stay its own */
        if (g_rd.dstMode != RD_BLEND_EXACT_OFF || rd__replay_msaa_want() > 1u) {
            return false;
        }
        if (!x->textured && d->abe && !dstAlpha) {
            const int k = fxConstantDraw(r, x);
            if (k >= 0) {
                return k != 0;
            }
        }
        const int form = d->abe ? fxPremulForm(d->blend) : 0;
        if (form && !d->pabe && d->colclamp && !dstAlpha && g_rd.fs[RD_FS_FX_FRAME].id) {
            RdPipeKeyInt k = *x->key;
            k.fs = RD_FS_FX_FRAME;
            k.gs.blend = form == 1 ? RD_BLEND_CS_AS_ADD_CD : RD_BLEND_CD_SUB_CS_AS;
            if (fxDraw(r, x, &k, RD_FXF_OUT_PREMUL, RD_FXF_ABE | RD_FXF_DST, NULL, 0, FX_ADDITIVE,
                       NULL, NULL)) {
                return true;
            }
        }
        if (g_rd.profile.fxDstLocal && g_rd.fs[RD_FS_FX_LOCAL].id && g_rd.layoutLocal.id) {
            RdPipeKeyInt k = *x->key;
            k.fs = RD_FS_FX_LOCAL;
            const int split = fxAuraSplit(r, x, &k);
            if (split >= 0) {
                return split != 0;
            }
            return fxDraw(r, x, &k, 0, 0, NULL, 1, FX_LOCAL, NULL, NULL);
        }
        /* no local read: the aura's paste in the open pass where its small
         * passes were drawn at the shadow break (rd_aura_move.c): (Cs a) >>
         * 7 premultiplied and the factor a = min(As, 128) / 128, the
         * pipeline adding Cd (1 - a), alpha by the constant */
        if (rd__aura_move_paste_due(x) && rd__aura_cost_take(RD_AC_SNAP_PASTE)) {
            /* the rc bench's row: the paste by today's form below (its
               snapshot), the small passes drawn at the shadow break */
            rd__aura_move_paste_note(true, x->tc->tw, x->tc->th);
        } else if (rd__aura_move_paste_due(x)) {
            if (rd__aura_cost_take(RD_AC_NO_PASTE)) {
                rd__aura_move_paste_note(true, x->tc->tw, x->tc->th);
                return true; /* the rc bench's row: the small passes alone (priced) */
            }
            if (x->src && x->src->colorState != RHI_STATE_SHADER_READ) {
                rd__aura_cost_kept(RD_AC_OPEN, "the paste's source not readable at the paste "
                                               "(not FEED128, or written after the small passes)");
            }
            RdPipeKeyInt k = *x->key;
            rd__aura_move_key_of(&k);
            const int split = fxAuraMoveCost(r, x, &k); /* the rc bench's row (rd_aura_cost.h) */
            if (split >= 0) {
                rd__aura_move_paste_note(true, x->tc->tw, x->tc->th);
                return true;
            }
            RdFxDraw g = *x;
            if (x->steps && rd__aura_cost_take(RD_AC_GS_TAPS)) {
                g.steps = 0; /* the GS's own taps, not the above-1x kernel (priced) */
            } else if (!x->steps) {
                rd__aura_cost_kept(RD_AC_GS_TAPS, "the moved paste reads FEED128 by the GS's "
                                                  "own taps already (no above-1x kernel)");
            }
            if (rd__aura_cost_take(RD_AC_UNBLENDED)) {
                k.gs.blend = RD_BLEND_COUNT; /* the blend off (priced) */
                k.gs.nodual = 0;
            }
            if (rd__aura_cost_take(RD_AC_UNTEXTURED)) {
                g.textured = 0; /* the RGBAQ alone, nothing sampled (priced) */
                g.src = NULL;
                g.srcTex = g_rd.dummy;
            } else if (rd__aura_cost_take(RD_AC_DUMMY_TEX)) {
                g.src = NULL; /* a 1 x 1 texture in FEED128's place (priced) */
                g.srcTex = g_rd.dummy;
            }
            if (k.depthFmt != RHI_FMT_UNKNOWN && rd__aura_cost_take(RD_AC_NO_DEPTH)) {
                k.depthFmt = RHI_FMT_UNKNOWN; /* SCENE's colour alone in its pass (priced) */
                k.gs.ztst = RD_ZTST_ALWAYS;
                k.gs.zwrite = RD_ZWRITE_OFF;
            } else if (k.depthFmt == RHI_FMT_UNKNOWN) {
                rd__aura_cost_kept(RD_AC_NO_DEPTH, "the moved paste has no depth already");
            }
            uint32_t nearest = 0; /* the rc bench's row: one load, no filter (priced) */
            if (rd__aura_cost_mode() == RD_AC_NEAREST) {
                if (g.textured && d->magFilter == RD_FILTER_LINEAR) {
                    nearest = RD_FXF_LINEAR;
                    (void)rd__aura_cost_take(RD_AC_NEAREST);
                } else {
                    rd__aura_cost_kept(RD_AC_NEAREST, "the moved paste reads its nearest texel "
                                                      "already");
                }
            }
            const bool drew = fxDraw(r, &g, &k, rd__aura_move_flags(),
                                     RD_FXF_ABE | RD_FXF_DST | RD_FXF_PABE | RD_FXF_FBA | nearest,
                                     NULL, 0, FX_ALERP, NULL, NULL);
            rd__aura_move_paste_note(drew, x->tc->tw, x->tc->th);
            if (drew) {
                return true;
            }
        }
        /* no local read: the motion blur by the constant blend in the open
         * pass (rd_mblur_pass.c), not its swap: (Cs FIX) >> 7 premultiplied
         * (FXF_OUT_PREMUL with Cd's term 0), the pipeline adding Cd (1 -
         * FIX / 128) */
        const int mp = rd__mblur_pass_why(x);
        if (mp == RD_MP_WHY_DRAWN) {
            RdPipeKeyInt k = *x->key;
            rd__mblur_pass_key_of(&k);
            rd__adreno_clerp_key(&k, x->tc->tw, x->tc->th); /* the rc bench's adreno row */
            const bool drew =
                fxDraw(r, x, &k, rd__mblur_pass_flags(), RD_FXF_ABE | RD_FXF_DST | RD_FXF_PABE,
                       NULL, 0, FX_CLERP, NULL, NULL);
            rd__mblur_pass_note(drew ? RD_MP_WHY_DRAWN : RD_MP_WHY_PIPE, x->tc->tw, x->tc->th);
            if (drew) {
                return true;
            }
        } else {
            rd__mblur_pass_note(mp, x->tc->tw, x->tc->th);
        }
        const int split = fxAuraSplitSnap(r, x); /* no local read: the band's snapshot */
        if (split >= 0) {
            return split != 0;
        }
        return false;
    }
    /* the alpha alone: MODULATE (blurFlags: no DECAL) with RGBAQ's RGB 0,
     * no blend */
    if (x->textured && !d->abe && (x->p->lines & 3u) == 0 && d->texFn != RD_TEXFN_DECAL &&
        x->p->rgba[0] == 0 && x->p->rgba[1] == 0 && x->p->rgba[2] == 0 &&
        g_rd.fs[RD_FS_FX_FRAME].id) {
        RdPipeKeyInt k = *x->key;
        k.fs = RD_FS_FX_FRAME;
        return fxDraw(r, x, &k, RD_FXF_ALPHA_ONLY, 0, NULL, 0, FX_ALPHA, NULL, NULL);
    }
    return false;
}

/* fxPlanDraw's alpha alone from the state and the record: a textured
 * sprite under MODULATE (no TFX in the record's lines, no DECAL) with
 * RGBAQ's RGB 0 and no blend writes RGB 0 whatever its texture holds, so
 * the texture's RGB is read by nothing (the glow's mask: SCENE's alpha
 * into WORK2).  rd_late_pass.c holds the crack fill past such a read of
 * SCENE (the fill writes SCENE's RGB alone after the glow's alpha) */
bool rd__fx_alpha_only(const RdDrawState *d, const RdPostRec *p)
{
    return d->texEnabled && !d->abe && (p->lines & 3u) == 0 && d->texFn != RD_TEXFN_DECAL &&
           p->rgba[0] == 0 && p->rgba[1] == 0 && p->rgba[2] == 0;
}

uint32_t rd__fx_enumerate(RdPipeKeyInt *out, uint32_t max, uint32_t n)
{
    if (!g_rd.profile.fxPlan) {
        return n;
    }
    /* rd__enumerate_reachable_blur's states: Z ALWAYS, GEQUAL or GREATER,
     * Z write on or off, the colour mask whole (but for the last form) */
    static const uint8_t kZ[3] = {RD_ZTST_ALWAYS, RD_ZTST_GEQUAL, RD_ZTST_GREATER};
    const bool frame = g_rd.fs[RD_FS_FX_FRAME].id != 0;
    const bool local =
        g_rd.profile.fxDstLocal && g_rd.fs[RD_FS_FX_LOCAL].id != 0 && g_rd.layoutLocal.id != 0;
    /* under GS state as shader data (rd_uber.c: an exact blend) a sprite
     * that reads the destination keeps its own path (rd__fx_plan_draw), so
     * of these only the alpha alone is drawn */
    const bool dstForms = !rd__uber_on();
    RdStateBlock s;
    rd__reset_state_block(&s);
    s.ds.colorMask = 0xF;
    for (int zw = 0; zw < 2; zw++) {
        for (int z = 0; z < 3; z++) {
            s.ds.test = rd_test_from_gs(RD_TEST_Z_ALWAYS);
            s.ds.test.ztst = kZ[z];
            s.ds.zwrite = zw ? RD_ZWRITE_ON : RD_ZWRITE_OFF;
            const RdPipeKeyInt base =
                rd__blur_key(&s, RHI_FMT_RGBA8_UNORM, RHI_FMT_D32F_S8, NULL, 0);
            RdPipeKeyInt k = base;
            k.gs.colorMask = 8; /* the constant fold: the alpha alone */
            if (dstForms) {
                n = rd__add_pipe_key(out, max, n, &k);
                if (z == 0 && !zw) {
                    /* and in an open pass with the depth it does not use
                     * (fxAttachDepth: cleanUpFB's first sprite in the fog's
                     * pass) */
                    fxDepthAttached(&k);
                    n = rd__add_pipe_key(out, max, n, &k);
                }
            }
            if (frame) {
                k = base;
                k.fs = RD_FS_FX_FRAME; /* the alpha alone */
                n = rd__add_pipe_key(out, max, n, &k);
                k.gs.blend = RD_BLEND_CS_AS_ADD_CD; /* the premultiplied add */
                if (dstForms) {
                    n = rd__add_pipe_key(out, max, n, &k);
                }
                k.gs.blend = RD_BLEND_CD_SUB_CS_AS; /* and subtract */
                if (dstForms) {
                    n = rd__add_pipe_key(out, max, n, &k);
                }
            }
            if (local && dstForms) {
                k = base;
                k.fs = RD_FS_FX_LOCAL;
                n = rd__add_pipe_key(out, max, n, &k);
            }
        }
    }
    /* the light sources' add with the glow off (staticBlur.c sbSourceAfter):
     * the premultiplied add at Z ALWAYS without the Z write, SCENE's alpha
     * masked; without fx_frame_ps the local read draws it */
    if ((frame || local) && dstForms) {
        s.ds.test = rd_test_from_gs(RD_TEST_Z_ALWAYS);
        s.ds.zwrite = RD_ZWRITE_OFF;
        s.ds.colorMask = 0x7;
        RdPipeKeyInt k = rd__blur_key(&s, RHI_FMT_RGBA8_UNORM, RHI_FMT_D32F_S8, NULL, 0);
        k.fs = frame ? RD_FS_FX_FRAME : RD_FS_FX_LOCAL;
        k.gs.blend = frame ? RD_BLEND_CS_AS_ADD_CD : k.gs.blend;
        n = rd__add_pipe_key(out, max, n, &k);
    }
    /* the motion blur on the local read by its own entry (rd_mblur_local.c) */
    if (local && dstForms) {
        n = rd__mblur_local_keys(out, max, n);
    }
    /* the glow's paste by its own entry (rd_paste_spec.c): fx_paste_ps's
     * twin of the premultiplied add at Z ALWAYS without the Z write, where
     * its module is made */
    if (frame && dstForms) {
        n = rd__paste_spec_keys(out, max, n);
    }
    /* the motion blur by the constant blend (rd_mblur_pass.c) */
    n = rd__mblur_pass_keys(out, max, n);
    /* the aura's paste by the As blend (rd_aura_move.c) */
    n = rd__aura_move_keys(out, max, n);
    return n;
}

/* ------------------------------------------------- the above-1x composite
 * sprite.hlsl sprite_above1x's steps from the CPU (DrawCB.scale.w), with
 * the plan on (RdProfile.fxPlan): for a
 * sprite command whose texture is a target's colour, t1 texels per bound
 * texel on each axis in 1/32, rounded, at most 4095, packed x * 4096 + y,
 * the same for every sprite of the command; 0 (the pixel's footprint, as
 * the shader finds it) for any other command.  The shader's own form is
 * max(|ddx(tc)|, |ddy(tc)|) * 32 + 0.5, floored, tc = uv * t1's size: for
 * an axis-aligned sprite ddy(tc).x and ddx(tc).y are 0 and ddx(tc).x is
 * the U per bound texel, (du / dx in GS pixels) * DrawCB.tex.z (t1's UV
 * normalisation, fillDrawCB) * t1's width / the bound target's scale.  The
 * CPU's quotient is exact where the GPU's derivative carries its
 * interpolation's rounding: the two differ only where the step lies within
 * that rounding of a half (docs/port/DIVERGENCES.md). */
uint32_t rd__a1x_sprite_steps(const Replay *r, const DrawSetup *ds, const IcoSpriteVertex *v,
                              uint32_t nv, uint8_t prim)
{
    if (!g_rd.profile.fxPlan || prim != RD_PRIM_SPRITES || nv < 6 || !ds->textured || !ds->tc ||
        !(ds->tc->sx > 0.0f) || !(ds->tc->sy > 0.0f) || ds->tw == 0 || ds->th == 0) {
        return 0;
    }
    const RdTexRec *t = rd__tex_rec(r->st.tex);
    const RdTargetRec *src = t && t->kind == RD_TEXKIND_TARGET && t->view != RD_VIEW_DEPTH
                                 ? rd__target_rec(t->target)
                                 : NULL;
    if (!src || src->tw == 0 || src->th == 0) {
        return 0;
    }
    /* fillDrawCB's DrawCB.tex.zw: 1 / the GS size, or a crop's scale over
     * its width */
    const double nx = ds->texCrop ? (double)ds->texCrop->sx / ds->texCrop->tw : 1.0 / ds->tw;
    const double ny = 1.0 / ds->th;
    uint32_t steps = 0;
    for (uint32_t i = 0; i + 5 < nv; i += 6) {
        /* expand's sprite: q0 (corner a) first, q3 (corner b) last */
        const IcoSpriteVertex *a = &v[i], *b = &v[i + 5];
        const double dx = ((double)b->x - (double)a->x) / 16.0;
        const double dy = ((double)b->y - (double)a->y) / 16.0;
        if (dx == 0.0 || dy == 0.0) {
            return 0;
        }
        const double kx = fabs(((double)b->u - (double)a->u) / dx) * nx * src->tw / ds->tc->sx;
        const double ky = fabs(((double)b->v - (double)a->v) / dy) * ny * src->th / ds->tc->sy;
        const double fx = floor(kx * 32.0 + 0.5), fy = floor(ky * 32.0 + 0.5);
        const uint32_t sx = fx >= 4095.0 ? 4095u : (uint32_t)fx;
        const uint32_t sy = fy >= 4095.0 ? 4095u : (uint32_t)fy;
        const uint32_t s = sx * 4096u + sy;
        if (i > 0 && s != steps) {
            return 0; /* sprites of other steps: each pixel finds its own */
        }
        steps = s;
    }
    return steps; /* 0 on both axes: the GS's filter there (gs_rs_kind), as the footprint's */
}

/* ------------------------------------------------ the sprite passes above 1x
 * rd_replay.c fillDrawCB's DF_ABOVE1X (common.hlsli): a pass of sprite_ps,
 * sprite_aa1_ps or sprite_stq_ps whose texture is a colour view of a target,
 * both filters linear, no GS levels, the texture's scale not the bound
 * target's: the softening's SCENE into AA0, the reduction's fallback sprite
 * when an axis leaves the GS's filter (a1xGs); never a work buffer.  The
 * shadow chain's first level reads the count already box-averaged to its GS
 * size (rd_replay.c shadowReduce, the texture redId), at scale 1 as the
 * levels are.  The scales are equal for every target at scale 1 but
 * DISPLAY's rows at full height (sy 2), which only the reduction reads into,
 * one SCENE row a DISPLAY row (a1xGs), so never at scale 1.
 *
 * The shadow composites (a level, SHADOW0..2 at scale 1, into a scaled
 * SCENE: an eighth to a half of a level texel a texel, the B-spline's range
 * of sprite.hlsl sprite_above1x on both axes) are not flagged unless
 * RdProfile.shadowBspline ([dev] shadow_bspline = true): sprite_ps samples
 * them as at 1x, one hardware bilinear tap at the texel's own UV, as it
 * samples a work buffer onto the frame (docs/port/WORK_BUFFERS.md "The
 * shadow edges above 1x"); TFX, the alpha test, the blend and DATE as
 * before.  The first such composite logs its line once. */
int rd__sprite_above1x(const Replay *r, const RdDrawPass *dp, const DrawSetup *ds, uint32_t redId)
{
    rd__perf_nodual_pass(dp->flags, dp->key.fs); /* the two-pass blend's count (rd_perf_hooks.h) */
    const RdDrawState *d = &r->st.ds;
    if (r->a1xGs || !ds->textured || !d->texEnabled || ds->gsLevels || ds->replacement || !ds->tc ||
        d->magFilter != RD_FILTER_LINEAR || d->minFilter != RD_FILTER_LINEAR ||
        (dp->key.fs != RD_FS_SPRITE && dp->key.fs != RD_FS_SPRITE_AA1 &&
         dp->key.fs != RD_FS_SPRITE_STQ && dp->key.fs != RD_FS_SPRITE_PLANES &&
         dp->key.fs != RD_FS_SPRITE_STQ_PLANES)) {
        return 0;
    }
    const RdTexRec *t = rd__tex_rec(r->st.tex);
    if (!t || t->kind != RD_TEXKIND_TARGET || t->view == RD_VIEW_DEPTH) {
        return 0;
    }
    const RdTargetRec *src = rd__target_rec(t->target);
    if (!src || rd__work_class(src)) {
        return 0;
    }
    /* the shadow count at its GS size (resolveTexture) is at scale 1 */
    const int red = redId && ds->tex.id == redId;
    if ((red ? 1.0f : src->sx) == ds->tc->sx && (red ? 1.0f : src->sy) == ds->tc->sy) {
        return 0;
    }
    if (rd__shadow_level(src) && g_rd.profile.shadowBspline && rd__shadow_fine_tex(ds->tex.id)) {
        /* the composite reads the level at the
         * scene's scale (rd_shadowres.c), its tent drawn already: one
         * bilinear tap, no B-spline */
        static bool loggedFine;
        if (!loggedFine) {
            loggedFine = true;
            rd__log("shadow edges: [dev] shadow_bspline does nothing to a composite that reads a "
                    "level at the scene's scale (reported once)");
        }
        return 0;
    }
    if (rd__shadow_level(src) && !g_rd.profile.shadowBspline) {
        static bool logged;
        if (!logged) {
            logged = true;
            rd__log("shadow edges: the composites above 1x take one bilinear tap (%s at scale "
                    "1 into a target at scale %.4gx%.4g, as at 1x); [dev] shadow_bspline = "
                    "true draws the cubic B-spline (reported once)",
                    rd__target_name(t->target), (double)ds->tc->sx, (double)ds->tc->sy);
        }
        return 0;
    }
    /* the rc bench's row (rd_post_cost.h): the softening's read of SCENE
     * into AA0 by one bilinear tap, as at 1x */
    return rd__post_cost_soft_one_tap(ds->tc) ? 0 : 1;
}

/* -------------------------------------------- the reduction's black sprite
 * rd_post.c's reduction clears DISPLAY with an untextured opaque sprite
 * before the textured one.  On a scaled target it is a hardware sprite
 * (rd_replay.c doBlurSpriteDraw, rd__blur_screen_fallback), drawn through
 * sprite_ps over the texels whose centres it covers.  Where it covers every
 * texel of DISPLAY and writes all four channels of its own colour with
 * nothing else in force (no texture, blend, alpha test, DATE, FBA, AA1,
 * depth, the colour mask whole, the scissor the whole target, no Full
 * pixel crop), it is the clear of that colour (blurSpriteClears' reasoning
 * for the hardware path), which the next pass on DISPLAY takes as its load
 * op.  Coverage as the exact viewport maps a sprite on a scaled axis: its
 * corners snapped up to whole GS pixels (rd_replay.c snapAxis), GS pixel
 * coordinate g at texel (g - origin) * (texels / GS size) + 0.5 (FrameCB's
 * half texel), an edge on a texel centre included at the left and top (the
 * top-left rule of Vulkan's and Direct3D's rasterisers), excluded at the
 * right and bottom.  col: the clear's RGBA, k / 255. */
static bool fxAxisCovers(int32_t a, int32_t b, int scaled, int32_t origin16, uint32_t texels,
                         uint32_t gs)
{
    if (a > b) {
        const int32_t t = a;
        a = b;
        b = t;
    }
    if (scaled) {
        a = (a + 15) & ~15;
        b = (b + 15) & ~15;
    }
    const double k = (double)texels / (double)gs;
    const double lo = ((double)(a - origin16) / 16.0) * k + 0.5;
    const double hi = ((double)(b - origin16) / 16.0) * k + 0.5;
    return lo <= 0.5 + 1e-3 && hi > (double)texels - 0.5 + 0.25;
}

bool rd__fx_reduction_clears(Replay *r, const RdScreenVtx v[2], float col[4])
{
    const RdDrawState *d = &r->st.ds;
    RdTargetRec *tc = rd__target_rec(r->st.color);
    const RdTargetRec *td = rd__target_rec(r->st.depth);
    if (!g_rd.profile.fxPlan || !tc || !tc->color.id || tc->format != RHI_FMT_RGBA8_UNORM ||
        d->texEnabled || d->abe || d->fba || r->st.aa1 || d->test.date != RD_DATE_OFF ||
        (d->test.ate && d->test.atst != RD_ATST_ALWAYS) || d->colorMask != 0xF || d->fbmsk != 0 ||
        tc->ox != 0.0f || (td && td->withDepth) || tc->w == 0 || tc->h == 0 || r->st.gsW != tc->w ||
        r->st.gsH != tc->h || memcmp(v[0].rgba, v[1].rgba, 4) != 0) {
        return false;
    }
    r->mirror = 0; /* as doBlurSpriteDraw: no previous draw's flip in the scissor */
    RhiRect sc;
    if (!rd__replay_scissor(r, tc, &sc) || sc.x != 0 || sc.y != 0 || sc.w != tc->tw ||
        sc.h != tc->th) {
        return false;
    }
    /* the draw offset (rd_replay.c drawOffset: a screen copy drops the half
     * pixel sceneKeepsHalf added) */
    const uint32_t use =
        r->halfAdded ? r->st.useOffset & ~(uint32_t)RD_TARGET_HALF_Y : r->st.useOffset;
    const int32_t ox16 = 16 * (2048 - (int32_t)(r->st.gsW >> 1));
    const int32_t oy16 =
        16 * (2048 - (int32_t)(r->st.gsH >> 1)) + ((use & RD_TARGET_HALF_Y) ? 8 : 0);
    if (!fxAxisCovers(v[0].x, v[1].x, tc->sx > 1.0f, ox16, tc->tw, tc->w) ||
        !fxAxisCovers(v[0].y, v[1].y, tc->sy > 1.0f, oy16, tc->th, tc->h)) {
        return false;
    }
    for (int k = 0; k < 4; k++) {
        col[k] = (float)v[1].rgba[k] / 255.0f;
    }
    g_rdPerf.fxConstant++;
    static bool logged;
    if (!logged) {
        logged = true;
        rd__log("fx plan: the reduction's black sprite on a scaled DISPLAY drawn as its clear "
                "(reported once)");
    }
    return true;
}

/* -------------------------------------------------------- the self-test
 * fx_local_ps reads the colour attachment by local read inside the pass, a
 * driver path the snapshot's copy does not take, so it is checked on the
 * device before the game draws with it, on SCENE at its real size: a frame
 * of its own (never recorded, never presented) clears SCENE, draws four
 * cells of known colours across it, then one untextured staticBlur sprite
 * over the whole frame with ALPHA LERP FIX 0x20 (the motion blur's form),
 * which reads every cell as its destination.  The frame is replayed with
 * the local read and through the snapshot, the four cells' centres read
 * back each time and compared with the GS's arithmetic, every channel
 * exactly; the local replay must have drawn its sprite that way
 * (g_rdPerf.fxLocal), else its samples say nothing of it:
 *   fx local read: on (self-test: local ok 4, snapshot ok 4) on SCENE ...
 *   fx local read: off (self-test: local fail 1 at sample 2: ...) ...
 * The flag stays only with its four right; otherwise it goes off
 * (rd__profile_self_test_off, "(self-test)").  ICO_RD_FX_DST_LOCAL=1 ([dev]
 * fx_dst_local) keeps it whatever it finds.  Nothing runs where the
 * profile has it off; the line says so where the scene passes are not
 * readable (DATE's stencil path off), where every sprite keeps its
 * snapshot anyway. */
#define FX_ST_SAMPLES 4
#define FX_ST_FIX 0x20u

static const uint8_t kStClear[4] = {10, 20, 30, 0x00};
static const uint8_t kStCells[FX_ST_SAMPLES][4] = {
    {200, 40, 40, 0x80}, {40, 200, 80, 0x10}, {255, 255, 255, 0xFF}, {0, 0, 0, 0x00}};
static const uint8_t kStSprite[4] = {250, 10, 128, 0x40};

static bool stPushSprites(RdFrame *f, const RdScreenVtx *v, uint32_t n)
{
    RdCmd *c = rd__st_push(f, 0, RDC_SCREEN);
    if (!c) {
        return false;
    }
    c->b[0] = RD_PRIM_SPRITES;
    c->b[1] = RD_SPACE_FULLFRAME;
    c->u[0] = rd__frame_payload(f, v, (uint32_t)(n * sizeof(*v)));
    c->u[1] = n;
    return true;
}

static bool stBuild(RdFrame *f, uint32_t scene, uint32_t w, uint32_t h)
{
    memset(f, 0, sizeof(*f));
    rd__reset_state_block(&f->startState);
    f->gsW = w;
    f->gsH = h;
    bool ok = rd__st_target(f, 0, scene, w, h);
    RdCmd *c = rd__st_push(f, 0, RDC_CLEAR);
    if (c) {
        c->u[0] = scene;
        memcpy(c->b, kStClear, 4);
        c->b[4] = 1;
        c->u[1] = 0;
    }
    ok = ok && c && rd__st_push(f, 0, RDC_TEXTURE_OFF) && rd__st_push1(f, 0, RDC_ABE, 0) &&
         rd__st_test(f, 0, RD_TEST_Z_ALWAYS) && rd__st_push1(f, 0, RDC_ZWRITE, RD_ZWRITE_OFF) &&
         rd__st_push1(f, 0, RDC_FBA, 0) && rd__st_push1(f, 0, RDC_PABE, 0) &&
         rd__st_push1(f, 0, RDC_COLCLAMP, 1) && rd__st_push1(f, 0, RDC_SHADE, 0);
    const int32_t ox = 2048 - (int32_t)(w / 2), oy = 2048 - (int32_t)(h / 2);
    RdScreenVtx cells[2 * FX_ST_SAMPLES];
    memset(cells, 0, sizeof(cells));
    for (uint32_t k = 0; k < FX_ST_SAMPLES; k++) {
        RdScreenVtx *q = &cells[2 * k];
        q[0].x = (ox + (int32_t)(w * k / FX_ST_SAMPLES)) * 16;
        q[0].y = oy * 16;
        q[1].x = (ox + (int32_t)(w * (k + 1) / FX_ST_SAMPLES)) * 16;
        q[1].y = (oy + (int32_t)h) * 16;
        for (int j = 0; j < 2; j++) {
            q[j].q = 1.0f;
            memcpy(q[j].rgba, kStCells[k], 4);
        }
    }
    ok = ok && stPushSprites(f, cells, 2 * FX_ST_SAMPLES);
    RdCmd *b = ok ? rd__st_push(f, 0, RDC_BLEND) : NULL;
    if (b) {
        b->b[0] = RD_BLEND_LERP_FIX;
        b->b[1] = (uint8_t)FX_ST_FIX;
        b->b[2] = 1;
    }
    RdPostRec p;
    memset(&p, 0, sizeof(p));
    memcpy(p.rgba, kStSprite, 4);
    p.exactInt = 1;
    p.rect[0] = (float)(ox * 16);
    p.rect[1] = (float)(oy * 16);
    p.rect[2] = (float)((ox + (int32_t)w) * 16);
    p.rect[3] = (float)((oy + (int32_t)h) * 16);
    p.scalar[0] = p.scalar[1] = 1024.0f;
    p.scalar[2] = 1.0f;
    p.lutOffset = ~0u;
    RdCmd *s = b ? rd__st_push(f, 0, RDC_POST_STUB) : NULL;
    if (s) {
        s->b[0] = (uint8_t)RD_POST_MOTION_BLUR;
        s->u[1] = rd__frame_payload(f, &p, (uint32_t)sizeof(p));
        s->u[2] = (uint32_t)sizeof(p);
    }
    return ok && b && s;
}

static struct {
    RhiTexture tex;
    RhiState state;
} s_stRead;

/* the cells' centres (one row, the middle) and what the GS leaves there:
 * ((Cs - Cd) FIX >> 7) + Cd per colour channel, As */
static void stWant(const RdTargetRec *t, uint32_t xs[FX_ST_SAMPLES], uint32_t *y,
                   uint8_t want[FX_ST_SAMPLES][4])
{
    *y = t->th / 2;
    for (uint32_t k = 0; k < FX_ST_SAMPLES; k++) {
        xs[k] = (uint32_t)(((uint64_t)t->tw * (2 * k + 1)) / (2 * FX_ST_SAMPLES));
        for (int ch = 0; ch < 3; ch++) {
            want[k][ch] = (uint8_t)fxBlendCh(0x64u, kStSprite[ch], kStCells[k][ch], kStSprite[3], 0,
                                             (int)FX_ST_FIX, 1);
        }
        want[k][3] = kStSprite[3];
    }
}

/* One replay of f; *ok the samples equal to the GS's, *bad the first that
 * is not (-1 none) and got its RGBA, *locals the sprites the local read
 * drew.  False when the replay or the readback could not be done. */
static bool stRun(const RdFrame *f, RdTargetRec *t, int *ok, int *bad, uint8_t got[4],
                  uint32_t *locals)
{
    if (!rd__replay_frame(f, 0, false)) {
        return false;
    }
    *locals = g_rdPerf.fxLocal; /* the replay's own record (rd__perf_begin) */
    if (!s_stRead.tex.id) {
        s_stRead.tex = rhi_create_texture(&(RhiTextureDesc){FX_ST_SAMPLES, 1, 1, t->format,
                                                            RHI_TEX_COPY_DST | RHI_TEX_COPY_SRC,
                                                            "rd fx local self-test", 0});
        s_stRead.state = RHI_STATE_UNDEFINED;
        if (!s_stRead.tex.id) {
            return false;
        }
    }
    uint32_t xs[FX_ST_SAMPLES], y;
    uint8_t want[FX_ST_SAMPLES][4];
    stWant(t, xs, &y, want);
    RhiCommandList cl = rhi_begin_commands();
    if (!cl.id) {
        return false;
    }
    rd__transition(cl, t->color, &t->colorState, RHI_STATE_COPY_SRC);
    rd__transition(cl, s_stRead.tex, &s_stRead.state, RHI_STATE_COPY_DST);
    for (uint32_t k = 0; k < FX_ST_SAMPLES; k++) {
        rhi_cmd_copy_texture(cl, t->color, (RhiRect){(int32_t)xs[k], (int32_t)y, 1, 1},
                             s_stRead.tex, (int32_t)k, 0);
    }
    rhi_end_commands(cl);
    rhi_submit(cl);
    uint8_t px[FX_ST_SAMPLES * 4];
    if (!rd__read_rhi_texture(s_stRead.tex, &s_stRead.state, FX_ST_SAMPLES, 1, px, sizeof(px))) {
        return false;
    }
    *ok = 0;
    *bad = -1;
    for (int k = 0; k < FX_ST_SAMPLES; k++) {
        if (memcmp(&px[k * 4], want[k], 4) == 0) {
            (*ok)++;
        } else if (*bad < 0) {
            *bad = k;
            memcpy(got, &px[k * 4], 4);
        }
    }
    return true;
}

/* "ok 4", "fail 2 at sample 1: 28C850FF for 28C85000", "error", or for the
 * local replay that drew no sprite by local read, "not run (...)" */
static void stResult(char *out, size_t size, bool done, bool ran, int ok, int bad,
                     const uint8_t got[4], const RdTargetRec *t)
{
    if (!done) {
        snprintf(out, size, "error");
        return;
    }
    if (!ran) {
        snprintf(out, size, "not run (the sprite did not take the local read)");
        return;
    }
    if (bad < 0) {
        snprintf(out, size, "ok %d", ok);
        return;
    }
    uint32_t xs[FX_ST_SAMPLES], y;
    uint8_t want[FX_ST_SAMPLES][4];
    stWant(t, xs, &y, want);
    snprintf(out, size, "fail %d at sample %d: %02X%02X%02X%02X for %02X%02X%02X%02X",
             FX_ST_SAMPLES - ok, bad, got[0], got[1], got[2], got[3], want[bad][0], want[bad][1],
             want[bad][2], want[bad][3]);
}

bool rd__fx_local_selftest(void)
{
    if (!g_rd.inited || !g_rd.hasDevice || !g_rd.profile.fxPlan || !g_rd.profile.fxDstLocal) {
        return true; /* the snapshot draws the destination reads: nothing to check */
    }
    RdTargetRec *t = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
    if (!t || !t->color.id || t->format != RHI_FMT_RGBA8_UNORM) {
        rd__log("fx local read: self-test: no SCENE target to run it on");
        return false;
    }
    if (!rd__pass_wants_readable(t) || !g_rd.fs[RD_FS_FX_LOCAL].id || !g_rd.layoutLocal.id) {
        rd__log("fx local read: not used: the scene passes are not readable (DATE's stencil "
                "path off) or fx_local_ps or the local-read layout is missing; a sprite that "
                "reads its destination takes its snapshot");
        return true;
    }
    static RdFrame f;
    if (!stBuild(&f, rd_target(RD_TARGET_SCENE).id, t->w, t->h)) {
        rd__frame_free(&f);
        rd__log("fx local read: self-test: could not build its frame");
        return false;
    }
    int okL = 0, badL = -1, okS = 0, badS = -1;
    uint8_t gotL[4] = {0}, gotS[4] = {0};
    uint32_t localL = 0, localS = 0;
    const bool wasBlocked = g_rd.msaaBlocked;
    g_rd.msaaBlocked = true; /* no MSAA epoch: the local read's own draws */
    const bool doneL = stRun(&f, t, &okL, &badL, gotL, &localL);
    g_rd.profile.fxDstLocal = false; /* the snapshot's replay */
    const bool doneS = stRun(&f, t, &okS, &badS, gotS, &localS);
    g_rd.profile.fxDstLocal = true;
    g_rd.msaaBlocked = wasBlocked;
    rd__frame_free(&f);
    if (s_stRead.tex.id) {
        rhi_destroy_texture(s_stRead.tex);
    }
    s_stRead.tex = (RhiTexture){0};
    t->clearPending = 1; /* the next replay starts SCENE from its clear */
    const bool ranL = localL > 0;
    const bool passed = doneL && ranL && badL < 0;
    const bool kept = (g_rd.profile.devSet & RD_PROFILE_FX_DST_LOCAL) != 0;
    char rl[96], rs[96];
    stResult(rl, sizeof rl, doneL, ranL, okL, badL, gotL, t);
    stResult(rs, sizeof rs, doneS, true, okS, badS, gotS, t);
    if (!passed && !kept) {
        rd__profile_self_test_off(RD_PROFILE_FX_DST_LOCAL);
    }
    rd__log("fx local read: %s (self-test: local %s, snapshot %s)%s on SCENE %ux%u at %ux%u texels",
            g_rd.profile.fxDstLocal ? "on" : "off", rl, rs,
            !passed && kept ? "; kept by [dev] fx_dst_local" : "", t->w, t->h, t->tw, t->th);
    return passed;
}
