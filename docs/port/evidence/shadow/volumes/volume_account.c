/* volume_account.c: the shadow volume draws of one frame accounted on the CPU
 * (docs/port/RENDER_PERF_3.md, "The shadow volumes, accounted").
 *
 * Inputs, made by the replay tool with volume_probe.patch applied (a
 * measurement patch, never committed to the sources; it applies to the
 * commit that section was written on): SVOL_PROBE=<dir> makes
 * rd_volume_bounds.c write every RD_SHADOW_TRIS strip as it is drawn (after
 * the shared side quads' cut) to <dir>/strips.bin, and the tool read the
 * strips' depth target back after each replay to <dir>/depth.f32.  The runs:
 * the phone-matched setting of that section (the fake Adreno 640 profile,
 * --enhanced --present 3040x1440 --full-height --full-pixel), --repeat 2 so
 * the second replay stores the depth the first read asked for, and lists
 * 4-12 made NOPs (--nop 4:0-99999,...,12:0-99999) so the depth at the end is
 * the depth the volumes test against.
 *
 * Usage: volume_account <dir>.  The last replay's strips (the records after
 * the last-but-one end marker) are rasterised with Vulkan's rules (8
 * subpixel bits, a sample at the texel centre, top-left ties), each
 * fragment's depth interpolated from its corners' rd__gs_depth and tested
 * GEQUAL (or GREATER) against the stored depth.  Per draw (a strip's
 * increments, then its decrements): triangles, samples rasterised, samples
 * passing, the screen box.  Per strip: the samples whose stencil it changes
 * in the end (its signed sum mod 64 not 0), the cancelling samples (passing
 * less |net|), the samples where all of its fragments pass, the failing
 * samples.  Per frame: exact repeats, identical triangles with opposite
 * signs, the triangles by their place in their prism, the triangles whose
 * every sample fails, passes or neither, and those a box test against the
 * exact depth's least could prove failing.  Checked against lavapipe's
 * occlusion queries of the same draws: within 2 % a draw, 0.1 to 0.8 % a
 * frame. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
    extern uint64_t g_zeroArea;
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

typedef struct {
    int sign;
    uint64_t r, p, tr, tp;
    int16_t *net;
    uint16_t *rc, *pc;
    int bx0, by0, bx1, by1;
} Acc;

static void frag(int px, int pass, void *u)
{
    Acc *a = u;
    a->r++;
    a->tr++;
    a->rc[px]++;
    if (pass) {
        a->p++;
        a->tp++;
        a->pc[px]++;
        a->net[px] += a->sign;
    }
    int x = px % W, y = px / W;
    if (x < a->bx0) a->bx0 = x;
    if (x > a->bx1) a->bx1 = x;
    if (y < a->by0) a->by0 = y;
    if (y > a->by1) a->by1 = y;
}

typedef struct { uint16_t x[3], y[3]; uint32_t z[3]; } TriKey;
typedef struct { uint64_t c[3]; int strip; int sign; uint64_t r; } SKey;
static int cmpS(const void *a, const void *b) { return memcmp(a, b, 24); }
static SKey *sk; static size_t nsk, csk;
static uint64_t byFace[8][3]; /* per face position: tris, rasterised, passing */
static int cmpTri(const void *a, const void *b) { return memcmp(a, b, sizeof(TriKey)); }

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
    snprintf(p, sizeof(p), "%s/strips.bin", argv[1]);
    f = fopen(p, "rb");
    if (!f) { perror(p); return 1; }
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *buf = malloc((size_t)sz);
    if (fread(buf, 1, (size_t)sz, f) != (size_t)sz) return 1;
    fclose(f);
    /* the last replay: the records after the last-but-one end marker */
    long pos = 0, start = 0, lastEnd = -1, prevEnd = -1;
    while (pos + 4 <= sz) {
        uint32_t m;
        memcpy(&m, buf + pos, 4);
        if (m == 0x454E4421u) { prevEnd = lastEnd; lastEnd = pos; pos += 4; continue; }
        if (m != 0x53564F4Cu) { fprintf(stderr, "bad record at %ld\n", pos); return 1; }
        uint32_t hd[10];
        memcpy(hd, buf + pos, 40);
        pos += 44 + (long)(hd[1] + hd[2]) * (long)sizeof(V);
    }
    start = prevEnd >= 0 ? prevEnd + 4 : 0;
    long stop = lastEnd >= 0 ? lastEnd : sz;
    size_t npx = (size_t)W * H;
    Acc a;
    memset(&a, 0, sizeof(a));
    a.net = calloc(npx, 2);
    a.rc = calloc(npx, 2);
    a.pc = calloc(npx, 2);
    int16_t *fin = calloc(npx, 2);
    TriKey *keys = NULL;
    size_t nk = 0, ck = 0;
    uint64_t tot[16] = {0};
    printf("depth %dx%d; strips from byte %ld to %ld\n", W, H, start, stop);
    printf("strip draw sign tris rasterised passing box(x0,y0,x1,y1) | strip: changed cancel allpass-px(samples) allfail-px failing(zfail-writes) ztst\n");
    int si = 0;
    for (pos = start; pos < stop;) {
        uint32_t hd[10];
        float scale;
        memcpy(hd, buf + pos, 40);
        memcpy(&scale, buf + pos + 40, 4);
        const V *v = (const V *)(buf + pos + 44);
        pos += 44 + (long)(hd[1] + hd[2]) * (long)sizeof(V);
        double kx = (double)hd[5] / hd[3], ky = (double)hd[6] / hd[4];
        double ox = 2048.0 - hd[3] / 2.0, oy = 2048.0 - hd[4] / 2.0;
        int ztst = (int)hd[7];
        memset(a.net, 0, npx * 2);
        memset(a.rc, 0, npx * 2);
        memset(a.pc, 0, npx * 2);
        uint64_t sr = 0, sp = 0;
        uint32_t first = 0;
        for (int d = 0; d < 2; d++) {
            uint32_t cnt = hd[1 + d];
            a.sign = d ? -1 : 1;
            a.r = a.p = 0;
            a.bx0 = a.by0 = 1 << 30;
            a.bx1 = a.by1 = -1;
            for (uint32_t t = 0; t < cnt / 3; t++) {
                const V *q = v + first + t * 3;
                double tx[3], ty[3];
                float dz[3];
                TriKey key;
                for (int k = 0; k < 3; k++) {
                    tx[k] = (q[k].x / 16.0 - ox) * kx + XOFF;
                    ty[k] = (q[k].y / 16.0 - oy) * ky + YOFF;
                    dz[k] = gsDepth(q[k].z, scale);
                    key.x[k] = q[k].x; key.y[k] = q[k].y; key.z[k] = q[k].z;
                }
                if (nk == ck) { ck = ck ? ck * 2 : 4096; keys = realloc(keys, ck * sizeof(TriKey)); }
                keys[nk++] = key;
                a.tr = a.tp = 0;
                raster(tx, ty, dz, ztst, frag, &a);
                if (a.tr) {
                    double bx0 = tx[0], bx1 = tx[0], by0 = ty[0], by1 = ty[0]; float zm = dz[0];
                    for (int k = 1; k < 3; k++) { if (tx[k] < bx0) bx0 = tx[k]; if (tx[k] > bx1) bx1 = tx[k]; if (ty[k] < by0) by0 = ty[k]; if (ty[k] > by1) by1 = ty[k]; if (dz[k] > zm) zm = dz[k]; }
                    int ix0 = (int)floor(bx0) - 4, ix1 = (int)ceil(bx1) + 4, iy0 = (int)floor(by0) - 4, iy1 = (int)ceil(by1) + 4;
                    if (ix0 < 0) ix0 = 0; if (iy0 < 0) iy0 = 0; if (ix1 > W - 1) ix1 = W - 1; if (iy1 > H - 1) iy1 = H - 1;
                    float mn = 2.0f;
                    for (int yy = iy0; yy <= iy1; yy++) for (int xx = ix0; xx <= ix1; xx++) { float dd = D[(size_t)yy * W + xx]; if (dd < mn) mn = dd; }
                    if (zm * (1.0f + 1.0f / 131072.0f) + 4096.0f * scale < mn) { g_boxFail++; g_boxFailS += a.tr; }
                }
                {
                    SKey e; uint64_t c3[3];
                    for (int k = 0; k < 3; k++) c3[k] = ((uint64_t)q[k].x << 48) | ((uint64_t)q[k].y << 32) | q[k].z;
                    for (int i2 = 0; i2 < 3; i2++) for (int j2 = i2 + 1; j2 < 3; j2++) if (c3[j2] < c3[i2]) { uint64_t t2 = c3[i2]; c3[i2] = c3[j2]; c3[j2] = t2; }
                    memcpy(e.c, c3, 24); e.strip = si; e.sign = a.sign; e.r = a.tr;
                    if (nsk == csk) { csk = csk ? csk * 2 : 4096; sk = realloc(sk, csk * sizeof(SKey)); }
                    sk[nsk++] = e;
                }
                { int tag = q[0].rgba[0] | (q[0].rgba[1] << 8) | (q[0].rgba[2] << 16); int k = tag > 0 ? (tag - 1) % 8 : 0;
                  byFace[k][0]++; byFace[k][1] += a.tr; byFace[k][2] += a.tp; }
                if (a.tr == 0) tot[8]++;
                else if (a.tp == 0) { tot[9]++; tot[10] += a.tr; }
                else if (a.tp == a.tr) { tot[11]++; tot[12] += a.tr; }
                else { tot[13]++; tot[14] += a.tr; tot[15] += a.tp; }
            }
            printf("%5d %4d %+d %5u %10llu %10llu (%d,%d,%d,%d)\n", si, d, a.sign, cnt / 3,
                   (unsigned long long)a.r, (unsigned long long)a.p, a.bx0, a.by0, a.bx1, a.by1);
            sr += a.r; sp += a.p;
            first += cnt;
        }
        uint64_t changed = 0, cancel = 0, allpassPx = 0, allpassS = 0, allfailPx = 0, failing = 0, touched = 0;
        for (size_t i = 0; i < npx; i++) {
            if (!a.rc[i]) continue;
            touched++;
            int n = a.net[i];
            if (n % 64) changed++;
            cancel += a.pc[i] - (n < 0 ? -n : n);
            if (a.pc[i] == a.rc[i]) { allpassPx++; allpassS += a.pc[i]; }
            if (a.pc[i] == 0) allfailPx++;
            failing += a.rc[i] - a.pc[i];
            fin[i] = (int16_t)(fin[i] + n);
        }
        printf("      strip %d: rasterised %llu passing %llu touched-px %llu changed %llu cancel %llu allpass %llu px (%llu samples) allfail %llu px failing %llu ztst %d planned %u\n",
               si, (unsigned long long)sr, (unsigned long long)sp, (unsigned long long)touched,
               (unsigned long long)changed, (unsigned long long)cancel, (unsigned long long)allpassPx,
               (unsigned long long)allpassS, (unsigned long long)allfailPx, (unsigned long long)failing, ztst, hd[8]);
        tot[0] += sr; tot[1] += sp; tot[2] += changed; tot[3] += cancel; tot[4] += allpassS; tot[5] += failing;
        tot[6] += hd[1] / 3 + hd[2] / 3;
        si++;
    }
    uint64_t nz = 0;
    for (size_t i = 0; i < npx; i++) nz += (fin[i] % 64) != 0;
    qsort(keys, nk, sizeof(TriKey), cmpTri);
    size_t rep = 0;
    for (size_t i = 1; i < nk; i++) rep += memcmp(&keys[i], &keys[i - 1], sizeof(TriKey)) == 0;
    printf("frame: %d strips, %llu triangles (%zu repeated exactly), rasterised %llu, passing %llu, changed (per strip) %llu, cancelling %llu, passing where the whole strip passes %llu, failing (z-fail writes) %llu, final stencil nonzero %llu of %zu\n",
           si, (unsigned long long)tot[6], rep, (unsigned long long)tot[0], (unsigned long long)tot[1],
           (unsigned long long)tot[2], (unsigned long long)tot[3], (unsigned long long)tot[4],
           (unsigned long long)tot[5], (unsigned long long)nz, npx);
    qsort(sk, nsk, sizeof(SKey), cmpS);
    { uint64_t same = 0, cross = 0, sameS = 0, crossS = 0;
      for (size_t i = 0; i + 1 < nsk;) {
        size_t j = i; while (j < nsk && memcmp(sk[j].c, sk[i].c, 24) == 0) j++;
        /* opposite-sign matches inside the run */
        for (size_t x = i; x < j; x++) for (size_t y = x + 1; y < j; y++) if (sk[x].sign != sk[y].sign && sk[x].r && sk[y].r) {
          if (sk[x].strip == sk[y].strip) { same++; sameS += sk[x].r + sk[y].r; } else { cross++; crossS += sk[x].r + sk[y].r; } }
        i = j; }
      printf("identical triangles with opposite signs (any corner order): %llu pairs in one strip (%llu samples), %llu across strips (%llu samples)\n",
             (unsigned long long)same, (unsigned long long)sameS, (unsigned long long)cross, (unsigned long long)crossS); }
    for (int k = 0; k < 8; k++) printf("face %d (prism triangle %d): %llu tris, rasterised %llu, passing %llu\n", k, k,
        (unsigned long long)byFace[k][0], (unsigned long long)byFace[k][1], (unsigned long long)byFace[k][2]);
    printf("all-fail provable by the exact depth's least over the triangle's box (+4 texels, the culler's margin): %llu triangles, %llu samples\n", (unsigned long long)g_boxFail, (unsigned long long)g_boxFailS);
    printf("zero-area triangles %llu\n", (unsigned long long)g_zeroArea);
    printf("triangles: %llu rasterise nothing; %llu all-fail (%llu samples); %llu all-pass (%llu samples); %llu mixed (%llu rasterised, %llu passing)\n",
           (unsigned long long)tot[8], (unsigned long long)tot[9], (unsigned long long)tot[10], (unsigned long long)tot[11],
           (unsigned long long)tot[12], (unsigned long long)tot[13], (unsigned long long)tot[14], (unsigned long long)tot[15]);
    return 0;
}
