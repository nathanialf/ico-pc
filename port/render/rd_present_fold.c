/* rd_present_fold.c: the present fold (rd_present_fold.h; docs/port/RENDER_POST.md
 * "The present fold").  The plan's side is rd_present_scene.c planPair (the
 * debt's fold words), the present's rd_present.c rd__present_record, the
 * shader blit_straight.hlsl blit_fold_ps. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_present_fold.h"
#include "rd_crack_end.h"
#include "rd_fold_float.h"
#include "rd_present_scene.h" /* rd__present_scene_fs: the fold's body */
#include "shader_consts.h"

/* the build's default: off (the Adreno 640 priced it at nothing in play and
 * about 1 ms worse paused while its read of SCENE carries the reduction's
 * integer arithmetic; the bench rows and the tests-only switch turn it on) */
#define RD_PRESENT_FOLD_DEFAULT 0

/* the self-test: 0 not run, 1 passed, 2 refused (off for the session) */
static struct {
    int state;
    bool asked;
    RdFoldTestIn in, passed;
    char text[640];
} s_test;

/* the window's counts (the 10 s line) */
static struct {
    uint32_t taken, presents;
    char first[96];
} s_win;

static int s_force = -1; /* the bench's (rd__present_fold_force) */

void rd__present_fold_force(int mode)
{
    s_force = mode < 0 ? -1 : (mode != 0);
}

int rd__present_fold_mode(void)
{
    static int mode = -1;
    if (mode < 0) {
        const char *e = getenv("ICO_RD_PRESENT_FOLD");
        const bool set = e && ((e[0] == '0' || e[0] == '1') && e[1] == '\0');
        const bool sab = e && strcmp(e, "sabotage") == 0;
        mode = sab ? 2 : set ? e[0] - '0' : RD_PRESENT_FOLD_DEFAULT;
        rd__log("present fold: %s%s: where only the present reads DISPLAY and the present is one "
                "DISPLAY texel a pixel, the reduction's pass on DISPLAY is not begun and the "
                "present draws DISPLAY's texels from SCENE (the strips at the reduction's own U), "
                "behind its self-test (docs/port/RENDER_POST.md)",
                mode == 2   ? "sabotage"
                : mode == 1 ? "on"
                            : "off",
                sab || set                ? " (ICO_RD_PRESENT_FOLD)"
                : RD_PRESENT_FOLD_DEFAULT ? " (the release candidate's default)"
                                          : " (the release's default)");
    }
    if (s_force >= 0) {
        return s_force == 0 ? 0 : mode == 2 ? 2 : 1;
    }
    return mode;
}

bool rd__present_fold_wanted(void)
{
    return rd__present_fold_mode() != 0 && s_test.state != 2;
}

/* the self-test's verdict holds for the same sizes, strips and offsets */
static bool sameTest(const RdFoldTestIn *a, const RdFoldTestIn *b)
{
    return a->dispW == b->dispW && a->dispH == b->dispH && a->sceneW == b->sceneW &&
           a->sceneH == b->sceneH && a->dx == b->dx && a->dy == b->dy && a->strips == b->strips &&
           memcmp(&a->st, &b->st, sizeof(a->st)) == 0;
}

bool rd__present_fold_ready(const RdFoldTestIn *in)
{
    return s_test.state == 1 && sameTest(in, &s_test.passed);
}

void rd__present_fold_ask(const RdFoldTestIn *in)
{
    if (s_test.state == 2 || s_test.asked) {
        return;
    }
    s_test.asked = true;
    s_test.in = *in;
}

const char *rd__present_fold_test_text(void)
{
    return s_test.state == 1   ? "passed"
           : s_test.state == 2 ? s_test.text
           : s_test.asked      ? "asked, not run yet"
                               : "not run";
}

int rd__present_fold_test_state(void)
{
    return s_test.state;
}

void rd__present_fold_due(void)
{
    rd__crack_end_due(); /* the crack fill at the end's self-test, once (rd_crack_end.h) */
    if (!s_test.asked) {
        return;
    }
    s_test.asked = false;
    char why[sizeof(s_test.text)] = "";
    const bool ok =
        rd__present_fold_selftest(&s_test.in, rd__present_fold_mode() == 2, why, sizeof(why));
    if (ok) {
        s_test.state = 1;
        s_test.passed = s_test.in;
        rd__log("present fold: self-test passed (DISPLAY %ux%u, SCENE %ux%u, offset (%d, %d), "
                "strips %s: U %.9g and %.9g, columns below %u and from %u): %s",
                s_test.in.dispW, s_test.in.dispH, s_test.in.sceneW, s_test.in.sceneH, s_test.in.dx,
                s_test.in.dy, s_test.in.strips ? "on" : "off", (double)s_test.in.st.u[0],
                (double)s_test.in.st.u[1], s_test.in.st.lcols, s_test.in.st.rfirst, why);
        return;
    }
    s_test.state = 2;
    snprintf(s_test.text, sizeof(s_test.text), "its self-test refused: %s", why);
    rd__log("present fold: off for this session: the self-test refused (DISPLAY %ux%u, SCENE "
            "%ux%u, U %.9g and %.9g): %s",
            s_test.in.dispW, s_test.in.dispH, s_test.in.sceneW, s_test.in.sceneH,
            (double)s_test.in.st.u[0], (double)s_test.in.st.u[1], why);
}

