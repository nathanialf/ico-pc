/* rd_tween_hold.c: the shadow levels held between ticks, a pricing unit off
 * by default (rd_tween.h; rd_price_env.h ICO_RD_TWEEN_SHADOW=hold), and the
 * replay-time decision both tween units share (rd__tween_frame).
 *
 * Why it can be exact.  Within a tick the later pictures draw the same
 * frame as its first one but for the interpolated parts (rd_interp.c):
 * the matched draws' blocks blended at the picture's alpha, the camera
 * blended between the two ticks' views.  The shadow window (list 3: the
 * reset, the volumes into SCENE's stencil, the count, the three levels and
 * the three composites, rd_shadow.c, rd_shadowres.c) is a function of the
 * volumes' vertices and SCENE's depth; where neither changed since the
 * tick's first picture, the levels the first picture drew are the ones a
 * redraw would draw, and the composites reading them draw the same bytes.
 * With the camera still, the volumes of a caster that did not move are the
 * same; a caster that moved keeps the first picture's shadow (a change for
 * the gate).  With the camera moving (hold-any) every shadow lags by the
 * picture's share of a tick.
 *
 * The self-test (rd__tween_hold_selftest, RD_CHECK_TWEEN_HOLD) holds the
 * mechanism to that: a frame of its own (a grey SCENE, a shadow window of
 * three rectangles counted into WORK2 with SCENE's depth, the three level
 * sprites, the three composites under the game's TEST and ALPHA) drawn once
 * in full as a tick's first picture, then held, SCENE read back after each;
 * the hold is on where the two are the same bytes and the composites
 * darkened some texels.  hold-sabotage gives the held levels empty boxes
 * (their composites skipped), so it must fail. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_tween.h"
#include "rd_blind.h" /* the blind test's arms (tweenhold, tweenholdany, v124pic) */
#include "rd_price_env.h"
#include "rd_replay.h"
#include "rd_start_checks.h"
#include "rd_volume_pairs.h" /* the tool's run of its self-test */

/* the list the shadow window is drawn in (rd_tween_price.c's) */
#define TH_LIST 3
#define TH_LEVELS 3

/* why a later picture drew the window (the 10 s clause's order) */
enum {
    TH_WHY_NO_RECORD = 0, /* no record of this tick's first picture (or a replay since) */
    TH_WHY_CAMERA,        /* the camera is not the first picture's */
    TH_WHY_WINDOW,        /* not one window in list 3, or a level written outside it */
    TH_WHY_SELFTEST,      /* the self-test failed or did not run */
    TH_WHY_BLIND,         /* the blind test's arm A */
    TH_WHY_COUNT
};

enum { NOW_NONE = 0, NOW_RECORD, NOW_HELD };

static struct {
    int now;            /* this replay: NOW_* */
    bool recorded;      /* the replay before recorded (finished at the next begin) */
    bool valid;         /* the record stands for tick `tick` */
    uint32_t tick;      /* the frame number of the recording replay */
    uint32_t recReplay; /* its g_rd.replayCounter */
    float cam[32];      /* its camera: the frame's view and projection (RdCamera) */
    bool hasCam;
    int verdict;     /* -1 not run, 0 failed or not run, 1 passed */
    char words[200]; /* the self-test's verdict words */
    bool said, saidRefuse;
    /* the self-test's replays: 0 none, 1 its record, 2 its held picture */
    int test;
    bool testSabotage;
    /* this replay's hold work (the held picture's) */
    uint32_t skippedLevels, resolves;
    /* the block's counts (the 10 s clause) and the run's */
    uint64_t held, firsts, why[TH_WHY_COUNT];
    uint64_t heldRun;
    /* the copy of list 3 a held picture draws */
    RdFrame frame;
    RdCmd *cmds;
    uint32_t cap;
} s_th = {.verdict = -1};

/* the picture rd_interp.c made last (rd__tween_note): the frame it built,
   its number, whether it is its tick's first */
static struct {
    const RdFrame *f;
    uint32_t number;
    bool first;
} s_note;

