/* rd_cost_split.c: the rc bench's rows that split list 3, list 0 and the
 * glow, and the traffic by piece of a timed frame (rd_cost_split.h says
 * what and why). */
#include "rd_cost_split.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_bench.h"
#include "rd_glow_blur.h" /* rd__glow_blur_on: the blur as two passes */
#include "rd_try_rows.h"  /* rd__tr_glow_pin: the paste row of this release */
#include "rd_internal.h"

static RdCostSplitRow s_rows[RD_CS_ROWS];
static int s_nRows;
static int s_force = -1;        /* the row in force, -1 none */
static bool s_said[RD_CS_ROWS]; /* its line said (a plan says each anew) */
static uint32_t s_breakReplay;  /* the replay the break was taken in (once a replay) */
static bool s_breakTaken;
/* the break rows' attachments (rd__cost_split_break_ops): the command the replay is at (its
   replay), and whether the pass the break began had its loads changed */
static int s_atList = -1;
static uint32_t s_atIndex, s_atReplay, s_opsReplay;
/* the rows the plan left out (rd__cost_split_dropped): their count and
   names with why */
static int s_nDropped;
static char s_dropped[512];
static size_t s_droppedAt;

static void dropped(const char *name, const char *why)
{
    s_nDropped++;
    if (s_droppedAt < sizeof(s_dropped)) {
        const int w = snprintf(s_dropped + s_droppedAt, sizeof(s_dropped) - s_droppedAt,
                               "%s%s (%s)", s_droppedAt ? ", " : "", name, why);
        s_droppedAt += w > 0 ? (size_t)w : 0u;
    }
}

int rd__cost_split_dropped(const char **text)
{
    if (text) {
        *text = s_dropped;
    }
    return s_nDropped;
}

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
        dropped(name, "past the cost split's 32 rows a frame, RD_CS_ROWS");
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

static void glowPassRows(const RdBenchFrame *b);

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
    if (total == 0) {
        return; /* none: not offered */
    }
    if (total > RD_CS_CMDS) {
        dropped(name, "more commands than a row holds, RD_CS_CMDS 96");
        return;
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
    const int firstRow = s_nRows;
    glowPassRows(b);
    /* every row of the glow's passes keeps the frame's light plan (the
     * header); the chain as a whole is the row without the pin */
    for (int k = firstRow; k < s_nRows; k++) {
        s_rows[k].glowPin = 1;
    }
    if (s_nRows > firstRow) {
        knockRow("the glow: none of it drawn (priced)", GLOW_BITS);
    }
}

