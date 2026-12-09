/* vk_dclock.c: the draw clock on Vulkan (docs/port/BACKENDS.md "The draw clock on
 * Vulkan").
 *
 * OpenGL ES's draw clock (gl_cmd.c) showed on the Adreno 640's title that
 * the draws were a small part of the GPU span and the rest sat at the pass
 * boundaries.  This is the same clock on Vulkan, with the boundaries
 * stamped on both sides: one frame slot's use every VKR_DC_PERIOD_NS gets a
 * GPU timestamp (vkCmdWriteTimestamp at the bottom of the pipe, so each is
 * written once all the work recorded before it is done)
 *   - before each render pass's begin, after the barriers the pass needs
 *     (the time from the stamp before is the work between the passes: the
 *     barriers, copies and dispatches);
 *   - after each of its draws (the first one's figure holds the pass's
 *     loads and clears);
 *   - after its end (from the last draw: the pass's stores),
 * at most VKR_DC_MAX in one picture, in a query pool of the clock's own.
 * The pool is reset in the slot's first command list (outside any pass,
 * as the slot's timestamp pool is: vk_cmd.c rhi_begin_commands) and read
 * when the slot is recycled (rhi_wait_frame), after the wait the recycle
 * makes anyway: vkGetQueryPoolResults without the wait bit, never waited
 * for; a stamp not available then (a list never submitted, a wait given
 * up) drops the picture.  A GPU that bins a pass runs its draws per bin,
 * not in the stamps' order: the figures are the stamps' differences, not
 * the draws' own cost (the line says so).  Timestamps are ordered within
 * one submission only (Vulkan spec, "Timestamp Queries"): a picture of two
 * submissions (the scene's list and the present's) has one difference
 * across them, the present pass's time before it.
 *
 * On in a release candidate (ICO_RC_TOOLS) where the queue writes
 * timestamps; ICO_RHI_VK_DRAW_CLOCK=0 turns it off there.  The tests'
 * ICO_VK_FAKE_DRAW_CLOCK=1 takes it on in any build, at every slot use
 * the clock is free for (rhi_vk_draw_clock).  It records timestamps only:
 * nothing drawn changes.  The calls come from the recording thread (the
 * one that calls rhi_wait_frame and records the passes); the submit
 * thread's list end (rhi_end_commands) closes no pass here.
 *
 * The line (one a picture clocked):
 *   draw clock (one picture every 10 s; GPU stamps after each draw, ...):
 *   picture P, N draws in K passes, S ms between the first and the last
 *   stamp; the slowest draws: pass J WxH draw I FS (C vertices x I, blend
 *   off|on|dual, depth test T write W) X.XX ms; ...; by fragment shader:
 *   FS N draws X.XX ms; ...; by pass (...): pass J WxH c LS d LS N draws
 *   B/D/E ms; ... */
#include "vk_internal.h"
#include "vk_drv_time.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* the stamps a clocked picture may hold (the passes' two and the draws'
 * one each); the title on the Adreno 640 records about 240 draws in 14
 * passes a picture */
#define VKR_DC_MAX 384u
/* one picture clocked in this many ns */
#define VKR_DC_PERIOD_NS 10000000000ull
/* the slowest draws, the fragment shaders and the passes the line names */
#define VKR_DC_TOP 12u
#define VKR_DC_BY 10u
#define VKR_DC_PASSES 24u

enum { VKR_DC_DRAW, VKR_DC_BEGIN, VKR_DC_END, VKR_DC_FAILED };

typedef struct VkrDcEvent {
    char fs[64];  /* a draw's fragment shader */
    char ops[12]; /* a begin's: "c LS d LS" */
    uint8_t kind;
    uint8_t blend; /* 0 off, 1 on, 2 dual-source */
    uint8_t depthTest, depthWrite;
    uint32_t count, inst;
    uint16_t pass, draw, w, h;
} VkrDcEvent;

