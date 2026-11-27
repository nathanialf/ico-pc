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

typedef struct Seen {
    int sw;             /* the step's ICO_D179_SW_* */
    int polls, inForce; /* replays seen, of them with the switch in force */
    int wide0, cut0[RD_CUT_COUNT];
} Seen;

static Seen s_seen;
static const char *s_plant; /* the planted fault for the step running ("loss", ...) */
static int s_planted;

/* the switch's own state now, against the state before the step */
static int inForce(const Seen *s)
{
    switch (s->sw) {
    case ICO_D179_SW_SCOPES_NARROW:
        return s->wide0 && !rhi_limits()->wideBarriers;
    case ICO_D179_SW_CUT_CARRY:
        return rd__pass_cut_on(RD_CUT_CARRY) != s->cut0[RD_CUT_CARRY];
    case ICO_D179_SW_CUT_SKIP:
        return rd__pass_cut_on(RD_CUT_SKIP) != s->cut0[RD_CUT_SKIP];
    case ICO_D179_SW_CUT_LAST:
        return rd__pass_cut_on(RD_CUT_LAST) != s->cut0[RD_CUT_LAST];
    case ICO_D179_SW_AB_ZERO:
        return rd__ab_bench_forced() == RD_AB_ZERO;
    case ICO_D179_SW_AB_NODISCARD:
        return rd__ab_bench_forced() == RD_AB_NODISCARD;
    case ICO_D179_SW_AB_FASTPS:
        return rd__ab_bench_forced() == RD_AB_FASTPS;
    case ICO_D179_SW_AB_ND_CAMERA:
        return rd__ab_bench_forced() == RD_AB_ND_CAMERA;
    case ICO_D179_SW_AB_ONEPASS:
        return rd__ab_bench_forced() == RD_AB_ONEPASS;
    case ICO_D179_SW_COMPACT:
        return rd_bench_cmp_gate();
    default:
        return 0;
    }
}

