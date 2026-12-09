/* rd_crack_straight_test.c: the crack fill's straight-line entries, their
 * pure parts and a C mirror of both shaders, no device
 * (port/render/rd_crack_straight.c, rd_crack_straight.h;
 * port/shaders/crack_straight.hlsl, crack_test.hlsli).
 *
 *   rd_crack_straight_test
 *
 *   t1  ICO_RD_CRACK_STRAIGHT's words: unset, 0, 1, sabotage
 *   t2  rd__crack_straight_of: 2x2 and 3x2 taken (the Pixel 4 XL's reaches
 *       at 3.75 x 3.214 and 5.938 x 2.512, rd__crack_fill_reach), 1x1, 3x3,
 *       2x3, 0x0 none
 *   t3  rd__crack_straight_why: the phone's fill (crack_fill_ps's key, COPY
 *       KEEP_A EARLY GATHER at 2x2 and 3x2, column 0) taken, with its RGB key
 *       too; the count's and crack_fill1_ps's keys, a depth attached, a
 *       multisampled key, without COPY or EARLY, the bench's reach of 0, a
 *       reach not whole, a border block's column refused
 *   t4  rd__crack_straight_inside at the Pixel 4 XL's SCENE (3042 x 1440):
 *       R + 1 from every edge, clipped to a scissor; none for a scissor on
 *       the edge; every tap offset of crack_at (R + 1 a side) inside
 *   t5  the mirror: crack_at (crack_test.hlsli, with crack_depth's clamp and
 *       the early leave by crack_near) and cs_fill (crack_straight.hlsl) in
 *       C, over random depths of near blocks, a farther surface and holes at
 *       both reaches: the same verdict and the same end at every texel of
 *       the inside, and cracks among them (the path's arithmetic ran)
 *   t6  the shader's text: no loop or short-circuit keyword after the
 *       early leave, no discard */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_crack_straight.h"
#include "rd_replay.h"
#include "shader_consts.h"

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

/* ---------------------------------------------------------- the C mirror */

#define MW 160
#define MH 96

static float s_z[MH][MW];

/* crack_depth: 0 outside */
static float zAt(int x, int y)
{
    if (x < 0 || y < 0 || x >= MW || y >= MH) {
        return 0.0f;
    }
    return s_z[y][x];
}

static bool front(float dq, float dp, float share)
{
    return dq > 0.0f && dq - dp > dq * share;
}

static int endOf(int px, int py, int sx, int sy, int reach, float dp, float share, float *d)
{
    int found = 0;
    *d = 0.0f;
    for (int k = 3; k >= 1; k--) {
        if (k <= reach) {
            const float dk = zAt(px + sx * k, py + sy * k);
            if (front(dk, dp, share)) {
                found = k;
                *d = dk;
            }
        }
    }
    return found;
}

static bool nearOf(int px, int py, int sx, int sy, int h, float dp, float share)
{
    bool hit = false;
    for (int k = 1; k <= 2; k++) {
        if (k <= h && !hit) {
            hit = front(zAt(px - sx * k, py - sy * k), dp, share) ||
                  front(zAt(px + sx * k, py + sy * k), dp, share);
        }
    }
    return hit;
}

static bool behind(int px, int py, int sx, int sy, int a, int b, float da, float db, float dp,
                   float share)
{
    const float drop = fminf(da, db) - dp;
    if (fabsf(da - db) > 0.5f * drop) {
        return false;
    }
    const float ea = da + (da - zAt(px - sx * (a + 1), py - sy * (a + 1))) * (float)a;
    const float eb = db + (db - zAt(px + sx * (b + 1), py + sy * (b + 1))) * (float)b;
    const float e = fminf(ea, eb);
    return e - dp > e * share;
}

