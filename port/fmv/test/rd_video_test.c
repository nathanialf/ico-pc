/*
 * port/fmv/test/rd_video_test.c
 *
 * port/render/rd_video.c on rd's headless device (lavapipe in the
 * container): pictures in, the present target read back.
 *
 *   flat     a flat picture of a known colour: every pixel in the picture's
 *            rectangle is the IPU CSC of that colour, the bars around it are
 *            the clear colour
 *   ramp     a 64 x 48 picture shown 1:1 with varied luma and per-2x2 chroma:
 *            every pixel equals the CPU model of the IPU CSC (point-sampled
 *            chroma), bit for bit
 *   mirror   the same picture with the mirror mode on: flipped; with it
 *            off: unflipped
 *   crt      a 720 x 576 film at an 800 x 480 output: with the
 *            CRT filter off no CRT pass is drawn and the box is the flat
 *            picture; on (scanlines), each frame and each clear frame is
 *            one CRT pass on the film's grid (512 triads, 288 field lines),
 *            the box shows the beam's lines, keeps the picture's light and
 *            stays black around it; off again, the plain picture
 *   fit      a 720 x 576 picture in a 720 x 480 display area
 *            (a 576-line film under the 60 Hz video mode) at a 240 x 108
 *            output: the picture is fitted into the 144 x 108 box, its top
 *            band on the box's first rows and its bottom band on the last
 *            (the whole picture, not a 1.2x picture cut by the box), black
 *            around it
 *   field    rd_video_field at 1:1: the ramp as previous, current and next
 *            picture (nothing moves), either field, is the ramp woven,
 *            bit for bit the IPU model; then an interlaced film of a bar
 *            moving between the fields (the top field from one instant,
 *            the bottom from the next): woven as decoded its rows
 *            alternate, each field deinterlaced is the bar of that field's
 *            instant over the whole height, no row alternation; afterwards
 *            rd_video_frame shows the ramp exactly again
 *   late     rd_video_set_late with a render thread of the test's own: a
 *            field handed over and not waited for is the waited field's
 *            picture byte for byte (its pictures copied, the overlay's
 *            layers collected at the hand-over), the fields behind it are
 *            left out; without a render thread, or with the rule off, the
 *            field waits
 *   order    the same with the jobs on a second thread (a host whose post
 *            runs them on a worker): at the end of a late field's job,
 *            everything done but the busy flag's clear, the game thread's
 *            next field is still left out, so the job's end never drops
 *            the next field's overlay layers; then fields handed over as
 *            soon as the flag clears: the overlay is called once for each
 *            on the game thread and never on the worker
 *   overlay  the presentation overlay's two layers (the touch controls, the
 *            popups) are drawn over the film's picture, in its 4:3 box, and
 *            not drawn when none is registered
 *
 * Exit 77 without a device.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../fmv/rd_video.h"
#include "ico_thread.h"
#include "rd_internal.h"
#include "rd_ring.h"
#include "vk/rhi_vk.h"

static int failures;

#define CHECK(cond, ...)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

/* The IPU's CSC (yuv.hlsl's ipu_csc; PCSX2 yuv2rgb_reference's constants). */
static void ipu_csc(int Y, int Cb, int Cr, uint8_t rgb[3])
{
    int lum = (0x95 * (Y - 16 > 0 ? Y - 16 : 0)) >> 6;
    int cb = Cb - 128, cr = Cr - 128;
    int rcr = (0xCC * cr) >> 6, gcr = (-0x68 * cr) >> 6, gcb = (-0x32 * cb) >> 6,
        bcb = (0x102 * cb) >> 6;
    int c[3] = {(lum + rcr + 1) >> 1, (lum + gcr + gcb + 1) >> 1, (lum + bcb + 1) >> 1};
    for (int i = 0; i < 3; i++) {
        rgb[i] = (uint8_t)(c[i] < 0 ? 0 : c[i] > 255 ? 255 : c[i]);
    }
}

#define OW 64
#define OH 48

static uint8_t s_out[OW * OH * 4];

static int readOut(void)
{
    uint32_t w = 0, h = 0;
    if (!rd__read_present(s_out, sizeof(s_out), &w, &h) || w != OW || h != OH) {
        printf("FAIL: readback (%u x %u)\n", w, h);
        failures++;
        return -1;
    }
    return 0;
}

/* The first use: a movie's first clear draws the films' field pass once,
   off screen, before the movie's clock (rd_video.c
   warmVideo); the clear's own picture is the clear colour alone, and a
   field of the display area's size after it makes no texture (the planes
   and the field's target are there) */
static void testFirstUse(void)
{
    const uint8_t grey[4] = {0x40, 0x80, 0xC0, 0x80};
    static uint8_t y[OW * OH], u[(OW / 2) * (OH / 2)], v[(OW / 2) * (OH / 2)];
    const RdVideoPicture pic = {y, u, v, {OW, OW / 2, OW / 2}};
    RhiStats s0, s1, s2;
    uint32_t failed = 0;

    CHECK(rd_video_first_use() == 0, "first use: said drawn (%d) before any movie",
          rd_video_first_use());
    rd_video_set_display(OW, OH);
    rhi_get_stats(&s0);
    const uint32_t presents0 = rd_video_presents(&failed);
    CHECK(rd_video_clear(grey) == 0, "first use: clear");
    rhi_get_stats(&s1);
    CHECK(rd_video_first_use() == 1,
          "first use: the field pass not drawn before the movie's clock");
    /* the field pass's two draws: the field, then the box */
    CHECK(s1.draws - s0.draws == 2, "first use: %llu draws at the first clear, not the pass's 2",
          (unsigned long long)(s1.draws - s0.draws));
    CHECK(rd_video_presents(&failed) == presents0, "first use: counted as a movie's picture");
    if (readOut() == 0) {
        int bad = 0;
        for (int i = 0; i < OW * OH; i++) {
            bad += s_out[i * 4] != grey[0] || s_out[i * 4 + 1] != grey[1] ||
                   s_out[i * 4 + 2] != grey[2];
        }
        CHECK(bad == 0, "first use: %d pixels of the clear are not its colour", bad);
    }
    memset(y, 16, sizeof(y));
    memset(u, 128, sizeof(u));
    memset(v, 128, sizeof(v));
    CHECK(rd_video_field(&pic, &pic, &pic, OW, OH, 0, 1, RD_VIDEO_DEINTERLACE) == 0,
          "first use: the field after");
    rhi_get_stats(&s2);
    CHECK(s2.texturesCreated == s1.texturesCreated,
          "first use: the first field made %llu textures the first use should have left",
          (unsigned long long)(s2.texturesCreated - s1.texturesCreated));
    /* once a device: the next movie's clear draws nothing */
    CHECK(rd_video_clear(grey) == 0, "first use: the second clear");
    rhi_get_stats(&s1);
    CHECK(s1.draws == s2.draws, "first use: drawn again at the second movie");
}

