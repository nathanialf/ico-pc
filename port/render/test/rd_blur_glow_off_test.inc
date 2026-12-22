/* rd_blur_glow_off_test.inc: rd_blur_test.c's case glow_off, the light
 * sources with Options > Effects > Glow off (port/render/rd_glow_source.c,
 * staticBlur.c sbSourceBefore/After; docs/port/RENDER_POST.md, "The light
 * sources with the glow off"), included after the light plan's case, whose
 * reads (glRead) it shares.
 *
 * Synthetic frames of a room with a flare (post mode 1): a picture whose top
 * third is the background and the rest a nearer face, and flat marked meshes
 * between the two (goQuad: a mesh of two triangles in list 7, as the disc's
 * are).  At 1x, 2x and the PowerVR phone's 2364 x 1080:
 *   no source   glow off: every target the frame of a room without a flare
 *               (post mode 8) byte for byte, no command left in list 7;
 *   source      glow off: every SCENE texel is the picture, or where the
 *               mesh is seen (a room without a flare draws it as itself:
 *               its texels) the picture plus the mesh's colour at the
 *               chain's weight, clamped, alpha the picture's; and the
 *               interior of the source, farther from its rim than the blur
 *               reaches, is the glow on's within GO_BOUND levels;
 *   blended     the same for a mesh that blends, its colour times As first:
 *               under the disc's own test, as code 36's cut triangles are, and
 *               under another;
 *   lean        the state of a mesh and of its cut triangles takes
 *               vu_source_lean_ps, another vu_source_ps;
 *   two         side by side: both, still in the open pass; one behind the
 *               other, the far one drawn first: the nearer alone;
 *   depth of field  (post mode 3) no source: the room with the depth of field
 *               alone (2) byte for byte; a source: that room's picture plus
 *               its light, which the depth of field does not spread, in its
 *               passes; two overlapping: the nearer alone;
 *   cost        no render pass more than the unmarked room's, which draws the
 *               meshes in the picture's open pass, seen or hidden;
 *   sun         on the screen: its fans not drawn, the frame a room's without a
 *               flare;
 *   pipelines   every pipeline these frames made is in the start-up set
 *               (checkPipelines), vu_source_lean_ps's among them.  Where the
 *               driver has the blend state dynamic the key's colour mask is
 *               normalised away: rd_blur_glow_off_static runs the case with
 *               every state in the keys.
 * Before them, on the CPU: which triangles share a pixel (rd__glow_tri,
 * rd__glow_tris_overlap). */
enum { GO_REACH = 44, GO_BOUND = 7, GO_BOUND_DARK = 15 };

static uint8_t *s_goPic[4]; /* the base picture, glow off, glow on or the flat room, its picture */
static size_t s_goSize[4];

static bool goRead(int k, RdTargetId id, uint32_t *w, uint32_t *h)
{
    const RdTargetRec *t = rd__target_rec(rd_target(id).id);
    const size_t n = t ? (size_t)t->tw * t->th * 4u : 0u;
    free(s_goPic[k]);
    s_goPic[k] = n ? malloc(n) : NULL;
    s_goSize[k] = n;
    rhi_wait_frame();
    return s_goPic[k] && rd__read_target(rd_target(id), s_goPic[k], n, w, h);
}

/* a marked quad, in GS pixels from the picture's middle and top */
typedef struct GoQuad {
    int x0, y0, x1, y1;
    float z;
    int c;   /* its grey; 0: no quad */
    int abe; /* GO_BLEND_*: it blends by As under PABE */
} GoQuad;

/* the disc's own test, as a cut triangle of a marked mesh; the opening's */
enum { GO_BLEND_CUT = 1, GO_BLEND_OTHER = 2 };

enum { GO_AS = 160 }; /* the disc's marked surfaces' alpha */

static void goQw(float *q, float x, float y, float z, float w)
{
    q[0] = x, q[1] = y, q[2] = z, q[3] = w;
}