void rd__tween_note(const RdFrame *f, int firstOfTick)
{
    s_note.f = f;
    s_note.number = f ? f->number : 0u;
    s_note.first = firstOfTick != 0;
}

static int holdMode(void)
{
    const int m = rd__price_tween_shadow();
    return rd__price_tween_is_hold(m) ? m : RD_TWEEN_OFF;
}

static bool isLevel(uint32_t id)
{
    for (int k = 0; k < TH_LEVELS; k++) {
        if (id && id == rd_target((RdTargetId)(RD_TARGET_SHADOW0 + k)).id) {
            return true;
        }
    }
    return false;
}

/* f's shadow windows: one reset in list 3, its strips and resolves there,
 * at least one level drawn there, no level written outside list 3 */
static bool oneWindow(const RdFrame *f)
{
    uint32_t resets = 0, levels = 0;
    RdStateBlock st = f->startState;
    for (int l = rd__first_list((int)f->keep); l < RD_LIST_COUNT; l++) {
        for (uint32_t i = 0; i < f->lists[l].count; i++) {
            const RdCmd *c = &f->lists[l].cmds[i];
            if (rd__apply_state(&st, c) || c->type == RDC_NOP) {
                continue;
            }
            const bool window = c->type == RDC_SHADOW_RESET || c->type == RDC_SHADOW_STRIP ||
                                c->type == RDC_SHADOW_RESOLVE;
            bool writesLevel = false;
            for (int k = 0; k < TH_LEVELS; k++) {
                const uint32_t id = rd_target((RdTargetId)(RD_TARGET_SHADOW0 + k)).id;
                writesLevel = writesLevel || (id && rd__interp_writes(c, &st, id));
            }
            if (l != TH_LIST && (window || writesLevel)) {
                return false;
            }
            resets += c->type == RDC_SHADOW_RESET;
            levels += writesLevel;
        }
    }
    return resets == 1 && levels >= 1;
}

/* a frame's camera: its view and projection as rd_interp.c blended them
 * (s_out.camera: the blended view, the projections' lerp), none without */
static void camOf(const RdFrame *f, float cam[32], bool *has)
{
    *has = f->hasCamera != 0;
    memset(cam, 0, 32 * sizeof(float));
    if (*has) {
        memcpy(cam, f->camera.view, 16 * sizeof(float));
        memcpy(cam + 16, f->camera.proj, 16 * sizeof(float));
    }
}

/* f's camera the recording picture's to the bit (a still view: rd_interp.c
 * camSetup keeps the tick before's view exactly at every alpha) */
static bool sameCam(const RdFrame *f)
{
    float cam[32];
    bool has;
    camOf(f, cam, &has);
    return has && s_th.hasCam && memcmp(cam, s_th.cam, sizeof(cam)) == 0;
}

/* the frame a held picture draws: f with list 3's reset and strips RDC_NOP */
static const RdFrame *heldFrame(const RdFrame *f)
{
    const uint32_t n = f->lists[TH_LIST].count;
    if (n > s_th.cap) {
        RdCmd *g = realloc(s_th.cmds, (size_t)n * sizeof(RdCmd));
        if (!g) {
            return NULL;
        }
        s_th.cmds = g;
        s_th.cap = n;
    }
    s_th.frame = *f;
    if (n) {
        memcpy(s_th.cmds, f->lists[TH_LIST].cmds, (size_t)n * sizeof(RdCmd));
    }
    for (uint32_t i = 0; i < n; i++) {
        RdCmd *c = &s_th.cmds[i];
        if (c->type == RDC_SHADOW_RESET || c->type == RDC_SHADOW_STRIP) {
            c->type = RDC_NOP; /* every other field kept, as rd_vis.c's skipped draws */
        }
    }
    s_th.frame.lists[TH_LIST].cmds = s_th.cmds;
    s_th.frame.lists[TH_LIST].cap = n;
    return &s_th.frame;
}

static void forget(void)
{
    s_th.valid = false;
    s_th.recorded = false;
    rd__shadow_box_hold_forget();
}

