/* rd_beside.c: the changes kept while a picture's reads are open (rd_beside.h). */
#include "rd_beside.h"

#include <stdlib.h>
#include <string.h>
#include "ico_thread.h"
#include "rd_internal.h"
#include "rd_tex_phases.h"
#include "rd_thread.h"

typedef struct LaterOp {
    struct LaterOp *next;
    RdBesideFn fn;
    size_t bytes;
    uint64_t data[]; /* the caller's, 8-aligned */
} LaterOp;

static struct {
    LaterOp *head, *tail;
    uint64_t bytes, most;
    bool on;
    RdBesideStats st;
} s_lt;

static IcoMutex *s_recLk, *s_markLk;
/* this thread kept the changes in the queue; it is putting them in place */
static _Thread_local bool t_kept, t_applying;

bool rd__beside_on(void)
{
    return s_lt.on && rd_thread_host_on();
}

bool rd__beside_applying(void)
{
    return t_applying;
}

bool rd__game_side(void)
{
    return !rd_thread_on_render();
}

bool rd__beside_would(void)
{
    return s_lt.on && !t_applying && !rd_thread_on_render() && rd__reads_open();
}

bool rd__beside_held(void)
{
    return t_kept && s_lt.head != NULL;
}

void rd__beside_or_wait(void)
{
    if (!rd__beside_on()) {
        rd__texlock_wait();
    }
}

void rd__beside_apply(void)
{
    if (!t_kept || t_applying || s_lt.head == NULL || rd__reads_open()) {
        return;
    }
    const double t0 = rd__now_ms();
    t_applying = true;
    while (s_lt.head != NULL) {
        LaterOp *op = s_lt.head;
        s_lt.head = op->next;
        if (s_lt.head == NULL) {
            s_lt.tail = NULL;
        }
        op->fn(op->data);
        s_lt.bytes -= op->bytes;
        free(op);
    }
    t_applying = false;
    t_kept = false;
    const double ms = rd__now_ms() - t0;
    s_lt.st.applies++;
    s_lt.st.ms += ms;
    s_lt.st.maxMs = ms > s_lt.st.maxMs ? ms : s_lt.st.maxMs;
}

/* a change that could not be kept: the reads waited for, as before */
static void *waited(void)
{
    s_lt.st.full++;
    rd__texlock_own();
    rd__beside_apply();
    return NULL;
}

void *rd__beside(RdBesideFn fn, size_t size, size_t extra, bool go)
{
    if (rd_thread_on_render() || t_applying) {
        return NULL;
    }
    if (go) {
        rd__picture_go(); /* a picture kept back reads the state before the change */
    }
    if (!s_lt.on) {
        rd__texlock_own();
        return NULL;
    }
    if (!rd__reads_open()) {
        rd__beside_apply();
        return NULL;
    }
    const size_t bytes = sizeof(LaterOp) + size + extra;
    if (s_lt.bytes + bytes > s_lt.most) {
        static unsigned s_lines;
        if (++s_lines <= 8 || s_lines % 100 == 0) {
            rd__log("render thread: %.1f MB of changes kept for the next picture, and %.1f MB "
                    "more would pass the bound of %.1f MB: the game thread waits for the "
                    "picture's reads (%u so far)",
                    (double)s_lt.bytes / 1048576.0, (double)bytes / 1048576.0,
                    (double)s_lt.most / 1048576.0, s_lines);
        }
        return waited();
    }
    LaterOp *op = calloc(1, sizeof(LaterOp) + size);
    if (op == NULL) {
        return waited();
    }
    op->fn = fn;
    op->bytes = bytes;
    if (s_lt.tail != NULL) {
        s_lt.tail->next = op;
    } else {
        s_lt.head = op;
    }
    s_lt.tail = op;
    t_kept = true;
    s_lt.bytes += bytes;
    s_lt.st.ops++;
    s_lt.st.bytes += bytes;
    s_lt.st.maxBytes = s_lt.bytes > s_lt.st.maxBytes ? s_lt.bytes : s_lt.st.maxBytes;
    return op->data;
}

void rd__beside_start(void)
{
    static unsigned s_lines;
    const char *e = getenv("ICO_RD_DECOUPLE");
    uint64_t avail = 0;
    if (s_recLk == NULL) {
        s_recLk = ico_mutex_create();
    }
    if (s_markLk == NULL) {
        s_markLk = ico_mutex_create();
    }
    const bool off = e != NULL && strcmp(e, "0") == 0;
    s_lt.on = !off && s_recLk != NULL && s_markLk != NULL;
    const bool said = rd__tex_phases_available(&avail);
    s_lt.most = said ? avail / 8u : RD_BESIDE_BYTES;
    memset(&s_lt.st, 0, sizeof(s_lt.st));
    if (++s_lines > 8 && s_lines % 100 != 0) {
        return;
    }
    if (!s_lt.on) {
        rd__log("render thread: the game thread waits for a picture's reads before it changes "
                "what they read (%s)",
                off ? "ICO_RD_DECOUPLE=0" : "no lock could be made");
        return;
    }
    rd__log("render thread: the game thread does not wait for a picture's reads: what it changes "
            "meanwhile is kept and put in place before the next picture is handed over, up to "
            "%.0f MB (%s)",
            (double)s_lt.most / 1048576.0,
            said ? "an eighth of the memory available now"
                 : "the system does not say how much memory is available");
}

void rd__beside_take(RdBesideStats *out)
{
    *out = s_lt.st;
    memset(&s_lt.st, 0, sizeof(s_lt.st));
}

void rd__rec_lock(void)
{
    if (s_recLk != NULL) {
        ico_mutex_lock(s_recLk);
    }
}

void rd__rec_unlock(void)
{
    if (s_recLk != NULL) {
        ico_mutex_unlock(s_recLk);
    }
}

void rd__mark_lock(void)
{
    if (s_markLk != NULL) {
        ico_mutex_lock(s_markLk);
    }
}

void rd__mark_unlock(void)
{
    if (s_markLk != NULL) {
        ico_mutex_unlock(s_markLk);
    }
}
