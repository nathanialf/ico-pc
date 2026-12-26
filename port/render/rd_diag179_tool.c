/*
 * port/render/rd_diag179_tool.c
 *
 * Issue 179's test build on the host (rd_diag179_tool.h): rd_replay_tool
 * --diag179 SPEC in a build of ICO_DIAG179_HOST_TEST alone (the root
 * CMakeLists.txt: never a package).  The specs:
 *   step:<id>[:<lo>:<hi>]  one step of the run (diag179_plan.c's table) over
 *                          the loaded frame through the bench's one-switch
 *                          set, as the phone runs it, with the proof its
 *                          switch was in force (the state read between the
 *                          replays) and, for a compaction sub-step, the
 *                          draws it compacted against the filter's count
 *                          made here from the planned draws alone
 *   live:<n>               n replays with one picture on the GPU at a time
 *                          turned off and on every 10 (rd_bench_live_one,
 *                          the threads drained each time)
 *   crumbs                 the breadcrumbs armed: the words against the pass
 *                          ring, then a faked loss (rhi__test_lost_fake) and
 *                          the words read after it
 *   seq:<dir>              one process start of the whole run from
 *                          <dir>/progress.txt (diag179_seq_env made its
 *                          start and set its part's settings): the part's
 *                          steps over the loaded frame as the kept frame,
 *                          the journey and the live phase as the host can
 *                          run them (below), the planted faults of
 *                          ICO_D179_PLANT ("<id>=loss|kill|differ,...")
 * Every line starts "diag179 tool: " (seq: "diag179 seq: ").
 */
#if ICO_DIAG179
#include "rd_diag179_tool.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "../platform/diag179_plan.h"
#include "../platform/host_fs.h"
#include "rd_ab_run.h"
#include "rd_bench.h"
#include "rd_bench_run.h"
#include "rd_internal.h"
#include "rd_passring.h"
#include "rd_submit_thread.h"
#include "rhi_native.h"

/* -------------------------------------------------- the state's proof */

static const char *s_plant; /* the planted fault for the step running ("loss", ...) */
static int s_planted, s_polls;

static int poll(void *user)
{
    (void)user;
    s_polls++;
    if (s_plant && strcmp(s_plant, "noforce") == 0) {
        /* the planted force that does not take: undone before every replay */
        rd__ab_bench_force(-1);
    }
    if (s_plant && strcmp(s_plant, "loss") == 0 && !s_planted && s_polls >= 4) {
        s_planted = 1;
        printf("diag179 tool: the planted loss: the device taken as lost (rhi__test_lost_fake)\n");
        rhi__test_lost_fake(true);
    }
    return 0;
}

static void line(void *user, const char *text)
{
    (void)user;
    printf("%s\n", text);
}

typedef struct Sum {
    int n, variants;
    int compared, differing;
    double baseMs, varMs;
    int picRan;
    uint64_t refHash;
    RdBenchFrameSum last;
    IcoD179Res res;
} Sum;

static Sum s_sum;
static int s_sumStep = -1;
static RdBenchD179Watch s_watched; /* the last step's switch, as read between its replays */
static uint32_t s_takes;           /* the last compaction step's draws compacted a replay */

static void summary(void *user, const RdBenchFrameSum *fs)
{
    (void)user;
    const int v = fs->nVariants > 1 ? 1 : 0;
    s_sum.n++;
    s_sum.variants = fs->nVariants;
    s_sum.compared += fs->tally[v].compared;
    s_sum.differing += fs->tally[v].differing;
    s_sum.baseMs = fs->res[0].pic.median;
    s_sum.varMs = fs->res[v].pic.median;
    s_sum.picRan = fs->picRan;
    s_sum.refHash = fs->refHash;
    rd_bench_d179_res(fs, s_sumStep, 0, &s_sum.res);
}

/* the compaction's count made here from the planned draws alone (not
   ico_d179_cmp_take's code): the draws of the kind, and those the filter
   takes */
