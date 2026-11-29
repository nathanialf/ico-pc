/* rd_overlap_live.c: the gap in numbers, the renderer's own (rd_overlap.h,
 * "the renderer's own"): one RdOverlap under a spin lock, fed by the render
 * thread (a record's start, the frame slot's waits, the uploads) and by the
 * thread that hands each picture to the GPU, read by the window's thread
 * once a 10 s block.  The reads are rhi_submitted_finished's (no wait). */
#include "rd_overlap.h"

#include <string.h>

#include "rd_internal.h"

static RdOverlap s_ov;
static char s_lock;
/* the render thread's: the replay being recorded */
static RdOverlapNote s_note;
/* pictures whose record ended (their job made) and pictures handed over:
   one recorded and not handed over is queued */
static uint64_t s_recorded, s_handed;

static void lk(void)
{
    while (__atomic_test_and_set(&s_lock, __ATOMIC_ACQUIRE)) {}
}

static void ulk(void)
{
    __atomic_clear(&s_lock, __ATOMIC_RELEASE);
}

static int readEnd(uint64_t value, void *user)
{
    (void)user;
    uint64_t v = value;
    return rhi_submitted_finished(&v); /* -1 without a device or a counter to read */
}

void rd__overlap_recording(void)
{
    const bool queued = __atomic_load_n(&s_recorded, __ATOMIC_ACQUIRE) >
                        __atomic_load_n(&s_handed, __ATOMIC_ACQUIRE);
    memset(&s_note, 0, sizeof(s_note));
    s_note.recordMs = rd__now_ms();
    s_note.slot = (uint8_t)(rhi_frame_slot() % RHI_FRAMES_IN_FLIGHT);
    lk();
    s_note.beforeAtRecord = rd_overlap_before(&s_ov, s_note.recordMs, queued, readEnd, NULL);
    ulk();
}

uint8_t rd__overlap_before_now(void)
{
    return s_note.beforeAtRecord;
}

void rd__overlap_waited(double t0Ms)
{
    const double now = rd__now_ms();
    lk();
    rd_overlap_observe(&s_ov, now, now - t0Ms >= RD_OV_BLOCKED_MS, readEnd, NULL);
    ulk();
}

void rd__overlap_write(int kind, uint64_t bytes)
{
    if (kind >= 0 && kind < RD_OV_KINDS) {
        s_note.writes[kind]++;
        s_note.bytes[kind] += bytes;
    }
}

void rd__overlap_in_place(uint64_t bytes)
{
    s_note.inPlace++;
    s_note.inPlaceBytes += bytes;
}

void rd__overlap_take(RdOverlapNote *out)
{
    s_note.replay = g_rdPerf.replay;
    s_note.arenaReads = g_rdPerf.vuDraws > 0;
    s_note.record = g_rdPerf.vuPreDraws > 0;
    s_note.writes[RD_OV_REC] = s_note.record;
    *out = s_note;
    memset(&s_note, 0, sizeof(s_note)); /* a replay without a record start notes nothing */
    __atomic_add_fetch(&s_recorded, 1u, __ATOMIC_RELEASE);
}

void rd__overlap_hand(const RdOverlapNote *n)
{
    const double now = rd__now_ms();
    lk();
    rd_overlap_hand(&s_ov, n, now, readEnd, NULL);
    ulk();
    __atomic_add_fetch(&s_handed, 1u, __ATOMIC_RELEASE);
}

void rd__overlap_kept(uint64_t value)
{
    lk();
    rd_overlap_kept(&s_ov, value);
    ulk();
}

void rd__overlap_reset(void)
{
    lk();
    rd_overlap_reset(&s_ov);
    ulk();
    memset(&s_note, 0, sizeof(s_note));
    __atomic_store_n(&s_recorded, 0u, __ATOMIC_RELEASE);
    __atomic_store_n(&s_handed, 0u, __ATOMIC_RELEASE);
}

int rd_overlap_block_take(char *out, size_t size)
{
    static RdOverlapBlock b; /* the copy (4 KB) formatted outside the lock */
    lk();
    b = s_ov.b;
    rd_overlap_block_reset(&s_ov);
    ulk();
    return rd_overlap_text(&b, out, size);
}

bool rd_overlap_now(uint32_t replay, RdOverlapNow *out)
{
    memset(out, 0, sizeof(*out));
    bool found = false;
    lk();
    for (int i = 0; i < RD_OV_OPEN && !found; i++) {
        const RdOverlapPic *p = &s_ov.pic[i];
        if (p->seq == 0 || p->n.replay != replay) {
            continue;
        }
        found = true;
        out->beforeAtRecord = p->n.beforeAtRecord;
        out->beforeAtSubmit = p->beforeAtSubmit;
        for (int k = 0; k < RD_OV_KINDS; k++) {
            out->writes[k] = p->n.writes[k];
            out->bytes[k] = p->n.bytes[k];
            out->over[k] = p->reader[k] != 0 ? p->n.writes[k] : 0u;
            out->gapMs[k] = -1.0;
            const RdOverlapPic *r = &s_ov.pic[p->reader[k] % RD_OV_OPEN];
            if (p->reader[k] != 0 && r->seq == p->reader[k] && r->endMs > 0.0) {
                out->gapMs[k] = r->endMs - p->submitMs;
            }
        }
        out->inPlace = p->n.inPlace;
        out->inPlaceOver = p->reader[RD_OV_MESH] != 0 ? p->n.inPlace : 0u;
    }
    ulk();
    return found;
}

const char *rd_overlap_before_words(uint8_t before)
{
    switch (before) {
    case RD_OV_BEFORE_DONE:
        return "finished";
    case RD_OV_BEFORE_RUNNING:
        return "running on the GPU";
    case RD_OV_BEFORE_QUEUED:
        return "not yet handed to the GPU";
    case RD_OV_BEFORE_UNKNOWN:
        return "not known (the backend cannot read it)";
    default:
        return "none (the first)";
    }
}