/* crack_test.hlsli crack_at, EARLY on */
static bool crackAt(int px, int py, int rx, int ry, float share, int *fx, int *fy)
{
    *fx = *fy = 0;
    const float dp = zAt(px, py);
    if (!nearOf(px, py, 1, 0, (rx + 1) / 2, dp, share) &&
        !nearOf(px, py, 0, 1, (ry + 1) / 2, dp, share)) {
        return false;
    }
    int run = 4;
    float da, db;
    const int l = endOf(px, py, -1, 0, rx, dp, share, &da);
    const int r = endOf(px, py, 1, 0, rx, dp, share, &db);
    if (l > 0 && r > 0 && l + r - 1 <= rx &&
        (dp == 0.0f || behind(px, py, 1, 0, l, r, da, db, dp, share))) {
        run = l + r - 1;
        *fx = l <= r ? -l : r;
    }
    const int u = endOf(px, py, 0, -1, ry, dp, share, &da);
    const int d = endOf(px, py, 0, 1, ry, dp, share, &db);
    if (u > 0 && d > 0 && u + d - 1 <= ry && u + d - 1 < run &&
        (dp == 0.0f || behind(px, py, 0, 1, u, d, da, db, dp, share))) {
        run = u + d - 1;
        *fx = 0;
        *fy = u <= d ? -u : d;
    }
    return run <= 3;
}

/* crack_straight.hlsl cs_fill's verdict: the loads at constant offsets, no
 * clamp (the inside), every test a product, the end by selects */
static unsigned frontU(float dq, float dp, float share)
{
    return (unsigned)(dq > 0.0f) & (unsigned)(dq - dp > dq * share);
}

static void csEnd(const float z[4], int R, float dp, float share, int *k, float *d)
{
    *k = 0;
    *d = 0.0f;
    for (int i = 3; i >= 1; i--) {
        if (i <= R) {
            const bool f = frontU(z[i - 1], dp, share) != 0u;
            *k = f ? i : *k;
            *d = f ? z[i - 1] : *d;
        }
    }
}

static float csBeyond(const float z[4], int a)
{
    return a == 1 ? z[1] : (a == 2 ? z[2] : z[3]);
}

static unsigned csBehind(int a, int b, float da, float db, float ba, float bb, float dp,
                         float share)
{
    const float drop = fminf(da, db) - dp;
    const unsigned level = (unsigned)!(fabsf(da - db) > 0.5f * drop);
    const float ea = da + (da - ba) * (float)a;
    const float eb = db + (db - bb) * (float)b;
    const float e = fminf(ea, eb);
    return level & (unsigned)(e - dp > e * share);
}

static bool csFill(int px, int py, int RX, int RY, float share, int *fx, int *fy)
{
#define L(dx, dy) s_z[py + (dy)][px + (dx)]
    *fx = *fy = 0;
    const float dp = L(0, 0);
    const int hx = (RX + 1) / 2, hy = (RY + 1) / 2;
    unsigned nearAny = frontU(L(-1, 0), dp, share) | frontU(L(1, 0), dp, share) |
                       frontU(L(0, -1), dp, share) | frontU(L(0, 1), dp, share);
    if (hx >= 2) {
        nearAny |= frontU(L(-2, 0), dp, share) | frontU(L(2, 0), dp, share);
    }
    if (hy >= 2) {
        nearAny |= frontU(L(0, -2), dp, share) | frontU(L(0, 2), dp, share);
    }
    if (nearAny == 0u) {
        return false;
    }
    const float zl[4] = {L(-1, 0), L(-2, 0), L(-3, 0), RX >= 3 ? L(-4, 0) : 0.0f};
    const float zr[4] = {L(1, 0), L(2, 0), L(3, 0), RX >= 3 ? L(4, 0) : 0.0f};
    const float zu[4] = {L(0, -1), L(0, -2), L(0, -3), RY >= 3 ? L(0, -4) : 0.0f};
    const float zd[4] = {L(0, 1), L(0, 2), L(0, 3), RY >= 3 ? L(0, 4) : 0.0f};
#undef L
    const unsigned open = (unsigned)(dp == 0.0f);
    int l, r, u, d;
    float da, db;
    csEnd(zl, RX, dp, share, &l, &da);
    csEnd(zr, RX, dp, share, &r, &db);
    const unsigned xok =
        (unsigned)(l > 0) & (unsigned)(r > 0) & (unsigned)(l + r - 1 <= RX) &
        (open | csBehind(l, r, da, db, csBeyond(zl, l), csBeyond(zr, r), dp, share));
    const int run = xok ? l + r - 1 : 4;
    int ox = xok ? (l <= r ? -l : r) : 0, oy = 0;
    csEnd(zu, RY, dp, share, &u, &da);
    csEnd(zd, RY, dp, share, &d, &db);
    const unsigned yok =
        (unsigned)(u > 0) & (unsigned)(d > 0) & (unsigned)(u + d - 1 <= RY) &
        (unsigned)(u + d - 1 < run) &
        (open | csBehind(u, d, da, db, csBeyond(zu, u), csBeyond(zd, d), dp, share));
    if (yok) {
        ox = 0;
        oy = u <= d ? -u : d;
    }
    *fx = ox;
    *fy = oy;
    return (xok | yok) != 0u;
}

