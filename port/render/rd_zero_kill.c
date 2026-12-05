/* rd_zero_kill.c: the premultiplied sheets' fragments whose colour term is 0
 * discarded where the CPU proves it changes no byte that is read
 * (rd_zero_kill.h; docs/port/RENDER_PERF_3.md, "The zero-term discard"). */
#include "rd_zero_kill.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_alpha_drop.h" /* rd_adrop_effect: what a command does to SCENE's alpha */
#include "rd_mesh.h"
#include "rd_nodiscard.h" /* the twins' queue: rd__pipeline_twin_* */
#include "rd_vu_pm.h"     /* the entries' numbers */
#include "shader_consts.h"
#include "shaders_gen.h"

/* rd_vu_pm.h's numbers of vu_np_pmfix_nd_ps and vu_np_pmfix_s_ps (8 fix + 4 lod + form) */
#define ZK_E_ND (8 + RD_VL_FORM_ND)
#define ZK_E_S (8 + RD_VL_FORM_S)

/* ------------------------------------------------------------ the pure part */

const char *rd_zk_reason_name(int why)
{
    static const char *const k[RD_ZK_REASONS] = {
        [RD_ZK_TAKE] = "taken",
        [RD_ZK_BLEND] = "blend",
        [RD_ZK_PABE] = "PABE",
        [RD_ZK_DATE] = "DATE",
        [RD_ZK_FBA] = "FBA",
        [RD_ZK_ZWRITE] = "Z write",
        [RD_ZK_STENCIL] = "stencil",
        [RD_ZK_NODUAL] = "two-pass",
        [RD_ZK_OCCLUSION] = "occlusion",
        [RD_ZK_ALPHA_AD] = "alpha read by an Ad blend",
        [RD_ZK_ALPHA_TEX] = "alpha read as a texture",
        [RD_ZK_ALPHA_FOG] = "alpha read by the fog",
        [RD_ZK_ALPHA_BIT] = "alpha's top bit read by DATE",
        [RD_ZK_ALPHA_UNKNOWN] = "alpha read by an unknown action",
        [RD_ZK_ALPHA_END] = "alpha live at the replay's end",
        [RD_ZK_ALPHA_WINDOW] = "a pass window",
        [RD_ZK_UNPLANNED] = "not planned",
        [RD_ZK_UNMADE] = "not made yet",
        [RD_ZK_UNTESTED] = "untested",
        [RD_ZK_NOTWIN] = "no twin of its entry",
    };
    return why >= 0 && why < RD_ZK_REASONS && k[why] ? k[why] : "?";
}

int rd_zk_alpha_reason(int adropWhy)
{
    switch (adropWhy) {
    case RD_ADROP_WHY_NONE:
        return RD_ZK_TAKE;
    case RD_ADROP_WHY_AD:
        return RD_ZK_ALPHA_AD;
    case RD_ADROP_WHY_TEX:
        return RD_ZK_ALPHA_TEX;
    case RD_ADROP_WHY_FOG:
        return RD_ZK_ALPHA_FOG;
    case RD_ADROP_WHY_BIT:
        return RD_ZK_ALPHA_BIT;
    case RD_ADROP_WHY_END:
        return RD_ZK_ALPHA_END;
    case RD_ADROP_WHY_WINDOW:
        return RD_ZK_ALPHA_WINDOW;
    case RD_ADROP_WHY_UNPLANNED:
        return RD_ZK_UNPLANNED;
    default:
        return RD_ZK_ALPHA_UNKNOWN;
    }
}

int rd_zk_rule(const RdZkDraw *d)
{
    switch (d->blend) {
    case RD_BLEND_CS_FIX_ADD_CD: /* ONE, ONE, ADD: Cd + 0 is Cd */
    case RD_BLEND_CS_AS_ADD_CD:
    case RD_BLEND_CD_SUB_CS_FIX: /* ONE, ONE, REVERSE_SUBTRACT: Cd - 0 is Cd */
    case RD_BLEND_CD_SUB_CS_AS:
        break;
    default:
        return RD_ZK_BLEND;
    }
    if (d->pabe) {
        return RD_ZK_PABE;
    }
    if (d->date) {
        return RD_ZK_DATE;
    }
    if (d->fba) {
        return RD_ZK_FBA;
    }
    if (d->zwrite != RD_ZWRITE_OFF) {
        return RD_ZK_ZWRITE;
    }
    if (d->stencil != 0u) {
        return RD_ZK_STENCIL;
    }
    if (d->nodual != 0u) {
        return RD_ZK_NODUAL;
    }
    if (d->occlusion) {
        return RD_ZK_OCCLUSION;
    }
    if ((d->colorMask & 8u) == 0u || d->sabotage) {
        return RD_ZK_TAKE; /* no alpha written (or the sabotage: not looked at) */
    }
    return rd_zk_alpha_reason(d->alphaWhy);
}

void rd_zk_proof_reset(RdZkProof *p)
{
    p->n = p->open0 = 0;
    p->full = false;
}

void rd_zk_proof_open(RdZkProof *p, uint32_t ord)
{
    if (p->n >= RD_ZK_MAX) {
        p->full = true; /* not named: today's entry (unplanned) */
        return;
    }
    if (p->n > 0 && p->ord[p->n - 1] == ord) {
        return; /* the same command again */
    }
    p->ord[p->n] = ord;
    p->why[p->n] = RD_ADROP_WHY_END;
    p->n++;
}

static void closeOpen(RdZkProof *p, int why)
{
    for (uint32_t i = p->open0; i < p->n; i++) {
        p->why[i] = (uint8_t)why;
    }
    p->open0 = p->n;
}

void rd_zk_proof_event(RdZkProof *p, int e, int why)
{
    if (e == RD_ADROP_E_OVERWRITE) {
        closeOpen(p, RD_ADROP_WHY_NONE);
    } else if (e == RD_ADROP_E_READ) {
        closeOpen(p, why);
    } else if (e == RD_ADROP_E_MSB) {
        closeOpen(p, RD_ADROP_WHY_BIT); /* DATE reads the top bit a discarded texel keeps */
    }
}