static void testFlat(void)
{
    /* a 32 x 24 picture in a 64 x 48 display area: the box is the whole
       64 x 48 output, the picture its centre 32 x 24 at (16, 12), scaled
       1:1 */
    enum { W = 32, H = 24 };

    static uint8_t y[W * H], u[(W / 2) * (H / 2)], v[(W / 2) * (H / 2)];
    const uint32_t pitch[3] = {W, W / 2, W / 2};
    const uint8_t black[4] = {0, 0, 0, 0x80};
    uint8_t want[3];
    int bad = 0, badBar = 0;

    memset(y, 81, sizeof(y));
    memset(u, 90, sizeof(u));
    memset(v, 240, sizeof(v)); /* BT.601 red-ish */
    ipu_csc(81, 90, 240, want);
    rd_video_set_display(64, 48);
    CHECK(rd_video_clear(black) == 0, "clear");
    CHECK(rd_video_frame(y, u, v, pitch, W, H) == 0, "frame");
    if (readOut() != 0) {
        return;
    }
    for (int py = 0; py < OH; py++) {
        for (int px = 0; px < OW; px++) {
            const uint8_t *p = s_out + (py * OW + px) * 4;
            int in = px >= 16 && px < 16 + W && py >= 12 && py < 12 + H;
            if (in && (p[0] != want[0] || p[1] != want[1] || p[2] != want[2])) {
                bad++;
            }
            if (!in && (p[0] | p[1] | p[2]) != 0) {
                badBar++;
            }
        }
    }
    printf("flat: Y 81 Cb 90 Cr 240 -> %u %u %u (pixel (20, 20) %u %u %u)\n", want[0], want[1],
           want[2], s_out[(20 * OW + 20) * 4], s_out[(20 * OW + 20) * 4 + 1],
           s_out[(20 * OW + 20) * 4 + 2]);
    CHECK(bad == 0, "flat: %d picture pixels differ", bad);
    CHECK(badBar == 0, "flat: %d pixels outside the picture are not the clear colour", badBar);
}

static uint8_t s_y[OW * OH], s_u[(OW / 2) * (OH / 2)], s_v[(OW / 2) * (OH / 2)];

static int checkRamp(int mirrored)
{
    int bad = 0;
    for (int py = 0; py < OH; py++) {
        for (int px = 0; px < OW; px++) {
            int sx = mirrored ? OW - 1 - px : px;
            uint8_t want[3];
            const uint8_t *p = s_out + (py * OW + px) * 4;
            ipu_csc(s_y[py * OW + sx], s_u[(py / 2) * (OW / 2) + sx / 2],
                    s_v[(py / 2) * (OW / 2) + sx / 2], want);
            if (p[0] != want[0] || p[1] != want[1] || p[2] != want[2]) {
                if (bad < 3) {
                    printf("  (%d, %d): got %u %u %u want %u %u %u\n", px, py, p[0], p[1], p[2],
                           want[0], want[1], want[2]);
                }
                bad++;
            }
        }
    }
    return bad;
}

static void testRamp(void)
{
    const uint32_t pitch[3] = {OW, OW / 2, OW / 2};

    for (int i = 0; i < OW * OH; i++) {
        s_y[i] = (uint8_t)((i * 37 + (i / OW) * 11) & 0xFF); /* includes Y < 16 and > 235 */
    }
    for (int i = 0; i < (OW / 2) * (OH / 2); i++) {
        s_u[i] = (uint8_t)((i * 53 + 7) & 0xFF);
        s_v[i] = (uint8_t)((i * 29 + 200) & 0xFF);
    }
    rd_video_set_display(OW, OH);
    CHECK(rd_video_frame(s_y, s_u, s_v, pitch, OW, OH) == 0, "ramp frame");
    if (readOut() == 0) {
        int bad = checkRamp(0);
        CHECK(bad == 0, "ramp: %d pixels differ from the IPU model", bad);
    }
}

static void setMirror(int on)
{
    RdSettings s = *rd_get_settings();
    s.mirror = (uint8_t)on;
    rd_set_settings(&s);
    rd_begin_frame(); /* settings apply at the next frame */
    rd_discard_frame();
}

static void testMirror(void)
{
    const uint32_t pitch[3] = {OW, OW / 2, OW / 2};

    setMirror(1);
    CHECK(rd_video_frame(s_y, s_u, s_v, pitch, OW, OH) == 0, "mirror frame");
    if (readOut() == 0) {
        int bad = checkRamp(1);
        CHECK(bad == 0, "mirror on: %d pixels differ from the flipped model", bad);
    }
    setMirror(0);
    CHECK(rd_video_frame(s_y, s_u, s_v, pitch, OW, OH) == 0, "unmirrored frame");
    if (readOut() == 0) {
        int bad = checkRamp(0);
        CHECK(bad == 0, "mirror off: %d pixels differ from the unflipped model", bad);
    }
}

/* ------------------------------------------------------- the CRT filter */

#define CW 800
#define CH 480

static uint8_t s_big[CW * CH * 4];

static void setCrt(RdCrtMode mode, uint32_t w, uint32_t h)
{
    RdSettings s = *rd_get_settings();
    rd_crt_settings(&s, mode, 1.0f);
    s.outputWidth = w;
    s.outputHeight = h;
    rd_set_settings(&s);
    rd_begin_frame(); /* settings apply at the next frame */
    rd_discard_frame();
}

/* the box's (640 x 480 at x 80) mean luma, its rows' spread (the largest
 * row mean less the smallest) and the lit pixels outside it */
