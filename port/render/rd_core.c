/* rd_core.c: the recording half of rd.h.
 *
 * A frame is 13 command lists plus a payload arena (rd_internal.h).  The
 * game fiber records into the list rd_select_list chose; state calls record
 * deltas, they do not change anything at once.  rd_end_frame closes the
 * frame, walks its state deltas in replay order (lists 0..12, or 11..12 for
 * a keep frame) from the state the previous frame left, and hands it to the
 * replayer, which applies the same deltas to the same persistent state
 * block in the same order.  So state leaks between lists, and from one frame
 * into the next, exactly as GS registers do (rd.h, "Defaults and leakage").
 *
 * The two most recent closed frames are retained (the current one and the
 * one before it) for the interpolation (rd_interp.c); the frame
 * being recorded takes a third slot, and the frames a picture handed over
 * still reads keep theirs (RD_FRAME_RING, rd__frame_pinned).
 */
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>

#endif

#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../fmv/rd_video.h"
#include "rd_try_rows.h" /* the rc bench's experiment rows */
#include "rd_glass.h"    /* rd_glass_reset */
#include "rd_lamps.h"
#include "rd_log_line.h"
#include "rd_change_plan.h"
#include "rd_layout_epoch.h"
#include "fpenv_scope.h"
#include "rd_made_outside.h" /* what play makes outside the key cache, named */
#include "rd_internal.h"
#include "rd_beside.h"
#include "rd_glow_source.h"
#include "rd_loss_test.h"
#include "rd_shape.h"
#include "rd_hold.h"
#include "rd_icon_hold.h" /* rd__icon_pass_drop */
#include "rd_change_line.h"
#include "rd_loss_keep.h"   /* rd__loss_keep_recycle */
#include "rd_layer.h"       /* the display layer's reserved slots */
#include "rd_ledger_live.h" /* the scene ledger: the box cull's drops by model */
#include "rd_fsr3.h"        /* rd__fsr3_fp16_word, the summary's precision */
#include "modelpack.h"      /* the model pack switch */
#include "rd_mesh.h"
#include "rd_present_scene.h"
#include "rd_shadow_tile.h" /* rd__shadow_tile_shutdown */
#include "rd_shadowres.h"   /* the shadow levels' start line */
#include "rd_tex.h"
#include "rd_tex_decode.h"
#include "rd_tex_need.h"
#include "rd_tex_zoom.h"
#include "rd_tex_phases.h" /* the contents a texture keeps */
#include "rd_tone.h"
#include "rd_upscale_temporal.h"
#include "rd_upscale.h"
#include "rd_velocity.h"
#include "rd_occ_pay.h"
#include "rd_present_parts.h" /* a frame's RdWaitStage */
#include "rd_vis.h"
#include "rd_vu_record.h" /* the record's write on the display line */
#include "rd_vu_skin_check.h"
#include "rd_zc_fast.h"       /* the zero cut's kept tables, freed at rd_shutdown */
#include "rhi_device_table.h" /* the summary's device table rows */
#include "rd_device_rows.h"   /* rd__device_value */
#include "rd_start_checks.h"  /* the start-up checks' order, times and turns */
#include "rd_log_repeat.h"    /* the bench's repeated lines written once */
#include "rd_depth_alone.h"   /* the depth copied without its stencil */
#include "rd_floor.h"         /* rd__depth_copy_floor_skip */
#include "rd_sheet_half.h"    /* the sheets' reserved slot */
#include "texpack.h"

RdContext g_rd;

static void sceneScaleEnv(RdSettings *st); /* the file's end */

static RdHostCall s_hostCall;
static RdReplayGate s_replayGate; /* rd_set_replay_gate: Frame rate Original's skip */
/* The picture kept back from the close until the next frame is open
 * (rd_thread.h "the next frame"): its frame, NULL none, and what was busy at
 * its gate; and whether rd_frame_go came after the frame closed before, so a
 * caller that never calls it has its pictures handed over at the close */
static const RdFrame *s_heldPicture;
static int s_heldBusyBy;
static double s_heldAtMs; /* when it was kept back (rd__now_ms) */
static bool s_goComes;
static int s_origBusyBy; /* rd_original_busy_by: the gate's busy, by what (game thread) */

double rd__now_ms(void)
{
#ifdef _WIN32
    LARGE_INTEGER f, c;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    return (double)c.QuadPart * 1e3 / (double)f.QuadPart;
#else
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec * 1e3 + (double)t.tv_nsec / 1e6;
#endif
}

void rd_set_host_call(RdHostCall call)
{
    s_hostCall = call;
}

void rd_set_replay_gate(RdReplayGate gate)
{
    s_replayGate = gate;
}

/* fn(arg) on the host stack of the calling thread (rd_set_host_call) */
static void onHostStack(void (*fn)(void *arg), void *arg)
{
    if (s_hostCall) {
        s_hostCall(fn, arg);
    } else {
        fn(arg);
    }
}

void rd__on_host(void (*fn)(void *arg), void *arg)
{
    /* the window's render thread runs it between pictures, the game thread
     * waiting (rd_thread.h); parked or without it, as before */
    if (rd__render_call(fn, arg)) {
        return;
    }
    onHostStack(fn, arg);
}

/* fn(arg) on the game thread's host stack with the render thread idle, never
 * on the render thread: a call whose progress pumps the window's events
 * (SDL's event calls are the main thread's), as a display change's
 * pipelines do (rd_set_display_progress); its RHI calls wait for the render
 * thread through the call guard, and the pictures its screen presents are
 * posted there as any of the game thread's */
static void onGameHost(void (*fn)(void *arg), void *arg)
{
    (void)rd_thread_drain();
    onHostStack(fn, arg);
}

/* false in the game: a stub command is logged once and skipped; the tests
 * set it (rd__set_not_implemented_fatal(true)) so a stub replayed stops them */
static bool s_notImplementedFatal = false;
static bool s_notImplementedLogged;

static uint32_t s_notImplementedCount;

/* ------------------------------------------------------------ diagnostics */

/* one write a line (rd_log_line.h): the streams are unbuffered, so three
 * calls let another thread's line land inside this one */
void rd__log(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    {
        /* a line the bench's variants repeat, written once (rd_start_checks.h) */
        va_list q;
        va_copy(q, ap);
        const bool drop = rd__log_repeat_drop(fmt, q);
        va_end(q);
        if (drop) {
            va_end(ap);
            return;
        }
    }
    (void)rd_log_line_write(stderr, "rd: ", NULL, fmt, ap);
    va_end(ap);
}

char g_rdSumBlend[288];
char g_rdSumFog[224];
char g_rdSumPrepass[352];

void rd_summary_text(char *out, size_t size)
{
    char split[48] = "";
    /* the window's careful policy (rd_set_pipeline_policy) */
    const RdPipelineSetPolicy *pol = rd_pipeline_policy();
    const bool careful =
        pol->batch || pol->maxThreads || pol->memoryBudgetMB || pol->cacheEachBatch;

    if (g_rd.passSplit) {
        snprintf(split, sizeof split, ", pass split every %u VU draws", g_rd.passSplit);
    }
    /* the device table's count of rows in force on this device (every
       backend notes it at its start-up lines, which name the rows:
       port/rhi/rhi_device_table.h rhi_device_table_start) */
    const char *rows = rhi_device_table_noted();
    snprintf(out, size,
             "blend %s; profile %s; index values dense (marks in the stream); fog %s; VU shaders "
             "%s%s%s%s; VU pre-pass %s%s; VU merge %s; VU fuse %s; constant reads %s; fades "
             "fold %s; cull %s; pipelines %s (pool %d, cache %d); menu text %s; FSR 3.1 fp16 "
             "%s%s%s",
             g_rdSumBlend[0] ? g_rdSumBlend : "(self-test not reached)",
             rd__profile_text()[0] ? rd__profile_text() : "(not decided)",
             g_rdSumFog[0] ? g_rdSumFog : "(self-test not reached)",
             g_rd.vuFallbackPlain ? "one set, fallback plain (" : "one set",
             g_rd.vuFallbackPlain && g_rd.vuPlainBrief ? g_rd.vuPlainBrief : "",
             g_rd.vuFallbackPlain ? ")" : "", split,
             g_rdSumPrepass[0] ? g_rdSumPrepass : "(self-test not reached)",
             /* the pre-pass's batches (rd_replay_vu.c vuPrepassRun) */
             !g_rd.vuPrepass   ? ""
             : g_rd.vuPreBatch ? "; pre-pass draws batched"
                               : "; pre-pass draws one an entry",
             rd__vu_merge_text(), /* the draw merge (rd_replay_vu.c vuMergeInit) */
             rd__vu_fuse_text(),  /* the fused scissor pair (rd_replay_vu.c vuMergeInit) */
             rd__const_reads_on() ? "on" : "off", /* rd_const_read.c */
             rd__fades_fold_on() ? "on" : "off",  /* rd_fades_fold.c */
             rd__vis_mode_name(rd__vis_mode()),   /* rd_vis.c */
             careful && rd__pipelines_lazy_on()
                 ? "the careful start-up set, stopped at its budget (the rest on first use)"
             : rd__pipelines_lazy_on() ? "on first use (no start-up set)"
             : careful                 ? "the careful start-up set"
                                       : "the start-up set",
             RHI_PIPELINE_POOL_MAX, RD_PIPELINE_CACHE_MAX,
             /* the sheets of scale 1, 2 and 3 on the tile-based classes (rd_tex.c
                rd__sheet_baked) */
             g_rd.sheetShader           ? "shader"
             : g_rd.profile.sheetBake2x ? "baked at 1x, 2x and 3x (the shader above)"
                                        : "baked at 1x (the shader above)",
             /* FSR 3.1's precision (rd_fsr3.c, issue 203) */
             rd__fsr3_fp16_word(),
             /* the device table's rows (rhi_device_table.h) */
             rows ? "; " : "", rows ? rows : "");
}

/* ------------------------------------------------ the VU index spans
 * Issue 95: Vulkan holds a draw's index values to maxDrawIndexedIndexValue
 * (2^24 - 1 without fullDrawIndexUint32) and Mali sizes a draw's vertex
 * storage by the span; since the marks moved into the stream the widest
 * span of a frame is 14,314 and no draw passes 2^24 - 1 (rd_stream_audit).
 * One replay in SPAN_EVERY measures every indexed VU draw's span from its
 * CPU index list (rd_replay_vu.c doVuDraw, rd__span_idx), a grid's from its
 * batch count and vertices per batch (rd__span_range: its indices are
 * written to the mapped upload ring, uncached memory, never read back), so a regression
 * shows in the log of a run: the first measured frame's line, a line for
 * any frame with a draw past 2^24 - 1 (the first 4), and the loss
 * report's (rd_index_span_text). */
#define SPAN_EVERY 64u
#define SPAN_LIMIT ((1u << 24) - 1u)

static struct {
    bool on;             /* this replay is measured */
    const uint32_t *idx; /* the draw's CPU index list (NULL: none) */
    bool range;          /* no list: the draw's values span lo..hi */
    uint32_t lo, hi;
    uint32_t fWidest, fOver, fDraws;                  /* this replay's */
    uint32_t widest, over, draws, frames, overFrames; /* the run's measured replays */
    uint32_t widestFrame;
    bool logged;
} s_span;

/* Issue 106: a DATE draw on SCENE reads the alpha bit through the
 * snapshot, and with MSAA the snapshot is taken from SCENE as the epoch
 * resolved it (the colour the mean of the samples: an edge pixel's alpha
 * bit can be lost or gained there); counted by replay for the F12 water
 * line (rd__date_msaa_last) */
static RdDateMsaa s_dateMs, s_dateMsLast;

void rd__span_idx(const uint32_t *idx)
{
    s_span.idx = idx;
    s_span.range = false;
}

void rd__span_range(uint32_t lo, uint32_t hi)
{
    s_span.idx = NULL;
    s_span.range = true;
    s_span.lo = lo;
    s_span.hi = hi;
}

void rd__span_draw(uint32_t first, uint32_t count)
{
    if (!s_span.on || (!s_span.idx && !s_span.range) || count == 0) {
        return;
    }
    uint32_t lo = UINT32_MAX, hi = 0;
    if (s_span.range) {
        lo = s_span.lo;
        hi = s_span.hi;
    } else {
        const uint32_t *v = s_span.idx + first;
        for (uint32_t i = 0; i < count; i++) {
            lo = v[i] < lo ? v[i] : lo;
            hi = v[i] > hi ? v[i] : hi;
        }
    }
    const uint32_t span = hi - lo;
    s_span.fWidest = span > s_span.fWidest ? span : s_span.fWidest;
    s_span.fOver += span > SPAN_LIMIT;
    s_span.fDraws++;
}

void rd__date_snap(const RdTargetRec *tc, bool closing, bool ended)
{
    if (tc == rd__target_rec(RD_TARGET_SCENE + 1)) {
        s_dateMs.sceneSnaps++;
        s_dateMs.closing += closing;
        s_dateMs.afterResolve += closing || ended;
    } else {
        s_dateMs.otherSnaps++;
    }
}

void rd__date_msaa_last(RdDateMsaa *out)
{
    *out = s_dateMsLast;
}

/* the measured replay's end: its line, the run's totals */
static void spanFrameEnd(const RdFrame *f)
{
    s_span.on = false;
    if (!s_span.fDraws) {
        return;
    }
    s_span.frames++;
    s_span.draws += s_span.fDraws;
    s_span.over += s_span.fOver;
    s_span.overFrames += s_span.fOver != 0;
    if (s_span.fWidest >= s_span.widest) {
        s_span.widest = s_span.fWidest;
        s_span.widestFrame = f->number;
    }
    const uint32_t devMax = rhi_limits()->maxDrawIndexedIndexValue;
    if (!s_span.logged) {
        s_span.logged = true;
        rd__log("VU index span: frame %u (the first measured, one replay in %u from here): the "
                "widest %u over %u indexed VU draws, %u past 2^24 - 1; the device takes values up "
                "to %u",
                f->number, SPAN_EVERY, s_span.fWidest, s_span.fDraws, s_span.fOver, devMax);
    } else if (s_span.fOver && s_span.overFrames <= 4) {
        rd__log("VU index span: frame %u has %u indexed VU draws past 2^24 - 1 (the widest %u; "
                "the device takes values up to %u)%s",
                f->number, s_span.fOver, s_span.fWidest, devMax,
                s_span.overFrames == 4 ? "; further frames only counted" : "");
    }
}

void rd__diag_frame(const RdFrame *f, uint32_t samples)
{
    if (f == NULL) {
        /* a replay begins (g_rd.replayCounter already counts it) */
        s_span.on = g_rd.replayCounter % SPAN_EVERY == 1u;
        s_span.idx = NULL;
        s_span.range = false;
        s_span.fWidest = s_span.fOver = s_span.fDraws = 0;
        memset(&s_dateMs, 0, sizeof(s_dateMs));
        return;
    }
    if (s_span.on) {
        spanFrameEnd(f);
    }
    s_dateMs.samples = samples > 1u ? samples : 0u;
    s_dateMsLast = s_dateMs;
}

void rd_index_span_text(char *out, size_t size)
{
    if (!s_span.frames) {
        snprintf(out, size, "VU index span: no frame measured yet");
        return;
    }
    snprintf(out, size,
             "VU index span: the widest %u (frame %u) over %u measured frames (one replay in %u), "
             "%u indexed VU draws past 2^24 - 1 of %u in %u frames; the device takes values up "
             "to %u",
             s_span.widest, s_span.widestFrame, s_span.frames, SPAN_EVERY, s_span.over,
             s_span.draws, s_span.overFrames,
             g_rd.hasDevice ? rhi_limits()->maxDrawIndexedIndexValue : 0u);
}

void rd__log_once(int bit, const char *fmt, ...)
{
    /* either thread's: a frame recorded and a picture walked at once */
    const uint32_t mask = 1u << bit;
    if ((__atomic_load_n(&g_rd.onceFlags, __ATOMIC_RELAXED) & mask) != 0 ||
        (__atomic_fetch_or(&g_rd.onceFlags, mask, __ATOMIC_RELAXED) & mask) != 0) {
        return;
    }
    va_list ap;
    va_start(ap, fmt);
    (void)rd_log_line_write(stderr, "rd: ", " (reported once)", fmt, ap);
    va_end(ap);
}

void rd__not_implemented(const char *what)
{
    s_notImplementedCount++;
    if (s_notImplementedFatal) {
        fprintf(stderr, "rd: replay of %s is not implemented yet\n", what);
        abort();
    }
    if (!s_notImplementedLogged) {
        s_notImplementedLogged = true;
        fprintf(stderr, "rd: replay of %s is not implemented yet: skipped (reported once)\n", what);
    }
}

void rd__set_not_implemented_fatal(bool fatal)
{
    s_notImplementedFatal = fatal;
}

uint32_t rd__not_implemented_count(void)
{
    return s_notImplementedCount;
}

/* ------------------------------------------------------------ state block */

void rd__reset_state_block(RdStateBlock *s)
{
    memset(s, 0, sizeof(*s));
    s->ds.test = rd_test_from_gs(RD_TEST_Z_ALWAYS);
    s->ds.blend = RD_BLEND_LERP_AS;
    s->ds.blendFix = 0x80;
    s->ds.zwrite = RD_ZWRITE_ON;
    s->ds.colclamp = 1;
    s->ds.texa = RD_TEXA_80_80;
    s->ds.texFn = RD_TEXFN_MODULATE;
    s->ds.tcc = RD_TCC_RGBA;
    s->ds.colorMask = 0xF;
    s->color = RD_TARGET_SCENE + 1;
    s->depth = RD_TARGET_SCENE + 1;
    s->gsW = g_rd.gsW ? g_rd.gsW : 512;
    s->gsH = g_rd.gsH ? g_rd.gsH : 512;
    s->useOffset = 1;
    s->scissor[2] = (int32_t)s->gsW - 1;
    s->scissor[3] = (int32_t)s->gsH - 1;
    s->gouraud = 1;
    s->aa1 = 0;
}

static uint8_t maskFromFbmsk(uint32_t fbmsk)
{
    uint8_t m = 0;
    if (fbmsk == RD_FBMSK_SOURCE_LIGHT || fbmsk == RD_FBMSK_SOURCE_DEPTH) {
        return fbmsk == RD_FBMSK_SOURCE_LIGHT ? 0x7 : 0; /* rd_glow_source.c */
    }
    for (int c = 0; c < 4; c++) {
        uint32_t bits = (fbmsk >> (8 * c)) & 0xFF;
        if (bits != 0 && bits != 0xFF) {
            rd__log_once(
                RD_ONCE_FBMSK,
                "FRAME.FBMSK 0x%08x masks part of a channel; the port masks whole channels", fbmsk);
        }
        if (bits != 0xFF) {
            m |= (uint8_t)(1u << c);
        }
    }
    return m;
}

bool rd__apply_state(RdStateBlock *s, const RdCmd *c)
{
    RdDrawState *d = &s->ds;
    switch (c->type) {
    case RDC_TEST:
        d->test.ate = c->b[0];
        d->test.atst = c->b[1];
        d->test.aref = c->b[2];
        d->test.afail = c->b[3];
        d->test.date = c->b[4];
        d->test.zte = c->b[5];
        d->test.ztst = c->b[6];
        return true;
    case RDC_BLEND:
        d->blend = c->b[0];
        d->blendFix = c->b[1];
        d->abe = c->b[2];
        return true;
    case RDC_ABE:
        d->abe = c->b[0];
        return true;
    case RDC_ZWRITE:
        d->zwrite = c->b[0];
        return true;
    case RDC_FBA:
        d->fba = c->b[0];
        return true;
    case RDC_PABE:
        d->pabe = c->b[0];
        return true;
    case RDC_COLCLAMP:
        d->colclamp = c->b[0];
        return true;
    case RDC_TEXA:
        d->texa = c->b[0];
        return true;
    case RDC_FILTER:
        d->magFilter = c->b[0];
        d->minFilter = c->b[1];
        s->tex1Lod = c->u[0];
        return true;
    case RDC_WRAP:
        d->wrap.s = c->b[0];
        d->wrap.t = c->b[1];
        return true;
    case RDC_TEXTURE:
        s->tex = c->u[0];
        d->texFn = c->b[0];
        d->tcc = c->b[1];
        d->texEnabled = 1;
        return true;
    case RDC_TEXTURE_OFF:
        d->texEnabled = 0;
        return true;
    case RDC_UVOFFSET:
        s->uvOffset[0] = c->f[0];
        s->uvOffset[1] = c->f[1];
        return true;
    case RDC_COLORMASK:
        d->fbmsk = c->u[0];
        d->colorMask = maskFromFbmsk(c->u[0]);
        return true;
    case RDC_TARGET:
        s->color = c->u[0];
        s->depth = c->u[1];
        s->gsW = c->u[2] & 0xFFFF;
        s->gsH = c->u[2] >> 16;
        s->useOffset = c->b[0];
        s->scissor[0] = 0;
        s->scissor[1] = 0;
        s->scissor[2] = (int32_t)s->gsW - 1;
        s->scissor[3] = (int32_t)s->gsH - 1;
        return true;
    case RDC_SCISSOR:
        for (int i = 0; i < 4; i++) {
            s->scissor[i] = (int32_t)c->u[i];
        }
        return true;
    case RDC_ALPHA:
        d->blend = c->b[0];
        d->blendFix = c->b[1];
        return true;
    case RDC_SHADE:
        s->gouraud = c->b[0];
        return true;
    case RDC_AA1:
        s->aa1 = c->b[0];
        return true;
    case RDC_UPSCALE_POINT: /* a marker: no state (rd_upscale.h) */
        return true;
    default:
        return false;
    }
}

