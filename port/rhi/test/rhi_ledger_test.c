/* rhi_ledger_test: the traffic ledger's readers (rhi_ledger.h) over made-up
 * passes: a store read by a later pass's blend, by a depth test, by a
 * sampler; a store carried through a pass that loads and stores without
 * reading, then sampled; a store killed by a later CLEAR (no reader); a load
 * kept for the store's reader; a load nothing needs; a read-only depth
 * sampled in its own pass; a stencil left untouched passing the bytes; the
 * window's image presented; a partial render area's CLEAR not killing; the
 * byte counts (D32F_S8 as depth 4 + stencil 1).  CPU only. */
#include <stdio.h>
#include <string.h>

#include "rhi_ledger.h"

static int s_fail;

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                           \
            s_fail++;                                                                              \
        }                                                                                          \
    } while (0)

enum { T_SCENE = 10, T_DEPTH, T_WORK, T_DISPLAY, T_WINDOW = 99 };

enum { P_OPAQUE = 1, P_BLEND, P_ZTEST, P_FOG, P_STENCIL };

enum { G_SCENE = 1, G_DEPTH, G_WORK, G_DISPLAY };

static void tex(uint32_t id, uint32_t w, uint32_t h, RhiFormat f)
{
    RhiTextureDesc d;
    memset(&d, 0, sizeof(d));
    d.width = w;
    d.height = h;
    d.format = f;
    d.debugName = "t";
    rhi_ledger_texture_made((RhiTexture){id}, &d);
}

static void pipe(uint32_t id, bool blend, bool ztest, bool stencil)
{
    RhiPipelineDesc d;
    memset(&d, 0, sizeof(d));
    d.colorCount = 1;
    d.blend[0].writeMask = 0xF;
    d.blend[0].enable = blend;
    d.blend[0].srcColor = RHI_BF_SRC_ALPHA;
    d.blend[0].dstColor = blend ? RHI_BF_ONE_MINUS_SRC_ALPHA : RHI_BF_ZERO;
    d.depthStencil.depthTest = ztest;
    d.depthStencil.depthCompare = ztest ? RHI_CMP_GEQUAL : RHI_CMP_ALWAYS;
    d.depthStencil.stencilTest = stencil;
    d.depthStencil.front.compare = d.depthStencil.back.compare =
        stencil ? RHI_CMP_EQUAL : RHI_CMP_ALWAYS;
    d.debugName = "p";
    rhi_ledger_pipeline_made((RhiPipeline){id}, &d);
}

static void group(uint32_t id, uint32_t texId, RhiViewAspect aspect)
{
    RhiBinding b;
    memset(&b, 0, sizeof(b));
    b.type = RHI_BIND_SAMPLED_TEXTURE;
    b.texture.id = texId;
    b.aspect = aspect;
    RhiBindGroupDesc d = {{0}, &b, 1};
    rhi_ledger_bind_group_made((RhiBindGroup){id}, &d);
}

static void pass(uint32_t color, RhiLoadOp cl, RhiStoreOp cs, uint32_t depth, RhiLoadOp dl,
                 RhiStoreOp ds, bool ro, RhiRect area)
{
    RhiRenderPassDesc p;
    memset(&p, 0, sizeof(p));
    p.colorCount = color ? 1u : 0u;
    p.color[0].texture.id = color;
    p.color[0].load = cl;
    p.color[0].store = cs;
    p.depth.texture.id = depth;
    p.depth.depthLoad = p.depth.stencilLoad = dl;
    p.depth.store = p.depth.stencilStore = ds;
    p.depth.readOnlyDepth = ro;
    p.width = 100;
    p.height = 10;
    p.area = area;
    rhi_ledger_pass(&p, true, true);
}

static void draw(uint32_t p, uint32_t g)
{
    rhi_ledger_set_pipeline((RhiPipeline){p});
    rhi_ledger_set_bind_group(0, (RhiBindGroup){g});
    rhi_ledger_draw(4, false);
}

