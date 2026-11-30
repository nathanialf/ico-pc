/* rd_cost_split.c: the rc bench's rows that split list 3, list 0 and the
 * glow, and the traffic by piece of a timed frame (rd_cost_split.h says
 * what and why). */
#include "rd_cost_split.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_bench.h"
#include "rd_glow_blur.h" /* rd__glow_blur_on: the blur as two passes */
#include "rd_internal.h"

static RdCostSplitRow s_rows[RD_CS_ROWS];
static int s_nRows;
static int s_force = -1;        /* the row in force, -1 none */
static bool s_said[RD_CS_ROWS]; /* its line said (a plan says each anew) */
static uint32_t s_breakReplay;  /* the replay the break was taken in (once a replay) */
static bool s_breakTaken;

#define CBIT(c) RD_BENCH_BIT(c)
#define GLOW_BITS                                                                                  \
    (CBIT(RD_BENCH_C_LAMPS_SETUP) | CBIT(RD_BENCH_C_LAMPS) | CBIT(RD_BENCH_C_MASK) |               \
     CBIT(RD_BENCH_C_CHAIN) | CBIT(RD_BENCH_C_PASTE) | CBIT(RD_BENCH_C_GLOW_OTHER))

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

/* the target a texture id views (the bench's srcOfTex), 0 none */
static uint32_t srcOf(uint32_t texId)
{
    const RdTexRec *t = texId ? rd__tex_rec(texId) : NULL;
    return t && t->kind == RD_TEXKIND_TARGET ? t->target : 0u;
}

/* ------------------------------------------------------------ the glow */

/* a run of the glow's actions on one target from one source (one pass of
   it as recorded) */
typedef struct Group {
    int list;
    uint32_t dst, src;
    bool vu;
    int nCmds;
    RdCsCmd cmd[RD_CS_CMDS];
} Group;

#define GLOW_GROUPS 40

static Group s_g[GLOW_GROUPS];

static bool isWork2(uint32_t t)
{
    return t && (t == tgt(RD_TARGET_WORK2) || t == tgt(RD_TARGET_WORK2_PAD));
}

static const char *nameOf(uint32_t id)
{
    return id ? rd__target_name(id) : "nothing";
}

static void groupWords(const Group *g, char *out, size_t n)
{
    const uint32_t scene = tgt(RD_TARGET_SCENE);
    if (g->vu && isWork2(g->dst)) {
        snprintf(out, n, "the lamps' meshes into WORK2");
    } else if (isWork2(g->dst) && g->src == scene) {
        snprintf(out, n, "the mask of SCENE into WORK2 (the bright pass)");
    } else if (isWork2(g->dst) && !g->src) {
        snprintf(out, n, "the fill of WORK2");
    } else if (g->dst == tgt(RD_TARGET_WORK0) && isWork2(g->src)) {
        snprintf(out, n, "the reduction of WORK2 into WORK0");
    } else if (g->dst == scene &&
               (g->src == tgt(RD_TARGET_WORK3) || g->src == tgt(RD_TARGET_WORK3_HELD))) {
        snprintf(out, n, "its paste onto SCENE");
    } else {
        snprintf(out, n, "its draws into %s from %s", nameOf(g->dst), nameOf(g->src));
    }
}

static bool chainPass(const Group *g)
{
    const uint32_t w0 = tgt(RD_TARGET_WORK0), w1 = tgt(RD_TARGET_WORK1);
    return !g->vu && ((g->dst == w1 && g->src == w0) || (g->dst == w0 && g->src == w1));
}

static void cmdsRow(const char *name, const Group *from, int nGroups)
{
    int total = 0;
    for (int k = 0; k < nGroups; k++) {
        total += from[k].nCmds;
    }
    if (total == 0 || total > RD_CS_CMDS) {
        return; /* none, or more than a row holds: not offered */
    }
    RdCostSplitRow *r = add(RD_CS_CMDS, name);
    if (!r) {
        return;
    }
    for (int k = 0; k < nGroups; k++) {
        memcpy(&r->cmd[r->nCmds], from[k].cmd, (size_t)from[k].nCmds * sizeof(RdCsCmd));
        r->nCmds += from[k].nCmds;
    }
}