/* ----------------------------------------------------------------- frames */

void rd__frame_reset(RdFrame *f)
{
    if (!rd__beside_on() || rd__frame_pinned(f)) {
        rd__texlock_own(); /* a picture reads it (rd_begin_frame takes no such slot) */
    }
    for (int l = 0; l < RD_LIST_COUNT; l++) {
        f->lists[l].count = 0;
    }
    f->payloadSize = 0;
    for (uint32_t i = 0; i < f->tempCount; i++) {
        rd__temp_target_free(f->tempTargets[i]);
    }
    f->tempCount = 0;
    rd__water_frame_reset(f); /* block targets, aliases, camera scopes */
    f->hasCamera = 0;
    f->texZoom = rd__tex_zoom_now();
    /* the slot's last cut goes with it: rd_end_frame sets camera.cut and
     * only rd_set_camera clears it, so a frame that sets no camera would
     * otherwise snap as a cut every RD_FRAME_RING frames after one */
    f->camera.cut = 0;
    f->hasVu = 0;
    f->headValid = 0;
    f->cut = 0;
    f->freeCamera = 0;
    f->fade = 0;
    f->textItems = 0;
    f->cullDropCount = 0;
    f->closed = 0;
    f->waitStage = 0;
    f->filtered = 0;
    f->texMark = 0;
    f->keep = 0;
    f->number = 0;
    f->serial = 0;
    rd__frame_sent_clear(f);
}

void rd__frame_free(RdFrame *f)
{
    rd__frame_reset(f);
    for (int l = 0; l < RD_LIST_COUNT; l++) {
        free(f->lists[l].cmds);
        f->lists[l].cmds = NULL;
        f->lists[l].cap = 0;
    }
    free(f->payload);
    f->payload = NULL;
    f->payloadCap = 0;
}

uint32_t rd__frame_payload(RdFrame *f, const void *data, uint32_t size)
{
    uint32_t off = (f->payloadSize + 7u) & ~7u;
    uint32_t end = off + size;
    if (end < off || end > 0x80000000u) {
        /* past 2 GiB the doubling below would wrap to 0 and never end */
        rd__log("payload arena: %u + %u bytes is past 2 GiB", off, size);
        abort();
    }
    if (end > f->payloadCap) {
        uint32_t cap = f->payloadCap ? f->payloadCap : 64 * 1024;
        while (cap < end) {
            cap *= 2;
        }
        uint8_t *p = realloc(f->payload, cap);
        if (!p) {
            rd__log("payload arena: out of memory (%u bytes)", cap);
            abort();
        }
        f->payload = p;
        f->payloadCap = cap;
    }
    /* the alignment gap zeroed: the frame is dumped and hashed whole */
    if (off > f->payloadSize) {
        memset(f->payload + f->payloadSize, 0, off - f->payloadSize);
    }
    if (data && size) {
        memcpy(f->payload + off, data, size);
    } else if (size) {
        memset(f->payload + off, 0, size);
    }
    f->payloadSize = end;
    return off;
}

void rd__walk(const RdFrame *f, int keep, RdStateBlock *state, RdWalkFn fn, void *user)
{
    for (int l = rd__first_list(keep); l < RD_LIST_COUNT; l++) {
        const RdCmdList *cl = &f->lists[l];
        for (uint32_t i = 0; i < cl->count; i++) {
            rd__apply_state(state, &cl->cmds[i]);
            if (fn) {
                fn(user, l, i, &cl->cmds[i], state);
            }
        }
    }
}

RdFrame *rd__rec_frame(void)
{
    return g_rd.recIndex >= 0 ? &g_rd.frames[g_rd.recIndex] : NULL;
}

RdCmd *rd__push(uint8_t type)
{
    RdFrame *f = rd__rec_frame();
    if (!f) {
        rd__log_once(RD_ONCE_OUTSIDE_FRAME,
                     "rd call outside rd_begin_frame/rd_end_frame dropped (command %u)",
                     (unsigned)type);
        return NULL;
    }
    RdCmdList *cl = &f->lists[g_rd.list];
    if (cl->count == cl->cap) {
        uint32_t cap = cl->cap ? cl->cap * 2 : 256;
        RdCmd *p = realloc(cl->cmds, (size_t)cap * sizeof(RdCmd));
        if (!p) {
            rd__log("command list: out of memory");
            abort();
        }
        cl->cmds = p;
        cl->cap = cap;
    }
    RdCmd *c = &cl->cmds[cl->count++];
    memset(c, 0, sizeof(*c));
    c->type = type;
    return c;
}

static void setKey(RdCmd *c, RdKey key)
{
    c->keyLo = (uint32_t)key;
    c->keyHi = (uint32_t)(key >> 32);
}

/* ---------------------------------------------------------------- targets */

static void namedTargetDesc(int id, uint32_t gsW, uint32_t gsH, uint32_t *w, uint32_t *h,
                            RhiFormat *fmt, uint8_t *depth)
{
    *fmt = RHI_FMT_RGBA8_UNORM;
    *depth = 0;
    switch (id) {
    case RD_TARGET_SCENE:
        *w = gsW;
        *h = gsH;
        *depth = 1;
        break;
    case RD_TARGET_DISPLAY:
    case RD_TARGET_DISPLAY_HELD: /* DISPLAY's copy (the motion blur) */
        *w = gsW;
        *h = gsH / 2;
        break;
    /* The work buffers and the shadow levels: the PS2's sizes per 512
     * columns of the frame (Shadow.c, staticBlur.c and GsBase.c's softening
     * draw them as ico_frame_x of their 4:3 widths), so a buffer pixel
     * covers the screen pixels it covers on the PS2 at every aspect: W / 2,
     * W / 4 or W / 8 across for the 256, 128 and 64 of the 4:3 frame
     * (W = gsW, the native frame's width, a multiple of 16), the PS2's
     * heights; at 4:3 the PS2's sizes. */
    case RD_TARGET_SHADOW0:
        *w = gsW / 2;
        *h = 256;
        break;
    case RD_TARGET_SHADOW1:
        *w = gsW / 4;
        *h = 128;
        break;
    case RD_TARGET_SHADOW2:
        *w = gsW / 8;
        *h = 64;
        break;
    case RD_TARGET_WORK0:
    case RD_TARGET_WORK3:      /* TBP 0x3000, 256 x 128 at 4:3 */
    case RD_TARGET_WORK3_HELD: /* WORK3's copy (rd_glow_hold.c) */
        *w = gsW / 2;
        *h = 128;
        break;
    case RD_TARGET_WORK2: /* TBP 0x2E00, the scene-sized flare mask */
    case RD_TARGET_AURA_WORK:
        *w = gsW;
        *h = gsH;
        break;
    case RD_TARGET_WORK1:
    case RD_TARGET_AA0:
        *w = gsW / 2;
        *h = 256;
        break;
    case RD_TARGET_AA1:
    case RD_TARGET_FEED128: /* 128 x 128 at 4:3, whatever the name says */
    case RD_TARGET_FEED_HELD:
    case RD_TARGET_AURA_TAP:
        *w = gsW / 4;
        *h = 128;
        break;
    case RD_TARGET_WORK2_PAD:
        *w = gsW / 2;
        *h = 64;
        break;
    case RD_TARGET_DATE_SNAPSHOT:
        *w = gsW;
        *h = gsH;
        *fmt = RHI_FMT_R8_UNORM;
        break;
    default:
        *w = *h = 1;
        break;
    }
    if (*w == 0) {
        *w = 1; /* a test's frame narrower than 8 pixels */
    }
    if (id == RD_TARGET_WORK2 && rd__lamps_lowres_on()) {
        *depth = 1; /* the lamps' own depth at that size (rd_lamps.c) */
    }
    if (id == RD_TARGET_AURA_WORK && rd__tr_aura_gs()) {
        *depth = 1; /* the rc bench's aura row: its own depth at the GS size (rd_try_rows.h) */
    }
    /* the scene's scale applies to a scene-class target's texture, not to
     * the GS size: rd__target_scale_of */
}

/* The scene-class targets, which take the Enhanced scene resolution: the
 * frame-sized buffers (SCENE, WORK2, AURA_WORK, the DATE snapshot), DISPLAY
 * and its held copy.  Their GS width is the native frame's (g_rd.gsW: the
 * frame head's gsW, GsBase.c gsFrame.w), so a wide picture has more GS
 * pixels, not wider ones.  The other named targets are the work buffers and
 * the shadow levels, as wide as the frame per 512 columns
 * (namedTargetDesc), at those GS sizes (the PS2's) at every scale. */
static int sceneClass(int id)
{
    /* WORK2 at the GS frame's size above 1x too under the lamps' LOWRES
     * (rd_lamps.h: the lamps and the mask drawn at the PS2's own resolution,
     * the reduction's input), with its own depth (namedTargetDesc) */
    return id == RD_TARGET_SCENE || id == RD_TARGET_DISPLAY ||
           (id == RD_TARGET_WORK2 && !rd__lamps_lowres_on()) ||
           (id == RD_TARGET_AURA_WORK && !rd__tr_aura_gs()) || id == RD_TARGET_DATE_SNAPSHOT ||
           id == RD_TARGET_DISPLAY_HELD;
}

/* DISPLAY and its held copy (the motion blur), of one size and scale */
static int displayClass(int id)
{
    return id == RD_TARGET_DISPLAY || id == RD_TARGET_DISPLAY_HELD;
}

/* Shadow.c's blur levels (SHADOW0..2) keep the PS2 sizes per 512 columns at
 * every scale (W / 2, W / 4 and W / 8 across, 256, 128 and 64 lines: their
 * GS sizes, namedTargetDesc).  The shadow's blur is not a GS distance there
 * but the levels' resolution itself (each level a bilinear half of the one
 * before, 256, 128 and 64 texels over 512 screen columns, composited back
 * with bilinear magnification).  On a wide frame the levels are as much
 * wider as the frame, so the penumbra is the same number of screen pixels
 * at every aspect.  Their composites into a scaled SCENE take one bilinear
 * tap as at 1x, the above-1x B-spline only with [dev] shadow_bspline
 * (rd_fx_plan.c rd__sprite_above1x); the work buffers' draws onto the
 * frame take the GS's filter too (rd__work_class). */
static int shadowLevel(int id)
{
    return id == RD_TARGET_SHADOW0 || id == RD_TARGET_SHADOW1 || id == RD_TARGET_SHADOW2;
}

/* rd__shadow_level (rd_internal.h): SHADOW0, SHADOW1 or SHADOW2 */
bool rd__shadow_level(const RdTargetRec *t)
{
    return t && t->named && t >= g_rd.targets && t < g_rd.targets + RD_TARGET_COUNT &&
           shadowLevel((int)(t - g_rd.targets));
}

/* rd__work_class (rd_internal.h): a named target that is neither
 * scene-class nor a shadow level */
bool rd__work_class(const RdTargetRec *t)
{
    if (!t || !t->named || t < g_rd.targets || t >= g_rd.targets + RD_TARGET_COUNT) {
        return false;
    }
    const int id = (int)(t - g_rd.targets);
    return !sceneClass(id) && !shadowLevel(id);
}

/* the answer goes to memory: the compiler keeps the call between the scope's
 * two (fpenv_scope.h) */
__attribute__((noinline)) static void texelsOf(uint32_t n, float k, uint32_t *out)
{
    const uint32_t v = (uint32_t)((float)n * k + 0.5f);
    *out = v ? v : 1u;
}

/* rd__texels (rd_internal.h) */
uint32_t rd__texels(uint32_t n, float k)
{
    uint32_t v = n;
    if (k != 1.0f) {
        const unsigned long long fp = ico_fpenv_scope_enter();
        texelsOf(n, k, &v);
        ico_fpenv_scope_leave(fp);
    }
    return v;
}

/* The texture size and scale of a target of GS size t->w x t->h: named is
 * the RdTargetId of a named target, -1 for a temporary one (scene-class when
 * it has the scene's GS size: the shadow count, rd_shadow.c, and a
 * render-to-texture block the game sizes as the frame, puddle.c).  At scale
 * 1 (Original, and every Enhanced target the options leave alone) tw == w,
 * th == h.  The scale is the resolution's alone: sx == sy, but under the
 * Window resolution, whose box keeps the PS2's pixel shape
 * (rd__apply_display).  A block of any other size that rd_block_target
 * made (t->block: puddle.c's and pool.c's reflections, the water at the
 * mill, the queen barrier's copy) takes the scene's scale too, in every
 * preset and at every aspect, both ways as SCENE has it, so its picture
 * has the scene's texels per GS pixel (the game sizes the block; its
 * picture is the one its own screen matrix gives, only finer): its depth
 * buffer is made at the same texture size, and the grids and sprites that
 * sample it address it in GS texels (the scale is the texture's alone).
 * At scale 1 that is its GS size, as before.  This was v0.11.6's Water
 * reflections: Sharp; Original, the GS size at every scale, is the tests'
 * ICO_RD_WATER_SCALE=0 (g_rd.waterPs2).  Every other temporary target and
 * every other named target (the work buffers, the shadow levels) is at its
 * GS size, the PS2's, at every scale. */
__attribute__((noinline)) static void targetScaleOf(RdTargetRec *t, int named)
{
    float sx = 1.0f, sy = 1.0f;
    int scene = named >= 0 ? sceneClass(named) : (t->w == g_rd.gsW && t->h == g_rd.gsH);
    if (scene && (displayClass(named) || named == RD_UPSCALED_NAMED)) {
        /* DISPLAY, its held copy and the upscaler's output UPSCALED: the
         * display scale, the scene's own but while a temporal upscaler
         * draws the scene below it (rd_upscale.h) */
        rd__display_scale(&sx, &sy);
        if (displayClass(named) && g_rd.fullHeight) {
            sy *= 2.0f; /* the full-height scene: no vertical halving */
        }
    } else if (scene) {
        sx = g_rd.sceneSx > 0.0f ? g_rd.sceneSx : 1.0f;
        sy = g_rd.sceneSy > 0.0f ? g_rd.sceneSy : 1.0f;
    } else if (named == RD_TARGET_WORK2 && rd__lamps_lowres_factor() > 1.0f) {
        /* the lamps' lowres2x (rd_lamps.h): twice the GS size, at most the
         * scene's scale (1 at 1x: nothing changes there) */
        const float k = rd__lamps_lowres_factor();
        sx = g_rd.sceneSx > k ? k : (g_rd.sceneSx > 1.0f ? g_rd.sceneSx : 1.0f);
        sy = g_rd.sceneSy > k ? k : (g_rd.sceneSy > 1.0f ? g_rd.sceneSy : 1.0f);
    } else if (named < 0 && t->block && !g_rd.waterPs2) {
        sx = g_rd.sceneSx > 0.0f ? g_rd.sceneSx : 1.0f;
        sy = g_rd.sceneSy > 0.0f ? g_rd.sceneSy : 1.0f;
    }
    t->sx = sx;
    t->sy = sy;
    t->tw = rd__texels(t->w, sx);
    t->th = rd__texels(t->h, sy);
    t->ox = 0.0f;
    /* Full pixel (rd__apply_display: g_rd.frameCropWe): a frame-wide
     * scene-class target holds the frame's exact visible width, its texels
     * the window's pixels (1920 at 1080p 16:9, not 688 x 2.8125 = 1935),
     * the same scale, centred, and RD_FULL_PIXEL_GUARD texels more at each
     * side: the reduction's sprite samples a whole texel to the right of
     * its pixel (rd_blur.c rd__blur_snap_verts; the left, mirrored), so
     * the window's last column needs the frame's column past it, which the
     * guard holds (without it the sample clamped and the column repeated
     * its neighbour).  The presenter leaves the guard out (rd_present.c
     * sourceCrop), so what is shown is the exact width.  The GS frame's
     * w sx / 2 - floor(tw / 2) texels at the left are not drawn (ox), so
     * GS pixel x is texel x sx - ox and the frame's centre (GS 2048) texel
     * floor(tw / 2) (rd_replay.c rd__frame_group_ex) */
    if (scene && g_rd.frameCropWe > 0.0f && t->w == g_rd.gsW && g_rd.frameCropWe < (float)t->w &&
        sx > 1.0f) {
        const uint32_t cw = rd__texels(1u, g_rd.frameCropWe * sx) + 2u * RD_FULL_PIXEL_GUARD;
        if (cw < t->tw) {
            /* the frame's centre on the texture's middle texel edge,
             * floor(tw / 2): a whole texel at every width, so the 4:3
             * columns are the 4:3 picture's texels at an odd width too (half
             * a texel left of the middle there) */
            t->ox = (float)t->w * sx * 0.5f - (float)(cw / 2u);
            t->tw = cw;
        }
    }
}

/* in the game's rounding, whichever thread makes the target (rd_present.c
 * rd__apply_display): a named one is made by the host's at the start and
 * after a change, by the game's at its first frame (rd_reset_scene) */
void rd__target_scale_of(RdTargetRec *t, int named)
{
    const unsigned long long fp = ico_fpenv_scope_enter();
    targetScaleOf(t, named);
    ico_fpenv_scope_leave(fp);
}

static const char *const s_targetNames[RD_TARGET_COUNT] = {
    "SCENE",    "DISPLAY",   "SHADOW0",   "SHADOW1",      "SHADOW2",   "WORK0",         "WORK1",
    "WORK2",    "WORK3",     "AA0",       "AA1",          "FEED128",   "DATE_SNAPSHOT", "AURA_WORK",
    "AURA_TAP", "WORK2_PAD", "FEED_HELD", "DISPLAY_HELD", "WORK3_HELD"};

const char *rd__target_name(uint32_t id)
{
    const RdTargetRec *t = rd__target_rec(id);
    if (!t) {
        return "gone";
    }
    if (t->block) {
        return "block";
    }
    const uint32_t slot = (id & 0xFFFF) - 1;
    const char *layer = rd__layer_slot_name(slot); /* COMPOSITE, PRE_DISPLAY, ... */
    return slot < RD_TARGET_COUNT ? s_targetNames[slot] : layer ? layer : "temporary";
}

uint8_t rd__target_code(uint32_t id)
{
    const RdTargetRec *t = rd__target_rec(id);
    if (!t) {
        return RD_PERF_TARGET_NONE;
    }
    if (t->block) {
        return RD_PERF_TARGET_BLOCK;
    }
    const uint32_t slot = (id & 0xFFFF) - 1;
    return slot < RD_TARGET_COUNT ? (uint8_t)slot : RD_PERF_TARGET_TEMP;
}

const char *rd_perf_target_name(int code)
{
    switch (code) {
    case RD_PERF_TARGET_BLOCK:
        return "block";
    case RD_PERF_TARGET_TEMP:
        return "temporary";
    case RD_PERF_TARGET_WINDOW:
        return "window";
    case RD_PERF_TARGET_RECORD:
        return "record";
    case RD_PERF_TARGET_ROWBOX:
        return "ROWBOX";
    case RD_PERF_TARGET_SHADOW_COUNT:
        return "count"; /* the label "shadow" (rd_perf_pass_label): "shadow count" */
    default:
        return code >= 0 && code < RD_TARGET_COUNT ? s_targetNames[code] : "none";
    }
}

RdTargetRec *rd__target_rec(uint32_t id)
{
    uint32_t slot = (id & 0xFFFF) - 1;
    if (id == 0 || slot >= RD_MAX_TARGETS) {
        return NULL;
    }
    RdTargetRec *t = &g_rd.targets[slot];
    if (rd__game_side() && (t->mine || t->gone)) {
        /* made or freed beside a picture's reads (rd_beside.h) */
        return t->gen == (id >> 16) && (!t->gone || rd__beside_applying()) ? t : NULL;
    }
    if (!rd__target_live(t) || t->gen != (id >> 16)) {
        return NULL;
    }
    return t;
}

