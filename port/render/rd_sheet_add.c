/* rd_sheet_add.c: lists 4-6's additive sheets that change the picture by at
 * most 2 levels left undrawn (rd_sheet_add.h says what, why and the rules).
 *
 *   rd_sadd_term_bound .. rd_sadd_env   pure (rd_sheet_add_test calls them)
 *   rd__sadd_scan_*   the alpha proof over a replay's commands (rd_store_plan.c)
 *   plan              the bounds and the choice, at the replay's first candidate
 *   rd__sadd_skip     rd_replay_vu.c doVuDraw: a candidate left out
 *   rd__sadd_selftest the unit against the whole draws on the device (the
 *                     file's end, rd_sheet_add_check.c) */
#include "rd_sheet_add.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_alpha_drop.h" /* rd_adrop_effect: what a command does to SCENE's alpha */
#include "rd_mesh.h"
#include "rd_rc_words.h" /* RD_RC_DEFAULT_WORDS */
#include "rd_sheet_add_int.h"
#include "rd_tex.h"
#include "rd_vis.h"      /* rd__vis_mesh_box, rd__vis_gs_bounds: a draw's screen box */
#include "rd_zero_cut.h" /* rd_zc_state_kind, rd__zc_on: the FIX 0 meshes it takes first */

/* ------------------------------------------------------------ the pure part */

uint32_t rd_sadd_term_bound(uint32_t csMax, uint32_t fix, int kind)
{
    const uint32_t p = csMax * fix;
    uint32_t b = kind == RD_SADD_ROUND_NEAR   ? (p + 64u) >> 7
                 : kind == RD_SADD_ROUND_CEIL ? (p + 127u) >> 7
                                              : 255u;
    return b > 255u ? 255u : b;
}

uint32_t rd_sadd_cs_max(int32_t t, uint32_t v, uint8_t texFn)
{
    if (t < 0) {
        return v; /* untextured: the vertex colour */
    }
    if (texFn == RD_TEXFN_DECAL) {
        return (uint32_t)t;
    }
    const uint32_t m = ((uint32_t)t * v) >> 7; /* gs_tfx_mod */
    return m > 255u ? 255u : m;
}

int rd_sadd_round_kind(uint32_t d63, uint32_t d191, uint32_t d255)
{
    if (d191 == 0u || d255 == 0u) {
        return RD_SADD_ROUND_NONE; /* a probe not seen: no measure */
    }
    if (d63 == 0u && d191 <= 1u && d255 <= 2u) {
        return RD_SADD_ROUND_NEAR;
    }
    if (d63 <= 1u && d191 <= 2u && d255 <= 2u) {
        return RD_SADD_ROUND_CEIL;
    }
    return RD_SADD_ROUND_NONE;
}

bool rd_sadd_cells(const double lo[2], const double hi[2], RdSaddPick *p)
{
    for (int k = 0; k < 2; k++) {
        if (!isfinite(lo[k]) || !isfinite(hi[k]) || hi[k] < lo[k]) {
            return false;
        }
    }
    double c[4] = {floor(lo[0] / RD_SADD_CELL), floor(lo[1] / RD_SADD_CELL),
                   floor(hi[0] / RD_SADD_CELL), floor(hi[1] / RD_SADD_CELL)};
    for (int k = 0; k < 4; k++) {
        c[k] = c[k] < 0.0 ? 0.0 : (c[k] > RD_SADD_GRID - 1.0 ? RD_SADD_GRID - 1.0 : c[k]);
    }
    p->c0 = (uint8_t)c[0];
    p->r0 = (uint8_t)c[1];
    p->c1 = (uint8_t)c[2];
    p->r1 = (uint8_t)c[3];
    p->whole = 0;
    return true;
}