static uint32_t expected(const IcoD179CmpFilter *f, const uint32_t *fv, const uint8_t *l0,
                         const uint32_t *place, uint32_t half, uint32_t n, uint32_t *ofKind)
{
    uint32_t kind = 0;
    for (uint32_t i = 0; i < n; i++) {
        int is = 0;
        switch (f->kind) {
        case ICO_D179_CMP_ONE:
        case ICO_D179_CMP_ALIGNED:
            is = fv[i] % 4u == 0u;
            break;
        case ICO_D179_CMP_UNALIGNED:
            is = fv[i] % 4u != 0u;
            break;
        case ICO_D179_CMP_LIST0:
            is = l0[i] != 0;
            break;
        case ICO_D179_CMP_OTHER:
            is = l0[i] == 0;
            break;
        case ICO_D179_CMP_LOW:
            is = half == 0u || place[i] < half;
            break;
        case ICO_D179_CMP_HIGH:
            is = half != 0u && place[i] >= half;
            break;
        default:
            is = 1;
            break;
        }
        kind += is != 0;
    }
    *ofKind = kind;
    if (f->kind == ICO_D179_CMP_ONE) {
        return kind > 0 ? 1u : 0u;
    }
    if (f->kind == ICO_D179_CMP_NONE) {
        return 0; /* every call planned, none drawn from its list */
    }
    if (kind <= f->lo) {
        return 0;
    }
    const uint32_t hi = f->hi < kind ? f->hi : kind;
    return hi - f->lo;
}

/* one step over the frame (b loaded or adopted); the bench's stop */
static int runStep(RdBenchFrame *b, int step, const IcoD179CmpFilter *flt, int differ)
{
    const IcoD179Step *st = &ico_d179_steps(NULL)[step];
    const int cmp = st->kind == ICO_D179_K_CMP;
    int sw = cmp ? ICO_D179_SW_COMPACT : differ ? ICO_D179_SW_WHY_FAKE : st->sw;
#if ICO_DIAG179_DRYLOSS
    if (st->sw >= ICO_D179_SW_DRY_FAKE && st->sw <= ICO_D179_SW_DRY_KILL) {
        sw = ICO_D179_SW_NONE; /* the dry run: the baseline replayed, the fault planted */
    }
#endif
    s_polls = 0;
    {
        char drop[400];
        (void)rd_bench_d179_subject_frame(sw, drop, sizeof(drop)); /* the step's start */
    }
    if (cmp) {
        rd_bench_cmp_filter(flt);
    }
    if (rd_bench_one_set(sw, st->exact || differ, st->words) != 0) {
        printf("diag179 tool: step %s: this build has no such switch\n", st->id);
        return RD_BENCH_FAILED;
    }
    RdBenchRunCfg cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.w = 1;
    cfg.k = 3;
    cfg.rounds = 1;
    cfg.every = ICO_BENCH_EVERY;
    cfg.frameBudgetMs = 0.0;
    cfg.capMs = 600000.0;
    cfg.startMs = rd__now_ms();
    cfg.presentMode = "the host tool's";
    cfg.set = RD_BENCH_SET_ONE;
    cfg.picRounds = st->exact || differ ? ICO_BENCH_PIC_ROUNDS_LEAST : 0;
    cfg.picBudgetMs = 0.0;
    RdBenchRunCb cb = {poll, NULL, line, NULL, NULL, NULL, NULL};
    RdBenchRunOut out;
    memset(&s_sum, 0, sizeof(s_sum));
    s_sumStep = step;
    rd_bench_run_summary_set(summary, NULL);
    rd_bench_d179_watch(sw);
    const int stop = rd_bench_run_frame(b, 1, 1, ICO_D179_KIND_OTHER, &cfg, &cb, &out);
    rd_bench_run_summary_set(NULL, NULL);
    rd_bench_d179_watched(&s_watched);
    printf("diag179 tool: step %s: %s; variants %d (%s), pictures compared %d, differing %d, "
           "the base %.2f ms, with it %.2f ms; the switch in force at %d of %d replays\n",
           st->id, rd_bench_stop_words(stop), s_sum.variants,
           s_sum.variants > 1 ? "the switch applies here" : "the switch does not apply here",
           s_sum.compared, s_sum.differing, s_sum.baseMs, s_sum.varMs, s_watched.inForce,
           s_watched.polls);
    if (st->sw >= ICO_D179_SW_AB_ZERO && st->sw <= ICO_D179_SW_AB_ONEPASS && !cmp) {
        char sub[640];
        (void)rd_bench_d179_subject_text(st->sw, sub, sizeof(sub));
        printf("diag179 tool: step %s: the subject changed something in %u replays\n", st->id,
               (unsigned)s_watched.used);
        printf("diag179 tool: step %s: its run line after the step: %s\n", st->id, sub);
        if (rd_bench_d179_subject_frame(st->sw, sub, sizeof(sub)) >= 0) {
            printf("diag179 tool: step %s: the fixture: %s\n", st->id, sub);
        }
    }
    if (cmp) {
        static uint32_t fv[4096], place[4096];
        static uint8_t l0[4096];
        uint32_t takes = 0, ofKind = 0, half = 0;
        char names[8][24];
        int nn = 0;
        const uint32_t n = rd_bench_cmp_last(fv, l0, place, 4096, &takes, &half);
        const uint32_t want = expected(flt, fv, l0, place, half, n, &ofKind);
        s_takes = takes;
        const uint32_t most = rd_bench_cmp_most(names, 8, &nn);
        printf("diag179 tool: compaction %s [%u, %u): planned %u, of the kind %u, compacted %u "
               "(the most in a replay %u), expected %u: %s\n",
               ico_d179_cmp_words(flt->kind), (unsigned)flt->lo,
               flt->hi == UINT32_MAX ? 0xFFFFFFFFu : (unsigned)flt->hi, (unsigned)n,
               (unsigned)ofKind, (unsigned)takes, (unsigned)most, (unsigned)want,
               takes == want ? "the filter's set" : "NOT the filter's set");
        printf("diag179 tool: compaction state %d (0 runs, 1 turned itself off, 2 not on)\n",
               rd_bench_cmp_state());
        rd_bench_cmp_filter(NULL);
    }
    return stop;
}