static void refuse(int why, const RdFrame *f)
{
    s_th.why[why]++;
    if (!s_th.saidRefuse && why != TH_WHY_BLIND) {
        s_th.saidRefuse = true;
        static const char *const kWords[TH_WHY_COUNT] = {
            "no record of the tick's first picture (or another replay since it)",
            "the camera moved since the tick's first picture",
            "not one shadow window in list 3, or a level written outside it",
            "its self-test did not pass",
            "the blind test's arm A",
        };
        rd__log("tween hold: frame %u's picture between ticks drew its shadow window: %s "
                "(the first such picture; the 10 s clause counts every reason)",
                f->number, kWords[why]);
    }
}

/* the hold's mode at this replay: the blind test's arm over the switch
 * (rd_blind.h: taken at the tick's first picture, never between ticks) */
static int modeNow(bool *blindOff)
{
    *blindOff = false;
    const int arm = rd__blind_tween();
    if (arm == 0) {
        *blindOff = true;
        return RD_TWEEN_OFF;
    }
    if (arm > 0) {
        return arm; /* RD_TWEEN_SHADOW_HOLD or _HOLD_ANY */
    }
    return holdMode();
}

const RdFrame *rd__tween_frame(const RdFrame *f, int keep, bool present)
{
    /* the replay before: its record stands once it noted a level */
    if (s_th.now == NOW_RECORD) {
        s_th.valid = s_th.recorded && rd__shadow_box_hold_count() > 0;
    }
    s_th.now = NOW_NONE;
    s_th.recorded = false;
    s_th.skippedLevels = s_th.resolves = 0;
    if (!f) {
        return f;
    }
    if (s_th.test == 1 || s_th.test == 2) {
        /* the self-test's own replays (present false) */
        if (s_th.test == 1) {
            rd__shadow_box_hold_forget();
            s_th.now = NOW_RECORD;
            s_th.recorded = true;
            s_th.recReplay = g_rd.replayCounter;
            return f;
        }
        const RdFrame *h = s_th.valid ? heldFrame(f) : NULL;
        if (h) {
            s_th.now = NOW_HELD;
        }
        return h ? h : f;
    }
    /* a picture rd_interp.c made for this replay (rd__tween_note), and
       whether it is its tick's first; every other replay (a keep frame, a
       self-test's, the bench's) is not one */
    const bool picture = s_note.f == f && s_note.number == f->number;
    const bool first = picture && s_note.first;
    s_note.f = NULL;
    /* the blind test's arms (rd_blind.h): the replay tool's test words set
       before each picture, as the window's thread would; taken at a tick's
       first picture and at a replay that is neither a picture between ticks
       nor a keep frame's, so a flip never lands between ticks */
    if (picture) {
        rd__blind_tool_step();
    }
    if (first || (!picture && !keep)) {
        rd__blind_latch(f->number);
    } else if (picture) {
        rd__blind_deferred(f->number);
    }
    (void)present; /* the replay tool draws its pictures without a present */
    const RdFrame *in = f;
    f = rd__tween_warp_frame(f, keep, picture, first); /* the stub (rd_tween_warp.c) */
    bool blindOff = false;
    const int mode = modeNow(&blindOff);
    if (f != in || !picture || keep || (mode == RD_TWEEN_OFF && !blindOff)) {
        forget(); /* this replay may draw the levels: no record stands after it */
        return f;
    }
    if (first) {
        forget();
        s_th.firsts++;
        if (!oneWindow(f)) {
            return f;
        }
        s_th.now = NOW_RECORD;
        s_th.recorded = true;
        s_th.tick = f->number;
        s_th.recReplay = g_rd.replayCounter;
        camOf(f, s_th.cam, &s_th.hasCam);
        return f;
    }
    int why = -1;
    if (blindOff) {
        why = TH_WHY_BLIND;
    } else if (s_th.verdict != 1) {
        why = TH_WHY_SELFTEST;
    } else if (!s_th.valid || s_th.tick != f->number) {
        why = TH_WHY_NO_RECORD;
    } else if (mode != RD_TWEEN_SHADOW_HOLD_ANY && !sameCam(f)) {
        why = TH_WHY_CAMERA;
    } else if (!oneWindow(f)) {
        why = TH_WHY_WINDOW;
    }
    const RdFrame *h = why < 0 ? heldFrame(f) : NULL;
    if (!h) {
        if (why >= 0) {
            refuse(why, f);
        }
        forget(); /* drawn: the levels are this picture's now */
        return f;
    }
    s_th.now = NOW_HELD;
    s_th.held++;
    s_th.heldRun++;
    g_rdPerf.tweenPrice |= (uint8_t)RD_TWEEN_TOOK_HOLD;
    if (!s_th.said) {
        s_th.said = true;
        rd__log("tween hold: frame %u's picture between ticks drew the shadow levels of the "
                "tick's first picture (replay %u): list 3's reset and volumes not drawn, the "
                "count and the level sprites skipped at the replay, the composites drawn as "
                "ever%s (%sICO_RD_TWEEN_SHADOW=%s; reported once)",
                f->number, s_th.recReplay,
                mode == RD_TWEEN_SHADOW_HOLD_ANY ? ", the camera moving or not"
                                                 : ", the camera the first picture's",
                rd__blind_tween() > 0 ? "the blind test's arm B, as " : "",
                mode == RD_TWEEN_SHADOW_HOLD_ANY   ? "hold-any"
                : mode == RD_TWEEN_SHADOW_HOLD_SAB ? "hold-sabotage"
                                                   : "hold");
    }
    return h;
}

