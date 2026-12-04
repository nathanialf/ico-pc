/* rd_crack_reduce_test.c: the crack fill inside the reduction
 * (port/render/rd_crack_reduce.c), its pure parts and the host A/B (CPU, no
 * device).
 *
 * The pure parts: the switch's words; the classes of the commands after the
 * fill's place (rd__crack_reduce_class) for each draw form; crack_at in C
 * (rd__crack_reduce_cpu_at) on a run of each length and a slit; the
 * self-test's report (rd__crack_reduce_compare, rd__crack_reduce_judge):
 * empty pictures and a reference with no crack refused, a pixel apart named
 * with its place, its case and both of its values, the pixels over the
 * levels counted and the largest difference given; a level apart within
 * the 1:1 case's level (the device's filter against the entry's 256ths).
 *
 * The host A/B: frames built here (the repository's own inputs, no dump) at
 * GS 64 x 48, SCENE at scale s: a clear, two flat triangles sharing a
 * diagonal edge with the second's edge 1/16 GS pixel to the right (the
 * cracks: rd_crack_test.c's form, DIVERGENCES.md VD-20), a slit 1.5 GS
 * pixels wide (no crack), optionally a backdrop.  Each case draws the frame
 * three ways and reduces SCENE into DISPLAY:
 *   today  the fill at list 7 (crack_at over SCENE's depth, each crack texel
 *          its nearer end's colour), then lists 7-11, then the reduction;
 *   new    lists 7-11 over the unfilled SCENE, then the reduction reading
 *          each footprint texel as the fill would leave it on the depth as it
 *          is then (sprite_reduce_crack_ps's arithmetic: weights in 256ths,
 *          the plain sample where no texel of the footprint is a crack);
 *   none   no fill.
 * The detector (today's criterion): an output pixel whose footprint holds a
 * crack texel of the final depth (crack_at), whose value is more than 2
 * levels from the footprint's blend of the resolved texels of the final
 * SCENE (with the softening: today's picture) and within 2 of the unfilled
 * picture's, is a crack left.  Printed per case: cracks left by each way, the
 * pixels where new and today differ and their most levels at crack pixels
 * and elsewhere.  The cases:
 *   base     s 3, 1:1: new == today byte for byte, none left by either
 *   nonone   s 4.75 into 2x (not 1:1): elsewhere the same, at crack pixels
 *            within 1 level (the shader's 256ths against the CPU's same
 *            weights: 0 here; the GPU's filter is the self-test's)
 *   x1       s 1: no crack, no fill, the three the same
 *   backdrop s 3 with the far plane first: as base
 *   transl   s 3, a translucent quad after list 7 (alpha half, depth tested,
 *            no depth write) whose edges cross the cracks: the order
 *            change: today blends over the filled texel, new fills from
 *            the neighbour the quad already covers; printed, and held to
 *            the goal (none left, at most 2 levels at the crack pixels,
 *            nothing elsewhere)
 *   gradient s 3, the same quad with its alpha rising across x (1/72 a
 *            texel): the crack texel takes its neighbour's alpha, a texel
 *            away: at most 4 levels (the gradient over the reach), no crack
 *   overlay  s 3, a 2D sprite without a depth write over the cracks (a texel
 *            checker, as fine as text): new
 *            would move the sprite's texels at the cracks (printed: why the
 *            unit refuses DRAW)
 *   soft     s 3, the softening after list 7 (a 1-2-1 tap over SCENE): the
 *            fill after its taps spreads the crack dots (printed: why the
 *            unit refuses READ; the unit draws today's fill before it)
 *   mblur    s 3, the motion blur over DISPLAY after the reduction (half the
 *            frame before): new == today, as base */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_crack_reduce.h"
#include "rd_internal.h"

static int failures;
#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

/* ------------------------------------------------------------ the frame */
enum { GW = 64, GH = 48 };

enum { F_BACKDROP = 1, F_TRANSL = 2, F_GRADIENT = 4, F_OVERLAY = 8, F_SOFT = 16, F_MBLUR = 32 };

typedef struct Pic {
    int w, h;
    float *c; /* RGBA 0..255 */
    float *z;
} Pic;

static Pic picNew(int w, int h)
{
    Pic p = {w, h, (float *)calloc((size_t)w * h * 4u, sizeof(float)),
             (float *)calloc((size_t)w * h, sizeof(float))};
    return p;
}

