/* rd_pixel_test.c's seam cases (testVuSeams: a VU strip and the game's own
 * sprites edge to edge): included by rd_pixel_test.c where they stood, so
 * they share its helpers; a file of their own keeps it under the
 * repository's file size cap. */

/* edges two draws share, against the frame's clear: the GS
 * draws a vertex where ftoi4 put it, so an edge two primitives share is
 * drawn by both from the same 12.4 values and leaves no pixel between
 * them.  A pixel the clear shows along it (grey, Z 0) is a crack, which in
 * the game the fog pass paints at full fog (bright dots through the fog).
 * Model space is GS pixels from the 512 target's top-left, as in vpDraw. */
static const char kSeamKey;
/* PC port: the folder the dumps go to (main's argv[1]); S3's first cut
 * strip and S4's 64 draws at Original 1x are written as rd_pixel_vu36 and
 * rd_pixel_vu.rddump, the frames with VU draws the replay tool's draw merge
 * and fused pair A/Bs take where no game dump is (CMakeLists.txt
 * rd_vumerge_ab_pixel, rd_vufuse_ab_pixel; tools/ci_d3d11_warp.sh) */
static const char *s_dumpDir;

static void seamDump(const char *mode, const char *name)
{
    if (!s_dumpDir || strcmp(mode, "Original 1x") != 0) {
        return;
    }
    char path[1024];
    snprintf(path, sizeof(path), "%s/%s.rddump", s_dumpDir, name);
    CHECK(rd_dump_frame(path), "rd_dump_frame (%s)", name);
}

static const uint8_t kSeamRed[4] = {200, 30, 30, 0x80}, kSeamGreen[4] = {30, 200, 30, 0x80};

/* ftoi4 as vu_ftoi4 computes it, of a float the VU holds */
static int32_t seamFtoi4(float x)
{
    const float v = x * 16.0f;
    if (v >= 2147483648.0f) {
        return INT32_MAX;
    }
    if (v <= -2147483648.0f) {
        return INT32_MIN;
    }
    return (int32_t)v;
}

/* a prelit mesh of one batch: n vertices (x, y, z, w), a strip starting at
 * each vertex start marks (the strip flag) */
static RdMesh seamMesh(const float (*pos)[4], const uint8_t *start, int n, const uint8_t c[4])
{
    float (*qw)[4] = calloc(1 + (size_t)n * 3, sizeof(*qw));
    if (!qw) {
        CHECK(0, "seam mesh: no memory");
        return (RdMesh){0};
    }
    const uint32_t tag = 0x8000u | (uint32_t)n; /* NLOOP n, EOP */
    memcpy(&qw[0][0], &tag, 4);
    for (int k = 0; k < n; k++) {
        memcpy(qw[1 + k * 3], pos[k], sizeof(pos[k]));
        qw[1 + k * 3 + 1][2] = 1.0f;
        qw[1 + k * 3 + 1][3] = start[k] ? 0.0f : 1.0f;
        for (int i = 0; i < 4; i++) {
            qw[1 + k * 3 + 2][i] = i < 3 ? (float)c[i] : 127.0f;
        }
    }
    const RdVuBatchDesc bd = {0, 0, 0};
    RdVuMeshDesc md;
    memset(&md, 0, sizeof(md));
    md.qw = (const float (*)[4])qw;
    md.qwCount = 1 + (uint32_t)n * 3;
    md.qwPerVertex = RD_VU_QW_PRELIT;
    md.batchCount = 1;
    md.batches = &bd;
    const RdMesh m = rd_create_vu_mesh(&md);
    free(qw);
    CHECK(m.id != 0, "seam mesh: rd_create_vu_mesh");
    return m;
}

/* one draw of a seam mesh by code 32 (REGION) or 36 (SCISSOR): the model
 * to screen matrix turns by (cs, sn) = (cos, sin) about model (0, 0) and
 * moves by (tx, ty) GS pixels; clip space as vpDraw's (x = y = 0, w =
 * pos.w, z = pos.z / 1.02M) */