bool rd__target_create_gpu(RdTargetRec *t, const char *name)
{
    if (!g_rd.hasDevice) {
        return true;
    }
    uint32_t usage = RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED | RHI_TEX_COPY_SRC | RHI_TEX_COPY_DST;
    /* the opted-in exact blend's destination read and DATE's local read
     * (rd_dst_read.c) */
    usage |= rd__dst_target_usage(t->format, &t->dstUsage);
    /* DATE's local read on the scene-class targets alone (the passes of a
     * target made for it begin readable, rd_replay.c
     * rd__pass_wants_readable): a DATE draw on any other target takes the
     * R8 snapshot */
    const int namedSlot = t->named && t >= g_rd.targets && t < g_rd.targets + RD_TARGET_COUNT
                              ? (int)(t - g_rd.targets)
                              : -1;
    if ((t->dstUsage & RD_DST_USAGE_LOCAL_DATE) && !(namedSlot >= 0 && sceneClass(namedSlot))) {
        t->dstUsage &= (uint8_t)~RD_DST_USAGE_LOCAL_DATE;
        if (!(t->dstUsage & RD_DST_USAGE_ATTACHMENT)) {
            usage &= ~(uint32_t)RHI_TEX_INPUT_ATTACHMENT;
        }
    }
    /* the RGBA8_UINT view fx_sprite_u_ps reads (rd_replay.c
     * doBlurSpriteDraw): the work class under the profile's uintViewWork,
     * the scene class under uintViewScene, on a device with the view */
    {
        static int8_t logged = -1;
        const int slot = t->named && t >= g_rd.targets && t < g_rd.targets + RD_TARGET_COUNT
                             ? (int)(t - g_rd.targets)
                             : -1;
        const bool work = rd__work_class(t), scene = slot >= 0 && sceneClass(slot);
        const bool device = rhi_limits()->uintView && g_rd.fs[RD_FS_FX_SPRITE_UINT].id != 0;
        t->uintView =
            t->format == RHI_FMT_RGBA8_UNORM && device &&
            ((work && g_rd.profile.uintViewWork) || (scene && g_rd.profile.uintViewScene));
        if (t->uintView) {
            usage |= RHI_TEX_UINT_VIEW;
        }
        const int8_t state = (int8_t)((g_rd.profile.uintViewWork ? 1 : 0) |
                                      (g_rd.profile.uintViewScene ? 2 : 0) | (device ? 4 : 0));
        if (logged != state) {
            logged = state;
            rd__log("UINT view: work targets %s, scene targets %s (the profile); the device's "
                    "view and fx_sprite_u_ps %s",
                    g_rd.profile.uintViewWork ? "on" : "off",
                    g_rd.profile.uintViewScene ? "on" : "off", device ? "present" : "absent");
        }
    }
    t->color = rhi_create_texture(&(RhiTextureDesc){t->tw, t->th, 1, t->format, usage, name, 0});
    t->colorState = RHI_STATE_UNDEFINED;
    if (t->withDepth) {
        /* every use the device allows, whichever way the fog reads it
         * (rd_fog_path.c): sampled in place, a copy source for its copy and
         * for the buffer path, so a change of path needs no new targets */
        const bool sampled = rhi_limits()->depthSampled;
        uint32_t dsUsage =
            RHI_TEX_DEPTH_STENCIL | RHI_TEX_COPY_SRC | (sampled ? (uint32_t)RHI_TEX_SAMPLED : 0u);
        /* the fog's local read (RD_FOG_LOCAL): the scene-class depth read
         * by its own pass as an input attachment, where the profile has it */
        if (g_rd.profile.fogLocal && rhi_limits()->localRead && namedSlot >= 0 &&
            sceneClass(namedSlot) &&
            (g_rd.fs[RD_FS_FOG_LOCAL].id || g_rd.fsNoDual[RD_FS_FOG_LOCAL].id)) {
            dsUsage |= RHI_TEX_INPUT_ATTACHMENT;
            t->dstUsage |= RD_DST_USAGE_LOCAL_DEPTH;
        }
        t->depth = rhi_create_texture(
            &(RhiTextureDesc){t->tw, t->th, 1, RHI_FMT_D32F_S8, dsUsage, name, 0});
        t->depthState = RHI_STATE_UNDEFINED;
        t->depthSampled = sampled;
    }
    return t->color.id != 0 && (!t->withDepth || t->depth.id != 0);
}

RhiTexture rd__sampled_depth(RhiCommandList cl, RdTargetRec *t, RdDepthCopy *copy, const char *name)
{
    if (!g_rd.depthCopy && t->depthSampled) {
        rd__transition(cl, t->depth, &t->depthState, RHI_STATE_DEPTH_READ);
        return t->depth;
    }
    const RhiTexture z = rd__depth_copy_take(cl, t, copy, name);
    if (!z.id) {
        rd__note_scene_pressure(); /* the fog's read: the scale comes down */
    }
    return z;
}

RhiTexture rd__depth_copy_take(RhiCommandList cl, RdTargetRec *t, RdDepthCopy *copy,
                               const char *name)
{
    /* the whole depth into a texture that is only ever sampled: the read
     * goes through a transfer, after the depth's last pass has stored it,
     * never through the attachment itself */
    if (copy->tex.id && (copy->w != t->tw || copy->h != t->th)) {
        rd__depth_copy_free(copy); /* both forms: a new size */
    }
    /* the rc bench's floor row: the copy the replay before took read again,
     * nothing copied (rd_floor.c) */
    if (rd__depth_copy_floor_skip(copy->tex.id != 0 && copy->state == RHI_STATE_SHADER_READ)) {
        return copy->tex;
    }
    /* both aspects, or the depth alone where nothing reads the copy's
     * stencil (rd_depth_alone.c); the other form's texture kept as the spare */
    const bool alone = rd__depth_alone_pick(name);
    if (copy->alone != alone) {
        const RhiTexture tex = copy->tex;
        const RhiState state = copy->state;
        copy->tex = copy->spare;
        copy->state = copy->spareState;
        copy->spare = tex;
        copy->spareState = state;
        copy->alone = alone;
    }
    if (!copy->tex.id) {
        /* the depth-stencil usage: Vulkan's sampled depth layout
         * (DEPTH_STENCIL_READ_ONLY_OPTIMAL) requires it; a copy source for
         * the fog's probe (rd_fog_path.c) */
        copy->tex = rhi_create_texture(
            &(RhiTextureDesc){t->tw, t->th, 1, RHI_FMT_D32F_S8,
                              RHI_TEX_SAMPLED | RHI_TEX_DEPTH_STENCIL | RHI_TEX_COPY_DST |
                                  RHI_TEX_COPY_SRC | (alone ? (uint32_t)RHI_TEX_DEPTH_ALONE : 0u),
                              name, 0});
        copy->state = RHI_STATE_UNDEFINED;
        copy->w = t->tw;
        copy->h = t->th;
    }
    if (!copy->tex.id) {
        return (RhiTexture){0};
    }
    rd__transition(cl, t->depth, &t->depthState, RHI_STATE_COPY_SRC);
    rd__transition(cl, copy->tex, &copy->state, RHI_STATE_COPY_DST);
    rhi_cmd_copy_texture(cl, t->depth, (RhiRect){0, 0, t->tw, t->th}, copy->tex, 0, 0);
    rd__transition(cl, copy->tex, &copy->state, RHI_STATE_SHADER_READ);
    return copy->tex;
}

void rd__depth_copy_free(RdDepthCopy *copy)
{
    rd__retire_texture(copy->tex);
    rd__retire_texture(copy->spare);
    memset(copy, 0, sizeof(*copy));
}

void rd__force_depth_copy(void)
{
    rd__set_fog_path(RD_FOG_COPY);
}

void rd__target_destroy_gpu(RdTargetRec *t)
{
    if (!g_rd.hasDevice) {
        return;
    }
    /* on the game thread with the render thread on, at its next job */
    rd__retire_texture(t->color);
    rd__retire_texture(t->depth);
    rd__retire_texture(t->snap);
    t->color = t->depth = t->snap = (RhiTexture){0};
}

/* One pass over the named targets at the scale in force.  True when a
 * scene-class target could not be created (the pass stops there: the caller
 * may retry smaller); any other failure is only logged, as it always was. */
static bool createNamedPass(bool stopOnSceneFail)
{
    for (int i = 0; i < RD_TARGET_COUNT; i++) {
        RdTargetRec *t = &g_rd.targets[i];
        if (t->live) {
            rd__target_destroy_gpu(t);
        }
        uint32_t keepViews[3];
        memcpy(keepViews, t->viewTex, sizeof(keepViews));
        memset(t, 0, sizeof(*t));
        memcpy(t->viewTex, keepViews, sizeof(keepViews));
        t->live = 1;
        t->named = 1;
        namedTargetDesc(i, g_rd.gsW, g_rd.gsH, &t->w, &t->h, &t->format, &t->withDepth);
        rd__target_scale_of(t, i);
        if (!rd__target_create_gpu(t, s_targetNames[i])) {
            if (stopOnSceneFail && sceneClass(i)) {
                return true;
            }
            rd__log("could not create target %s", s_targetNames[i]);
        }
        /* cleared at the first replay (rd_upload.c rd__clear_new_targets): a new
           texture holds whatever the driver's memory held before, and the
           first frames of a start sample DISPLAY (the game's kept frame
           buffer) before anything has drawn into it */
        t->clearPending = 1;
    }
    return false;
}

/* The named targets at the scene scale the options asked for.  A scene
 * scale the GPU cannot hold (16x of a wide picture is hundreds of megabytes
 * a target) would leave the scene targets without a texture and the picture
 * black, so the scale is halved, both axes together, until they fit or it
 * reaches 1x.  The scale in force then stays lowered until the options
 * change it (rd__apply_display), and rd_scene_scale_lowered reports it. */
static void createNamedTargets(void)
{
    if (g_rd.hasDevice) {
        /* what the last scale holds goes first, and really: a deferred free
           would still count against the allocations below */
        for (int i = 0; i < RD_TARGET_COUNT; i++) {
            rd__target_destroy_gpu(&g_rd.targets[i]);
        }
        /* Motion blur: Smooth's accumulator and its target, at the old size
         * (before the pool's clear, which destroys that target's textures) */
        rd__blur_smooth_free("the targets were made again");
        rd__scene_border_free(); /* SCENE's outer columns' copies, at the old height */
        rd__temp_target_pool_clear();
        rd__scene_caches_free();
        rd__effects_depth_free();
        rd__upscale_free(); /* UPSCALED, at the old display size (rd_upscale.c) */
        rhi_collect_garbage_now();
    }
    for (;;) {
        const bool canLower = g_rd.hasDevice && (g_rd.sceneSx > 1.0f || g_rd.sceneSy > 1.0f);

        if (!createNamedPass(canLower)) {
            break;
        }
        /* give back what this pass made before asking for less */
        for (int i = 0; i < RD_TARGET_COUNT; i++) {
            rd__target_destroy_gpu(&g_rd.targets[i]);
        }
        rhi_collect_garbage_now(); /* the next, smaller try must find this memory free */
        const float nx = g_rd.sceneSx * 0.5f < 1.0f ? 1.0f : g_rd.sceneSx * 0.5f;
        const float ny = g_rd.sceneSy * 0.5f < 1.0f ? 1.0f : g_rd.sceneSy * 0.5f;

        rd__log("display: scene %gx%g does not fit this GPU, falling back to %gx%g",
                (double)g_rd.sceneSx, (double)g_rd.sceneSy, (double)nx, (double)ny);
        g_rd.sceneSx = nx;
        g_rd.sceneSy = ny;
        g_rd.sceneFellBack = true;
    }
    rd__crack_fill_scene_made(); /* the crack filler's line at the scale made */
}

bool rd__scene_textures_remake(void)
{
    RdTargetRec *t = &g_rd.targets[RD_TARGET_SCENE];
    if (!g_rd.hasDevice || !t->live) {
        return false;
    }
    /* what was made from SCENE's textures first (createNamedTargets' order) */
    rd__scene_border_free();
    rd__scene_caches_free();
    rd__effects_depth_free();
    rd__target_destroy_gpu(t);
    t->dstUsage = 0; /* rd__target_create_gpu's, for the flags in force */
    const bool ok = rd__target_create_gpu(t, s_targetNames[RD_TARGET_SCENE]);
    t->clearPending = 1;
    return ok;
}

void rd__targets_remake(void)
{
    if (!g_rd.hasDevice) {
        return;
    }
    rhi_wait_idle();
    createNamedTargets();
    rd__temp_target_pool_clear(); /* made with the flags before */
}

void rd__note_scene_pressure(void)
{
    if (g_rd.hasDevice && (g_rd.sceneSx > 1.0f || g_rd.sceneSy > 1.0f)) {
        __atomic_store_n(&g_rd.scenePressure, true, __ATOMIC_RELAXED); /* any thread */
    }
}

void rd__note_target_pressure(const RdTargetRec *t)
{
    const int idx = (int)(t - g_rd.targets);
    const int scene = idx >= 0 && idx < RD_TARGET_COUNT ? sceneClass(idx)
                                                        : (t->w == g_rd.gsW && t->h == g_rd.gsH);
    /* a block at the scene's scale (rd__target_scale_of) comes down with
     * the scene */
    const int sharpBlock = t->block && (t->sx > 1.0f || t->sy > 1.0f);
    if (scene || sharpBlock) {
        rd__note_scene_pressure();
    }
}

static void tempLiveSet(RdTargetRec *t, uint8_t live)
{
    __atomic_store_n(&t->live, live, __ATOMIC_RELAXED);
}

/* t, not live, gets from's fields but live and gen: the other thread's walks
 * of the table ask for live meanwhile (rd__target_live) and look no further */
static void tempFill(RdTargetRec *t, const RdTargetRec *from)
{
    const size_t at = offsetof(RdTargetRec, named);
    memcpy((char *)t + at, (const char *)from + at, sizeof(*t) - at);
}

/* Temporary targets come from a pool.  A freed record keeps
 * its GPU textures (parked: not live, so its id is dead) and the next
 * allocation of the same texture size, format and depth takes them over:
 * the per-frame targets (the shadow count, the block targets, the decoder's
 * render-to-texture blocks) are created once, not every frame.  A taken
 * texture is cleared to zero at the first replay after (clearPending, the
 * content a new texture has on the drivers the tests run on), so a frame
 * never sees an earlier frame's pixels.  The GPU work of the frame that
 * freed it is ordered before by the queue and the transitions (the state
 * goes with the textures). */
static bool parkedFits(const RdTargetRec *t, const RdTargetRec *want)
{
    return !rd__target_live(t) && t->parked && t->tw == want->tw && t->th == want->th &&
           t->format == want->format && t->withDepth == want->withDepth;
}

uint32_t rd__temp_target_alloc(uint32_t w, uint32_t h, int withDepth, int keepAcross)
{
    return rd__temp_target_alloc_ex(w, h, withDepth, keepAcross, 0);
}

/* A temporary target taken while a picture's reads were open goes live; one
 * freed there is freed (rd_beside.h; the target's id) */
static void tempLive(void *data)
{
    RdTargetRec *t = rd__target_rec(*(const uint32_t *)data);
    if (t && t->mine) {
        t->mine = 0;
        tempLiveSet(t, 1);
    }
}

static void tempFree(uint32_t id);

static void tempFreeLater(void *data)
{
    tempFree(*(const uint32_t *)data);
}

void rd__make_owed_targets(void)
{
    for (int i = RD_TARGET_COUNT; i < RD_MAX_TARGETS; i++) {
        RdTargetRec *t = &g_rd.targets[i];
        if (rd__target_live(t) && t->owed) {
            t->owed = 0;
            /* (made meanwhile where the settings changed) */
            if (!t->color.id && !rd__target_create_gpu(t, "temp target")) {
                rd__note_target_pressure(t); /* as rd__temp_target_alloc_ex */
            }
        }
    }
}

uint32_t rd__temp_target_alloc_ex(uint32_t w, uint32_t h, int withDepth, int keepAcross, int block)
{
    if (rd__game_side() && !rd__beside_on()) {
        rd__texlock_own();
    }
    RdTargetRec want;
    memset(&want, 0, sizeof(want));
    want.w = w ? w : 1;
    want.h = h ? h : 1;
    want.format = RHI_FMT_RGBA8_UNORM;
    want.withDepth = withDepth ? 1 : 0;
    want.block = block ? 1 : 0;
    rd__target_scale_of(&want, -1);
    int pick = -1, empty = -1, other = -1;
    /* not the display layer's reserved slots (rd_layer.h), nor the sheets'
     * while asked (rd_sheet_half.h) */
    const int end = rd__sheet_half_temp_end();
    /* a replay takes targets of its own too (rd_blur_smooth.c) */
    rd__rec_lock();
    for (int i = RD_TARGET_COUNT; i < end; i++) {
        const RdTargetRec *t = &g_rd.targets[i];
        if (rd__target_live(t) || t->mine) {
            continue;
        }
        if (parkedFits(t, &want)) {
            pick = i;
            break;
        }
        if (!t->parked && empty < 0) {
            empty = i;
        } else if (t->parked && other < 0) {
            other = i;
        }
    }
    const bool reuse = pick >= 0;
    if (!reuse) {
        pick = empty >= 0 ? empty : other; /* a parked one of another size goes last */
    }
    if (pick < 0 && rd__game_side() && rd__beside_held()) {
        /* the ones freed beside a picture's reads are still taken: waited for */
        rd__rec_unlock();
        rd__texlock_own();
        rd__beside_apply();
        return rd__temp_target_alloc_ex(w, h, withDepth, keepAcross, block);
    }
    if (pick < 0) {
        rd__rec_unlock();
        rd__log_once(RD_ONCE_TEMP_FULL, "out of temporary targets (%d)", end - RD_TARGET_COUNT);
        return 0;
    }
    RdTargetRec *t = &g_rd.targets[pick];
    RdTargetRec keep = *t;
    const bool evict = !reuse && t->parked;
    uint32_t gen = (t->gen + 1) & 0xFFFF;
    tempFill(t, &want);
    t->gen = gen ? gen : 1;
    t->mine = 1; /* not a picture's yet: filled here, live below */
    /* the record is this call's from here (nobody takes one that is mine):
       the graphics calls below may wait for another thread, and that one
       for the lock */
    rd__rec_unlock();
    if (evict) {
        rd__target_destroy_gpu(&keep);
    }
    t->keepAcross = keepAcross ? 1 : 0;
    if (reuse) {
        t->color = keep.color;
        t->depth = keep.depth;
        t->colorState = keep.colorState;
        t->depthState = keep.depthState;
        t->dstUsage = keep.dstUsage; /* the texture's (rd__target_create_gpu) */
        t->snap = keep.snap;
        t->snapState = keep.snapState;
        rd__stats_here()->tempReused++;
    } else if (rd__game_side() && rd__beside_on() && g_rd.hasDevice) {
        /* its textures at the next replay's start, on the render thread: a
           graphics call here waits for that thread and the submit thread */
        t->owed = 1;
    } else if (!rd__target_create_gpu(t, "temp target")) {
        rd__note_target_pressure(t); /* the shadow count, a screen-size alias */
    }
    t->clearPending = 1;
    if (!rd__game_side()) {
        rd__rec_lock();
        tempLiveSet(t, 1);
        t->mine = 0;
        rd__rec_unlock();
    }
    rd__stats_here()->tempTargets++;
    uint32_t id = (t->gen << 16) | (uint32_t)(pick + 1);
    if (rd__game_side()) {
        uint32_t *op = rd__beside(tempLive, sizeof(id), 0, false);
        if (op) {
            *op = id;
            return id;
        }
        tempLive(&id);
    }
    return id;
}

static void texDestroy(RdTex tex);

void rd__temp_target_free(uint32_t id)
{
    RdTargetRec *t = rd__target_rec(id);
    if (!t || t->named) {
        return;
    }
    uint32_t *op = rd__beside(tempFreeLater, sizeof(id), 0, false);
    if (op) {
        *op = id;
        t->gone = 1;
        return;
    }
    tempFree(id);
}

/* rd__temp_target_free with nothing reading it */
static void tempFree(uint32_t id)
{
    RdTargetRec *t = rd__target_rec(id);
    if (!t) {
        return;
    }
    for (int v = 0; v < 3; v++) {
        if (t->viewTex[v]) {
            texDestroy((RdTex){t->viewTex[v]});
        }
    }
    /* parked with its textures for the next allocation of its size,
     * up to RD_TEMP_PARKED of them (more are sizes no frame asks for any
     * more: destroyed) */
    uint32_t parked = 0;
    rd__rec_lock();
    for (int i = RD_TARGET_COUNT; i < RD_MAX_TARGETS; i++) {
        parked += g_rd.targets[i].parked;
    }
    RdTargetRec keep = *t, drop = {0};
    if (parked >= RD_TEMP_PARKED) {
        drop = keep; /* destroyed below, the lock left */
        keep.color.id = 0;
    }
    tempLiveSet(t, 0);
    tempFill(t, &(RdTargetRec){0});
    t->parked = g_rd.hasDevice && keep.color.id != 0;
    if (t->parked) {
        t->w = keep.w;
        t->h = keep.h;
        t->tw = keep.tw;
        t->th = keep.th;
        t->format = keep.format;
        t->withDepth = keep.withDepth;
        t->color = keep.color;
        t->depth = keep.depth;
        t->colorState = keep.colorState;
        t->depthState = keep.depthState;
        t->dstUsage = keep.dstUsage;
        t->snap = keep.snap;
        t->snapState = keep.snapState;
    }
    rd__rec_unlock();
    rd__target_destroy_gpu(&drop);
    if (rd__stats_here()->tempTargets) {
        rd__stats_here()->tempTargets--;
    }
}