void rd__tween_list(struct Replay *r, int l)
{
    (void)l; /* rd_hold.c calls it at list 11 (RD_HOLD_LIST) alone */
    rd__tween_warp_list(r);
}

bool rd__tween_hold_now(void)
{
    return s_th.now == NOW_HELD;
}

bool rd__tween_hold_recording(void)
{
    return s_th.now == NOW_RECORD;
}

bool rd__tween_hold_resolve(struct Replay *r)
{
    if (s_th.now != NOW_HELD) {
        return false;
    }
    r->writeSerial++; /* as the count's draw moved it */
    s_th.resolves++;
    return true;
}

bool rd__tween_hold_skip(struct Replay *r)
{
    if (s_th.now != NOW_HELD || !isLevel(r->st.color)) {
        return false;
    }
    rd__replay_flush_run(r); /* the run's draws keep their place */
    r->writeSerial++;        /* as a drawn level's may */
    const bool sabotage =
        s_th.test == 2 ? s_th.testSabotage : holdMode() == RD_TWEEN_SHADOW_HOLD_SAB;
    (void)rd__shadow_box_hold_level(r->st.color, sabotage);
    s_th.skippedLevels++;
    return true;
}

uint32_t rd__tween_hold_fine_replay(void)
{
    return s_th.now == NOW_HELD ? s_th.recReplay : 0u;
}

/* ------------------------------------------------------------ the self-test */

static bool stSprite(RdFrame *f, int32_t x0, int32_t y0, int32_t x1, int32_t y1, float u0, float v0,
                     float u1, float v1, const uint8_t rgba[4])
{
    RdScreenVtx v[2];
    memset(v, 0, sizeof(v));
    v[0].x = x0;
    v[0].y = y0;
    v[1].x = x1;
    v[1].y = y1;
    v[0].s = u0;
    v[0].t = v0;
    v[1].s = u1;
    v[1].t = v1;
    v[0].q = v[1].q = 1.0f;
    memcpy(v[0].rgba, rgba, 4);
    memcpy(v[1].rgba, rgba, 4);
    RdCmd *c = rd__st_push(f, TH_LIST, RDC_SCREEN);
    if (c) {
        c->b[0] = RD_PRIM_SPRITES;
        c->b[1] = RD_SPACE_WORLD; /* Shadow.c's sprites */
        c->b[2] = 1;              /* UV in 12.4 texels */
        c->u[0] = rd__frame_payload(f, v, (uint32_t)sizeof(v));
        c->u[1] = 2;
    }
    return c != NULL;
}

