/* rd_alpha_drop_test.c: the pure parts of the shadow composites' alpha passes
 * not drawn (port/render/rd_alpha_drop.c, CPU only).
 *   rd_adrop_effect: the aura's paste of issue 179's frame (fx-mali-frame
 *     list 8 command 55: rect [25472, 28672, 40064, 36864] over SCENE 912 x
 *     512) an overwrite; each condition the overwrite needs taken away
 *     (the colour mask's A, FBMSK's alpha, DATE, an alpha test that keeps,
 *     a Z test, the scissor, the rect) not one; DATE on SCENE the top bit; a
 *     blend of Ad, SCENE as a texture or source, the fog, a resolve into
 *     SCENE and an action not modelled readers with their reasons; a draw on
 *     another target nothing
 *   rd_adrop_bit_safe: DATE with DATM 0, no FBA, ATE with AFAIL KEEP
 *   the proof: three composites then top-bit readers then the overwrite all
 *     dropped (the top-bit rule relied on); a composite not of the safe form
 *     refused by a top-bit reader; a reader refuses every open one; the end
 *     refuses; a composite on another target closes the first; an ord not
 *     opened is unplanned
 *   ICO_RD_ALPHA_DROP's words */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_alpha_drop.h"

static int failures;
#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                 \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

#define SCENE 7u
#define OTHER 9u

static void sceneState(RdStateBlock *st)
{
    rd__reset_state_block(st);
    st->color = SCENE;
    st->depth = 0;
    st->gsW = 912;
    st->gsH = 512;
    st->scissor[0] = 0;
    st->scissor[1] = 0;
    st->scissor[2] = 911;
    st->scissor[3] = 511;
    st->ds.colorMask = 0xF;
    st->ds.fbmsk = 0;
    st->ds.abe = 1;
    st->ds.blend = RD_BLEND_LERP_AS;
    st->ds.test.ate = 0;
    st->ds.test.date = RD_DATE_OFF;
}

static void pasteRec(RdPostRec *p)
{
    memset(p, 0, sizeof(*p));
    p->rect[0] = 25472.0f;
    p->rect[1] = 28672.0f;
    p->rect[2] = 40064.0f;
    p->rect[3] = 36864.0f;
}

static RdCmd cmdOf(uint8_t type, uint8_t b0)
{
    RdCmd c;
    memset(&c, 0, sizeof(c));
    c.type = type;
    c.b[0] = b0;
    return c;
}

static int eff(const RdCmd *c, const RdStateBlock *st, const RdPostRec *p, uint32_t tex, bool depth,
               int *why)
{
    return rd_adrop_effect(c, st, p, SCENE, tex, depth, why);
}