void rd__temp_target_pool_clear(void)
{
    rd__texlock_wait();
    for (int i = RD_TARGET_COUNT; i < RD_MAX_TARGETS; i++) {
        RdTargetRec *t = &g_rd.targets[i];
        if (!rd__target_live(t) && t->parked) {
            rd__target_destroy_gpu(t);
            const uint32_t gen = t->gen;
            memset(t, 0, sizeof(*t));
            t->gen = gen;
        }
    }
}

RdTarget rd_target(RdTargetId id)
{
    if ((int)id < 0 || id >= RD_TARGET_COUNT) {
        return (RdTarget){0};
    }
    return (RdTarget){(uint32_t)id + 1};
}

static RdTarget tempTarget(uint32_t gsW, uint32_t gsH, int withDepth, int keepAcrossFrames,
                           int block)
{
    uint32_t id = rd__temp_target_alloc_ex(gsW, gsH, withDepth, keepAcrossFrames, block);
    RdFrame *f = rd__rec_frame();
    if (id && !keepAcrossFrames) {
        if (f && f->tempCount < RD_MAX_TEMP_PER_FRAME) {
            f->tempTargets[f->tempCount++] = id;
            /* a picture kept back clears its own new targets only */
            rd__target_rec(id)->ahead = rd__picture_held();
        } else {
            rd__log("rd_temp_target outside a frame or past %d per frame: it is never freed",
                    RD_MAX_TEMP_PER_FRAME);
        }
    }
    return (RdTarget){id};
}

RdTarget rd_temp_target(uint32_t gsW, uint32_t gsH, int withDepth, int keepAcrossFrames)
{
    return tempTarget(gsW, gsH, withDepth, keepAcrossFrames, 0);
}

RdTarget rd__block_temp_target(uint32_t gsW, uint32_t gsH, int withDepth)
{
    return tempTarget(gsW, gsH, withDepth, 0, 1);
}

void rd_set_target(RdTarget color, RdTarget depth, uint32_t gsW, uint32_t gsH, int useOffset)
{
    /* a target rd_alias_target stands in for, with its own depth buffer */
    uint32_t alias = rd__alias_of(color.id);
    if (alias != 0) {
        const RdTargetRec *a = rd__target_rec(alias);
        if (depth.id == 0 || depth.id == color.id) {
            depth.id = a != NULL && a->withDepth ? alias : 0;
        }
        color.id = alias;
    }
    RdCmd *c = rd__push(RDC_TARGET);
    if (!c) {
        return;
    }
    c->u[0] = color.id;
    c->u[1] = depth.id;
    c->u[2] = (gsW & 0xFFFF) | ((gsH & 0xFFFF) << 16);
    /* bit 0 RD_TARGET_OFFSET, bit 1 RD_TARGET_HALF_Y (the flip's half offset) */
    c->b[0] = (uint8_t)(useOffset & (RD_TARGET_OFFSET | RD_TARGET_HALF_Y));
}

void rd_clear_target(RdTarget t, const uint8_t rgba[4], int clearDepth, uint32_t z)
{
    if (rd__alias_of(t.id) != 0) { /* a target rd_alias_target stands in for */
        t.id = rd__alias_of(t.id);
    }
    RdCmd *c = rd__push(RDC_CLEAR);
    if (!c) {
        return;
    }
    c->u[0] = t.id;
    if (rgba) {
        memcpy(c->b, rgba, 4);
    }
    c->b[4] = clearDepth ? 1 : 0;
    c->u[1] = z;
}

/* --------------------------------------------------------------- textures */

RdTexRec *rd__tex_rec(uint32_t id)
{
    uint32_t slot = (id & 0xFFFF) - 1;
    if (id == 0 || slot >= RD_MAX_TEXTURES || !g_rd.textures) {
        return NULL;
    }
    RdTexRec *t = &g_rd.textures[slot];
    const bool live = rd__tex_live(t);
    if (rd__game_side() && (t->mine || t->gone)) {
        /* made or freed beside a picture's reads (rd_beside.h) */
        return t->gen == (id >> 16) && (!t->gone || rd__beside_applying()) ? t : NULL;
    }
    if (!live || t->gen != (id >> 16)) {
        return NULL;
    }
    return t;
}

/* the highest generation a texture of an earlier rd_init had (rd_shutdown):
 * a slot used for the first time after rd_init starts above it, so an id
 * kept from before (a cache entry, a font page) names no texture of this
 * renderer */
static uint32_t s_texGenFloor;

/* t's record emptied but for its generation (rd__rec_lock held) */
static void texClear(RdTexRec *t)
{
    __atomic_store_n(&t->live, 0, __ATOMIC_RELEASE);
    memset((char *)t + offsetof(RdTexRec, kind), 0, sizeof(*t) - offsetof(RdTexRec, kind));
}

/* A free slot, its record empty and not live: the game thread's until
 * texLive (rd__rec_lock held) */
static uint32_t texTake(void)
{
    for (uint32_t i = 0; g_rd.textures && i < RD_MAX_TEXTURES; i++) {
        RdTexRec *t = &g_rd.textures[i];
        if (!rd__tex_live(t) && !t->mine) {
            uint32_t gen = ((t->gen ? t->gen : s_texGenFloor) + 1) & 0xFFFF;
            texClear(t);
            t->gen = gen ? gen : 1;
            return (t->gen << 16) | (i + 1);
        }
    }
    return 0;
}

static RdTexRec *texAt(uint32_t id)
{
    return id ? &g_rd.textures[(id & 0xFFFF) - 1] : NULL;
}

/* A new image texture's record (NULL: none free), to be filled and given to
 * texLive */
static RdTexRec *texAlloc(uint32_t *id)
{
    for (int pass = 0; pass < 2; pass++) {
        rd__rec_lock();
        *id = texTake();
        RdTexRec *t = texAt(*id);
        if (t) {
            t->mine = 1;
        }
        rd__rec_unlock();
        if (t) {
            return t;
        }
        if (!rd__game_side() || !rd__beside_held()) {
            break;
        }
        rd__texlock_wait(); /* the ones freed beside a picture's reads */
    }
    rd__log("out of texture slots (%d)", RD_MAX_TEXTURES);
    return NULL;
}

/* RdTexRec.texels: the next number (under rd__texlock_wait's rule, as the texels) */
static void texelsNew(RdTexRec *t)
{
    static uint64_t s_texels;
    t->texels = ++s_texels;
}

/* The whole texture changed (a create, rd_update_texture) */
static void texDirtyAll(RdTexRec *t)
{
    texelsNew(t);
    rd__hold_tex_changed(t, RD_HOLD_TEX_TEXELS); /* the paused scene's hold (rd_hold.h) */
    if (!t->dirty) {
        g_rd.texDirtyCount++;
    }
    t->dirty = 1;
    t->dirtyX0 = t->dirtyY0 = 0;
    t->dirtyX1 = t->w;
    t->dirtyY1 = t->h;
}

/* A texture texAlloc gave and its caller filled goes live, all of it to
 * upload (rd_beside.h; the texture's id) */
static void texLiveNow(void *data)
{
    RdTexRec *t = texAt(*(const uint32_t *)data);
    if (t && t->mine && t->gen == *(const uint32_t *)data >> 16) {
        t->mine = 0;
        texDirtyAll(t);
        __atomic_store_n(&t->live, 1, __ATOMIC_RELEASE);
    }
}

static RdTex texLive(uint32_t id, size_t bytes)
{
    uint32_t *op = rd__beside(texLiveNow, sizeof(id), bytes, true);
    if (op) {
        *op = id;
    } else {
        texLiveNow(&id);
    }
    return (RdTex){id};
}

RdTex rd__create_texture_fmt(uint32_t w, uint32_t h, const void *px, uint8_t format, RdTexSrc src,
                             const char *debugName)
{
    if (!g_rd.inited || w == 0 || h == 0 || format >= RD_TEXEL_COUNT) {
        return (RdTex){0};
    }
    uint32_t id;
    RdTexRec *t = texAlloc(&id);
    if (!t) {
        return (RdTex){0};
    }
    const size_t bytes = (size_t)w * h * rd__texel_bytes(format);
    t->kind = RD_TEXKIND_IMAGE;
    t->src = (uint8_t)src;
    t->format = format;
    t->w = w;
    t->h = h;
    t->pixels = malloc(bytes);
    if (!t->pixels) {
        t->mine = 0;
        return (RdTex){0};
    }
    if (px) {
        memcpy(t->pixels, px, bytes);
    } else {
        memset(t->pixels, 0, bytes);
    }
    snprintf(t->name, sizeof(t->name), "%s", debugName ? debugName : "texture");
    return texLive(id, bytes);
}

RdTex rd__create_texture_replacement(struct TexpackImage *img, uint32_t uvW, uint32_t uvH,
                                     const char *debugName)
{
    if (!g_rd.inited || !img || !img->blob || img->levels == 0 || img->w == 0 || img->h == 0 ||
        img->fmt >= RD_TEXEL_COUNT || img->fmt == RD_TEXEL_R8) {
        return (RdTex){0};
    }
    TexpackImage *p = malloc(sizeof(*p));
    if (!p) {
        return (RdTex){0};
    }
    uint32_t id;
    RdTexRec *t = texAlloc(&id);
    if (!t) {
        free(p);
        return (RdTex){0};
    }
    *p = *img;
    memset(img, 0, sizeof(*img));
    t->kind = RD_TEXKIND_IMAGE;
    t->src = RD_TEXSRC_RGBA32; /* the pack's alpha is raw GS alpha: no TEXA */
    t->format = p->fmt;
    t->w = p->w;
    t->h = p->h;
    t->replacement = 1;
    t->uvW = uvW;
    t->uvH = uvH;
    t->mipLevels = (uint8_t)p->levels;
    t->pending = p;
    snprintf(t->name, sizeof(t->name), "%s", debugName ? debugName : "replacement");
    return texLive(id, p->bytes);
}

void rd__free_pending(RdTexRec *t)
{
    if (t && t->pending) {
        texpack_free_image(t->pending);
        free(t->pending);
        t->pending = NULL;
    }
}

RdTex rd_create_texture_src(uint32_t w, uint32_t h, const void *rgba8, RdTexSrc src,
                            const char *debugName)
{
    return rd__create_texture_fmt(w, h, rgba8, RD_TEXEL_RGBA8, src, debugName);
}

RdTex rd_create_texture_r8(uint32_t w, uint32_t h, const uint8_t *cov, const char *debugName)
{
    return rd__create_texture_fmt(w, h, cov, RD_TEXEL_R8, RD_TEXSRC_RGBA32, debugName);
}

RdTex rd_create_texture(uint32_t w, uint32_t h, const void *rgba8, RdTexA texaMode,
                        const char *debugName)
{
    RdTex r = rd_create_texture_src(w, h, rgba8, RD_TEXSRC_RGBA32, debugName);
    RdTexRec *t = rd__tex_rec(r.id);
    if (t) {
        t->bakedTexa = (uint8_t)texaMode;
    }
    return r;
}

/* rd_update_texture and rd_update_texture_rect kept (rd_beside.h): the
 * call's words, then its texels, rows tight */
typedef struct TexWrite {
    RdTex tex;
    uint32_t phases, x, y, w, h;
} TexWrite;

static void updateTexture(RdTex tex, const void *rgba8, bool phases);

static void updateLater(void *data)
{
    const TexWrite *k = data;
    if (k->w) {
        rd_update_texture_rect(k->tex, k->x, k->y, k->w, k->h, k + 1);
    } else {
        updateTexture(k->tex, k + 1, k->phases != 0);
    }
}

static void updateTexture(RdTex tex, const void *rgba8, bool phases)
{
    RdTexRec *t = rd__tex_rec(tex.id);
    if (!t || t->kind != RD_TEXKIND_IMAGE || !rgba8 || t->replacement) {
        return;
    }
    if (rd__beside_would()) {
        const size_t size = (size_t)t->w * t->h * rd__texel_bytes(t->format);
        TexWrite *k = rd__beside(updateLater, sizeof(*k) + size, 0, true);
        if (k) {
            k->tex = tex;
            k->phases = phases ? 1 : 0;
            memcpy(k + 1, rgba8, size);
            return;
        }
    }
    rd__texlock_wait();
    t = rd__tex_rec(tex.id); /* as it is after the wait */
    if (!t || t->kind != RD_TEXKIND_IMAGE || !rgba8 || !t->pixels) {
        return; /* a pack replacement has no CPU texels to update */
    }
    const size_t bytes = (size_t)t->w * t->h * rd__texel_bytes(t->format);
    /* an update that changes nothing (a page or CLUT re-expanded to the
     * same texels) is not uploaded again */
    if (memcmp(t->pixels, rgba8, bytes) == 0) {
        return;
    }
    if (phases) {
        rd__tex_phases_note(t); /* before the texels the device holds go */
    }
    memcpy(t->pixels, rgba8, bytes);
    texDirtyAll(t);
    if (phases) {
        rd__tex_need_changed(t); /* it can wait for a draw */
    }
    g_rd.texFullUpdates++;
}

void rd_update_texture(RdTex tex, const void *rgba8)
{
    updateTexture(tex, rgba8, false);
}

void rd__update_texture_phases(RdTex tex, const void *rgba8)
{
    updateTexture(tex, rgba8, true);
}

bool rd__tex_take_pixels(RdTex tex, uint8_t *px)
{
    rd__texlock_wait();
    RdTexRec *t = rd__tex_rec(tex.id);
    if (!t || t->kind != RD_TEXKIND_IMAGE || t->replacement || t->format != RD_TEXEL_RGBA8 || !px) {
        return false;
    }
    free(t->pixels);
    t->pixels = px;
    texDirtyAll(t);
    return true;
}

size_t rd__gs_chain_bytes(uint32_t w, uint32_t h, uint32_t levels)
{
    size_t n = 0;
    for (uint32_t l = 1; l < levels; l++) {
        w = w > 1 ? w / 2 : 1;
        h = h > 1 ? h / 2 : 1;
        n += (size_t)w * h * 4;
    }
    return n;
}

bool g_rdLevelsNoMemory; /* rd_internal.h: a test's */

bool rd__tex_own_levels(const RdTexRec *t)
{
    return t->gsLevels > 1 && t->gsChain &&
           (!t->gsReduced || g_rd.settings.preset == RD_PRESET_ORIGINAL);
}

void rd__tex_set_levels(RdTex tex, const uint8_t *chain, uint32_t levels, bool reduced)
{
    rd__texlock_wait();
    RdTexRec *t = rd__tex_rec(tex.id);
    if (!t || t->kind != RD_TEXKIND_IMAGE || t->replacement || t->format != RD_TEXEL_RGBA8) {
        return;
    }
    if (!chain || levels < 2) {
        if (t->gsLevels > 1 || t->gsChain) {
            const bool shown = rd__tex_own_levels(t);
            free(t->gsChain);
            t->gsChain = NULL;
            /* (rd__tex_zoom_close looks at the two beside a replay that sets them) */
            __atomic_store_n(&t->gsLevels, 0, __ATOMIC_RELAXED);
            __atomic_store_n(&t->gsReduced, 0, __ATOMIC_RELAXED);
            if (shown) {
                texDirtyAll(t);
            }
        }
        return;
    }
    /* never past the full chain of the base */
    uint32_t full = 1;
    for (uint32_t m = t->w > t->h ? t->w : t->h; m > 1; m >>= 1) {
        full++;
    }
    if (levels > full) {
        levels = full;
    }
    const size_t bytes = rd__gs_chain_bytes(t->w, t->h, levels);
    if (t->gsChain && t->gsLevels == levels && t->gsReduced == (reduced ? 1u : 0u) &&
        memcmp(t->gsChain, chain, bytes) == 0) {
        return; /* the same levels again: nothing to upload */
    }
    uint8_t *copy = g_rdLevelsNoMemory ? NULL : malloc(bytes);
    if (!copy) {
        /* no memory: the base alone, never the levels of an earlier picture
           under this one's base */
        rd__tex_set_levels(tex, NULL, 0, false);
        return;
    }
    memcpy(copy, chain, bytes);
    const bool shown = rd__tex_own_levels(t);
    free(t->gsChain);
    t->gsChain = copy;
    __atomic_store_n(&t->gsReduced, reduced ? 1u : 0u, __ATOMIC_RELAXED);
    __atomic_store_n(&t->gsLevels, (uint8_t)levels, __ATOMIC_RELAXED);
    if (shown || rd__tex_own_levels(t)) { /* else no upload of these settings holds them */
        texDirtyAll(t);
    }
}

void rd_update_texture_rect(RdTex tex, uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                            const void *px)
{
    RdTexRec *t = rd__tex_rec(tex.id);
    if (!t || t->kind != RD_TEXKIND_IMAGE || !px || t->replacement || x >= t->w || y >= t->h ||
        !w || !h) {
        return;
    }
    const uint32_t bpp = rd__texel_bytes(t->format);
    const size_t srcPitch = (size_t)w * bpp;
    const uint32_t cw = w < t->w - x ? w : t->w - x, ch = h < t->h - y ? h : t->h - y;
    const size_t rowBytes = (size_t)cw * bpp;
    const uint8_t *src = px;
    if (rd__beside_would()) {
        TexWrite *k = rd__beside(updateLater, sizeof(*k) + rowBytes * ch, 0, true);
        if (k) {
            *k = (TexWrite){tex, 0, x, y, cw, ch};
            for (uint32_t r = 0; r < ch; r++) {
                memcpy((uint8_t *)(k + 1) + r * rowBytes, src + r * srcPitch, rowBytes);
            }
            return;
        }
    }
    rd__texlock_wait();
    t = rd__tex_rec(tex.id);
    if (!t || !t->pixels) {
        return;
    }
    int changed = 0;
    for (uint32_t r = 0; r < ch; r++) {
        uint8_t *dst = t->pixels + ((size_t)(y + r) * t->w + x) * bpp;
        if (memcmp(dst, src + r * srcPitch, rowBytes) != 0) {
            memcpy(dst, src + r * srcPitch, rowBytes);
            changed = 1;
        }
    }
    if (!changed) {
        return; /* nothing changed: nothing to upload */
    }
    g_rd.texRectUpdates++;
    texelsNew(t);
    rd__hold_tex_changed(t, RD_HOLD_TEX_TEXELS);
    y = rd__sheet_dirty_row(t, y, ch); /* a baked page's rim rows where they show */
    if (!t->dirty) {
        g_rd.texDirtyCount++;
        t->dirty = 1;
        t->dirtyX0 = x;
        t->dirtyY0 = y;
        t->dirtyX1 = x + cw;
        t->dirtyY1 = y + ch;
        return;
    }
    t->dirtyX0 = x < t->dirtyX0 ? x : t->dirtyX0;
    t->dirtyY0 = y < t->dirtyY0 ? y : t->dirtyY0;
    t->dirtyX1 = x + cw > t->dirtyX1 ? x + cw : t->dirtyX1;
    t->dirtyY1 = y + ch > t->dirtyY1 ? y + ch : t->dirtyY1;
}

static void destroyLater(void *data)
{
    texDestroy(*(const RdTex *)data);
}

void rd_destroy_texture(RdTex tex)
{
    RdTexRec *t = rd__tex_rec(tex.id);
    if (!t) {
        return;
    }
    RdTex *op = rd__beside(destroyLater, sizeof(tex), 0, true);
    if (op) {
        *op = tex;
        t->gone = 1;
        return;
    }
    texDestroy(tex);
}

/* rd_destroy_texture after its wait; a freed temporary's views, which no
 * closed frame but the one it goes with reads, go through here alone */
static void texDestroy(RdTex tex)
{
    RdTexRec *t = rd__tex_rec(tex.id);
    if (!t) {
        return;
    }
    if (t->kind == RD_TEXKIND_TARGET) {
        RdTargetRec *tr = rd__target_rec(t->target);
        if (tr && t->view < 3 && tr->viewTex[t->view] == tex.id) {
            tr->viewTex[t->view] = 0;
        }
    }
    rd__tex_phases_free(t, rd__retire_texture);
    if (t->rhi.id && g_rd.hasDevice) {
        rd__retire_texture(t->rhi); /* after the render thread's submit that may use it */
    }
    rd__tex_need_gone(t);
    if (t->dirty && g_rd.texDirtyCount) {
        g_rd.texDirtyCount--;
    }
    rd__hold_tex_changed(t, RD_HOLD_TEX_GONE);
    free(t->pixels);
    free(t->gsChain);
    rd__free_pending(t); /* a replacement destroyed before its upload */
    rdtex__late_free(t);
    rd__rec_lock();
    texClear(t);
    rd__rec_unlock();
}