static bool stTarget(RdFrame *f, uint32_t color, uint32_t depth, uint32_t w, uint32_t h,
                     bool offset)
{
    RdCmd *c = rd__st_push(f, TH_LIST, RDC_TARGET);
    if (c) {
        c->u[0] = color;
        c->u[1] = depth;
        c->u[2] = (w & 0xFFFF) | ((h & 0xFFFF) << 16);
        c->b[0] = offset ? RD_TARGET_OFFSET : 0;
    }
    return c != NULL;
}

static bool stTexture(RdFrame *f, uint32_t target)
{
    const RdTex t = rd_target_texture((RdTarget){target}, RD_VIEW_RGBA);
    RdCmd *c = t.id ? rd__st_push(f, TH_LIST, RDC_TEXTURE) : NULL;
    if (c) {
        c->u[0] = t.id;
        c->b[0] = RD_TEXFN_MODULATE;
        c->b[1] = RD_TCC_RGBA;
    }
    RdCmd *fl = c ? rd__st_push(f, TH_LIST, RDC_FILTER) : NULL;
    if (fl) {
        fl->b[0] = RD_FILTER_LINEAR;
        fl->b[1] = RD_FILTER_LINEAR;
    }
    return fl != NULL;
}

/* 12.4 GS coordinates of a w x h frame's pixel edge (XYOFFSET 2048 - w / 2) */
static int32_t gx(uint32_t w, uint32_t px16)
{
    return (2048 - (int32_t)(w / 2)) * 16 + (int32_t)px16;
}