void rd_zk_proof_end(RdZkProof *p, int why)
{
    closeOpen(p, why);
}

int rd_zk_proof_verdict(const RdZkProof *p, uint32_t ord)
{
    uint32_t lo = 0, hi = p->n;
    while (lo < hi) {
        const uint32_t mid = (lo + hi) / 2u;
        if (p->ord[mid] < ord) {
            lo = mid + 1u;
        } else {
            hi = mid;
        }
    }
    return lo < p->n && p->ord[lo] == ord ? p->why[lo] : RD_ADROP_WHY_UNPLANNED;
}

bool rd_zk_term_zero(uint32_t cs, uint32_t f)
{
    /* vu_dual_out_f: min(floor(col.rgb * f * (1.0 / 128.0)), 255.0), the
       product of two integers at most 255 exact in float, the scale by a
       power of two exact */
    const float p = (float)cs * (float)f * (1.0f / 128.0f);
    float q = (float)(int32_t)p;
    q = q > 255.0f ? 255.0f : q;
    return q == 0.0f;
}

int rd_zk_env(const char *env)
{
    const char *v = env ? env : getenv("ICO_RD_ZERO_KILL");
    if (!v || !*v) {
        return -1;
    }
    if (strcmp(v, "sabotage") == 0) {
        return 2;
    }
    if (strcmp(v, "held") == 0) {
        return 3;
    }
    return v[0] == '0' ? 0 : 1;
}

/* ------------------------------------------------------- the renderer's part */

enum { ZK_OFF = 0, ZK_HELD, ZK_ON };

static struct {
    int env;
    long lost;
    int state;
    bool forced;  /* ICO_RD_ZERO_KILL=1 */
    int force;    /* the rc bench's rows: -1 none, 0 off, 1 on */
    int test;     /* -1 not run, 0 failed, 1 passed */
    bool holding; /* the self-test's replays */
    bool testing; /* its on arm */
    bool said, saidRefused;
    bool valid;
    uint32_t scanReplay;
    RdZkProof proof;
    uint8_t list[RD_ZK_MAX];
    char why[900];
    char faultWhy[320];
    int faultReady;
    /* the run's passes: taken by source entry (nd, s), kept by reason */
    uint64_t taken[2], kept[RD_ZK_REASONS];
    uint64_t selfTaken[2], selfKept[RD_ZK_REASONS];
    /* the last replay's, for --stats: commands taken and refused by reason */
    uint32_t rReplay;
    uint64_t rTaken, rKept[RD_ZK_REASONS];
    uint32_t refusedOrd[8];
    uint8_t refusedWhy[8], refusedList[8];
    uint32_t nRefused;
} s_zk = {.env = -1, .force = -1, .test = -1};

static struct {
    uint64_t taken, kept[RD_ZK_REASONS];
} s_blk;

static void blkAdd(uint64_t *v, uint64_t n)
{
    __atomic_fetch_add(v, n, __ATOMIC_RELAXED);
}

static void stateLine(void)
{
    rd__log("zero kill: the premultiplied FIX passes' fragments whose colour term is 0 discarded "
            "by " RD_ZK_ENTRY_NAME " where their alpha is never read: %s",
            s_zk.why);
}

void rd__zk_shutdown(void)
{
    if (g_rd.hasDevice && g_rd.fs[RD_FS_ZKILL].id) {
        rhi_destroy_shader(g_rd.fs[RD_FS_ZKILL]);
    }
    g_rd.fs[RD_FS_ZKILL] = (RhiShader){0};
}

static bool makeModule(void)
{
    if (!g_rd.fs[RD_FS_ZKILL].id && ico_find_shader(RD_ZK_ENTRY_NAME)) {
        g_rd.fs[RD_FS_ZKILL] = rd__make_shader(RD_ZK_ENTRY_NAME);
    }
    return g_rd.fs[RD_FS_ZKILL].id != 0;
}

void rd__zk_init(void)
{
    rd__zk_shutdown();
    const int force = s_zk.force;
    memset(&s_zk, 0, sizeof(s_zk));
    memset(&s_blk, 0, sizeof(s_blk));
    s_zk.force = force;
    s_zk.test = -1;
    s_zk.env = rd_zk_env(NULL);
    const char *row = getenv("ICO_LOSS_ROW");
    s_zk.lost = row != NULL ? strtol(row, NULL, 10) : 0;
    s_zk.lost = s_zk.lost > 0 ? s_zk.lost : 0;
    const bool asked = s_zk.env >= 1 || (s_zk.env < 0 && RD_ZERO_KILL_DEFAULT);
    if (s_zk.lost > 0) {
        s_zk.state = ZK_OFF;
        snprintf(s_zk.why, sizeof(s_zk.why),
                 "off for this start: the loss ladder, %ld start%s in a row before this one lost "
                 "the graphics device or hung its driver, ICO_LOSS_ROW %ld, nothing written to "
                 "the settings",
                 s_zk.lost, s_zk.lost == 1 ? "" : "s", s_zk.lost);
    } else if (!asked) {
        s_zk.state = ZK_OFF;
        snprintf(s_zk.why, sizeof(s_zk.why), "off (%s)",
                 s_zk.env == 0 ? "ICO_RD_ZERO_KILL=0" : "RD_ZERO_KILL_DEFAULT 0");
    } else if (!g_rd.hasDevice) {
        s_zk.state = ZK_OFF;
        snprintf(s_zk.why, sizeof(s_zk.why), "off (no device)");
    } else if (!rhi_limits()->dualSourceBlend) {
        s_zk.state = ZK_OFF;
        snprintf(s_zk.why, sizeof(s_zk.why),
                 "off (no dual-source blending: its entry is that build alone)");
    } else if (s_zk.env == 1) {
        if (!makeModule()) {
            s_zk.state = ZK_OFF;
            snprintf(s_zk.why, sizeof(s_zk.why), "off (its module not in the shader table)");
        } else {
            s_zk.state = ZK_ON;
            s_zk.forced = true;
            snprintf(s_zk.why, sizeof(s_zk.why),
                     "on (ICO_RD_ZERO_KILL=1, the tests: no self-test)");
        }
    } else {
        s_zk.state = ZK_HELD;
        snprintf(s_zk.why, sizeof(s_zk.why),
                 "held until its start-up self-test passes (%s; its module made there)",
                 s_zk.env == 2   ? "ICO_RD_ZERO_KILL=sabotage: the rule does not look at the "
                                   "alpha, the self-test must refuse"
                 : s_zk.env == 3 ? "ICO_RD_ZERO_KILL=held"
                                 : "on by default where it passes");
    }
    stateLine();
}

