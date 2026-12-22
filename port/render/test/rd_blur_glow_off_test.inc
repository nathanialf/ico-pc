/* rd_blur_glow_off_test.inc: rd_blur_test.c's case glow_off, the light
 * sources with Options > Effects > Glow off (port/render/rd_glow_source.c,
 * staticBlur.c sbSourceBefore/After; docs/port/RENDER_POST.md, "The light
 * sources with the glow off"), included after the light plan's case, whose
 * reads (glRead) it shares.
 *
 * Synthetic frames of a room with a flare (post mode 1): a picture whose top
 * third is the background and the rest a nearer face, and one flat source
 * between the two, drawn into whatever target the game's code left bound, as
 * a mesh of list 7 is.  At 1x, 2x and the PowerVR phone's 2364 x 1080:
 *   no source   glow off: every target the frame of a room without a flare
 *               (post mode 8) byte for byte, no command left in the buffer;
 *   source      glow off: every SCENE texel is the picture plus the source's
 *               own texel at the chain's weight, clamped (so a texel the
 *               source does not cover, or that the face hides, is the
 *               picture's, alpha included), and the interior of the source,
 *               farther from its rim than the blur reaches, is the glow on's
 *               within GO_BOUND levels;
 *   sun         on the screen: its fans not drawn, the frame a room's without a
 *               flare;
 *   pipelines   every pipeline these frames made is in the start-up set
 *               (checkPipelines), with the sprites' plan (RdProfile.fxPlan) and
 *               without it.  Where the driver has the blend state dynamic the
 *               key's colour mask is normalised away: rd_blur_glow_off_static
 *               runs the case with every state in the keys. */
enum { GO_REACH = 44, GO_BOUND = 7, GO_BOUND_DARK = 15 };

static uint8_t *s_goPic[3]; /* the base picture, glow off, glow on */
static size_t s_goSize[3];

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

/* the source: 380 pixels wide, from row 8 to 60 rows under the face's edge, grey c */
static void goSource(uint8_t c)
{
    const int32_t x0 = (2048 - 196) * 16, x1 = (2048 + 184) * 16;
    const int32_t y0 = (2048 - ScreenHeight / 2 + 8) * 16;
    const int32_t y1 = (2048 - ScreenHeight / 2 + ScreenHeight / 3 + 60) * 16;
    RdScreenVtx v[2];
    memset(v, 0, sizeof(v));
    v[0].x = x0, v[0].y = y0, v[1].x = x1, v[1].y = y1;
    v[0].z = v[1].z = 1000u;
    for (int i = 0; i < 2; i++) {
        v[i].q = 1.0f;
        v[i].rgba[0] = v[i].rgba[1] = v[i].rgba[2] = c;
        v[i].rgba[3] = 0x80;
    }
    dl_SetDLPriority(7);
    rd_abe(0);
    rd_texture_off();
    rd_gouraud(0);
    rd_screen_prims(RD_PRIM_SPRITES, v, 2, RD_SPACE_WORLD, 1, 0);
}

/* one frame: post mode post, glow the switch, a source of grey c (0: none) */
static void goFrame(int post, int glow, int c, int feed)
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
    if (c) {
        goSource((uint8_t)c);
    }
    FullScreenEffectAfter();
    s_fx[0] = 1;
    dl_Swap();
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