/* the frame: Shadow.c's window as the gate's fixture draws it (list 3) */
static bool buildFrame(RdFrame *f, uint32_t scene, uint32_t count, uint32_t w, uint32_t h,
                       const uint32_t lv[TH_LEVELS], const uint32_t lw[TH_LEVELS],
                       const uint32_t lh[TH_LEVELS])
{
    static const uint8_t kGrey[4] = {176, 160, 144, 0x40}, kLevel[4] = {128, 128, 128, 0x80};
    memset(f, 0, sizeof(*f));
    rd__reset_state_block(&f->startState);
    f->gsW = w;
    f->gsH = h;
    const uint8_t step = (uint8_t)(rd__shadow_disc_step() == 8 ? 8 : 0);
    /* SCENE grey, untextured, no blend, its alpha under 0x80 (DATE passes) */
    bool ok = stTarget(f, scene, scene, w, h, true) && rd__st_push(f, TH_LIST, RDC_TEXTURE_OFF) &&
              rd__st_push1(f, TH_LIST, RDC_ABE, 0) &&
              rd__st_push1(f, TH_LIST, RDC_ZWRITE, RD_ZWRITE_OFF) &&
              rd__st_test(f, TH_LIST, RD_TEST_Z_ALWAYS) &&
              stSprite(f, gx(w, 0), gx(h, 0), gx(w, w * 16u), gx(h, h * 16u), 0, 0, 0, 0, kGrey);
    /* the count: WORK2 (scene-sized) with SCENE's depth, three rectangles
     * counted once each (one overlap counted twice) */
    RdCmd *rc = ok && stTarget(f, count, scene, w, h, false)
                    ? rd__st_push(f, TH_LIST, RDC_SHADOW_RESET)
                    : NULL;
    if (rc) {
        rc->b[0] = step;
    }
    static const uint32_t kRect[3][4] = {
        {1, 1, 5, 3}, {3, 2, 7, 6}, {9, 4, 15, 7}}; /* sixteenths of the frame */
    RdScreenVtx v[18];
    memset(v, 0, sizeof(v));
    for (int r = 0; r < 3; r++) {
        const int32_t x0 = gx(w, kRect[r][0] * w), y0 = gx(h, kRect[r][1] * h),
                      x1 = gx(w, kRect[r][2] * w + 7u), y1 = gx(h, kRect[r][3] * h + 5u);
        const int32_t xs[6] = {x0, x1, x0, x0, x1, x1}, ys[6] = {y0, y0, y1, y1, y0, y1};
        for (int i = 0; i < 6; i++) {
            v[r * 6 + i].x = xs[i];
            v[r * 6 + i].y = ys[i];
            v[r * 6 + i].q = 1.0f;
        }
    }
    const uint32_t off = rd__frame_payload(f, v, (uint32_t)sizeof(v));
    RdCmd *c = rc ? rd__st_push(f, TH_LIST, RDC_SHADOW_STRIP) : NULL;
    if (c) {
        c->b[0] = RD_SHADOW_TRIS;
        c->u[0] = 18; /* every face an increment */
        c->u[1] = off;
        c->u[2] = (uint32_t)sizeof(v);
        c->u[3] = 0;
    }
    RdCmd *rv = c ? rd__st_push(f, TH_LIST, RDC_SHADOW_RESOLVE) : NULL;
    if (rv) {
        rv->b[0] = step;
    }
    ok = rv != NULL && rd__st_push1(f, TH_LIST, RDC_COLCLAMP, 1) &&
         rd__st_push1(f, TH_LIST, RDC_FBA, 0) && rd__st_test(f, TH_LIST, RD_TEST_Z_ALWAYS);
    /* the levels: each a 2:1 sprite over the whole level from its source */
    uint32_t src = count, sw = w, sh = h;
    for (int k = 0; k < TH_LEVELS && ok; k++) {
        ok = stTarget(f, lv[k], 0, lw[k], lh[k], false) && stTexture(f, src) &&
             rd__st_push1(f, TH_LIST, RDC_ABE, 0) &&
             stSprite(f, gx(lw[k], 0) - 4, gx(lh[k], 0) - 4, gx(lw[k], lw[k] * 16u) - 4,
                      gx(lh[k], lh[k] * 16u) - 4, 4.0f, 4.0f, (float)(sw * 16u + 4u),
                      (float)(2u * lh[k] * 16u + 4u), kLevel);
        src = lv[k];
        sw = lw[k];
        sh = lh[k];
    }
    (void)sh;
    /* the composites: SCENE, ALPHA 4 (FIX 0), TEST ATE GREATER 0 AFAIL KEEP
     * with DATE, the game's alphas 120, 80, 40 */
    ok = ok && stTarget(f, scene, scene, w, h, true);
    RdCmd *a = ok ? rd__st_push(f, TH_LIST, RDC_ALPHA) : NULL;
    if (a) {
        a->b[0] = 4;
        a->b[1] = 0;
    }
    ok = a != NULL && rd__st_test(f, TH_LIST, 0x3400Du);
    static const uint8_t kAlpha[TH_LEVELS] = {40, 80, 120};
    for (int k = TH_LEVELS - 1; k >= 0 && ok; k--) {
        const uint8_t rgba[4] = {0, 0, 0, kAlpha[k]};
        const uint32_t vRows = h >> (k + 1); /* the level's rows the frame covers */
        ok = stTexture(f, lv[k]) && rd__st_push1(f, TH_LIST, RDC_ABE, 1) &&
             stSprite(f, gx(w, 0), gx(h, 0), gx(w, w * 16u), gx(h, h * 16u), 4.0f, 4.0f,
                      (float)(lw[k] * 16u + 4u), (float)(vRows * 16u + 4u), rgba);
    }
    return ok && rd__st_push1(f, TH_LIST, RDC_ZWRITE, RD_ZWRITE_OFF);
}

static bool asked(void)
{
#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
    return true; /* a release candidate: the blind test's row can take it */
#else
    return holdMode() != RD_TWEEN_OFF || rd__blind_tool_wants_tween();
#endif
}