bool rd__zk_on(void)
{
    return s_zk.state == ZK_ON;
}

int rd__zk_test_state(void)
{
    return s_zk.forced ? 1 : s_zk.test;
}

void rd__zk_force(int v)
{
    s_zk.force = v < 0 ? -1 : (v ? 1 : 0);
}

bool rd__zk_key_is(uint8_t fs)
{
    return fs == (uint8_t)RD_FS_ZKILL;
}

const char *rd__zk_fs_name(uint8_t fs)
{
    return rd__zk_key_is(fs) ? RD_ZK_ENTRY_NAME : NULL;
}

void rd__zk_fault(const char *what)
{
    if (s_zk.state == ZK_OFF) {
        return;
    }
    snprintf(s_zk.faultWhy, sizeof(s_zk.faultWhy), "off for the run: %.280s", what ? what : "?");
    __atomic_store_n(&s_zk.faultReady, 1, __ATOMIC_RELEASE);
    __atomic_store_n(&s_zk.state, ZK_OFF, __ATOMIC_RELEASE);
    snprintf(s_zk.why, sizeof(s_zk.why), "%s", s_zk.faultWhy);
    stateLine();
}

static uint32_t sceneId(void)
{
    return rd_target(RD_TARGET_SCENE).id;
}

/* ----------------------------------------------------------------- the scan */

/* the premultiplied add or subtract on SCENE: a candidate */
static bool candidate(const RdCmd *c, const RdStateBlock *st, uint32_t T)
{
    if (st->color != T || T == 0u || !st->ds.abe) {
        return false;
    }
    switch (c->type) {
    case RDC_MESH:
    case RDC_SKINNED:
    case RDC_GRID:
    case RDC_PARTICLES:
    case RDC_SCREEN:
        break;
    default:
        return false;
    }
    const uint8_t b = st->ds.blend;
    return b == RD_BLEND_CS_FIX_ADD_CD || b == RD_BLEND_CS_AS_ADD_CD ||
           b == RD_BLEND_CD_SUB_CS_FIX || b == RD_BLEND_CD_SUB_CS_AS;
}

void rd__zk_scan_begin(const RdFrame *f)
{
    (void)f;
    rd_zk_proof_reset(&s_zk.proof);
    s_zk.valid = false;
}

void rd__zk_scan_cmd(const RdFrame *f, const RdCmd *c, const RdStateBlock *st, bool state,
                     uint32_t ord, int l)
{
    if (s_zk.state == ZK_OFF) {
        return; /* nothing reads the verdicts */
    }
    RdZkProof *p = &s_zk.proof;
    if (c->type == RDC_UPSCALE_POINT) {
        rd_zk_proof_event(p, RD_ADROP_E_READ, RD_ADROP_WHY_UNKNOWN); /* reads SCENE */
        return;
    }
    if (state) {
        return;
    }
    const uint32_t T = sceneId();
    if (p->open0 < p->n) {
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
        rd_zk_proof_event(p, e, why);
    }
    if (candidate(c, st, T)) {
        const uint32_t n0 = p->n;
        rd_zk_proof_open(p, ord);
        if (p->n > n0) {
            s_zk.list[n0] = (uint8_t)l; /* the stats name a refused command by its list */
        }
    }
}

void rd__zk_scan_end(void)
{
    if (s_zk.state == ZK_OFF) {
        return;
    }
    rd_zk_proof_end(&s_zk.proof, g_rdWin.first ? RD_ADROP_WHY_WINDOW : RD_ADROP_WHY_END);
    if (g_rdWin.first) {
        for (uint32_t i = 0; i < s_zk.proof.n; i++) {
            s_zk.proof.why[i] = RD_ADROP_WHY_WINDOW;
        }
    }
    s_zk.valid = true;
    s_zk.scanReplay = g_rd.replayCounter;
}

static int alphaVerdict(void)
{
    if (!s_zk.valid || s_zk.scanReplay != g_rd.replayCounter) {
        return RD_ADROP_WHY_UNPLANNED;
    }
    return rd_zk_proof_verdict(&s_zk.proof, g_rdStoreOrd);
}

/* ----------------------------------------------------------------- the turn */

/* the list of the candidate at ord (255: not one) */
static uint8_t listOf(uint32_t ord)
{
    const RdZkProof *p = &s_zk.proof;
    for (uint32_t i = 0; i < p->n; i++) {
        if (p->ord[i] == ord) {
            return s_zk.list[i];
        }
    }
    return 255u;
}

static void lastReplay(void)
{
    if (s_zk.rReplay != g_rd.replayCounter) {
        s_zk.rReplay = g_rd.replayCounter;
        s_zk.rTaken = 0;
        memset(s_zk.rKept, 0, sizeof(s_zk.rKept));
        s_zk.nRefused = 0;
    }
}