static float goBits(uint32_t v)
{
    float f;
    memcpy(&f, &v, sizeof(f));
    return f;
}

static RdTex s_goTex;
static RdMesh s_goMesh[2];
static uint32_t s_goPasses; /* the last frame's render passes */

static void goDrawQuad(const GoQuad *g, int slot)
{
    static float q[1 + 4 * RD_VU_QW_PRELIT][4];
    memset(q, 0, sizeof(q));
    goQw(q[0], goBits(0x8000u | 4u), goBits(0x30064000u), goBits(0x512u), 0.0f);
    for (int v = 0; v < 4; v++) {
        float (*o)[4] = &q[1 + v * RD_VU_QW_PRELIT];
        goQw(o[0], (float)((v & 1) ? g->x1 : g->x0),
             (float)(((v & 2) ? g->y1 : g->y0) - ScreenHeight / 2), g->z, 1.0f);
        goQw(o[1], (float)(v & 1), (float)(v >> 1), 1.0f, v == 0 ? 0.0f : 1.0f);
        goQw(o[2], (float)g->c, (float)g->c, (float)g->c, 128.0f);
    }
    if (rd_vu_mesh_valid(s_goMesh[slot])) {
        rd_update_vu_mesh(s_goMesh[slot], (const float (*)[4])q);
    } else {
        const RdVuBatchDesc batch = {0, 0, 0};
        RdVuMeshDesc d;
        memset(&d, 0, sizeof(d));
        d.qw = (const float (*)[4])q;
        d.qwCount = 1 + 4 * RD_VU_QW_PRELIT;
        d.qwPerVertex = RD_VU_QW_PRELIT;
        d.batchCount = 1;
        d.batches = &batch;
        d.debugName = slot ? "glow_off 1" : "glow_off 0";
        s_goMesh[slot] = rd_create_vu_mesh(&d);
    }
    RdVuDraw d;
    memset(&d, 0, sizeof(d));
    d.prog = RD_PROG_PRELIT;
    d.code = 34;
    d.clip = RD_VU_CLIP_NONE;
    d.batchCount = 1;
    goQw(d.vu.mem[0], 0, 0, 0, 1);
    goQw(d.vu.mem[1], 4095, 4095, 0, 16777215);
    for (int i = 0; i < 4; i++) {
        d.vu.mem[4 + i][i] = 1.0f;
        d.vu.mem[12 + i][i] = 1.0f;
        d.vu.mem[24 + i][i] = 1.0f;
    }
    d.vu.mem[7][0] = d.vu.mem[7][1] = 2048.0f;
    memcpy(d.vu.mem[16], d.vu.mem[4], 4 * sizeof(d.vu.mem[0]));
    dl_SetDLPriority(7);
    rd_blend_func(RD_BLEND_LERP_AS, 128);
    rd_texture(s_goTex, RD_TEXFN_MODULATE, RD_TCC_RGBA);
    rd_abe(g->abe != 0);
    /* the disc's marked surfaces' own test (GREATER 0x60, AFAIL FB_ONLY),
       which the lean shader takes; the opening's, which it does not */
    rd_test_gs(g->abe == GO_BLEND_OTHER ? 0x5000D : 0x5160D);
    rd_gouraud(1);
    rd_draw_vu_mesh(s_goMesh[slot], &d, RD_KEY(s_goMesh, slot, 0));
}