static void picFree(Pic *p)
{
    free(p->c);
    free(p->z);
}

static Pic picCopy(const Pic *a)
{
    Pic p = picNew(a->w, a->h);
    memcpy(p.c, a->c, (size_t)a->w * a->h * 4u * sizeof(float));
    memcpy(p.z, a->z, (size_t)a->w * a->h * sizeof(float));
    return p;
}

static void put(Pic *p, int x, int y, float r, float g, float b, float z, bool zw)
{
    float *c = p->c + ((size_t)y * p->w + x) * 4u;
    c[0] = r;
    c[1] = g;
    c[2] = b;
    c[3] = 128.0f;
    if (zw) {
        p->z[(size_t)y * p->w + x] = z;
    }
}

/* lists 0-6: the clear, the backdrop, the triangles, the slit */
static Pic base(float s, int flags)
{
    const int w = (int)lroundf(GW * s), h = (int)lroundf(GH * s);
    Pic p = picNew(w, h);
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            const float gx = ((float)x + 0.5f) / s, gy = ((float)y + 0.5f) / s;
            put(&p, x, y, 30, 60, 90, 0.0f, true);
            if (flags & F_BACKDROP) {
                put(&p, x, y, 120, 90, 30, 0.25f, true);
            }
            if (gy >= 8.0f && gy < 40.0f && gx >= 8.0f && gx < 56.0f) {
                const float e = 8.0f + (gy - 8.0f) * 1.2f;
                if (gx < e) {
                    put(&p, x, y, 200.0f - gx * 2.0f, 40.0f + gy * 2.0f, 40.0f, 0.6f, true);
                } else if (gx >= e + 1.0f / 16.0f) {
                    put(&p, x, y, 40.0f, 200.0f - gy, 40.0f + gx, 0.601f, true);
                }
            }
            if (gy >= 42.0f && gy < 46.0f &&
                ((gx >= 8.0f && gx < 30.0f) || (gx >= 31.5f && gx < 56.0f))) {
                put(&p, x, y, 180, 180, 60, 0.6f, true);
            }
        }
    }
    return p;
}

static void fillToday(Pic *p, float s)
{
    const Pic src = picCopy(p);
    const int rx = (int)rd__crack_fill_reach(s), ry = rx;
    for (int y = 0; y < p->h; y++) {
        for (int x = 0; x < p->w; x++) {
            int fx, fy;
            if (rd__crack_reduce_cpu_at(src.z, p->w, p->h, x, y, rx, ry,
                                        1.0f / (float)RD_CRACK_BEHIND, &fx, &fy)) {
                memcpy(p->c + ((size_t)y * p->w + x) * 4u, src.c + ((size_t)fy * p->w + fx) * 4u,
                       4u * sizeof(float));
            }
        }
    }
    Pic t = src;
    picFree(&t);
}

/* lists 7-11 */
static void after(Pic *p, float s, int flags)
{
    if (flags & (F_TRANSL | F_GRADIENT)) {
        for (int y = 0; y < p->h; y++) {
            for (int x = 0; x < p->w; x++) {
                const float gx = ((float)x + 0.5f) / s, gy = ((float)y + 0.5f) / s;
                if (gx < 20.0f || gx >= 44.0f || gy < 4.0f || gy >= 30.0f ||
                    !(0.7f >= p->z[(size_t)y * p->w + x])) {
                    continue;
                }
                const float a = (flags & F_GRADIENT) ? (gx - 20.0f) / 24.0f : 0.5f;
                float *c = p->c + ((size_t)y * p->w + x) * 4u;
                for (int k = 0; k < 3; k++) {
                    c[k] = floorf(c[k] + (250.0f - c[k]) * a);
                }
            }
        }
    }
    if (flags & F_OVERLAY) {
        for (int y = 0; y < p->h; y++) {
            for (int x = 0; x < p->w; x++) {
                const float gy = ((float)y + 0.5f) / s;
                /* a texel checker (a 2D sprite's fine pattern: text) over the cracks */
                if (gy >= 8.0f && gy < 40.0f && ((x + y) & 1) == 0) {
                    put(p, x, y, 255, 0, 255, 0.0f, false);
                }
            }
        }
    }
    if (flags & F_SOFT) {
        const Pic src = picCopy(p);
        for (int y = 0; y < p->h; y++) {
            for (int x = 0; x < p->w; x++) {
                const int l = x > 0 ? x - 1 : x, r = x + 1 < p->w ? x + 1 : x;
                for (int k = 0; k < 4; k++) {
                    p->c[((size_t)y * p->w + x) * 4u + k] =
                        floorf((src.c[((size_t)y * p->w + l) * 4u + k] +
                                2.0f * src.c[((size_t)y * p->w + x) * 4u + k] +
                                src.c[((size_t)y * p->w + r) * 4u + k] + 2.0f) /
                               4.0f);
                }
            }
        }
        Pic t = src;
        picFree(&t);
    }
}

