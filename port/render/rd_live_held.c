/* rd_live_held.c: the held targets' bytes kept with a live picture and
 * written back before its quiet redraws (rd_live_held.h). */
#include "rd_live_held.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_layer.h"

/* ------------------------------------------------------------- the plan */

/* the targets a tick's first present writes for its later ones */
static const uint32_t kHeldSlots[] = {RD_TARGET_FEED_HELD, RD_TARGET_DISPLAY_HELD,
                                      RD_TARGET_WORK3_HELD, RD_LAYER_SLOT_PRE_HELD};

uint32_t rd_live_held_slot(uint32_t id)
{
    return (id & 0xFFFFu) - 1u;
}

uint32_t rd_live_held_id(uint32_t slot)
{
    if (slot < (uint32_t)RD_TARGET_COUNT) {
        return rd_target((RdTargetId)slot).id;
    }
    return slot < (uint32_t)RD_MAX_TARGETS ? rd__layer_id((int)slot) : 0u;
}

const char *rd_live_held_name(uint32_t slot)
{
    if (slot < (uint32_t)RD_TARGET_COUNT) {
        return rd__target_name(rd_target((RdTargetId)slot).id);
    }
    const char *n = slot < (uint32_t)RD_MAX_TARGETS ? rd__layer_slot_name(slot) : NULL;
    return n ? n : "a target";
}

/* the frame's commands in order with their state: visit returns true to stop */
typedef bool (*Visit)(const RdCmd *c, const RdStateBlock *st, int l, uint32_t i, void *user);

static void walk(const RdFrame *f, Visit fn, void *user)
{
    RdStateBlock st = f->startState;
    for (int l = rd__first_list((int)f->keep); l < RD_LIST_COUNT; l++) {
        const RdCmdList *cl = &f->lists[l];
        for (uint32_t i = 0; i < cl->count; i++) {
            const RdCmd *c = &cl->cmds[i];
            if (rd__apply_state(&st, c)) {
                continue;
            }
            if (fn(c, &st, l, i, user)) {
                return;
            }
        }
    }
}

typedef struct Touch {
    uint32_t id;
    int stopL; /* the place to stop at (-1 none) */
    uint32_t stopI;
    /* found */
    int l;
    uint32_t i;
    int reads, writes;
    const RdCmd *c;
    /* after the first touch: a later write of id */
    int laterWrite;
} Touch;

static bool firstTouch(const RdCmd *c, const RdStateBlock *st, int l, uint32_t i, void *user)
{
    Touch *t = user;
    if (t->stopL >= 0 && l == t->stopL && i == t->stopI) {
        return true;
    }
    if (t->c != NULL) {
        t->laterWrite |= rd__interp_writes(c, st, t->id) != 0;
        return t->laterWrite != 0;
    }
    const int r = rd__interp_reads(c, st, t->id), w = rd__interp_writes(c, st, t->id);
    if (r || w) {
        t->c = c;
        t->l = l;
        t->i = i;
        t->reads = r;
        t->writes = w;
        return t->stopL >= 0; /* "touched before" asks the first alone */
    }
    return false;
}

int rd_live_held_plan(const RdFrame *f, RdLiveHeldPlan *out, int max, const char **why)
{
    static char text[160];
    if (why) {
        *why = NULL;
    }
    if (!f) {
        return 0;
    }
    int n = 0;
    for (size_t k = 0; k < sizeof(kHeldSlots) / sizeof(kHeldSlots[0]); k++) {
        const uint32_t h = rd_live_held_id(kHeldSlots[k]);
        if (h == 0) {
            continue;
        }
        Touch t;
        memset(&t, 0, sizeof(t));
        t.id = h;
        t.stopL = -1;
        walk(f, firstTouch, &t);
        if (t.c == NULL) {
            continue;
        }
        uint32_t also = 0;
        if (t.reads) {
            if (t.writes || t.laterWrite) {
                snprintf(text, sizeof(text),
                         "%s is written after the frame reads it, so its bytes at the frame's end "
                         "are not the ones it read",
                         rd_live_held_name(kHeldSlots[k]));
                if (why) {
                    *why = text;
                }
                return -1;
            }
        } else {
            /* the tick's first present's head copy: X into H, X untouched
               before it, H not written again */
            const RdCmd *c = t.c;
            if (c->type != RDC_COPY || c->u[1] != h || c->u[0] == 0 || c->u[0] == h ||
                t.laterWrite) {
                continue;
            }
            Touch x;
            memset(&x, 0, sizeof(x));
            x.id = c->u[0];
            x.stopL = t.l;
            x.stopI = t.i;
            walk(f, firstTouch, &x);
            if (x.c != NULL) {
                continue;
            }
            also = c->u[0];
        }
        if (n >= max) {
            snprintf(text, sizeof(text), "more than %d held targets", max);
            if (why) {
                *why = text;
            }
            return -1;
        }
        out[n].held = h;
        out[n].also = also;
        out[n].list = t.l;
        out[n].cmd = t.i;
        n++;
    }
    return n;
}