static int parseFilter(const char *spec, int step, IcoD179CmpFilter *f)
{
    f->kind = ico_d179_steps(NULL)[step].sw;
    f->lo = 0;
    f->hi = UINT32_MAX;
    const char *a = strchr(spec, ':');
    if (a) {
        unsigned lo = 0, hi = 0;
        if (sscanf(a + 1, "%u:%u", &lo, &hi) == 2 && hi > lo) {
            f->lo = lo;
            f->hi = hi;
        } else {
            return -1;
        }
    }
    return 0;
}

/* --------------------------------------------------------- the specs */

void rd_diag179_tool_prestart(const char *spec)
{
    if (spec && strncmp(spec, "live:", 5) == 0) {
        /* one at a time from the start (the tests' seam), so the run can
           turn it off and on again */
        rd__submit_test_one_at_a_time(1);
    }
}

static int toolStep(const RdFrame *f, const char *spec)
{
    char id[64];
    snprintf(id, sizeof(id), "%s", spec);
    char *c = strchr(id, ':');
    if (c) {
        *c = '\0';
    }
    const int step = ico_d179_step_index(id);
    if (step < 0) {
        printf("diag179 tool: no step %s\n", id);
        return 1;
    }
    IcoD179CmpFilter flt;
    if (parseFilter(spec + strlen(id), step, &flt) != 0) {
        printf("diag179 tool: bad range in %s\n", spec);
        return 1;
    }
    static RdBenchFrame b;
    if (!rd_bench_frame_adopt(&b, f)) {
        printf("diag179 tool: the frame could not be taken\n");
        return 1;
    }
    const int stop = runStep(&b, step, &flt, 0);
    rd_bench_frame_free(&b);
    return stop == RD_BENCH_DONE ? 0 : 1;
}

