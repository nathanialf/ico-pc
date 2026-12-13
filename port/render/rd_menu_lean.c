/* rd_menu_lean.c: the pause menu's textured screen draws by straight-line
 * entries of their own (rd_menu_lean.h says what, why and why exact).
 *
 *   rd__mlean_case   the gate, pure
 *   rd__mlean_note   rd_pixel_plan.c rd__fill_draw_cb_extra: a draw of
 *                    sprite_ps or font_sheet_ps counted, noted where the gate
 *                    takes it
 *   rd__mlean_turn   rd_pipeline.c rd__set_pipeline: the noted key's bind
 *                    turned to its entry
 *   rd__mlean_selftest  every entry against its general module, byte for
 *                    byte on the device (the file's end)
 *
 * The modules are made by the self-test alone (nothing of this unit exists
 * on the device before its turn) into g_rd.fs[RD_FS_MENU_*] and, on a device
 * without dual-source blending, g_rd.fsNoDual[...] (rd_pipeline.c
 * pipelineDesc picks the second for a key with gs.nodual). */
#include "rd_menu_lean.h"
#include "rd_check_record.h" /* the self-test's verdict kept between starts */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_nodiscard.h"      /* RD_NODUAL_ON */
#include "rd_onepass_screen.h" /* rd__ops_lean_pipe */
#include "rd_replay.h"
#include "rd_soft_hw.h" /* the key's form, a note's run */
#include "shader_consts.h"
#include "shaders_gen.h"

static const char *const kWhy[RD_MLEAN_WHY_COUNT] = {
    [RD_MLEAN_WHY_NONE] = "drawn by its own entry",
    [RD_MLEAN_WHY_OFF] = "off (ICO_RD_MENU_LEAN=0, the build's RD_MENU_LEAN_DEFAULT 0, the "
                         "bench's variant or the loss ladder)",
    [RD_MLEAN_WHY_TEST] = "its self-test has not passed",
    [RD_MLEAN_WHY_KEY] = "not a key of the form (a depth test or write, a mask, a stencil, an "
                         "alpha test's split, another build or format, a multisampled pass)",
    [RD_MLEAN_WHY_FLAGS] = "a DrawCB flag or an alpha test the entries leave out (DECAL, DATE, "
                           "FBA, PABE, a FIX or premultiplied output, the GS's levels, nearest, "
                           "the above-1x kernel, the fades fold)",
    [RD_MLEAN_WHY_TEXTURE] = "a target's texture, texels TEXA changes, or a 1x sheet",
    [RD_MLEAN_WHY_PIPE] = "its pipeline not made",
    [RD_MLEAN_WHY_DRAW] = "noted, but its bind never came (another path drew it)",
};

static const struct {
    const char *name;
    RdFsId fs;
} kEntry[RD_MLEAN_COUNT] = {
    {"menu_tex_ps", RD_FS_MENU_TEX},
    {"menu_sheet2_ps", RD_FS_MENU_SHEET2},
    {"menu_sheet3_ps", RD_FS_MENU_SHEET3},
    {"menu_sheet4_ps", RD_FS_MENU_SHEET4},
};

const char *rd__mlean_why_text(int why)
{
    return why >= 0 && why < RD_MLEAN_WHY_COUNT ? kWhy[why] : "?";
}

const char *rd__mlean_name(int c)
{
    return c >= 0 && c < RD_MLEAN_COUNT ? kEntry[c].name : "?";
}

int rd__mlean_fs(int c)
{
    return c >= 0 && c < RD_MLEAN_COUNT ? (int)kEntry[c].fs : -1;
}

const char *rd__mlean_fs_name(uint32_t fs)
{
    for (int c = 0; c < RD_MLEAN_COUNT; c++) {
        if ((uint32_t)kEntry[c].fs == fs) {
            return kEntry[c].name;
        }
    }
    return NULL;
}

/* notes waiting for their bind (rd_flat_hw.c's ring) */
#define ML_PEND 32u

static struct {
    int env;   /* rd__mlean_env, read at init */
    long lost; /* ICO_LOSS_ROW */
    int test;  /* 0 not run, 1 passed, 2 failed or not run with a reason */
    char words[240];
    uint64_t taken[RD_MLEAN_COUNT], seen, why[RD_MLEAN_WHY_COUNT];
    bool said[RD_MLEAN_WHY_COUNT], firstSaid[RD_MLEAN_COUNT];
    char stateSaid[480];

    struct {
        bool live;
        int8_t c;
        uint32_t replay, ord;
        RdPipeKeyInt key;
    } q[ML_PEND];

    unsigned nextQ, nQ;
    uint32_t replay;
} s_ml = {.env = -1};

static struct {
    uint64_t taken[RD_MLEAN_COUNT], seen, why[RD_MLEAN_WHY_COUNT];
} s_blk;

static int s_mlForce = -1; /* the bench's variant, kept apart from s_ml (init clears it) */

int rd__mlean_env(const char *env)
{
    const char *e = env ? env : getenv("ICO_RD_MENU_LEAN"); /* the tests only: no config key */
    if (!e || !e[0]) {
        return -1;
    }
    if (strcmp(e, "sabotage") == 0) {
        return 2;
    }
    return e[0] == '0' ? 0 : 1;
}

static bool wanted(void)
{
    if (s_ml.lost > 0) {
        return false;
    }
    if (s_mlForce >= 0) {
        return s_mlForce == 1;
    }
    return s_ml.env >= 1 || (s_ml.env < 0 && RD_MENU_LEAN_DEFAULT);
}

/* the self-test runs (and makes the modules) only where the start asked
 * (the bench's force cannot ask for one the start did not test) */
static bool asked(void)
{
    return s_ml.lost <= 0 && (s_ml.env >= 1 || (s_ml.env < 0 && RD_MENU_LEAN_DEFAULT));
}

static RhiShader moduleOf(int c, bool nodual)
{
    const int fs = rd__mlean_fs(c);
    return fs < 0 ? (RhiShader){0} : (nodual ? g_rd.fsNoDual[fs] : g_rd.fs[fs]);
}

static bool modulesMade(void)
{
    for (int c = 0; c < RD_MLEAN_COUNT; c++) {
        if (!moduleOf(c, g_rd.noDual).id) {
            return false;
        }
    }
    return true;
}

bool rd__mlean_on(void)
{
    return wanted() && s_ml.test == 1 && modulesMade();
}

static void stateNote(void);

void rd__mlean_force(int v)
{
    s_mlForce = v < 0 ? -1 : (v ? 1 : 0);
    stateNote();
}

int rd__mlean_test_state(const char **words)
{
    if (words) {
        *words = s_ml.words[0] ? s_ml.words : "not run";
    }
    return s_ml.test;
}

/* ------------------------------------------------------------- pure parts */

/* the flags sprite_ps reads (rd_sprite_straight.c SS_READ's set): every one
 * but TEXTURED, TCC and the two-pass blend's pass bits must be clear */
