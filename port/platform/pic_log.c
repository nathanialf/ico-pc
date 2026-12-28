/*
 * port/platform/pic_log.c
 *
 * Every picture of the last minutes: the ring, its table and the 10 s
 * line's rate clause (pic_log.h).
 */
#include "pic_log.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static const char *const kRules[PIC_RULE_COUNT] = {
    [PIC_RULE_NONE] = "none",
    [PIC_RULE_LATE_SKIP] = "late-skip",
    [PIC_RULE_SLOW_SKIP] = "slow-skip",
    [PIC_RULE_FIFO_HOLD] = "fifo-hold",
    [PIC_RULE_NOT_IDLE] = "not-idle",
    [PIC_RULE_NEW_NOT_IDLE] = "new-not-idle",
    [PIC_RULE_DEADLINE] = "deadline",
    [PIC_RULE_SLOW] = "slow",
    [PIC_RULE_OFF_SCREEN] = "off-screen",
    [PIC_RULE_COST] = "cost",
    [PIC_RULE_STEP_LATE] = "step-late",
    [PIC_RULE_STEP_OVERRUN] = "step-overrun",
    [PIC_RULE_STEP_BEHIND] = "step-behind",
    [PIC_RULE_STEP_MISS] = "step-miss",
    [PIC_RULE_ALLOWANCE] = "allowance",
    [PIC_RULE_GAP] = "gap",
    [PIC_RULE_EVEN] = "even",
    [PIC_RULE_ORIG_LATE] = "orig-late",
    [PIC_RULE_ORIG_BUSY] = "orig-busy",
    [PIC_RULE_ORIG_BUSY_RENDER] = "orig-busy-render",
    [PIC_RULE_ORIG_BUSY_SLOT] = "orig-busy-slot",
    [PIC_RULE_ORIG_BUSY_SUBMIT] = "orig-busy-submit",
    [PIC_RULE_LOCK_LATE_SKIP] = "lock-late-skip",
    [PIC_RULE_LOCK_ALLOWANCE] = "lock-allowance",
    [PIC_RULE_LOCK_BEHIND] = "lock-behind",
    [PIC_RULE_LOCK_OFF_SCREEN] = "lock-off-screen",
    [PIC_RULE_LOCK_NOT_IDLE] = "lock-not-idle",
    [PIC_RULE_LOCK_NEW_NOT_IDLE] = "lock-new-not-idle",
};

static const char *const kScenes[PIC_SCENE_KINDS] = {
    "play",    "scene",     "title", "pause",    "settings", "vibration",
    "mcfiles", "loadfiles", "load",  "savedone", "other"};

const char *pic_rule_name(int rule)
{
    return rule >= 0 && rule < PIC_RULE_COUNT && kRules[rule] != NULL ? kRules[rule] : "?";
}

const char *pic_scene_word(int scene)
{
    return scene >= 0 && scene < PIC_SCENE_KINDS ? kScenes[scene] : "?";
}

void pic_log_reset(PicLog *L, double originMs)
{
    memset(L, 0, sizeof(*L));
    L->originMs = originMs;
}

void pic_log_add(PicLog *L, const PicRow *r)
{
    const uint32_t n = __atomic_load_n(&L->next, __ATOMIC_RELAXED);
    PicRow *slot = &L->rows[n & (PIC_LOG_ROWS - 1u)];

    /* 0 while it is written: a reader on another thread skips it */
    __atomic_store_n(&slot->seq, 0u, __ATOMIC_RELAXED);
    __atomic_thread_fence(__ATOMIC_RELEASE);
    const uint32_t seq = n + 1u;
    *slot = *r;
    slot->seq = 0u;
    __atomic_store_n(&slot->seq, seq, __ATOMIC_RELEASE);
    __atomic_store_n(&L->next, n + 1u, __ATOMIC_RELEASE);
}

uint32_t pic_log_written(const PicLog *L)
{
    return __atomic_load_n(&L->next, __ATOMIC_ACQUIRE);
}

/* --- the table ------------------------------------------------------------ */

typedef struct Out {
    char *p;
    size_t cap, len;
    bool over;
} Out;

static void put(Out *o, const char *fmt, ...)
{
    va_list ap;

    if (o->over) {
        return;
    }
    va_start(ap, fmt);
    const int k = vsnprintf(o->p + o->len, o->cap - o->len, fmt, ap);
    va_end(ap);
    if (k < 0 || (size_t)k >= o->cap - o->len) {
        o->over = true;
        return;
    }
    o->len += (size_t)k;
}

static void ms(Out *o, bool known, double v)
{
    if (known) {
        put(o, " %.2f", v);
    } else {
        put(o, " -");
    }
}