static int toolLive(const RdFrame *f, int n)
{
    static RdBenchFrame b;
    if (!rd_bench_frame_adopt(&b, f)) {
        return 1;
    }
    int on = 0, off = 0, toggles = 0, posted = 0, presented = 0, popped = 0;
    int twoOpen = 0, twoHeld = 0, oneHeld = 0, oneOpen = 0, start = -2, back = -2;
    start = rd_bench_live_ahead_open();
    const double t0 = rd__now_ms();
    for (int i = 0; i < n; i++) {
        if (i % 10 == 0) {
            const int want = (i / 10) % 2 == 0 ? 0 : 1;
            const int got = rd_bench_live_one(want);
            toggles++;
            const int now = rd_thread_submit_one_at_a_time() ? 1 : 0;
            on += now == 1;
            off += now == 0;
            if (got >= 0 && now != got) {
                printf("diag179 tool: live: asked %d, given %d, in force %d\n", want, got, now);
            }
            /* the ahead order: open in the two-at-a-time form (the
               release's own, its verdict deciding), held with one at a time */
            const int open = rd_bench_live_ahead_open();
            twoOpen += now == 0 && open == 1;
            twoHeld += now == 0 && open == 0;
            oneHeld += now == 1 && open == 0;
            oneOpen += now == 1 && open == 1;
        }
        if (!rd_bench_post(&b)) {
            break;
        }
        posted++;
        RdPerfRecord r;
        while (rd_perf_pop(&r)) {
            popped++;
            presented += r.presented != 0;
        }
    }
    rd_bench_settle();
    (void)rd_bench_live_one(-1);
    back = rd_bench_live_ahead_open();
    {
        char words[200];
        rd_bench_live_ahead_words(words, sizeof(words));
        printf("diag179 tool: live: the ahead order: open at %d of the two-at-a-time toggles "
               "(held at %d), held at %d of the one-at-a-time toggles (open at %d); at the start "
               "%d, after %d (the start's own again); %s\n",
               twoOpen, twoHeld, oneHeld, oneOpen, start, back, words);
    }
    RdPerfRecord r;
    while (rd_perf_pop(&r)) {
        popped++;
        presented += r.presented != 0;
    }
    rd_bench_frame_free(&b);
    printf("diag179 tool: live: %d pictures posted of %d, %d records (%d presented), %d toggles: "
           "one at a time in force at %d, not at %d; %.1f s, no deadlock\n",
           posted, n, popped, presented, toggles, on, off, (rd__now_ms() - t0) / 1000.0);
    return posted == n ? 0 : 1;
}

static int toolCrumbs(const RdFrame *f)
{
    static RdBenchFrame b;
    if (!rd_bench_frame_adopt(&b, f)) {
        return 1;
    }
    const int armed = rhi_vk_crumb_arm(1);
    const uint32_t fills0 = rhi_vk_crumb_fills();
    int ok = armed == 1;
    for (int i = 0; i < 2 && ok; i++) {
        ok = rd_bench_post(&b);
    }
    rd_bench_settle();
    rhi_wait_idle();
    uint64_t began = 0, ended = 0;
    (void)rhi_vk_crumb_read(&began, &ended);
    uint64_t lastPass = 0;
    for (uint32_t i = 0; i < rd_passring_count(); i++) {
        const RdPassRec *e = rd_passring_get(i);
        if (e && (e->kind == RD_PASSK_PASS || e->kind == RD_PASSK_PRESENT)) {
            lastPass = e->seq; /* the entries the backend begins a render pass for */
        }
    }
    const uint32_t fills = rhi_vk_crumb_fills() - fills0;
    printf("diag179 tool: crumbs: armed %d, %u fills recorded, began #%llu ended #%llu, the pass "
           "ring's last render pass or present #%llu: %s\n",
           armed, (unsigned)fills, (unsigned long long)began, (unsigned long long)ended,
           (unsigned long long)lastPass,
           fills > 0 && (uint32_t)began == (uint32_t)lastPass &&
                   (uint32_t)ended == (uint32_t)lastPass
               ? "the words name the last pass"
               : "the words do NOT name the last pass");
    /* a faked loss: the read after it (the fake stops no GPU work, so the
       last pass begun and finished are the same; a real loss leaves them
       apart) */
    rhi__test_lost_fake(true);
    const int posted = rd_bench_post(&b);
    char words[1024];
    rd_bench_d179_crumbs(words, sizeof(words));
    printf("diag179 tool: crumbs: after the faked loss (a post %s): %s\n",
           posted ? "went through" : "refused", words);
    rhi__test_lost_fake(false);
    (void)rhi_vk_crumb_arm(0);
    rd_bench_frame_free(&b);
    return ok && fills > 0 ? 0 : 1;
}

/* ------------------------------------------------------------ the run */

static IcoD179Progress s_p;
static char s_dir[1024];

