/* rd_state_test.c: the recording half of rd, without a GPU.
 *
 *   order      draws replay in list order 0..12, not recording order
 *   defaults   gsb_SetGsDefault's TEST/ZBUF/FBA/TEXA at the head of lists
 *              0, 1, 2, 4, 6..12 only
 *   leakage    list 3 inherits list 2's state; list 4's defaults reset
 *              TEST/ZBUF/FBA/TEXA but not ALPHA; list 5 inherits list 4;
 *              state left by list 12 reaches the next frame's list 0
 *   keep       rd_end_frame(1) walks lists 11 and 12 only
 *   retention  the closed frame and the one before it are kept
 *   stubs      VU, shadow-strip and post draws are recorded with payload
 *   region     rd__region_scale: exactly 1 at 4:3, 512 / W on a target of a
 *              W-wide frame's size, 1 on the others
 *   plans      AFAIL splits, blend paths, FIX clamps (rd__plan_screen_draw);
 *              the stair railings' state (TEST 0x5160D, ALPHA
 *              0x44 with ABE, Z write) splits into two passes that differ
 *              in Z write only (depth test GEQUAL in both, no stencil, no
 *              DATE), as the VU path and its edge-clipped fans (ABE forced
 *              on) draw them; the DATE snapshot and the shadow count write
 *              no Z; PABE flags (DF_C1_DST for Cd*FIX + Cs only)
 *   alpha merge the condition table (Z write x AFAIL x ATE x the alpha
 *              mask): one draw without the test where Z write is off and a
 *              failing fragment writes what a passing one writes, the pass
 *              and fail pair otherwise; the toggle restores the split
 *   dump       a frame with textures and a temp target survives dump/load;
 *              the reads-only dump (rd_dump_retained_frame_mem_reads) is
 *              the drained dump's bytes; the loss keep's copy (issue 179,
 *              rd_loss_keep.h rd__loss_keep_test_copy) is the file's bytes
 *              by every way it is made: no host (measured and allocated
 *              once), a fake host's block once asked for and made (into
 *              it, sized from the copy before), a block too small (given
 *              back, measured instead); the end gives the ask back;
 *              an image's GS levels and TEX1's mipmap fields (tex1Lod)
 *              round-trip; version 8 and older dumps (no tex1Lod, no level
 *              words) still load; RDC_AA1 and RdStateBlock.aa1 round-trip, and a
 *              version 3 dump (no aa1) still loads, with AA1 off; a version
 *              5, a version 7 and a version 12 dump's temps at the handles
 *              FEED_HELD, DISPLAY_HELD and WORK3_HELD (appended after them)
 *              are recreated
 *   dump v14   a tick's frame loads without the ticks' cameras; a blended
 *              frame's (hasTickCams, tickCams) round-trip
 *   dump v15   a prelit mesh's EE facing table (its FLIP marks,
 *              facingFrom RD_MESH_FACING_TABLE) round-trips; the same file
 *              as version 14 loads the mesh without facing
 *   dump v10   the native frame (aspect, wExact, cullW) after gsH round-trips
 *              and peeks (rd__dump_peek); a version 9 dump loads as the 4:3
 *              frame; a header the renderer cannot size is refused; the
 *              version 12 region slug ("pal", "jpn", "kor", "pal" for version 11,
 *              no row refused)
 *   dump sheet a version 11 dump's sheets round-trip (1x the coverage
 *              alone, 2x over rd_sheet_rim's rim); one with a halo made on
 *              the CPU (w x 2h at every scale, a gain in bakedTexa bits
 *              16..23) loads as the image made again from its coverage
 *              (rd_dump.c sheetFromHalo)
 *   aa1 plans  PRIM.AA1 keys: the AA1 shaders, triangles, blending with ABE
 *              0 (DF_AA1_FULL), no Z write on lines; aa1 0 unchanged
 *   aa1 DATE pairs  the ripple's keys under DATE drawn primitive by
 *              primitive: the snapshot path's TEST0 / TEST0_SET pairs in the
 *              screen set, the stencil path's TEST1 / TEST1_CLR in DATE's
 *   aura filter the model viewer's draw filter around the
 *              mirage's list 8: a GRID keyed by a second object inside the
 *              open window is kept (and after it), a third object's is not;
 *              list 8's targets, Z writes, clear and aura sprite survive
 *   pass ops   clear -> draw: the draw's pass takes the clear as its
 *              load op (colour and depth CLEAR), both stored; the passes that
 *              cannot take it keep their loads (rd__take_pending_clear)
 *   stencil ops clear -> draw -> shadow reset -> volumes -> resolve -> draw:
 *              outside the shadow window the stencil is not stored and
 *              loads DONT_CARE (a CLEAR stays CLEAR), inside it loads and
 *              stores; the reset is the volumes' pass's stencil CLEAR, not
 *              a pass of its own (rd__stencil_ops); two depths' windows
 *              interleaved keep their own counts (rd__stencil_open/Close)
 *   shadow colour rd__store_plan_count_color: under the store plan the
 *              temporary count target's loaded colour goes DONT_CARE both
 *              ways (counted in storeColorDropped and shadowColorDropped);
 *              a CLEAR, a named target as the count, [dev] store_plan =
 *              false and no replay keep their ops; the pass list's
 *              "shadow count" (label "shadow", target "count")
 *   date area  the DATE snapshot of a screen-prim command covers its box
 *              (rd__screen_area: the vertices' box padded by two pixels, in
 *              the scissor), not the whole target; a sprite larger than the
 *              target clamps to it; rd_perf_test's DATE sprites still take
 *              one snapshot each (rd__date_retake)
 *   pipelines  the reachable screen and post set is under 400 keys (the
 *              sprite_texa_ps twins and the triangle planes included), with the VU program families
 *              under RD_PIPELINE_REACHABLE_MAX; font_sheet_ps (with
 *              [dev] sheet_shader) and font_sheet_baked_ps have font_ps's
 *              10 keys each; font_sheet_ps's only where a scale the bake
 *              does not take is drawn (testSheetSet, issue 188: none on a
 *              tile-based profile at 1x and 2x, the frame's at 3x, the
 *              overlay's at a 1080-line output); the VU keys: 272 program-entry keys without the
 *              pre-pass (16 a shader and the 6 of a material TEST's
 *              RGB_ONLY half), 38 + 38 + 10 + 5 with it (printed with the
 *              2D part)
 *   dynamic    rd__key_dynamic_normalise: keys differing only in Z write or
 *              Z test (dynamic depth), blend or mask (dynamic blend) map to
 *              one; the collapsed sets' VU parts 14 + 14 + 10 + 5 and
 *              2 + 2 + 10 + 5, every static key's normalised form in them
 *   tiler      the tile-based profile's sets (static, dynamic depth,
 *              dynamic depth and blend; with and without local read), and
 *              its largest: the pre-pass off, every state static, at a
 *              fractional Enhanced scale (every vu_ps key's vu_np_ps twin),
 *              each under RD_PIPELINE_REACHABLE_MAX and inside the RHI's
 *              pipeline pool less its headroom (rhi_pipeline_pool.h)
 *   uber set   GS state as shader data (rd_uber.c) under the raster-order
 *              device's flags (g_rd.uber with the attachment read, the
 *              twins assumed: no device here) on the tiler profile at the
 *              phone's fractional scale, the pre-pass off: a LERP, a
 *              premultiplied subtract, an unblended mask-7 pass and a DATE
 *              pass plan to one key (blend off, mask 0xF in the cache's
 *              key, Cs for the unblended, DATE from the read); the set at
 *              least four times smaller than the fixed-function one, no
 *              DATE key, every key the read can draw only as its image
 *              (the overlay's plain keys aside), the VU family at most a
 *              third of the fixed-function one's (the four blend paths
 *              gone); the counts and families printed
 *   vu set     rd__vu_set_choose: the stock Adreno 740's table row and a
 *              Turnip driver's text ("turnip Mesa driver", "Turnip Mesa
 *              26.3.0") take the plain set, with the start line's words;
 *              Qualcomm's own driver without a row, lavapipe, RADV and
 *              NVIDIA the extended one; [dev] vu_set = plain (envPlain:
 *              ICO_RD_VU_SET=plain or ICO_RD_VU_PLAIN=1) and the host's
 *              reason the plain one; vu_set = extended the extended one
 *              over each of them; the side bands off (noBeside) only
 *              with the device's plain set (the table row, Turnip: issue
 *              163), never with the [dev] or lost-start one or overridden
 *   aura kernel rd__aura_kernel_pick: [dev] aura_kernel = gs drops the box
 *              of the aura's read of SCENE into FEED128 only; unset, empty
 *              or box keeps it
 *   pass area  rd__pass_area_cmd's boxes for a screen sprite and the aura's
 *              sprite on SCENE at 1x, at the phone's 848 x 448 GS frame in
 *              2364 x 1080 texels and under Full pixel's crop hold every
 *              texel they cover, within the pad; VU, DATE and another
 *              target's draws the whole target, a clear the pass's end; the
 *              pass begun at the sprite holds the two boxes' union out to
 *              whole tiles and ends before the other target's draw
 *              (rd_state_pass_area_test.inc)
 *   aura box   rd__aura_box_pick: [dev] aura_box auto (unset, empty, auto,
 *              another word) is the profile's, on/off words over it; never
 *              on without a device, no key of it in the set then; the pass
 *              list's name ROWBOX (the pixels: rd_blur_test aura_box)
 *
 * argv[1]: a writable directory for the dump.  Exit 0 or 1. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../core/region.h" /* the dump's region (version 12) */
#include "rd_dump_mem.h"
#include "rd_internal.h"
#include "rd_loss_keep.h"
#include "rd_mesh.h"
#include "rd_vu_rec_early.h" /* rd_loss_keep_held_bytes */
#include "shader_consts.h"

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

/* ---- a walk that records the state at every screen draw, by key ---- */
typedef struct Seen {
    int n;
    uint32_t keys[64];
    int lists[64];
    RdStateBlock st[64];
} Seen;

static void onCmd(void *user, int list, uint32_t index, const RdCmd *c, const RdStateBlock *s)
{
    Seen *seen = user;
    (void)index;
    if (c->type == RDC_SCREEN && seen->n < 64) {
        seen->keys[seen->n] = c->keyLo;
        seen->lists[seen->n] = list;
        seen->st[seen->n] = *s;
        seen->n++;
    }
}

static void walk(const RdFrame *f, Seen *seen)
{
    memset(seen, 0, sizeof(*seen));
    RdStateBlock s = f->startState;
    rd__walk(f, (int)f->keep, &s, onCmd, seen);
}

static const RdStateBlock *stateFor(const Seen *s, uint32_t key)
{
    for (int i = 0; i < s->n; i++) {
        if (s->keys[i] == key) {
            return &s->st[i];
        }
    }
    return NULL;
}

static void draw(uint32_t key)
{
    RdScreenVtx v[2];
    memset(v, 0, sizeof(v));
    v[1].x = v[1].y = 16;
    rd_screen_prims(RD_PRIM_SPRITES, v, 2, RD_SPACE_UI, 1, key);
}

static int testEq(const RdTestState *a, uint64_t gs)
{
    RdTestState b = rd_test_from_gs(gs);
    return a->ate == b.ate && a->atst == b.atst && a->aref == b.aref && a->afail == b.afail &&
           a->date == b.date && a->zte == b.zte && a->ztst == b.ztst;
}

static void testOrderAndLeakage(void)
{
    rd_begin_frame();
    rd_select_list(11);
    draw(11);
    rd_select_list(5);
    draw(5);
    rd_select_list(1);
    rd_fba(1);
    draw(1);
    rd_select_list(2);
    rd_blend(RD_BLEND_CS_AS_ADD_CD, 0x40, 1);
    rd_test_gs(RD_TEST_AT_LT129);
    rd_pabe(1);
    draw(2);
    rd_select_list(3);
    draw(3);
    rd_select_list(4);
    draw(4);
    rd_select_list(0);
    draw(0);
    rd_select_list(12);
    rd_blend(RD_BLEND_LERP_FIX, 0x33, 1);
    draw(12);
    rd_end_frame(0);

    const RdFrame *f = rd__last_frame();
    Seen s;
    walk(f, &s);
    static const uint32_t order[] = {0, 1, 2, 3, 4, 5, 11, 12};
    CHECK(s.n == 8, "8 draws walked, got %d", s.n);
    for (int i = 0; i < s.n && i < 8; i++) {
        CHECK(s.keys[i] == order[i], "replay order: draw %d is key %u, expected %u", i, s.keys[i],
              order[i]);
    }

    /* defaults at the head of the covered lists, nothing in 3 and 5 */
    for (int l = 0; l < RD_LIST_COUNT; l++) {
        const RdCmdList *cl = &f->lists[l];
        int covered = l != 3 && l != 5;
        int head = cl->count >= 4 && cl->cmds[0].type == RDC_TEST &&
                   cl->cmds[1].type == RDC_ZWRITE && cl->cmds[2].type == RDC_FBA &&
                   cl->cmds[3].type == RDC_TEXA;
        CHECK(covered == head, "list %d defaults %s", l, covered ? "missing" : "present");
    }

    const RdStateBlock *s1 = stateFor(&s, 1), *s2 = stateFor(&s, 2), *s3 = stateFor(&s, 3);
    const RdStateBlock *s4 = stateFor(&s, 4), *s5 = stateFor(&s, 5), *s0 = stateFor(&s, 0);
    const RdStateBlock *s11 = stateFor(&s, 11);
    if (!s0 || !s1 || !s2 || !s3 || !s4 || !s5 || !s11) {
        CHECK(0, "a keyed draw was not walked");
        return;
    }
    CHECK(testEq(&s0->ds.test, RD_TEST_Z_GEQUAL), "list 0 TEST default");
    CHECK(s1->ds.fba == 1 && testEq(&s1->ds.test, RD_TEST_AT_GT64_FBONLY) &&
              s1->ds.texa == RD_TEXA_7F_81_AEM,
          "list 1: semitrans defaults then FBA 1");
    CHECK(s2->ds.fba == 0, "list 2 default resets FBA");
    CHECK(s2->ds.blend == RD_BLEND_CS_AS_ADD_CD && s2->ds.blendFix == 0x40 && s2->ds.abe == 1 &&
              s2->ds.pabe == 1 && testEq(&s2->ds.test, RD_TEST_AT_LT129),
          "list 2 state");
    CHECK(memcmp(s3, s2, sizeof(*s3)) == 0, "list 3 inherits list 2's state exactly");
    CHECK(testEq(&s4->ds.test, RD_TEST_DATE1_Z_GEQUAL) && s4->ds.zwrite == RD_ZWRITE_OFF &&
              s4->ds.fba == 0 && s4->ds.texa == RD_TEXA_80_80,
          "list 4 defaults applied");
    CHECK(s4->ds.blend == RD_BLEND_CS_AS_ADD_CD && s4->ds.blendFix == 0x40 && s4->ds.pabe == 1,
          "list 4: ALPHA and PABE leak through the defaults");
    CHECK(memcmp(s5, s4, sizeof(*s5)) == 0, "list 5 inherits list 4's state exactly");
    CHECK(testEq(&s11->ds.test, RD_TEST_Z_GEQUAL) && s11->ds.zwrite == RD_ZWRITE_ON,
          "list 11 defaults");
    CHECK(f->endState.ds.blend == RD_BLEND_LERP_FIX && f->endState.ds.blendFix == 0x33,
          "end state is list 12's");

    /* next frame: list 0 sees list 12's ALPHA and PABE, its own defaults */
    rd_begin_frame();
    draw(100);
    rd_end_frame(0);
    walk(rd__last_frame(), &s);
    const RdStateBlock *n0 = stateFor(&s, 100);
    CHECK(n0 && n0->ds.blend == RD_BLEND_LERP_FIX && n0->ds.blendFix == 0x33 && n0->ds.pabe == 1 &&
              testEq(&n0->ds.test, RD_TEST_Z_GEQUAL),
          "state crosses the frame boundary except the list defaults");
    CHECK(rd__prev_frame() && rd__prev_frame()->number + 1 == rd__last_frame()->number,
          "previous frame retained");
    /* the slow-scene dump's lookup (rd_dump_retained_frame): the last closed
       frame and the one before are found by number, anything else is not */
    CHECK(rd__retained_frame(rd__last_frame()->number) == rd__last_frame(),
          "retained frame: the last closed by number");
    CHECK(rd__retained_frame(rd__prev_frame()->number) == rd__prev_frame(),
          "retained frame: the one before by number");
    CHECK(rd__retained_frame(rd__last_frame()->number + 1) == NULL &&
              rd__retained_frame(rd__prev_frame()->number - 1) == NULL,
          "retained frame: a number outside the ring is none");
    {
        uint32_t dumped = 7;

        CHECK(rd_frame_retained(rd__last_frame()->number) &&
                  rd_frame_retained(rd__prev_frame()->number) &&
                  !rd_frame_retained(rd__last_frame()->number + 1),
              "retained frame: rd_frame_retained says the same");
        /* a frame the ring no longer holds is not written, and no other
           frame is written in its place */
        CHECK(!rd_dump_retained_frame(rd__last_frame()->number + 1, "rd_state_test_unused.rddump",
                                      &dumped) &&
                  dumped == 0,
              "retained frame: a number outside the ring writes nothing");
    }
}

static void testKeep(void)
{
    rd_begin_frame();
    rd_select_list(12);
    rd_blend(RD_BLEND_CD_SUB_CS_AS, 0x11, 1);
    rd_end_frame(0);
    rd_begin_frame();
    rd_select_list(0);
    rd_blend(RD_BLEND_CS_FIX_ADD_CD, 0x22, 1);
    draw(200);
    rd_select_list(11);
    draw(211);
    rd_end_frame(1);
    Seen s;
    walk(rd__last_frame(), &s);
    CHECK(s.n == 1 && s.keys[0] == 211, "keep frame walks list 11/12 only (%d draws)", s.n);
    const RdFrame *f = rd__last_frame();
    CHECK(f->keep == 1 && f->endState.ds.blend == RD_BLEND_CD_SUB_CS_AS &&
              f->endState.ds.blendFix == 0x11,
          "keep frame: list 0's ALPHA never applied");
}

static void testStubs(void)
{
    /* a VU mesh of one batch of three prelit vertices (a GIF
     * tag with NLOOP 3, then pos, ST, colour each) */
    static float qw[1 + 3 * 3][4];
    memset(qw, 0, sizeof(qw));
    const uint32_t tag = 0x8003u;
    memcpy(&qw[0][0], &tag, 4);
    for (int k = 0; k < 3; k++) {
        qw[1 + k * 3 + 1][3] = k == 0 ? 0.0f : 1.0f; /* strip flag */
    }
    const RdVuBatchDesc bd = {0, 0, 0};
    RdVuMeshDesc md;
    memset(&md, 0, sizeof(md));
    md.qw = (const float (*)[4])qw;
    md.qwCount = 10;
    md.qwPerVertex = RD_VU_QW_PRELIT;
    md.batchCount = 1;
    md.batches = &bd;
    md.materialCount = 2;
    RdMesh m = rd_create_vu_mesh(&md);
    const RdMeshRec *mr = rd__mesh_rec(m.id);
    CHECK(mr && mr->vertexCount == 3 && mr->indexCount == 3 && mr->index[0] == ICO_VU_INDEX(2, 0),
          "VU mesh: three vertices, one kick");
    RdVuDraw d;
    memset(&d, 0, sizeof(d));
    d.prog = RD_PROG_LIT;
    d.code = 32;
    d.vu.mem[2][0] = 0.5f;
    RdXform xf;
    static const uint8_t lut[256 * 4] = {1, 2, 3, 4};
    rd_begin_frame();
    rd_select_list(3);
    rd_draw_vu_mesh(m, &d, RD_KEY(&xf, 1, 2));
    float sv[4][4] = {{0}};
    rd_shadow_strip(sv, 4, -1.0f, 7);
    RdPostParams pp;
    memset(&pp, 0, sizeof(pp));
    pp.lut = lut;
    pp.scalar[0] = 0.5f;
    rd_post(RD_POST_FOG, &pp);
    rd_end_frame(0);
    const RdFrame *f = rd__last_frame();
    const RdCmdList *cl = &f->lists[3];
    CHECK(cl->count == 3, "three stub commands in list 3, got %u", cl->count);
    if (cl->count == 3) {
        RdKey k = RD_KEY(&xf, 1, 2);
        CHECK(cl->cmds[0].type == RDC_MESH && cl->cmds[0].u[0] == m.id &&
                  cl->cmds[0].keyLo == (uint32_t)k && cl->cmds[0].keyHi == (uint32_t)(k >> 32) &&
                  cl->cmds[0].u[2] == sizeof(RdVuPayload) + sizeof(RdVuBlock),
              "mesh draw recorded with key and payload");
        RdVuPayload p;
        memcpy(&p, f->payload + cl->cmds[0].u[1], sizeof(p));
        float m2;
        memcpy(&m2, f->payload + cl->cmds[0].u[1] + sizeof(p) + 2 * 16, 4);
        CHECK(p.prog == RD_PROG_LIT && p.code == 32 && p.batchCount == 1 && m2 == 0.5f,
              "the VU payload: program, code, batches, VuCB");
        CHECK(cl->cmds[1].type == RDC_SHADOW_STRIP && cl->cmds[1].u[0] == 4 &&
                  cl->cmds[1].f[0] == -1.0f,
              "shadow strip recorded");
        CHECK(cl->cmds[2].type == RDC_POST_STUB && cl->cmds[2].b[0] == RD_POST_FOG,
              "fog post recorded");
        RdPostRec r;
        memcpy(&r, f->payload + cl->cmds[2].u[1], sizeof(r));
        CHECK(r.scalar[0] == 0.5f && r.lutOffset != ~0u &&
                  memcmp(f->payload + r.lutOffset, lut, sizeof(lut)) == 0,
              "fog parameters and LUT in the payload");
    }
}

static void testPlans(void)
{
    RdStateBlock s;
    RdDrawPass dp[2];
    rd__reset_state_block(&s);
    s.ds.test = rd_test_from_gs(RD_TEST_AT_GT64_FBONLY);
    s.ds.zwrite = RD_ZWRITE_ON;
    int n = rd__plan_screen_draw(&s, RD_PRIM_TRIANGLES, RD_SPACE_WORLD, RHI_FMT_RGBA8_UNORM,
                                 RHI_FMT_D32F_S8, dp);
    CHECK(n == 2 && dp[0].key.gs.zwrite == RD_ZWRITE_ON && dp[1].key.gs.zwrite == RD_ZWRITE_OFF &&
              dp[0].modeZ == (RD_ATST_GREATER | 1u << 8 | 1u << 16) &&
              dp[1].modeZ == (RD_ATST_GREATER | 1u << 8 | 2u << 16) && dp[0].aref == 0x40 &&
              dp[0].key.gs.ztst == RD_ZTST_GEQUAL,
          "AFAIL FB_ONLY: two passes, Z written by the passing one only");

    /* the railing (tesri.tm2's TEST 0x5160D: ATE GREATER 0x60,
     * AFAIL FB_ONLY, Z GEQUAL; ALPHA 0x44 with ABE; Z write on), with ABE
     * as the material packet sets it and as rd_replay_vu.c doVuDraw's scissor fans force it:
     * the failing pass is the passing one's pipeline with Z write off, so
     * a hole keeps the depth test and leaves the Z buffer to what is drawn
     * behind it later */
    for (int abe = 0; abe < 2; abe++) {
        rd__reset_state_block(&s);
        s.ds.test = rd_test_from_gs(0x5160D);
        s.ds.zwrite = RD_ZWRITE_ON;
        s.ds.abe = (uint8_t)abe;
        s.ds.blend = RD_BLEND_LERP_AS;
        n = rd__plan_screen_draw(&s, RD_PRIM_TRIANGLES, RD_SPACE_WORLD, RHI_FMT_RGBA8_UNORM,
                                 RHI_FMT_D32F_S8, dp);
        RdPipeKeyInt k1 = dp[1].key;
        k1.gs.zwrite = RD_ZWRITE_ON;
        CHECK(n == 2 && s.ds.test.aref == 0x60 && s.ds.test.afail == RD_AFAIL_FB_ONLY &&
                  dp[0].key.gs.zwrite == RD_ZWRITE_ON && dp[1].key.gs.zwrite == RD_ZWRITE_OFF &&
                  rd__pipe_key_equal(&k1, &dp[0].key) && dp[1].key.gs.ztst == RD_ZTST_GEQUAL &&
                  dp[1].key.gs.stencil == RD_STENCIL_OFF && dp[1].key.gs.date == RD_DATE_OFF &&
                  dp[1].key.gs.colorMask == 0xF && dp[0].flags == dp[1].flags &&
                  !(dp[1].flags & ICO_DF_DATE) && dp[1].aref == 0x60 &&
                  dp[1].modeZ == (RD_ATST_GREATER | 1u << 8 | 2u << 16) &&
                  dp[1].key.gs.blend == (abe ? RD_BLEND_LERP_AS : RD_BLEND_COUNT),
              "railing TEST 0x5160D ABE %d: the failing pass differs in Z write only", abe);
    }
    {
        /* the passes that are not draws: no Z written, no split */
        const RdPipeKeyInt snap = rd__post_key(RD_VS_BLIT, RD_FS_DATE_SNAP, RHI_FMT_R8_UNORM);
        CHECK(snap.gs.zwrite == RD_ZWRITE_OFF && snap.depthFmt == RHI_FMT_UNKNOWN,
              "the DATE snapshot writes no Z and binds no depth");
        rd__reset_state_block(&s);
        s.ds.test = rd_test_from_gs(RD_TEST_Z_GEQUAL);
        s.ds.zwrite = RD_ZWRITE_ON;
        for (int decr = 0; decr < 2; decr++) {
            const RdPipeKeyInt v = rd__shadow_volume_key(&s, RHI_FMT_RGBA8_UNORM, decr);
            CHECK(v.gs.zwrite == RD_ZWRITE_OFF && v.gs.colorMask == 0,
                  "the shadow count writes no Z (decr %d)", decr);
        }
    }
    /* PABE: a uniform; DF_C1_DST tells the shader the
     * unblended c1 is 0 for Cd*FIX + Cs only */
    rd__reset_state_block(&s);
    s.ds.abe = 1;
    s.ds.pabe = 1;
    s.ds.blend = RD_BLEND_LERP_AS;
    rd__plan_screen_draw(&s, RD_PRIM_TRIANGLES, RD_SPACE_UI, RHI_FMT_RGBA8_UNORM, RHI_FMT_UNKNOWN,
                         dp);
    CHECK((dp[0].flags & ICO_DF_PABE) && !(dp[0].flags & ICO_DF_C1_DST) && dp[0].key.gs.pabe == 0,
          "PABE on a lerp: DF_PABE, no DF_C1_DST, normalised out of the key");
    s.ds.blend = RD_BLEND_CD_FIX_ADD_CS;
    rd__plan_screen_draw(&s, RD_PRIM_TRIANGLES, RD_SPACE_UI, RHI_FMT_RGBA8_UNORM, RHI_FMT_UNKNOWN,
                         dp);
    CHECK((dp[0].flags & (ICO_DF_PABE | ICO_DF_C1_DST)) == (ICO_DF_PABE | ICO_DF_C1_DST),
          "PABE on Cd*FIX + Cs: DF_C1_DST");

    rd__reset_state_block(&s);
    s.ds.zwrite = RD_ZWRITE_ON;
    s.ds.test = rd_test_from_gs(RD_TEST_NEVER_RGBONLY);
    n = rd__plan_screen_draw(&s, RD_PRIM_TRIANGLES, RD_SPACE_UI, RHI_FMT_RGBA8_UNORM,
                             RHI_FMT_D32F_S8, dp);
    CHECK(n == 1 && dp[0].key.gs.colorMask == 0x7 && dp[0].key.gs.zwrite == RD_ZWRITE_OFF &&
              dp[0].modeZ == 0,
          "ATST NEVER + RGB_ONLY: one RGB-only pass without Z");

    rd__reset_state_block(&s);
    s.ds.abe = 1;
    s.ds.blend = RD_BLEND_CS_AS_ADD_CD;
    n = rd__plan_screen_draw(&s, RD_PRIM_TRIANGLES, RD_SPACE_UI, RHI_FMT_RGBA8_UNORM,
                             RHI_FMT_UNKNOWN, dp);
    CHECK(n == 1 && (dp[0].flags & ICO_DF_PREMUL) && !(dp[0].flags & ICO_DF_FIX_FACTOR) &&
              rd__blend_path(dp[0].key.gs.blend) == RD_BP_PREMUL_ADD,
          "Cs*As + Cd goes through DF_PREMUL");
    s.ds.blend = RD_BLEND_CS_FIX_ADD_CD;
    s.ds.blendFix = 0xFF;
    rd__plan_screen_draw(&s, RD_PRIM_TRIANGLES, RD_SPACE_UI, RHI_FMT_RGBA8_UNORM, RHI_FMT_UNKNOWN,
                         dp);
    CHECK((dp[0].flags & (ICO_DF_PREMUL | ICO_DF_FIX_FACTOR)) ==
                  (ICO_DF_PREMUL | ICO_DF_FIX_FACTOR) &&
              dp[0].fix == 0xFF,
          "Cs*FIX + Cd keeps FIX 0xFF exact through DF_PREMUL");
    s.ds.blend = RD_BLEND_LERP_FIX;
    rd__plan_screen_draw(&s, RD_PRIM_TRIANGLES, RD_SPACE_UI, RHI_FMT_RGBA8_UNORM, RHI_FMT_UNKNOWN,
                         dp);
    CHECK(dp[0].fix == 0x80 && !(dp[0].flags & ICO_DF_PREMUL), "LERP_FIX with FIX 0xFF clamps");
    s.ds.blend = RD_BLEND_LERP_AS_ALT;
    rd__plan_screen_draw(&s, RD_PRIM_TRIANGLES, RD_SPACE_UI, RHI_FMT_RGBA8_UNORM, RHI_FMT_UNKNOWN,
                         dp);
    CHECK(dp[0].key.gs.blend == RD_BLEND_LERP_AS, "mode 7 shares mode 4's pipeline");
    s.ds.test = rd_test_from_gs(RD_TEST_Z_GEQUAL);
    rd__plan_screen_draw(&s, RD_PRIM_TRIANGLES, RD_SPACE_UI, RHI_FMT_RGBA8_UNORM, RHI_FMT_UNKNOWN,
                         dp);
    CHECK(dp[0].key.gs.ztst == RD_ZTST_ALWAYS && dp[0].key.gs.zwrite == RD_ZWRITE_OFF,
          "no depth attachment: Z test and write normalised off");
}