static struct {
    bool queried, on, every;
    int state; /* 0 idle, 1 recording the slot's use, 2 waiting for its recycle */
    uint32_t slot;
    bool reset; /* the pool's reset is recorded in the slot's first list */
    VkQueryPool pool;
    uint64_t picture, lastNs;
    uint32_t n, passes;
    uint16_t passW, passH, drawInPass;
    bool passRoDepth, passOpen;
    VkrDcEvent e[VKR_DC_MAX];
} s_dc;

static bool vkr_dc_enabled(void)
{
    if (s_dc.queried) {
        return s_dc.on;
    }
    s_dc.queried = true;
    const char *fake = getenv("ICO_VK_FAKE_DRAW_CLOCK");
    const char *off = getenv("ICO_RHI_VK_DRAW_CLOCK");
    s_dc.every = fake && fake[0] == '1';
    bool on = s_dc.every;
#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
    on = true;
#endif
    const bool asked = on;
    if (off && off[0] == '0') {
        on = false;
    }
    if (on && !g_vkr.timestamps) {
        VKR_LOG("draw clock: off (the queue writes no timestamps)");
        on = false;
    }
    if (on) {
        VkQueryPoolCreateInfo qci = {
            .sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO,
            .queryType = VK_QUERY_TYPE_TIMESTAMP,
            .queryCount = VKR_DC_MAX,
        };
        if (!VKR_CHECK(vkCreateQueryPool(g_vkr.device, &qci, NULL, &s_dc.pool))) {
            s_dc.pool = VK_NULL_HANDLE;
            VKR_LOG("draw clock: off (its query pool of %u timestamps was not made)", VKR_DC_MAX);
            on = false;
        }
    }
    if (on) {
        VKR_LOG("draw clock: on (%s; at most %u stamps a picture, read at its frame slot's "
                "recycle, never waited for; ICO_RHI_VK_DRAW_CLOCK=0 turns it off)",
                s_dc.every ? "every picture the clock is free for (ICO_VK_FAKE_DRAW_CLOCK=1)"
                           : "one picture every 10 s",
                VKR_DC_MAX);
    } else if (asked && off && off[0] == '0') {
        VKR_LOG("draw clock: off (ICO_RHI_VK_DRAW_CLOCK=0)");
    }
    s_dc.on = on;
    return on;
}

static bool vkr_dc_mine(const VkrCmdList *c)
{
    return s_dc.state == 1 && s_dc.reset && c && c->slot == s_dc.slot;
}

/* the next stamp (false at the limit) */
static VkrDcEvent *vkr_dc_stamp(VkrCmdList *c, uint8_t kind)
{
    if (s_dc.n >= VKR_DC_MAX) {
        return NULL;
    }
    VkrDcEvent *ev = &s_dc.e[s_dc.n];
    memset(ev, 0, sizeof(*ev));
    ev->kind = kind;
    ev->pass = (uint16_t)s_dc.passes;
    ev->w = s_dc.passW;
    ev->h = s_dc.passH;
    vkCmdWriteTimestamp(c->cb, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, s_dc.pool, s_dc.n);
    s_dc.n++;
    return ev;
}

void vkr_dclock_list_begun(VkrCmdList *c)
{
    if (s_dc.state != 1 || s_dc.reset || !c || c->slot != s_dc.slot) {
        return;
    }
    /* the picture's stamps start unwritten (outside any render pass: the
     * slot's first list) */
    vkCmdResetQueryPool(c->cb, s_dc.pool, 0, VKR_DC_MAX);
    s_dc.reset = true;
}

static char vkr_dc_load(VkAttachmentLoadOp op)
{
    return op == VK_ATTACHMENT_LOAD_OP_LOAD        ? 'L'
           : op == VK_ATTACHMENT_LOAD_OP_CLEAR     ? 'C'
           : op == VK_ATTACHMENT_LOAD_OP_DONT_CARE ? 'X'
                                                   : 'N';
}

static char vkr_dc_store(VkAttachmentStoreOp op)
{
    return op == VK_ATTACHMENT_STORE_OP_STORE       ? 'S'
           : op == VK_ATTACHMENT_STORE_OP_DONT_CARE ? 'X'
                                                    : 'N';
}

