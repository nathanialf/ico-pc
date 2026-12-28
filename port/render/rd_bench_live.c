/*
 * port/render/rd_bench_live.c
 *
 * The live picture check's quiet redraw (rd_bench_live.h).
 */
#include "rd_bench_live.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/bench_live.h"
#include "rd_arena_guard.h" /* the next picture's rewrites of the arena */
#include "rd_bench.h"
#include "rd_bench_why.h"
#include "rd_internal.h"
#include "rd_live_flick.h"
#include "rd_live_held.h"
#include "rd_live_pic.h"
#include "rd_native.h"
#include "rd_png.h"
#include "rd_why_fake.h"

/* the quiet redraws' pictures (ICO_LIVE_REDRAWS) and the why's */
static uint8_t *s_buf[ICO_LIVE_REDRAWS + 1];
/* the native draw's check: the reference redraw and the bisect's */
static uint8_t *s_ref, *s_bis;
static size_t s_cap;

/* a sample's outcome for its flicker event's line (rd_bench_live_run):
   the verdict and box of its quiet redraw, the native draw's outcome
   (bench_live.h ICO_LIVE_NATIVE_*) and the command found */
static struct {
    int verdict, native;
    IcoBenchPicDiff d;
    char cmd[336]; /* words[256] + ", drawn natively through " + vs[40] */
} s_res;

/* the watch's events seen in play and kept (rd_bench_live_flick), -1 off */
static int s_flickSeen = -1, s_flickKept;

void rd_bench_live_flick(int seen, int kept)
{
    s_flickSeen = seen;
    s_flickKept = kept;
}

/* the condition whose quiet redraw is the live picture, by the why (the
   steps after it compare the two runs): its variant, -2 the frame posted
   behind a picture still on the GPU, -1 none */
static int s_cond;

/* the sample's held targets written back before each of its quiet redraws
   (rd_live_held.h): the upload buffer, whether they are, else why not */
static RhiBuffer s_up;
static bool s_restored;
static const char *s_restoreWhy;
static char s_restoreText[192];

static void heldOff(void)
{
    rd_bench_settle();
    rd_live_held_restore_off();
    if (s_up.id) {
        rhi_destroy_buffer(s_up); /* waits for the frames in flight (rhi.h) */
        s_up = (RhiBuffer){0};
    }
    s_restored = false;
}

/* the held targets the loaded frame reads, against the bytes kept with its
   picture: on when they match (the same targets, the same head copies) */
static void heldOn(const RdBenchFrame *b, const RdBenchLiveSample *s)
{
    heldOff();
    s_restoreWhy = NULL;
    RdLiveHeldPlan plan[RD_LIVE_HELD_MAX];
    const char *why = NULL;
    const int n = rd_live_held_plan(&b->f, plan, RD_LIVE_HELD_MAX, &why);
    const RdLiveHeld *h = s->held;
    if (n == 0) {
        return; /* none to write back */
    }
    if (n < 0) {
        s_restoreWhy = why;
        return;
    }
    if (h == NULL) {
        s_restoreWhy = "its picture was kept without its held targets' bytes";
        return;
    }
    if (h->why != NULL) {
        snprintf(s_restoreText, sizeof(s_restoreText), "not kept at its record: %s", h->why);
        s_restoreWhy = s_restoreText;
        return;
    }
    bool same = h->n == n && h->bytes != NULL;
    for (int k = 0; same && k < n; k++) {
        const uint32_t also = plan[k].also ? rd_live_held_slot(plan[k].also) : RD_LIVE_HELD_NONE;
        same = h->e[k].slot == rd_live_held_slot(plan[k].held) && h->e[k].alsoSlot == also;
    }
    if (!same) {
        s_restoreWhy = "the frame loaded again reads other held targets than the ones kept";
        return;
    }
    if (s->heldFake == RD_BENCH_LIVE_HELD_FAKE_SKIP) {
        s_restored = true; /* the tests' fake: compared as written back, none written */
        return;
    }
    s_up = rhi_create_buffer(
        &(RhiBufferDesc){h->len, RHI_BUF_COPY_SRC, RHI_MEM_UPLOAD, "rd live held"});
    uint8_t *m = s_up.id ? rhi_map_buffer(s_up) : NULL;
    if (m == NULL) {
        s_restoreWhy = "no memory for the write back's buffer";
        heldOff();
        return;
    }
    memcpy(m, h->bytes, h->len);
    rhi_unmap_buffer(s_up);
    rd_live_held_restore_on(s_up, h);
    s_restored = true;
}

static bool grow(size_t need)
{
    if (need <= s_cap) {
        return true;
    }
    for (int i = 0; i <= ICO_LIVE_REDRAWS + 2; i++) {
        uint8_t **slot = i <= ICO_LIVE_REDRAWS       ? &s_buf[i]
                         : i == ICO_LIVE_REDRAWS + 1 ? &s_ref
                                                     : &s_bis;
        uint8_t *p = realloc(*slot, need);
        if (!p) {
            return false;
        }
        *slot = p;
    }
    s_cap = need;
    return true;
}

static void say(const RdBenchRunCb *cb, const char *text)
{
    if (cb && cb->line) {
        cb->line(cb->user, text);
    }
}

/* rd_bench_live_tool's runs: the check's own time bound is not applied (a
   test's outcome must not turn on its machine's speed: the why's 45 and more
   conditions of three redraws each pass ICO_LIVE_CAP_MS on lavapipe, and a
   capped run is the tool's exit 1; main's CI of 2026-12-03, rd_cut_ab and
   rd_live_held_ab on every suite).  Play's bench never sets it. */
static bool s_toolNoCap;

static int stopNow(const RdBenchRunCfg *cfg, const RdBenchRunCb *cb, double t0)
{
    if (!g_rd.hasDevice || rhi_device_lost()) {
        return RD_BENCH_LOST;
    }
    const double now = rd__now_ms();
    if ((cfg && cfg->capMs > 0.0 && now - cfg->startMs > cfg->capMs) ||
        (!s_toolNoCap && now - t0 > ICO_LIVE_CAP_MS)) {
        return RD_BENCH_CAPPED;
    }
    return cb && cb->poll ? cb->poll(cb->user) : 0;
}

/* the render and submit threads idle and the GPU drained */
static bool idle(void)
{
    rd_bench_settle();
    if (!g_rd.hasDevice || rhi_device_lost()) {
        return false;
    }
    rhi_wait_idle();
    rd__why_fake_drained(); /* the overlap fault's drain mark (rd_why_fake.h) */
    return true;
}

/* one quiet redraw into dst: posted alone after idle(), read back with the
   threads idle */
static bool quiet(RdBenchFrame *b, uint8_t *dst, uint32_t *w, uint32_t *h)
{
    if (!idle() || !rd_bench_post(b)) {
        return false;
    }
    rd_bench_settle();
    return rd_read_display_here(dst, w, h);
}

/* the frame posted twice back to back (the second submitted while the
   first may still be on the GPU, as play posts them), the second read */
static bool behind(RdBenchFrame *b, uint8_t *dst, uint32_t *w, uint32_t *h)
{
    if (!idle() || !rd_bench_post(b) || !rd_bench_post(b)) {
        return false;
    }
    rd_bench_settle();
    return rd_read_display_here(dst, w, h);
}

static bool isLive(const RdBenchLiveSample *s, const uint8_t *px, uint32_t w, uint32_t h)
{
    return w == s->w && h == s->h && memcmp(px, s->px, (size_t)w * h * 4u) == 0;
}

/* The condition (rd_bench_live.h): each exact candidate's switch and the
   frame posted behind a picture still on the GPU, ICO_LIVE_WHY_ROUNDS
   rounds each, every redraw against the live picture */
/* the candidates of the frame being checked (whyCondition's, the steps') */
static RdBenchVariant s_var[ICO_BENCH_VARIANTS];