static uint32_t hash(uint32_t x, uint32_t y, uint32_t seed)
{
    uint32_t h = x * 2654435761u ^ (y * 0x9E3779B9u + seed);
    h ^= h >> 15;
    h *= 2246822519u;
    h ^= h >> 13;
    return h;
}

static void fillDepth(uint32_t seed)
{
    for (int y = 0; y < MH; y++) {
        for (int x = 0; x < MW; x++) {
            const uint32_t h = (hash((uint32_t)x, (uint32_t)y, seed) >> 24) & 255u;
            const float behindZ = 0.4f + (float)((x * 3 + y * 2) % 16) / 4096.0f;
            const bool nearBlock = (((x / (9 + (int)(seed % 5u))) + y / 7) & 1) == 0;
            float v;
            if (nearBlock) {
                v = h < 34u ? behindZ : (h < 52u ? 0.0f : behindZ + 0.25f);
            } else {
                v = h < 14u ? 0.0f : behindZ;
            }
            s_z[y][x] = v;
        }
    }
}

static char *slurp(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) {
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *b = n > 0 ? (char *)malloc((size_t)n + 1u) : NULL;
    if (b && fread(b, 1, (size_t)n, f) != (size_t)n) {
        free(b);
        b = NULL;
    }
    fclose(f);
    if (b) {
        b[n] = '\0';
    }
    return b;
}