static void seqSave(void)
{
    char path[1100], tmp[1100];
    static char buf[256u * 1024u];
    snprintf(path, sizeof(path), "%s/progress.txt", s_dir);
    snprintf(tmp, sizeof(tmp), "%s/progress.tmp", s_dir);
    const size_t n = ico_d179_write(&s_p, buf, sizeof(buf));
    FILE *f = ico_fopen(tmp, "wb");
    if (f) {
        fwrite(buf, 1, n < sizeof(buf) ? n : sizeof(buf) - 1, f);
        (void)ico_fsync(f);
        fclose(f);
        (void)ico_rename_replace(tmp, path);
    }
    /* the answers so far beside it at every save, as the window's (a start
       that dies has lost only the step in flight, named in them) */
    snprintf(path, sizeof(path), "%s/diag179-results.txt", s_dir);
    snprintf(tmp, sizeof(tmp), "%s/diag179-results.tmp", s_dir);
    const size_t rn = ico_d179_summary(&s_p, buf, sizeof(buf));
    f = ico_fopen(tmp, "wb");
    if (f) {
        fwrite(buf, 1, rn < sizeof(buf) ? rn : sizeof(buf) - 1, f);
        (void)ico_fsync(f);
        fclose(f);
        (void)ico_rename_replace(tmp, path);
    }
}

/* the planted fault for step id (ICO_D179_PLANT "<id>=loss,<id>=kill"), NULL none */
static const char *planted(const char *id)
{
    static char kind[16];
    const char *e = getenv("ICO_D179_PLANT");
    const size_t n = strlen(id);
    for (const char *p = e; p && *p;) {
        if (strncmp(p, id, n) == 0 && p[n] == '=') {
            snprintf(kind, sizeof(kind), "%.*s", (int)strcspn(p + n + 1, ","), p + n + 1);
            return kind;
        }
        p = strchr(p, ',');
        p = p ? p + 1 : NULL;
    }
    return NULL;
}

/* a record into the live sums: the host has no window, so a replay's end
   (its start and its whole time) stands for its present */
static void hostAdd(IcoD179Live *l, const RdPerfRecord *r)
{
    const double end = r->presentEndMs > 0.0 ? r->presentEndMs : r->startMs + r->totalMs;
    ico_d179_live_add(l, 1, end, r->gpuValid, r->gpuMs, r->interpolated, 0, 0, 0, 0);
}

static void liveStep(RdBenchFrame *b, int step)
{
    const IcoD179Step *st = &ico_d179_steps(NULL)[step];
    IcoD179Live l;
    ico_d179_live_reset(&l);
    const int one = st->sw != ICO_D179_LIVE_ORIG_TWO && st->sw != ICO_D179_LIVE_FREE_TWO;
    (void)rd_bench_live_one(one);
    for (int i = 0; i < 20; i++) {
        if (!rd_bench_post(b)) {
            break;
        }
        RdPerfRecord r;
        while (rd_perf_pop(&r)) {
            hostAdd(&l, &r);
        }
    }
    rd_bench_settle();
    RdPerfRecord r;
    while (rd_perf_pop(&r)) {
        hostAdd(&l, &r);
    }
    (void)rd_bench_live_one(-1);
    IcoD179LiveRes lr;
    memset(&lr, 0, sizeof(lr));
    lr.step = (uint8_t)step;
    ico_d179_live_finish(&l, &lr);
    snprintf(lr.extra, sizeof(lr.extra), "the host: replay ends, no present, rate or size set");
    ico_d179_live_keep(&s_p, &lr);
    char text[ICO_D179_NOTE];
    (void)ico_d179_live_text(&lr, text, sizeof(text));
    ico_d179_end(&s_p, step, ICO_D179_DONE, text, 0.0, 0);
}

/* the run's end, as the window's share_zip: the answers written (every
   way the run ends comes here: diag179_plan.h ico_d179_finish) */
static int seqResults(const char *dir)
{
    char path[1100];
    static char res[256u * 1024u];
    ico_d179_finish(&s_p);
    ico_d179_mark_ended(&s_p);
    seqSave();
    const size_t rn = ico_d179_summary(&s_p, res, sizeof(res));
    snprintf(path, sizeof(path), "%s/diag179-results.txt", dir);
    FILE *o = ico_fopen(path, "wb");
    if (o) {
        fwrite(res, 1, rn < sizeof(res) ? rn : sizeof(res) - 1, o);
        fclose(o);
    }
    printf("diag179 seq: finished (the results written: %s)\n", o ? "yes" : "no");
    return 0;
}

