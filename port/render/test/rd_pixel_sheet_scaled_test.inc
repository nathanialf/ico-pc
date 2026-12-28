/* rd_pixel_test.c's scaled sheet text cases (testSheetScaledOne,
 * testSheetTextAt): included by rd_pixel_test.c where they stood, so they
 * share its helpers; a file of their own keeps it under the repository's
 * file size cap. */

/* A strip rasterised at S texels a sheet texel
 * (style.scale S): sheetCov's shapes S times finer, plus a band of noise at
 * the strip's own texels (detail finer than a sheet texel), drawn 1:1 at
 * the texel centres in a 1x scene: every pixel is sheetref_texel's at
 * scale S within 1; the rim beside the solid block reaches S pixels for
 * each sheet texel the shipped falloff lights there (rimReach: whole sheet
 * texels, the rim magnified as blocks); the fill's grain is the sheet
 * texel's (with the plain style a flat faint patch, under
 * ICO_SHEET_SOLID_ABOVE, is constant over each S x S cell and changes
 * between cells; a flat patch above it is one alpha everywhere, solid,
 * undithered); magnified 1.5x the
 * strip is within 1 of sprite_ps on the reference's texels; outside the
 * letters the strip is the 1x strip of its
 * sheet texels' mean coverage magnified S times, grey and alpha within 1
 * (the rim at any scale is the sheets' look magnified, never a finer
 * rendition of it); the frame dumped and loaded keeps the scale and
 * replays to the same bytes.  With a directory the scaled strip and the
 * 1x strip magnified are written side by side over a grey as
 * rd_pixel_rim_s<S>.png (each pixel 4 x 4). */
#define SCALED_MAX 4

/* the coverage, and below it the rim (rd_sheet_rim) */
static uint8_t s_scaledCov[SHEET_W * SHEET_H * SCALED_MAX * SCALED_MAX * 2];
/* its sheet texels' coverage, the means of the S x S cells */
static uint8_t s_scaledCov1[SHEET_W * SHEET_H];

/* floor(v / d) */
static int floorDivI(int v, int d)
{
    return v >= 0 ? v / d : -((-v + d - 1) / d);
}

/* the sheet texel (x, y)'s coverage of s_scaledCov1, 0 outside it */
static int cov1At(int x, int y)
{
    return x < 0 || y < 0 || x >= SHEET_W || y >= SHEET_H ? 0 : s_scaledCov1[y * SHEET_W + x];
}

/* the W x H pixels at (ax, ay) (grey from the RGB draw's row ay, alpha
   from the RGBA draw's row aa) over a grey, each pixel 4 x 4, at column ox
   of out (ow wide) */
static void rimPngPut(const uint8_t *img, uint32_t w, int ax, int ay, int aa, int W, int H, int mag,
                      uint8_t *out, int ow, int ox)
{
    static const int bg[3] = {150, 140, 120};
    for (int y = 0; y < H * mag; y++) {
        for (int x = 0; x < W * mag; x++) {
            const uint8_t *pc = &img[((size_t)(ay + y / mag) * w + (size_t)(ax + x / mag)) * 4];
            const uint8_t *pa = &img[((size_t)(aa + y / mag) * w + (size_t)(ax + x / mag)) * 4];
            const int a = pa[3] > 128 ? 128 : pa[3];
            uint8_t *o = &out[((size_t)y * (size_t)ow + (size_t)(ox + x)) * 4];
            for (int c = 0; c < 3; c++) {
                o[c] = (uint8_t)(bg[c] + ((int)pc[c] - bg[c]) * a / 128);
            }
            o[3] = 255;
        }
    }
}

/* the rim's reach in sheet texels from the shipped falloff w[1..n]: the
   distances d whose rim (full coverage at d, w[d] per mille) still lights
   sheet texel (x0 + d dx, y0 + d dy) at its threshold, up to the first
   that does not */
static int rimReach(const uint16_t *w, int n, int x0, int y0, int dx, int dy)
{
    int d = 1;
    for (; d <= n; d++) {
        uint8_t g, a;
        sheetref_texel_cr(0, (255u * w[d] + 500u) / 1000u, x0 + d * dx, y0 + d * dy, &kSheetEn,
                          NULL, &g, &a);
        if (!a) {
            break;
        }
    }
    return d - 1;
}