uint32_t rd_sadd_choose(const RdSaddPick *p, uint32_t n, uint32_t budget, uint8_t *acc,
                        uint8_t *out, uint32_t *largest)
{
    memset(acc, 0, (size_t)RD_SADD_GRID * RD_SADD_GRID);
    uint32_t taken = 0, big = 0;
    for (uint32_t k = 0; k < n; k++) {
        out[k] = 0;
    }
    /* smallest bound first, ties in order: a pass a bound value */
    for (uint32_t b = 0; b <= 255u; b++) {
        for (uint32_t k = 0; k < n; k++) {
            if (p[k].bound != b) {
                continue;
            }
            const uint32_t c0 = p[k].whole ? 0u : p[k].c0,
                           c1 = p[k].whole ? RD_SADD_GRID - 1u : p[k].c1;
            const uint32_t r0 = p[k].whole ? 0u : p[k].r0,
                           r1 = p[k].whole ? RD_SADD_GRID - 1u : p[k].r1;
            bool fits = true;
            for (uint32_t r = r0; r <= r1 && fits && b > 0u; r++) {
                for (uint32_t c = c0; c <= c1; c++) {
                    if (acc[r * RD_SADD_GRID + c] + b > budget) {
                        fits = false;
                        break;
                    }
                }
            }
            if (!fits) {
                continue;
            }
            out[k] = 1;
            taken++;
            for (uint32_t r = r0; r <= r1 && b > 0u; r++) {
                for (uint32_t c = c0; c <= c1; c++) {
                    uint32_t v = acc[r * RD_SADD_GRID + c] + b;
                    v = v > 255u ? 255u : v;
                    acc[r * RD_SADD_GRID + c] = (uint8_t)v;
                    big = v > big ? v : big;
                }
            }
        }
    }
    *largest = big;
    return taken;
}

int rd_sadd_env(const char *env)
{
    const char *e = env ? env : getenv("ICO_RD_SHEET_ADD"); /* the tests only: no config key */
    if (!e || !e[0]) {
        return -1;
    }
    if (strcmp(e, "sabotage") == 0) {
        return 2;
    }
    if (strcmp(e, "held") == 0) {
        return 3;
    }
    return e[0] == '0' ? 0 : 1;
}

/* ------------------------------------------------------- the renderer's part */

RdSaddState g_rdSadd = {.env = -1, .force = -1, .test = -1};

static const char *const kWhy[SADD_WHY_COUNT - RD_ADROP_WHY_COUNT] = {
    "it may write depth (Z write on and the alpha test not failing at every pixel)",
    "its texture's largest colour not known (not a plain RGBA32 image)",
    "its vertex colour's largest not known (not a prelit mesh's stream)",
    "past the budget at a cell its box touches",
    "its box at the draw outside the planned cells",
    "the blend's rounding not measured",
    "the plan's table full",
    "a FIX 0 mesh the zero cut takes (drawn whole in its bench row)",
};

const char *rd__sadd_why_text(int why)
{
    if (why >= RD_ADROP_WHY_COUNT && why < SADD_WHY_COUNT) {
        return kWhy[why - RD_ADROP_WHY_COUNT];
    }
    return rd__adrop_why_text(why);
}

static const char *roundWords(int k)
{
    return k == RD_SADD_ROUND_NEAR   ? "the term rounded to nearest (measured)"
           : k == RD_SADD_ROUND_CEIL ? "the term's ceiling"
                                     : "no rounding measured";
}

void rd__sadd_state_line(void)
{
    rd__log("sheet add: lists 4-6's additive sheets (Cs FIX + Cd, no depth written) whose summed "
            "bound stays within %u levels at every cell left out where SCENE's alpha is written "
            "again before any read: %s",
            RD_SADD_BUDGET, g_rdSadd.why);
}