static int measure(double *mean, double *spread, int *outside)
{
    uint32_t w = 0, h = 0;
    if (!rd__read_present(s_big, sizeof(s_big), &w, &h) || w != CW || h != CH) {
        printf("FAIL: crt readback (%u x %u)\n", w, h);
        failures++;
        return -1;
    }
    double sum = 0.0, lo = 1e9, hi = -1.0;
    *outside = 0;
    for (int y = 0; y < CH; y++) {
        double row = 0.0;
        for (int x = 0; x < CW; x++) {
            const uint8_t *p = s_big + (y * CW + x) * 4;
            const double l = 0.299 * p[0] + 0.587 * p[1] + 0.114 * p[2];
            if (x >= 80 && x < 720) {
                row += l;
            } else if (p[0] | p[1] | p[2]) {
                (*outside)++;
            }
        }
        row /= 640.0;
        sum += row;
        /* away from the tube's rounded corners and the edge's lines */
        if (y >= 40 && y < CH - 40) {
            lo = row < lo ? row : lo;
            hi = row > hi ? row : hi;
        }
    }
    *mean = sum / CH;
    *spread = hi - lo;
    return 0;
}

static void testCrt(void)
{
    enum { W = 720, H = 576 };

    static uint8_t y[W * H], u[(W / 2) * (H / 2)], v[(W / 2) * (H / 2)];
    const uint32_t pitch[3] = {W, W / 2, W / 2};
    const uint8_t black[4] = {0, 0, 0, 0x80};
    memset(y, 160, sizeof(y));
    memset(u, 128, sizeof(u));
    memset(v, 128, sizeof(v));
    rd_video_set_display(W, H);

    /* off: no pass, a flat box */
    setCrt(RD_CRT_OFF, CW, CH);
    const uint32_t n0 = rd__crt_last_pass(NULL, NULL);
    CHECK(rd_video_frame(y, u, v, pitch, W, H) == 0, "crt off: frame");
    double offMean = 0.0, spread = 0.0;
    int outside = 0;
    if (measure(&offMean, &spread, &outside) == 0) {
        printf("crt off: box luma %.1f, rows' spread %.2f, %d lit outside\n", offMean, spread,
               outside);
        CHECK(rd__crt_last_pass(NULL, NULL) == n0, "crt off: no CRT pass drawn");
        CHECK(spread < 0.01 && outside == 0, "crt off: the plain picture in the box");
    }

    /* on: one pass a frame, the film's grid, scanlines in the box */
    setCrt(RD_CRT_SCANLINES, CW, CH);
    CHECK(rd_video_clear(black) == 0, "crt on: clear");
    uint32_t vw = 0, vh = 0;
    CHECK(rd__crt_last_pass(&vw, &vh) == n0 + 1,
          "crt on: the clear frame drawn through the filter");
    CHECK(rd_video_frame(y, u, v, pitch, W, H) == 0, "crt on: frame");
    CHECK(rd__crt_last_pass(&vw, &vh) == n0 + 2, "crt on: the film frame drawn through the filter");
    CHECK(vw == 512 && vh == H / 2, "crt on: the film's grid %u x %u (want 512 x %u)", vw, vh,
          H / 2);
    double crtMean = 0.0;
    if (measure(&crtMean, &spread, &outside) == 0) {
        printf("crt on: box luma %.1f, rows' spread %.2f, %d lit outside\n", crtMean, spread,
               outside);
        CHECK(spread > 8.0, "crt on: the beam's lines in the box (spread %.2f)", spread);
        CHECK(crtMean > offMean * 0.85 && crtMean < offMean * 1.05,
              "crt on: the picture keeps its light (%.1f against %.1f)", crtMean, offMean);
        CHECK(outside == 0, "crt on: black around the box (%d lit)", outside);
    }

    /* off again */
    setCrt(RD_CRT_OFF, CW, CH);
    const uint32_t n1 = rd__crt_last_pass(NULL, NULL);
    CHECK(rd_video_frame(y, u, v, pitch, W, H) == 0, "crt off again: frame");
    double again = 0.0;
    if (measure(&again, &spread, &outside) == 0) {
        CHECK(rd__crt_last_pass(NULL, NULL) == n1 && spread < 0.01 && fabs(again - offMean) < 0.01,
              "crt off again: the plain picture, no pass");
    }
    setCrt(RD_CRT_OFF, OW, OH);
}

/* ------------------------------------ a picture taller than the area */

#define FW 240
#define FH 108

static uint8_t s_fit[FW * FH * 4];

static void testFit(void)
{
    enum { W = 720, H = 576, BAND = 16 };

    static uint8_t y[W * H], u[(W / 2) * (H / 2)], v[(W / 2) * (H / 2)];
    const uint32_t pitch[3] = {W, W / 2, W / 2};
    /* three bands of luma by picture row: the top 16 rows, the middle, the
       bottom 16 rows; neutral chroma */
    for (int r = 0; r < H; r++) {
        const uint8_t l = r < BAND ? 235 : r >= H - BAND ? 60 : 140;
        memset(y + (size_t)r * W, l, W);
    }
    memset(u, 128, sizeof(u));
    memset(v, 128, sizeof(v));
    uint8_t top[3], mid[3], bot[3];
    ipu_csc(235, 128, 128, top);
    ipu_csc(140, 128, 128, mid);
    ipu_csc(60, 128, 128, bot);

    rd_video_set_display(720, 480);
    setCrt(RD_CRT_OFF, FW, FH);
    CHECK(rd_video_frame(y, u, v, pitch, W, H) == 0, "fit: frame");
    uint32_t ow = 0, oh = 0;
    if (!rd__read_present(s_fit, sizeof(s_fit), &ow, &oh) || ow != FW || oh != FH) {
        printf("FAIL: fit readback (%u x %u)\n", ow, oh);
        failures++;
    } else {
        /* the box: 144 x 108 at x 48 (rd__present_box 4:3); the picture's
           576 rows at 108/576 = 0.1875 output rows each: the top band on
           rows 0-2, the middle on 3-104, the bottom band on 105-107 (at the
           old 108/480 scale the top band sat above the box, cut away) */
        int badTop = 0, badMid = 0, badBot = 0, badBar = 0;
        for (int py = 0; py < FH; py++) {
            const uint8_t *want = py < 3 ? top : py >= FH - 3 ? bot : mid;
            for (int px = 0; px < FW; px++) {
                const uint8_t *p = s_fit + (py * FW + px) * 4;
                if (px < 48 || px >= 48 + 144) {
                    badBar += (p[0] | p[1] | p[2]) != 0;
                } else if (p[0] != want[0] || p[1] != want[1] || p[2] != want[2]) {
                    if (py < 3) {
                        badTop++;
                    } else if (py >= FH - 3) {
                        badBot++;
                    } else {
                        badMid++;
                    }
                }
            }
        }
        const uint8_t *r0 = s_fit + (0 * FW + 120) * 4, *rl = s_fit + ((FH - 1) * FW + 120) * 4;
        printf("fit: row 0 %u %u %u (want %u), row %d %u %u %u (want %u)\n", r0[0], r0[1], r0[2],
               top[0], FH - 1, rl[0], rl[1], rl[2], bot[0]);
        CHECK(badTop == 0, "fit: the picture's top rows are not on the box's first rows (%d px)",
              badTop);
        CHECK(badBot == 0, "fit: the picture's bottom rows are not on the box's last rows (%d px)",
              badBot);
        CHECK(badMid == 0, "fit: %d middle pixels differ (the picture is not scaled 108/576)",
              badMid);
        CHECK(badBar == 0, "fit: %d pixels lit outside the 4:3 box", badBar);
    }
    setCrt(RD_CRT_OFF, OW, OH);
}

