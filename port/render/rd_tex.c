/* rd_tex.c: the texture cache, and the sheet-text textures (rd.h
 * rd_create_texture_sheet).  rd_tex.h describes the decoding and the cache. */
#include "rd_tex.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rd_beside.h"
#include "rd_tex_zoom.h"
#include "rd_internal.h"
#include "rd_sheet_pages.h"
#include "rd_hold.h"
#include "rd_ledger_live.h" /* the scene ledger: textures by name */
#include "rd_tex_decode.h"
#include "rd_tex_need.h"
#include "rd_tex_phases.h" /* rd__update_texture_phases */
#include "shader_consts.h"
#include "texpack.h"

/* ------------------------------------------------------------ decoding */

void rdtex_clut_to_csm1(void *clut, uint32_t colors, uint32_t entryBytes)
{
    uint8_t tmp[256 * 4];
    uint8_t *c = clut;

    if (colors != 256 || entryBytes == 0 || entryBytes > 4 || clut == NULL) {
        return;
    }
    memcpy(tmp, c, 256 * entryBytes);
    for (uint32_t i = 0; i < 256; i++) {
        memcpy(c + rdtex_csm1_index(i, 256) * entryBytes, tmp + i * entryBytes, entryBytes);
    }
}

size_t rdtex_image_bytes(uint32_t psm, uint32_t w, uint32_t h)
{
    size_t n = (size_t)w * h;

    switch (psm) {
    case RDTEX_PSMCT32:
    case RDTEX_PSMZ32:
    case RDTEX_PSMT8H:
    case RDTEX_PSMT4HL:
    case RDTEX_PSMT4HH:
        return n * 4;
    case RDTEX_PSMCT24:
    case RDTEX_PSMZ24:
        return n * 3;
    case RDTEX_PSMCT16:
    case RDTEX_PSMCT16S:
    case RDTEX_PSMZ16:
    case RDTEX_PSMZ16S:
        return n * 2;
    case RDTEX_PSMT8:
        return n;
    case RDTEX_PSMT4:
        return (n + 1) / 2;
    default:
        return 0;
    }
}

/* a 16-bit texel: 5:5:5 shifted up by 3 (the GS does not replicate the
   high bits), the A bit as 0/1 */
static void put16(uint8_t *o, const uint8_t *p)
{
    uint32_t v = (uint32_t)p[0] | ((uint32_t)p[1] << 8);

    o[0] = (uint8_t)((v & 0x1F) << 3);
    o[1] = (uint8_t)(((v >> 5) & 0x1F) << 3);
    o[2] = (uint8_t)(((v >> 10) & 0x1F) << 3);
    o[3] = (uint8_t)(v >> 15);
}

static void put24(uint8_t *o, const uint8_t *p)
{
    o[0] = p[0];
    o[1] = p[1];
    o[2] = p[2];
    o[3] = 0;
}

/* CLUT entry for index i */
static void putClut(uint8_t *o, const RdTexImage *im, uint32_t i)
{
    uint32_t pos = im->clutLinear ? i : rdtex_csm1_index(i, im->clutColors);
    const uint8_t *c = im->clut;

    switch (im->cpsm) {
    case RDTEX_PSMCT16:
    case RDTEX_PSMCT16S:
        put16(o, c + pos * 2);
        break;
    case RDTEX_PSMCT24:
        put24(o, c + pos * 3);
        break;
    default:
        memcpy(o, c + pos * 4, 4);
        break;
    }
}

static int clutSrc(uint32_t cpsm, RdTexSrc *src)
{
    switch (cpsm) {
    case RDTEX_PSMCT32:
        *src = RD_TEXSRC_RGBA32;
        return 0;
    case RDTEX_PSMCT24:
        *src = RD_TEXSRC_RGB24;
        return 0;
    case RDTEX_PSMCT16:
    case RDTEX_PSMCT16S:
        *src = RD_TEXSRC_RGBA16;
        return 0;
    default:
        return -1;
    }
}

/* What rdtex_decode checks before it writes anything: 0 with *src and
   *indexed set, or -1 */
static int decodeCheck(const RdTexImage *im, RdTexSrc *src, int *indexed)
{
    uint32_t pw = im->padW ? im->padW : im->w;
    uint32_t ph = im->padH ? im->padH : im->h;

    *indexed = 0;
    if (im->pixels == NULL || im->w == 0 || im->h == 0 || pw < im->w || ph < im->h) {
        return -1;
    }
    switch (im->psm) {
    case RDTEX_PSMCT32:
    case RDTEX_PSMZ32:
        *src = RD_TEXSRC_RGBA32;
        break;
    case RDTEX_PSMCT24:
    case RDTEX_PSMZ24:
        *src = RD_TEXSRC_RGB24;
        break;
    case RDTEX_PSMCT16:
    case RDTEX_PSMCT16S:
    case RDTEX_PSMZ16:
    case RDTEX_PSMZ16S:
        *src = RD_TEXSRC_RGBA16;
        break;
    case RDTEX_PSMT8:
    case RDTEX_PSMT4:
    case RDTEX_PSMT8H:
    case RDTEX_PSMT4HL:
    case RDTEX_PSMT4HH:
        if (im->clut == NULL || clutSrc(im->cpsm, src) != 0) {
            return -1;
        }
        *indexed = 1;
        break;
    default:
        return -1;
    }
    return 0;
}

int rdtex_decode(const RdTexImage *im, uint8_t *out, RdTexSrc *src)
{
    const uint8_t *p = im->pixels;
    uint32_t pw = im->padW ? im->padW : im->w;
    uint32_t ph = im->padH ? im->padH : im->h;
    int indexed = 0;

    if (decodeCheck(im, src, &indexed) != 0) {
        return -1;
    }
    memset(out, 0, (size_t)pw * ph * 4);
    for (uint32_t y = 0; y < im->h; y++) {
        uint8_t *o = out + (size_t)y * pw * 4;
        size_t row = (size_t)y * im->w;

        for (uint32_t x = 0; x < im->w; x++, o += 4) {
            size_t n = row + x;
            uint32_t idx;

            if (!indexed) {
                switch (*src) {
                case RD_TEXSRC_RGBA32:
                    memcpy(o, p + n * 4, 4);
                    break;
                case RD_TEXSRC_RGB24:
                    put24(o, p + n * 3);
                    break;
                default:
                    put16(o, p + n * 2);
                    break;
                }
                continue;
            }
            switch (im->psm) {
            case RDTEX_PSMT8:
                idx = p[n];
                break;
            case RDTEX_PSMT4:
                idx = (p[n >> 1] >> ((n & 1) * 4)) & 0xF;
                break;
            case RDTEX_PSMT8H:
                idx = p[n * 4 + 3];
                break;
            case RDTEX_PSMT4HL:
                idx = p[n * 4 + 3] & 0xF;
                break;
            default: /* PSMT4HH */
                idx = p[n * 4 + 3] >> 4;
                break;
            }
            if (idx >= im->clutColors) {
                idx &= im->clutColors ? im->clutColors - 1 : 0;
            }
            putClut(o, im, idx);
        }
    }
    return 0;
}

void rdtex_apply_texa(uint8_t *rgba, size_t n, RdTexSrc src, RdTexA mode)
{
    uint8_t ta0 = 0x80, ta1 = 0x80;
    int aem = 0;

    if (src == RD_TEXSRC_RGBA32) {
        return;
    }
    if (mode == RD_TEXA_7F_81_AEM) {
        ta0 = 0x7F;
        ta1 = 0x81;
        aem = 1;
    } else if (mode == RD_TEXA_80_80_AEM) {
        aem = 1;
    }
    for (size_t i = 0; i < n; i++, rgba += 4) {
        uint8_t a = (src == RD_TEXSRC_RGBA16 && rgba[3] != 0) ? ta1 : ta0;

        if (aem && (rgba[0] | rgba[1] | rgba[2]) == 0) {
            a = 0;
        }
        rgba[3] = a;
    }
}

size_t rdtex_mip_chain_bytes(uint32_t w, uint32_t h)
{
    size_t bytes = 0;

    while (w > 1 || h > 1) {
        w = w > 1 ? w / 2 : 1;
        h = h > 1 ? h / 2 : 1;
        bytes += (size_t)w * h * 4;
    }
    return bytes;
}

uint32_t rdtex_build_mip_chain(const uint8_t *rgba, uint32_t w, uint32_t h, uint8_t *out,
                               int alphaWeighted)
{
    const uint8_t *s = rgba;
    uint32_t levels = 0;

    while (w > 1 || h > 1) {
        uint32_t nw = w > 1 ? w / 2 : 1, nh = h > 1 ? h / 2 : 1;

        for (uint32_t y = 0; y < nh; y++) {
            for (uint32_t x = 0; x < nw; x++) {
                uint32_t x0 = x * 2, y0 = y * 2;
                uint32_t x1 = w > 1 ? x0 + 1 : x0, y1 = h > 1 ? y0 + 1 : y0;

                const uint8_t *q[4] = {s + (y0 * w + x0) * 4, s + (y0 * w + x1) * 4,
                                       s + (y1 * w + x0) * 4, s + (y1 * w + x1) * 4};
                const uint32_t asum = (uint32_t)q[0][3] + q[1][3] + q[2][3] + q[3][3];
                uint8_t *o = out + (y * nw + x) * 4;

                for (int c = 0; c < 3; c++) {
                    if (alphaWeighted && asum > 0) {
                        /* the premultiplied average, divided
                           back by the alpha: a texel that is not there
                           (alpha 0, often black) gives no colour, so a
                           lattice's wires keep theirs in the distance */
                        uint32_t sum = 0;
                        for (int k = 0; k < 4; k++) {
                            sum += (uint32_t)q[k][c] * q[k][3];
                        }
                        uint32_t v = (sum + asum / 2) / asum;
                        o[c] = (uint8_t)(v > 255 ? 255 : v);
                    } else {
                        uint32_t sum = (uint32_t)q[0][c] + q[1][c] + q[2][c] + q[3][c];
                        o[c] = (uint8_t)((sum + 2) / 4);
                    }
                }
                o[3] = (uint8_t)((asum + 2) / 4);
            }
        }
        s = out;
        out += (size_t)nw * nh * 4;
        w = nw;
        h = nh;
        levels++;
    }
    return levels;
}