static void count(int src, int why)
{
    if (s_zk.holding) {
        if (why == RD_ZK_TAKE) {
            s_zk.selfTaken[src]++;
        } else {
            s_zk.selfKept[why]++;
        }
        return;
    }
    lastReplay();
    if (why != RD_ZK_TAKE) {
        s_zk.kept[why]++;
        s_zk.rKept[why]++;
        blkAdd(&s_blk.kept[why], 1);
        if (why >= RD_ZK_ZWRITE && why <= RD_ZK_ALPHA_WINDOW) {
            bool seen = false;
            for (uint32_t i = 0; i < s_zk.nRefused; i++) {
                seen = seen || s_zk.refusedOrd[i] == g_rdStoreOrd;
            }
            if (!seen && s_zk.nRefused < 8u) {
                s_zk.refusedOrd[s_zk.nRefused] = g_rdStoreOrd;
                s_zk.refusedList[s_zk.nRefused] = listOf(g_rdStoreOrd);
                s_zk.refusedWhy[s_zk.nRefused++] = (uint8_t)why;
            }
        }
        return;
    }
    s_zk.taken[src]++;
    s_zk.rTaken++;
    blkAdd(&s_blk.taken, 1);
    if (!s_zk.said) {
        s_zk.said = true;
        rd__log("zero kill: a premultiplied FIX pass drawn by " RD_ZK_ENTRY_NAME
                " in place of %s, frame %u (command %u; reported once)",
                src ? "vu_np_pmfix_s_ps or vu_early_pmfix_s_ps" : "vu_np_pmfix_nd_ps",
                g_rd.replayCounter, g_rdStoreOrd);
    }
}

static bool taking(void)
{
    if (s_zk.holding) {
        return s_zk.testing;
    }
    return s_zk.state == ZK_ON && s_zk.force != 0;
}

/* the rule's verdict for the pass (key, cb) */
static int verdictOf(const RdPipeKeyInt *key, const IcoDrawCB *cb)
{
    RdZkDraw d;
    memset(&d, 0, sizeof(d));
    const uint32_t x = cb->mode[0];
    d.blend = key->gs.blend;
    d.pabe = (x & (uint32_t)ICO_DF_PABE) != 0u;
    d.date =
        (x & ((uint32_t)ICO_DF_DATE | (uint32_t)ICO_DF_DATM | (uint32_t)ICO_DF_DATE_DST)) != 0u;
    d.fba = (x & (uint32_t)ICO_DF_FBA) != 0u;
    d.zwrite = key->gs.zwrite;
    d.stencil = key->gs.stencil;
    d.nodual = key->gs.nodual;
    d.colorMask = key->gs.colorMask;
    d.occlusion = !s_zk.holding && rd__occlusion_armed();
    d.alphaWhy = alphaVerdict();
    d.sabotage = s_zk.env == 2;
    return rd_zk_rule(&d);
}

void rd__zk_pass(RdPipeKeyInt *key, RhiPipeline *pipe, const IcoDrawCB *cb, int e, bool vpmSelf)
{
    if (vpmSelf || e < 0 || e >= RD_VPM_NP || key->dst != RHI_DST_READ_NONE) {
        return; /* not a pass of vu_np_ps's premultiplied entries */
    }
    const bool rowOff = !s_zk.holding && s_zk.state == ZK_ON && s_zk.force == 0;
    if (!taking() && !rowOff) {
        return;
    }
    const int src = e == ZK_E_S ? 1 : 0;
    const int v = verdictOf(key, cb);
    if (v != RD_ZK_TAKE || (e != ZK_E_ND && e != ZK_E_S)) {
        /* refused, or the rule holds for an entry with no twin (the As forms: counted, so
           the stats name the passes the rule refuses on every entry) */
        count(src, v != RD_ZK_TAKE ? v : RD_ZK_NOTWIN);
        return;
    }
    if (rowOff) {
        g_rdPerf.rowReplaced += 1u; /* the bench's off row: kept by today's entry */
        return;
    }
    if (!(s_zk.forced || s_zk.testing || s_zk.test == 1)) {
        count(src, RD_ZK_UNTESTED);
        return;
    }
    const bool gathering = rd__pipeline_gathering();
    RdPipeKeyInt t = *key;
    t.fs = (uint8_t)RD_FS_ZKILL;
    const RhiPipeline tp = rd__pipeline_twin(&t); /* made, or asked for in the background */
    if (!tp.id || gathering) {
        count(src, RD_ZK_UNMADE);
        return;
    }
    *key = t;
    *pipe = tp;
    count(src, RD_ZK_TAKE);
    if (s_zk.force == 1 && !s_zk.holding) {
        g_rdPerf.rowReplaced += 1u; /* the bench's on row: drawn by the twin */
    }
}

void rd__zk_ask(const RdPipeKeyInt *key, const IcoDrawCB *cb, int e, bool vpmSelf)
{
    if (vpmSelf || (e != ZK_E_ND && e != ZK_E_S) || !taking() ||
        !(s_zk.forced || s_zk.testing || s_zk.test == 1) || verdictOf(key, cb) != RD_ZK_TAKE) {
        return;
    }
    RdPipeKeyInt t = *key;
    t.fs = (uint8_t)RD_FS_ZKILL;
    (void)rd__pipeline_twin(&t);
}

bool rd__zk_frame_has(const RdFrame *f)
{
    if (!f) {
        return false;
    }
    RdStateBlock st = f->startState;
    const uint32_t T = sceneId();
    for (int l = 0; l < RD_LIST_COUNT; l++) {
        const RdCmdList *list = &f->lists[l];
        for (uint32_t i = 0; i < list->count; i++) {
            const RdCmd *c = &list->cmds[i];
            if (rd__apply_state(&st, c)) {
                continue;
            }
            if (c->type == RDC_MESH && candidate(c, &st, T) &&
                (st.ds.blend == RD_BLEND_CS_FIX_ADD_CD || st.ds.blend == RD_BLEND_CD_SUB_CS_FIX)) {
                return true;
            }
        }
    }
    return false;
}

static int keptText(const uint64_t *k, char *out, size_t cap)
{
    int at = 0;
    out[0] = '\0';
    for (int i = 1; i < RD_ZK_REASONS; i++) {
        if (k[i] && at >= 0 && (size_t)at < cap) {
            at += snprintf(out + at, cap - (size_t)at, "%s%s %llu", at ? ", " : "",
                           rd_zk_reason_name(i), (unsigned long long)k[i]);
        }
    }
    if (at == 0) {
        snprintf(out, cap, "none");
    }
    return at;
}