int main(void)
{
    /* t1 */
    CHECK(rd__crack_straight_env("") == -1, "empty");
    CHECK(rd__crack_straight_env("0") == 0, "0");
    CHECK(rd__crack_straight_env("1") == 1, "1");
    CHECK(rd__crack_straight_env("sabotage") == 2, "sabotage");

    /* t2 */
    CHECK(rd__crack_fill_reach(3.75f) == 2u && rd__crack_fill_reach(3.214f) == 2u, "p4xl reach");
    CHECK(rd__crack_fill_reach(5.938f) == 3u && rd__crack_fill_reach(2.512f) == 2u, "logo reach");
    CHECK(rd__crack_straight_of(2, 2) == RD_CRS_22, "2x2");
    CHECK(rd__crack_straight_of(3, 2) == RD_CRS_32, "3x2");
    CHECK(rd__crack_straight_of(1, 1) < 0 && rd__crack_straight_of(3, 3) < 0 &&
              rd__crack_straight_of(2, 3) < 0 && rd__crack_straight_of(0, 0) < 0,
          "other reaches none");
    CHECK(strcmp(rd__crack_straight_fs_name(RD_FS_CRACK_STRAIGHT_22), RD_CRS_22_NAME) == 0 &&
              strcmp(rd__crack_straight_fs_name(RD_FS_CRACK_STRAIGHT_32), RD_CRS_32_NAME) == 0 &&
              rd__crack_straight_fs_name(RD_FS_CRACK_FILL) == NULL,
          "slot names");

    /* t3 */
    const uint32_t phone = RD_CRS_MODE_COPY | RD_CRS_MODE_KEEP_A | RD_CRS_MODE_EARLY | 8u;
    const RdPipeKeyInt kFill = rd__crack_fill_key(RD_CRACK_KEY_FILL);
    const RdPipeKeyInt kRgb = rd__crack_fill_key(RD_CRACK_KEY_FILL | RD_CRACK_KEY_RGB);
    IcoDrawCB cb;
    int e = -9;
    for (int r = 0; r < RD_CRS_COUNT; r++) {
        uint32_t rx, ry;
        rd__crack_straight_reach(r, &rx, &ry);
        memset(&cb, 0, sizeof(cb));
        cb.param[0] = (float)rx;
        cb.param[1] = (float)ry;
        cb.param[2] = 1.0f / (float)RD_CRACK_BEHIND;
        cb.mode[0] = phone;
        CHECK(rd__crack_straight_why(&kFill, &cb, &e) == RD_CRS_WHY_NONE && e == r, "phone %d", r);
        CHECK(rd__crack_straight_why(&kRgb, &cb, &e) == RD_CRS_WHY_NONE && e == r, "rgb %d", r);
        cb.mode[0] = RD_CRS_MODE_COPY | RD_CRS_MODE_EARLY;
        CHECK(rd__crack_straight_why(&kFill, &cb, &e) == RD_CRS_WHY_NONE, "copy early %d", r);
        cb.mode[0] = RD_CRS_MODE_EARLY | RD_CRS_MODE_KEEP_A;
        CHECK(rd__crack_straight_why(&kFill, &cb, &e) == RD_CRS_WHY_MODE && e < 0, "no copy");
        cb.mode[0] = RD_CRS_MODE_COPY;
        CHECK(rd__crack_straight_why(&kFill, &cb, &e) == RD_CRS_WHY_MODE, "no early");
        cb.mode[0] = phone;
        cb.param[3] = -96.0f;
        CHECK(rd__crack_straight_why(&kFill, &cb, &e) == RD_CRS_WHY_OFFSET, "border block");
        cb.param[3] = 0.0f;
        const RdPipeKeyInt kCount = rd__crack_fill_key(RD_CRACK_KEY_COUNT);
        const RdPipeKeyInt kOne = rd__crack_fill_key(RD_CRACK_KEY_FILL1);
        CHECK(rd__crack_straight_why(&kCount, &cb, &e) == RD_CRS_WHY_KEY, "count key");
        CHECK(rd__crack_straight_why(&kOne, &cb, &e) == RD_CRS_WHY_KEY, "fill1 key");
        RdPipeKeyInt kz = kFill;
        kz.depthFmt = RHI_FMT_D32F_S8; /* rd_fill11.c's twin: Z ALWAYS, no write */
        kz.gs.ztst = RD_ZTST_ALWAYS;
        kz.gs.zwrite = RD_ZWRITE_OFF;
        CHECK(rd__crack_straight_why(&kz, &cb, &e) == RD_CRS_WHY_NONE && e == r, "depth twin");
        kz.gs.zwrite = RD_ZWRITE_ON; /* a depth the draw writes */
        CHECK(rd__crack_straight_why(&kz, &cb, &e) == RD_CRS_WHY_KEY, "depth written");
        kz.gs.zwrite = RD_ZWRITE_OFF;
        kz.gs.ztst = RD_ZTST_GEQUAL; /* a depth the draw tests */
        CHECK(rd__crack_straight_why(&kz, &cb, &e) == RD_CRS_WHY_KEY, "depth tested");
        RdPipeKeyInt km = kFill;
        km.gs.msaa = 4;
        CHECK(rd__crack_straight_why(&km, &cb, &e) == RD_CRS_WHY_KEY, "msaa");
    }
    memset(&cb, 0, sizeof(cb));
    cb.mode[0] = phone; /* the bench's no-taps row: a reach of 0 */
    CHECK(rd__crack_straight_why(&kFill, &cb, &e) == RD_CRS_WHY_REACH, "reach 0");
    cb.param[0] = 2.5f;
    cb.param[1] = 2.0f;
    CHECK(rd__crack_straight_why(&kFill, &cb, &e) == RD_CRS_WHY_REACH, "reach 2.5");

    /* t4 */
    RhiRect in;
    const RhiRect whole = {0, 0, 3042, 1440};
    CHECK(rd__crack_straight_inside(RD_CRS_22, 3042, 1440, whole, &in) && in.x == 3 && in.y == 3 &&
              in.w == 3036 && in.h == 1434,
          "22 inside %d,%d %ux%u", in.x, in.y, in.w, in.h);
    CHECK(rd__crack_straight_inside(RD_CRS_32, 3042, 1440, whole, &in) && in.x == 4 && in.y == 3 &&
              in.w == 3034 && in.h == 1434,
          "32 inside %d,%d %ux%u", in.x, in.y, in.w, in.h);
    for (int r = 0; r < RD_CRS_COUNT; r++) {
        uint32_t rx, ry;
        rd__crack_straight_reach(r, &rx, &ry);
        if (rd__crack_straight_inside(r, 3042, 1440, whole, &in)) {
            CHECK(in.x - (int32_t)(rx + 1) >= 0 &&
                      in.x + (int32_t)in.w - 1 + (int32_t)(rx + 1) < 3042 &&
                      in.y - (int32_t)(ry + 1) >= 0 &&
                      in.y + (int32_t)in.h - 1 + (int32_t)(ry + 1) < 1440,
                  "taps inside %d", r);
        }
    }
    const RhiRect band = {100, 200, 50, 60};
    CHECK(rd__crack_straight_inside(RD_CRS_22, 3042, 1440, band, &in) && in.x == 100 &&
              in.y == 200 && in.w == 50 && in.h == 60,
          "clipped");
    const RhiRect edge = {0, 0, 3, 1440};
    CHECK(!rd__crack_straight_inside(RD_CRS_22, 3042, 1440, edge, &in), "edge none");

    /* t5 */
    const float share = 1.0f / (float)RD_CRACK_BEHIND;
    uint64_t texels = 0, cracks = 0, early = 0;
    for (uint32_t seed = 1; seed <= 6; seed++) {
        fillDepth(seed * 0x1234567u);
        for (int r = 0; r < RD_CRS_COUNT; r++) {
            uint32_t rx, ry;
            rd__crack_straight_reach(r, &rx, &ry);
            const RhiRect all = {0, 0, MW, MH};
            if (!rd__crack_straight_inside(r, MW, MH, all, &in)) {
                CHECK(false, "mirror inside");
                continue;
            }
            for (int y = in.y; y < in.y + (int)in.h; y++) {
                for (int x = in.x; x < in.x + (int)in.w; x++) {
                    int ax, ay, bx, by;
                    const bool a = crackAt(x, y, (int)rx, (int)ry, share, &ax, &ay);
                    const bool b = csFill(x, y, (int)rx, (int)ry, share, &bx, &by);
                    if (a != b || (a && (ax != bx || ay != by))) {
                        CHECK(false,
                              "mirror apart at %d,%d reach %ux%u seed %u: %d %d,%d / %d %d,%d", x,
                              y, rx, ry, seed, a, ax, ay, b, bx, by);
                        goto mirrorDone;
                    }
                    texels++;
                    cracks += a;
                    const float dp = s_z[y][x];
                    early += !(nearOf(x, y, 1, 0, ((int)rx + 1) / 2, dp, share) ||
                               nearOf(x, y, 0, 1, ((int)ry + 1) / 2, dp, share));
                }
            }
        }
    }
mirrorDone:
    printf("mirror: %llu texels, %llu cracks, %llu left early\n", (unsigned long long)texels,
           (unsigned long long)cracks, (unsigned long long)early);
    CHECK(cracks > 0 && early > 0 && cracks < texels, "the mirror's cases all ran");

    /* t6 */
    char *src = slurp(ICO_SHADER_SRC_DIR "/crack_straight.hlsl");
    CHECK(src != NULL, "crack_straight.hlsl not read");
    if (src) {
        const char *body = strstr(src, "    // the runs' taps");
        CHECK(body != NULL, "the runs' taps");
        const char *bodyEnd = body ? strstr(body, "\n#if ") : NULL; /* the entries */
        CHECK(bodyEnd != NULL, "the entries after cs_fill");
        for (const char *k = body; k && bodyEnd && k < bodyEnd; k++) {
            if (strncmp(k, " if (", 5) == 0 || strncmp(k, "while (", 7) == 0 ||
                strncmp(k, "discard", 7) == 0 || strncmp(k, " && ", 4) == 0 ||
                strncmp(k, " || ", 4) == 0) {
                CHECK(false, "a branch keyword after the early leave: %.24s", k);
                break;
            }
        }
        CHECK(strstr(src, "discard;") == NULL, "no discard");
        free(src);
    }

    printf("rd_crack_straight_test: %s (%d failures)\n", failures ? "FAILED" : "ok", failures);
    return failures ? 1 : 0;
}
