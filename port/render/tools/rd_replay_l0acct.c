/* rd_replay_l0acct.c: rd_replay_tool --l0-fill's account of list 0 by state (a developer's
 * measure; docs/port/RENDER_PERF_3.md "List 0's fragment work, priced").  The model's raster
 * of list 0's VU draws on SCENE (rd_zhide.h rd_zhide_l0_opt: SCENE's depth as a lower bound,
 * so "pass" is "may pass the depth test" in today's order) counted by class:
 *   <dump>: l0 account: <class> <value>: D draws, F frags, P pass
 * for the classes form (the lean entry's kind the state asks for: nd no alpha test and no
 * blend, blend, test, test+blend), blend, alpha test (off, KEEP, FB_ONLY split, other), Z
 * write, texture (none, or its larger side's power of two), filter (magnification and
 * minification, linear or nearest), program (the VU program: the lights are its work, per
 * vertex), then the overdraw: texels by how many fragments they rasterised and how many may
 * pass, in buckets 1, 2, 3, 4, 5-8, 9-16, 17 and more:
 *   <dump>: l0 account: overdraw rasterised|passing: N0 none, N1 1, ..., mean M a covered texel
 * The fog is no class: the lean entries compute none (list 3's own pass draws it). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_mesh.h"
#include "rd_replay_l0fill.h"
#include "rd_zhide.h"

enum { C_FORM, C_BLEND, C_ATEST, C_ZW, C_TEX, C_FILTER, C_PROG, C_COUNT };

#define VALS 12

typedef struct {
    uint64_t draws, frags, pass, passLo;
} AcRow;

typedef struct {
    const RdFrame *f;
    bool lo; /* the run with every alpha test taken as passing: pass's lower bound */
    AcRow row[C_COUNT][VALS];
    RdZhideGeo geo[VALS + 1]; /* by program, [VALS] every draw (the first run's) */
    uint32_t geoDraws[VALS + 1];
} Ac;

static const char *const k_class[C_COUNT] = {"form",    "blend",  "alpha test", "Z write",
                                             "texture", "filter", "program"};
static const char *const k_form[4] = {"nd", "blend", "test", "test+blend"};
static const char *const k_atest[4] = {"off", "KEEP", "FB_ONLY split", "other AFAIL"};
static const char *const k_tex[VALS] = {"none", "1-8", "16",   "32",   "64",     "128",
                                        "256",  "512", "1024", "2048", "larger", "?"};
static const char *const k_filter[4] = {"nearest/nearest", "nearest/linear", "linear/nearest",
                                        "linear/linear"};
static const char *const k_prog[VALS] = {"prelit",   "lit",       "lit spec", "reflect",
                                         "skin",     "skin spec", "grid",     "grid lit",
                                         "particle", "other",     "?",        "?"};

/* the draw's VU program (RdProg; 9 another or unknown) */
static uint32_t progOf(const RdFrame *f, const RdCmd *c)
{
    RdVuPayload p;
    if ((uint64_t)c->u[1] + sizeof(p) > f->payloadSize) {
        return 9u;
    }
    memcpy(&p, f->payload + c->u[1], sizeof(p));
    return p.prog < 9u ? p.prog : 9u;
}

static void onDraw(void *user, const RdCmd *c, const RdStateBlock *st, uint64_t frags,
                   uint64_t pass)
{
    Ac *a = user;
    const RdTestState *t = &st->ds.test;
    const bool at = t->ate && t->atst != RD_ATST_ALWAYS;
    const bool bl = st->ds.abe != 0u;
    const uint32_t prog = progOf(a->f, c);
    uint32_t v[C_COUNT];
    v[C_FORM] = (at ? 2u : 0u) + (bl ? 1u : 0u);
    v[C_BLEND] = bl;
    v[C_ATEST] = !at ? 0u : t->afail == RD_AFAIL_KEEP ? 1u : t->afail == RD_AFAIL_FB_ONLY ? 2u : 3u;
    v[C_ZW] = st->ds.zwrite == RD_ZWRITE_ON;
    v[C_TEX] = 0u;
    if (st->ds.texEnabled) {
        const RdTexRec *r = rd__tex_rec(st->tex);
        if (!r || !r->w || !r->h) {
            v[C_TEX] = 11u;
        } else {
            const uint32_t s = r->w > r->h ? r->w : r->h;
            uint32_t k = 1u;
            while (k < 10u && (8u << (k - 1u)) < s) {
                k++;
            }
            v[C_TEX] = k;
        }
    }
    v[C_FILTER] = (st->ds.magFilter == RD_FILTER_LINEAR ? 2u : 0u) +
                  (st->ds.minFilter == RD_FILTER_LINEAR ? 1u : 0u);
    v[C_PROG] = prog;
    for (int k = 0; k < C_COUNT; k++) {
        AcRow *r = &a->row[k][v[k] < VALS ? v[k] : VALS - 1];
        if (a->lo) {
            r->passLo += pass;
            continue;
        }
        r->draws++;
        r->frags += frags;
        r->pass += pass;
    }
}

