/* rd_replay_folddesign.c: the sheet fold's design measure (rd_replay_folddesign.h), part of
 * rd_replay_tool --sheet-tris (rd_replay_sheettri.c feeds it a run's masks).
 *
 * For one run of stacked sheets (layer k = the run's k-th member, at most 32) the CPU raster
 * of rd_replay_sheettri.c gives, a SCENE texel, the layers that cover it (cover, bit k) and
 * those of them passing GEQUAL against the CPU depth (pass).  A fold whose fragment tests
 * each layer's depth before its tap reads, a fragment, the texture once a passing layer and
 * SCENE's depth once; what the forms differ in is the loop (the layers a fragment visits),
 * the fragments shaded and the draws (blended passes).  Printed per form:
 *   ideal   taps a fragment = popcount(pass): the least any fold reads
 *   wave    the taps a wave issues where a lane's branch skips its failing layers: for a
 *           block of 8 x 8 texels (64 lanes) the passing layers of any texel of the block
 *           (popcount of the block's OR), a fragment of the union
 *   tiles   (a) one draw a tile of S x S texels holding a layer of the run, its list the
 *           layers whose cover touches the tile: loop = the list's length, the tile's
 *           every texel shaded
 *   subK    (b) the run cut into sub-runs of K consecutive layers, one draw a sub-run over
 *           its layers' box: loop = K a box over the texel, draws a texel = the boxes over it
 *   mask    (c) one draw over the union's box, one read of a per-texel layer mask, loop =
 *           popcount(cover)
 * and the gate's inputs a renderer can compute on the CPU without depth: the layers, the
 * summed box areas over the boxes' union (the stack's depth by boxes). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_replay_folddesign.h"

#define FD_HB 10 /* histogram bins: 0..8, 9+ */

typedef struct FdStat {
    unsigned long long n, sum, max, hist[FD_HB];
} FdStat;

static void fdAdd(FdStat *s, unsigned v)
{
    s->n++;
    s->sum += v;
    s->max = v > s->max ? v : s->max;
    s->hist[v >= FD_HB - 1 ? FD_HB - 1 : v]++;
}

static void fdPrint(const char *dump, unsigned run, const char *form, const FdStat *s,
                    const char *extra)
{
    char h[200];
    int at = 0;
    for (int k = 0; k < FD_HB && at < (int)sizeof(h); k++) {
        at += snprintf(h + at, sizeof(h) - (size_t)at, "%s%d%s:%llu", k ? " " : "", k,
                       k == FD_HB - 1 ? "+" : "", s->hist[k]);
    }
    printf("%s: fold design: run %u %s: fragments %llu, a fragment mean %.2f max %llu (%s)%s\n",
           dump, run, form, s->n, s->n ? (double)s->sum / (double)s->n : 0.0, s->max, h,
           extra ? extra : "");
}

static unsigned fdPop(uint32_t v)
{
    return (unsigned)__builtin_popcount(v);
}