static void testEffect(void)
{
    RdStateBlock st;
    RdPostRec p;
    int why = -1;
    const RdCmd aura = cmdOf(RDC_POST_STUB, RD_POST_AURA);
    sceneState(&st);
    pasteRec(&p);
    CHECK(eff(&aura, &st, &p, 0, false, &why) == RD_ADROP_E_OVERWRITE);
    st.ds.test.ate = 1;
    st.ds.test.atst = RD_ATST_ALWAYS;
    CHECK(eff(&aura, &st, &p, 0, false, &why) == RD_ADROP_E_OVERWRITE);
    st.ds.test.atst = RD_ATST_GREATER;
    st.ds.test.afail = RD_AFAIL_FB_ONLY; /* a failed fragment still writes the colour */
    CHECK(eff(&aura, &st, &p, 0, false, &why) == RD_ADROP_E_OVERWRITE);
    st.ds.test.afail = RD_AFAIL_KEEP;
    CHECK(eff(&aura, &st, &p, 0, false, &why) == RD_ADROP_E_NONE);
    sceneState(&st);
    st.ds.colorMask = 0x7;
    CHECK(eff(&aura, &st, &p, 0, false, &why) == RD_ADROP_E_NONE);
    sceneState(&st);
    st.ds.fbmsk = 0x80000000u;
    CHECK(eff(&aura, &st, &p, 0, false, &why) == RD_ADROP_E_NONE);
    sceneState(&st);
    st.depth = SCENE;
    st.ds.test.zte = 1;
    st.ds.test.ztst = RD_ZTST_GEQUAL;
    CHECK(eff(&aura, &st, &p, 0, false, &why) == RD_ADROP_E_NONE);
    st.ds.test.ztst = RD_ZTST_ALWAYS;
    CHECK(eff(&aura, &st, &p, 0, false, &why) == RD_ADROP_E_OVERWRITE);
    sceneState(&st);
    st.scissor[3] = 500;
    CHECK(eff(&aura, &st, &p, 0, false, &why) == RD_ADROP_E_NONE);
    sceneState(&st);
    p.rect[3] = 36850.0f; /* short of the last row's block from the half-line origin */
    CHECK(eff(&aura, &st, &p, 0, false, &why) == RD_ADROP_E_NONE);
    pasteRec(&p);
    p.rect[0] = 25488.0f;
    CHECK(eff(&aura, &st, &p, 0, false, &why) == RD_ADROP_E_NONE);
    pasteRec(&p);
    st.ds.test.date = RD_DATE_DEST_ALPHA_0;
    CHECK(eff(&aura, &st, &p, 0, false, &why) == RD_ADROP_E_MSB);
    sceneState(&st);
    st.ds.blend = RD_BLEND_LERP_AD;
    CHECK(eff(&aura, &st, &p, 0, false, &why) == RD_ADROP_E_READ && why == RD_ADROP_WHY_AD);
    st.ds.abe = 0; /* no blend: Ad unread, the overwrite */
    CHECK(eff(&aura, &st, &p, 0, false, &why) == RD_ADROP_E_OVERWRITE);
    sceneState(&st);
    /* the feedback read and the reduction: SCENE their texture, another target drawn */
    st.color = OTHER;
    CHECK(eff(&aura, &st, &p, SCENE, false, &why) == RD_ADROP_E_READ && why == RD_ADROP_WHY_TEX);
    p.src = SCENE;
    CHECK(eff(&aura, &st, &p, 0, false, &why) == RD_ADROP_E_READ && why == RD_ADROP_WHY_TEX);
    pasteRec(&p);
    CHECK(eff(&aura, &st, &p, 0, false, &why) == RD_ADROP_E_NONE);
    CHECK(eff(&aura, &st, &p, SCENE, true, &why) == RD_ADROP_E_NONE); /* its depth view */
    sceneState(&st);
    const RdCmd fog = cmdOf(RDC_POST_STUB, RD_POST_FOG);
    CHECK(eff(&fog, &st, &p, 0, false, &why) == RD_ADROP_E_READ && why == RD_ADROP_WHY_FOG);
    /* the draws */
    const RdCmd scr = cmdOf(RDC_SCREEN, 0), mesh = cmdOf(RDC_MESH, 0);
    CHECK(eff(&scr, &st, NULL, 0, false, &why) == RD_ADROP_E_NONE);
    st.ds.test.date = RD_DATE_DEST_ALPHA_0;
    CHECK(eff(&scr, &st, NULL, 0, false, &why) == RD_ADROP_E_MSB);
    CHECK(eff(&mesh, &st, NULL, 0, false, &why) == RD_ADROP_E_MSB);
    sceneState(&st);
    st.ds.blend = RD_BLEND_CS_AD_ADD_CD;
    CHECK(eff(&mesh, &st, NULL, 0, false, &why) == RD_ADROP_E_READ && why == RD_ADROP_WHY_AD);
    sceneState(&st);
    CHECK(eff(&mesh, &st, NULL, SCENE, false, &why) == RD_ADROP_E_READ && why == RD_ADROP_WHY_TEX);
    st.color = OTHER;
    st.ds.test.date = RD_DATE_DEST_ALPHA_0;
    CHECK(eff(&scr, &st, NULL, 0, false, &why) == RD_ADROP_E_NONE);
    sceneState(&st);
    const RdCmd res = cmdOf(RDC_SHADOW_RESOLVE, 0), nop = cmdOf(RDC_NOP, 0);
    CHECK(eff(&res, &st, NULL, 0, false, &why) == RD_ADROP_E_READ && why == RD_ADROP_WHY_UNKNOWN);
    CHECK(eff(&nop, &st, NULL, SCENE, false, &why) == RD_ADROP_E_NONE);
    const RdCmd up = cmdOf(RDC_UPSCALE_POINT, 0);
    CHECK(eff(&up, &st, NULL, 0, false, &why) == RD_ADROP_E_READ && why == RD_ADROP_WHY_UNKNOWN);
}

