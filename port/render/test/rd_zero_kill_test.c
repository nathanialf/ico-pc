/* rd_zero_kill_test.c: the zero-term discard's CPU parts (rd_zero_kill.h).
 *
 * 1. The term: the shader's float test (rd_zk_term_zero) against the
 *    integers it stands for, (Cs F) >> 7 == 0, over every Cs and F; and the
 *    blend: a term of 0 leaves every Cd byte as it is under Cs F + Cd and
 *    Cd - Cs F (the blender's unorm arithmetic, with and without COLCLAMP).
 * 2. The rule over synthetic passes: each condition refuses on its own.
 * 3. The proof against a pixel model: random command sequences on SCENE of
 *    synthetic commands classified by rd_alpha_drop.h's rd_adrop_effect (the
 *    scan's classifier), with one candidate pass whose fragment has a term
 *    of 0; the model runs each sequence twice, the candidate's fragment
 *    drawn and discarded, and records every byte a later command or the
 *    present reads.  Wherever the rule takes the candidate, the two runs
 *    must read the same bytes.
 * --sabotage: the rule does not look at the alpha (RdZkDraw.sabotage); the
 * test passes only where that is caught (a taken candidate whose runs
 * differ). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_alpha_drop.h"
#include "rd_internal.h"
#include "rd_zero_kill.h"

static int failures;
#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            if (failures++ < 20) {                                                                 \
                printf("FAIL %s:%d: ", __FILE__, __LINE__);                                        \
                printf(__VA_ARGS__);                                                               \
                printf("\n");                                                                      \
            }                                                                                      \
        }                                                                                          \
    } while (0)

/* the blender on an 8-bit unorm channel: ONE, ONE, ADD or REVERSE_SUBTRACT
   in float as a device computes it, rounded to the byte, clamped */
static uint8_t blendUnorm(uint32_t cd, uint32_t term, bool sub)
{
    const float s = (float)term / 255.0f, d = (float)cd / 255.0f;
    float r = sub ? d - s : d + s;
    r = r < 0.0f ? 0.0f : r > 1.0f ? 1.0f : r;
    return (uint8_t)(r * 255.0f + 0.5f);
}

static uint64_t testTerm(void)
{
    uint64_t cases = 0;
    for (uint32_t cs = 0; cs < 256; cs++) {
        for (uint32_t f = 0; f < 256; f++) {
            const bool want = ((cs * f) >> 7) == 0u;
            CHECK(rd_zk_term_zero(cs, f) == want, "term Cs %u F %u", cs, f);
            cases++;
        }
    }
    for (uint32_t cd = 0; cd < 256; cd++) {
        CHECK(blendUnorm(cd, 0, false) == cd && blendUnorm(cd, 0, true) == cd, "Cd %u", cd);
        cases += 2;
    }
    return cases;
}

static RdZkDraw baseDraw(void)
{
    RdZkDraw d;
    memset(&d, 0, sizeof(d));
    d.blend = RD_BLEND_CS_FIX_ADD_CD;
    d.zwrite = RD_ZWRITE_OFF;
    d.colorMask = 15;
    d.alphaWhy = RD_ADROP_WHY_NONE;
    return d;
}

