/* rd_shape_live.c: the draw shape audit's hooks in the renderer (rd_shape.h).
 *
 * One RdShape for the process.  The draws are noted on the render thread,
 * the replays begin on the caller's thread (rd_thread.c rd__replay_frame,
 * which waits for its replay), the window takes the block's tally on its
 * own thread and the loss dump prints the ring on the game or the
 * watchdog's thread: every access under one spin lock (uncontended but at
 * those moments: an atomic exchange a noted draw). */
#include <stdio.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_passring.h"
#include "rd_shape.h"
#include "rd_vu_compact.h"    /* rd__attempt_selftest_name */
#include "rd_vu_skin_check.h" /* rd__vu_prepass_selftest_running */

static RdShape s_sh = {.test = -1, .open = -1};
static uint32_t s_lock;

static void lock(void)
{
    while (__atomic_exchange_n(&s_lock, 1u, __ATOMIC_ACQUIRE) != 0u) {}
}

static void unlock(void)
{
    __atomic_store_n(&s_lock, 0u, __ATOMIC_RELEASE);
}

const char *rd__shape_test_now(void)
{
    const char *a = rd__attempt_selftest_name();
    if (a != NULL) {
        return a;
    }
    /* the record's own test, the index compaction's own inside it */
    return rd__vu_prepass_selftest_running() ? "the VU pre-pass record's" : NULL;
}

void rd__shape_begin(uint32_t frame)
{
    char line[1400];
    lock();
    const bool wrote = rd_shape_begin(&s_sh, frame, rd__shape_test_now(), line, sizeof line);
    unlock();
    if (wrote) {
        rd__log("%s", line);
    }
}

static void note(int path, uint32_t first, uint32_t count, uint32_t lo, uint32_t hi)
{
    if (rd__pipeline_gathering()) {
        return; /* a replay that only names pipelines: nothing drawn */
    }
    const uint32_t replay = rd__passring_replay_now(), frame = rd__passring_frame_now();
    const uint64_t seq = rd__passring_seq_now();
    const int list = rd__passring_list_now();
    lock();
    rd_shape_draw(&s_sh, path, replay, frame, seq, list, first, count, lo, hi);
    unlock();
}

void rd__shape_cmp_draw(uint32_t first, uint32_t count, uint32_t lo, uint32_t hi)
{
    note(RD_SHAPE_CMP, first, count, lo, hi);
}

void rd__shape_note(int path)
{
    note(path, 0u, 0u, 0u, 0u);
}

void rd__shape_cmp_fillers(uint32_t replay, uint32_t read, uint32_t fillers)
{
    lock();
    rd_shape_fillers(&s_sh, replay, read, fillers);
    unlock();
}

void rd__shape_shutdown(void)
{
    lock();
    rd_shape_reset(&s_sh);
    unlock();
}

bool rd_shape_block_line(char *out, size_t cap)
{
    lock();
    const size_t n = rd_shape_block_text(&s_sh, out, cap);
    unlock();
    return n > 0;
}

void rd_shape_print(FILE *fp)
{
    /* a copy under the lock, printed after it (the render thread is not
       kept waiting on the file) */
    static RdShape c;
    lock();
    c = s_sh;
    unlock();
    const uint64_t n = c.ringN < RD_SHAPE_RING ? c.ringN : RD_SHAPE_RING;
    char line[600];
    fprintf(fp,
            "rd: shapes at the loss: the last %llu render passes with a draw of an optional path "
            "(of %llu), oldest first; the replays now: %s%s\n",
            (unsigned long long)n, (unsigned long long)c.ringN,
            c.ctx == RD_SHAPE_CTX_TEST && c.test >= 0 ? c.testName[c.test]
            : c.ctx == RD_SHAPE_CTX_PLAY              ? "play"
                                                      : "another check of the renderer's",
            c.ctx == RD_SHAPE_CTX_TEST ? " start-up test" : "");
    for (uint64_t i = c.ringN - n; i < c.ringN; i++) {
        (void)rd_shape_pass_text(&c.ring[i % RD_SHAPE_RING], line, sizeof line);
        fprintf(fp, "rd: shape pass: %s\n", line);
    }
    if (c.ctx == RD_SHAPE_CTX_TEST && c.test >= 0) {
        (void)rd_shape_tally_text(&c.tests[c.test], line, sizeof line);
        fprintf(fp, "rd: shapes at the loss: %s start-up test so far: %s\n", c.testName[c.test],
                line);
    }
    (void)rd_shape_tally_text(&c.play, line, sizeof line);
    fprintf(fp, "rd: shapes at the loss: play so far: %s\n", line);
}