/* The share of texels whose alpha passes "a > ref". */
static double coverage(const uint8_t *px, size_t n, uint8_t ref, double scale)
{
    size_t pass = 0;

    for (size_t i = 0; i < n; i++) {
        if ((double)px[i * 4 + 3] * scale > (double)ref) {
            pass++;
        }
    }
    return n ? (double)pass / (double)n : 0.0;
}

void rdtex_keep_alpha_coverage(const uint8_t *base, uint32_t w, uint32_t h, uint8_t *chain,
                               uint32_t levels, uint8_t ref)
{
    const double c0 = coverage(base, (size_t)w * h, ref, 1.0);
    uint8_t amax = 0;

    if (c0 <= 0.0 || c0 >= 1.0) {
        return; /* nothing alpha-tested away, or nothing kept */
    }
    for (size_t i = 0; i < (size_t)w * h; i++) {
        amax = base[i * 4 + 3] > amax ? base[i * 4 + 3] : amax;
    }
    for (uint32_t l = 0; l < levels; l++) {
        w = w > 1 ? w / 2 : 1;
        h = h > 1 ? h / 2 : 1;
        const size_t n = (size_t)w * h;
        if (coverage(chain, n, ref, 1.0) < c0) {
            /* the smallest alpha scale in [1, 4] that keeps the coverage */
            double lo = 1.0, hi = 4.0;
            for (int it = 0; it < 12; it++) {
                const double mid = (lo + hi) * 0.5;
                if (coverage(chain, n, ref, mid) >= c0) {
                    hi = mid;
                } else {
                    lo = mid;
                }
            }
            for (size_t i = 0; i < n; i++) {
                double a = ceil((double)chain[i * 4 + 3] * hi);
                chain[i * 4 + 3] = (uint8_t)(a > (double)amax ? amax : a);
            }
        }
        chain += n * 4;
    }
}

/* ------------------------------------------------------- alpha range */

void rdtex_alpha_scan_begin(RdTexAlphaScan *a)
{
    a->any = 0;
    a->aLo = a->rLo = a->gLo = a->bLo = 255;
    a->aHi = 0;
}

void rdtex_alpha_scan(RdTexAlphaScan *a, const uint8_t *rgba, size_t n)
{
    uint8_t aLo = a->aLo, aHi = a->aHi, rLo = a->rLo, gLo = a->gLo, bLo = a->bLo;
    for (size_t i = 0; i < n; i++, rgba += 4) {
        rLo = rgba[0] < rLo ? rgba[0] : rLo;
        gLo = rgba[1] < gLo ? rgba[1] : gLo;
        bLo = rgba[2] < bLo ? rgba[2] : bLo;
        aLo = rgba[3] < aLo ? rgba[3] : aLo;
        aHi = rgba[3] > aHi ? rgba[3] : aHi;
    }
    a->aLo = aLo;
    a->aHi = aHi;
    a->rLo = rLo;
    a->gLo = gLo;
    a->bLo = bLo;
    a->any |= (uint8_t)(n != 0);
}

int rdtex_alpha_range(const RdTexAlphaScan *a, RdTexSrc src, int texa, uint8_t *lo, uint8_t *hi)
{
    if (!a->any || texa < 0 || texa >= RD_TEXA_COUNT) {
        return 0;
    }
    if (src == RD_TEXSRC_RGBA32) {
        *lo = a->aLo; /* the alpha byte as it is (gs_texa_expand) */
        *hi = a->aHi;
        return 1;
    }
    if (src != RD_TEXSRC_RGB24 && src != RD_TEXSRC_RGBA16) {
        return 0;
    }
    /* gs_texa_alpha (gs_math.hlsli): TA0, TA1 for a 16-bit texel with its
     * A bit, 0 under AEM where R, G and B are 0 */
    const uint8_t ta0 = texa == RD_TEXA_7F_81_AEM ? 0x7Fu : 0x80u;
    const uint8_t ta1 = texa == RD_TEXA_7F_81_AEM ? 0x81u : 0x80u;
    const int aem = texa == RD_TEXA_7F_81_AEM || texa == RD_TEXA_80_80_AEM;
    /* a filtered texel's channel is at least the channel's least texel: it
     * is black only where all three can be 0 */
    const int black = aem && a->rLo == 0 && a->gLo == 0 && a->bLo == 0;
    /* the 16-bit A bit (0 or 1) filtered is 0 only where a texel holds 0,
     * set only where one holds it */
    const int with0 = src == RD_TEXSRC_RGB24 || a->aLo == 0;
    const int with1 = src == RD_TEXSRC_RGBA16 && a->aHi != 0;
    uint8_t l = 255, h = 0;
    if (with0) {
        l = ta0 < l ? ta0 : l;
        h = ta0 > h ? ta0 : h;
    }
    if (with1) {
        l = ta1 < l ? ta1 : l;
        h = ta1 > h ? ta1 : h;
    }
    if (black) {
        l = 0;
    }
    if (l > h) {
        return 0;
    }
    *lo = l;
    *hi = h;
    return 1;
}

/* --------------------------------------------------------------- cache */

#define RDTEX_MAX_ENTRIES 1024
#define RDTEX_MAX_RETIRED 1024

typedef struct RdTexEntry {
    uint32_t id, gen;
    uint16_t texa;
    uint8_t used, src;
    uint32_t w, h; /* the rd texture's (padded) size */
    RdTex tex;
    uint8_t replaced; /* texture packs: tex is a pack replacement (rdtex_replace) */
    RdTexSampler smp;
} RdTexEntry;

static struct {
    RdTexEntry e[RDTEX_MAX_ENTRIES];

    struct {
        RdTex tex;
        uint32_t tick;
    } retired[RDTEX_MAX_RETIRED];

    uint32_t nRetired;
    uint32_t tick;
    RdTexCacheStats stats;
    RdTexReleaseFn release; /* texture packs: rdtex_set_release_hook */
    int bcSingleLogged;     /* "a compressed replacement without mips", once */
} s_tc;

static RdTexEntry *entryOf(uint32_t id, int texa)
{
    for (uint32_t i = 0; i < RDTEX_MAX_ENTRIES; i++) {
        RdTexEntry *e = &s_tc.e[i];

        if (e->used && e->id == id && e->texa == (uint16_t)texa) {
            return e;
        }
    }
    return NULL;
}

static void retire(RdTex t)
{
    if (t.id == 0) {
        return;
    }
    if (s_tc.nRetired == RDTEX_MAX_RETIRED) {
        /* the queue is full: the oldest goes now */
        rd_destroy_texture(s_tc.retired[0].tex);
        memmove(&s_tc.retired[0], &s_tc.retired[1],
                (RDTEX_MAX_RETIRED - 1) * sizeof(s_tc.retired[0]));
        s_tc.nRetired--;
    }
    s_tc.retired[s_tc.nRetired].tex = t;
    s_tc.retired[s_tc.nRetired].tick = s_tc.tick;
    s_tc.nRetired++;
    s_tc.stats.retired++;
}

/* Texture packs: the entry gives up its texture (retired, or forgotten
 * by rdtex_reset); a replacement's accounts are settled. */
static void releaseReplaced(RdTexEntry *e)
{
    if (e->replaced) {
        e->replaced = 0;
        if (s_tc.release && e->tex.id) {
            s_tc.release(e->tex);
        }
    }
}

static void freeEntry(RdTexEntry *e)
{
    releaseReplaced(e);
    retire(e->tex);
    memset(e, 0, sizeof(*e));
    s_tc.stats.entries--;
}

RdTex rdtex_find(uint32_t id, uint32_t gen, int texa)
{
    (void)rd__texlock_first();
    RdTexEntry *e = entryOf(id, texa);
    if (e != NULL && e->gen == gen && !e->replaced && rd__tex_rec(e->tex.id) != NULL) {
        /* the game's own texture: the cache and the record's id change on
           this thread alone, so under Original a hit does not wait for a
           picture's reads */
        s_tc.stats.hits++;
        return e->tex;
    }
    rd__beside_or_wait(); /* a rewrite of the entry changes the texture beside a picture's reads */
    e = entryOf(id, texa);
    const RdTexRec *r = e && e->gen == gen ? rd__tex_rec(e->tex.id) : NULL;

    if (r != NULL && e->replaced && __atomic_load_n(&r->refused, __ATOMIC_RELAXED)) {
        /* the graphics card refused the replacement: the entry is
           forgotten (the release hook hears of it, so the pack does not
           offer that file again) and the caller decodes the game's own */
        rd__ledger_tex_failed(r->name, RD_LEDGER_TEX_REFUSED);
        freeEntry(e);
        r = NULL;
    }
    if (r != NULL) {
        s_tc.stats.hits++;
        return e->tex;
    }
    s_tc.stats.misses++;
    return (RdTex){0};
}

/* Authored levels: a TIM2's further levels are drawn at the GS's level in
 * every preset only when they are pictures of their own, not reductions of
 * the base (those are the Original preset's levels, RdTexRec.gsReduced).  The
 * test is the brightness: each level's mean (R + G + B) / 3 over its texels
 * against the mean of the level above over the texels it reduces from (the
 * mean of its 2x2 box reduction), as (b + 1) / (a + 1) either way up; past
 * RDTEX_AUTHORED_RATIO on any level the levels are authored.  On the disc's
 * 294 mipmapped TIM2 pictures (841 files) the ratio splits in two: the fog
 * puffs (fog1, st25a_fog1: 12.1), the light shafts (fractal and its copies:
 * 9.0, then 2.0) and the waterfall and room mists (taki_fog, fog: 2.2), and
 * everything else at 1.52 or below (st13a_renga_wall 1.52, penki_rain 1.47,
 * the walls about 1.3), most under 1.1.  A per-texel difference does not
 * split them: the walls' own reductions are sharpened and differ from a
 * box by up to 24 per texel against fog1's 14.  1.8 sits in the gap. */