void rd__zk_line(void)
{
    if (__atomic_load_n(&s_zk.state, __ATOMIC_ACQUIRE) == ZK_OFF &&
        !__atomic_load_n(&s_zk.faultReady, __ATOMIC_ACQUIRE)) {
        return;
    }
    uint64_t k[RD_ZK_REASONS];
    for (int i = 0; i < RD_ZK_REASONS; i++) {
        k[i] = __atomic_exchange_n(&s_blk.kept[i], 0, __ATOMIC_RELAXED);
    }
    const uint64_t t = __atomic_exchange_n(&s_blk.taken, 0, __ATOMIC_RELAXED);
    char kt[600];
    keptText(k, kt, sizeof(kt));
    rd__log("window: zero kill: %llu passes by " RD_ZK_ENTRY_NAME ", kept: %s",
            (unsigned long long)t, kt);
}

int rd__zk_stats_text(char *out, size_t cap)
{
    char kt[600], rk[600], rf[480];
    keptText(s_zk.kept, kt, sizeof(kt));
    keptText(s_zk.rKept, rk, sizeof(rk));
    int at = 0;
    rf[0] = '\0';
    for (uint32_t i = 0; i < s_zk.nRefused && at >= 0 && (size_t)at < sizeof(rf); i++) {
        at += snprintf(rf + at, sizeof(rf) - (size_t)at, "%scommand %u of list %u: %s",
                       i ? ", " : "", s_zk.refusedOrd[i], s_zk.refusedList[i],
                       rd_zk_reason_name(s_zk.refusedWhy[i]));
    }
    return snprintf(out, cap,
                    "zero kill %s (self-test %s): the last replay %llu passes by " RD_ZK_ENTRY_NAME
                    ", kept: %s; refused commands: %s; the run %llu from nd, %llu from s, kept: "
                    "%s",
                    s_zk.state == ZK_ON ? "on" : "off",
                    s_zk.forced      ? "forced"
                    : s_zk.test == 1 ? "passed"
                    : s_zk.test == 0 ? "failed"
                                     : "not run",
                    (unsigned long long)s_zk.rTaken, rk, rf[0] ? rf : "none",
                    (unsigned long long)s_zk.taken[0], (unsigned long long)s_zk.taken[1], kt);
}

/* ------------------------------------------------------------ the self-test
 * A frame on SCENE (its clear 20 30 40 80, depth 0), meshes of two triangles
 * (Gouraud, MODULATE TCC at vertex colour 128 128 128 128, linear, CLAMP) of
 * a ramp texture 256 x 4 whose rows give each channel the largest value in
 * turn (R = x, G = x / 2, B = 3x / 4; then G, then B largest; then equal),
 * A 0x20, under Z GEQUAL with the Z write off:
 *   list 4  the refused half: FIX 8 and 64, the nd form and the s form,
 *           then a reader of their alpha (untextured, Cs Ad + Cd over their
 *           rows): their passes keep today's entry ("alpha read by an Ad
 *           blend"), and under the sabotage take the twin, so the reader
 *           sees the clear's alpha where a term was 0 and the bytes differ;
 *   list 5  the taken half: each FIX of kZkFix twice, the nd form (code 34,
 *           exact) and the s form (code 36 across the clip window), add and
 *           subtract in turn, the ramp crossing the term's 0 to 1 boundary
 *           of that FIX in each channel;
 *   list 7  cleanUpFB's first sprite: SCENE's alpha written whole.
 * Drawn without the twin, with it, without again; every byte of SCENE
 * compared.  Passed where the three agree, passes took the
 * twin and the reader's passes were refused; "not run" where its frame did
 * not reach it. */
#define ZK_ROUNDS 5
#define ZK_REFUSED 4
static const uint8_t kZkFix[] = {2, 3, 5, 8, 13, 21, 38, 50, 64, 86, 128, 255};
#define ZK_FIXES ((int)(sizeof(kZkFix) / sizeof(kZkFix[0])))
#define ZK_BANDS (ZK_REFUSED + 2 * ZK_FIXES)

static float bitsF(uint32_t u)
{
    float f;
    memcpy(&f, &u, 4);
    return f;
}

static void qw4(float *d, float x, float y, float z, float w)
{
    d[0] = x;
    d[1] = y;
    d[2] = z;
    d[3] = w;
}

/* rd_zero_cut.c zcBlock's VU memory */
static void zkBlock(RdVuBlock *b)
{
    float (*m)[4] = b->mem;
    memset(b, 0, sizeof(*b));
    qw4(m[0], 0, 0, 0, 1);
    qw4(m[1], 4095, 4095, 0, 16777215);
    qw4(m[3], bitsF(0x8000u), bitsF(0x302EC000u), bitsF(0x512u), 0);
    qw4(m[4], 16, 0, 0, 0);
    qw4(m[5], 0, 16, 0, 0);
    qw4(m[6], 2048, 2048, 3145728, 1);
    qw4(m[7], 0, 0, -3145728, 0);
    qw4(m[8], 1024, 0, 0, 0);
    qw4(m[9], 0, 1024, 0, 0);
    qw4(m[10], 0, 0, 1048576, 0);
    qw4(m[11], 2048, 2048, 1048576, 1);
    for (int i = 0; i < 4; i++) {
        m[12 + i][i] = 1.0f;
        m[24 + i][i] = 1.0f;
    }
    memcpy(m[16], m[4], 4 * sizeof(m[0]));
    qw4(m[20], 0.015625f, 0, 0, 0);
    qw4(m[21], 0, 0.015625f, 0, 0);
    qw4(m[22], 0, 0, 2, 1);
    qw4(m[23], 0, 0, -3, 0);
}