/* ------------------------------------------- fields of an interlaced film */

/* the scene at instant t: a bar of luma 200, 16 wide, at x = 8 + 6 t on 50 */
static uint8_t scene_luma(int x, int t)
{
    return (uint8_t)(x >= 8 + 6 * t && x < 24 + 6 * t ? 200 : 50);
}

/* interlaced picture k: even rows (the top field, first in time) at
   instant 2k, odd rows at 2k + 1; neutral chroma */
static void interlaced_picture(uint8_t *y, int k)
{
    for (int r = 0; r < OH; r++) {
        for (int x = 0; x < OW; x++) {
            y[r * OW + x] = scene_luma(x, 2 * k + (r & 1));
        }
    }
}

/* the output's pixels that differ from the scene at instant t, and its
   comb count: pixels whose red steps away from both rows around it by more
   than 10 in the same direction */
static void field_measure(int t, int *bad, int *combs)
{
    *bad = 0;
    *combs = 0;
    for (int py = 0; py < OH; py++) {
        for (int px = 0; px < OW; px++) {
            uint8_t want[3];
            const uint8_t *p = s_out + (py * OW + px) * 4;
            ipu_csc(scene_luma(px, t), 128, 128, want);
            if (p[0] != want[0] || p[1] != want[1] || p[2] != want[2]) {
                (*bad)++;
            }
            if (py > 0 && py + 1 < OH) {
                const int e1 = (int)p[0] - (int)s_out[((py - 1) * OW + px) * 4];
                const int e2 = (int)p[0] - (int)s_out[((py + 1) * OW + px) * 4];
                if ((e1 > 10 && e2 > 10) || (e1 < -10 && e2 < -10)) {
                    (*combs)++;
                }
            }
        }
    }
}

static void testField(void)
{
    const uint32_t pitch[3] = {OW, OW / 2, OW / 2};
    const RdVideoPicture ramp = {s_y, s_u, s_v, {OW, OW / 2, OW / 2}};

    rd_video_set_display(OW, OH);
    /* a still picture: woven exactly, either field, either order */
    for (int field = 0; field < 2; field++) {
        for (int tff = 0; tff < 2; tff++) {
            CHECK(rd_video_field(&ramp, &ramp, &ramp, OW, OH, field, tff, RD_VIDEO_DEINTERLACE) ==
                      0,
                  "field: still frame");
            if (readOut() == 0) {
                const int bad = checkRamp(0);
                CHECK(bad == 0,
                      "field: a still picture's field %d (%s first): %d pixels differ "
                      "from the woven ramp",
                      field, tff ? "top" : "bottom", bad);
            }
        }
    }

    /* motion between the fields */
    static uint8_t py[3][OW * OH], pu[(OW / 2) * (OH / 2)], pv[(OW / 2) * (OH / 2)];
    memset(pu, 128, sizeof(pu));
    memset(pv, 128, sizeof(pv));
    RdVideoPicture pic[3];
    for (int k = 0; k < 3; k++) {
        interlaced_picture(py[k], k);
        pic[k] = (RdVideoPicture){py[k], pu, pv, {OW, OW / 2, OW / 2}};
    }
    int bad = 0, combs = 0;
    /* the middle picture (instants 2 and 3) woven as decoded */
    CHECK(rd_video_field(&pic[0], &pic[1], &pic[2], OW, OH, 0, 1, RD_VIDEO_WEAVE_CUR) == 0,
          "field: woven");
    if (readOut() == 0) {
        field_measure(2, &bad, &combs);
        printf("field: woven as decoded, %d comb pixels\n", combs);
        CHECK(combs > 0, "field: the interlaced picture woven shows no combing");
    }
    for (int field = 0; field < 2; field++) {
        CHECK(rd_video_field(&pic[0], &pic[1], &pic[2], OW, OH, field, 1, RD_VIDEO_DEINTERLACE) ==
                  0,
              "field: deinterlaced");
        if (readOut() == 0) {
            field_measure(2 + field, &bad, &combs);
            printf("field %d deinterlaced: %d pixels off the instant's scene, %d comb pixels\n",
                   field, bad, combs);
            CHECK(combs == 0, "field %d: %d comb pixels after the deinterlacer", field, combs);
            CHECK(bad == 0, "field %d: %d pixels are not the scene of the field's instant", field,
                  bad);
        }
    }

    /* the single-picture path afterwards: the ramp, bit for bit */
    CHECK(rd_video_frame(s_y, s_u, s_v, pitch, OW, OH) == 0, "field: ramp after");
    if (readOut() == 0) {
        const int b = checkRamp(0);
        CHECK(b == 0, "field: the ramp after the field path: %d pixels differ", b);
    }
}