void vkr_dclock_pass_begin(VkrCmdList *c, const VkrPassDesc *d, uint32_t w, uint32_t h)
{
    if (!vkr_dc_mine(c)) {
        return;
    }
    s_dc.passes++;
    s_dc.passW = (uint16_t)(w > 65535u ? 65535u : w);
    s_dc.passH = (uint16_t)(h > 65535u ? 65535u : h);
    s_dc.drawInPass = 0;
    s_dc.passRoDepth = d->hasDepth && d->readOnlyDepth;
    s_dc.passOpen = true;
    VkrDcEvent *ev = vkr_dc_stamp(c, VKR_DC_BEGIN);
    if (ev) {
        snprintf(ev->ops, sizeof ev->ops, "c %c%c d %c%c",
                 d->colorCount ? vkr_dc_load(d->color[0].load) : '-',
                 d->colorCount ? vkr_dc_store(d->color[0].store) : '-',
                 d->hasDepth ? vkr_dc_load(d->depth.load) : '-',
                 d->hasDepth ? vkr_dc_store(d->depth.store) : '-');
    }
}

void vkr_dclock_pass_failed(VkrCmdList *c)
{
    if (!vkr_dc_mine(c) || !s_dc.passOpen) {
        return;
    }
    s_dc.passOpen = false;
    if (s_dc.n && s_dc.e[s_dc.n - 1u].kind == VKR_DC_BEGIN) {
        s_dc.e[s_dc.n - 1u].kind = VKR_DC_FAILED; /* its stamp stays, as a gap's */
    }
}

static bool vkr_dc_dual(VkBlendFactor f)
{
    return f == VK_BLEND_FACTOR_SRC1_COLOR || f == VK_BLEND_FACTOR_ONE_MINUS_SRC1_COLOR ||
           f == VK_BLEND_FACTOR_SRC1_ALPHA || f == VK_BLEND_FACTOR_ONE_MINUS_SRC1_ALPHA;
}

void vkr_dclock_draw(VkrCmdList *c, uint32_t count, uint32_t inst)
{
    if (!vkr_dc_mine(c) || !s_dc.passOpen || !c->pipeline) {
        return;
    }
    s_dc.drawInPass++;
    VkrDcEvent *ev = vkr_dc_stamp(c, VKR_DC_DRAW);
    if (!ev) {
        return;
    }
    snprintf(ev->fs, sizeof ev->fs, "%s", c->pipeline->fsName[0] ? c->pipeline->fsName : "?");
    ev->count = count;
    ev->inst = inst ? inst : 1u;
    ev->draw = s_dc.drawInPass;
    /* the values the draw ran with: the bound pipeline's, or its dynamic
     * state's as set (VkrCmdList.depthWant, blendWant) */
    const VkrBlendDyn *b = &c->blendWant;
    if (b->enable) {
        ev->blend =
            vkr_dc_dual(b->eq.srcColorBlendFactor) || vkr_dc_dual(b->eq.dstColorBlendFactor) ||
                    vkr_dc_dual(b->eq.srcAlphaBlendFactor) || vkr_dc_dual(b->eq.dstAlphaBlendFactor)
                ? 2u
                : 1u;
    }
    ev->depthTest = c->depthWant.test ? 1u : 0u;
    ev->depthWrite = c->depthWant.write && !s_dc.passRoDepth ? 1u : 0u;
}

void vkr_dclock_pass_end(VkrCmdList *c)
{
    if (!vkr_dc_mine(c) || !s_dc.passOpen) {
        return;
    }
    s_dc.passOpen = false;
    (void)vkr_dc_stamp(c, VKR_DC_END);
}

typedef struct VkrDcRow {
    uint32_t i;
    double ms;
} VkrDcRow;

static int vkr_dc_row_cmp(const void *a, const void *b)
{
    const double x = ((const VkrDcRow *)a)->ms, y = ((const VkrDcRow *)b)->ms;
    return x < y ? 1 : x > y ? -1 : 0;
}

/* the clocked picture's stamps, its slot recycled (the slot's last submit
 * waited for by the recycle) */
