/* rd_vtx_price.c: the rc bench's price of the vertex, binning and draw side of SCENE's two big
 * passes (rd_vtx_price.h) */
#include <stdio.h>
#include <string.h>

#include "rd_drawjoin.h"
#include "rd_internal.h"
#include "rd_try_rows.h" /* the left-out passes' rows (rd__tr_l0_drop) */
#include "rd_vtx_price.h"
#include "rd_vu_early.h" /* the lean entries' early twins' slots */
#include "rd_vu_lean.h"  /* the lean forms */

static const char *const k_names[RD_VTXP_ROWS] = {
    [RD_VTXP_TWICE] = "list 0's opaque mesh draws drawn twice, the same draw again (vertex price)",
    [RD_VTXP_TWICE_BARE] = ("list 0's mesh draws drawn twice, the repeat writing nothing "
                            "(vertex price)"),
    [RD_VTXP_HALF_DRAWS] = "list 0's every other mesh draw left out (vertex price)",
    [RD_VTXP_HALF_TRIS] = ("list 0's mesh draws with their first half of triangles alone "
                           "(vertex price)"),
    [RD_VTXP_SPLIT] = ("list 0's mesh draws each split in two, the same triangles in order "
                       "(vertex price)"),
    [RD_VTXP_EMPTY] = ("list 0's pass with nothing drawn, its clear and store alone "
                       "(vertex price)"),
    [RD_VTXP_L3_EMPTY] = ("list 3's pass with nothing drawn, its load and store alone "
                          "(vertex price)"),
    [RD_VTXP_L3_TWICE] = ("list 3's pass's mesh draws drawn twice, the same draw again, blended "
                          "too (vertex price)"),
    [RD_VTXP_L3_TWICE_BARE] = ("list 3's pass's mesh draws drawn twice, the repeat writing "
                               "nothing (vertex price)"),
};

/* the account's vertex shaders a pass (the rest summed under "other") */
#define VTXP_VS 12

typedef struct {
    uint8_t vs;
    uint32_t draws;
    uint64_t count, instances;
} VtxpVs;

typedef struct {
    int load; /* the pass's colour load op (RhiLoadOp), -1 not begun */
    uint32_t draws, pipeChanges, nVs;
    uint64_t count;
    VtxpVs vs[VTXP_VS + 1]; /* [VTXP_VS]: the others */
} VtxpPass;

static struct {
    int force;           /* the row in force, -1 none */
    bool account;        /* the --stats account armed */
    uint32_t replay;     /* the replay the ordinals count (+1) */
    int ordinal;         /* SCENE's passes begun this replay */
    int cur;             /* the SCENE pass open: 1, 2, or 0 (another target or a later one) */
    uint32_t meshDraw;   /* the mesh draws of the open pass (HALF_DRAWS's order) */
    uint32_t saidReplay; /* the row's line said (+1) */
    uint32_t turned;     /* GPU draws the row changed this replay */
    uint32_t lastPipe;   /* the pipeline of the pass's draw before (the account) */
    VtxpPass pass[2];
} s_vp = {.force = -1};

/* the try rows' one-draw passes (at the file's end) */
static int oneArmed(void);
static bool dropDraw(RhiCommandList cl, bool indexed, uint32_t n, uint32_t first, int32_t vo,
                     uint32_t inst, RhiPipeline p, const RdPipeKeyInt *key);
static bool oneDraw(RhiCommandList cl, bool indexed, uint32_t n, uint32_t first, int32_t vo,
                    uint32_t inst);

const char *rd__vtxp_name(int k)
{
    return k >= 0 && k < RD_VTXP_ROWS ? k_names[k] : "";
}

bool rd__vtxp_exact(int k)
{
    return k == RD_VTXP_TWICE || k == RD_VTXP_SPLIT;
}

int rd__vtxp_pass_of(int k)
{
    return k < 0 || k >= RD_VTXP_ROWS ? 0 : k >= RD_VTXP_L3_EMPTY ? 2 : 1;
}

