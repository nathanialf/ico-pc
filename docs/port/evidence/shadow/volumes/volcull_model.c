/* volcull_model.c <probe dir>: whether whole shadow volumes, or the parts of them in screen
 * tiles, could be left out exactly because they lie wholly in front of or wholly behind the
 * scene's depth (docs/port/RENDER_PERF_4.md, "Shadow volumes wholly in front or behind, counted").
 *
 * Inputs, made by the replay tool with volcull_probe.patch applied (a measurement patch, never
 * committed to the sources: SQ_PROBE=<dir>, the lists after the volumes made NOPs): strips.bin,
 * every tagged volume strip as Shadow.c sent it (before the exact pairs' cut); depth.f32, the
 * volumes' depth target read back (so the depth they test against); zw.bin, every command before
 * the first strip that may write that depth, with the GS bounds of each mesh batch where the
 * culler's proof (rd__vis_gs_bounds) gives one.
 *
 * The raster is volume_account.c's (Vulkan's rules, 8 subpixel bits, texel centres, top-left
 * ties, GEQUAL or GREATER against the stored depth).  Per prism (tags 8 p + 1 .. 8 p + 8): its
 * least and largest depth over its corners and its screen box.  Counted, as samples rasterised
 * and samples passing the depth test:
 *   - whole prisms wholly in front (least depth >= the stored depth's largest over the box grown
 *     by a texel) or wholly behind (largest depth < the stored depth's least there);
 *   - per tile of 4 .. 64 texels: the prism's samples in tiles where its least depth >= the
 *     tile's largest stored depth (in front) or its largest < the tile's least (behind): the
 *     true depth's tile range, so an upper limit on any bound a CPU could hold;
 *   - the same after the exact pairs' cut, a closed unit being the prisms joined by cut pairs
 *     (a prism that lost a face to the cut is no longer closed alone);
 *   - in front by a CPU bound from above: per tile, the largest of the depth clears and of each
 *     depth writer's GS Z bound over the tiles its box touches; a writer without a bound sets
 *     every tile to the top (variants: skinned draws or every unbounded writer left out, to show
 *     what bounding them would be worth; those variants are not conservative). */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define RDC_SKINNED_ 24

typedef struct {
    uint16_t x, y;
    uint32_t z;
    uint8_t rgba[4];
    float u, v;
} V;

static float gsDepth(uint32_t z, float scale)
{
    if (scale < 1.5e-10f) {
        if (z >= 0xFFFF0000u) return (1.0f - 1.0f / 256.0f) + (float)(z - 0xFFFF0000u) * (1.0f / 16777216.0f);
        return (float)z * scale;
    }
    const uint32_t zmax = scale < 1.0e-9f ? 0xFFFFFFFFu : (uint32_t)(1.0f / scale) - 1u;
    return (float)(z < zmax ? z : zmax) * scale;
}

static int W, H;
uint64_t g_zeroArea, g_boxFail, g_boxFailS;
static float *D;
static double XOFF, YOFF;

typedef void (*FragFn)(int px, int pass, void *u);