static void glowRows(const RdBenchFrame *b)
{
    const RdFrame *f = &b->f;
    RdStateBlock st = f->startState;
    int ng = 0;
    bool open = false; /* the last action was the open group's */
    for (int l = 0; l < RD_LIST_COUNT; l++) {
        const RdCmdList *list = &f->lists[l];
        open = false; /* a group does not cross a list */
        for (uint32_t i = 0; b->cls[l] && i < list->count; i++) {
            const RdCmd *c = &list->cmds[i];
            if (rd__cmd_is_state(c->type)) {
                (void)rd__apply_state(&st, c);
                continue;
            }
            if (c->type == RDC_NOP || c->type == RDC_OVERLAY_TEXT) {
                continue;
            }
            if ((b->cls[l][i] & GLOW_BITS) == 0) {
                open = false;
                continue;
            }
            uint32_t src = st.ds.texEnabled ? srcOf(st.tex) : 0u;
            if (c->type == RDC_POST_STUB && f->payload &&
                (uint64_t)c->u[1] + sizeof(RdPostRec) <= f->payloadSize) {
                RdPostRec p;
                memcpy(&p, f->payload + c->u[1], sizeof(p));
                if (p.src) {
                    src = p.src;
                }
            }
            const bool vu = c->type >= RDC_MESH && c->type <= RDC_PARTICLES;
            Group *g = ng > 0 ? &s_g[ng - 1] : NULL;
            if (!(open && g && g->list == l && g->dst == st.color && g->src == src && g->vu == vu &&
                  g->nCmds < RD_CS_CMDS)) {
                if (ng >= GLOW_GROUPS) {
                    open = false;
                    continue; /* past the table: left out of the rows */
                }
                g = &s_g[ng++];
                memset(g, 0, sizeof(*g));
                g->list = l;
                g->dst = st.color;
                g->src = src;
                g->vu = vu;
            }
            g->cmd[g->nCmds].list = (uint8_t)l;
            g->cmd[g->nCmds].index = i;
            g->nCmds++;
            open = true;
        }
    }
    /* each pass but the blur's, one row each; the blur's pairs together */
    char words[64], name[160];
    int chainFirst = -1, chainN = 0;
    for (int k = 0; k < ng; k++) {
        if (chainPass(&s_g[k])) {
            if (chainFirst < 0) {
                chainFirst = k;
            }
            if (chainFirst + chainN == k) {
                chainN++; /* the chain's passes in a row */
            }
            continue;
        }
        groupWords(&s_g[k], words, sizeof(words));
        int same = 0;
        for (int j = 0; j < k; j++) {
            char w2[64];
            if (!chainPass(&s_g[j])) {
                groupWords(&s_g[j], w2, sizeof(w2));
                same += strcmp(w2, words) == 0;
            }
        }
        if (same) {
            snprintf(name, sizeof(name), "the glow: %s, pass %d, not drawn (priced)", words,
                     same + 1);
        } else {
            snprintf(name, sizeof(name), "the glow: %s not drawn (priced)", words);
        }
        cmdsRow(name, &s_g[k], 1);
    }
    if (chainN >= 2) {
        snprintf(name, sizeof(name),
                 "the glow: its blur, %d passes as recorded, not drawn (priced)", chainN);
        cmdsRow(name, &s_g[chainFirst], chainN);
        if (rd__glow_blur_on()) {
            add(RD_CS_BLUR_ACROSS, "the glow: its blur's across pass not drawn (priced)");
            add(RD_CS_BLUR_DOWN, "the glow: its blur's down pass not drawn (priced)");
        } else {
            for (int p = 0; p + 1 < chainN; p += 2) {
                snprintf(name, sizeof(name), "the glow: its blur pair %d of %d not drawn (priced)",
                         p / 2 + 1, chainN / 2);
                cmdsRow(name, &s_g[chainFirst + p], 2);
            }
        }
    }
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
    glowRows(b);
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
    const RdCostSplitRow *r = inForce(RD_CS_CMDS);
    uint32_t n = 0;
    for (int k = 0; r && f && k < r->nCmds; k++) {
        const int l = r->cmd[k].list;
        const uint32_t i = r->cmd[k].index;
        if (l < RD_LIST_COUNT && i < f->lists[l].count &&
            !rd__cmd_is_state(f->lists[l].cmds[i].type) && f->lists[l].cmds[i].type != RDC_NOP) {
            f->lists[l].cmds[i].type = RDC_NOP;
            n++;
        }
    }
    if (n) {
        char d[48];
        snprintf(d, sizeof(d), "%u commands made NOPs", n);
        taken(d);
    }
    return n;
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

bool rd__cost_split_blur_skip(int down)
{
    if (!inForce(down ? RD_CS_BLUR_DOWN : RD_CS_BLUR_ACROSS)) {
        return false;
    }
    taken(NULL);
    return true;
}