/* one frame: post mode post, glow the switch, the quads g[0], g[1] (NULL: none) */
static void goFrame(int post, int glow, const GoQuad *g, int feed)
{
    setStage(post, feed, 64);
    s_fx[0] = glow;
    clearAll();
    dl_SetDLPriority(0);
    putImageAt(rd_target(RD_TARGET_SCENE), rd_target(RD_TARGET_SCENE), gsFrame.w, ScreenHeight, 0,
               ScreenHeight, 0, 0);
    putImageAt(rd_target(RD_TARGET_SCENE), rd_target(RD_TARGET_SCENE), gsFrame.w, ScreenHeight,
               ScreenHeight / 3, ScreenHeight, Q_Z_FACE, 1);
    FullScreenEffectBefore();
    const bool unmarked = post == 8 || post == 2;
    if (unmarked && g) {
        /* the unmarked room's state for list 7: the test and the depth
           write the flare's opening leaves */
        dl_SetDLPriority(7);
        rd_test_gs(0x5000D);
        rd_z_write(1);
        rd_pabe(1);
    }
    for (int i = 0; g && i < 2; i++) {
        if (g[i].c) {
            goDrawQuad(&g[i], i);
        }
    }
    if (unmarked && g) {
        rd_pabe(0);
    }
    FullScreenEffectAfter();
    s_fx[0] = 1;
    RhiStats before, after;
    rhi_get_stats(&before);
    dl_Swap();
    rhi_get_stats(&after);
    s_goPasses = (uint32_t)(after.renderPasses - before.renderPasses);
    rhi_wait_idle();
}

/* the commands of list 7 that are no RDC_NOP */
static int goActions(const RdFrame *f)
{
    int n = 0;
    for (uint32_t i = 0; i < f->lists[7].count; i++) {
        n += f->lists[7].cmds[i].type != RDC_NOP;
    }
    return n;
}

/* the paste's weight, in the GS's integers */
static int goWeight(int c, int k)
{
    static const int col[3] = {168, 136, 101};
    int cs = (c * col[k]) >> 7;
    cs = cs > 255 ? 255 : cs;
    return (cs * 249) >> 7;
}

/* the chain's own weight of a flat source */
static int goChain(int c, int k)
{
    static const int col[3] = {139, 136, 132};
    for (int i = 0; i < 10; i++) {
        c = (c * col[k]) >> 7;
        c = c > 255 ? 255 : c;
    }
    c = (c * 150) >> 7;
    return c > 255 ? 255 : c;
}

/* the glow-off frame of quads g against the picture without them and the
   room that draws them as themselves */
