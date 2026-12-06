/* rd_sheet_price.c: the rc bench's price of folding a run of stacked
 * additive sheets into one draw (rd_sheet_price.h says what and why). */
#include "rd_sheet_price.h"

#include <stdio.h>
#include <string.h>

#include "rd_cost_split.h" /* rd__cost_split_lost: no row on a start after a lost one */
#include "rd_replay.h"

static const char *const k_rows[RD_SP_ROWS] = {
    /* each under 96 bytes: RdBenchVariant.name */
    [RD_SP_KNOCK] = "sheet fold: the run of stacked sheets not drawn (priced)",
    [RD_SP_TEX1] = "sheet fold: the run drawn with a 1 x 1 texture (priced)",
    [RD_SP_NOBLEND] = "sheet fold: the run drawn with its blend off (priced)",
};

/* ------------------------------------------------------------ the pure part */

bool rd_sp_member(int l, const RdCmd *c, const RdStateBlock *st, uint32_t scene)
{
    const RdDrawState *d = &st->ds;
    return l >= 4 && l <= 6 && c->type == RDC_MESH && st->color == scene && d->abe &&
           d->blend == RD_BLEND_CS_FIX_ADD_CD && !d->pabe && d->test.date == RD_DATE_OFF &&
           st->aa1 == 0u && d->colclamp && d->texEnabled;
}

void rd_sp_scan_reset(RdSpScan *s, uint32_t scene)
{
    memset(s, 0, sizeof(*s));
    s->scene = scene;
    s->list = s->bestList = -1;
}

static void scanClose(RdSpScan *s)
{
    if (s->open && s->n > s->bestN) {
        s->bestList = s->list;
        s->bestFirst = s->first;
        s->bestLast = s->last;
        s->bestN = s->n;
        s->bestTex = s->tex;
    }
    s->open = false;
}

void rd_sp_scan_cmd(RdSpScan *s, int l, uint32_t i, const RdCmd *c, const RdStateBlock *st)
{
    if (rd__cmd_is_state(c->type) || c->type == RDC_NOP || c->type == RDC_OVERLAY_TEXT) {
        return; /* state between members joins them */
    }
    if (!rd_sp_member(l, c, st, s->scene)) {
        scanClose(s); /* another action ends the run */
        return;
    }
    if (s->open && s->list == l && s->tex == st->tex && s->texFn == st->ds.texFn) {
        s->last = i;
        s->n++;
        return;
    }
    scanClose(s);
    s->open = true;
    s->list = l;
    s->first = s->last = i;
    s->n = 1;
    s->tex = st->tex;
    s->texFn = st->ds.texFn;
}

bool rd_sp_scan_end(RdSpScan *s)
{
    scanClose(s);
    return s->bestN >= RD_SP_MIN;
}

const char *rd__sprice_name(int k)
{
    return k >= 0 && k < RD_SP_ROWS ? k_rows[k] : "";
}

/* ------------------------------------------------ the renderer's part */

static struct {
    int force;            /* the row in force, -1 none */
    uint32_t count;       /* its run's list's command count, when planned */
    int list;             /* the run's list, -1 none */
    uint32_t first, last; /* the run's commands, inclusive */
    uint32_t members;     /* its members (by the plan's rule) */
    uint32_t said;        /* each row's line said this frame (bit k) */
    uint32_t replay;      /* the replay the counts below are of (+ 1) */
    uint32_t seen;        /* members met this replay */
    /* NOBLEND: the walk's ABE turned off, its own value */
    RdStateBlock *st;
    bool off;
    uint8_t ownAbe;
} s_sp = {.force = -1, .list = -1};

static void sceneWalk(void *user, int l, uint32_t i, const RdCmd *c, const RdStateBlock *st)
{
    rd_sp_scan_cmd((RdSpScan *)user, l, i, c, st);
}

void rd__sprice_plan(const RdFrame *f)
{
    rd__sprice_force(-1);
    s_sp.said = 0;
    s_sp.count = 0;
    s_sp.list = -1;
    s_sp.members = 0;
    if (!f || !g_rd.hasDevice) {
        return;
    }
    RdSpScan scan;
    rd_sp_scan_reset(&scan, rd_target(RD_TARGET_SCENE).id);
    RdStateBlock st = f->startState;
    rd__walk(f, (int)f->keep, &st, sceneWalk, &scan);
    if (!rd_sp_scan_end(&scan) || scan.bestList < 0) {
        return;
    }
    s_sp.list = scan.bestList;
    s_sp.count = f->lists[scan.bestList].count;
    s_sp.first = scan.bestFirst;
    s_sp.last = scan.bestLast;
    s_sp.members = scan.bestN;
}

bool rd__sprice_offer(int k)
{
    if (k < 0 || k >= RD_SP_ROWS || s_sp.list < 0 || rd__cost_split_lost() ||
        g_rd.passSamples > 1) {
        return false;
    }
    return true;
}