#define ML_READ                                                                                    \
    ((uint32_t)ICO_DF_TEXTURED | (uint32_t)ICO_DF_DECAL | (uint32_t)ICO_DF_TCC_RGBA |              \
     (uint32_t)ICO_DF_FBA | (uint32_t)ICO_DF_PABE | (uint32_t)ICO_DF_FIX_FACTOR |                  \
     (uint32_t)ICO_DF_PREMUL | (uint32_t)ICO_DF_DATE | (uint32_t)ICO_DF_DATM |                     \
     (uint32_t)ICO_DF_AA1_FULL | (uint32_t)ICO_DF_C1_DST | (uint32_t)ICO_DF_NODUAL_FACTOR |        \
     (uint32_t)ICO_DF_NODUAL_ALPHA_PASS | (uint32_t)ICO_DF_GS_LOD | (uint32_t)ICO_DF_PLANE |       \
     (uint32_t)ICO_DF_NEAREST | (uint32_t)ICO_DF_ABOVE1X | (uint32_t)ICO_DF_GS_BILINEAR_GRID |     \
     (uint32_t)ICO_DF_AA1_MSB_SET | (uint32_t)ICO_DF_AA1_MSB_CLEAR | (uint32_t)ICO_DF_FOLD |       \
     (uint32_t)ICO_DF_DATE_DST | (uint32_t)ICO_DF_A1X_PAIRS)
#define ML_TEX ((uint32_t)ICO_DF_TEXTURED | (uint32_t)ICO_DF_TCC_RGBA)
#define ML_PASS ((uint32_t)ICO_DF_NODUAL_FACTOR | (uint32_t)ICO_DF_NODUAL_ALPHA_PASS)

static int caseOut(int c, int why, int *whyOut)
{
    if (whyOut) {
        *whyOut = why;
    }
    return c;
}

int rd__mlean_case(const RdPipeKeyInt *key, const IcoDrawCB *cb, const RdMleanTex *t, int *why)
{
    if (!key || !cb || (key->fs != RD_FS_SPRITE && key->fs != RD_FS_FONT_SHEET)) {
        return caseOut(-1, RD_MLEAN_WHY_KEY, why);
    }
    /* rd_soft_hw.h's form with the general fragment slot either of the two */
    RdPipeKeyInt g = *key;
    g.fs = RD_FS_SPRITE;
    if (!rd__soft_hw_key_ok(&g)) {
        return caseOut(-1, RD_MLEAN_WHY_KEY, why);
    }
    const bool nd = (key->gs.nodual & (uint32_t)RD_NODUAL_ON) != 0u;
    const uint32_t m = cb->mode[0] & ML_READ;
    const uint32_t pass = m & ML_PASS;
    if ((pass != 0u && !nd) || (m & ~ML_PASS) != ML_TEX || ((cb->mode[2] >> 8) & 1u) != 0u) {
        return caseOut(-1, RD_MLEAN_WHY_FLAGS, why);
    }
    if (key->fs == RD_FS_SPRITE) {
        /* an image (a target's view is the lean units' draw), RGBA32 texels:
           gs_texa_expand leaves them as they are */
        if (!t || !t->image || (cb->mode[1] >> 8) != (uint32_t)ICO_TEXFMT_RGBA32) {
            return caseOut(-1, RD_MLEAN_WHY_TEXTURE, why);
        }
        return caseOut(RD_MLEAN_TEX, RD_MLEAN_WHY_NONE, why);
    }
    /* font_sheet_ps's scale, from the word it reads: (param.w >> 1) + 1 of
       uint4(g_param + 0.5), at most SHEET_SCALE_MAX */
    const float pw = cb->param[3];
    if (!(pw >= 0.0f) || !(pw < 65536.0f)) {
        return caseOut(-1, RD_MLEAN_WHY_TEXTURE, why);
    }
    uint32_t s = ((uint32_t)(pw + 0.5f) >> 1) + 1u;
    if (s < 2u) {
        return caseOut(-1, RD_MLEAN_WHY_TEXTURE, why); /* the 1x sheet's own path */
    }
    s = s > (uint32_t)ICO_SHEET_SCALE_MAX ? (uint32_t)ICO_SHEET_SCALE_MAX : s;
    return caseOut(RD_MLEAN_SHEET2 + (int)(s - 2u), RD_MLEAN_WHY_NONE, why);
}

RdPipeKeyInt rd__mlean_twin(const RdPipeKeyInt *general, int c)
{
    RdPipeKeyInt k = *general;
    const int fs = rd__mlean_fs(c);
    if (fs >= 0) {
        k.fs = (uint8_t)fs;
    }
    return k;
}

/* the twins of one key of the form: sprite_ps's the image entry,
 * font_sheet_ps's the three scales' */
static uint32_t addTwins(RdPipeKeyInt *out, uint32_t max, uint32_t n, const RdPipeKeyInt *k)
{
    RdPipeKeyInt g = *k;
    g.fs = RD_FS_SPRITE;
    if ((k->fs != RD_FS_SPRITE && k->fs != RD_FS_FONT_SHEET) || !rd__soft_hw_key_ok(&g)) {
        return n;
    }
    const int c0 = k->fs == RD_FS_SPRITE ? RD_MLEAN_TEX : RD_MLEAN_SHEET2;
    const int c1 = k->fs == RD_FS_SPRITE ? RD_MLEAN_TEX : RD_MLEAN_SHEET4;
    for (int c = c0; c <= c1; c++) {
        const RdPipeKeyInt t = rd__mlean_twin(k, c);
        n = rd__add_pipe_key(out, max, n, &t);
    }
    return n;
}

uint32_t rd__mlean_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n, uint32_t n0)
{
    if (!rd__mlean_on()) {
        return n;
    }
    for (uint32_t i = 0; i < n0 && i < max; i++) {
        if (!g_rd.noDual || out[i].gs.nodual) {
            const RdPipeKeyInt k = out[i];
            n = addTwins(out, max, n, &k);
            continue;
        }
        /* the passes the two-pass blend draws of the key (rd_flat_hw.c's way) */
        RdDrawPass in, ex[4];
        memset(&in, 0, sizeof(in));
        in.key = out[i];
        const int m = rd__expand_no_dual(&in, 1, ex);
        for (int j = 0; j < m; j++) {
            n = addTwins(out, max, n, &ex[j].key);
        }
    }
    return n;
}

/* ------------------------------------------------------------ the replay */

static void blkAdd(uint64_t *v, uint64_t n)
{
    __atomic_fetch_add(v, n, __ATOMIC_RELAXED);
}

static void kept(int why, uint32_t n)
{
    s_ml.why[why] += n;
    blkAdd(&s_blk.why[why], n);
    if (why != RD_MLEAN_WHY_OFF && !s_ml.said[why]) {
        s_ml.said[why] = true;
        rd__log("menu lean: a textured screen draw kept sprite_ps or font_sheet_ps: %s (frame %u, "
                "command %u; reported once for this reason)",
                kWhy[why], g_rd.replayCounter, g_rdStoreOrd);
    }
}