static void goCheckSource(const char *cfg, const char *name, const GoQuad g[2], int layered)
{
    uint32_t w = 0, h = 0, w2 = 0, h2 = 0;
    char what[96];
    GoQuad flat[2] = {g[0], g[1]};
    flat[0].abe = flat[1].abe = 0;
    snprintf(what, sizeof(what), "(glow_off) %s %s", cfg, name);
    goFrame(8, 1, NULL, 0);
    bool ok = goRead(0, RD_TARGET_SCENE, &w, &h);
    goFrame(8, 1, flat, 0);
    const uint32_t passes = s_goPasses;
    ok = goRead(2, RD_TARGET_SCENE, &w2, &h2) && ok && w == w2 && h == h2;
    goFrame(1, 0, g, 0);
    const uint32_t with = s_goPasses;
    ok = goRead(1, RD_TARGET_SCENE, &w2, &h2) && ok && w == w2 && h == h2;
    CHECK(ok, "%s: targets read", what);
    if (!ok) {
        return;
    }
    /* the unmarked room draws the same meshes in the picture's open pass;
       the depth is written for the overlapping ones alone, before the fill */
    CHECK(layered ? with >= passes : with == passes, "%s: %u render passes, %u in an unmarked room",
          what, with, passes);
    size_t own = 0, bad = 0, alpha = 0;
    for (size_t i = 0; i < (size_t)w * h; i++) {
        const uint8_t *b = s_goPic[0] + i * 4, *o = s_goPic[1] + i * 4, *a = s_goPic[2] + i * 4;
        /* seen: the flat room's texel is a quad's grey and alpha, not the picture's */
        const bool seen = memcmp(a, b, 4) != 0;
        own += seen;
        int c = seen ? a[0] : 0;
        if (seen && g[0].abe) {
            c = (c * GO_AS) >> 7;
            c = c > 255 ? 255 : c;
        }
        for (int k = 0; k < 3; k++) {
            const int want = b[k] + goWeight(c, k);
            if (o[k] != (want > 255 ? 255 : want) && bad++ < 3) {
                printf("  %s: texel %zu,%zu ch %d: %d, want %d (picture %d, source %d)\n", what,
                       i % w, i / w, k, o[k], want, b[k], c);
            }
        }
        alpha += o[3] != b[3];
    }
    CHECK(bad == 0, "%s: %zu channels are not the picture plus the source's light", what, bad);
    CHECK(alpha == 0, "%s: %zu alpha bytes changed", what, alpha);
    printf("  %s: %zu own texels of %u, 0 others touched, %u passes (%u unmarked)\n", what, own,
           w * h, with, passes);
    if (g[0].y1 > ScreenHeight / 3 && g[0].y0 >= ScreenHeight / 3) {
        CHECK(own == 0, "%s: %zu texels of a hidden source", what, own);
        return;
    }
    CHECK(own > (size_t)w * h / 20 && own < (size_t)w * h / 3, "%s: %zu own texels of %u", what,
          own, w * h);
    if (g[1].c || g[0].abe) {
        return;
    }
    /* the interior against the glow on */
    goFrame(1, 1, g, 0);
    if (!goRead(2, RD_TARGET_SCENE, &w2, &h2) || w2 != w) {
        CHECK(0, "%s: glow on read", what);
        return;
    }
    const float sx = (float)w / (float)gsFrame.w, sy = (float)h / (float)ScreenHeight;
    const int bound = g[0].c < 33 ? GO_BOUND_DARK : GO_BOUND;
    int worst = 0;
    size_t n = 0;
    for (int y = g[0].y0 + GO_REACH; y < ScreenHeight / 3 - GO_REACH; y++) {
        for (int x = gsFrame.w / 2 + g[0].x0 + GO_REACH; x < gsFrame.w / 2 + g[0].x1 - GO_REACH;
             x++) {
            const size_t i = (size_t)((float)y * sy) * w + (size_t)((float)x * sx);
            for (int k = 0; k < 3; k++) {
                const int d = abs(s_goPic[1][i * 4 + k] - s_goPic[2][i * 4 + k]);
                worst = d > worst ? d : worst;
            }
            n++;
        }
    }
    CHECK(n > 1000 && worst <= bound, "%s: the interior is %d levels from the glow on's (want %d)",
          what, worst, bound);
    printf("  %s: interior within %d of the glow on\n", what, worst);
}

/* the glow-off frame of quads g in a room with the flare and the depth of
   field against the room with the depth of field alone, whose picture has no
   source: the light is added after it, at the texels a room with neither
   draws the quads on */