static void seamVuDraw(RdMesh m, int code, double cs, double sn, double tx, double ty, int ord)
{
    RdVuDraw d;
    memset(&d, 0, sizeof(d));
    d.prog = RD_PROG_PRELIT;
    d.code = (uint8_t)code;
    d.clip = code == 36 ? RD_VU_CLIP_SCISSOR : RD_VU_CLIP_REGION;
    d.vu.mem[16][0] = (float)cs;
    d.vu.mem[16][1] = (float)sn;
    d.vu.mem[17][0] = (float)-sn;
    d.vu.mem[17][1] = (float)cs;
    d.vu.mem[18][2] = 1.0f;
    d.vu.mem[19][0] = (float)(1792.0 + tx);
    d.vu.mem[19][1] = (float)(1792.0 + ty);
    d.vu.mem[19][3] = 1.0f;
    d.vu.mem[22][2] = 1.0f / 1020000.0f;
    d.vu.mem[23][3] = 1.0f;
    rd_draw_vu_mesh(m, &d, RD_KEY(&kSeamKey, code, ord));
}

/* the GS vertex (12.4 X, Y and Z) of model point p under the identity
 * matrix moved by (tx, ty), as the VU computes it (each product and sum in
 * float: x * 1 + y * 0 + z * 0 + T is x + T) */
static RdScreenVtx seamGsVtx(const float p[4], double tx, double ty, const uint8_t c[4])
{
    const float hx = p[0] + (float)(1792.0 + tx), hy = p[1] + (float)(1792.0 + ty);
    return vtx(seamFtoi4(hx), seamFtoi4(hy), (uint32_t)seamFtoi4(p[2]), c, 0.0f, 0.0f);
}

/* the background pixels within one output pixel of the segments (x0, y0,
 * x1, y1 in GS pixels from the target's top-left) at parameters t0..t1
 * along each, each pixel counted once; *nearOut: all pixels so near.  A
 * pixel's centre is GS x / sx (FrameCB g_origin.zw: GS integers on texel
 * centres) */
static int seamCracks(const uint8_t *img, uint32_t w, uint32_t h, float sx, float sy,
                      const double (*seg)[4], int nseg, double t0, double t1, int *nearOut)
{
    int cracks = 0, near = 0;
    for (uint32_t y = 0; y < h; y++) {
        for (uint32_t x = 0; x < w; x++) {
            int hit = 0;
            for (int i = 0; i < nseg && !hit; i++) {
                const double ax = seg[i][0] * sx, ay = seg[i][1] * sy;
                const double dx = seg[i][2] * sx - ax, dy = seg[i][3] * sy - ay;
                const double t =
                    (((double)x - ax) * dx + ((double)y - ay) * dy) / (dx * dx + dy * dy);
                if (t < t0 || t > t1) {
                    continue;
                }
                const double ex = ax + t * dx - (double)x, ey = ay + t * dy - (double)y;
                hit = ex * ex + ey * ey <= 1.0;
            }
            if (hit) {
                near++;
                cracks += vpIsBg(&img[((size_t)y * w + x) * 4]);
            }
        }
    }
    *nearOut = near;
    return cracks;
}

static void seamBegin(void)
{
    rd_begin_frame();
    rd_select_list(0);
    rd_clear_target(rd_target(RD_TARGET_SCENE), kVpGrey, 1, 0);
    vpState(1);
}

/* ends the frame begun by seamBegin: seamCracks of the scene (-1: no
 * readback); probe (GS pixels, NULL: none): *probeBg whether that pixel
 * shows the clear */
static int seamEnd(const double (*seg)[4], int nseg, double t0, double t1, int *near,
                   const double *probe, int *probeBg)
{
    rd_end_frame(0);
    uint32_t w = 0, h = 0;
    float sx = 1.0f, sy = 1.0f;
    uint8_t *img = readScaled(RD_TARGET_SCENE, &w, &h, &sx, &sy);
    *near = 0;
    if (!img) {
        return -1;
    }
    const int n = seamCracks(img, w, h, sx, sy, seg, nseg, t0, t1, near);
    if (probe) {
        const double px = probe[0] * sx + 0.5, py = probe[1] * sy + 0.5;
        *probeBg = px < 0.0 || py < 0.0 || px >= (double)w || py >= (double)h ||
                   vpIsBg(&img[((size_t)py * w + (size_t)px) * 4]);
    }
    free(img);
    return n;
}

