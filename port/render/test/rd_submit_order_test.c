/*
 * port/render/test/rd_submit_order_test.c
 *
 * The submit thread's order on a faked GPU and clock (rd_submit_thread.h
 * "one picture on the GPU at a time"; CPU only, no backend).  The real
 * rd_submit_thread.c and rd_submit_queue.c run on their own thread; the RHI
 * calls they make are this file's: a GPU that runs its submissions one after
 * another for G ms each, on a clock that only moves when a thread spends
 * time (a submit 0.7 ms, a wake-up 0.2 ms after a wait, a present call 0.1
 * ms) or waits for a GPU end (the clock taken to that end).  The poster plays
 * the render thread: 200 pictures back to back, each after its frame slot's
 * picture two before is submitted and presented and its GPU work has ended
 * (the slot's fence), so at most two pictures are ever on the GPU, as on a
 * device.  The device is the device table's evaluation of a logged identity
 * (rd__device_value reads rhi_device_table_current, as rd_profile.c does).
 *
 * Asserted, each at G in {9, 17, 20, 38, 54} ms (rates on the faked clock,
 * never the order of the formula's steps):
 *   - Arm's GPU on Android (the Mali-G52 MC2 of issue 179, row arm-android):
 *     one picture on the GPU at a time.  Presents a second at least
 *     0.9 x 1000 / (G + wake + submit); the 10 s clause "0 in 200, 1 in 0,
 *     2 in 0" with 199 waits; the faked GPU's most in flight 1; with the
 *     verdict on, the ahead order held off with RD_AHEAD_OFF_ONE and its
 *     words, and the rate the GPU's end first gives.
 *   - Every other device, tile-based ones included (the owner's PowerVR
 *     Pixel and an Adreno on Android, an Apple Silicon Mac through MoltenVK,
 *     an RTX 3090): v0.11.16's order, as before the rule existed.  Presents a
 *     second at least 0.9 x 1000 / G (the GPU's own pace: the next picture
 *     queued behind the running one), no hand-over wait and no wait call of
 *     the backend at all, the clause "1 in 199"; with the verdict on (the
 *     Android ones), the ahead order runs (its jobs submitted ahead, two
 *     pictures on the GPU).
 *   - A present call that blocks, one at a time on a mailbox swapchain:
 *     the job alone in it reads present-alone 1 (the gate's input, rd_thread.c
 *     rd__thread_picture_busy, RD_BUSY_NONE), under FIFO 0 (RD_BUSY_SUBMIT);
 *     a job posted behind it clears it (REVIEW-final L1); on every other
 *     device 0.
 *   - A driver's present that waits for the GPU while the call's split says
 *     0.01 ms: OpenGL's split (3, the log's alone) leaves the ahead order's
 *     guard as it is with no split at all, off after its long calls; a split
 *     timed for the pacing (1) is what the guard reads.
 *   - The hand-over clause where the backend cannot tell (the fence sync:
 *     reads -1, waits RHI_WAIT_NONE): "not known", no wait counted.
 */
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ico_thread.h"
#include "rd_internal.h"
#include "rd_submit_thread.h"
#include "rhi.h"
#include "rhi_device_table.h"

static int s_fail;

#define CHECK(cond, ...)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            s_fail++;                                                                              \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
        }                                                                                          \
    } while (0)

#define SUBMIT_MS 0.7
#define WAKE_MS 0.2
#define CALL_MS 0.1
#define JOBS 200u
#define RING 1024u

/* ------------------------------------------------ the faked GPU and clock */

static IcoMutex *s_m;
static double s_now;             /* the clock, ms */
static double s_gpuMs;           /* G */
static double s_gpuFree;         /* the GPU's end of its newest submission */
static double s_end[RING];       /* each submission's GPU end */
static uint64_t s_sub;           /* the newest submission (rhi_last_submitted) */
static unsigned s_inFlightMax;   /* submissions not ended at a submit, the new one included */
static unsigned s_waitCalls;     /* rhi_wait_value_ns calls */
static unsigned s_presents;      /* rhi_present calls */
static double s_presentAt[JOBS]; /* the clock at each */
static bool s_fenceSync;         /* the backend cannot tell: reads -1, waits RHI_WAIT_NONE */
static bool s_readFails;         /* the timeline sync, its counter read failing: reads -1 */
static bool s_waitNone;          /* reads answered, the wait not made (RHI_WAIT_NONE at once) */
static IcoCond *s_subC;          /* a submission made (the poster's wait for one) */
static bool s_allPosted;         /* the poster has posted its last picture */
static uint8_t s_split;          /* the present's split as the backend gives it (0.01 ms) */
static _Thread_local bool t_submitter; /* this thread made a submission (the submit thread) */
static bool s_mailbox = true;
static RhiLimits s_lim;