static void goCheckDof(const char *cfg, const char *name, const GoQuad g[2], int layered)
{
    uint32_t w[4] = {0}, h[4] = {0};
    char what[96];
    snprintf(what, sizeof(what), "(glow_off) %s depth of field, %s", cfg, name);
    goFrame(8, 1, NULL, 0);
    bool ok = goRead(3, RD_TARGET_SCENE, &w[3], &h[3]);
    goFrame(8, 1, g, 0);
    ok = goRead(2, RD_TARGET_SCENE, &w[2], &h[2]) && ok;
    goFrame(2, 1, g, 0); /* the same meshes unmarked: the passes alone */
    const uint32_t passes = s_goPasses;
    goFrame(2, 1, NULL, 0);
    ok = goRead(0, RD_TARGET_SCENE, &w[0], &h[0]) && ok;
    goFrame(3, 0, g, 0);
    const uint32_t with = s_goPasses;
    ok = goRead(1, RD_TARGET_SCENE, &w[1], &h[1]) && ok;
    for (int k = 1; k < 4; k++) {
        ok = ok && w[k] == w[0] && h[k] == h[0];
    }
    CHECK(ok, "%s: targets read", what);
    if (!ok) {
        return;
    }
    CHECK(layered ? with >= passes : with == passes, "%s: %u render passes, %u in an unmarked room",
          what, with, passes);
    size_t own = 0, bad = 0, blurred = 0;
    for (size_t i = 0; i < (size_t)w[0] * h[0]; i++) {
        const uint8_t *b = s_goPic[0] + i * 4, *o = s_goPic[1] + i * 4;
        const bool seen = memcmp(s_goPic[2] + i * 4, s_goPic[3] + i * 4, 4) != 0;
        own += seen;
        blurred += memcmp(b, s_goPic[3] + i * 4, 3) != 0;
        for (int k = 0; k < 3; k++) {
            const int want = b[k] + (seen ? goWeight(s_goPic[2][i * 4], k) : 0);
            bad += o[k] != (want > 255 ? 255 : want);
        }
        bad += o[3] != b[3];
    }
    CHECK(bad == 0 && own > (size_t)w[0] * h[0] / 20 && blurred > 0,
          "%s: %zu channels are not the room's plus the light; %zu own texels, %zu the depth of "
          "field changes",
          what, bad, own, blurred);
    printf("  %s: %zu own texels, %u passes (%u unmarked)\n", what, own, with, passes);
}

/* which triangles share a pixel: rays (x, y, w), x and y 1 at the picture's
   edge at w 1 */
static void goCheckTris(void)
{
    static const struct {
        const char *what;
        double a[3][3], b[3][3];
        int overlap;
    } kT[] = {
        {"a quad's two",
         {{0, 0, 1}, {.5, 0, 1}, {0, .5, 1}},
         {{.5, 0, 1}, {0, .5, 1}, {.5, .5, 1}},
         0},
        {"the same place, twice as far",
         {{0, 0, 1}, {.5, 0, 1}, {0, .5, 1}},
         {{0, 0, 2}, {1, 0, 2}, {0, 1, 2}},
         1},
        {"one inside the other",
         {{0, 0, 1}, {.9, 0, 1}, {0, .9, 1}},
         {{.4, .4, 2}, {.6, .4, 2}, {.4, .6, 2}},
         1},
        {"a crossing without a corner inside",
         {{-.5, 0, 1}, {.5, 0, 1}, {.5, .05, 1}},
         {{0, -.5, 1}, {.05, .5, 1}, {0, .5, 1}},
         1},
        {"side by side",
         {{0, 0, 1}, {.4, 0, 1}, {0, .4, 1}},
         {{.5, 0, 1}, {.9, 0, 1}, {.5, .4, 1}},
         0},
        {"a corner behind the eye, over it",
         {{0, 0, 1}, {.5, 0, 1}, {0, .5, 1}},
         {{-.5, -.5, 1}, {1, -.5, 1}, {0, 2, -1}},
         1},
        {"a corner behind the eye, away from it",
         {{-.5, -.9, 1}, {.5, -.9, 1}, {0, -.6, 1}},
         {{-.5, 0, 1}, {.5, 0, 1}, {0, 2, -1}},
         0},
    };

    for (size_t i = 0; i < sizeof(kT) / sizeof(kT[0]); i++) {
        RdGlowTri a, b;
        const bool made = rd__glow_tri(&a, kT[i].a) && rd__glow_tri(&b, kT[i].b);
        CHECK(made && rd__glow_tris_overlap(&a, &b) == (kT[i].overlap != 0) &&
                  rd__glow_tris_overlap(&b, &a) == (kT[i].overlap != 0),
              "(glow_off) triangles: %s: want %d", kT[i].what, kT[i].overlap);
    }
    RdGlowTri t;
    static const double edgeOn[3][3] = {{0, 0, 1}, {.5, 0, 1}, {1, 0, 1}};
    CHECK(!rd__glow_tri(&t, edgeOn), "(glow_off) triangles: one seen edge on covers no pixel");
}