void rd__vtxp_force(int k)
{
    s_vp.force = k >= 0 && k < RD_VTXP_ROWS ? k : -1;
}

int rd__vtxp_forced(void)
{
    return s_vp.force;
}

void rd__vtxp_account_arm(void)
{
    s_vp.account = true;
}

bool rd__vtxp_vs_is_mesh(uint8_t vs)
{
    return vs == RD_VS_VU_MAIN || vs == RD_VS_VU_PLAIN || rd__vs_is_native(vs) ||
           (vs >= RD_VS_VU_FIRST && vs < RD_VS_VU_PARTICLE);
}

uint32_t rd__vtxp_half_count(uint32_t count)
{
    const uint32_t tris = count / 3u;
    return tris == 0u ? count : 3u * (tris > 1u ? tris / 2u : 1u);
}

uint32_t rd__vtxp_split_at(uint32_t count)
{
    const uint32_t tris = count / 3u;
    return tris < 6u ? 0u : 3u * (tris / 2u);
}

void rd__vtxp_pass(uint32_t cid, int colorLoad)
{
    if (s_vp.force < 0 && !s_vp.account && !oneArmed()) {
        return;
    }
    if (s_vp.replay != g_rd.replayCounter + 1u) {
        s_vp.replay = g_rd.replayCounter + 1u;
        s_vp.ordinal = 0;
        s_vp.turned = 0;
        memset(s_vp.pass, 0, sizeof(s_vp.pass));
        s_vp.pass[0].load = s_vp.pass[1].load = -1;
    }
    s_vp.cur = 0;
    if (cid == 0u || cid != rd_target(RD_TARGET_SCENE).id) {
        return;
    }
    s_vp.ordinal++;
    s_vp.cur = s_vp.ordinal <= 2 ? s_vp.ordinal : 0;
    s_vp.meshDraw = 0;
    s_vp.lastPipe = 0;
    if (s_vp.cur) {
        s_vp.pass[s_vp.cur - 1].load = colorLoad;
    }
}

static void count(VtxpPass *p, uint8_t vs, uint32_t pipe, uint32_t n, uint32_t inst)
{
    p->draws++;
    p->count += n;
    p->pipeChanges += pipe != s_vp.lastPipe;
    s_vp.lastPipe = pipe;
    uint32_t i = 0;
    while (i < p->nVs && p->vs[i].vs != vs) {
        i++;
    }
    if (i == p->nVs) {
        if (p->nVs < VTXP_VS) {
            p->vs[p->nVs++].vs = vs;
        } else {
            i = VTXP_VS;
        }
    }
    p->vs[i].draws++;
    p->vs[i].count += n;
    p->vs[i].instances += inst ? inst : 1u;
}

static void issue(RhiCommandList cl, bool indexed, uint32_t n, uint32_t first, int32_t vo,
                  uint32_t inst)
{
    if (indexed) {
        rhi_cmd_draw_indexed(cl, n, first, vo, inst);
    } else {
        rhi_cmd_draw(cl, n, first, inst);
    }
}

static void said(void)
{
    if (s_vp.saidReplay == g_rd.replayCounter + 1u) {
        return;
    }
    s_vp.saidReplay = g_rd.replayCounter + 1u;
    rd__log("vtx price: %s: SCENE's pass %d of the replay (the rc bench's row; replay %u; "
            "reported once a frame)",
            k_names[s_vp.force], rd__vtxp_pass_of(s_vp.force), g_rd.replayCounter);
}