/* The alpha test merged where it decides nothing (rd_pipeline.c
 * rd__plan_screen_draw_ex): Z write on/off x AFAIL 0..3 x ATE x the alpha
 * channel's mask, ATST GREATER with a depth attachment.  One draw without
 * the test where Z write is off and a failing fragment writes what a
 * passing one writes (FB_ONLY; RGB_ONLY with alpha masked), the pass and
 * fail pair otherwise; the merged draw is the plan of the same state
 * without the test (key, flags, FIX, AREF), DATE and FBA kept. */
static void testAlphaMerge(void)
{
    for (int zw = 0; zw < 2; zw++) {
        for (int afail = 0; afail < 4; afail++) {
            for (int ate = 0; ate < 2; ate++) {
                for (int am = 0; am < 2; am++) {
                    RdStateBlock s;
                    RdDrawPass dp[2], ref[2];
                    rd__reset_state_block(&s);
                    /* ATST GREATER, AREF 0x40, ZTE, Z GEQUAL, DATE (DATM 1) */
                    s.ds.test = rd_test_from_gs(0x5C40Cu | (uint64_t)ate | (uint64_t)afail << 12);
                    s.ds.zwrite = zw ? RD_ZWRITE_ON : RD_ZWRITE_OFF;
                    s.ds.colorMask = am ? 0x7 : 0xF;
                    s.ds.fba = 1;
                    s.ds.abe = 1;
                    s.ds.blend = RD_BLEND_LERP_AS;
                    const int n = rd__plan_screen_draw(&s, RD_PRIM_TRIANGLES, RD_SPACE_WORLD,
                                                       RHI_FMT_RGBA8_UNORM, RHI_FMT_D32F_S8, dp);
                    RdStateBlock off = s;
                    off.ds.test.ate = 0;
                    CHECK(rd__plan_screen_draw(&off, RD_PRIM_TRIANGLES, RD_SPACE_WORLD,
                                               RHI_FMT_RGBA8_UNORM, RHI_FMT_D32F_S8, ref) == 1,
                          "alpha merge: the plan without the test is one draw");
                    /* the merge adds no pipeline key: every key of the
                     * merged plan is a key of the split's (the merged draw
                     * is the passing draw's key, which the failing one
                     * shares where the merge applies), so the enumerated
                     * sets are the same either way */
                    {
                        RdDrawPass sp[2];
                        rd__set_alpha_merge(false);
                        const int ns =
                            rd__plan_screen_draw(&s, RD_PRIM_TRIANGLES, RD_SPACE_WORLD,
                                                 RHI_FMT_RGBA8_UNORM, RHI_FMT_D32F_S8, sp);
                        rd__set_alpha_merge(true);
                        for (int i = 0; i < n; i++) {
                            int found = 0;
                            for (int j = 0; j < ns; j++) {
                                found |= rd__pipe_key_equal(&dp[i].key, &sp[j].key);
                            }
                            CHECK(found,
                                  "alpha merge: zwrite %d afail %d ate %d alpha %s: draw %d's "
                                  "key is not a key of the split plan",
                                  zw, afail, ate, am ? "masked" : "written", i);
                        }
                    }
                    int want;
                    const int merged =
                        ate && !zw &&
                        (afail == RD_AFAIL_FB_ONLY || (afail == RD_AFAIL_RGB_ONLY && am));
                    if (!ate || afail == RD_AFAIL_KEEP || merged) {
                        want = 1;
                    } else if (afail == RD_AFAIL_ZB_ONLY && !zw) {
                        want = 1; /* a failing fragment writes nothing: the passing draw alone */
                    } else {
                        want = 2;
                    }
                    CHECK(n == want,
                          "alpha merge: zwrite %d afail %d ate %d alpha %s: %d draws, "
                          "expected %d",
                          zw, afail, ate, am ? "masked" : "written", n, want);
                    if (n != want) {
                        continue;
                    }
                    if (merged || !ate) {
                        CHECK(dp[0].modeZ == 0 && rd__pipe_key_equal(&dp[0].key, &ref[0].key) &&
                                  dp[0].flags == ref[0].flags && dp[0].fix == ref[0].fix &&
                                  dp[0].dstWant == ref[0].dstWant &&
                                  (dp[0].flags & (ICO_DF_DATE | ICO_DF_DATM | ICO_DF_FBA)) ==
                                      (ICO_DF_DATE | ICO_DF_DATM | ICO_DF_FBA),
                              "alpha merge: zwrite %d afail %d ate %d alpha %s: the draw "
                              "without the test, DATE and FBA kept",
                              zw, afail, ate, am ? "masked" : "written");
                    } else if (want == 2) {
                        CHECK(dp[0].modeZ == (RD_ATST_GREATER | 1u << 8 | 1u << 16) &&
                                  dp[1].modeZ == (RD_ATST_GREATER | 1u << 8 | 2u << 16),
                              "alpha merge: zwrite %d afail %d alpha %s: the pass, then the fail",
                              zw, afail, am ? "masked" : "written");
                    }
                }
            }
        }
    }
    /* the game's FB_ONLY state (TEST 0x5140D) with Z write off, with and
     * without a depth target, every enumerated blend: the merged draw's key
     * is in the screen set (rd__enumerate_reachable_screen) */
    {
        static RdPipeKeyInt keys[RD_PIPELINE_REACHABLE_MAX];
        const uint32_t nk = rd__enumerate_reachable_screen(keys, RD_PIPELINE_REACHABLE_MAX);
        static const int kBlends[] = {-1, 0, 1, 2, 4, 5, 6, 7};
        for (int dz = 0; dz < 2; dz++) {
            for (size_t b = 0; b < sizeof(kBlends) / sizeof(kBlends[0]); b++) {
                RdStateBlock s;
                RdDrawPass dp[2];
                rd__reset_state_block(&s);
                s.ds.test = rd_test_from_gs(RD_TEST_AT_GT64_FBONLY);
                s.ds.zwrite = RD_ZWRITE_OFF;
                s.ds.abe = kBlends[b] >= 0;
                s.ds.blend = (uint8_t)(kBlends[b] >= 0 ? kBlends[b] : 0);
                const int n =
                    rd__plan_screen_draw(&s, RD_PRIM_TRIANGLES, RD_SPACE_WORLD, RHI_FMT_RGBA8_UNORM,
                                         dz ? RHI_FMT_D32F_S8 : RHI_FMT_UNKNOWN, dp);
                int found = 0;
                for (uint32_t j = 0; j < nk && j < RD_PIPELINE_REACHABLE_MAX && n == 1; j++) {
                    found |= rd__pipe_key_equal(&dp[0].key, &keys[j]);
                }
                CHECK(n == 1 && found,
                      "alpha merge: FB_ONLY without Z write (depth %d, blend %d): %d draws, "
                      "enumerated %d",
                      dz, kBlends[b], n, found);
            }
        }
    }
    /* the toggle: off, the split (two draws for FB_ONLY without Z
     * write); ATST NEVER is one draw either way */
    RdStateBlock s;
    RdDrawPass dp[2];
    rd__reset_state_block(&s);
    s.ds.test = rd_test_from_gs(0x5140Du); /* ATE GREATER 0x40, FB_ONLY, Z GEQUAL */
    s.ds.zwrite = RD_ZWRITE_OFF;
    rd__set_alpha_merge(false);
    int n = rd__plan_screen_draw(&s, RD_PRIM_TRIANGLES, RD_SPACE_WORLD, RHI_FMT_RGBA8_UNORM,
                                 RHI_FMT_D32F_S8, dp);
    CHECK(n == 2, "alpha merge off: FB_ONLY without Z write splits (%d draws)", n);
    rd__set_alpha_merge(true);
    n = rd__plan_screen_draw(&s, RD_PRIM_TRIANGLES, RD_SPACE_WORLD, RHI_FMT_RGBA8_UNORM,
                             RHI_FMT_D32F_S8, dp);
    CHECK(n == 1 && dp[0].modeZ == 0, "alpha merge on: FB_ONLY without Z write, one draw");
    s.ds.test.atst = RD_ATST_NEVER;
    n = rd__plan_screen_draw(&s, RD_PRIM_TRIANGLES, RD_SPACE_WORLD, RHI_FMT_RGBA8_UNORM,
                             RHI_FMT_D32F_S8, dp);
    CHECK(n == 1 && dp[0].modeZ == 0, "alpha merge: ATST NEVER, FB_ONLY without Z write: one draw");
    /* no depth attachment: Z write is off whatever the state says */
    s.ds.test.atst = RD_ATST_GREATER;
    s.ds.zwrite = RD_ZWRITE_ON;
    n = rd__plan_screen_draw(&s, RD_PRIM_TRIANGLES, RD_SPACE_UI, RHI_FMT_RGBA8_UNORM,
                             RHI_FMT_UNKNOWN, dp);
    CHECK(n == 1 && dp[0].modeZ == 0, "alpha merge: no depth attachment, FB_ONLY: one draw");
}

/* A dump written before a fixed target was appended: version 5 (before
   RD_TARGET_FEED_HELD) had 16 fixed targets, so its first temporary slot
   has low half 17, FEED_HELD's handle now; versions 6 and 7 (before
   RD_TARGET_DISPLAY_HELD) had 17, so theirs is 18, DISPLAY_HELD's;
   versions 8 to 12 (before RD_TARGET_WORK3_HELD) had 18, so theirs is 19.
   The dump at path with its temp's handle moved to that slot and its
   version set loads with the temp recreated and remapped, not read as the
   fixed target. */
static uint32_t rd32(const uint8_t *p)
{
    uint32_t v;
    memcpy(&v, p, 4);
    return v;
}

/* n bytes at o taken out of buf (*size bytes long) */
static void cutBytes(uint8_t *buf, long *size, size_t o, size_t n)
{
    memmove(buf + o, buf + o + n, (size_t)*size - o - n);
    *size -= (long)n;
}

/* The version 10 frame fields' place: after the version word and the three
 * sizes (8 + 16 bytes) and gsW, gsH; aspect, wExact and cullW, 12 bytes.
 * Version 12's region slug follows them (RD_DUMP_REGION_BYTES). */
#define V10_FIELDS_AT (8 + 4 * 4 + 2 * 4)
#define V12_REGION_AT (V10_FIELDS_AT + 12)

/* A dump of this version in buf rewritten in place as a version 8 one:
 * without the version 10 frame fields, the state blocks without tex1Lod and
 * every image without its level word (and GS levels).  The version word is
 * left to the caller. */
static void dumpTo8(uint8_t *buf, long *size)
{
    cutBytes(buf, size, V10_FIELDS_AT, 12 + RD_DUMP_REGION_BYTES);
    const size_t st0 = 8 + 4 * 4 + 5 * 4 + sizeof(RdCamera);
    const size_t sb = sizeof(RdStateBlock), sb8 = RD_STATE_BLOCK_V8_SIZE;
    const uint32_t sz8 = RD_STATE_BLOCK_V8_SIZE;
    memcpy(buf + 16, &sz8, 4);
    cutBytes(buf, size, st0 + 2 * sb - (sb - sb8), sb - sb8); /* the end state's */
    cutBytes(buf, size, st0 + sb - (sb - sb8), sb - sb8);     /* the start state's */
    size_t o = st0 + 2 * sb8;
    for (int l = 0; l < RD_LIST_COUNT; l++) {
        o += 4 + (size_t)rd32(buf + o) * sizeof(RdCmd);
    }
    o += 4 + rd32(buf + o); /* the payload */
    const uint32_t nt = rd32(buf + o);
    o += 4;
    for (uint32_t i = 0; i < nt; i++) {
        const uint32_t kind = rd32(buf + o + 4), w = rd32(buf + o + 16), h = rd32(buf + o + 20),
                       view = rd32(buf + o + 28);
        o += 32;
        if (kind == RD_TEXKIND_IMAGE) {
            o += (size_t)w * h * rd__texel_bytes((uint8_t)(view & 0xFFu));
            const uint32_t nl = rd32(buf + o);
            cutBytes(buf, size, o, 4 + (nl > 1 ? rd__gs_chain_bytes(w, h, nl) : 0));
        }
    }
}

static void testDumpOldTemps(const RdFrame *f, const char *path, const char *dir, uint32_t ver,
                             RdTargetId fixed)
{
    const uint32_t slot = rd_target(fixed).id;
    uint32_t tid = 0;
    for (uint32_t i = 0; i < f->lists[7].count && !tid; i++) {
        if (f->lists[7].cmds[i].type == RDC_TARGET) {
            tid = f->lists[7].cmds[i].u[0];
        }
    }
    CHECK(slot == (ver <= 5u ? 17u : (ver <= 7u ? 18u : 19u)) && (tid & 0xFFFF) > slot,
          "v%u: the fixed target's handle %u, the temp's slot past it (%#x)", ver, slot, tid);
    FILE *fp = fopen(path, "rb");
    long size = 0;
    uint8_t *buf = NULL;
    if (fp && fseek(fp, 0, SEEK_END) == 0 && (size = ftell(fp)) > 0 &&
        fseek(fp, 0, SEEK_SET) == 0) {
        buf = malloc((size_t)size);
        if (buf && fread(buf, 1, (size_t)size, fp) != (size_t)size) {
            free(buf);
            buf = NULL;
        }
    }
    if (fp) {
        fclose(fp);
    }
    if (!buf || !tid) {
        CHECK(0, "v%u: dump read back", ver);
        free(buf);
        return;
    }
    if (ver <= 8u) {
        dumpTo8(buf, &size); /* version 12: this layout, the version word alone differs */
    }
    /* every field holding the temp's handle (the commands, the state
       blocks, its view's texture header, the temp section) */
    const uint32_t old = (tid & 0xFFFF0000u) | slot;
    int moved = 0;
    for (long o = 0; o + 4 <= size; o += 4) {
        uint32_t v;
        memcpy(&v, buf + o, 4);
        if (v == tid) {
            memcpy(buf + o, &old, 4);
            moved++;
        }
    }
    memcpy(buf + 8, &ver, 4);
    char pathOld[1100];
    snprintf(pathOld, sizeof(pathOld), "%s/rd_state_test_v%u.rddump", dir, ver);
    fp = fopen(pathOld, "wb");
    CHECK(moved >= 4 && fp && fwrite(buf, 1, (size_t)size, fp) == (size_t)size,
          "v%u dump written (%d handles moved)", ver, moved);
    if (fp) {
        fclose(fp);
    }
    free(buf);
    RdFrame h;
    if (!rd__load_frame(pathOld, &h)) {
        CHECK(0, "version %u dump loaded", ver);
        remove(pathOld);
        return;
    }
    int targets = 0, views = 0;
    for (uint32_t i = 0; i < h.lists[7].count; i++) {
        const RdCmd *c = &h.lists[7].cmds[i];
        if (c->type == RDC_TARGET) {
            const RdTargetRec *t = rd__target_rec(c->u[0]);
            CHECK(c->u[0] != old && (c->u[0] & 0xFFFF) > RD_TARGET_COUNT && t && t->w == 64 &&
                      t->h == 32 && t->withDepth,
                  "version %u: the temp at slot %u recreated, not the fixed target (%#x)", ver,
                  slot, c->u[0]);
            targets++;
        } else if (c->type == RDC_TEXTURE) {
            const RdTexRec *tx = rd__tex_rec(c->u[0]);
            if (tx && tx->kind == RD_TEXKIND_TARGET) {
                CHECK(tx->target != old && (tx->target & 0xFFFF) > RD_TARGET_COUNT,
                      "version %u: the temp's view on the new temp (%#x)", ver, tx->target);
                views++;
            }
        }
    }
    CHECK(targets == 1 && views == 1, "version %u: one target, one view (%d, %d)", ver, targets,
          views);
    rd__frame_free(&h);
    remove(pathOld);
}

/* the loss keep's fake host (rd_loss_keep_block.h): a block made at once
   when asked, of the size asked (or of 16 bytes with shrink set) */
static struct {
    int asked, shrink, given, withdrawn;
    size_t bytes;
} s_kh;

static int khAsk(size_t bytes)
{
    if (s_kh.asked) {
        return -1;
    }
    s_kh.asked = 1;
    s_kh.bytes = bytes;
    return 0;
}

static int khTake(void **block, size_t *size)
{
    *block = NULL;
    *size = 0;
    if (!s_kh.asked) {
        return -1;
    }
    s_kh.asked = 0;
    *size = s_kh.shrink ? 16u : s_kh.bytes;
    *block = malloc(*size);
    return *block != NULL ? 1 : -1;
}

static void khGiveBack(void *block)
{
    if (s_kh.asked) {
        s_kh.asked = 0;
        s_kh.withdrawn++;
    }
    if (block != NULL) {
        free(block);
        s_kh.given++;
    }
}

static int khMemory(char *why, size_t size)
{
    if (why != NULL && size > 0) {
        why[0] = '\0';
    }
    return 0;
}

static const RdLossKeepHost s_khHost = {khAsk, khTake, khGiveBack, khMemory};

/* the loss keep's copy of f by each way it is made, against the file's
   bytes (mem, n) */
static void testLossKeepCopy(const RdFrame *f, const void *mem, size_t n)
{
    RdLossKeepTestCopy c;

    rd__loss_keep_shutdown(); /* a clean start: no copy, no block state */
    memset(&s_kh, 0, sizeof(s_kh));
    rd_loss_keep_set_host(NULL);
    CHECK(rd__loss_keep_test_copy(f, &c) && !c.intoBlock && c.len == n && c.cap == n &&
              memcmp(c.bytes, mem, n) == 0,
          "loss keep, no host: measured and allocated once, the file's bytes (%zu, %zu)", c.len, n);
    rd_loss_keep_set_host(&s_khHost);
    /* the copy before asks for a block at the next tick: this copy's own
       tick asks, the copy is measured meanwhile */
    CHECK(rd__loss_keep_test_copy(f, &c) && !c.intoBlock && c.asks == 1 && c.made == 0 &&
              s_kh.asked && s_kh.bytes == rd_keep_block_want(n) && memcmp(c.bytes, mem, n) == 0,
          "loss keep: a block asked for after the run's first copy (asks %llu, %zu bytes)",
          (unsigned long long)c.asks, s_kh.bytes);
    /* made: the next copy goes into it, byte for byte the file's */
    CHECK(rd__loss_keep_test_copy(f, &c) && c.intoBlock && c.made == 1 && c.used == 1 &&
              c.len == n && c.cap == rd_keep_block_want(n) && memcmp(c.bytes, mem, n) == 0,
          "loss keep: the copy in the host's block is the file's bytes (%zu of a block of %zu)",
          c.len, c.cap);
    CHECK(c.held >= c.cap, "loss keep: the held bytes count the block (%llu)",
          (unsigned long long)c.held);
    /* a block too small: given back, the copy measured instead */
    rd__loss_keep_test_tick(); /* the next block asked for */
    CHECK(s_kh.asked, "loss keep: the next block asked for after a copy into one");
    s_kh.shrink = 1;
    CHECK(rd__loss_keep_test_copy(f, &c) && !c.intoBlock && c.small == 1 && s_kh.given == 1 &&
              c.len == n && memcmp(c.bytes, mem, n) == 0,
          "loss keep: a block too small given back, the copy measured (small %llu, given %d)",
          (unsigned long long)c.small, s_kh.given);
    s_kh.shrink = 0;
    rd__loss_keep_test_tick(); /* asked again */
    CHECK(s_kh.asked, "loss keep: asked again after the measured copy");
    rd__loss_keep_shutdown();
    CHECK(!s_kh.asked && s_kh.withdrawn == 1 && rd_loss_keep_held_bytes() == 0,
          "loss keep: the end withdraws the ask and frees every copy");
    rd_loss_keep_set_host(NULL);
}