static void testRule(void)
{
    RdZkDraw d = baseDraw();
    CHECK(rd_zk_rule(&d) == RD_ZK_TAKE, "the base pass");
    static const uint8_t ok[] = {RD_BLEND_CS_FIX_ADD_CD, RD_BLEND_CS_AS_ADD_CD,
                                 RD_BLEND_CD_SUB_CS_FIX, RD_BLEND_CD_SUB_CS_AS};
    for (uint8_t b = 0; b <= RD_BLEND_COUNT; b++) {
        d = baseDraw();
        d.blend = b;
        const bool covered = memchr(ok, b, sizeof(ok)) != NULL;
        CHECK((rd_zk_rule(&d) == RD_ZK_TAKE) == covered, "blend %u", b);
    }
#define REFUSE(field, value, want)                                                                 \
    do {                                                                                           \
        d = baseDraw();                                                                            \
        d.field = value;                                                                           \
        CHECK(rd_zk_rule(&d) == (want), #field " gives %s", rd_zk_reason_name(rd_zk_rule(&d)));    \
    } while (0)
    REFUSE(pabe, true, RD_ZK_PABE);
    REFUSE(date, true, RD_ZK_DATE);
    REFUSE(fba, true, RD_ZK_FBA);
    REFUSE(zwrite, RD_ZWRITE_ON, RD_ZK_ZWRITE);
    REFUSE(stencil, 1, RD_ZK_STENCIL);
    REFUSE(nodual, 1, RD_ZK_NODUAL);
    REFUSE(occlusion, true, RD_ZK_OCCLUSION);
    REFUSE(alphaWhy, RD_ADROP_WHY_AD, RD_ZK_ALPHA_AD);
    REFUSE(alphaWhy, RD_ADROP_WHY_TEX, RD_ZK_ALPHA_TEX);
    REFUSE(alphaWhy, RD_ADROP_WHY_FOG, RD_ZK_ALPHA_FOG);
    REFUSE(alphaWhy, RD_ADROP_WHY_BIT, RD_ZK_ALPHA_BIT);
    REFUSE(alphaWhy, RD_ADROP_WHY_END, RD_ZK_ALPHA_END);
    REFUSE(alphaWhy, RD_ADROP_WHY_WINDOW, RD_ZK_ALPHA_WINDOW);
    REFUSE(alphaWhy, RD_ADROP_WHY_UNKNOWN, RD_ZK_ALPHA_UNKNOWN);
    REFUSE(alphaWhy, RD_ADROP_WHY_UNPLANNED, RD_ZK_UNPLANNED);
    /* no alpha written: the alpha's fate does not matter */
    d = baseDraw();
    d.colorMask = 7;
    d.alphaWhy = RD_ADROP_WHY_END;
    CHECK(rd_zk_rule(&d) == RD_ZK_TAKE, "alpha masked off");
    CHECK(rd_zk_env("0") == 0 && rd_zk_env("1") == 1 && rd_zk_env("sabotage") == 2 &&
              rd_zk_env("held") == 3,
          "the switch's words");
    CHECK(strcmp(rd__zk_fs_name((uint8_t)RD_FS_ZKILL), RD_ZK_ENTRY_NAME) == 0 &&
              RD_FS_ZKILL < RD_FS_SLOTS,
          "the slot");
}

/* ----------------------------------------------------- the pixel model */

#define T_SCENE 7u
#define T_OTHER 9u

enum {
    OP_CAND,      /* a candidate premultiplied pass (term 0 at the pixel) */
    OP_ADD,       /* a premultiplied pass with a term (Cs FIX + Cd, its As stored) */
    OP_AD,        /* a pass blending with Ad: its colour reads the alpha */
    OP_DATE,      /* a pass under DATE (DATM 0): drawn where the alpha's MSB is 0 */
    OP_TEX,       /* SCENE read as a texture: every byte read */
    OP_FOG,       /* the fog's stub: reads the alpha (rd_adrop_effect's rule) */
    OP_OVER,      /* a post sprite writing SCENE's alpha whole (cleanUpFB's) */
    OP_OTHER,     /* a pass on another target */
    OP_DEPTHREAD, /* a pass whose depth test reads SCENE's depth (colour by it) */
    OP_COUNT
};

typedef struct Op {
    int kind;
    uint8_t as;    /* the stored alpha of CAND and ADD */
    uint8_t mask;  /* CAND's colour write mask */
    bool zwrite;   /* CAND's Z write */
    uint8_t blend; /* CAND's blend */
} Op;

typedef struct Px {
    uint8_t c[4];
    uint32_t z;
} Px;

/* runs ops on one pixel; the candidate at index cand discarded or not;
   out: every byte read, in order; returns its count */
static uint32_t modelRun(const Op *ops, int n, int cand, bool discard, uint8_t *out)
{
    Px p = {{0x20, 0x30, 0x40, 0x80}, 0};
    uint32_t m = 0;
    for (int i = 0; i < n; i++) {
        const Op *o = &ops[i];
        switch (o->kind) {
        case OP_CAND:
            if (i == cand && discard) {
                break; /* the discarded fragment writes nothing */
            }
            /* the term 0: RGB unchanged; the alpha As where written; Z */
            if (o->mask & 8u) {
                p.c[3] = o->as;
            }
            if (o->zwrite) {
                p.z = 1000u + (uint32_t)i;
            }
            break;
        case OP_ADD:
            for (int k = 0; k < 3; k++) {
                const uint32_t v = p.c[k] + 9u;
                p.c[k] = (uint8_t)(v > 255u ? 255u : v);
            }
            p.c[3] = o->as;
            break;
        case OP_AD:
            for (int k = 0; k < 3; k++) {
                const uint32_t v = p.c[k] + ((100u * p.c[3]) >> 7);
                p.c[k] = (uint8_t)(v > 255u ? 255u : v);
            }
            break;
        case OP_DATE:
            if ((p.c[3] & 0x80u) == 0u) {
                p.c[0] = 0xEE;
            }
            break;
        case OP_TEX:
        case OP_FOG:
            memcpy(out + m, p.c, 4);
            m += 4;
            break;
        case OP_OVER:
            p.c[3] = 0;
            break;
        case OP_DEPTHREAD:
            if (p.z == 0u) {
                p.c[1] = 0x11; /* drawn only where the depth is the clear's */
            }
            break;
        default:
            break;
        }
    }
    /* the present (and every later picture's read): every byte and the depth */
    memcpy(out + m, p.c, 4);
    m += 4;
    memcpy(out + m, &p.z, 4);
    return m + 4;
}

/* the op as the scan sees it: a command and its state for rd_adrop_effect */
static int effectOf(const Op *o, int *why)
{
    RdCmd c;
    RdStateBlock st;
    RdPostRec pr;
    memset(&c, 0, sizeof(c));
    memset(&st, 0, sizeof(st));
    memset(&pr, 0, sizeof(pr));
    st.color = T_SCENE;
    st.ds.abe = 1;
    st.ds.blend = RD_BLEND_CS_FIX_ADD_CD;
    st.ds.colorMask = 15;
    c.type = RDC_MESH;
    uint32_t texTarget = 0;
    const RdPostRec *pp = NULL;
    switch (o->kind) {
    case OP_AD:
        st.ds.blend = RD_BLEND_CS_AD_ADD_CD;
        break;
    case OP_DATE:
        st.ds.test.date = RD_DATE_DEST_ALPHA_0;
        break;
    case OP_TEX:
        texTarget = T_SCENE;
        st.color = T_OTHER;
        break;
    case OP_FOG:
        c.type = RDC_POST_STUB;
        c.b[0] = RD_POST_FOG;
        break;
    case OP_OVER: {
        const uint32_t w = 640, h = 448;
        c.type = RDC_POST_STUB;
        c.b[0] = RD_POST_FLARE;
        st.gsW = w;
        st.gsH = h;
        st.scissor[2] = (int32_t)w - 1;
        st.scissor[3] = (int32_t)h - 1;
        st.ds.blend = RD_BLEND_CS_AS_ADD_CD;
        st.ds.test.ztst = RD_ZTST_ALWAYS;
        pr.rect[0] = (float)(0x8000 - (int32_t)w * 8);
        pr.rect[1] = (float)(0x8000 - (int32_t)h * 8);
        pr.rect[2] = (float)(0x8000 + (int32_t)w * 8);
        pr.rect[3] = (float)(0x8000 + (int32_t)h * 8);
        pp = &pr;
        break;
    }
    case OP_OTHER:
        st.color = T_OTHER;
        break;
    default:
        break;
    }
    return rd_adrop_effect(&c, &st, pp, T_SCENE, texTarget, false, why);
}

static uint32_t rng = 0x9E3779B9u;

static uint32_t nextRand(void)
{
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return rng;
}

static bool testModel(bool sabotage, uint64_t *seqs, uint64_t *taken, uint64_t *refused,
                      uint64_t *caught)
{
    enum { N = 200000, LEN = 7 };

    uint8_t a[64], b[64];
    static RdZkProof proof;
    for (int s = 0; s < N; s++) {
        Op ops[LEN];
        const int n = 2 + (int)(nextRand() % (LEN - 1));
        const int cand = (int)(nextRand() % (uint32_t)n);
        for (int i = 0; i < n; i++) {
            memset(&ops[i], 0, sizeof(ops[i]));
            ops[i].kind = i == cand ? OP_CAND : (int)(nextRand() % OP_COUNT);
            ops[i].as = (uint8_t)(nextRand() & 0xFFu);
            ops[i].mask = (nextRand() % 5u) == 0u ? 7u : 15u;
            ops[i].zwrite = (nextRand() % 6u) == 0u;
            ops[i].blend = (nextRand() & 1u) ? RD_BLEND_CS_FIX_ADD_CD : RD_BLEND_CD_SUB_CS_FIX;
        }
        /* the scan: candidates opened at their ord, every later command's effect */
        rd_zk_proof_reset(&proof);
        for (int i = 0; i < n; i++) {
            if (proof.open0 < proof.n) {
                int why = 0;
                const int e = effectOf(&ops[i], &why);
                rd_zk_proof_event(&proof, e, why);
            }
            if (ops[i].kind == OP_CAND || ops[i].kind == OP_ADD) {
                rd_zk_proof_open(&proof, (uint32_t)i);
            }
        }
        rd_zk_proof_end(&proof, RD_ADROP_WHY_END);
        RdZkDraw d = baseDraw();
        d.blend = ops[cand].blend;
        d.zwrite = ops[cand].zwrite ? RD_ZWRITE_ON : RD_ZWRITE_OFF;
        d.colorMask = ops[cand].mask;
        d.alphaWhy = rd_zk_proof_verdict(&proof, (uint32_t)cand);
        d.sabotage = sabotage;
        const int v = rd_zk_rule(&d);
        const uint32_t ma = modelRun(ops, n, cand, false, a);
        const uint32_t mb = modelRun(ops, n, cand, true, b);
        const bool same = ma == mb && memcmp(a, b, ma) == 0;
        (*seqs)++;
        if (v == RD_ZK_TAKE) {
            (*taken)++;
            if (!same) {
                (*caught)++;
                if (!sabotage) {
                    CHECK(same, "sequence %d: taken but the bytes read differ", s);
                }
            }
        } else {
            (*refused)++;
        }
    }
    return true;
}

int main(int argc, char **argv)
{
    const bool sabotage = argc > 1 && strcmp(argv[1], "--sabotage") == 0;
    const uint64_t termCases = testTerm();
    testRule();
    uint64_t seqs = 0, taken = 0, refused = 0, caught = 0;
    testModel(sabotage, &seqs, &taken, &refused, &caught);
    CHECK(taken > seqs / 20u && refused > seqs / 20u, "the model's mix: %llu taken, %llu refused",
          (unsigned long long)taken, (unsigned long long)refused);
    printf("rd_zero_kill_test%s: %llu term cases, %llu sequences, %llu taken, %llu refused, %llu "
           "taken whose bytes read differ\n",
           sabotage ? " --sabotage" : "", (unsigned long long)termCases, (unsigned long long)seqs,
           (unsigned long long)taken, (unsigned long long)refused, (unsigned long long)caught);
    if (sabotage) {
        if (caught == 0u) {
            printf("rd_zero_kill_test --sabotage: NOT caught\n");
            return 1;
        }
        printf("rd_zero_kill_test --sabotage: caught\n");
        return failures ? 1 : 0;
    }
    if (failures) {
        printf("rd_zero_kill_test: %d failures\n", failures);
        return 1;
    }
    printf("rd_zero_kill_test: ok (0 failures)\n");
    return 0;
}
