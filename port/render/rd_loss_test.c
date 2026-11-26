/* rd_loss_test.c: the loss dump's copies of the start-up checks' frames
 * (rd_loss_test.h).
 *
 * The copies are taken and freed on the thread that calls rd__replay_frame
 * (the game's, or the window's at the start) and read by the loss dump on
 * the game or the watchdog's thread: the slots under one spin lock, a
 * write of a copy to its file inside it (the taker waits for it only at a
 * loss). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host_fs.h"
#include "rd_internal.h"
#include "rd_loss_test.h"
#include "rd_passring.h"
#include "rd_shape.h" /* rd__shape_test_now */
#include "rhi.h"

#if RD_LOSS_TEST_SLOTS != RHI_FRAMES_IN_FLIGHT + 1
#error "RD_LOSS_TEST_SLOTS is RHI_FRAMES_IN_FLIGHT + 1"
#endif

typedef struct LtSlot {
    void *buf;
    size_t len;
    uint32_t replay; /* 0: taken, its replay not begun yet */
    uint32_t order;  /* the take's serial: the oldest is the least */
    const char *test;
} LtSlot;

static struct {
    LtSlot slot[RD_LOSS_TEST_SLOTS];
    uint32_t serial;
    uint32_t before; /* the pass ring's newest replay at the take */
    uint32_t play;   /* game frames' replays since the start */
    bool freed;
    uint32_t made, big, failed;
    double ms, maxMs;
    size_t maxLen;
} s_lt;

static uint32_t s_ltLock;

static void lock(void)
{
    while (__atomic_exchange_n(&s_ltLock, 1u, __ATOMIC_ACQUIRE) != 0u) {}
}

static void unlock(void)
{
    __atomic_store_n(&s_ltLock, 0u, __ATOMIC_RELEASE);
}

static uint32_t newestReplay(void)
{
    const uint32_t n = rd_passring_replay_count();
    const RdPassReplay *r = n ? rd_passring_replay_get(n - 1u) : NULL;
    return r ? r->replay : 0u;
}

/* frees every copy (under the lock) */
static void freeAll(void)
{
    for (int i = 0; i < RD_LOSS_TEST_SLOTS; i++) {
        free(s_lt.slot[i].buf);
        memset(&s_lt.slot[i], 0, sizeof(s_lt.slot[i]));
    }
}

int rd__loss_test_take(const RdFrame *f, bool present)
{
    if (f == NULL) {
        return -1;
    }
    if (f->number != 0u) {
        /* a game frame: after RD_LOSS_TEST_KEEP_PLAY of them every check's
           replay is fenced (each replay waits for its slot), the copies go */
        if (!s_lt.freed && ++s_lt.play >= RD_LOSS_TEST_KEEP_PLAY) {
            lock();
            int held = 0;
            for (int i = 0; i < RD_LOSS_TEST_SLOTS; i++) {
                held += s_lt.slot[i].buf != NULL;
            }
            freeAll();
            s_lt.freed = true;
            unlock();
            rd__log("start-up check copies for the loss dump: %u made (%u over %u KB, %u not "
                    "made), the largest %u KB, %.1f ms in all (the longest %.2f ms); the %d held "
                    "freed as play went on",
                    s_lt.made, s_lt.big, (unsigned)(RD_LOSS_TEST_COPY_MAX >> 10), s_lt.failed,
                    (unsigned)(s_lt.maxLen >> 10), s_lt.ms, s_lt.maxMs, held);
        }
        return -1;
    }
    if (present || s_lt.freed) {
        return -1; /* a presented empty picture, or play has begun */
    }
    const double t0 = rd__now_ms();
    void *buf = NULL;
    size_t len = 0;
    bool big = false;
    const bool ok = rd__dump_frame_copy(f, RD_LOSS_TEST_COPY_MAX, &buf, &len, &big);
    const double ms = rd__now_ms() - t0;
    lock();
    s_lt.ms += ms;
    s_lt.maxMs = ms > s_lt.maxMs ? ms : s_lt.maxMs;
    if (!ok) {
        s_lt.big += big;
        s_lt.failed += !big;
        unlock();
        return -1;
    }
    s_lt.made++;
    s_lt.maxLen = len > s_lt.maxLen ? len : s_lt.maxLen;
    /* the oldest slot (an empty one first) */
    int k = 0;
    for (int i = 1; i < RD_LOSS_TEST_SLOTS; i++) {
        const LtSlot *a = &s_lt.slot[i], *b = &s_lt.slot[k];
        if (b->buf != NULL && (a->buf == NULL || a->order < b->order)) {
            k = i;
        }
    }
    free(s_lt.slot[k].buf);
    s_lt.slot[k].buf = buf;
    s_lt.slot[k].len = len;
    s_lt.slot[k].replay = 0;
    s_lt.slot[k].order = ++s_lt.serial;
    s_lt.slot[k].test = rd__shape_test_now();
    s_lt.before = newestReplay();
    unlock();
    return k;
}

