/* rd_aa0_quads.c: the softening's SCENE into AA0 with the area box's
 * whole-weight 2 x 2 blocks fetched by one bilinear tap each (rd_aa0_quads.h
 * says what, why and how exact). */
#include "rd_aa0_quads.h"

#include "rd_check_kept.h"
#include "rd_a1x_hw.h"    /* rd__a1x_hw_on: the quads are sprite_a1x_ps's alone */
#include "rd_aa0_pairs.h" /* the self-test's off arm: the box by loads (the pairs off) */
#include "rd_aa0_fixed.h" /* the fixed taps off in the self-test's arms */
#include "rd_aa0_rows.h"  /* and the two steps */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_device_rows.h" /* rd__device_value: AA0_QUADS */
#include "rd_replay.h"

static struct {
    int env;   /* -2 not read */
    int asked; /* -1 not read */
    int force; /* -1 none */
    int test;  /* -1 not run, 0 failed, 1 passed */
    bool lost; /* a start after a lost one (ICO_LOSS_ROW), read with asked */
    char words[200];
    bool inSelftest, selfOn, saidDrawn;
    uint32_t selfDrawn;
    uint64_t drawn;
} s_aq = {.env = -2, .asked = -1, .force = -1, .test = -1};

int rd__aa0_quads_env(void)
{
    if (s_aq.env == -2) {
        const char *e = getenv("ICO_RD_AA0_QUADS"); /* the tests' word: no config key */
        s_aq.env = e == NULL || e[0] == '\0'                      ? -1
                   : strcmp(e, "1") == 0 || strcmp(e, "on") == 0  ? 1
                   : strcmp(e, "0") == 0 || strcmp(e, "off") == 0 ? 0
                   : strcmp(e, "sabotage") == 0                   ? 2
                                                                  : -1;
        if (e != NULL && e[0] != '\0' && s_aq.env < 0) {
            rd__log("aa0 quads: ICO_RD_AA0_QUADS=%s is none of 0, 1, sabotage: unset", e);
        }
    }
    return s_aq.env;
}

bool rd__aa0_quads_asked(void)
{
    if (s_aq.asked < 0) {
        const int e = rd__aa0_quads_env();
        const bool row = e < 0 && rd__device_value(RHI_DC_AA0_QUADS) != 0;
        const char *lr = getenv("ICO_LOSS_ROW");
        const bool lost = e < 0 && lr != NULL && strtol(lr, NULL, 10) > 0;
        s_aq.lost = lost;
        s_aq.asked = (e >= 1 || row) && !lost ? 1 : 0;
        const bool bench = !s_aq.asked && e < 0 && !lost && RD_AA0_QUADS_BENCH;
        rd__log("aa0 quads: %s (%s): the softening's SCENE into AA0 above 1x by sprite_a1x_ps "
                "with the area box's whole-weight 2 x 2 blocks fetched by one bilinear tap each "
                "and two rows rounded once, held to the gate (%u level of the box's on every "
                "channel of AA0)",
                s_aq.asked ? "asked, held until its start-up self-test passes"
                : bench    ? "off (its self-test still run for the bench's priced row)"
                           : "off",
                e == 0   ? "ICO_RD_AA0_QUADS=0"
                : e == 1 ? "ICO_RD_AA0_QUADS=1"
                : e == 2 ? "ICO_RD_AA0_QUADS=sabotage"
                : lost   ? "the loss ladder: a start after a lost one"
                : row    ? "the device table's AA0_QUADS"
                         : "the build's default: it priced slower than the pairs on the Adreno 640",
                RD_A0Q_GATE_LEVELS);
    }
    return s_aq.asked != 0;
}

/* the self-test runs where the path is asked, and in a release candidate
 * where nothing turned it off, so the bench can draw it the other way */
static bool aqTestWanted(void)
{
    return rd__aa0_quads_asked() || (RD_AA0_QUADS_BENCH && rd__aa0_quads_env() < 0 && !s_aq.lost);
}