RdTex rd_target_texture(RdTarget target, RdTexView view)
{
    (void)rd__texlock_first();
    RdTargetRec *tr = rd__target_rec(target.id);
    if (!tr || (unsigned)view > RD_VIEW_DEPTH) {
        return (RdTex){0};
    }
    /* a view is made on either thread (a replay's passes ask for views of
     * the same targets), live at once: a record without texels, which no
     * walk of the images looks at */
    rd__rec_lock();
    uint32_t id = tr->viewTex[view];
    if (id == 0 || !rd__tex_rec(id)) {
        id = texTake();
        RdTexRec *t = texAt(id);
        if (t) {
            t->kind = RD_TEXKIND_TARGET;
            t->target = target.id;
            t->view = (uint8_t)view;
            t->src = view == RD_VIEW_RGB24_TA0 ? RD_TEXSRC_RGB24 : RD_TEXSRC_RGBA32;
            t->w = tr->w;
            t->h = tr->h;
            tr->viewTex[view] = id;
            __atomic_store_n(&t->live, 1, __ATOMIC_RELEASE);
        }
    }
    rd__rec_unlock();
    if (id == 0 && rd__game_side() && rd__beside_held()) {
        rd__texlock_wait(); /* the ones freed beside a picture's reads */
        return rd_target_texture(target, view);
    }
    if (id == 0) {
        rd__log("out of texture slots (%d)", RD_MAX_TEXTURES);
    }
    return (RdTex){id};
}

/* ------------------------------------------------------------- lifecycle */

static void initCommon(uint32_t gsW, uint32_t gsH, const RdSettings *settings)
{
    memset(&g_rd, 0, sizeof(g_rd));
    /* a renderer made (rd_init: the start, a Graphics API switch, the
       device made again after a failed switch; rd__init_record_only): the
       occlusion test's verdicts were the renderer's before (rd_occ_pay.h) */
    rd__occ_pay_forget("the renderer was made again");
    g_rd.gsW = gsW ? gsW : 512;
    g_rd.gsH = gsH ? gsH : 512;
    if (settings) {
        g_rd.settings = *settings;
        rd__layout_size_take();
    }
    sceneScaleEnv(&g_rd.settings); /* ICO_RD_SCENE_SCALE (a release candidate's switch) */
    g_rd.textures = calloc(RD_MAX_TEXTURES, sizeof(RdTexRec));
    g_rd.meshes = calloc(RD_MESH_SLOTS, sizeof(RdMeshRec));
    g_rd.recIndex = -1;
    g_rd.lastIndex = -1;
    g_rd.texLevelsFilter = -1;
    rd__reset_state_block(&g_rd.persistent);
    rd__vu_init(); /* the per-list VU images */
    g_rd.inited = true;
}

bool rd__init_record_only(uint32_t gsW, uint32_t gsH)
{
    if (g_rd.inited) {
        rd_shutdown();
    }
    initCommon(gsW, gsH, NULL);
    if (!g_rd.textures || !g_rd.meshes) {
        return false;
    }
    rd__apply_display();
    createNamedTargets();
    rdtex__decode_init(0); /* the decode pool's size: off unless asked */
    return true;
}

/* Frame dumps every N replayed frames: ico-pc.ini dump_every= and
 * dump_dir=, handed over by port/platform/host_config.c in the environment
 * (ICO_RD_DUMP_EVERY, ICO_RD_DUMP_DIR), read at rd_init. */
static uint32_t s_dumpEvery;

static char s_dumpDir[512];

/* ICO_RD_DUMP_INTERP=1 (the hand-over of the config key [dev]
 * dump_interp, port/platform/host_config.c) also dumps, next to
 * each frame dump, the frame interpolated half way from the one before
 * (rd-NNNNN-i50.rddump; rd__interp_frame at alpha 0.5, the feedback passes as
 * a first present) */
static int s_dumpInterp;

/* ICO_RD_DUMP_FROM (config key [dev] dump_from): no frame numbered
 * below it is dumped */
static uint32_t s_dumpFrom;

static void readDumpConfig(void)
{
    const char *every = getenv("ICO_RD_DUMP_EVERY");
    const char *dir = getenv("ICO_RD_DUMP_DIR");
    s_dumpEvery = every ? (uint32_t)strtoul(every, NULL, 10) : 0;
    snprintf(s_dumpDir, sizeof(s_dumpDir), "%s", dir ? dir : ".");
    const char *interp = getenv("ICO_RD_DUMP_INTERP");
    s_dumpInterp = interp != NULL && interp[0] != '\0' && interp[0] != '0';
    const char *from = getenv("ICO_RD_DUMP_FROM");
    s_dumpFrom = from ? (uint32_t)strtoul(from, NULL, 10) : 0;
    if (s_dumpEvery) {
        rd__log("dumping every %u frames from frame %u into %s%s", s_dumpEvery, s_dumpFrom,
                s_dumpDir, s_dumpInterp ? ", with the frame interpolated half way" : "");
    }
}

/* the line for Motion blur strength (rd_init below 100 %, a change) */
static void logMotionBlurStrength(const char *when)
{
    const uint32_t pct = rd__blur_strength_pct();
    if (pct >= 100u) {
        rd__log("motion blur: strength 100 %% (the game's own FIX)%s", when);
        return;
    }
    rd__log("motion blur: strength %u %% (the game's FIX scaled by %u / 100 and rounded, in "
            "Original and Smooth alike: FIX 32 drawn as %u, a shorter trail)%s",
            (unsigned)pct, (unsigned)pct, (unsigned)rd__blur_strength_fix(32u, pct), when);
}

/* the line for the motion blur's way (rd_init, a change) */
static void logMotionBlur(const char *when)
{
    rd__log("motion blur: %s (%s)%s", g_rd.settings.motionBlurSmooth ? "smooth" : "original",
            g_rd.settings.motionBlurSmooth
                ? "the trail moved on at every present from an accumulator of the scenes, the "
                  "game's FIX spread over the presents of a tick"
                : "the game's own: the trail moved on once a tick",
            when);
}

/* the line for the glow between ticks' way (rd_init, a change); the
 * environment switch ([dev] glow_redraw) over the row is named in the 10 s
 * line (rd_glow_hold.c) */
static void logGlowBetween(const char *when)
{
    rd__log("glow between ticks: %s%s",
            g_rd.settings.glowSmooth ? "drawn at every present (Glow between frames: Smooth)"
                                     : "held (the tick's first present's)",
            when);
}

bool rd_init(uint32_t gsWidth, uint32_t gsHeight, const RdSettings *settings, void *sdlWindow)
{
    if (g_rd.inited) {
        rd_shutdown();
    }
    rd__checks_init(); /* before the device: its modules counted (rd_start_checks.h) */
    initCommon(gsWidth, gsHeight, settings);
    if (!g_rd.textures || !g_rd.meshes) {
        return false;
    }
    if (sdlWindow) {
        /* the window's start and switch: written out at once (stderr is
         * fully buffered on Windows), so a hang in the driver's start or in
         * a shader compile leaves the step in the log */
        rd__log("starting the device and making its shaders (the backend's lines follow)");
        fflush(stderr);
    }
    const bool gpuUp = rd__gpu_init(sdlWindow);
    rhi_plan_end(); /* its shaders made: the progress screens' set (rd_shader_plan.c) */
    if (!gpuUp) {
        rd__gpu_shutdown();
        free(g_rd.textures);
        free(g_rd.meshes);
        memset(&g_rd, 0, sizeof(g_rd));
        return false;
    }
    g_rd.hasDevice = true;
    /* the display times' join emptied: the new device's present ids start
       at 1 again (vk_glass.c vkr_glass_device_made), so the old run's last
       shown picture would block every pair (rd_glass.h; rd_init runs with
       no replay in flight) */
    rd_glass_reset();
    rd__made_outside_init(); /* the RHI's create hook (named in play once the window says) */
    g_rd.windowed = sdlWindow != NULL; /* the game: the desktop's local reads (rd_profile.c) */
    rd__profile_init();                /* the device profile (rd_profile.c) */
    rd__aura_box_init();               /* the aura's read in two passes (rd_aura_box.c) */
    rd__pass_area_init();              /* the passes' render areas (rd_pass_area.c) */
    rd__pass_cut_init();               /* the passes cut (rd_pass_cut.c) */
    rd__present_scene_init();          /* no owed DISPLAY of another context */
    rd__vis_init();                    /* the scene draws' visibility test (rd_vis.c) */
    rd__shadow_merge_init();           /* the volumes in the scene's pass (rd_shadow_merge.c) */
    rd__sprite_planes_init();          /* issue 161: the planes builds off (rd_screen_planes.c) */
    /* the two-pass blend without dual-source blending (a
     * device without dualSrcBlend; ICO_RD_NO_DUAL=1 forces it for tests) */
    const char *noDual = getenv("ICO_RD_NO_DUAL");
    g_rd.noDual = !rhi_limits()->dualSourceBlend || (noDual && noDual[0] && noDual[0] != '0');
    if (g_rd.noDual) {
        rd__log("blend: two-pass fallback (no dualSrcBlend)");
    }
    /* the menu text's texels baked on the CPU at strip scale 1 (issue 173)
     * and, on the tile-based classes, 2 and 3 (the phone's menus; rd_tex.c
     * rd__sheet_baked, the profile's sheetBake2x, issue 126);
     * ICO_RD_SHEET_SHADER=1 ([dev] sheet_shader) draws them through
     * font_sheet_ps, as scale 4 is drawn (the A/B) */
    {
        const char *sheet = getenv("ICO_RD_SHEET_SHADER");
        g_rd.sheetShader = sheet != NULL && strcmp(sheet, "1") == 0;
        if (g_rd.sheetShader) {
            rd__log("text: menu text through the sheet shader at every scale ([dev] sheet_shader "
                    "= true, ICO_RD_SHEET_SHADER=1)");
        } else {
            rd__log("text: %s (RGBA8 pages, four reads a pixel; the sheet shader %s; [dev] "
                    "sheet_shader = true draws every scale through it)",
                    g_rd.profile.sheetBake2x
                        ? "menu text baked at 1x and 2x, and at 3x where memory allows"
                        : "menu text baked at 1x; 2x through the sheet shader",
                    g_rd.profile.sheetBake2x ? "at 4x" : "at 2x, 3x and 4x");
        }
    }
    /* the VU draws' index values carry nothing but the kick and corner, the
     * triangles' marks are bytes in the stream (shader_consts.h
     * ICO_VU_MARK_*; issue 95) */
    rd__log("VU index values: dense (marks in the stream)");
    /* the pass split (rd_replay_vu.c passSplit), off by default: a fallback
     * for a GPU that faults on a pass of many VU draws (issue 95) */
    {
        const char *split = getenv("ICO_RD_PASS_SPLIT");
        const long n = split ? strtol(split, NULL, 10) : 0;
        g_rd.passSplit = n > 0 && n <= 65536 ? (uint32_t)n : 0u;
        if (g_rd.passSplit) {
            rd__log("pass split: every %u VU draws a render pass ends and begins again",
                    (unsigned)g_rd.passSplit);
        }
    }
    /* the storage pass merge (rd_dst_read.c rd__dst_merge_ok, issue 103),
     * off unless ICO_RD_PASS_MERGE=1 ([dev] storage_pass_merge = true): the
     * A/B on an interlock card and the shot list it needs have not been
     * run with it; it changes only the storage mode's passes */
    {
        const char *merge = getenv("ICO_RD_PASS_MERGE");
        g_rd.passMerge = merge != NULL && strcmp(merge, "1") == 0;
        if (g_rd.passMerge) {
            rd__log("storage pass merge: on (ICO_RD_PASS_MERGE=1)");
        }
    }
    /* the exact GS blend (rd_dst_read.c): the destination read the device
     * has, before the targets are made with its usage */
    rd__dst_init();
    /* the fog's depth path (RdContext.fogPath, depthCopy) */
    rd__fog_path_init();
    /* the render-to-texture blocks' scale (rd__target_scale_of): the
     * scene's, or their GS size under the tests' ICO_RD_WATER_SCALE=0 */
    {
        const char *ws = getenv("ICO_RD_WATER_SCALE");
        g_rd.waterPs2 = ws != NULL && strcmp(ws, "0") == 0;
        rd__log("water reflections: %s",
                g_rd.waterPs2 ? "the blocks at their GS size, the PS2's (ICO_RD_WATER_SCALE=0, "
                                "the tests' switch)"
                              : "the blocks at the scene's scale (at 1x their GS size)");
    }
    rd__shadow_fine_log(); /* the shadow's levels (rd_shadowres.c) */
    rd__apply_display();   /* the scales the named targets take */
    if (g_rd.settings.motionBlurSmooth) {
        logMotionBlur(""); /* made at its first sprite (rd_blur_smooth.c) */
    }
    if (rd__blur_strength_pct() < 100u) {
        logMotionBlurStrength("");
    }
    if (g_rd.settings.glowSmooth) {
        logGlowBetween("");
    }
    rd__tone_log(NULL, &g_rd.settings); /* the colour adjustment, when on */
    rd__crack_fill_init();              /* its line once SCENE is made */
    createNamedTargets();
    readDumpConfig();
    rdtex__decode_init(g_rd.windowed); /* the texture decode pool (rd_tex_decode.h) */
    rd__thread_local_resume();         /* the tools' render thread, when asked (rd_thread.h) */
    return true;
}

void rd_shutdown(void)
{
    if (!g_rd.inited) {
        return;
    }
    rd__thread_local_pause(); /* the tools' render thread ends first */
    s_heldPicture = NULL;
    s_goComes = false;
    (void)rd_thread_drain(); /* a window's render thread idle, what was kept in place */
    rd__beside_apply();
    /* the decodes in flight into their textures, the pool's threads
       stopped, before the textures go */
    rdtex__decode_shutdown();
    if (g_rd.hasDevice) {
        rhi_wait_idle();
    }
    for (int i = 0; i < RD_FRAME_RING; i++) {
        rd__frame_free(&g_rd.frames[i]);
    }
    rd__loss_keep_shutdown();
    rd__loss_test_reset();  /* the start-up checks' copies (rd_loss_test.h) */
    rd__shape_shutdown();   /* the draw shapes' tallies (rd_shape.h) */
    rd__zc_foot_drop_all(); /* the zero cut's footprint tables and copies (rd_zc_fast.h) */
    rd__interp_shutdown();
    for (int i = 0; i < RD_MAX_TARGETS; i++) {
        if (g_rd.targets[i].live || g_rd.targets[i].parked) {
            rd__target_destroy_gpu(&g_rd.targets[i]);
        }
    }
    for (uint32_t i = 0; i < RD_MAX_TEXTURES; i++) {
        RdTexRec *t = &g_rd.textures[i];
        if (t->gen > s_texGenFloor) {
            s_texGenFloor = t->gen;
        }
        if (t->live) {
            rd__tex_phases_free(t, rhi_destroy_texture);
            if (t->rhi.id && g_rd.hasDevice) {
                rhi_destroy_texture(t->rhi);
            }
            free(t->pixels);
            free(t->gsChain);
            rd__free_pending(t);
            rdtex__late_free(t);
        }
    }
    rd__wait_stage_start();      /* another start's checks and screens (rd_present_parts.h) */
    rd__made_outside_shutdown(); /* the run's line of what play made outside the key cache */
    if (g_rd.hasDevice) {
        rd_video_shutdown(); /* the FMV path's objects (rd_video.c), before the device */
        rd__present_shutdown();
        rd__crack_fill_shutdown();  /* the crack filler's count target and buffer */
        rd__aura_box_shutdown();    /* the aura's ROWBOX (rd_aura_box.c) */
        rd__lamps_shutdown();       /* LOWRES's copy of SCENE's depth (rd_lamps.c) */
        rd__hold_shutdown();        /* the paused scene's copy and readbacks (rd_hold.c) */
        rd__shadow_tile_shutdown(); /* the shadow tiles' masks (rd_shadow_tile.c) */
        rd__vu_skin_shutdown();     /* the skin check's probes (rd_vu_skin_check.c) */
        rd__gpu_shutdown();
    }
    rd__pipeline_cache_clear();
    rd__mesh_shutdown();
    rd__vu_shutdown();
    rd__tex_need_reset();
    free(g_rd.textures);
    free(g_rd.meshes);
    memset(&g_rd, 0, sizeof(g_rd));
}

/* What the game set up on the renderer and does not set again, kept across
 * rd_suspend and rd_resume: the scene size (rd_reset_scene, GsBase.c sets it
 * only when it changes), the GS state the next frame starts from, the frame
 * numbers (the window's pacing counts them), the mirror mode (set on a
 * change of the option) and the VU lists (their resident programs).  What
 * the game makes again on demand is not: the textures (the cache misses and
 * decodes them again from the game's memory, rdtex_reset), the meshes (a
 * kept id names none, rd_vu_mesh_valid), the targets' pictures (the blur
 * trail and glow start again, as after a resume) and the pipelines. */
static struct {
    bool held;
    uint32_t gsW, gsH, frameCounter;
    RdStateBlock persistent;
    bool mirror;
    void *vu;
} s_carry;

/* a frame was open at rd_suspend (rd_resume_frame) */
static bool s_resumeOpen;

void rd_suspend(void)
{
    if (!g_rd.inited) {
        return;
    }
    s_carry.held = true;
    s_carry.gsW = g_rd.gsW;
    s_carry.gsH = g_rd.gsH;
    s_carry.frameCounter = g_rd.frameCounter;
    s_carry.persistent = g_rd.persistent;
    s_carry.mirror = g_rd.mirrorRun;
    s_carry.vu = rd__vu_take();
    s_resumeOpen = rd_frame_open();
    rd_shutdown(); /* the open frame, if any, is dropped with the rest */
    rdtex_reset(); /* the entries name textures rd_shutdown destroyed */
}

bool rd_resume(const RdSettings *settings, void *sdlWindow)
{
    if (!rd_init(s_carry.held ? s_carry.gsW : 512, s_carry.held ? s_carry.gsH : 512, settings,
                 sdlWindow)) {
        return false; /* the carry stays for the next try */
    }
    if (s_carry.held) {
        RdStateBlock st = s_carry.persistent;
        st.tex = 0; /* a texture of the renderer before */
        if (st.color > RD_TARGET_COUNT) {
            st.color = RD_TARGET_SCENE + 1; /* a temporary target, gone */
        }
        if (st.depth > RD_TARGET_COUNT) {
            st.depth = RD_TARGET_SCENE + 1;
        }
        g_rd.persistent = st;
        g_rd.frameCounter = s_carry.frameCounter;
        g_rd.interpFloor = s_carry.frameCounter + 1; /* nothing to blend from */
        g_rd.mirrorRun = s_carry.mirror;
        rd__vu_give(s_carry.vu);
        memset(&s_carry, 0, sizeof(s_carry));
    }
    return true;
}

void rd_resume_frame(void)
{
    if (!s_resumeOpen || !g_rd.inited || rd_frame_open()) {
        return;
    }
    s_resumeOpen = false;
    rd_begin_frame();
    g_rd.discardOpen = true;
}

/* A display change's work before a replay draws at the new state, on the
 * game thread's host stack as the driver's compiles need (onGameHost: the
 * progress screen pumps the window's events), behind one progress screen:
 * the pipelines it reaches (rd__display_pipelines), then every check that is
 * due (rd__checks_display_run: the ones a start at 1x left, the ones a new
 * SCENE size or sample count asks for again), then the pipelines their
 * verdicts reach.  arg non-NULL: the targets were made again (the
 * pipelines' line even when nothing was missing) */
static void displayPipelines(void *arg)
{
    RdDisplayChecks ck;
    const uint32_t had = rd__pipeline_count();
    const double t0 = rd__now_ms();
    const uint32_t due = rd__checks_display_due();
    rd__plan_begin(); /* long or quick, for the progress screen's first call */
    const uint32_t at = rd__display_pipelines(arg != NULL, due);
    const double pipeMs = rd__now_ms() - t0;
    rd__plan_made(rd__pipeline_count() - had, pipeMs);
    rd__checks_display_run(at, rd__pipeline_count() - had, pipeMs, &ck);
    if (due > 0u) {
        const double t1 = rd__now_ms();
        const uint32_t more = rd__display_pipelines_more(at + due - 1u);
        rd__change_pipelines(0u, rd__now_ms() - t1);
        (void)rd__display_progress(at + due + more, at + due + more); /* the screen closes */
    }
    rd__pipelines_background_again(); /* a background set's list, the verdicts in */
    rd__change_pipelines(rd__pipeline_count() - had, pipeMs);
    rd__change_checks(&ck);
    rd__plan_known();
}

/* A new SCENE size: the fog's probe, the checks due.
 * Kept as a function of this name, out of line: v0.12.7 passed its address to
 * rd__on_host, so a save state can hold it, and the load finds a function by
 * its name (port/state_legacy/README.md, "Before a merge"). */
__attribute__((noinline)) static void fogSceneRemade(void *arg)
{
    (void)arg;
    rd__scene_checks_note();
}

void rd_set_settings(const RdSettings *settings)
{
    rd__texlock_wait();
    if (settings) {
        g_rd.pendingSettings = *settings;
        g_rd.settingsPending = true;
    }
}

const RdSettings *rd_get_settings(void)
{
    return &g_rd.settings;
}

void rd_get_scene_scale(float *sx, float *sy)
{
    if (sx) {
        *sx = g_rd.sceneSx > 0.0f ? g_rd.sceneSx : 1.0f;
    }
    if (sy) {
        *sy = g_rd.sceneSy > 0.0f ? g_rd.sceneSy : 1.0f;
    }
}