static void testDump(const char *dir)
{
    uint8_t px[4 * 4 * 4];
    for (int i = 0; i < (int)sizeof(px); i++) {
        px[i] = (uint8_t)(i * 7 + 1);
    }
    RdTex a = rd_create_texture(4, 4, px, RD_TEXA_7F_81_AEM, "a");
    RdTex b = rd_create_texture_src(2, 8, px, RD_TEXSRC_RGB24, "b");
    /* GS levels on a: 2x2 and 1x1 (rdtex_store_levels), and a TEX1 that
       mipmaps (MXL 2, LINEAR_MIPMAP_LINEAR, L 1, K -100) */
    uint8_t chain[2 * 2 * 4 + 4];
    for (int i = 0; i < (int)sizeof(chain); i++) {
        chain[i] = (uint8_t)(200 - i);
    }
    rd__tex_set_levels(a, chain, 3, false);
    rd__tex_set_levels(b, chain, 2, true); /* reductions of its base */
    const uint64_t tex1 =
        (2ull << 2) | (1ull << 5) | (5ull << 6) | (1ull << 19) | ((uint64_t)(-100 & 0xFFF) << 32);
    rd_begin_frame();
    RdTarget tt = rd_temp_target(64, 32, 1, 0);
    rd_select_list(7);
    rd_set_target(tt, tt, 64, 32, 0);
    rd_sampler_tex1(tex1);
    rd_texture(a, RD_TEXFN_DECAL, RD_TCC_RGB);
    draw(1);
    rd_texture(b, RD_TEXFN_MODULATE, RD_TCC_RGBA);
    rd_texture(rd_target_texture(tt, RD_VIEW_RGB24_TA0), RD_TEXFN_MODULATE, RD_TCC_RGBA);
    draw(2);
    rd_aa1(1); /* PRIM.AA1 on */
    draw(3);
    rd_aa1(0);
    draw(4);
    rd_end_frame(0);
    const RdFrame *f = rd__last_frame();
    char path[1024];
    snprintf(path, sizeof(path), "%s/rd_state_test.rddump", dir);
    CHECK(rd__dump_frame(f, path), "dump written");
    {
        /* the memory dump (rd_dump_frame_mem: the automatic dumps' worker
           writes the bytes, issues 123 and 179) is the file's bytes */
        void *mem = NULL, *none = NULL;
        size_t memLen = 0, noneLen = 0;
        FILE *df = fopen(path, "rb");
        long fileLen = 0;
        uint8_t *fileBytes = NULL;

        if (df) {
            fseek(df, 0, SEEK_END);
            fileLen = ftell(df);
            fseek(df, 0, SEEK_SET);
            fileBytes = malloc((size_t)fileLen + 1);
            CHECK(fileBytes && fread(fileBytes, 1, (size_t)fileLen, df) == (size_t)fileLen,
                  "dump file read");
            fclose(df);
        }
        CHECK(rd_dump_frame_mem(&mem, &memLen), "memory dump made");
        CHECK(fileBytes && mem && memLen == (size_t)fileLen && memcmp(mem, fileBytes, memLen) == 0,
              "memory dump equals the file's bytes (%zu, %ld)", memLen, fileLen);
        CHECK(rd_dump_retained_frame_mem(f->number, &none, &noneLen, NULL) && noneLen == memLen &&
                  memcmp(none, mem, memLen) == 0,
              "the retained frame's memory dump is the same");
        CHECK(!rd_dump_retained_frame_mem(f->number + 7u, &none, &noneLen, NULL),
              "a frame the ring does not hold is not dumped");
        {
            /* the reads-only mode (rd_dump.c dumpFrame: the slow-scene
               dump's copy made here, the loss keep's) is the drained
               dump byte for byte.  No host here: the drain and the wait
               for the reads both return at once, so this shows only that
               the mode serialises the frame the same way; that it waits
               for the reads alone, beside a render thread still running a
               picture, is rd_dump_reads_test.c's */
            void *reads = NULL;
            size_t readsLen = 0;
            uint32_t rn = 0;

            CHECK(rd_dump_retained_frame_mem_reads(f->number, &reads, &readsLen, &rn) &&
                      rn == f->number && readsLen == memLen && memcmp(reads, mem, memLen) == 0,
                  "the reads-only dump is the drained one's bytes (%zu, %zu)", readsLen, memLen);
            CHECK(!rd_dump_retained_frame_mem_reads(f->number + 7u, &reads, &readsLen, NULL),
                  "reads-only: a frame the ring does not hold is not dumped");
            free(reads);
        }
        {
            /* the slow-scene dump's two steps (rd_dump_mem.h): the frame
               measured with nothing copied is the memory dump's size; copied
               into a block of exactly that size it is the memory dump byte
               for byte (no growth: one byte short is refused, nothing
               written past the block, which the sanitizer builds check) */
            size_t want = 0, got = 9;
            uint32_t dn = 9;

            CHECK(rd_dump_retained_frame_bytes(f->number, &want) && want == memLen,
                  "the measured bytes are the memory dump's (%zu, %zu)", want, memLen);
            uint8_t *blk = want ? malloc(want) : NULL;
            uint8_t *shortBlk = want > 1 ? malloc(want - 1) : NULL;

            CHECK(blk &&
                      rd_dump_retained_frame_into(f->number, blk, want, &got, &dn) ==
                          RD_DUMP_INTO_OK &&
                      got == memLen && dn == f->number && memcmp(blk, mem, memLen) == 0,
                  "the frame copied into a block of its size is the memory dump (%zu)", got);
            CHECK(shortBlk &&
                      rd_dump_retained_frame_into(f->number, shortBlk, want - 1, &got, &dn) ==
                          RD_DUMP_INTO_SMALL &&
                      got == 0 && dn == 0,
                  "a block one byte short: refused, no dump");
            CHECK(blk &&
                      rd_dump_retained_frame_into(f->number + 7u, blk, want, &got, &dn) ==
                          RD_DUMP_INTO_GONE &&
                      got == 0 && dn == 0,
                  "a frame the ring does not hold is not copied");
            CHECK(!rd_dump_retained_frame_bytes(f->number + 7u, &got) && got == 0,
                  "a frame the ring does not hold is not measured");
            free(blk);
            free(shortBlk);
        }
        testLossKeepCopy(f, mem, memLen);
        free(mem);
        free(none);
        free(fileBytes);
    }
    RdFrame g;
    if (!rd__load_frame(path, &g)) {
        CHECK(0, "dump loaded");
        return;
    }
    CHECK(g.number == f->number && g.payloadSize == f->payloadSize &&
              memcmp(g.payload, f->payload, f->payloadSize) == 0,
          "payload round trip");
    int texSeen = 0;
    for (int l = 0; l < RD_LIST_COUNT; l++) {
        CHECK(g.lists[l].count == f->lists[l].count, "list %d count", l);
        for (uint32_t i = 0; i < g.lists[l].count && i < f->lists[l].count; i++) {
            const RdCmd *x = &f->lists[l].cmds[i], *y = &g.lists[l].cmds[i];
            if (x->type == RDC_TEXTURE) {
                RdTexRec *tx = rd__tex_rec(x->u[0]), *ty = rd__tex_rec(y->u[0]);
                CHECK(tx && ty && x->u[0] != y->u[0] && tx->w == ty->w && tx->h == ty->h &&
                          tx->src == ty->src && tx->kind == ty->kind,
                      "texture remapped to an equal copy");
                if (tx && ty && tx->kind == RD_TEXKIND_IMAGE) {
                    CHECK(memcmp(tx->pixels, ty->pixels, (size_t)tx->w * tx->h * 4) == 0 &&
                              tx->bakedTexa == ty->bakedTexa,
                          "texture pixels round trip");
                    CHECK(tx->gsReduced == ty->gsReduced, "GS levels round trip: reduced %u, %u",
                          tx->gsReduced, ty->gsReduced);
                    CHECK(tx->gsLevels == ty->gsLevels &&
                              (tx->gsLevels < 2 ||
                               (ty->gsChain &&
                                memcmp(tx->gsChain, ty->gsChain,
                                       rd__gs_chain_bytes(tx->w, tx->h, tx->gsLevels)) == 0)),
                          "GS levels round trip (%u, %u)", tx->gsLevels, ty->gsLevels);
                }
                texSeen++;
            } else if (x->type == RDC_TARGET) {
                RdTargetRec *a1 = rd__target_rec(y->u[0]);
                CHECK(y->u[0] != x->u[0] && y->u[1] == y->u[0] && a1 && a1->w == 64 &&
                          a1->h == 32 && a1->withDepth,
                      "temp target recreated and remapped");
            } else {
                CHECK(memcmp(x, y, sizeof(*x)) == 0, "command %d/%u round trip", l, i);
            }
        }
    }
    CHECK(texSeen == 3, "three texture binds compared, got %d", texSeen);
    CHECK(rd__tex_rec(a.id) && rd__tex_rec(a.id)->gsLevels == 3, "a has its 3 GS levels");
    {
        /* TEX1's mipmap fields: in the FILTER command and the state of every draw after it */
        const uint32_t want = rd_tex1_lod(tex1);
        CHECK(RD_TEX1_MMIN(want) == 5 && RD_TEX1_MXL(want) == 2 && RD_TEX1_LCM(want) == 0 &&
                  RD_TEX1_L(want) == 1 && RD_TEX1_K(want) == -100,
              "rd_tex1_lod packs MMIN 5 MXL 2 L 1 K -100 (%#x)", want);
        Seen sl;
        walk(&g, &sl);
        const RdStateBlock *s1 = stateFor(&sl, 1);
        CHECK(s1 && s1->tex1Lod == want && g.endState.tex1Lod == want,
              "tex1Lod at draw 1 and at the end after the round trip");
    }
    /* PRIM.AA1: the bit at each draw after the round trip */
    Seen seen;
    walk(&g, &seen);
    const RdStateBlock *s2 = stateFor(&seen, 2), *s3 = stateFor(&seen, 3), *s4 = stateFor(&seen, 4);
    CHECK(s2 && s3 && s4 && s2->aa1 == 0 && s3->aa1 == 1 && s4->aa1 == 0,
          "AA1 off, on, off at draws 2, 3, 4 after the round trip");
    CHECK(g.endState.aa1 == f->endState.aa1 && g.startState.aa1 == f->startState.aa1,
          "state blocks' aa1 round trip");
    rd__frame_free(&g);

    /* a version 3 dump: the same file with the version and state size of
       version 3 and the state blocks without their trailing aa1, read with
       AA1 off (every command but the two RDC_AA1, which version 3 lacks,
       left in place: the loader takes the commands as they are) */
    FILE *fp = fopen(path, "rb");
    long size = 0;
    uint8_t *buf = NULL;
    if (fp && fseek(fp, 0, SEEK_END) == 0 && (size = ftell(fp)) > 0 &&
        fseek(fp, 0, SEEK_SET) == 0) {
        buf = malloc((size_t)size);
        if (buf && fread(buf, 1, (size_t)size, fp) != (size_t)size) {
            free(buf);
            buf = NULL;
        }
    }
    if (fp) {
        fclose(fp);
    }
    CHECK(buf != NULL, "dump read back");
    if (buf) {
        const size_t st0 = 8 + 4 * 4 + 5 * 4 + sizeof(RdCamera);
        const size_t sb8 = RD_STATE_BLOCK_V8_SIZE;
        dumpTo8(buf, &size);
        uint32_t v3 = 3, sz3 = RD_STATE_BLOCK_V3_SIZE;
        memcpy(buf + 8, &v3, 4);
        memcpy(buf + 16, &sz3, 4);
        /* the end state's aa1, then the start state's */
        cutBytes(buf, &size, st0 + 2 * sb8 - 4, 4);
        cutBytes(buf, &size, st0 + sb8 - 4, 4);
        char path3[1100];
        snprintf(path3, sizeof(path3), "%s/rd_state_test_v3.rddump", dir);
        fp = fopen(path3, "wb");
        CHECK(fp && fwrite(buf, 1, (size_t)size, fp) == (size_t)size, "v3 dump written");
        if (fp) {
            fclose(fp);
        }
        free(buf);
        RdFrame h;
        if (rd__load_frame(path3, &h)) {
            CHECK(h.startState.aa1 == 0 && h.endState.aa1 == 0 &&
                      memcmp(&h.startState, &f->startState, RD_STATE_BLOCK_V3_SIZE) == 0 &&
                      h.payloadSize == f->payloadSize,
                  "version 3 dump: the state blocks without aa1, AA1 off");
            rd__frame_free(&h);
        } else {
            CHECK(0, "version 3 dump loaded");
        }
        remove(path3);
    }
    testDumpOldTemps(f, path, dir, 5u, RD_TARGET_FEED_HELD);
    testDumpOldTemps(f, path, dir, 7u, RD_TARGET_DISPLAY_HELD);
    testDumpOldTemps(f, path, dir, 12u, RD_TARGET_WORK3_HELD);
    remove(path);
}

/* the whole file at path in a malloc block (NULL when unreadable) */
static uint8_t *slurp(const char *path, long *size)
{
    FILE *fp = fopen(path, "rb");
    uint8_t *buf = NULL;

    if (fp && fseek(fp, 0, SEEK_END) == 0 && (*size = ftell(fp)) > 0 &&
        fseek(fp, 0, SEEK_SET) == 0) {
        buf = malloc((size_t)*size);
        if (buf && fread(buf, 1, (size_t)*size, fp) != (size_t)*size) {
            free(buf);
            buf = NULL;
        }
    }
    if (fp) {
        fclose(fp);
    }
    return buf;
}

static int spit(const char *path, const uint8_t *buf, long size)
{
    FILE *fp = fopen(path, "wb");
    const int ok = fp && fwrite(buf, 1, (size_t)size, fp) == (size_t)size;

    if (fp) {
        fclose(fp);
    }
    return ok;
}

/* The blocks: a block rd_block_target made is marked
 * (RdTargetRec.block), a plain temporary target is not, and the mark goes
 * through a dump in the keep word's bit 1 with keepAcross unchanged, so a
 * replay scales the same targets the game did (the scene's scale; their GS
 * size with --water-ps2) */
static void testDumpBlock(const char *dir)
{
    rd_begin_frame();
    const RdTarget blk = rd_block_target(0x2800u, 256u, 256u, 1);
    const RdTarget tmp = rd_temp_target(256, 256, 1, 0);
    const RdTargetRec *rb = rd__target_rec(blk.id), *rt = rd__target_rec(tmp.id);
    CHECK(rb && rt && rb->block == 1 && rt->block == 0 && rb->withDepth == 1,
          "block: rd_block_target marks its target, rd_temp_target does not");
    CHECK(rd_block_target(0x2800u, 256u, 256u, 1).id == blk.id,
          "block: the same block for the rest of the frame");
    rd_select_list(4);
    rd_set_target(blk, blk, 256, 256, 0);
    draw(1);
    rd_set_target(tmp, tmp, 256, 256, 0);
    draw(2);
    rd_end_frame(0);
    char path[1100];
    snprintf(path, sizeof(path), "%s/rd_state_test_block.rddump", dir);
    CHECK(rd__dump_frame(rd__last_frame(), path), "block: dump written");
    RdFrame g;
    if (!rd__load_frame(path, &g)) {
        CHECK(0, "block: dump loaded");
        return;
    }
    int seen = 0;
    for (uint32_t i = 0; i < g.lists[4].count; i++) {
        const RdCmd *c = &g.lists[4].cmds[i];
        if (c->type != RDC_TARGET) {
            continue;
        }
        const RdTargetRec *t = rd__target_rec(c->u[0]);
        CHECK(t && t->block == (seen == 0) && t->keepAcross == 0 && t->withDepth == 1 &&
                  t->w == 256u && t->h == 256u,
              "block: target %d of the loaded dump %s", seen,
              seen == 0 ? "is a block" : "is not a block");
        seen++;
    }
    CHECK(seen == 2, "block: two targets bound in the loaded list (%d)", seen);
    CHECK(!g.hasTickCams, "block: a tick's frame loads without the ticks' cameras");
    rd__frame_free(&g);
    /* version 14: a blended frame's ticks' cameras round-trip (rd_interp.c
       sets them on its copy; F12's blended present's frame) */
    static RdFrame b; /* a shallow copy: its lists and payload stay the frame's */
    b = *rd__last_frame();
    b.hasTickCams = 1;
    for (int k = 0; k < 2; k++) {
        for (int j = 0; j < 16; j++) {
            b.tickCams[k][j] = (float)(k * 16 + j) * 0.25f - 3.0f;
        }
    }
    CHECK(rd__dump_frame(&b, path), "tick cameras: dump written");
    if (rd__load_frame(path, &g)) {
        CHECK(g.hasTickCams == 1 && memcmp(g.tickCams, b.tickCams, sizeof(b.tickCams)) == 0,
              "tick cameras: hasTickCams %u, the matrices %s", g.hasTickCams,
              memcmp(g.tickCams, b.tickCams, sizeof(b.tickCams)) == 0 ? "the same" : "differ");
        rd__frame_free(&g);
    } else {
        CHECK(0, "tick cameras: dump loaded");
    }
    remove(path);
}

/* Dump version 15: a prelit mesh made with the EE's facing table
 * (RdVuMeshDesc.facing: the region rule's side bands' only facing for a
 * stream without normals) keeps its FLIP marks through a dump; the same
 * file with its version word 14 loads the mesh without them (the section
 * after the ticks' cameras is not read), as an older dump's prelit meshes */
static void testDumpFacing(const char *dir)
{
    static float qw[1 + 5 * 3][4];
    memset(qw, 0, sizeof(qw));
    const uint32_t tag = 0x8005u;
    memcpy(&qw[0][0], &tag, 4);
    for (int k = 0; k < 5; k++) {
        qw[1 + k * 3][0] = (float)(k / 2);
        qw[1 + k * 3][1] = (float)(k & 1);
        qw[1 + k * 3][3] = 1.0f;
        qw[1 + k * 3 + 1][2] = 1.0f;
        qw[1 + k * 3 + 1][3] = k == 0 ? 0.0f : 1.0f; /* strip flag */
        qw[1 + k * 3 + 2][3] = 127.0f;
    }
    const uint8_t bits = 0x18u; /* kicks 3 and 4 wind against their normals */
    const RdVuBatchDesc bd = {0, 0, 0};
    RdVuMeshDesc md;
    memset(&md, 0, sizeof(md));
    md.qw = (const float (*)[4])qw;
    md.qwCount = 1 + 5 * 3;
    md.qwPerVertex = RD_VU_QW_PRELIT;
    md.batchCount = 1;
    md.batches = &bd;
    md.materialCount = 1;
    md.facing = &bits;
    md.facingCount = 5;
    const RdMesh m = rd_create_vu_mesh(&md);
    const RdMeshRec *mr = rd__mesh_rec(m.id);
    CHECK(mr && mr->facingFrom == RD_MESH_FACING_TABLE &&
              (rd__mesh_kick_mark(mr, 3) & ICO_VU_MARK_FLIP) != 0u &&
              (rd__mesh_kick_mark(mr, 2) & ICO_VU_MARK_FLIP) == 0u,
          "facing: the mesh takes the EE's table");
    RdVuDraw d;
    memset(&d, 0, sizeof(d));
    d.prog = RD_PROG_PRELIT;
    d.code = 32;
    RdXform xf;
    rd_begin_frame();
    rd_select_list(0);
    rd_draw_vu_mesh(m, &d, RD_KEY(&xf, 0, 0));
    rd_end_frame(0);
    char path[1100];
    snprintf(path, sizeof(path), "%s/rd_state_test_facing.rddump", dir);
    CHECK(rd__dump_frame(rd__last_frame(), path), "facing: dump written");
    for (int pass = 0; pass < 2; pass++) {
        if (pass == 1) {
            /* the same file as version 14 */
            long size = 0;
            uint8_t *buf = slurp(path, &size);
            const uint32_t v14 = 14u;
            if (!buf || size < 12) {
                CHECK(0, "facing: dump read back");
                free(buf);
                break;
            }
            memcpy(buf + 8, &v14, 4);
            CHECK(spit(path, buf, size), "facing: version 14 written");
            free(buf);
        }
        RdFrame g;
        if (!rd__load_frame(path, &g)) {
            CHECK(0, "facing: dump loaded (version %u)", pass ? 14u : RD_DUMP_VERSION);
            continue;
        }
        const RdMeshRec *lr = NULL;
        for (uint32_t i = 0; i < g.lists[0].count && !lr; i++) {
            if (g.lists[0].cmds[i].type == RDC_MESH) {
                lr = rd__mesh_rec(g.lists[0].cmds[i].u[0]);
            }
        }
        if (pass == 0) {
            CHECK(lr && lr->facingFrom == RD_MESH_FACING_TABLE &&
                      (rd__mesh_kick_mark(lr, 3) & ICO_VU_MARK_FLIP) != 0u &&
                      (rd__mesh_kick_mark(lr, 4) & ICO_VU_MARK_FLIP) != 0u &&
                      (rd__mesh_kick_mark(lr, 2) & ICO_VU_MARK_FLIP) == 0u,
                  "facing: the table round-trips (from %d)", lr ? (int)lr->facingFrom : -1);
        } else {
            CHECK(lr && lr->facingFrom == RD_MESH_FACING_NONE &&
                      (rd__mesh_kick_mark(lr, 3) & ICO_VU_MARK_FLIP) == 0u,
                  "facing: a version 14 dump's prelit mesh has no facing (from %d)",
                  lr ? (int)lr->facingFrom : -1);
        }
        rd__frame_free(&g);
    }
    remove(path);
    rd_destroy_vu_mesh(m);
}

/* Dump version 10: the native frame after gsH (aspect, wExact, cullW) round
 * trips; rd__dump_peek reads it without a load; a version 9 dump (the same
 * file less the three fields and with the version word 9) loads and peeks as
 * the 4:3 frame (aspect 4/3, wExact 512, cullW 512) and leaves its content
 * alone; a header the renderer cannot size (an aspect under 4:3, a visible
 * width past the native one, a cull width that is not the frame's) is
 * refused.  Version 12's region slug after them: "pal" in this run and in a
 * version 11 dump, the slug of the disc selected for a frame dumped
 * on the Japanese or the Korean disc ("jpn", "kor"), a slug that is no row
 * refused. */
static void testDumpV10(const char *dir)
{
    CHECK(RD_DUMP_VERSION >= 10u, "the dump version is 10 or later (%u)", RD_DUMP_VERSION);
    RdFrameHead h;
    memset(&h, 0, sizeof(h));
    h.gsW = 1376; /* 32:9: 16 * ceil(32 * k), k = 32/9 * 3/4 */
    h.gsH = 448;
    h.aspect = 32.0f / 9.0f;
    h.wExact = 512.0f * (32.0f / 9.0f * 0.75f);
    rd_begin_frame();
    rd_frame_head(&h);
    rd_select_list(7);
    draw(1);
    rd_end_frame(0);
    const RdFrame *f = rd__last_frame();
    CHECK(f->aspect == h.aspect && f->wExact == h.wExact && f->cullW == 1376u,
          "rd_frame_head sets the frame's native fields (%g, %g, %u)", (double)f->aspect,
          (double)f->wExact, f->cullW);
    char path[1100];
    snprintf(path, sizeof(path), "%s/rd_state_test_v10.rddump", dir);
    CHECK(rd__dump_frame(f, path), "v10 dump written");
    RdDumpInfo info;
    CHECK(rd__dump_peek(path, &info) && info.version == RD_DUMP_VERSION && info.gsW == 512u &&
              info.gsH == 512u && info.aspect == h.aspect && info.wExact == h.wExact &&
              info.cullW == 1376u,
          "v10 header peeked");
    RdFrame g;
    if (rd__load_frame(path, &g)) {
        CHECK(g.gsW == 512u && g.aspect == h.aspect && g.wExact == h.wExact && g.cullW == 1376u &&
                  g.number == f->number && g.lists[7].count == f->lists[7].count,
              "v10 dump round trip (%u, %g, %g, %u)", g.gsW, (double)g.aspect, (double)g.wExact,
              g.cullW);
        rd__frame_free(&g);
    } else {
        CHECK(0, "v10 dump loaded");
    }
    long size = 0;
    uint8_t *buf = slurp(path, &size);
    CHECK(buf != NULL, "v10 dump read back");
    if (buf) {
        /* the same frame as version 9 */
        const long size10 = size;
        char path9[1100];
        snprintf(path9, sizeof(path9), "%s/rd_state_test_v9.rddump", dir);
        uint8_t *b9 = malloc((size_t)size);
        memcpy(b9, buf, (size_t)size);
        cutBytes(b9, &size, V10_FIELDS_AT, 12 + RD_DUMP_REGION_BYTES);
        const uint32_t v9 = 9;
        memcpy(b9 + 8, &v9, 4);
        CHECK(size == size10 - 12 - RD_DUMP_REGION_BYTES && spit(path9, b9, size),
              "v9 dump written");
        CHECK(rd__dump_peek(path9, &info) && info.version == 9u && info.aspect == 4.0f / 3.0f &&
                  info.wExact == 512.0f && info.cullW == 512u,
              "v9 header peeked as the 4:3 frame");
        if (rd__load_frame(path9, &g)) {
            CHECK(g.aspect == 4.0f / 3.0f && g.wExact == 512.0f && g.cullW == 512u &&
                      g.number == f->number && g.lists[7].count == f->lists[7].count &&
                      g.payloadSize == f->payloadSize,
                  "v9 dump loads with the 4:3 defaults (%g, %g, %u)", (double)g.aspect,
                  (double)g.wExact, g.cullW);
            rd__frame_free(&g);
        } else {
            CHECK(0, "v9 dump loaded");
        }
        remove(path9);
        free(b9);
        /* version 12: the region after cullW; this run's is the European
           disc's, a version 11 dump (the same less the slug) is "pal", a
           frame drawn on the Japanese or Korean disc says so, and a slug that
           is no row is refused */
        CHECK(rd__dump_peek(path, &info) && strcmp(info.region, "pal") == 0 &&
                  memcmp(buf + V12_REGION_AT, "pal\0\0\0\0\0", RD_DUMP_REGION_BYTES) == 0,
              "v12 region peeked (%s)", info.region);
        {
            char path11[1100], pathJ[1100];
            long size11 = size10;
            uint8_t *b11 = malloc((size_t)size10);
            memcpy(b11, buf, (size_t)size10);
            cutBytes(b11, &size11, V12_REGION_AT, RD_DUMP_REGION_BYTES);
            const uint32_t v11 = 11;
            memcpy(b11 + 8, &v11, 4);
            snprintf(path11, sizeof(path11), "%s/rd_state_test_v11.rddump", dir);
            CHECK(spit(path11, b11, size11) && rd__dump_peek(path11, &info) &&
                      info.version == 11u && strcmp(info.region, "pal") == 0 && info.cullW == 1376u,
                  "v11 dump peeks as the European disc's (%s)", info.region);
            if (rd__load_frame(path11, &g)) {
                CHECK(g.cullW == 1376u && g.lists[7].count == f->lists[7].count, "v11 dump loads");
                rd__frame_free(&g);
            } else {
                CHECK(0, "v11 dump loaded");
            }
            remove(path11);
            free(b11);
            /* a frame drawn on each other disc says so (jpn, kor); each file
               is then refused with its slug rewritten */
            for (int ri = 1; ri < ico_region_count(); ri++) {
                const char *slug = ico_region_at(ri)->slug;
                CHECK(ico_region_select(slug) == 0, "region %s selected", slug);
                snprintf(pathJ, sizeof(pathJ), "%s/rd_state_test_%s.rddump", dir, slug);
                CHECK(rd__dump_frame(f, pathJ) && rd__dump_peek(pathJ, &info) &&
                          strcmp(info.region, slug) == 0,
                      "a frame dumped on the %s disc peeks as %s (%s)", slug, slug, info.region);
                if (rd__load_frame(pathJ, &g)) {
                    CHECK(g.cullW == 1376u, "the %s dump loads", slug);
                    rd__frame_free(&g);
                } else {
                    CHECK(0, "the %s dump loaded", slug);
                }
                ico_region_select("pal");
                long sizeJ = 0;
                uint8_t *bj = slurp(pathJ, &sizeJ);
                if (bj) {
                    memcpy(bj + V12_REGION_AT, "xx\0\0\0\0\0\0", RD_DUMP_REGION_BYTES);
                    CHECK(spit(pathJ, bj, sizeJ) && !rd__dump_peek(pathJ, &info) &&
                              !rd__load_frame(pathJ, &g),
                          "a region that is no row is refused (%s's file)", slug);
                    free(bj);
                } else {
                    CHECK(0, "%s dump read back", slug);
                }
                remove(pathJ);
            }
        }
        /* refused: an aspect under 4:3, a cull width other than gsW, a
           visible width past the native one */
        const float lowAspect = 1.0f, wide = 2000.0f;
        const uint32_t badCull = 1136;
        char pathBad[1100];
        snprintf(pathBad, sizeof(pathBad), "%s/rd_state_test_bad.rddump", dir);
        for (int k = 0; k < 3; k++) {
            uint8_t *bb = malloc((size_t)size10);
            memcpy(bb, buf, (size_t)size10);
            memcpy(bb + V10_FIELDS_AT +
                       (k == 0   ? 0
                        : k == 1 ? 8
                                 : 4),
                   k == 0   ? (const void *)&lowAspect
                   : k == 1 ? (const void *)&badCull
                            : (const void *)&wide,
                   4);
            CHECK(spit(pathBad, bb, size10), "bad v10 dump %d written", k);
            CHECK(!rd__dump_peek(pathBad, &info) && !rd__load_frame(pathBad, &g),
                  "bad v10 header %d refused", k);
            free(bb);
        }
        remove(pathBad);
        free(buf);
    }
    remove(path);
}

/* A version 11 dump's sheets (rd_dump.c sheetFromHalo): written now, at 1x
 * the coverage alone (w x h), at 2x w x 2h with the coverage over
 * rd_sheet_rim's rim, bakedTexa bits 16..23 clear, and they load back the
 * same.  The same dump rewritten by hand as one with a halo made on the CPU
 * (each sheet w x 2h, its coverage over a halo, bits 16..23 a gain of 74)
 * loads as the image made again from the coverage: 1x the coverage alone,
 * 2x the coverage over rd_sheet_rim's rim (the dumped halo dropped), the
 * scale and the style kept. */