static int toolSeq(const RdFrame *f, const char *dir)
{
    char path[1100];
    static char text[256u * 1024u];
    snprintf(s_dir, sizeof(s_dir), "%s", dir);
    snprintf(path, sizeof(path), "%s/progress.txt", dir);
    FILE *in = fopen(path, "rb");
    const size_t n = in ? fread(text, 1, sizeof(text) - 1, in) : 0;
    if (in) {
        fclose(in);
    }
    text[n] = '\0';
    if (ico_d179_parse(&s_p, text, "host test") != 0) {
        printf("diag179 seq: no progress file (diag179_seq_env makes the start)\n");
        return 1;
    }
    /* the part the start chose (its start step in flight), as the window
       takes it from ico_d179_start: a part whose only step is its start
       (G4) has no other step open */
    const int g = ico_d179_group_running(&s_p);
    if (g < 0 || s_p.finished) {
        return seqResults(dir);
    }
    static RdBenchFrame b;
    if (!rd_bench_frame_adopt(&b, f)) {
        return 1;
    }
    /* the part's start: the renderer is up */
    const int st0 = ico_d179_group_start(g);
    if (st0 >= 0 && s_p.state[st0] == ICO_D179_RUNNING) {
        ico_d179_end(&s_p, st0, ICO_D179_DONE, "started (the host)", 0.0, 0);
    }
    for (;;) {
        const int step = ico_d179_step_pick(&s_p, g);
        if (step < 0) {
            break;
        }
        const IcoD179Step *st = &ico_d179_steps(NULL)[step];
        s_plant = planted(st->id);
        s_planted = 0;
        if (st->kind == ICO_D179_K_JOURNEY) {
            /* the host plays no opening: the loaded frame is the kept one */
            if (s_p.nFrames == 0) {
                s_p.nFrames = 1;
                memset(&s_p.frame[0], 0, sizeof(s_p.frame[0]));
                s_p.frame[0].kind = ICO_D179_KIND_OTHER + 6;
                s_p.frame[0].number = f->number;
                snprintf(s_p.frame[0].file, sizeof(s_p.frame[0].file), "fixture");
            }
            ico_d179_end(&s_p, step, ICO_D179_DONE,
                         "on the host: the fixture taken as the kept picture", 0.0, 0);
            seqSave();
            continue;
        }
        if (st->kind == ICO_D179_K_LIVE) {
            liveStep(&b, step);
            seqSave();
            continue;
        }
        IcoD179CmpFilter flt;
        flt.kind = st->sw;
        flt.lo = 0;
        flt.hi = UINT32_MAX;
        if (s_p.cmpSet[step]) {
            flt = s_p.cmp[step];
        }
        if (st->kind == ICO_D179_K_CMP && rd_bench_cmp_state() != 0) {
            ico_d179_end(&s_p, step, ICO_D179_NA, "not run: the compaction is not on in this start",
                         0.0, 0);
            seqSave();
            continue;
        }
        {
            char verdict[512], note[ICO_D179_NOTE * 3];
            if (rd_bench_d179_not_here(st->sw, verdict, sizeof(verdict))) {
                ico_d179_end(&s_p, step, ICO_D179_NA, verdict, 0.0, 0);
                seqSave();
                printf("diag179 seq: step %s: %s\n", st->id, verdict);
                continue;
            }
            if (rd_bench_d179_refused(st->sw, verdict, sizeof(verdict))) {
                snprintf(note, sizeof(note), "not run: refused by its start-up test: %s", verdict);
                ico_d179_end(&s_p, step, ICO_D179_NA, note, 0.0, 0);
                seqSave();
                printf("diag179 seq: step %s: %s\n", st->id, note);
                continue;
            }
        }
        ico_d179_begin(&s_p, step, "the fixture, the step's replays");
        seqSave();
        if (s_plant && strcmp(s_plant, "kill") == 0) {
            printf("diag179 seq: the planted kill inside %s (no handler)\n", st->id);
            fflush(stdout);
            _exit(9);
        }
#if ICO_DIAG179_DRYLOSS
        /* the dry run's steps: the loss fake as the phone fires it; the kill
           outright */
        if (st->sw == ICO_D179_SW_DRY_FAKE) {
            rd_bench_d179_dry_fake(4);
            printf("diag179 seq: dry run: %s: the loss fake at the 4th replay\n", st->id);
        } else if (st->sw == ICO_D179_SW_DRY_KILL) {
            printf("diag179 seq: dry run: %s: the process ends itself (no handler)\n", st->id);
            fflush(stdout);
            _exit(9);
        }
#endif
        const int differ = s_plant && strcmp(s_plant, "differ") == 0;
        /* the breadcrumbs in a risky step's run with them alone (its first
           run without them: diag179_plan.h ico_d179_crumb_rerun) */
        const int armedRun = (st->risky && s_p.armed[step]) ||
                             (st->sw >= ICO_D179_SW_DRY_FAKE && st->sw <= ICO_D179_SW_DRY_KILL);
        const int armed = armedRun ? rhi_vk_crumb_arm(1) : 0;
        s_takes = 0;
        /* the why's reserve, as the window gives it */
        const double whyLeft = ico_d179_why_left_ms(&s_p);
        rd_bench_d179_why_cap(whyLeft > 0.0 ? whyLeft : 1.0);
        (void)rd_bench_d179_why_spent();
        const int stop = runStep(&b, step, &flt, differ);
        s_p.whyMs += rd_bench_d179_why_spent();
        rd_bench_d179_why_cap(0.0);
        if (st->sw == ICO_D179_SW_NONE && st->kind == ICO_D179_K_BENCH) {
            s_p.frame[0].baseHash[g] = s_sum.picRan ? s_sum.refHash : 0;
            s_p.frame[0].baseMs[g] = (float)s_sum.baseMs;
        }
        if (st->kind == ICO_D179_K_CMP) {
            char names[8][24];
            int nn = 0;
            ico_d179_cmp_keep_takes(&s_p, step, rd_bench_cmp_most(names, 8, &nn));
        }
        if (stop == RD_BENCH_LOST) {
            char cw[ICO_D179_NOTE * 2], note[ICO_D179_NOTE * 3];
            if (armed > 0) {
                rd_bench_d179_crumbs(cw, sizeof(cw));
            } else {
                snprintf(cw, sizeof(cw), "no breadcrumb (%s)",
                         st->risky ? "the run without them: the true timing"
                                   : "a step not thought risky");
            }
            snprintf(note, sizeof(note), "lost the device on picture 1 of 1; %s", cw);
            ico_d179_end(&s_p, step, ICO_D179_LOST, note, 0.0, 1);
            /* the process survived the loss: the phone's app starts itself
               again (the next start counts on that bound) */
            s_p.restartAsked = ico_d179_may_restart(&s_p);
            ico_d179_mark_ended(&s_p); /* the loss's own end (the window's self restart) */
            seqSave();
            printf("diag179 seq: step %s: lost the device: %s\n", st->id, note);
            fflush(stdout);
            _exit(3); /* the start after it goes on (the phone: the app starts again) */
        }
        if (armed > 0) {
            (void)rhi_vk_crumb_arm(0);
        }
        char note[200];
        int state = stop == RD_BENCH_FAILED ? ICO_D179_NA : ICO_D179_DONE;
        snprintf(note, sizeof(note), "%d pictures compared, %d differing (the host)",
                 s_sum.compared, s_sum.differing);
        const int none = st->kind == ICO_D179_K_CMP && flt.kind == ICO_D179_CMP_NONE;
        const int took = none
                             ? s_watched.inForce > 0
                             : rd_bench_d179_took(differ ? ICO_D179_SW_WHY_FAKE
                                                  : st->kind == ICO_D179_K_CMP ? ICO_D179_SW_COMPACT
                                                                               : st->sw,
                                                  &s_watched, s_takes);
        if (state == ICO_D179_DONE && st->sw != ICO_D179_SW_NONE && s_sum.variants > 1 &&
            took == 0) {
            state = ICO_D179_NA;
            snprintf(note, sizeof(note),
                     "the switch did not take effect: in force at %d of %d replays, the forced "
                     "subject changed something in %u (no numbers kept)",
                     s_watched.inForce, s_watched.polls, (unsigned)s_watched.used);
        }
        const int kept = ico_d179_end(&s_p, step, state, note, 1.0, 1);
        if (s_sum.n > 0 && state == ICO_D179_DONE && !armedRun) {
            ico_d179_result(&s_p, &s_sum.res); /* numbers only for a switch that took */
        }
        seqSave();
        printf("diag179 seq: step %s: %s: %s\n", st->id, ico_d179_state_word(kept), s_p.note[step]);
    }
    rd_bench_frame_free(&b);
    /* the part's end, as the window's: the closes the bisection made and
       the reopen counted, written before the start ends */
    char words[ICO_D179_NOTE];
    const int next = ico_d179_part_end(&s_p, words, sizeof(words));
    s_p.restartAsked = next >= 0 && ico_d179_may_restart(&s_p); /* the app starts itself */
    ico_d179_mark_ended(&s_p);
    seqSave();
    if (next >= 0) {
        printf("diag179 seq: part %d done: the next start (%s)\n", g + 1, words);
        return 0;
    }
    return seqResults(dir);
}

