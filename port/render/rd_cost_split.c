/* rd_cost_split.c: the rc bench's rows that split list 3, list 0 and the
 * glow, and the traffic by piece of a timed frame (rd_cost_split.h says
 * what and why). */
#include "rd_cost_split.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_bench.h"
#include "rd_internal.h"

static RdCostSplitRow s_rows[RD_CS_ROWS];
static int s_nRows;
static int s_force = -1;        /* the row in force, -1 none */
static bool s_said[RD_CS_ROWS]; /* its line said (a plan says each anew) */
static uint32_t s_breakReplay;  /* the replay the break was taken in (once a replay) */
static bool s_breakTaken;

#define CBIT(c) RD_BENCH_BIT(c)

bool rd__cost_split_lost(void)
{
    const char *lr = getenv("ICO_LOSS_ROW");
    return lr != NULL && strtol(lr, NULL, 10) > 0;
}

static RdCostSplitRow *add(int kind, const char *name)
{
    if (s_nRows >= RD_CS_ROWS) {
        return NULL;
    }
    RdCostSplitRow *r = &s_rows[s_nRows++];
    memset(r, 0, sizeof(*r));
    r->kind = kind;
    snprintf(r->name, sizeof(r->name), "%s", name);
    return r;
}

static void knockRow(const char *name, uint32_t classes)
{
    RdCostSplitRow *r = add(RD_CS_KNOCK, name);
    if (r) {
        r->classes = classes;
    }
}

/* the first command of a class (list, index); false none */
static bool firstOf(const RdBenchFrame *b, int c, int *list, uint32_t *index)
{
    for (int l = 0; l < RD_LIST_COUNT; l++) {
        for (uint32_t i = 0; b->cls[l] && i < b->f.lists[l].count; i++) {
            if (b->cls[l][i] & CBIT(c)) {
                *list = l;
                *index = i;
                return true;
            }
        }
    }
    return false;
}

static uint32_t tgt(RdTargetId t)
{
    return rd_target(t).id;
}

/* ------------------------------------------------------------ the plan */

int rd__cost_split_plan(const RdBenchFrame *b)
{
    static bool s_lostSaid;
    s_nRows = 0;
    s_force = -1;
    memset(s_said, 0, sizeof(s_said));
    if (!g_rd.hasDevice || !b) {
        return 0;
    }
    if (rd__cost_split_lost()) {
        if (!s_lostSaid) {
            s_lostSaid = true;
            rd__log("cost split: no row offered (a start after a lost one: the loss ladder)");
        }
        return 0;
    }
#define HAS(c) (b->classCount[(c)] != 0)
    /* list 3: the shadow */
    if (HAS(RD_BENCH_C_RESOLVE)) {
        knockRow("list 3: the shadow count's pass not drawn (priced)", CBIT(RD_BENCH_C_RESOLVE));
    }
    if (HAS(RD_BENCH_C_LEVELS)) {
        knockRow("list 3: the shadow levels not drawn, the step and the tent (priced)",
                 CBIT(RD_BENCH_C_LEVELS));
    }
    if (HAS(RD_BENCH_C_COMPOSITES)) {
        if (!g_rd.profile.dateStencil) {
            add(RD_CS_DATE_HELD,
                "list 3: the DATE snapshots not taken, the one held read (priced)");
        }
        knockRow("list 3: the three shadow composites not drawn (priced)",
                 CBIT(RD_BENCH_C_COMPOSITES));
        int l = 0;
        uint32_t i = 0;
        RdCostSplitRow *r =
            firstOf(b, RD_BENCH_C_COMPOSITES, &l, &i)
                ? add(RD_CS_BREAK,
                      "list 3: SCENE's pass ended and begun once more after the composites "
                      "(priced)")
                : NULL;
        if (r) {
            r->armList = l;
            r->armIndex = i;
        }
    }
    /* list 0: the scene's per-fragment parts */
    if (b->listActions[0]) {
        if (g_rd.filterUpgrade == RD_FILTER_UPGRADE_ANISOTROPIC) {
            add(RD_CS_L0_TRI, "list 0: textures trilinear, not anisotropic (priced)");
        }
        add(RD_CS_L0_BI, "list 0: textures bilinear on their first level, no mips (priced)");
        add(RD_CS_L0_NEAREST, "list 0: textures nearest on their first level (priced)");
        if (HAS(RD_BENCH_C_L0_ALPHA)) {
            knockRow("list 0: its alpha-tested and blended draws not drawn (priced)",
                     CBIT(RD_BENCH_C_L0_ALPHA));
        }
        if (HAS(RD_BENCH_C_L0_LARGE)) {
            knockRow("list 0: its draws over a quarter of the picture not drawn (priced)",
                     CBIT(RD_BENCH_C_L0_LARGE));
        }
        RdCostSplitRow *r =
            add(RD_CS_BREAK, "list 0: SCENE's pass ended and begun once more at its middle "
                             "(priced)");
        if (r) {
            r->armList = 0;
            r->armIndex = b->f.lists[0].count / 2u;
        }
    }
#undef HAS
    return s_nRows;
}

