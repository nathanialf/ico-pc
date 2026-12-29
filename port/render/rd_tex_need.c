/* rd_tex_need.c: the changed textures no draw samples (rd_tex_need.h). */
#include "rd_tex_need.h"

#include <stdio.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_tex.h"
#include "rd_tex_decode.h"

/* a texture is named in the log at this many changes left: one behind the
   camera for a moment says nothing */
#define SAY_AT 8u

static struct {
    bool off, look, whole;
    /* the textures the cache has changed and that are not uploaded yet, by
       slot (RdTexRec.listed); at, now: the last replay looked at and how many
       of them wait in it */
    uint16_t slot[RD_MAX_TEXTURES];
    uint32_t n, at, now;
    /* each slot's last frame with a draw that samples it (the recorder's
       thread writes, the replay's reads: relaxed atomics) */
    uint32_t frame[RD_MAX_TEXTURES];
    /* the window reads the counts (relaxed atomics) */
    uint32_t left, undecoded; /* since the start */
    uint32_t saidLeft, saidUndecoded;
    uint32_t waiting; /* textures, at the last replay */
    uint32_t missed, lines, backLines, looks;
    /* a frame's look: the texture in force */
    uint32_t tex;
    bool on, fresh;
    uint32_t marks; /* the recorder's thread alone: rd__tex_need_marks */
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

bool rd__tex_need_all_wait(void)
{
    return s_nd.now != 0u && s_nd.at == g_rd.replayCounter && s_nd.now == g_rd.texDirtyCount;
}

uint32_t rd__tex_need_missed(void)
{
    return LOAD(s_nd.missed);
}

uint32_t rd__tex_need_looks(void)
{
    return s_nd.looks;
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

/* ------------------------------------------------------------- the list */

void rd__tex_need_changed(RdTexRec *t)
{
    t->fresh = 1;
    if (!t->listed) {
        t->listed = 1;
        s_nd.slot[s_nd.n++] = (uint16_t)(t - g_rd.textures);
    }
}

static void unlist(uint32_t i)
{
    g_rd.textures[s_nd.slot[i]].listed = 0;
    s_nd.slot[i] = s_nd.slot[--s_nd.n];
}

void rd__tex_need_gone(const RdTexRec *t)
{
    s_nd.now -= s_nd.now != 0u && rd__tex_need_waits(t);
    for (uint32_t i = 0; t->listed && i < s_nd.n; i++) {
        if (&g_rd.textures[s_nd.slot[i]] == t) {
            unlist(i);
        }
    }
}

void rd__tex_need_reset(void)
{
    s_nd.n = s_nd.at = s_nd.now = 0;
    memset(s_nd.frame, 0, sizeof(s_nd.frame));
}

void rd__tex_need_all(void)
{
    for (uint32_t i = 0; i < s_nd.n; i++) {
        RdTexRec *t = &g_rd.textures[s_nd.slot[i]];
        rdtex__late_run(t);
        t->left = 0;
        STORE(t->unnamed, 0);
    }
    s_nd.now = 0;
}

/* ------------------------------------------------------------- the look */

void rd__tex_need_mark(uint32_t id, uint32_t frame)
{
    const uint32_t i = (id & 0xFFFFu) - 1u;
    if (i < RD_MAX_TEXTURES) {
        STORE(s_nd.frame[i], frame);
    }
}

void rd__tex_need_marked(uint32_t n)
{
    s_nd.marks += n;
}

uint32_t rd__tex_need_marks(void)
{
    return s_nd.marks;
}

/* a draw of f samples t, as recorded.  True too where it cannot be told */
static bool recorded(const RdFrame *f, const RdTexRec *t)
{
    return f->texMark == 0u || LOAD(s_nd.frame[t - g_rd.textures]) >= f->texMark;
}

static void sampled(uint32_t id)
{
    RdTexRec *t = id ? rd__tex_rec(id) : NULL;
    if (t && t->kind == RD_TEXKIND_IMAGE) {
        rdtex__late_run(t);
        t->namedAt = t->drawnAt = g_rd.replayCounter;
    }
}

void rd__tex_need_named(const RdFrame *f)
{
    if (rdtex__late_count() == 0u) {
        return;
    }
    for (uint32_t i = 0; i < s_nd.n; i++) {
        RdTexRec *t = &g_rd.textures[s_nd.slot[i]];
        if (t->late && recorded(f, t)) {
            rdtex__late_run(t);
        }
    }
}

/* t's changes can wait: the cache rewrote it, and the device holds it */
static bool canWait(const RdTexRec *t)
{
    return t->live && t->kind == RD_TEXKIND_IMAGE && t->dirty && !t->replacement && !t->refused &&
           t->rhi.id && t->state == RHI_STATE_SHADER_READ;
}

bool rd__tex_need_begin(const RdFrame *asked, const RdFrame *f, bool whole)
{
    rdtex__settle_jobs();
    s_nd.look = false;
    s_nd.whole = whole;
    s_nd.at = g_rd.replayCounter;
    s_nd.now = 0;
    if (s_nd.off) {
        rd__tex_need_all();
    } else if (s_nd.n != 0u) {
        rd__overlay_each_texture(sampled);
    }
    for (uint32_t i = 0; i < s_nd.n;) {
        RdTexRec *t = &g_rd.textures[s_nd.slot[i]];
        if (!t->dirty && !t->late) {
            unlist(i); /* uploaded since */
            continue;
        }
        if (!s_nd.off && canWait(t) && recorded(asked, t)) {
            t->namedAt = g_rd.replayCounter;
            s_nd.look = true;
        }
        i++;
    }
    s_nd.looks += s_nd.look;
    s_nd.tex = f->startState.tex;
    s_nd.on = f->startState.ds.texEnabled != 0;
    s_nd.fresh = true;
    return s_nd.look;
}

/* the texture in force at each command that may draw.  A post pass counts
   with texturing off too: it reads its texture its own way */
void rd__tex_need_cmd(const RdCmd *c)
{
    if (c->type == RDC_TEXTURE) {
        s_nd.tex = c->u[0];
        s_nd.on = s_nd.fresh = true;
    } else if (c->type == RDC_TEXTURE_OFF) {
        s_nd.on = false;
    } else if (s_nd.fresh && c->type != RDC_NOP && !rd__cmd_is_state(c->type) &&
               (s_nd.on || c->type == RDC_POST_STUB)) {
        sampled(s_nd.tex);
        s_nd.fresh = false;
    }
}

/* t waits in this replay: its change counted, once a replay */
static void countLeft(RdTexRec *t)
{
    if (!t->fresh) {
        return;
    }
    t->fresh = 0;
    ADD(s_nd.left, 1u);
    if (t->late) {
        ADD(s_nd.undecoded, 1u);
    }
    if (++t->leftChanges == SAY_AT && sayIt(&s_nd.lines)) {
        rd__log("texture \"%s\" (%ux%u): its content changes, but no draw of the picture samples "
                "it: not uploaded until one does (number %u of these)",
                t->name, t->w, t->h, s_nd.lines);
    }
}

void rd__tex_need_end(void)
{
    uint32_t waiting = 0;
    for (uint32_t i = 0; i < s_nd.n && !s_nd.off; i++) {
        RdTexRec *t = &g_rd.textures[s_nd.slot[i]];
        if (!t->dirty) {
            countLeft(t); /* its decode alone waits */
        } else if (!canWait(t)) {
            t->left = t->fresh = 0;
            STORE(t->unnamed, 0);
        } else if (t->drawnAt == g_rd.replayCounter) {
            if (t->leftChanges >= SAY_AT && sayIt(&s_nd.backLines)) {
                rd__log("texture \"%s\" (%ux%u): drawn again: its content of now taken, after %u "
                        "changes left without an upload (number %u of these)",
                        t->name, t->w, t->h, t->leftChanges, s_nd.backLines);
            }
            t->left = t->fresh = 0;
            STORE(t->unnamed, 0);
            t->leftChanges = 0;
        } else {
            if (s_nd.whole) {
                t->left = 1;
                STORE(t->unnamed, t->namedAt != g_rd.replayCounter);
            }
            if (t->left) {
                t->leftAt = g_rd.replayCounter;
                waiting++;
                countLeft(t);
            }
        }
    }
    s_nd.now = waiting;
    STORE(s_nd.waiting, waiting);
}

bool rd__tex_need_uploads_owed(void)
{
    uint32_t wait = 0;
    for (uint32_t i = 0; i < s_nd.n; i++) {
        const RdTexRec *t = &g_rd.textures[s_nd.slot[i]];
        wait += t->dirty && t->left;
    }
    return g_rd.texDirtyCount > wait;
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