bool rd__vtxp_draw(RhiCommandList cl, bool indexed, uint32_t n, uint32_t first, int32_t vo,
                   uint32_t inst)
{
    if ((s_vp.force < 0 && !s_vp.account && !oneArmed()) || s_vp.cur == 0 ||
        s_vp.replay != g_rd.replayCounter + 1u) {
        return false;
    }
    RhiPipeline p = {0};
    RdPipeKeyInt key;
    const bool known = rd__dj_bound(&p, &key);
    const bool mesh = known && rd__vtxp_vs_is_mesh(key.vs);
    if (s_vp.account) {
        count(&s_vp.pass[s_vp.cur - 1], known ? key.vs : 255u, p.id, n, inst);
    }
    const int k = s_vp.force;
    if (k < 0) {
        if (known && dropDraw(cl, indexed, n, first, vo, inst, p, &key)) {
            return true; /* the try rows' turned passes */
        }
        return oneDraw(cl, indexed, n, first, vo, inst); /* the try rows' (or false) */
    }
    if (rd__vtxp_pass_of(k) != s_vp.cur) {
        return false;
    }
    if (k == RD_VTXP_EMPTY || k == RD_VTXP_L3_EMPTY) {
        g_rdPerf.rowReplaced++;
        said();
        return true; /* nothing drawn */
    }
    if (!mesh) {
        return false;
    }
    const uint32_t ord = s_vp.meshDraw++;
    switch (k) {
    case RD_VTXP_TWICE:
    case RD_VTXP_L3_TWICE:
        /* list 0's: the opaque draws alone (exact); list 3's: every mesh draw (lists 4-6's are
           all blended on the frames looked at: a blended repeat adds its colour again, priced) */
        if ((k == RD_VTXP_TWICE && key.gs.blend != RD_BLEND_COUNT) || key.gs.stencil != 0u ||
            key.dst != 0u) {
            return false;
        }
        issue(cl, indexed, n, first, vo, inst);
        issue(cl, indexed, n, first, vo, inst);
        break;
    case RD_VTXP_TWICE_BARE:
    case RD_VTXP_L3_TWICE_BARE: {
        RdPipeKeyInt b = key;
        b.gs.colorMask = 0u;
        b.gs.zwrite = RD_ZWRITE_OFF;
        b.gs.stencil = 0u;
        const RhiPipeline bp = rd__get_pipeline(&b);
        if (!bp.id) {
            return false;
        }
        issue(cl, indexed, n, first, vo, inst);
        rd__set_pipeline(cl, bp, &b);
        issue(cl, indexed, n, first, vo, inst);
        rd__set_pipeline(cl, p, &key); /* the draw's own pipeline back */
        break;
    }
    case RD_VTXP_HALF_DRAWS:
        if ((ord & 1u) == 0u) {
            return false; /* drawn */
        }
        break; /* left out */
    case RD_VTXP_HALF_TRIS:
        issue(cl, indexed, rd__vtxp_half_count(n), first, vo, inst);
        break;
    case RD_VTXP_SPLIT: {
        const uint32_t at = rd__vtxp_split_at(n);
        if (at == 0u) {
            return false;
        }
        issue(cl, indexed, at, first, vo, inst);
        issue(cl, indexed, n - at, first + at, vo, inst);
        break;
    }
    default:
        return false;
    }
    g_rdPerf.rowReplaced++;
    s_vp.turned++;
    said();
    return true;
}

int rd__vtxp_text(int line, char *out, size_t cap)
{
    if (line < 0 || line > 1 || cap == 0) {
        return 0;
    }
    out[0] = '\0';
    const VtxpPass *p = &s_vp.pass[line];
    if (!s_vp.account || p->load < 0) {
        return 0;
    }
    int n = snprintf(out, cap,
                     "vtx price: SCENE pass %d of the last replay (%s, colour %s): %u GPU draws, "
                     "%llu indices or vertices, %u pipeline changes between draws; by vertex "
                     "shader:",
                     line + 1, line == 0 ? "list 0's" : "list 3's",
                     p->load == RHI_LOAD_CLEAR  ? "cleared"
                     : p->load == RHI_LOAD_LOAD ? "loaded"
                                                : "not loaded",
                     p->draws, (unsigned long long)p->count, p->pipeChanges);
    for (uint32_t i = 0; i <= VTXP_VS && n > 0 && (size_t)n < cap; i++) {
        const VtxpVs *v = &p->vs[i];
        if (v->draws == 0u) { /* past the shaders counted (the others' slot last) */
            continue;
        }
        n += snprintf(out + n, cap - (size_t)n, " %s %u draws %llu (instances %llu)%s",
                      i == VTXP_VS    ? "others"
                      : v->vs == 255u ? "unknown"
                                      : rd__vs_name(v->vs),
                      v->draws, (unsigned long long)v->count, (unsigned long long)v->instances,
                      rd__vtxp_vs_is_mesh(v->vs) && i != VTXP_VS ? " mesh" : "");
    }
    return n;
}