uint32_t rd_aa_samples(int antiAlias)
{
    switch (antiAlias) {
    case RD_AA_MSAA2:
        return 2u;
    case RD_AA_MSAA4:
        return 4u;
    case RD_AA_MSAA8:
        return 8u;
    default:
        return 1u;
    }
}

uint32_t rd_aa_supported_mask(void)
{
    uint32_t mask = (1u << RD_AA_OFF) | (1u << RD_AA_SSAA2) | (1u << RD_AA_SSAA4);

    if (!g_rd.hasDevice) {
        return mask;
    }
    {
        const RhiLimits *l = rhi_limits();

        /* the fog reads the multisampled depth (per sample) or its shader
           resolve: both sample the depth.  The device's capability only: a
           fog path that cannot is found by the self-test on the MSAA scene
           (rd__scene_aa_note), never read from here */
        if (!l->depthSampled) {
            return mask;
        }
        /* the epoch's resolves (msaa_resolve_ps, depth_resolve_ps) not
           made: the backend cannot read a multisampled texture in a shader
           (rd__gpu_init's line) */
        if (!g_rd.fs[RD_FS_MSAA_RESOLVE].id || !g_rd.fs[RD_FS_DEPTH_RESOLVE].id) {
            return mask;
        }
        const bool max4 = rd__device_value(RHI_DC_MSAA_MAX4) != 0;
        for (int aa = RD_AA_MSAA2; aa <= RD_AA_MSAA8; aa++) {
            const uint32_t n = rd_aa_samples(aa);

            /* a tile-based GPU: 4 samples at most (memory; the device
               table's MSAA_MAX4, the row tiler) */
            if ((l->msaaCounts & n) != 0u && !(max4 && n > 4u)) {
                mask |= 1u << aa;
            }
        }
    }
    return mask;
}

int rd__aa_requested(void)
{
    const int aa = g_rd.settings.antiAlias;

    if (aa <= RD_AA_OFF || aa >= RD_AA_COUNT || g_rd.settings.preset == RD_PRESET_ORIGINAL ||
        rd_aa_off_for_temporal()) {
        return RD_AA_OFF;
    }
    return (rd_aa_supported_mask() & (1u << aa)) != 0u ? aa : RD_AA_OFF;
}

int rd__aa_mode(void)
{
    const int aa = rd__aa_requested();

    if (rd__upscale_wanted()) {
        return RD_AA_OFF; /* the temporal upscaler is the anti-aliasing (rd_upscale.h) */
    }
    return g_rd.msaaBlocked && rd_aa_samples(aa) > 1u ? RD_AA_OFF : aa;
}

bool rd_aa_off_for_temporal(void)
{
    return rd__upscale_temporal_on(&g_rd.settings, rd__crt_on());
}

bool rd_aa_msaa_blocked(void)
{
    return g_rd.msaaBlocked && rd_aa_samples(rd__aa_requested()) > 1u;
}

uint32_t rd__aa_ssaa_factor(int mode)
{
    return mode == RD_AA_SSAA2 ? 2u : (mode == RD_AA_SSAA4 ? 4u : 1u);
}

const char *rd__aa_label(int mode)
{
    static const char *const names[RD_AA_COUNT] = {
        "",
        ", anti-aliasing 2x supersampling",
        ", anti-aliasing 4x supersampling",
        ", anti-aliasing MSAA 2x",
        ", anti-aliasing MSAA 4x",
        ", anti-aliasing MSAA 8x",
    };
    return mode > RD_AA_OFF && mode < RD_AA_COUNT ? names[mode] : "";
}

int rd_scene_scale_lowered(void)
{
    /* below what was asked, whether the GPU's size limit or the allocation
       fallback brought it down; in the Resolution row's terms (the
       supersampling factor divided out) */
    const float m = g_rd.ssaa > 1.0f ? g_rd.ssaa : 1.0f;
    if (rd__upscale_point_on()) {
        /* a temporal upscaler draws the scene below the row's scale by
         * design (rd_upscale.h): lowered only by the allocation fallback */
        return !g_rd.sceneFellBack ? 0 : (g_rd.sceneSy < 1.0f ? 1 : (int)g_rd.sceneSy);
    }
    if (g_rd.settings.sceneScale <= 0.0f || g_rd.sceneSy + 0.5f >= g_rd.settings.sceneScale * m) {
        return 0;
    }
    return g_rd.sceneSy / m < 1.0f ? 1 : (int)(g_rd.sceneSy / m);
}

void rd_set_mirror(int on)
{
    rd__texlock_wait();
    if (g_rd.mirrorRun != (on != 0)) {
        rd__log("mirror mode %s (frame %u)", on ? "on" : "off", g_rd.frameCounter);
    }
    g_rd.mirrorRun = on != 0;
}

bool rd_mirror_active(void)
{
    return rd__mirror_on();
}

bool rd_set_no_dual(bool on)
{
    if (!on && g_rd.hasDevice && !rhi_limits()->dualSourceBlend) {
        return false; /* the device has no dual-source blending: the fallback stays */
    }
    if (g_rd.noDual != on) {
        rd__log("blend: two-pass fallback %s", on ? "on" : "off");
    }
    g_rd.noDual = on;
    return true;
}

bool rd_no_dual(void)
{
    return g_rd.noDual;
}

/* The per-list defaults of gsb_SetGsDefault (GsBase.c:638-688, rd.h). */
typedef struct RdListDefault {
    uint64_t test;
    int zwrite;
    RdTexA texa;
} RdListDefault;

static void recordDefaults(void)
{
    static const RdListDefault kNormal = {RD_TEST_Z_GEQUAL, 1, RD_TEXA_80_80};
    static const RdListDefault kSemi = {RD_TEST_AT_GT64_FBONLY, 1, RD_TEXA_7F_81_AEM};
    static const RdListDefault kSpec = {RD_TEST_DATE1_Z_GEQUAL, 0, RD_TEXA_80_80};
    static const RdListDefault kPart = {RD_TEST_Z_GEQUAL, 0, RD_TEXA_80_80};
    for (int l = 0; l < RD_LIST_COUNT; l++) {
        const RdListDefault *d = NULL;
        if (l == 0 || l >= 7) {
            d = &kNormal;
        } else if (l == 1 || l == 2) {
            d = &kSemi;
        } else if (l == 4) {
            d = &kSpec;
        } else if (l == 6) {
            d = &kPart;
        }
        if (!d) {
            continue; /* lists 3 and 5 inherit */
        }
        rd_select_list(l);
        rd_test_gs(d->test);
        rd_z_write(d->zwrite);
        rd_fba(0);
        rd_tex_a(d->texa);
    }
    rd_select_list(0);
}

/* the views' records at their targets' sizes (rd_target_view) */
static void viewsFollow(void)
{
    for (int v = 0; v < 3; v++) {
        for (int i = 0; i < RD_TARGET_COUNT; i++) {
            RdTexRec *t = rd__tex_rec(g_rd.targets[i].viewTex[v]);
            if (t) {
                t->w = g_rd.targets[i].w;
                t->h = g_rd.targets[i].h;
            }
        }
    }
}

static void recreateTargets(void *arg)
{
    (void)arg;
    rhi_wait_idle();
    createNamedTargets();
    viewsFollow();
    rd__temp_target_pool_clear(); /* the parked textures have the old scale */
    rd__scene_checks_note();      /* a new SCENE size: the fog's probe, the checks due */
    rd__change_targets();
}

/* the rc bench's experiment rows (rd_try_rows.c), on the bench's thread
 * while the render thread idles: one named target made again at the scale
 * in force (every named target so: rd__targets_remake) */
void rd__target_remake_one(int named);

void rd__target_remake_one(int named)
{
    if (named < 0 || named >= RD_TARGET_COUNT) {
        return;
    }
    rhi_wait_idle();
    RdTargetRec *t = &g_rd.targets[named];
    if (t->live) {
        rd__target_destroy_gpu(t);
    }
    uint32_t keepViews[3];
    memcpy(keepViews, t->viewTex, sizeof(keepViews));
    memset(t, 0, sizeof(*t));
    memcpy(t->viewTex, keepViews, sizeof(keepViews));
    t->live = 1;
    t->named = 1;
    namedTargetDesc(named, g_rd.gsW, g_rd.gsH, &t->w, &t->h, &t->format, &t->withDepth);
    rd__target_scale_of(t, named);
    if (!rd__target_create_gpu(t, s_targetNames[named])) {
        rd__log("could not create target %s", s_targetNames[named]);
    }
    t->clearPending = 1;
    rd__temp_target_pool_clear();
}

/* The sample count may have changed: the fog's self-test due, or the block
 * lifted.
 * Kept as a function of this name, out of line: v0.12.7 passed its address to
 * rd__on_host, so a save state can hold it, and the load finds a function by
 * its name (port/state_legacy/README.md, "Before a merge"). */
__attribute__((noinline)) static void fogAaReconcile(void *arg)
{
    (void)arg;
    rd__scene_aa_note();
}

static void fogProbeFinish(void *arg)
{
    (void)arg;
    rd__fog_probe_finish();
}

/* Motion blur: Smooth turned off (or on again): its accumulator goes, the
 * next Smooth sprite starts a trail of its own */
static void blurSmoothChanged(void *arg)
{
    (void)arg;
    rd__blur_smooth_free(g_rd.settings.motionBlurSmooth ? "Motion blur: Smooth chosen"
                                                        : "Motion blur: Original chosen");
}

/* What a display change derived, in one line (a PowerVR phone that switched
 * 2x -> Original drew slower than a fresh start at Original; the log could
 * not say which decisions were the start's): the state the reachable set and
 * the draws read, then the device profile's words as in force */
static void logDerived(void)
{
    const float sx = g_rd.sceneSx, sy = g_rd.sceneSy;
    const bool whole = sx == (float)(int)sx && sy == (float)(int)sy;
    const bool enhanced = g_rd.settings.preset == RD_PRESET_ENHANCED;
    const bool dropped = g_rd.profile.vuPlanesFrac && enhanced && !whole &&
                         (g_rd.dstMode == RD_BLEND_EXACT_OFF || rd__uber_np());
    rd__log("display change: derived: preset %s, frame %u GS wide, scene %gx%g (%s), VU planes "
            "%s, VU region rule %s, texture filter %u, VU pre-pass %s, fog path %u (the crack "
            "fill's own line says its state); profile %s",
            enhanced ? "Enhanced" : "Original", g_rd.gsW, (double)sx, (double)sy,
            whole ? "whole" : "fractional",
            dropped                     ? "dropped (vu_np_ps)"
            : g_rd.profile.vuPlanesFrac ? "kept"
                                        : "kept (every scale)",
            rd__region_camera() ? (rd__vu_extended() ? "the camera's (extended)" : "the camera's")
            : rd__vu_extended() ? "extended"
                                : "the PS2's",
            (unsigned)g_rd.filterUpgrade,
            !g_rd.vuPrepass            ? "off"
            : rd__vu_record_compute()  ? "on (record compute)"
            : rd__vu_record_buffered() ? "on (record stores)"
                                       : "on (record targets)",
            (unsigned)g_rd.fogPath, rd__profile_text());
}

typedef struct ReplayCall {
    const RdFrame *f;
    int keep;
} ReplayCall;

/* Frame rate Original's picture replayed and presented inside the game's
 * step, the game thread waiting (rd_end_frame: no render thread, parked,
 * sync, a picture that waits, the escape, no gate) */
static void replayOnHost(void *arg)
{
    const ReplayCall *c = (const ReplayCall *)arg;
    rd__thread_in_step(true);            /* its record's present: "inside the game step" */
    rd__blur_smooth_arm(1, 1, 0.0, 0.0); /* Motion blur: Smooth at one present a tick */
    rd__replay_frame(c->f, c->keep, true);
    rd__thread_in_step(false);
}

/* the hand-over on the host's stack (the overlay's layers are collected in
 * it: the UI's callbacks, not on the game's fiber stack) */
typedef struct PostCall {
    const RdFrame *f;
    int keep;
    bool ok;
    double waitMs;
} PostCall;

static void postOnHost(void *arg)
{
    PostCall *c = (PostCall *)arg;
    c->ok = rd__replay_frame_post(c->f, c->keep, &c->waitMs);
}

/* a scene size remade by rd_reset_scene with new settings in it: the next
 * rd_begin_frame gives those targets their first try (scenePressure) */
static bool s_resetMade;

/* The settings waiting in g_rd.pendingSettings, into force between two
 * frames: the targets made again where their scale changed (or resized: the
 * frame's own size did, rd_reset_scene), then the pipelines and the checks
 * of the new state, once.  True when the targets were made again. */
static bool applySettings(bool resized)
{
    bool recreated = false;
    /* the render thread idle: its present's end reads the settings too */
    (void)rd_thread_drain();
    rd__change_begin();
    /* the texture pack switched off: the originals back (once
     * per edge; rd_tex.h rdtex_revert_replacements) */
    const bool packOff = g_rd.settings.texturePack && !g_rd.pendingSettings.texturePack;
    /* the model pack's switch and its dump, on a change */
    const bool modelsChanged = g_rd.settings.modelPack != g_rd.pendingSettings.modelPack;
    const bool dumpChanged = g_rd.settings.dumpModels != g_rd.pendingSettings.dumpModels;
    const bool blurChanged =
        g_rd.settings.motionBlurSmooth != g_rd.pendingSettings.motionBlurSmooth;
    const bool glowChanged = g_rd.settings.glowSmooth != g_rd.pendingSettings.glowSmooth;
    const uint32_t strengthWas = rd__blur_strength_pct();
    const bool presetChanged = g_rd.settings.preset != g_rd.pendingSettings.preset;
    const bool aaChanged = g_rd.settings.antiAlias != g_rd.pendingSettings.antiAlias;
    rd__tone_log(&g_rd.settings, &g_rd.pendingSettings); /* from the next present */
    g_rd.settings = g_rd.pendingSettings;
    rd__layout_size_take();
    sceneScaleEnv(&g_rd.settings);
    g_rd.settingsPending = false;
    if (rd__layout_note()) { /* a frame recorded before this is not shown after it */
        g_rd.interpFloor = g_rd.frameCounter + 1;
    }
    if (packOff) {
        rdtex_revert_replacements();
    }
    if (modelsChanged) {
        modelpack_set_enabled(g_rd.settings.modelPack != 0);
    }
    if (dumpChanged) {
        modelpack_set_dump_enabled(g_rd.settings.dumpModels != 0);
    }
    if (glowChanged) {
        logGlowBetween(", from the next present");
    }
    if (rd__blur_strength_pct() != strengthWas) {
        logMotionBlurStrength(", from the next present");
    }
    if (blurChanged) {
        logMotionBlur(", from the next present");
        if (g_rd.hasDevice) {
            rd__on_host(blurSmoothChanged, NULL);
        }
    }
    /* the Settings menu applies here; a change of the
     * targets' scales recreates them (their content is lost: the next
     * frame redraws SCENE; DISPLAY's motion-blur history restarts) */
    const bool rescaled = rd__apply_display();
    if ((rescaled || resized) && g_rd.hasDevice) {
        rd__log("display: targets recreated at scene %gx%g", (double)g_rd.sceneSx,
                (double)g_rd.sceneSy);
        rd__on_host(recreateTargets, NULL);
        /* the retained frames' history is dropped: the frame opened
         * now and the next are the first pair interpolated */
        g_rd.interpFloor = g_rd.frameCounter + 1;
        recreated = true;
    }
    /* the sample count may have changed without a new scene size: the
     * fog's self-test on the MSAA scene due, or the block lifted */
    if (g_rd.hasDevice) {
        fogAaReconcile(NULL);
    }
    /* the occlusion test's verdicts were measured at the old scene
       resolution, preset or sample count (rd_occ_pay.h) */
    if (rescaled || presetChanged || aaChanged) {
        rd__occ_pay_forget(rescaled        ? "the scene's resolution changed"
                           : presetChanged ? "the preset changed"
                                           : "the anti-aliasing changed");
    }
    if (g_rd.hasDevice) {
        static char recreatedMark;
        /* the pipelines the new state's draws reach and the checks it
         * asks for, before this frame replays (on a settings change,
         * never per frame) */
        onGameHost(displayPipelines, recreated ? (void *)&recreatedMark : NULL);
    }
    /* a new scale or preset: what it derived, the checks' choices in */
    if (recreated || presetChanged) {
        logDerived();
    }
    rd__change_end();
    return recreated;
}

void rd_reset_scene(uint32_t gsWidth, uint32_t gsHeight)
{
    /* a picture kept back (Frame rate Original) goes first: it is walked at the
       size it was recorded for, before a target is made again or a check runs */
    rd__texlock_wait();
    (void)rd_thread_drain(); /* the render thread idle while the scene's size changes */
    if (!g_rd.inited) {
        return;
    }
    if (gsWidth != g_rd.gsW || gsHeight != g_rd.gsH) {
        rd__occ_pay_forget("the scene's size changed"); /* the verdicts' basis (rd_occ_pay.h) */
    }
    g_rd.gsW = gsWidth;
    g_rd.gsH = gsHeight;
    if (g_rd.settingsPending && g_rd.hasDevice) {
        /* a preset or an aspect changes the frame's size and the settings in
           one step: both here, so the targets, the pipelines and the checks
           are made once, at the size that will be drawn.  With the settings
           left to rd_begin_frame the checks ran twice, the first time at a
           size no picture has; and leaving the checks to it instead would
           replay the closing frame (rd_end_frame, Frame rate Original)
           through units not checked at its size.  The frame closing now was
           recorded for the state before: where the layout changed it is not
           shown (rd_layout_epoch.h). */
        s_resetMade = applySettings(true);
        return;
    }
    if (rd__layout_note()) {
        g_rd.interpFloor = g_rd.frameCounter + 1; /* nor blended with the first one after */
    }
    rd__change_begin();
    if (g_rd.hasDevice) {
        rhi_wait_idle();
    }
    rd__apply_display();
    createNamedTargets();
    rd__temp_target_pool_clear(); /* the parked ones have the old scene size */
    viewsFollow();
    if (g_rd.hasDevice) {
        fogSceneRemade(NULL);
        /* the scale the new width gives (aspect auto at the window's
           resolution): the pipelines it reaches and the checks, before a
           replay draws at it (a line only when it made some) */
        onGameHost(displayPipelines, NULL);
        rd__change_end();
    }
}

/* The frames neither closed last, nor the one before, nor read by a picture
 * handed over give up their slots, and the first free slot is the next
 * frame's: with the pictures keeping up, the three first by turns */
static int frameSlot(void)
{
    const RdFrame *last = rd__last_frame(), *prev = rd__prev_frame();
    bool looked = false;
    for (int pass = 0; pass < 2; pass++) {
        int idx = -1;
        for (int i = 0; i < RD_FRAME_RING; i++) {
            RdFrame *f = &g_rd.frames[i];
            if (f == last || f == prev || rd__frame_pinned(f)) {
                continue;
            }
            if (f->closed) {
                rd__loss_keep_recycle(
                    f); /* one the GPU may not have finished, copied (rd_dump.c) */
                looked = true;
                rd__frame_reset(f);
            }
            idx = idx < 0 ? i : idx;
        }
        if (idx >= 0) {
            static int s_most = 3;
            if (!looked) {
                rd__loss_keep_recycle(NULL); /* its copies' own upkeep, once a frame */
            }
            rd__frame_reset(&g_rd.frames[idx]);
            if (idx >= s_most) {
                s_most = idx + 1;
                rd__log("frames: %d kept at once (the one recorded, the two closed last and the "
                        "ones a picture still reads; %d at most)",
                        s_most, RD_FRAME_RING);
            }
            return idx;
        }
        rd__texlock_own(); /* every slot read: a picture of an older frame (a tool's) */
    }
    return 0;
}