static int whyCondition(RdBenchFrame *b, int i, const RdBenchLiveSample *s,
                        const RdBenchRunCfg *cfg, const RdBenchRunCb *cb, double t0)
{
    RdBenchVariant *v = s_var;
    /* the conditions' counts apart, the verdict before them in the line:
       with every exact row of the frame a condition, the list outgrows the
       line, and a cut list must not take the verdict with it */
    static char line[2048], list[8192];
    int stopped = 0, tried = 0, whole = 0, wholeAt = -1, part = 0;
    const int nv = rd_bench_variants_of(b, RD_BENCH_SET_CANDIDATES, v, ICO_BENCH_VARIANTS);
    size_t at = 0;
    list[0] = '\0';
    for (int f = 1; f <= nv && !stopped; f++) {
        const bool back = f == nv;
        if (!back &&
            (!v[f].exact || v[f].sw == RD_BENCH_S_FAKE || v[f].sw == RD_BENCH_S_WHY_FAKE)) {
            continue;
        }
        int k = 0, r = 0;
        for (; r < ICO_LIVE_WHY_ROUNDS; r++) {
            if ((stopped = stopNow(cfg, cb, t0)) != 0) {
                break;
            }
            uint32_t qw = 0, qh = 0;
            bool ok;
            if (back) {
                RdBenchVariant base;
                memset(&base, 0, sizeof(base));
                (void)rd_bench_apply(b, &base);
                ok = behind(b, s_buf[ICO_LIVE_REDRAWS], &qw, &qh);
            } else {
                (void)rd_bench_apply(b, &v[f]);
                ok = quiet(b, s_buf[ICO_LIVE_REDRAWS], &qw, &qh);
            }
            if (!ok) {
                break;
            }
            k += isLive(s, s_buf[ICO_LIVE_REDRAWS], qw, qh);
        }
        if (r == 0) {
            continue;
        }
        tried++;
        if (k == r) {
            whole++;
            wholeAt = back ? -2 : f;
        } else if (k > 0) {
            part++;
        }
        if (at < sizeof(list)) {
            at += (size_t)snprintf(
                list + at, sizeof(list) - at, "%s%s: %d of %d the live picture",
                tried > 1 ? "; " : "",
                back ? "posted right behind a picture still on the GPU" : v[f].name, k, r);
        }
    }
    RdBenchVariant base;
    memset(&base, 0, sizeof(base));
    (void)rd_bench_apply(b, &base);
    /* the conditions there were to try: a stop (the bench's time cap, a
       tap) before the last leaves a verdict on those tried alone, said so
       (it read "none of them gives the live picture" over those tried alone
       when the host check's lavapipe passed the cap at the phone's 2364x1080) */
    int want = 0;
    for (int f = 1; f <= nv; f++) {
        want +=
            f == nv || (v[f].exact && v[f].sw != RD_BENCH_S_FAKE && v[f].sw != RD_BENCH_S_WHY_FAKE);
    }
    s_cond = whole == 1 && !(stopped && tried < want) ? wholeAt : -1;
    char verdict[ICO_BENCH_NAME_MAX + 256];
    if (stopped && tried < want) {
        snprintf(verdict, sizeof(verdict),
                 "%s after %d of %d conditions: no verdict (of those tried: %d give the live "
                 "picture every round, %d in some)",
                 rd_bench_stop_words(stopped), tried, want, whole, part);
    } else if (tried == 0) {
        snprintf(verdict, sizeof(verdict), "no condition could be tried");
    } else if (whole == 1) {
        snprintf(
            verdict, sizeof(verdict), "the condition: %s (its quiet redraw is the live picture)",
            wholeAt == -2 ? "posted right behind a picture still on the GPU" : v[wholeAt].name);
    } else if (whole > 1) {
        snprintf(verdict, sizeof(verdict),
                 "%d conditions each give the live picture: no single one", whole);
    } else if (part > 0) {
        snprintf(verdict, sizeof(verdict),
                 "a condition gives it in some rounds only: an intermittent one");
    } else {
        snprintf(verdict, sizeof(verdict),
                 "none of them gives the live picture: the difference needs the live timing "
                 "(the game's threads, a new frame's uploads, the pictures between ticks), "
                 "which a quiet redraw does not have");
    }
    const int m =
        snprintf(line, sizeof(line),
                 "bench: live %d | why (which condition gives the live picture, %d "
                 "rounds each): %s%s%s",
                 i + 1, ICO_LIVE_WHY_ROUNDS, verdict, tried > 0 ? "; " : "", tried > 0 ? list : "");
    if (m >= 0 && (size_t)m >= sizeof(line)) {
        memcpy(line + sizeof(line) - 4, "...", 4); /* a cut list ends in "...", the terminator */
    }
    say(cb, line);
    return stopped;
}

/* ------------------------------------------- the native draw's check */

/* the gate's words of a against ref (rd_native_gate, the box of the
   pixels that differ); *holds whether the gate holds */
static void gateWords(char *out, size_t cap, const uint8_t *a, const uint8_t *ref, uint32_t w,
                      uint32_t h, bool *holds)
{
    RdNativeGate g;
    IcoBenchPicDiff d;
    memset(&d, 0, sizeof(d));
    const bool ok = rd_native_gate(a, ref, w, h, w * 4u, &g);
    *holds = ok && g.holds;
    if (!ok) {
        snprintf(out, cap, "not measured (no memory)");
        return;
    }
    if (g.differ) {
        ico_bench_pic_diff(a, ref, w, h, &d);
    }
    snprintf(out, cap,
             "%llu of %llu pixels differ, the largest by %u levels, %llu beyond %u%s, box "
             "%u,%u-%u,%u: %s",
             (unsigned long long)g.differ, (unsigned long long)g.pixels, g.largest,
             (unsigned long long)g.wide, RD_NATIVE_GATE_LEVELS,
             g.block ? ", a 2 x 2 block of them" : "", d.x0, d.y0, d.x1, d.y1,
             g.holds ? "inside the gate" : "OUTSIDE the gate");
}

/* one quiet redraw with only the n commands offs native (n 0: none, the
   reference path) into dst, w x h; the hold put back after it */
static bool quietHeld(RdBenchFrame *b, const uint32_t *offs, int n, uint8_t *dst, uint32_t w,
                      uint32_t h)
{
    if (!rd__native_hold_only(offs, n)) {
        return false;
    }
    uint32_t qw = 0, qh = 0;
    const bool ok = quiet(b, dst, &qw, &qh);
    (void)rd__native_hold_only(NULL, -1);
    return ok && qw == w && qh == h;
}

/* code 36's forms a command's native draws took (RdNativeSeen.c36) */
static void formsWords(char *out, size_t cap, uint32_t bits)
{
    size_t k = 0;
    out[0] = '\0';
    for (int f = RD_NATIVE_C36_NONE + 1; f < RD_NATIVE_C36_N; f++) {
        if ((bits & (1u << f)) != 0u && k < cap) {
            const int w = snprintf(out + k, cap - k, "%s%s", k ? ", " : "", rd__native_c36_name(f));
            k += w > 0 ? (size_t)w : 0u;
        }
    }
    if (k == 0u) {
        snprintf(out, cap, "%s", rd__native_c36_name(RD_NATIVE_C36_NONE));
    }
}

/* the meshes the next picture wrote into the arena again while the live
   one may have been unfinished (rd_arena_guard.h; the sample's next) */
static void rewriteWords(char *out, size_t cap, const RdArenaRewrites *r)
{
    if (r == NULL) {
        snprintf(out, cap,
                 "the meshes the next picture wrote into the arena again while it may have been "
                 "unfinished: not known");
        return;
    }
    int k = snprintf(out, cap,
                     "the meshes the next picture wrote into the arena again while it may have "
                     "been unfinished: %u (%u of them in place over the range it drew from, "
                     "%llu KB)",
                     r->meshes, r->inPlace, (unsigned long long)(r->bytes / 1024u));
    for (uint32_t j = 0; j < r->named && j < RD_ARENA_NAMED && k > 0 && (size_t)k < cap; j++) {
        const int w = snprintf(out + k, cap - (size_t)k, "%s%s%s", j ? ", " : ": ", r->name[j],
                               r->namedInPlace[j] ? " (in place)" : "");
        k += w > 0 ? w : 0;
    }
    if (r->meshes > r->named && k > 0 && (size_t)k < cap) {
        snprintf(out + k, cap - (size_t)k, " and %u more", r->meshes - r->named);
    }
}

/* the mesh name of f's mesh or skinned command at payloadOff ("" none) */
static const char *cmdMesh(const RdFrame *f, uint32_t payloadOff)
{
    for (int l = 0; f != NULL && l < RD_LIST_COUNT; l++) {
        for (uint32_t i = 0; i < f->lists[l].count; i++) {
            const RdCmd *c = &f->lists[l].cmds[i];
            if (c->u[1] == payloadOff && (c->type == RDC_MESH || c->type == RDC_SKINNED)) {
                const RdMeshRec *m = rd__mesh_rec(c->u[0]);
                return m != NULL ? m->name : "";
            }
        }
    }
    return "";
}

/* liveNot: NULL, or why the live picture is not held to the gate (a frame
   that starts from a held target: rd_bench_held_read), its quiet redraw
   alone then (which reads the held target as the reference's does) */