static void vkr_dc_read(void)
{
    static uint64_t data[VKR_DC_MAX][2];
    static double ts[VKR_DC_MAX];
    static VkrDcRow rows[VKR_DC_MAX];
    const uint32_t n = s_dc.n;
    s_dc.state = 0;
    if (n == 0 || g_vkr.deviceLost) {
        return;
    }
    memset(data, 0, sizeof(data[0]) * n);
    const VkResult r = vkGetQueryPoolResults(
        g_vkr.device, s_dc.pool, 0, n, sizeof(data[0]) * n, data, sizeof(data[0]),
        VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WITH_AVAILABILITY_BIT);
    uint32_t missing = 0;
    for (uint32_t i = 0; i < n; i++) {
        missing += data[i][1] ? 0u : 1u;
    }
    if ((r != VK_SUCCESS && r != VK_NOT_READY) || missing) {
        VKR_LOG("draw clock: picture %llu dropped (%u of %u stamps not available at its frame "
                "slot's recycle; result %d)",
                (unsigned long long)s_dc.picture, missing, n, (int)r);
        return;
    }
    /* each stamp in ms from the first, the counter's valid bits only (a
     * wrap between two stamps is taken as one) */
    ts[0] = 0.0;
    for (uint32_t i = 1; i < n; i++) {
        const uint64_t d = (data[i][0] - data[i - 1u][0]) & g_vkr.timestampMask;
        ts[i] = ts[i - 1u] + (double)d * (double)g_vkr.timestampPeriod / 1e6;
    }
    uint32_t nr = 0;
    for (uint32_t i = 1; i < n; i++) {
        if (s_dc.e[i].kind == VKR_DC_DRAW) {
            rows[nr++] = (VkrDcRow){i, ts[i] - ts[i - 1u]};
        }
    }
    char top[2048], by[1024], pass[3072];
    top[0] = by[0] = pass[0] = '\0';
    size_t at = 0;

    /* by pass, in order: the time before its begin since the stamp before,
     * its begin to its last draw (its loads and clears and every draw), its
     * last draw (or begin) to its end (its stores) */
    uint32_t shown = 0, more = 0;
    for (uint32_t i = 0; i < n; i++) {
        const VkrDcEvent *b = &s_dc.e[i];
        if (b->kind != VKR_DC_BEGIN) {
            continue;
        }
        uint32_t last = i, end = 0, draws = 0;
        for (uint32_t k = i + 1u; k < n && s_dc.e[k].pass == b->pass; k++) {
            if (s_dc.e[k].kind == VKR_DC_DRAW) {
                last = k;
                draws++;
            } else if (s_dc.e[k].kind == VKR_DC_END) {
                end = k;
                break;
            }
        }
        if (shown >= VKR_DC_PASSES || at >= sizeof pass) {
            more++;
            continue;
        }
        char close[24];
        if (end) {
            snprintf(close, sizeof close, "%.2f", ts[end] - ts[last]);
        } else {
            snprintf(close, sizeof close, "-");
        }
        const int w =
            snprintf(pass + at, sizeof pass - at, "%spass %u %ux%u %s %u draws %.2f/%.2f/%s ms",
                     shown ? "; " : "", b->pass, b->w, b->h, b->ops, draws,
                     i ? ts[i] - ts[i - 1u] : 0.0, ts[last] - ts[i], close);
        at += w > 0 ? (size_t)w : 0u;
        shown++;
    }
    if (more && at < sizeof pass) {
        snprintf(pass + at, sizeof pass - at, "; %u passes more", more);
    }

    /* by fragment shader, before the rows are sorted */
    static struct {
        const char *fs;
        uint32_t n;
        double ms;
    } g[VKR_DC_MAX];

    uint32_t ng = 0;
    for (uint32_t k = 0; k < nr; k++) {
        const char *fs = s_dc.e[rows[k].i].fs;
        uint32_t j = 0;
        while (j < ng && strcmp(g[j].fs, fs) != 0) {
            j++;
        }
        if (j == ng) {
            g[ng].fs = fs;
            g[ng].n = 0;
            g[ng].ms = 0.0;
            ng++;
        }
        g[j].n++;
        g[j].ms += rows[k].ms;
    }
    qsort(rows, nr, sizeof(rows[0]), vkr_dc_row_cmp);
    at = 0;
    for (uint32_t k = 0; k < nr && k < VKR_DC_TOP && at < sizeof top; k++) {
        const VkrDcEvent *e = &s_dc.e[rows[k].i];
        static const char *const bw[3] = {"off", "on", "dual"};
        const int w =
            snprintf(top + at, sizeof top - at,
                     "%spass %u %ux%u draw %u %s (%u vertices x %u, blend %s, depth test %u write "
                     "%u) %.2f ms",
                     k ? "; " : "", e->pass, e->w, e->h, e->draw, e->fs, e->count, e->inst,
                     bw[e->blend < 3u ? e->blend : 0u], e->depthTest, e->depthWrite, rows[k].ms);
        at += w > 0 ? (size_t)w : 0u;
    }
    at = 0;
    for (uint32_t k = 0; k < VKR_DC_BY && ng > 0 && at < sizeof by; k++) {
        uint32_t best = 0;
        for (uint32_t j = 1; j < ng; j++) {
            best = g[j].ms > g[best].ms ? j : best;
        }
        const int w = snprintf(by + at, sizeof by - at, "%s%s %u draws %.2f ms", k ? "; " : "",
                               g[best].fs, g[best].n, g[best].ms);
        at += w > 0 ? (size_t)w : 0u;
        g[best] = g[--ng];
    }
    VKR_LOG("draw clock (one picture every 10 s; GPU stamps after each draw and at each pass's "
            "begin and end, the differences in the recorded order, not the draws' own cost on a "
            "GPU that bins): picture %llu, %u draws in %u passes%s, %.2f ms between the first and "
            "the last stamp; the slowest draws: %s; by fragment shader: %s; by pass (ms before its "
            "begin since the stamp before / its begin to its last draw / its last draw to its "
            "end; c and d its colour and depth load L, C clear, X don't care, N none, and store "
            "S, X, N): %s",
            (unsigned long long)s_dc.picture, nr, s_dc.passes,
            n >= VKR_DC_MAX ? " (the stamps' limit reached)" : "", ts[n - 1u],
            top[0] ? top : "none", by[0] ? by : "none", pass[0] ? pass : "none");
}

