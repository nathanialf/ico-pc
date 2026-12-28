/* rd_tex_zoom.c: the view's zoom in the texture level (rd_tex_zoom.h). */
#include "rd_tex_zoom.h"

#include "rd.h"
#include "rd_beside.h"
#include "rd_internal.h"
#include "rd_tex_decode.h"

static struct {
    RdTexZoomFn fn;
    float percent;   /* the zoom the frames' K carries; 0: none told, 100 */
    bool gameScales; /* the disc's own code scales K */
    float closed;    /* the last closed frame's zoom, 0: 100 */
    /* the log: one line a zoom, at its end, the first RD_TEX_ZOOM_LINES */
    float most;
    uint32_t scaled, own, kept, lines;
    int32_t kFrom, kTo; /* the nearest level's K at the zoom's peak */
} s;

#define RD_TEX_ZOOM_LINES 12u

void rd_set_tex_zoom_fn(RdTexZoomFn fn)
{
    s.fn = fn;
    s.percent = s.closed = 100.0f;
    s.gameScales = false;
}

float rd__tex_zoom_now(void)
{
    return s.percent > 0.0f ? s.percent : 100.0f;
}

/* one zoom over: what it did */
static void logZoom(void)
{
    if (s.lines < RD_TEX_ZOOM_LINES) {
        s.lines++;
        if (s.gameScales) {
            rd__log("textures: zoomed view over, at most %.0f %%: the disc's own code scales the "
                    "texture level with the zoom",
                    (double)s.most);
        } else {
            rd__log("textures: zoomed view over, at most %.0f %%: the texture level followed the "
                    "zoom for %u texture binds (K %d as %d at the most); %u binds of textures "
                    "whose levels are pictures of their own kept the disc's level, %u bound "
                    "after a draw kept the level of the texture before",
                    (double)s.most, s.scaled, s.kFrom, s.kTo, s.own, s.kept);
        }
    }
    s.most = 0.0f;
    s.scaled = s.own = s.kept = 0;
    s.kFrom = s.kTo = 0;
}

float rd__tex_zoom_camera(const RdCamera *cam)
{
    if (s.fn && cam) {
        RdTexZoom z = {100.0f, 0};
        s.fn(cam, &z);
        const float p = z.percent > 0.0f && isfinite(z.percent) ? z.percent : 100.0f;
        /* (a replay reads it on the render thread, rd__tex_zoom_state) */
        __atomic_store_n(&s.gameScales, z.gameScales != 0, __ATOMIC_RELAXED);
        /* the levels are drawn as the GS picks them in the Original preset
           alone (rd_replay.c drawGsLevels): the others keep the record's K */
        s.percent = s.gameScales || g_rd.settings.preset == RD_PRESET_ORIGINAL ? p : 100.0f;
        if (s.percent > 100.0f) {
            s.most = s.percent > s.most ? s.percent : s.most;
        } else if (s.most > 0.0f) {
            logZoom();
        }
    }
    return rd__tex_zoom_now();
}

void rd__tex_zoom_record(RdCmd *c)
{
    if (!s.fn) {
        return;
    }
    c->b[2] = 1;
    if (!s.gameScales) {
        c->f[0] = rd__tex_zoom_now(); /* K is the record's until the frame closes */
    }
}

/* levels that are pictures of their own (rd_internal.h RdTexRec.gsLevels):
   a finer one is another picture, on the discs that leave K alone a dark
   one where the mist and the light shafts are drawn from the bright */
static bool ownLevels(uint32_t tex)
{
    const RdTexRec *t = rd__tex_rec(tex);
    return t && t->kind == RD_TEXKIND_IMAGE && !t->replacement &&
           __atomic_load_n(&t->gsLevels, __ATOMIC_RELAXED) > 1 &&
           !__atomic_load_n(&t->gsReduced, __ATOMIC_RELAXED);
}

bool rd__tex_zoom_asks(void)
{
    return s.fn && !s.gameScales;
}

/* The same for the game thread as its last store left the texture, whose
   decode may still be a worker's or wait for the picture being replayed
   (RdTexRec.own); where the store did not say, as settled so far */
static bool ownStored(uint32_t tex)
{
    const RdTexRec *t = rd__tex_rec(tex);
    if (t && t->kind == RD_TEXKIND_IMAGE && !t->replacement &&
        (t->own == RD_TEX_OWN_NO || t->own == RD_TEX_OWN_YES)) {
        return t->own == RD_TEX_OWN_YES;
    }
    return ownLevels(tex);
}

/* the filter command the pass is at: its fields as recorded, the zoom it
   was recorded under, and what the pass made of it */
typedef struct Open {
    RdCmd *c;
    uint32_t raw;
    float percent;
    bool own, drawn;
} Open;

static void openSet(Open *o, bool own)
{
    o->own = own;
    o->c->b[2] = own ? 0 : 1;
    o->c->u[0] =
        own ? o->raw : rd_tex1_with_k(o->raw, rd_tex_zoom_k(RD_TEX1_K(o->raw), o->percent));
}

static void openDone(Open *o)
{
    if (o->c && o->percent != 100.0f && rd_tex1_mipmapped(o->raw) && RD_TEX1_K(o->raw) != 0) {
        const int32_t k = RD_TEX1_K(o->raw), z = RD_TEX1_K(o->c->u[0]);
        if (o->own) {
            s.own++;
        } else {
            s.scaled++;
            if (z < s.kTo) {
                s.kFrom = k;
                s.kTo = z;
            }
        }
    }
    o->c = NULL;
}