static int nativeCheck(RdBenchFrame *b, int i, const RdBenchLiveSample *s, const uint8_t *quietPx,
                       const char *liveNot, const RdBenchRunCfg *cfg, const RdBenchRunCb *cb,
                       double t0, RdBenchLiveOut *out)
{
    static char line[3072], lw[512], qw[512], cw[512], words[256], forms[192], rw[640];
    char head[64];
    snprintf(head, sizeof(head), "bench: live %d | ", i + 1);
    if (!rd_native_draw_on() || rd__native_held()) {
        return 0; /* off or held in this run: nothing to hold it to */
    }
    int stopped = stopNow(cfg, cb, t0);
    if (stopped) {
        return stopped;
    }
    const uint32_t w = s->w, h = s->h;
    if (!quietHeld(b, NULL, 0, s_ref, w, h)) {
        s_res.native = ICO_LIVE_NATIVE_NOT_READ;
        snprintf(line, sizeof(line),
                 "%sthe native draw against the reference path: not compared (its quiet redraw "
                 "with the native draw held could not be read at %ux%u)",
                 head, w, h);
        say(cb, line);
        return 0;
    }
    out->nativeCompared++;
    bool liveOk = true, quietOk = true;
    if (liveNot != NULL) {
        snprintf(lw, sizeof(lw), "not held to it (%s)", liveNot);
    } else {
        gateWords(lw, sizeof(lw), s->px, s_ref, w, h, &liveOk);
    }
    if (quietPx != NULL) {
        gateWords(qw, sizeof(qw), quietPx, s_ref, w, h, &quietOk);
    } else {
        snprintf(qw, sizeof(qw), "not compared");
    }
    char when[96];
    if (s->between) {
        snprintf(when, sizeof(when), "between ticks at alpha %.4f", (double)s->alpha);
    } else {
        snprintf(when, sizeof(when), "a tick's own");
    }
    rewriteWords(rw, sizeof(rw), s->next);
    snprintf(line, sizeof(line),
             "%sthe native draw against the reference path (the frame drawn again quietly with "
             "the native draw held for every command), the gate's numbers: the live picture "
             "(frame %u, stage %d, %s) %s; the native draw's quiet redraw %s; %s",
             head, s->number, s->stage, when, lw, qw, rw);
    say(cb, line);
    s_res.native = liveOk && quietOk ? ICO_LIVE_NATIVE_INSIDE
                   : quietOk         ? ICO_LIVE_NATIVE_LIVE_ONLY
                                     : ICO_LIVE_NATIVE_QUIET;
    if (liveOk && quietOk) {
        return 0;
    }
    out->nativeOutside++;
    if (cb && cb->picture && out->nativeSaved < ICO_LIVE_NATIVE_SAVES) {
        RdBenchPicSave sv;
        memset(&sv, 0, sizeof(sv));
        sv.frame = i + 1;
        sv.frames = i + 1;
        sv.kind = -1;
        sv.number = s->number;
        sv.key = ICO_LIVE_NATIVE_SAVE_KEY + out->nativeSaved;
        /* the live picture not held to the gate: the native quiet redraw's */
        const uint8_t *pic = liveNot != NULL ? quietPx : s->px;
        sv.name = liveNot != NULL
                      ? "the native draw's quiet redraw against the reference path's quiet "
                        "redraw (baseline.png the reference, variant.png the native draw's)"
                      : "the live picture (the native draw) against the reference path's quiet "
                        "redraw (baseline.png the reference, variant.png the live picture)";
        sv.repeat = 1;
        sv.ref = s_ref;
        sv.pic = pic;
        sv.w = w;
        sv.h = h;
        ico_bench_pic_diff(s_ref, pic, w, h, &sv.diff);
        sv.refHash = ico_bench_pic_hash(s_ref, (size_t)w * h * 4u);
        sv.picHash = ico_bench_pic_hash(pic, (size_t)w * h * 4u);
        sv.frameBytes = s->frameBytes;
        sv.frameLen = s->frameLen;
        cb->picture(cb->user, &sv);
        out->nativeSaved++;
    }
    if (quietOk) {
        snprintf(line, sizeof(line),
                 "%sthe native draw's bisect: not run: its quiet redraw holds the gate, so the "
                 "difference needs the live timing (the game's threads, the pictures in flight)",
                 head);
        say(cb, line);
        return 0;
    }
    out->nativeQuietOutside++;
    const int n = rd__native_frame_cmds(&b->f, NULL, 0);
    uint32_t *offs = n > 0 ? malloc((size_t)n * sizeof(uint32_t)) : NULL;
    if (offs == NULL) {
        snprintf(line, sizeof(line), "%sthe native draw's bisect: not run (%s)", head,
                 n > 0 ? "no memory" : "no command the native draw takes in the frame");
        say(cb, line);
        return 0;
    }
    const int nc = rd__native_frame_cmds(&b->f, offs, n); /* (each command once) */
    /* the half [lo, mid) alone native: outside the gate, the command is in
       it; else in [mid, hi) (confirmed alone at the end) */
    int lo = 0, hi = nc < n ? nc : n, redraws = 0;
    bool broken = false;
    while (hi - lo > 1 && redraws < ICO_LIVE_NATIVE_BISECT && !broken) {
        if ((stopped = stopNow(cfg, cb, t0)) != 0) {
            break;
        }
        const int mid = lo + (hi - lo) / 2;
        if (!quietHeld(b, offs + lo, mid - lo, s_bis, w, h)) {
            broken = true;
            break;
        }
        redraws++;
        RdNativeGate g;
        const bool holds = rd_native_gate(s_bis, s_ref, w, h, w * 4u, &g) && g.holds;
        if (!holds) {
            hi = mid;
        } else {
            lo = mid;
        }
    }
    bool one = true;
    RdNativeSeen seen;
    memset(&seen, 0, sizeof(seen));
    seen.kind = -1;
    if (!stopped && !broken) {
        rd__native_seen_reset();
        broken = !quietHeld(b, offs + lo, hi - lo, s_bis, w, h);
        rd__native_seen_get(&seen);
        redraws++;
    }
    if (stopped || broken) {
        snprintf(s_res.cmd, sizeof(s_res.cmd), "the bisect %s after %d redraws",
                 stopped ? "stopped" : "could not read a redraw", redraws);
        snprintf(line, sizeof(line), "%sthe native draw's bisect: %s after %d redraws", head,
                 stopped ? "stopped" : "a redraw could not be read", redraws);
        say(cb, line);
        free(offs);
        return stopped;
    }
    gateWords(cw, sizeof(cw), s_bis, s_ref, w, h, &one);
    char againWords[160];
    againWords[0] = '\0';
    if (hi - lo == 1) {
        (void)rd__native_cmd_words(&b->f, offs[lo], words, sizeof(words));
        /* its mesh among the next picture's rewrites (by name: a frame
           loaded from its dump has meshes of its own) */
        bool inPlace = false;
        const bool again =
            s->next != NULL && rd__arena_rewrites_name(s->next, cmdMesh(&b->f, offs[lo]), &inPlace);
        snprintf(againWords, sizeof(againWords),
                 "; its mesh written into the arena again by the next picture: %s",
                 s->next == NULL ? "not known"
                 : !again        ? "no"
                 : inPlace       ? "yes, in place over the range this picture drew from"
                                 : "yes, into a fresh range");
    } else {
        snprintf(words, sizeof(words),
                 "%d commands, from the %d-th of the frame's %d (the redraws' bound)", hi - lo,
                 lo + 1, nc);
    }
    formsWords(forms, sizeof(forms), seen.c36);
    snprintf(line, sizeof(line),
             "%sthe native draw's command: %s; drawn natively through %s (%s, %s), %u triangles "
             "in %u draws; alone native against the reference: %s%s (%d redraws of the frame, %d "
             "commands of it the native draw asks for)%s",
             head, words, seen.takes ? seen.vs : "nothing (refused)",
             rd__native_kind_name(seen.kind), forms, seen.tris, seen.takes, cw,
             one ? ": alone it holds the gate, so the difference needs more than one command" : "",
             redraws, nc, againWords);
    say(cb, line);
    out->nativeFound += !one && hi - lo == 1 ? 1 : 0;
    if (!one && hi - lo == 1) {
        s_res.native = ICO_LIVE_NATIVE_FOUND;
        snprintf(s_res.cmd, sizeof(s_res.cmd), "%s, drawn natively through %s", words,
                 seen.takes ? seen.vs : "nothing");
    } else {
        snprintf(s_res.cmd, sizeof(s_res.cmd), "%s", words);
    }
    free(offs);
    return 0;
}