void rd__mlean_note(const RdPipeKeyInt *key, const IcoDrawCB *cb, const RdTexRec *tex)
{
    if (!key || !cb || (key->fs != RD_FS_SPRITE && key->fs != RD_FS_FONT_SHEET) ||
        (cb->mode[0] & (uint32_t)ICO_DF_TEXTURED) == 0u) {
        return; /* not a textured draw of the two general modules */
    }
    if (s_ml.replay != g_rd.replayCounter) {
        s_ml.replay = g_rd.replayCounter;
        for (unsigned i = 0; i < ML_PEND; i++) {
            if (s_ml.q[i].live) {
                kept(RD_MLEAN_WHY_DRAW, 1); /* an earlier replay's note never bound */
                s_ml.q[i].live = false;
            }
        }
        s_ml.nQ = 0;
    }
    RdMleanTex t;
    memset(&t, 0, sizeof(t));
    if (tex) {
        t.image = tex->kind == RD_TEXKIND_IMAGE;
        t.format = tex->format;
        t.scale = tex->sheetScale ? tex->sheetScale : 1u;
    }
    t.texFmt = (uint8_t)(cb->mode[1] >> 8);
    int why = RD_MLEAN_WHY_NONE;
    const int c = rd__mlean_case(key, cb, &t, &why);
    if (c < 0 && why == RD_MLEAN_WHY_KEY) {
        return; /* another build or form of the general modules: not counted */
    }
    s_ml.seen++;
    blkAdd(&s_blk.seen, 1);
    if (c >= 0) {
        if (!wanted()) {
            why = RD_MLEAN_WHY_OFF;
        } else if (s_ml.test != 1 || !moduleOf(c, (key->gs.nodual & 1u) != 0u).id) {
            why = RD_MLEAN_WHY_TEST;
        } else if (g_rd.passSamples > 1) {
            why = RD_MLEAN_WHY_KEY; /* rd__get_pipeline would turn it multisampled */
        }
    }
    if (why != RD_MLEAN_WHY_NONE) {
        kept(why, 1);
        return;
    }
    /* noted: the bind of this command's pass draws it (rd__mlean_turn) */
    const unsigned at = s_ml.nextQ;
    s_ml.nextQ = (s_ml.nextQ + 1u) % ML_PEND;
    if (s_ml.q[at].live) {
        kept(RD_MLEAN_WHY_DRAW, 1); /* an older note never bound (or a run longer than the ring) */
        s_ml.nQ--;
    }
    s_ml.q[at].live = true;
    s_ml.q[at].c = (int8_t)c;
    s_ml.q[at].replay = g_rd.replayCounter;
    s_ml.q[at].ord = g_rdStoreOrd;
    s_ml.q[at].key = *key;
    s_ml.nQ++;
}

RhiPipeline rd__mlean_turn(RhiPipeline p, const RdPipeKeyInt *k)
{
    if (!p.id || !k || !s_ml.nQ || (k->fs != RD_FS_SPRITE && k->fs != RD_FS_FONT_SHEET)) {
        return p;
    }
    /* every note of this bind's commands with this pass's key: a run's
     * joined commands draw in its one draw (rd_soft_hw.h
     * rd__soft_hw_run_holds) */
    uint32_t hits = 0;
    int c = -2;
    bool mixed = false;
    for (unsigned i = 0; i < ML_PEND; i++) {
        if (s_ml.q[i].live && s_ml.q[i].replay == g_rd.replayCounter &&
            rd__soft_hw_run_holds(s_ml.q[i].ord, g_rdDrawOwner, g_rdStoreOrd) &&
            memcmp(&s_ml.q[i].key, k, sizeof(*k)) == 0) {
            s_ml.q[i].live = false;
            s_ml.nQ--;
            hits++;
            if (c == -2) {
                c = s_ml.q[i].c;
            } else if (c != s_ml.q[i].c) {
                mixed = true;
            }
        }
    }
    if (!hits) {
        return p;
    }
    if (mixed || c < 0) {
        kept(RD_MLEAN_WHY_DRAW, hits); /* one draw of two entries' notes: the general one */
        return p;
    }
    const RdPipeKeyInt t = rd__mlean_twin(k, c);
    const RhiPipeline tp = rd__ops_lean_pipe(&t); /* a one-pass key's in the background */
    if (!tp.id) {
        kept(RD_MLEAN_WHY_PIPE, hits);
        return p;
    }
    s_ml.taken[c] += hits;
    blkAdd(&s_blk.taken[c], hits);
    if (!s_ml.firstSaid[c]) {
        s_ml.firstSaid[c] = true;
        rd__log("menu lean: a textured screen draw drawn by %s, frame %u (command %u; reported "
                "once)",
                kEntry[c].name, g_rd.replayCounter,
                g_rdDrawOwner ? g_rdDrawOwner - 1u : g_rdStoreOrd);
    }
    return tp;
}

/* ------------------------------------------------------------ state, lines */

static void stateNote(void)
{
    char line[sizeof(s_ml.stateSaid)];
    char lostWords[192];
    snprintf(lostWords, sizeof(lostWords),
             "for this start: the loss ladder, %ld start%s in a row before this one lost the "
             "graphics device or hung its driver, ICO_LOSS_ROW %ld",
             s_ml.lost, s_ml.lost == 1 ? "" : "s", s_ml.lost);
    const char *how = s_ml.lost > 0          ? lostWords
                      : s_mlForce == 0       ? "the bench's variant: off"
                      : s_mlForce == 1       ? "the bench's variant: on"
                      : s_ml.env == 0        ? "ICO_RD_MENU_LEAN=0"
                      : s_ml.env == 1        ? "ICO_RD_MENU_LEAN=1"
                      : s_ml.env == 2        ? "ICO_RD_MENU_LEAN=sabotage"
                      : RD_MENU_LEAN_DEFAULT ? "the build's default, on in a release"
                                             : "the build's default";
    if (!wanted()) {
        snprintf(line, sizeof(line), "off (%s)", how);
    } else if (s_ml.test == 1 && modulesMade()) {
        snprintf(line, sizeof(line), "on (%s; self-test %s)", how, s_ml.words);
    } else if (s_ml.test == 2) {
        snprintf(line, sizeof(line), "off for the run (%s; self-test %s)", how, s_ml.words);
    } else {
        snprintf(line, sizeof(line), "asked, held until its start-up self-test passes (%s)", how);
    }
    if (strcmp(line, s_ml.stateSaid) != 0) {
        snprintf(s_ml.stateSaid, sizeof(s_ml.stateSaid), "%s", line);
        rd__log("menu lean: the pause menu's textured screen draws by their own entries "
                "(menu_tex_ps for sprite_ps's image texture, menu_sheet2_ps to menu_sheet4_ps for "
                "font_sheet_ps's scaled strips: one basic block each, no loop, no branch on a "
                "DrawCB word): %s",
                line);
    }
}