static void testBitSafe(void)
{
    RdStateBlock st;
    sceneState(&st);
    st.ds.test.ate = 1;
    st.ds.test.atst = RD_ATST_GREATER;
    st.ds.test.afail = RD_AFAIL_KEEP;
    st.ds.test.date = RD_DATE_DEST_ALPHA_0;
    CHECK(rd_adrop_bit_safe(&st));
    st.ds.fba = 1;
    CHECK(!rd_adrop_bit_safe(&st));
    st.ds.fba = 0;
    st.ds.test.date = RD_DATE_DEST_ALPHA_1;
    CHECK(!rd_adrop_bit_safe(&st));
    st.ds.test.date = RD_DATE_OFF;
    CHECK(!rd_adrop_bit_safe(&st));
}

static void testProof(void)
{
    RdAdropProof p;
    bool msb = false;
    rd_adrop_proof_reset(&p);
    rd_adrop_proof_open(&p, 47, SCENE, true);
    rd_adrop_proof_event(&p, RD_ADROP_E_MSB, 0); /* the next composite's DATE */
    rd_adrop_proof_open(&p, 53, SCENE, true);
    rd_adrop_proof_event(&p, RD_ADROP_E_MSB, 0);
    rd_adrop_proof_open(&p, 59, SCENE, true);
    rd_adrop_proof_event(&p, RD_ADROP_E_NONE, 0);
    rd_adrop_proof_event(&p, RD_ADROP_E_OVERWRITE, 0);
    rd_adrop_proof_event(&p, RD_ADROP_E_READ, RD_ADROP_WHY_TEX); /* after: no matter */
    rd_adrop_proof_end(&p, RD_ADROP_WHY_END);
    CHECK(rd_adrop_proof_verdict(&p, 47, &msb) == RD_ADROP_WHY_NONE && msb);
    CHECK(rd_adrop_proof_verdict(&p, 53, &msb) == RD_ADROP_WHY_NONE && msb);
    CHECK(rd_adrop_proof_verdict(&p, 59, &msb) == RD_ADROP_WHY_NONE && !msb);
    CHECK(rd_adrop_proof_verdict(&p, 60, NULL) == RD_ADROP_WHY_UNPLANNED);
    rd_adrop_proof_reset(&p);
    rd_adrop_proof_open(&p, 47, SCENE, false);
    rd_adrop_proof_event(&p, RD_ADROP_E_MSB, 0);
    rd_adrop_proof_open(&p, 53, SCENE, false);
    rd_adrop_proof_event(&p, RD_ADROP_E_READ, RD_ADROP_WHY_FOG);
    rd_adrop_proof_open(&p, 70, SCENE, true);
    rd_adrop_proof_end(&p, RD_ADROP_WHY_END);
    CHECK(rd_adrop_proof_verdict(&p, 47, NULL) == RD_ADROP_WHY_BIT);
    CHECK(rd_adrop_proof_verdict(&p, 53, NULL) == RD_ADROP_WHY_FOG);
    CHECK(rd_adrop_proof_verdict(&p, 70, NULL) == RD_ADROP_WHY_END);
    rd_adrop_proof_reset(&p);
    rd_adrop_proof_open(&p, 47, SCENE, true);
    rd_adrop_proof_open(&p, 80, OTHER, true); /* another target: the first refused */
    rd_adrop_proof_event(&p, RD_ADROP_E_OVERWRITE, 0);
    CHECK(rd_adrop_proof_verdict(&p, 47, NULL) == RD_ADROP_WHY_UNKNOWN);
    CHECK(rd_adrop_proof_verdict(&p, 80, NULL) == RD_ADROP_WHY_NONE);
    for (int w = 0; w < RD_ADROP_WHY_COUNT; w++) {
        CHECK(rd__adrop_why_text(w)[0] != '?');
    }
}

static void testEnv(void)
{
    CHECK(rd__adrop_env("") == -1);
    CHECK(rd__adrop_env("0") == 0);
    CHECK(rd__adrop_env("1") == 1);
    CHECK(rd__adrop_env("sabotage") == 2);
}

int main(void)
{
    testEffect();
    testBitSafe();
    testProof();
    testEnv();
    if (failures) {
        printf("rd_alpha_drop_test: %d failures\n", failures);
        return 1;
    }
    printf("rd_alpha_drop_test: ok\n");
    return 0;
}