bool rd__tween_hold_selftest(void)
{
    s_th.words[0] = '\0';
    if (!g_rd.inited || !g_rd.hasDevice || !asked()) {
        return true; /* not asked: nothing to check */
    }
    s_th.verdict = 0;
    const uint32_t scene = rd_target(RD_TARGET_SCENE).id, count = rd_target(RD_TARGET_WORK2).id;
    RdTargetRec *t = scene ? rd__target_rec(scene) : NULL;
    const RdTargetRec *tw = count ? rd__target_rec(count) : NULL;
    uint32_t lv[TH_LEVELS], lw[TH_LEVELS], lh[TH_LEVELS];
    bool levelsOk = true;
    for (int k = 0; k < TH_LEVELS; k++) {
        lv[k] = rd_target((RdTargetId)(RD_TARGET_SHADOW0 + k)).id;
        const RdTargetRec *l = lv[k] ? rd__target_rec(lv[k]) : NULL;
        lw[k] = l ? l->w : 0;
        lh[k] = l ? l->h : 0;
        levelsOk = levelsOk && l && l->color.id && lw[k] >= 4u && lh[k] >= 4u;
    }
    const char *err = NULL;
    if (!t || !t->withDepth || !t->color.id || t->format != RHI_FMT_RGBA8_UNORM || !tw ||
        tw->w != t->w || tw->h != t->h || !levelsOk || t->w < 64u || t->h < 64u) {
        err = "no SCENE, scene-sized WORK2 and the three levels to run it on";
    }
    static uint32_t owed[RD_MAX_TARGETS];
    for (int i = 0; i < RD_MAX_TARGETS; i++) {
        const RdTargetRec *o = &g_rd.targets[i];
        owed[i] = o->live && o->clearPending ? o->color.id : 0u;
    }
    const size_t texels = t ? (size_t)t->tw * t->th : 0u, size = texels * 4u;
    uint8_t *px[2] = {err ? NULL : malloc(size), err ? NULL : malloc(size)};
    if (!err && (!px[0] || !px[1])) {
        err = "no memory for its readbacks";
    }
    const bool wasBlocked = g_rd.msaaBlocked;
    g_rd.msaaBlocked = true;
    uint32_t skipped = 0, resolves = 0, noted = 0;
    static RdFrame f;
    memset(&f, 0, sizeof(f));
    if (!err && !buildFrame(&f, scene, count, t->w, t->h, lv, lw, lh)) {
        err = "could not build its frame";
    }
    s_th.testSabotage = holdMode() == RD_TWEEN_SHADOW_HOLD_SAB;
    for (int arm = 0; arm < 2 && !err; arm++) {
        uint32_t rw = 0, rh = 0;
        t->clearPending = 1; /* each replay from SCENE's clear */
        s_th.test = arm + 1;
        const bool done = rd__replay_frame(&f, 0, false);
        if (arm == 0) {
            noted = rd__shadow_box_hold_count();
        } else {
            skipped = s_th.skippedLevels;
            resolves = s_th.resolves;
        }
        s_th.test = 0;
        if (!done || !rd__read_target(rd_target(RD_TARGET_SCENE), px[arm], size, &rw, &rh) ||
            (size_t)rw * rh != texels) {
            err = "replay or readback error";
        } else if (arm == 0) {
            /* the record stands for the held arm (the next begin finishes it) */
            s_th.recorded = true;
            s_th.now = NOW_RECORD;
        }
    }
    s_th.test = 0;
    s_th.now = NOW_NONE;
    forget();
    rd__frame_free(&f);
    g_rd.msaaBlocked = wasBlocked;
    rd__shadow_count_forget(); /* the count's target was WORK2 with SCENE's depth */
    if (t) {
        t->clearPending = 1; /* the next replay starts SCENE from its clear */
    }
    for (int i = 0; i < RD_MAX_TARGETS; i++) {
        RdTargetRec *o = &g_rd.targets[i];
        if (owed[i] && o->live && o->color.id == owed[i]) {
            o->clearPending = 1;
        }
    }
    size_t nd = 0, first = 0, dark = 0;
    if (!err) {
        for (size_t i = 0; i < texels; i++) {
            if (memcmp(&px[0][i * 4u], &px[1][i * 4u], 4) != 0 && !nd++) {
                first = i;
            }
            dark += px[0][i * 4u] < 176u; /* darkened by a composite */
        }
    }
    if (err) {
        snprintf(s_th.words, sizeof(s_th.words), "not run: %s", err);
    } else if (noted == 0 || skipped == 0 || resolves == 0) {
        snprintf(s_th.words, sizeof(s_th.words),
                 "failed: the path did not run (%u levels noted, %u skipped, %u counts held)",
                 noted, skipped, resolves);
    } else if (nd) {
        snprintf(s_th.words, sizeof(s_th.words),
                 "failed: the held picture differs at %zu of %zu texels, the first (%zu,%zu)%s", nd,
                 texels, first % t->tw, first / t->tw,
                 s_th.testSabotage ? " (ICO_RD_TWEEN_SHADOW=hold-sabotage)" : "");
    } else if (dark == 0) {
        snprintf(s_th.words, sizeof(s_th.words),
                 "not run: the composites darkened nothing (the window drew no shadow)");
    } else {
        s_th.verdict = 1;
        snprintf(s_th.words, sizeof(s_th.words),
                 "passed: the held picture the same bytes over %ux%u texels, %zu darkened, %u "
                 "levels held, the count not drawn",
                 t->tw, t->th, dark, skipped);
    }
    free(px[0]);
    free(px[1]);
    rd__log("tween hold: self-test %s; the hold %s", s_th.words,
            s_th.verdict == 1 ? "may act where the switch asks" : "refused for the run");
    return s_th.verdict == 1;
}