void rd__loss_test_stamp(int slot)
{
    if (slot < 0 || slot >= RD_LOSS_TEST_SLOTS) {
        return;
    }
    const uint32_t now = newestReplay();
    lock();
    LtSlot *s = &s_lt.slot[slot];
    if (s->buf != NULL && now != s_lt.before) {
        s->replay = now;
    } else if (s->buf != NULL) {
        /* its replay never began (the device lost at the slot's wait): it
           never reached the GPU */
        free(s->buf);
        memset(s, 0, sizeof(*s));
    }
    unlock();
}

void rd__loss_test_reset(void)
{
    lock();
    freeAll();
    s_lt.freed = false;
    s_lt.play = 0;
    unlock();
}

/* the slots held, oldest first, into idx; their count */
static int heldOrder(int idx[RD_LOSS_TEST_SLOTS])
{
    int n = 0;
    for (int i = 0; i < RD_LOSS_TEST_SLOTS; i++) {
        if (s_lt.slot[i].buf != NULL) {
            int k = n++;
            while (k > 0 && s_lt.slot[idx[k - 1]].order > s_lt.slot[i].order) {
                idx[k] = idx[k - 1];
                k--;
            }
            idx[k] = i;
        }
    }
    return n;
}

void rd_loss_test_info(RdLossTestInfo *out)
{
    memset(out, 0, sizeof(*out));
    RhiGpuProgress p;
    memset(&p, 0, sizeof(p));
    const bool known = rhi_gpu_progress(&p);
    int idx[RD_LOSS_TEST_SLOTS];
    lock();
    out->held = heldOrder(idx);
    for (int i = 0; i < out->held; i++) {
        const LtSlot *s = &s_lt.slot[idx[i]];
        out->replay[i] = s->replay;
        out->kb[i] = (uint32_t)((s->len + 1023u) >> 10);
        out->test[i] = s->test;
    }
    out->made = s_lt.made;
    out->big = s_lt.big;
    out->failed = s_lt.failed;
    out->ms = s_lt.ms;
    out->maxMs = s_lt.maxMs;
    out->maxKB = (uint32_t)((s_lt.maxLen + 1023u) >> 10);
    out->freed = s_lt.freed;
    unlock();
    out->pick = rd_loss_test_choose(out->replay, out->held, known ? p.lostReplay : 0u,
                                    known ? p.openReplay : 0u, &out->how);
}

bool rd_loss_test_write(int i, const char *path)
{
    int idx[RD_LOSS_TEST_SLOTS];
    bool ok = false;
    lock();
    const int n = heldOrder(idx);
    if (i >= 0 && i < n && path != NULL) {
        const LtSlot *s = &s_lt.slot[idx[i]];
        FILE *fp = ico_fopen(path, "wb");
        ok = fp != NULL && fwrite(s->buf, 1, s->len, fp) == s->len;
        if (fp != NULL) {
            ok = fclose(fp) == 0 && ok;
        }
    }
    unlock();
    return ok;
}