/* which shader a light source's pass takes (rd__glow_source_pass): the lean
   one for the disc's meshes and for their cut triangles, else the general */
static void goCheckLean(const char *cfg)
{
    enum { MESH = ICO_DF_TEXTURED | ICO_DF_TCC_RGBA | ICO_DF_PREMUL };

    static const struct {
        const char *what;
        uint32_t flags, test;
        int lean;
    } kP[] = {{"a mesh", MESH | ICO_DF_FIX_FACTOR, 0, 1},
              {"its cut triangles", MESH | ICO_DF_PABE, 0, 1},
              {"no PABE", MESH, 0, 1},
              {"an alpha test", MESH | ICO_DF_PABE, 0x106, 0},
              {"DECAL", MESH | ICO_DF_DECAL, 0, 0},
              {"the GS's levels", MESH | ICO_DF_GS_LOD, 0, 0}};

    const RdPipeKeyInt *k = NULL;
    for (uint32_t i = 0; i < rd__pipeline_count() && !k; i++) {
        k = rd__pipeline_key_at(i)->fs == RD_FS_VU_SOURCE ? rd__pipeline_key_at(i) : NULL;
    }
    CHECK(k != NULL, "(glow_off) %s: no light source drawn", cfg);
    const RdPipeKeyInt base = k ? *k : (RdPipeKeyInt){0};
    for (size_t i = 0; k && i < sizeof(kP) / sizeof(kP[0]); i++) {
        RdPipeKeyInt key = base;
        RhiPipeline pipe = {0};
        IcoDrawCB cb;
        memset(&cb, 0, sizeof(cb));
        cb.mode[0] = kP[i].flags;
        cb.mode[2] = kP[i].test;
        rd__glow_source_pass(&key, &pipe, &cb);
        CHECK((key.fs == RD_FS_VU_SOURCE_LEAN) == (kP[i].lean != 0) &&
                  (pipe.id != 0) == (kP[i].lean != 0),
              "(glow_off) %s: %s: lean %d, want %d", cfg, kP[i].what,
              key.fs == RD_FS_VU_SOURCE_LEAN, kP[i].lean);
    }
}