/* rasterise a triangle: corners in texels as 8-bit fixed point */
static void raster(const double tx[3], const double ty[3], const float dz[3], int ztst, FragFn fn, void *u)
{
    int64_t X[3], Y[3];
    for (int k = 0; k < 3; k++) {
        X[k] = llround(tx[k] * 256.0);
        Y[k] = llround(ty[k] * 256.0);
    }
    int64_t area = (X[1] - X[0]) * (Y[2] - Y[0]) - (X[2] - X[0]) * (Y[1] - Y[0]);
    extern uint64_t g_zeroArea, g_boxFail, g_boxFailS;
    if (area == 0) { g_zeroArea++; return; }
    int o[3] = {0, 1, 2};
    if (area < 0) { o[1] = 2; o[2] = 1; area = -area; }
    int64_t ax = X[o[0]], ay = Y[o[0]], bx = X[o[1]], by = Y[o[1]], cx = X[o[2]], cy = Y[o[2]];
    float za = dz[o[0]], zb = dz[o[1]], zc = dz[o[2]];
    int64_t mnx = ax < bx ? ax : bx; if (cx < mnx) mnx = cx;
    int64_t mxx = ax > bx ? ax : bx; if (cx > mxx) mxx = cx;
    int64_t mny = ay < by ? ay : by; if (cy < mny) mny = cy;
    int64_t mxy = ay > by ? ay : by; if (cy > mxy) mxy = cy;
    int x0 = (int)((mnx - 128) / 256) - 1, x1 = (int)((mxx - 128) / 256) + 1;
    int y0 = (int)((mny - 128) / 256) - 1, y1 = (int)((mxy - 128) / 256) + 1;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > W - 1) x1 = W - 1;
    if (y1 > H - 1) y1 = H - 1;
    /* edges a->b, b->c, c->a; with y down and area > 0 (as computed) the inside is E >= 0 where
     * E(p) = (p - a) x (b - a) ... use E_ab(p) = (bx-ax)(py-ay) - (by-ay)(px-ax) */
    int64_t ex[3][2] = {{ax, ay}, {bx, by}, {cx, cy}};
    int64_t A[3], B[3], C[3];
    int tl[3];
    for (int e = 0; e < 3; e++) {
        int64_t sx = ex[e][0], sy = ex[e][1], dx = ex[(e + 1) % 3][0], dy = ex[(e + 1) % 3][1];
        /* E(p) = (dx-sx)(py-sy) - (dy-sy)(px-sx); for our orientation inside has E <= 0 or >= 0 */
        A[e] = -(dy - sy);
        B[e] = (dx - sx);
        C[e] = -(A[e] * sx + B[e] * sy);
        /* top-left: with this sign convention a "top" edge is horizontal with the inside below,
         * a "left" edge has the inside to its right; decided by the edge normal (A, B) */
        tl[e] = (A[e] > 0) || (A[e] == 0 && B[e] > 0) ? 1 : 0;
    }
    /* orientation: test the centroid sign */
    int64_t gx = (ax + bx + cx) / 3, gy = (ay + by + cy) / 3;
    int sgn = (A[0] * gx + B[0] * gy + C[0]) >= 0 ? 1 : -1;
    double inv = 1.0 / (double)area;
    for (int y = y0; y <= y1; y++) {
        int64_t py = (int64_t)y * 256 + 128;
        for (int x = x0; x <= x1; x++) {
            int64_t px = (int64_t)x * 256 + 128;
            int64_t e[3];
            int in = 1;
            for (int k = 0; k < 3 && in; k++) {
                e[k] = sgn * (A[k] * px + B[k] * py + C[k]);
                if (e[k] < 0 || (e[k] == 0 && !(sgn > 0 ? tl[k] : !tl[k]))) in = 0;
            }
            if (!in) continue;
            /* barycentrics: e[1] is opposite a (edge b->c), e[2] opposite b, e[0] opposite c */
            double la = (double)e[1] * inv, lb = (double)e[2] * inv, lc = (double)e[0] * inv;
            float fz = (float)(la * za + lb * zb + lc * zc);
            float sd = D[(size_t)y * W + x];
            int pass = ztst == 2 ? fz >= sd : ztst == 3 ? fz > sd : 1;
            fn(y * W + x, pass, u);
        }
    }
}