void rd__sadd_init(void)
{
    const int force = g_rdSadd.force;
    memset(&g_rdSadd, 0, sizeof(g_rdSadd));
    g_rdSadd.force = force;
    g_rdSadd.test = -1;
    g_rdSadd.env = rd_sadd_env(NULL);
    const char *row = getenv("ICO_LOSS_ROW");
    long lost = row != NULL ? strtol(row, NULL, 10) : 0;
    lost = lost > 0 ? lost : 0;
    const bool asked = g_rdSadd.env >= 1 || (g_rdSadd.env < 0 && RD_SHEET_ADD_DEFAULT);
    if (lost > 0) {
        g_rdSadd.state = SADD_OFF;
        snprintf(g_rdSadd.why, sizeof(g_rdSadd.why),
                 "off for this start: the loss ladder, ICO_LOSS_ROW %ld, nothing written to the "
                 "settings",
                 lost);
    } else if (!asked) {
        g_rdSadd.state = SADD_OFF;
        snprintf(g_rdSadd.why, sizeof(g_rdSadd.why), "off (%s)",
                 g_rdSadd.env == 0 ? "ICO_RD_SHEET_ADD=0"
                                   : "RD_SHEET_ADD_DEFAULT 0, a release's default");
    } else if (!g_rd.hasDevice) {
        g_rdSadd.state = SADD_OFF;
        snprintf(g_rdSadd.why, sizeof(g_rdSadd.why), "off (no device)");
    } else if (g_rdSadd.env == 1) {
        g_rdSadd.state = SADD_ON;
        g_rdSadd.forced = true;
        g_rdSadd.round = RD_SADD_ROUND_CEIL;
        snprintf(g_rdSadd.why, sizeof(g_rdSadd.why),
                 "on (ICO_RD_SHEET_ADD=1, the tests: no self-test, %s)",
                 roundWords(g_rdSadd.round));
    } else {
        g_rdSadd.state = SADD_HELD;
        snprintf(g_rdSadd.why, sizeof(g_rdSadd.why),
                 "held until its start-up self-test passes (%s)",
                 g_rdSadd.env == 2   ? "ICO_RD_SHEET_ADD=sabotage: the budget 255, every candidate "
                                       "left out, the self-test must refuse"
                 : g_rdSadd.env == 3 ? "ICO_RD_SHEET_ADD=held"
                                     : RD_RC_DEFAULT_WORDS);
    }
    rd__sadd_state_line();
}

/* taking draws in this replay: on (or the self-test's on arm) */
static bool taking(void)
{
    if (g_rdSadd.holding) {
        return g_rdSadd.testing;
    }
    return g_rdSadd.state == SADD_ON;
}

bool rd__sadd_on(void)
{
    return g_rdSadd.state == SADD_ON;
}

int rd__sadd_test_state(void)
{
    return g_rdSadd.forced ? 1 : g_rdSadd.test;
}

void rd__sadd_force(int v)
{
    g_rdSadd.force = v < 0 ? -1 : (v ? 1 : 0);
}

static uint32_t sceneId(void)
{
    return rd_target(RD_TARGET_SCENE).id;
}

/* ----------------------------------------------------------------- proof */

void rd__sadd_scan_begin(const RdFrame *f)
{
    (void)f;
    g_rdSadd.n = g_rdSadd.open0 = 0;
    g_rdSadd.full = g_rdSadd.valid = g_rdSadd.planned = false;
}

static void closeOpen(uint8_t why)
{
    for (uint32_t i = g_rdSadd.open0; i < g_rdSadd.n; i++) {
        g_rdSadd.c[i].verdict = why;
    }
    g_rdSadd.open0 = g_rdSadd.n;
}

/* a candidate's state: a MESH drawn as Cs FIX + Cd onto SCENE's colour,
   COLCLAMP 1, no PABE, no DATE, no PRIM.AA1 (the depth write is the plan's) */
static bool candidateState(uint8_t type, const RdStateBlock *st)
{
    const RdDrawState *d = &st->ds;
    return type == RDC_MESH && d->abe && d->blend == RD_BLEND_CS_FIX_ADD_CD && !d->pabe &&
           d->test.date == RD_DATE_OFF && st->aa1 == 0u && d->colclamp;
}

