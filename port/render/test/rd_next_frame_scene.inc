/* rd_next_frame_scene.inc: rd_next_frame_test.c's second scene, what a room
 * records beside the meshes and the sprites: a skinned mesh, a grid, the
 * particles, a shadow volume with its count and resolve, a render-to-texture
 * block with a mesh in it (a water's reflection), a text item with its quads.
 * s_parts leaves parts out, so each can be shown to be on the picture. */

enum {
    PART_SKIN = 1,
    PART_GRID = 2,
    PART_PARTICLES = 4,
    PART_SHADOW = 8,
    PART_BLOCK = 16,
    PART_TEXT = 32,
    PART_ALL = 63
};

static unsigned s_parts;

static void identity(float (*m)[4], int at)
{
    for (int c = 0; c < 4; c++) {
        for (int r = 0; r < 4; r++) {
            m[at + c][r] = c == r ? 1.0f : 0.0f;
        }
    }
}

static void makeSkin(void)
{
    static float qw[1 + 12 * RD_VU_QW_SKIN][4];
    const uint32_t tag = 12u | 0x8000u;
    const int32_t bone[2] = {16, 20}; /* VU addresses of bones 0 and 1 */
    memset(qw, 0, sizeof(qw));
    memcpy(&qw[0][0], &tag, 4);
    for (int v = 0; v < 12; v++) {
        float (*p)[4] = &qw[1 + v * RD_VU_QW_SKIN];
        p[0][0] = -200.0f + (float)(v / 2) * 24.0f;
        p[0][1] = -180.0f + (float)(v & 1) * 90.0f;
        p[0][2] = 5000.0f;
        p[0][3] = 1.0f;
        p[1][2] = 1.0f;
        memcpy(&p[2][0], &bone[0], 4);
        p[2][1] = 0.5f;
        memcpy(&p[2][2], &bone[1], 4);
        p[2][3] = 0.5f;
        p[3][0] = (float)(v / 2) / 6.0f;
        p[3][1] = (float)(v & 1);
        p[3][2] = 1.0f;
        p[3][3] = v < 2 ? 0.0f : 1.0f;
        p[4][0] = p[4][1] = p[4][2] = 128.0f;
        p[4][3] = 127.0f;
    }
    const RdVuBatchDesc b = {0, 0, 0};
    RdVuMeshDesc d;
    memset(&d, 0, sizeof(d));
    d.qw = (const float (*)[4])qw;
    d.qwCount = 1 + 12 * RD_VU_QW_SKIN;
    d.qwPerVertex = RD_VU_QW_SKIN;
    d.batches = &b;
    d.batchCount = 1;
    d.debugName = "next frame skin";
    s_skin = rd_create_vu_mesh(&d);
}

static void sceneSkin(int step)
{
    static float bones[8][4];
    RdVuDraw d;
    identity(bones, 0);
    identity(bones, 4);
    bones[3][0] = bones[7][0] = 2048.0f + (float)step * 4.0f;
    bones[3][1] = 2048.0f;
    bones[7][1] = 2048.0f + (float)step;
    memset(&d, 0, sizeof(d));
    d.prog = RD_PROG_SKIN;
    d.code = 20;
    for (int at = 4; at <= 24; at += 4) {
        identity(d.vu.mem, at);
    }
    /* the region box: 0 to 4094 on x and y, w to 16777214 */
    d.vu.mem[1][0] = d.vu.mem[1][1] = 4094.0f;
    d.vu.mem[1][3] = 16777214.0f;
    for (int l = 28; l < 36; l++) {
        d.vu.mem[l][0] = d.vu.mem[l][1] = d.vu.mem[l][2] = 0.5f;
    }
    d.bones = (const float (*)[4])bones;
    d.boneQw = 8;
    d.batchCount = 1;
    rd_draw_vu_mesh(s_skin, &d, RD_KEY(11, 0u, 0));
}