static int poll(void *user)
{
    (void)user;
    s_seen.polls++;
    s_seen.inForce += inForce(&s_seen);
    if (s_plant && strcmp(s_plant, "loss") == 0 && !s_planted && s_seen.polls >= 4) {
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
                         const uint32_t *place, uint32_t n, uint32_t *ofKind)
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
            is = place[i] < ICO_D179_CMP_PLACE;
            break;
        case ICO_D179_CMP_HIGH:
            is = place[i] >= ICO_D179_CMP_PLACE;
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
    memset(&s_seen, 0, sizeof(s_seen));
    s_seen.sw = cmp ? ICO_D179_SW_COMPACT : differ ? ICO_D179_SW_WHY_FAKE : st->sw;
    s_seen.wide0 = rhi_limits()->wideBarriers;
    for (int w = 0; w < RD_CUT_COUNT; w++) {
        s_seen.cut0[w] = rd__pass_cut_on(w);
    }
    if (cmp) {
        rd_bench_cmp_filter(flt);
    }
    if (rd_bench_one_set(s_seen.sw, st->exact || differ, st->words) != 0) {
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
    RdBenchRunCb cb = {poll, NULL, line, NULL, NULL, NULL};
    RdBenchRunOut out;
    memset(&s_sum, 0, sizeof(s_sum));
    s_sumStep = step;
    rd_bench_run_summary_set(summary, NULL);
    const uint32_t used0 = rd__ab_bench_used();
    const int stop = rd_bench_run_frame(b, 1, 1, ICO_D179_KIND_OTHER, &cfg, &cb, &out);
    rd_bench_run_summary_set(NULL, NULL);
    printf("diag179 tool: step %s: %s; variants %d (%s), pictures compared %d, differing %d, "
           "the base %.2f ms, with it %.2f ms; the switch in force at %d of %d replays\n",
           st->id, rd_bench_stop_words(stop), s_sum.variants,
           s_sum.variants > 1 ? "the switch applies here" : "the switch does not apply here",
           s_sum.compared, s_sum.differing, s_sum.baseMs, s_sum.varMs, s_seen.inForce,
           s_seen.polls);
    if (st->sw >= ICO_D179_SW_AB_ZERO && st->sw <= ICO_D179_SW_AB_ONEPASS && !cmp) {
        printf("diag179 tool: step %s: the subject changed something in %u replays\n", st->id,
               (unsigned)(rd__ab_bench_used() - used0));
    }
    if (cmp) {
        static uint32_t fv[4096], place[4096];
        static uint8_t l0[4096];
        uint32_t takes = 0, ofKind = 0;
        char names[8][24];
        int nn = 0;
        const uint32_t n = rd_bench_cmp_last(fv, l0, place, 4096, &takes);
        const uint32_t want = expected(flt, fv, l0, place, n, &ofKind);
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
        if (e && e->kind == RD_PASSK_PASS) {
            lastPass = e->seq;
        }
    }
    const uint32_t fills = rhi_vk_crumb_fills() - fills0;
    printf("diag179 tool: crumbs: armed %d, %u fills recorded, began #%llu ended #%llu, the pass "
           "ring's last render pass #%llu: %s\n",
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
            ico_d179_live_add(&l, r.presented, r.presentEndMs, r.gpuValid, r.gpuMs, r.interpolated,
                              0, 0, 0, 0);
        }
    }
    rd_bench_settle();
    RdPerfRecord r;
    while (rd_perf_pop(&r)) {
        ico_d179_live_add(&l, r.presented, r.presentEndMs, r.gpuValid, r.gpuMs, r.interpolated, 0,
                          0, 0, 0);
    }
    (void)rd_bench_live_one(-1);
    IcoD179LiveRes lr;
    memset(&lr, 0, sizeof(lr));
    lr.step = (uint8_t)step;
    ico_d179_live_finish(&l, &lr);
    snprintf(lr.extra, sizeof(lr.extra), "the host: the kept frame replayed, no rate or size set");
    ico_d179_live_keep(&s_p, &lr);
    char text[ICO_D179_NOTE];
    (void)ico_d179_live_text(&lr, text, sizeof(text));
    ico_d179_end(&s_p, step, ICO_D179_DONE, text, 0.0, 0);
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
    const int g = ico_d179_group_now(&s_p);
    if (g < 0) {
        printf("diag179 seq: finished\n");
        return 0;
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
        int step = ico_d179_next(&s_p, g);
        if (step >= 0 && ico_d179_steps(NULL)[step].kind == ICO_D179_K_CMP) {
            step = ico_d179_cmp_next(&s_p);
            if (step < 0) {
                continue;
            }
        }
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
                snprintf(s_p.frame[0].file, sizeof(s_p.frame[0].file), "the fixture");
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
        ico_d179_begin(&s_p, step, "the fixture, the step's replays");
        seqSave();
        if (s_plant && strcmp(s_plant, "kill") == 0) {
            printf("diag179 seq: the planted kill inside %s (no handler)\n", st->id);
            fflush(stdout);
            _exit(9);
        }
        const int differ = s_plant && strcmp(s_plant, "differ") == 0;
        const int armed =
            st->risky || (s_plant && strcmp(s_plant, "loss") == 0) ? rhi_vk_crumb_arm(1) : 0;
        const int stop = runStep(&b, step, &flt, differ);
        if (s_sum.n > 0) {
            ico_d179_result(&s_p, &s_sum.res);
        }
        if (st->sw == ICO_D179_SW_NONE && st->kind == ICO_D179_K_BENCH) {
            s_p.frame[0].baseHash[g] = s_sum.picRan ? s_sum.refHash : 0;
            s_p.frame[0].baseMs[g] = (float)s_sum.baseMs;
        }
        if (st->kind == ICO_D179_K_CMP) {
            char names[8][24];
            int nn = 0;
            s_p.takes[step] = rd_bench_cmp_most(names, 8, &nn);
        }
        if (stop == RD_BENCH_LOST) {
            char cw[ICO_D179_NOTE * 2], note[ICO_D179_NOTE * 3];
            rd_bench_d179_crumbs(cw, sizeof(cw));
            snprintf(note, sizeof(note), "lost the device on picture 1 of 1; %s", cw);
            ico_d179_end(&s_p, step, ICO_D179_LOST, note, 0.0, 1);
            seqSave();
            printf("diag179 seq: step %s: lost the device: %s\n", st->id, note);
            fflush(stdout);
            _exit(3); /* the start after it goes on (the phone: the app starts again) */
        }
        if (armed > 0) {
            (void)rhi_vk_crumb_arm(0);
        }
        char note[160];
        snprintf(note, sizeof(note), "%d pictures compared, %d differing (the host)",
                 s_sum.compared, s_sum.differing);
        ico_d179_end(&s_p, step, stop == RD_BENCH_FAILED ? ICO_D179_NA : ICO_D179_DONE, note, 1.0,
                     1);
        seqSave();
        printf("diag179 seq: step %s: %s\n", st->id, note);
    }
    rd_bench_frame_free(&b);
    if (ico_d179_group_now(&s_p) >= 0) {
        printf("diag179 seq: part %d done: the next start\n", g + 1);
        return 0;
    }
    s_p.finished = 1;
    seqSave();
    static char res[256u * 1024u];
    const size_t rn = ico_d179_summary(&s_p, res, sizeof(res));
    snprintf(path, sizeof(path), "%s/diag179-results.txt", dir);
    FILE *o = ico_fopen(path, "wb");
    if (o) {
        fwrite(res, 1, rn < sizeof(res) ? rn : sizeof(res) - 1, o);
        fclose(o);
    }
    printf("diag179 seq: finished\n");
    return 0;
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
    if (strncmp(spec, "seq:", 4) == 0) {
        return toolSeq(f, spec + 4);
    }
    printf("diag179 tool: no spec %s\n", spec);
    return 1;
}
#endif