bool rd__sadd_frame_has(const RdFrame *f)
{
    if (!f) {
        return false;
    }
    RdStateBlock st = f->startState;
    const uint32_t T = sceneId();
    const bool zcOn = rd__zc_on();
    for (int l = 0; l < RD_LIST_COUNT; l++) {
        const RdCmdList *list = &f->lists[l];
        for (uint32_t i = 0; i < list->count; i++) {
            const RdCmd *c = &list->cmds[i];
            if (rd__apply_state(&st, c)) {
                continue;
            }
            /* a FIX 0 mesh with Z write off is the zero cut's where it is on
               (rd_zero_cut.c rd__zc_skip runs first at the draw, by the same
               alpha rule): it never reaches this unit, so it does not make
               the bench's row (stage 40's 38 deja vu sheets are all such) */
            if (l >= 4 && l <= 6 && st.color == T && candidateState(c->type, &st) &&
                !(zcOn && rd_zc_state_kind(c->type, &st.ds) == RD_ZC_KIND_MESH0)) {
                return true;
            }
        }
    }
    return false;
}

void rd__sadd_scan_cmd(const RdFrame *f, const RdCmd *c, const RdStateBlock *st, bool state,
                       uint32_t ord, int l)
{
    if (g_rdSadd.state == SADD_OFF) {
        return; /* nothing reads the verdicts */
    }
    if (c->type == RDC_UPSCALE_POINT) {
        closeOpen(RD_ADROP_WHY_UNKNOWN); /* a state command that reads SCENE (rd_upscale.h) */
        return;
    }
    if (state) {
        return;
    }
    const uint32_t T = sceneId();
    if (g_rdSadd.open0 < g_rdSadd.n) {
        RdPostRec rec, *pr = NULL;
        if (c->type == RDC_POST_STUB && f && f->payload) {
            memcpy(&rec, f->payload + c->u[1], sizeof(rec));
            pr = &rec;
        }
        const RdTexRec *tv = st->tex ? rd__tex_rec(st->tex) : NULL;
        const bool isTarget = tv && tv->kind == RD_TEXKIND_TARGET;
        int why = 0;
        const int e = rd_adrop_effect(c, st, pr, T, isTarget ? tv->target : 0u,
                                      isTarget && tv->view == RD_VIEW_DEPTH, &why);
        if (e == RD_ADROP_E_OVERWRITE) {
            closeOpen(RD_ADROP_WHY_NONE);
        } else if (e == RD_ADROP_E_READ) {
            closeOpen((uint8_t)why);
        } else if (e == RD_ADROP_E_MSB) {
            closeOpen(RD_ADROP_WHY_BIT); /* DATE reads the top bit a left-out draw would set */
        }
    }
    if (l < 4 || l > 6 || T == 0u || st->color != T || !candidateState(c->type, st)) {
        return;
    }
    if (g_rdSadd.n >= RD_SADD_MAX) {
        g_rdSadd.full = true;
        return;
    }
    SaddCand *k = &g_rdSadd.c[g_rdSadd.n++];
    memset(k, 0, sizeof(*k));
    k->ord = ord;
    k->cmd = c;
    k->st = *st;
    k->verdict = RD_ADROP_WHY_END;
}

void rd__sadd_scan_end(void)
{
    if (g_rdSadd.state == SADD_OFF) {
        return;
    }
    closeOpen(g_rdWin.first ? RD_ADROP_WHY_WINDOW : RD_ADROP_WHY_END);
    if (g_rdWin.first) {
        for (uint32_t i = 0; i < g_rdSadd.n; i++) {
            g_rdSadd.c[i].verdict = RD_ADROP_WHY_WINDOW; /* a pass window reads targets mid-frame */
        }
    }
    g_rdSadd.valid = true;
    g_rdSadd.scanReplay = g_rd.replayCounter;
}