static void modulesFree(void)
{
    for (int c = 0; c < RD_MLEAN_COUNT; c++) {
        const int fs = kEntry[c].fs;
        if (g_rd.hasDevice && g_rd.fs[fs].id) {
            rhi_destroy_shader(g_rd.fs[fs]);
        }
        if (g_rd.hasDevice && g_rd.fsNoDual[fs].id) {
            rhi_destroy_shader(g_rd.fsNoDual[fs]);
        }
        g_rd.fs[fs] = (RhiShader){0};
        g_rd.fsNoDual[fs] = (RhiShader){0};
    }
}

/* made in the self-test alone (nothing before its turn): this build's
 * (the _nodual twins without dual-source blending); false with *missing
 * the first one the table lacks */
static bool modulesMake(char *missing, size_t size)
{
    for (int c = 0; c < RD_MLEAN_COUNT; c++) {
        const int fs = kEntry[c].fs;
        RhiShader *slot = g_rd.noDual ? &g_rd.fsNoDual[fs] : &g_rd.fs[fs];
        char name[64];
        snprintf(name, sizeof(name), "%s%s", kEntry[c].name, g_rd.noDual ? "_nodual" : "");
        if (!slot->id && ico_find_shader(name)) {
            *slot = rd__make_shader(name);
        }
        if (!slot->id) {
            snprintf(missing, size, "%s", name);
            return false;
        }
    }
    return true;
}

void rd__mlean_init(void)
{
    modulesFree(); /* a renderer made again without a shutdown */
    memset(&s_ml, 0, sizeof(s_ml));
    memset(&s_blk, 0, sizeof(s_blk));
    s_ml.env = rd__mlean_env(NULL);
    const char *row = getenv("ICO_LOSS_ROW");
    s_ml.lost = row != NULL ? strtol(row, NULL, 10) : 0;
    s_ml.lost = s_ml.lost > 0 ? s_ml.lost : 0;
    /* nothing made here: the modules are made by the self-test */
    stateNote();
}

void rd__mlean_shutdown(void)
{
    modulesFree();
}

void rd__mlean_counts(uint64_t taken[RD_MLEAN_COUNT], uint64_t *seen)
{
    for (int c = 0; c < RD_MLEAN_COUNT; c++) {
        taken[c] = s_ml.taken[c];
    }
    *seen = s_ml.seen;
}

void rd__mlean_line(void)
{
    uint64_t tk[RD_MLEAN_COUNT], w[RD_MLEAN_WHY_COUNT], all = 0;
    for (int c = 0; c < RD_MLEAN_COUNT; c++) {
        tk[c] = __atomic_exchange_n(&s_blk.taken[c], 0, __ATOMIC_RELAXED);
        all += tk[c];
    }
    const uint64_t seen = __atomic_exchange_n(&s_blk.seen, 0, __ATOMIC_RELAXED);
    for (int i = 0; i < RD_MLEAN_WHY_COUNT; i++) {
        w[i] = __atomic_exchange_n(&s_blk.why[i], 0, __ATOMIC_RELAXED);
    }
    if (seen == 0) {
        return;
    }
    char why[1024] = "";
    size_t at = 0;
    for (int i = 1; i < RD_MLEAN_WHY_COUNT; i++) {
        if (!w[i]) {
            continue;
        }
        const int m = snprintf(why + at, sizeof(why) - at, "%s%llu %s", at ? ", " : " (",
                               (unsigned long long)w[i], kWhy[i]);
        if (m < 0 || (size_t)m >= sizeof(why) - at) {
            break;
        }
        at += (size_t)m;
    }
    fprintf(stderr,
            "window: menu lean: %llu of %llu textured screen draws of sprite_ps and font_sheet_ps "
            "by their own entries (%llu by menu_tex_ps, %llu by menu_sheet2_ps, %llu by "
            "menu_sheet3_ps, %llu by menu_sheet4_ps), %llu kept%s%s\n",
            (unsigned long long)all, (unsigned long long)seen, (unsigned long long)tk[0],
            (unsigned long long)tk[1], (unsigned long long)tk[2], (unsigned long long)tk[3],
            (unsigned long long)(seen > all ? seen - all : 0u), why, at ? ")" : "");
}

void rd__mlean_text(char *out, size_t size)
{
    uint64_t all = 0;
    for (int c = 0; c < RD_MLEAN_COUNT; c++) {
        all += s_ml.taken[c];
    }
    snprintf(out, size,
             "menu lean %s (self-test %s): %llu of %llu drawn by their own entries (%llu by "
             "menu_tex_ps, %llu by menu_sheet2_ps, %llu by menu_sheet3_ps, %llu by "
             "menu_sheet4_ps); kept: %llu the DrawCB, %llu the texture, %llu the pipeline",
             rd__mlean_on() ? "on" : "off", s_ml.words[0] ? s_ml.words : "not run",
             (unsigned long long)all, (unsigned long long)s_ml.seen,
             (unsigned long long)s_ml.taken[0], (unsigned long long)s_ml.taken[1],
             (unsigned long long)s_ml.taken[2], (unsigned long long)s_ml.taken[3],
             (unsigned long long)s_ml.why[RD_MLEAN_WHY_FLAGS],
             (unsigned long long)s_ml.why[RD_MLEAN_WHY_TEXTURE],
             (unsigned long long)s_ml.why[RD_MLEAN_WHY_PIPE]);
}

/* ------------------------------------------------------------ the self-test
 * Each case's bands drawn three times over one random RGBA8 destination
 * filled again before each arm: arm 0 the general modules (sprite_ps,
 * font_sheet_ps), arm 1 this unit's entries, arm 2 the general modules again;
 * arm 0 against arm 2 first (a reference that does not give its own bytes
 * twice is no verdict), then arm 1 against arm 0, byte for byte.  Each band
 * is one sprite over the whole width through the screen planner's passes of
 * its state on this device (the _nodual pair without dual-source blending),
 * its key and DrawCB as fillDrawCB makes them; the gate (rd__mlean_case)
 * must take each.  The bands:
 *   0-2  a random 512 x 256 RGBA8 image: the menu's band (LERP As, every
 *        corner (127, 127, 127, 98), one UV: the texel's corner, half a texel
 *        each way), Gouraud colours magnified with a fraction and no blend,
 *        and LERP As minified
 *   3-8  a random sheet (R8, coverage in the top half, the rim in the bottom)
 *        at scale 2, 3 and 4, two styles each (the paused frame's: rim weight
 *        16, rimLevel 100, fillLevel 255, dithered; and weight 64, 0, 200, not
 *        dithered), about one sheet texel a pixel with a fraction (the
 *        Pixel 4 XL's words: 3.75 texels a GS pixel at 3.73 pixels) and 0.8
 * The cases: p4xl (3040 x 1440, an 816 x 448 GS frame) and 2x (1024 x 896,
 * 512 x 448).  Sabotage (ICO_RD_MENU_LEAN=sabotage): arm 1's first band
 * another vertex colour. */