static int liveOne(RdBenchFrame *b, int i, int n, const RdBenchLiveSample *s,
                   const RdBenchRunCfg *cfg, const RdBenchRunCb *cb, double t0, RdBenchLiveOut *out)
{
    static char line[2048];
    RdBenchVariant base;
    memset(&base, 0, sizeof(base));
    (void)rd_bench_apply(b, &base);
    uint32_t w = 0, h = 0, qw[ICO_LIVE_REDRAWS], qh[ICO_LIVE_REDRAWS];
    int verdict = ICO_LIVE_SAME, stopped = 0;
    IcoBenchPicDiff d;
    memset(&d, 0, sizeof(d));
    memset(qw, 0, sizeof(qw));
    memset(qh, 0, sizeof(qh));
    if (!rd_read_display_here(NULL, &w, &h) || w == 0 || h == 0 || !grow((size_t)w * h * 4u)) {
        verdict = ICO_LIVE_NOT_READ;
    }
    for (int q = 0; q < ICO_LIVE_REDRAWS && verdict == ICO_LIVE_SAME; q++) {
        if ((stopped = stopNow(cfg, cb, t0)) != 0) {
            return stopped;
        }
        if (!quiet(b, s_buf[q], &qw[q], &qh[q])) {
            verdict = ICO_LIVE_NOT_READ;
        }
    }
    const size_t bytes = (size_t)qw[1] * qh[1] * 4u;
    /* a held target read before the frame writes it: the quiet redraws all
       read the same bytes of it (none of them writes it), never the ones
       the live picture read, so they agree with each other and not with it
       (rd_bench.h rd_bench_held_read) */
    int heldList = -1;
    uint32_t heldCmd = 0;
    const uint32_t held = rd_bench_held_read(&b->f, &heldList, &heldCmd);
    if (s_restored && s_up.id) {
        const char *rw = NULL;
        const uint32_t done = rd_live_held_restore_status(&rw);
        if (rw != NULL || done < ICO_LIVE_REDRAWS) {
            snprintf(s_restoreText, sizeof(s_restoreText), "not written back: %s",
                     rw ? rw : "at fewer replays than its redraws");
            s_restoreWhy = s_restoreText;
            heldOff();
        }
    }
    if (verdict == ICO_LIVE_SAME) {
        if (qw[0] != qw[1] || qh[0] != qh[1] || memcmp(s_buf[0], s_buf[1], bytes) != 0) {
            verdict = ICO_LIVE_CARRIED;
        } else if (qw[2] != qw[1] || qh[2] != qh[1] || memcmp(s_buf[1], s_buf[2], bytes) != 0) {
            verdict = ICO_LIVE_UNSTEADY;
        } else if (qw[1] != s->w || qh[1] != s->h) {
            verdict = ICO_LIVE_SIZE;
        } else if (held != 0 && !s_restored) {
            verdict = ICO_LIVE_FROM_HELD;
        } else if (memcmp(s_buf[1], s->px, bytes) != 0) {
            verdict = ICO_LIVE_DIFFERS;
            ico_bench_pic_diff(s_buf[1], s->px, s->w, s->h, &d);
        }
    }
    (void)ico_live_verdict_line(line, sizeof(line), i + 1, n, s->number, s->stage, s->replay, s->w,
                                s->h, verdict, &d, qw[1], qh[1], s->flight);
    say(cb, line);
    s_res.verdict = verdict;
    s_res.d = d;
    if (s_restored && s->held != NULL && s->held->n > 0) {
        const RdLiveHeldEntry *e = &s->held->e[0];
        snprintf(line, sizeof(line),
                 "bench: live %d | written back before each quiet redraw: %d held target%s bytes "
                 "its picture read (%s %ux%u%s%s, %zu KB in all)%s",
                 i + 1, s->held->n, s->held->n == 1 ? "'s" : "s'", rd_live_held_name(e->slot), e->w,
                 e->h, e->alsoSlot != RD_LIVE_HELD_NONE ? ", and into " : "",
                 e->alsoSlot != RD_LIVE_HELD_NONE ? rd_live_held_name(e->alsoSlot) : "",
                 s->held->len >> 10,
                 s->heldFake == RD_BENCH_LIVE_HELD_FAKE_SKIP
                     ? " (the tests' fake: none written back)"
                     : "");
        say(cb, line);
    }
    if (verdict == ICO_LIVE_SAME) {
        out->compared++;
        out->same++;
        return nativeCheck(b, i, s, s_buf[1], NULL, cfg, cb, t0, out);
    }
    if (verdict == ICO_LIVE_FROM_HELD) {
        out->notCompared++;
        snprintf(line, sizeof(line),
                 "bench: live %d | the held target it reads: %s, at list %d command %u, before "
                 "any command of the frame writes it; its bytes not written back: %s",
                 i + 1, rd__target_name(held), heldList, heldCmd,
                 s_restoreWhy ? s_restoreWhy : "none kept");
        say(cb, line);
        /* its quiet redraws and the reference's read the same held bytes:
           the native draw is held to the gate on its quiet redraw alone */
        return nativeCheck(b, i, s, s_buf[1],
                           "it starts from a held target its dump does not carry", cfg, cb, t0,
                           out);
    }
    if (verdict != ICO_LIVE_DIFFERS) {
        out->notCompared++;
        if (verdict == ICO_LIVE_CARRIED) {
            /* the inputs it reads before writing them that were not
               written back: one of them is what the picture before left */
            char names[256];
            const int u =
                rd_live_held_unkept(&b->f, s_restored ? s->held : NULL, names, sizeof(names));
            snprintf(line, sizeof(line),
                     "bench: live %d | carried from the picture before, not kept: %s%s%s", i + 1,
                     u > 0 ? names
                           : "no target it reads before writing it (an input that is no "
                             "target's bytes)",
                     s_restoreWhy ? "; the held targets not written back: " : "",
                     s_restoreWhy ? s_restoreWhy : "");
            say(cb, line);
        }
        if (verdict == ICO_LIVE_CARRIED && rd_native_draw_on() && !rd__native_held()) {
            /* each redraw starts from what the one before it left (the
               aura's FEED128 holds the picture it drew, its bottom rows
               included): the reference's redraw and the native draw's
               start from different carried bytes, so no gate holds them */
            snprintf(line, sizeof(line),
                     "bench: live %d | the native draw against the reference path: not compared "
                     "(its picture depends on the picture before: each quiet redraw starts from "
                     "what the one before it left, so the reference's and the native draw's do "
                     "not start alike)",
                     i + 1);
            say(cb, line);
        }
        return 0;
    }
    out->compared++;
    out->differing++;
    if (cb && cb->picture && out->saved < ICO_LIVE_SAVES) {
        RdBenchPicSave sv;
        memset(&sv, 0, sizeof(sv));
        sv.frame = i + 1;
        sv.frames = n;
        sv.kind = -1; /* "a picture" */
        sv.number = s->number;
        sv.key = ICO_LIVE_SAVE_KEY + out->saved; /* under ICO_LIVE_NATIVE_SAVE_KEY's */
        sv.name = "the live picture (as play drew it) against its quiet redraw";
        sv.repeat = 1;
        sv.ref = s_buf[1];
        sv.pic = s->px;
        sv.w = s->w;
        sv.h = s->h;
        sv.diff = d;
        sv.refHash = ico_bench_pic_hash(s_buf[1], bytes);
        sv.picHash = ico_bench_pic_hash(s->px, bytes);
        sv.frameBytes = s->frameBytes;
        sv.frameLen = s->frameLen;
        cb->picture(cb->user, &sv);
        out->saved++;
    }
    const int stopped2 = whyCondition(b, i, s, cfg, cb, t0);
    if (stopped2) {
        return stopped2;
    }
    const int stopped3 = nativeCheck(b, i, s, s_buf[1], NULL, cfg, cb, t0, out);
    if (stopped3) {
        return stopped3;
    }
    /* where and the draw's inputs (rd_bench_why.h): the quiet baseline
       against the condition that gave the live picture; with none, the live
       run's passes were not kept, so there is nothing to compare them with */
    char head[64];
    snprintf(head, sizeof(head), "bench: live %d | ", i + 1);
    if (s_cond == -1) {
        snprintf(line, sizeof(line),
                 "%swhere: not looked for: no quiet condition gives the live picture, and only "
                 "the live picture's DISPLAY was kept (not its passes) to compare a quiet redraw's "
                 "passes with; its box above is where the picture differs",
                 head);
        say(cb, line);
        return 0;
    }
    static RdWhyResult res;
    const RdWhyRun a = {NULL, "the quiet redraw"};
    const RdWhyRun bb = {s_cond >= 1 ? &s_var[s_cond] : NULL,
                         s_cond >= 1 ? s_var[s_cond].name : "the frame right behind itself"};
    /* its own budget (rd_bench_why.h RD_WHY_CEIL_MS), not what is left of
       the check's: a why cut short gives no answer; the check's cap then
       stops the pictures after it */
    const int st = rd_bench_why_steps(b, head, &a, &bb, s_cond == -2, RD_WHY_CEIL_MS, cb, &res);
    if (res.where[0]) {
        say(cb, res.where);
    }
    if (res.inputs[0]) {
        say(cb, res.inputs);
    }
    return st;
}