static RdTex zkTexture(void)
{
    static uint8_t px[256 * 4 * 4];
    for (uint32_t y = 0; y < 4; y++) {
        for (uint32_t x = 0; x < 256; x++) {
            uint8_t *p = &px[(y * 256 + x) * 4];
            const uint8_t a = (uint8_t)x, h = (uint8_t)(x / 2u), q = (uint8_t)(3u * x / 4u);
            p[0] = y == 0 ? a : y == 1 ? h : y == 2 ? q : a;
            p[1] = y == 0 ? h : y == 1 ? a : y == 2 ? h : a;
            p[2] = y == 0 ? q : y == 1 ? (uint8_t)(x / 4u) : y == 2 ? a : a;
            p[3] = 0x20;
        }
    }
    return rd_create_texture_src(256, 4, px, RD_TEXSRC_RGBA32, "rd zero kill self-test");
}

/* band k's centre row (GS Y), 13 rows apart from 1846 */
static float bandY(int k)
{
    return 1846.0f + 13.0f * (float)k;
}

/* band k (k < ZK_BANDS): s form (wide: across the clip window, its S from
   -0.18 to 1.18 so the window shows the whole ramp) or nd (inside it);
   k == ZK_BANDS: the reader over the refused bands' rows */
static RdMesh zkMesh(int k, bool sForm)
{
    static float q[1 + 6 * RD_VU_QW_PRELIT][4];
    static const float kCorner[6][2] = {{-1, -1}, {1, -1}, {-1, 1}, {1, -1}, {1, 1}, {-1, 1}};
    qw4(q[0], bitsF(0x8000u | 6u), bitsF(0x30064000u), bitsF(0x512u), 0);
    uint32_t at = 1;
    const bool reader = k >= ZK_BANDS;
    const float hx = sForm ? 1400.0f : 1000.0f;
    const float cy = reader ? (bandY(0) + bandY(ZK_REFUSED - 1)) * 0.5f : bandY(k);
    const float hy = reader ? 6.0f + (bandY(ZK_REFUSED - 1) - bandY(0)) * 0.5f : 5.0f;
    for (int v = 0; v < 6; v++) {
        const float gx = 2048.0f + hx * kCorner[v][0], gy = cy + hy * kCorner[v][1];
        const float z = 2.0f;
        qw4(q[at++], (gx - 2048.0f) * z / 16.0f, (gy - 2048.0f) * z / 16.0f, z, 1.0f);
        const float s0 = sForm ? -0.1836f : -0.012f, s1 = sForm ? 1.1836f : 1.012f;
        qw4(q[at++], kCorner[v][0] > 0.0f ? s1 : s0, kCorner[v][1] > 0.0f ? 1.0f : 0.0f, 1.0f,
            v % 3 == 0 ? 0.0f : 1.0f);
        qw4(q[at++], reader ? 100.0f : 128.0f, reader ? 90.0f : 128.0f, reader ? 80.0f : 128.0f,
            128.0f);
    }
    const RdVuBatchDesc batch = {0, 0, 0};
    const RdVuMeshDesc d = {(const float (*)[4])q,
                            at,
                            RD_VU_QW_PRELIT,
                            1,
                            &batch,
                            0,
                            "rd zero kill self-test",
                            NULL,
                            0,
                            0};
    return rd_create_vu_mesh(&d);
}

static bool zkState(RdFrame *f, int list, RdTex tex, uint8_t blend, uint8_t fix)
{
    RdCmd *b = rd__st_push(f, list, RDC_BLEND);
    if (!b) {
        return false;
    }
    b->b[0] = blend;
    b->b[1] = fix;
    b->b[2] = 1;
    if (!rd__st_push1(f, list, RDC_ZWRITE, RD_ZWRITE_OFF) || !rd__st_push1(f, list, RDC_FBA, 0) ||
        !rd__st_push1(f, list, RDC_PABE, 0) || !rd__st_test(f, list, RD_TEST_Z_GEQUAL)) {
        return false;
    }
    if (!tex.id) {
        return rd__st_push(f, list, RDC_TEXTURE_OFF) != NULL;
    }
    RdCmd *c = rd__st_push(f, list, RDC_TEXTURE);
    if (!c) {
        return false;
    }
    c->u[0] = tex.id;
    c->b[0] = RD_TEXFN_MODULATE;
    c->b[1] = RD_TCC_RGBA;
    c = rd__st_push(f, list, RDC_FILTER);
    if (!c) {
        return false;
    }
    c->b[0] = RD_FILTER_LINEAR;
    c->b[1] = RD_FILTER_LINEAR;
    c->u[0] = 0;
    c = rd__st_push(f, list, RDC_WRAP);
    if (!c) {
        return false;
    }
    c->b[0] = RD_WRAP_CLAMP;
    c->b[1] = RD_WRAP_CLAMP;
    return true;
}

/* a MESH at code 34 (clip none: an exact command, the nd form) or 36 (the
   scissor's: the s form) */
static bool zkPushMesh(RdFrame *f, int list, RdMesh mesh, bool sForm, uint32_t key)
{
    uint8_t buf[sizeof(RdVuPayload) + sizeof(RdVuBlock)];
    RdVuPayload p;
    RdVuBlock vu;
    memset(&p, 0, sizeof(p));
    p.code = sForm ? 36 : 34;
    p.clip = sForm ? RD_VU_CLIP_SCISSOR : RD_VU_CLIP_NONE;
    p.prog = RD_PROG_PRELIT;
    p.batchCount = 1;
    p.qwPerVertex = RD_VU_QW_PRELIT;
    zkBlock(&vu);
    memcpy(buf, &p, sizeof(p));
    memcpy(buf + sizeof(p), &vu, sizeof(vu));
    const uint32_t off = rd__frame_payload(f, buf, (uint32_t)sizeof(buf));
    RdCmd *c = rd__st_push(f, list, RDC_MESH);
    if (!c) {
        return false;
    }
    c->b[0] = p.prog;
    c->b[1] = p.code;
    c->b[2] = p.clip;
    c->u[0] = mesh.id;
    c->u[1] = off;
    c->u[2] = (uint32_t)sizeof(buf);
    c->u[3] = 0;
    c->keyLo = key;
    return true;
}

