/* rd_f2b.c: list 0's opaque draws front to back where the order cannot
 * change a byte (rd_f2b.h says what and why). */
#include "rd_f2b.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_mesh.h"
#include "rd_vis.h"

/* ------------------------------------------------ the pure part */

bool rd_f2b_apart(const RdF2bUnit *a, const RdF2bUnit *b)
{
    /* the bounds are closed and already widened (rd__vis_gs_bounds): apart
       when one ends below where the other starts */
    for (int c = 0; c < 3; c++) {
        if (a->hi[c] < b->lo[c] || b->hi[c] < a->lo[c]) {
            return true;
        }
    }
    return false;
}

uint32_t rd_f2b_order(const RdF2bUnit *u, uint32_t n, uint32_t *order, bool far, bool sabotage)
{
    if (n > RD_F2B_RUN_MAX) {
        n = RD_F2B_RUN_MAX;
    }
    /* wait[j]: the earlier units not apart from j still to be placed;
       after[i]: the later units i holds back (bit j) */
    static uint32_t wait[RD_F2B_RUN_MAX];
    static uint8_t after[RD_F2B_RUN_MAX][RD_F2B_RUN_MAX / 8u];
    static bool placed[RD_F2B_RUN_MAX];
    memset(wait, 0, (size_t)n * sizeof(wait[0]));
    memset(placed, 0, (size_t)n * sizeof(placed[0]));
    for (uint32_t i = 0; i < n; i++) {
        memset(after[i], 0, sizeof(after[i]));
        for (uint32_t j = i + 1; !sabotage && j < n; j++) {
            if (!rd_f2b_apart(&u[i], &u[j])) {
                after[i][j >> 3] |= (uint8_t)(1u << (j & 7u));
                wait[j]++;
            }
        }
    }
    uint32_t moved = 0;
    for (uint32_t k = 0; k < n; k++) {
        /* the nearest ready unit (the greatest Z bound: GEQUAL's nearest;
           far: the least), the earliest among equals */
        uint32_t best = n;
        for (uint32_t j = 0; j < n; j++) {
            if (!placed[j] && wait[j] == 0 &&
                (best == n || (far ? u[j].lo[2] < u[best].lo[2] : u[j].hi[2] > u[best].hi[2]))) {
                best = j;
            }
        }
        if (best == n) {
            return UINT32_MAX; /* not reached: the earliest unplaced unit is always ready */
        }
        placed[best] = true;
        order[k] = best;
        moved += best != k ? 1u : 0u;
        for (uint32_t j = best + 1; j < n; j++) {
            if (after[best][j >> 3] & (1u << (j & 7u))) {
                wait[j]--;
            }
        }
    }
    return moved;
}

bool rd_f2b_alpha_passes(bool ate, uint8_t atst, uint8_t aref, uint8_t lo, uint8_t hi)
{
    if (!ate) {
        return true;
    }
    switch (atst) {
    case RD_ATST_ALWAYS:
        return true;
    case RD_ATST_GREATER:
        return lo > aref;
    case RD_ATST_GEQUAL:
        return lo >= aref;
    case RD_ATST_LESS:
        return hi < aref;
    case RD_ATST_LEQUAL:
        return hi <= aref;
    case RD_ATST_EQUAL:
        return lo == aref && hi == aref;
    case RD_ATST_NOTEQUAL:
        return hi < aref || lo > aref;
    default:
        return false; /* NEVER */
    }
}

int rd_f2b_state_why(const RdStateBlock *s)
{
    const RdDrawState *d = &s->ds;
    if (d->abe) {
        return RD_F2B_W_BLEND;
    }
    if (!d->test.zte || (d->test.ztst != RD_ZTST_GEQUAL && d->test.ztst != RD_ZTST_GREATER) ||
        d->zwrite != RD_ZWRITE_ON || s->depth == 0) {
        return RD_F2B_W_DEPTH;
    }
    if (d->colorMask != 0xFu || d->fbmsk != 0u) {
        return RD_F2B_W_MASK;
    }
    if (d->test.date != RD_DATE_OFF || s->aa1 != 0u || s->color == 0u) {
        return RD_F2B_W_PATH;
    }
    return RD_F2B_W_TAKEN;
}

const char *rd_f2b_why_name(int why)
{
    static const char *const k[RD_F2B_W_COUNT] = {"taken",
                                                  "blended",
                                                  "alpha test not proven",
                                                  "depth test or no Z write",
                                                  "mask",
                                                  "DATE, AA1 or a target read",
                                                  "not bounded",
                                                  "state differs in the new order"};
    return why >= 0 && why < RD_F2B_W_COUNT ? k[why] : "?";
}

/* ------------------------------------------------ the renderer's part */

static struct {
    int env;   /* -2 not read */
    int force; /* -1 none, 0 off, 1 nearest first, 2 farthest first */
    bool said;
    uint64_t replays, runs, moved, draws, units;
    uint64_t why[RD_F2B_W_COUNT];
} s_f2b = {.env = -2, .force = -1};