/* ------------------------------------------------------------- the strips */

float rd__present_fold_norm_u(float u, const RdTargetRec *sc)
{
    /* fillDrawCB (rd_replay.c): g_tex.z sx / tw and g_scale.z ox / tw for
     * a Full pixel target (texCropOf), else 1 / the GS width and 0; the
     * product and the difference as two roundings (two statements: no
     * contraction into one fused step) */
    if (sc->ox > 0.0f) {
        const float z = sc->sx / (float)sc->tw, o = sc->ox / (float)sc->tw;
        const volatile float a = u * z;
        return a - o;
    }
    const volatile float a = u * (1.0f / (float)sc->w);
    return a - 0.0f;
}

bool rd__present_fold_strips(const RdStateBlock *st, const RdFrame *f, const RdCmd *tc,
                             const RdTargetRec *d, const RdTargetRec *sc, RdFoldStrips *out,
                             RdScreenVtx strip[2][2])
{
    out->u[0] = out->u[1] = 0.0f;
    out->lcols = 0u;
    out->rfirst = 0xFFFFu;
    if (tc->u[1] > f->payloadSize || f->payloadSize - tc->u[1] < sizeof(RdPostRec)) {
        return false;
    }
    RdPostRec p, rec[2];
    memcpy(&p, f->payload + tc->u[1], sizeof(p));
    const int32_t gsW = (int32_t)st->gsW;
    if (p.lutOffset == ~0u || !rd__blur_border_strips(&p, p.uv, gsW, rec) ||
        p.lutOffset > f->payloadSize || f->payloadSize - p.lutOffset < 4u * sizeof(RdScreenVtx)) {
        return false; /* drawStrips draws nothing, or not the hardware sprite */
    }
    RdScreenVtx v[4], sv[8];
    memcpy(v, f->payload + p.lutOffset, sizeof(v));
    rd__blur_border_verts(v, gsW, sv);
    /* rd__blur_screen_fallback's pair: the mirrored one with the mirror on */
    const int m = rd__mirror_on() ? 2 : 0;
    for (int k = 0; k < 2; k++) {
        strip[k][0] = sv[4 * k + m];
        strip[k][1] = sv[4 * k + m + 1];
        rd__blur_snap_verts(st, strip[k]);
        if (strip[k][0].s != strip[k][1].s) {
            return false;
        }
        /* convVtx's uvFixed U (no UV offset: the form's), which snapAxis
         * leaves (its dudp 0), then gs_uv_norm */
        out->u[k] = rd__present_fold_norm_u(strip[k][0].s * (1.0f / 16.0f), sc);
    }
    /* DISPLAY's columns under each strip: texel x's centre at GS coordinate
     * origin + 16 (x + ox) / sx (rd__present_scene_axis), covered where it
     * lies in [ceil16(xa), ceil16(xb)) (the rasteriser's top-left rule) */
    const int64_t o = 16 * (2048 - (gsW >> 1));
    const double hiL = (double)(o + 32), loR = (double)(o + 16 * (gsW - 2));
    uint32_t l = 0u, r = d->tw;
    for (uint32_t x = 0; x < d->tw; x++) {
        const double g16 = (double)o + 16.0 * ((double)x + (double)d->ox) / (double)d->sx;
        if (g16 < hiL) {
            l = x + 1u;
        }
        if (g16 >= loR && r == d->tw) {
            r = x;
        }
    }
    if (l == 0u || r >= d->tw || l > r || r > 0xFFFFu) {
        return false;
    }
    out->lcols = l;
    out->rfirst = r;
    return true;
}

void rd__present_fold_cb(struct IcoDrawCB *cb, const RdFoldStrips *s)
{
    cb->scale[2] = s->u[0];
    cb->scale[3] = s->u[1];
    cb->aux1[2] = (s->lcols & 0xFFFFu) | ((s->rfirst & 0xFFFFu) << 16);
}

/* ------------------------------------------------------------- the counts */

void rd__present_fold_note(bool taken, const char *why)
{
    s_win.presents++;
    g_rdPerf.presentFoldPresents++;
    if (taken) {
        s_win.taken++;
        g_rdPerf.presentFoldTaken++;
        rd__fold_float_present(rd__present_scene_fs()); /* its body counted (rd_fold_float.c) */
    } else if (!s_win.first[0] && why) {
        snprintf(s_win.first, sizeof(s_win.first), "%s", why);
    }
}

void rd__present_fold_line(char *out, size_t size)
{
    snprintf(out, size, "present fold: %u of %u presents read SCENE through g; first refusal: %s",
             s_win.taken, s_win.presents, s_win.first[0] ? s_win.first : "none");
    memset(&s_win, 0, sizeof(s_win));
}