static void testDumpSheetV11(const char *dir)
{
    enum { W = 48, H = 20 };

    static uint8_t cov[W * H], img[W * H * 2];
    memset(cov, 0, sizeof(cov));
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            const int a = x >= 3 && x < 18 && y >= 2 && y < 8;
            const int b = x >= 25 && x < 44 && y >= 2 && y < 8;
            const int c = x >= 3 && x < 30 && y >= 13 && y < 18;
            if (a || b || c) {
                cov[y * W + x] = (uint8_t)(((x * 37 + y * 11) & 0xFF) | 0x40);
            }
        }
    }
    static uint8_t rim2[W * H];
    memset(rim2, 0, sizeof(rim2));
    rd_sheet_rim(cov, W, H, 2, 0, 0, W, H, rim2);
    memcpy(img, cov, sizeof(cov));
    memcpy(img + sizeof(cov), rim2, sizeof(rim2));
    RdTex sh[2];
    for (int k = 0; k < 2; k++) {
        const RdSheetStyle st = {1, 24, 0xFF, 1, 0, (uint8_t)(k + 1)};
        sh[k] = rd_create_texture_sheet(W, k ? 2 * H : H, img, &st, k ? "sheet 2x" : "sheet 1x");
    }
    rd_begin_frame();
    rd_select_list(7);
    for (int k = 0; k < 2; k++) {
        rd_texture(sh[k], RD_TEXFN_MODULATE, RD_TCC_RGBA);
        draw((uint32_t)k + 1u);
    }
    rd_end_frame(0);
    const RdFrame *f = rd__last_frame();
    char path[1100], pathHalo[1100];
    snprintf(path, sizeof(path), "%s/rd_state_test_sheet.rddump", dir);
    snprintf(pathHalo, sizeof(pathHalo), "%s/rd_state_test_sheet_halo.rddump", dir);
    CHECK(rd__dump_frame(f, path), "sheet dump written");
    long size = 0;
    uint8_t *buf = slurp(path, &size);
    /* the rewritten dump: at most one more W x H block per sheet */
    uint8_t *out = buf ? malloc((size_t)size + 2u * sizeof(cov)) : NULL;
    if (!buf || !out) {
        CHECK(0, "sheet dump read back");
        free(buf);
        free(out);
        remove(path);
        return;
    }
    /* the texture records: after the header (with the version 10 frame
       fields), the two state blocks, the lists and the payload */
    size_t o =
        V12_REGION_AT + RD_DUMP_REGION_BYTES + 3 * 4 + sizeof(RdCamera) + 2 * sizeof(RdStateBlock);
    for (int l = 0; l < RD_LIST_COUNT; l++) {
        o += 4 + (size_t)rd32(buf + o) * sizeof(RdCmd);
    }
    o += 4 + rd32(buf + o);
    const uint32_t nt = rd32(buf + o);
    o += 4;
    memcpy(out, buf, o);
    size_t q = o;
    int sheets = 0, clear = 1;
    for (uint32_t i = 0; i < nt; i++) {
        const uint32_t kind = rd32(buf + o + 4), w = rd32(buf + o + 16), h = rd32(buf + o + 20);
        const uint32_t texa = rd32(buf + o + 12), view = rd32(buf + o + 28);
        const uint8_t fmt = (uint8_t)(view & 0xFFu);
        size_t body = 0;
        if (kind == RD_TEXKIND_IMAGE) {
            body = (size_t)w * h * rd__texel_bytes(fmt);
            const uint32_t nl = rd32(buf + o + 32 + body);
            body += 4 + (nl > 1 ? rd__gs_chain_bytes(w, h, nl) : 0);
        }
        const int up = (int)((texa >> 8) & 0xFFu);
        if (kind == RD_TEXKIND_IMAGE && fmt == RD_TEXEL_SHEET && w == W &&
            h == (up ? 2u * H : (uint32_t)H)) {
            clear &= (texa >> 16) == 0u;
            /* the record as a halo dump has it: w x 2h, a gain, the
               coverage over a halo the load drops */
            const uint32_t texaHalo = (texa & 0xFFFFu) | 74u << 16, h2 = 2u * H;
            memcpy(out + q, buf + o, 32);
            memcpy(out + q + 12, &texaHalo, 4);
            memcpy(out + q + 20, &h2, 4);
            memcpy(out + q + 32, cov, sizeof(cov));
            memset(out + q + 32 + sizeof(cov), 0x55, sizeof(cov));
            memcpy(out + q + 32 + 2 * sizeof(cov), buf + o + 32 + (size_t)w * h, 4); /* 1 level */
            q += 32 + 2 * sizeof(cov) + 4;
            sheets++;
        } else {
            memcpy(out + q, buf + o, 32 + body);
            q += 32 + body;
        }
        o += 32 + body;
    }
    memcpy(out + q, buf + o, (size_t)size - o);
    q += (size_t)size - o;
    CHECK(sheets == 2 && clear, "v11 sheets written with bakedTexa bits 16..23 clear (%d sheets)",
          sheets);
    CHECK(spit(pathHalo, out, (long)q), "v11 halo sheet dump written");
    free(buf);
    free(out);
    for (int pass = 0; pass < 2; pass++) {
        const char *pp = pass ? pathHalo : path;
        RdFrame g;
        if (!rd__load_frame(pp, &g)) {
            CHECK(0, "v11 sheet dump %d loaded", pass);
            continue;
        }
        int seen = 0;
        for (uint32_t i = 0; i < g.lists[7].count; i++) {
            const RdCmd *c = &g.lists[7].cmds[i];
            const RdTexRec *t = c->type == RDC_TEXTURE ? rd__tex_rec(c->u[0]) : NULL;
            if (!t || t->format != RD_TEXEL_SHEET || !t->pixels) {
                continue;
            }
            const uint32_t s = t->sheetScale;
            const uint32_t hh = s > 1 ? 2u * H : (uint32_t)H;
            const int top = t->h == hh && memcmp(t->pixels, cov, sizeof(cov)) == 0;
            const int rim =
                s == 1 || (t->h == hh && memcmp(t->pixels + sizeof(cov), rim2, sizeof(rim2)) == 0);
            CHECK(t->w == W && t->h == hh && (s == 1 || s == 2) && t->sheet[0] == 64 &&
                      t->sheet[1] == 24 && t->sheet[2] == 0xFF && t->sheet[3] == 1 && top && rim,
                  "%s v11 sheet at %ux: %ux%u, coverage %s, rim %s rd_sheet_rim's",
                  pass ? "halo" : "plain", s, t->w, t->h, top ? "kept" : "changed",
                  rim ? "is" : "is not");
            seen |= 1 << (s - 1);
        }
        CHECK(seen == 3, "v11 sheets at 1x and 2x loaded (%d, pass %d)", seen, pass);
        rd__frame_free(&g);
    }
    remove(path);
    remove(pathHalo);
    for (int k = 0; k < 2; k++) {
        rd_destroy_texture(sh[k]);
    }
}

static void testAa1Plans(void)
{
    RdStateBlock s;
    RdDrawPass dp[2], base[2];
    rd__reset_state_block(&s);
    s.ds.test = rd_test_from_gs(RD_TEST_Z_GEQUAL);
    s.ds.zwrite = RD_ZWRITE_ON;
    s.ds.abe = 0;
    s.ds.blend = RD_BLEND_CS_AS_ADD_CD; /* the storm: mode 5 under PRIM ABE 0 */
    s.aa1 = 1;
    int n = rd__plan_screen_draw_ex(&s, RD_PRIM_LINES, 1, RD_SPACE_WORLD, RHI_FMT_RGBA8_UNORM,
                                    RHI_FMT_D32F_S8, dp);
    CHECK(n == 1 && dp[0].key.gs.aa1 == 1 && dp[0].key.gs.prim == RD_PRIM_TRIANGLES &&
              dp[0].key.vs == RD_VS_SPRITE_AA1_WORLD && dp[0].key.fs == RD_FS_SPRITE_AA1 &&
              dp[0].key.gs.zwrite == RD_ZWRITE_OFF &&
              rd__blend_path(dp[0].key.gs.blend) == RD_BP_PREMUL_ADD &&
              (dp[0].flags & ICO_DF_AA1_FULL) && (dp[0].flags & ICO_DF_PREMUL),
          "AA1 line with ABE 0: AA1 shaders, triangles, mode 5 blended, no Z write");
    s.ds.abe = 1;
    s.ds.blend = RD_BLEND_LERP_AS;
    n = rd__plan_screen_draw_ex(&s, RD_PRIM_TRIANGLES, 1, RD_SPACE_WORLD, RHI_FMT_RGBA8_UNORM,
                                RHI_FMT_D32F_S8, dp);
    CHECK(n == 1 && dp[0].key.gs.aa1 == 1 && dp[0].key.gs.zwrite == RD_ZWRITE_ON &&
              !(dp[0].flags & ICO_DF_AA1_FULL),
          "AA1 triangles with ABE 1: Z written (the interior), As kept");
    /* aa1 0: the plan rd__plan_screen_draw makes, whatever the state's bit */
    n = rd__plan_screen_draw_ex(&s, RD_PRIM_TRIANGLES, 0, RD_SPACE_WORLD, RHI_FMT_RGBA8_UNORM,
                                RHI_FMT_D32F_S8, dp);
    s.aa1 = 0;
    const int nb = rd__plan_screen_draw(&s, RD_PRIM_TRIANGLES, RD_SPACE_WORLD, RHI_FMT_RGBA8_UNORM,
                                        RHI_FMT_D32F_S8, base);
    CHECK(n == nb && memcmp(&dp[0], &base[0], sizeof(dp[0])) == 0 && dp[0].key.gs.aa1 == 0,
          "aa1 0 plans as before AA1");
}

/* the VU keys of a set by kind: the program entries' (the fallback's,
 * RD_VS_VU_PRELIT .. RD_VS_VU_PARTICLE), vu_main_vs's, vu_particle_main_vs's,
 * the pre-pass's and the record stages' */
typedef struct VuCounts {
    uint32_t entries, main, particleMain, pre, stages;
    uint32_t vuPs; /* the program entries' keys drawn with vu_ps or vu_texa_ps */
} VuCounts;

/* the keys of the light sources with the glow off (rd__glow_source_keys), through every
 * vertex shader but the particles': the light by its two shaders and the depth alone */
enum { SOURCE_KEYS = 3 };

static bool isSourceFs(uint8_t fs)
{
    return fs == RD_FS_VU_SOURCE || fs == RD_FS_VU_SOURCE_LEAN;
}

static VuCounts countVu(const RdPipeKeyInt *keys, uint32_t n)
{
    VuCounts c;
    memset(&c, 0, sizeof(c));
    for (uint32_t i = 0; i < n && i < RD_PIPELINE_REACHABLE_MAX; i++) {
        const uint8_t vs = keys[i].vs;
        c.entries += vs >= RD_VS_VU_PRELIT && vs <= RD_VS_VU_PARTICLE;
        c.vuPs += vs >= RD_VS_VU_PRELIT && vs <= RD_VS_VU_PARTICLE &&
                  (keys[i].fs == RD_FS_VU || keys[i].fs == RD_FS_VU_TEXA);
        c.main += vs == RD_VS_VU_MAIN;
        c.particleMain += vs == RD_VS_VU_PARTICLE_MAIN;
        c.pre += rd__vs_is_vu_pre(vs);
        c.stages += rd__vs_is_vu_stage(vs);
    }
    return c;
}

static uint32_t vuTotal(const VuCounts *c)
{
    return c->entries + c->main + c->particleMain + c->pre + c->stages;
}

/* whether keys[0..n) holds k (the same pipeline: rd__pipe_key_equal) */
static bool keyIn(const RdPipeKeyInt *keys, uint32_t n, const RdPipeKeyInt *k)
{
    for (uint32_t i = 0; i < n && i < RD_PIPELINE_REACHABLE_MAX; i++) {
        if (rd__pipe_key_equal(&keys[i], k)) {
            return true;
        }
    }
    return false;
}

/* PRIM.AA1 under DATE (the puddle's ripples, puddle.c: TEST 0x3F000,
 * ALPHA mode 0, ABE 1, Z write): every primitive is two draws
 * (rd_replay_aa1.inc aa1DatePlan), and their keys are enumerated: the
 * snapshot path's TEST0 and TEST0_SET in the screen set, Z write on (a
 * triangle's own pixels) and off (its fringes), and the stencil path's
 * TEST1 and TEST1_CLR in DATE's set (rd__enumerate_reachable_date, the
 * profile's dateStencil with stand-in shader ids); none of them in DATE's
 * set without dateStencil */
static void testAa1DatePairs(void)
{
    static RdPipeKeyInt keys[RD_PIPELINE_REACHABLE_MAX];
    RdStateBlock s;
    RdDrawPass dp[2];
    rd__reset_state_block(&s);
    s.ds.test = rd_test_from_gs(RD_TEST_RGBONLY_DATE1);
    s.ds.zwrite = RD_ZWRITE_ON;
    s.ds.abe = 1;
    s.ds.blend = RD_BLEND_CS_FIX_ADD_CD;
    s.aa1 = 1;
    const int n = rd__plan_screen_draw_ex(&s, RD_PRIM_TRIANGLES, 1, RD_SPACE_WORLD,
                                          RHI_FMT_RGBA8_UNORM, RHI_FMT_D32F_S8, dp);
    const uint32_t ns = rd__enumerate_reachable_screen(keys, RD_PIPELINE_REACHABLE_MAX);
    static const uint8_t kSnap[2] = {RD_STENCIL_DATE_TEST0, RD_STENCIL_DATE_TEST0_SET};
    static const uint8_t kBit[2] = {RD_STENCIL_DATE_TEST1, RD_STENCIL_DATE_TEST1_CLR};
    int snap = 0, bit = 0, bitOff = 0;
    for (int zw = 0; zw < 2 && n == 1; zw++) {
        for (int m = 0; m < 2; m++) {
            RdPipeKeyInt k = dp[0].key;
            k.gs.zwrite = zw ? RD_ZWRITE_ON : RD_ZWRITE_OFF;
            k.gs.stencil = kSnap[m];
            snap += keyIn(keys, ns, &k);
        }
    }
    const RdProfile keepProfile = g_rd.profile;
    const RhiShader keepSt = g_rd.fs[RD_FS_DATE_STENCIL], keepCl = g_rd.fs[RD_FS_DATE_CLEAR];
    if (g_rd.fs[RD_FS_DATE_STENCIL].id == 0) {
        g_rd.fs[RD_FS_DATE_STENCIL].id = 0x7F000020u; /* stand-ins: never made */
    }
    if (g_rd.fs[RD_FS_DATE_CLEAR].id == 0) {
        g_rd.fs[RD_FS_DATE_CLEAR].id = 0x7F000021u;
    }
    for (int on = 0; on < 2 && n == 1; on++) {
        g_rd.profile.dateStencil = on != 0;
        const uint32_t nd = rd__enumerate_reachable_date(keys, RD_PIPELINE_REACHABLE_MAX, 0);
        RdDrawPass t = dp[0];
        const bool twin = rd__date_stencil_pass(&t);
        for (int zw = 0; zw < 2 && twin; zw++) {
            for (int m = 0; m < 2; m++) {
                RdPipeKeyInt k = t.key;
                k.gs.zwrite = zw ? RD_ZWRITE_ON : RD_ZWRITE_OFF;
                k.gs.stencil = kBit[m];
                if (on) {
                    bit += keyIn(keys, nd, &k);
                } else {
                    bitOff += keyIn(keys, nd, &k);
                }
            }
        }
    }
    g_rd.fs[RD_FS_DATE_STENCIL] = keepSt;
    g_rd.fs[RD_FS_DATE_CLEAR] = keepCl;
    g_rd.profile = keepProfile;
    printf("  aa1 DATE pairs: the ripple's plan %d pass(es); snapshot pairs enumerated %d of 4, "
           "stencil pairs %d of 4 (%d without dateStencil)\n",
           n, snap, bit, bitOff);
    CHECK(n == 1 && (dp[0].flags & ICO_DF_DATE) && (dp[0].flags & ICO_DF_DATM) && snap == 4 &&
              bit == 4 && bitOff == 0,
          "aa1 DATE pairs: %d passes, snapshot pairs %d of 4, stencil pairs %d of 4 (%d without "
          "dateStencil)",
          n, snap, bit, bitOff);
}

/* how many of keys[0..n) are k, field for field */
static uint32_t keyCount(const RdPipeKeyInt *keys, uint32_t n, const RdPipeKeyInt *k)
{
    uint32_t found = 0;
    for (uint32_t i = 0; i < n && i < RD_PIPELINE_REACHABLE_MAX; i++) {
        found += memcmp(&keys[i], k, sizeof(*k)) == 0;
    }
    return found;
}

/* the key a VU draw of vertex shader vs plans under TEST test, Z write zw
 * and blend (-1: ABE off) on SCENE's formats, as rd_replay_vu.c vuDraw
 * makes it (program RD_PROG_PRELIT, vu_ps) */
static RdPipeKeyInt vuKey(uint8_t vs, uint64_t test, int zw, int blend)
{
    RdStateBlock st;
    rd__reset_state_block(&st);
    st.ds.test = rd_test_from_gs(test);
    st.ds.zwrite = zw ? RD_ZWRITE_ON : RD_ZWRITE_OFF;
    st.ds.abe = blend >= 0;
    st.ds.blend = (uint8_t)(blend >= 0 ? blend : 0);
    RdDrawPass dp[2];
    rd__plan_screen_draw(&st, RD_PRIM_TRIANGLES, RD_SPACE_WORLD, RHI_FMT_RGBA8_UNORM,
                         RHI_FMT_D32F_S8, dp);
    RdPipeKeyInt k = dp[0].key;
    k.gs.program = RD_PROG_PRELIT;
    k.vs = vs;
    k.fs = RD_FS_VU;
    return k;
}

/* The five record-stage keys (rd__vu_stage_key) in keys[0..n): each once,
 * points into the three RGBA32_UINT targets through vu_pre_ps, no depth,
 * the masks the draws ask for */
static uint32_t checkStageKeys(const RdPipeKeyInt *keys, uint32_t n, const char *what)
{
    static const struct {
        uint8_t vs, mask;
    } kStages[] = {{RD_VS_VU_TRI_RULE_PRE, 0xF},
                   {RD_VS_VU_TRI_TICK_PRE, 0x1},
                   {RD_VS_VU_TRI_TICK_PRE, 0x2},
                   {RD_VS_VU_TRI_PLANES_PRE, 0xF},
                   {RD_VS_VU_PARTICLE_PRE, 0xF}};

    uint32_t ok = 0;
    for (size_t i = 0; i < sizeof(kStages) / sizeof(kStages[0]); i++) {
        const RdPipeKeyInt k = rd__vu_stage_key(kStages[i].vs, kStages[i].mask);
        const uint32_t found = keyCount(keys, n, &k);
        CHECK(found == 1, "%s: the stage key of %s mask %x enumerated %u times", what,
              rd__vs_name(kStages[i].vs), kStages[i].mask, found);
        CHECK(k.gs.colorMask == kStages[i].mask && k.fs == RD_FS_VU_PRE &&
                  k.gs.prim == RD_PRIM_POINTS && k.colorFmt == RHI_FMT_RGBA32_UINT &&
                  k.depthFmt == RHI_FMT_UNKNOWN && k.gs.blend == RD_BLEND_COUNT &&
                  rd__key_dynamic_bits(&k) == 0u,
              "%s: the stage key of %s", what, rd__vs_name(kStages[i].vs));
        ok += found == 1;
    }
    return ok;
}

/* The VU keys of the start-up set with the vertex pre-pass
 * (rd__set_vu_prepass; docs/port/RENDER.md, "The vertex and triangle
 * pre-passes"): vu_main_vs's (RD_PROG_PRELIT) and vu_particle_main_vs's
 * (RD_PROG_PARTICLE) keys under the VU states and TEST Z ALWAYS, 38 each
 * and vu_main_vs's three of the light sources with the glow off
 * (32 and the 6 of a material TEST's RGB_ONLY half),
 * the ten pre-pass keys (rd__vu_pre_key) and the five stage keys
 * (rd__vu_stage_key), each once; no program entry's key (the fallback's
 * are made on first use); every program entry's key enumerated without the
 * pre-pass has its drawing twin in the set (vu_main_vs with RD_PROG_PRELIT,
 * or vu_particle_main_vs; the same vu_ps or vu_texa_ps); the phone's first-use
 * keys (rc2, PowerVR: program 0 blend 4 and 12 through the triangle stage
 * fs vu_ps fmt 1/8, under Z ALWAYS) and the 2D one (program 9 blend 4,
 * sprite_ui_vs + sprite_ps, fmt 1/8, under the list head's Z GEQUAL) are
 * in it; the whole set is the 2D keys and 94 VU keys, under
 * RD_PIPELINE_REACHABLE_MAX.  The pre-pass is off again after. */
static void testEnumerationPrepass(RdPipeKeyInt *keys, uint32_t entriesOff)
{
    static RdPipeKeyInt off[RD_PIPELINE_REACHABLE_MAX];
    const bool keepPrepass = g_rd.vuPrepass;
    const uint32_t nOff = rd__enumerate_reachable(keys, RD_PIPELINE_REACHABLE_MAX);
    memcpy(off, keys, sizeof(off));
    rd__set_vu_prepass(true);
    const uint32_t n = rd__enumerate_reachable(keys, RD_PIPELINE_REACHABLE_MAX);
    const VuCounts c = countVu(keys, n);
    for (uint32_t i = 0; i < n && i < RD_PIPELINE_REACHABLE_MAX; i++) {
        if (keys[i].vs == RD_VS_VU_MAIN || keys[i].vs == RD_VS_VU_PARTICLE_MAIN) {
            const uint8_t want =
                keys[i].vs == RD_VS_VU_MAIN ? (uint8_t)RD_PROG_PRELIT : (uint8_t)RD_PROG_PARTICLE;
            CHECK(keys[i].gs.program == want &&
                      (keys[i].fs == RD_FS_VU || keys[i].fs == RD_FS_VU_TEXA ||
                       (keys[i].vs == RD_VS_VU_MAIN && isSourceFs(keys[i].fs))),
                  "pre-pass: key %u of %s carries program %u fs %u", i, rd__vs_name(keys[i].vs),
                  keys[i].gs.program, keys[i].fs);
        }
    }
    uint32_t pre = 0;
    for (uint8_t v = RD_VS_VU_PRE_FIRST; v <= RD_VS_VU_PRE_LAST; v++) {
        const RdPipeKeyInt k = rd__vu_pre_key(v);
        const uint32_t found = keyCount(keys, n, &k);
        CHECK(found == 1, "pre-pass: the key of %s enumerated %u times", rd__vs_name(v), found);
        pre += found == 1;
        CHECK(k.gs.atst == RD_ATST_ALWAYS && k.fs == RD_FS_VU_PRE &&
                  k.colorFmt == RHI_FMT_RGBA32_UINT && k.depthFmt == RHI_FMT_UNKNOWN,
              "pre-pass: the key of %s", rd__vs_name(v));
    }
    const uint32_t stages = checkStageKeys(keys, n, "pre-pass");
    const uint32_t n2d = n - vuTotal(&c);
    printf("  with the vertex pre-pass: %u keys = 2D %u + vu_main_vs %u + vu_particle_main_vs %u "
           "+ pre-pass %u + stages %u (%u without the pre-pass: 2D %u + program entries %u)\n",
           n, n2d, c.main, c.particleMain, c.pre, c.stages, nOff, nOff - entriesOff, entriesOff);
    CHECK(c.entries == 0, "pre-pass: %u program entries' keys", c.entries);
    CHECK(c.main == 38 + SOURCE_KEYS && c.particleMain == 38,
          "pre-pass: vu_main_vs %u, vu_particle_main_vs %u "
          "keys (41 and 38)",
          c.main, c.particleMain);
    /* a program entry's keys are vu_main_vs's but its 16 under Z ALWAYS */
    CHECK((c.main - SOURCE_KEYS) * 11u == entriesOff - 10u * SOURCE_KEYS + 11u * 16u,
          "pre-pass: vu_main_vs's %u keys against the eleven program entries' %u without", c.main,
          entriesOff);
    /* every VU key without the pre-pass has its twin with it */
    uint32_t twins = 0, missing = 0;
    for (uint32_t i = 0; i < nOff && i < RD_PIPELINE_REACHABLE_MAX; i++) {
        if (off[i].vs < RD_VS_VU_PRELIT || off[i].vs > RD_VS_VU_PARTICLE) {
            continue;
        }
        RdPipeKeyInt t = off[i];
        if (t.vs == RD_VS_VU_PARTICLE) {
            t.vs = RD_VS_VU_PARTICLE_MAIN;
        } else {
            t.vs = RD_VS_VU_MAIN;
            t.gs.program = RD_PROG_PRELIT;
        }
        twins++;
        if (!keyIn(keys, n, &t)) {
            if (missing++ < 4) {
                char w[160];
                rd__pipe_key_text(&off[i], w, sizeof(w));
                CHECK(0, "pre-pass: no drawing twin of %s", w);
            }
        }
    }
    printf("  every program entry's key (%u) has its twin with the pre-pass: %u missing\n", twins,
           missing);
    CHECK(twins == entriesOff && missing == 0, "pre-pass: %u of %u VU keys without a twin", missing,
          twins);
    /* the phone's first-use keys: the triangle stage's draws under Z
       ALWAYS, ABE off (blend 12) and LERP_AS (blend 4), Z write on and off,
       now vu_main_vs's; the particles' alike; the 2D sprite under the list
       head's Z GEQUAL */
    for (int zw = 0; zw < 2; zw++) {
        for (int b = 0; b < 2; b++) {
            const RdPipeKeyInt k =
                vuKey(RD_VS_VU_MAIN, RD_TEST_Z_ALWAYS, zw, b ? RD_BLEND_LERP_AS : -1);
            CHECK(k.gs.blend == (b ? 4 : 12) && k.vs == RD_VS_VU_MAIN && k.fs == RD_FS_VU &&
                      k.colorFmt == RHI_FMT_RGBA8_UNORM && k.depthFmt == RHI_FMT_D32F_S8,
                  "pre-pass: the first-use key's fields");
            CHECK(keyIn(keys, n, &k), "pre-pass: vu_main_vs blend %u under Z ALWAYS, Z write %d",
                  k.gs.blend, zw);
            RdPipeKeyInt pk =
                vuKey(RD_VS_VU_PARTICLE_MAIN, RD_TEST_Z_ALWAYS, zw, b ? RD_BLEND_LERP_AS : -1);
            pk.gs.program = RD_PROG_PARTICLE;
            CHECK(keyIn(keys, n, &pk), "pre-pass: vu_particle_main_vs blend %u under Z ALWAYS",
                  pk.gs.blend);
        }
    }
    {
        RdStateBlock st;
        rd__reset_state_block(&st);
        st.ds.test = rd_test_from_gs(RD_TEST_Z_GEQUAL);
        st.ds.abe = 1;
        st.ds.blend = RD_BLEND_LERP_AS;
        RdDrawPass dp[2];
        rd__plan_screen_draw(&st, RD_PRIM_TRIANGLES, RD_SPACE_UI, RHI_FMT_RGBA8_UNORM,
                             RHI_FMT_D32F_S8, dp);
        CHECK(dp[0].key.gs.program == RD_PROG_SCREEN && dp[0].key.gs.blend == 4 &&
                  dp[0].key.vs == RD_VS_SPRITE_UI && dp[0].key.fs == RD_FS_SPRITE,
              "the 2D first-use key's fields");
        CHECK(keyIn(keys, n, &dp[0].key), "the 2D sprite under Z GEQUAL with depth, blend 4");
    }
    CHECK(pre == RD_VS_VU_PRE_LAST - RD_VS_VU_PRE_FIRST + 1 && stages == 5,
          "pre-pass: %u pre-pass keys, %u stage keys", pre, stages);
    CHECK(vuTotal(&c) == 94u && n == nOff - entriesOff + 94u && n < RD_PIPELINE_REACHABLE_MAX,
          "pre-pass: %u keys (%u VU), %u without the pre-pass", n, vuTotal(&c), nOff);
    rd__set_vu_prepass(keepPrepass);
}