const RdCostSplitRow *rd__cost_split_row(int k)
{
    return k >= 0 && k < s_nRows ? &s_rows[k] : NULL;
}

void rd__cost_split_force(int row)
{
    s_force = row >= 0 && row < s_nRows ? row : -1;
    s_breakTaken = false;
}

/* the row in force when it is of kind, else NULL; its line once a plan */
static const RdCostSplitRow *inForce(int kind)
{
    if (s_force < 0 || s_rows[s_force].kind != kind) {
        return NULL;
    }
    return &s_rows[s_force];
}

static void taken(const char *detail)
{
    if (s_force < 0 || s_said[s_force]) {
        return;
    }
    s_said[s_force] = true;
    rd__log("cost split: %s%s%s (the rc bench's row; replay %u; reported once a frame)",
            s_rows[s_force].name, detail ? ": " : "", detail ? detail : "", g_rd.replayCounter);
}

uint32_t rd__cost_split_knock(RdFrame *f)
{
    (void)f;
    return 0; /* no row of commands yet */
}

bool rd__cost_split_break(int l, uint32_t i, int type, bool passOpen, uint32_t passColor,
                          uint32_t color, bool date)
{
    const RdCostSplitRow *r = inForce(RD_CS_BREAK);
    if (!r) {
        return false;
    }
    if (s_breakTaken && s_breakReplay == g_rd.replayCounter) {
        return false; /* once a replay */
    }
    const uint32_t scene = tgt(RD_TARGET_SCENE);
    const bool draw = type == RDC_SCREEN || (type >= RDC_MESH && type <= RDC_PARTICLES);
    if (l < r->armList || (l == r->armList && i < r->armIndex) || !draw || !passOpen || date ||
        passColor != scene || color != scene) {
        return false;
    }
    s_breakTaken = true;
    s_breakReplay = g_rd.replayCounter;
    char d[64];
    snprintf(d, sizeof(d), "at list %d command %u", l, i);
    taken(d);
    return true;
}

bool rd__cost_split_date_held(bool held)
{
    if (!inForce(RD_CS_DATE_HELD) || !held || rd__replay_list() != 3) {
        return false;
    }
    taken(NULL);
    return true;
}

void rd__cost_split_sampler(int *mag, int *min, int *mipmapped, int *aniso)
{
    if (s_force < 0 || rd__replay_list() != 0) {
        return;
    }
    switch (s_rows[s_force].kind) {
    case RD_CS_L0_TRI:
        if (*aniso) {
            *aniso = 0;
            taken(NULL);
        }
        break;
    case RD_CS_L0_BI:
        *mag = RD_FILTER_LINEAR;
        *min = RD_FILTER_LINEAR;
        *mipmapped = 0;
        taken(NULL);
        break;
    case RD_CS_L0_NEAREST:
        *mag = RD_FILTER_NEAREST;
        *min = RD_FILTER_NEAREST;
        *mipmapped = 0;
        taken(NULL);
        break;
    default:
        break;
    }
}

int rd__cost_split_gs_levels(int levels)
{
    if (levels == 0 || s_force < 0 || rd__replay_list() != 0 ||
        (s_rows[s_force].kind != RD_CS_L0_BI && s_rows[s_force].kind != RD_CS_L0_NEAREST)) {
        return levels;
    }
    taken(NULL);
    return 0;
}