RdContext g_rd;
RdPerfRecord g_rdPerf;

static double nowLocked(void)
{
    return s_now;
}

/* the clock taken to at least t (a wait that ends at t), then the wake-up */
static void waitTo(double t, double wake)
{
    ico_mutex_lock(s_m);
    s_now = (s_now > t ? s_now : t) + wake;
    ico_mutex_unlock(s_m);
}

static double endOf(uint64_t v)
{
    ico_mutex_lock(s_m);
    const double e = v != 0 && v <= s_sub ? s_end[v % RING] : 0.0;
    ico_mutex_unlock(s_m);
    return e;
}

double rd__now_ms(void)
{
    ico_mutex_lock(s_m);
    const double t = nowLocked();
    ico_mutex_unlock(s_m);
    return t;
}

void rhi_end_commands(RhiCommandList cl)
{
    (void)cl;
}

void rhi_submit(RhiCommandList cl)
{
    (void)cl;
    t_submitter = true;
    ico_mutex_lock(s_m);
    s_now += SUBMIT_MS;
    const double start = s_now > s_gpuFree ? s_now : s_gpuFree;
    s_sub++;
    ico_cond_broadcast(s_subC);
    s_end[s_sub % RING] = start + s_gpuMs;
    s_gpuFree = start + s_gpuMs;
    unsigned on = 0;
    for (uint64_t v = s_sub > 8 ? s_sub - 8 : 1; v <= s_sub; v++) {
        on += s_end[v % RING] > s_now ? 1u : 0u;
    }
    s_inFlightMax = on > s_inFlightMax ? on : s_inFlightMax;
    ico_mutex_unlock(s_m);
}

uint64_t rhi_last_submitted(void)
{
    ico_mutex_lock(s_m);
    const uint64_t v = s_sub;
    ico_mutex_unlock(s_m);
    return v;
}

int rhi_submitted_finished(uint64_t *value)
{
    if (s_fenceSync || s_readFails) {
        return -1;
    }
    ico_mutex_lock(s_m);
    const int r = s_end[*value % RING] <= s_now ? 1 : 0;
    ico_mutex_unlock(s_m);
    return r;
}

int32_t rhi_wait_value_ns(uint64_t value, uint64_t *ns)
{
    ico_mutex_lock(s_m);
    s_waitCalls++;
    ico_mutex_unlock(s_m);
    if (s_fenceSync || s_waitNone) {
        return RHI_WAIT_NONE;
    }
    if (!t_submitter) {
        /* the ahead order's waiter: on a device its wait runs beside the
           submit thread, which submits the picture after the one waited
           for as soon as the render thread posts it (microseconds after the
           picture before finished); on this one clock that submit comes
           first (else the waiter's jump to the GPU end would put it after
           that end and idle the GPU, which no device does) */
        ico_mutex_lock(s_m);
        while (!s_allPosted && s_sub < value + 1u) {
            ico_cond_wait(s_subC, s_m);
        }
        ico_mutex_unlock(s_m);
    }
    const double before = rd__now_ms();
    waitTo(endOf(value), WAKE_MS);
    *ns = (uint64_t)((rd__now_ms() - before) * 1e6);
    return 0;
}

bool rhi_wait_submitted(void)
{
    waitTo(endOf(rhi_last_submitted()), WAKE_MS);
    return true;
}

void rhi_present(void)
{
    ico_mutex_lock(s_m);
    s_now += CALL_MS;
    if (s_presents < JOBS) {
        s_presentAt[s_presents] = s_now;
    }
    s_presents++;
    ico_mutex_unlock(s_m);
}

/* the present's id and the picture's number (rd_submit.h): this test has no
 * display timing, so no id is made and none is noted */
uint64_t rhi_present_last_id(void)
{
    return 0;
}

uint32_t rd__present_no(void);
void rd__present_id_note(uint32_t no, uint64_t before);

uint32_t rd__present_no(void)
{
    return 0;
}

void rd__present_id_note(uint32_t no, uint64_t before)
{
    (void)no;
    (void)before;
}

void rhi_present_desire(uint64_t desiredNs)
{
    (void)desiredNs;
}

bool rhi_present_mailbox(void)
{
    return s_mailbox;
}

const char *rhi_present_mode_name(void)
{
    /* no mode's name, as the tests' offscreen output has none: the verdict
       a test forces on (rd__submit_test_gpu_first 2) is then not taken
       again for a mode it was never taken under (gpuVerdictMode) */
    return NULL;
}

const RhiLimits *rhi_limits(void)
{
    return &s_lim;
}

bool rhi_device_lost(void)
{
    return false;
}