/* ownLevels, with the texture's levels those of its last store: one kept
   undecoded while no draw named it is decoded now, which the replay of this
   frame would do */
static bool ownLevelsNow(uint32_t tex)
{
    RdTexRec *t = rd__tex_rec(tex);
    if (rd__beside_on() && t && t->own != RD_TEX_OWN_SETTLED) {
        if (t->own == RD_TEX_OWN_UNKNOWN) {
            /* a texture with levels, made since the zoom began: its decode
               is waited for, once */
            rdtex__settle_jobs();
            t = rd__tex_rec(tex);
            if (t->late) {
                rdtex__late_run(t);
            }
            t->own = ownLevels(tex) ? RD_TEX_OWN_YES : RD_TEX_OWN_NO;
        }
        return ownStored(tex);
    }
    if (t && t->kind == RD_TEXKIND_IMAGE && t->late) {
        rdtex__late_run(t);
    }
    return ownLevels(tex);
}

void rd__tex_zoom_close(RdFrame *f)
{
    if (!s.fn || s.gameScales) {
        return;
    }
    /* A texture has its levels from its decode on, and one stored in this
       tick may still be with a worker (rd_tex_decode.h): settled here where
       the answer counts, under a zoom, or beside a tick that had one (the
       mark b[2] is read between the two); the replay would do it next.  At
       100 % nothing is waited for */
    const float now = f->texZoom > 0.0f ? f->texZoom : 100.0f;
    bool settled = now != 100.0f || (s.closed > 0.0f && s.closed != 100.0f);
    s.closed = now;
    /* where the game thread does not wait for a picture's reads (rd_beside.h)
       each texture's store said it, or it is asked for alone (ownLevelsNow) */
    const bool wait = !rd__beside_on();
    if (settled && wait) {
        rdtex__settle_jobs();
    }
    Open o = {0};
    uint32_t tex = f->startState.tex;
    bool on = f->startState.ds.texEnabled != 0;
    for (int l = rd__first_list((int)f->keep); l < RD_LIST_COUNT; l++) {
        RdCmdList *cl = &f->lists[l];
        for (uint32_t i = 0; i < cl->count; i++) {
            RdCmd *c = &cl->cmds[i];
            if (c->type == RDC_FILTER) {
                openDone(&o);
                if (c->f[0] > 0.0f) {
                    if (!settled && c->f[0] != 100.0f) {
                        settled = true; /* a zoomed camera before the frame's last one */
                        if (wait) {
                            rdtex__settle_jobs();
                        }
                    }
                    o = (Open){c, c->u[0], c->f[0], false, false};
                    c->f[0] = 0.0f;
                    openSet(&o, on && (settled ? ownLevelsNow(tex) : ownStored(tex)));
                }
            } else if (c->type == RDC_TEXTURE) {
                tex = c->u[0];
                on = true;
                if (o.c && (settled ? ownLevelsNow(tex) : ownStored(tex)) != o.own) {
                    if (!o.drawn) {
                        openSet(&o, !o.own);
                    } else if (o.percent != 100.0f) {
                        s.kept++; /* drawn with already: the K of the texture before */
                    }
                }
            } else if (c->type == RDC_TEXTURE_OFF) {
                on = false;
            } else if (o.c && on && !rd__cmd_is_state(c->type) && c->type != RDC_NOP) {
                if (settled && !o.drawn && ownLevelsNow(tex) != o.own) {
                    openSet(&o, !o.own);
                }
                o.drawn = true;
            }
        }
    }
    openDone(&o);
}

uint32_t rd__tex_zoom_between(uint32_t tex1Lod, float from, float to)
{
    if (from == to || !(from > 0.0f) || !(to > 0.0f)) {
        return tex1Lod;
    }
    const float z = (float)RD_TEX1_K(tex1Lod) * (to / from);
    const int32_t k = z <= -2048.0f ? -2048 : z >= 2047.0f ? 2047 : (int32_t)floorf(z + 0.5f);
    return rd_tex1_with_k(tex1Lod, k);
}

uint32_t rd__tex_zoom_state(const RdStateBlock *st, float from, float to)
{
    if (s.fn && !__atomic_load_n(&s.gameScales, __ATOMIC_RELAXED) && st->ds.texEnabled &&
        ownLevels(st->tex)) {
        return st->tex1Lod;
    }
    return rd__tex_zoom_between(st->tex1Lod, from, to);
}

float rd__tex_zoom_blend(RdFrame *out, const RdFrame *prev, const RdFrame *cur, float t)
{
    const float a = prev->texZoom > 0.0f ? prev->texZoom : 100.0f;
    const float b = cur->texZoom > 0.0f ? cur->texZoom : 100.0f;
    if (a == b) {
        return b;
    }
    const float z = a + (b - a) * t;
    for (int l = 0; l < RD_LIST_COUNT; l++) {
        RdCmdList *cl = &out->lists[l];
        for (uint32_t i = 0; i < cl->count; i++) {
            RdCmd *c = &cl->cmds[i];
            if (c->type == RDC_FILTER && c->b[2]) {
                c->u[0] = rd__tex_zoom_between(c->u[0], b, z);
            }
        }
    }
    out->texZoom = z;
    return z;
}