typedef struct MlCase {
    const char *name;
    uint32_t w, h;     /* the target's texels */
    uint32_t gsW, gsH; /* its GS frame */
} MlCase;

static const MlCase kCases[2] = {
    {"p4xl", 3040, 1440, 816, 448},
    {"2x", 1024, 896, 512, 448},
};

#define ML_BANDS 9u
#define ML_IMG_W 512u
#define ML_IMG_H 256u
#define ML_SHEET_W 3072u
#define ML_SHEET_H 1536u /* the paused frame's: the coverage the top 768 rows, the rim the bottom */

static const struct {
    uint8_t sheet;   /* 0 the image; 2..4 the sheet's scale */
    uint8_t blend;   /* RdBlend, RD_BLEND_COUNT: ABE off */
    uint8_t style;   /* the sheet's style: 0 the paused frame's, 1 the other */
    float ratio;     /* source texels a target texel across (0: one UV) */
    uint8_t c[4][4]; /* the corners: (x0, y0), (x1, y0), (x0, y1), (x1, y1) */
} kBand[ML_BANDS] = {
    {0,
     RD_BLEND_LERP_AS,
     0,
     0.0f,
     {{127, 127, 127, 98}, {127, 127, 127, 98}, {127, 127, 127, 98}, {127, 127, 127, 98}}},
    {0,
     RD_BLEND_COUNT,
     0,
     0.37f,
     {{149, 142, 139, 128}, {30, 200, 90, 200}, {255, 64, 1, 77}, {0, 255, 128, 255}}},
    {0,
     RD_BLEND_LERP_AS_ALT,
     0,
     1.61f,
     {{90, 128, 200, 40}, {128, 7, 128, 128}, {60, 60, 255, 128}, {128, 128, 128, 0}}},
    {2,
     RD_BLEND_LERP_AS,
     0,
     1.006f,
     {{127, 127, 127, 98}, {127, 127, 127, 98}, {127, 127, 127, 98}, {127, 127, 127, 98}}},
    {2,
     RD_BLEND_LERP_AS,
     1,
     0.8f,
     {{63, 63, 63, 98}, {200, 10, 90, 128}, {30, 90, 255, 70}, {128, 128, 128, 128}}},
    {3,
     RD_BLEND_LERP_AS,
     0,
     1.006f,
     {{127, 127, 127, 98}, {127, 127, 127, 98}, {127, 127, 127, 98}, {127, 127, 127, 98}}},
    {3,
     RD_BLEND_LERP_AS,
     1,
     0.8f,
     {{63, 63, 63, 98}, {200, 10, 90, 128}, {30, 90, 255, 70}, {128, 128, 128, 128}}},
    {4,
     RD_BLEND_LERP_AS,
     0,
     1.006f,
     {{127, 127, 127, 98}, {127, 127, 127, 98}, {127, 127, 127, 98}, {127, 127, 127, 98}}},
    {4,
     RD_BLEND_COUNT,
     1,
     0.8f,
     {{63, 63, 63, 98}, {200, 10, 90, 128}, {30, 90, 255, 70}, {128, 128, 128, 128}}},
};

static const float kStyle[2][4] = {{16.0f, 100.0f, 255.0f, 1.0f}, {64.0f, 0.0f, 200.0f, 0.0f}};

static uint8_t mlLevel(uint32_t i, uint32_t seed)
{
    uint32_t x = i * 2654435761u + seed * 0x9E3779B9u + 0x3C6EF372u;
    x ^= x >> 15;
    x *= 2246822519u;
    x ^= x >> 13;
    return (uint8_t)(x >> 24);
}

static uint32_t align4k(uint64_t v)
{
    return (uint32_t)((v + 4095u) & ~(uint64_t)4095u);
}

static uint32_t pitchOf(uint32_t w, uint32_t bpp)
{
    const uint32_t a = rhi_limits()->copyRowPitchAlign ? rhi_limits()->copyRowPitchAlign : 1u;
    return (w * bpp + a - 1u) / a * a;
}

typedef struct MlOut {
    const char *why; /* not run */
    int bad;         /* the first texel apart, -1 none */
    int badArm;      /* 1 the entries, 2 the reference again */
    uint32_t badCase;
    uint8_t got[4], want[4];
    uint64_t texels;
    uint32_t drawn[RD_MLEAN_COUNT];
} MlOut;

/* the band's passes as the screen planner makes them on this device */
static int mlPasses(uint32_t b, RhiFormat depth, RdDrawPass out[4])
{
    RdStateBlock s;
    rd__reset_state_block(&s);
    s.ds.texEnabled = 1;
    s.ds.texFn = RD_TEXFN_MODULATE;
    s.ds.tcc = RD_TCC_RGBA;
    s.ds.magFilter = RD_FILTER_LINEAR;
    s.ds.minFilter = RD_FILTER_LINEAR;
    s.ds.abe = kBand[b].blend < RD_BLEND_COUNT ? 1 : 0;
    s.ds.blend = kBand[b].blend < RD_BLEND_COUNT ? kBand[b].blend : RD_BLEND_LERP_AS;
    s.ds.colclamp = 1;
    s.ds.colorMask = 0xF;
    s.ds.test = rd_test_from_gs(RD_TEST_Z_ALWAYS);
    s.ds.test.ztst = RD_ZTST_ALWAYS;
    s.ds.zwrite = RD_ZWRITE_OFF;
    RdDrawPass pl[2];
    int n =
        rd__plan_screen_draw(&s, RD_PRIM_TRIANGLES, RD_SPACE_UI, RHI_FMT_RGBA8_UNORM, depth, pl);
    if (n <= 0) {
        return 0;
    }
    if (g_rd.noDual) {
        n = rd__expand_no_dual(pl, n, out);
    } else {
        memcpy(out, pl, (size_t)n * sizeof(pl[0]));
    }
    for (int j = 0; j < n; j++) {
        /* a sheet's draw: font_sheet_ps (rd__plan_screen_draw_ex picks it by
           the bound texture's format; the pass is otherwise sprite_ps's) */
        if (kBand[b].sheet && out[j].key.fs == RD_FS_SPRITE) {
            out[j].key.fs = RD_FS_FONT_SHEET;
        }
    }
    return n;
}

