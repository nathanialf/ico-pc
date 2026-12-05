/* rd_sheet_price.c: the rc bench's price of folding a run of stacked
 * additive sheets into one draw (rd_sheet_price.h says what and why). */
#include "rd_sheet_price.h"

#include <stdio.h>
#include <string.h>

#include "rd_cost_split.h" /* rd__cost_split_lost: no row on a start after a lost one */
#include "rd_fog_ro.h"     /* rd__fog_ro_open_for: the depth readable in the pass */
#include "rd_replay.h"
#include "rd_thread.h"   /* rd__stats_here: the fold's draw counted */
#include "shaders_gen.h" /* ico_find_shader */

#define SP_MODULE "adreno_fold_ps"

static const struct {
    const char *name; /* under 96 bytes: RdBenchVariant.name */
    uint8_t taps;     /* the fold's taps, 0 no fold draw */
    uint8_t depth;    /* the fold reads SCENE's depth and compares */
} k_rows[RD_SP_ROWS] = {
    [RD_SP_KNOCK] = {"sheet fold: the run of stacked sheets not drawn (priced)", 0, 0},
    [RD_SP_N1] = {"sheet fold: the run by one full-target draw of 1 bilinear tap (priced)", 1, 0},
    [RD_SP_N6] = {"sheet fold: the run by one full-target draw of 6 bilinear taps summed (priced)",
                  6, 0},
    [RD_SP_N12] =
        {"sheet fold: the run by one full-target draw of 12 bilinear taps summed (priced)", 12, 0},
    [RD_SP_N21] =
        {"sheet fold: the run by one full-target draw of 21 bilinear taps summed (priced)", 21, 0},
    [RD_SP_Z6] =
        {"sheet fold: the run by one draw of 6 taps, SCENE's depth and 6 compares (priced)", 6, 1},
    [RD_SP_Z21] = {"sheet fold: the run by one draw of 21 taps, SCENE's depth and 21 compares "
                   "(priced)",
                   21, 1},
    [RD_SP_TEX1] = {"sheet fold: the run drawn with a 1 x 1 texture (priced)", 0, 0},
    [RD_SP_NOBLEND] = {"sheet fold: the run drawn with its blend off (priced)", 0, 0},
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
    return k >= 0 && k < RD_SP_ROWS ? k_rows[k].name : "";
}

uint32_t rd__sprice_taps(int k)
{
    return k >= 0 && k < RD_SP_ROWS ? k_rows[k].taps : 0u;
}

bool rd__sprice_depth(int k)
{
    return k >= 0 && k < RD_SP_ROWS && k_rows[k].depth != 0;
}

/* ------------------------------------------------ the renderer's part */

static struct {
    int force;            /* the row in force, -1 none */
    uint32_t count;       /* its run's list's command count, when planned */
    int list;             /* the run's list, -1 none */
    uint32_t first, last; /* the run's commands, inclusive */
    uint32_t members;     /* its members (by the plan's rule) */
    uint32_t said;        /* each row's line said this frame (bit k) */
    uint32_t drawnAt;     /* the replay (g_rd.replayCounter + 1) the fold drew in */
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
    if (k_rows[k].taps && !ico_find_shader(SP_MODULE)) {
        return false;
    }
    return true;
}