void rd_begin_frame(void)
{
    if (!rd__beside_on()) {
        rd__texlock_own();
    }
    if (rd__fog_probe_pending() || g_rd.settingsPending ||
        __atomic_load_n(&g_rd.scenePressure, __ATOMIC_RELAXED) || g_rd.recIndex >= 0) {
        rd__texlock_wait(); /* what changes below is read by a picture kept back */
    } /* else a slot and temporaries no closed frame uses */
    if (!g_rd.inited) {
        return;
    }
    if (g_rd.recIndex >= 0) {
        rd__log("rd_begin_frame without rd_end_frame: the open frame is discarded");
    }
    g_rd.discardOpen = false;
    /* the fog probe a replay recorded since the last frame: read back and
     * logged (once per start and new scene size) */
    if (rd__fog_probe_pending()) {
        rd__on_host(fogProbeFinish, NULL);
    }
    /* a flip that already took them (rd_reset_scene) made the targets too */
    const bool recreated = g_rd.settingsPending ? applySettings(false) : s_resetMade;
    s_resetMade = false;
    /* A scene-sized texture made since the last frame did not fit
     * (rd__note_scene_pressure): the scale comes down by half here, between
     * frames, and the targets are made again at it.  Targets just made at a
     * new request get their own try first. */
    if (__atomic_load_n(&g_rd.scenePressure, __ATOMIC_RELAXED)) {
        /* noted since the look above: at the next frame, after its wait */
        const bool now = !rd__reads_open();
        __atomic_store_n(&g_rd.scenePressure, !now, __ATOMIC_RELAXED);
        if (now && !recreated && g_rd.hasDevice && (g_rd.sceneSx > 1.0f || g_rd.sceneSy > 1.0f)) {
            (void)rd_thread_drain(); /* a present's end reads the scale too (applySettings) */
            const float nx = g_rd.sceneSx * 0.5f < 1.0f ? 1.0f : g_rd.sceneSx * 0.5f;
            const float ny = g_rd.sceneSy * 0.5f < 1.0f ? 1.0f : g_rd.sceneSy * 0.5f;
            rd__log("display: scene %gx%g does not fit this GPU, falling back to %gx%g",
                    (double)g_rd.sceneSx, (double)g_rd.sceneSy, (double)nx, (double)ny);
            g_rd.sceneSx = nx;
            g_rd.sceneSy = ny;
            g_rd.sceneFellBack = true;
            rd__occ_pay_forget("the scene's resolution changed"); /* rd_occ_pay.h */
            rd__change_begin();
            rd__on_host(recreateTargets, NULL);
            onGameHost(displayPipelines, NULL); /* 3x halved is 1.5x: the twins */
            rd__change_end();
            g_rd.interpFloor = g_rd.frameCounter + 1;
        }
    }
    const int idx = frameSlot();
    RdFrame *f = &g_rd.frames[idx];
    f->number = ++g_rd.frameCounter;
    rd__vu_mesh_sweep_stale(); /* retired meshes no kept frame drew */
    f->startState = g_rd.persistent;
    f->gsW = g_rd.gsW;
    f->gsH = g_rd.gsH;
    (void)rd__layout_note(); /* the first frame's: nothing was noted before it */
    f->layout = rd__layout_now();
    f->aspect = 4.0f / 3.0f;
    /* 0 until a frame head gives it (rd_frame.c): the presenter then takes
     * the camera's or the option's aspect (rd__frame_wexact), and a dump
     * writes gsW (rd_dump.c) */
    f->wExact = 0.0f;
    f->cullW = g_rd.gsW;
    g_rd.recIndex = idx;
    g_rd.stats.draws = 0;
    f->cut = g_rd.cutPending; /* rd_camera_cut between frames */
    g_rd.cutPending = 0;
    f->freeCamera = g_rd.freeCameraPending; /* rd_free_camera between frames */
    g_rd.freeCameraPending = 0;
    recordDefaults();
}

/* ICO_RD_DUMP_EVERY's dumps of frame f (rd_end_frame): with the
 * interpolation's half-way frame, built where rd_present builds its own (on
 * the window's render thread, rd__render_call; its state is that thread's) */
static void dumpEvery(void *arg)
{
    const RdFrame *f = arg;
    char path[600];
    snprintf(path, sizeof(path), "%s/rd-%05u.rddump", s_dumpDir, f->number);
    if (rd__dump_frame(f, path)) {
        rd__log("frame %u dumped to %s", f->number, path);
    }
    if (s_dumpInterp) {
        RdInterpStats st;
        /* the previous frame too (rd-NNNNN-prev.rddump), so a
         * half-way dump can be checked against both its ticks */
        const RdFrame *pv = rd__prev_frame();
        snprintf(path, sizeof(path), "%s/rd-%05u-prev.rddump", s_dumpDir, f->number);
        if (pv && pv->closed && pv->number + 1 == f->number) {
            (void)rd__dump_frame(pv, path);
        }
        const RdFrame *i = rd__interp_frame(pv, f, 0.5f, 1, &st);
        snprintf(path, sizeof(path), "%s/rd-%05u-i50.rddump", s_dumpDir, f->number);
        if (i && rd__dump_frame(i, path)) {
            rd__log("frame %u interpolated half way (snap %u, %u keyed draws: %u blended, "
                    "%u unmatched, %u mismatched, %u jumped; %u mesh streams kept or "
                    "blended; %u blended as rotations; %u VU draws through the blended "
                    "camera, %u of them the tick's) dumped to %s",
                    f->number, st.snap, st.keyed, st.lerped, st.missing, st.mismatch, st.jump,
                    st.morph, st.rotated, st.rebased, st.rebasedCur, path);
        }
    }
}

/* rd_frame_close_take's sums (the game thread's) */
static struct {
    unsigned n;
    double sumMs, maxMs;
} s_close;

void rd_frame_close_take(unsigned *closes, double *meanMs, double *maxMs)
{
    *closes = s_close.n;
    *meanMs = s_close.n ? s_close.sumMs / s_close.n : 0.0;
    *maxMs = s_close.maxMs;
    memset(&s_close, 0, sizeof(s_close));
}

static void closeNote(double ms)
{
    s_close.n++;
    s_close.sumMs += ms;
    s_close.maxMs = ms > s_close.maxMs ? ms : s_close.maxMs;
}

/* rd_frame_post_take's sums and rd_frame_post_last_take's record (the game
 * thread's) */
static RdFramePost s_post;
static RdFramePostLast s_postLast;
static bool s_postLastHave;
static double s_askedMs; /* the last close's RD_GATE_WAITs (RdFramePostLast.askedMs) */

void rd_frame_post_take(RdFramePost *out)
{
    *out = s_post;
    memset(&s_post, 0, sizeof(s_post));
}

bool rd_frame_post_last_take(RdFramePostLast *out)
{
    rd__picture_go(); /* a step's end: no picture stays back past it */
    const bool have = s_postLastHave;
    *out = s_postLast;
    s_postLastHave = false;
    return have;
}

void rd_frame_post_text(const RdFramePost *p, char *out, size_t cap)
{
    if (cap == 0) {
        return;
    }
    out[0] = '\0';
    if (p->posts == 0 && p->inlines == 0 && p->busySkips == 0) {
        return;
    }
    snprintf(
        out, cap,
        "; its picture handed over in %.1f ms (longest %.1f ms; %.1f ms after the close; %u "
        "waited for the picture before, %.1f ms in all; %u skipped: render thread busy (%u on the picture before, %u "
        "at its wait for the picture two before's GPU work, %u for the submit thread's "
        "present)); presents waited inside the step: %u (%.1f ms)",
        p->posts ? p->postMs / p->posts : 0.0, p->postMaxMs, p->posts ? p->keptMs / p->posts : 0.0,
        p->postWaits, p->postWaitMs, p->busySkips, p->busyBy[RD_BUSY_RENDER],
        p->busyBy[RD_BUSY_SLOT], p->busyBy[RD_BUSY_SUBMIT], p->inlines, p->inlineMs);
}

void rd_frame_post_last_text(const RdFramePostLast *p, char *out, size_t cap)
{
    if (cap == 0) {
        return;
    }
    out[0] = '\0';
    switch (p->how) {
    case RD_POST_HANDED:
        snprintf(out, cap, ", the picture handed over %.1f ms (%.1f ms waiting for the one before)",
                 p->ms, p->waitMs);
        break;
    case RD_POST_INLINE:
        snprintf(out, cap, ", the picture replayed inside the step %.1f ms", p->ms);
        break;
    case RD_POST_SKIP_BUSY:
        snprintf(out, cap, ", the picture not presented (the render thread busy)");
        break;
    case RD_POST_SKIP_LATE:
        snprintf(out, cap, ", the picture not presented (the step late)");
        break;
    default:
        break;
    }
    if (p->askedMs > 0.0) {
        const size_t n = strlen(out);
        snprintf(out + n, cap - n, "; the close waited %.1f ms for the one before", p->askedMs);
    }
}

/* waited: a picture handed over that found the render thread busy (a keep
 * frame the gate presents: it waited for the picture before, waitMs) */
static void postNote(uint32_t frame, int how, double ms, double waitMs, bool waited, int busyBy)
{
    s_postLast = (RdFramePostLast){frame, how, ms, waitMs, s_askedMs};
    s_postLastHave = true;
    switch (how) {
    case RD_POST_HANDED:
        s_post.posts++;
        s_post.postMs += ms;
        s_post.postMaxMs = ms > s_post.postMaxMs ? ms : s_post.postMaxMs;
        if (waited) {
            s_post.postWaits++;
            s_post.postWaitMs += waitMs;
        }
        break;
    case RD_POST_INLINE:
        s_post.inlines++;
        s_post.inlineMs += ms;
        break;
    case RD_POST_SKIP_BUSY:
        s_post.busySkips++;
        if (busyBy > RD_BUSY_NONE && busyBy < RD_BUSY_REASONS) {
            s_post.busyBy[busyBy]++;
        }
        break;
    default:
        s_post.lateSkips++;
        break;
    }
}

/* Frame rate Original: frame f's one picture, on the game thread
 * (rd_set_replay_gate).  The gate first, with the render thread's busy
 * state (the rule: a frame whose picture would wait for the picture before,
 * its walk or its present, is left out, the last picture staying, unless it
 * is a keep frame); then the hand-over, the step going on at once; where
 * there is none, the replay inside the step as before. */
static void originalShow(const RdFrame *f, int busyBy);

bool rd__picture_held(void)
{
    return s_heldPicture != NULL;
}

void rd__picture_go(void)
{
    const RdFrame *f = s_heldPicture;
    if (f != NULL && !rd_thread_on_render()) {
        s_heldPicture = NULL;
        s_post.keptMs += rd__now_ms() - s_heldAtMs;
        originalShow(f, s_heldBusyBy);
    }
}

void rd_frame_go(void)
{
    s_goComes = true;
    rd__picture_go();
}

static void originalPicture(const RdFrame *f)
{
    const bool goComes = s_goComes;
    s_goComes = false;
    if (rd__layout_stale(f)) {
        rd__velocity_dropped(f); /* its camera cut is the next picture's */
        return;                  /* recorded for the layout before the change at this flip */
    }
    /* what is busy (rd.h RD_BUSY_*): the 10 s line's skips by cause */
    int busyBy, gate;
    bool asked = false;
    const double askedAt = rd__now_ms();
    do {
        busyBy = s_replayGate != NULL ? rd__thread_picture_busy() : RD_BUSY_NONE;
        s_origBusyBy = busyBy; /* the gate reads it (rd_original_busy_by) */
        gate =
            s_replayGate != NULL ? s_replayGate(f->keep, busyBy != RD_BUSY_NONE) : RD_GATE_PRESENT;
        asked = asked || gate == RD_GATE_WAIT;
    } while (gate == RD_GATE_WAIT); /* the picture before has a moment left to end in */
    s_askedMs = asked ? rd__now_ms() - askedAt : 0.0;
    if (gate != RD_GATE_PRESENT) {
        /* the window's skip: the last picture stays; f's camera cut is the
         * next picture's */
        rd__velocity_dropped(f);
        postNote(f->number, gate == RD_GATE_BUSY ? RD_POST_SKIP_BUSY : RD_POST_SKIP_LATE, 0.0, 0.0,
                 false, busyBy);
        return;
    }
    if (goComes && s_replayGate != NULL && s_dumpEvery == 0 && rd__replay_frame_post_ok()) {
        s_heldPicture = f;
        s_heldBusyBy = busyBy;
        s_heldAtMs = rd__now_ms();
        return;
    }
    originalShow(f, busyBy);
}

/* the picture the gate let through: handed over, or replayed here */
static void originalShow(const RdFrame *f, int busyBy)
{
    /* what was changed while f recorded is put in place as its picture is
       handed over (rd_thread.c), or before the replay here (settleKept) */
    const double t0 = rd__now_ms();
    const bool busy = busyBy != RD_BUSY_NONE;
    /* rd_last_present_info, as rd_present notes its own: the hand-over
       notes it after its wait for the picture before (a keep frame told
       busy), so that picture's screenshot check still reads its own frame */
    if (s_replayGate != NULL && rd__replay_frame_post_ok()) {
        PostCall c = {f, f->keep, false, 0.0};
        onHostStack(postOnHost, &c);
        if (c.ok) {
            postNote(f->number, RD_POST_HANDED, rd__now_ms() - t0, c.waitMs, busy, RD_BUSY_NONE);
            return;
        }
    }
    rd__note_frame_present(f); /* again where a refused hand-over noted it: the same words */
    ReplayCall c = {f, f->keep};
    rd__on_host(replayOnHost, &c); /* on the render thread, waited for; or here */
    if (s_replayGate != NULL) {
        postNote(f->number, RD_POST_INLINE, rd__now_ms() - t0, 0.0, false, RD_BUSY_NONE);
    }
}

int rd_original_busy_by(void)
{
    return s_origBusyBy;
}

/* rd_set_paused_source's: the game's pause, read as each frame closes */
static int (*s_pausedFn)(void);
/* rd_set_play_source's: whether the game is in play, read there too */
static int (*s_playFn)(void);

/* RdFrame.serial's source: every close a new one, never reset (g_rd's
 * frame numbers start again after a shutdown) */
static uint32_t s_closeSerial;

void rd_set_paused_source(int (*fn)(void))
{
    s_pausedFn = fn;
}

void rd_set_play_source(int (*fn)(void))
{
    s_playFn = fn;
}

/* The state f ends in, and the texture of each draw marked with its number
 * on the way (rd_tex_need.h), as a replay of it applies them */
static void markTextures(RdFrame *f, RdStateBlock *s)
{
    uint32_t marks = 0, last = 0; /* 0: no texture */
    for (int l = rd__first_list((int)f->keep); l < RD_LIST_COUNT; l++) {
        const RdCmdList *cl = &f->lists[l];
        for (uint32_t i = 0; i < cl->count; i++) {
            const RdCmd *c = &cl->cmds[i];
            rd__apply_state(s, c);
            if (!rd__cmd_is_state(c->type) && c->type != RDC_NOP &&
                (s->ds.texEnabled || c->type == RDC_POST_STUB) && s->tex != last) {
                last = s->tex; /* marked already: draws in a row mostly share it */
                rd__tex_need_mark(last, f->number);
                marks++;
            }
        }
    }
    rd__tex_need_marked(marks);
    f->texMark = f->keep ? 0u : f->number;
}

/* The temporaries of a frame closed beside a picture's reads: its own
 * replay clears them now (RdTargetRec.ahead) */
static void aheadEnds(void *data)
{
    for (const uint32_t *id = data; *id; id++) {
        RdTargetRec *t = rd__target_rec(*id);
        if (t) {
            t->ahead = 0;
        }
    }
}

bool rd__video_shown(void)
{
    return __atomic_load_n(&g_rd.videoShown, __ATOMIC_RELAXED) != 0;
}

void rd__video_shown_set(bool on)
{
    if (rd__video_shown() != on) {
        __atomic_store_n(&g_rd.videoShown, on ? 1 : 0, __ATOMIC_RELAXED);
    }
}

void rd_end_frame(int keep)
{
    if (rd__beside_on()) {
        rd__picture_go();
    } else {
        rd__texlock_wait();
    }
    RdFrame *f = rd__rec_frame();
    if (!f) {
        return;
    }
    const double closeAt = rd__now_ms(); /* after the wait for a picture's reads */
    if (g_rd.discardOpen) {
        rd_discard_frame(); /* rd_resume_frame's: no picture */
        return;
    }
    f->keep = keep ? 1 : 0;
    f->paused = s_pausedFn && s_pausedFn() ? 1u : 0u; /* the paused scene's hold (rd_hold.h) */
    f->filtered = rd__draw_filter_on() ? 1u : 0u;     /* no room in it (rd_crack_nofog.c) */
    /* before its present, which at Frame rate Original is made from here */
    f->waitStage = s_playFn && s_playFn() ? RD_WAIT_PLAY : RD_WAIT_SHOWN;
    if (f->cut) {
        /* a plain cut, the camera's or the frame's, wins over a wall's */
        f->camera.cut = f->cut == RD_CAMERA_CUT_WALL && f->camera.cut != 1 ? RD_CAMERA_CUT_WALL : 1;
    }
    f->camera.freeCamera = f->freeCamera ? 1 : 0;
    rd__frame_head_resolve(f, f->keep); /* the flip's head in the first replayed list */
    rd__tex_zoom_close(f);              /* K under the view's zoom, by each draw's texture */
    {
        uint32_t ids[RD_MAX_TEMP_PER_FRAME + 1] = {0};
        memcpy(ids, f->tempTargets, f->tempCount * sizeof(ids[0]));
        void *op = f->tempCount ? rd__beside(aheadEnds, sizeof(ids), 0, false) : NULL;
        if (op) {
            memcpy(op, ids, sizeof(ids));
        } else {
            aheadEnds(ids);
        }
    }
    f->closed = 1;
    f->serial = ++s_closeSerial ? s_closeSerial : ++s_closeSerial; /* never 0 */
    RdStateBlock s = f->startState;
    markTextures(f, &s);
    f->endState = s;
    g_rd.persistent = s;
    g_rd.lastIndex = g_rd.recIndex;
    g_rd.recIndex = -1;
    g_rd.stats.bytesPayload = f->payloadSize;
    rd__video_shown_set(false);
    closeNote(rd__now_ms() - closeAt);
    /* with interpolation on (either preset) the host presents (rd_present);
     * with it off the frame is replayed and presented once from here */
    if (!rd_interpolation_active()) {
        rd__velocity_attach(f, f->keep); /* VuPrevCB: the tick before's (rd_velocity.h) */
    } else {
        rd__velocity_closed(f); /* its cut, should no present show it */
    }
    if (g_rd.hasDevice && !rd_interpolation_active()) {
        originalPicture(f);
    }
    if (s_dumpEvery && f->number % s_dumpEvery == 0 && f->number >= s_dumpFrom) {
        if (!rd__render_call(dumpEvery, f)) {
            dumpEvery(f);
        }
    }
}

void rd_discard_frame(void)
{
    RdFrame *f = rd__rec_frame();
    if (!f) {
        return;
    }
    /* the state the dropped lists would have left is not applied: nothing
     * of them reached the GS.  Its camera cut is the next frame's (as
     * rd_camera_cut between frames): the camera moved all the same, so the
     * next picture snaps and the temporal upscaler drops its history (a
     * plain cut wins over the wall's) */
    if (f->cut && g_rd.cutPending != 1) {
        g_rd.cutPending = f->cut;
    }
    rd__frame_reset(f);
    g_rd.recIndex = -1;
    g_rd.discardOpen = false;
}

bool rd_frame_open(void)
{
    return rd__rec_frame() != NULL;
}

void rd_set_camera(const RdCamera *cam)
{
    RdFrame *f = rd__rec_frame();
    const float zoom = rd__tex_zoom_camera(cam);
    if (f && cam) {
        f->camera = *cam;
        f->texZoom = zoom;
        f->hasCamera = 1;
    }
}

void rd_camera_cut(void)
{
    RdFrame *f = rd__rec_frame();
    if (f) {
        f->cut = 1;
    } else {
        g_rd.cutPending = 1;
    }
}

void rd_camera_cut_wall(void)
{
    RdFrame *f = rd__rec_frame();
    if (f && f->cut == 0) {
        f->cut = RD_CAMERA_CUT_WALL;
    }
}

void rd_free_camera(void)
{
    RdFrame *f = rd__rec_frame();
    if (f) {
        f->freeCamera = 1;
    } else {
        g_rd.freeCameraPending = 1;
    }
}

void rd_note_cull_drop(const char *model, int part, int rule, int views, int oneWhy)
{
    rd__ledger_box(model, part, rule, views);
    RdFrame *f = rd__rec_frame();
    if (!f) {
        return;
    }
    if (f->cullDropCount < RD_CULL_DROPS_MAX) {
        RdCullDrop *d = &f->cullDrops[f->cullDropCount];
        snprintf(d->model, sizeof(d->model), "%s", model ? model : "?");
        d->part = (int16_t)part;
        d->rule = (uint8_t)rule;
        d->views = (uint8_t)views;
        d->oneWhy = (uint8_t)(views == 1 ? oneWhy : 0);
    }
    f->cullDropCount++;
}

uint32_t rd_frame_number(void)
{
    const RdFrame *f = rd__last_frame();
    return f && f->closed ? f->number : 0;
}

bool rd_last_frame_keep(void)
{
    const RdFrame *f = rd__last_frame();
    return f && f->closed && f->keep;
}

bool rd_last_frame_native(uint32_t *number, float *aspect, uint32_t *gsW)
{
    const RdFrame *f = rd__last_frame();

    if (!f || !f->closed) {
        return false;
    }
    if (number) {
        *number = f->number;
    }
    if (aspect) {
        *aspect = f->aspect > 0.0f ? f->aspect : 4.0f / 3.0f;
    }
    if (gsW) {
        *gsW = f->cullW ? f->cullW : f->gsW;
    }
    return true;
}

const RdFrame *rd__last_frame(void)
{
    const RdFrame *last, *prev;
    if (rd__thread_frames(&last, &prev)) {
        return last; /* a picture handed over: as at its hand-over */
    }
    return g_rd.lastIndex >= 0 ? &g_rd.frames[g_rd.lastIndex] : NULL;
}