void rd__sprice_force(int k)
{
    /* the threads idle (the bench's apply): no walk reads any of this now */
    s_sp.force = k >= 0 && k < RD_SP_ROWS ? k : -1;
    s_sp.replay = 0;
    s_sp.seen = 0;
    s_sp.st = NULL;
    s_sp.off = false;
}

int rd__sprice_forced(void)
{
    return s_sp.force;
}

/* the row's line, once a frame */
static void taken(const char *what)
{
    const int k = s_sp.force;
    if (k < 0 || (s_sp.said >> k) & 1u) {
        return;
    }
    s_sp.said |= 1u << k;
    rd__log("sheet price: %s: %s (the rc bench's row; replay %u; reported once a frame)", k_rows[k],
            what, g_rd.replayCounter);
}

/* the walk's frame (the bench's copy of the planned one: its lists by
   index, the run's list of the planned length) */
static const RdFrame *s_walkF;

/* command c of the walk's frame f is a member of the planned run (by its
   index in the run's list) */
static bool member(const RdFrame *f, const RdCmd *c)
{
    if (s_sp.force < 0 || !f || s_sp.list < 0 || f->lists[s_sp.list].count != s_sp.count) {
        return false;
    }
    const RdCmd *base = f->lists[s_sp.list].cmds;
    s_walkF = f;
    return c >= base + s_sp.first && c <= base + s_sp.last && c->type == RDC_MESH;
}

/* a member met this replay: counted (rowReplaced), the first said */
static bool firstOfReplay(void)
{
    const bool first = s_sp.replay != g_rd.replayCounter + 1u;
    if (first) {
        s_sp.replay = g_rd.replayCounter + 1u;
        s_sp.seen = 0;
    }
    s_sp.seen++;
    g_rdPerf.rowReplaced++; /* the bench's count of the members the row replaced or changed */
    return first;
}

bool rd__sprice_vu(Replay *r, const RdFrame *f, const RdCmd *c)
{
    if (s_sp.force < 0 || !member(f, c)) {
        return false;
    }
    const int k = s_sp.force;
    const bool first = firstOfReplay();
    if (k == RD_SP_TEX1) {
        return false; /* drawn, its texture the dummy (rd__sprice_tex) */
    }
    if (k == RD_SP_NOBLEND) {
        if (!s_sp.off) {
            s_sp.ownAbe = r->st.ds.abe;
            s_sp.off = true;
        }
        s_sp.st = &r->st;
        r->st.ds.abe = 0; /* the member drawn unblended; put back where the run ends */
        if (first) {
            char what[160];
            snprintf(what, sizeof(what), "the run %d:%u..%u (%u sheets) drawn with ABE off",
                     s_sp.list, s_sp.first, s_sp.last, s_sp.members);
            taken(what);
        }
        return false;
    }
    if (first) {
        char what[160];
        snprintf(what, sizeof(what), "the run %d:%u..%u (%u sheets) not drawn", s_sp.list,
                 s_sp.first, s_sp.last, s_sp.members);
        taken(what);
    }
    return true;
}

void rd__sprice_tex(const RdCmd *c, DrawSetup *ds)
{
    if (s_sp.force != RD_SP_TEX1 || !ds || !member(s_walkF, c)) {
        return;
    }
    if (s_sp.seen == 1u) {
        char what[160];
        snprintf(what, sizeof(what),
                 "the run %d:%u..%u (%u sheets) drawn with the 1 x 1 dummy as its texture",
                 s_sp.list, s_sp.first, s_sp.last, s_sp.members);
        taken(what);
    }
    ds->tex = g_rd.dummy;
}

/* NOBLEND: the walk's own ABE back */
static void putBack(RdStateBlock *st)
{
    if (s_sp.off && st) {
        st->ds.abe = s_sp.ownAbe;
    }
    s_sp.off = false;
    s_sp.st = NULL;
}

void rd__sprice_list(int l, RdStateBlock *st)
{
    (void)l;
    if (s_sp.force == RD_SP_NOBLEND && s_sp.off) {
        putBack(st);
    }
}

void rd__sprice_state(const RdCmd *c, RdStateBlock *st)
{
    if (s_sp.force != RD_SP_NOBLEND || !s_sp.off || (c->type != RDC_ABE && c->type != RDC_BLEND)) {
        return;
    }
    s_sp.ownAbe = st->ds.abe; /* the GS's own, just applied */
    st->ds.abe = 0;           /* still inside the run: the next member's */
}

void rd__sprice_action(const RdCmd *c)
{
    if (s_sp.force != RD_SP_NOBLEND || !s_sp.off) {
        return;
    }
    if (member(s_walkF, c)) {
        return; /* a member: its hook keeps ABE off */
    }
    putBack(s_sp.st);
}