int rd__f2b_env(void)
{
    if (s_f2b.env == -2) {
        const char *e = getenv("ICO_RD_F2B"); /* the tests' word: no config key */
        s_f2b.env = e == NULL || e[0] == '\0'                      ? -1
                    : strcmp(e, "1") == 0 || strcmp(e, "on") == 0  ? 1
                    : strcmp(e, "0") == 0 || strcmp(e, "off") == 0 ? 0
                    : strcmp(e, "sabotage") == 0                   ? 2
                                                                   : -1;
        if (e != NULL && e[0] != '\0' && s_f2b.env < 0) {
            rd__log("front to back: ICO_RD_F2B=%s is none of 0, 1, sabotage: unset", e);
        }
    }
    return s_f2b.env;
}

bool rd__f2b_on(void)
{
    return s_f2b.force >= 0 ? s_f2b.force >= 1 : rd__f2b_env() >= 1;
}

void rd__f2b_force(int v)
{
    s_f2b.force = v < 0 ? -1 : v > 2 ? 2 : v;
}

/* the unit's bounds: a mesh program's draw, clipped by region or scissor,
   its stream's box in front of the eye under VU memory 16..19 */
static bool unitBounds(const RdFrame *f, const RdCmd *c, RdF2bUnit *u)
{
    const uint64_t after = sizeof(RdVuPayload) + sizeof(RdVuBlock);
    if (!f->payload || c->u[2] < after || (uint64_t)c->u[1] + c->u[2] > f->payloadSize) {
        return false;
    }
    const uint8_t *pay = f->payload + c->u[1];
    RdVuPayload p;
    memcpy(&p, pay, sizeof(p));
    if ((p.clip != RD_VU_CLIP_REGION && p.clip != RD_VU_CLIP_SCISSOR) || p.prog > RD_PROG_REFLECT) {
        return false;
    }
    const RdMeshRec *m = rd__mesh_rec(c->u[0]);
    if (!m || !m->vu || !m->stream || !m->vertexCount || !m->qwPerVertex ||
        p.firstBatch >= m->batchCount) {
        return false;
    }
    RdVisBox box;
    if (!rd__vis_mesh_box(c->u[0], m, &box) || box.n == 0) {
        return false;
    }
    float mem[20][4];
    memcpy(mem, pay + sizeof(RdVuPayload), sizeof(mem));
    return rd__vis_gs_bounds((const float (*)[4]) & mem[16], &box, p.clip == RD_VU_CLIP_SCISSOR,
                             u->lo, u->hi);
}

/* the alpha test proven passing for the draw (the alpha plan's range) */
static bool alphaPasses(const RdFrame *f, const RdCmd *c, const RdStateBlock *s)
{
    const RdTestState *t = &s->ds.test;
    if (!t->ate || t->atst == RD_ATST_ALWAYS) {
        return true;
    }
    RdVuPayload p;
    memcpy(&p, f->payload + c->u[1], sizeof(p));
    RdAlphaSrc src = {.kind = RD_ALPHA_SRC_VU,
                      .prog = p.prog,
                      .cmdType = c->type,
                      .f = f,
                      .c = c,
                      .mesh = rd__mesh_rec(c->u[0])};
    RdAlphaRange as = {0, 255};
    rd__alpha_range_of_draw(s, &src, &as);
    return rd_f2b_alpha_passes(true, t->atst, t->aref, as.lo, as.hi);
}

/* a draw's reason (TAKEN: it joins a run) */
static int drawWhy(const RdFrame *f, const RdCmd *c, const RdStateBlock *s, RdF2bUnit *u)
{
    int why = rd_f2b_state_why(s);
    if (why != RD_F2B_W_TAKEN) {
        return why;
    }
    if (s->ds.texEnabled) {
        const RdTexRec *t = rd__tex_rec(s->tex);
        if (!t || t->kind != RD_TEXKIND_IMAGE) {
            return RD_F2B_W_PATH; /* a target read */
        }
    }
    if (!unitBounds(f, c, u)) {
        return RD_F2B_W_BOUND; /* before the alpha plan: its payload checked here */
    }
    return alphaPasses(f, c, s) ? RD_F2B_W_TAKEN : RD_F2B_W_ALPHA;
}

/* the run being gathered */
static struct {
    RdF2bUnit u[RD_F2B_RUN_MAX];
    RdStateBlock at[RD_F2B_RUN_MAX]; /* the state each unit's draw had */
    RdStateBlock start;              /* the state before the run */
    uint32_t order[RD_F2B_RUN_MAX];
    RdCmd tmp[4096];
    uint32_t n;
} s_run;

static bool sameTarget(const RdStateBlock *a, const RdStateBlock *b)
{
    return a->color == b->color && a->depth == b->depth && a->gsW == b->gsW && a->gsH == b->gsH &&
           a->useOffset == b->useOffset;
}

/* the run reordered in cmds where every draw keeps its state; the run
   emptied */
