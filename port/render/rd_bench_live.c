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
#include "rd_bench.h"
#include "rd_bench_why.h"
#include "rd_live_pic.h"
#include "rd_png.h"
#include "rd_why_fake.h"

/* the quiet redraws' pictures (ICO_LIVE_REDRAWS) and the why's */
static uint8_t *s_buf[ICO_LIVE_REDRAWS + 1];
static size_t s_cap;
/* the condition whose quiet redraw is the live picture, by the why (the
   steps after it compare the two runs): its variant, -2 the frame posted
   behind a picture still on the GPU, -1 none */
static int s_cond;

static bool grow(size_t need)
{
    if (need <= s_cap) {
        return true;
    }
    for (int i = 0; i <= ICO_LIVE_REDRAWS; i++) {
        uint8_t *p = realloc(s_buf[i], need);
        if (!p) {
            return false;
        }
        s_buf[i] = p;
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

static int stopNow(const RdBenchRunCfg *cfg, const RdBenchRunCb *cb, double t0)
{
    if (!g_rd.hasDevice || rhi_device_lost()) {
        return RD_BENCH_LOST;
    }
    const double now = rd__now_ms();
    if ((cfg && cfg->capMs > 0.0 && now - cfg->startMs > cfg->capMs) ||
        now - t0 > ICO_LIVE_CAP_MS) {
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
    return rd_read_display(dst, w, h);
}

/* the frame posted twice back to back (the second submitted while the
   first may still be on the GPU, as play posts them), the second read */
static bool behind(RdBenchFrame *b, uint8_t *dst, uint32_t *w, uint32_t *h)
{
    if (!idle() || !rd_bench_post(b) || !rd_bench_post(b)) {
        return false;
    }
    rd_bench_settle();
    return rd_read_display(dst, w, h);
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
    static char line[2048];
    int stopped = 0, tried = 0, whole = 0, wholeAt = -1, part = 0;
    const int nv = rd_bench_variants_of(b, RD_BENCH_SET_CANDIDATES, v, ICO_BENCH_VARIANTS);
    size_t at = (size_t)snprintf(line, sizeof(line),
                                 "bench: live %d | why (which condition gives the live picture, %d "
                                 "rounds each): ",
                                 i + 1, ICO_LIVE_WHY_ROUNDS);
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
        if (at < sizeof(line)) {
            at += (size_t)snprintf(
                line + at, sizeof(line) - at, "%s%s: %d of %d the live picture",
                tried > 1 ? "; " : "",
                back ? "posted right behind a picture still on the GPU" : v[f].name, k, r);
        }
    }
    RdBenchVariant base;
    memset(&base, 0, sizeof(base));
    (void)rd_bench_apply(b, &base);
    s_cond = whole == 1 ? wholeAt : -1;
    if (at < sizeof(line)) {
        if (tried == 0) {
            snprintf(line + at, sizeof(line) - at, "no condition could be tried");
        } else if (whole == 1) {
            snprintf(line + at, sizeof(line) - at,
                     "; the condition: %s (its quiet redraw is the live picture)",
                     wholeAt == -2 ? "posted right behind a picture still on the GPU"
                                   : v[wholeAt].name);
        } else if (whole > 1) {
            snprintf(line + at, sizeof(line) - at,
                     "; %d conditions each give the live picture: no single one", whole);
        } else if (part > 0) {
            snprintf(line + at, sizeof(line) - at,
                     "; a condition gives it in some rounds only: an intermittent one");
        } else {
            snprintf(line + at, sizeof(line) - at,
                     "; none of them gives the live picture: the difference needs the live timing "
                     "(the game's threads, a new frame's uploads, the pictures between ticks), "
                     "which a quiet redraw does not have");
        }
    }
    say(cb, line);
    return stopped;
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
    if (!rd_read_display(NULL, &w, &h) || w == 0 || h == 0 || !grow((size_t)w * h * 4u)) {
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
    if (verdict == ICO_LIVE_SAME) {
        if (qw[0] != qw[1] || qh[0] != qh[1] || memcmp(s_buf[0], s_buf[1], bytes) != 0) {
            verdict = ICO_LIVE_CARRIED;
        } else if (qw[2] != qw[1] || qh[2] != qh[1] || memcmp(s_buf[1], s_buf[2], bytes) != 0) {
            verdict = ICO_LIVE_UNSTEADY;
        } else if (qw[1] != s->w || qh[1] != s->h) {
            verdict = ICO_LIVE_SIZE;
        } else if (memcmp(s_buf[1], s->px, bytes) != 0) {
            verdict = ICO_LIVE_DIFFERS;
            ico_bench_pic_diff(s_buf[1], s->px, s->w, s->h, &d);
        }
    }
    (void)ico_live_verdict_line(line, sizeof(line), i + 1, n, s->number, s->stage, s->replay, s->w,
                                s->h, verdict, &d, qw[1], qh[1], s->flight);
    say(cb, line);
    if (verdict == ICO_LIVE_SAME) {
        out->compared++;
        out->same++;
        return 0;
    }
    if (verdict != ICO_LIVE_DIFFERS) {
        out->notCompared++;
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
        sv.key = ICO_LIVE_SAVE_KEY + i;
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
                      const RdFrame *toolFrame, const RdBenchRunCfg *cfg, const RdBenchRunCb *cb,
                      RdBenchLiveOut *out)
{
    static RdBenchFrame b;
    char text[256];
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
    int stopped = 0;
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
        stopped = liveOne(&b, i, n, &s[i], cfg, cb, t0, out);
        rd_bench_switches_restore();
        (void)rd_bench_mask(&b.f, b.orig, b.cls, 0, 0);
        rd_bench_frame_free(&b);
    }
    snprintf(text, sizeof(text),
             "bench: live check: %s: %d of %d compared (%d the same, %d differing), %d not "
             "compared, %d differences saved",
             rd_bench_stop_words(stopped), out->compared, n, out->same, out->differing,
             out->notCompared, out->saved);
    say(cb, text);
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
    snprintf(quietPath, sizeof(quietPath), "%s/live-f%d-quiet.png", t->dir, s->frame);
    snprintf(livePath, sizeof(livePath), "%s/live-f%d-live.png", t->dir, s->frame);
    const bool ok = rd_write_png(quietPath, s->ref, s->w, s->h, s->w * 4u, 0) &&
                    rd_write_png(livePath, s->pic, s->w, s->h, s->w * 4u, 0);
    t->saved += ok;
    printf("bench: live %d | the difference saved: %s: %s and %s, the frame %s (box %u,%u-%u,%u, "
           "%llu pixels)\n",
           s->frame, ok ? "written" : "NOT written", quietPath, livePath, t->dump ? t->dump : "?",
           s->diff.x0, s->diff.y0, s->diff.x1, s->diff.y1, (unsigned long long)s->diff.pixels);
}

int rd_bench_live_tool(const RdFrame *f, const char *dir, const char *dump)
{
    static RdBenchFrame b;
    char flight[512];
    if (!f || !dir) {
        return 1;
    }
    if (!rd_bench_frame_adopt(&b, f)) {
        printf("bench: live check: the frame could not be prepared (no memory)\n");
        return 1;
    }
    /* as play posts its pictures: back to back, the threads on; the frame's
       own number (not a bench replay's) */
    (void)rd_live_pic_arm();
    bool ok = true;
    for (int j = 0; j < 6 && ok; j++) {
        ok = rd_bench_post(&b);
    }
    rd_bench_settle();
    rd_bench_frame_free(&b);
    RdLivePic p;
    if (!ok || !rd_live_pic_take(&p)) {
        unsigned passed = 0;
        const char *why = rd_live_pic_passed(&passed);
        printf("bench: live check: no live picture was taken (%u passed over%s%s)\n", passed,
               passed ? "; the last: " : "", passed ? why : "");
        rd_live_pic_cancel();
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
    RdBenchRunCfg cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.startMs = rd__now_ms();
    ToolLive t = {dir, dump, 0};
    RdBenchRunCb cb = {NULL, NULL, toolLine, NULL, &t, toolPicture};
    RdBenchLiveOut out;
    (void)rd_bench_live_run(&smp, 1, NULL, f, &cfg, &cb, &out);
    free(p.px);
    return out.compared + out.notCompared > 0 && out.stopped == RD_BENCH_DONE ? 0 : 1;
}