/* ------------------------------------- the try rows' one-draw passes (at the file's end) */

static struct {
    int pass;          /* rd__vtxp_one's: 1, 2, 0 none */
    uint32_t replay;   /* the replay ord counts (+1) */
    int cur;           /* the pass ord counts */
    uint32_t ord;      /* the GPU draws of that pass so far */
    uint32_t saidPass; /* the pass its line was said for (0 not said) */
} s_one;

void rd__vtxp_one(int pass)
{
    s_one.pass = pass == 1 || pass == 2 ? pass : 0;
    s_one.replay = 0;
}

static int oneArmed(void)
{
    /* the one-draw passes, or the left-out passes (at the file's end) */
    return s_one.pass != 0 || rd__tr_l0_drop() != 0;
}

int rd__vtxp_one_rule(int one, int cur, uint32_t ord)
{
    if (one == 0 || cur != one) {
        return 0;
    }
    return ord == 0u ? 1 : 2;
}

static bool oneDraw(RhiCommandList cl, bool indexed, uint32_t n, uint32_t first, int32_t vo,
                    uint32_t inst)
{
    if (s_one.pass == 0) {
        return false;
    }
    if (s_one.replay != g_rd.replayCounter + 1u || s_one.cur != s_vp.cur) {
        s_one.replay = g_rd.replayCounter + 1u;
        s_one.cur = s_vp.cur;
        s_one.ord = 0;
    }
    const int rule = rd__vtxp_one_rule(s_one.pass, s_vp.cur, s_one.ord);
    if (rule == 0) {
        return false;
    }
    s_one.ord++;
    g_rdPerf.rowReplaced++; /* the bench's count of the draws turned */
    if (rule == 1) {
        /* the pass's first draw at one pixel: the pass is not empty, so the
           driver runs its clear or load and its store */
        rhi_cmd_set_scissor(cl, &(const RhiRect){0, 0, 1, 1});
        issue(cl, indexed, n, first, vo, inst);
        if (s_one.saidPass != (uint32_t)s_one.pass) {
            s_one.saidPass = (uint32_t)s_one.pass;
            rd__log("vtx price: SCENE's pass %d of the replay with one draw kept under a "
                    "one-pixel scissor, the rest not drawn (the rc bench's try row; replay %u, "
                    "reported once a row)",
                    s_one.pass, g_rd.replayCounter);
        }
    }
    return true;
}

/* ------------------------- the try rows' turned passes of list 0's pass (at the file's end) */

static uint32_t s_dropSaid[5]; /* the replay each row's line was said in (+1), 0 not said */

int rd__vtxp_lean_form(int fs)
{
    if (fs >= RD_FS_VU_LEAN_ND && fs < RD_FS_VU_LEAN_ND + RD_VL_ENTRIES) {
        return (fs - RD_FS_VU_LEAN_ND) / 2; /* 2 form + fba */
    }
    const int ez = fs - RD_FS_VU_EARLY;
    const int vl = ez >= 0 && ez < RD_VEZ_ENTRIES ? rd_vez_lean_of(ez) : -1;
    return vl >= 0 && vl < RD_VL_ENTRIES ? vl / 2 : -1;
}