bool rd__aa0_quads_on(void)
{
    if (s_aq.inSelftest) {
        return s_aq.selfOn;
    }
    if (s_aq.force >= 0) {
        return s_aq.force == 1 && s_aq.test == 1;
    }
    return rd__aa0_quads_asked() && s_aq.test == 1;
}

void rd__aa0_quads_force(int v)
{
    s_aq.force = v < 0 ? -1 : (v ? 1 : 0);
}

int rd__aa0_quads_test_state(const char **words)
{
    if (words) {
        *words = s_aq.words[0] ? s_aq.words : "not run";
    }
    return s_aq.test;
}

bool rd__aa0_quads_due(const RdTargetRec *tc, uint32_t tfmt)
{
    if (!tc || tfmt != 0u || !rd__aa0_quads_on() || !rd__a1x_hw_on() ||
        tc != rd__target_rec(rd_target(RD_TARGET_AA0).id)) {
        return false;
    }
    if (s_aq.inSelftest) {
        s_aq.selfDrawn++;
        return true;
    }
    s_aq.drawn++;
    if (!s_aq.saidDrawn) {
        s_aq.saidDrawn = true;
        rd__log("aa0 quads: the softening's SCENE into AA0 (%ux%u) drawn with the box's "
                "whole-weight 2 x 2 blocks by bilinear quads (reported once)",
                tc->tw, tc->th);
    }
    return true;
}

uint64_t rd__aa0_quads_drawn(void)
{
    return s_aq.drawn;
}

/* ------------------------------------------------------------ the self-test
 * A frame of its own at SCENE's and AA0's real sizes: list 0 clears SCENE
 * and draws stripes a quarter of a GS pixel wide (about a texel at the
 * phones' scales), each stripe's colour its own (odd and even values on
 * every channel: the quads' sums of every remainder); then
 * postAaDownsample's first sprite (SCENE's RGBA view, MODULATE, bilinear,
 * clamped, PABE, LERP FIX 128 without the blend) into AA0.  Replayed with
 * the quads off (the pairs off too: the box by loads) and on, AA0 read back
 * whole each time; the on arm's frame has one stripe another colour under
 * ICO_RD_AA0_QUADS=sabotage. */
#define A0P_BANDS 1u

static bool apStripes(RdFrame *f, uint32_t w, uint32_t h, uint32_t band, bool sabotage)
{
    const uint32_t n = w * 4u; /* stripes of 4/16 GS pixel */
    RdScreenVtx *v = calloc((size_t)n * 2u, sizeof(*v));
    if (!v) {
        return false;
    }
    const int32_t ox = 2048 - (int32_t)(w / 2u), oy = 2048 - (int32_t)(h / 2u);
    const int32_t y0 = (oy + (int32_t)(band * h / A0P_BANDS)) * 16;
    const int32_t y1 = (oy + (int32_t)((band + 1u) * h / A0P_BANDS)) * 16;
    for (uint32_t k = 0; k < n; k++) {
        uint8_t rgba[4] = {(uint8_t)(k * 37u + band * 11u), (uint8_t)(k * 91u + band * 53u),
                           (uint8_t)(k * 13u + band * 101u), (uint8_t)(k * 29u + band * 7u)};
        if (sabotage && k == n / 2u) {
            rgba[0] ^= 0x80u; /* the on arm's one stripe another colour */
        }
        for (int e = 0; e < 2; e++) {
            RdScreenVtx *p = &v[k * 2u + (uint32_t)e];
            p->x = ox * 16 + (int32_t)(k + (uint32_t)e) * 4;
            p->y = e ? y1 : y0;
            p->q = 1.0f;
            memcpy(p->rgba, rgba, 4);
        }
    }
    RdCmd *c = rd__st_push(f, 0, RDC_SCREEN);
    if (c) {
        c->b[0] = RD_PRIM_SPRITES;
        c->b[1] = RD_SPACE_FULLFRAME;
        c->u[0] = rd__frame_payload(f, v, (uint32_t)((size_t)n * 2u * sizeof(*v)));
        c->u[1] = n * 2u;
    }
    free(v);
    return c != NULL;
}