#define RDTEX_AUTHORED_RATIO 1.8

/* The mean (R + G + B) / 3 of the w x h texels at px, rows of pitch texels */
static double meanRgb(const uint8_t *px, uint32_t pitch, uint32_t w, uint32_t h)
{
    uint64_t sum = 0;
    for (uint32_t y = 0; y < h; y++) {
        const uint8_t *row = px + (size_t)y * pitch * 4;
        for (uint32_t x = 0; x < w; x++) {
            sum += (uint64_t)row[x * 4] + row[x * 4 + 1] + row[x * 4 + 2];
        }
    }
    return w && h ? (double)sum / (3.0 * (double)w * (double)h) : 0.0;
}

/* Whether the levels 1..levels-1 in chain (each padded as rdtex_store_levels
 * lays them out under the base's padded w x h at base) are authored; *worst
 * gets the largest ratio.  ims: their sizes in the TIM2. */
static int levelsAuthored(const uint8_t *base, uint32_t w, uint32_t h, const uint8_t *chain,
                          uint32_t levels, const RdTexImage *ims, double *worst)
{
    const uint8_t *above = base;
    uint32_t aw = w, ah = h;
    *worst = 1.0;
    for (uint32_t l = 1; l < levels; l++) {
        const uint32_t lw = aw > 1 ? aw / 2 : 1, lh = ah > 1 ? ah / 2 : 1;
        const uint32_t iw = ims[l].w, ih = ims[l].h;
        const uint32_t rw = 2 * iw < ims[l - 1].w ? 2 * iw : ims[l - 1].w;
        const uint32_t rh = 2 * ih < ims[l - 1].h ? 2 * ih : ims[l - 1].h;
        const double a = meanRgb(above, aw, rw, rh), b = meanRgb(chain, lw, iw, ih);
        double r = (b + 1.0) / (a + 1.0);
        r = r < 1.0 ? 1.0 / r : r;
        *worst = r > *worst ? r : *worst;
        above = chain;
        chain += (size_t)lw * lh * 4;
        aw = lw;
        ah = lh;
    }
    return *worst > RDTEX_AUTHORED_RATIO;
}

/* Each texture's decision named once in the log */
static void logAuthored(const char *name, int authored, double worst, uint32_t levels)
{
    static uint32_t seen[256];
    static uint32_t nSeen;
    uint32_t hash = 2166136261u;
    for (const char *c = name ? name : "?"; *c; c++) {
        hash = (hash ^ (uint8_t)*c) * 16777619u;
    }
    for (uint32_t i = 0; i < nSeen; i++) {
        if (seen[i] == hash) {
            return;
        }
    }
    if (nSeen < 256) {
        seen[nSeen++] = hash;
    }
    rd__log("textures: \"%s\" %u mipmap levels, brightness ratio %.2f: %s", name ? name : "?",
            levels, worst,
            authored ? "authored, drawn at the GS's level"
                     : "reductions of the base, drawn at the GS's level in the Original preset");
}

/* ------------------------------------------------------ the stores
 *
 * A store makes or finds the entry and its rd texture at once and leaves
 * the decode to a job (rd_tex_decode.h): queued to the pool's workers with
 * a copy of the images' bytes, or run at once on this thread.  The job's
 * result goes into the texture at rdtex_settle, in the stores' order, by
 * the same calls the store made when it decoded before it returned.  A
 * store into a texture no draw of the last frame named keeps its job back
 * instead (rdtex__late_run, rd_tex_need.h). */

/* The bytes of one CLUT entry of an indexed image's CLUT format */
static uint32_t clutEntryBytes(uint32_t cpsm)
{
    switch (cpsm) {
    case RDTEX_PSMCT16:
    case RDTEX_PSMCT16S:
        return 2;
    case RDTEX_PSMCT24:
        return 3;
    default:
        return 4;
    }
}

/* The images a job decodes at most: the base, then the further levels
   rdtex__job_run decodes before it stops at the first that does not fit
   its padded size or does not decode */
static uint32_t jobImages(const RdTexJob *j)
{
    uint32_t w = j->pw, h = j->ph;
    uint32_t n = 1;
    for (; n < j->n; n++) {
        RdTexImage im = j->im[n];
        RdTexSrc src;
        int indexed;
        w = w > 1 ? w / 2 : 1;
        h = h > 1 ? h / 2 : 1;
        im.padW = w;
        im.padH = h;
        if (im.w > w || im.h > h || im.w == 0 || im.h == 0 || decodeCheck(&im, &src, &indexed)) {
            break;
        }
    }
    return n;
}

/* The job's images re-pointed into one copy of their texels and CLUTs, so
   the caller's may change before the job runs (a CLUT the levels share is
   copied once).  The decode reads at most rdtex_image_bytes of the texels
   and, for an indexed format, the CLUT entries below max(clutColors, 1)
   (rdtex_decode: an index past them is masked) and below the format's 16
   or 256 indices (a 256-entry CLUT's CSM1 order stays inside 256).  0, or -1 (no memory:
   the job unchanged) */
static int copySource(RdTexJob *j)
{
    const uint32_t n = jobImages(j);
    size_t pix[RDTEX_JOB_LEVELS], clut[RDTEX_JOB_LEVELS];
    int share[RDTEX_JOB_LEVELS]; /* the level whose CLUT copy it shares, or -1 */
    size_t total = 0;
    for (uint32_t l = 0; l < n; l++) {
        const RdTexImage *im = &j->im[l];
        RdTexSrc src;
        int indexed = 0;
        (void)decodeCheck(im, &src, &indexed); /* every level up to n decodes */
        pix[l] = rdtex_image_bytes(im->psm, im->w, im->h);
        clut[l] = 0;
        share[l] = -1;
        if (indexed) {
            for (uint32_t k = 0; k < l; k++) {
                if (clut[k] && j->im[k].clut == im->clut) {
                    share[l] = (int)k;
                    break;
                }
            }
            if (share[l] < 0) {
                /* the entries an index can reach: below max(clutColors, 1),
                   and below the format's 16 or 256 */
                const uint32_t most =
                    im->psm == RDTEX_PSMT8 || im->psm == RDTEX_PSMT8H ? 256u : 16u;
                uint32_t colors = im->clutColors ? im->clutColors : 1u;
                colors = colors < most ? colors : most;
                clut[l] = (size_t)colors * clutEntryBytes(im->cpsm);
            }
        }
        total += pix[l] + clut[l];
    }
    uint8_t *copy = malloc(total ? total : 1);
    if (!copy) {
        return -1;
    }
    const void *clutAt[RDTEX_JOB_LEVELS];
    uint8_t *at = copy;
    for (uint32_t l = 0; l < n; l++) {
        RdTexImage *im = &j->im[l];
        memcpy(at, im->pixels, pix[l]);
        im->pixels = at;
        at += pix[l];
        clutAt[l] = NULL; /* a format without a CLUT reads none */
        if (clut[l]) {
            memcpy(at, im->clut, clut[l]);
            clutAt[l] = at;
            at += clut[l];
        } else if (share[l] >= 0) {
            clutAt[l] = clutAt[share[l]];
        }
    }
    for (uint32_t l = 0; l < n; l++) {
        j->im[l].clut = clutAt[l];
    }
    j->n = n;
    j->src = copy;
    return 0;
}

void rdtex__job_run(RdTexJob *j)
{
    RdTexSrc src;
    /* the store checked the base: it decodes */
    if (rdtex_decode(&j->im[0], j->px, &src) != 0) {
        memset(j->px, 0, (size_t)j->pw * j->ph * 4);
        return;
    }
    if (j->texa != RDTEX_TEXA_REPLAY) {
        rdtex_apply_texa(j->px, (size_t)j->pw * j->ph, src, (RdTexA)j->texa);
    }
    j->levels = 1;
    j->worst = 1.0;
    j->authored = 0;
    if (j->n < 2 || !j->chain) {
        return;
    }
    /* each level padded as the base is: the GS addresses level l at
       2^(TW - l) x 2^(TH - l), the base's padded size halved */
    uint32_t w = j->pw, h = j->ph, levels = 1;
    uint8_t *at = j->chain;
    for (uint32_t l = 1; l < j->n; l++) {
        w = w > 1 ? w / 2 : 1;
        h = h > 1 ? h / 2 : 1;
        RdTexImage im = j->im[l];
        RdTexSrc ls;
        im.padW = w;
        im.padH = h;
        if (im.w > w || im.h > h || im.w == 0 || im.h == 0 || rdtex_decode(&im, at, &ls) != 0) {
            break;
        }
        if (j->texa != RDTEX_TEXA_REPLAY) {
            rdtex_apply_texa(at, (size_t)w * h, ls, (RdTexA)j->texa);
        }
        at += (size_t)w * h * 4;
        levels++;
    }
    j->levels = levels;
    /* authored levels take the GS's level in every preset; reductions of
       the base in the Original preset alone (RdTexRec.gsReduced) */
    j->authored = (uint8_t)(levels > 1 && levelsAuthored(j->px, j->pw, j->ph, j->chain, levels,
                                                         j->im, &j->worst));
}

static void freeJob(RdTexJob *j)
{
    free(j->px);
    free(j->chain);
    free(j->src);
    free(j);
}

void rdtex__job_finish(RdTexJob *j)
{
    const RdTex t = {j->texId};
    if (rd__tex_rec(t.id) != NULL) {
        if (j->update) {
            rd__update_texture_phases(t, j->px); /* same shape: re-expanded in place */
        } else if (rd__tex_take_pixels(t, j->px)) {
            j->px = NULL; /* the new texture's texels now */
        } else {
            rd_update_texture(t, j->px);
        }
        /* the levels as stored now, in one step: a store of the same texels
           and levels again uploads nothing; stored as one level, GS levels
           an earlier store gave the same texture go */
        const bool gs = j->n >= 2 && j->chain && j->levels > 1;
        rd__tex_set_levels(t, gs ? j->chain : NULL, gs ? j->levels : 0, !j->authored);
    }
    if (j->n >= 2 && j->chain && j->levels > 1) {
        logAuthored(j->name, j->authored, j->worst, j->levels);
    }
    freeJob(j);
}