/* the reduction into dw x dh: each footprint texel resolved (resolve) or
 * not; the output rounded to 8 bits.  hit: the footprint held a crack */
static void reduce(const Pic *p, float s, int dw, int dh, bool resolve, float *out, bool *hit)
{
    const int rx = (int)rd__crack_fill_reach(s), ry = rx;
    for (int y = 0; y < dh; y++) {
        for (int x = 0; x < dw; x++) {
            const float tx = ((float)x + 0.5f) * (float)p->w / (float)dw - 0.5f;
            const float ty = ((float)y + 0.5f) * (float)p->h / (float)dh - 0.5f;
            int x0 = (int)floorf(tx), y0 = (int)floorf(ty);
            float fx = roundf((tx - floorf(tx)) * 256.0f), fy = roundf((ty - floorf(ty)) * 256.0f);
            if (fx >= 256.0f) {
                x0++;
                fx = 0.0f;
            }
            if (fy >= 256.0f) {
                y0++;
                fy = 0.0f;
            }
            fx /= 256.0f;
            fy /= 256.0f;
            const int qx[2] = {x0 < 0       ? 0
                               : x0 >= p->w ? p->w - 1
                                            : x0,
                               x0 + 1 >= p->w ? p->w - 1
                               : x0 + 1 < 0   ? 0
                                              : x0 + 1};
            const int qy[2] = {y0 < 0       ? 0
                               : y0 >= p->h ? p->h - 1
                                            : y0,
                               y0 + 1 >= p->h ? p->h - 1
                               : y0 + 1 < 0   ? 0
                                              : y0 + 1};
            const float wx[2] = {1.0f - fx, fx}, wy[2] = {1.0f - fy, fy};
            bool any = false;
            float acc[4] = {0, 0, 0, 0};
            for (int j = 0; j < 2; j++) {
                for (int i = 0; i < 2; i++) {
                    const float wgt = wx[i] * wy[j];
                    if (wgt <= 0.0f) {
                        continue;
                    }
                    int sx = qx[i], sy = qy[j];
                    int ax, ay;
                    if (rd__crack_reduce_cpu_at(p->z, p->w, p->h, qx[i], qy[j], rx, ry,
                                                1.0f / (float)RD_CRACK_BEHIND, &ax, &ay)) {
                        any = true;
                        if (resolve) {
                            sx = ax;
                            sy = ay;
                        }
                    }
                    for (int k = 0; k < 4; k++) {
                        acc[k] += wgt * p->c[((size_t)sy * p->w + sx) * 4u + k];
                    }
                }
            }
            for (int k = 0; k < 4; k++) {
                out[((size_t)y * dw + x) * 4u + k] = floorf(acc[k] + 0.5f);
            }
            hit[(size_t)y * dw + x] = any;
        }
    }
}

static void mblur(float *d, const float *prev, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        d[i] = floorf((d[i] + prev[i]) * 0.5f);
    }
}

typedef struct Res {
    long leftToday, leftNew, leftNone, differ;
    float maxCrack, maxElse;
} Res;