void rd__sprice_force(int k)
{
    /* the threads idle (the bench's apply): no walk reads any of this now */
    s_sp.force = k >= 0 && k < RD_SP_ROWS ? k : -1;
    s_sp.drawnAt = 0;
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
    rd__log("sheet price: %s: %s (the rc bench's row; replay %u; reported once a frame)",
            k_rows[k].name, what, g_rd.replayCounter);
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

static bool sceneRec(RdTargetRec **out)
{
    RdTargetRec *t = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
    *out = t;
    return t && t->color.id;
}

/* the fold's draw: one full-target draw through adreno_fold_ps over SCENE in
   the pass the first member draws in (begun there as its own draw would
   be), SCENE's depth attached, test ALWAYS, no write, blended ONE / ONE */
static void foldDraw(Replay *r)
{
    const int k = s_sp.force;
    char what[240];
    RdTargetRec *sc = NULL;
    const uint32_t sceneId = rd_target(RD_TARGET_SCENE).id;
    if (!sceneRec(&sc) || r->st.color != sceneId || !r->st.depth || !sc->withDepth ||
        !sc->depth.id || g_rd.passSamples > 1 || g_rd.dstMode != RD_BLEND_EXACT_OFF) {
        taken("no draw: the member's target is not SCENE with its depth, multisampled, or the "
              "exact blend; the run left out");
        return;
    }
    rd__replay_vu_flush(r); /* the merge's open run before the fold */
    DrawSetup ds;
    memset(&ds, 0, sizeof(ds));
    ds.tc = sc;
    ds.tdId = r->st.depth;
    ds.depthFmt = RHI_FMT_D32F_S8;
    ds.tex = ds.dateTex = g_rd.dummy;
    ds.tw = sc->tw;
    ds.th = sc->th;
    ds.screenCopy = 1;
    if (!rd__replay_bind_draw(r, &ds).id || !r->passOpen) {
        taken("no draw: no pass or group; the run left out");
        return;
    }
    const bool depth = k_rows[k].depth != 0;
    const bool ro = rd__fog_ro_open_for(r);
    if (depth && !ro) {
        snprintf(what, sizeof(what),
                 "no draw: the pass at command %d:%u is not the fog's read-only depth pass "
                 "(SCENE's depth not readable in it); the run of %u sheets left out",
                 s_sp.list, s_sp.first, s_sp.members);
        taken(what);
        return;
    }
    if (!g_rd.fs[RD_FS_ADR_FOLD].id && ico_find_shader(SP_MODULE)) {
        g_rd.fs[RD_FS_ADR_FOLD] = rd__make_shader(SP_MODULE); /* at the first fold draw */
    }
    RdPipeKeyInt key = rd__post_key(RD_VS_FX_RECT, RD_FS_ADR_FOLD, sc->format);
    key.depthFmt = (uint8_t)RHI_FMT_D32F_S8;
    key.gs.ztst = RD_ZTST_ALWAYS;
    key.gs.zwrite = RD_ZWRITE_OFF;
    key.gs.blend = RD_BLEND_CS_FIX_ADD_CD; /* ONE / ONE: the sum added to SCENE */
    key.gs.nodual = 0;
    const RhiPipeline pipe = g_rd.fs[RD_FS_ADR_FOLD].id ? rd__get_pipeline(&key) : (RhiPipeline){0};
    if (!pipe.id) {
        taken("no draw: the fold's module or pipeline not made; the run left out");
        return;
    }
    /* the run's texture (the first member's), the dummy where it is not an
       image ready to sample */
    const RdTexRec *t = rd__tex_rec(r->st.tex);
    const bool img =
        t && t->kind == RD_TEXKIND_IMAGE && t->rhi.id && t->state == RHI_STATE_SHADER_READ;
    RhiBinding b[3];
    memset(b, 0, sizeof(b));
    b[0].slot = 1;
    b[0].type = RHI_BIND_SAMPLED_TEXTURE;
    b[0].texture = img ? t->rhi : g_rd.dummy;
    b[1].slot = 1;
    b[1].type = RHI_BIND_SAMPLER;
    b[1].sampler = rd__sampler(RD_FILTER_LINEAR, RD_FILTER_LINEAR, RD_WRAP_REPEAT, RD_WRAP_REPEAT);
    b[2].slot = 2;
    b[2].type = RHI_BIND_SAMPLED_TEXTURE;
    b[2].texture = depth ? sc->depth : g_rd.dummy;
    b[2].aspect = depth ? RHI_ASPECT_DEPTH : RHI_ASPECT_COLOR;
    const RhiBindGroup g2 = rhi_create_bind_group(&(RhiBindGroupDesc){g_rd.layoutTex, b, 3});
    if (!g2.id) {
        taken("no draw: its texture group not made; the run left out");
        return;
    }
    const RhiCommandList cl = rd__replay_cl();
    IcoDrawCB cb;
    memset(&cb, 0, sizeof(cb)); /* GS Z 0: the fullscreen triangle at depth 0.0, test ALWAYS */
    cb.col[0] = cb.col[1] = cb.col[2] = 63u; /* the sheets' vertex colour */
    cb.col[3] = 128u;
    cb.param[0] = (float)k_rows[k].taps;
    cb.param[1] = depth ? 1.0f : 0.0f;
    cb.param[2] = 1.0f / (float)sc->tw;
    cb.param[3] = 1.0f / (float)sc->th;
    cb.tex[0] = cb.tex[2] = img ? (float)t->w : 1.0f;
    cb.tex[1] = cb.tex[3] = img ? (float)t->h : 1.0f;
    const RhiRect full = {0, 0, sc->tw, sc->th};
    rhi_cmd_set_scissor(cl, &full);
    rd__set_pipeline(cl, pipe, &key);
    rd__bind_uniform(cl, 0, r->frameBG);
    rd__bind_uniform(cl, 1, rd__draw_group(&cb));
    rhi_cmd_set_bind_group(cl, 2, g2);
    rd__replay_draw(cl, 3, 0, 1);
    rd__stats_here()->draws++;
    rhi_cmd_set_scissor(cl, &r->sc);
    s_sp.drawnAt = g_rd.replayCounter + 1u;
    snprintf(what, sizeof(what),
             "%s with %u taps%s drawn over SCENE %ux%u in place of the run %d:%u..%u (%u "
             "sheets, texture %s %ux%u)%s",
             SP_MODULE, (unsigned)k_rows[k].taps, depth ? ", SCENE's depth and the compares" : "",
             sc->tw, sc->th, s_sp.list, s_sp.first, s_sp.last, s_sp.members,
             img ? "the run's" : "the dummy", img ? t->w : 1u, img ? t->h : 1u,
             ro ? ", in the fog's read-only depth pass" : "");
    taken(what);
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
    if (first && k_rows[k].taps) {
        foldDraw(r);
    } else if (first) {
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

const char *rd__sprice_fs_name(int fs)
{
    return fs == RD_FS_ADR_FOLD ? SP_MODULE : NULL;
}

void rd__sprice_shutdown(void)
{
    if (g_rd.fs[RD_FS_ADR_FOLD].id && g_rd.hasDevice) {
        rhi_destroy_shader(g_rd.fs[RD_FS_ADR_FOLD]);
    }
    g_rd.fs[RD_FS_ADR_FOLD] = (RhiShader){0};
}