/* ------------------------------------------- the decodes kept back */

static uint32_t s_late; /* RdTexRec.late in use */

uint32_t rdtex__late_count(void)
{
    return s_late;
}

void rdtex__late_free(RdTexRec *t)
{
    if (t->late) {
        freeJob(t->late);
        t->late = NULL;
        s_late--;
    }
}

/* j, its bytes copied, waits in place of the store before it */
static void lateKeep(RdTexRec *t, RdTexJob *j)
{
    if (t->late) {
        rdtex__late_free(t);
    }
    t->late = j;
    s_late++;
    rd__tex_need_changed(t);
}

void rdtex__late_run(RdTexRec *t)
{
    RdTexJob *j = t->late;
    if (!j) {
        return;
    }
    t->late = NULL;
    __atomic_store_n(&t->unnamed, 0, __ATOMIC_RELAXED);
    s_late--;
    __atomic_fetch_add(&s_tc.stats.late, 1u, __ATOMIC_RELAXED); /* on either thread */
    const uint8_t fresh = t->fresh; /* the change was counted at its store */
    rdtex__job_run(j);
    rdtex__job_finish(j);
    t->fresh = fresh;
}

void rdtex__late_all(void)
{
    for (uint32_t i = 0; s_late != 0u && i < RD_MAX_TEXTURES; i++) {
        rdtex__late_run(&g_rd.textures[i]);
    }
}

/* A store's job goes to its texture's: kept back while no draw names the
 * texture, or decoded (by a worker, or here) and in the settle order.  At
 * the store, from the caller's bytes; or beside a picture's reads kept until
 * they end (rd_beside.h), the bytes copied or the decode begun by then
 * (RdTexJob.begun) */
typedef struct StoreCommit {
    RdTexJob *j;
    uint32_t hint, tex1Lod; /* the sampler's (rd__tex_levels_hint) */
} StoreCommit;

static void storeCommit(void *data)
{
    const StoreCommit *k = data;
    RdTexJob *j = k->j;
    RdTexRec *rec = rd__tex_rec(j->texId);
    if (rec && k->hint) {
        rd__tex_levels_hint(rec, k->tex1Lod);
    }
    if (rec && j->begun == RDTEX_BEGUN_NOT && j->update && rec->unnamed &&
        (j->src || copySource(j) == 0)) {
        lateKeep(rec, j); /* no draw names it: decoded when one does */
        return;
    }
    if (rec) {
        rdtex__late_free(rec); /* an older store's */
    }
    s_tc.stats.decodes++;
    if (j->begun == RDTEX_BEGUN_EARLY) {
        s_tc.stats.pooled++;
        rdtex__decode_join(j);
        return;
    }
    const int pool = rdtex__decode_threads() > 0;
    const int queued = j->begun == RDTEX_BEGUN_NOT && pool &&
                       rdtex__decode_pending() < RDTEX_DECODE_QUEUE_MAX &&
                       (j->src || copySource(j) == 0);
    if (queued) {
        s_tc.stats.pooled++;
    } else {
        s_tc.stats.fallbacks += (uint32_t)pool;
        if (j->begun == RDTEX_BEGUN_NOT) {
            rdtex__job_run(j);
        }
    }
    if (queued || rdtex__decode_pending() > 0) {
        rdtex__decode_add(j, queued); /* after the jobs before it */
    } else {
        rdtex__job_finish(j);
    }
}

/* k's job before a picture's reads end: a worker takes it now, or it is
 * decoded now where no worker can; a texture no draw names keeps its bytes
 * alone (looked at beside the replay that says so: storeCommit decides) */
static void storeBegin(RdTexJob *j, const RdTexRec *rec)
{
    const bool unnamed = j->update && __atomic_load_n(&rec->unnamed, __ATOMIC_RELAXED) != 0;
    const bool room =
        rdtex__decode_threads() > 0 && rdtex__decode_pending() < RDTEX_DECODE_QUEUE_MAX;
    if ((unnamed || room) && copySource(j) == 0) {
        if (!unnamed && rdtex__decode_early(j)) {
            j->begun = RDTEX_BEGUN_EARLY;
        }
        return;
    }
    rdtex__job_run(j); /* from the caller's bytes */
    j->begun = RDTEX_BEGUN_RAN;
}

/* rdtex_store and rdtex_store_levels: n images, the base first */
static RdTex store(uint32_t id, uint32_t gen, int texa, const RdTexImage *ims, uint32_t n,
                   const RdTexSampler *smp, const char *debugName)
{
    rd__beside_or_wait();
    const RdTexImage *im = &ims[0];
    uint32_t pw = im->padW ? im->padW : im->w;
    uint32_t ph = im->padH ? im->padH : im->h;
    RdTexEntry *e = entryOf(id, texa);
    RdTexJob *j;
    RdTexSrc src;
    int indexed;

    rd__ledger_tex_asked(debugName);
    if (pw == 0 || ph == 0 || pw > 4096 || ph > 4096) {
        s_tc.stats.failures++;
        rd__ledger_tex_failed(debugName, RD_LEDGER_TEX_SIZE);
        return (RdTex){0};
    }
    j = calloc(1, sizeof(*j));
    if (j == NULL || (j->px = malloc((size_t)pw * ph * 4)) == NULL ||
        decodeCheck(im, &src, &indexed) != 0) {
        if (j) {
            free(j->px);
        }
        free(j);
        s_tc.stats.failures++;
        rd__ledger_tex_failed(debugName, RD_LEDGER_TEX_DECODE);
        return (RdTex){0};
    }
    if (texa != RDTEX_TEXA_REPLAY) {
        src = RD_TEXSRC_RGBA32; /* the TEXA baked into the alpha */
    }
    if (e == NULL) {
        for (uint32_t i = 0; i < RDTEX_MAX_ENTRIES; i++) {
            if (!s_tc.e[i].used) {
                e = &s_tc.e[i];
                break;
            }
        }
        if (e == NULL) {
            rd__log("the texture cache is full (%d entries)", RDTEX_MAX_ENTRIES);
            free(j->px);
            free(j);
            s_tc.stats.failures++;
            rd__ledger_tex_failed(debugName, RD_LEDGER_TEX_FULL);
            return (RdTex){0};
        }
        memset(e, 0, sizeof(*e));
        e->used = 1;
        e->id = id;
        e->texa = (uint16_t)texa;
        s_tc.stats.entries++;
    }
    if (e->tex.id != 0 && !e->replaced && rd__tex_rec(e->tex.id) != NULL && e->w == pw &&
        e->h == ph && e->src == (uint8_t)src) {
        /* same shape: re-expanded in place (rdtex__job_finish) */
        j->update = 1;
        s_tc.stats.updates++;
    } else {
        RdTex t;

        /* made with zero texels: the job's pixels replace them before
           anything reads them (rdtex_settle) */
        if (texa != RDTEX_TEXA_REPLAY) {
            t = rd_create_texture(pw, ph, NULL, (RdTexA)texa, debugName);
        } else {
            t = rd_create_texture_src(pw, ph, NULL, src, debugName);
        }
        if (t.id == 0) {
            free(j->px);
            free(j);
            freeEntry(e);
            s_tc.stats.failures++;
            rd__ledger_tex_failed(debugName, RD_LEDGER_TEX_CREATE);
            return (RdTex){0};
        }
        /* a replaced entry's new generation gets a texture of the game's
           own: the replacement was for the old one */
        releaseReplaced(e);
        if (rd__tex_rec(e->tex.id) != NULL) {
            retire(e->tex);
        }
        e->tex = t;
        e->w = pw;
        e->h = ph;
        e->src = (uint8_t)src;
        s_tc.stats.creates++;
    }
    e->gen = gen;
    if (smp) {
        e->smp = *smp;
    }
    /* the job */
    j->texId = e->tex.id;
    j->texa = texa;
    j->pw = pw;
    j->ph = ph;
    j->n = n < RDTEX_JOB_LEVELS ? n : RDTEX_JOB_LEVELS;
    memcpy(j->im, ims, j->n * sizeof(ims[0]));
    snprintf(j->name, sizeof(j->name), "%s", debugName ? debugName : "?");
    if (j->n >= 2) {
        /* the further levels' room, as the base's padded size halves */
        const size_t bytes = rd__gs_chain_bytes(pw, ph, j->n);
        j->chain = malloc(bytes ? bytes : 1);
    }
    const StoreCommit now = {j, smp != NULL, smp ? (uint32_t)smp->tex1Lod : 0u};
    /* a picture kept back goes first: its reads are open from here, so the
       test below says whether the change is kept, and the caller's bytes are
       taken now where it is */
    rd__picture_go();
    RdTexRec *rec = rd__tex_rec(e->tex.id);
    if (rec) {
        rec->own = j->n < 2 ? RD_TEX_OWN_NO : RD_TEX_OWN_UNKNOWN;
    }
    if (rec && rd__beside_would()) {
        if (j->n >= 2 && j->update && rd__tex_zoom_asks()) {
            /* a picture stored again and again (a CLUT's scroll): what
               rd__tex_zoom_close asks of its levels is known now, not after a
               wait for the replay that settles it */
            rdtex__job_run(j);
            j->begun = RDTEX_BEGUN_RAN;
            rec->own = j->chain && j->levels > 1 && j->authored ? RD_TEX_OWN_YES : RD_TEX_OWN_NO;
        } else {
            storeBegin(j, rec);
        }
    }
    /* the texels, the levels and the copy: the change waits with them */
    StoreCommit *k = rd__beside(storeCommit, sizeof(now),
                                (size_t)pw * ph * 4 + (j->n >= 2 ? (size_t)pw * ph * 2 : 0), true);
    if (k) {
        *k = now;
    } else {
        StoreCommit c = now;
        storeCommit(&c);
    }
    rd__ledger_tex_loaded(debugName);
    return e->tex;
}

RdTex rdtex_store(uint32_t id, uint32_t gen, int texa, const RdTexImage *im,
                  const RdTexSampler *smp, const char *debugName)
{
    return store(id, gen, texa, im, 1, smp, debugName);
}