/* a draw's triangles by what reaches the raster, summed by program (the first run alone) */
static void onGeo(void *user, const RdCmd *c, const RdZhideGeo *g)
{
    Ac *a = user;
    if (a->lo) {
        return;
    }
    const uint32_t ps[2] = {progOf(a->f, c), VALS};
    for (int i = 0; i < 2; i++) {
        const uint32_t at = i == 1 ? VALS : ps[i] < VALS ? ps[i] : VALS - 1;
        RdZhideGeo *o = &a->geo[at];
        a->geoDraws[at]++;
        o->tris += g->tris;
        o->clip += g->clip;
        o->off += g->off;
        o->zero += g->zero;
        o->cw += g->cw;
        o->ccw += g->ccw;
        o->flat += g->flat;
        o->vertices += g->vertices;
    }
}

static const char *valName(int k, int v)
{
    switch (k) {
    case C_FORM:
        return v < 4 ? k_form[v] : "?";
    case C_BLEND:
        return v ? "on" : "off";
    case C_ATEST:
        return v < 4 ? k_atest[v] : "?";
    case C_ZW:
        return v ? "on" : "off";
    case C_TEX:
        return k_tex[v];
    case C_FILTER:
        return v < 4 ? k_filter[v] : "?";
    default:
        return k_prog[v];
    }
}

static void histLine(const char *dump, const char *what, const uint16_t *c, size_t n)
{
    uint64_t b[8] = {0}, sum = 0, cov = 0;
    for (size_t i = 0; i < n; i++) {
        const unsigned v = c[i];
        const int k = v == 0 ? 0 : v <= 4 ? (int)v : v <= 8 ? 5 : v <= 16 ? 6 : 7;
        b[k]++;
        sum += v;
        cov += v != 0;
    }
    printf("%s: l0 account: overdraw %s: %llu none, %llu 1, %llu 2, %llu 3, %llu 4, %llu 5-8, "
           "%llu 9-16, %llu 17+; mean %.2f a covered texel\n",
           dump, what, (unsigned long long)b[0], (unsigned long long)b[1], (unsigned long long)b[2],
           (unsigned long long)b[3], (unsigned long long)b[4], (unsigned long long)b[5],
           (unsigned long long)b[6], (unsigned long long)b[7],
           cov ? (double)sum / (double)cov : 0.0);
}

bool rd_replay_l0_account(const char *dump, const RdFrame *f, unsigned w, unsigned h)
{
    const size_t n = (size_t)w * h;
    Ac *a = calloc(1, sizeof(Ac));
    uint16_t *fr = calloc(n ? n : 1, 2), *pa = calloc(n ? n : 1, 2), *pl = calloc(n ? n : 1, 2);
    uint16_t *fl = calloc(n ? n : 1, 2);
    bool ok = a && fr && pa && pl && fl;
    RdZhideL0 hi, lo;
    if (ok) {
        a->f = f;
        const RdZhideL0Opt opt = {.user = a, .draw = onDraw, .frags = fr, .pass = pa, .geo = onGeo};
        ok = rd_zhide_l0_opt(f, w, h, NULL, 0, &opt, &hi);
    }
    if (ok) {
        a->lo = true;
        const RdZhideL0Opt opt = {
            .user = a, .assumePass = true, .draw = onDraw, .frags = fl, .pass = pl};
        ok = rd_zhide_l0_opt(f, w, h, NULL, 0, &opt, &lo);
    }
    if (ok) {
        for (int k = 0; k < C_COUNT; k++) {
            for (int v = 0; v < VALS; v++) {
                const AcRow *r = &a->row[k][v];
                if (!r->draws) {
                    continue;
                }
                printf("%s: l0 account: %s %s: %llu draws, %llu frags, %llu..%llu pass\n", dump,
                       k_class[k], valName(k, v), (unsigned long long)r->draws,
                       (unsigned long long)r->frags, (unsigned long long)r->passLo,
                       (unsigned long long)r->pass);
            }
        }
        for (int v = 0; v <= VALS; v++) {
            const RdZhideGeo *g = &a->geo[v];
            if (!a->geoDraws[v]) {
                continue;
            }
            const uint32_t reach = g->cw + g->ccw + g->flat;
            printf("%s: l0 geometry: %s: %u draws, %u triangles (%u indices), %u vertices named; "
                   "a corner clipped %u, off SCENE %u, on SCENE without a sample %u, reaching "
                   "the raster with samples %u (%.1f %%: clockwise %u, counter-clockwise %u, "
                   "flat %u)\n",
                   dump, v == VALS ? "every program" : k_prog[v], a->geoDraws[v], g->tris,
                   3u * g->tris, g->vertices, g->clip, g->off, g->zero, reach,
                   g->tris ? 100.0 * reach / g->tris : 0.0, g->cw, g->ccw, g->flat);
        }
        histLine(dump, "rasterised", fr, n);
        histLine(dump, "passing (upper bound)", pa, n);
        histLine(dump, "passing (lower bound, every alpha test passing)", pl, n);
        printf("%s: l0 account: orders with every alpha test passing: today %llu pass; %u draws "
               "may move (%u alpha-tested); front to back exact %llu pass (%u moved); by depth "
               "alone %llu pass (%u moved)\n",
               dump, (unsigned long long)lo.pass, lo.qualDraws, lo.qualAlpha,
               (unsigned long long)lo.passExact, lo.movedExact, (unsigned long long)lo.passDepth,
               lo.movedDepth);
    } else {
        fprintf(stderr, "%s: l0 account: no memory\n", dump);
    }
    free(a);
    free(fr);
    free(pa);
    free(pl);
    free(fl);
    return ok;
}