/* fillDrawCB's words for the band's pass */
static void mlCb(IcoDrawCB *cb, uint32_t b, const RdDrawPass *dp)
{
    memset(cb, 0, sizeof(*cb));
    cb->mode[0] = dp->flags | ML_TEX;
    cb->mode[1] = (uint32_t)ICO_TEXFMT_RGBA32 << 8;
    cb->mode[2] = dp->modeZ;
    cb->mode[3] = dp->aref;
    cb->blend[0] =
        rd__alpha_register(kBand[b].blend < RD_BLEND_COUNT ? kBand[b].blend : RD_BLEND_LERP_AS);
    cb->blend[1] = dp->fix;
    cb->blend[2] = 1u; /* COLCLAMP */
    const float tw = kBand[b].sheet ? (float)ML_SHEET_W : (float)ML_IMG_W;
    const float th = kBand[b].sheet ? (float)ML_SHEET_H : (float)ML_IMG_H;
    cb->tex[0] = tw;
    cb->tex[1] = th;
    cb->tex[2] = 1.0f / tw;
    cb->tex[3] = 1.0f / th;
    if (kBand[b].sheet) {
        /* rd_replay.c sheetParam: the style, the scale above the dither */
        for (int k = 0; k < 4; k++) {
            cb->param[k] = kStyle[kBand[b].style][k];
        }
        cb->param[3] += (float)((kBand[b].sheet - 1u) << 1);
    }
}

/* the six corners over the case's frame and the band's rows (sabotage:
 * another colour) */
static void mlVerts(const MlCase *c, uint32_t b, bool sabotage, IcoSpriteVertex v[6])
{
    const uint32_t ox = 2048u - (c->gsW >> 1), oy = 2048u - (c->gsH >> 1);
    const uint32_t gy0 = c->gsH * b / ML_BANDS, gy1 = c->gsH * (b + 1u) / ML_BANDS;
    const uint16_t x0 = (uint16_t)(16u * ox + 6u), x1 = (uint16_t)(16u * (ox + c->gsW) - 3u);
    const uint16_t y0 = (uint16_t)(16u * (oy + gy0)), y1 = (uint16_t)(16u * (oy + gy1));
    /* the source span: ratio texels a target texel across, at the case's
       target texels a GS pixel; one UV (ratio 0): the texel's corner */
    const float tx = (float)c->w / (float)c->gsW, ty = (float)c->h / (float)c->gsH;
    const float r = kBand[b].ratio;
    float u0 = 10.5f, v0 = 110.5f, u1 = 10.5f, v1 = 110.5f;
    if (r > 0.0f) {
        u0 = 3.37f;
        v0 = kBand[b].sheet ? 41.6f : 5.21f;
        u1 = u0 + r * tx * (float)(x1 - x0) / 16.0f;
        v1 = v0 + r * ty * (float)(gy1 - gy0);
    }
    const uint16_t px[6] = {x0, x1, x0, x1, x1, x0};
    const uint16_t py[6] = {y0, y0, y1, y0, y1, y1};
    const float pu[6] = {u0, u1, u0, u1, u1, u0};
    const float pv[6] = {v0, v0, v1, v0, v1, v1};
    const uint8_t corner[6] = {0, 1, 2, 1, 3, 2};
    for (int i = 0; i < 6; i++) {
        memset(&v[i], 0, sizeof(v[i]));
        v[i].x = px[i];
        v[i].y = py[i];
        memcpy(v[i].rgba, kBand[b].c[corner[i]], 4);
        if (sabotage) {
            v[i].rgba[0] = (uint8_t)(v[i].rgba[0] ^ 0x10u);
        }
        v[i].u = pu[i];
        v[i].v = pv[i];
    }
}

/* the bands for another unit's check (rd_tail_depth.c, list 11's own pass
   with and without the depth): the same passes, words, corners and sources */
uint32_t rd__mlean_band_count(void)
{
    return ML_BANDS;
}

int rd__mlean_band_passes(uint32_t b, RhiFormat depth, RdDrawPass out[4])
{
    return b < ML_BANDS ? mlPasses(b, depth, out) : 0;
}

void rd__mlean_band_cb(IcoDrawCB *cb, uint32_t b, const RdDrawPass *dp)
{
    mlCb(cb, b, dp);
}

bool rd__mlean_band_sheet(uint32_t b)
{
    return b < ML_BANDS && kBand[b].sheet != 0;
}

void rd__mlean_band_verts(uint32_t w, uint32_t h, uint32_t gsW, uint32_t gsH, uint32_t b,
                          IcoSpriteVertex *v)
{
    const MlCase c = {"band", w, h, gsW, gsH};
    mlVerts(&c, b, false, v);
}

void rd__mlean_band_sources(uint32_t *imgW, uint32_t *imgH, uint32_t *sheetW, uint32_t *sheetH)
{
    *imgW = ML_IMG_W;
    *imgH = ML_IMG_H;
    *sheetW = ML_SHEET_W;
    *sheetH = ML_SHEET_H;
}

static void fillSheet(uint8_t *m, uint32_t pitch, uint32_t seed);

void rd__mlean_band_fill(uint8_t *img, uint32_t iPitch, uint8_t *sheet, uint32_t sPitch,
                         uint32_t seed)
{
    for (uint32_t y = 0; y < ML_IMG_H; y++) {
        for (uint32_t x = 0; x < ML_IMG_W * 4u; x++) {
            img[(size_t)y * iPitch + x] = mlLevel(y * ML_IMG_W * 4u + x, 11u + seed);
        }
    }
    fillSheet(sheet, sPitch, 17u + seed);
}

static RhiTexture makeTex(uint32_t w, uint32_t h, RhiFormat fmt, const char *name)
{
    return rhi_create_texture(
        &(RhiTextureDesc){w, h, 1, fmt, RHI_TEX_SAMPLED | RHI_TEX_COPY_DST, name, 0});
}

static void upload(RhiCommandList cl, RhiBuffer up, uint64_t off, uint32_t pitch, RhiTexture t,
                   RhiState *st, uint32_t w, uint32_t h)
{
    rd__transition(cl, t, st, RHI_STATE_COPY_DST);
    rhi_cmd_copy_buffer_to_texture(cl, up, off, pitch, t, 0, (RhiRect){0, 0, w, h});
    rd__transition(cl, t, st, RHI_STATE_SHADER_READ);
}

/* a sheet's bytes: the coverage (mostly empty, solid runs, edges between)
 * over the rim's (0 or a level) */
static void fillSheet(uint8_t *m, uint32_t pitch, uint32_t seed)
{
    for (uint32_t y = 0; y < ML_SHEET_H; y++) {
        for (uint32_t x = 0; x < ML_SHEET_W; x++) {
            const uint8_t v = mlLevel(y * ML_SHEET_W + x, seed);
            uint8_t o;
            if (y < ML_SHEET_H / 2u) {
                o = v < 128u ? 0u : (v < 200u ? 255u : v);
            } else {
                o = v < 100u ? 0u : v;
            }
            m[(size_t)y * pitch + x] = o;
        }
    }
}