size_t pic_log_row_text(const PicLog *L, const PicRow *r, char *out, size_t cap)
{
    Out o = {out, cap, 0, cap == 0};
    const bool pic = r->picture != 0;

    put(&o, "%.3f %c", (r->tMs - L->originMs) / 1000.0, (char)r->kind);
    if (r->stage >= 0) {
        put(&o, " %d", (int)r->stage);
    } else {
        put(&o, " -");
    }
    put(&o, " %s", pic_scene_word(r->scene));
    if (pic) {
        put(&o, " %u %u", (unsigned)r->replay, (unsigned)r->frame);
    } else {
        put(&o, " - -");
    }
    if (r->onGpu != 0) {
        put(&o, " %u", (unsigned)r->onGpu - 1u);
    } else {
        put(&o, " -");
    }
    if (r->queuedHow == 1u) {
        put(&o, " %.2f", (double)r->queuedMs);
    } else if (r->queuedHow == 2u) {
        put(&o, " ~%.2f", (double)r->queuedMs);
    } else {
        put(&o, " -");
    }
    for (int k = 0; k < PIC_CPU_PARTS; k++) {
        ms(&o, pic, (double)r->cpuMs[k]);
    }
    ms(&o, pic && r->gpuMs >= 0.0f, (double)r->gpuMs);
    if (pic) {
        put(&o, " %u %u", (unsigned)r->tris, (unsigned)r->draws);
    } else {
        put(&o, " - -");
    }
    ms(&o, r->intervalMs >= 0.0f, (double)r->intervalMs);
    put(&o, " %s\n", pic_rule_name(r->rule));
    if (o.over) {
        if (cap != 0) {
            out[0] = '\0';
        }
        return 0;
    }
    return o.len;
}

/* the header's lines after the first (pic_log_read's own); the columns'
   line last: the reader keys every column by it */
static const char *const kHeader[] = {
    "# t_s: the picture's hand-over (its replay's start on the render thread), else the moment "
    "the rule decided; seconds on the heartbeat's clock (`ico_pc: heartbeat <s> s`)\n",
    "# kind: P presented, K a keep frame presented, R replayed and not presented, H a further "
    "picture held (its frame already shown; in a step that presented one already, only where the "
    "step rule or the present allowance held the next), L a new frame not presented in its step\n",
    "# stage: the game's stage number at the row's write (- not known): for P, K and R rows at "
    "the record's drain, which comes one or two pictures after the hand-over, so the first one or "
    "two pictures after a stage change carry the new stage; scene: its layout's kind (play scene "
    "title pause settings vibration mcfiles loadfiles load savedone other; ? not known)\n",
    "# replay, frame: the replay's number and the game frame it drew (- in H and L rows)\n",
    "# on_gpu: the earlier pictures still on the GPU when this one was handed to it (0, 1, 2); - "
    "not measured: no submit thread (the render thread submits), a read the backend could not "
    "answer, or not a picture\n",
    "# queued_ms: from its first submit to the GPU's first stamp of it on the CPU's clock; ~ "
    "estimated from the slot wait's end (no calibrated clocks); - not measured: no timestamps, "
    "or neither clock nor a blocking wait\n",
    "# cpu_ms: the replay's CPU time; interp_ms wait_ms acquire_ms upload_ms walk_ms bind_ms "
    "submit_ms present_ms readback_ms its parts (the replays line's); fence_ms the backend's "
    "waits for the GPU inside wait and readback; with the submit thread, submit and present are "
    "that thread's\n",
    "# gpu_ms: the GPU's first stamp to its last; - not timed (no timestamps on this backend, or "
    "the replay's stamps were not read)\n",
    "# vu_tris: the VU triangles drawn; draws: the draw calls\n",
    "# interval_ms: from the presented picture before's present return to this one's; - none\n",
    "# rule: none for a picture; for H and L the pacing rule: late-skip slow-skip (the late "
    "present skip: the step a period late, or the presents slow), fifo-hold, not-idle (the idle "
    "ask: the render thread busy to the deadline), new-not-idle (a new frame's wait for the "
    "render thread past the deadline), deadline slow off-screen cost (the guard), step-late "
    "step-overrun step-behind step-miss (the step rule), allowance (the present allowance), gap "
    "(the frame rate cap), even (the even cadence), orig-late and orig-busy-render "
    "orig-busy-slot orig-busy-submit (Frame rate Original's gate: the step late, or busy: the "
    "render thread's walk, its slot ahead, the submit thread; orig-busy where not known), "
    "lock-late-skip lock-allowance lock-behind lock-off-screen lock-not-idle lock-new-not-idle "
    "(the vsync lock, a row a slot; the last two: left out, the render thread still on the "
    "picture before)\n",
    "# columns: t_s kind stage scene replay frame on_gpu queued_ms cpu_ms interp_ms wait_ms "
    "acquire_ms upload_ms walk_ms bind_ms submit_ms present_ms readback_ms fence_ms gpu_ms "
    "vu_tris draws interval_ms rule\n",
};
#define HEADER_LINES ((uint32_t)(sizeof(kHeader) / sizeof(kHeader[0])) + 1u)