/* the movie's box is the 2D layer's 4:3 box inside the picture's box
 * (rd_present.c rd__ui_box): the 4:3 pillar of a 16:9 picture on a 16:9
 * output, the picture's own 4:3 part when the output is another shape.
 * The picture is the frame's exact width with Full pixel on and off (off
 * masks the game's border over it, the movie box is the same) */
static void testMovieBox(void)
{
    const uint32_t gsW = g_rd.gsW;
    const float fw = g_rd.frameWExact, fa = g_rd.frameAspect;
    const uint8_t fp = g_rd.settings.fullPixel, bm = g_rd.settings.borderMask;
    RhiRect a, b;
    g_rd.gsW = 688;
    g_rd.settings.fullPixel = 0;
    g_rd.settings.borderMask = 1;
    g_rd.frameWExact = 0.0f;
    g_rd.frameAspect = 16.0f / 9.0f;
    rd__ui_box(1920, 1080, &a);
    rd__present_box(1920, 1080, 4.0f / 3.0f, &b);
    CHECK(a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h,
          "movie box: full pixel off: the 4:3 pillar of the exact width, as on (%d,%d %ux%u)", a.x,
          a.y, a.w, a.h);
    g_rd.settings.fullPixel = 1;
    g_rd.settings.borderMask = 0;
    g_rd.frameWExact = 0.0f;
    g_rd.frameAspect = 16.0f / 9.0f;
    rd__ui_box(1920, 1080, &a);
    rd__present_box(1920, 1080, 4.0f / 3.0f, &b);
    CHECK(a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h,
          "movie box: 16:9 picture on 16:9: the 4:3 pillar (%d,%d %ux%u)", a.x, a.y, a.w, a.h);
    /* the 16:9 picture letterboxed in 5:4 (1280 x 720 at y 152): its 4:3 part is 960 across */
    rd__ui_box(1280, 1024, &a);
    CHECK(a.x == 160 && a.y == 152 && a.w == 960 && a.h == 720,
          "movie box: 16:9 picture in 5:4: its 960 x 720 4:3 part (%d,%d %ux%u)", a.x, a.y, a.w,
          a.h);
    g_rd.gsW = 512;
    rd__ui_box(1920, 1080, &a);
    CHECK(a.x == b.x && a.w == b.w && a.h == b.h, "movie box: 4:3 frame: the 4:3 box");
    g_rd.gsW = gsW;
    g_rd.frameWExact = fw;
    g_rd.frameAspect = fa;
    g_rd.settings.fullPixel = fp;
    g_rd.settings.borderMask = bm;
}

/* The film's present draws the overlay (Android's touch controls and the
 * popups were missing during a movie, so Auto mode never came back on a
 * tap): both layers' rectangles are on the output, laid out in the film's
 * 4:3 box. */
typedef struct FilmOv {
    int calls;
    RdRect box;
    int at; /* the rectangle's corner, output pixels (4 across) */
    uint8_t rgba[4];
} FilmOv;

static void filmOverlay(const RdOverlayCtx *ctx, void *user)
{
    FilmOv *o = user;
    RdScreenVtx v[2];
    memset(v, 0, sizeof(v));
    o->calls++;
    o->box = ctx->box;
    v[0].x = o->at * 16;
    v[0].y = o->at * 16;
    v[1].x = (o->at + 4) * 16;
    v[1].y = (o->at + 4) * 16;
    v[0].q = v[1].q = 1.0f;
    memcpy(v[0].rgba, o->rgba, 4);
    memcpy(v[1].rgba, o->rgba, 4);
    rd_overlay_prims(RD_PRIM_SPRITES, v, 2, (RdTex){0}, RD_BLEND_LERP_AS);
}

static void testOverlay(void)
{
    enum { W = 32, H = 24 };

    static uint8_t y[W * H], u[(W / 2) * (H / 2)], v[(W / 2) * (H / 2)];
    const uint32_t pitch[3] = {W, W / 2, W / 2};
    const uint8_t black[4] = {0, 0, 0, 0x80};
    FilmOv mainL = {0, {0, 0, 0, 0}, 2, {255, 0, 0, 128}};
    FilmOv topL = {0, {0, 0, 0, 0}, 8, {0, 255, 0, 128}};
    RhiRect want;

    memset(y, 81, sizeof(y));
    memset(u, 90, sizeof(u));
    memset(v, 240, sizeof(v));
    rd_video_set_display(64, 48);
    rd__ui_box(OW, OH, &want);
    rd_set_present_overlay(filmOverlay, &mainL);
    rd_set_present_overlay_top(filmOverlay, &topL);
    CHECK(rd_video_clear(black) == 0, "overlay: clear");
    CHECK(mainL.calls == 1 && topL.calls == 1, "overlay: a clear frame calls both layers (%d, %d)",
          mainL.calls, topL.calls);
    CHECK(rd_video_frame(y, u, v, pitch, W, H) == 0, "overlay: frame");
    CHECK(mainL.calls == 2 && topL.calls == 2, "overlay: a film frame calls both layers (%d, %d)",
          mainL.calls, topL.calls);
    CHECK(mainL.box.x == want.x && mainL.box.y == want.y && mainL.box.w == want.w &&
              mainL.box.h == want.h,
          "overlay: the layer's box is the film's 4:3 box (%d,%d %ux%u)", mainL.box.x, mainL.box.y,
          mainL.box.w, mainL.box.h);
    if (readOut() == 0) {
        /* both rectangles are in the bars around the 32 x 24 picture */
        const uint8_t *a = s_out + (4 * OW + 4) * 4;
        const uint8_t *b = s_out + (10 * OW + 10) * 4;
        const uint8_t *c = s_out + (44 * OW + 56) * 4;
        CHECK(a[0] > 0 && a[1] == 0, "overlay: the main layer's rectangle (%u %u %u)", a[0], a[1],
              a[2]);
        CHECK(b[1] > 0 && b[0] == 0, "overlay: the top layer's rectangle (%u %u %u)", b[0], b[1],
              b[2]);
        CHECK((c[0] | c[1] | c[2]) == 0, "overlay: the bars are black elsewhere (%u %u %u)", c[0],
              c[1], c[2]);
    }
    rd_set_present_overlay(NULL, NULL);
    rd_set_present_overlay_top(NULL, NULL);
    CHECK(rd_video_frame(y, u, v, pitch, W, H) == 0, "overlay: frame without it");
    if (readOut() == 0) {
        const uint8_t *a = s_out + (4 * OW + 4) * 4;
        CHECK((a[0] | a[1] | a[2]) == 0, "overlay: none registered, none drawn");
    }
}