static bool apFrame(RdFrame *f, uint32_t scene, uint32_t aa0, uint32_t w, uint32_t h, uint32_t aw,
                    uint32_t ah, bool sabotage)
{
    memset(f, 0, sizeof(*f));
    rd__reset_state_block(&f->startState);
    f->gsW = w;
    f->gsH = h;
    bool ok = rd__st_target(f, 0, scene, w, h);
    RdCmd *c = rd__st_push(f, 0, RDC_CLEAR);
    if (c) {
        c->u[0] = scene;
        c->b[0] = 0x10;
        c->b[1] = 0x20;
        c->b[2] = 0x30;
        c->b[3] = 0x40;
        c->b[4] = 1;
        c->u[1] = 0;
    }
    ok = ok && c && rd__st_push(f, 0, RDC_TEXTURE_OFF) && rd__st_push1(f, 0, RDC_ABE, 0) &&
         rd__st_test(f, 0, RD_TEST_Z_ALWAYS) && rd__st_push1(f, 0, RDC_ZWRITE, RD_ZWRITE_OFF) &&
         rd__st_push1(f, 0, RDC_FBA, 0) && rd__st_push1(f, 0, RDC_SHADE, 0);
    for (uint32_t b = 0; ok && b < A0P_BANDS; b++) {
        ok = apStripes(f, w, h, b, sabotage);
    }
    /* postAaDownsample's first sprite: AA0 without a depth */
    c = ok ? rd__st_push(f, 0, RDC_TARGET) : NULL;
    if (c) {
        c->u[0] = aa0;
        c->u[1] = 0;
        c->u[2] = (aw & 0xFFFF) | ((ah & 0xFFFF) << 16);
        c->b[0] = RD_TARGET_OFFSET;
    }
    const RdTex view = rd_target_texture((RdTarget){scene}, RD_VIEW_RGBA);
    ok = ok && c && view.id && rd__st_push1(f, 0, RDC_PABE, 1);
    c = ok ? rd__st_push(f, 0, RDC_TEXTURE) : NULL;
    if (c) {
        c->u[0] = view.id;
        c->b[0] = RD_TEXFN_MODULATE;
        c->b[1] = RD_TCC_RGBA;
    }
    c = c ? rd__st_push(f, 0, RDC_FILTER) : NULL;
    if (c) {
        c->b[0] = RD_FILTER_LINEAR;
        c->b[1] = RD_FILTER_LINEAR;
    }
    c = c ? rd__st_push(f, 0, RDC_WRAP) : NULL;
    if (c) {
        c->b[0] = RD_WRAP_CLAMP;
        c->b[1] = RD_WRAP_CLAMP;
    }
    c = c ? rd__st_push(f, 0, RDC_BLEND) : NULL;
    if (c) {
        c->b[0] = RD_BLEND_LERP_FIX;
        c->b[1] = 128;
        c->b[2] = 0; /* no ABE */
    }
    if (!ok || !c) {
        return false;
    }
    /* W x 2 AA0 rows of SCENE into W/2 x AA0's rows, UVs from 4/16 as the
       game's (rd_post.c s0) */
    RdScreenVtx v[2];
    memset(v, 0, sizeof(v));
    static const uint8_t kCol[4] = {128, 128, 128, 128};
    const int32_t ox = 2048 - (int32_t)(aw / 2u), oy = 2048 - (int32_t)(ah / 2u);
    for (int k = 0; k < 2; k++) {
        v[k].x = (ox + (k ? (int32_t)aw : 0)) * 16;
        v[k].y = (oy + (k ? (int32_t)ah : 0)) * 16;
        v[k].s = (float)(4 + (k ? (int32_t)(w * 16u) : 0));
        v[k].t = (float)(4 + (k ? (int32_t)(ah * 2u * 16u) : 0));
        v[k].q = 1.0f;
        memcpy(v[k].rgba, kCol, 4);
    }
    c = rd__st_push(f, 0, RDC_SCREEN);
    if (c) {
        c->b[0] = RD_PRIM_SPRITES;
        c->b[1] = RD_SPACE_FULLFRAME;
        c->b[2] = 1; /* UV in 12.4 texels */
        c->u[0] = rd__frame_payload(f, v, (uint32_t)sizeof(v));
        c->u[1] = 2;
    }
    return c != NULL;
}