int rd_bench_live_run(const RdBenchLiveSample *s, int n, const char *tmpPath,
                      const RdFrame *toolFrame, const struct IcoLiveCover *cover,
                      const RdBenchRunCfg *cfg, const RdBenchRunCb *cb, RdBenchLiveOut *out)
{
    static RdBenchFrame b;
    static char text[2048];
    memset(out, 0, sizeof(*out));
    if (n <= 0) {
        return 0;
    }
    const double t0 = rd__now_ms();
    RdBenchRunCfg c;
    memset(&c, 0, sizeof(c));
    if (cfg) {
        c = *cfg;
    }
    if (!(c.startMs > 0.0)) {
        c.startMs = t0; /* the cap from here */
    }
    cfg = &c;
    snprintf(text, sizeof(text),
             "bench: live check: %d picture%s kept in play, each drawn again quietly (the threads "
             "idle, the GPU drained) and compared with the picture as play drew it (the DISPLAY "
             "target the present scales); at most %.0f s",
             n, n == 1 ? "" : "s", ICO_LIVE_CAP_MS / 1000.0);
    say(cb, text);
    int stopped = 0, flickVerdicts = 0;
    for (int i = 0; i < n && !stopped; i++) {
        if (cb && cb->status) {
            snprintf(text, sizeof(text), "Checking the pictures of play: %d of %d", i + 1, n);
            cb->status(cb->user, text);
        }
        const bool loaded = toolFrame
                                ? rd_bench_frame_adopt(&b, toolFrame)
                                : rd_bench_frame_load(&b, s[i].frameBytes, s[i].frameLen, tmpPath);
        if (!loaded) {
            char line[1024];
            (void)ico_live_verdict_line(line, sizeof(line), i + 1, n, s[i].number, s[i].stage,
                                        s[i].replay, s[i].w, s[i].h, ICO_LIVE_NOT_LOADED, NULL, 0,
                                        0, s[i].flight);
            say(cb, line);
            out->notCompared++;
            continue;
        }
        b.f.number = RD_BENCH_NUMBER_BASE + s[i].number;
        s_cond = -1;
        const int before = out->compared + out->notCompared;
        memset(&s_res, 0, sizeof(s_res));
        s_res.verdict = ICO_LIVE_NOT_READ;
        heldOn(&b, &s[i]);
        stopped = liveOne(&b, i, n, &s[i], cfg, cb, t0, out);
        heldOff();
        if (s[i].flick != NULL && out->compared + out->notCompared > before) {
            /* the flicker event's verdict: its picture's quiet redraw, the
               native draw against the reference, the command */
            (void)ico_live_flick_verdict_line(text, sizeof(text), i + 1, s[i].flick, s_res.verdict,
                                              &s_res.d, s_res.native, s_res.cmd);
            say(cb, text);
            flickVerdicts += s_res.verdict == ICO_LIVE_SAME || s_res.verdict == ICO_LIVE_DIFFERS ||
                             s_res.native != ICO_LIVE_NATIVE_OFF;
        }
        rd_bench_switches_restore();
        (void)rd_bench_mask(&b.f, b.orig, b.cls, 0, 0);
        rd_bench_frame_free(&b);
        /* one stopped before its verdict is not checked */
        out->checked = i + (!stopped || out->compared + out->notCompared > before ? 1 : 0);
    }
    if (!stopped) {
        out->checked = n;
    }
    int at = snprintf(text, sizeof(text),
                      "bench: live check: %s: %d of %d compared (%d the same, %d differing), %d "
                      "not compared, %d differences saved",
                      rd_bench_stop_words(stopped), out->compared, n, out->same, out->differing,
                      out->notCompared, out->saved);
    if (cover != NULL && at > 0 && (size_t)at < sizeof(text)) {
        /* the stages (bench_live.h ico_live_cover_text), the run's order */
        int stage[ICO_LIVE_HELD];
        const int m = n < ICO_LIVE_HELD ? n : ICO_LIVE_HELD;
        for (int i = 0; i < m; i++) {
            stage[i] = s[i].stage;
        }
        at += ico_live_cover_text(text + at, sizeof(text) - (size_t)at, cover, stage, m,
                                  out->checked, ICO_LIVE_HELD, rd_bench_stop_words(stopped));
    }
    if (s_flickSeen >= 0 && at > 0 && (size_t)at < sizeof(text)) {
        /* the flicker watch's events against those with a verdict */
        (void)ico_live_flick_done_text(text + at, sizeof(text) - (size_t)at, s_flickSeen,
                                       s_flickKept, flickVerdicts);
    }
    s_flickSeen = -1;
    say(cb, text);
    if (out->nativeCompared > 0) {
        snprintf(text, sizeof(text),
                 "bench: live check: the native draw against the reference path: %d pictures "
                 "held to the gate, %d outside it (%d of them in the quiet redraw too, %d with "
                 "the command found), %d saved",
                 out->nativeCompared, out->nativeOutside, out->nativeQuietOutside, out->nativeFound,
                 out->nativeSaved);
        say(cb, text);
    }
    out->stopped = stopped;
    return stopped;
}

/* ------------------------------------------- rd_replay_tool --live-check */

typedef struct ToolLive {
    const char *dir, *dump;
    int saved;
} ToolLive;

static void toolLine(void *user, const char *text)
{
    (void)user;
    printf("%s\n", text);
}

static void toolPicture(void *user, const RdBenchPicSave *s)
{
    ToolLive *t = user;
    char quietPath[1024], livePath[1024];
    /* the native draw's check: the reference picture and the live one */
    const bool native = s->key >= ICO_LIVE_NATIVE_SAVE_KEY;
    snprintf(quietPath, sizeof(quietPath), "%s/%s-f%d-%s.png", t->dir, native ? "native" : "live",
             s->frame, native ? "reference" : "quiet");
    snprintf(livePath, sizeof(livePath), "%s/%s-f%d-live.png", t->dir, native ? "native" : "live",
             s->frame);

    const bool ok = rd_write_png(quietPath, s->ref, s->w, s->h, s->w * 4u, 0) &&
                    rd_write_png(livePath, s->pic, s->w, s->h, s->w * 4u, 0);
    t->saved += ok;
    printf("bench: live %d | the %sdifference saved: %s: %s and %s, the frame %s (box "
           "%u,%u-%u,%u, %llu pixels)\n",
           s->frame, native ? "native draw's " : "", ok ? "written" : "NOT written", quietPath,
           livePath, t->dump ? t->dump : "?", s->diff.x0, s->diff.y0, s->diff.x1, s->diff.y1,
           (unsigned long long)s->diff.pixels);
}

/* the tests' held sequence (rd_bench_live.h rd_bench_live_tool) */
enum { TOOL_HELD_NONE, TOOL_HELD_HELD, TOOL_HELD_CARRIED };

enum { TOOL_FAKE_NONE, TOOL_FAKE_SKIP, TOOL_FAKE_WRONG };

static int toolHeldMode(int *fake)
{
    const char *e = getenv("ICO_RD_LIVE_HELD");
    *fake = TOOL_FAKE_NONE;
    if (!e || !e[0]) {
        return TOOL_HELD_NONE;
    }
    const int mode = strncmp(e, "held", 4) == 0      ? TOOL_HELD_HELD
                     : strncmp(e, "carried", 7) == 0 ? TOOL_HELD_CARRIED
                                                     : TOOL_HELD_NONE;
    const char *dash = strchr(e, '-');
    *fake = dash && strcmp(dash, "-skip") == 0    ? TOOL_FAKE_SKIP
            : dash && strcmp(dash, "-wrong") == 0 ? TOOL_FAKE_WRONG
                                                  : TOOL_FAKE_NONE;
    return mode;
}

/* RDC_COPY of all of from (FEED128's size) into to at GS (dx, dy), at the
   head of list l (as rd_interp.c feedback inserts it) or at its end */
static bool toolCopyAt(RdFrame *f, int l, bool atEnd, uint32_t from, uint32_t to, int32_t dx,
                       int32_t dy)
{
    const RdTargetRec *t = rd__target_rec(rd_target(RD_TARGET_FEED128).id);
    if (!t || !t->live) {
        return false;
    }
    RdCopyRec r;
    memset(&r, 0, sizeof(r));
    r.dstX = dx;
    r.dstY = dy;
    r.w = t->w;
    r.h = t->h;
    const uint32_t off = rd__frame_payload(f, &r, sizeof(r));
    RdCmdList *cl = &f->lists[l];
    RdCmd *c = realloc(cl->cmds, (size_t)(cl->count + 1u) * sizeof(RdCmd));
    if (!c) {
        return false;
    }
    const uint32_t at = atEnd ? cl->count : 0u;
    memmove(c + at + 1, c + at, (size_t)(cl->count - at) * sizeof(RdCmd));
    memset(&c[at], 0, sizeof(c[at]));
    c[at].type = RDC_COPY;
    c[at].u[0] = from;
    c[at].u[1] = to;
    c[at].u[2] = off;
    cl->cmds = c;
    cl->count++;
    cl->cap = cl->count;
    return true;
}

/* least posts back to back, then more, one at a time and at most 24 in all,
   until the armed picture is there: a picture is passed over where its
   replay made a pipeline (rd__live_pic_record), and its bytes come from a
   thread that may end after the last post's collect on a loaded machine.
   false: a post failed */
static bool toolPosts(RdBenchFrame *b, int least)
{
    for (int j = 0; j < 24; j++) {
        if (j >= least && rd_live_pic_finish()) {
            return true;
        }
        if (!rd_bench_post(b)) {
            rd_bench_settle();
            return false;
        }
    }
    (void)rd_live_pic_finish();
    return true;
}

/* the live picture of the next post (and three after it at least, so its
   slot is recycled and read): its pixels, NULL none */
static uint8_t *toolPicture2(RdBenchFrame *b, uint32_t *w, uint32_t *h)
{
    RdLivePic q;
    (void)rd_live_pic_arm();
    if (!toolPosts(b, 4) || !rd_live_pic_take(&q)) {
        rd_live_pic_cancel();
        return NULL;
    }
    free(q.frameBytes);
    free(q.held.bytes);
    *w = q.w;
    *h = q.h;
    return q.px;
}

/* pattern P1 (inv false) or P2 (P1's RGB inverted), GS alpha 1.0 */
static void toolFill(uint8_t *dst, uint32_t w, uint32_t h, bool inv)
{
    for (uint32_t y = 0; y < h; y++) {
        for (uint32_t x = 0; x < w; x++) {
            uint8_t *q = dst + ((size_t)y * w + x) * 4u;
            for (uint32_t k = 0; k < 3; k++) {
                const uint8_t v = (uint8_t)((x * 5u + y * 11u + k * 85u) & 0xFFu);
                q[k] = inv ? (uint8_t)(255u - v) : v;
            }
            q[3] = 0x80;
        }
    }
}

/* one entry of slot's size filled with P1 or P2; false without memory or
   the target */