RdTex rdtex_store_levels(uint32_t id, uint32_t gen, int texa, const RdTexImage *ims, uint32_t n,
                         const RdTexSampler *smp, const char *debugName)
{
    if (!ims || n == 0) {
        return (RdTex){0};
    }
    return store(id, gen, texa, ims, n, smp, debugName);
}

const RdTexSampler *rdtex_sampler(uint32_t id, int texa)
{
    RdTexEntry *e = entryOf(id, texa);

    return e ? &e->smp : NULL;
}

void rdtex_drop(uint32_t id)
{
    rd__beside_or_wait();
    for (uint32_t i = 0; i < RDTEX_MAX_ENTRIES; i++) {
        if (s_tc.e[i].used && s_tc.e[i].id == id) {
            freeEntry(&s_tc.e[i]);
        }
    }
}

void rdtex_frame_tick(void)
{
    rd__beside_or_wait();
    uint32_t keep = 0;

    s_tc.tick++;
    for (uint32_t i = 0; i < s_tc.nRetired; i++) {
        if (s_tc.tick - s_tc.retired[i].tick >= 2) {
            rd_destroy_texture(s_tc.retired[i].tex);
        } else {
            s_tc.retired[keep++] = s_tc.retired[i];
        }
    }
    s_tc.nRetired = keep;
}

void rdtex_reset(void)
{
    rd__texlock_wait();
    rdtex_settle(); /* no job outlives the entries (their textures are gone) */
    for (uint32_t i = 0; i < RDTEX_MAX_ENTRIES; i++) {
        if (s_tc.e[i].used) {
            releaseReplaced(&s_tc.e[i]);
        }
    }
    memset(s_tc.e, 0, sizeof(s_tc.e));
    s_tc.nRetired = 0;
    memset(&s_tc.stats, 0, sizeof(s_tc.stats));
}

/* ------------------------------------------------------- texture packs */

int rdtex_replacement_mips_from(const TexpackImage *src, TexpackImage *dst)
{
    if (!src || !dst || !src->blob || src->fmt != RD_TEXEL_RGBA8 || src->levels != 1 ||
        src->w == 0 || src->h == 0 || src->lv[0].data == NULL || src->lv[0].pitch != src->w * 4u) {
        return -1;
    }
    const uint32_t w = src->w, h = src->h;
    const size_t base = (size_t)w * h * 4;
    const size_t chain = rdtex_mip_chain_bytes(w, h);
    if (chain == 0) {
        return -1; /* 1 x 1: nothing to add */
    }
    uint8_t *blob = malloc(base + chain);
    if (!blob) {
        return -1;
    }
    memcpy(blob, src->lv[0].data, base);
    /* the pack's alpha is raw GS alpha (RD_TEXSRC_RGBA32): colour weighted
       by it, as the game's own Enhanced mips.  No alpha coverage is kept:
       PCSX2 keeps none for a pack's mips and the authors tune their alpha
       for that */
    const uint32_t n = rdtex_build_mip_chain(blob, w, h, blob + base, 1);
    TexpackImage *img = dst;
    *img = *src;
    img->blob = blob;
    img->bytes = base + chain;
    img->lv[0].data = blob;
    const uint8_t *p = blob + base;
    uint32_t lw = w, lh = h, levels = 1;
    for (uint32_t l = 1; l <= n && levels < TEXPACK_IMAGE_LEVELS; l++) {
        lw = lw > 1 ? lw / 2 : 1;
        lh = lh > 1 ? lh / 2 : 1;
        TexpackImageLevel *lv = &img->lv[levels++];
        lv->data = p;
        lv->w = lw;
        lv->h = lh;
        lv->pitch = lw * 4;
        lv->size = (size_t)lw * lh * 4;
        p += lv->size;
    }
    img->levels = levels;
    return 0;
}

int rdtex_replacement_mips(TexpackImage *img)
{
    TexpackImage out;

    if (rdtex_replacement_mips_from(img, &out) != 0) {
        return -1;
    }
    free(img->blob);
    *img = out;
    return 0;
}

int rdtex_replacement_refused(RdTex t)
{
    const RdTexRec *r = rd__tex_rec(t.id);

    return r != NULL && r->replacement && __atomic_load_n(&r->refused, __ATOMIC_RELAXED);
}

RdTex rdtex_create_replacement(TexpackImage *img, uint32_t uvW, uint32_t uvH, const char *debugName)
{
    rd__beside_or_wait();
    if (!g_rd.inited || !img || !img->blob || img->levels == 0 || img->w == 0 || img->h == 0) {
        return (RdTex){0};
    }
    const int block = rd__texel_is_block(img->fmt);
    if (!block && img->fmt != RD_TEXEL_RGBA8) {
        return (RdTex){0};
    }
    if (block && (!g_rd.hasDevice || !rhi_limits()->bcTextures)) {
        return (RdTex){0};
    }
    if (g_rd.hasDevice &&
        (img->w > rhi_limits()->maxTextureSize || img->h > rhi_limits()->maxTextureSize)) {
        rd__log("textures: \"%s\" is %ux%u, larger than this graphics card takes (%u)",
                debugName ? debugName : "?", img->w, img->h, rhi_limits()->maxTextureSize);
        return (RdTex){0};
    }
    /* the levels the device gets: never more than the full chain */
    uint32_t full = 1;
    for (uint32_t m = img->w > img->h ? img->w : img->h; m > 1; m >>= 1) {
        full++;
    }
    if (img->levels > full) {
        img->levels = full;
    }
    if (img->levels == 1 && (img->w > 1 || img->h > 1)) {
        if (!block) {
            /* minified replacements need levels to sample from (the pack
               is drawn mipmapped); a failure leaves one level */
            rdtex_replacement_mips(img);
        } else if (!s_tc.bcSingleLogged) {
            s_tc.bcSingleLogged = 1;
            rd__log("textures: compressed textures without mipmaps are drawn without them "
                    "(\"%s\" is the first)",
                    debugName ? debugName : "?");
        }
    }
    return rd__create_texture_replacement(img, uvW, uvH, debugName);
}

int rdtex_replace(uint32_t id, uint32_t gen, int texa, RdTex rep)
{
    RdTexEntry *e = entryOf(id, texa);

    if (e == NULL || e->gen != gen || rep.id == 0 || rd__tex_rec(rep.id) == NULL) {
        return -1;
    }
    {
        /* the game's texture's name, before the pack's takes its place */
        const RdTexRec *own = rd__tex_rec(e->tex.id);
        rd__ledger_tex_replaced(own != NULL && !own->replacement ? own->name
                                                                 : "(a pack's picture)");
    }
    if (e->tex.id != rep.id) {
        releaseReplaced(e); /* a replacement replaced again */
        if (rd__tex_rec(e->tex.id) != NULL) {
            retire(e->tex);
        }
    }
    e->tex = rep;
    e->replaced = 1;
    s_tc.stats.replaced++;
    return 0;
}

void rdtex_revert_replacements(void)
{
    rd__beside_or_wait();
    for (uint32_t i = 0; i < RDTEX_MAX_ENTRIES; i++) {
        if (s_tc.e[i].used && s_tc.e[i].replaced) {
            /* forgotten: the next bind misses (rdtex_find) and decodes the
               game's texture again */
            freeEntry(&s_tc.e[i]);
        }
    }
}

void rdtex_set_release_hook(RdTexReleaseFn fn)
{
    s_tc.release = fn;
}

const RdTexCacheStats *rdtex_stats(void)
{
    return &s_tc.stats;
}

/* --------------------------------------------------------------- sheet text
 * rd.h rd_create_texture_sheet: an R8 image of coverage with the style the
 * replay hands font_sheet_ps (rd_replay.c fillDrawCB, rd__overlay_draw).
 * At 1x the device holds the finished texels instead (rd__sheet_baked):
 * rd_upload.c bakes the dirty rectangle, grown by the rim's reach, through
 * rd__sheet_bake_rect into an RGBA8 texture with an apron
 * (ICO_SHEET_BAKE_AX/AY), and font_sheet_baked_ps reads four texels where
 * font_sheet_ps rebuilds each from a 14 x 10 coverage grid, 40 ms and more a
 * picture of menu text on a Mali-G52 (issue 173). */

/* the rim's falloff across (|dx|) and down (|dy|), per mille */
static const uint32_t kSheetWx[ICO_SHEET_RX + 1] = {ICO_SHEET_WX_0, ICO_SHEET_WX_1, ICO_SHEET_WX_2,
                                                    ICO_SHEET_WX_3, ICO_SHEET_WX_4, ICO_SHEET_WX_5,
                                                    ICO_SHEET_WX_6};
static const uint32_t kSheetWy[ICO_SHEET_RY + 1] = {ICO_SHEET_WY_0, ICO_SHEET_WY_1, ICO_SHEET_WY_2,
                                                    ICO_SHEET_WY_3, ICO_SHEET_WY_4};
_Static_assert(ICO_SHEET_BAKE_AX == ICO_SHEET_RX + 1 && ICO_SHEET_BAKE_AY == ICO_SHEET_RY + 1,
               "the apron's outermost texels are one past the rim's reach");

int rd__sheet_bake_scale(uint32_t scale)
{
    /* 1 (the 1x bake), 2 and 3.  Above 1x the rim is magnified as blocks
       (font.hlsl sheet_scaled): every value the shader holds is a whole
       number below 256, so the integers of rd__sheet_bake_scaled_rect are
       its values on any device, at every scale.  4 is not baked: its pages
       are 4096 x 2048 (8 MB of coverage, 34 MB baked), a 4K desktop's, whose
       card draws the shader anyway; 2 is the phone's at Resolution Auto or
       2x (a scene 2.1 times the PS2's height, port/ui/menu_font.c mfScale),
       3 the same phone's at the window's own resolution, each of its pages
       where the free memory allows (rd_sheet_pages.c); both are baked
       on the tile-based device classes only (RdProfile.sheetBake2x): where
       the shader is cheap the bake is a 4 to 18 MB upload on the render
       thread whenever new text appears, 10 to 111 ms a picture on a GTX 750
       Ti (issue 126), for the same bytes */
    return scale <= 1u || ((scale == 2u || scale == 3u) && g_rd.profile.sheetBake2x);
}