static SaddCand *candOf(uint32_t ord)
{
    if (!g_rdSadd.valid || g_rdSadd.scanReplay != g_rd.replayCounter) {
        return NULL;
    }
    uint32_t lo = 0, hi = g_rdSadd.n;
    while (lo < hi) {
        const uint32_t mid = (lo + hi) / 2u;
        if (g_rdSadd.c[mid].ord < ord) {
            lo = mid + 1u;
        } else {
            hi = mid;
        }
    }
    return lo < g_rdSadd.n && g_rdSadd.c[lo].ord == ord ? &g_rdSadd.c[lo] : NULL;
}

/* ------------------------------------------------------------------ plan */

/* the draw writes no depth: Z write off, or the alpha test fails at every
   pixel by the alpha plan's range of As and the failing pixels write no
   depth (AFAIL FB_ONLY, RGB_ONLY; KEEP writes nothing at all) */
static bool noDepth(const SaddCand *k, const RdFrame *f, const RdMeshRec *m, uint8_t prog)
{
    const RdDrawState *d = &k->st.ds;
    if (d->zwrite == RD_ZWRITE_OFF) {
        return true;
    }
    const RdTestState *t = &d->test;
    if (!t->ate || t->afail == RD_AFAIL_ZB_ONLY) {
        return false;
    }
    const RdAlphaSrc src = {.kind = RD_ALPHA_SRC_VU,
                            .prog = prog,
                            .cmdType = k->cmd->type,
                            .f = f,
                            .c = k->cmd,
                            .mesh = m};
    RdAlphaRange as;
    rd__alpha_range_of_draw(&k->st, &src, &as);
    const uint32_t lo = as.lo, hi = as.hi, ref = t->aref;
    switch (t->atst) {
    case RD_ATST_NEVER:
        return true;
    case RD_ATST_LESS:
        return lo >= ref;
    case RD_ATST_LEQUAL:
        return lo > ref;
    case RD_ATST_EQUAL:
        return hi < ref || lo > ref;
    case RD_ATST_GEQUAL:
        return hi < ref;
    case RD_ATST_GREATER:
        return hi <= ref;
    case RD_ATST_NOTEQUAL:
        return lo == ref && hi == ref;
    default:
        return false;
    }
}

/* the texture's largest R, G or B over every texel (memo per replay by id);
   -1 where it is not bounded here */
static int32_t texMax(const RdStateBlock *st)
{
    const RdDrawState *d = &st->ds;
    if (!d->texEnabled) {
        return -2; /* untextured */
    }
    for (uint32_t i = 0; i < g_rdSadd.nTex; i++) {
        if (g_rdSadd.tex[i].id == st->tex) {
            return g_rdSadd.tex[i].max;
        }
    }
    const RdTexRec *t = rd__tex_rec(st->tex);
    int32_t mx = -1;
    if (t && t->kind == RD_TEXKIND_IMAGE && t->pixels && !t->replacement && !t->refused &&
        t->format == RD_TEXEL_RGBA8 && t->src == RD_TEXSRC_RGBA32 && t->gsLevels <= 1u &&
        t->sheetScale == 0u && t->w != 0u && t->h != 0u &&
        !(t->mipLevels > 1u && t->mipBuiltBoost != 0u)) {
        const uint8_t *p = t->pixels;
        uint8_t m = 0;
        for (size_t i = 0, n = (size_t)t->w * t->h * 4u; i < n; i += 4u) {
            m = p[i] > m ? p[i] : m;
            m = p[i + 1] > m ? p[i + 1] : m;
            m = p[i + 2] > m ? p[i + 2] : m;
        }
        mx = m;
    }
    if (g_rdSadd.nTex < SADD_TEX_MEMO) {
        g_rdSadd.tex[g_rdSadd.nTex].id = st->tex;
        g_rdSadd.tex[g_rdSadd.nTex].max = mx;
        g_rdSadd.nTex++;
    }
    return mx;
}