static bool toolPattern(RdLiveHeld *h, uint32_t slot, bool inv)
{
    const RdTargetRec *t = rd__target_rec(rd_live_held_id(slot));
    if (!t || !t->live) {
        return false;
    }
    memset(h, 0, sizeof(*h));
    h->n = 1;
    h->e[0].slot = slot;
    h->e[0].alsoSlot = RD_LIVE_HELD_NONE;
    h->e[0].w = t->tw;
    h->e[0].h = t->th;
    h->len = ((size_t)t->tw * t->th * 4u + 255u) & ~(size_t)255u;
    h->bytes = malloc(h->len);
    if (!h->bytes) {
        return false;
    }
    memset(h->bytes, 0, h->len);
    toolFill(h->bytes, t->tw, t->th, inv);
    return true;
}

/* the pattern written into its target at the head of each post while on */
static RhiBuffer toolWriteOn(const RdLiveHeld *h)
{
    rd_bench_settle();
    RhiBuffer up = rhi_create_buffer(
        &(RhiBufferDesc){h->len, RHI_BUF_COPY_SRC, RHI_MEM_UPLOAD, "rd live held test"});
    uint8_t *m = up.id ? rhi_map_buffer(up) : NULL;
    if (m) {
        memcpy(m, h->bytes, h->len);
        rhi_unmap_buffer(up);
        rd_live_held_restore_on(up, h);
    }
    return up;
}

static void toolWriteOff(RhiBuffer up)
{
    rd_bench_settle();
    rd_live_held_restore_off();
    if (up.id) {
        rhi_destroy_buffer(up);
    }
}

/* the live picture taken (if any) claimed for the watch's jump, and the
   watch's resolved records said; *have the claimed picture */
static void toolFlickPoll(RdLivePic *kept, RdFlickRec *rec, bool *have)
{
    static char words[1024];
    RdLivePic q;
    if (rd_live_pic_take(&q)) {
        RdFlickRec r;
        if (!*have && rd_live_flick_claim(q.replay, &r)) {
            *kept = q;
            *rec = r;
            *have = true;
        } else {
            free(q.px);
            free(q.frameBytes);
            free(q.held.bytes);
        }
    }
    RdFlickRec r;
    while (rd_live_flick_poll(&r)) {
        if (r.evNo != 0) {
            (void)rd_live_flick_words(words, sizeof(words), &r);
            printf("bench: live check: flicker watch: %s\n", words);
        }
    }
}

/* the tests' flicker sequence (rd_bench_live.h rd_bench_live_tool) */
static int toolFlick(RdFrame *f, const char *dir, const char *dump, int faultKind)
{
    /* 1 the fault in RD_BENCH_LIVE_FLICK_COUNT pictures, 2 in the first of
       them alone (a lone picture: flick_watch.h's lone picture's rule), 3 in
       every other picture of RD_BENCH_LIVE_FLICK_FIRST to
       RD_BENCH_LIVE_FLICK_ALT_LAST (two pictures shown in turn), 4 none with
       the watch's read panned RD_BENCH_LIVE_FLICK_PAN pixels a picture (a
       camera turning steadily, rd_live_flick_test_pan) */
    const bool fault = faultKind != 0 && faultKind != 4;
    static RdBenchFrame b;
    static char words[1024], text[1024];
    if (!rd_bench_frame_adopt(&b, f)) {
        printf("bench: live check: the frame could not be prepared (no memory)\n");
        return 1;
    }
    if (!rd_live_flick_on()) {
        printf("bench: live check: the tests' flicker sequence: the watch is not offered here\n");
        rd_bench_frame_free(&b);
        return 1;
    }
    rd_live_flick_play(-1, 0, true);
    rd_live_flick_room(ICO_FLICK_HELD);
    const uint32_t n0 = b.f.number;
    const uint32_t first = n0 + RD_BENCH_LIVE_FLICK_FIRST,
                   last = faultKind == 2 ? first : first + RD_BENCH_LIVE_FLICK_COUNT - 1u;
    if (fault && faultKind != 3) {
        rd__native_fault_frames(RD_BENCH_LIVE_FLICK_TRIS, first, last);
    }
    rd_live_flick_test_pan(faultKind == 4 ? RD_BENCH_LIVE_FLICK_PAN : 0);
    printf("bench: live check: the tests' flicker sequence: frame %u posted %d times back to back "
           "as frames %u to %u%s\n",
           n0, RD_BENCH_LIVE_FLICK_POSTS, n0 + 1u, n0 + (uint32_t)RD_BENCH_LIVE_FLICK_POSTS,
           fault ? "; the native draw's fault (a native draw of 64 triangles or more draws "
                   "nothing) in some of them"
                 : "; no fault");
    if (faultKind == 3) {
        printf("bench: live check: the tests' flicker sequence: the fault in every other frame "
               "of %u to %u (pictures %d, %d, ... %d): two pictures shown in turn\n",
               first, n0 + RD_BENCH_LIVE_FLICK_ALT_LAST, RD_BENCH_LIVE_FLICK_FIRST,
               RD_BENCH_LIVE_FLICK_FIRST + 2, RD_BENCH_LIVE_FLICK_ALT_LAST);
    } else if (faultKind == 4) {
        printf("bench: live check: the tests' flicker sequence: the watch's read panned %d "
               "pixels a picture (a camera turning steadily)\n",
               RD_BENCH_LIVE_FLICK_PAN);
    } else if (fault) {
        printf("bench: live check: the tests' flicker sequence: the fault in frames %u to %u "
               "(pictures %d to %d), and in the quiet redraws of a picture of them\n",
               first, last, RD_BENCH_LIVE_FLICK_FIRST,
               RD_BENCH_LIVE_FLICK_FIRST + (int)(last - first));
    }
    const double t0 = rd__now_ms();
    RdLivePic p;
    memset(&p, 0, sizeof(p));
    RdFlickRec rec;
    memset(&rec, 0, sizeof(rec));
    bool have = false, ok = true;
    for (int j = 1; j <= RD_BENCH_LIVE_FLICK_POSTS && ok; j++) {
        b.f.number = n0 + (uint32_t)j;
        if (faultKind == 3) {
            /* the fault in this picture alone, or in none (frame n0 is never
               posted) */
            const bool on = j >= RD_BENCH_LIVE_FLICK_FIRST && j <= RD_BENCH_LIVE_FLICK_ALT_LAST &&
                            (j - RD_BENCH_LIVE_FLICK_FIRST) % 2 == 0;
            rd__native_fault_frames(RD_BENCH_LIVE_FLICK_TRIS, on ? b.f.number : n0,
                                    on ? b.f.number : n0);
        }
        ok = rd_bench_post(&b);
        rd_bench_settle(); /* each picture recorded before the next is posted */
        toolFlickPoll(&p, &rec, &have);
    }
    rd_bench_settle();
    toolFlickPoll(&p, &rec, &have);
    rd_live_flick_test_pan(0);
    b.f.number = n0;
    rd_bench_frame_free(&b);
    IcoFlickCounts c;
    rd_live_flick_counts(&c);
    (void)ico_flick_ten_text(text, sizeof(text), &c, (rd__now_ms() - t0) / 1000.0);
    printf("bench: live check: %s\n", text);
    {
        /* the lone pictures (flick_watch.h): each of the first a line, the counts */
        IcoFlickLoneCounts lc;
        while (rd_live_flick_lone_poll(words, sizeof(words))) {
            printf("bench: live check: flicker watch: %s\n", words);
        }
        rd_live_flick_lone_counts(&lc);
        (void)ico_flick_lone_ten_text(text, sizeof(text), &lc, (rd__now_ms() - t0) / 1000.0);
        printf("bench: live check: %s\n", text);
    }
    rd_live_pic_cancel();
    int rc = ok && c.pictures > 0 ? 0 : 1;
    RdFlickRec now;
    if (have && rd_live_flick_find(rec.id, &now)) {
        rec = now;
    }
    if (have && rec.evNo != 0 && rd_live_flick_in_jump(&rec)) {
        (void)rd_live_flick_words(words, sizeof(words), &rec);
        RdBenchLiveSample smp;
        memset(&smp, 0, sizeof(smp));
        smp.number = p.frame;
        smp.replay = p.replay;
        smp.stage = -1;
        smp.px = p.px;
        smp.w = p.w;
        smp.h = p.h;
        smp.flight = "not followed (the tests' flicker sequence)";
        smp.next = p.nextKnown ? &p.next : NULL;
        smp.held = &p.held;
        smp.flick = words;
        printf("bench: live check: the picture of frame %u kept for flicker event %u: replay %u, "
               "%ux%u\n",
               p.frame, rec.evNo, p.replay, p.w, p.h);
        RdBenchRunCfg cfg;
        memset(&cfg, 0, sizeof(cfg));
        cfg.startMs = rd__now_ms();
        ToolLive t = {dir, dump, 0};
        RdBenchRunCb cb = {NULL, NULL, toolLine, NULL, &t, toolPicture, NULL};
        RdBenchLiveOut out;
        rd_bench_live_flick((int)c.events, 1);
        (void)rd_bench_live_run(&smp, 1, NULL, f, NULL, &cfg, &cb, &out);
        rc = out.stopped == RD_BENCH_DONE ? rc : 1;
    } else if (have) {
        printf("bench: live check: the picture of frame %u taken for a flicker jump was let go "
               "(not in an event's jump)\n",
               p.frame);
    }
    if (fault) {
        rd__native_fault_frames(0u, 0u, 0u);
    }
    rd_live_flick_off();
    free(p.px);
    free(p.frameBytes);
    free(p.held.bytes);
    return rc;
}