static Res runCase(const char *name, float s, int dw, int dh, int flags)
{
    Pic today = base(s, flags), fresh = base(s, flags);
    fillToday(&today, s);
    after(&today, s, flags);
    after(&fresh, s, flags); /* new and none: lists 7-11 over the unfilled SCENE */
    const size_t n = (size_t)dw * dh;
    float *oT = (float *)malloc(n * 16u), *oN = (float *)malloc(n * 16u);
    float *oU = (float *)malloc(n * 16u), *ideal = (float *)malloc(n * 16u);
    bool *hit = (bool *)malloc(n), *hit2 = (bool *)malloc(n);
    reduce(&today, s, dw, dh, false, oT, hit2);
    reduce(&fresh, s, dw, dh, true, oN, hit);
    reduce(&fresh, s, dw, dh, false, oU, hit2);
    memcpy(ideal, oN, n * 16u); /* the resolved texels of the final SCENE on its final depth */
    if (flags & F_SOFT) {
        /* the reference with the softening: today's fill before its taps */
        reduce(&today, s, dw, dh, false, ideal, hit2);
    }
    if (flags & F_MBLUR) {
        Pic prev = base(s, flags);
        fillToday(&prev, s);
        float *oP = (float *)malloc(n * 16u);
        bool *h3 = (bool *)malloc(n);
        reduce(&prev, s, dw, dh, false, oP, h3);
        mblur(oT, oP, n * 4u);
        mblur(oN, oP, n * 4u);
        mblur(oU, oP, n * 4u);
        mblur(ideal, oP, n * 4u);
        free(oP);
        free(h3);
    }
    Res r = {0, 0, 0, 0, 0.0f, 0.0f};
    for (size_t i = 0; i < n; i++) {
        float dT = 0, dN = 0, dU = 0, dd = 0, uT = 0, uN = 0;
        for (int k = 0; k < 4; k++) {
            dT = fmaxf(dT, fabsf(oT[i * 4u + k] - ideal[i * 4u + k]));
            dN = fmaxf(dN, fabsf(oN[i * 4u + k] - ideal[i * 4u + k]));
            dU = fmaxf(dU, fabsf(oU[i * 4u + k] - ideal[i * 4u + k]));
            dd = fmaxf(dd, fabsf(oN[i * 4u + k] - oT[i * 4u + k]));
            uT = fmaxf(uT, fabsf(oT[i * 4u + k] - oU[i * 4u + k]));
            uN = fmaxf(uN, fabsf(oN[i * 4u + k] - oU[i * 4u + k]));
        }
        if (hit[i]) {
            /* left: off the resolved picture and still the unfilled one's */
            r.leftToday += dT > 2.0f && uT <= 2.0f;
            r.leftNew += dN > 2.0f && uN <= 2.0f;
            r.leftNone += dU > 2.0f;
            r.maxCrack = fmaxf(r.maxCrack, dd);
        } else {
            r.maxElse = fmaxf(r.maxElse, dd);
        }
        r.differ += dd > 0.0f;
    }
    printf("case %-8s s %.4g, SCENE %dx%d into %dx%d: crack texels left: today %ld, new %ld, none "
           "%ld; new against today: %ld pixels, at most %.0f levels at crack pixels, %.0f "
           "elsewhere\n",
           name, (double)s, today.w, today.h, dw, dh, r.leftToday, r.leftNew, r.leftNone, r.differ,
           (double)r.maxCrack, (double)r.maxElse);
    picFree(&today);
    picFree(&fresh);
    free(oT);
    free(oN);
    free(oU);
    free(ideal);
    free(hit);
    free(hit2);
    return r;
}

static void hostAb(void)
{
    const Res b = runCase("base", 3.0f, GW * 3, GH * 3, 0);
    CHECK(b.leftNone > 0, "base: the frame holds no crack");
    CHECK(b.leftToday == 0 && b.leftNew == 0, "base: cracks left");
    CHECK(b.differ == 0, "base: new and today differ at 1:1");
    const Res nn = runCase("nonone", 4.75f, GW * 2, GH * 2, 0);
    CHECK(nn.leftNone > 0 && nn.leftNew == 0 && nn.leftToday == 0, "nonone: cracks left");
    CHECK(nn.maxElse == 0.0f && nn.maxCrack <= 1.0f, "nonone: levels");
    const Res x1 = runCase("x1", 1.0f, GW, GH, 0);
    CHECK(x1.leftNone == 0 && x1.differ == 0, "x1: a crack or a difference at scale 1");
    const Res bd = runCase("backdrop", 3.0f, GW * 3, GH * 3, F_BACKDROP);
    CHECK(bd.leftNone > 0 && bd.leftNew == 0 && bd.differ == 0, "backdrop");
    const Res tr = runCase("transl", 3.0f, GW * 3, GH * 3, F_TRANSL);
    CHECK(tr.leftNew == 0 && tr.maxElse == 0.0f && tr.maxCrack <= 2.0f,
          "transl: the order change shows (%.0f levels at crack pixels)", (double)tr.maxCrack);
    const Res gr = runCase("gradient", 3.0f, GW * 3, GH * 3, F_GRADIENT);
    CHECK(gr.leftNew == 0 && gr.leftToday == 0 && gr.maxElse == 0.0f && gr.maxCrack <= 4.0f,
          "gradient: the order change shows (%.0f levels at crack pixels)", (double)gr.maxCrack);
    const Res ov = runCase("overlay", 3.0f, GW * 3, GH * 3, F_OVERLAY);
    printf("overlay: the new form would %s the sprite's texels at the cracks (%ld pixels, %.0f "
           "levels): the unit keeps today's fill (DRAW)\n",
           ov.maxCrack > 2.0f ? "move" : "keep", ov.differ, (double)ov.maxCrack);
    CHECK(ov.maxCrack > 2.0f, "overlay: the 2D sprite's case shows nothing");
    const Res so = runCase("soft", 3.0f, GW * 3, GH * 3, F_SOFT);
    printf("soft: the fill after the softening's taps against today's fill before them: %ld "
           "pixels, %.0f levels at crack pixels, %.0f beside them (the crack dots spread): the "
           "unit keeps today's fill (READ)\n",
           so.differ, (double)so.maxCrack, (double)so.maxElse);
    CHECK(so.maxElse > 2.0f, "soft: the softening's spread not seen (the case shows nothing)");
    const Res mb = runCase("mblur", 3.0f, GW * 3, GH * 3, F_MBLUR);
    CHECK(mb.leftNew == 0 && mb.differ == 0, "mblur: new and today differ");
}