static uint8_t scaledCov(int x, int y, int S)
{
    const int sx = x / S, sy = y / S;
    /* flat patches over sheet texels 26..32 for the grain test: row 6
       faint (half of ICO_SHEET_SOLID_ABOVE: under a step of the 7, so the
       Bayer threshold picks 0 or 1), rows 7..8 solid (164: 4.5 steps,
       rounded to 5 undithered) */
    if (sx >= 26 && sx < 33 && sy == 6) {
        return ICO_SHEET_SOLID_ABOVE / 2;
    }
    if (sx >= 26 && sx < 33 && sy >= 7 && sy < 9) {
        return 164;
    }
    /* the noisy patch at the strip's own texels */
    if (sx >= 26 && sx < 33 && sy >= 9 && sy < 14) {
        return (uint8_t)hash((uint32_t)(y * 512 + x) + 91u);
    }
    return sheetCov(sx, sy);
}

/* a scaled sheet with the bake in the state `bake` (1 the tile-based classes'
 * profile, 0 the others', -1 the first with no room for a page of 3x): 2x and
 * 3x baked or drawn by font_sheet_ps, the SCENE the same either way.  The
 * strip is written as menu_font.c writes one, its coverage and its rim in two
 * rectangles, over a page the device already holds */
static void testSheetScaledOne(int S, const char *dir, int bake)
{
    rd__set_sheet_bake_2x(bake != 0);
    const int W = SHEET_W * S, H = SHEET_H * S;
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            s_scaledCov[y * W + x] = scaledCov(x, y, S);
        }
    }
    rd_sheet_rim(s_scaledCov, (uint32_t)W, (uint32_t)H, (uint32_t)S, 0, 0, W, H,
                 s_scaledCov + (size_t)W * (size_t)H);
    RdSheetStyle st = kSheetEn;
    st.scale = (uint8_t)S;
    RdTex sheet = rd_create_texture_sheet((uint32_t)W, (uint32_t)(2 * H), NULL, &st, "sheet S");
    {
        sheetFrameBegin();
        rd_texture(sheet, RD_TEXFN_MODULATE, RD_TCC_RGBA);
        static const uint8_t kGrey[4] = {0x80, 0x80, 0x80, 0x80};
        sprite(512, 512, 8 * 16, 8 * 16, (8 + W) * 16, (8 + H) * 16, kGrey, 8, 8, W * 16 + 8,
               H * 16 + 8);
        rd_end_frame(0);
        /* the rows from 4 S on (the ink's rim starts below them) */
        const int y0 = 4 * S, h = H - y0;
        int above = 0;
        for (int i = 0; i < y0 * W; i++) {
            above |= s_scaledCov[i] | s_scaledCov[(size_t)W * (size_t)H + (size_t)i];
        }
        const int top = above ? 0 : y0, rows = above ? H : h;
        rd_update_texture_rect(sheet, 0, (uint32_t)top, (uint32_t)W, (uint32_t)rows,
                               s_scaledCov + (size_t)top * W);
        rd_update_texture_rect(sheet, 0, (uint32_t)(H + top), (uint32_t)W, (uint32_t)rows,
                               s_scaledCov + (size_t)(H + top) * W);
        const RdTexRec *u = rd__tex_rec(sheet.id);
        const int rowsDirty = u ? (int)(u->dirtyY1 - u->dirtyY0) : -1;
        printf("  scaled sheet %dx, bake %d: a strip of %d rows changes %d rows of the page's %d\n",
               S, bake, rows, rowsDirty, 2 * H);
        CHECK(!u || !u->sheetBaked || rowsDirty == rows,
              "scaled sheet %d: %d rows changed for a strip of %d", S, rowsDirty, rows);
    }
    static uint8_t rgba[SHEET_W * SHEET_H * SCALED_MAX * SCALED_MAX * 4];
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            uint8_t g, a;
            sheetref_texel(s_scaledCov, (uint32_t)W, (uint32_t)H, x, y, &st, &g, &a);
            uint8_t *q = &rgba[(y * W + x) * 4];
            q[0] = q[1] = q[2] = g;
            q[3] = a;
        }
    }
    RdTex ref = rd_create_texture((uint32_t)W, (uint32_t)H, rgba, RD_TEXA_80_80, "sheet S ref");
    /* the same strip in the plain style (the fill's grain),
       and the 1x strip of its sheet texels' mean coverage */
    RdSheetStyle plain = kSheetPlain;
    plain.scale = (uint8_t)S;
    RdTex sheetPlain = rd_create_texture_sheet((uint32_t)W, (uint32_t)(2 * H), s_scaledCov, &plain,
                                               "sheet S plain");
    for (int y = 0; y < SHEET_H; y++) {
        for (int x = 0; x < SHEET_W; x++) {
            int sum = 0;
            for (int j = 0; j < S; j++) {
                for (int i = 0; i < S; i++) {
                    sum += s_scaledCov[(y * S + j) * W + x * S + i];
                }
            }
            s_scaledCov1[y * SHEET_W + x] = (uint8_t)((sum + S * S / 2) / (S * S));
        }
    }
    RdTex sheet1 = rd_create_texture_sheet(SHEET_W, SHEET_H, s_scaledCov1, &kSheetEn, "sheet S 1x");
    const RdTexRec *sr = rd__tex_rec(sheet.id);
    CHECK(sr && sr->sheetScale == S, "scaled sheet %d: the record's scale (%d)", S,
          sr ? sr->sheetScale : -1);

    static const uint8_t grey[4] = {0x80, 0x80, 0x80, 0x80};
    /* 1:1 (nudged to the texel centres) RGB at (8, 8), RGBA below; 1.5x
       sheet and reference side by side, RGB then RGBA */
    const int yA = 8 + H + 4, yM = yA + H + 8, mw = W * 3 / 2, mh = H * 3 / 2;
    const int yMA = yM + mh + 8;
    /* right of the 1:1 strip the 1x strip of the sheet texels' mean
       coverage, 1:1 (nudged to the texel centres like the scaled strip),
       RGB then RGBA: the scaled strip's texel (x, y) reads sheet texel
       (x / S, y / S)'s rim (font.hlsl sheet_scaled: blocks), so a pixel of
       the scaled strip is compared with that texel of this strip, not
       with a magnified draw of it (the GS sprite's bilinear filter would
       blend neighbouring texels); and the plain strip 1:1 (RGBA) */
    const int x1x = 8 + W + 8, xPl = x1x + W + 8;
    /* the frame twice: as drawn (a 2x sheet's texels baked on the CPU,
     * rd__sheet_baked, font_sheet_baked_ps; 4x through font_sheet_ps),
     * then every scale through font_sheet_ps (ICO_RD_SHEET_SHADER's switch,
     * rd__set_sheet_shader): the same SCENE byte for byte */
    uint32_t w = 0, h = 0, w2 = 0, h2 = 0;
    float fsx = 1.0f, fsy = 1.0f;
    uint8_t *img = NULL, *viaShader = NULL;
    for (int pass = 0; pass < 2; pass++) {
        if (pass == 1) {
            const int want = (S == 2 && bake) || (S == 3 && bake == 1);
            CHECK(sr && sr->sheetBaked == want,
                  "scaled sheet %d, bake %d: the device texture holds %s (sheetBaked %d)", S,
                  bake, want ? "the baked texels" : "the coverage", sr ? sr->sheetBaked : -1);
            rd__set_sheet_shader(true);
        }
        sheetFrameBegin();
        for (int k = 0; k < 2; k++) {
            rd_texture(sheet, RD_TEXFN_MODULATE, k ? RD_TCC_RGBA : RD_TCC_RGB);
            sprite(512, 512, 8 * 16, (k ? yA : 8) * 16, (8 + W) * 16, ((k ? yA : 8) + H) * 16, grey,
                   8, 8, W * 16 + 8, H * 16 + 8);
        }
        for (int k = 0; k < 4; k++) {
            const int x = k & 1 ? 8 + mw + 8 : 8, y = k & 2 ? yMA : yM;
            rd_texture(k & 1 ? ref : sheet, RD_TEXFN_MODULATE, k & 2 ? RD_TCC_RGBA : RD_TCC_RGB);
            sprite(512, 512, x * 16, y * 16, (x + mw) * 16, (y + mh) * 16, grey, 0, 0, W * 16,
                   H * 16);
        }
        for (int k = 0; k < 2; k++) {
            rd_texture(sheet1, RD_TEXFN_MODULATE, k ? RD_TCC_RGBA : RD_TCC_RGB);
            sprite(512, 512, x1x * 16, (k ? yA : 8) * 16, (x1x + SHEET_W) * 16,
                   ((k ? yA : 8) + SHEET_H) * 16, grey, 8, 8, SHEET_W * 16 + 8, SHEET_H * 16 + 8);
        }
        rd_texture(sheetPlain, RD_TEXFN_MODULATE, RD_TCC_RGBA);
        sprite(512, 512, xPl * 16, yA * 16, (xPl + W) * 16, (yA + H) * 16, grey, 8, 8, W * 16 + 8,
               H * 16 + 8);
        rd_end_frame(0);
        if (pass == 0) {
            img = readScaled(RD_TARGET_SCENE, &w, &h, &fsx, &fsy);
        } else {
            viaShader = readScaled(RD_TARGET_SCENE, &w2, &h2, &fsx, &fsy);
            CHECK(sr && !sr->sheetBaked, "scaled sheet %d: under the switch the coverage", S);
        }
    }
    rd__set_sheet_shader(false);
    {
        long differ = -1;
        if (img && viaShader && w2 == w && h2 == h) {
            differ = 0;
            for (size_t i = 0; i < (size_t)w * h * 4; i++) {
                differ += viaShader[i] != img[i];
            }
        }
        printf("  scaled sheet %dx (%s): against font_sheet_ps, %ld bytes differ\n", S,
               sr && sr->sheetFits + (S == 2 && bake) ? "baked" : "the shader both times", differ);
        CHECK(differ == 0, "scaled sheet %d: %ld bytes differ from font_sheet_ps's frame", S,
              differ);
        free(viaShader);
    }
    if (!img) {
        CHECK(0, "scaled sheet %d: SCENE", S);
    } else {
        int bad = 0, worst = 0;
        for (int y = 0; y < H; y++) {
            for (int x = 0; x < W; x++) {
                uint8_t g, a;
                sheetref_texel(s_scaledCov, (uint32_t)W, (uint32_t)H, x, y, &st, &g, &a);
                const uint8_t *pc = &img[((size_t)(8 + y) * w + (size_t)(8 + x)) * 4];
                const uint8_t *pa = &img[((size_t)(yA + y) * w + (size_t)(8 + x)) * 4];
                const int d[4] = {abs(pc[0] - g), abs(pc[1] - g), abs(pc[2] - g), abs(pa[3] - a)};
                for (int c = 0; c < 4; c++) {
                    worst = d[c] > worst ? d[c] : worst;
                }
                if (d[0] > 1 || d[1] > 1 || d[2] > 1 || d[3] > 1) {
                    const int want[4] = {g, g, g, a};
                    const uint8_t got[4] = {pc[0], pc[1], pc[2], pa[3]};
                    bad += pixFail("scaled sheet 1:1 against sheetref_texel", x, y, got, want);
                }
            }
        }
        /* the rim's reach: the inked run left of the solid block (sheet
           texels 7..11 across, 5..14 down) on its middle row, and above
           it on its middle column */
        const int my = 10 * S, mx = 9 * S;
        int left = 0, up = 0;
        for (int x = 7 * S - 1; x >= 0 && img[((size_t)(yA + my) * w + (size_t)(8 + x)) * 4 + 3];
             x--) {
            left++;
        }
        for (int y = 5 * S - 1; y >= 0 && img[((size_t)(yA + y) * w + (size_t)(8 + mx)) * 4 + 3];
             y--) {
            up++;
        }
        /* the fill's grain (the plain strip: no rim): the flat patches'
           S x S cells have one alpha each; on the faint row (6) the cells
           differ (the Bayer entries of neighbouring sheet texels), on the
           solid row (7) they do not (levels[1]: none undithered) */
        int mixed = 0, cells = 0, levels[2] = {0, 0};
        for (int cx = 27; cx < 32; cx++) {
            for (int cy = 6; cy < 8; cy++) {
                const uint8_t a = img[((size_t)(yA + cy * S) * w + (size_t)(xPl + cx * S)) * 4 + 3];
                const uint8_t a0 =
                    img[((size_t)(yA + cy * S) * w + (size_t)(xPl + 27 * S)) * 4 + 3];
                for (int y = 0; y < S; y++) {
                    for (int x = 0; x < S; x++) {
                        mixed +=
                            img[((size_t)(yA + cy * S + y) * w + (size_t)(xPl + cx * S + x)) * 4 +
                                3] != a;
                    }
                }
                levels[cy - 6] += a != a0;
                cells++;
            }
        }
        const int wRgb = sheetWorst(img, w, 1, 8, yM, 8 + mw + 8, yM, mw, mh, 0, 2);
        const int wA = sheetWorst(img, w, 1, 8, yMA, 8 + mw + 8, yMA, mw, mh, 3, 3);
        /* outside the letters (no coverage in the sheet texels round
           the pixel: there its fill is the strip's own, finer than the
           1x strip's) the scaled strip is the 1x strip magnified as
           blocks (pixel (x, y) = the 1x strip's texel (x / S, y / S)),
           grey and alpha */
        int out1x = 0, rim1x = 0, worst1x = 0;
        for (int y = 0; y < H; y++) {
            const int qy = floorDivI(2 * y + 1 - S, 2 * S);
            for (int x = 0; x < W; x++) {
                const int qx = floorDivI(2 * x + 1 - S, 2 * S);
                if (cov1At(qx, qy) || cov1At(qx + 1, qy) || cov1At(qx, qy + 1) ||
                    cov1At(qx + 1, qy + 1)) {
                    continue;
                }
                const uint8_t *sc = &img[((size_t)(8 + y) * w + (size_t)(8 + x)) * 4];
                const uint8_t *sa = &img[((size_t)(yA + y) * w + (size_t)(8 + x)) * 4];
                const uint8_t *oc = &img[((size_t)(8 + y / S) * w + (size_t)(x1x + x / S)) * 4];
                const uint8_t *oa = &img[((size_t)(yA + y / S) * w + (size_t)(x1x + x / S)) * 4];
                const int d[4] = {abs(sc[0] - oc[0]), abs(sc[1] - oc[1]), abs(sc[2] - oc[2]),
                                  abs(sa[3] - oa[3])};
                for (int c = 0; c < 4; c++) {
                    worst1x = d[c] > worst1x ? d[c] : worst1x;
                }
                if (d[0] > 1 || d[1] > 1 || d[2] > 1 || d[3] > 1) {
                    const int want[4] = {oc[0], oc[1], oc[2], oa[3]};
                    const uint8_t got[4] = {sc[0], sc[1], sc[2], sa[3]};
                    bad +=
                        pixFail("scaled sheet rim against the 1x strip magnified", x, y, got, want);
                }
                out1x++;
                rim1x += oa[3] != 0;
            }
        }
        /* the reach: left of the block (sheet texel 7, row 10), above it
           (column 9, row 5) */
        const SheetLook *lk = sheetref_default_look();
        const int reachX = rimReach(lk->wx, ICO_SHEET_RX, 7, 10, -1, 0) * S,
                  reachY = rimReach(lk->wy, ICO_SHEET_RY, 9, 5, 0, -1) * S;
        printf("  scaled sheet %dx: 1:1 worst %d off sheetref_texel and the 1x strip magnified "
               "(%d over 1); rim %d px across (%d), %d down (%d); grain: %d texels unlike their "
               "cell's first, %d faint and %d solid of %d cells another alpha; 1.5x worst %d "
               "(grey) %d (alpha) off the reference; outside the letters %d px (%d rim) worst %d "
               "off the 1x strip magnified\n",
               S, worst, bad, left, reachX, up, reachY, mixed, levels[0], levels[1], cells, wRgb,
               wA, out1x, rim1x, worst1x);
        CHECK(bad == 0,
              "scaled sheet %d: 1:1 %d texels more than 1 off sheetref_texel or the 1x "
              "strip magnified",
              S, bad);
        CHECK(rim1x > 40 * S * S && worst1x <= 1,
              "scaled sheet %d: outside the letters %d rim pixels, %d off the 1x strip magnified",
              S, rim1x, worst1x);
        CHECK(left == reachX && up == reachY,
              "scaled sheet %d: the rim reaches %d across (%d) and %d down (%d)", S, left, reachX,
              up, reachY);
        CHECK(mixed == 0 && levels[0] > 0 && levels[1] == 0,
              "scaled sheet %d: the grain is the sheet texel's (%d texels differ inside a cell, "
              "%d faint cells differ, %d solid)",
              S, mixed, levels[0], levels[1]);
        CHECK(wRgb <= 1 && wA <= 1,
              "scaled sheet %d: magnified %d (grey) %d (alpha) off sprite_ps on the reference "
              "(1 allowed)",
              S, wRgb, wA);
    }
    if (img && dir) {
        char path[1024];
        /* the scaled strip (left) and the 1x strip magnified to its size */
        const int ow = W * 4 * 2 + 16, oh = H * 4;
        uint8_t *png = calloc((size_t)ow * (size_t)oh, 4);
        if (png) {
            rimPngPut(img, w, 8, 8, yA, W, H, 4, png, ow, 0);
            rimPngPut(img, w, x1x, 8, yA, SHEET_W, SHEET_H, 4 * S, png, ow, W * 4 + 16);
            snprintf(path, sizeof(path), "%s/rd_pixel_rim_s%d.png", dir, S);
            CHECK(rd_write_png(path, png, (uint32_t)ow, (uint32_t)oh, (uint32_t)ow * 4, 0),
                  "scaled sheet %d: %s", S, path);
            free(png);
        }
        snprintf(path, sizeof(path), "%s/rd_pixel_sheet_s%d.rddump", dir, S);
        CHECK(rd_dump_frame(path), "rd_dump_frame (scaled sheet %d)", S);
        /* the loaded dumps stay live: the 2x sheet runs twice (bake on, off),
         * so count what this load added */
        int before = 0;
        for (uint32_t i = 0; i < RD_MAX_TEXTURES; i++) {
            const RdTexRec *t = &g_rd.textures[i];
            before += t->live && t->kind == RD_TEXKIND_IMAGE && t->format == RD_TEXEL_SHEET &&
                      t->w == (uint32_t)W && t->sheetScale == S && strcmp(t->name, "dump") == 0;
        }
        RdFrame f;
        if (rd__load_frame(path, &f)) {
            int sheets = -before;
            for (uint32_t i = 0; i < RD_MAX_TEXTURES; i++) {
                const RdTexRec *t = &g_rd.textures[i];
                sheets += t->live && t->kind == RD_TEXKIND_IMAGE && t->format == RD_TEXEL_SHEET &&
                          t->w == (uint32_t)W && t->sheetScale == S && strcmp(t->name, "dump") == 0;
            }
            CHECK(sheets == 2,
                  "the loaded dump has the scaled sheet and its plain twin with scale %d (%d)", S,
                  sheets);
            static const uint8_t junk[4] = {1, 2, 3, 4};
            rd_begin_frame();
            rd_select_list(0);
            rd_clear_target(rd_target(RD_TARGET_SCENE), junk, 0, 0);
            rd_end_frame(0);
            CHECK(rd__replay_frame(&f, (int)f.keep, false), "replay of the scaled sheet frame");
            uint32_t w2 = 0, h2 = 0;
            uint8_t *again = readScaled(RD_TARGET_SCENE, &w2, &h2, &fsx, &fsy);
            CHECK(again && w2 == w && h2 == h && memcmp(again, img, (size_t)w * h * 4) == 0,
                  "scaled sheet %d dump -> load -> replay: the same SCENE", S);
            free(again);
            rd__frame_free(&f);
        } else {
            CHECK(0, "rd__load_frame (scaled sheet %d)", S);
        }
    }
    free(img);
    rd_destroy_texture(sheet);
    rd_destroy_texture(sheetPlain);
    rd_destroy_texture(sheet1);
    rd_destroy_texture(ref);
}

/* the same at a scene scale of the Enhanced preset */
static void testSheetTextAt(const char *mode, int scale)
{
    RdSettings s;
    memset(&s, 0, sizeof(s));
    s.preset = RD_PRESET_ENHANCED;
    s.outputWidth = 640;
    s.outputHeight = 480;
    s.aspect = 4.0f / 3.0f;
    s.sceneScale = (float)scale;
    if (!rd_init(512, 512, &s, NULL)) {
        CHECK(0, "rd_init (%s)", mode);
        return;
    }
    testSheetText(mode, scale, NULL);
    const uint32_t verr = rhi_vk_validation_error_count();
    CHECK(verr == 0, "%s: %u validation errors", mode, verr);
    rd_shutdown();
}