/* the first screen's check (window_diag179.c blank_check) on the host, by
   the phone's own path: the fixture replayed with the build's marker on
   (rd_d179_marker), DISPLAY read back (rd_read_display), each read handed
   to ico_d179_blank_step: with the marker it is seen (the run goes on);
   replayed with the marker planted away, ten reads over nine seconds are
   "missing" (the warning, the run goes on); ten failed reads are "could
   not check" (the run goes on) */
static const char *blankWords(int v)
{
    return v == ICO_D179_BLANK_SEEN        ? "seen: the run goes on"
           : v == ICO_D179_BLANK_MISSING   ? "missing: the warning, the run goes on"
           : v == ICO_D179_BLANK_UNCHECKED ? "not checked: the run goes on"
                                           : "pending";
}

static int readDisplay(uint8_t **px, uint32_t *w, uint32_t *h)
{
    *px = NULL;
    int ok = rd_read_display_here(NULL, w, h) && *w > 0 && *h > 0;
    if (ok) {
        *px = malloc((size_t)*w * *h * 4u);
        ok = *px != NULL && rd_read_display_here(*px, w, h);
    }
    return ok;
}

static int toolBlank(const RdFrame *f)
{
    static RdBenchFrame b;
    if (!rd_bench_frame_adopt(&b, f)) {
        printf("diag179 blank: the fixture not adopted\n");
        return 1;
    }
    uint32_t w = 0, h = 0, w2 = 0, h2 = 0;
    uint8_t *px = NULL, *px2 = NULL;
    rd_d179_marker(1);
    const int posted = rd_bench_post(&b);
    rd_bench_settle();
    const int ok = posted && readDisplay(&px, &w, &h);
    rd_d179_marker(0);
    const int posted2 = rd_bench_post(&b); /* the marker planted away */
    rd_bench_settle();
    const int ok2 = posted2 && readDisplay(&px2, &w2, &h2);
    IcoD179Blank a, k, c;
    memset(&a, 0, sizeof(a));
    memset(&k, 0, sizeof(k));
    memset(&c, 0, sizeof(c));
    const int marked = ico_d179_blank_step(&a, ok, px, w, h, 0.0);
    int missing = ICO_D179_BLANK_PENDING, failed = ICO_D179_BLANK_PENDING;
    for (int i = 0; i < ICO_D179_BLANK_READS && missing == ICO_D179_BLANK_PENDING; i++) {
        missing = ico_d179_blank_step(&k, ok2, px2, w2, h2, i * ICO_D179_BLANK_EVERY_MS);
    }
    for (int i = 0; i < ICO_D179_BLANK_READS && failed == ICO_D179_BLANK_PENDING; i++) {
        failed = ico_d179_blank_step(&c, 0, NULL, 0, 0, i * ICO_D179_BLANK_EVERY_MS);
    }
    free(px);
    free(px2);
    rd_bench_frame_free(&b);
    printf("diag179 blank: the reads %s and %s (%ux%u); with the marker %s; the marker planted "
           "away %s; the failed reads %s\n",
           ok ? "made" : "failed", ok2 ? "made" : "failed", (unsigned)w, (unsigned)h,
           blankWords(marked), blankWords(missing), blankWords(failed));
    const int good = ok && ok2 && marked == ICO_D179_BLANK_SEEN &&
                     missing == ICO_D179_BLANK_MISSING && failed == ICO_D179_BLANK_UNCHECKED;
    printf("diag179 blank: %s\n", good ? "ok" : "FAILED");
    return good ? 0 : 1;
}

int rd_diag179_tool(const RdFrame *f, const char *spec)
{
    if (strncmp(spec, "step:", 5) == 0) {
        return toolStep(f, spec + 5);
    }
    if (strncmp(spec, "live:", 5) == 0) {
        return toolLive(f, atoi(spec + 5));
    }
    if (strcmp(spec, "crumbs") == 0) {
        return toolCrumbs(f);
    }
    if (strcmp(spec, "blank") == 0) {
        return toolBlank(f);
    }
    if (strncmp(spec, "seq:", 4) == 0) {
        return toolSeq(f, spec + 4);
    }
    printf("diag179 tool: no spec %s\n", spec);
    return 1;
}
#endif