static void goCheckSource(const char *cfg, int c)
{
    uint32_t w = 0, h = 0, w2 = 0, h2 = 0;
    char what[96];
    snprintf(what, sizeof(what), "(glow_off) %s source %d", cfg, c);
    goFrame(8, 1, 0, 0);
    bool ok = goRead(0, RD_TARGET_SCENE, &w, &h);
    goFrame(1, 0, c, 0);
    ok = goRead(1, RD_TARGET_SCENE, &w2, &h2) && ok;
    glRead(0); /* the frame's other targets: AURA_WORK read below */
    uint32_t aw = 0, ah = 0;
    ok = goRead(2, RD_TARGET_AURA_WORK, &aw, &ah) && ok;
    CHECK(ok && w == w2 && h == h2 && aw == w && ah == h, "%s: targets read", what);
    if (!ok || w != w2 || h != h2 || aw != w || ah != h) {
        return;
    }
    size_t own = 0, bad = 0, alpha = 0;
    for (size_t i = 0; i < (size_t)w * h; i++) {
        const uint8_t *b = s_goPic[0] + i * 4, *o = s_goPic[1] + i * 4, *a = s_goPic[2] + i * 4;
        own += a[0] != 0;
        for (int k = 0; k < 3; k++) {
            const int want = b[k] + goWeight(a[k], k);
            if (o[k] != (want > 255 ? 255 : want) && bad++ < 3) {
                printf("  %s: texel %zu,%zu ch %d: %d, want %d (picture %d, source %d)\n", what,
                       i % w, i / w, k, o[k], want, b[k], a[k]);
            }
        }
        alpha += o[3] != b[3];
    }
    CHECK(own > (size_t)w * h / 8 && own < (size_t)w * h / 3, "%s: %zu own texels of %u", what, own,
          w * h);
    CHECK(bad == 0, "%s: %zu channels are not the picture plus the source's light", what, bad);
    CHECK(alpha == 0, "%s: %zu alpha bytes changed", what, alpha);
    /* the interior against the glow on */
    goFrame(1, 1, c, 0);
    if (!goRead(2, RD_TARGET_SCENE, &aw, &ah) || aw != w) {
        CHECK(0, "%s: glow on read", what);
        return;
    }
    const float sx = (float)w / (float)gsFrame.w, sy = (float)h / (float)ScreenHeight;
    const int bound = c < 33 ? GO_BOUND_DARK : GO_BOUND;
    int worst = 0;
    size_t n = 0;
    for (int y = 8 + GO_REACH; y < ScreenHeight / 3 - GO_REACH; y++) {
        for (int x = gsFrame.w / 2 - 196 + GO_REACH; x < gsFrame.w / 2 + 184 - GO_REACH; x++) {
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
    printf("  %s: %zu own texels, 0 others touched; interior within %d of the glow on\n", what, own,
           worst);
}

static void checkGlowOff(void)
{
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
        for (int feed = 0; feed < 2; feed++) {
            char what[64];
            int rgb = 0, a = 0;
            snprintf(what, sizeof(what), "(glow_off) %s no source, feed %d", kSet[s].name, feed);
            goFrame(8, 1, 0, feed);
            const int plain = goActions(rd__last_frame());
            glRead(1);
            goFrame(1, 0, 0, feed);
            const int left = goActions(rd__last_frame());
            CHECK(left == plain, "%s: %d commands in list 7, %d without a flare", what, left,
                  plain);
            glRead(0);
            glDiffer(what, 0, &rgb, &a);
        }
        goCheckSource(kSet[s].name, 65);
        goCheckSource(kSet[s].name, 33);
        goCheckSource(kSet[s].name, 16);
        goCheckSource(kSet[s].name, 128);
        /* the sun on the screen: no fans, the room without a flare */
        {
            char what[64];
            int rgb = 0, a = 0;
            snprintf(what, sizeof(what), "(glow_off) %s sun", kSet[s].name);
            goFrame(8, 1, 0, 0);
            glRead(1);
            InitStaticBlur(0, (float[4]){0.3f, -0.2f, -1.0f, 0.0f});
            s_fanDraws = 0;
            goFrame(1, 0, 0, 0);
            CHECK(s_fanDraws == 0, "%s: %d fans", what, s_fanDraws);
            glRead(0);
            glDiffer(what, 0, &rgb, &a);
            InitializeStaticBlur();
        }
        checkPipelines();
        {
            /* the add through the sprite's own path, its destination read */
            const RdProfile was = g_rd.profile;
            char what[64];
            snprintf(what, sizeof(what), "%s, no plan", kSet[s].name);
            rhi_wait_idle();
            rd__pipeline_cache_clear();
            g_rd.profile.fxPlan = false;
            goCheckSource(what, 65);
            checkPipelines();
            g_rd.profile = was;
            rhi_wait_idle();
            rd__pipeline_cache_clear();
        }
        CHECK(rhi_vk_validation_error_count() == 0, "(glow_off) %s: %u validation errors",
              kSet[s].name, rhi_vk_validation_error_count());
    }
    for (int k = 0; k < 3; k++) {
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