void rd_replay_fold_design(const char *dump, unsigned run, unsigned w, unsigned h,
                           const uint32_t *cover, const uint32_t *pass, int layers)
{
    if (layers < 2 || layers > 32 || !w || !h) {
        return;
    }
    const size_t n = (size_t)w * h;
    /* each layer's box (texels), the union */
    int bx0[32], by0[32], bx1[32], by1[32];
    for (int k = 0; k < 32; k++) {
        bx0[k] = by0[k] = 1 << 30;
        bx1[k] = by1[k] = -1;
    }
    FdStat ideal = {0}, wave = {0}, mask = {0};
    unsigned long long uni = 0, frags = 0;
    for (unsigned y = 0; y < h; y++) {
        for (unsigned x = 0; x < w; x++) {
            const uint32_t c = cover[(size_t)y * w + x];
            if (!c) {
                continue;
            }
            uni++;
            frags += fdPop(c);
            fdAdd(&ideal, fdPop(pass[(size_t)y * w + x]));
            fdAdd(&mask, fdPop(c));
            for (uint32_t b = c; b; b &= b - 1) {
                const int k = __builtin_ctz(b);
                bx0[k] = (int)x < bx0[k] ? (int)x : bx0[k];
                by0[k] = (int)y < by0[k] ? (int)y : by0[k];
                bx1[k] = (int)x > bx1[k] ? (int)x : bx1[k];
                by1[k] = (int)y > by1[k] ? (int)y : by1[k];
            }
        }
    }
    if (!uni) {
        return;
    }
    /* the waves: 8 x 8 blocks */
    for (unsigned y0 = 0; y0 < h; y0 += 8) {
        for (unsigned x0 = 0; x0 < w; x0 += 8) {
            uint32_t o = 0;
            for (unsigned y = y0; y < y0 + 8 && y < h; y++) {
                for (unsigned x = x0; x < x0 + 8 && x < w; x++) {
                    o |= pass[(size_t)y * w + x];
                }
            }
            for (unsigned y = y0; y < y0 + 8 && y < h; y++) {
                for (unsigned x = x0; x < x0 + 8 && x < w; x++) {
                    if (cover[(size_t)y * w + x]) {
                        fdAdd(&wave, fdPop(o));
                    }
                }
            }
        }
    }
    /* the gate's inputs by boxes */
    unsigned long long boxSum = 0, boxUni = 0;
    int ux0 = 1 << 30, uy0 = 1 << 30, ux1 = -1, uy1 = -1;
    int live = 0;
    for (int k = 0; k < layers; k++) {
        if (bx1[k] < 0) {
            continue;
        }
        live++;
        boxSum +=
            (unsigned long long)(bx1[k] - bx0[k] + 1) * (unsigned long long)(by1[k] - by0[k] + 1);
        ux0 = bx0[k] < ux0 ? bx0[k] : ux0;
        uy0 = by0[k] < uy0 ? by0[k] : uy0;
        ux1 = bx1[k] > ux1 ? bx1[k] : ux1;
        uy1 = by1[k] > uy1 ? by1[k] : uy1;
    }
    {
        /* the boxes' union, a texel at a time over the union's box (a run's boxes are few) */
        for (int y = uy0; y <= uy1; y++) {
            for (int x = ux0; x <= ux1; x++) {
                for (int k = 0; k < layers; k++) {
                    if (bx1[k] >= 0 && x >= bx0[k] && x <= bx1[k] && y >= by0[k] && y <= by1[k]) {
                        boxUni++;
                        break;
                    }
                }
            }
        }
    }
    printf("%s: fold design: run %u gate inputs: %d layers (%d with fragments), fragments %llu "
           "over the union %llu (mean %.2f a texel), passing mean %.2f; boxes: summed %llu over "
           "their union %llu (stack by boxes %.2f)\n",
           dump, run, layers, live, frags, uni, (double)frags / (double)uni,
           (double)ideal.sum / (double)uni, boxSum, boxUni,
           boxUni ? (double)boxSum / (double)boxUni : 0.0);
    fdPrint(dump, run, "ideal (taps = passing layers)", &ideal, NULL);
    fdPrint(dump, run, "wave (taps a 64-lane wave issues, 8x8 blocks)", &wave, NULL);
    fdPrint(dump, run, "mask (c) (loop = covering layers; +1 mask read)", &mask, NULL);
    /* (a) tiles */
    static const unsigned tileS[4] = {32, 64, 128, 256};
    for (int t = 0; t < 4; t++) {
        const unsigned S = tileS[t];
        FdStat loop = {0};
        unsigned long long draws = 0, shaded = 0;
        for (unsigned y0 = 0; y0 < h; y0 += S) {
            for (unsigned x0 = 0; x0 < w; x0 += S) {
                uint32_t o = 0;
                unsigned cnt = 0;
                for (unsigned y = y0; y < y0 + S && y < h; y++) {
                    for (unsigned x = x0; x < x0 + S && x < w; x++) {
                        o |= cover[(size_t)y * w + x];
                        cnt++;
                    }
                }
                if (!o) {
                    continue;
                }
                draws++;
                shaded += cnt;
                for (unsigned i = 0; i < cnt; i++) {
                    fdAdd(&loop, fdPop(o));
                }
            }
        }
        char form[64], extra[96];
        snprintf(form, sizeof(form), "tiles (a) %ux%u (loop = the tile's layers)", S, S);
        snprintf(extra, sizeof(extra), "; %llu draws, %llu texels shaded", draws, shaded);
        fdPrint(dump, run, form, &loop, extra);
    }
    /* (b) sub-runs of K */
    static const int subK[3] = {3, 6, 7};
    for (int t = 0; t < 3; t++) {
        const int K = subK[t];
        FdStat loop = {0}, passes = {0};
        unsigned long long shaded = 0;
        int nSub = 0;
        int sx0[32], sy0[32], sx1[32], sy1[32], sn[32];
        for (int g = 0; g * K < layers; g++) {
            sx0[g] = sy0[g] = 1 << 30;
            sx1[g] = sy1[g] = -1;
            sn[g] = 0;
            for (int k = g * K; k < (g + 1) * K && k < layers; k++) {
                sn[g]++;
                if (bx1[k] < 0) {
                    continue;
                }
                sx0[g] = bx0[k] < sx0[g] ? bx0[k] : sx0[g];
                sy0[g] = by0[k] < sy0[g] ? by0[k] : sy0[g];
                sx1[g] = bx1[k] > sx1[g] ? bx1[k] : sx1[g];
                sy1[g] = by1[k] > sy1[g] ? by1[k] : sy1[g];
            }
            nSub = g + 1;
            if (sx1[g] >= 0) {
                shaded += (unsigned long long)(sx1[g] - sx0[g] + 1) *
                          (unsigned long long)(sy1[g] - sy0[g] + 1);
            }
        }
        for (unsigned y = 0; y < h; y++) {
            for (unsigned x = 0; x < w; x++) {
                if (!cover[(size_t)y * w + x]) {
                    continue;
                }
                unsigned l = 0, p = 0;
                for (int g = 0; g < nSub; g++) {
                    if (sx1[g] >= 0 && (int)x >= sx0[g] && (int)x <= sx1[g] && (int)y >= sy0[g] &&
                        (int)y <= sy1[g]) {
                        l += (unsigned)sn[g];
                        p++;
                    }
                }
                fdAdd(&loop, l);
                fdAdd(&passes, p);
            }
        }
        char form[80], extra[160];
        snprintf(form, sizeof(form), "sub-runs (b) K %d (loop = the boxes' layers over it)", K);
        snprintf(extra, sizeof(extra),
                 "; %d draws, %llu texels shaded, blended passes a union texel mean %.2f max %llu",
                 nSub, shaded, passes.n ? (double)passes.sum / (double)passes.n : 0.0, passes.max);
        fdPrint(dump, run, form, &loop, extra);
    }
    (void)n;
}