static void sceneGrid(int step)
{
    static float g[2 * (8 * 2 + 4)][4]; /* VIF qw, tag, colour, 8 x (position, ST), MSCNT */
    RdVuGridDraw gd;
    memset(g, 0, sizeof(g));
    for (int s = 0; s < 2; s++) {
        float (*p)[4] = &g[s * 20];
        const uint32_t tag = 8u | 0x8000u;
        memcpy(&p[1][0], &tag, 4);
        p[2][0] = 60.0f;
        p[2][1] = 90.0f;
        p[2][2] = p[2][3] = 127.0f;
        for (int v = 0; v < 8; v++) {
            p[3 + v * 2][0] = -60.0f + (float)(v / 2) * 40.0f;
            p[3 + v * 2][1] = -180.0f + (float)(s * 40 + (v & 1) * 40 + step);
            p[3 + v * 2][2] = 6000.0f;
            p[3 + v * 2][3] = 1.0f;
            p[4 + v * 2][0] = (float)v / 8.0f;
            p[4 + v * 2][1] = (float)(v & 1);
            p[4 + v * 2][2] = 1.0f;
        }
    }
    memset(&gd, 0, sizeof(gd));
    gd.qw = (const float (*)[4])g;
    gd.strips = 2;
    gd.stripLen = 8;
    gd.code = 20;
    identity(gd.vu.mem, 4);
    identity(gd.vu.mem, 16);
    gd.vu.mem[19][0] = gd.vu.mem[19][1] = 2048.0f;
    rd_draw_vu_grid(&gd, RD_KEY(12, 0u, 0));
}

static void sceneParticles(int step)
{
    static float p[6 + 8][4];
    const int32_t n = 4;
    RdVuParticleDraw pd;
    memset(p, 0, sizeof(p));
    memcpy(&p[0][0], &n, 4);
    p[4][0] = p[4][1] = 4094.0f; /* the window's maximum */
    p[4][3] = 16777214.0f;
    p[5][0] = p[5][1] = p[5][2] = 1.0f; /* the size's scale, the sprite's texels */
    for (int i = 0; i < n; i++) {
        p[6 + i * 2][0] = 120.0f + (float)(i * 30);
        p[6 + i * 2][1] = -160.0f + (float)(step * 3);
        p[6 + i * 2][2] = 7000.0f;
        p[6 + i * 2][3] = 20.0f;
        p[7 + i * 2][2] = 128.0f;
        p[7 + i * 2][3] = 128.0f;
    }
    memset(&pd, 0, sizeof(pd));
    pd.qw = (const float (*)[4])p;
    pd.count = (uint32_t)n;
    identity(pd.vu.mem, 4);
    identity(pd.vu.mem, 16);
    identity(pd.vu.mem, 20);
    pd.vu.mem[19][0] = pd.vu.mem[19][1] = 2048.0f;
    rd_draw_vu_particles(&pd, 0);
}

static void sceneShadow(int step, RdTarget scene)
{
    const RdTarget cnt = rd_shadow_count_target(W, H);
    RdScreenVtx t[6];
    const int8_t sign[2] = {1, 1};
    rd_select_list(3);
    rd_set_target(cnt, scene, W, H, 0);
    rd_z_write(0);
    rd_test_gs(0x30000);
    rd_abe(0);
    rd_texture_off();
    rd_shadow_reset();
    rd_test_gs(0x50000);
    rd_blend_func(RD_BLEND_CS_FIX_ADD_CD, 0x80);
    rd_col_clamp(0);
    for (int k = 0; k < 6; k++) {
        t[k] = vtx(40 + (k % 3) * 60 + step, 330 + ((k % 3) == 2) * 60, 0x3000000u, 0, 0, 4);
    }
    rd_shadow_tris(t, sign, 2, RD_KEY(13, 0u, 0));
    rd_shadow_resolve();
    rd_col_clamp(1);
    /* the count as a picture: where it is not 0, in SCENE's corner */
    rd_select_list(4);
    rd_set_target(scene, scene, W, H, RD_TARGET_OFFSET);
    rd_test_gs(0x30000);
    rd_texture(rd_target_texture(cnt, RD_VIEW_RGBA), RD_TEXFN_MODULATE, RD_TCC_RGBA);
    const RdScreenVtx s[2] = {vtx(0, 320, 1u, 0.0f, 320.0f * 16.0f, 128),
                              vtx(256, 448, 1u, 256.0f * 16.0f, 448.0f * 16.0f, 128)};
    rd_screen_prims(RD_PRIM_SPRITES, s, 2, RD_SPACE_UI, 1, RD_KEY(13, 1u, 0));
}

