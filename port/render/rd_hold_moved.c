/*
 * port/render/rd_hold_moved.c
 *
 * What moved the paused scene's lists key (rd_hold.h, docs/port/RENDER.md
 * "The paused scene's hold"): each paused picture's key is made with its
 * parts (every command's key, each list's length, the head's five) and
 * compared with the picture before's; the first part that differs is
 * counted under its kind for the 10 s line and named in the first lines.
 * Measuring only: the decision reads the key alone.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_hold.h"

static struct {
    uint64_t *buf[2];
    uint32_t cap[2];
    RdHoldKeyParts parts[2];
    int cur;   /* parts[cur] this picture's, parts[!cur] the one before's */
    bool have; /* the one before's parts are a paused picture's */
    /* the block's counts (the render thread's alone: the line reads them
       with __atomic) and the busiest list of the commands */
    uint64_t why[RD_HOLD_MOVED_COUNT];
    uint64_t byList[RD_HOLD_LIST];
    uint32_t said;
} s_m;

static void count(int why, int list)
{
    if (why >= 0 && why < RD_HOLD_MOVED_COUNT) {
        __atomic_add_fetch(&s_m.why[why], 1u, __ATOMIC_RELAXED);
    }
    if (list >= 0 && list < RD_HOLD_LIST) {
        __atomic_add_fetch(&s_m.byList[list], 1u, __ATOMIC_RELAXED);
    }
}

uint64_t rd__hold_moved_key(const RdFrame *f)
{
    uint32_t total = 0;
    for (int l = 0; l < RD_HOLD_LIST; l++) {
        total += f->lists[l].count;
    }
    const int k = s_m.cur;
    if (total > s_m.cap[k]) {
        const uint32_t want = total + total / 4u + 64u;
        uint64_t *g = realloc(s_m.buf[k], (size_t)want * sizeof(uint64_t));
        if (g) {
            s_m.buf[k] = g;
            s_m.cap[k] = want;
        }
    }
    RdHoldKeyParts *p = &s_m.parts[k];
    p->cmd = s_m.buf[k];
    p->cap = s_m.cap[k];
    const uint64_t key = rd__hold_lists_key_parts(f, p);
    if (s_m.have) {
        const RdHoldKeyParts *q = &s_m.parts[!k];
        int list = -1;
        uint32_t index = 0;
        int why = rd__hold_moved_where(q, p, &list, &index);
        const RdCmd *c = why == RD_HOLD_MOVED_CMD && list >= 0 && index < f->lists[list].count
                             ? &f->lists[list].cmds[index]
                             : NULL;
        const RdMeshRec *m =
            c && (c->type == RDC_MESH || c->type == RDC_SKINNED) ? rd__mesh_rec(c->u[0]) : NULL;
        if (m && m->transient) {
            why = RD_HOLD_MOVED_SCRATCH;
        }
        if (why != RD_HOLD_MOVED_NONE) {
            count(why, list);
            if (s_m.said < 8u || s_m.said % 500u == 0u) {
                char at[128] = "";
                if (list >= 0 && c) {
                    snprintf(at, sizeof(at), " at list %d command %u (type %u%s%.24s%s)", list,
                             index, (unsigned)c->type, m ? ", mesh \"" : "", m ? m->name : "",
                             m ? "\"" : "");
                } else if (list >= 0) {
                    snprintf(at, sizeof(at), " at list %d command %u", list, index);
                }
                rd__log("still scene: the lists key moved at frame %u: %s%s (the first 8, then "
                        "every 500th; %u so far)",
                        f->number, rd__hold_moved_text_of(why), at, s_m.said + 1u);
            }
            s_m.said++;
        }
    }
    s_m.have = p->valid;
    s_m.cur = !k;
    return key;
}

void rd__hold_moved_forget(void)
{
    s_m.have = false;
}

void rd__hold_moved_text(char *out, size_t cap)
{
    uint64_t w[RD_HOLD_MOVED_COUNT], any = 0;
    for (int k = 0; k < RD_HOLD_MOVED_COUNT; k++) {
        w[k] = __atomic_exchange_n(&s_m.why[k], 0, __ATOMIC_RELAXED);
        any += w[k];
    }
    int top = -1;
    uint64_t topN = 0;
    for (int l = 0; l < RD_HOLD_LIST; l++) {
        const uint64_t n = __atomic_exchange_n(&s_m.byList[l], 0, __ATOMIC_RELAXED);
        if (n > topN) {
            topN = n;
            top = l;
        }
    }
    if (cap == 0) {
        return;
    }
    out[0] = '\0';
    if (any == 0) {
        return;
    }
    char lst[48] = "";
    if (top >= 0) {
        snprintf(lst, sizeof(lst), "; list %d the most, %llu", top, (unsigned long long)topN);
    }
    snprintf(
        out, cap,
        "; the lists key moved %llu times from the paused picture before (%llu a command, "
        "%llu a scratch mesh's bytes, %llu a list's length, %llu the start state, %llu the "
        "camera, %llu the VU block, %llu the tick cameras, %llu the head's values, %llu not "
        "recorded%s)",
        (unsigned long long)any, (unsigned long long)w[RD_HOLD_MOVED_CMD],
        (unsigned long long)w[RD_HOLD_MOVED_SCRATCH], (unsigned long long)w[RD_HOLD_MOVED_LENGTH],
        (unsigned long long)w[RD_HOLD_MOVED_START], (unsigned long long)w[RD_HOLD_MOVED_CAMERA],
        (unsigned long long)w[RD_HOLD_MOVED_VU], (unsigned long long)w[RD_HOLD_MOVED_TICKCAMS],
        (unsigned long long)w[RD_HOLD_MOVED_HEAD], (unsigned long long)w[RD_HOLD_MOVED_UNKNOWN],
        lst);
}

void rd__hold_moved_shutdown(void)
{
    for (int k = 0; k < 2; k++) {
        free(s_m.buf[k]);
        s_m.buf[k] = NULL;
        s_m.cap[k] = 0;
    }
    memset(s_m.parts, 0, sizeof(s_m.parts));
    s_m.have = false;
}