static void mlRun(const MlCase *c, uint32_t ci, bool sabotage, MlOut *o)
{
    const uint32_t w = c->w, h = c->h;
    const uint32_t dPitch = pitchOf(w, 4u), iPitch = pitchOf(ML_IMG_W, 4u);
    const uint32_t sPitch = pitchOf(ML_SHEET_W, 1u);
    const uint64_t imgOff = align4k((uint64_t)dPitch * h);
    const uint64_t sheetOff = align4k(imgOff + (uint64_t)iPitch * ML_IMG_H);
    const uint64_t upBytes = sheetOff + (uint64_t)sPitch * ML_SHEET_H;
    const RhiFormat fmt = RHI_FMT_RGBA8_UNORM;
    RhiTexture dst = rhi_create_texture(&(RhiTextureDesc){w, h, 1, fmt,
                                                          RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED |
                                                              RHI_TEX_COPY_SRC | RHI_TEX_COPY_DST |
                                                              rd__dst_target_usage(fmt, NULL),
                                                          "rd menu lean test", 0});
    RhiBuffer up = rhi_create_buffer(
        &(RhiBufferDesc){upBytes, RHI_BUF_COPY_SRC, RHI_MEM_UPLOAD, "rd menu lean test"});
    RhiTexture img = makeTex(ML_IMG_W, ML_IMG_H, RHI_FMT_RGBA8_UNORM, "rd menu lean image");
    RhiTexture sheet = makeTex(ML_SHEET_W, ML_SHEET_H, RHI_FMT_R8_UNORM, "rd menu lean sheet");
    RhiBuffer vb =
        rhi_create_buffer(&(RhiBufferDesc){(ML_BANDS + 1u) * 6u * sizeof(IcoSpriteVertex),
                                           RHI_BUF_VERTEX, RHI_MEM_UPLOAD, "rd menu lean corners"});
    const size_t backSize = (size_t)(w * 4u + 1024u) * h + 4096u;
    uint8_t *back[3] = {malloc(backSize), malloc(backSize), malloc(backSize)};
    uint32_t pitch[3] = {0, 0, 0};
    uint8_t *m = up.id ? (uint8_t *)rhi_map_buffer(up) : NULL;
    IcoSpriteVertex *vm = vb.id ? (IcoSpriteVertex *)rhi_map_buffer(vb) : NULL;
    RdDrawPass dp[ML_BANDS][4];
    int np[ML_BANDS];
    if (!dst.id || !img.id || !sheet.id || !m || !vm || !back[0] || !back[1] || !back[2]) {
        o->why = "no memory for its textures";
    }
    for (uint32_t b = 0; !o->why && b < ML_BANDS; b++) {
        np[b] = mlPasses(b, RHI_FMT_UNKNOWN, dp[b]);
        if (np[b] <= 0) {
            o->why = "the screen planner gave no pass";
        }
    }
    if (!o->why) {
        for (uint32_t b = 0; b < ML_BANDS; b++) {
            mlVerts(c, b, false, vm + 6u * b);
        }
        mlVerts(c, 0, true, vm + 6u * ML_BANDS); /* the sabotage's band 0 */
        rhi_unmap_buffer(vb);
        vm = NULL;
        for (uint32_t y = 0; y < h; y++) {
            for (uint32_t x = 0; x < w * 4u; x++) {
                m[(size_t)y * dPitch + x] = mlLevel(y * w * 4u + x, 3u + ci);
            }
        }
        for (uint32_t y = 0; y < ML_IMG_H; y++) {
            for (uint32_t x = 0; x < ML_IMG_W * 4u; x++) {
                m[imgOff + (size_t)y * iPitch + x] = mlLevel(y * ML_IMG_W * 4u + x, 11u + ci);
            }
        }
        fillSheet(m + sheetOff, sPitch, 17u + ci);
        rhi_unmap_buffer(up);
        m = NULL;
    }
    RhiState ds = RHI_STATE_UNDEFINED, is = RHI_STATE_UNDEFINED, ss = RHI_STATE_UNDEFINED;
    const RdMleanTex imgTex = {true, RD_TEXEL_RGBA8, 1u, (uint8_t)ICO_TEXFMT_RGBA32};
    for (uint32_t arm = 0; !o->why && arm < 3u; arm++) {
        RhiCommandList cl =
            rd__begin_own_frame(64u * 1024u) ? rhi_begin_commands() : (RhiCommandList){0};
        if (!cl.id) {
            o->why = "no command list";
            break;
        }
        rd__upload_textures(cl);
        if (arm == 0u) {
            upload(cl, up, imgOff, iPitch, img, &is, ML_IMG_W, ML_IMG_H);
            upload(cl, up, sheetOff, sPitch, sheet, &ss, ML_SHEET_W, ML_SHEET_H);
        }
        /* the destination filled again, its pass begun (load) */
        rd__transition(cl, dst, &ds, RHI_STATE_COPY_DST);
        rhi_cmd_copy_buffer_to_texture(cl, up, 0, dPitch, dst, 0, (RhiRect){0, 0, w, h});
        rd__transition(cl, dst, &ds, RHI_STATE_RENDER_TARGET);
        RhiRenderPassDesc p;
        memset(&p, 0, sizeof(p));
        p.color[0].texture = dst;
        p.color[0].load = RHI_LOAD_LOAD;
        p.color[0].store = RHI_STORE_STORE;
        p.colorCount = 1;
        p.width = w;
        p.height = h;
        rhi_cmd_begin_render_pass(cl, &p);
        const RhiViewport vp = {0.0f, 0.0f, (float)w, (float)h, 0.0f, 1.0f};
        rhi_cmd_set_viewport(cl, &vp);
        const RhiRect all = {0, 0, w, h};
        rhi_cmd_set_scissor(cl, &all);
        const float tx = (float)w / (float)c->gsW, ty = (float)h / (float)c->gsH;
        const RdUniform frame =
            rd__frame_group_ex(c->gsW, c->gsH, (float)(2048u - (c->gsW >> 1)),
                               (float)(2048u - (c->gsH >> 1)), 1.0f / 16777216.0f, 1.0f, tx, ty);
        const RhiSampler smp =
            rd__sampler(RD_FILTER_LINEAR, RD_FILTER_LINEAR, RD_WRAP_CLAMP, RD_WRAP_CLAMP);
        const RhiBindGroup gi = rd__tex_group(img, smp);
        const RhiBindGroup gs = rd__tex_group(sheet, smp);
        if (!gi.id || !gs.id || !frame.group.id) {
            o->why = "no bind group";
        }
        for (uint32_t b = 0; !o->why && b < ML_BANDS; b++) {
            const bool sab = sabotage && arm == 1u && b == 0u;
            rhi_cmd_set_vertex_buffer(
                cl, 0, vb, (uint64_t)(6u * (sab ? ML_BANDS : b) * sizeof(IcoSpriteVertex)));
            for (int j = 0; !o->why && j < np[b]; j++) {
                IcoDrawCB cb;
                mlCb(&cb, b, &dp[b][j]);
                RdPipeKeyInt k = dp[b][j].key;
                const int cs = rd__mlean_case(&k, &cb, &imgTex, NULL);
                const int want =
                    kBand[b].sheet ? RD_MLEAN_SHEET2 + (kBand[b].sheet - 2) : RD_MLEAN_TEX;
                if (cs != want || !moduleOf(cs, g_rd.noDual).id) {
                    o->why = "a band's pass refused by the gate";
                    break;
                }
                if (arm == 1u) {
                    k = rd__mlean_twin(&k, cs);
                    o->drawn[cs]++;
                }
                const RhiPipeline pp = rd__get_pipeline(&k);
                if (!pp.id) {
                    o->why = "its pipelines missing";
                    break;
                }
                rd__set_pipeline(cl, pp, &k);
                rd__bind_uniform(cl, 0, frame);
                rd__bind_uniform(cl, 1, rd__draw_group(&cb));
                rhi_cmd_set_bind_group(cl, 2, kBand[b].sheet ? gs : gi);
                rhi_cmd_draw(cl, 6, 0, 1);
            }
        }
        rhi_cmd_end_render_pass(cl);
        rd__transition(cl, dst, &ds, RHI_STATE_COPY_SRC);
        rhi_end_commands(cl);
        rhi_submit(cl);
        rhi_wait_idle();
        if (!o->why &&
            (!rhi_readback_texture(dst, RHI_ASPECT_COLOR, back[arm], backSize, &pitch[arm]) ||
             pitch[arm] < w * 4u || (size_t)pitch[arm] * h > backSize)) {
            o->why = "its readback failed";
        }
    }
    for (uint32_t k = 2u; !o->why && k >= 1u && o->bad < 0; k--) {
        for (uint32_t i = 0; i < w * h; i++) {
            const uint32_t x = i % w, y = i / w;
            const uint8_t *r0 = back[0] + (size_t)y * pitch[0] + x * 4u;
            const uint8_t *rk = back[k] + (size_t)y * pitch[k] + x * 4u;
            if (memcmp(r0, rk, 4) != 0) {
                o->bad = (int)i;
                o->badArm = (int)k;
                o->badCase = ci;
                memcpy(o->want, r0, 4);
                memcpy(o->got, rk, 4);
                break;
            }
        }
    }
    if (!o->why) {
        o->texels += (uint64_t)w * h;
    }
    if (m) {
        rhi_unmap_buffer(up);
    }
    if (vm) {
        rhi_unmap_buffer(vb);
    }
    rhi_wait_idle();
    if (dst.id) {
        rhi_destroy_texture(dst);
    }
    if (img.id) {
        rhi_destroy_texture(img);
    }
    if (sheet.id) {
        rhi_destroy_texture(sheet);
    }
    if (up.id) {
        rhi_destroy_buffer(up);
    }
    if (vb.id) {
        rhi_destroy_buffer(vb);
    }
    for (int k = 0; k < 3; k++) {
        free(back[k]);
    }
}