static void checkGlowOff(void)
{
    const int third = ScreenHeight / 3;
    const GoQuad one = {-196, 8, 184, third + 60, 1000.0f, 0, 0};
    goCheckTris();

    static const struct {
        const char *name;
        int preset;
        float scale;
        uint32_t sw, sh;
        int full;
    } kSet[3] = {{"1x", RD_PRESET_ORIGINAL, 0.0f, 0, 0, 0},
                 {"2x", RD_PRESET_ENHANCED, 2.0f, 0, 0, 0},
                 {"phone", RD_PRESET_ENHANCED, 0.0f, 2364, 1080, 1}};

    /* the weight itself, over every level */
    int far = 0, farDark = 0;
    for (int c = 0; c < 256; c++) {
        for (int k = 0; k < 3; k++) {
            /* added to a picture, 255 and more are the same */
            const int g = goWeight(c, k) > 255 ? 255 : goWeight(c, k);
            const int d = abs(g - goChain(c, k));
            if (c < 33) {
                farDark = d > farDark ? d : farDark;
            } else {
                far = d > far ? d : far;
            }
        }
    }
    CHECK(far <= GO_BOUND && farDark <= GO_BOUND_DARK,
          "(glow_off) the weight is %d levels from the chain's from 33 up, %d below", far, farDark);

    for (int s = 0; s < 3 && failures <= 20; s++) {
        if (!gfInit(kSet[s].name, kSet[s].preset, kSet[s].scale, kSet[s].sw, kSet[s].sh,
                    kSet[s].full, 0)) {
            continue;
        }
        InitializeStaticBlur(); /* sun off */
        /* no source: the room without a flare, byte for byte */
        for (int room = 0; room < 4; room++) {
            const int feed = room & 1, dof = room >> 1;
            char what[96];
            int rgb = 0, a = 0;
            snprintf(what, sizeof(what), "(glow_off) %s no source, feed %d, depth of field %d",
                     kSet[s].name, feed, dof);
            goFrame(dof ? 2 : 8, 1, NULL, feed);
            const int plain = goActions(rd__last_frame());
            glRead(1);
            goFrame(dof ? 3 : 1, 0, NULL, feed);
            const int left = goActions(rd__last_frame());
            CHECK(left == plain, "%s: %d commands in list 7, %d without a flare", what, left,
                  plain);
            glRead(0);
            glDiffer(what, 0, &rgb, &a);
        }
        {
            static uint8_t px[8 * 8 * 4];
            for (int i = 0; i < 8 * 8 * 4; i++) {
                px[i] = (i & 3) == 3 ? GO_AS : 128;
            }
            s_goTex = rd_create_texture_src(8, 8, px, RD_TEXSRC_RGBA32, "glow_off source");
            s_goMesh[0] = s_goMesh[1] = (RdMesh){0};
        }
        static const int kGrey[4] = {65, 33, 16, 128};
        for (int i = 0; i < 4; i++) {
            char name[32];
            GoQuad g[2] = {one, {0}};
            g[0].c = kGrey[i];
            snprintf(name, sizeof(name), "source %d", kGrey[i]);
            goCheckSource(kSet[s].name, name, g, 0);
        }
        {
            GoQuad g[2] = {one, {0}};
            g[0].c = 50;
            g[0].abe = GO_BLEND_CUT;
            goCheckSource(kSet[s].name, "blended as a cut", g, 0);
            g[0].abe = GO_BLEND_OTHER;
            goCheckSource(kSet[s].name, "blended", g, 0);
            g[0].abe = 0;
            g[0].y0 = third + 4;
            goCheckSource(kSet[s].name, "hidden", g, 0);
            g[0].y0 = one.y0;
            g[0].x1 = 0;
            g[1] = g[0];
            g[1].x0 = 0;
            g[1].x1 = one.x1;
            g[1].c = 90;
            goCheckSource(kSet[s].name, "two side by side", g, 0);
            g[1].x0 = -100;
            g[1].z = 2000.0f;
            goCheckSource(kSet[s].name, "two overlapping", g, 1);
            goCheckDof(kSet[s].name, "two overlapping", g, 1);
            g[1].c = 0;
            g[0].x1 = one.x1;
            goCheckDof(kSet[s].name, "a source", g, 0);
        }
        goCheckLean(kSet[s].name);
        /* the sun on the screen: no fans, the room without a flare */
        {
            char what[64];
            int rgb = 0, a = 0;
            snprintf(what, sizeof(what), "(glow_off) %s sun", kSet[s].name);
            goFrame(8, 1, NULL, 0);
            glRead(1);
            InitStaticBlur(0, (float[4]){0.3f, -0.2f, -1.0f, 0.0f});
            s_fanDraws = 0;
            goFrame(1, 0, NULL, 0);
            CHECK(s_fanDraws == 0, "%s: %d fans", what, s_fanDraws);
            glRead(0);
            glDiffer(what, 0, &rgb, &a);
            InitializeStaticBlur();
        }
        checkPipelines();
        CHECK(rhi_vk_validation_error_count() == 0, "(glow_off) %s: %u validation errors",
              kSet[s].name, rhi_vk_validation_error_count());
    }
    for (int k = 0; k < 4; k++) {
        free(s_goPic[k]);
        s_goPic[k] = NULL;
    }
    for (int a = 0; a < 2; a++) {
        for (int i = 0; i < RD_TARGET_COUNT; i++) {
            free(s_glBuf[a][i]);
            s_glBuf[a][i] = NULL;
            s_glSize[a][i] = 0;
        }
    }
    rd_shutdown();
    cpuFree();
}