/* the live picture taken (if any) claimed for a cut, and the watches'
   resolved records said (the cut watch's every window); *have the claimed
   picture */
static void toolCutPoll(RdLivePic *kept, RdFlickRec *rec, bool *have)
{
    static char words[2048];
    RdLivePic q;
    if (rd_live_pic_take(&q)) {
        RdFlickRec r;
        if (rd_live_flick_claim(q.replay, &r) && r.cut && !*have) {
            *kept = q;
            *rec = r;
            *have = true;
        } else {
            free(q.px);
            free(q.frameBytes);
            free(q.held.bytes);
        }
    }
    RdFlickRec r;
    while (rd_live_flick_poll(&r)) {
        if (r.cut) {
            (void)rd_live_cut_words(words, sizeof(words), &r);
            printf("bench: live check: cut watch: %s\n", words);
        } else if (r.evNo != 0) {
            (void)rd_live_flick_words(words, sizeof(words), &r);
            printf("bench: live check: flicker watch: %s\n", words);
        }
    }
}

/* the pair's dump read whole (the caller frees it); NULL none */
static void *toolReadAll(const char *path, size_t *len)
{
    FILE *fp = fopen(path, "rb");
    if (fp == NULL) {
        return NULL;
    }
    void *buf = NULL;
    long n = -1;
    if (fseek(fp, 0, SEEK_END) == 0) {
        n = ftell(fp);
    }
    if (n > 0 && fseek(fp, 0, SEEK_SET) == 0) {
        buf = malloc((size_t)n);
        if (buf != NULL && fread(buf, 1, (size_t)n, fp) != (size_t)n) {
            free(buf);
            buf = NULL;
        }
    }
    fclose(fp);
    *len = buf != NULL ? (size_t)n : 0u;
    return buf;
}

/* the tests' cut sequence (rd_bench_live.h rd_bench_live_tool) */
static int toolCut(RdFrame *f, const char *dir, const char *dump, const char *mode)
{
    static RdBenchFrame a, b;
    static char words[2048], text[2048];
    const bool fault = strcmp(mode, "fault") == 0, bisect = strcmp(mode, "bisect") == 0;
    /* wait: the bisect on without the tests' word, the fault in the second
       cut alone (the pair's frame back to the tool's: the tool's frame
       redraws the whole of DISPLAY, the pair's 4:3 frame not its outer
       columns, where a cleared quarter stays): it starts after that window
       under none */
    const bool wait = strcmp(mode, "wait") == 0;
    const char *pair = getenv("ICO_RD_LIVE_CUT_PAIR");
    size_t pairLen = 0;
    void *pairBytes = pair != NULL && pair[0] != '\0' ? toolReadAll(pair, &pairLen) : NULL;
    char tmp[1024];
    snprintf(tmp, sizeof(tmp), "%s/cut-pair.rddump", dir);
    if (pairBytes == NULL || !rd_bench_frame_adopt(&a, f)) {
        printf("bench: live check: the tests' cut sequence: no pair to cut to "
               "(ICO_RD_LIVE_CUT_PAIR %s)\n",
               pair ? pair : "unset");
        free(pairBytes);
        return 1;
    }
    if (!rd_bench_frame_load(&b, pairBytes, pairLen, tmp)) {
        printf("bench: live check: the tests' cut sequence: the pair %s could not be loaded\n",
               pair);
        rd_bench_frame_free(&a);
        free(pairBytes);
        return 1;
    }
    if (!rd_live_flick_on()) {
        printf("bench: live check: the tests' cut sequence: the watch is not offered here\n");
        rd_bench_frame_free(&b);
        rd_bench_frame_free(&a);
        free(pairBytes);
        return 1;
    }
    rd_live_flick_play(-1, 1, true);
    rd_live_flick_room(ICO_FLICK_HELD);
    rd_live_cut_bisect(bisect || wait);
    if (bisect) {
        rd_live_cut_bisect_start(); /* the tests' word: no wait for an event under none */
    }
    if (fault || bisect || wait) {
        rd_live_cut_fault(RD_BENCH_LIVE_CUT_FAULT_PICS, bisect ? RD_CUT_SW_SHARE : -1,
                          fault  ? 1
                          : wait ? 2
                                 : 0);
    }
    const int shots = bisect || wait ? RD_BENCH_LIVE_CUT_BISECT_SHOTS : RD_BENCH_LIVE_CUT_SHOTS;
    /* the shots that begin with a cut: every one after the first; with the
       fault the last alone (the pair's frame back to the tool's, whose
       quiet redraws reproduce it: rd_flick_ab's frame), its picture armed
       with no arm before it */
    const int markFrom = fault ? shots - 1 : 1;
    printf("bench: live check: the tests' cut sequence: %d shots of %d posts back to back, the "
           "tool's frame and the pair's in turn (%s), a cut at the first post of shot %d%s; %s\n",
           shots, RD_BENCH_LIVE_CUT_POSTS, pair, markFrom + 1, markFrom + 1 < shots ? " on" : "",
           fault    ? "the planted side fault (DISPLAY's right quarter magenta) in the cut's "
                      "first 3 pictures"
           : bisect ? "the bisect on, the planted side fault in the first 3 pictures of each "
                      "cut drawn under its second switch alone"
           : wait   ? "the bisect on and waiting for an event under none, the planted side "
                      "fault in the second cut's first 3 pictures"
                    : "no fault");
    const uint32_t n0 = a.f.number;
    uint32_t num = n0;
    RdLivePic p;
    memset(&p, 0, sizeof(p));
    RdFlickRec rec;
    memset(&rec, 0, sizeof(rec));
    bool have = false, ok = true;
    for (int s = 0; s < shots && ok; s++) {
        RdBenchFrame *fr = s % 2 ? &b : &a;
        for (int j = 0; j < RD_BENCH_LIVE_CUT_POSTS && ok; j++) {
            if (j == 0 && s >= markFrom) {
                rd_live_cut_mark();
            }
            fr->f.number = ++num;
            ok = rd_bench_post(fr);
            rd_bench_settle(); /* each picture recorded before the next is posted */
            toolCutPoll(&p, &rec, &have);
        }
    }
    rd_bench_settle();
    toolCutPoll(&p, &rec, &have);
    a.f.number = n0;
    rd_bench_frame_free(&b);
    rd_bench_frame_free(&a);
    IcoCutCounts c;
    rd_live_cut_counts(&c);
    const char *names[ICO_CUTW_SWITCHES];
    for (int i = 0; i < ICO_CUTW_SWITCHES; i++) {
        names[i] = rd_live_cut_switch_words(i);
    }
    (void)ico_cutw_counts_text(text, sizeof(text), &c, names);
    uint32_t startNo = 0;
    const int bs = rd_live_cut_bisect_state(&startNo);
    printf("bench: live check: cut watch: the sequence: %s; the bisect %s %u\n", text,
           bs == 0   ? "off, cut"
           : bs == 1 ? "not started, cut"
                     : "started after cut",
           startNo);
    IcoFlickCounts fc;
    rd_live_flick_counts(&fc);
    (void)ico_flick_ten_text(text, sizeof(text), &fc, 0.0);
    printf("bench: live check: %s\n", text);
    rd_live_cut_bisect(false); /* every switch put back before the check */
    rd_live_pic_cancel();
    int rc = ok && c.windows > 0 ? 0 : 1;
    RdFlickRec now;
    if (have && rd_live_flick_find(rec.id, &now)) {
        rec = now;
    }
    if (have && rd_live_flick_in_jump(&rec)) {
        (void)rd_live_cut_words(words, sizeof(words), &rec);
        RdBenchLiveSample smp;
        memset(&smp, 0, sizeof(smp));
        smp.frameBytes =
            p.frame > n0 && ((p.frame - n0 - 1u) / RD_BENCH_LIVE_CUT_POSTS) % 2u ? pairBytes : NULL;
        smp.frameLen = smp.frameBytes != NULL ? pairLen : 0u;
        smp.number = p.frame;
        smp.replay = p.replay;
        smp.stage = -1;
        smp.px = p.px;
        smp.w = p.w;
        smp.h = p.h;
        smp.flight = "not followed (the tests' cut sequence)";
        smp.next = p.nextKnown ? &p.next : NULL;
        smp.held = &p.held;
        smp.flick = words;
        printf(
            "bench: live check: the picture of frame %u kept for cut %u: replay %u, %ux%u (%s)\n",
            p.frame, rec.cutNo, p.replay, p.w, p.h,
            smp.frameBytes != NULL ? "the pair's frame" : "the tool's frame");
        RdBenchRunCfg cfg;
        memset(&cfg, 0, sizeof(cfg));
        cfg.startMs = rd__now_ms();
        ToolLive t = {dir, smp.frameBytes != NULL ? pair : dump, 0};
        RdBenchRunCb cb = {NULL, NULL, toolLine, NULL, &t, toolPicture, NULL};
        RdBenchLiveOut out;
        snprintf(tmp, sizeof(tmp), "%s/cut-check.rddump", dir);
        (void)rd_bench_live_run(&smp, 1, tmp, smp.frameBytes != NULL ? NULL : f, NULL, &cfg, &cb,
                                &out);
        rc = out.stopped == RD_BENCH_DONE ? rc : 1;
    } else if (have) {
        printf("bench: live check: the picture of frame %u taken for cut %u was let go (not in "
               "an event's pictures)\n",
               p.frame, rec.cutNo);
    }
    rd_live_cut_fault(0, -1, 0);
    rd_live_flick_off();
    free(p.px);
    free(p.frameBytes);
    free(p.held.bytes);
    free(pairBytes);
    return rc;
}