static void sceneBlock(int step, RdTarget scene)
{
    static const uint8_t blue[4] = {0, 32, 96, 0x80};
    rd_select_list(4);
    const RdTarget blk = rd_block_target(0x2800, 256, 256, 1);
    rd_set_target(blk, blk, 256, 256, 0);
    rd_clear_target(blk, blue, 1, 0);
    rd_test_gs(0x50000);
    RdVuDraw d;
    memset(&d, 0, sizeof(d));
    d.prog = RD_PROG_PRELIT;
    d.code = 32;
    d.clip = RD_VU_CLIP_REGION;
    d.vu.mem[4][0] = d.vu.mem[5][1] = d.vu.mem[6][2] = d.vu.mem[7][3] = 1.0f;
    d.vu.mem[7][0] = 2048.0f + (float)step;
    d.vu.mem[7][1] = 2048.0f;
    d.batchCount = 1;
    rd_texture(s_tex[1], RD_TEXFN_MODULATE, RD_TCC_RGBA);
    rd_draw_vu_mesh(s_mesh[1], &d, RD_KEY(14, 0u, 0));
    rd_set_target(scene, scene, W, H, RD_TARGET_OFFSET);
    rd_test_gs(0x30000);
    rd_texture(rd_target_texture(blk, RD_VIEW_RGBA), RD_TEXFN_MODULATE, RD_TCC_RGBA);
    const RdScreenVtx s[2] = {vtx(300, 320, 1u, 0, 0, 128),
                              vtx(428, 440, 1u, 256.0f * 16.0f, 256.0f * 16.0f, 128)};
    rd_screen_prims(RD_PRIM_SPRITES, s, 2, RD_SPACE_WORLD, 1, RD_KEY(14, 1u, 0));
}

static void sceneText(int step)
{
    RdTextItem it;
    memset(&it, 0, sizeof(it));
    snprintf(it.utf8, sizeof(it.utf8), "step %d", step);
    it.x = 200.0f + (float)step;
    it.y = 400.0f;
    it.size = 27.0f;
    memset(it.rgba, 0x80, sizeof(it.rgba));
    rd_select_list(11);
    rd_deferred_text(&it, RD_KEY(15, 0u, 0));
    rd_deferred_text_quads(1);
    rd_texture(s_tex[1], RD_TEXFN_MODULATE, RD_TCC_RGBA);
    for (int i = 0; i < 5; i++) {
        const RdScreenVtx s[2] = {vtx(440 + i * 12 + step, 400, 0xFFFFFFFFu, 0, 0, 128),
                                  vtx(450 + i * 12 + step, 420, 0xFFFFFFFFu, 160.0f, 320.0f, 128)};
        rd_screen_prims(RD_PRIM_SPRITES, s, 2, RD_SPACE_UI, 1, RD_KEY(15, (uint32_t)i + 1u, 0));
    }
    rd_deferred_text_quads(0);
}

/* the parts, between body's meshes and its sprites; the state left as body
 * sets it for its own lists */
static void sceneParts(int step, RdTarget scene)
{
    rd_select_list(0);
    if (s_parts & PART_SKIN) {
        sceneSkin(step);
    }
    if (s_parts & PART_GRID) {
        sceneGrid(step);
    }
    if (s_parts & PART_PARTICLES) {
        rd_select_list(6);
        rd_set_target(scene, scene, W, H, RD_TARGET_OFFSET);
        rd_test_gs(0x50000);
        rd_texture(s_tex[0], RD_TEXFN_MODULATE, RD_TCC_RGBA);
        sceneParticles(step);
    }
    if (s_parts & PART_SHADOW) {
        sceneShadow(step, scene);
    }
    if (s_parts & PART_BLOCK) {
        sceneBlock(step, scene);
    }
    if (s_parts & PART_TEXT) {
        sceneText(step);
    }
}