/* ---- VOLCULL opportunity: per prism (tag group), whole box and per tile, against the true depth ---- */
#define NT 5
static const int TS[NT] = {4, 8, 16, 32, 64};
static float *tmn[NT], *tmx[NT];
static int tw_[NT], th_[NT];
typedef struct { uint32_t list, idx, type, kind; double lo[3], hi[3]; } ZW;
static ZW *ZWR; static long NZW;
#define NU 3 /* realistic bounds: 0 every writer, 1 skinned left out, 2 unbounded left out */
static float *ub[NU][NT];
typedef struct {
    float dmin, dmax;
    uint64_t ur[NU][NT], up[NU][NT];
    int boxFront, boxBehind;
    uint64_t r, p;
    uint64_t tr[NT][3], tp[NT][3]; /* 0 front, 1 behind, 2 needed */
    int sign;
} PA;
typedef struct { float dmin; uint64_t r, p, tr[NT], tp[NT], ur[NT], up[NT]; } QA;
static void qfrag(int px, int pass, void *u)
{
    QA *a = u;
    a->r++; a->p += pass;
    int x = px % W, y = px / W;
    for (int k = 0; k < NT; k++) {
        int t = (y / TS[k]) * tw_[k] + x / TS[k];
        if (a->dmin >= tmx[k][t]) { a->tr[k]++; a->tp[k] += pass; }
        if (a->dmin >= ub[0][k][t]) { a->ur[k]++; a->up[k] += pass; }
    }
}
static int ufind(int *par, int i) { while (par[i] != i) { par[i] = par[par[i]]; i = par[i]; } return i; }
typedef struct { uint64_t c[3]; uint32_t t; int sign; } TK;
static int cmpTK(const void *a, const void *b) { return memcmp(a, b, 24); }
static QA QT;
static void pfrag(int px, int pass, void *u)
{
    PA *a = u;
    a->r++;
    a->p += pass;
    int x = px % W, y = px / W;
    for (int k = 0; k < NT; k++) {
        int t = (y / TS[k]) * tw_[k] + x / TS[k];
        int c = a->dmin >= tmx[k][t] ? 0 : a->dmax < tmn[k][t] ? 1 : 2;
        a->tr[k][c]++;
        a->tp[k][c] += pass;
        for (int u2 = 0; u2 < NU; u2++) if (a->dmin >= ub[u2][k][t]) { a->ur[u2][k]++; a->up[u2][k] += pass; }
    }
}