/* A material's own TEST with AFAIL RGB_ONLY (the disc's model data, ATE
 * GREATER with its AREF, Z GEQUAL: the commands before a skinned mesh or a
 * grid in the corpus dumps and a phone's dump): the failing
 * pixels' pass is colour mask 7, Z write off (rd_pipeline.c
 * rd__plan_screen_draw_ex), its key in the set for every program entry
 * under ABE off, the LERP and mode 0 (blend 12, 4 and 5), with vu_ps and
 * vu_texa_ps, whatever the AREF and the Z write; the passing pixels' pass
 * is a key the list defaults give.  Not under the premultiplied subtract
 * (no dump has it), and no DATE twin (testTilerSet: the material's TEST
 * has no DATE).  keys[0..n) is the set without the pre-pass. */
static void testRgbOnlyHalf(const RdPipeKeyInt *keys, uint32_t n)
{
    static const uint64_t kTests[] = {0x5340Dull, 0x5330Dull, 0x5346Dull, 0x535ADull, 0x5301Dull};
    static const int kBlends[] = {-1, RD_BLEND_LERP_AS, RD_BLEND_CS_FIX_ADD_CD};
    uint32_t checked = 0, missing = 0;
    for (size_t t = 0; t < sizeof(kTests) / sizeof(kTests[0]); t++) {
        for (int zw = 0; zw < 2; zw++) {
            for (size_t b = 0; b < sizeof(kBlends) / sizeof(kBlends[0]); b++) {
                RdStateBlock st;
                rd__reset_state_block(&st);
                st.ds.test = rd_test_from_gs(kTests[t]);
                st.ds.zwrite = zw ? RD_ZWRITE_ON : RD_ZWRITE_OFF;
                st.ds.abe = kBlends[b] >= 0;
                st.ds.blend = (uint8_t)(kBlends[b] >= 0 ? kBlends[b] : 0);
                RdDrawPass dp[2];
                const int np = rd__plan_screen_draw(&st, RD_PRIM_TRIANGLES, RD_SPACE_WORLD,
                                                    RHI_FMT_RGBA8_UNORM, RHI_FMT_D32F_S8, dp);
                CHECK(np == 2 && dp[1].key.gs.colorMask == 0x7 &&
                          dp[1].key.gs.zwrite == RD_ZWRITE_OFF &&
                          dp[1].key.gs.ztst == RD_ZTST_GEQUAL && dp[0].key.gs.colorMask == 0xF,
                      "RGB_ONLY TEST %llx: %d passes, the second mask %X zwrite %u",
                      (unsigned long long)kTests[t], np, dp[1].key.gs.colorMask,
                      dp[1].key.gs.zwrite);
                for (uint8_t vs = RD_VS_VU_PRELIT; vs <= RD_VS_VU_PARTICLE; vs++) {
                    for (int f = 0; f < 2 * np; f++) {
                        RdPipeKeyInt k = dp[f / 2].key;
                        k.gs.program = 0xFF;
                        for (uint32_t i = 0; i < n && i < RD_PIPELINE_REACHABLE_MAX; i++) {
                            if (keys[i].vs == vs) {
                                k.gs.program = keys[i].gs.program; /* the entry's own */
                                break;
                            }
                        }
                        k.vs = vs;
                        k.fs = (f & 1) ? RD_FS_VU_TEXA : RD_FS_VU;
                        checked++;
                        if (!keyIn(keys, n, &k) && missing++ < 4) {
                            char w[160];
                            rd__pipe_key_text(&k, w, sizeof(w));
                            CHECK(0, "RGB_ONLY TEST %llx: %s not in the set",
                                  (unsigned long long)kTests[t], w);
                        }
                    }
                }
            }
        }
    }
    /* the PowerVR phone's first-use keys (at Original: vu_ps for vu_np_ps,
       testTilerFracSet checks the twins) */
    RdPipeKeyInt k = vuKey(RD_VS_VU_PRELIT, RD_TEST_Z_GEQUAL, 0, -1);
    k.gs.colorMask = 0x7;
    const bool none = keyIn(keys, n, &k);
    k.gs.blend = RD_BLEND_LERP_AS;
    const bool lerp = keyIn(keys, n, &k);
    k.vs = RD_VS_VU_GRID_SPEC;
    k.gs.program = RD_PROG_GRID_LIT;
    const bool grid = keyIn(keys, n, &k);
    uint32_t mask7 = 0;
    for (uint32_t i = 0; i < n && i < RD_PIPELINE_REACHABLE_MAX; i++) {
        mask7 += keys[i].vs >= RD_VS_VU_PRELIT && keys[i].vs <= RD_VS_VU_PARTICLE &&
                 keys[i].gs.colorMask == 0x7;
    }
    printf("  RGB_ONLY halves: %u keys checked, %u missing; %u program-entry keys with mask 7\n",
           checked, missing, mask7);
    CHECK(missing == 0 && none && lerp && grid && mask7 == 11u * 3u * 2u + 10u * 2u,
          "RGB_ONLY halves: %u missing, the phone's keys %d %d %d, %u mask 7 keys (86 wanted)",
          missing, none, lerp, grid, mask7);
}

/* The VU keys of the start-up set (rd__enumerate_reachable_vu) without the
 * vertex pre-pass: the eleven program entries with vu_ps and vu_texa_ps,
 * 22 keys each (16, and the 6 of a material TEST's RGB_ONLY half) and three
 * for the light sources with the glow off (not the particles'), whatever
 * the preset (one module set: no variant); the RGB_ONLY halves' keys
 * (testRgbOnlyHalf); then with the pre-pass (testEnumerationPrepass). */
static void testEnumerationVu(RdPipeKeyInt *keys)
{
    const RdPreset keepPreset = g_rd.settings.preset;
    const uint8_t keepInterp = g_rd.settings.interpolate;
    const bool keepPrepass = g_rd.vuPrepass;
    rd__set_vu_prepass(false);
    g_rd.settings.interpolate = 0;
    g_rd.settings.preset = RD_PRESET_ORIGINAL;
    uint32_t n = rd__enumerate_reachable(keys, RD_PIPELINE_REACHABLE_MAX);
    const VuCounts o = countVu(keys, n);
    g_rd.settings.preset = RD_PRESET_ENHANCED;
    g_rd.settings.interpolate = 1;
    n = rd__enumerate_reachable(keys, RD_PIPELINE_REACHABLE_MAX);
    const VuCounts e = countVu(keys, n);
    printf("  VU keys without the pre-pass: Original %u (vu_ps or vu_texa_ps %u), Enhanced with "
           "interpolation %u\n",
           o.entries, o.vuPs, e.entries);
    CHECK(o.entries == 11u * 22u + 10u * SOURCE_KEYS && o.vuPs == o.entries - 10u * 2u &&
              vuTotal(&o) == o.entries,
          "without the pre-pass: %u program entries' keys (%u with vu_ps or vu_texa_ps; 272 "
          "wanted)",
          o.entries, o.vuPs);
    testRgbOnlyHalf(keys, n);
    CHECK(e.entries == o.entries && vuTotal(&e) == vuTotal(&o),
          "the VU keys do not depend on the state (%u, %u)", o.entries, e.entries);
    g_rd.settings.preset = RD_PRESET_ORIGINAL;
    g_rd.settings.interpolate = 0;
    testEnumerationPrepass(keys, o.entries);
    g_rd.settings.preset = keepPreset;
    g_rd.settings.interpolate = keepInterp;
    rd__set_vu_prepass(keepPrepass);
}

/* The dynamic state's normalisation (rd__key_dynamic_normalise; RENDER.md
 * "Pipelines"), without a device (g_rd.dynDepth / dynBlend set as a device
 * with Vulkan 1.3 and VK_EXT_extended_dynamic_state3 sets them): two keys
 * that differ only in the Z write or the Z test map to one key with
 * dynamic depth, two that differ only in the blend or the colour mask map
 * to one with dynamic blend (rd__pipe_key_equal), and not without; the
 * shadow count's stencil keys keep their depth, a storage destination read
 * its blend, the point keys everything.  The collapsed sets (with the
 * pre-pass, the fixed-function blend): every key normalised and once, every
 * key of the static set's normalised form in it and nothing else, the VU
 * part 14 + 14 + 10 + 5 with dynamic depth and 2 + 2 + 10 + 5 with both (the
 * point keys stay static), each printed with its 2D part; 8 + 6 with
 * dynamic depth: the RGB_ONLY halves keep their mask 7.  vu_main_vs has the
 * light sources' besides: 3 and 2. */
static void testDynamicNormalise(RdPipeKeyInt *keys)
{
    static RdPipeKeyInt stat[RD_PIPELINE_REACHABLE_MAX];
    const bool keepD = g_rd.dynDepth, keepB = g_rd.dynBlend, keepPrepass = g_rd.vuPrepass;
    rd__set_vu_prepass(true);
    g_rd.dynDepth = g_rd.dynBlend = false;
    const uint32_t ns = rd__enumerate_reachable(stat, RD_PIPELINE_REACHABLE_MAX);
    const VuCounts cs = countVu(stat, ns);

    const RdPipeKeyInt zOn = vuKey(RD_VS_VU_MAIN, RD_TEST_Z_GEQUAL, 1, RD_BLEND_LERP_AS);
    const RdPipeKeyInt zOff = vuKey(RD_VS_VU_MAIN, RD_TEST_Z_ALWAYS, 0, RD_BLEND_LERP_AS);
    RdPipeKeyInt bOther = zOn;
    bOther.gs.blend = RD_BLEND_COUNT;
    bOther.gs.colorMask = 0x7;
    CHECK(!rd__pipe_key_equal(&zOn, &zOff) && !rd__pipe_key_equal(&zOn, &bOther) &&
              rd__key_dynamic_bits(&zOn) == 0u,
          "static: keys differing in Z or blend are other pipelines");
    RdPipeKeyInt shadow = zOn;
    shadow.gs.stencil = RD_STENCIL_INCR;
    RdPipeKeyInt storage = zOn;
    storage.dst = RHI_DST_READ_STORAGE;
    const RdPipeKeyInt pre = rd__vu_pre_key(RD_VS_VU_PRE_PRELIT);

    g_rd.dynDepth = true;
    RdPipeKeyInt a = zOn, b = zOff;
    rd__key_dynamic_normalise(&a);
    rd__key_dynamic_normalise(&b);
    CHECK(rd__pipe_key_equal(&zOn, &zOff) && memcmp(&a, &b, sizeof(a)) == 0 &&
              a.gs.ztst == RD_ZTST_ALWAYS && a.gs.zwrite == RD_ZWRITE_OFF &&
              a.gs.blend == zOn.gs.blend && !rd__pipe_key_equal(&zOn, &bOther),
          "dynamic depth: Z write on/GEQUAL and off/ALWAYS map to one key, the blend kept");
    RdPipeKeyInt sh = shadow;
    rd__key_dynamic_normalise(&sh);
    CHECK(memcmp(&sh, &shadow, sizeof(sh)) == 0 && rd__key_dynamic_bits(&shadow) == 0u,
          "dynamic depth: a shadow volume key keeps its depth state");

    g_rd.dynBlend = true;
    a = zOn;
    b = bOther;
    rd__key_dynamic_normalise(&a);
    rd__key_dynamic_normalise(&b);
    RdPipeKeyInt st = storage, p = pre;
    rd__key_dynamic_normalise(&st);
    rd__key_dynamic_normalise(&p);
    CHECK(rd__pipe_key_equal(&zOn, &bOther) && memcmp(&a, &b, sizeof(a)) == 0 &&
              a.gs.blend == RD_BLEND_COUNT && a.gs.colorMask == 0xF &&
              st.gs.blend == storage.gs.blend && st.gs.colorMask == storage.gs.colorMask &&
              memcmp(&p, &pre, sizeof(p)) == 0,
          "dynamic blend: blend 4 mask F and no blend mask 7 map to one key; the storage read and "
          "the point keys keep theirs");

    /* the collapsed sets: depth alone, then depth and blend */
    for (int pass = 0; pass < 2; pass++) {
        g_rd.dynBlend = pass == 1;
        const uint32_t n = rd__enumerate_reachable(keys, RD_PIPELINE_REACHABLE_MAX);
        const VuCounts c = countVu(keys, n);
        uint32_t notNorm = 0, dup = 0, extra = 0, absent = 0;
        for (uint32_t i = 0; i < n && i < RD_PIPELINE_REACHABLE_MAX; i++) {
            RdPipeKeyInt k = keys[i];
            rd__key_dynamic_normalise(&k);
            notNorm += memcmp(&k, &keys[i], sizeof(k)) != 0;
            dup += keyCount(keys, n, &keys[i]) != 1;
            extra += !keyIn(stat, ns, &keys[i]);
        }
        for (uint32_t i = 0; i < ns && i < RD_PIPELINE_REACHABLE_MAX; i++) {
            RdPipeKeyInt k = stat[i];
            rd__key_dynamic_normalise(&k);
            absent += keyCount(keys, n, &k) != 1;
        }
        const uint32_t want = pass ? 2u : 14u;
        printf("  dynamic %s: %u keys = 2D %u + vu_main_vs %u + vu_particle_main_vs %u + pre-pass "
               "%u + stages %u (static %u = 2D %u + %u VU)\n",
               pass ? "depth and blend" : "depth", n, n - vuTotal(&c), c.main, c.particleMain,
               c.pre, c.stages, ns, ns - vuTotal(&cs), vuTotal(&cs));
        CHECK(notNorm == 0 && dup == 0 && extra == 0 && absent == 0,
              "dynamic %d: %u keys not normalised, %u twice, %u not from the static set, %u of "
              "the static set's missing",
              pass, notNorm, dup, extra, absent);
        CHECK(c.main == want + (pass ? 2u : 3u) && c.particleMain == want && c.pre == 10 &&
                  c.stages == 5 && c.entries == 0,
              "dynamic %d: vu_main_vs %u, vu_particle_main_vs %u, pre-pass %u, stages %u (want "
              "the sources' 3 or 2 and %u, %u, 10, 5)",
              pass, c.main, c.particleMain, c.pre, c.stages, want, want);
        CHECK(n < ns && n - vuTotal(&c) <= ns - vuTotal(&cs),
              "dynamic %d: %u keys against %u static", pass, n, ns);
        checkStageKeys(keys, n, pass ? "dynamic depth and blend" : "dynamic depth");
    }
    g_rd.dynDepth = keepD;
    g_rd.dynBlend = keepB;
    rd__set_vu_prepass(keepPrepass);
}

/* The tiler profile's start-up set (RENDER.md "The device profile"): the
 * desktop set (the profile all off, as without a device) against the
 * tile-based one with local read (dateStencil, fogLocal, blurFold, the
 * DATE, fog and fold shaders given stand-in ids: no device here) and
 * without it (blurFold alone), static, with dynamic depth (Vulkan 1.3
 * without VK_EXT_extended_dynamic_state3: the Adreno 740's careful set)
 * and with dynamic depth and blend.  The tiler set is the desktop set and
 * exactly its own keys: DATE's (the screen families' twins, the VU keys'
 * TEST1 twins, the two setup keys), the fog's local key and the fold key,
 * none twice.  rd__enumerate_reachable_date's screen twins are at most 7
 * (Z test, Z write, mask) combinations of its four TEST words (0x3400D
 * ALWAYS, Z write on and off; 0x3F000 the same under DATM 1; 0x3F001 mask
 * 7 without Z write; 0x5C000 GEQUAL, on and off) x 4 blend paths x 2
 * prims x 2 spaces x 2 fragment shaders = 224, and the PRIM.AA1 strips'
 * DATM 1 pairs (TEST1 and TEST1_CLR) at most 3 blend paths x 2 Z writes x
 * 2 modes = 12 more, its VU twins at most the static set's GEQUAL VU keys
 * (the AA1 strips' snapshot-path pairs, TEST0 and TEST0_SET, and the
 * CLEAR setup key are the desktop set's, so one setup key is the tiler
 * set's own); a DATE draw's twin takes the dynamic depth
 * (rd__key_dynamic_bits: the TEST modes), the two setup keys stay static,
 * so dynamic depth shrinks the DATE part.  Printed, with the plan's careful-set target (about
 * 150-200 keys with dynamic depth and no EDS3) beside them. */
static bool isVuVs(uint8_t vs)
{
    return (vs >= RD_VS_VU_FIRST && vs <= RD_VS_VU_LAST) || rd__vs_is_vu_main(vs);
}

static bool isDateStencil(uint8_t m)
{
    return m == RD_STENCIL_DATE_CLEAR || m == RD_STENCIL_DATE_SET || rd__date_draw_stencil(m);
}

/* The largest set a device meets (an Adreno 710 phone at 2340x1080,
 * Custom = Enhanced: 1153 keys, more than 1024): the tile class with local
 * read as rd_profile.c makes it (testTilerSet's flags and the alpha plan,
 * the fx plan and its local read, whose 31 keys rd_fx_plan.c
 * rd__fx_enumerate adds: 977 at 2x, 1153 at the fractional scale),
 * the vertex pre-pass off (the eleven program entries under every depth,
 * Z write and blend), every state static, at a fractional Enhanced scale
 * (2.8125 x 2.41071: rd_pixel_plan.c rd__vu_pixel_fs_enum gives every
 * vu_ps key its vu_np_ps twin, and the DATE pass then twins those under
 * GEQUAL as it twins the vu_ps ones).  The set at 2x and the vu_np_ps keys,
 * each with its vu_ps key in the set, under RD_PIPELINE_REACHABLE_MAX and
 * inside the pool less its headroom (port/rhi/rhi_pipeline_pool.h).
 * Called by testTilerSet with its stand-in modules; the caller restores
 * the profile, the dynamic state and the pre-pass. */
static void testTilerFracSet(RdPipeKeyInt *keys)
{
    const RdPreset keepPreset = g_rd.settings.preset;
    const float keepSx = g_rd.sceneSx, keepSy = g_rd.sceneSy;
    const uint8_t keepDst = g_rd.dstMode;
    /* the fx plan's modules and the local read's layout: stand-ins, as
       testTilerSet's (never made) */
    const RhiShader keepFrame = g_rd.fs[RD_FS_FX_FRAME], keepLocal = g_rd.fs[RD_FS_FX_LOCAL];
    const RhiShader keepCount = g_rd.fs[RD_FS_SHADOW_COUNT];
    const RhiBindGroupLayout keepLayout = g_rd.layoutLocal;
    if (g_rd.fs[RD_FS_SHADOW_COUNT].id == 0) {
        g_rd.fs[RD_FS_SHADOW_COUNT].id = 0x7F000013u;
    }
    if (g_rd.fs[RD_FS_FX_FRAME].id == 0) {
        g_rd.fs[RD_FS_FX_FRAME].id = 0x7F000010u;
    }
    if (g_rd.fs[RD_FS_FX_LOCAL].id == 0) {
        g_rd.fs[RD_FS_FX_LOCAL].id = 0x7F000011u;
    }
    if (g_rd.layoutLocal.id == 0) {
        g_rd.layoutLocal.id = 0x7F000012u;
    }
    g_rd.dynDepth = false;
    g_rd.dynBlend = false;
    rd__set_vu_prepass(false);
    /* the tile class with local read as rd_profile.c makes it */
    memset(&g_rd.profile, 0, sizeof(g_rd.profile));
    g_rd.profile.tiler = true;
    g_rd.profile.blurFold = true;
    g_rd.profile.localRead = true;
    g_rd.profile.dateStencil = true;
    g_rd.profile.fogLocal = true;
    g_rd.profile.alphaPlan = true;
    g_rd.profile.fxPlan = true;
    g_rd.profile.fxDstLocal = true;
    g_rd.profile.vuPlanesFrac = true;
    g_rd.profile.shadowOne = true;
    g_rd.settings.preset = RD_PRESET_ENHANCED;
    g_rd.dstMode = RD_BLEND_EXACT_OFF;
    g_rd.sceneSx = g_rd.sceneSy = 2.0f;
    static RdPipeKeyInt whole[RD_PIPELINE_REACHABLE_MAX];
    const uint32_t nWhole = rd__enumerate_reachable(whole, RD_PIPELINE_REACHABLE_MAX);
    uint32_t vuPs = 0, npWhole = 0;
    for (uint32_t i = 0; i < nWhole && i < RD_PIPELINE_REACHABLE_MAX; i++) {
        vuPs += whole[i].fs == RD_FS_VU;
        npWhole += whole[i].fs == RD_FS_VU_NP;
    }
    g_rd.sceneSx = 2.8125f;
    g_rd.sceneSy = 2.41071f;
    const uint32_t n = rd__enumerate_reachable(keys, RD_PIPELINE_REACHABLE_MAX);
    /* every vu_np_ps key (the DATE pass's too) has its vu_ps key in the
       set, every other key is the 2x set's, and the 2x set is all there */
    uint32_t np = 0, noBase = 0, others = 0, missing = 0;
    for (uint32_t i = 0; i < n && i < RD_PIPELINE_REACHABLE_MAX; i++) {
        if (keys[i].fs == RD_FS_VU_NP) {
            RdPipeKeyInt b = keys[i];
            b.fs = RD_FS_VU;
            np++;
            noBase += !keyIn(keys, n, &b);
        } else {
            others += !keyIn(whole, nWhole, &keys[i]);
        }
    }
    for (uint32_t i = 0; i < nWhole && i < RD_PIPELINE_REACHABLE_MAX; i++) {
        missing += !keyIn(keys, n, &whole[i]);
    }
    printf("  tiler set, static, the pre-pass off: %u keys at 2x (%u vu_ps), %u at 2.8125x2.41071 "
           "(%u vu_np_ps); the pool %d less its headroom %d\n",
           nWhole, vuPs, n, np, RHI_PIPELINE_POOL_MAX, RHI_PIPELINE_POOL_HEADROOM);
    CHECK(npWhole == 0 && np > 0 && noBase == 0 && others == 0 && missing == 0 && n == nWhole + np,
          "tiler, fractional scale: %u keys against %u at 2x: %u vu_np_ps keys (%u at 2x, %u "
          "without their vu_ps key), %u keys not in the 2x set, %u of the 2x set missing",
          n, nWhole, np, npWhole, noBase, others, missing);
    CHECK(n < RD_PIPELINE_REACHABLE_MAX, "tiler, fractional scale: %u keys under %d", n,
          RD_PIPELINE_REACHABLE_MAX);
    CHECK(n <= RHI_PIPELINE_POOL_MAX - RHI_PIPELINE_POOL_HEADROOM,
          "tiler, fractional scale: %u keys past the pool's %d less its headroom %d", n,
          RHI_PIPELINE_POOL_MAX, RHI_PIPELINE_POOL_HEADROOM);
    /* the PowerVR phone's five first-use keys, in the set: the RGB_ONLY halves of a material TEST through vu_np_ps
       (list 0: program 0 blend 4 and 12 vs 4; list 2: program 7 blend 4 vs
       13; ztst 2 zwrite 1 mask 7), without a DATE twin, and the shadow
       count self-test's volumes under Z ALWAYS (list 3: program 11 blend 12
       vs 1 fs 0, ztst 1 zwrite 1 mask 0, stencil 1 and 2) */
    {
        RdPipeKeyInt v[3];
        for (int i = 0; i < 3; i++) {
            v[i] = vuKey(i == 2 ? RD_VS_VU_GRID_SPEC : RD_VS_VU_PRELIT, RD_TEST_Z_GEQUAL, 0,
                         i == 1 ? -1 : RD_BLEND_LERP_AS);
            v[i].gs.program = i == 2 ? RD_PROG_GRID_LIT : RD_PROG_PRELIT;
            v[i].gs.colorMask = 0x7;
            v[i].fs = RD_FS_VU_NP;
            char w[160];
            rd__pipe_key_text(&v[i], w, sizeof(w));
            CHECK(keyIn(keys, n, &v[i]), "tiler, fractional scale: the phone's key %s", w);
            RdPipeKeyInt d = v[i];
            d.gs.stencil = RD_STENCIL_DATE_TEST1;
            CHECK(!keyIn(keys, n, &d), "tiler, fractional scale: a DATE twin of %s", w);
        }
        CHECK(v[0].gs.blend == 4 && v[1].gs.blend == 12 && v[2].vs == 13 &&
                  v[0].gs.ztst == RD_ZTST_GEQUAL && v[0].gs.zwrite == RD_ZWRITE_OFF,
              "the phone's VU keys' fields");
        RdStateBlock sa;
        rd__reset_state_block(&sa);
        sa.ds.test = rd_test_from_gs(RD_TEST_Z_ALWAYS);
        for (int decr = 0; decr < 2; decr++) {
            const RdPipeKeyInt k = rd__shadow_volume_key(&sa, RHI_FMT_RGBA8_UNORM, decr);
            CHECK(k.gs.program == RD_PROG_SHADOW_VOLUME && k.gs.ztst == RD_ZTST_ALWAYS &&
                      k.gs.zwrite == RD_ZWRITE_OFF && k.gs.stencil == 1 + decr &&
                      k.vs == RD_VS_SPRITE_WORLD && k.fs == RD_FS_SPRITE,
                  "the self-test's volume key %d", decr);
            CHECK(keyIn(keys, n, &k), "tiler, fractional scale: the self-test's volume key %d",
                  decr);
        }
    }
    g_rd.settings.preset = keepPreset;
    g_rd.sceneSx = keepSx;
    g_rd.sceneSy = keepSy;
    g_rd.dstMode = keepDst;
    g_rd.fs[RD_FS_FX_FRAME] = keepFrame;
    g_rd.fs[RD_FS_FX_LOCAL] = keepLocal;
    g_rd.fs[RD_FS_SHADOW_COUNT] = keepCount;
    g_rd.layoutLocal = keepLayout;
}