/* port/ui/menu_font.c mfScale's rounding: k texels (or output pixels) a GS
   line to whole strip texels a sheet texel, rounded up from a quarter past,
   1 .. ICO_SHEET_SCALE_MAX */
uint32_t rd__sheet_scale_for(float k)
{
    const float c = ceilf(k - 0.25f);
    if (!(c >= 1.0f)) {
        return 1u;
    }
    if (c >= (float)ICO_SHEET_SCALE_MAX) {
        return (uint32_t)ICO_SHEET_SCALE_MAX;
    }
    return (uint32_t)c;
}

/* Issue 188: font_sheet_ps (70k words, its two-pass twin among them) is in
   a set only where a strip of a scale that is not baked can be drawn: the
   game's menus at the scene's scale (mfScale: rd_get_scene_scale's height),
   the overlay's popups and the touch controls' labels at the output's
   pixels a y unit (the overlay's box is at most the output's height: the
   bound), or every scale with [dev] sheet_shader.  A scale reached later
   (Apply's resolution, a larger window) makes its pipeline on first use or
   in the display change's set (rd__display_pipelines). */
static bool shaderDraws(uint32_t scale)
{
    /* a page of 3x is baked where its memory allows: the shader stays in the
       set for one refused */
    return g_rd.sheetShader || scale == 3u || !rd__sheet_bake_scale(scale);
}

bool rd__sheet_shader_in_scene(void)
{
    float k = 1.0f;
    rd_get_scene_scale(NULL, &k);
    return shaderDraws(rd__sheet_scale_for(k));
}

bool rd__sheet_shader_in_overlay(void)
{
    const float k = (float)g_rd.settings.outputHeight / 448.0f;
    return shaderDraws(rd__sheet_scale_for(k));
}

void rd__sheet_set_words(char *out, size_t size)
{
    float k = 1.0f;
    rd_get_scene_scale(NULL, &k);
    const uint32_t sc = rd__sheet_scale_for(k);
    const uint32_t so = rd__sheet_scale_for((float)g_rd.settings.outputHeight / 448.0f);
    snprintf(out, size, "font_sheet_ps: the menus' text at %ux %s, the overlay's at %ux %s%s", sc,
             rd__sheet_shader_in_scene() ? "in the set" : "baked (not in the set)", so,
             rd__sheet_shader_in_overlay() ? "in the set" : "baked (not in the set)",
             g_rd.sheetShader ? " ([dev] sheet_shader)" : "");
}

int rd__sheet_baked(const RdTexRec *t)
{
    return t && t->kind == RD_TEXKIND_IMAGE && t->format == RD_TEXEL_SHEET &&
           rd__sheet_bake_scale(t->sheetScale) && !g_rd.sheetShader && !t->sheetShader &&
           (t->sheetScale != 3u || t->sheetFits);
}

uint32_t rd__tex_device_w(const RdTexRec *t)
{
    return rd__sheet_baked(t) ? t->w + 2u * ICO_SHEET_BAKE_AX : t->w;
}

uint32_t rd__tex_device_h(const RdTexRec *t)
{
    return rd__sheet_baked(t) ? t->h + 2u * ICO_SHEET_BAKE_AY : t->h;
}

uint32_t rd__tex_device_bytes(const RdTexRec *t)
{
    return rd__sheet_baked(t) ? 4u : rd__texel_bytes(t->format);
}

RhiFormat rd__tex_rhi_format(const RdTexRec *t)
{
    return rd__sheet_baked(t) ? RHI_FMT_RGBA8_UNORM : rd__texel_rhi_format(t->format);
}

/* sheet_text.hlsli sheet_quantise: v 0..255 to ICO_SHEET_LEVELS levels
   against the threshold th (32nds), on the 0..255 scale */
static uint32_t sheetQuantise(uint32_t v, uint32_t th)
{
    const uint32_t n = ICO_SHEET_LEVELS - 1u;
    const uint32_t q = (v * n * 32u + th * 255u) / (255u * 32u);
    return ((q < n ? q : n) * 255u + n / 2u) / n;
}

/* sheet_text.hlsli sheet_threshold: the Bayer entry of page texel (x, y)
   (the texel's coordinates as unsigned, low two bits: -1 is column 3, as
   the shader's (uint) of an int), 2 * entry + 1 in 32nds; with dither off
   ICO_SHEET_T_OFF */
static uint32_t sheetThreshold(int32_t x, int32_t y, uint32_t dither)
{
    static const uint32_t kRows[4] = {ICO_SHEET_BAYER_ROW0, ICO_SHEET_BAYER_ROW1,
                                      ICO_SHEET_BAYER_ROW2, ICO_SHEET_BAYER_ROW3};
    if (!dither) {
        return ICO_SHEET_T_OFF;
    }
    const uint32_t row = kRows[(uint32_t)y & 3u];
    return 2u * ((row >> (4u * ((uint32_t)x & 3u))) & 15u) + 1u;
}

/* sheet_text.hlsli sheet_texel: coverage c and rim r (0..255) under style
   at threshold th into an RGBA8 texel (grey, grey, grey, alpha in GS
   units) */
/* sheet_text.hlsli sheet_solid_threshold: th under ICO_SHEET_SOLID_ABOVE,
   plain rounding from it up (the dark band solid, the fringe dithered) */
static uint32_t sheetSolidThreshold(uint32_t a, uint32_t th)
{
    return a >= ICO_SHEET_SOLID_ABOVE ? ICO_SHEET_T_OFF : th;
}

static void sheetTexel(uint32_t c, uint32_t r, const uint8_t style[4], uint32_t th, uint8_t *o)
{
    const uint32_t rw = (r * style[0] + 32u) / 64u;
    const uint32_t a = style[0] != 0 ? (c > rw ? c : rw) : c;
    const uint32_t t = a != 0 ? (c * 255u + a / 2u) / a : 0u;
    th = sheetSolidThreshold(a, th);
    const uint32_t aq = sheetQuantise(a, th), tq = sheetQuantise(t, th);
    const uint32_t grey =
        ((uint32_t)style[1] * (255u - tq) + (uint32_t)style[2] * tq + 127u) / 255u;
    o[0] = o[1] = o[2] = (uint8_t)grey;
    o[3] = (uint8_t)((aq * 128u + 127u) / 255u);
}

_Static_assert(ICO_SHEET_T_OFF <= 31 && 31u * 255u < 255u * 32u,
               "every threshold leaves a texel without coverage or rim at level 0");

int rd__sheet_bake_rect(const uint8_t *cov, uint32_t w, uint32_t h, const uint8_t style[4],
                        int32_t x, int32_t y, int32_t rw, int32_t rh, uint8_t *out, size_t pitch)
{
    enum { NR = 2 * ICO_SHEET_RY + 1 }; /* the rows one output row's rim reads */

    if (rw <= 0 || rh <= 0) {
        return 1;
    }
    if (!cov || !style || !out || !w || !h || w > 0x7FFFFFFFu || h > 0x7FFFFFFFu) {
        return 0;
    }
    const int32_t W = (int32_t)w, H = (int32_t)h;
    /* the columns the rectangle's rims read, clipped to the page */
    const int32_t cx0 = x - ICO_SHEET_RX < 0 ? 0 : x - ICO_SHEET_RX;
    const int32_t cx1 = x + rw + ICO_SHEET_RX > W ? W : x + rw + ICO_SHEET_RX;
    /* each page row's largest c * wx for the rectangle's columns, in a ring
       of NR rows (row k in slot k % NR, made once as the output rows go
       down); ink: the row has coverage in [cx0, cx1) (else its maxima are 0
       and are not computed) */
    uint32_t *hm = malloc(sizeof(uint32_t) * NR * (size_t)rw);
    if (!hm) {
        return 0;
    }
    int32_t rowOf[NR];
    uint8_t ink[NR];
    for (int i = 0; i < NR; i++) {
        rowOf[i] = -1;
        ink[i] = 0;
    }
    for (int32_t yy = y; yy < y + rh; yy++) {
        int any = 0;
        for (int32_t k = yy - ICO_SHEET_RY; k <= yy + ICO_SHEET_RY; k++) {
            if (k < 0 || k >= H) {
                continue;
            }
            const int slot = k % NR;
            if (rowOf[slot] != k) {
                rowOf[slot] = k;
                const uint8_t *row = cov + (size_t)k * w;
                int32_t c = cx0;
                while (c < cx1 && row[c] == 0) {
                    c++;
                }
                ink[slot] = c < cx1;
                uint32_t *hr = hm + (size_t)slot * (size_t)rw;
                for (int32_t i = 0; ink[slot] && i < rw; i++) {
                    const int32_t xx = x + i;
                    const int32_t k0 = xx - ICO_SHEET_RX < 0 ? 0 : xx - ICO_SHEET_RX;
                    const int32_t k1 = xx + ICO_SHEET_RX >= W ? W - 1 : xx + ICO_SHEET_RX;
                    uint32_t m = 0;
                    for (int32_t kk = k0; kk <= k1; kk++) {
                        const uint32_t v = row[kk] * kSheetWx[kk < xx ? xx - kk : kk - xx];
                        m = v > m ? v : m;
                    }
                    hr[i] = m;
                }
            }
            any |= ink[slot];
        }
        uint8_t *o = out + (size_t)(yy - y) * pitch;
        if (!any) {
            /* no coverage within the rim's reach of the row (the row's
               own is in it): every texel is c = 0, r = 0, the same at
               every threshold (quantise(0, th) is 0 for th <= 31) */
            uint8_t zero[4];
            sheetTexel(0, 0, style, ICO_SHEET_T_OFF, zero);
            for (int32_t i = 0; i < rw; i++, o += 4) {
                memcpy(o, zero, 4);
            }
            continue;
        }
        const uint8_t *crow = yy >= 0 && yy < H ? cov + (size_t)yy * w : NULL;
        for (int32_t i = 0; i < rw; i++, o += 4) {
            const int32_t xx = x + i;
            uint32_t m = 0;
            for (int32_t k = yy - ICO_SHEET_RY; k <= yy + ICO_SHEET_RY; k++) {
                if (k < 0 || k >= H || !ink[k % NR]) {
                    continue;
                }
                const uint32_t v = hm[(size_t)(k % NR) * (size_t)rw + (size_t)i] *
                                   kSheetWy[k < yy ? yy - k : k - yy];
                m = v > m ? v : m;
            }
            const uint32_t c = crow && xx >= 0 && xx < W ? crow[xx] : 0u;
            sheetTexel(c, (m + 500000u) / 1000000u, style, sheetThreshold(xx, yy, style[3]), o);
        }
    }
    free(hm);
    return 1;
}