int rd_bench_live_tool(RdFrame *f, const char *dir, const char *dump)
{
    static RdBenchFrame b;
    char flight[512];
    if (!f || !dir) {
        return 1;
    }
    s_toolNoCap = true;
    const char *cut = getenv("ICO_RD_LIVE_CUT");
    if (cut != NULL && cut[0] != '\0') {
        return toolCut(f, dir, dump, cut);
    }
    const char *flick = getenv("ICO_RD_LIVE_FLICK");
    if (flick != NULL && flick[0] != '\0') {
        return toolFlick(f, dir, dump,
                         strcmp(flick, "fault") == 0  ? 1
                         : strcmp(flick, "lone") == 0 ? 2
                         : strcmp(flick, "alt") == 0  ? 3
                         : strcmp(flick, "pan") == 0  ? 4
                                                      : 0);
    }
    int fake = TOOL_FAKE_NONE;
    const int mode = toolHeldMode(&fake);
    const uint32_t feed = rd_target(RD_TARGET_FEED128).id,
                   feedHeld = rd_target(RD_TARGET_FEED_HELD).id;
    RdLiveHeld p1, p2;
    memset(&p1, 0, sizeof(p1));
    memset(&p2, 0, sizeof(p2));
    if (mode != TOOL_HELD_NONE) {
        /* the pattern's target: what the frame reads at its head */
        const uint32_t into = mode == TOOL_HELD_HELD ? RD_TARGET_FEED_HELD : RD_TARGET_FEED128;
        /* the tick's head copy, and FEED_HELD shown: copied into DISPLAY at
           GS (100, 100) after the reduction (list 12's end), unresampled
           (rd_replay_wrap.inc doCopy), so the presented picture holds its texels */
        const bool copied =
            (mode == TOOL_HELD_HELD ? toolCopyAt(f, 0, false, feedHeld, feed, 0, 0)
                                    : toolCopyAt(f, 0, false, feed, feedHeld, 0, 0)) &&
            toolCopyAt(f, 12, true, feedHeld, rd_target(RD_TARGET_DISPLAY).id, 100, 100);
        if (!copied || !toolPattern(&p1, into, false) || !toolPattern(&p2, into, true)) {
            printf("bench: live check: the tests' held sequence could not be set up\n");
            free(p1.bytes);
            free(p2.bytes);
            return 1;
        }
        printf("bench: live check: the tests' held sequence: list 0 begins %s, list 12 ends with "
               "FEED_HELD copied into DISPLAY at GS 100,100; P1 written into %s (%ux%u) before "
               "the posts, P2 (P1 inverted) after the picture%s\n",
               mode == TOOL_HELD_HELD ? "FEED_HELD -> FEED128 (a later present)"
                                      : "FEED128 -> FEED_HELD (the tick's first present)",
               rd_live_held_name(into), p1.e[0].w, p1.e[0].h,
               fake == TOOL_FAKE_SKIP    ? "; the fake: none written back at the check"
               : fake == TOOL_FAKE_WRONG ? "; the fake: P2 (another sample's) written back"
                                         : "");
    }
    if (!rd_bench_frame_adopt(&b, f)) {
        printf("bench: live check: the frame could not be prepared (no memory)\n");
        free(p1.bytes);
        free(p2.bytes);
        return 1;
    }
    const RhiBuffer w1 = mode != TOOL_HELD_NONE ? toolWriteOn(&p1) : (RhiBuffer){0};
    /* as play posts its pictures: back to back, the threads on; the frame's
       own number (not a bench replay's) */
    (void)rd_live_pic_arm();
    const bool ok = toolPosts(&b, 6);
    if (mode != TOOL_HELD_NONE) {
        toolWriteOff(w1);
    }
    RdLivePic p;
    const bool took = ok && rd_live_pic_take(&p);
    if (took && mode != TOOL_HELD_NONE) {
        /* play's next tick: the target holds other bytes at the check.  The
           dependence first: the picture drawn with P2 there against the
           live one (P1), so the sequence can never pass without reaching
           the picture */
        const RhiBuffer w2 = toolWriteOn(&p2);
        uint32_t w2w = 0, w2h = 0;
        uint8_t *px2 = toolPicture2(&b, &w2w, &w2h);
        toolWriteOff(w2);
        unsigned long long differ = 0;
        if (px2 && w2w == p.w && w2h == p.h) {
            for (size_t k = 0; k < (size_t)p.w * p.h; k++) {
                differ += memcmp(px2 + k * 4u, p.px + k * 4u, 4) != 0;
            }
            printf("bench: live check: the tests' held sequence: the picture with P2 in the held "
                   "input against the live one with P1: %llu pixels differ\n",
                   differ);
        } else {
            printf("bench: live check: the tests' held sequence: the picture with P2 could not "
                   "be taken\n");
        }
        free(px2);
    }
    rd_bench_frame_free(&b);
    if (!took) {
        unsigned passed = 0;
        const char *why = rd_live_pic_passed(&passed);
        printf("bench: live check: no live picture was taken (%u passed over%s%s)\n", passed,
               passed ? "; the last: " : "", passed ? why : "");
        rd_live_pic_cancel();
        free(p1.bytes);
        free(p2.bytes);
        return 1;
    }
    IcoLiveFlight fl;
    memset(&fl, 0, sizeof(fl));
    fl.known = p.overlapKnown;
    fl.beforeAtRecord = p.ov.beforeAtRecord;
    fl.beforeAtSubmit = p.ov.beforeAtSubmit;
    for (int k = 0; k < 3; k++) {
        fl.writes[k] = p.ov.writes[k];
        fl.over[k] = p.ov.over[k];
        fl.bytes[k] = p.ov.bytes[k];
        fl.gapMs[k] = p.ov.gapMs[k];
    }
    fl.uploadKB = p.uploadBytes / 1024u;
    fl.wideScopes = p.wideScopes;
    (void)ico_live_flight_text(flight, sizeof(flight), &fl);
    printf("bench: live check: the picture of frame %u taken as play drew it: replay %u, %ux%u, "
           "read %u pictures later (%.1f ms after its record), %.2f ms copying it out%s\n",
           p.frame, p.replay, p.w, p.h, p.recycles, p.afterMs, p.copyMs,
           p.fake ? " (the tests' fake: a 16x16 block inverted at a third of its width and height)"
                  : "");
    RdBenchLiveSample smp;
    memset(&smp, 0, sizeof(smp));
    smp.number = p.frame;
    smp.replay = p.replay;
    smp.stage = -1;
    smp.px = p.px;
    smp.w = p.w;
    smp.h = p.h;
    smp.flight = flight;
    smp.next = p.nextKnown ? &p.next : NULL;
    smp.held = &p.held;
    if (p.held.why != NULL) {
        printf("bench: live check: its held targets' bytes not kept: %s\n", p.held.why);
    } else if (p.held.n > 0) {
        printf("bench: live check: held targets' bytes kept with the picture: %d (%s %ux%u, %zu "
               "KB), copied out in %.3f ms\n",
               p.held.n, rd_live_held_name(p.held.e[0].slot), p.held.e[0].w, p.held.e[0].h,
               p.held.len >> 10, p.held.copyMs);
    }
    RdLiveHeld wrong;
    memset(&wrong, 0, sizeof(wrong));
    if (fake == TOOL_FAKE_SKIP) {
        smp.heldFake = RD_BENCH_LIVE_HELD_FAKE_SKIP;
    } else if (fake == TOOL_FAKE_WRONG && p.held.why == NULL && p.held.n > 0) {
        /* another sample's bytes: P2 in this picture's kept layout */
        wrong = p.held;
        wrong.bytes = malloc(wrong.len);
        if (wrong.bytes) {
            memset(wrong.bytes, 0, wrong.len);
            for (int k = 0; k < wrong.n; k++) {
                toolFill(wrong.bytes + wrong.e[k].offset, wrong.e[k].w, wrong.e[k].h, true);
            }
            smp.held = &wrong;
        }
    }
    RdBenchRunCfg cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.startMs = rd__now_ms();
    ToolLive t = {dir, dump, 0};
    RdBenchRunCb cb = {NULL, NULL, toolLine, NULL, &t, toolPicture, NULL};
    RdBenchLiveOut out;
    (void)rd_bench_live_run(&smp, 1, NULL, f, NULL, &cfg, &cb, &out);
    free(p.px);
    free(p.frameBytes);
    free(p.held.bytes);
    free(wrong.bytes);
    free(p1.bytes);
    free(p2.bytes);
    return out.compared + out.notCompared > 0 && out.stopped == RD_BENCH_DONE ? 0 : 1;
}