/* S1-S5 in the bound renderer (mode: its name) */
static void testVuSeams(const char *mode)
{
    /* a quad split along P1-P2 (its normal points to P3's side); off the
     * 12.4 grid, Z below the far plane of seamVuDraw's clip space */
    static const float kP[4][4] = {{60.37f, 50.81f, 1000000.3f, 1.0f},
                                   {300.62f, 90.23f, 1010000.7f, 1.0f},
                                   {120.91f, 330.47f, 990000.1f, 1.0f},
                                   {380.13f, 310.69f, 1005000.9f, 1.0f}};
    static const uint8_t kStart3[3] = {1, 0, 0}, kStart4[4] = {1, 0, 0, 0};
    const double edge[1][4] = {{kP[1][0], kP[1][1], kP[2][0], kP[2][1]}}; /* within 1/16 GS pixel */
    int near = 0, n;

    /* S1: a code-32 triangle beside a GIF triangle (rd_screen_prims) at the
     * VU's ftoi4 corners; the VU on either side of the shared edge */
    for (int side = 0; side < 2; side++) {
        const int vu0 = side == 0 ? 0 : 1, gif0 = side == 0 ? 1 : 0;
        const RdMesh m = seamMesh(&kP[vu0], kStart3, 3, kSeamRed);
        seamBegin();
        seamVuDraw(m, 32, 1.0, 0.0, 0.0, 0.0, side);
        RdScreenVtx g[3];
        for (int k = 0; k < 3; k++) {
            g[k] = seamGsVtx(kP[gif0 + k], 0.0, 0.0, kSeamGreen);
        }
        rd_screen_prims(RD_PRIM_TRIANGLES, g, 3, RD_SPACE_WORLD, 1, 0);
        n = seamEnd(edge, 1, 0.1, 0.9, &near, NULL, NULL);
        printf("  vu seams (%s): S1 code 32 on P%d's side of a GIF triangle: %d cracks in %d "
               "pixels along the edge\n",
               mode, side == 0 ? 0 : 3, n, near);
        CHECK(n == 0 && near > 100, "vu seams (%s): S1 side %d: %d cracks (%d pixels near)", mode,
              side, n, near);
        rd_destroy_vu_mesh(m);
    }

    /* S2: two meshes under matrices 0.01 GS pixel apart whose shared
     * vertices have the same ftoi4 values (16 x frac(X, Y) = n + 0.5) */
    {
        static const float kQ[4][4] = {{60.37f, 50.81f, 1000000.3f, 1.0f},
                                       {300.65625f, 90.21875f, 1010000.7f, 1.0f},
                                       {120.90625f, 330.46875f, 990000.1f, 1.0f},
                                       {380.13f, 310.69f, 1005000.9f, 1.0f}};
        const double qEdge[1][4] = {{kQ[1][0], kQ[1][1], kQ[2][0], kQ[2][1]}};
        for (int k = 1; k <= 2; k++) {
            const RdScreenVtx v0 = seamGsVtx(kQ[k], 0.0, 0.0, kSeamRed);
            const RdScreenVtx v1 = seamGsVtx(kQ[k], 0.01, 0.01, kSeamRed);
            CHECK(v0.x == v1.x && v0.y == v1.y,
                  "vu seams: S2 vertex %d's ftoi4 differs under the two matrices", k);
        }
        const RdMesh ma = seamMesh(&kQ[0], kStart3, 3, kSeamRed);
        const RdMesh mb = seamMesh(&kQ[1], kStart3, 3, kSeamGreen);
        seamBegin();
        seamVuDraw(ma, 32, 1.0, 0.0, 0.0, 0.0, 0);
        seamVuDraw(mb, 32, 1.0, 0.0, 0.01, 0.01, 1);
        n = seamEnd(qEdge, 1, 0.1, 0.9, &near, NULL, NULL);
        printf("  vu seams (%s): S2 two meshes 0.01 GS pixel apart: %d cracks in %d pixels\n", mode,
               n, near);
        CHECK(n == 0 && near > 100, "vu seams (%s): S2: %d cracks (%d pixels near)", mode, n, near);
        rd_destroy_vu_mesh(ma);
        rd_destroy_vu_mesh(mb);
    }

    /* S3: a code-36 strip v0..v3 whose first triangle is cut (v0 flagged
     * -z) and whose second is kicked; v0 on P3's side, so the cut triangle
     * off the grid would leave the gap.  v0 with GS Z < 0 (w 1), then with
     * w < 0 (GS Z > 0 then: only w tells).  The probe: 8 GS pixels from
     * the edge's middle into v0's side, which the cut triangle covers */
    for (int c = 0; c < 2; c++) {
        float strip[4][4];
        memcpy(strip[0], kP[3], sizeof(strip[0]));
        memcpy(strip[1], kP[1], sizeof(strip[1]));
        memcpy(strip[2], kP[2], sizeof(strip[2]));
        memcpy(strip[3], kP[0], sizeof(strip[3]));
        strip[0][2] = -2000000.0f; /* clip z < -w: the -z flag */
        strip[0][3] = c == 0 ? 1.0f : -1.0f;
        const RdMesh m = seamMesh((const float (*)[4])strip, kStart4, 4, kSeamRed);
        seamBegin();
        seamVuDraw(m, 36, 1.0, 0.0, 0.0, 0.0, 2 + c);
        const double probe[2] = {(kP[1][0] + kP[2][0]) * 0.5 + 8.0 * 0.8,
                                 (kP[1][1] + kP[2][1]) * 0.5 + 8.0 * 0.6};
        int probeBg = 1;
        n = seamEnd(edge, 1, 0.1, 0.9, &near, probe, &probeBg);
        if (c == 0) {
            seamDump(mode, "rd_pixel_vu36"); /* a code-36 cut and kick pair */
        }
        printf("  vu seams (%s): S3 code 36 cut beside kicked, v0 %s: %d cracks in %d pixels, "
               "v0's side %s\n",
               mode, c == 0 ? "GS Z < 0" : "w < 0", n, near, probeBg ? "empty" : "covered");
        CHECK(n == 0 && near > 100, "vu seams (%s): S3 (%s): %d cracks (%d pixels near)", mode,
              c == 0 ? "GS Z < 0" : "w < 0", n, near);
        CHECK(!probeBg, "vu seams (%s): S3 (%s): the cut triangle left v0's side empty", mode,
              c == 0 ? "GS Z < 0" : "w < 0");
        rd_destroy_vu_mesh(m);
    }

    /* S4: 8 x 8 quads of one mesh, each drawn under its own matrix (the
     * grid's turn by 0.002 rad and the quad's corner, in double): shared
     * corners differ by float noise only.  Reported against Original 1x */
    {
        static int s_s4Ref = -1;
        const double qs = 40.0, ang = 0.002, cs = cos(ang), sn = sin(ang), bx = 96.3, by = 80.7;
        const float quad[4][4] = {{0.0f, 0.0f, 1000000.3f, 1.0f},
                                  {(float)qs, 0.0f, 1000000.3f, 1.0f},
                                  {0.0f, (float)qs, 1000000.3f, 1.0f},
                                  {(float)qs, (float)qs, 1000000.3f, 1.0f}};
        const RdMesh m = seamMesh(quad, kStart4, 4, kSeamRed);
        seamBegin();
        for (int j = 0; j < 8; j++) {
            for (int i = 0; i < 8; i++) {
                const double mx = i * qs, my = j * qs;
                seamVuDraw(m, 32, cs, sn, bx + cs * mx - sn * my, by + sn * mx + cs * my,
                           j * 8 + i);
            }
        }
        double lines[14][4];
        for (int k = 1; k < 8; k++) {
            const double a = k * qs, e = 8.0 * qs;
            double *v = lines[k - 1], *u = lines[6 + k];
            v[0] = bx + cs * a; /* model (a, 0) to (a, 8 qs) */
            v[1] = by + sn * a;
            v[2] = bx + cs * a - sn * e;
            v[3] = by + sn * a + cs * e;
            u[0] = bx - sn * a; /* model (0, a) to (8 qs, a) */
            u[1] = by + cs * a;
            u[2] = bx + cs * e - sn * a;
            u[3] = by + sn * e + cs * a;
        }
        n = seamEnd((const double (*)[4])lines, 14, 0.02, 0.98, &near, NULL, NULL);
        seamDump(mode, "rd_pixel_vu"); /* 64 code-32 draws, one state */
        if (strcmp(mode, "Original 1x") == 0) {
            s_s4Ref = n;
        }
        printf("  vu seams (%s): S4 8 x 8 quads, a matrix each: %d cracks in %d pixels along the "
               "inner edges (Original 1x: %d)\n",
               mode, n, near, s_s4Ref);
        CHECK(near > 1000, "vu seams (%s): S4 saw %d pixels near the inner edges", mode, near);
        /* 0 in every mode in the runs of 2026-10-12 (CI) and 2026-10-19
         * (build-host/linux-x64-window's LastTest.log): the quads' shared
         * corners differ by float noise that ftoi4's truncation absorbs */
        CHECK(n == 0, "vu seams (%s): S4: %d cracks along the inner edges", mode, n);
        rd_destroy_vu_mesh(m);
    }

    /* S5: a code-32 strip v0..v3 whose first triangle fails the region
     * test (v0 at GS X 4102, past 4094) and whose second is all inside;
     * v1, one end of the shared edge v1-v2, has a GS Z ftoi4 saturates
     * (0x7FFFFFFF: the game's Z row within about 8 units of the eye), and X
     * and Y on no 1/16 step (16 frac = 0.99: the unsnapped position 0.062
     * GS pixel from the snapped one on each axis, across the edge toward
     * the first triangle).  Out of the box (Original 1x) the PS2's rule
     * drops the first triangle; in any other state it is drawn,
     * GPU-clipped (the strip passes the card test), and v1 must sit at its
     * GS position there as in the exact second triangle (vu_common.hlsli
     * vu_corner_cut_position), where the homogeneous form put it at its
     * unsnapped X and Y: a sliver of the clear along the edge (a model of
     * the two rasterizations: 60 such pixels at 2.25x, 209 at 4x).  The
     * probe: 8 GS pixels from the edge's middle into the first triangle */
    {
        const float strip[4][4] = {{2310.0f, 300.0f, 1000000.3f, 1.0f},
                                   {120.937f, 300.937f, 200000000.0f, 1.0f},
                                   {380.0f, 40.0f, 1010000.7f, 1.0f},
                                   {60.0f, 50.0f, 990000.1f, 1.0f}};
        const RdScreenVtx g1 = seamGsVtx(strip[1], 0.0, 0.0, kSeamRed);
        CHECK(g1.z == 0x7FFFFFFFu, "vu seams: S5 v1's GS Z %08X is not saturated", (unsigned)g1.z);
        CHECK((g1.x & 15) != 0 && (g1.y & 15) != 0, "vu seams: S5 v1 is on the 1/16 grid");
        const double e5[1][4] = {{strip[1][0], strip[1][1], strip[2][0], strip[2][1]}};
        const RdMesh m = seamMesh(strip, kStart4, 4, kSeamRed);
        seamBegin();
        seamVuDraw(m, 32, 1.0, 0.0, 0.0, 0.0, 4);
        const double probe[2] = {(strip[1][0] + strip[2][0]) * 0.5 + 8.0 * 0.7071,
                                 (strip[1][1] + strip[2][1]) * 0.5 + 8.0 * 0.7071};
        int probeBg = 1;
        n = seamEnd(e5, 1, 0.1, 0.9, &near, probe, &probeBg);
        const bool ext = rd__vu_extended();
        printf("  vu seams (%s): S5 code 32 clipped beside exact, v1's GS Z saturated: %d cracks "
               "in %d pixels along the edge, the first triangle %s\n",
               mode, n, near, probeBg ? "not drawn" : "drawn");
        if (ext) {
            CHECK(n == 0 && near > 100, "vu seams (%s): S5: %d cracks (%d pixels near)", mode, n,
                  near);
            CHECK(!probeBg, "vu seams (%s): S5: the clipped triangle is not drawn", mode);
        } else {
            /* out of the box: the PS2's rule, the first triangle dropped */
            CHECK(probeBg, "vu seams (%s): S5: the first triangle is drawn out of the box", mode);
        }
        rd_destroy_vu_mesh(m);
    }

    /* S6 (the main gate's bottom rail beside the 48:9 picture): a code-36
     * triangle whose v0 is past the guard band on the right (clip x 1.096:
     * x flag only, mem[20..23] x and y as (X - 2048) / 1500) with a GS Z
     * ftoi4 saturates (3.2e9 true), then a GIF triangle at GS Z 3.1e8 over
     * the probe, 1/9 of the way to v0 from the v1-v2 edge (Z 1.6e7): the
     * PS2's cut gives the probe Z 3.70e8, above the GIF's (GEQUAL fails,
     * red stays); v0 drawn at its saturated Z gave 2.53e8 there (the GIF
     * drew green over the VU's surface).  The VU triangle must win */
    {
        const float tri[3][4] = {{1900.0f, 200.0f, 200000000.0f, 1.0f},
                                 {100.0f, 100.0f, 1000000.0f, 1.0f},
                                 {100.0f, 300.0f, 1000000.0f, 1.0f}};
        CHECK(seamGsVtx(tri[0], 0.0, 0.0, kSeamRed).z == 0x7FFFFFFFu,
              "vu seams: S6 v0's GS Z is not saturated");
        const RdMesh m = seamMesh(tri, kStart3, 3, kSeamRed);
        seamBegin();
        RdVuDraw d;
        memset(&d, 0, sizeof(d));
        d.prog = RD_PROG_PRELIT;
        d.code = 36;
        d.clip = RD_VU_CLIP_SCISSOR;
        d.vu.mem[16][0] = d.vu.mem[17][1] = d.vu.mem[18][2] = d.vu.mem[19][3] = 1.0f;
        d.vu.mem[19][0] = d.vu.mem[19][1] = 1792.0f;
        d.vu.mem[20][0] = d.vu.mem[21][1] = 1.0f / 1500.0f;
        d.vu.mem[23][0] = d.vu.mem[23][1] = -256.0f / 1500.0f;
        d.vu.mem[22][2] = 1.0f / 400000000.0f; /* v0's clip z 0.5: no z flag */
        d.vu.mem[23][3] = 1.0f;
        rd_draw_vu_mesh(m, &d, RD_KEY(&kSeamKey, 36, 6));
        const float g[3][4] = {{250.0f, 150.0f, 19375000.0f, 1.0f},
                               {400.0f, 150.0f, 19375000.0f, 1.0f},
                               {300.0f, 300.0f, 19375000.0f, 1.0f}};
        RdScreenVtx gv[3];
        for (int k = 0; k < 3; k++) {
            gv[k] = seamGsVtx(g[k], 0.0, 0.0, kSeamGreen);
        }
        rd_screen_prims(RD_PRIM_TRIANGLES, gv, 3, RD_SPACE_WORLD, 1, 0);
        rd_end_frame(0);
        uint32_t w = 0, h = 0;
        float sx = 1.0f, sy = 1.0f;
        uint8_t *img = readScaled(RD_TARGET_SCENE, &w, &h, &sx, &sy);
        const size_t px = (size_t)(300.0f * sx + 0.5f), py = (size_t)(200.0f * sy + 0.5f);
        CHECK(img && px < w && py < h, "vu seams (%s): S6: no picture", mode);
        if (img && px < w && py < h) {
            const uint8_t *c = &img[(py * w + px) * 4];
            printf("  vu seams (%s): S6 code 36, x flag only, v0's GS Z saturated, a GIF triangle "
                   "between its true and saturated depth: the probe %d %d %d\n",
                   mode, c[0], c[1], c[2]);
            CHECK(c[0] > 150 && c[1] < 100, "vu seams (%s): S6: the GIF triangle won (%d %d %d)",
                  mode, c[0], c[1], c[2]);
        }
        free(img);
        rd_destroy_vu_mesh(m);
    }
}