/* Late fields (rd_video_set_late; movie_pace.h): with a render thread a
 * field is handed over and not waited for, the next one left out while it
 * is in flight, and the picture drawn is the waited field's byte for byte,
 * the overlay's layers (collected at the hand-over, on this thread) with
 * it.  The test's own host runs a job that is not waited for at the next
 * drain, on this thread. */
static struct {
    void (*fn)(void *arg);
    void *arg;
    int posts;
} s_lateHost;

static bool latePost(void *u, void (*fn)(void *arg), void *arg, bool picture, bool wait)
{
    (void)u;
    (void)picture;
    if (wait) {
        fn(arg);
    } else {
        s_lateHost.fn = fn;
        s_lateHost.arg = arg;
        s_lateHost.posts++;
    }
    return true;
}

static uint64_t lateDrain(void *u)
{
    (void)u;
    void (*fn)(void *arg) = s_lateHost.fn;
    s_lateHost.fn = NULL;
    if (fn) {
        fn(s_lateHost.arg);
    }
    return 0;
}

static void testLate(void)
{
    static const RdThreadHost host = {NULL, latePost, lateDrain, false, false, NULL, NULL};
    static uint8_t py[3][OW * OH], pu[(OW / 2) * (OH / 2)], pv[(OW / 2) * (OH / 2)];
    static uint8_t want[2][OW * OH * 4];
    RdVideoPicture pic[3];
    FilmOv mainL = {0, {0, 0, 0, 0}, 2, {255, 0, 0, 128}};
    uint32_t handed0, left0, handed, left, failed0, failed;
    int have[2] = {0, 0};

    memset(pu, 100, sizeof(pu));
    memset(pv, 160, sizeof(pv));
    for (int k = 0; k < 3; k++) {
        interlaced_picture(py[k], k);
        pic[k] = (RdVideoPicture){py[k], pu, pv, {OW, OW / 2, OW / 2}};
    }
    rd_video_set_display(OW, OH);
    rd_set_present_overlay(filmOverlay, &mainL);
    /* the two fields waited for: the pictures to match */
    for (int field = 0; field < 2; field++) {
        CHECK(rd_video_field(&pic[0], &pic[1], &pic[2], OW, OH, field, 1, RD_VIDEO_DEINTERLACE) ==
                  0,
              "late: field %d waited for", field);
        if (readOut() == 0) {
            memcpy(want[field], s_out, sizeof(s_out));
            have[field] = 1;
        }
    }
    /* the rule on without a render thread: waited for as before */
    rd_video_late_counts(&handed0, &left0);
    rd_video_set_late(1);
    CHECK(rd_video_field(&pic[0], &pic[1], &pic[2], OW, OH, 0, 1, RD_VIDEO_DEINTERLACE) == 0,
          "late: no render thread, the field waits");
    rd_video_late_counts(&handed, &left);
    CHECK(handed == handed0 && left == left0, "late: no render thread, none handed over");
    if (have[0] && readOut() == 0) {
        CHECK(memcmp(want[0], s_out, sizeof(s_out)) == 0, "late: that field's picture");
    }

    rd_set_thread_host(&host);
    const uint32_t presents0 = rd_video_presents(&failed0);
    const uint32_t done0 = rd_video_late_done(NULL);
    const int calls0 = mainL.calls;
    /* handed over: not drawn yet, the overlay's layers collected here */
    CHECK(rd_video_field(&pic[0], &pic[1], &pic[2], OW, OH, 1, 1, RD_VIDEO_DEINTERLACE) == 0,
          "late: field 1 handed over");
    CHECK(rd_video_late_done(NULL) == done0, "late: not ended before the drain");
    CHECK(s_lateHost.posts == 1 && s_lateHost.fn != NULL, "late: posted, not run (%d)",
          s_lateHost.posts);
    CHECK(mainL.calls == calls0 + 1, "late: the layers collected at the hand-over (%d)",
          mainL.calls - calls0);
    /* the caller's pictures may change at once: the hand-over copied them */
    memset(py[1], 0, sizeof(py[1]));
    /* in flight: the next fields are left out, nothing collected or posted */
    CHECK(rd_video_field(&pic[0], &pic[1], &pic[2], OW, OH, 0, 1, RD_VIDEO_DEINTERLACE) == 1 &&
              rd_video_field(&pic[0], &pic[1], &pic[2], OW, OH, 1, 1, RD_VIDEO_DEINTERLACE) == 1,
          "late: the fields behind it are left out");
    CHECK(s_lateHost.posts == 1 && mainL.calls == calls0 + 1, "late: nothing posted for them");
    (void)rd_thread_drain();
    CHECK(mainL.calls == calls0 + 1, "late: the job copies the layers, calls none (%d)",
          mainL.calls - calls0);
    rd_video_late_counts(&handed, &left);
    CHECK(handed == handed0 + 1 && left == left0 + 2, "late: 1 handed over, 2 left out (%u, %u)",
          handed - handed0, left - left0);
    {
        uint64_t jobNs = 0;
        CHECK(rd_video_late_done(&jobNs) == done0 + 1 && jobNs > 0,
              "late: the field's end counted with its time");
    }
    CHECK(rd_video_presents(&failed) == presents0 + 1 && failed == failed0,
          "late: one present counted, none failed");
    if (have[1] && readOut() == 0) {
        CHECK(memcmp(want[1], s_out, sizeof(s_out)) == 0,
              "late: the field handed over is the waited field's picture byte for byte");
    }
    /* free again: the next one is handed over, and drawn from its own bytes */
    interlaced_picture(py[1], 1);
    CHECK(rd_video_field(&pic[0], &pic[1], &pic[2], OW, OH, 0, 1, RD_VIDEO_DEINTERLACE) == 0 &&
              s_lateHost.posts == 2,
          "late: the next field after it ended is handed over");
    (void)rd_thread_drain();
    if (have[0] && readOut() == 0) {
        CHECK(memcmp(want[0], s_out, sizeof(s_out)) == 0, "late: field 0 handed over, its picture");
    }
    /* the rule off: waited for (the host runs a waited job at once) */
    rd_video_set_late(0);
    CHECK(rd_video_field(&pic[0], &pic[1], &pic[2], OW, OH, 1, 1, RD_VIDEO_DEINTERLACE) == 0 &&
              s_lateHost.posts == 2,
          "late: off, the field waits");
    if (have[1] && readOut() == 0) {
        CHECK(memcmp(want[1], s_out, sizeof(s_out)) == 0, "late: off, its picture");
    }
    rd_set_thread_host(NULL);
    rd_set_present_overlay(NULL, NULL);
}