/* rd_zero_cut.c zcPushOverwrite's: cleanUpFB's first sprite */
static bool zkPushOverwrite(RdFrame *f, uint32_t scene, uint32_t w, uint32_t h)
{
    bool ok = rd__st_target(f, 7, scene, w, h) && rd__st_push(f, 7, RDC_COLORMASK) != NULL &&
              rd__st_test(f, 7, RD_TEST_Z_ALWAYS) &&
              rd__st_push1(f, 7, RDC_ZWRITE, RD_ZWRITE_OFF) && rd__st_push1(f, 7, RDC_PABE, 0);
    RdCmd *c = ok ? rd__st_push(f, 7, RDC_ALPHA) : NULL;
    if (c) {
        c->b[0] = RD_BLEND_CS_AS_ADD_CD;
        c->b[1] = 0;
    }
    ok = c && rd__st_push(f, 7, RDC_TEXTURE_OFF) && rd__st_push1(f, 7, RDC_ABE, 1) &&
         rd__st_push1(f, 7, RDC_SHADE, 0);
    RdPostRec p;
    memset(&p, 0, sizeof(p));
    p.exactInt = 1;
    p.rect[0] = (float)(0x8000 - (int32_t)w * 8);
    p.rect[1] = (float)(0x8000 - (int32_t)h * 8);
    p.rect[2] = (float)(0x8000 + (int32_t)w * 8);
    p.rect[3] = (float)(0x8000 + (int32_t)h * 8);
    p.scalar[0] = 1024.0f;
    p.scalar[1] = 1024.0f;
    p.scalar[2] = 1.0f;
    p.lutOffset = ~0u;
    c = ok ? rd__st_push(f, 7, RDC_POST_STUB) : NULL;
    if (c) {
        c->b[0] = RD_POST_FLARE;
        c->u[1] = rd__frame_payload(f, &p, (uint32_t)sizeof(p));
        c->u[2] = (uint32_t)sizeof(p);
    }
    return c != NULL;
}

static bool zkFrame(RdFrame *f, uint32_t scene, uint32_t w, uint32_t h, const RdMesh *nd,
                    const RdMesh *sm, RdMesh reader, RdTex tex)
{
    memset(f, 0, sizeof(*f));
    rd__reset_state_block(&f->startState);
    f->gsW = w;
    f->gsH = h;
    bool ok = rd__st_target(f, 0, scene, w, h);
    RdCmd *c = ok ? rd__st_push(f, 0, RDC_CLEAR) : NULL;
    if (c) {
        c->u[0] = scene;
        c->b[0] = 0x20;
        c->b[1] = 0x30;
        c->b[2] = 0x40;
        c->b[3] = 0x80;
        c->b[4] = 1;
        c->u[1] = 0;
    }
    ok = ok && c && rd__st_push1(f, 0, RDC_COLCLAMP, 1) && rd__st_push1(f, 0, RDC_SHADE, 1) &&
         rd__st_push1(f, 0, RDC_TEXA, RD_TEXA_80_80);
    /* the refused half and its reader */
    for (int k = 0; ok && k < ZK_REFUSED; k++) {
        const bool s = (k & 1) != 0;
        ok = zkState(f, 4, tex, RD_BLEND_CS_FIX_ADD_CD, k < 2 ? 8 : 64) &&
             zkPushMesh(f, 4, s ? sm[k] : nd[k], s, (uint32_t)k + 1u);
    }
    const RdTex none = {0};
    ok = ok && zkState(f, 4, none, RD_BLEND_CS_AD_ADD_CD, 0) &&
         zkPushMesh(f, 4, reader, false, (uint32_t)ZK_BANDS + 1u);
    /* the taken half */
    for (int k = ZK_REFUSED; ok && k < ZK_BANDS; k++) {
        const int i = k - ZK_REFUSED;
        const bool s = (i & 1) != 0;
        const uint8_t blend = ((i / 2) & 1) ? RD_BLEND_CD_SUB_CS_FIX : RD_BLEND_CS_FIX_ADD_CD;
        ok = zkState(f, 5, tex, blend, kZkFix[i / 2]) &&
             zkPushMesh(f, 5, s ? sm[k] : nd[k], s, (uint32_t)k + 1u);
    }
    return ok && zkPushOverwrite(f, scene, w, h);
}

static bool zkReplayRead(const RdFrame *f, RdTargetRec *t, uint8_t *px, size_t size)
{
    if (!rd__replay_frame(f, 0, false) || rhi_device_lost()) {
        return false;
    }
    return rd__read_rhi_texture(t->color, &t->colorState, t->tw, t->th, px, size) &&
           !rhi_device_lost();
}

static void zkGatherAll(const RdFrame *f)
{
    rd__replay_set_window(UINT32_MAX, 0);
    rd__pipeline_gather(true);
    (void)rd__replay_frame(f, 0, false);
    rd__pipeline_gather(false);
    rd__replay_set_window(0, 0);
    rhi_wait_idle();
    if (!rhi_device_lost()) {
        bool stopped = false;
        (void)rd__pipeline_create_gathered(&stopped);
    }
    for (int round = 0; round < ZK_ROUNDS && !rhi_device_lost(); round++) {
        (void)rd__replay_frame(f, 0, false);
        rhi_wait_idle();
        if (rd__pipeline_twin_queued() == 0u) {
            break;
        }
        (void)rd__pipeline_twin_make_all();
    }
}