/* ------------------------------------------------------------ pure parts */
static void pure(void)
{
    CHECK(rd__crack_reduce_env("0") == 0 && rd__crack_reduce_env("1") == 1 &&
              rd__crack_reduce_env("sabotage") == 2 && rd__crack_reduce_env("") == -1,
          "the switch's words");
#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
    CHECK(RD_CRACK_REDUCE_DEFAULT == 1, "on in a release candidate");
#else
    CHECK(RD_CRACK_REDUCE_DEFAULT == 0, "off in a release");
#endif
    /* crack_at: a run of n texels at depth 0 inside a surface at 0.6, reach 2 */
    for (int n = 1; n <= 4; n++) {
        float z[16];
        for (int i = 0; i < 16; i++) {
            z[i] = (i >= 6 && i < 6 + n) ? 0.0f : 0.6f;
        }
        int fx, fy;
        const bool hit = rd__crack_reduce_cpu_at(z, 16, 1, 6, 0, 2, 0, 1.0f / 64.0f, &fx, &fy);
        CHECK(hit == (n <= 2), "a run of %d at reach 2", n);
        CHECK(!hit || (fx == 5 && fy == 0), "a run of %d: its nearer end", n);
    }
    /* the classes */
    const uint32_t scene = 7;
    RdStateBlock st;
    memset(&st, 0, sizeof(st));
    st.color = scene;
    st.ds.colorMask = 0xF;
    st.ds.zwrite = RD_ZWRITE_ON;
    st.ds.test.zte = 1;
    st.ds.test.ztst = RD_ZTST_GEQUAL;
    RdCmd c;
    memset(&c, 0, sizeof(c));
    c.type = RDC_MESH;
    CHECK(rd__crack_reduce_class(&c, &st, scene, false) == RD_CR_CLASS_OPAQUE, "opaque");
    st.ds.abe = 1;
    CHECK(rd__crack_reduce_class(&c, &st, scene, false) == RD_CR_CLASS_OTHER,
          "translucent with its depth written");
    st.ds.zwrite = RD_ZWRITE_OFF;
    CHECK(rd__crack_reduce_class(&c, &st, scene, false) == RD_CR_CLASS_TRANSLUCENT, "translucent");
    st.ds.test.ztst = RD_ZTST_ALWAYS;
    CHECK(rd__crack_reduce_class(&c, &st, scene, false) == RD_CR_CLASS_OTHER, "2D translucent");
    st.ds.abe = 0;
    c.type = RDC_SCREEN;
    CHECK(rd__crack_reduce_class(&c, &st, scene, false) == RD_CR_CLASS_OTHER, "2D opaque");
    CHECK(rd__crack_reduce_class(&c, &st, scene, true) == RD_CR_CLASS_FOLDED, "folded");
    st.ds.zwrite = RD_ZWRITE_ON;
    st.ds.colorMask = 0;
    st.ds.test.ztst = RD_ZTST_GEQUAL;
    c.type = RDC_MESH;
    CHECK(rd__crack_reduce_class(&c, &st, scene, false) == RD_CR_CLASS_OTHER, "depth alone");
    c.type = RDC_POST_STUB;
    CHECK(rd__crack_reduce_class(&c, &st, scene, false) == RD_CR_CLASS_OTHER, "a post sprite");
    c.type = RDC_COPY;
    c.u[0] = 3;
    c.u[1] = scene;
    CHECK(rd__crack_reduce_class(&c, &st, scene, false) == RD_CR_CLASS_READ, "a copy of SCENE");
    c.type = RDC_CLEAR;
    c.u[0] = scene;
    CHECK(rd__crack_reduce_class(&c, &st, scene, false) == RD_CR_CLASS_OTHER, "a clear");
    st.color = 3;
    c.type = RDC_MESH;
    CHECK(rd__crack_reduce_class(&c, &st, scene, false) == RD_CR_CLASS_NONE, "another target");
    c.type = RDC_NOP;
    CHECK(rd__crack_reduce_class(&c, &st, scene, false) == RD_CR_CLASS_NONE, "a NOP");
}