/* rhi_wait_frame: slot f recycled (its last submit waited for), about to
 * be recorded */
void vkr_dclock_frame(VkrFrame *f)
{
    if (!vkr_dc_enabled()) {
        return;
    }
    const uint32_t slot = (uint32_t)(f - g_vkr.frames);
    if (s_dc.state == 1) {
        /* the clocked use's recording ended with the slot's turn */
        s_dc.state = s_dc.n ? 2 : 0;
        s_dc.passOpen = false;
    }
    if (s_dc.state == 2 && slot == s_dc.slot && !vkr_test_hold_alive()) {
        /* read once the slot is recycled; under a test's held submission
         * at its next recycle (nothing resets the clock's pool before) */
        vkr_dc_read();
    }
    const uint64_t now = vkr_now_ns();
    if (s_dc.state == 0 &&
        (s_dc.every || s_dc.lastNs == 0 || now - s_dc.lastNs >= VKR_DC_PERIOD_NS)) {
        s_dc.lastNs = now ? now : 1u;
        s_dc.state = 1;
        s_dc.slot = slot;
        s_dc.reset = false;
        s_dc.n = 0;
        s_dc.passes = 0;
        s_dc.passOpen = false;
        s_dc.picture = g_vkr.frameIndex;
    }
}

/* the device ends (vkr_frames_shutdown): the pool destroyed, the state
 * cleared (a later device makes its own) */
void vkr_dclock_shutdown(void)
{
    if (s_dc.pool) {
        vkDestroyQueryPool(g_vkr.device, s_dc.pool, NULL);
    }
    memset(&s_dc, 0, sizeof(s_dc));
}