/* ------------------------------------------------------- the write back */

static struct {
    int on;
    RhiBuffer buf;
    int n;
    RdLiveHeldEntry e[RD_LIVE_HELD_MAX];
    uint32_t done;
    const char *why;
} s_r;

void rd_live_held_restore_on(RhiBuffer buf, const RdLiveHeld *h)
{
    memset(&s_r, 0, sizeof(s_r));
    if (!h || h->n <= 0 || h->n > RD_LIVE_HELD_MAX || !buf.id) {
        return;
    }
    s_r.on = 1;
    s_r.buf = buf;
    s_r.n = h->n;
    memcpy(s_r.e, h->e, sizeof(s_r.e));
}

void rd_live_held_restore_off(void)
{
    memset(&s_r, 0, sizeof(s_r));
}

uint32_t rd_live_held_restore_status(const char **why)
{
    if (why) {
        *why = s_r.why;
    }
    return s_r.done;
}

/* a kept target's record, live at its kept size and four bytes a texel */
static RdTargetRec *restoreTarget(uint32_t slot, const RdLiveHeldEntry *e)
{
    static char text[160];
    RdTargetRec *t = rd__target_rec(rd_live_held_id(slot));
    const char *what = NULL;
    if (!t || !t->live || !t->color.id) {
        what = "is not made here";
    } else if (t->tw != e->w || t->th != e->h) {
        what = "is not of its kept size here";
    } else if (t->format != RHI_FMT_RGBA8_UNORM && t->format != RHI_FMT_RGBA8_UINT) {
        what = "is not of a four-byte format";
    }
    if (what) {
        snprintf(text, sizeof(text), "%s %s", rd_live_held_name(slot), what);
        s_r.why = text;
        return NULL;
    }
    return t;
}

void rd__live_held_restore_head(void)
{
    if (!s_r.on) {
        return;
    }
    const RhiCommandList cl = rd__replay_cl();
    if (!cl.id) {
        s_r.why = "no command list at the replay's head";
        return;
    }
    const uint32_t pa = rhi_limits()->copyRowPitchAlign ? rhi_limits()->copyRowPitchAlign : 1u;
    const uint32_t oa = rhi_limits()->copyOffsetAlign ? rhi_limits()->copyOffsetAlign : 1u;
    RdTargetRec *dst[RD_LIVE_HELD_MAX][2];
    for (int k = 0; k < s_r.n; k++) {
        const RdLiveHeldEntry *e = &s_r.e[k];
        if ((e->w * 4u) % pa != 0 || e->offset % oa != 0) {
            s_r.why = "the copy's row pitch or offset is not one the device takes";
            return;
        }
        dst[k][0] = restoreTarget(e->slot, e);
        dst[k][1] = NULL;
        if (!dst[k][0]) {
            return;
        }
        if (e->alsoSlot != RD_LIVE_HELD_NONE) {
            dst[k][1] = restoreTarget(e->alsoSlot, e);
            if (!dst[k][1]) {
                return;
            }
        }
    }
    for (int k = 0; k < s_r.n; k++) {
        const RdLiveHeldEntry *e = &s_r.e[k];
        for (int j = 0; j < 2; j++) {
            RdTargetRec *t = dst[k][j];
            if (!t) {
                continue;
            }
            const RhiState was =
                t->colorState == RHI_STATE_UNDEFINED ? RHI_STATE_SHADER_READ : t->colorState;
            rd__transition(cl, t->color, &t->colorState, RHI_STATE_COPY_DST);
            rhi_cmd_copy_buffer_to_texture(cl, s_r.buf, e->offset, e->w * 4u, t->color, 0,
                                           (RhiRect){0, 0, e->w, e->h});
            rd__transition(cl, t->color, &t->colorState, was);
        }
    }
    s_r.done++;
}

/* ------------------------------------------------------- what is not kept */

int rd_live_held_unkept(const RdFrame *f, const RdLiveHeld *kept, char *out, size_t cap)
{
    int n = 0;
    size_t at = 0;
    if (cap) {
        out[0] = '\0';
    }
    for (uint32_t slot = 0; f && slot < (uint32_t)RD_TARGET_COUNT; slot++) {
        bool isKept = false;
        for (int k = 0; kept && k < kept->n; k++) {
            isKept |= kept->e[k].slot == slot || kept->e[k].alsoSlot == slot;
        }
        if (isKept) {
            continue;
        }
        Touch t;
        memset(&t, 0, sizeof(t));
        t.id = rd_live_held_id(slot);
        t.stopL = -1;
        walk(f, firstTouch, &t);
        if (t.c == NULL || !t.reads) {
            continue;
        }
        n++;
        if (at < cap) {
            const int w =
                snprintf(out + at, cap - at, "%s%s", at ? ", " : "", rd_live_held_name(slot));
            at += w > 0 ? (size_t)w : 0u;
        }
    }
    return n;
}