static bool mlFail(const char *words)
{
    s_ml.test = 2;
    snprintf(s_ml.words, sizeof(s_ml.words), "%s", words);
    stateNote();
    return false;
}

bool rd__mlean_selftest(void)
{
    for (unsigned i = 0; i < ML_PEND; i++) {
        s_ml.q[i].live = false;
    }
    s_ml.nQ = 0;
    if (s_ml.test != 0) {
        return s_ml.test == 1;
    }
    if (!g_rd.inited || !g_rd.hasDevice || !asked()) {
        stateNote();
        return true; /* not asked here: nothing made, nothing to check */
    }
    const bool nd = g_rd.noDual;
    if (!(nd ? g_rd.fsNoDual[RD_FS_SPRITE] : g_rd.fs[RD_FS_SPRITE]).id ||
        !(nd ? g_rd.fsNoDual[RD_FS_FONT_SHEET] : g_rd.fs[RD_FS_FONT_SHEET]).id) {
        return mlFail("not run: no sprite_ps or font_sheet_ps, its references");
    }
    /* its modules made here, after every check that runs before it */
    char missing[64] = "";
    if (!modulesMake(missing, sizeof(missing))) {
        char words[160];
        snprintf(words, sizeof(words), "not run: no %s module in the shader table", missing);
        return mlFail(words);
    }
    /* the record (rd_check_record.h): fixed cases, so the blend's form alone (its references,
       modules and passes); a verdict taken keeps the modules made above, as a test leaves them */
    const char *ckIn = nd ? "two-pass blend" : "dual-source blend";
    char ckWas[120];
    const int ckRec = rd__ckr_front("menu lean", ckIn, ckWas, sizeof(ckWas), NULL, 0);
    if (ckRec == RD_CKR_FAILED) {
        return mlFail(ckWas);
    }
    if (ckRec == RD_CKR_PASSED) {
        s_ml.test = 1;
        snprintf(s_ml.words, sizeof(s_ml.words), "%s", ckWas);
        stateNote();
        return true;
    }
    const bool sabotage = s_ml.env == 2;
    MlOut o;
    memset(&o, 0, sizeof(o));
    o.bad = -1;
    uint32_t at = 0;
    for (uint32_t i = 0; i < 2u && !o.why && o.bad < 0; i++) {
        at = i;
        mlRun(&kCases[i], i, sabotage, &o);
    }
    for (int c = 0; c < RD_MLEAN_COUNT && !o.why && o.bad < 0; c++) {
        if (!o.drawn[c]) {
            o.why = "an entry not drawn: the path did not run";
        }
    }
    char words[240];
    /* no brackets in the words: the tests read them up to the next ')' */
    if (o.why) {
        snprintf(words, sizeof(words), "not run: %s, case %s", o.why, kCases[at].name);
        return mlFail(words);
    }
    if (o.bad >= 0) {
        const uint32_t w = kCases[o.badCase].w;
        snprintf(words, sizeof(words),
                 "failed at texel %d, %u %u, of case %s, %s: %02X%02X%02X%02X for "
                 "%02X%02X%02X%02X%s",
                 o.bad, (uint32_t)o.bad % w, (uint32_t)o.bad / w, kCases[o.badCase].name,
                 o.badArm == 2 ? "the references not steady" : "the entries apart", o.got[0],
                 o.got[1], o.got[2], o.got[3], o.want[0], o.want[1], o.want[2], o.want[3],
                 sabotage ? ", ICO_RD_MENU_LEAN=sabotage" : "");
        rd__ckr_keep("menu lean", ckIn, false, "-");
        return mlFail(words);
    }
    rd__ckr_keep("menu lean", ckIn, true, "-");
    s_ml.test = 1;
    snprintf(s_ml.words, sizeof(s_ml.words),
             "passed: %llu texels the same as sprite_ps's and font_sheet_ps's, 4 entries, at "
             "3040x1440 and 2x",
             (unsigned long long)o.texels);
    stateNote();
    return true;
}