bool rd__zk_selftest(void)
{
    if (!g_rd.inited || !g_rd.hasDevice || s_zk.state != ZK_HELD) {
        return true; /* off, or forced on: nothing to check */
    }
    RdTargetRec *t = rd__target_rec(sceneId());
    if (t == NULL || !t->color.id || !t->withDepth || t->format != RHI_FMT_RGBA8_UNORM ||
        !makeModule()) {
        s_zk.test = -1;
        snprintf(s_zk.why, sizeof(s_zk.why), "held (self-test not run: %s)",
                 g_rd.fs[RD_FS_ZKILL].id ? "no SCENE target with a depth to run it on"
                                         : "its module not in the shader table");
        stateLine();
        return true;
    }
    const double t0 = rd__now_ms();
    RdMesh nd[ZK_BANDS], sm[ZK_BANDS];
    bool meshes = true;
    for (int k = 0; k < ZK_BANDS; k++) {
        nd[k] = zkMesh(k, false);
        sm[k] = zkMesh(k, true);
        meshes = meshes && nd[k].id && sm[k].id;
    }
    const RdMesh reader = zkMesh(ZK_BANDS, false);
    const RdTex tex = zkTexture();
    const uint32_t scene = sceneId();
    const size_t size = (size_t)t->tw * t->th * 4u;
    uint8_t *a = malloc(size), *b = malloc(size), *c = malloc(size);
    static RdFrame f;
    const bool built = meshes && reader.id && tex.id && a && b && c &&
                       zkFrame(&f, scene, t->w, t->h, nd, sm, reader, tex);
    const uint32_t pipeMark = rd__pipeline_mark();
    const bool wasBlocked = g_rd.msaaBlocked;
    g_rd.msaaBlocked = true;
    bool okA = false, okB = false, okC = false;
    size_t differ = 0, first = 0, unsteady = 0, drawn = 0;
    if (built) {
        s_zk.holding = true;
        s_zk.testing = true;
        zkGatherAll(&f);
        s_zk.testing = false;
        okC = zkReplayRead(&f, t, c, size);
        memset(s_zk.selfTaken, 0, sizeof(s_zk.selfTaken));
        memset(s_zk.selfKept, 0, sizeof(s_zk.selfKept));
        s_zk.testing = true;
        okA = okC && zkReplayRead(&f, t, a, size);
        s_zk.testing = false;
        okB = okA && zkReplayRead(&f, t, b, size);
        s_zk.holding = false;
        if (okA && okB && okC) {
            for (size_t k = 0; k < size; k += 4u) {
                unsteady += memcmp(b + k, c + k, 4) != 0;
                drawn += b[k] != 0x20u || b[k + 1] != 0x30u || b[k + 2] != 0x40u;
                if (memcmp(a + k, b + k, 4) != 0 && differ++ == 0u) {
                    first = k;
                }
            }
        }
    }
    g_rd.msaaBlocked = wasBlocked;
    rd__pipeline_twin_forget_queued();
    const unsigned long long tn = s_zk.selfTaken[0], ts = s_zk.selfTaken[1];
    const unsigned long long ra = s_zk.selfKept[RD_ZK_ALPHA_AD];
    char words[600];
    bool pass = false, notRun = false;
    if (!built || !okA || !okB || !okC) {
        notRun = true;
        snprintf(words, sizeof(words), "not run: %s",
                 !built              ? "its frame could not be built"
                 : rhi_device_lost() ? "the device was lost in its replays"
                                     : "a replay or the readback failed");
    } else if (unsteady != 0u) {
        notRun = true;
        snprintf(words, sizeof(words),
                 "not run: its frame drawn twice without the twin gave %zu of %ux%u texels apart",
                 unsteady, t->tw, t->th);
    } else if (differ != 0u) {
        const uint8_t *x = a + first, *y = b + first;
        snprintf(words, sizeof(words),
                 "failed: %zu of %ux%u texels differ, the first at texel %zu (x %zu, y %zu): "
                 "%02X%02X%02X%02X for %02X%02X%02X%02X (%llu nd and %llu s passes by the twin, "
                 "%llu refused for the read alpha)%s",
                 differ, t->tw, t->th, first / 4u, first / 4u % t->tw, first / 4u / t->tw, x[0],
                 x[1], x[2], x[3], y[0], y[1], y[2], y[3], tn, ts, ra,
                 s_zk.env == 2 ? ", ICO_RD_ZERO_KILL=sabotage" : "");
    } else if (drawn == 0u || tn + ts == 0u || (ra == 0u && s_zk.env != 2)) {
        /* (at the game's own size the s bands take another entry: the nd passes alone) */
        notRun = true;
        snprintf(words, sizeof(words),
                 "not run: its frame did not reach it (%zu texels drawn, %llu nd and %llu s passes "
                 "by the twin, %llu refused for the read alpha)",
                 drawn, tn, ts, ra);
    } else {
        pass = true;
        snprintf(words, sizeof(words),
                 "passed: the same bytes on %ux%u texels, %zu drawn, %llu nd and %llu s passes by "
                 "the twin over %d FIX ramps, %llu refused for the read alpha, in %.1f ms",
                 t->tw, t->th, drawn, tn, ts, ZK_FIXES, ra, rd__now_ms() - t0);
    }
    rd__frame_free(&f);
    (void)rd__pipeline_forget_since(pipeMark);
    for (int k = 0; k < ZK_BANDS; k++) {
        if (nd[k].id) {
            rd_destroy_vu_mesh(nd[k]);
        }
        if (sm[k].id) {
            rd_destroy_vu_mesh(sm[k]);
        }
    }
    if (reader.id) {
        rd_destroy_vu_mesh(reader);
    }
    if (tex.id) {
        rd_destroy_texture(tex);
    }
    t->clearPending = 1; /* the next replay starts SCENE from its clear */
    free(a);
    free(b);
    free(c);
    if (notRun) {
        s_zk.test = -1;
        snprintf(s_zk.why, sizeof(s_zk.why), "held (self-test %s; today's entries until it passes)",
                 words);
        stateLine();
        return true;
    }
    s_zk.test = pass ? 1 : 0;
    s_zk.state = pass ? ZK_ON : ZK_OFF;
    snprintf(s_zk.why, sizeof(s_zk.why), "%s (self-test %s)",
             pass ? "on" : "off for the run, today's entries", words);
    stateLine();
    return pass;
}