/* sheet_text.hlsli sheet_rim_level: the rim r's level alone (no letters)
   under the style's weight at threshold th */
static uint32_t sheetRimLevel(uint32_t r, const uint8_t style[4], uint32_t th)
{
    const uint32_t a = style[0] != 0 ? (r * style[0] + 32u) / 64u : 0u;
    return sheetQuantise(a, sheetSolidThreshold(a, th));
}

/* floor(v / d) for d > 0, as the shader keeps its operands positive */
static int32_t sheetFloorDiv(int32_t v, int32_t d)
{
    return v >= 0 ? v / d : -((-v + d - 1) / d);
}

int rd__sheet_bake_scaled_rect(const uint8_t *tex, uint32_t w, uint32_t h, const uint8_t style[4],
                               uint32_t scale, int32_t x, int32_t y, int32_t rw, int32_t rh,
                               uint8_t *out, size_t pitch)
{
    if (rw <= 0 || rh <= 0) {
        return 1;
    }
    if (!tex || !style || !out || !w || h < 2 || w > 0x7FFFFFFFu || h > 0x7FFFFFFFu || scale < 2u ||
        scale > ICO_SHEET_SCALE_MAX) {
        return 0;
    }
    const int32_t W = (int32_t)w, HH = (int32_t)(h / 2u), S = (int32_t)scale;
    /* a texel without coverage whose sheet texel's rim is 0: c 0 and the
       level 0 (quantise(0, th) is 0 for th <= 31), so its grey is the rim
       level and its alpha 0 at any threshold (sheet_texel_scaled with tq 0,
       cq 0) */
    uint8_t blank[4];
    blank[0] = blank[1] = blank[2] = (uint8_t)(((uint32_t)style[1] * 255u + 127u) / 255u);
    blank[3] = 0;
    for (int32_t yy = y; yy < y + rh; yy++) {
        uint8_t *o = out + (size_t)(yy - y) * pitch;
        /* the sheet row the texel lies in (sheet_scaled: floor(p / s)) */
        const int32_t qy1 = sheetFloorDiv(yy, S);
        /* the coverage row: the top half only (sheet_cov4 and the in-half
           test), 0 outside the texture */
        const uint8_t *crow = yy >= 0 && yy < HH ? tex + (size_t)yy * w : NULL;
        /* a row whose coverage and whose sheet row's rim are 0 across the
           page (most rows: the shelves' gaps, the empty bands) is blank */
        int ink = 0;
        for (int32_t k = 0; crow && k < W && !ink; k++) {
            ink = crow[k] != 0;
        }
        {
            const int32_t ty = qy1 * S;
            const uint8_t *rr = ty >= 0 && ty < HH ? tex + (size_t)(HH + ty) * w : NULL;
            for (int32_t k = 0; rr && k < W && !ink; k++) {
                ink = rr[k] != 0;
            }
        }
        if (!ink) {
            for (int32_t i = 0; i < rw; i++, o += 4) {
                memcpy(o, blank, 4);
            }
            continue;
        }
        for (int32_t i = 0; i < rw; i++, o += 4) {
            const int32_t xx = x + i;
            /* the rim: the level of the sheet texel q the texel lies in,
               at its own Bayer threshold, magnified as blocks (font.hlsl
               sheet_scaled); 0 where q s is outside the top half's texels */
            const int32_t qx = sheetFloorDiv(xx, S);
            const int32_t tx = qx * S, ty = qy1 * S;
            const uint32_t r = tx >= 0 && tx < W && ty >= 0 && ty < HH
                                   ? tex[(size_t)(HH + ty) * w + (size_t)tx]
                                   : 0u;
            const uint32_t th0 = sheetThreshold(qx, qy1, style[3]);
            const uint32_t rm = sheetRimLevel(r, style, th0);
            const uint32_t la = (rm * 128u + 127u) / 255u;
            const uint32_t c = crow && xx >= 0 && xx < W ? crow[xx] : 0u;
            if (c == 0u && rm == 0u) {
                memcpy(o, blank, 4);
                continue;
            }
            /* sheet_texel_scaled at that threshold */
            const uint32_t a = c > rm ? c : rm;
            const uint32_t th = sheetSolidThreshold(a, th0);
            const uint32_t t = a != 0 ? (c * 255u + a / 2u) / a : 0u;
            const uint32_t cq = sheetQuantise(c, th), tq = sheetQuantise(t, th);
            const uint32_t grey =
                ((uint32_t)style[1] * (255u - tq) + (uint32_t)style[2] * tq + 127u) / 255u;
            const uint32_t af = (cq * 128u + 127u) / 255u;
            o[0] = o[1] = o[2] = (uint8_t)grey;
            o[3] = (uint8_t)(la > af ? la : af);
        }
    }
    return 1;
}

int rd__sheet_bake_texels(const RdTexRec *t, int32_t x, int32_t y, int32_t rw, int32_t rh,
                          uint8_t *out, size_t pitch)
{
    if (!t) {
        return 0;
    }
    return t->sheetScale > 1
               ? rd__sheet_bake_scaled_rect(t->pixels, t->w, t->h, t->sheet, t->sheetScale, x, y,
                                            rw, rh, out, pitch)
               : rd__sheet_bake_rect(t->pixels, t->w, t->h, t->sheet, x, y, rw, rh, out, pitch);
}

void rd__sheet_bake_grow(const RdTexRec *t, uint32_t dw, uint32_t dh, uint32_t *rx, uint32_t *ry,
                         uint32_t *rw, uint32_t *rh)
{
    /* the changed rectangle [x0, x1) x [y0, y1) in the texture's texels */
    const int64_t x0 = *rx, y0 = *ry, x1 = x0 + *rw, y1 = y0 + *rh;
    int64_t px0, px1, py0, py1; /* the page texels to bake again */
    if (t->sheetScale <= 1) {
        /* every texel whose rim reads a changed one: the apron's reach (the
           rim's and one) round it */
        px0 = x0 - ICO_SHEET_BAKE_AX;
        px1 = x1 + ICO_SHEET_BAKE_AX;
        py0 = y0 - ICO_SHEET_BAKE_AY;
        py1 = y1 + ICO_SHEET_BAKE_AY;
    } else {
        /* a texel reads its own coverage and the rim of the sheet texel q
           it lies in, kept at texel q s of the bottom half: a changed rim
           row hh + r moves the texels of rows r .. r + s - 1; the 2 s each
           way (the bottom half's own texels with them) is the reach of the
           bilinear magnification before v0.11.1, kept: wider than the
           blocks need, never narrower */
        const int64_t g = 2 * (int64_t)t->sheetScale, hh = t->h / 2u;
        px0 = x0 - g;
        px1 = x1 + g;
        py0 = y0 - g;
        py1 = y1 + g;
        if (y1 > hh) {
            const int64_t r0 = (y0 > hh ? y0 : hh) - hh - g, r1 = y1 - hh + g;
            py0 = r0 < py0 ? r0 : py0;
            py1 = r1 > py1 ? r1 : py1;
        }
    }
    /* in the device's texels (the page's (x, y) at (x + AX, y + AY)),
       clipped to the texture */
    int64_t dx0 = px0 + ICO_SHEET_BAKE_AX, dx1 = px1 + ICO_SHEET_BAKE_AX;
    int64_t dy0 = py0 + ICO_SHEET_BAKE_AY, dy1 = py1 + ICO_SHEET_BAKE_AY;
    dx0 = dx0 < 0 ? 0 : dx0;
    dy0 = dy0 < 0 ? 0 : dy0;
    dx1 = dx1 > dw ? dw : dx1;
    dy1 = dy1 > dh ? dh : dy1;
    *rx = (uint32_t)dx0;
    *ry = (uint32_t)dy0;
    *rw = dx1 > dx0 ? (uint32_t)(dx1 - dx0) : 0u;
    *rh = dy1 > dy0 ? (uint32_t)(dy1 - dy0) : 0u;
}

void rd__sheet_bake_rows(const RdTexRec *t, uint32_t *ry, uint32_t *rh)
{
    const uint32_t end = t->h / 2u + 2u * ICO_SHEET_BAKE_AY;
    if (t->sheetScale > 1u && *ry + *rh > end) {
        *rh = *ry < end ? end - *ry : 1u;
    }
}

uint32_t rd__sheet_dirty_row(const RdTexRec *t, uint32_t y, uint32_t h)
{
    const uint32_t hh = t->h / 2u;
    return t->format == RD_TEXEL_SHEET && t->sheetScale > 1u && t->rhi.id && t->sheetBaked &&
                   rd__sheet_baked(t) && y >= hh && y + h <= 2u * hh
               ? y - hh
               : y;
}

/* t's texels uploaded whole at the next replay */
static void sheetDirtyAll(RdTexRec *t)
{
    rd__hold_tex_changed(t, RD_HOLD_TEX_SHEET); /* the paused scene's hold (rd_hold.h) */
    if (!t->dirty) {
        g_rd.texDirtyCount++;
    }
    t->dirty = 1;
    t->dirtyX0 = t->dirtyY0 = 0;
    t->dirtyX1 = t->w;
    t->dirtyY1 = t->h;
}