/* ------------------------------------------------------------ the lines */

void rd__tween_block_text(char *out, size_t size)
{
    out[0] = '\0';
    char warp[256];
    size_t wat = 0;
    warp[0] = '\0';
    rd__tween_warp_text(warp, sizeof(warp), &wat);
    const uint64_t refused = s_th.why[TH_WHY_NO_RECORD] + s_th.why[TH_WHY_CAMERA] +
                             s_th.why[TH_WHY_WINDOW] + s_th.why[TH_WHY_SELFTEST] +
                             s_th.why[TH_WHY_BLIND];
    if (s_th.held + refused + s_th.firsts > 0) {
        snprintf(out, size,
                 "; tween hold: %llu pictures between ticks with the tick's shadow levels, %llu "
                 "drew the window (no record %llu, camera %llu, window %llu, self-test %llu, "
                 "blind arm A %llu), %llu first pictures; self-test %s%s",
                 (unsigned long long)s_th.held, (unsigned long long)refused,
                 (unsigned long long)s_th.why[TH_WHY_NO_RECORD],
                 (unsigned long long)s_th.why[TH_WHY_CAMERA],
                 (unsigned long long)s_th.why[TH_WHY_WINDOW],
                 (unsigned long long)s_th.why[TH_WHY_SELFTEST],
                 (unsigned long long)s_th.why[TH_WHY_BLIND], (unsigned long long)s_th.firsts,
                 s_th.verdict == 1 ? "passed" : (s_th.verdict == 0 ? "failed" : "not run"), warp);
    } else if (warp[0]) {
        snprintf(out, size, "%s", warp);
    }
    s_th.held = s_th.firsts = 0;
    memset(s_th.why, 0, sizeof(s_th.why));
}

/* the replay tool's words, any build (rd_price_env.h; the blind test's,
 * rd_blind.h, with the shared side quads' self-test where ICO_RD_VOLUME_PAIRS
 * or those words ask for a form: the tool runs no start-up checks) */
void rd__tween_tool_env(void)
{
    rd__price_tween_set(rd__price_tween_shadow_of(getenv("ICO_RD_TWEEN_SHADOW")),
                        rd__price_tween_warp_of(getenv("ICO_RD_TWEEN_WARP")));
    rd__blind_tool_env();
    if (holdMode() != RD_TWEEN_OFF || rd__blind_tool_wants_tween()) {
        (void)rd__tween_hold_selftest();
    }
    const char *vp = getenv("ICO_RD_VOLUME_PAIRS");
    if ((vp && vp[0] && vp[0] != '0') || rd__blind_tool_wants_pairs()) {
        (void)rd__volume_pairs_selftest();
    }
}

#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
/* the blind test's row tweenhold (rd_blind.h): the arm into the word
   rd_blind.c keeps, taken at the next tick's first picture */
void rd_tween_hold_blind_set(int arm)
{
    rd__blind_row_set(RD_BLIND_ROW_TWEENHOLD, arm);
}
#endif