int main(void)
{
    rhi_ledger_enable(true);
    CHECK(g_rhiLedgerOn);
    tex(T_SCENE, 100, 10, RHI_FMT_RGBA8_UNORM);
    tex(T_DEPTH, 100, 10, RHI_FMT_D32F_S8);
    tex(T_WORK, 100, 10, RHI_FMT_RGBA8_UNORM);
    tex(T_DISPLAY, 100, 10, RHI_FMT_RGBA8_UNORM);
    pipe(P_OPAQUE, false, false, false);
    pipe(P_BLEND, true, false, false);
    pipe(P_ZTEST, false, true, false);
    pipe(P_STENCIL, false, false, true);
    group(G_SCENE, T_SCENE, RHI_ASPECT_COLOR);
    group(G_DEPTH, T_DEPTH, RHI_ASPECT_DEPTH);
    group(G_WORK, T_WORK, RHI_ASPECT_COLOR);
    group(G_DISPLAY, T_DISPLAY, RHI_ASPECT_COLOR);
    const RhiRect whole = {0, 0, 0, 0};

    rhi_ledger_reset();
    rhi_ledger_mark();
    /* 0: SCENE cleared, drawn; depth and stencil stored */
    pass(T_SCENE, RHI_LOAD_CLEAR, RHI_STORE_STORE, T_DEPTH, RHI_LOAD_CLEAR, RHI_STORE_STORE, false,
         whole);
    draw(P_ZTEST, 0);
    rhi_ledger_pass_end();
    /* 1: SCENE loaded, blended over; depth read-only, sampled by its draw;
       stencil left untouched */
    {
        RhiRenderPassDesc p;
        memset(&p, 0, sizeof(p));
        p.colorCount = 1;
        p.color[0].texture.id = T_SCENE;
        p.depth.texture.id = T_DEPTH;
        p.depth.readOnlyDepth = true;
        p.depth.stencilUntouched = true;
        p.width = 100;
        p.height = 10;
        rhi_ledger_pass(&p, true, true);
    }
    draw(P_OPAQUE, 0);
    draw(P_BLEND, G_DEPTH);
    rhi_ledger_pass_end();
    /* 2: WORK cleared, its draw depth-tested against SCENE's depth (loaded,
       not stored) */
    pass(T_WORK, RHI_LOAD_CLEAR, RHI_STORE_STORE, T_DEPTH, RHI_LOAD_LOAD, RHI_STORE_DONT_CARE,
         false, whole);
    draw(P_ZTEST, 0);
    rhi_ledger_pass_end();
    /* 3: SCENE loaded and stored with an opaque draw (no read): a carrier */
    pass(T_SCENE, RHI_LOAD_LOAD, RHI_STORE_STORE, 0, RHI_LOAD_LOAD, RHI_STORE_STORE, false, whole);
    draw(P_OPAQUE, G_WORK);
    rhi_ledger_pass_end();
    /* 4: DISPLAY cleared, samples SCENE */
    pass(T_DISPLAY, RHI_LOAD_CLEAR, RHI_STORE_STORE, 0, RHI_LOAD_LOAD, RHI_STORE_STORE, false,
         whole);
    draw(P_OPAQUE, G_SCENE);
    rhi_ledger_pass_end();
    /* 5: WORK loaded over a partial area, nothing reads it, not stored */
    pass(T_WORK, RHI_LOAD_LOAD, RHI_STORE_DONT_CARE, 0, RHI_LOAD_LOAD, RHI_STORE_STORE, false,
         (RhiRect){0, 0, 50, 10});
    draw(P_OPAQUE, 0);
    rhi_ledger_pass_end();
    /* 6: the window, DISPLAY sampled */
    pass(T_WINDOW, RHI_LOAD_DONT_CARE, RHI_STORE_STORE, 0, RHI_LOAD_LOAD, RHI_STORE_STORE, false,
         whole);
    draw(P_OPAQUE, G_DISPLAY);
    rhi_ledger_pass_end();
    rhi_ledger_mark();
    /* next picture: 7 SCENE cleared over a partial area (does not kill),
       8 cleared whole (kills); depth cleared */
    pass(T_SCENE, RHI_LOAD_CLEAR, RHI_STORE_STORE, T_DEPTH, RHI_LOAD_CLEAR, RHI_STORE_STORE, false,
         (RhiRect){0, 0, 10, 10});
    rhi_ledger_pass_end();
    pass(T_SCENE, RHI_LOAD_CLEAR, RHI_STORE_STORE, T_DEPTH, RHI_LOAD_CLEAR, RHI_STORE_STORE, false,
         whole);
    rhi_ledger_pass_end();

    RhiLedgerPassInfo info[16];
    const uint32_t n = rhi_ledger_analyse(info, 16);
    CHECK(n == 9);
    /* pass 0 */
    CHECK(info[0].at[RHI_LEDGER_AT_COLOR].storeBytes == 4000u);
    CHECK(info[0].at[RHI_LEDGER_AT_DEPTH].storeBytes == 4000u);
    CHECK(info[0].at[RHI_LEDGER_AT_STENCIL].storeBytes == 1000u);
    CHECK(info[0].at[RHI_LEDGER_AT_COLOR].st.kind == RHI_LEDGER_WHY_DRAW);
    CHECK(info[0].at[RHI_LEDGER_AT_COLOR].st.pass == 1 && info[0].at[0].st.draw == 1);
    CHECK(info[0].at[RHI_LEDGER_AT_COLOR].st.reads == 1);
    CHECK(info[0].at[RHI_LEDGER_AT_DEPTH].st.kind == RHI_LEDGER_WHY_SAMPLED);
    CHECK(info[0].at[RHI_LEDGER_AT_DEPTH].st.pass == 1);
    /* the stencil: untouched in 1, not loaded by 2's... 2 loads it (LOAD)
       but no draw tests it and 2 does not store it: no reader */
    CHECK(info[0].at[RHI_LEDGER_AT_STENCIL].st.kind == RHI_LEDGER_WHY_NONE);
    /* pass 1: stencil untouched, depth not stored */
    CHECK(info[1].at[RHI_LEDGER_AT_STENCIL].loadOp == RHI_LOAD_COUNT);
    CHECK(info[1].at[RHI_LEDGER_AT_STENCIL].loadBytes == 0u);
    CHECK(info[1].at[RHI_LEDGER_AT_DEPTH].store == 0);
    CHECK(info[1].at[RHI_LEDGER_AT_DEPTH].load.kind == RHI_LEDGER_WHY_SAMPLED);
    CHECK(info[1].at[RHI_LEDGER_AT_COLOR].load.kind == RHI_LEDGER_WHY_DRAW);
    /* SCENE's store in 1: carried by 3, sampled by 4 */
    CHECK(info[1].at[RHI_LEDGER_AT_COLOR].st.kind == RHI_LEDGER_WHY_SAMPLED);
    CHECK(info[1].at[RHI_LEDGER_AT_COLOR].st.pass == 4);
    CHECK(info[1].at[RHI_LEDGER_AT_COLOR].st.carrier == 3);
    /* pass 2: depth load for the depth test; its stencil load read by none */
    CHECK(info[2].at[RHI_LEDGER_AT_DEPTH].load.kind == RHI_LEDGER_WHY_DRAW);
    CHECK(info[2].at[RHI_LEDGER_AT_DEPTH].load.reads == 2);
    CHECK(info[2].at[RHI_LEDGER_AT_STENCIL].load.kind == RHI_LEDGER_WHY_NONE);
    /* WORK's store in 2: sampled by 3's draw */
    CHECK(info[2].at[RHI_LEDGER_AT_COLOR].st.kind == RHI_LEDGER_WHY_SAMPLED);
    CHECK(info[2].at[RHI_LEDGER_AT_COLOR].st.pass == 3);
    /* pass 3: its load kept for the store's reader (pass 4 samples) */
    CHECK(info[3].at[RHI_LEDGER_AT_COLOR].load.kept);
    CHECK(info[3].at[RHI_LEDGER_AT_COLOR].load.pass == 4);
    CHECK(info[3].firstOpaque);
    /* pass 4: DISPLAY's store sampled by the window's pass */
    CHECK(info[4].at[RHI_LEDGER_AT_COLOR].st.pass == 6);
    /* pass 5: a load over half the target, not stored, unread: none, 2000 bytes */
    CHECK(info[5].at[RHI_LEDGER_AT_COLOR].load.kind == RHI_LEDGER_WHY_NONE);
    CHECK(info[5].at[RHI_LEDGER_AT_COLOR].loadBytes == 2000u);
    /* pass 6: the window presented */
    CHECK(info[6].at[RHI_LEDGER_AT_COLOR].st.kind == RHI_LEDGER_WHY_PRESENTED);
    /* SCENE's store in 3 and 4's DISPLAY: the next picture's partial clear
       does not kill, the whole one does */
    CHECK(info[3].at[RHI_LEDGER_AT_COLOR].st.kind == RHI_LEDGER_WHY_SAMPLED);
    CHECK(info[7].at[RHI_LEDGER_AT_COLOR].st.kind == RHI_LEDGER_WHY_NONE);
    CHECK(info[8].at[RHI_LEDGER_AT_COLOR].st.kind == RHI_LEDGER_WHY_END);
    CHECK(info[0].picture == 1 && info[7].picture == 2);

    char buf[256];
    rhi_ledger_why_text(&info[1].at[RHI_LEDGER_AT_COLOR].st, info, n, buf, sizeof(buf));
    CHECK(strstr(buf, "carried by pass 3") != NULL && strstr(buf, "pass 4") != NULL);

    /* the layers report: a named fragment shader, picture 1's draws in
       queries of their own (per slot), the scissor within the area */
    {
        RhiShaderDesc sd;
        memset(&sd, 0, sizeof(sd));
        sd.stage = RHI_STAGE_FRAGMENT;
        sd.debugName = "fog_straight_ps";
        rhi_ledger_shader_made((RhiShader){77}, &sd);
        RhiPipelineDesc d;
        memset(&d, 0, sizeof(d));
        d.colorCount = 1;
        d.blend[0].writeMask = 0xF;
        d.blend[0].enable = true;
        d.blend[0].srcColor = RHI_BF_SRC_ALPHA;
        d.blend[0].dstColor = RHI_BF_ONE_MINUS_SRC_ALPHA;
        d.fragment.id = 77;
        rhi_ledger_pipeline_made((RhiPipeline){88}, &d);
        g_rhiLedgerLayers = true;
        rhi_ledger_reset();
        rhi_ledger_mark();
        pass(T_SCENE, RHI_LOAD_LOAD, RHI_STORE_STORE, 0, RHI_LOAD_DONT_CARE, RHI_STORE_DONT_CARE,
             false, whole);
        rhi_ledger_set_pipeline((RhiPipeline){88});
        rhi_ledger_scissor(&(RhiRect){10, 2, 200, 3}); /* past the 100x10 target */
        rhi_ledger_draw(6, false);
        CHECK(rhi_ledger_layers_query(0) == 0);
        rhi_ledger_draw(6, false);
        CHECK(rhi_ledger_layers_query(1) == 0); /* another slot: its own count */
        rhi_ledger_draw(6, false);
        CHECK(rhi_ledger_layers_query(0) == 1);
        CHECK(rhi_ledger_layers_query(5) == -1); /* no such slot */
        rhi_ledger_pass_end();
        rhi_ledger_mark(); /* picture 2: no queries */
        pass(T_SCENE, RHI_LOAD_LOAD, RHI_STORE_STORE, 0, RHI_LOAD_DONT_CARE, RHI_STORE_DONT_CARE,
             false, whole);
        rhi_ledger_set_pipeline((RhiPipeline){88});
        rhi_ledger_draw(6, false);
        CHECK(rhi_ledger_layers_query(0) == -1);
        rhi_ledger_pass_end();
        RhiLedgerDrawInfo di[4];
        CHECK(rhi_ledger_draws(1, di, 4) == 3);
        CHECK(strcmp(di[0].fs, "fog_straight_ps") == 0 && di[0].blend == 1);
        CHECK(di[0].box.x == 10 && di[0].box.y == 2 && di[0].box.w == 90 && di[0].box.h == 3);
        CHECK(di[2].query == 1 && di[2].slot == 0 && di[1].slot == 1 && di[2].draw == 2);
        CHECK(rhi_ledger_draws(2, NULL, 0) == 1);
        g_rhiLedgerLayers = false;
    }

    rhi_ledger_enable(false);
    rhi_ledger_draw(3, false); /* off: nothing recorded, no crash */
    if (s_fail) {
        fprintf(stderr, "rhi_ledger_test: %d failed\n", s_fail);
        return 1;
    }
    printf("rhi_ledger_test: ok\n");
    return 0;
}