/* a prelit mesh's largest vertex R, G or B as vu_prelit_vertex converts it
   (vu_rgba: ftoi0 & 255), plus one where the vertices differ (the
   interpolation's rounding); false where it is not bounded */
static bool vertexMax(const RdMeshRec *m, uint8_t prog, uint32_t *out)
{
    if (prog != RD_PROG_PRELIT || !m || !m->stream || m->qwPerVertex != RD_VU_QW_PRELIT ||
        m->vertexCount == 0u) {
        return false;
    }
    uint32_t lo = 255, hi = 0;
    for (uint32_t v = 0; v < m->vertexCount; v++) {
        const float *col = m->stream[(size_t)v * RD_VU_QW_PRELIT + 2u];
        for (int ch = 0; ch < 3; ch++) {
            const float x = col[ch];
            if (isnan(x)) {
                return false;
            }
            int32_t r = x >= 2147483648.0f    ? INT32_MAX
                        : x <= -2147483648.0f ? INT32_MIN
                                              : (int32_t)x;
            const uint32_t a = (uint32_t)r & 255u;
            lo = a < lo ? a : lo;
            hi = a > hi ? a : hi;
        }
    }
    if (lo != hi && hi < 255u) {
        hi++;
    }
    *out = hi;
    return true;
}

/* the draw's cells from its stream's bound through VU memory mem (16..19,
   code 36's w range); false where the box is not known */
static bool boxCells(const RdCmd *c, const RdMeshRec *m, const float (*mem)[4], RdSaddPick *p)
{
    RdVisBox b;
    double lo[3], hi[3];
    if (!m || !mem || !rd__vis_mesh_box(c->u[0], m, &b) ||
        !rd__vis_gs_bounds(mem + 16, &b, c->b[2] == RD_VU_CLIP_SCISSOR, lo, hi)) {
        return false;
    }
    return rd_sadd_cells(lo, hi, p);
}

static const float (*payloadMem(const RdFrame *f, const RdCmd *c))[4]
{
    if (!f || !f->payload || c->u[2] < sizeof(RdVuPayload) + sizeof(RdVuBlock)) {
        return NULL;
    }
    return (const float (*)[4])(const void *)(f->payload + c->u[1] + sizeof(RdVuPayload));
}

static void kept(int why);

static void plan(const RdFrame *f)
{
    g_rdSadd.planned = true;
    g_rdSadd.nTex = 0;
    const int kind = g_rdSadd.round;
    const uint32_t budget = g_rdSadd.env == 2 ? RD_SADD_SABOTAGE : RD_SADD_BUDGET;
    const bool zcOn = rd__zc_on();
    uint32_t np = 0;
    for (uint32_t i = 0; i < g_rdSadd.n; i++) {
        SaddCand *k = &g_rdSadd.c[i];
        k->taken = 0;
        if (k->verdict != RD_ADROP_WHY_NONE) {
            continue;
        }
        const RdCmd *c = k->cmd;
        /* a FIX 0 mesh with Z write off is the zero cut's while it is on: it
           takes it first at the draw by the same alpha rule, and its bench
           row (the zero cut forced off) must find it drawn, not left out
           here as an exact sheet */
        if (zcOn && rd_zc_state_kind(c->type, &k->st.ds) == RD_ZC_KIND_MESH0) {
            k->verdict = SADD_WHY_ZERO;
            continue;
        }
        RdVuPayload p;
        if (!f || !f->payload || c->u[2] < sizeof(p)) {
            k->verdict = SADD_WHY_VERTEX;
            continue;
        }
        memcpy(&p, f->payload + c->u[1], sizeof(p));
        const RdMeshRec *m = rd__mesh_rec(c->u[0]);
        k->mesh = m;
        k->serial = m ? m->streamSerial : 0u;
        if (!noDepth(k, f, m, p.prog)) {
            k->verdict = SADD_WHY_DEPTH;
            continue;
        }
        const int32_t t = texMax(&k->st);
        if (t == -1) {
            k->verdict = SADD_WHY_TEXTURE;
            continue;
        }
        uint32_t v = 0;
        if (!vertexMax(m, p.prog, &v)) {
            k->verdict = SADD_WHY_VERTEX;
            continue;
        }
        if (kind == RD_SADD_ROUND_NONE) {
            k->verdict = SADD_WHY_ROUND;
            continue;
        }
        const uint32_t cs = rd_sadd_cs_max(t < 0 ? -1 : t, v, k->st.ds.texFn);
        k->pick.bound = (uint8_t)rd_sadd_term_bound(cs, k->st.ds.blendFix, kind);
        if (!boxCells(c, m, payloadMem(f, c), &k->pick)) {
            k->pick.whole = 1;
        }
        g_rdSadd.pick[np] = k->pick;
        g_rdSadd.pickOf[np] = i;
        np++;
    }
    uint32_t largest = 0;
    (void)rd_sadd_choose(g_rdSadd.pick, np, budget, g_rdSadd.acc, g_rdSadd.chosen, &largest);
    g_rdSadd.largest = largest;
    for (uint32_t j = 0; j < np; j++) {
        SaddCand *k = &g_rdSadd.c[g_rdSadd.pickOf[j]];
        if (g_rdSadd.chosen[j]) {
            k->taken = 1;
        } else {
            k->verdict = SADD_WHY_BUDGET;
        }
    }
    if (g_rdSadd.full) {
        kept(SADD_WHY_FULL); /* past RD_SADD_MAX: drawn (counted once a replay) */
    }
}