/* The order at a late field's end, with the jobs on a second thread (the
 * late race: the job cleared its busy flag itself, and the job's end on
 * the render thread then dropped the overlay's hand-over and read the
 * post's record, both of which the game thread's next field had already
 * written; that field's overlay was then called from the render thread).
 * The host's post hands each job to a worker; a waited post returns when
 * its job has ended. */
static struct {
    IcoMutex *m;
    IcoCond *c;
    IcoThread *t;
    void (*fn)(void *arg);
    void *arg;
    int have, running, quit;
    /* the hook's gate at a job's end (gate: the next end stops there) */
    int gate, atEnd, go;
    int busyAtEnd; /* rd__video_late_busy there: 1 wanted */
    int ends;      /* the late jobs' ends seen */
} s_th;

static __thread int t_worker;
static int s_ovGame;   /* the overlay's calls on the game thread */
static int s_ovWorker; /* __atomic: its calls on the worker */

static void orderOverlay(const RdOverlayCtx *ctx, void *user)
{
    if (t_worker) {
        __atomic_add_fetch(&s_ovWorker, 1, __ATOMIC_RELAXED);
    } else {
        s_ovGame++;
    }
    filmOverlay(ctx, user);
}

static void orderWorker(void *arg)
{
    (void)arg;
    t_worker = 1;
    ico_mutex_lock(s_th.m);
    for (;;) {
        while (!s_th.have && !s_th.quit) {
            ico_cond_wait(s_th.c, s_th.m);
        }
        if (!s_th.have) {
            break;
        }
        void (*fn)(void *a) = s_th.fn;
        void *a = s_th.arg;
        s_th.have = 0;
        s_th.running = 1;
        ico_mutex_unlock(s_th.m);
        fn(a);
        ico_mutex_lock(s_th.m);
        s_th.running = 0;
        ico_cond_broadcast(s_th.c);
    }
    ico_mutex_unlock(s_th.m);
}

static bool orderPost(void *u, void (*fn)(void *arg), void *arg, bool picture, bool wait)
{
    (void)u;
    (void)picture;
    ico_mutex_lock(s_th.m);
    while (s_th.have || s_th.running) { /* behind what was posted before */
        ico_cond_wait(s_th.c, s_th.m);
    }
    s_th.fn = fn;
    s_th.arg = arg;
    s_th.have = 1;
    ico_cond_broadcast(s_th.c);
    while (wait && (s_th.have || s_th.running)) {
        ico_cond_wait(s_th.c, s_th.m);
    }
    ico_mutex_unlock(s_th.m);
    return true;
}

static uint64_t orderDrain(void *u)
{
    (void)u;
    ico_mutex_lock(s_th.m);
    while (s_th.have || s_th.running) {
        ico_cond_wait(s_th.c, s_th.m);
    }
    ico_mutex_unlock(s_th.m);
    return 0;
}

/* on the worker, at a late job's end before its flag clears */
static void orderHook(int at)
{
    if (at != RD_THREAD_HOOK_POST_END) {
        return;
    }
    ico_mutex_lock(s_th.m);
    s_th.ends++;
    if (s_th.gate) {
        s_th.gate = 0;
        s_th.busyAtEnd = rd__video_late_busy() ? 1 : 0;
        s_th.atEnd = 1;
        ico_cond_broadcast(s_th.c);
        while (!s_th.go) { /* the game thread tries its next field here */
            ico_cond_wait(s_th.c, s_th.m);
        }
        s_th.go = 0;
    }
    ico_mutex_unlock(s_th.m);
}