/* the self-test's report: the compare and the verdict's words (a phone's
 * first run printed "failed at pixel 0 ... 00000000 for 00000000": the
 * cases never ran and nothing guarded an empty comparison) */
static void report(void)
{
    enum { W = 4, H = 3, P = W * 4 + 8 };

    uint8_t want[P * H], got[P * H];
    char words[400];
    memset(want, 0, sizeof(want));
    memset(got, 0, sizeof(got));
    RdCrRun o;
    memset(&o, 0, sizeof(o));
    o.texels = W * H;
    o.cracks = 5;
    o.moved = 4;
    /* nothing drawn on either side: refused, never "the same" */
    rd__crack_reduce_compare(want, P, got, P, W, H, 0, &o);
    CHECK(o.bad < 0 && o.drawnWant == 0 && o.drawnGot == 0, "empty pictures: no pixel apart");
    CHECK(rd__crack_reduce_judge(&o, "pixel (4x3, 1:1)", W, 1, false, words, sizeof(words)) == 2 &&
              strstr(words, "all zero") && strstr(words, "case pixel (4x3, 1:1)"),
          "empty pictures refused: %s", words);
    /* the reference drawn, the entry's picture not */
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W * 4; x++) {
            want[y * P + x] = (uint8_t)(17 + y * 31 + x);
        }
    }
    rd__crack_reduce_compare(want, P, got, P, W, H, 1, &o);
    CHECK(o.drawnWant == W * H && o.drawnGot == 0 && o.bad == 0, "an undrawn entry");
    CHECK(rd__crack_reduce_judge(&o, "c", W, 1, false, words, sizeof(words)) == 2 &&
              strstr(words, "all zero"),
          "an undrawn entry refused: %s", words);
    /* both drawn, one channel of pixel (2, 1) apart by 2 (the sabotage's form) */
    memcpy(got, want, sizeof(got));
    got[1 * P + 2 * 4 + 1] = (uint8_t)(want[1 * P + 2 * 4 + 1] + 2);
    rd__crack_reduce_compare(want, P, got, P, W, H, 1, &o);
    CHECK(o.bad == 1 * W + 2 && o.drawnGot == W * H, "the first pixel apart: %d", o.bad);
    CHECK(o.over == 1 && o.worst == 2, "one pixel over, the largest 2: %llu %d",
          (unsigned long long)o.over, o.worst);
    CHECK(memcmp(o.got, o.want, 4) != 0, "the two values printed differ");
    CHECK(rd__crack_reduce_judge(&o, "c", W, 1, true, words, sizeof(words)) == 2 &&
              strstr(words, "failed at pixel 6 (2, 1) of case c") && strstr(words, "=sabotage") &&
              strstr(words, "today's fill and reduction draw") &&
              strstr(words, "1 pixels over 1 levels of 12, the largest by 2"),
          "a pixel apart refused with its place, the count and the largest: %s", words);
    /* a second pixel further apart: counted, the largest its, the first
     * pixel still the one named */
    got[2 * P + 3 * 4 + 0] = (uint8_t)(want[2 * P + 3 * 4 + 0] - 5);
    rd__crack_reduce_compare(want, P, got, P, W, H, 1, &o);
    CHECK(o.bad == 1 * W + 2 && o.over == 2 && o.worst == 5, "two over: %d %llu %d", o.bad,
          (unsigned long long)o.over, o.worst);
    CHECK(rd__crack_reduce_judge(&o, "c", W, 1, false, words, sizeof(words)) == 2 &&
              strstr(words, "2 pixels over 1 levels of 12, the largest by 5") &&
              !strstr(words, "sabotage"),
          "two over: %s", words);
    got[2 * P + 3 * 4 + 0] = want[2 * P + 3 * 4 + 0];
    /* a level apart: within the 1:1 case's levels (the device's filter
     * against the entry's 256ths), refused at 0, not over 1 */
    got[1 * P + 2 * 4 + 1] = (uint8_t)(want[1 * P + 2 * 4 + 1] + 1);
    rd__crack_reduce_compare(want, P, got, P, W, H, RD_CR_LEVELS_ONE, &o);
    CHECK(o.bad < 0 && o.over == 0 && o.overOne == 0 && o.worst == 1,
          "a level apart within RD_CR_LEVELS_ONE, none over 1");
    rd__crack_reduce_compare(want, P, got, P, W, H, 0, &o);
    CHECK(o.bad == 1 * W + 2 && o.over == 1, "a level apart over 0 levels");
    /* two levels apart (the Adreno 640's 1:1 case: 69 pixels, the largest
     * 2): within the 1:1 case's 2 levels, counted over 1; the scaled case's
     * level refuses it */
    got[1 * P + 2 * 4 + 1] = (uint8_t)(want[1 * P + 2 * 4 + 1] + 2);
    rd__crack_reduce_compare(want, P, got, P, W, H, RD_CR_LEVELS_ONE, &o);
    CHECK(o.bad < 0 && o.over == 0 && o.overOne == 1 && o.worst == 2,
          "two levels apart within RD_CR_LEVELS_ONE, counted over 1 (%llu, the largest %d)",
          (unsigned long long)o.overOne, o.worst);
    rd__crack_reduce_compare(want, P, got, P, W, H, RD_CR_LEVELS_SCALED, &o);
    CHECK(o.bad == 1 * W + 2 && o.over == 1 && o.overOne == 1,
          "two levels apart over RD_CR_LEVELS_SCALED");
    got[1 * P + 2 * 4 + 1] = (uint8_t)(want[1 * P + 2 * 4 + 1] + 1);
    CHECK(RD_CR_LEVELS_ONE == 2 && RD_CR_LEVELS_SCALED == 1 && RD_CR_LEVELS_MAX == 2,
          "the levels: 2 at 1:1, 1 scaled, within the owner's 2");
    got[1 * P + 2 * 4 + 1] = (uint8_t)(want[1 * P + 2 * 4 + 1] + 2);
    rd__crack_reduce_compare(want, P, got, P, W, H, 1, &o);
    char a[9], b[9];
    snprintf(a, sizeof(a), "%02X%02X%02X%02X", o.got[0], o.got[1], o.got[2], o.got[3]);
    snprintf(b, sizeof(b), "%02X%02X%02X%02X", o.want[0], o.want[1], o.want[2], o.want[3]);
    CHECK(strcmp(a, b) != 0 && strstr(words, a) && strstr(words, b), "both values in the words: %s",
          words);
    /* within the levels: passed; the words untouched */
    rd__crack_reduce_compare(want, P, got, P, W, H, 2, &o);
    words[0] = '\0';
    CHECK(o.bad < 0 && rd__crack_reduce_judge(&o, "c", W, 1, false, words, sizeof(words)) == 1 &&
              !words[0],
          "within the levels: passed");
    /* a reference that compares nothing */
    o.cracks = 0;
    CHECK(rd__crack_reduce_judge(&o, "c", W, 1, false, words, sizeof(words)) == 2 &&
              strstr(words, "compares nothing"),
          "no crack texel refused: %s", words);
    o.cracks = 5;
    o.moved = 0;
    CHECK(rd__crack_reduce_judge(&o, "c", W, 1, false, words, sizeof(words)) == 2,
          "no texel changed refused");
    o.moved = 4;
    o.why = "no command list";
    CHECK(rd__crack_reduce_judge(&o, "c", W, 1, false, words, sizeof(words)) == 2 &&
              strstr(words, "not run: no command list, case c"),
          "not run: %s", words);
}

int main(void)
{
    pure();
    report();
    hostAb();
    if (failures) {
        printf("rd_crack_reduce: %d failures\n", failures);
        return 1;
    }
    printf("rd_crack_reduce: ok\n");
    return 0;
}