static void glowPassRows(const RdBenchFrame *b)
{
    const RdFrame *f = &b->f;
    RdStateBlock st = f->startState;
    int ng = 0;
    bool past = false;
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
                    if (!past) {
                        past = true; /* said once: the passes after it under it */
                        dropped("the glow's passes after its 40th",
                                "past the glow's table of 40 passes, GLOW_GROUPS");
                    }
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

/* list 0 of b holds a state command the row of kind changes (its TESTs with
   the alpha test on; with an AFAIL other than KEEP; its BLENDs or ABEs with
   blending on) */
static bool l0Has(const RdBenchFrame *b, int kind)
{
    const RdCmd *cmds = b->orig[0] ? b->orig[0] : b->f.lists[0].cmds;
    for (uint32_t i = 0; cmds && i < b->f.lists[0].count; i++) {
        const RdCmd *c = &cmds[i];
        if ((kind == RD_CS_L0_ATE_OFF && c->type == RDC_TEST && c->b[0]) ||
            (kind == RD_CS_L0_AFAIL_KEEP && c->type == RDC_TEST && c->b[0] &&
             c->b[3] != RD_AFAIL_KEEP) ||
            (kind == RD_CS_L0_BLEND_OFF &&
             ((c->type == RDC_BLEND && c->b[2]) || (c->type == RDC_ABE && c->b[0])))) {
            return true;
        }
    }
    return false;
}

/* the base replay's DATE snapshot copies (rd__cost_split_base), UINT32_MAX
   not known */
static uint32_t s_baseDate = UINT32_MAX;

bool rd__cost_split_wants_base(const RdBenchFrame *b)
{
    return g_rd.hasDevice && b && b->classCount[RD_BENCH_C_COMPOSITES] != 0 &&
           !g_rd.profile.dateStencil && !rd__cost_split_lost();
}

void rd__cost_split_base(uint32_t dateCopies)
{
    s_baseDate = dateCopies;
}

int rd__cost_split_plan(const RdBenchFrame *b)
{
    int opsArm = -1; /* list 0's break row's command: its ops rows after the glow's */
    const uint32_t baseDate = s_baseDate;
    s_baseDate = UINT32_MAX; /* the next frame's own */
    static bool s_lostSaid;
    s_nRows = 0;
    s_force = -1;
    memset(s_said, 0, sizeof(s_said));
    s_nDropped = 0;
    s_dropped[0] = '\0';
    s_droppedAt = 0;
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
    /* list 3: the shadow.  The count's and the levels' rows were knock-outs
       (their commands made NOPs), which changed what the rest of the frame
       did: with the resolve a NOP the scan saw no source, so the levels and
       the composites had no box (drawn whole, the empty composites' skip
       off), the three composites no shared DATE set-up (three snapshots,
       each its own pass and SCENE's pass ended and loaded again), the
       stencil window was never closed (every later pass on SCENE's depth
       loaded and stored its stencil, the DATE cut refused) and the count
       target's clear was drawn; with the levels NOPs the composites lost
       their box and the shared set-up the same way.  The Pixel 4 XL read
       them +8.4 to +18.5 and +4.7 to +11.8 ms.  Now each is a mode its own
       sites read: the passes left out, everything else as drawn */
    if (HAS(RD_BENCH_C_WINDOW)) {
        knockRow("list 3: the shadow window off: no reset, volumes, count, levels or composites "
                 "(priced)",
                 CBIT(RD_BENCH_C_WINDOW) | CBIT(RD_BENCH_C_RESOLVE) | CBIT(RD_BENCH_C_VOLUMES) |
                     CBIT(RD_BENCH_C_LEVELS) | CBIT(RD_BENCH_C_COMPOSITES));
    }
    if (HAS(RD_BENCH_C_VOLUMES)) {
        add(RD_CS_VOLUMES_OFF,
            "list 3: the shadow volumes' stencil draws not drawn, their box kept (priced)");
    }
    if (HAS(RD_BENCH_C_VOLUMES)) {
        add(RD_CS_VOLUMES_PIXEL,
            "list 3: the shadow volumes' stencil draws under a one-pixel scissor (priced)");
    }
    if (HAS(RD_BENCH_C_RESOLVE)) {
        add(RD_CS_COUNT_OFF,
            "list 3: the shadow count's pass not drawn, its box and window kept (priced)");
    }
    if (HAS(RD_BENCH_C_LEVELS)) {
        add(RD_CS_LEVELS_OFF,
            "list 3: the shadow levels' passes not drawn, their boxes kept (priced)");
    }
    if (HAS(RD_BENCH_C_COMPOSITES)) {
        /* only where the frame's base replay copied the snapshot: its
           composites can draw nothing (fx-lamps-opening: no volume, the
           three composites' knock-out removes 3 commands and changes no
           pass and no draw), and then no copy is reached to leave out and
           the row priced nothing (the host check: "changed nothing") */
        if (!g_rd.profile.dateStencil && baseDate == 0u) {
            rd__log("cost split: list 3: the DATE snapshots' copies row not offered on frame "
                    "%u: its base replay copied no DATE snapshot (its composites drew none)",
                    (unsigned)b->f.number);
        } else if (!g_rd.profile.dateStencil) {
            add(RD_CS_DATE_HELD,
                "list 3: the DATE snapshots' copies not drawn, the one held read (priced)");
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
            /* their per-fragment parts, each changed in list 0's state
               commands (rd__cost_split_knock) */
            if (l0Has(b, RD_CS_L0_ATE_OFF)) {
                add(RD_CS_L0_ATE_OFF, "list 0: its alpha test off, one pass a draw without "
                                      "discard (priced)");
            }
            if (l0Has(b, RD_CS_L0_AFAIL_KEEP)) {
                add(RD_CS_L0_AFAIL_KEEP, "list 0: its alpha test's failing pass not drawn, "
                                         "AFAIL KEEP (priced)");
            }
            if (l0Has(b, RD_CS_L0_BLEND_OFF)) {
                add(RD_CS_L0_BLEND_OFF, "list 0: its blending off (priced)");
            }
        }
        if (HAS(RD_BENCH_C_L0_LARGE)) {
            knockRow("list 0: its draws over a quarter of the picture not drawn (priced)",
                     CBIT(RD_BENCH_C_L0_LARGE));
        }
        /* the break's pass begins loaded, so it is no pass begun with its
           stencil cleared: the shadow volumes' merge into it (rd_shadow_merge.c)
           is refused and they take a pass of their own (the Pixel 4 XL: the
           row's replays "volumes merged 0" against the baseline's 1, two
           passes more); the name says so where the merge is on */
        const bool merged = rd__shadow_merge_on() && HAS(RD_BENCH_C_VOLUMES);
        RdCostSplitRow *r =
            add(RD_CS_BREAK, merged ? "list 0: SCENE's pass ended and begun once more at its "
                                      "middle (the volumes' merge lost; priced)"
                                    : "list 0: SCENE's pass ended and begun once more at its "
                                      "middle (priced)");
        if (r) {
            r->armList = 0;
            r->armIndex = b->f.lists[0].count / 2u;
            opsArm = (int)r->armIndex;
        }
    }
#undef HAS
    glowRows(b);
    if (opsArm >= 0) {
        /* the same break with its attachments' bytes taken out step by step (the most telling
           first: a frame past the 32 rows keeps it): a pass
           boundary's own price against its loads and stores (rd__cost_split_break_ops) */
        static const struct {
            uint8_t ops;
            const char *name;
        } k_ops[] = {
            {RD_CS_BREAK_OPS_DS_BOTH,
             ("list 0: SCENE's pass broken at its middle, depth and stencil not stored or "
              "loaded (priced)")},
            {RD_CS_BREAK_OPS_ALL_LOAD,
             ("list 0: SCENE's pass broken at its middle, nothing loaded after it (priced)")},
            {RD_CS_BREAK_OPS_DS_LOAD,
             ("list 0: SCENE's pass broken at its middle, its depth and stencil not loaded "
              "after (priced)")},
        };

        for (size_t k = 0; k < sizeof(k_ops) / sizeof(k_ops[0]); k++) {
            RdCostSplitRow *o = add(RD_CS_BREAK, k_ops[k].name);
            if (o) {
                o->armList = 0;
                o->armIndex = (uint32_t)opsArm;
                o->breakOps = k_ops[k].ops;
            }
        }
    }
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

bool rd__cost_split_glow_pin(void)
{
    /* and the experiment row that leaves the glow's paste out (rd_try_rows.h
       RD_TR_V124_PASTE_CRACK) */
    return (s_force >= 0 && s_rows[s_force].glowPin != 0) || rd__tr_glow_pin();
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

/* list 0's state commands of f changed for an RD_CS_L0_ATE_OFF,
   _AFAIL_KEEP or _BLEND_OFF row in force: their count */
static uint32_t editList0(RdFrame *f)
{
    if (s_force < 0 || !f || !f->lists[0].count) {
        return 0;
    }
    const int kind = s_rows[s_force].kind;
    if (kind != RD_CS_L0_ATE_OFF && kind != RD_CS_L0_AFAIL_KEEP && kind != RD_CS_L0_BLEND_OFF) {
        return 0;
    }
    uint32_t n = 0;
    for (uint32_t i = 0; i < f->lists[0].count; i++) {
        RdCmd *c = &f->lists[0].cmds[i];
        if (kind == RD_CS_L0_ATE_OFF && c->type == RDC_TEST && c->b[0]) {
            c->b[0] = 0;
            n++;
        } else if (kind == RD_CS_L0_AFAIL_KEEP && c->type == RDC_TEST && c->b[0] &&
                   c->b[3] != RD_AFAIL_KEEP) {
            c->b[3] = RD_AFAIL_KEEP;
            n++;
        } else if (kind == RD_CS_L0_BLEND_OFF && c->type == RDC_BLEND && c->b[2]) {
            c->b[2] = 0;
            n++;
        } else if (kind == RD_CS_L0_BLEND_OFF && c->type == RDC_ABE && c->b[0]) {
            c->b[0] = 0;
            n++;
        }
    }
    if (n) {
        char d[64];
        snprintf(d, sizeof(d), "%u state commands of list 0 changed", n);
        taken(d);
    }
    return n;
}

uint32_t rd__cost_split_knock(RdFrame *f)
{
    if (editList0(f)) {
        return 0; /* no command made a NOP */
    }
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
    s_atList = l; /* where the replay is (the first half's stores, rd__cost_split_break_ops) */
    s_atIndex = i;
    s_atReplay = g_rd.replayCounter;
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

void rd__cost_split_break_ops(struct RhiRenderPassDesc *p, uint32_t cid)
{
    const RdCostSplitRow *r = inForce(RD_CS_BREAK);
    if (!r || r->breakOps == RD_CS_BREAK_OPS_KEEP || cid != tgt(RD_TARGET_SCENE)) {
        return;
    }
    const uint32_t rep = g_rd.replayCounter;
    unsigned n = 0;
    if (s_breakTaken && s_breakReplay == rep) {
        if (s_opsReplay == rep) {
            return; /* the pass the break began is changed alone */
        }
        s_opsReplay = rep;
        if (r->breakOps == RD_CS_BREAK_OPS_ALL_LOAD && p->color[0].load == RHI_LOAD_LOAD) {
            p->color[0].load = RHI_LOAD_DONT_CARE;
            n++;
        }
        if (p->depth.texture.id && !p->depth.readable) {
            if (p->depth.depthLoad == RHI_LOAD_LOAD) {
                p->depth.depthLoad = RHI_LOAD_DONT_CARE;
                n++;
            }
            if (p->depth.stencilLoad == RHI_LOAD_LOAD) {
                p->depth.stencilLoad = RHI_LOAD_DONT_CARE;
                n++;
            }
        }
    } else if (r->breakOps == RD_CS_BREAK_OPS_DS_BOTH && s_atReplay == rep &&
               (s_atList < r->armList || (s_atList == r->armList && s_atIndex < r->armIndex)) &&
               p->depth.texture.id && !p->depth.readable) {
        /* SCENE's pass begun before the break's command: the half the break ends */
        if (p->depth.store == RHI_STORE_STORE) {
            p->depth.store = RHI_STORE_DONT_CARE;
            n++;
        }
        if (p->depth.stencilStore == RHI_STORE_STORE) {
            p->depth.stencilStore = RHI_STORE_DONT_CARE;
            n++;
        }
    }
    if (n) {
        g_rdPerf.rowReplaced += n;
        char d[48];
        snprintf(d, sizeof(d), "%u attachment ops made DONT_CARE", n);
        taken(d);
    }
}

bool rd__cost_split_count_off(void)
{
    if (!inForce(RD_CS_COUNT_OFF)) {
        return false;
    }
    taken(NULL);
    return true;
}

bool rd__cost_split_levels_off(uint32_t color)
{
    if (!inForce(RD_CS_LEVELS_OFF) ||
        (color && color != tgt(RD_TARGET_SHADOW0) && color != tgt(RD_TARGET_SHADOW1) &&
         color != tgt(RD_TARGET_SHADOW2))) {
        return false;
    }
    taken(NULL);
    return true;
}

bool rd__cost_split_volumes_off(void)
{
    if (!inForce(RD_CS_VOLUMES_OFF)) {
        return false;
    }
    taken(NULL);
    return true;
}

bool rd__cost_split_volumes_pixel(void)
{
    if (rd__tr_forced() == RD_TR_V124_VOL_HALF && rd__tr_bench_row()) {
        return true; /* the experiment row's half scissor (rd__cs_vol_rect) */
    }
    if (!inForce(RD_CS_VOLUMES_PIXEL)) {
        return false;
    }
    taken(NULL);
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

/* ------------------------------------------------------------ the traffic */

#define TR_PIECES 64

typedef struct Piece {
    int8_t kind, list, post;
    int16_t target;
    uint64_t b[5]; /* colour loaded, colour stored, depth loaded, depth stored, copied */
} Piece;

static struct {
    int armed; /* __atomic: the next replay begun is noted */
    bool active;
    int done; /* __atomic: a replay noted since the arm */
    int n;
    uint32_t over; /* pieces past the table (their bytes in rest) */
    uint64_t rest[5];
    uint64_t at[5];
    Piece p[TR_PIECES];
} s_tr;

static void trCounters(uint64_t o[5])
{
    RhiStats st;
    rhi_get_stats(&st);
    o[0] = st.passColorLoadBytes;
    o[1] = st.passColorStoreBytes;
    o[2] = st.passDepthLoadBytes;
    o[3] = st.passDepthStoreBytes;
    o[4] = st.copyTextureBytes;
}

/* the bytes since the last piece began onto it (or the rest past the table) */
static void trClose(void)
{
    uint64_t now[5];
    trCounters(now);
    uint64_t *to = s_tr.over ? s_tr.rest : s_tr.n > 0 ? s_tr.p[s_tr.n - 1].b : NULL;
    for (int k = 0; k < 5; k++) {
        if (to) {
            to[k] += now[k] - s_tr.at[k];
        }
        s_tr.at[k] = now[k];
    }
}

void rd__cost_traffic_arm(void)
{
    __atomic_store_n(&s_tr.done, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&s_tr.armed, 1, __ATOMIC_RELEASE);
}

void rd__cost_traffic_begin(void)
{
    if (!__atomic_exchange_n(&s_tr.armed, 0, __ATOMIC_ACQ_REL)) {
        return;
    }
    s_tr.active = true;
    s_tr.n = 0;
    s_tr.over = 0;
    memset(s_tr.rest, 0, sizeof(s_tr.rest));
    trCounters(s_tr.at);
}

void rd__cost_traffic_pass(int kind, int target, int post)
{
    if (!s_tr.active) {
        return;
    }
    trClose();
    if (s_tr.n >= TR_PIECES) {
        s_tr.over++;
        return;
    }
    Piece *p = &s_tr.p[s_tr.n++];
    memset(p, 0, sizeof(*p));
    p->kind = (int8_t)kind;
    p->list = (int8_t)rd__replay_list();
    p->post = (int8_t)post;
    p->target = (int16_t)target;
}

void rd__cost_traffic_end(void)
{
    if (!s_tr.active) {
        return;
    }
    trClose();
    s_tr.active = false;
    __atomic_store_n(&s_tr.done, 1, __ATOMIC_RELEASE);
}

static double mb(uint64_t b)
{
    return (double)b / (1024.0 * 1024.0);
}

int rd__cost_traffic_line(char *buf, size_t n)
{
    if (n == 0 || !__atomic_load_n(&s_tr.done, __ATOMIC_ACQUIRE)) {
        return 0;
    }
    size_t at = 0;
    uint64_t all[5] = {0, 0, 0, 0, 0};
    int w = snprintf(buf, n,
                     "traffic a picture by piece (the baseline, one replay; MB loaded/stored, "
                     "colour then depth, as the RHI counted each pass's load and store ops):");
    for (int k = 0; k <= s_tr.n && w >= 0 && (size_t)w < n - at; k++) {
        at += (size_t)w;
        const Piece *p = k < s_tr.n ? &s_tr.p[k] : NULL;
        const uint64_t *b = p ? p->b : s_tr.rest;
        for (int j = 0; j < 5; j++) {
            all[j] += b[j];
        }
        if (!p) {
            w = s_tr.over ? snprintf(buf + at, n - at,
                                     " %u more pieces colour %.1f/%.1f depth %.1f/%.1f;", s_tr.over,
                                     mb(b[0]), mb(b[1]), mb(b[2]), mb(b[3]))
                          : 0;
            continue;
        }
        char what[48];
        if (p->kind == RD_PERF_PASS_RENDER && p->post >= 0 && p->post < RD_PERF_POST_COUNT) {
            snprintf(what, sizeof(what), "%s", rd_perf_post_name(p->post));
        } else if (p->kind == RD_PERF_PASS_RENDER) {
            snprintf(what, sizeof(what), "list %d", (int)p->list);
        } else {
            snprintf(what, sizeof(what), "%s", rd_perf_pass_kind_name(p->kind));
        }
        if ((b[0] | b[1] | b[2] | b[3] | b[4]) == 0) {
            w = snprintf(buf + at, n - at, " %d %s %s 0;", k + 1, what,
                         rd_perf_target_name(p->target));
        } else if (b[4]) {
            w = snprintf(buf + at, n - at,
                         " %d %s %s colour %.1f/%.1f depth %.1f/%.1f copied %.1f;", k + 1, what,
                         rd_perf_target_name(p->target), mb(b[0]), mb(b[1]), mb(b[2]), mb(b[3]),
                         mb(b[4]));
        } else {
            w = snprintf(buf + at, n - at, " %d %s %s colour %.1f/%.1f depth %.1f/%.1f;", k + 1,
                         what, rd_perf_target_name(p->target), mb(b[0]), mb(b[1]), mb(b[2]),
                         mb(b[3]));
        }
    }
    if (w >= 0 && (size_t)w < n - at) {
        at += (size_t)w;
        w = snprintf(buf + at, n - at,
                     " all: loaded %.1f (colour %.1f, depth %.1f), stored %.1f (colour %.1f, depth "
                     "%.1f), copied %.1f",
                     mb(all[0] + all[2]), mb(all[0]), mb(all[2]), mb(all[1] + all[3]), mb(all[1]),
                     mb(all[3]), mb(all[4]));
        if (w >= 0 && (size_t)w < n - at) {
            at += (size_t)w;
        }
    }
    __atomic_store_n(&s_tr.done, 0, __ATOMIC_RELEASE); /* said once */
    return (int)at;
}

RhiRect rd__cs_vol_rect(RhiRect sc)
{
    if (rd__tr_volumes_half(&sc)) {
        return sc; /* the experiment row (rd_try_rows.h RD_TR_V124_VOL_HALF) */
    }
    return (RhiRect){0, 0, 1u, 1u};
}