static bool apRun(const RdFrame *f, RdTargetRec *t, bool on, uint8_t *px, size_t bytes,
                  uint32_t *drawn)
{
    s_aq.inSelftest = true;
    s_aq.selfOn = on;
    s_aq.selfDrawn = 0;
    const bool ok = rd__replay_frame(f, 0, false);
    *drawn = s_aq.selfDrawn;
    s_aq.inSelftest = false;
    s_aq.selfOn = false;
    return ok && rd__read_rhi_texture(t->color, &t->colorState, t->tw, t->th, px, bytes);
}

static bool apFail(const char *words)
{
    s_aq.test = 0;
    snprintf(s_aq.words, sizeof(s_aq.words), "%s", words);
    rd__log("aa0 quads: off for the run (self-test %s): the box by pairs and loads", s_aq.words);
    return false;
}

bool rd__aa0_quads_selftest(void)
{
    if (!g_rd.inited || !g_rd.hasDevice || !aqTestWanted()) {
        return true; /* not asked here, nor a release candidate's bench: nothing to check */
    }
    bool kept;
    if (RD_CHECK_KEPT(&kept, RD_KEPT_P(s_aq.test), RD_KEPT_P(s_aq.words))) {
        return kept; /* this size, drawn under the same state, before in this run */
    }
    const uint32_t scene = rd_target(RD_TARGET_SCENE).id, aa0 = rd_target(RD_TARGET_AA0).id;
    RdTargetRec *t = rd__target_rec(scene);
    RdTargetRec *a = rd__target_rec(aa0);
    if (!t || !a || !t->color.id || !a->color.id || t->format != RHI_FMT_RGBA8_UNORM ||
        a->format != RHI_FMT_RGBA8_UNORM) {
        return apFail("not run: no SCENE or AA0 target");
    }
    if (t->sx == a->sx && t->sy == a->sy) {
        s_aq.test = 0;
        rd__kept_decided(); /* the scales and the checks before it are in its key */
        snprintf(s_aq.words, sizeof(s_aq.words),
                 "not run: SCENE at AA0's scale (no area box to fetch by quads)");
        rd__log("aa0 quads: off for the run (%s)", s_aq.words);
        return true;
    }
    if (!rd__a1x_hw_on()) {
        s_aq.test = 0;
        rd__kept_decided(); /* the scales and the checks before it are in its key */
        snprintf(s_aq.words, sizeof(s_aq.words),
                 "not run: sprite_a1x_ps does not draw the decimation (the quads are its alone)");
        rd__log("aa0 quads: off for the run (%s)", s_aq.words);
        return true;
    }
    static RdFrame f;
    static RdFrame g;
    if (!apFrame(&f, scene, aa0, t->w, t->h, a->w, a->h, false) ||
        !apFrame(&g, scene, aa0, t->w, t->h, a->w, a->h, rd__aa0_quads_env() == 2)) {
        rd__frame_free(&f);
        rd__frame_free(&g);
        return apFail("not run: could not build its frame");
    }
    static uint32_t owed[RD_MAX_TARGETS];
    for (int i = 0; i < RD_MAX_TARGETS; i++) {
        const RdTargetRec *o = &g_rd.targets[i];
        owed[i] = rd__target_live(o) && o->clearPending ? o->color.id : 0u;
    }
    const bool wasBlocked = g_rd.msaaBlocked;
    g_rd.msaaBlocked = true;
    const size_t bytes = (size_t)a->tw * a->th * 4u;
    uint8_t *p0 = malloc(bytes), *p1 = malloc(bytes);
    uint32_t drawn0 = 0, drawn1 = 0;
    rd__aa0_pairs_force(0); /* the off arm: the box by loads */
    rd__aa0_fixed_force(0); /* the fixed taps come first in sprite_a1x_ps: off for both arms */
    /* the two steps' column takes the decimation before the quads
       (rd_a1x_form.c rd__a1x_form_note) once their own check passed, which
       runs before this one (rd_start_checks.h): held off for both arms (rc48:
       "the quads not drawn as asked (0 draws with them on, 0 off)") */
    int rowsWas = -1;
    uint64_t rowsTwo = 0;
    rd__aa0_rows_hold_begin(&rowsWas, &rowsTwo);
    const bool ran = p0 && p1 && apRun(&f, a, false, p0, bytes, &drawn0) &&
                     apRun(&g, a, true, p1, bytes, &drawn1);
    const bool rowsTook = rd__aa0_rows_hold_end(rowsWas, rowsTwo);
    rd__aa0_fixed_force(-1);
    rd__aa0_pairs_force(-1);
    rd__frame_free(&g);
    g_rd.msaaBlocked = wasBlocked;
    rd__frame_free(&f);
    t->clearPending = 1;
    a->clearPending = 1;
    for (int i = 0; i < RD_MAX_TARGETS; i++) {
        RdTargetRec *o = &g_rd.targets[i];
        if (owed[i] && rd__target_live(o) && o->color.id == owed[i]) {
            o->clearPending = 1;
        }
    }
    if (!ran) {
        free(p0);
        free(p1);
        return apFail("not run: a replay or the readback failed");
    }
    size_t differ = 0, wide = 0, first = 0;
    int largest = 0;
    for (size_t k = 0; k < (size_t)a->tw * a->th; k++) {
        int d = 0;
        for (int ch = 0; ch < 4; ch++) {
            const int e = abs((int)p0[k * 4u + (size_t)ch] - (int)p1[k * 4u + (size_t)ch]);
            d = e > d ? e : d;
        }
        differ += d > 0;
        largest = d > largest ? d : largest;
        if (d > (int)RD_A0Q_GATE_LEVELS && wide++ == 0) {
            first = k;
        }
    }
    char words[200];
    if (rowsTook) {
        /* the two steps' column drew an arm's decimation: neither arm is
           the form this check holds to the gate (the tests' ICO_RD_AA0_ROWS=leak) */
        free(p0);
        free(p1);
        return apFail("failed: the decimation drawn in two steps in its arms, not by the quads "
                      "(the two steps not held off for this check)");
    }
    if (wide == 0 && drawn1 >= 1u && drawn0 == 0u) {
        s_aq.test = 1;
        snprintf(s_aq.words, sizeof(s_aq.words),
                 "passed: %zu of %ux%u texels of AA0 differ, the largest by %d", differ, a->tw,
                 a->th, largest);
        rd__log("aa0 quads: %s (self-test %s level; SCENE %ux%u at %.3gx%.3g, the gate %u)",
                rd__aa0_quads_asked() ? "on" : "off by default, the bench's priced row may draw it",
                s_aq.words, t->tw, t->th, (double)t->sx, (double)t->sy, RD_A0Q_GATE_LEVELS);
        free(p0);
        free(p1);
        return true;
    }
    if (wide) {
        const uint8_t *x0 = p0 + first * 4u, *x1 = p1 + first * 4u;
        snprintf(words, sizeof(words),
                 "failed at texel %zu of %ux%u (%zu beyond %u level, the largest by %d): "
                 "%02X%02X%02X%02X for %02X%02X%02X%02X",
                 first, a->tw, a->th, wide, RD_A0Q_GATE_LEVELS, largest, x1[0], x1[1], x1[2], x1[3],
                 x0[0], x0[1], x0[2], x0[3]);
    } else {
        snprintf(words, sizeof(words),
                 "failed: the quads not drawn as asked (%u draws with them on, %u off)", drawn1,
                 drawn0);
    }
    free(p0);
    free(p1);
    return apFail(words);
}