static void testAuraBox(RdPipeKeyInt *keys);

static void testTilerSet(RdPipeKeyInt *keys)
{
    static RdPipeKeyInt desk[RD_PIPELINE_REACHABLE_MAX];
    static RdPipeKeyInt bare[RD_PIPELINE_REACHABLE_MAX];
    static const uint16_t kFs[4] = {RD_FS_DATE_STENCIL, RD_FS_DATE_CLEAR, RD_FS_FOG_LOCAL,
                                    RD_FS_FX_BLUR2};
    const RdProfile keepProfile = g_rd.profile;
    const bool keepD = g_rd.dynDepth, keepB = g_rd.dynBlend, keepPrepass = g_rd.vuPrepass;
    RhiShader keepFs[4];
    for (int i = 0; i < 4; i++) {
        keepFs[i] = g_rd.fs[kFs[i]];
        if (g_rd.fs[kFs[i]].id == 0) {
            g_rd.fs[kFs[i]].id = 0x7F000000u + (uint32_t)i; /* stand-ins: never made */
        }
    }
    rd__set_vu_prepass(true);
    static const char *const kMode[3] = {"static", "dynamic depth", "dynamic depth and blend"};
    uint32_t vuGeq = 0, date0 = 0, withLocal[3] = {0}, without[3] = {0};
    for (int mode = 0; mode < 3; mode++) {
        g_rd.dynDepth = mode >= 1;
        g_rd.dynBlend = mode == 2;
        memset(&g_rd.profile, 0, sizeof(g_rd.profile));
        const uint32_t nd = rd__enumerate_reachable(desk, RD_PIPELINE_REACHABLE_MAX);
        if (mode == 0) {
            for (uint32_t i = 0; i < nd && i < RD_PIPELINE_REACHABLE_MAX; i++) {
                const RdPipeKeyInt *k = &desk[i];
                vuGeq += isVuVs(k->vs) && k->depthFmt != RHI_FMT_UNKNOWN &&
                         k->gs.stencil == RD_STENCIL_OFF && k->gs.ztst == RD_ZTST_GEQUAL &&
                         k->dst == RHI_DST_READ_NONE;
            }
        }
        /* a tile-based GPU without local read: the fold alone */
        g_rd.profile.tiler = true;
        g_rd.profile.blurFold = true;
        const uint32_t nb = rd__enumerate_reachable(bare, RD_PIPELINE_REACHABLE_MAX);
        /* ... and with it: DATE through the stencil bit, the fog's local read */
        g_rd.profile.localRead = true;
        g_rd.profile.dateStencil = true;
        g_rd.profile.fogLocal = true;
        const uint32_t n = rd__enumerate_reachable(keys, RD_PIPELINE_REACHABLE_MAX);
        uint32_t dateScreen = 0, dateVu = 0, setup = 0, fogLocal = 0, fold = 0, other = 0;
        uint32_t dup = 0, missing = 0, foldBare = 0, otherBare = 0;
        for (uint32_t i = 0; i < n && i < RD_PIPELINE_REACHABLE_MAX; i++) {
            const RdPipeKeyInt *k = &keys[i];
            for (uint32_t j = i + 1; j < n && j < RD_PIPELINE_REACHABLE_MAX; j++) {
                dup += rd__pipe_key_equal(k, &keys[j]);
            }
            if (keyIn(desk, nd, k)) {
                continue;
            }
            if (isDateStencil(k->gs.stencil)) {
                const bool s =
                    k->gs.stencil == RD_STENCIL_DATE_CLEAR || k->gs.stencil == RD_STENCIL_DATE_SET;
                setup += s;
                dateVu += !s && isVuVs(k->vs);
                dateScreen += !s && !isVuVs(k->vs);
            } else if (k->fs == RD_FS_FOG_LOCAL) {
                fogLocal++;
            } else if (k->fs == RD_FS_FX_BLUR2) {
                fold++;
            } else {
                other++;
            }
        }
        for (uint32_t i = 0; i < nd && i < RD_PIPELINE_REACHABLE_MAX; i++) {
            missing += !keyIn(keys, n, &desk[i]) || !keyIn(bare, nb, &desk[i]);
        }
        for (uint32_t i = 0; i < nb && i < RD_PIPELINE_REACHABLE_MAX; i++) {
            if (!keyIn(desk, nd, &bare[i])) {
                foldBare += bare[i].fs == RD_FS_FX_BLUR2;
                otherBare += bare[i].fs != RD_FS_FX_BLUR2;
            }
        }
        const uint32_t date = dateScreen + dateVu + setup;
        if (mode == 0) {
            date0 = date;
        }
        withLocal[mode] = n;
        without[mode] = nb;
        printf("  tiler set, %s: %u keys with local read = desktop %u + DATE %u (screen %u, VU "
               "%u, setup %u) + fog local %u + fold %u; %u without local read (the fold alone)\n",
               kMode[mode], n, nd, date, dateScreen, dateVu, setup, fogLocal, fold, nb);
        /* the families (rd__pipe_key_family, the start-up set's family line) sum to n and to nb */
        uint32_t fam[RD_KF_COUNT], famBare[RD_KF_COUNT];
        const uint32_t famSum = rd__pipe_family_counts(keys, n, RD_PIPELINE_REACHABLE_MAX, fam);
        const uint32_t famBareSum =
            rd__pipe_family_counts(bare, nb, RD_PIPELINE_REACHABLE_MAX, famBare);
        printf("    families with local read:");
        for (int f = 0; f < RD_KF_COUNT; f++) {
            printf("%s %s %u", f ? "," : "", rd__pipe_family_name((RdKeyFamily)f), fam[f]);
        }
        printf("; without:");
        for (int f = 0; f < RD_KF_COUNT; f++) {
            printf("%s %s %u", f ? "," : "", rd__pipe_family_name((RdKeyFamily)f), famBare[f]);
        }
        printf("\n");
        uint32_t famAdd = 0, famBareAdd = 0;
        for (int f = 0; f < RD_KF_COUNT; f++) {
            famAdd += fam[f];
            famBareAdd += famBare[f];
        }
        CHECK(famSum == n && famAdd == n && famBareSum == nb && famBareAdd == nb,
              "tiler %s: the families sum to %u (counted %u) of %u keys, and %u (%u) of %u without "
              "local read",
              kMode[mode], famAdd, famSum, n, famBareAdd, famBareSum, nb);
        CHECK(fam[RD_KF_DATE] >= date && fam[RD_KF_VU] > 0 && fam[RD_KF_2D] > 0 &&
                  fam[RD_KF_FOG] > 0 && fam[RD_KF_SHADOW] > 0 && fam[RD_KF_CRT] > 0 &&
                  fam[RD_KF_FX] > 0,
              "tiler %s: a family is empty or DATE's %u is under the twins %u", kMode[mode],
              fam[RD_KF_DATE], date);
        CHECK(n < RD_PIPELINE_REACHABLE_MAX && nb < RD_PIPELINE_REACHABLE_MAX,
              "tiler %s: %u and %u keys under %d", kMode[mode], n, nb, RD_PIPELINE_REACHABLE_MAX);
        CHECK(n <= RHI_PIPELINE_POOL_MAX - RHI_PIPELINE_POOL_HEADROOM &&
                  nb <= RHI_PIPELINE_POOL_MAX - RHI_PIPELINE_POOL_HEADROOM,
              "tiler %s: %u and %u keys past the pool's %d less its headroom %d", kMode[mode], n,
              nb, RHI_PIPELINE_POOL_MAX, RHI_PIPELINE_POOL_HEADROOM);
        CHECK(dup == 0 && missing == 0 && other == 0 && otherBare == 0,
              "tiler %s: %u keys twice, %u desktop keys missing, %u (and %u) keys of no tiler "
              "family",
              kMode[mode], dup, missing, other, otherBare);
        /* the setup's SET key (its CLEAR key is the desktop set's: the
           PRIM.AA1 DATE draws clear the bit on the snapshot path) */
        CHECK(n == nd + date + fogLocal + fold && setup == 1 && fogLocal == 1 && fold == 1 &&
                  nb == nd + 1 && foldBare == 1,
              "tiler %s: %u = %u + %u + %u + %u (setup %u), without local read %u = %u + 1",
              kMode[mode], n, nd, date, fogLocal, fold, setup, nb, nd);
        CHECK(dateScreen > 0 && dateScreen <= 236u && dateVu > 0 && dateVu <= vuGeq,
              "tiler %s: DATE screen twins %u (at most 224 + 12), VU twins %u (at most %u)",
              kMode[mode], dateScreen, dateVu, vuGeq);
        CHECK(mode != 1 || date < date0,
              "dynamic depth: DATE's part %u, static %u (the TEST twins take the dynamic depth)",
              date, date0);
        CHECK(mode != 2 || date < date0, "dynamic blend: DATE's part %u, static %u", date, date0);
    }
    printf("  the careful-set target (about 150-200 keys, dynamic depth without EDS3): %u "
           "without local read, %u with it (static %u / %u, dynamic depth and blend %u / %u)\n",
           without[1], withLocal[1], without[0], withLocal[0], without[2], withLocal[2]);
    testTilerFracSet(keys);
    for (int i = 0; i < 4; i++) {
        g_rd.fs[kFs[i]] = keepFs[i];
    }
    g_rd.profile = keepProfile;
    g_rd.dynDepth = keepD;
    g_rd.dynBlend = keepB;
    rd__set_vu_prepass(keepPrepass);
}

/* GS state as shader data (rd_uber.c; docs/port/PIPELINES.md "GS state as
 * data"): the planner's images and the start-up set under the raster-order
 * device's flags.  No device: the twins' ids are not needed for the plans
 * (rd__fs_has_dstatt assumes vu_np_ps's without one) and the tiler flags
 * and modules are the stand-ins testTilerFracSet sets. */
static void testUberSet(RdPipeKeyInt *keys)
{
    static RdPipeKeyInt fixedSet[RD_PIPELINE_REACHABLE_MAX];
    static RdPipeKeyInt overlay[64];
    static const uint16_t kFs[6] = {RD_FS_DATE_STENCIL, RD_FS_DATE_CLEAR, RD_FS_FOG_LOCAL,
                                    RD_FS_FX_BLUR2,     RD_FS_FX_FRAME,   RD_FS_FX_LOCAL};
    const RdProfile keepProfile = g_rd.profile;
    const bool keepD = g_rd.dynDepth, keepB = g_rd.dynBlend, keepPrepass = g_rd.vuPrepass;
    const bool keepUber = g_rd.uber, keepUberDate = g_rd.uberDate;
    const bool keepUberPremul = g_rd.uberPremul;
    const uint8_t keepDst = g_rd.dstMode;
    const RdPreset keepPreset = g_rd.settings.preset;
    const float keepSx = g_rd.sceneSx, keepSy = g_rd.sceneSy;
    const RhiBindGroupLayout keepLayout = g_rd.layoutLocal;
    RhiShader keepFs[6];
    for (int i = 0; i < 6; i++) {
        keepFs[i] = g_rd.fs[kFs[i]];
        if (g_rd.fs[kFs[i]].id == 0) {
            g_rd.fs[kFs[i]].id = 0x7F000020u + (uint32_t)i; /* stand-ins: never made */
        }
    }
    if (g_rd.layoutLocal.id == 0) {
        g_rd.layoutLocal.id = 0x7F000030u;
    }
    g_rd.dynDepth = g_rd.dynBlend = false;
    rd__set_vu_prepass(false);
    memset(&g_rd.profile, 0, sizeof(g_rd.profile));
    g_rd.profile.tiler = true;
    g_rd.profile.blurFold = true;
    g_rd.profile.localRead = true;
    g_rd.profile.dateStencil = true;
    g_rd.profile.fogLocal = true;
    g_rd.profile.alphaPlan = true;
    g_rd.profile.fxPlan = true;
    g_rd.profile.fxDstLocal = true;
    g_rd.profile.vuPlanesFrac = true;
    g_rd.settings.preset = RD_PRESET_ENHANCED;
    g_rd.sceneSx = 2.8125f; /* the phone's Resolution Auto */
    g_rd.sceneSy = 2.41071f;

    /* the planner: four passes of one vs/fs/Z state, every blend form.
     * The flags as rd__uber_init sets them with no A/B switch (no device
     * here, so it never ran): uberPremul too, or rd__expand_dst leaves a
     * premultiplied form the exact blend does not want (the subtract, c
     * = 1) on the blender (ICO_RD_UBER_PREMUL=0's A/B) */
    g_rd.uber = g_rd.uberDate = g_rd.uberPremul = true;
    g_rd.dstMode = RD_BLEND_EXACT_ATTACHMENT;
    CHECK(rd__uber_on(), "uber: not in force with the attachment read");
    {
        static const int kBlend[4] = {RD_BLEND_LERP_AS, RD_BLEND_CD_SUB_CS_AS, -1,
                                      RD_BLEND_LERP_AS};
        static const uint8_t kMask[4] = {0xF, 0xF, 0x7, 0xF};
        RdPipeKeyInt first;
        memset(&first, 0, sizeof(first));
        for (int c = 0; c < 4; c++) {
            RdStateBlock s;
            rd__reset_state_block(&s);
            s.ds.test = rd_test_from_gs(c == 3 ? RD_TEST_DATE1_Z_GEQUAL : RD_TEST_Z_GEQUAL);
            s.ds.zwrite = RD_ZWRITE_OFF;
            s.ds.abe = kBlend[c] >= 0;
            s.ds.blend = (uint8_t)(kBlend[c] >= 0 ? kBlend[c] : 0);
            s.ds.colorMask = kMask[c];
            RdDrawPass dp[2], ex[4];
            const int np = rd__plan_screen_draw(&s, RD_PRIM_TRIANGLES, RD_SPACE_WORLD,
                                                RHI_FMT_RGBA8_UNORM, RHI_FMT_D32F_S8, dp);
            CHECK(np == 1, "uber plan %d: %d passes", c, np);
            const int ne = rd__expand_dst(dp, 1, RD_BLEND_EXACT_ATTACHMENT, ex);
            CHECK(ne == 1, "uber plan %d: %d images", c, ne);
            RdPipeKeyInt k = ex[0].key;
            const uint32_t wmask = (ex[0].flags >> ICO_DF_WMASK_SHIFT) & 15u;
            CHECK(k.dst == RHI_DST_READ_ATTACHMENT && k.gs.blend == RD_BLEND_COUNT &&
                      k.gs.nodual == 0 && wmask == kMask[c] &&
                      (ex[0].flags & (ICO_DF_FIX_FACTOR | ICO_DF_PREMUL | ICO_DF_C1_DST)) == 0,
                  "uber plan %d: dst %u blend %u nodual %u wmask %X flags %08X", c, k.dst,
                  k.gs.blend, k.gs.nodual, wmask, ex[0].flags);
            CHECK(ex[0].csOnly == (kBlend[c] < 0), "uber plan %d: csOnly %u", c, ex[0].csOnly);
            CHECK(((ex[0].flags & (uint32_t)ICO_DF_DATE_DST) != 0) == (c == 3),
                  "uber plan %d: DATE from the read %d", c,
                  (ex[0].flags & (uint32_t)ICO_DF_DATE_DST) != 0);
            CHECK(rd__uber_normal(&k) == (kMask[c] != 0xF), "uber plan %d: the mask normalised", c);
            rd__uber_normalise(&k);
            if (c == 0) {
                first = k;
            }
            CHECK(memcmp(&k, &first, sizeof(k)) == 0,
                  "uber plan %d: another pipeline key than the LERP's", c);
        }
        /* the same passes with the read not in force: the plain keys */
        g_rd.uber = false;
        RdStateBlock s;
        rd__reset_state_block(&s);
        s.ds.test = rd_test_from_gs(RD_TEST_Z_GEQUAL);
        s.ds.abe = 1;
        s.ds.blend = RD_BLEND_CD_SUB_CS_AS;
        RdDrawPass dp[2], ex[4];
        (void)rd__plan_screen_draw(&s, RD_PRIM_TRIANGLES, RD_SPACE_WORLD, RHI_FMT_RGBA8_UNORM,
                                   RHI_FMT_D32F_S8, dp);
        const int ne = rd__expand_dst(dp, 1, RD_BLEND_EXACT_ATTACHMENT, ex);
        CHECK(ne == 1 && ex[0].key.dst == RHI_DST_READ_NONE,
              "attachment read alone: the premultiplied subtract left on the blender");
        g_rd.uber = true;
    }

    /* the sets: fixed-function, then GS state as shader data */
    g_rd.uber = false;
    g_rd.dstMode = RD_BLEND_EXACT_OFF;
    const uint32_t m = rd__enumerate_reachable(fixedSet, RD_PIPELINE_REACHABLE_MAX);
    g_rd.uber = true;
    g_rd.dstMode = RD_BLEND_EXACT_ATTACHMENT;
    const uint32_t n = rd__enumerate_reachable(keys, RD_PIPELINE_REACHABLE_MAX);
    const uint32_t no = rd__enumerate_reachable_overlay(overlay, 64, 0);
    uint32_t famM[RD_KF_COUNT], famN[RD_KF_COUNT];
    (void)rd__pipe_family_counts(fixedSet, m, RD_PIPELINE_REACHABLE_MAX, famM);
    (void)rd__pipe_family_counts(keys, n, RD_PIPELINE_REACHABLE_MAX, famN);
    uint32_t dstKeys = 0, badDst = 0, plainEligible = 0, dup = 0;
    for (uint32_t i = 0; i < n && i < RD_PIPELINE_REACHABLE_MAX; i++) {
        const RdPipeKeyInt *k = &keys[i];
        for (uint32_t j = i + 1; j < n && j < RD_PIPELINE_REACHABLE_MAX; j++) {
            dup += rd__pipe_key_equal(k, &keys[j]);
        }
        if (k->dst == RHI_DST_READ_ATTACHMENT) {
            dstKeys++;
            badDst += k->gs.blend != RD_BLEND_COUNT || k->gs.colorMask != 0xF ||
                      k->gs.nodual != 0 || k->gs.stencil != RD_STENCIL_OFF;
        } else if (rd__uber_key_ok(k) && !keyIn(overlay, no, k)) {
            plainEligible++; /* a plain twin of a key the read draws */
        }
    }
    printf("  uber set (tiler, the pre-pass off, 2.8125x2.41071): %u keys instead of %u (%u "
           "through the colour read)\n    families:",
           n, m, dstKeys);
    for (int f = 0; f < RD_KF_COUNT; f++) {
        printf("%s %s %u (%u)", f ? "," : "", rd__pipe_family_name((RdKeyFamily)f), famN[f],
               famM[f]);
    }
    printf("\n");
    CHECK(n > 0 && n * 4u <= m, "uber set: %u keys against %u (want at least four times fewer)", n,
          m);
    CHECK(n < RD_PIPELINE_REACHABLE_MAX && m < RD_PIPELINE_REACHABLE_MAX,
          "uber set: %u and %u keys under %d", n, m, RD_PIPELINE_REACHABLE_MAX);
    CHECK(famN[RD_KF_DATE] == 0 && famM[RD_KF_DATE] > 0, "uber set: DATE keys %u (fixed %u)",
          famN[RD_KF_DATE], famM[RD_KF_DATE]);
    CHECK(famN[RD_KF_VU] > 0 && famN[RD_KF_VU] * 3u <= famM[RD_KF_VU],
          "uber set: VU keys %u against %u (the four blend paths one: at most a third)",
          famN[RD_KF_VU], famM[RD_KF_VU]);
    CHECK(famN[RD_KF_2D] > 0 && famN[RD_KF_2D] < famM[RD_KF_2D], "uber set: 2D keys %u against %u",
          famN[RD_KF_2D], famM[RD_KF_2D]);
    CHECK(dstKeys > 0 && badDst == 0 && plainEligible == 0 && dup == 0,
          "uber set: %u read keys (%u not normalised), %u plain twins of read keys, %u twice",
          dstKeys, badDst, plainEligible, dup);
    CHECK(famN[RD_KF_FX] < famM[RD_KF_FX],
          "uber set: fx keys %u against %u (the plan's own forms "
          "of a destination-reading sprite unused)",
          famN[RD_KF_FX], famM[RD_KF_FX]);

    for (int i = 0; i < 6; i++) {
        g_rd.fs[kFs[i]] = keepFs[i];
    }
    g_rd.layoutLocal = keepLayout;
    g_rd.profile = keepProfile;
    g_rd.dynDepth = keepD;
    g_rd.dynBlend = keepB;
    rd__set_vu_prepass(keepPrepass);
    g_rd.uber = keepUber;
    g_rd.uberDate = keepUberDate;
    g_rd.uberPremul = keepUberPremul;
    g_rd.dstMode = keepDst;
    g_rd.settings.preset = keepPreset;
    g_rd.sceneSx = keepSx;
    g_rd.sceneSy = keepSy;
}

/* font_sheet_ps's keys in a set only where a scale the bake does not take
 * is drawn (rd_tex.c rd__sheet_shader_in_scene/_in_overlay, issue 188): the
 * menus at the scene's scale, the overlay at the output's height / 448,
 * mfScale's rounding (2.41 is 3, 2.25 is 2).  On a tile-based profile (the
 * 2x bake) at 1x and 2x and a 1008-line output none; at a 3x scene the
 * frame's 8, at a 1080-line output (the reporter's phone) the overlay's 4,
 * every scale with [dev] sheet_shader (10: the overlay's RGBA8 two are the
 * frame's); on a desktop profile (1x baked only) a 2x scene, or a 720-line
 * output's overlay, draws through it.  font_sheet_baked_ps's 10 stay in every set,
 * and the family line's words say which way each went. */
static uint32_t countSheetKeys(uint32_t *depthKeys)
{
    static RdPipeKeyInt k[RD_PIPELINE_REACHABLE_MAX];
    const uint32_t n = rd__enumerate_reachable(k, RD_PIPELINE_REACHABLE_MAX);
    uint32_t c = 0, d = 0, baked = 0;
    for (uint32_t i = 0; i < n && i < RD_PIPELINE_REACHABLE_MAX; i++) {
        c += k[i].fs == RD_FS_FONT_SHEET;
        d += k[i].fs == RD_FS_FONT_SHEET && k[i].depthFmt != RHI_FMT_UNKNOWN;
        baked += k[i].fs == RD_FS_FONT_SHEET_BAKED;
    }
    CHECK(baked == 10, "font_sheet_baked_ps keys %u (10 in every set)", baked);
    if (depthKeys) {
        *depthKeys = d;
    }
    return c;
}

static void testSheetSet(void)
{
    const RdProfile keepProfile = g_rd.profile;
    const float keepSx = g_rd.sceneSx, keepSy = g_rd.sceneSy;
    const uint32_t keepOutH = g_rd.settings.outputHeight;
    const bool keepSheet = g_rd.sheetShader;

    static const struct {
        bool tiler;
        float scale;
        uint32_t outH;
        bool sheet;
        bool scene, overlay;
    } kCase[] = {
        {true, 1.0f, 448u, false, false, false}, {true, 2.11f, 1008u, false, false, false},
        {true, 3.0f, 1008u, false, true, false}, {true, 2.11f, 1080u, false, false, true},
        {true, 1.0f, 448u, true, true, true},    {false, 1.0f, 448u, false, false, false},
        {false, 2.0f, 448u, false, true, false}, {false, 1.0f, 720u, false, false, true},
    };

    for (size_t c = 0; c < sizeof(kCase) / sizeof(kCase[0]); c++) {
        memset(&g_rd.profile, 0, sizeof(g_rd.profile));
        g_rd.profile.tiler = kCase[c].tiler;
        g_rd.profile.sheetBake2x = kCase[c].tiler;
        g_rd.sceneSx = g_rd.sceneSy = kCase[c].scale;
        g_rd.settings.outputHeight = kCase[c].outH;
        g_rd.sheetShader = kCase[c].sheet;
        uint32_t depth = 0;
        const uint32_t n = countSheetKeys(&depth);
        /* the overlay's RGBA8 two are the frame's depthless mask F ones */
        const uint32_t want = kCase[c].scene && kCase[c].overlay ? 10u
                              : kCase[c].scene                   ? 8u
                              : kCase[c].overlay                 ? 4u
                                                                 : 0u;
        char words[160];
        rd__sheet_set_words(words, sizeof(words));
        printf("  sheet set: %s, scene %.2f, output %u lines%s: %u font_sheet_ps keys (%s)\n",
               kCase[c].tiler ? "tile-based" : "desktop", (double)kCase[c].scale, kCase[c].outH,
               kCase[c].sheet ? ", [dev] sheet_shader" : "", n, words);
        CHECK(rd__sheet_shader_in_scene() == kCase[c].scene &&
                  rd__sheet_shader_in_overlay() == kCase[c].overlay,
              "case %zu: in the scene %d, in the overlay %d", c, rd__sheet_shader_in_scene(),
              rd__sheet_shader_in_overlay());
        /* the overlay's 4 are depthless; the frame's 8 hold its 4 with depth */
        CHECK(n == want && depth == (kCase[c].scene ? 4u : 0u),
              "case %zu: %u font_sheet_ps keys (%u with depth), %u expected", c, n, depth, want);
        char wantScene[64], wantOverlay[64];
        snprintf(wantScene, sizeof(wantScene), "the menus' text at %ux %s",
                 rd__sheet_scale_for(kCase[c].scale),
                 kCase[c].scene ? "in the set" : "baked (not in the set)");
        snprintf(wantOverlay, sizeof(wantOverlay), "the overlay's at %ux %s",
                 rd__sheet_scale_for((float)kCase[c].outH / 448.0f),
                 kCase[c].overlay ? "in the set" : "baked (not in the set)");
        CHECK(strstr(words, wantScene) != NULL && strstr(words, wantOverlay) != NULL,
              "case %zu: the line's words: %s (want \"%s\", \"%s\")", c, words, wantScene,
              wantOverlay);
    }
    CHECK(rd__sheet_scale_for(2.41f) == 3u && rd__sheet_scale_for(2.25f) == 2u &&
              rd__sheet_scale_for(0.5f) == 1u && rd__sheet_scale_for(4.8f) == 4u,
          "mfScale's rounding");
    g_rd.profile = keepProfile;
    g_rd.sceneSx = keepSx;
    g_rd.sceneSy = keepSy;
    g_rd.settings.outputHeight = keepOutH;
    g_rd.sheetShader = keepSheet;
}