int main(int argc, char **argv)
{
    char p[600];
    if (argc < 2) return 2;
    XOFF = argc > 2 ? atof(argv[2]) : 0;
    YOFF = argc > 3 ? atof(argv[3]) : 0;
    snprintf(p, sizeof(p), "%s/depth.f32", argv[1]);
    FILE *f = fopen(p, "rb");
    if (!f) { perror(p); return 1; }
    uint32_t w, h;
    if (fread(&w, 4, 1, f) != 1 || fread(&h, 4, 1, f) != 1) return 1;
    W = (int)w; H = (int)h;
    D = malloc((size_t)W * H * 4);
    if (fread(D, 4, (size_t)W * H, f) != (size_t)W * H) return 1;
    fclose(f);
    for (int k = 0; k < NT; k++) {
        tw_[k] = (W + TS[k] - 1) / TS[k]; th_[k] = (H + TS[k] - 1) / TS[k];
        tmn[k] = malloc(sizeof(float) * tw_[k] * th_[k]); tmx[k] = malloc(sizeof(float) * tw_[k] * th_[k]);
        for (int i = 0; i < tw_[k] * th_[k]; i++) { tmn[k][i] = 2.0f; tmx[k][i] = -1.0f; }
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
            int t = (y / TS[k]) * tw_[k] + x / TS[k]; float d = D[(size_t)y * W + x];
            if (d < tmn[k][t]) tmn[k][t] = d; if (d > tmx[k][t]) tmx[k][t] = d;
        }
    }
    snprintf(p, sizeof(p), "%s/zw.bin", argv[1]);
    FILE *zf = fopen(p, "rb");
    long nzw = 0;
    if (zf) { fseek(zf, 0, SEEK_END); nzw = ftell(zf) / (long)sizeof(ZW); fseek(zf, 0, SEEK_SET); ZWR = malloc(sizeof(ZW) * (nzw + 1)); if (fread(ZWR, sizeof(ZW), nzw, zf) != (size_t)nzw) return 1; fclose(zf); }
    NZW = nzw;
    snprintf(p, sizeof(p), "%s/strips.bin", argv[1]);
    f = fopen(p, "rb");
    if (!f) { perror(p); return 1; }
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *buf = malloc((size_t)sz);
    if (fread(buf, 1, (size_t)sz, f) != (size_t)sz) return 1;
    fclose(f);
    long pos = 0, lastEnd = -1, prevEnd = -1;
    while (pos + 4 <= sz) {
        uint32_t m; memcpy(&m, buf + pos, 4);
        if (m == 0x454E4421u) { prevEnd = lastEnd; lastEnd = pos; pos += 4; continue; }
        if (m != 0x53564F4Cu && m != 0x53515052u) { fprintf(stderr, "bad record at %ld\n", pos); return 1; }
        uint32_t hd[10]; memcpy(hd, buf + pos, 40);
        pos += 44 + (long)(hd[1] + hd[2]) * (long)sizeof(V);
    }
    long start = prevEnd >= 0 ? prevEnd + 4 : 0, stop = lastEnd >= 0 ? lastEnd : sz;
    uint64_t T_r = 0, T_p = 0, B_r[2] = {0}, B_p[2] = {0}, Tl_r[NT][3] = {{0}}, Tl_p[NT][3] = {{0}};
    uint64_t U_r[NU][NT] = {{0}}, U_p[NU][NT] = {{0}};
    uint32_t nPr = 0, nBF = 0, nBB = 0, nPartial = 0;
    int si = 0;
    for (pos = start; pos < stop; si++) {
        uint32_t hd[10]; float scale;
        memcpy(hd, buf + pos, 40); memcpy(&scale, buf + pos + 40, 4);
        const V *v = (const V *)(buf + pos + 44);
        pos += 44 + (long)(hd[1] + hd[2]) * (long)sizeof(V);
        double kx = (double)hd[5] / hd[3], ky = (double)hd[6] / hd[4];
        double ox = 2048.0 - hd[3] / 2.0, oy = 2048.0 - hd[4] / 2.0;
        int ztst = (int)hd[7];
        if (!ub[0][0]) {
            uint32_t ty[64] = {0}, unb = 0, clr = 0, bat = 0, whole = 0;
            for (int u2 = 0; u2 < NU; u2++) for (int k = 0; k < NT; k++) { ub[u2][k] = malloc(sizeof(float) * tw_[k] * th_[k]); for (int i = 0; i < tw_[k] * th_[k]; i++) ub[u2][k][i] = -1.0f; }
            int cleared = 0;
            for (long r = 0; r < NZW; r++) {
                const ZW *z = &ZWR[r];
                if (z->kind == 3) { clr++; cleared = 1; float dz = gsDepth((uint32_t)z->hi[2], scale); for (int u2 = 0; u2 < NU; u2++) for (int k = 0; k < NT; k++) for (int i = 0; i < tw_[k] * th_[k]; i++) if (dz > ub[u2][k][i]) ub[u2][k][i] = dz; continue; }
                if (z->kind == 2) { unb++; if (z->type < 64) ty[z->type]++; for (int u2 = 0; u2 < NU; u2++) { if (u2 == 2 || (u2 == 1 && z->type == RDC_SKINNED_)) continue; for (int k = 0; k < NT; k++) for (int i = 0; i < tw_[k] * th_[k]; i++) ub[u2][k][i] = 3.0f; } continue; }
                if (z->kind == 0) bat++; else whole++;
                double hz = z->hi[2]; if (hz < 0) hz = 0; if (hz > 4294967295.0) hz = 4294967295.0;
                float dz = gsDepth((uint32_t)ceil(hz), scale);
                double x0 = (z->lo[0] - ox) * kx - 1, x1 = (z->hi[0] - ox) * kx + 1, y0 = (z->lo[1] - oy) * ky - 1, y1 = (z->hi[1] - oy) * ky + 1;
                if (x1 < 0 || y1 < 0 || x0 > W - 1 || y0 > H - 1) continue;
                if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > W - 1) x1 = W - 1; if (y1 > H - 1) y1 = H - 1;
                for (int k = 0; k < NT; k++) for (int yy = (int)y0 / TS[k]; yy <= (int)y1 / TS[k]; yy++) for (int xx = (int)x0 / TS[k]; xx <= (int)x1 / TS[k]; xx++)
                    for (int u2 = 0; u2 < NU; u2++) { float *q2 = &ub[u2][k][yy * tw_[k] + xx]; if (dz > *q2) *q2 = dz; }
            }
            if (!cleared) for (int u2 = 0; u2 < NU; u2++) for (int k = 0; k < NT; k++) for (int i = 0; i < tw_[k] * th_[k]; i++) ub[u2][k][i] = 3.0f;
            printf("depth writers before the volumes: %u batches bounded, %u whole draws bounded, %u unbounded, %u depth clears%s; unbounded by type:", bat, whole, unb, clr, cleared ? "" : " (none: the depth before the frame unknown)");
            for (int i = 0; i < 64; i++) if (ty[i]) printf(" type %d: %u", i, ty[i]);
            printf("\n");
            /* the bound's looseness against the true per-tile max (16x16) */
            { int k = 2; double s1 = 0; long nn = 0, over = 0; for (int i = 0; i < tw_[k] * th_[k]; i++) { if (ub[0][k][i] > 2.0f) continue; s1 += ub[0][k][i] - tmx[k][i]; nn++; if (ub[0][k][i] < tmx[k][i]) over++; }
              printf("bound check 16x16: %ld tiles bounded, mean (bound - true max) %.6f, tiles where the bound is below the true max (not conservative!): %ld\n", nn, nn ? s1 / nn : 0, over); }
        }
        uint32_t nv = hd[1] + hd[2], ntri = nv / 3;
        int maxTag = 0;
        for (uint32_t t = 0; t < ntri; t++) { const V *q = v + t * 3; int tag = q[0].rgba[0] | (q[0].rgba[1] << 8) | (q[0].rgba[2] << 16); if (tag > maxTag) maxTag = tag; }
        int np = (maxTag + 7) / 8;
        PA *pa = calloc((size_t)np + 1, sizeof(PA));
        int *cnt = calloc((size_t)np + 1, sizeof(int));
        double (*bx)[4] = calloc((size_t)np + 1, sizeof(*bx));
        for (int i = 0; i <= np; i++) { pa[i].dmin = 2.0f; pa[i].dmax = -1.0f; bx[i][0] = bx[i][1] = 1e9; bx[i][2] = bx[i][3] = -1e9; }
        for (uint32_t t = 0; t < ntri; t++) {
            const V *q = v + t * 3; int tag = q[0].rgba[0] | (q[0].rgba[1] << 8) | (q[0].rgba[2] << 16);
            int pi = tag > 0 ? (tag - 1) / 8 : np; cnt[pi]++;
            for (int k = 0; k < 3; k++) {
                float d = gsDepth(q[k].z, scale);
                if (d < pa[pi].dmin) pa[pi].dmin = d; if (d > pa[pi].dmax) pa[pi].dmax = d;
                double tx = (q[k].x / 16.0 - ox) * kx + XOFF, ty = (q[k].y / 16.0 - oy) * ky + YOFF;
                if (tx < bx[pi][0]) bx[pi][0] = tx; if (ty < bx[pi][1]) bx[pi][1] = ty; if (tx > bx[pi][2]) bx[pi][2] = tx; if (ty > bx[pi][3]) bx[pi][3] = ty;
            }
        }
        /* whole-box test against the exact depth over the box (+1 texel) */
        for (int i = 0; i < np; i++) {
            if (!cnt[i]) continue;
            int x0 = (int)floor(bx[i][0]) - 1, y0 = (int)floor(bx[i][1]) - 1, x1 = (int)ceil(bx[i][2]) + 1, y1 = (int)ceil(bx[i][3]) + 1;
            if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > W - 1) x1 = W - 1; if (y1 > H - 1) y1 = H - 1;
            float mn = 2.0f, mx = -1.0f;
            for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) { float d = D[(size_t)y * W + x]; if (d < mn) mn = d; if (d > mx) mx = d; }
            pa[i].boxFront = x1 >= x0 && y1 >= y0 && pa[i].dmin >= mx;
            pa[i].boxBehind = x1 >= x0 && y1 >= y0 && pa[i].dmax < mn;
        }
        uint32_t first = 0;
        for (int d = 0; d < 2; d++) {
            uint32_t c = hd[1 + d];
            for (uint32_t t = 0; t < c / 3; t++) {
                const V *q = v + first + t * 3;
                int tag = q[0].rgba[0] | (q[0].rgba[1] << 8) | (q[0].rgba[2] << 16);
                int pi = tag > 0 ? (tag - 1) / 8 : np;
                double tx[3], ty[3]; float dz[3];
                for (int k = 0; k < 3; k++) { tx[k] = (q[k].x / 16.0 - ox) * kx + XOFF; ty[k] = (q[k].y / 16.0 - oy) * ky + YOFF; dz[k] = gsDepth(q[k].z, scale); }
                raster(tx, ty, dz, ztst, pfrag, &pa[pi]);
            }
            first += c;
        }
        /* the exact pairs: a triangle in the increments and one in the decrements with the same three
           corners in the same order; their prisms joined into one closed unit */
        {
            int *par = malloc(sizeof(int) * (np + 1));
            for (int i = 0; i <= np; i++) par[i] = i;
            TK *tk = malloc(sizeof(TK) * ntri);
            uint8_t *gone = calloc(ntri, 1);
            for (uint32_t t = 0; t < ntri; t++) { const V *q = v + t * 3; for (int k = 0; k < 3; k++) tk[t].c[k] = ((uint64_t)q[k].x << 48) | ((uint64_t)q[k].y << 32) | q[k].z; tk[t].t = t; tk[t].sign = t * 3 < hd[1] ? 1 : -1; }
            qsort(tk, ntri, sizeof(TK), cmpTK);
            uint32_t npair = 0;
            for (uint32_t i = 0; i < ntri;) {
                uint32_t j = i; while (j < ntri && memcmp(tk[j].c, tk[i].c, 24) == 0) j++;
                for (uint32_t a2 = i; a2 < j; a2++) if (!gone[tk[a2].t]) for (uint32_t b2 = a2 + 1; b2 < j; b2++) if (!gone[tk[b2].t] && tk[a2].sign != tk[b2].sign) {
                    gone[tk[a2].t] = gone[tk[b2].t] = 1; npair++;
                    const V *qa = v + tk[a2].t * 3, *qb = v + tk[b2].t * 3;
                    int ta = qa[0].rgba[0] | (qa[0].rgba[1] << 8) | (qa[0].rgba[2] << 16), tb = qb[0].rgba[0] | (qb[0].rgba[1] << 8) | (qb[0].rgba[2] << 16);
                    int pa2 = ta > 0 ? (ta - 1) / 8 : np, pb2 = tb > 0 ? (tb - 1) / 8 : np;
                    int ra = ufind(par, pa2), rb = ufind(par, pb2); if (ra != rb) par[ra] = rb;
                    break;
                }
                i = j;
            }
            float *cmin = malloc(sizeof(float) * (np + 1));
            for (int i = 0; i <= np; i++) cmin[i] = 2.0f;
            for (int i = 0; i <= np; i++) if (cnt[i]) { int r2 = ufind(par, i); if (pa[i].dmin < cmin[r2]) cmin[r2] = pa[i].dmin; }
            int ncomp = 0; for (int i = 0; i <= np; i++) if (cnt[i] && ufind(par, i) == i) ncomp++;
            uint32_t first2 = 0;
            uint64_t kr = 0;
            for (int d = 0; d < 2; d++) {
                uint32_t c = hd[1 + d];
                for (uint32_t t = 0; t < c / 3; t++) {
                    uint32_t ti = (first2 + t * 3) / 3;
                    if (gone[ti]) continue;
                    const V *q = v + first2 + t * 3;
                    int tag = q[0].rgba[0] | (q[0].rgba[1] << 8) | (q[0].rgba[2] << 16);
                    int pi = tag > 0 ? (tag - 1) / 8 : np;
                    QT.dmin = pi == np ? -1.0f : cmin[ufind(par, pi)];
                    double tx[3], ty[3]; float dz[3];
                    for (int k = 0; k < 3; k++) { tx[k] = (q[k].x / 16.0 - ox) * kx + XOFF; ty[k] = (q[k].y / 16.0 - oy) * ky + YOFF; dz[k] = gsDepth(q[k].z, scale); }
                    raster(tx, ty, dz, ztst, qfrag, &QT);
                    kr++;
                }
                first2 += c;
            }
            printf("strip %d after the exact pairs: %u pairs (%u triangles left out), %d closed units of %d prisms\n", si, npair, npair * 2, ncomp, np);
            free(par); free(tk); free(gone); free(cmin);
        }
        uint64_t sr = 0, sp = 0, fr = 0, fp = 0, br = 0, bp = 0;
        for (int i = 0; i <= np; i++) {
            if (!cnt[i]) continue;
            nPr++;
            if (cnt[i] < 8) nPartial++;
            sr += pa[i].r; sp += pa[i].p;
            if (i < np && pa[i].boxFront) { nBF++; fr += pa[i].r; fp += pa[i].p; }
            if (i < np && pa[i].boxBehind) { nBB++; br += pa[i].r; bp += pa[i].p; }
            for (int k = 0; k < NT; k++) for (int c2 = 0; c2 < 3; c2++) { Tl_r[k][c2] += pa[i].tr[k][c2]; Tl_p[k][c2] += pa[i].tp[k][c2]; }
            for (int u2 = 0; u2 < NU; u2++) for (int k = 0; k < NT; k++) { U_r[u2][k] += pa[i].ur[u2][k]; U_p[u2][k] += pa[i].up[u2][k]; }
        }
        printf("strip %d: %u tris, %d prisms (tags), rasterised %llu passing %llu; whole box front: rast %llu pass %llu; behind: rast %llu pass %llu\n",
               si, ntri, np, (unsigned long long)sr, (unsigned long long)sp, (unsigned long long)fr, (unsigned long long)fp, (unsigned long long)br, (unsigned long long)bp);
        T_r += sr; T_p += sp; B_r[0] += fr; B_p[0] += fp; B_r[1] += br; B_p[1] += bp;
        free(pa); free(cnt); free(bx);
    }
    printf("frame: %u prisms (%u with fewer than 8 triangles as drawn), rasterised %llu passing %llu\n", nPr, nPartial, (unsigned long long)T_r, (unsigned long long)T_p);
    printf("whole prism, exact depth over its box: in front %u prisms: rasterised %llu (%.1f %%) passing %llu (%.1f %%); behind %u prisms: rasterised %llu (%.1f %%) passing %llu\n",
           nBF, (unsigned long long)B_r[0], 100.0 * B_r[0] / T_r, (unsigned long long)B_p[0], 100.0 * B_p[0] / T_p,
           nBB, (unsigned long long)B_r[1], 100.0 * B_r[1] / T_r, (unsigned long long)B_p[1]);
    for (int k = 0; k < NT; k++)
        printf("per tile %2dx%-2d (exact depth's min/max per tile, the prism's whole depth range): in front rast %llu (%.1f %%) pass %llu (%.1f %%); behind rast %llu (%.1f %%) pass %llu; needed rast %llu pass %llu\n",
               TS[k], TS[k], (unsigned long long)Tl_r[k][0], 100.0 * Tl_r[k][0] / T_r, (unsigned long long)Tl_p[k][0], 100.0 * Tl_p[k][0] / T_p,
               (unsigned long long)Tl_r[k][1], 100.0 * Tl_r[k][1] / T_r, (unsigned long long)Tl_p[k][1],
               (unsigned long long)Tl_r[k][2], (unsigned long long)Tl_p[k][2]);
    printf("after the exact pairs' cut: drawn rasterised %llu passing %llu\n", (unsigned long long)QT.r, (unsigned long long)QT.p);
    for (int k = 0; k < NT; k++)
        printf("after the pairs, per closed unit, tile %2d: exact depth: in front rast %llu pass %llu (%.1f %% of passing drawn); CPU bound (every writer): rast %llu pass %llu (%.1f %%)\n", TS[k],
               (unsigned long long)QT.tr[k], (unsigned long long)QT.tp[k], 100.0 * QT.tp[k] / QT.p, (unsigned long long)QT.ur[k], (unsigned long long)QT.up[k], 100.0 * QT.up[k] / QT.p);
    static const char *un[NU] = {"every depth writer", "skinned draws left out of the bound", "unbounded draws left out of the bound"};
    for (int u2 = 0; u2 < NU; u2++) for (int k = 0; k < NT; k++)
        printf("CPU bound (%s), tile %2d: in front rast %llu (%.1f %%) pass %llu (%.1f %%)\n", un[u2], TS[k], (unsigned long long)U_r[u2][k], 100.0 * U_r[u2][k] / T_r, (unsigned long long)U_p[u2][k], 100.0 * U_p[u2][k] / T_p);
    return 0;
}