RhiBackendKind rhi_backend(void)
{
    return RHI_BACKEND_VULKAN;
}

const char *rhi_backend_kind_name(RhiBackendKind kind)
{
    (void)kind;
    return "Vulkan";
}

void rhi_set_slot_guard(const RhiSlotGuard *guard)
{
    (void)guard;
}

/* the poster's frame slot (the render thread's) */
static uint32_t s_slot;
static _Thread_local bool t_render;

uint32_t rhi_frame_slot(void)
{
    return s_slot;
}

/* ------------------------------------------------- the renderer's side */

static char s_lines[64][1024];
static unsigned s_lineN;

void rd__log(const char *fmt, ...)
{
    char line[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    ico_mutex_lock(s_m);
    if (s_lineN < 64u) {
        snprintf(s_lines[s_lineN++], sizeof s_lines[0], "%s", line);
    }
    ico_mutex_unlock(s_m);
}

/* the first line holding every one of the words (NULL none) */
static const char *lineWith(const char *a, const char *b)
{
    for (unsigned i = 0; i < s_lineN; i++) {
        if (strstr(s_lines[i], a) != NULL && (b == NULL || strstr(s_lines[i], b) != NULL)) {
            return s_lines[i];
        }
    }
    return NULL;
}

static bool s_original;

bool rd__thread_original_job(void)
{
    return s_original;
}

bool rd__thread_handed(void)
{
    return true;
}

bool rd_thread_on_render(void)
{
    return t_render;
}

bool rd__capture_pending(void)
{
    return false;
}

bool rd__present_will_show(void)
{
    return true;
}

void rd__present_split_take(RdSubmitJob *j, bool presented)
{
    (void)presented;
    j->presentSplit = s_split;
    j->presentCallMs = s_split != 0 ? 0.01 : 0.0;
}

void rd__perf_submit_times(const RdSubmitJob *j)
{
    (void)j;
}

void rd__thread_note_submit(double ms)
{
    (void)ms;
}

int32_t rd__device_value(RhiDeviceChoice choice)
{
    const RhiDeviceChoices *c = rhi_device_table_current();
    return c != NULL ? c->value[choice] : 0;
}

/* --------------------------------------------------------- the devices */

typedef struct Dev {
    const char *tag;
    uint8_t os;
    uint32_t vendor;
    uint8_t moltenvk;
    const char *name;
    bool one; /* the device table's ONE_AT_A_TIME, as this file expects it */
} Dev;

static const Dev k_devs[] = {
    {"the Mali-G52 MC2 (Android)", RHI_DT_ANDROID, 0x13B5u, 0, "Mali-G52 MC2", true},
    {"the owner's PowerVR (Android)", RHI_DT_ANDROID, 0x1010u, 0,
     "PowerVR D-Series DXT-48-1536 MC1", false},
    {"an Adreno 740 (Android)", RHI_DT_ANDROID, 0x5143u, 0, "Adreno (TM) 740", false},
    {"an Apple Silicon Mac (MoltenVK)", RHI_DT_MACOS, 0x106Bu, 1, "Apple M2 Pro", false},
    {"an RTX 3090 (Windows)", RHI_DT_WINDOWS, 0x10DEu, 0, "NVIDIA GeForce RTX 3090", false},
};

static void deviceStart(const Dev *d)
{
    RhiDeviceId id;
    memset(&id, 0, sizeof id);
    id.backend = RHI_DT_VULKAN;
    id.os = d->os;
    id.vendorId = d->vendor;
    id.moltenvk = d->moltenvk;
    id.deviceName = d->name;
    (void)rhi_device_table_start(&id, NULL, NULL, NULL);
}

static void clockReset(double gpuMs)
{
    ico_mutex_lock(s_m);
    s_now = 1000.0;
    s_gpuMs = gpuMs;
    s_gpuFree = 0.0;
    memset(s_end, 0, sizeof s_end);
    s_sub = 0;
    s_allPosted = false;
    s_inFlightMax = 0;
    s_waitCalls = 0;
    s_presents = 0;
    s_lineN = 0;
    ico_mutex_unlock(s_m);
}

/* the render thread's part of one picture: its slot's picture two before
   submitted and presented (rd_thread_submit_wait_slot), its GPU work ended
   (the slot's fence: the clock taken to that end), the list kept and
   posted */
static void post(unsigned n)
{
    s_slot = n % RHI_FRAMES_IN_FLIGHT;
    (void)rd_thread_submit_wait_slot(s_slot);
    if (n >= 2u) {
        /* the fence of picture n - 2 (submission n - 1) waited for once the
           picture before (submission n) is handed to the GPU: on a device
           the render thread posts it and blocks on this fence while the
           submit thread hands it over within microseconds, so the hand-over
           comes first; the clock then taken to that GPU end */
        ico_mutex_lock(s_m);
        while (s_sub < n) {
            ico_cond_wait(s_subC, s_m);
        }
        ico_mutex_unlock(s_m);
        waitTo(endOf(n - 1u), 0.0);
    }
    CHECK(rd__submit_defer((RhiCommandList){n + 1u}, (RhiCommandList){0}, true), "picture %u kept",
          n);
    rd__submit_post_pending();
}

typedef struct Out {
    double fps;
    unsigned inFlight, waitCalls, presents;
    RdSubmitBlock block;
    RdAheadTally ahead;
    char clause[512];
    char gap[1024]; /* the gap in numbers' line of the run (rd_overlap.h) */
} Out;

/* the gap in numbers' "submitted while it was unfinished N" (rd_overlap.h)
   of a run's block, -1 when the line or the words are missing */
static int gapSubmitted(const char *text)
{
    static const char k[] = "submitted while it was unfinished ";
    const char *at = strstr(text, k);
    int n = -1;
    if (at == NULL || sscanf(at + sizeof k - 1, "%d", &n) != 1) {
        return -1;
    }
    return n;
}

static Out run(double gpuMs, bool original)
{
    Out o;
    RdAheadTally before;
    memset(&o, 0, sizeof o);
    rd__overlap_reset(); /* the gap in numbers: this run's pictures alone */
    rd__submit_ahead_tally(&before);
    clockReset(gpuMs);
    s_original = original;
    t_render = true;
    rd__submit_test_ahead_fresh();
    CHECK(rd__submit_thread_start(NULL, NULL), "the thread started");
    for (unsigned n = 0; n < JOBS; n++) {
        post(n);
    }
    ico_mutex_lock(s_m);
    s_allPosted = true;
    ico_cond_broadcast(s_subC);
    ico_mutex_unlock(s_m);
    (void)rd_thread_submit_drain();
    rd_thread_submit_block_take(&o.block);
    rd__submit_ahead_tally(&o.ahead);
    o.ahead.submits -= before.submits; /* the counts are ever: this run's */
    rd__submit_thread_stop();
    t_render = false;
    (void)rd__sq_hand_text(&o.block, o.clause, sizeof o.clause);
    (void)rd_overlap_block_take(o.gap, sizeof o.gap);
    o.presents = s_presents;
    o.inFlight = s_inFlightMax;
    o.waitCalls = s_waitCalls;
    /* the steady rate: the presents after the first 20 */
    if (s_presents >= JOBS && s_presentAt[JOBS - 1] > s_presentAt[20]) {
        o.fps = (double)(JOBS - 1 - 20) * 1000.0 / (s_presentAt[JOBS - 1] - s_presentAt[20]);
    }
    return o;
}

static const double k_g[] = {9.0, 17.0, 20.0, 38.0, 54.0};

/* Frame rate 60 / the timer path's jobs (no GPU's end first): one at a time
   where the table says so, v0.11.16's queue everywhere else */
static void testRates(void)
{
    for (size_t d = 0; d < sizeof k_devs / sizeof k_devs[0]; d++) {
        const Dev *dev = &k_devs[d];
        deviceStart(dev);
        CHECK((rhi_device_table_current()->value[RHI_DC_ONE_AT_A_TIME] != 0) == dev->one,
              "%s: the table's ONE_AT_A_TIME", dev->tag);
        for (size_t i = 0; i < sizeof k_g / sizeof k_g[0]; i++) {
            const double g = k_g[i];
            const Out o = run(g, false);
            /* what the model says each order reaches on this clock: queued,
               the GPU's own pace (the next picture submitted while the one
               before runs); one at a time, the GPU time plus the gap the
               order costs (the wake-up after the picture before's end and
               the submit) and no more */
            const double most = dev->one ? 1000.0 / (g + WAKE_MS + SUBMIT_MS) : 1000.0 / g;
            printf("%s, G %.0f ms: %.1f presents a second (the order's rate %.1f), on the GPU at "
                   "most %u; clause%s\n",
                   dev->tag, g, o.fps, most, o.inFlight, o.clause);
            CHECK(o.presents == JOBS, "%s G %.0f: %u presents", dev->tag, g, o.presents);
            CHECK(o.fps >= 0.99 * most, "%s G %.0f: %.1f a second, required %.1f", dev->tag, g,
                  o.fps, 0.99 * most);
            /* one at a time costs its gap, no less (it states the cost): a
               queue on Arm would pass 1000 / (G + gap) */
            CHECK(!dev->one || o.fps <= 1.01 * most, "%s G %.0f: %.1f a second, at most %.1f",
                  dev->tag, g, o.fps, 1.01 * most);
            CHECK(o.block.hands == JOBS && o.block.handUnknown == 0, "%s G %.0f: %u hand-overs",
                  dev->tag, g, o.block.hands);
            if (dev->one) {
                /* each hand-over after the picture before's GPU end: none on it */
                CHECK(o.block.onGpu[0] == JOBS && o.block.onGpu[1] == 0 && o.block.onGpu[2] == 0,
                      "%s G %.0f: the clause%s", dev->tag, g, o.clause);
                CHECK(o.block.handWaits == JOBS - 1u, "%s G %.0f: %u waits", dev->tag, g,
                      o.block.handWaits);
                CHECK(o.inFlight == 1u, "%s G %.0f: %u on the GPU", dev->tag, g, o.inFlight);
                CHECK(strstr(o.clause, "0 in 200, 1 in 0, 2 in 0; 199 waited") != NULL,
                      "%s G %.0f: the words%s", dev->tag, g, o.clause);
                /* the gap in numbers: the picture before always finished at
                   the hand-over (the counter read just before each submit) */
                CHECK(gapSubmitted(o.gap) == 0, "%s G %.0f: the gap line: %s", dev->tag, g, o.gap);
                CHECK(lineWith("one picture on the GPU at a time: on (the device table's row "
                               "arm-android: Arm's GPUs on Android",
                               NULL) != NULL,
                      "%s: the start line", dev->tag);
            } else {
                /* the next picture queued behind the running one, as before
                   the rule: no wait made, two on the GPU */
                CHECK(o.block.handWaits == 0 && o.waitCalls == 0, "%s G %.0f: %u waits, %u calls",
                      dev->tag, g, o.block.handWaits, o.waitCalls);
                CHECK(o.block.onGpu[1] == JOBS - 1u && o.block.onGpu[2] == 0,
                      "%s G %.0f: the clause%s", dev->tag, g, o.clause);
                CHECK(o.inFlight == 2u, "%s G %.0f: %u on the GPU", dev->tag, g, o.inFlight);
                /* the gap in numbers: every picture but the first handed over
                   while the one before ran (the last one's count waits for a
                   read after it: JOBS - 2 at least) */
                CHECK(gapSubmitted(o.gap) >= (int)JOBS - 2, "%s G %.0f: the gap line: %s", dev->tag,
                      g, o.gap);
                CHECK(lineWith("one picture on the GPU at a time", NULL) == NULL,
                      "%s: no line of the rule", dev->tag);
            }
        }
    }
}

/* Frame rate Original with the GPU's end first's verdict on (the Android
   devices, PRESENT_FREE): on Arm the ahead order held off by the rule (its
   words, RD_AHEAD_OFF_ONE), each picture's own GPU end waited for before its
   present; elsewhere the ahead order runs as in v0.11.16 */
static void testOriginal(void)
{
    rd__submit_test_gpu_first(2);
    for (size_t d = 0; d < 3; d++) {
        const Dev *dev = &k_devs[d];
        deviceStart(dev);
        for (size_t i = 0; i < sizeof k_g / sizeof k_g[0]; i++) {
            const double g = k_g[i];
            const Out o = run(g, true);
            /* one at a time with the GPU's end first: G plus the submit,
               the wake-up after its own end and the present call, exactly
               (at most 1 % over); the ahead order: the GPU's own pace,
               1000 / G (the next picture submitted while the one before
               runs) */
            const double most =
                dev->one ? 1000.0 / (g + WAKE_MS + SUBMIT_MS + CALL_MS) : 1000.0 / g;
            const double bar = 0.99;
            printf(
                "%s, Original, G %.0f ms: %.1f presents a second (the order's rate %.1f), on the "
                "GPU at most %u, %llu jobs submitted ahead\n",
                dev->tag, g, o.fps, most, o.inFlight, (unsigned long long)o.ahead.submits);
            CHECK(o.presents == JOBS, "%s G %.0f: %u presents", dev->tag, g, o.presents);
            CHECK(o.fps >= bar * most, "%s Original G %.0f: %.1f a second, required %.1f", dev->tag,
                  g, o.fps, bar * most);
            CHECK(!dev->one || o.fps <= 1.01 * most,
                  "%s Original G %.0f: %.1f a second, at most %.1f", dev->tag, g, o.fps,
                  1.01 * most);
            if (dev->one) {
                CHECK(o.ahead.off == RD_AHEAD_OFF_ONE && o.ahead.submits == 0 && o.inFlight == 1u,
                      "%s Original G %.0f: off %d, %llu ahead, %u on the GPU", dev->tag, g,
                      o.ahead.off, (unsigned long long)o.ahead.submits, o.inFlight);
                CHECK(lineWith("not submitted ahead this start (one picture on the GPU at a time "
                               "on this device, the device table's row arm-android",
                               NULL) != NULL,
                      "%s: the ahead order's start line", dev->tag);
            } else {
                CHECK(o.ahead.off == RD_AHEAD_OFF_NONE && o.ahead.submits >= JOBS - 2u &&
                          o.inFlight == 2u,
                      "%s Original G %.0f: off %d, %llu ahead, %u on the GPU", dev->tag, g,
                      o.ahead.off, (unsigned long long)o.ahead.submits, o.inFlight);
                CHECK(lineWith("the next picture is submitted ahead (its lists", NULL) != NULL,
                      "%s: the ahead order's start line", dev->tag);
            }
        }
    }
    rd__submit_test_gpu_first(-1);
}

/* the present call that blocks: released by the test */
static IcoCond *s_pc;
static int s_inCall, s_release;

static void blockingPresent(void)
{
    ico_mutex_lock(s_m);
    s_inCall = 1;
    ico_cond_broadcast(s_pc);
    while (!s_release) {
        ico_cond_wait(s_pc, s_m);
    }
    s_inCall = 0;
    ico_mutex_unlock(s_m);
}

static const RdSubmitTestGpu k_blocking = {.present = blockingPresent};

/* present-alone, the gate's input: one picture's job in a present call
   that blocks.  wantAlone: what it must read before a second post */
static void presentAloneCase(const char *tag, bool mailbox, bool wantAlone)
{
    clockReset(9.0);
    s_mailbox = mailbox;
    s_original = false;
    s_release = 0;
    s_allPosted = true; /* no rate here: the waiter does not wait for a next post */
    t_render = true;
    CHECK(rd__submit_thread_start(NULL, NULL), "the thread started");
    rd__submit_test_gpu(&k_blocking);
    post(0);
    ico_mutex_lock(s_m);
    while (!s_inCall) {
        ico_cond_wait(s_pc, s_m);
    }
    ico_mutex_unlock(s_m);
    CHECK(rd_thread_submit_present_alone() == wantAlone, "%s: present-alone %d alone, want %d", tag,
          (int)rd_thread_submit_present_alone(), (int)wantAlone);
    /* a job posted behind it: no longer alone (the gate counts it busy) */
    s_slot = 1;
    CHECK(rd__submit_defer((RhiCommandList){2}, (RhiCommandList){0}, true), "picture 1 kept");
    rd__submit_post_pending();
    CHECK(!rd_thread_submit_present_alone(), "%s: present-alone after a second post", tag);
    ico_mutex_lock(s_m);
    s_release = 1;
    ico_cond_broadcast(s_pc);
    ico_mutex_unlock(s_m);
    (void)rd_thread_submit_drain();
    rd__submit_test_gpu(NULL);
    rd__submit_thread_stop();
    t_render = false;
    s_mailbox = true;
}

static void testPresentAlone(void)
{
    deviceStart(&k_devs[0]);
    presentAloneCase("the Mali-G52, mailbox", true, true);
    presentAloneCase("the Mali-G52, FIFO", false, false);
    deviceStart(&k_devs[1]);
    presentAloneCase("the owner's PowerVR, mailbox", true, false);
    /* the tests' seam overrides the table both ways */
    rd__submit_test_one_at_a_time(1);
    presentAloneCase("the PowerVR with the rule forced on", true, true);
    rd__submit_test_one_at_a_time(0);
    deviceStart(&k_devs[0]);
    presentAloneCase("the Mali-G52 with the rule forced off", true, false);
    rd__submit_test_one_at_a_time(-1);
}

/* a driver whose present returns at the end of the newest submission */
static void waitingPresent(void)
{
    ico_mutex_lock(s_m);
    const uint64_t v = s_sub;
    ico_mutex_unlock(s_m);
    waitTo(endOf(v), 0.0);
}

/* what the pacing reads of a present timed apart (rd__split_pacing_call_ms) */
static void testSplitPacing(void)
{
    static const RdSubmitTestGpu k_waiting = {.present = waitingPresent};
    Out o[4];

    deviceStart(&k_devs[1]);
    rd__submit_test_gpu_first(2);
    rd__submit_test_gpu(&k_waiting);
    for (unsigned split = 0; split < 4u; split++) {
        if (split == 2u) {
            continue; /* no driver call made: not judged */
        }
        s_split = (uint8_t)split;
        o[split] = run(17.0, true);
        printf("a present that waits, split %u: off %d, %u timed, %u long, longest %.1f ms\n",
               split, o[split].ahead.off, o[split].block.guardTimed, o[split].block.guardLong,
               o[split].block.guardMaxMs);
    }
    s_split = 0;
    rd__submit_test_gpu(NULL);
    rd__submit_test_gpu_first(-1);
    CHECK(o[0].ahead.off == RD_AHEAD_OFF_GUARD && o[0].block.guardLong > 0, "no split: off %d",
          o[0].ahead.off);
    CHECK(o[3].ahead.off == RD_AHEAD_OFF_GUARD && o[3].block.guardLong > 0 &&
              o[3].block.guardMaxMs > 1.0,
          "OpenGL's split reached the guard: off %d, %u long, longest %.2f ms", o[3].ahead.off,
          o[3].block.guardLong, o[3].block.guardMaxMs);
    CHECK(o[1].ahead.off == RD_AHEAD_OFF_NONE && o[1].block.guardLong == 0,
          "Vulkan's split not read: off %d, %u long", o[1].ahead.off, o[1].block.guardLong);
    /* the even cadence's self-check: the call's time where it is Vulkan's,
       nothing for OpenGL's or with none (rd_perf.c) */
    CHECK(rd__split_pacing_call_ms(0u, 0.0, 0.0) == 0.0 &&
              rd__split_pacing_call_ms(1u, 4.0, 0.0) == 4.0 &&
              rd__split_pacing_call_ms(3u, 4.0, 0.0) == 0.0,
          "the self-check's present time");
}

/* the game's step at Frame rate Original while a present call runs (the
   gate, rd_thread.c rd__thread_picture_busy: with the submit thread busy, a
   job alone in its GPU wait or its present call is not busy, else the
   frame is skipped; its last two lines here on the real flags).  The Mali,
   the GPU's end first, G 38 ms over a 33.4 ms tick: job 0 is in its present
   call when job 1 is posted behind it.  The next frame's gate then reads
   busy (present-alone cleared by the post) and the step goes on at once,
   the game at its tick's rate; read as not busy, the frame's hand-over
   would drain the submit thread inside the step (job 1's whole GPU wait:
   REVIEW-final L1) and the game's step would run 38 ms */
static void testGateStep(void)
{
    const double tickMs = 2.0 * 16.683333;
    deviceStart(&k_devs[0]);
    rd__submit_test_gpu_first(2);
    clockReset(38.0);
    s_mailbox = true;
    s_original = true;
    s_release = 0;
    s_allPosted = true; /* no rate here: the waiter does not wait for a next post */
    t_render = true;
    CHECK(rd__submit_thread_start(NULL, NULL), "gate: the thread started");
    rd__submit_test_gpu(&k_blocking);
    post(0);
    ico_mutex_lock(s_m);
    while (!s_inCall) {
        ico_cond_wait(s_pc, s_m);
    }
    ico_mutex_unlock(s_m);
    s_slot = 1;
    CHECK(rd__submit_defer((RhiCommandList){2}, (RhiCommandList){0}, true), "gate: picture 1 kept");
    rd__submit_post_pending();
    /* the next frame's gate, then the call ends; the step's own time is
       the drain it makes (none where the gate skips: the step goes on at
       once; read from the drain, as the threads share one clock) */
    const bool busy = rd_thread_submit_unfinished() && !rd_thread_submit_gpu_wait_alone() &&
                      !rd_thread_submit_present_alone();
    ico_mutex_lock(s_m);
    s_release = 1;
    ico_cond_broadcast(s_pc);
    ico_mutex_unlock(s_m);
    const double stepMs = busy ? 0.0 : (double)rd_thread_submit_drain() / 1e6;
    const double stepRate = 1000.0 / (stepMs > tickMs ? stepMs : tickMs);
    printf("gate: the game's step %.1f ms while a present call ran with a job behind it: %.1f "
           "steps a second (the tick's %.1f)\n",
           stepMs, stepRate, 1000.0 / tickMs);
    CHECK(stepRate >= 0.99 * 1000.0 / tickMs, "gate: the game's step rate %.1f, required %.1f",
          stepRate, 0.99 * 1000.0 / tickMs);
    (void)rd_thread_submit_drain();
    rd__submit_test_gpu(NULL);
    rd__submit_thread_stop();
    rd__submit_test_gpu_first(-1);
    t_render = false;
    s_original = false;
}

/* a backend that cannot tell (the fence sync): every hand-over not known,
   no wait counted, the pictures still presented at the GPU's pace */
static void testNotKnown(void)
{
    deviceStart(&k_devs[0]);
    s_fenceSync = true;
    s_lim.progressRead = false;
    const Out o = run(17.0, false);
    s_fenceSync = false;
    s_lim.progressRead = true;
    printf("the fence sync on the Mali-G52: clause%s, %.1f presents a second\n", o.clause, o.fps);
    /* the rule not in force there, said so; the order as before it: queued
       at the GPU's pace */
    CHECK(lineWith("one picture on the GPU at a time: asked for by the device table's row "
                   "arm-android",
                   ", not possible on this driver: no timeline semaphore (the fence sync") !=
                  NULL &&
              lineWith("one picture on the GPU at a time: on", NULL) == NULL,
          "fence sync: the start line says the rule is not possible on this driver");
    CHECK(o.fps >= 0.99 * 1000.0 / 17.0 && o.inFlight == 2u,
          "fence sync: %.1f a second, required %.1f, %u on the GPU", o.fps, 0.99 * 1000.0 / 17.0,
          o.inFlight);
    CHECK(o.block.handUnknown == JOBS - 1u && o.block.handWaits == 0 && o.presents == JOBS,
          "not known %u, waits %u, presents %u", o.block.handUnknown, o.block.handWaits,
          o.presents);
    CHECK(strstr(o.clause, "; 199 not known (a read of the pictures before that the backend "
                           "could not answer)") != NULL,
          "the words%s", o.clause);
}

/* the timeline sync whose read fails at the start (a lost device, the
   counter's read): the rule not in force, and the line names the failed
   read, not the fence sync (REVIEW-last L4) */
static void testReadFailed(void)
{
    deviceStart(&k_devs[0]);
    s_readFails = true;
    const Out o = run(17.0, false);
    s_readFails = false;
    CHECK(lineWith("one picture on the GPU at a time: asked for by the device table's row "
                   "arm-android",
                   "not possible this start: the GPU's progress could not be read at the start") !=
                  NULL &&
              lineWith("one picture on the GPU at a time: asked for", "the fence sync") == NULL &&
              lineWith("one picture on the GPU at a time: on", NULL) == NULL,
          "a failed read: the start line names it, not the fence sync");
    CHECK(o.presents == JOBS && o.block.handWaits == 0, "presents %u, waits %u", o.presents,
          o.block.handWaits);
}

/* a wait the backend does not make (RHI_WAIT_NONE at once, the reads
   answered): not counted as waited (REVIEW-final L2); the count at the
   hand-over then still one picture on the GPU */
static void testWaitNotMade(void)
{
    deviceStart(&k_devs[0]);
    s_waitNone = true;
    const Out o = run(17.0, false);
    s_waitNone = false;
    printf("the Mali-G52 with no wait made: clause%s\n", o.clause);
    CHECK(o.block.handWaits == 0 && o.waitCalls == JOBS - 1u && o.block.onGpu[1] == JOBS - 1u,
          "waits %u, calls %u, 1 in %u", o.block.handWaits, o.waitCalls, o.block.onGpu[1]);
}

/* the timeline sync with the frame slots one at a time (ICO_VK_SLOT_OVERLAP=0):
   the backend's hand-over wait is the slots-apart one alone (vk_cmd.c
   rhi_wait_value_ns returns RHI_WAIT_NONE there), so the rule is not put in
   force and its line says why, not "on" */
static void testNotApart(void)
{
    deviceStart(&k_devs[0]);
    s_lim.slotOverlap = false;
    const Out o = run(17.0, false);
    s_lim.slotOverlap = true;
    printf("the Mali-G52 with the slots one at a time: clause%s\n", o.clause);
    CHECK(lineWith("one picture on the GPU at a time: asked for by the device table's row "
                   "arm-android",
                   "not possible this start: the frame slots one at a time") != NULL &&
              lineWith("one picture on the GPU at a time: on", NULL) == NULL,
          "slots one at a time: the start line says the rule is not possible this start");
    CHECK(o.presents == JOBS && o.block.handWaits == 0 && o.waitCalls == 0,
          "slots one at a time: presents %u, waits %u, calls %u", o.presents, o.block.handWaits,
          o.waitCalls);
}

int main(void)
{
    s_m = ico_mutex_create();
    s_pc = ico_cond_create();
    s_subC = ico_cond_create();
    g_rd.hasDevice = true;
    s_lim.slotOverlap = true;
    s_lim.progressRead = true;
    s_lim.singleThreadCommands = false;
    s_lim.tiler = true; /* every device here as a tile-based one: the rule is the table's alone */
    testRates();
    testOriginal();
    testPresentAlone();
    testNotKnown();
    testReadFailed();
    testWaitNotMade();
    testNotApart();
    testSplitPacing();
    testGateStep();
    if (s_fail) {
        printf("rd_submit_order_test: %d failures\n", s_fail);
        return 1;
    }
    printf("rd_submit_order_test: ok\n");
    return 0;
}