/* ------------------------------------------------------------------ take */

static void blkAdd(uint64_t *v, uint64_t n)
{
    __atomic_fetch_add(v, n, __ATOMIC_RELAXED);
}

static void kept(int why)
{
    if (!g_rdSadd.holding) {
        g_rdSadd.kept[why]++;
        blkAdd(&g_rdSaddBlk.kept[why], 1u);
    }
}

bool rd__sadd_skip(const RdFrame *f, const RdCmd *c, const RdStateBlock *st, const float (*mem)[4])
{
    if (g_rdSadd.state == SADD_OFF || c->type != RDC_MESH || st->color != sceneId()) {
        return false;
    }
    if (!taking() && g_rdSadd.force != 0) {
        return false;
    }
    SaddCand *k = candOf(g_rdStoreOrd);
    if (!k || k->cmd != c) {
        return false;
    }
    if (!g_rdSadd.planned) {
        plan(f);
    }
    if (!k->taken) {
        kept(k->verdict);
        return false;
    }
    /* the draw as drawn: the same stream, its box inside the planned cells */
    const RdMeshRec *m = rd__mesh_rec(c->u[0]);
    if (m != k->mesh || (m && m->streamSerial != k->serial)) {
        kept(SADD_WHY_VERTEX);
        return false;
    }
    if (!k->pick.whole && k->pick.bound > 0u) {
        RdSaddPick now;
        if (!boxCells(c, m, mem, &now) || now.c0 < k->pick.c0 || now.r0 < k->pick.r0 ||
            now.c1 > k->pick.c1 || now.r1 > k->pick.r1) {
            kept(SADD_WHY_MOVED);
            return false;
        }
    }
    if (g_rdSadd.holding) {
        g_rdSadd.selfTaken++;
        g_rdSadd.selfExact += k->pick.bound == 0u;
        return true;
    }
    if (g_rdSadd.pictureAt != g_rd.replayCounter) {
        g_rdSadd.pictureAt = g_rd.replayCounter;
        blkAdd(&g_rdSaddBlk.pictures, 1u);
        if (g_rdSadd.largest > g_rdSaddBlk.largest) {
            g_rdSaddBlk.largest = g_rdSadd.largest;
        }
    }
    if (g_rdSadd.force >= 0) {
        g_rdPerf.rowReplaced++; /* the bench's row: left out (on) or drawn (off) */
    }
    if (g_rdSadd.force == 0) {
        return false; /* the row draws it, counted */
    }
    g_rdSadd.taken++;
    g_rdSadd.exact += k->pick.bound == 0u;
    blkAdd(&g_rdSaddBlk.taken, 1u);
    blkAdd(&g_rdSaddBlk.exact, k->pick.bound == 0u);
    return true;
}