void pic_log_cursor_begin(const PicLog *L, PicLogCursor *c)
{
    memset(c, 0, sizeof(*c));
    c->end = pic_log_written(L);
    c->first = c->end > PIC_LOG_ROWS ? c->end - PIC_LOG_ROWS : 0u;
    c->at = c->first;
}

/* row number at into *r: false when it is being written or was
   overwritten since */
static bool take(const PicLog *L, uint32_t at, PicRow *r)
{
    const PicRow *slot = &L->rows[at & (PIC_LOG_ROWS - 1u)];
    const uint32_t s0 = __atomic_load_n(&slot->seq, __ATOMIC_ACQUIRE);

    if (s0 != at + 1u) {
        return false;
    }
    memcpy(r, slot, sizeof(*r));
    __atomic_thread_fence(__ATOMIC_ACQUIRE);
    return __atomic_load_n(&slot->seq, __ATOMIC_RELAXED) == s0;
}

size_t pic_log_read(const PicLog *L, PicLogCursor *c, char *buf, size_t n)
{
    size_t len = 0;

    if (c->done || n < PIC_LOG_LINE_MAX) {
        return 0;
    }
    while (n - len >= PIC_LOG_LINE_MAX) {
        if (c->header == 0) {
            const int k =
                snprintf(buf + len, n - len,
                         "# pictures: the last %u rows of the %u written (a ring of %u, oldest "
                         "first: a picture's row as its record was drained, up to two pictures "
                         "after its hand-over; a held row as its rule decided); the form: "
                         "docs/port/REPORT_READING.md \"The per-picture table\"\n",
                         (unsigned)(c->end - c->first), (unsigned)c->end, PIC_LOG_ROWS);
            len += k > 0 ? (size_t)k : 0u;
            c->header++;
        } else if (c->header < HEADER_LINES) {
            const char *h = kHeader[c->header - 1u];
            const size_t k = strlen(h);

            memcpy(buf + len, h, k);
            len += k;
            c->header++;
        } else if (c->at < c->end) {
            PicRow r;
            const uint32_t at = c->at++;

            if (take(L, at, &r)) {
                len += pic_log_row_text(L, &r, buf + len, n - len);
            } else {
                c->skipped++;
            }
        } else {
            const int k = snprintf(
                buf + len, n - len, "# end: %u rows, %u left out (changed while they were read)\n",
                (unsigned)(c->end - c->first - c->skipped), (unsigned)c->skipped);
            len += k > 0 ? (size_t)k : 0u;
            c->done = true;
            break;
        }
    }
    if (len < n) {
        buf[len] = '\0';
    }
    return len;
}

size_t pic_log_text(const PicLog *L, char *out, size_t cap)
{
    PicLogCursor c;
    size_t len = 0;

    pic_log_cursor_begin(L, &c);
    for (;;) {
        const size_t k = pic_log_read(L, &c, out + len, cap - len);

        if (k == 0) {
            break;
        }
        len += k;
    }
    if (len < cap) {
        out[len] = '\0';
    }
    return len;
}

/* --- the rate clause -------------------------------------------------------- */

/* the rate the pictures' times allow (0: neither known): the GPU's 1000 /
   G, and the CPU's: 1000 / C, or with pictures between frames (frameMs,
   the game frame's two periods) the game's steps and the pictures' reads
   one after another, (frame - S) / C pictures a frame (S the frame's steps'
   CPU, stepsMs; PERF: the closing step waits for the further picture's
   reads, so the most the chain allows at 2x is (2P - S) / C a frame) */
static double cpu_allowed(double cpuMs, double frameMs, double stepsMs)
{
    if (cpuMs <= 0.0) {
        return 0.0;
    }
    if (frameMs > 0.0 && stepsMs > 0.0 && stepsMs < frameMs) {
        return (frameMs - stepsMs) / cpuMs * 1000.0 / frameMs;
    }
    return 1000.0 / cpuMs;
}

static bool chained(double cpuMs, double frameMs, double stepsMs)
{
    return cpuMs > 0.0 && frameMs > 0.0 && stepsMs > 0.0 && stepsMs < frameMs;
}

