/* rd_tex_need.c: the changed textures no draw samples (rd_tex_need.h). */
#include "rd_tex_need.h"

#include <stdio.h>

#include "rd_internal.h"
#include "rd_tex.h"
#include "rd_tex_decode.h"

/* a texture is named in the log at this many changes left: one behind the
   camera for a moment says nothing */
#define SAY_AT 8u

/* the window reads the counts (relaxed atomics) */
static struct {
    bool off;
    uint32_t left, undecoded; /* since the start */
    uint32_t saidLeft, saidUndecoded;
    uint32_t waiting; /* textures, at the last replay */
    uint32_t missed, lines, backLines;
} s_nd;

#define LOAD(x) __atomic_load_n(&(x), __ATOMIC_RELAXED)
#define STORE(x, v) __atomic_store_n(&(x), (v), __ATOMIC_RELAXED)
#define ADD(x, v) (void)__atomic_fetch_add(&(x), (v), __ATOMIC_RELAXED)

/* the first 16 lines of a kind, then every 100th */
static bool sayIt(uint32_t *n)
{
    ++*n;
    return *n <= 16u || *n % 100u == 0u;
}

void rd__tex_need_off(bool off)
{
    s_nd.off = off;
}

bool rd__tex_need_waits(const RdTexRec *t)
{
    return t->dirty && t->left && t->leftAt == g_rd.replayCounter;
}

uint32_t rd__tex_need_missed(void)
{
    return LOAD(s_nd.missed);
}

uint32_t rd__tex_need_left(void)
{
    return LOAD(s_nd.left);
}

/* one more change of t passed over: the log's line at the 8th */
static void passed(RdTexRec *t)
{
    if (++t->leftChanges == SAY_AT && sayIt(&s_nd.lines)) {
        rd__log("texture \"%s\" (%ux%u): its content changes, but no draw of the picture samples "
                "it: not uploaded until one does (number %u of these)",
                t->name, t->w, t->h, s_nd.lines);
    }
}

void rd__tex_need_passed(RdTexRec *t)
{
    if (t->left) { /* else two changes between two replays */
        ADD(s_nd.left, 1u);
        passed(t);
    }
}

void rd__tex_need_undecoded(RdTexRec *t)
{
    ADD(s_nd.left, 1u);
    ADD(s_nd.undecoded, 1u);
    passed(t);
}

void rd__tex_need_sampled(const RdTexRec *t)
{
    if (!rd__tex_need_waits(t)) {
        return;
    }
    ADD(s_nd.missed, 1u);
    if (!s_nd.off) {
        s_nd.off = true;
        rd__log("texture \"%s\" (%ux%u): drawn while its change waited for a draw: one picture "
                "showed its content of before.  From here on every change is uploaded at once",
                t->name, t->w, t->h);
    }
}

/* ------------------------------------------------------------- the look */

/* id is sampled: by the frame as recorded (named), by this replay (drawn) */
static void sampled(uint32_t id, bool drawn)
{
    RdTexRec *t = id ? rd__tex_rec(id) : NULL;
    if (!t || t->kind != RD_TEXKIND_IMAGE) {
        return;
    }
    rdtex__late_run(t);
    t->namedAt = g_rd.replayCounter;
    if (drawn) {
        t->drawnAt = g_rd.replayCounter;
    }
}

/* the texture in force at each command of f that may draw, from list
   `first` on.  A post pass counts with texturing off too: it reads its
   texture its own way */
static void look(const RdFrame *f, int first, bool drawn)
{
    uint32_t tex = f->startState.tex;
    bool on = f->startState.ds.texEnabled != 0, fresh = true;
    for (int l = first; l < RD_LIST_COUNT; l++) {
        const RdCmdList *cl = &f->lists[l];
        for (uint32_t i = 0; i < cl->count; i++) {
            const RdCmd *c = &cl->cmds[i];
            if (c->type == RDC_TEXTURE) {
                tex = c->u[0];
                on = fresh = true;
            } else if (c->type == RDC_TEXTURE_OFF) {
                on = false;
            } else if (fresh && c->type != RDC_NOP && !rd__cmd_is_state(c->type) &&
                       (on || c->type == RDC_POST_STUB)) {
                sampled(tex, drawn);
                fresh = false;
            }
        }
    }
}