RdSaddBlk g_rdSaddBlk;

static int keptWords(const uint64_t *k, char *out, size_t cap)
{
    int at = 0;
    bool any = false;
    for (int i = 1; i < SADD_WHY_COUNT && at >= 0 && (size_t)at < cap; i++) {
        if (k[i] == 0u) {
            continue;
        }
        at += snprintf(out + at, cap - (size_t)at, "%s%s %llu", any ? ", " : "",
                       rd__sadd_why_text(i), (unsigned long long)k[i]);
        any = true;
    }
    if (!any && cap > 0) {
        at = snprintf(out, cap, "none");
    }
    return at;
}

void rd__sadd_line(void)
{
    uint64_t k[SADD_WHY_COUNT], keptAll = 0;
    const uint64_t taken = __atomic_exchange_n(&g_rdSaddBlk.taken, 0, __ATOMIC_RELAXED);
    const uint64_t exact = __atomic_exchange_n(&g_rdSaddBlk.exact, 0, __ATOMIC_RELAXED);
    const uint64_t pics = __atomic_exchange_n(&g_rdSaddBlk.pictures, 0, __ATOMIC_RELAXED);
    const uint32_t largest = __atomic_exchange_n(&g_rdSaddBlk.largest, 0, __ATOMIC_RELAXED);
    for (int i = 0; i < SADD_WHY_COUNT; i++) {
        k[i] = __atomic_exchange_n(&g_rdSaddBlk.kept[i], 0, __ATOMIC_RELAXED);
        keptAll += k[i];
    }
    if (g_rdSadd.state == SADD_OFF || (pics == 0u && keptAll == 0u)) {
        return;
    }
    char words[700];
    (void)keptWords(k, words, sizeof(words));
    fprintf(stderr,
            "window: sheet add: %llu pictures left out %llu additive sheets (%llu exact, %llu by "
            "a bound), the largest summed bound at a cell %u of %u levels, %s | drawn: %s\n",
            (unsigned long long)pics, (unsigned long long)taken, (unsigned long long)exact,
            (unsigned long long)(taken - exact), largest, RD_SADD_BUDGET,
            roundWords(g_rdSadd.round), words);
}

int rd__sadd_stats_text(char *out, size_t cap)
{
    char words[700];
    (void)keptWords(g_rdSadd.kept, words, sizeof(words));
    return snprintf(out, cap,
                    "sheet add: %llu additive sheets left out (%llu exact, %llu by a bound), the "
                    "last plan's largest summed bound at a cell %u of %u levels, %s | drawn: %s | "
                    "%s",
                    (unsigned long long)g_rdSadd.taken, (unsigned long long)g_rdSadd.exact,
                    (unsigned long long)(g_rdSadd.taken - g_rdSadd.exact), g_rdSadd.largest,
                    RD_SADD_BUDGET, roundWords(g_rdSadd.round), words, g_rdSadd.why);
}

int rd__sadd_plan_text(char *out, size_t cap)
{
    int at = snprintf(out, cap, "sheet add plan:");
    for (uint32_t i = 0; i < g_rdSadd.n && at >= 0 && (size_t)at < cap; i++) {
        const SaddCand *k = &g_rdSadd.c[i];
        at += snprintf(out + at, cap - (size_t)at, " %u:%s%u%s", k->ord,
                       k->taken ? "out b" : (k->verdict == SADD_WHY_BUDGET ? "b" : "why "),
                       k->taken || k->verdict == SADD_WHY_BUDGET ? k->pick.bound : k->verdict,
                       k->pick.whole ? "w" : "");
    }
    return at;
}