static double allowed(double gpuMs, double cpuMs, double frameMs, double stepsMs)
{
    const double c = cpu_allowed(cpuMs, frameMs, stepsMs);
    const double g = gpuMs > 0.0 ? 1000.0 / gpuMs : 0.0;

    return c > 0.0 && g > 0.0 ? (c < g ? c : g) : c > 0.0 ? c : g;
}

double pic_rate_expected(double gpuMs, double cpuMs, double inForceFps, double frameMs,
                         double stepsMs)
{
    const double a = allowed(gpuMs, cpuMs, frameMs, stepsMs);

    return inForceFps > 0.0 && inForceFps < a ? inForceFps : a;
}

bool pic_rate_marked(double shownFps, double gpuMs, double cpuMs, double inForceFps, double frameMs,
                     double stepsMs)
{
    const double e = pic_rate_expected(gpuMs, cpuMs, inForceFps, frameMs, stepsMs);

    /* under 0.9 of it: 10 x shown against 9 x expected (no 0.9 rounding) */
    return e > 0.0 && shownFps * 10.0 < e * 9.0;
}

size_t pic_rate_clause(double shownFps, double gpuMs, double cpuMs, double inForceFps,
                       double frameMs, double stepsMs, char *out, size_t cap)
{
    Out o = {out, cap, 0, cap == 0};
    const double a = allowed(gpuMs, cpuMs, frameMs, stepsMs);
    const double e = pic_rate_expected(gpuMs, cpuMs, inForceFps, frameMs, stepsMs);

    if (cap != 0) {
        out[0] = '\0';
    }
    if (a <= 0.0) {
        return 0;
    }
    put(&o, "; rate: shown %.1f a second, the pictures' times allow %.1f ", shownFps, a);
    if (chained(cpuMs, frameMs, stepsMs)) {
        /* the reachable rate with pictures between frames (pic_log.h) */
        if (gpuMs >= 0.0) {
            put(&o, "(the lower of 1000 / G %.1f ms and ", gpuMs);
        } else {
            put(&o, "(G not timed; ");
        }
        put(&o,
            "the game's steps and the pictures' reads one after another, (%.1f - S %.1f ms) / C "
            "%.1f ms a frame of %.1f ms)",
            frameMs, stepsMs, cpuMs, frameMs);
    } else if (gpuMs >= 0.0) {
        put(&o, "(1000 / max(G %.1f ms, C %.1f ms))", gpuMs, cpuMs);
    } else {
        put(&o, "(1000 / C %.1f ms; G not timed)", cpuMs);
    }
    if (inForceFps > 0.0) {
        put(&o, ", the rate in force %.1f: %.0f %% of the lower", inForceFps, 100.0 * shownFps / e);
    } else {
        put(&o, ": %.0f %% of it", 100.0 * shownFps / e);
    }
    if (pic_rate_marked(shownFps, gpuMs, cpuMs, inForceFps, frameMs, stepsMs)) {
        put(&o, " <0.9");
    }
    if (o.over) {
        if (cap != 0) {
            out[0] = '\0';
        }
        return 0;
    }
    return o.len;
}

size_t pic_keep_clause(unsigned keepN, unsigned timedN, double keepMs, double drawnMs,
                       double drawnMedianMs, char *out, size_t cap)
{
    Out o = {out, cap, 0, cap == 0};

    if (cap != 0) {
        out[0] = '\0';
    }
    if (keepN == 0 || timedN < keepN) {
        return 0;
    }
    put(&o, "; keep frames: %u of the %u timed pictures, their GPU work %.1f ms a picture; ", keepN,
        timedN, keepMs);
    if (timedN > keepN) {
        put(&o, "the pictures drawn anew %.1f ms a picture (median %.1f ms)", drawnMs,
            drawnMedianMs);
    } else {
        put(&o, "no picture drawn anew timed");
    }
    if (o.over) {
        if (cap != 0) {
            out[0] = '\0';
        }
        return 0;
    }
    return o.len;
}

bool pic_rule_after_present(int rule)
{
    switch (rule) {
    case PIC_RULE_STEP_LATE:
    case PIC_RULE_STEP_OVERRUN:
    case PIC_RULE_STEP_BEHIND:
    case PIC_RULE_STEP_MISS:
    case PIC_RULE_ALLOWANCE:
        return true;
    default:
        return false;
    }
}

int pic_rule_orig_busy(int busyBy)
{
    return busyBy == PIC_BUSY_RENDER   ? PIC_RULE_ORIG_BUSY_RENDER
           : busyBy == PIC_BUSY_SLOT   ? PIC_RULE_ORIG_BUSY_SLOT
           : busyBy == PIC_BUSY_SUBMIT ? PIC_RULE_ORIG_BUSY_SUBMIT
                                       : PIC_RULE_ORIG_BUSY;
}