static void testLateOrder(void)
{
    enum { FREE_FIELDS = 24 };

    static const RdThreadHost host = {NULL, orderPost, orderDrain, false, false, NULL, NULL};
    static uint8_t py[3][OW * OH], pu[(OW / 2) * (OH / 2)], pv[(OW / 2) * (OH / 2)];
    static uint8_t want[OW * OH * 4];
    RdVideoPicture pic[3];
    FilmOv mainL = {0, {0, 0, 0, 0}, 2, {255, 0, 0, 128}};
    uint32_t handed0, left0, handed, left, failed0, failed;
    int haveWant = 0;

    memset(pu, 100, sizeof(pu));
    memset(pv, 160, sizeof(pv));
    for (int k = 0; k < 3; k++) {
        interlaced_picture(py[k], k);
        pic[k] = (RdVideoPicture){py[k], pu, pv, {OW, OW / 2, OW / 2}};
    }
    rd_video_set_display(OW, OH);
    rd_set_present_overlay(orderOverlay, &mainL);
    CHECK(rd_video_field(&pic[0], &pic[1], &pic[2], OW, OH, 0, 1, RD_VIDEO_DEINTERLACE) == 0,
          "order: field 0 waited for");
    if (readOut() == 0) {
        memcpy(want, s_out, sizeof(s_out));
        haveWant = 1;
    }
    memset(&s_th, 0, sizeof(s_th));
    s_th.m = ico_mutex_create();
    s_th.c = ico_cond_create();
    s_th.t = s_th.m != NULL && s_th.c != NULL ? ico_thread_create(orderWorker, NULL) : NULL;
    CHECK(s_th.t != NULL, "order: the worker thread");
    if (s_th.t == NULL) {
        rd_set_present_overlay(NULL, NULL);
        return;
    }
    s_ovGame = s_ovWorker = 0;
    rd_set_thread_host(&host);
    rd__thread_test_hook(orderHook);
    rd_video_set_late(1);
    rd_video_late_counts(&handed0, &left0);
    const uint32_t presents0 = rd_video_presents(&failed0);

    /* one field handed over; its job stops at its end, the flag not cleared */
    ico_mutex_lock(s_th.m);
    s_th.gate = 1;
    ico_mutex_unlock(s_th.m);
    CHECK(rd_video_field(&pic[0], &pic[1], &pic[2], OW, OH, 1, 1, RD_VIDEO_DEINTERLACE) == 0,
          "order: a field handed over");
    ico_mutex_lock(s_th.m);
    while (!s_th.atEnd && (s_th.have || s_th.running)) {
        ico_cond_wait(s_th.c, s_th.m);
    }
    const int atEnd = s_th.atEnd;
    const int busyAtEnd = s_th.busyAtEnd;
    s_th.gate = 0;
    ico_mutex_unlock(s_th.m);
    /* a job that ended without stopping there was posted with no flag for
       its end to clear (it cleared the flag itself, the old order) */
    CHECK(atEnd == 1, "order: the job's end is reached with its flag in the post's record");
    CHECK(!atEnd || busyAtEnd == 1,
          "order: the flag is still set at the job's end on the render thread");
    if (atEnd) {
        /* the game thread's next field while the job's end is still to
           run: left out, no layers collected, nothing posted over the
           job's record */
        const int ov0 = s_ovGame;
        CHECK(rd_video_field(&pic[0], &pic[1], &pic[2], OW, OH, 0, 1, RD_VIDEO_DEINTERLACE) == 1,
              "order: the next field at the job's end is left out");
        CHECK(s_ovGame == ov0, "order: no layers collected for it (%d)", s_ovGame - ov0);
        ico_mutex_lock(s_th.m);
        s_th.go = 1;
        ico_cond_broadcast(s_th.c);
        ico_mutex_unlock(s_th.m);
    }
    const uint32_t leftWant = atEnd ? 1u : 0u;

    /* fields handed over as soon as the flag clears, the worker's job ends
       racing them: each one's layers are collected here, once, and the
       worker never calls the overlay */
    int took = 1;
    const double until = ico_thread_now_ms() + 120000.0;
    while (took < 1 + FREE_FIELDS && ico_thread_now_ms() < until) {
        if (rd__video_late_busy()) {
            continue;
        }
        const int r =
            rd_video_field(&pic[0], &pic[1], &pic[2], OW, OH, took & 1, 1, RD_VIDEO_DEINTERLACE);
        CHECK(r == 0, "order: free field %d handed over (%d)", took, r);
        if (r != 0) {
            break;
        }
        took++;
    }
    (void)rd_thread_drain();
    CHECK(took == 1 + FREE_FIELDS, "order: %d fields handed over (%d)", 1 + FREE_FIELDS, took);
    rd_video_late_counts(&handed, &left);
    CHECK(handed - handed0 == (uint32_t)took && left - left0 == leftWant,
          "order: %d handed over, %u left out (%u, %u)", took, leftWant, handed - handed0,
          left - left0);
    CHECK(s_ovGame == took, "order: the overlay called once a field on the game thread (%d of %d)",
          s_ovGame, took);
    CHECK(__atomic_load_n(&s_ovWorker, __ATOMIC_RELAXED) == 0,
          "order: the overlay never called on the render thread (%d)", s_ovWorker);
    ico_mutex_lock(s_th.m);
    const int ends = s_th.ends;
    ico_mutex_unlock(s_th.m);
    CHECK(ends == took, "order: every job's end seen (%d of %d)", ends, took);
    CHECK(rd_video_presents(&failed) == presents0 + (uint32_t)took && failed == failed0,
          "order: every field presented, none failed");
    /* the last one drawn (field 0, its layers with it) is the waited field's picture */
    if (haveWant && took == 1 + FREE_FIELDS && readOut() == 0) {
        CHECK(memcmp(want, s_out, sizeof(s_out)) == 0,
              "order: the last field is the waited field's picture byte for byte");
    }
    rd_video_set_late(0);
    rd__thread_test_hook(NULL);
    rd_set_thread_host(NULL);
    ico_mutex_lock(s_th.m);
    s_th.quit = 1;
    ico_cond_broadcast(s_th.c);
    ico_mutex_unlock(s_th.m);
    ico_thread_join(s_th.t);
    ico_cond_destroy(s_th.c);
    ico_mutex_destroy(s_th.m);
    rd_set_present_overlay(NULL, NULL);
}

int main(void)
{
    RdSettings s;
    memset(&s, 0, sizeof(s));
    s.preset = RD_PRESET_ORIGINAL;
    s.outputWidth = OW;
    s.outputHeight = OH;
    s.aspect = 4.0f / 3.0f;
    if (!rd_init(512, 512, &s, NULL)) {
        printf("SKIP rd_video_test: no usable device\n");
        return 77;
    }
    printf("rd_video_test: adapter %s\n", rhi_adapter_name());
    testFirstUse(); /* the first: before any movie */
    testMovieBox();
    testFlat();
    testRamp();
    testMirror();
    testCrt();
    testFit();
    testField();
    testOverlay();
    testLate();
    testLateOrder();
    /* the films' pictures: what they write into the upload ring is counted */
    char ring[400];
    CHECK(rd_ring_block(ring, sizeof(ring)) > 0, "the films' pictures are not in the ring's line");
    RdRingCounts rn;
    rd__ring_counts(&rn);
    printf("%s; at most %.3f of what was asked for\n", ring, rn.use);
    CHECK(rn.past == 0 && rn.mid == 0 && rn.use > 0.0,
          "%u films' pictures past the ring's estimate", rn.past);
    rd_video_shutdown();
    if (rhi_backend() == RHI_BACKEND_VULKAN) {
        /* the Vulkan layer's count; the other backends have their own (the
         * D3D11 debug layer's errors fail ci_d3d11_warp.sh's run) */
        const uint32_t verr = rhi_vk_validation_error_count();
        CHECK(verr == 0, "%u validation errors", verr);
    }
    rd_shutdown();
    if (failures) {
        printf("rd_video_test: %d failures\n", failures);
        return 1;
    }
    printf("rd_video_test: all passed\n");
    return 0;
}