int rd__vtxp_drop_rule(int drop, int cur, int form, bool zwrite)
{
    if (cur != 1) {
        return 0; /* list 0's pass alone */
    }
    const bool zw = (form == RD_VL_FORM_S || form == RD_VL_FORM_A) && zwrite;
    switch (drop) {
    case 1:
        return zw ? 1 : 0;
    case 2:
        return form == RD_VL_FORM_B && !zwrite ? 1 : 0;
    case 3:
        return zw ? 2 : 0;
    case 4:
        return zw ? 3 : 0;
    default:
        return 0;
    }
}

int rd__vtxp_early_slot(int fs)
{
    if (fs >= RD_FS_VU_EARLY + RD_VEZ_LEAN && fs < RD_FS_VU_EARLY + RD_VEZ_ENTRIES) {
        return fs; /* the twin already */
    }
    const int vl = fs - RD_FS_VU_LEAN_ND;
    if (vl < 2 || vl >= RD_VL_ENTRIES) {
        return -1; /* not a lean entry with a discard */
    }
    return rd_vez_slot(RD_VEZ_LEAN + vl - 2);
}

static const char *entryName(uint8_t fs)
{
    if (fs >= RD_FS_VU_LEAN_ND && fs < RD_FS_VU_LEAN_ND + RD_VL_ENTRIES) {
        return rd_vl_entry_name(fs - RD_FS_VU_LEAN_ND);
    }
    return fs >= RD_FS_VU_EARLY && fs < RD_FS_VU_EARLY + RD_VEZ_ENTRIES
               ? rd_vez_entry_name(fs - RD_FS_VU_EARLY)
               : rd__fs_name(fs);
}

static bool dropDraw(RhiCommandList cl, bool indexed, uint32_t n, uint32_t first, int32_t vo,
                     uint32_t inst, RhiPipeline p, const RdPipeKeyInt *key)
{
    const int drop = rd__tr_l0_drop();
    const int rule = drop == 0 ? 0
                               : rd__vtxp_drop_rule(drop, s_vp.cur, rd__vtxp_lean_form(key->fs),
                                                    key->gs.zwrite == RD_ZWRITE_ON);
    if (rule == 0) {
        return false;
    }
    RdPipeKeyInt b = *key;
    if (rule >= 2) {
        /* the repeat writing nothing: by the same entry (2) or by its early twin (3) */
        b.gs.colorMask = 0u;
        b.gs.zwrite = RD_ZWRITE_OFF;
        b.gs.stencil = 0u;
        if (rule == 3) {
            const int t = rd__vtxp_early_slot(key->fs);
            if (t < 0 || !g_rd.fs[t].id) {
                return false; /* no early twin's module made: drawn as it is, not counted */
            }
            b.fs = (uint8_t)t;
        }
        const RhiPipeline bp = rd__get_pipeline(&b);
        if (!bp.id) {
            return false;
        }
        issue(cl, indexed, n, first, vo, inst);
        rd__set_pipeline(cl, bp, &b);
        issue(cl, indexed, n, first, vo, inst);
        rd__set_pipeline(cl, p, key); /* the draw's own pipeline back */
    }
    g_rdPerf.rowReplaced++; /* the bench's count of the draws turned */
    if (s_dropSaid[drop] == 0u) {
        s_dropSaid[drop] = g_rd.replayCounter + 1u;
        const int rows[5] = {0, RD_TR_V124_ZW_NONE, RD_TR_V124_B_NONE, RD_TR_V124_ZW_LATE,
                             RD_TR_V124_ZW_EARLY};
        rd__log("vtx price: %s: a draw of list 0's pass bound to %s%s %s%s (the rc bench's try "
                "row; replay %u, reported once a row)",
                rd__tr_name(rows[drop]), entryName(key->fs),
                key->gs.zwrite == RD_ZWRITE_ON ? ", depth written," : "",
                rule == 1 ? "left out" : "drawn again writing nothing by ",
                rule == 1 ? "" : entryName(b.fs), g_rd.replayCounter);
    }
    return true;
}