static void testEnumeration(void)
{
    static RdPipeKeyInt keys[RD_PIPELINE_REACHABLE_MAX];
    uint32_t n = rd__enumerate_reachable(keys, RD_PIPELINE_REACHABLE_MAX);
    const uint32_t ns = rd__enumerate_reachable_screen(keys, RD_PIPELINE_REACHABLE_MAX);
    n = rd__enumerate_reachable(keys, RD_PIPELINE_REACHABLE_MAX);
    printf("  reachable pipelines: %u (screen and post %u, VU programs %u)\n", n, ns, n - ns);
    CHECK(ns > 0 && ns < 400, "reachable screen and post pipelines %u must stay under 400", ns);
    CHECK(n < RD_PIPELINE_REACHABLE_MAX, "reachable pipeline count %u must stay under %d", n,
          RD_PIPELINE_REACHABLE_MAX);
    /* the whole set (683 keys with the triangle passes' plane keys) */
    for (uint32_t i = 0; i < n && i < RD_PIPELINE_REACHABLE_MAX; i++) {
        for (uint32_t j = i + 1; j < n && j < RD_PIPELINE_REACHABLE_MAX; j++) {
            CHECK(!rd__pipe_key_equal(&keys[i], &keys[j]), "duplicate key %u/%u", i, j);
        }
        CHECK(keys[i].gs.atst == RD_ATST_ALWAYS && keys[i].gs.pabe == 0 && keys[i].gs.fba == 0 &&
                  keys[i].gs.afailSplit == 0 && keys[i].gs.date == 0,
              "key %u normalised", i);
    }
    /* font_sheet_ps has font_ps's keys where every scale is drawn through
     * it ([dev] sheet_shader): the overlay's two blends on the two outputs
     * and the frame's text, two blends, with and without depth, colour mask
     * F and 7 (the overlay's RGBA8 keys are the frame's depthless mask F
     * ones: 10 in all) */
    {
        static RdPipeKeyInt all[RD_PIPELINE_REACHABLE_MAX];
        const bool keepSheet = g_rd.sheetShader;
        g_rd.sheetShader = true;
        const uint32_t na = rd__enumerate_reachable(all, RD_PIPELINE_REACHABLE_MAX);
        g_rd.sheetShader = keepSheet;
        uint32_t font = 0, sheet = 0, baked = 0;
        for (uint32_t i = 0; i < na && i < RD_PIPELINE_REACHABLE_MAX; i++) {
            font += all[i].fs == RD_FS_FONT;
            sheet += all[i].fs == RD_FS_FONT_SHEET;
            baked += all[i].fs == RD_FS_FONT_SHEET_BAKED;
        }
        printf("  font_ps keys %u, font_sheet_ps keys %u, font_sheet_baked_ps keys %u\n", font,
               sheet, baked);
        CHECK(font == 10 && sheet == 10 && baked == 10,
              "font_ps keys %u, font_sheet_ps keys %u, font_sheet_baked_ps keys %u (10 each)", font,
              sheet, baked);
    }
    testSheetSet();
    testEnumerationVu(keys);
    testDynamicNormalise(keys);
    testTilerSet(keys);
    testUberSet(keys);
    testAuraBox(keys);
}

/* The native frame's region scale (rd__region_scale, FrameCB g_frame.x):
 * exactly 1 at 4:3 on every target (the region path untouched), 512 / W on a
 * target of a W-wide frame's size and 1 on the others; no scissor or
 * position is scaled. */
static void testRegionScale(void)
{
    const uint32_t keepW = g_rd.gsW, keepH = g_rd.gsH;
    RdTargetRec t;
    memset(&t, 0, sizeof(t));
    g_rd.gsW = 512;
    g_rd.gsH = 448;
    t.w = 512;
    t.h = 448;
    CHECK(rd__region_scale(&t) == 1.0f, "region scale: a 4:3 frame's SCENE is exactly 1 (%g)",
          (double)rd__region_scale(&t));
    g_rd.gsW = 688; /* 16:9 (ico_frame_width_for) */
    t.w = 688;
    CHECK(rd__region_scale(&t) == 512.0f / 688.0f,
          "region scale: a 688-wide frame's target is 512 / 688 (%g)",
          (double)rd__region_scale(&t));
    t.w = 256;
    t.h = 256;
    CHECK(rd__region_scale(&t) == 1.0f, "region scale: a work buffer is 1 (%g)",
          (double)rd__region_scale(&t));
    t.w = 688;
    t.h = 224;
    CHECK(rd__region_scale(&t) == 1.0f, "region scale: DISPLAY's half height is 1 (%g)",
          (double)rd__region_scale(&t));
    CHECK(rd__region_scale(NULL) == 1.0f, "region scale: no target is 1");
    g_rd.gsW = keepW;
    g_rd.gsH = keepH;
}

/* ------------------------------------------------------- the aura filter
 * The model viewer's draw filter (rd_set_draw_filter, open
 * while the viewed object's display list runs) and the mirage's list 8.
 * The Queen's dumps hold list 8's shine materials keyed by her and two
 * GRIDs keyed by other objects (her cloth), which are not in list 1.  A GRID
 * keyed by a second object inside the open window is kept and learned (and
 * kept once the window is closed); a third object's is not; and list 8's
 * state (the AURA_WORK target with SCENE's depth, the Z write), the clear
 * (rd_clear_target and auraInspireBefore's RD_POST_AURA sprite) and the
 * mesh draw keyed by the object survive the filter. */
static const char kQueen, kCloth, kOther;

static void filterGrid(RdKey key)
{
    static float qw[3 * RD_VU_QW_GRID + 4][4];
    RdVuGridDraw d;
    memset(&d, 0, sizeof(d));
    d.qw = (const float (*)[4])qw;
    d.strips = 1;
    d.stripLen = 3;
    d.code = 20;
    rd_draw_vu_grid(&d, key);
}

static void filterWorld(RdKey key)
{
    RdScreenVtx v[2];
    memset(v, 0, sizeof(v));
    v[1].x = v[1].y = 160;
    v[0].q = v[1].q = 1.0f;
    rd_screen_prims(RD_PRIM_SPRITES, v, 2, RD_SPACE_WORLD, 0, key);
}

static int countIn(const RdFrame *f, int l, uint8_t type, RdKey key, int anyKey)
{
    int n = 0;
    for (uint32_t i = 0; f && i < f->lists[l].count; i++) {
        const RdCmd *c = &f->lists[l].cmds[i];
        n += c->type == type &&
             (anyKey || (c->keyLo == (uint32_t)key && c->keyHi == (uint32_t)(key >> 32)));
    }
    return n;
}

static void testAuraFilter(void)
{
    const RdKey queen = RD_KEY(&kQueen, 12, 0), cloth = RD_KEY(&kCloth, 8, 0),
                other = RD_KEY(&kOther, 8, 0);
    const void *own[1] = {&kQueen};
    static const uint8_t zero[4] = {0, 0, 0, 0};
    rd_set_draw_filter(true, own, 1);
    rd_begin_frame();
    /* the viewed object's display list: the filter open */
    rd_draw_filter_open(true);
    rd_select_list(8);
    rd_set_target(rd_target(RD_TARGET_AURA_WORK), rd_target(RD_TARGET_SCENE), 512, 512, 0);
    rd_z_write(1);
    filterWorld(queen);
    filterGrid(cloth); /* drawn by the object, keyed by another */
    rd_draw_filter_open(false);
    /* after the window: staticBlur.c's list 8, an unknown object's grid, the
       learned cloth again */
    rd_select_list(8);
    rd_clear_target(rd_target(RD_TARGET_AURA_WORK), zero, 0, 0);
    {
        RdPostParams p;
        memset(&p, 0, sizeof(p));
        p.rect[0] = p.rect[1] = (float)(0x8000 - 256 * 16);
        p.rect[2] = p.rect[3] = (float)(0x8000 + 256 * 16);
        p.scalar[2] = 1.0f;
        p.exactInt = 1;
        rd_post(RD_POST_AURA, &p);
    }
    rd_set_target(rd_target(RD_TARGET_AURA_WORK), rd_target(RD_TARGET_SCENE), 512, 512, 0);
    rd_z_write(0);
    filterGrid(other);
    filterGrid(cloth);
    filterWorld(queen);
    const RdFrame *f = rd__rec_frame();
    const int grids = countIn(f, 8, RDC_GRID, cloth, 0), lost = countIn(f, 8, RDC_GRID, other, 0);
    const int worlds = countIn(f, 8, RDC_SCREEN, queen, 0);
    const int targets = countIn(f, 8, RDC_TARGET, 0, 1), zw = countIn(f, 8, RDC_ZWRITE, 0, 1);
    const int clears = countIn(f, 8, RDC_CLEAR, 0, 1), posts = countIn(f, 8, RDC_POST_STUB, 0, 1);
    rd_end_frame(0);
    rd_set_draw_filter(false, NULL, 0);
    CHECK(grids == 2, "aura filter: the cloth's GRID kept in the window and after it (%d of 2)",
          grids);
    CHECK(lost == 0, "aura filter: an unknown object's GRID left out (%d)", lost);
    CHECK(worlds == 2, "aura filter: the object's own draws kept (%d of 2)", worlds);
    CHECK(
        targets == 2 && zw >= 2 && clears == 1 && posts == 1, /* and the list head's default */
        "aura filter: list 8's targets %d (2), Z writes %d (2 + the head's), clear %d (1), aura sprite %d (1)",
        targets, zw, clears, posts);
}

/* The render pass ops of a synthetic frame (clear -> draw ->
 * present).  The clear is not a pass of its own: the draw's pass takes it as
 * its load op (rd__take_pending_clear, as rd_replay.c beginPass), so the
 * scene's colour and depth open with CLEAR and are stored (a zeroed
 * RhiRenderPassDesc: RHI_STORE_STORE; the depth is kept, since a keep
 * replay of the frame and the dumps read it after the frame).  A pass that
 * cannot take the clear (another target, the cleared depth absent or not
 * loaded) leaves its loads as asked. */
typedef struct PassWalk {
    RdPendingClear pend;
    int draws, taken;
    RhiLoadOp colorLoad, depthLoad;
} PassWalk;

static void onPassCmd(void *user, int list, uint32_t index, const RdCmd *c, const RdStateBlock *s)
{
    PassWalk *w = user;
    (void)list;
    (void)index;
    if (c->type == RDC_CLEAR) {
        memset(&w->pend, 0, sizeof(w->pend));
        w->pend.target = c->u[0];
        w->pend.depth = c->b[4] != 0;
    } else if (c->type == RDC_SCREEN) {
        RhiLoadOp cl = RHI_LOAD_LOAD, dl = RHI_LOAD_LOAD;
        if (rd__take_pending_clear(&w->pend, s->color, s->depth, &cl, &dl)) {
            w->taken++;
            w->pend.target = 0;
        }
        if (w->draws++ == 0) {
            w->colorLoad = cl;
            w->depthLoad = dl;
        }
    }
}

static void testPassOps(void)
{
    static const uint8_t bg[4] = {10, 20, 30, 0x80};
    const RdTarget scene = rd_target(RD_TARGET_SCENE);
    rd_begin_frame();
    rd_select_list(0);
    rd_set_target(scene, scene, 512, 448, 0);
    rd_clear_target(scene, bg, 1, 0);
    draw(1);
    draw(2);
    rd_end_frame(0);
    const RdFrame *f = rd__last_frame();
    PassWalk w;
    memset(&w, 0, sizeof(w));
    RdStateBlock st = f->startState;
    rd__walk(f, (int)f->keep, &st, onPassCmd, &w);
    CHECK(w.draws == 2 && w.taken == 1, "pass ops: %d draws, %d took the clear", w.draws, w.taken);
    CHECK(w.colorLoad == RHI_LOAD_CLEAR && w.depthLoad == RHI_LOAD_CLEAR,
          "pass ops: the first draw's pass loads colour %d, depth %d (CLEAR expected)",
          (int)w.colorLoad, (int)w.depthLoad);
    RhiRenderPassDesc p;
    memset(&p, 0, sizeof(p));
    CHECK(RHI_STORE_STORE == 0 && p.color[0].store == RHI_STORE_STORE &&
              p.depth.store == RHI_STORE_STORE && p.depth.stencilStore == RHI_STORE_STORE,
          "pass ops: a zeroed pass stores colour, depth and stencil");

    /* the cases that keep their loads */
    RdPendingClear pc;
    memset(&pc, 0, sizeof(pc));
    RhiLoadOp cl = RHI_LOAD_LOAD, dl = RHI_LOAD_LOAD;
    CHECK(!rd__take_pending_clear(&pc, 5, 5, &cl, &dl) && cl == RHI_LOAD_LOAD,
          "pass ops: nothing pending");
    pc.target = 5;
    pc.depth = 1;
    CHECK(!rd__take_pending_clear(&pc, 6, 5, &cl, &dl) && cl == RHI_LOAD_LOAD &&
              dl == RHI_LOAD_LOAD,
          "pass ops: another colour target");
    CHECK(!rd__take_pending_clear(&pc, 5, 0, &cl, &dl) && cl == RHI_LOAD_LOAD,
          "pass ops: the cleared depth not bound");
    CHECK(!rd__take_pending_clear(&pc, 5, 6, &cl, &dl) && cl == RHI_LOAD_LOAD,
          "pass ops: another depth bound");
    dl = RHI_LOAD_DONT_CARE;
    CHECK(!rd__take_pending_clear(&pc, 5, 5, &cl, &dl) && cl == RHI_LOAD_LOAD,
          "pass ops: the depth not loaded");
    dl = RHI_LOAD_LOAD;
    cl = RHI_LOAD_CLEAR;
    CHECK(!rd__take_pending_clear(&pc, 5, 5, &cl, &dl) && cl == RHI_LOAD_CLEAR &&
              dl == RHI_LOAD_LOAD,
          "pass ops: a pass clearing on its own");
    /* a colour-only clear: any depth (or none) loads as asked */
    pc.depth = 0;
    cl = RHI_LOAD_LOAD;
    CHECK(rd__take_pending_clear(&pc, 5, 6, &cl, &dl) && cl == RHI_LOAD_CLEAR &&
              dl == RHI_LOAD_LOAD,
          "pass ops: a colour-only clear with another depth");
    cl = RHI_LOAD_LOAD;
    CHECK(rd__take_pending_clear(&pc, 5, 5, &cl, &dl) && cl == RHI_LOAD_CLEAR &&
              dl == RHI_LOAD_LOAD,
          "pass ops: a colour-only clear keeps its own depth loaded");
}

/* The stencil's ops through a frame with the shadow count (clear -> draw ->
 * shadow reset -> volumes -> resolve -> draw), walked as rd_replay.c opens
 * its passes: beginPass's loads (rd__take_pending_clear, then rd__stencil_ops
 * on the pass's depth), a pending clear or shadow reset not taken recorded
 * as its own pass before the next one (endPass), the reset opening the
 * window and the end of the resolve's pass closing it.  Outside the window
 * the stencil is not stored and loads DONT_CARE, a CLEAR staying CLEAR;
 * inside it loads and stores.  The reset is no pass of its own:
 * the volumes' pass clears the stencil as its load op, one pass fewer than
 * with the reset recorded alone (fold 0). */
#define SW_MAX 16

typedef struct StencilWalk {
    int fold;
    RdStencilWindow w;
    RdPendingClear pend;
    int open;
    uint32_t passColor, passDepth;
    int passes, resets;
    RhiLoadOp load[SW_MAX];
    RhiStoreOp store[SW_MAX];
    char what[SW_MAX]; /* C clear, D draw, R reset, V volumes, S resolve */
} StencilWalk;

static void swRecord(StencilWalk *w, char what, RhiLoadOp load, RhiStoreOp store)
{
    if (w->passes < SW_MAX) {
        w->load[w->passes] = load;
        w->store[w->passes] = store;
        w->what[w->passes] = what;
    }
    w->passes++;
}

/* endPass: the pass closes, a clear or reset still pending is recorded */
static void swEnd(StencilWalk *w)
{
    w->open = 0;
    if (w->pend.target) {
        RhiLoadOp sl;
        RhiStoreOp ss;
        rd__stencil_ops(&w->w, w->pend.depth ? w->pend.target : 0, true, RHI_LOAD_CLEAR, &sl, &ss);
        w->pend.target = 0;
        swRecord(w, 'C', sl, ss);
    }
    if (w->w.clearFor) {
        swRecord(w, 'R', RHI_LOAD_CLEAR, RHI_STORE_STORE);
        w->w.clearFor = 0;
    }
}

static int swWhole(uint32_t cid, uint32_t did)
{
    const RdTargetRec *c = rd__target_rec(cid), *d = rd__target_rec(did);
    return c && d && c->tw == d->tw && c->th == d->th;
}

/* beginPass on colour cid and depth did (0: none) */
static void swBegin(StencilWalk *w, char what, uint32_t cid, uint32_t did, RhiLoadOp colorLoad,
                    RhiLoadOp depthLoad)
{
    if (rd__take_pending_clear(&w->pend, cid, did, &colorLoad, &depthLoad)) {
        w->pend.target = 0;
    }
    RhiLoadOp sl = RHI_LOAD_LOAD;
    RhiStoreOp ss = RHI_STORE_STORE;
    if (did) {
        rd__stencil_ops(&w->w, did, swWhole(cid, did), depthLoad, &sl, &ss);
    }
    swEnd(w);
    swRecord(w, what, sl, ss);
    w->open = 1;
    w->passColor = cid;
    w->passDepth = did;
}

static void onStencilCmd(void *user, int list, uint32_t index, const RdCmd *c,
                         const RdStateBlock *s)
{
    StencilWalk *w = user;
    (void)list;
    (void)index;
    const RdTargetRec *td = rd__target_rec(s->depth);
    const uint32_t did = td && td->withDepth ? s->depth : 0;
    switch (c->type) {
    case RDC_CLEAR:
        swEnd(w);
        memset(&w->pend, 0, sizeof(w->pend));
        w->pend.target = c->u[0];
        w->pend.depth = c->b[4] != 0;
        break;
    case RDC_SCREEN:
    case RDC_SHADOW_STRIP:
        if (!w->open || w->passColor != s->color || w->passDepth != did) {
            swBegin(w, c->type == RDC_SCREEN ? 'D' : 'V', s->color, did, RHI_LOAD_LOAD,
                    RHI_LOAD_LOAD);
        }
        break;
    case RDC_SHADOW_RESET:
        swEnd(w);
        w->resets++;
        rd__stencil_open(&w->w, did);
        if (w->fold) {
            w->w.clearFor = did;
        } else {
            swRecord(w, 'R', RHI_LOAD_CLEAR, RHI_STORE_STORE);
        }
        break;
    case RDC_SHADOW_RESOLVE:
        swBegin(w, 'S', s->color, did, RHI_LOAD_CLEAR, RHI_LOAD_LOAD);
        swEnd(w);
        rd__stencil_close(&w->w, did);
        break;
    default:
        break;
    }
}

static void testStencilOps(void)
{
    static const uint8_t bg[4] = {10, 20, 30, 0x80};
    const RdTarget scene = rd_target(RD_TARGET_SCENE);
    const RdTargetRec *sr = rd__target_rec(scene.id);
    if (!sr || !sr->withDepth) {
        CHECK(0, "stencil ops: SCENE without depth");
        return;
    }
    const uint32_t gw = sr->w, gh = sr->h;
    rd_begin_frame();
    rd_select_list(0);
    rd_set_target(scene, scene, gw, gh, 0);
    rd_clear_target(scene, bg, 1, 0);
    draw(1);
    rd_select_list(3);
    const RdTarget cnt = rd_shadow_count_target(gw, gh);
    rd_set_target(cnt, scene, gw, gh, 0);
    rd_z_write(0);
    rd_test_gs(0x30000);
    rd_texture_off();
    rd_shadow_reset();
    rd_test_gs(0x50000);
    {
        RdScreenVtx t[3];
        const int8_t sign[1] = {1};
        memset(t, 0, sizeof(t));
        t[1].x = 64 * 16;
        t[2].y = 64 * 16;
        rd_shadow_tris(t, sign, 1, RD_KEY(4, 0, 0));
    }
    rd_shadow_resolve();
    rd_set_target(scene, scene, gw, gh, 0);
    draw(2);
    rd_end_frame(0);
    const RdFrame *f = rd__last_frame();
    CHECK(swWhole(cnt.id, scene.id), "stencil ops: the count target has SCENE's size");

    StencilWalk w, before;
    memset(&w, 0, sizeof(w));
    w.fold = 1;
    RdStateBlock st = f->startState;
    rd__walk(f, (int)f->keep, &st, onStencilCmd, &w);
    swEnd(&w);
    memset(&before, 0, sizeof(before));
    st = f->startState;
    rd__walk(f, (int)f->keep, &st, onStencilCmd, &before);
    swEnd(&before);

    CHECK(w.resets == 1 && w.passes == 4 && before.passes == 5 &&
              before.passes - w.passes == w.resets,
          "stencil ops: %d passes, %d with the reset as its own pass, %d resets (4, 5, 1)",
          w.passes, before.passes, w.resets);
    static const char whats[] = "DVSD";
    static const RhiLoadOp loads[] = {RHI_LOAD_CLEAR, RHI_LOAD_CLEAR, RHI_LOAD_LOAD,
                                      RHI_LOAD_DONT_CARE};
    static const RhiStoreOp stores[] = {RHI_STORE_DONT_CARE, RHI_STORE_STORE, RHI_STORE_STORE,
                                        RHI_STORE_DONT_CARE};
    for (int i = 0; i < 4 && i < w.passes; i++) {
        CHECK(w.what[i] == whats[i] && w.load[i] == loads[i] && w.store[i] == stores[i],
              "stencil ops: pass %d is %c, stencil load %d store %d (%c, %d, %d expected)", i,
              w.what[i], (int)w.load[i], (int)w.store[i], whats[i], (int)loads[i], (int)stores[i]);
    }
    /* before: the reset's own pass clears and stores, the volumes load */
    CHECK(before.passes == 5 && before.what[1] == 'R' && before.load[1] == RHI_LOAD_CLEAR &&
              before.store[1] == RHI_STORE_STORE && before.what[2] == 'V' &&
              before.load[2] == RHI_LOAD_LOAD && before.store[2] == RHI_STORE_STORE,
          "stencil ops: with the reset as its own pass, reset CLEAR/STORE then volumes LOAD/STORE");

    /* a reset with no volumes (frames without a shadow volume): the
     * resolve's pass takes it and reads the cleared stencil */
    rd_begin_frame();
    rd_select_list(3);
    const RdTarget cnt2 = rd_shadow_count_target(gw, gh);
    rd_set_target(cnt2, scene, gw, gh, 0);
    rd_shadow_reset();
    rd_shadow_resolve();
    rd_end_frame(0);
    f = rd__last_frame();
    memset(&w, 0, sizeof(w));
    w.fold = 1;
    st = f->startState;
    rd__walk(f, (int)f->keep, &st, onStencilCmd, &w);
    swEnd(&w);
    CHECK(w.passes == 1 && w.what[0] == 'S' && w.load[0] == RHI_LOAD_CLEAR &&
              w.store[0] == RHI_STORE_STORE,
          "stencil ops: reset -> resolve is one pass, %d (1), the resolve's with stencil CLEAR "
          "and STORE",
          w.passes);

    /* the rule's other cases */
    RdStencilWindow sw;
    memset(&sw, 0, sizeof(sw));
    rd__stencil_open(&sw, 7);
    sw.clearFor = 7;
    RhiLoadOp sl;
    RhiStoreOp ss;
    CHECK(!rd__stencil_ops(&sw, 7, false, RHI_LOAD_LOAD, &sl, &ss) && sw.clearFor == 7 &&
              sl == RHI_LOAD_LOAD && ss == RHI_STORE_STORE,
          "stencil ops: a pass not covering the depth leaves the reset pending, loads and stores");
    CHECK(!rd__stencil_ops(&sw, 8, true, RHI_LOAD_LOAD, &sl, &ss) && sw.clearFor == 7 &&
              sl == RHI_LOAD_DONT_CARE && ss == RHI_STORE_DONT_CARE,
          "stencil ops: another depth neither loads nor stores, the reset stays pending");
    CHECK(!rd__stencil_ops(&sw, 8, true, RHI_LOAD_CLEAR, &sl, &ss) && sl == RHI_LOAD_CLEAR &&
              ss == RHI_STORE_DONT_CARE,
          "stencil ops: a depth clear outside the window still clears the stencil");
    CHECK(rd__stencil_ops(&sw, 7, true, RHI_LOAD_CLEAR, &sl, &ss) && sw.clearFor == 0 &&
              sl == RHI_LOAD_CLEAR && ss == RHI_STORE_STORE,
          "stencil ops: the live depth's pass takes the reset");

    /* two depths' windows interleaved (reset 7, reset 9, then 7's volumes
     * and resolve, then 9's): each depth keeps its own count, loaded and
     * stored until its own resolve */
    memset(&sw, 0, sizeof(sw));
    rd__stencil_open(&sw, 7);
    rd__stencil_open(&sw, 9);
    CHECK(!rd__stencil_ops(&sw, 7, true, RHI_LOAD_LOAD, &sl, &ss) && sl == RHI_LOAD_LOAD &&
              ss == RHI_STORE_STORE,
          "stencil ops: a reset on another depth leaves the first depth's count loaded and stored");
    rd__stencil_close(&sw, 7);
    CHECK(!rd__stencil_ops(&sw, 7, true, RHI_LOAD_LOAD, &sl, &ss) && sl == RHI_LOAD_DONT_CARE &&
              ss == RHI_STORE_DONT_CARE,
          "stencil ops: the first depth's window closes at its own resolve");
    CHECK(!rd__stencil_ops(&sw, 9, true, RHI_LOAD_LOAD, &sl, &ss) && sl == RHI_LOAD_LOAD &&
              ss == RHI_STORE_STORE,
          "stencil ops: the second depth stays live after the first one's resolve");
    rd__stencil_close(&sw, 9);
    CHECK(!rd__stencil_live(&sw, 7) && !rd__stencil_live(&sw, 9) && !rd__stencil_live(&sw, 0),
          "stencil ops: both windows closed");
    /* more live depths than the window holds: every depth counts as live */
    for (uint32_t d = 1; d <= RD_STENCIL_LIVE_MAX + 1; d++) {
        rd__stencil_open(&sw, d);
    }
    CHECK(sw.spill && rd__stencil_live(&sw, 100) && !rd__stencil_live(&sw, 0),
          "stencil ops: a spilled window treats every depth as live");
}

/* The DATE snapshot's area.  rd_perf_test's list 4 (four 40 x 60 DATE
 * sprites on SCENE, each writing alpha) and a sprite larger than the target,
 * walked as rd_replay.c replays them: each DATE draw's area from
 * rd__screen_area, the retake decision from rd__date_retake with the write
 * serial bumped after every draw (each writes alpha, as there).  A sprite's
 * area is its box padded by two GS pixels, not the target; the large one
 * is the target inside the scissor; four snapshots for the four sprites
 * (rd_perf_test's dateSnapshots is unchanged), one more for the large one. */
#define DA_W 512
#define DA_H 448

typedef struct DateWalk {
    const RdFrame *f;
    int draws, takes;
    uint32_t heldFor, heldSerial, serial;
    RhiRect held, area[8];
    int got[8];
} DateWalk;