/* ------------------------------------------------ the bench's history */

int rd_live_held_take(const RdFrame *f, RdLiveHeld *h, char *names, size_t cap, int *over)
{
    static char text[160];
    memset(h, 0, sizeof(*h));
    *over = 0;
    size_t at = 0;
    if (cap) {
        names[0] = '\0';
    }
    if (!f) {
        return 0;
    }
    /* the frame's read-first targets: the scene's and the display layer's */
    uint32_t slots[RD_TARGET_COUNT + RD_LAYER_SLOTS];
    int n = 0;
    for (uint32_t k = 0; k < (uint32_t)RD_TARGET_COUNT + RD_LAYER_SLOTS; k++) {
        const uint32_t slot = k < (uint32_t)RD_TARGET_COUNT
                                  ? k
                                  : (uint32_t)RD_LAYER_SLOT_FIRST + (k - RD_TARGET_COUNT);
        const uint32_t id = rd_live_held_id(slot);
        if (id == 0) {
            continue;
        }
        Touch t;
        memset(&t, 0, sizeof(t));
        t.id = id;
        t.stopL = -1;
        walk(f, firstTouch, &t);
        if (t.c == NULL || !t.reads) {
            continue;
        }
        if (n < RD_LIVE_HELD_MAX) {
            slots[n++] = slot;
        } else {
            ++*over;
            if (at < cap) {
                const int w = snprintf(names + at, cap - at, "%s%s",
                                       *over == 1 ? "; not kept: " : ", ", rd_live_held_name(slot));
                at += w > 0 ? (size_t)w : 0u;
            }
        }
    }
    if (n == 0) {
        return 0;
    }
    const uint32_t pa = rhi_limits()->copyRowPitchAlign ? rhi_limits()->copyRowPitchAlign : 1u;
    const uint32_t oa = rhi_limits()->copyOffsetAlign ? rhi_limits()->copyOffsetAlign : 1u;
    size_t len = 0;
    RdTargetRec *rec[RD_LIVE_HELD_MAX];
    for (int k = 0; k < n; k++) {
        RdTargetRec *t = rd__target_rec(rd_live_held_id(slots[k]));
        const char *what = NULL;
        if (!t || !t->live || !t->color.id) {
            what = "is not made here";
        } else if (t->format != RHI_FMT_RGBA8_UNORM && t->format != RHI_FMT_RGBA8_UINT) {
            what = "is not of a four-byte format";
        } else if ((t->tw * 4u) % pa != 0) {
            what = "has rows the copy's row pitch does not take";
        }
        if (what) {
            snprintf(text, sizeof(text), "%s %s", rd_live_held_name(slots[k]), what);
            h->why = text;
            return -1;
        }
        rec[k] = t;
        len = (len + oa - 1u) / oa * oa;
        h->e[k].slot = slots[k];
        h->e[k].alsoSlot = RD_LIVE_HELD_NONE;
        h->e[k].w = t->tw;
        h->e[k].h = t->th;
        h->e[k].offset = (uint32_t)len;
        len += (size_t)t->tw * t->th * 4u;
    }
    h->bytes = (uint8_t *)malloc(len);
    if (!h->bytes) {
        h->why = "no memory for the history's bytes";
        return -1;
    }
    h->len = len;
    for (int k = 0; k < n; k++) {
        RdTargetRec *t = rec[k];
        const size_t size = (size_t)t->tw * t->th * 4u;
        if (!rd__read_rhi_texture(t->color, &t->colorState, t->tw, t->th, h->bytes + h->e[k].offset,
                                  size)) {
            snprintf(text, sizeof(text), "%s could not be read back", rd_live_held_name(slots[k]));
            h->why = text;
            free(h->bytes);
            h->bytes = NULL;
            h->len = 0;
            return -1;
        }
    }
    h->n = n;
    /* the names first, the ones not kept after them */
    char tail[256];
    snprintf(tail, sizeof(tail), "%s", cap ? names : "");
    at = 0;
    for (int k = 0; k < n && at < cap; k++) {
        const int w = snprintf(names + at, cap - at, "%s%s %ux%u", k ? ", " : "",
                               rd_live_held_name(slots[k]), h->e[k].w, h->e[k].h);
        at += w > 0 ? (size_t)w : 0u;
    }
    if (at < cap && tail[0]) {
        snprintf(names + at, cap - at, "%s", tail);
    }
    return n;
}