static void overlaySampled(uint32_t id)
{
    sampled(id, true);
}

void rd__tex_need_named(const RdFrame *f)
{
    if (rdtex__late_count() != 0u) {
        look(f, 0, false);
    }
}

/* t's changes can wait: the cache rewrote it, and the device holds it */
static bool canWait(const RdTexRec *t)
{
    return t->live && t->kind == RD_TEXKIND_IMAGE && t->dirty && t->again && !t->replacement &&
           !t->refused && t->rhi.id && t->state == RHI_STATE_SHADER_READ;
}

/* the next dirty texture from slot *at on, NULL none; *left the dirty ones
   not seen yet */
static RdTexRec *nextDirty(uint32_t *at, uint32_t *left)
{
    while (*left != 0u && *at < RD_MAX_TEXTURES) {
        RdTexRec *t = &g_rd.textures[(*at)++];
        if (t->live && t->kind == RD_TEXKIND_IMAGE && t->dirty) {
            --*left;
            return t;
        }
    }
    return NULL;
}

void rd__tex_need(const RdFrame *asked, const RdFrame *f, int keep, bool whole)
{
    rdtex__settle_jobs();
    uint32_t waiting = 0, at = 0, left = g_rd.texDirtyCount;
    bool any = rdtex__late_count() != 0u;
    for (RdTexRec *t; !any && (t = nextDirty(&at, &left)) != NULL;) {
        any = canWait(t);
    }
    if (!any || s_nd.off) {
        if (any) {
            rdtex__late_all();
        }
        STORE(s_nd.waiting, 0u);
        return;
    }
    if (asked != f || keep) {
        look(asked, 0, false);
    }
    look(f, rd__first_list(keep), true);
    rd__overlay_each_texture(overlaySampled);
    at = 0;
    left = g_rd.texDirtyCount; /* a decode run just now may have added one */
    for (RdTexRec *t; (t = nextDirty(&at, &left)) != NULL;) {
        if (!canWait(t)) {
            t->left = t->unnamed = 0;
            continue;
        }
        if (t->drawnAt == g_rd.replayCounter) {
            if (t->leftChanges >= SAY_AT && sayIt(&s_nd.backLines)) {
                rd__log("texture \"%s\" (%ux%u): drawn again: its content of now taken, after %u "
                        "changes left without an upload (number %u of these)",
                        t->name, t->w, t->h, t->leftChanges, s_nd.backLines);
            }
            t->left = t->unnamed = 0;
            t->leftChanges = 0;
            continue;
        }
        if (whole) {
            t->left = 1;
            t->unnamed = t->namedAt != g_rd.replayCounter;
        }
        if (t->left) {
            t->leftAt = g_rd.replayCounter;
            waiting++;
        }
    }
    STORE(s_nd.waiting, waiting);
}

bool rd__tex_need_uploads_owed(void)
{
    uint32_t at = 0, left = g_rd.texDirtyCount;
    for (const RdTexRec *t; (t = nextDirty(&at, &left)) != NULL;) {
        if (!t->left) {
            return true;
        }
    }
    return false;
}

int rd_tex_need_block(char *out, size_t size)
{
    const uint32_t left = LOAD(s_nd.left), undecoded = LOAD(s_nd.undecoded);
    const uint32_t n = left - s_nd.saidLeft, u = undecoded - s_nd.saidUndecoded;
    s_nd.saidLeft = left;
    s_nd.saidUndecoded = undecoded;
    if (size) {
        out[0] = '\0';
    }
    if (n == 0u) {
        return 0;
    }
    return snprintf(out, size,
                    "textures changed but not drawn: %u changes left without an upload in the 10 "
                    "s, %u of them not decoded either; %u textures wait for a draw now",
                    n, u, LOAD(s_nd.waiting));
}