static void onDateCmd(void *user, int list, uint32_t index, const RdCmd *c, const RdStateBlock *s)
{
    DateWalk *w = user;
    (void)list;
    (void)index;
    if (c->type != RDC_SCREEN || s->ds.test.date == RD_DATE_OFF || w->draws >= 8) {
        return;
    }
    const RdTargetRec *tc = rd__target_rec(s->color);
    const RdScreenVtx *v = (const RdScreenVtx *)(w->f->payload + c->u[0]);
    const int i = w->draws++;
    w->got[i] = tc && rd__screen_area(tc, s, v, c->u[1], 0, 0, &w->area[i]);
    RhiRect take;
    if (tc && rd__date_retake(w->heldFor, w->heldSerial, &w->held, s->color, w->serial,
                              w->got[i] ? &w->area[i] : NULL, tc->tw, tc->th, &take)) {
        w->takes++;
        w->heldFor = s->color;
        w->heldSerial = w->serial;
        w->held = take;
    }
    w->serial++; /* the sprite writes alpha */
}

static RdScreenVtx daVtx(int x, int y)
{
    RdScreenVtx v;
    memset(&v, 0, sizeof(v));
    v.x = (2048 - DA_W / 2 + x) * 16;
    v.y = (2048 - DA_H / 2 + y) * 16;
    v.z = 0x2000000u;
    v.q = 1.0f;
    v.rgba[0] = v.rgba[1] = v.rgba[2] = 200;
    v.rgba[3] = 0x80;
    return v;
}

static void testDateArea(void)
{
    const RdTarget scene = rd_target(RD_TARGET_SCENE);
    rd_begin_frame();
    rd_select_list(4);
    rd_set_target(scene, scene, DA_W, DA_H, RD_TARGET_OFFSET);
    rd_test_gs(0x5C000); /* DATE on, Z GEQUAL (rd_perf_test's list 4) */
    for (int i = 0; i < 4; i++) {
        RdScreenVtx q[2] = {daVtx(100 + i * 50, 100), daVtx(140 + i * 50, 160)};
        rd_texture_off();
        rd_screen_prims(RD_PRIM_SPRITES, q, 2, RD_SPACE_WORLD, 0, 0);
    }
    {
        RdScreenVtx q[2] = {daVtx(-50, -50), daVtx(DA_W + 100, DA_H + 100)};
        rd_screen_prims(RD_PRIM_SPRITES, q, 2, RD_SPACE_WORLD, 0, 0);
    }
    rd_end_frame(0);
    const RdFrame *f = rd__last_frame();
    DateWalk w;
    memset(&w, 0, sizeof(w));
    w.f = f;
    RdStateBlock st = f->startState;
    rd__walk(f, (int)f->keep, &st, onDateCmd, &w);
    const RdTargetRec *tc = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
    CHECK(tc && tc->sx == 1.0f && tc->sy == 1.0f, "date area: SCENE at 1x in the record-only rd");
    CHECK(w.draws == 5, "date area: %d DATE draws walked (5)", w.draws);
    if (!tc || w.draws != 5) {
        return;
    }
    for (int i = 0; i < 4; i++) {
        const RhiRect a = w.area[i];
        CHECK(w.got[i] && a.x == 98 + i * 50 && a.y == 98 && a.w == 45 && a.h == 65,
              "date area: sprite %d (%d,100)-(%d,160) takes (%d,%d) %ux%u, the padded box "
              "(%d,98) 45x65 expected",
              i, 100 + i * 50, 140 + i * 50, a.x, a.y, a.w, a.h, 98 + i * 50);
        CHECK(a.w < tc->tw && a.h < tc->th, "date area: sprite %d's area is not the %ux%u target",
              i, tc->tw, tc->th);
    }
    const uint32_t cw = tc->tw < DA_W ? tc->tw : DA_W, ch = tc->th < DA_H ? tc->th : DA_H;
    CHECK(w.got[4] && w.area[4].x == 0 && w.area[4].y == 0 && w.area[4].w == cw &&
              w.area[4].h == ch,
          "date area: the large sprite takes (%d,%d) %ux%u, the target in the scissor %ux%u",
          w.area[4].x, w.area[4].y, w.area[4].w, w.area[4].h, cw, ch);
    CHECK(w.takes == 5, "date area: %d snapshots for 4 alpha-writing sprites and the large one (5)",
          w.takes);

    /* the retake rule: the same target and serial reuse a snapshot that holds
     * the area, and retake the whole target for one it does not */
    const RhiRect held = {98, 98, 45, 65}, inner = {100, 100, 40, 60}, other = {148, 98, 45, 65};
    RhiRect take = {0, 0, 0, 0};
    CHECK(!rd__date_retake(7, 3, &held, 7, 3, &inner, 512, 448, &take),
          "date retake: an area inside the snapshot reuses it");
    CHECK(rd__date_retake(7, 3, &held, 7, 3, &other, 512, 448, &take) && take.x == 0 &&
              take.y == 0 && take.w == 512 && take.h == 448,
          "date retake: another area at the same serial takes the whole target");
    CHECK(rd__date_retake(7, 3, &held, 7, 4, &inner, 512, 448, &take) && take.x == 100 &&
              take.w == 40,
          "date retake: a new serial takes the draw's area");
    CHECK(rd__date_retake(7, 3, &held, 8, 3, NULL, 512, 448, &take) && take.w == 512 &&
              take.h == 448,
          "date retake: another target without an area takes it whole");

    /* AA1 pads one pixel more; the UI mirror flips the box about the centre */
    RdScreenVtx q[2] = {daVtx(100, 100), daVtx(140, 160)};
    RdStateBlock s = f->startState;
    s.gsW = DA_W;
    s.gsH = DA_H;
    s.scissor[0] = s.scissor[1] = 0;
    s.scissor[2] = DA_W - 1;
    s.scissor[3] = DA_H - 1;
    RhiRect a;
    CHECK(rd__screen_area(tc, &s, q, 2, 0, 1, &a) && a.x == 97 && a.w == 47,
          "date area: AA1 pads three pixels: (%d) %u wide, (97) 47 expected", a.x, a.w);
    CHECK(rd__screen_area(tc, &s, q, 2, 1, 0, &a) && a.x == (int32_t)tc->w - 1 - 142 && a.w == 45,
          "date area: mirrored to (%d) %u wide, (%d) 45 expected", a.x, a.w,
          (int32_t)tc->w - 1 - 142);
}

/* ---- the pass area (rd_pass_area.c) ---- */
#include "rd_state_pass_area_test.inc"

/* ---- the fallback's VU set (rd_pipeline.c rd__vu_set_choose) ---- */
static RhiLimits vuSetLimits(uint32_t vendor, const char *driverText, const char *row)
{
    RhiLimits lim;
    memset(&lim, 0, sizeof(lim));
    lim.vendorId = vendor;
    lim.driverText = driverText;
    lim.vuFallbackPlain = row;
    return lim;
}

static void testVuSetPolicy(void)
{
    static const char kTurnipWhy[] =
        "(Turnip driver: the extended set's clipped triangles showed a stray vertex there, issue "
        "163; [dev] vu_set = extended asks for the extended one)";
    RdVuSetChoice c;
    /* the stock Adreno 740: the device table's row adreno-740-qualcomm */
    RhiLimits lim = vuSetLimits(0x5143u,
                                "device 5143:43050a01; driver Qualcomm Technologies Inc. Adreno "
                                "Vulkan Driver, version 512.676.53",
                                "Adreno 740, issue 107");
    rd__vu_set_choose(&lim, false, false, "", &c);
    CHECK(c.plain && !c.overridden && strcmp(c.kind, "plain set by the device table") == 0 &&
              strcmp(c.why, "on this device (Adreno 740, issue 107)") == 0,
          "vu set: the stock Adreno 740: plain %d, \"%s\" \"%s\"", c.plain, c.kind, c.why);
    /* the device's plain set keeps the side bands off (issue 163) */
    CHECK(c.noBeside, "vu set: the stock Adreno 740: side bands not off");
    rd__vu_set_choose(&lim, false, true, "", &c);
    CHECK(!c.plain && c.overridden && strstr(c.kind, "ICO_RD_VU_EXTENDED=1") != NULL &&
              strcmp(c.why, "on this device (Adreno 740, issue 107)") == 0,
          "vu set: the stock Adreno 740 with ICO_RD_VU_EXTENDED=1: plain %d, overridden %d",
          c.plain, c.overridden);
    CHECK(!c.noBeside, "vu set: the stock Adreno 740 overridden: side bands still off");
    /* Qualcomm's own driver on a GPU without a row */
    lim = vuSetLimits(0x5143u,
                      "device 5143:43050b00; driver Qualcomm Technologies Inc. Adreno Vulkan "
                      "Driver, version 512.744.0",
                      NULL);
    rd__vu_set_choose(&lim, false, false, "", &c);
    CHECK(!c.plain && !c.overridden && c.why[0] == '\0',
          "vu set: Qualcomm's driver without a row: plain %d \"%s\"", c.plain, c.why);
    CHECK(!c.noBeside, "vu set: Qualcomm's driver without a row: side bands off");
    /* Turnip: the driver name as Mesa writes it, and as the issue 163
     * tablet's line has it (the same Adreno 740 chip id, no table row: the
     * row is Qualcomm's own driver only) */
    static const char *const turnip[] = {
        "turnip Mesa driver",
        "device 5143:43050a01; driver Turnip Mesa 26.3.0-devel (git-a995eaeda4), version 26.2.99",
    };
    for (size_t i = 0; i < sizeof(turnip) / sizeof(turnip[0]); i++) {
        lim = vuSetLimits(0x5143u, turnip[i], NULL);
        CHECK(rd__driver_is_turnip(&lim), "vu set: \"%s\" is not Turnip", turnip[i]);
        rd__vu_set_choose(&lim, false, false, "", &c);
        CHECK(c.plain && !c.overridden && strcmp(c.kind, "plain set") == 0 &&
                  strcmp(c.why, kTurnipWhy) == 0 &&
                  strcmp(c.brief, "Turnip driver, issue 163") == 0,
              "vu set: \"%s\": plain %d, \"%s\" \"%s\"", turnip[i], c.plain, c.kind, c.why);
        CHECK(c.noBeside, "vu set: \"%s\": side bands not off (issue 163)", turnip[i]);
        /* the dev override still wins */
        rd__vu_set_choose(&lim, false, true, "", &c);
        CHECK(!c.plain && c.overridden &&
                  strcmp(c.kind, "extended set by [dev] (vu_set = extended, "
                                 "ICO_RD_VU_SET=extended or ICO_RD_VU_EXTENDED=1)") == 0 &&
                  strcmp(c.why, kTurnipWhy) == 0,
              "vu set: \"%s\" with ICO_RD_VU_EXTENDED=1: plain %d, overridden %d, \"%s\"",
              turnip[i], c.plain, c.overridden, c.kind);
        CHECK(!c.noBeside, "vu set: \"%s\" overridden: side bands still off", turnip[i]);
    }

    /* a Turnip build that renamed itself keeps Mesa's driver id (issue 209:
     * "PurpleVK public driver", VK_DRIVER_ID_MESA_TURNIP 18): Turnip by the id,
     * as rhi_driver_is_qualcomm_proprietary reads it; Qualcomm's own driver
     * (id 8) with the same chip is not */
    lim = vuSetLimits(0x5143u,
                      "device 5143:43050a01; driver PurpleVK public driver PurpleVK 26.3.0-devel "
                      "(git-62ac221a33), version 26.2.99",
                      NULL);
    CHECK(!rd__driver_is_turnip(&lim), "vu set: PurpleVK without its driver id taken for Turnip");
    lim.driverId = 18u;
    CHECK(rd__driver_is_turnip(&lim), "vu set: PurpleVK (driver id 18) is not Turnip");
    rd__vu_set_choose(&lim, false, false, "", &c);
    CHECK(c.plain && strcmp(c.why, kTurnipWhy) == 0 && c.noBeside,
          "vu set: PurpleVK (driver id 18): plain %d, \"%s\"", c.plain, c.why);
    lim = vuSetLimits(0x5143u,
                      "device 5143:43050a01; driver Qualcomm Technologies Inc. Adreno Vulkan "
                      "Driver, version 512.744.0",
                      NULL);
    lim.driverId = 8u;
    CHECK(!rd__driver_is_turnip(&lim), "vu set: Qualcomm's driver (id 8) taken for Turnip");

    /* the desktop drivers */
    static const struct {
        uint32_t vendor;
        const char *text;
    } desk[] = {
        {0x10005u, "device 10005:0000; driver llvmpipe Mesa 25.0.7-2 (LLVM 19.1.7), version 0.0.1"},
        {0x1002u, "device 1002:744c; driver radv Mesa 25.0.7-2 (LLVM 19.1.7), version 25.0.7"},
        {0x10DEu, "device 10de:2684; driver NVIDIA 570.153.02, version 570.153.2.0"},
    };

    for (size_t i = 0; i < sizeof(desk) / sizeof(desk[0]); i++) {
        lim = vuSetLimits(desk[i].vendor, desk[i].text, NULL);
        CHECK(!rd__driver_is_turnip(&lim), "vu set: \"%s\" taken for Turnip", desk[i].text);
        rd__vu_set_choose(&lim, false, false, "", &c);
        CHECK(!c.plain && !c.overridden && c.why[0] == '\0' &&
                  strncmp(c.kind, "extended set (no device-table row", 33) == 0,
              "vu set: \"%s\": plain %d, \"%s\"", desk[i].text, c.plain, c.kind);
        rd__vu_set_choose(&lim, true, false, "", &c);
        CHECK(c.plain &&
                  strcmp(c.why, "(vu_set = plain: ICO_RD_VU_SET=plain or ICO_RD_VU_PLAIN=1)") ==
                      0 &&
                  strcmp(c.kind, "plain set by [dev]") == 0 &&
                  strcmp(c.brief, "[dev] vu_set = plain") == 0,
              "vu set: \"%s\" with ICO_RD_VU_PLAIN=1: plain %d, \"%s\"", desk[i].text, c.plain,
              c.why);
        /* the [dev] A/B and a lost start keep the side bands */
        CHECK(!c.noBeside, "vu set: \"%s\" with ICO_RD_VU_PLAIN=1: side bands off", desk[i].text);
        rd__vu_set_choose(&lim, false, false, "a lost start", &c);
        CHECK(c.plain && strcmp(c.why, "(a lost start)") == 0 &&
                  strcmp(c.kind, "plain set after a lost start") == 0,
              "vu set: \"%s\" after the host's reason: plain %d, \"%s\"", desk[i].text, c.plain,
              c.why);
        CHECK(!c.noBeside, "vu set: \"%s\" after a lost start: side bands off", desk[i].text);
        rd__vu_set_choose(&lim, true, true, "a lost start", &c);
        CHECK(!c.plain && c.overridden, "vu set: \"%s\" both settings: plain %d", desk[i].text,
              c.plain);
    }
    /* the profile line's Turnip note: the Mesa version when the driver names
     * one (the issue 163 tablet's "Mesa 26.3.0-devel (git-a995eaeda4)"), a
     * line saying it names none, and nothing off Turnip */
    {
        char note[128];
        RhiMesaVersion mv;
        rhi_mesa_version_parse("turnip Mesa driver", "Mesa 26.3.0-devel (git-a995eaeda4)", &mv);
        lim = vuSetLimits(0x5143u, turnip[1], NULL);
        lim.mesa = mv;
        rd__turnip_note(&lim, note, sizeof(note));
        CHECK(strcmp(note, "; turnip: Mesa 26.3.0-devel") == 0, "turnip note: \"%s\"", note);
        lim.mesa.known = 0;
        rd__turnip_note(&lim, note, sizeof(note));
        CHECK(strcmp(note, "; turnip: Mesa version not named by the driver") == 0,
              "turnip note without a version: \"%s\"", note);
        lim = vuSetLimits(0x5143u,
                          "device 5143:43050a01; driver Qualcomm Technologies Inc. Adreno Vulkan "
                          "Driver, version 512.676.53",
                          NULL);
        rd__turnip_note(&lim, note, sizeof(note));
        CHECK(note[0] == '\0', "turnip note on Qualcomm's driver: \"%s\"", note);
        rd__turnip_note(NULL, note, sizeof(note));
        CHECK(note[0] == '\0', "turnip note without limits");
    }
    /* no device's limits: the extended set */
    rd__vu_set_choose(NULL, false, false, NULL, &c);
    CHECK(!c.plain && !rd__driver_is_turnip(NULL), "vu set: no limits: plain %d", c.plain);
}

/* rd__frame_payload zeroes the alignment gap before an append: a reused
 * frame's buffer keeps the last frame's bytes there otherwise, and a dump
 * (rd__dump_frame) writes the payload whole, so the same frame would give
 * different bytes by what the heap or the slot held before */
static void testPayloadPad(void)
{
    RdFrame f;
    memset(&f, 0, sizeof(f));
    uint8_t junk[64];
    memset(junk, 0xA5, sizeof(junk));
    (void)rd__frame_payload(&f, junk, sizeof(junk));
    f.payloadSize = 0; /* the slot reused (rd__frame_reset), its bytes kept */
    const uint8_t three[3] = {1, 2, 3};
    const uint32_t a = rd__frame_payload(&f, three, sizeof(three));
    const uint32_t b = rd__frame_payload(&f, three, sizeof(three));
    int gap = 0;
    for (uint32_t i = 3; i < b; i++) {
        gap += f.payload[i] != 0;
    }
    CHECK(a == 0 && b == 8 && gap == 0 && f.payloadSize == 11 &&
              memcmp(f.payload + b, three, sizeof(three)) == 0,
          "payload gap: offsets %u %u, %d stale byte(s) between them", a, b, gap);
    rd__frame_free(&f);
}

/* ---- the aura's feedback read as a measurement (rd_aura_kernel.c) ---- */
static void testAuraKernelPick(void)
{
    const uint32_t steps = 591u * 4096u + 270u; /* the phone's: 18.5 x 8.4 SCENE texels */
    CHECK(rd__aura_kernel_pick(steps, 1, NULL) == steps &&
              rd__aura_kernel_pick(steps, 1, "") == steps &&
              rd__aura_kernel_pick(steps, 1, "box") == steps,
          "aura kernel: the box by default");
    CHECK(rd__aura_kernel_pick(steps, 1, "gs") == 0u, "aura kernel: gs drops the box");
    CHECK(rd__aura_kernel_pick(steps, 0, "gs") == steps,
          "aura kernel: gs leaves every other sprite its kernel");
    CHECK(rd__aura_kernel_pick(0u, 1, "gs") == 0u, "aura kernel: no kernel at 1x either way");
}

/* ---- the shadow count's colour while it is made (rd_store_plan.c
 * rd__store_plan_count_color) and its pass's name in the pass list ---- */
static void testShadowCountColor(void)
{
    const RdTarget scene = rd_target(RD_TARGET_SCENE);
    const RdTargetRec *sr = rd__target_rec(scene.id);
    if (!sr || !sr->withDepth) {
        CHECK(0, "shadow count colour: SCENE without depth");
        return;
    }
    rd_begin_frame();
    rd_select_list(3);
    const RdTarget cnt = rd_shadow_count_target(sr->w, sr->h);
    rd_set_target(cnt, scene, sr->w, sr->h, 0);
    rd_shadow_reset();
    rd_shadow_resolve();
    rd_end_frame(0);
    const RdFrame *f = rd__last_frame();
    const RdTargetRec *cr = rd__target_rec(cnt.id);
    if (!f || !cr) {
        CHECK(0, "shadow count colour: no frame or count target");
        return;
    }
    const bool keepPlan = g_rd.profile.storePlan, keepAll = g_rd.profile.storeAll;
    RhiColorAttachment a;
    for (int plan = 0; plan < 2; plan++) {
        g_rd.profile.storePlan = plan != 0;
        g_rd.profile.storeAll = false;
        rd__store_plan_scan(f, (int)f->keep);
        g_rdPerf.storeColorDropped = g_rdPerf.shadowColorDropped = 0;
        /* the volumes' pass on the temporary count target: a loaded colour */
        memset(&a, 0, sizeof(a));
        a.load = RHI_LOAD_LOAD;
        a.store = RHI_STORE_STORE;
        rd__store_plan_count_color(cr, &a);
        if (plan) {
            CHECK(a.load == RHI_LOAD_DONT_CARE && a.store == RHI_STORE_DONT_CARE &&
                      g_rdPerf.storeColorDropped == 1 && g_rdPerf.shadowColorDropped == 1 &&
                      g_rdPerf.shadowColorW == cr->tw && g_rdPerf.shadowColorH == cr->th,
                  "shadow count colour: under the plan the volumes' colour is neither loaded nor "
                  "stored (load %d store %d, %u dropped)",
                  (int)a.load, (int)a.store, g_rdPerf.shadowColorDropped);
        } else {
            CHECK(a.load == RHI_LOAD_LOAD && a.store == RHI_STORE_STORE &&
                      g_rdPerf.storeColorDropped == 0,
                  "shadow count colour: [dev] store_plan = false keeps the colour's load and "
                  "store");
        }
        /* a cleared colour (a pending clear, the seven draws' pass) keeps its ops */
        memset(&a, 0, sizeof(a));
        a.load = RHI_LOAD_CLEAR;
        rd__store_plan_count_color(cr, &a);
        CHECK(a.load == RHI_LOAD_CLEAR && a.store == RHI_STORE_STORE,
              "shadow count colour: a CLEAR keeps its load and store (plan %d)", plan);
        /* a named target as the count (the self-test's SCENE) keeps its ops */
        memset(&a, 0, sizeof(a));
        a.load = RHI_LOAD_LOAD;
        rd__store_plan_count_color(sr, &a);
        rd__store_plan_count_color(NULL, &a);
        CHECK(a.load == RHI_LOAD_LOAD && a.store == RHI_STORE_STORE &&
                  g_rdPerf.shadowColorDropped == (plan ? 1u : 0u),
              "shadow count colour: SCENE as the count keeps its load and store (plan %d)", plan);
        rd__store_plan_end();
    }
    /* outside a replay (no plan): nothing changes */
    memset(&a, 0, sizeof(a));
    a.load = RHI_LOAD_LOAD;
    rd__store_plan_count_color(cr, &a);
    CHECK(a.load == RHI_LOAD_LOAD && a.store == RHI_STORE_STORE,
          "shadow count colour: outside a replay the colour keeps its ops");
    g_rd.profile.storePlan = keepPlan;
    g_rd.profile.storeAll = keepAll;
    g_rdPerf.storeColorDropped = g_rdPerf.shadowColorDropped = 0;
    g_rdPerf.shadowColorW = g_rdPerf.shadowColorH = 0;
    /* the pass list names the one draw's and the reduction's pass "shadow count" */
    RdPerfPass pp;
    memset(&pp, 0, sizeof(pp));
    pp.kind = RD_PERF_PASS_RENDER;
    pp.list = 3;
    pp.post = -1;
    pp.target = RD_PERF_TARGET_SHADOW_COUNT;
    char label[32];
    rd_perf_pass_label(&pp, label, sizeof label);
    CHECK(strcmp(label, "shadow") == 0 &&
              strcmp(rd_perf_target_name(RD_PERF_TARGET_SHADOW_COUNT), "count") == 0,
          "shadow count: the pass list says \"%s %s\" (\"shadow count\")", label,
          rd_perf_target_name(RD_PERF_TARGET_SHADOW_COUNT));
    pp.target = RD_PERF_TARGET_TEMP;
    rd_perf_pass_label(&pp, label, sizeof label);
    CHECK(strcmp(label, "list 3") == 0, "shadow count: another pass is \"%s\" (\"list 3\")", label);
}

/* ---- the aura's read in two passes (rd_aura_box.c) ---- */
static void testAuraBox(RdPipeKeyInt *keys)
{
    CHECK(rd__aura_box_pick(NULL, 1) == 1 && rd__aura_box_pick("", 0) == 0 &&
              rd__aura_box_pick("auto", 1) == 1 && rd__aura_box_pick("auto", 0) == 0,
          "aura box: unset, empty or auto is the profile's");
    CHECK(rd__aura_box_pick("1", 0) == 1 && rd__aura_box_pick("on", 0) == 1 &&
              rd__aura_box_pick("true", 0) == 1 && rd__aura_box_pick("yes", 0) == 1,
          "aura box: on over an immediate-mode GPU's default");
    CHECK(rd__aura_box_pick("0", 1) == 0 && rd__aura_box_pick("off", 1) == 0 &&
              rd__aura_box_pick("false", 1) == 0 && rd__aura_box_pick("no", 1) == 0,
          "aura box: off over a tile-based GPU's default");
    CHECK(rd__aura_box_pick("maybe", 1) == 1 && rd__aura_box_pick("maybe", 0) == 0,
          "aura box: another word is auto");
    /* no device: never on, and the start-up set has no key of it */
    CHECK(!rd__aura_box_on(), "aura box: on without a device");
    const uint32_t n = rd__enumerate_reachable(keys, RD_PIPELINE_REACHABLE_MAX);
    uint32_t box = 0;
    for (uint32_t i = 0; i < n && i < RD_PIPELINE_REACHABLE_MAX; i++) {
        box += keys[i].fs == RD_FS_FX_AURA_ROWS || keys[i].fs == RD_FS_FX_AURA_SUM;
    }
    CHECK(box == 0, "aura box: %u keys of it in the set without a device", box);
    CHECK(strcmp(rd_perf_target_name(RD_PERF_TARGET_ROWBOX), "ROWBOX") == 0,
          "aura box: the pass list names ROWBOX");
}

int main(int argc, char **argv)
{
    /* the PS2's region rule ([dev] region_rule = ps2): this test's
       pictures and counts are its drops' (the camera rule's are vu1's,
       rd_native's and rd_region_camera_ab's) */
#ifdef _WIN32
    _putenv_s("ICO_RD_REGION_RULE", "ps2");
#else
    setenv("ICO_RD_REGION_RULE", "ps2", 1);
#endif
    rd__set_not_implemented_fatal(true); /* a stub command replayed stops the test */
    const char *dir = argc > 1 ? argv[1] : ".";
    if (!rd__init_record_only(512, 512)) {
        printf("FAIL rd__init_record_only\n");
        return 1;
    }
    testOrderAndLeakage();
    testKeep();
    testStubs();
    testPlans();
    testAlphaMerge();
    testDump(dir);
    testDumpV10(dir);
    testDumpBlock(dir);
    testDumpFacing(dir);
    testDumpSheetV11(dir);
    testAa1Plans();
    testAa1DatePairs();
    testEnumeration();
    testRegionScale();
    testAuraFilter();
    testPassOps();
    testStencilOps();
    testShadowCountColor();
    testDateArea();
    testPassArea();
    testVuSetPolicy();
    testPayloadPad();
    testAuraKernelPick();
    rd_shutdown();
    if (failures) {
        printf("rd_state_test: %d failures\n", failures);
        return 1;
    }
    printf("rd_state_test: ok\n");
    return 0;
}