void rd__set_sheet_shader(bool on)
{
    if (g_rd.sheetShader == on) {
        return;
    }
    g_rd.sheetShader = on;
    for (uint32_t i = 0; g_rd.textures && i < RD_MAX_TEXTURES; i++) {
        RdTexRec *t = &g_rd.textures[i];
        if (rd__tex_live(t) && t->kind == RD_TEXKIND_IMAGE && t->format == RD_TEXEL_SHEET &&
            rd__sheet_bake_scale(t->sheetScale)) {
            sheetDirtyAll(t);
        }
    }
}

void rd__set_sheet_bake_2x(bool on)
{
    if (g_rd.profile.sheetBake2x == on) {
        return;
    }
    g_rd.profile.sheetBake2x = on;
    for (uint32_t i = 0; g_rd.textures && i < RD_MAX_TEXTURES; i++) {
        RdTexRec *t = &g_rd.textures[i];
        if (rd__tex_live(t) && t->kind == RD_TEXKIND_IMAGE && t->format == RD_TEXEL_SHEET &&
            (t->sheetScale == 2u || t->sheetScale == 3u)) {
            sheetDirtyAll(t);
        }
    }
}

static void sheetStyleSet(RdTexRec *t, const RdSheetStyle *style)
{
    static const RdSheetStyle kDefault = {1, 0, 0xFF, 1, 0, 1};
    const RdSheetStyle *s = style ? style : &kDefault;
    t->sheet[0] = s->rimOn ? (s->rimWeight && s->rimWeight < 64 ? s->rimWeight : 64) : 0;
    t->sheet[1] = s->rimLevel;
    t->sheet[2] = s->fillLevel;
    t->sheet[3] = s->dither ? 1 : 0;
    t->sheetScale = s->scale > ICO_SHEET_SCALE_MAX ? ICO_SHEET_SCALE_MAX : s->scale ? s->scale : 1;
}

/* rd__sheet_page_ask and rd_set_texture_sheet_style kept (rd_beside.h) */
typedef struct SheetSet {
    RdTex tex;
    uint8_t ask, given; /* the first; a style was given */
    RdSheetStyle style;
} SheetSet;

static void sheetLater(void *data)
{
    const SheetSet *k = data;
    if (!k->ask) {
        rd_set_texture_sheet_style(k->tex, k->given ? &k->style : NULL);
        return;
    }
    RdTexRec *r = rd__tex_rec(k->tex.id);
    if (r) {
        rd__sheet_page_ask(r);
    }
}

RdTex rd_create_texture_sheet(uint32_t w, uint32_t h, const uint8_t *coverage,
                              const RdSheetStyle *style, const char *name)
{
    RdTex t = rd__create_texture_fmt(w, h, coverage, RD_TEXEL_SHEET, RD_TEXSRC_RGBA32,
                                     name ? name : "sheet");
    RdTexRec *r = rd__tex_rec(t.id);
    if (r) {
        sheetStyleSet(r, style);
        SheetSet *k = rd__beside(sheetLater, sizeof(*k), 0, true);
        if (k) {
            k->tex = t;
            k->ask = 1;
        } else {
            rd__sheet_page_ask(r);
        }
    } else if (g_rd.inited && w && h) {
        rdtex_text_upload_failed(name ? name : "sheet", w, h, RD_TEXEL_SHEET,
                                 "no texture slot or memory");
    }
    return t;
}

/* The rim at sheet resolution, as the 1x shader makes it, over the sheet
   texels that the rectangle touches */
void rd_sheet_rim(const uint8_t *cov, uint32_t w, uint32_t h, uint32_t scale, int32_t x, int32_t y,
                  int32_t rw, int32_t rh, uint8_t *rim)
{
    const int32_t s = scale < 1                     ? 1
                      : scale > ICO_SHEET_SCALE_MAX ? ICO_SHEET_SCALE_MAX
                                                    : (int)scale;
    const int32_t x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
    const int32_t x1 = x + rw > (int32_t)w ? (int32_t)w : x + rw;
    const int32_t y1 = y + rh > (int32_t)h ? (int32_t)h : y + rh;
    if (!cov || !rim || x0 >= x1 || y0 >= y1) {
        return;
    }
    /* the sheet texels: those the rectangle touches (qx0..qx1 - 1 across,
       qy0..qy1 - 1 down), and their coverage's reach round them, clipped to
       the sheet (sw x sh) */
    const int32_t sw = ((int32_t)w + s - 1) / s, sh = ((int32_t)h + s - 1) / s;
    const int32_t qx0 = x0 / s, qx1 = (x1 + s - 1) / s, qy0 = y0 / s, qy1 = (y1 + s - 1) / s;
    const int32_t cx0 = qx0 - ICO_SHEET_RX < 0 ? 0 : qx0 - ICO_SHEET_RX;
    const int32_t cx1 = qx1 + ICO_SHEET_RX > sw ? sw : qx1 + ICO_SHEET_RX;
    const int32_t cy0 = qy0 - ICO_SHEET_RY < 0 ? 0 : qy0 - ICO_SHEET_RY;
    const int32_t cy1 = qy1 + ICO_SHEET_RY > sh ? sh : qy1 + ICO_SHEET_RY;
    const int32_t cw = cx1 - cx0, ch = cy1 - cy0, ow = qx1 - qx0;
    uint32_t *c = malloc(sizeof(uint32_t) * (size_t)cw * (size_t)ch);
    uint32_t *hm = malloc(sizeof(uint32_t) * (size_t)ow * (size_t)ch);
    if (!c || !hm) {
        free(c);
        free(hm);
        return;
    }
    /* each sheet texel's coverage: the mean of its s x s texels (0 outside
       the coverage), rounded */
    const uint32_t n = (uint32_t)(s * s);
    for (int32_t qy = cy0; qy < cy1; qy++) {
        for (int32_t qx = cx0; qx < cx1; qx++) {
            uint32_t sum = 0;
            for (int32_t yy = qy * s; yy < qy * s + s && yy < (int32_t)h; yy++) {
                for (int32_t xx = qx * s; xx < qx * s + s && xx < (int32_t)w; xx++) {
                    sum += cov[(size_t)yy * w + (size_t)xx];
                }
            }
            c[(size_t)(qy - cy0) * (size_t)cw + (size_t)(qx - cx0)] = (sum + n / 2u) / n;
        }
    }
    /* the 1x dilation, separable (a max commutes with a non-negative
       factor): each row's largest c * wx across, then down with wy */
    for (int32_t qy = cy0; qy < cy1; qy++) {
        for (int32_t qx = qx0; qx < qx1; qx++) {
            uint32_t m = 0;
            for (int32_t k = qx - ICO_SHEET_RX; k <= qx + ICO_SHEET_RX; k++) {
                if (k >= cx0 && k < cx1) {
                    const uint32_t v = c[(size_t)(qy - cy0) * (size_t)cw + (size_t)(k - cx0)] *
                                       kSheetWx[k < qx ? qx - k : k - qx];
                    m = v > m ? v : m;
                }
            }
            hm[(size_t)(qy - cy0) * (size_t)ow + (size_t)(qx - qx0)] = m;
        }
    }
    for (int32_t qy = qy0; qy < qy1; qy++) {
        for (int32_t qx = qx0; qx < qx1; qx++) {
            uint32_t m = 0;
            for (int32_t k = qy - ICO_SHEET_RY; k <= qy + ICO_SHEET_RY; k++) {
                if (k >= cy0 && k < cy1) {
                    const uint32_t v = hm[(size_t)(k - cy0) * (size_t)ow + (size_t)(qx - qx0)] *
                                       kSheetWy[k < qy ? qy - k : k - qy];
                    m = v > m ? v : m;
                }
            }
            /* the value over the sheet texel's texels */
            const uint8_t r = (uint8_t)((m + 500000u) / 1000000u);
            for (int32_t yy = qy * s; yy < qy * s + s && yy < (int32_t)h; yy++) {
                for (int32_t xx = qx * s; xx < qx * s + s && xx < (int32_t)w; xx++) {
                    rim[(size_t)yy * w + (size_t)xx] = r;
                }
            }
        }
    }
    free(c);
    free(hm);
}

void rd_set_texture_sheet_style(RdTex t, const RdSheetStyle *style)
{
    if (rd__beside_would()) {
        SheetSet *k = rd__beside(sheetLater, sizeof(*k), 0, true);
        if (k) {
            k->tex = t;
            k->given = style != NULL;
            k->style = style ? *style : k->style;
            return;
        }
    }
    rd__texlock_wait(); /* a page to upload again: after a picture kept back */
    RdTexRec *r = rd__tex_rec(t.id);
    if (r && r->kind == RD_TEXKIND_IMAGE && r->format == RD_TEXEL_SHEET) {
        const uint8_t before[5] = {r->sheet[0], r->sheet[1], r->sheet[2], r->sheet[3],
                                   r->sheetScale};
        const int baked = rd__sheet_baked(r);
        sheetStyleSet(r, style);
        if (r->sheetScale != before[4]) {
            r->sheetFits = 0;
            rd__sheet_page_ask(r);
        }
        const uint8_t after[5] = {r->sheet[0], r->sheet[1], r->sheet[2], r->sheet[3],
                                  r->sheetScale};
        /* a baked page holds its style in its texels: baked again whole (a
           menu-language change), when a draw samples it (rd_tex_need.h: a
           picture uploads the pages it draws, not every page at once); a
           page the shader draws (scale 4, or under ICO_RD_SHEET_SHADER) has
           the style as the draw's uniform */
        if ((baked || rd__sheet_baked(r)) && memcmp(before, after, sizeof(before)) != 0) {
            sheetDirtyAll(r);
            rd__tex_need_changed(r);
        }
    }
}

static int s_textUploadLogged; /* rdtex_text_upload_failed: the line is written */

int rdtex_text_upload_failed(const char *name, uint32_t w, uint32_t h, uint8_t format,
                             const char *reason)
{
    if (!rd__texel_is_coverage(format) || s_textUploadLogged) {
        return 0;
    }
    s_textUploadLogged = 1;
    rd__log("text: a menu texture could not be uploaded (%s: \"%s\", %ux%u); text drawn from it "
            "is missing (reported once)",
            reason ? reason : "unknown", name ? name : "texture", w, h);
    return 1;
}