static void closeRun(const RdFrame **pf, bool far, bool sabotage)
{
    const uint32_t n = s_run.n;
    s_run.n = 0;
    if (n < 2) {
        return;
    }
    const uint32_t moved = rd_f2b_order(s_run.u, n, s_run.order, far, sabotage);
    if (moved == 0 || moved == UINT32_MAX) {
        return;
    }
    const RdCmd *src = (*pf)->lists[0].cmds;
    const uint32_t first = s_run.u[0].first, last = s_run.u[n - 1].last;
    if (last - first + 1u > sizeof(s_run.tmp) / sizeof(s_run.tmp[0])) {
        return;
    }
    /* the new order's states: each draw's as it was, the end's as it was */
    RdStateBlock st = s_run.start;
    uint32_t w = 0;
    for (uint32_t k = 0; k < n; k++) {
        const RdF2bUnit *u = &s_run.u[s_run.order[k]];
        for (uint32_t i = u->first; i <= u->last; i++) {
            (void)rd__apply_state(&st, &src[i]);
            s_run.tmp[w++] = src[i];
        }
        if (memcmp(&st, &s_run.at[s_run.order[k]], sizeof(st)) != 0) {
            s_f2b.why[RD_F2B_W_STATE] += n;
            s_f2b.why[RD_F2B_W_TAKEN] -= n;
            return;
        }
    }
    if (memcmp(&st, &s_run.at[n - 1], sizeof(st)) != 0) {
        s_f2b.why[RD_F2B_W_STATE] += n;
        s_f2b.why[RD_F2B_W_TAKEN] -= n;
        return;
    }
    RdCmd *dst = rd__vis_own_list(pf, 0);
    if (!dst) {
        return;
    }
    memcpy(&dst[first], s_run.tmp, (size_t)w * sizeof(RdCmd));
    if (sabotage) {
        dst[last].type = RDC_NOP; /* the last unit's draw left out: the picture differs */
    }
    s_f2b.runs++;
    s_f2b.moved += moved;
}

const RdFrame *rd__f2b_frame(const RdFrame *f, int keep)
{
    const bool on = rd__f2b_on();
    if (!s_f2b.said) {
        s_f2b.said = true;
        const int e = rd__f2b_env();
        rd__log("front to back: %s (ICO_RD_F2B=%s): list 0's opaque draws (no blending, the Z "
                "write, GEQUAL or GREATER, the alpha test proven passing) nearest first where "
                "no two that change order can hold one pixel at one Z (the same bytes)",
                on ? "on" : "off",
                e == 1   ? "1"
                : e == 2 ? "sabotage"
                : e == 0 ? "0"
                         : "unset");
    }
    if (!on || !f || keep || f->lists[0].count == 0) {
        return f;
    }
    const bool sabotage = s_f2b.force < 0 && rd__f2b_env() == 2;
    const bool far = s_f2b.force == 2;
    s_f2b.replays++;
    const RdFrame *out = f;
    const RdCmdList *cl = &f->lists[0];
    RdStateBlock st = f->startState;
    RdStateBlock unitStart = st; /* the state before the pending unit's first command */
    uint32_t pending = 0;        /* the pending unit's first command */
    s_run.n = 0;
    for (uint32_t i = 0; i < cl->count; i++) {
        const RdCmd *c = &cl->cmds[i];
        if (c->type == RDC_TARGET) {
            closeRun(&out, far, sabotage); /* a target change ends a run, and stays in place */
            (void)rd__apply_state(&st, c);
            pending = i + 1u;
            unitStart = st;
            continue;
        }
        if (rd__apply_state(&st, c)) {
            continue; /* a state command: in the pending unit */
        }
        if (c->type != RDC_MESH) {
            closeRun(&out, far, sabotage);
            pending = i + 1u;
            unitStart = st;
            continue;
        }
        s_f2b.draws++;
        RdF2bUnit u = {.first = pending, .last = i};
        const int why = drawWhy(f, c, &st, &u);
        s_f2b.why[why]++;
        if (why != RD_F2B_W_TAKEN) {
            closeRun(&out, far, sabotage);
        } else {
            if (s_run.n == RD_F2B_RUN_MAX || (s_run.n && !sameTarget(&st, &s_run.at[0]))) {
                closeRun(&out, far, sabotage);
            }
            if (s_run.n == 0) {
                s_run.start = unitStart;
            }
            s_run.u[s_run.n] = u;
            s_run.at[s_run.n] = st;
            s_run.n++;
            s_f2b.units++;
        }
        pending = i + 1u;
        unitStart = st;
    }
    closeRun(&out, far, sabotage);
    return out;
}

int rd__f2b_stats_text(char *out, size_t cap)
{
    int k = snprintf(out, cap,
                     "front to back %s: %llu draws moved in %llu runs over %llu replays; list 0's "
                     "draws %llu:",
                     !rd__f2b_on()      ? "off"
                     : s_f2b.force == 2 ? "on (farthest first)"
                                        : "on",
                     (unsigned long long)s_f2b.moved, (unsigned long long)s_f2b.runs,
                     (unsigned long long)s_f2b.replays, (unsigned long long)s_f2b.draws);
    for (int w = 0; w < RD_F2B_W_COUNT && k >= 0 && (size_t)k < cap; w++) {
        k += snprintf(out + k, cap - (size_t)k, "%s %s %llu", w ? "," : "", rd_f2b_why_name(w),
                      (unsigned long long)s_f2b.why[w]);
    }
    return k;
}