const RdFrame *rd__prev_frame(void)
{
    const RdFrame *last, *prev;
    if (rd__thread_frames(&last, &prev)) {
        return prev;
    }
    if (g_rd.lastIndex < 0) {
        return NULL;
    }
    /* the one closed before it */
    last = &g_rd.frames[g_rd.lastIndex];
    prev = NULL;
    for (int i = 0; i < RD_FRAME_RING; i++) {
        const RdFrame *f = &g_rd.frames[i];
        if (f->closed && f->number < last->number && (!prev || f->number > prev->number)) {
            prev = f;
        }
    }
    return prev;
}

/* ------------------------------------------------------------------ lists */

void rd_select_list(int list)
{
    if (list < 0 || list >= RD_LIST_COUNT) {
        rd__log_once(RD_ONCE_LIST_RANGE, "rd_select_list(%d) out of range", list);
        return;
    }
    g_rd.list = list;
}

int rd_current_list(void)
{
    return g_rd.list;
}

/* ----------------------------------------------------------- state deltas */

static void push1(uint8_t type, int v)
{
    RdCmd *c = rd__push(type);
    if (c) {
        c->b[0] = (uint8_t)v;
    }
}

void rd_blend(RdBlend eq, uint8_t fix, int abe)
{
    if ((unsigned)eq >= RD_BLEND_COUNT) {
        rd__log_once(RD_ONCE_BLEND_RANGE, "rd_blend(%d) out of range: blending off", (int)eq);
        eq = RD_BLEND_LERP_AS;
        abe = 0;
    }
    RdCmd *c = rd__push(RDC_BLEND);
    if (c) {
        c->b[0] = (uint8_t)eq;
        c->b[1] = fix;
        c->b[2] = abe ? 1 : 0;
    }
}

void rd_test(const RdTestState *t)
{
    RdCmd *c = rd__push(RDC_TEST);
    if (c && t) {
        c->b[0] = t->ate;
        c->b[1] = t->atst;
        c->b[2] = t->aref;
        c->b[3] = t->afail;
        c->b[4] = t->date;
        c->b[5] = t->zte;
        c->b[6] = t->ztst;
    }
}

void rd_test_gs(uint64_t gsTestWord)
{
    RdTestState t = rd_test_from_gs(gsTestWord);
    rd_test(&t);
}

void rd_z_write(int on)
{
    push1(RDC_ZWRITE, on ? RD_ZWRITE_ON : RD_ZWRITE_OFF);
}

void rd_fba(int on)
{
    push1(RDC_FBA, on ? 1 : 0);
}

void rd_pabe(int on)
{
    push1(RDC_PABE, on ? 1 : 0);
}

void rd_col_clamp(int on)
{
    push1(RDC_COLCLAMP, on ? 1 : 0);
}

void rd_tex_a(RdTexA mode)
{
    push1(RDC_TEXA, (int)mode < RD_TEXA_COUNT ? (int)mode : RD_TEXA_80_80);
}

void rd__rec_filter(RdFilter mag, RdFilter min)
{
    RdCmd *c = rd__push(RDC_FILTER);
    if (c) {
        c->b[0] = (uint8_t)mag;
        c->b[1] = (uint8_t)min;
    }
}

void rd_sampler(RdFilter mag, RdFilter min, RdWrap s, RdWrap t)
{
    rd_sampler_filter(mag, min);
    rd_sampler_wrap(s, t);
}

void rd_texture(RdTex tex, RdTexFn fn, RdTcc tcc)
{
    /* a view of a target rd_alias_target stands in for */
    const RdTexRec *tr = rd__tex_rec(tex.id);
    if (tr != NULL && tr->kind == RD_TEXKIND_TARGET && rd__alias_of(tr->target) != 0) {
        tex = rd_target_texture((RdTarget){rd__alias_of(tr->target)}, (RdTexView)tr->view);
    }
    RdCmd *c = rd__push(RDC_TEXTURE);
    if (c) {
        c->u[0] = tex.id;
        c->b[0] = (uint8_t)fn;
        c->b[1] = (uint8_t)tcc;
    }
}

void rd_texture_off(void)
{
    rd__push(RDC_TEXTURE_OFF);
}

void rd_uv_offset(float u, float v)
{
    RdCmd *c = rd__push(RDC_UVOFFSET);
    if (c) {
        c->f[0] = u;
        c->f[1] = v;
    }
}

void rd_color_mask(uint32_t fbmsk)
{
    RdCmd *c = rd__push(RDC_COLORMASK);
    if (c) {
        c->u[0] = fbmsk;
    }
}

void rd__rec_scissor(int32_t x0, int32_t y0, int32_t x1, int32_t y1)
{
    RdCmd *c = rd__push(RDC_SCISSOR);
    if (c) {
        c->u[0] = (uint32_t)x0;
        c->u[1] = (uint32_t)y0;
        c->u[2] = (uint32_t)x1;
        c->u[3] = (uint32_t)y1;
    }
}

void rd__rec_abe(int abe)
{
    push1(RDC_ABE, abe ? 1 : 0);
}

void rd_abe(int abe)
{
    rd__rec_abe(abe);
}

void rd_blend_func(RdBlend eq, uint8_t fix)
{
    if ((unsigned)eq >= RD_BLEND_COUNT) {
        rd__log_once(RD_ONCE_BLEND_RANGE, "rd_blend_func(%d) out of range: ignored", (int)eq);
        return;
    }
    RdCmd *c = rd__push(RDC_ALPHA);
    if (c) {
        c->b[0] = (uint8_t)eq;
        c->b[1] = fix;
    }
}

void rd_scissor(int32_t x0, int32_t y0, int32_t x1, int32_t y1)
{
    rd__rec_scissor(x0, y0, x1, y1);
}

void rd_sampler_filter(RdFilter mag, RdFilter min)
{
    rd__rec_filter(mag, min);
}

void rd_sampler_tex1(uint64_t tex1)
{
    const uint32_t mmin = (uint32_t)((tex1 >> 6) & 7u);
    RdCmd *c = rd__push(RDC_FILTER);
    if (c) {
        c->b[0] = (uint8_t)((tex1 >> 5) & 1u ? RD_FILTER_LINEAR : RD_FILTER_NEAREST);
        c->b[1] = (uint8_t)(mmin == 1u || mmin == 4u || mmin == 5u ? RD_FILTER_LINEAR
                                                                   : RD_FILTER_NEAREST);
        c->u[0] = rd_tex1_lod(tex1);
        rd__tex_zoom_record(c);
    }
}

void rd_sampler_wrap(RdWrap s, RdWrap t)
{
    RdCmd *c = rd__push(RDC_WRAP);
    if (c) {
        c->b[0] = (uint8_t)s;
        c->b[1] = (uint8_t)t;
    }
}

void rd_gouraud(int iip)
{
    push1(RDC_SHADE, iip ? 1 : 0);
}

void rd_aa1(int aa1)
{
    push1(RDC_AA1, aa1 ? 1 : 0);
}

/* ------------------------------------------------------------------ draws */

/* ------------------------------------------------------- the draw filter
 * rd.h rd_set_draw_filter: a set of object words (RD_KEY's objptr, the key
 * shifted right by 16), searched linearly (a few dozen at most). */
static struct {
    bool on, open;
    uint32_t n;
    uint64_t obj[RD_DRAW_FILTER_MAX];
} s_filter;

static bool filterHas(uint64_t o)
{
    for (uint32_t i = 0; i < s_filter.n; i++) {
        if (s_filter.obj[i] == o) {
            return true;
        }
    }
    return false;
}

static void filterAdd(uint64_t o)
{
    if (!filterHas(o) && s_filter.n < RD_DRAW_FILTER_MAX) {
        s_filter.obj[s_filter.n++] = o;
    }
}

void rd_set_draw_filter(bool on, const void *const *objs, uint32_t n)
{
    memset(&s_filter, 0, sizeof(s_filter));
    s_filter.on = on;
    for (uint32_t i = 0; on && objs && i < n; i++) {
        filterAdd(RD_KEY(objs[i], 0, 0) >> 16);
    }
}

void rd_draw_filter_open(bool open)
{
    s_filter.open = s_filter.on && open;
}

bool rd_draw_filter_keeps(RdKey key)
{
    return !s_filter.on || s_filter.open || (key != 0 && filterHas(key >> 16));
}

bool rd__draw_filter_on(void)
{
    return s_filter.on;
}

bool rd__draw_filter_pass(RdKey key)
{
    if (!s_filter.on) {
        return true;
    }
    if (s_filter.open) {
        if (key != 0) {
            filterAdd(key >> 16);
        }
        return true;
    }
    return key != 0 && filterHas(key >> 16);
}

static RdScreenHideFn s_screenHide; /* rd_set_screen_hide_fn */

void rd_set_screen_hide_fn(RdScreenHideFn fn)
{
    s_screenHide = fn;
}

void rd_screen_prims(RdPrim type, const RdScreenVtx *v, uint32_t count, RdSpace space, int uvFixed,
                     RdKey key)
{
    if (!v || count == 0 || (unsigned)type > RD_PRIM_SPRITES) {
        return;
    }
    if (s_screenHide && key != 0 && (space == RD_SPACE_UI || space == RD_SPACE_FULLFRAME) &&
        rd_current_list() == 11 && s_screenHide((const void *)(uintptr_t)(key >> 16), space)) {
        return;
    }
    if ((g_rd.spaceOverride > 0 ? g_rd.spaceOverride - 1 : (int)space) == RD_SPACE_WORLD
            ? !rd__draw_filter_pass(key)
            : rd_icon_pass_on()) {
        /* a world draw the filter leaves out; UI and full-screen in the icon pass */
        if (rd_icon_pass_on()) {
            rd__icon_pass_drop(RD_ICON_DROP_PRIMS);
        } else {
            rd__ledger_unnamed_out("(screen prims)", RD_LEDGER_FILTER);
        }
        return;
    }
    RdFrame *f = rd__rec_frame();
    if (!f) {
        rd__push(RDC_SCREEN); /* reports once */
        return;
    }
    uint32_t off = rd__frame_payload(f, v, count * (uint32_t)sizeof(RdScreenVtx));
    RdCmd *c = rd__push(RDC_SCREEN);
    c->b[0] = (uint8_t)type;
    c->b[1] = (uint8_t)(g_rd.spaceOverride > 0 ? g_rd.spaceOverride - 1 : (int)space);
    /* RD_UV_FIXED_CONTINUOUS is kept (port UI text, no GS-pixel snap) */
    c->b[2] = uvFixed == RD_UV_FIXED_CONTINUOUS ? RD_UV_FIXED_CONTINUOUS : (uvFixed ? 1 : 0);
    c->u[0] = off;
    c->u[1] = count;
    c->b[3] = g_rd.textQuads ? RD_SCREEN_TEXT_QUADS : 0; /* deferred text's quads */
    c->b[4] = rd__frame_projected() ? RD_SCREEN_FRAME_CAMERA : 0;
    float st[2];
    if (c->b[4] == RD_SCREEN_FRAME_CAMERA && rd__frame_projected_st(st)) {
        c->b[5] = RD_SCREEN_ST_SHIFT; /* rd.h rd_frame_projected_st */
        c->f[0] = st[0];
        c->f[1] = st[1];
    }
    setKey(c, key);
    rd__stats_here()->draws++;
}

/* ---------------------------------------------------------- deferred text */

void rd_deferred_text(const RdTextItem *item, RdKey key)
{
    if (rd_icon_pass_on()) {
        rd__icon_pass_drop(RD_ICON_DROP_TEXT);
        return; /* the menus' text: not in the title's icon pass (rd.h rd_set_icon_pass) */
    }
    RdFrame *f = rd__rec_frame();
    if (!item || !f) {
        if (item) {
            rd__push(RDC_OVERLAY_TEXT); /* reports once */
        }
        return;
    }
    RdTextItem it = *item;
    it.utf8[RD_TEXT_BYTES - 1] = '\0';
    it.pad[0] = it.pad[1] = 0;
    const uint32_t off = rd__frame_payload(f, &it, (uint32_t)sizeof(it));
    RdCmd *c = rd__push(RDC_OVERLAY_TEXT);
    c->b[0] = RD_OTEXT_ITEM;
    c->u[1] = off;
    c->u[2] = (uint32_t)sizeof(it);
    setKey(c, key);
    f->textItems++;
}

void rd_deferred_text_quads(int on)
{
    g_rd.textQuads = on ? 1 : 0;
}

/* rd_post.c: a post pass after deferred text in this frame (RdTextOp) */
void rd__deferred_text_op(uint8_t kind, const RdTextOp *op, RdKey key)
{
    RdFrame *f = rd__rec_frame();
    if (!f || !f->textItems || !op) {
        return;
    }
    const uint32_t off = rd__frame_payload(f, op, (uint32_t)sizeof(*op));
    RdCmd *c = rd__push(RDC_OVERLAY_TEXT);
    c->b[0] = RD_OTEXT_OP;
    c->b[1] = kind;
    c->u[1] = off;
    c->u[2] = (uint32_t)sizeof(*op);
    setKey(c, key);
}

int rd_set_space_override(int space)
{
    const int prev = g_rd.spaceOverride - 1;
    g_rd.spaceOverride = space < 0 || space > RD_SPACE_FULLFRAME ? 0 : space + 1;
    return prev;
}

/* Records a stubbed draw: the payload holds the parts concatenated. */
static RdCmd *pushStub(uint8_t type, RdKey key, const void *const *parts, const uint32_t *sizes,
                       int n)
{
    if (!rd__draw_filter_pass(key)) {
        rd__ledger_unnamed_out(type == RDC_SHADOW_STRIP ? "(a shadow volume)" : "(world prims)",
                               RD_LEDGER_FILTER);
        return NULL; /* rd_world_prims, rd_shadow_strip: world draws */
    }
    RdFrame *f = rd__rec_frame();
    if (!f) {
        rd__push(type);
        return NULL;
    }
    uint32_t total = 0;
    for (int i = 0; i < n; i++) {
        total += (sizes[i] + 7u) & ~7u;
    }
    uint32_t off = rd__frame_payload(f, NULL, total);
    uint32_t at = off;
    for (int i = 0; i < n; i++) {
        if (parts[i] && sizes[i]) {
            memcpy(f->payload + at, parts[i], sizes[i]);
        }
        at += (sizes[i] + 7u) & ~7u;
    }
    RdCmd *c = rd__push(type);
    c->u[1] = off;
    c->u[2] = total;
    setKey(c, key);
    rd__stats_here()->draws++;
    return c;
}

void rd_world_prims(RdPrim type, const RdWorldVtx *v, uint32_t count, const float *mtx, RdKey key)
{
    const void *parts[2] = {v, mtx};
    uint32_t sizes[2] = {v ? count * (uint32_t)sizeof(RdWorldVtx) : 0, mtx ? 64u : 0};
    RdCmd *c = pushStub(RDC_WORLD_PRIMS, key, parts, sizes, 2);
    if (c) {
        c->b[0] = (uint8_t)type;
        c->u[0] = count;
    }
}

void rd_shadow_strip(const float (*v)[4], uint32_t count, float sign, RdKey key)
{
    const void *parts[1] = {v};
    uint32_t sizes[1] = {v ? count * 16u : 0};
    RdCmd *c = pushStub(RDC_SHADOW_STRIP, key, parts, sizes, 1);
    if (c) {
        c->u[0] = count;
        c->f[0] = sign;
    }
}

/* ------------------------------------------------------- verification */

bool rd_dump_frame(const char *path)
{
    const RdFrame *f = rd__last_frame();
    return f ? rd__dump_frame(f, path) : false;
}

bool rd_dump_prev_frame(const char *path)
{
    const RdFrame *f = rd__last_frame(), *p = rd__prev_frame();
    return f && p && p->closed && p->number + 1 == f->number ? rd__dump_frame(p, path) : false;
}

static bool readDisplayHere(RdReadSite site, void *dst, uint32_t *w, uint32_t *h)
{
    RdTargetRec *t = rd__target_rec(RD_TARGET_DISPLAY + 1);
    if (!t) {
        return false;
    }
    if (!dst) {
        /* the buffer a read needs (the guard columns still in) */
        *w = t->tw;
        *h = t->th;
        return true;
    }
    if (!rd__read_target_at(site, rd_target(RD_TARGET_DISPLAY), dst, (size_t)t->tw * t->th * 4, w,
                            h)) {
        return false;
    }
    /* Full pixel: the picture without the guard columns (rd__target_scale_of) */
    const uint32_t g = t->ox > 0.0f && *w > 2u * RD_FULL_PIXEL_GUARD ? RD_FULL_PIXEL_GUARD : 0u;
    if (g) {
        uint8_t *px = (uint8_t *)dst;
        const uint32_t nw = *w - 2u * g;
        for (uint32_t y = 0; y < *h; y++) {
            memmove(px + (size_t)y * nw * 4, px + ((size_t)y * *w + g) * 4, (size_t)nw * 4);
        }
        *w = nw;
    }
    return true;
}

typedef struct ReadDisplay {
    RdReadSite site;
    void *dst;
    uint32_t *w, *h;
    bool ok;
} ReadDisplay;

static void readDisplayJob(void *arg)
{
    ReadDisplay *r = arg;
    r->ok = readDisplayHere(r->site, r->dst, r->w, r->h);
}

bool rd_read_display_at(RdReadSite site, void *dst, uint32_t *w, uint32_t *h)
{
    /* the readback on the render thread between pictures (its device and
     * DISPLAY's state are its own there) */
    ReadDisplay r = {site, dst, w, h, false};
    if (rd__render_call(readDisplayJob, &r)) {
        return r.ok;
    }
    return readDisplayHere(site, dst, w, h);
}

bool rd_read_display(void *dst, uint32_t *w, uint32_t *h)
{
    return rd_read_display_at(RD_READ_SITE_OF("the game's Snap Shot"), dst, w, h);
}

const RdStats *rd_get_stats(void)
{
    /* the game thread's view with the render thread on: the record's counts
     * and the replays' as its last reads left them (rd_thread.h) */
    if (rd_thread_host_on() && !rd_thread_on_render()) {
        return rd__thread_stats();
    }
    RdStats *s = rd__stats_here();
    s->pipelines = rd__pipeline_count();
    return s;
}

/* ICO_RD_SCENE_SCALE=<1..8> (a release candidate's switch; tools/phone_run.py
 * sets no resolution): the scene drawn at that factor of the GS size
 * whatever the Resolution row says (RdSettings.sceneScale, sceneWidth and
 * sceneHeight 0), so a phone run tells the passes' fill (which scales with
 * the texels) from their fixed costs (which do not).  Said once a value */
__attribute__((noinline)) static void sceneScaleRead(RdSettings *st)
{
    static char s_said[16];
    const char *e = getenv("ICO_RD_SCENE_SCALE");
    if (!e || !e[0]) {
        return;
    }
    char *end = NULL;
    const float v = strtof(e, &end);
    const bool ok = end && *end == '\0' && v >= 1.0f && v <= 8.0f;
    if (strncmp(s_said, e, sizeof s_said - 1u) != 0) {
        snprintf(s_said, sizeof s_said, "%s", e);
        if (ok) {
            rd__log("scene scale: ICO_RD_SCENE_SCALE=%.15s: the scene drawn at %g times the GS "
                    "size, the Resolution row set aside (a release candidate's switch)",
                    e, (double)v);
        } else {
            rd__log("scene scale: ICO_RD_SCENE_SCALE=%.15s is not a factor from 1 to 8: the "
                    "Resolution row's",
                    e);
        }
    }
    if (ok) {
        st->sceneScale = v;
        st->sceneWidth = 0;
        st->sceneHeight = 0;
    }
}

/* strtof rounds as the thread does: the game's rounding at the start too */
static void sceneScaleEnv(RdSettings *st)
{
    const unsigned long long fp = ico_fpenv_scope_enter();
    sceneScaleRead(st);
    ico_fpenv_scope_leave(fp);
}

int rd_texture_texels(RdTex tex, uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint8_t *out,
                      RdTexSrc *src)
{
    rd__texlock_wait();
    RdTexRec *t = rd__tex_rec(tex.id);
    if (t) {
        rdtex__late_run(t); /* a decode kept back while no draw named it */
    }
    if (!t || t->kind != RD_TEXKIND_IMAGE || t->replacement || t->format != RD_TEXEL_RGBA8 ||
        !t->pixels || !out || w == 0 || h == 0 || x >= t->w || y >= t->h || w > t->w - x ||
        h > t->h - y) {
        return -1;
    }
    uint8_t any = 0;
    for (uint32_t r = 0; r < h; r++) {
        const uint8_t *row = t->pixels + ((size_t)(y + r) * t->w + x) * 4;
        memcpy(out + (size_t)r * w * 4, row, (size_t)w * 4);
        for (size_t b = 0; b < (size_t)w * 4; b++) {
            any |= row[b];
        }
    }
    if (src) {
        *src = (RdTexSrc)t->src;
    }
    return any ? 1 : 0;
}
