/* rd_sprite_straight_test.c: the straight-line entries' pure parts, no device
 * (port/render/rd_sprite_straight.c, rd_sprite_straight.h;
 * port/shaders/sprite_straight.hlsl, blit_straight.hlsl).
 *
 *   rd_sprite_straight_test
 *
 *   t1  ICO_RD_SPRITE_STRAIGHT's words: unset, 0, 1, sabotage
 *   t2  rd__sstr_case on the DrawCBs the screen planner gives the fixtures'
 *       draws (the walk of every committed fixture: one combination a draw
 *       kind): the reduction and a level (no blend) TEX, the softening's
 *       composite (LERP FIX) TEX_FIX, the shadow composite (DATE, GREATER 0,
 *       LERP As) DATE_GT, the untextured LERP As, LERP As 7, LERP FIX and
 *       unblended sprites FLAT, FLAT_FIX, FLAT; and under the two-pass blend
 *       (g_rd.noDual by hand) each LERP's colour pass a factor case
 *       (TEX_FIX, DATE_GT_ASF, FLAT_ASF, FLAT_FIX) and its alpha pass the
 *       plain one (TEX, DATE_GT, FLAT)
 *   t3  rd__sstr_case refusals: every flag the entries hold otherwise
 *       (DECAL, no TCC, FBA, PABE, PREMUL, Cd*FIX, nearest, the fades fold,
 *       above 1x, the GS's levels, DATM, the destination's DATE, the planes),
 *       another texel format, the alpha test on a TEX or FLAT DrawCB,
 *       another compare or an AFAIL split on the DATE form, the pass bits on
 *       a dual-source key, another two-pass build's bits
 *   t4  rd__sstr_built: the _nodual-only cases have no dual-source module
 *   t5  rd__sstr_fold_case and rd__sstr_blit_case: rd_soft_fold.c's DrawCB
 *       (one composite, two; with the fades fold of one to four steps the
 *       fades cases, of none the plain ones) and rd_present.c's taken;
 *       another rounding, five fades steps, DECAL or FBA on a composite, a
 *       second composite's flags, another tint or texel format refused
 *   t6  the slots and names: one slot an entry in order, the fold's two on
 *       the three-texture layout, the keys added none while every entry is
 *       off (no self-test run)
 *   t7  the shaders' text: no loop keyword in either file, two branches in
 *       sprite_straight.hlsl (the discard's and the fades fold's row split),
 *       the constants the C side assumes (DF_* values, ATST_GREATER 6)
 *   t8  the reduction with the fades fold (RD_SSTR_TEX_FADES): the
 *       reduction's DrawCB with DF_FOLD of one to four steps (the bars-only
 *       bits, the rounding bit and the bars' rows free: data), dual-source
 *       and as the two-pass blend's alpha pass; each refusal: no step, five
 *       to seven steps (sprite_fold's loop reads aux0.w past the fourth: the
 *       entry writes out four), the alpha test, another texel format (TEXA's
 *       expansion), no TCC, the FIX output (a composite's, never the
 *       reduction's), the two-pass colour pass's As output, every other
 *       held flag beside the fold, untextured; its slot, name, layout, its
 *       own self-test and group, its _nodual twin built */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_nodiscard.h"  /* RD_NODUAL_NODISCARD */
#include "rd_onepass.h"    /* RD_NODUAL_ONEPASS */
#include "rd_list_draws.h" /* RD_LIST_DRAWS_FS */
#include "rd_replay.h"
#include "rd_soft_hw.h" /* rd__soft_hw_run_holds */
#include "rd_sprite_straight.h"
#include "shader_consts.h"

static int failures;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

#define TEX ((uint32_t)ICO_DF_TEXTURED | (uint32_t)ICO_DF_TCC_RGBA)

static void t1Env(void)
{
    CHECK(rd__sstr_env("") == -1, "empty");
    CHECK(rd__sstr_env("0") == 0, "0");
    CHECK(rd__sstr_env("1") == 1, "1");
    CHECK(rd__sstr_env("sabotage") == 2, "sabotage");
}

/* a sprite's state as the replay has it for the fixtures' draws: Z ALWAYS
 * without a write, the colour mask whole; textured MODULATE with TCC and the
 * bilinear filter; blend (RD_BLEND_COUNT: ABE off) and FIX; with date the
 * shadow composite's TEST (ATE, GREATER 0, AFAIL KEEP, DATE, DATM 0) */
static RdStateBlock state(bool textured, uint8_t blend, uint8_t fix, bool date)
{
    RdStateBlock s;
    rd__reset_state_block(&s);
    s.ds.texEnabled = textured ? 1 : 0;
    s.ds.texFn = RD_TEXFN_MODULATE;
    s.ds.tcc = RD_TCC_RGBA;
    s.ds.magFilter = RD_FILTER_LINEAR;
    s.ds.minFilter = RD_FILTER_LINEAR;
    s.ds.abe = blend < RD_BLEND_COUNT ? 1 : 0;
    s.ds.blend = blend < RD_BLEND_COUNT ? blend : RD_BLEND_LERP_AS;
    s.ds.blendFix = fix;
    s.ds.colclamp = 1;
    s.ds.colorMask = 0xF;
    s.ds.test = rd_test_from_gs(date ? 0x3400Du : 0x30000u);
    s.ds.test.ztst = RD_ZTST_ALWAYS;
    s.ds.zwrite = RD_ZWRITE_OFF;
    return s;
}

/* the DrawCB fillDrawCB fills for pass dp (DATE by the snapshot: the flag
 * the planner sets, or set here where the key keeps it out) */
static void cbOf(IcoDrawCB *cb, const RdDrawPass *dp, bool textured, bool date)
{
    memset(cb, 0, sizeof(*cb));
    cb->mode[0] = dp->flags | (textured ? TEX : 0u);
    if (date) {
        cb->mode[0] |= (uint32_t)ICO_DF_DATE;
    }
    cb->mode[1] = (uint32_t)ICO_TEXFMT_RGBA32 << 8;
    cb->mode[2] = dp->modeZ;
    cb->mode[3] = dp->aref;
    cb->blend[1] = dp->fix;
}

static const struct {
    const char *what;
    bool textured, date;
    uint8_t blend, fix;
    int dual, colour, alpha; /* the cases: dual-source; the two-pass colour and alpha passes */
} kForm[] = {
    {"the reduction", true, false, RD_BLEND_COUNT, 0, RD_SSTR_TEX, -2, -2},
    {"the softening's composite", true, false, RD_BLEND_LERP_FIX, 24, RD_SSTR_TEX_FIX,
     RD_SSTR_TEX_FIX, RD_SSTR_TEX},
    {"the shadow composite", true, true, RD_BLEND_LERP_AS, 0, RD_SSTR_DATE_GT, RD_SSTR_DATE_GT_ASF,
     RD_SSTR_DATE_GT},
    {"the pause dim", false, false, RD_BLEND_LERP_AS, 0, RD_SSTR_FLAT, RD_SSTR_FLAT_ASF,
     RD_SSTR_FLAT},
    {"LERP As 7", false, false, RD_BLEND_LERP_AS_ALT, 0, RD_SSTR_FLAT, RD_SSTR_FLAT_ASF,
     RD_SSTR_FLAT},
    {"an untextured LERP FIX", false, false, RD_BLEND_LERP_FIX, 105, RD_SSTR_FLAT_FIX,
     RD_SSTR_FLAT_FIX, RD_SSTR_FLAT},
    {"an unblended untextured sprite", false, false, RD_BLEND_COUNT, 0, RD_SSTR_FLAT, -2, -2},
};

static void t2Cases(void)
{
    for (size_t i = 0; i < sizeof(kForm) / sizeof(kForm[0]); i++) {
        const RdStateBlock s =
            state(kForm[i].textured, kForm[i].blend, kForm[i].fix, kForm[i].date);
        RdDrawPass dp[2];
        memset(dp, 0, sizeof(dp));
        const int np = rd__plan_screen_draw(&s, RD_PRIM_TRIANGLES, RD_SPACE_FULLFRAME,
                                            RHI_FMT_RGBA8_UNORM, RHI_FMT_UNKNOWN, dp);
        CHECK(np == 1, "%s: %d passes", kForm[i].what, np);
        if (np != 1) {
            continue;
        }
        IcoDrawCB cb;
        cbOf(&cb, &dp[0], kForm[i].textured, kForm[i].date);
        const int c = rd__sstr_case(dp[0].key.gs.nodual, &cb);
        CHECK(c == kForm[i].dual, "%s: case %d, want %d (flags 0x%X, modeZ 0x%X)", kForm[i].what, c,
              kForm[i].dual, cb.mode[0], cb.mode[2]);
        CHECK(rd__sstr_built(c, false), "%s: case %d not built for dual-source", kForm[i].what, c);
        if (kForm[i].colour == -2) {
            continue; /* no blend: one pass on either device */
        }
        const bool was = g_rd.noDual;
        g_rd.noDual = true;
        RdDrawPass ex[4];
        const int m = rd__expand_no_dual(dp, 1, ex);
        CHECK(m == 2, "%s: %d two-pass passes", kForm[i].what, m);
        for (int j = 0; j < m && j < 2; j++) {
            IcoDrawCB pc;
            cbOf(&pc, &ex[j], kForm[i].textured, kForm[i].date);
            const int pcase = rd__sstr_case(ex[j].key.gs.nodual, &pc);
            const int want = j == 0 ? kForm[i].colour : kForm[i].alpha;
            CHECK(pcase == want, "%s: two-pass pass %d case %d, want %d (flags 0x%X)",
                  kForm[i].what, j, pcase, want, pc.mode[0]);
            CHECK(rd__sstr_built(pcase, true), "%s: pass %d's case not built _nodual",
                  kForm[i].what, j);
            /* the one-pass blend's colour pass: the same case */
            if (j == 0) {
                CHECK(rd__sstr_case(ex[j].key.gs.nodual | (uint32_t)RD_NODUAL_ONEPASS, &pc) == want,
                      "%s: the one-pass colour pass", kForm[i].what);
                CHECK(rd__sstr_case(ex[j].key.gs.nodual | (uint32_t)RD_NODUAL_NODISCARD, &pc) == -1,
                      "%s: the discard-free build taken", kForm[i].what);
            }
        }
        g_rd.noDual = was;
    }
}

static void t3Refused(void)
{
    IcoDrawCB base;
    memset(&base, 0, sizeof(base));
    base.mode[0] = TEX;
    base.mode[1] = (uint32_t)ICO_TEXFMT_RGBA32 << 8;
    CHECK(rd__sstr_case(0u, &base) == RD_SSTR_TEX, "the reduction's");
    static const uint32_t kHeld[] = {
        ICO_DF_DECAL,    ICO_DF_FBA,   ICO_DF_PABE,     ICO_DF_PREMUL,    ICO_DF_C1_DST,
        ICO_DF_NEAREST,  ICO_DF_FOLD,  ICO_DF_ABOVE1X,  ICO_DF_GS_LOD,    ICO_DF_DATM,
        ICO_DF_DATE_DST, ICO_DF_PLANE, ICO_DF_AA1_FULL, ICO_DF_A1X_PAIRS, ICO_DF_GS_BILINEAR_GRID,
    };
    for (size_t i = 0; i < sizeof(kHeld) / sizeof(kHeld[0]); i++) {
        IcoDrawCB cb = base;
        cb.mode[0] |= kHeld[i];
        CHECK(rd__sstr_case(0u, &cb) == -1, "flag 0x%X taken", kHeld[i]);
        cb.mode[0] &= ~(uint32_t)ICO_DF_TEXTURED & ~(uint32_t)ICO_DF_TCC_RGBA;
        if (kHeld[i] != (uint32_t)ICO_DF_DECAL) {
            CHECK(rd__sstr_case(0u, &cb) == -1, "flag 0x%X taken untextured", kHeld[i]);
        }
    }
    /* the TEXA bits sprite_ps never reads under these flags: free */
    {
        IcoDrawCB cb = base;
        cb.mode[0] |= (uint32_t)ICO_DF_TEXA_MAG_LINEAR | (uint32_t)ICO_DF_TEXA_CLAMP_S;
        cb.mode[1] |= 0x2u; /* a TEXA word: RGBA32 leaves the texel */
        CHECK(rd__sstr_case(0u, &cb) == RD_SSTR_TEX, "the TEXA bits refused");
    }
    {
        IcoDrawCB cb = base;
        cb.mode[0] &= ~(uint32_t)ICO_DF_TCC_RGBA;
        CHECK(rd__sstr_case(0u, &cb) == -1, "no TCC taken");
        cb = base;
        cb.mode[1] = (uint32_t)ICO_TEXFMT_RGB24 << 8;
        CHECK(rd__sstr_case(0u, &cb) == -1, "RGB24 taken");
        cb = base;
        cb.mode[2] = 6u | (1u << 8);
        CHECK(rd__sstr_case(0u, &cb) == -1, "an alpha test on TEX taken");
        cb.mode[0] = 0u;
        CHECK(rd__sstr_case(0u, &cb) == -1, "an alpha test on FLAT taken");
    }
    {
        IcoDrawCB cb = base;
        cb.mode[0] |= (uint32_t)ICO_DF_DATE;
        cb.mode[2] = 6u | (1u << 8);
        cb.mode[3] = 0u;
        CHECK(rd__sstr_case(0u, &cb) == RD_SSTR_DATE_GT, "the shadow composite refused");
        cb.mode[3] = 200u;
        CHECK(rd__sstr_case(0u, &cb) == RD_SSTR_DATE_GT, "another reference refused (data)");
        cb.mode[2] = 5u | (1u << 8);
        CHECK(rd__sstr_case(0u, &cb) == -1, "GEQUAL taken");
        cb.mode[2] = 6u | (1u << 8) | (1u << 16);
        CHECK(rd__sstr_case(0u, &cb) == -1, "an AFAIL split taken");
        cb.mode[2] = 0u;
        CHECK(rd__sstr_case(0u, &cb) == -1, "DATE without the test taken");
    }
    {
        IcoDrawCB cb = base;
        cb.mode[0] |= (uint32_t)ICO_DF_NODUAL_FACTOR;
        CHECK(rd__sstr_case(0u, &cb) == -1, "a pass bit on a dual-source key taken");
        CHECK(rd__sstr_case((uint32_t)RD_NODUAL_ONEPASS, &base) == -1, "one-pass without two-pass");
        CHECK(rd__sstr_case(1u | (uint32_t)RD_NODUAL_NODISCARD, &base) == -1, "discard-free");
        CHECK(rd__sstr_case(1u | 4u, &base) == -1, "the fast build");
    }
}

static void t4Built(void)
{
    for (int c = 0; c < RD_SSTR_COUNT; c++) {
        const bool asf = c == RD_SSTR_DATE_GT_ASF || c == RD_SSTR_FLAT_ASF;
        const bool sprite = c <= RD_SSTR_FLAT_ASF || c == RD_SSTR_TEX_FADES;
        CHECK(rd__sstr_built(c, false) == !asf, "case %d dual-built", c);
        CHECK(rd__sstr_built(c, true) == sprite, "case %d _nodual-built", c);
    }
    CHECK(!rd__sstr_built(-1, false) && !rd__sstr_built(RD_SSTR_COUNT, true), "out of range");
}

/* rd_soft_fold.c compWords and the reduction's g for n composites */
static void foldCb(IcoDrawCB *cb, uint32_t n)
{
    memset(cb, 0, sizeof(*cb));
    uint32_t b = 64u << 16;
    for (uint32_t k = 0; k < n; k++) {
        b |= (24u + k) << (8u * k);
        b |= 1u << (24u + k);
        cb->mode[2 + k] = (uint32_t)ICO_DF_TCC_RGBA;
        cb->blend[1 + k] = 0x80808080u;
    }
    cb->blend[0] = b;
    cb->mode[0] = TEX;
    cb->col[0] = 149u;
    cb->col[1] = 142u;
    cb->col[2] = 139u;
    cb->col[3] = 128u;
}

static void t5FoldBlit(void)
{
    IcoDrawCB cb;
    foldCb(&cb, 1);
    CHECK(rd__sstr_fold_case(&cb) == RD_SSTR_FOLD_ONE, "one composite");
    foldCb(&cb, 2);
    CHECK(rd__sstr_fold_case(&cb) == RD_SSTR_FOLD_TWO, "two composites");
    foldCb(&cb, 2);
    cb.blend[0] &= ~(255u << 16);
    CHECK(rd__sstr_fold_case(&cb) == -1, "the GS floor's rounding taken");
    foldCb(&cb, 1);
    cb.mode[0] |= (uint32_t)ICO_DF_FOLD;
    CHECK(rd__sstr_fold_case(&cb) == RD_SSTR_FOLD_ONE, "the fades fold of no step: the plain case");
    cb.aux1[0] = 2u | 8u | (1u << 5);
    CHECK(rd__sstr_fold_case(&cb) == RD_SSTR_FOLD_ONE_FADES, "the fades fold of two steps");
    foldCb(&cb, 2);
    cb.mode[0] |= (uint32_t)ICO_DF_FOLD;
    cb.aux1[0] = 4u | (1u << 7);
    CHECK(rd__sstr_fold_case(&cb) == RD_SSTR_FOLD_TWO_FADES, "two composites, four steps");
    cb.aux1[0] = 5u;
    CHECK(rd__sstr_fold_case(&cb) == -1, "five steps taken (the entries write out four)");
    foldCb(&cb, 2);
    cb.aux1[0] = 3u; /* without DF_FOLD the steps are not read */
    CHECK(rd__sstr_fold_case(&cb) == RD_SSTR_FOLD_TWO, "steps without DF_FOLD: the plain case");
    foldCb(&cb, 1);
    cb.mode[0] |= (uint32_t)ICO_DF_DECAL;
    CHECK(rd__sstr_fold_case(&cb) == -1, "g's DECAL taken");
    foldCb(&cb, 1);
    cb.mode[2] |= (uint32_t)ICO_DF_FBA;
    CHECK(rd__sstr_fold_case(&cb) == -1, "a composite's FBA taken");
    foldCb(&cb, 2);
    cb.mode[3] |= (uint32_t)ICO_DF_DECAL;
    CHECK(rd__sstr_fold_case(&cb) == -1, "the second's DECAL taken");
    foldCb(&cb, 1);
    cb.blend[0] = (cb.blend[0] & ~(3u << 24)) | (2u << 24);
    CHECK(rd__sstr_fold_case(&cb) == -1, "the second alone taken");

    IcoDrawCB p;
    memset(&p, 0, sizeof(p));
    for (int i = 0; i < 4; i++) {
        p.col[i] = 0x80u;
    }
    p.mode[0] = TEX;
    CHECK(rd__sstr_blit_case(&p, false) == RD_SSTR_BLIT, "the present's");
    CHECK(rd__sstr_blit_case(&p, true) == RD_SSTR_BLIT_TONE, "the present's with tone");
    p.col[2] = 0x7Fu;
    CHECK(rd__sstr_blit_case(&p, false) == -1, "another tint taken");
    p.col[2] = 0x80u;
    p.mode[1] = (uint32_t)ICO_TEXFMT_RGB24 << 8;
    CHECK(rd__sstr_blit_case(&p, false) == -1, "RGB24 taken");
    p.mode[1] = 0u;
    p.mode[0] |= (uint32_t)ICO_DF_DECAL;
    CHECK(rd__sstr_blit_case(&p, false) == -1, "DECAL taken");
}

static void t6Slots(void)
{
    for (int c = 0; c < RD_SSTR_COUNT; c++) {
        CHECK(rd__sstr_fs(c) == (c >= RD_SSTR_FOLD_ONE_FADES
                                     ? RD_FS_SSTR_FOLD_ONE_FADES + (c - RD_SSTR_FOLD_ONE_FADES)
                                     : RD_FS_SSTR_TEX + c),
              "slot of %d", c);
        CHECK(rd__sstr_fs_name(rd__sstr_fs(c)) != NULL &&
                  strcmp(rd__sstr_fs_name(rd__sstr_fs(c)), rd__sstr_name(c)) == 0,
              "name of %d", c);
        CHECK(rd__sstr_fs_tex3(rd__sstr_fs(c)) ==
                  (c == RD_SSTR_FOLD_ONE || c == RD_SSTR_FOLD_TWO || c == RD_SSTR_FOLD_ONE_FADES ||
                   c == RD_SSTR_FOLD_TWO_FADES),
              "layout of %d", c);
        CHECK(rd__sstr_on(c) == false, "case %d on without a self-test", c);
    }
    CHECK(rd__sstr_fs_name(RD_FS_SPRITE) == NULL, "sprite_ps named");
    CHECK(RD_FS_SLOTS <= RD_LIST_DRAWS_FS, "RD_FS_SLOTS %d past rd_list_draws.h's %u",
          (int)RD_FS_SLOTS, RD_LIST_DRAWS_FS);
    RdPipeKeyInt keys[4];
    memset(keys, 0, sizeof(keys));
    keys[0].fs = RD_FS_SPRITE_REDUCE;
    keys[1].fs = RD_FS_SOFT_FOLD;
    keys[2] = rd__post_key(RD_VS_BLIT, RD_FS_BLIT, RHI_FMT_RGBA8_UNORM);
    CHECK(rd__sstr_keys(keys, 4u, 3u) == 3u, "keys added while every entry is off");
}

static char *slurp(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) {
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *b = (char *)malloc((size_t)n + 1u);
    if (b && fread(b, 1, (size_t)n, f) != (size_t)n) {
        free(b);
        b = NULL;
    }
    if (b) {
        b[n] = '\0';
    }
    fclose(f);
    return b;
}

static int countOf(const char *s, const char *w)
{
    int n = 0;
    for (const char *p = strstr(s, w); p; p = strstr(p + 1, w)) {
        n++;
    }
    return n;
}

static void t7Text(void)
{
    char *a = slurp(ICO_SHADER_SRC_DIR "/sprite_straight.hlsl");
    char *b = slurp(ICO_SHADER_SRC_DIR "/blit_straight.hlsl");
    CHECK(a && b, "the shaders not read");
    if (a && b) {
        CHECK(countOf(a, "for (") == 0 && countOf(a, "while (") == 0, "a loop in sprite_straight");
        CHECK(countOf(b, "for (") == 0 && countOf(b, "while (") == 0, "a loop in blit_straight");
        CHECK(countOf(a, "if (") == 2 && countOf(a, "discard;") == 1 &&
                  countOf(a, "[branch] if (split != 0u)") == 1,
              "sprite_straight's two branches are not the discard and the fold's row split");
        CHECK(countOf(a, "SS_FADE_STEP(u0, r0, 3u, g_aux0.w)") == 1 &&
                  countOf(a, "SS_FADE_STEP(u1, rb, 3u, g_aux0.w)") == 1,
              "the fades fold's four steps not written out for both rows");
        CHECK(countOf(b, "if (") == 0 && countOf(b, "discard") == 0, "a branch in blit_straight");
        CHECK(strstr(a, "g_mode.w") != NULL, "the alpha reference not read as data");
    }
    free(a);
    free(b);
    CHECK((uint32_t)ICO_DF_TEXTURED == 1u && (uint32_t)ICO_DF_TCC_RGBA == 4u &&
              (uint32_t)ICO_DF_DATE == 128u && (uint32_t)ICO_DF_FIX_FACTOR == 32u,
          "a DF value moved");
    CHECK(RD_ATST_GREATER == 6, "ATST_GREATER moved");
}

static void t8Fades(void)
{
    IcoDrawCB base;
    memset(&base, 0, sizeof(base));
    base.mode[0] = TEX | (uint32_t)ICO_DF_FOLD;
    base.mode[1] = (uint32_t)ICO_TEXFMT_RGBA32 << 8;
    base.aux0[0] = 0x50101010u;
    base.aux1[1] = 0x80808080u;
    base.aux1[2] = 40u | (400u << 16);
    for (uint32_t n = 0; n <= 7u; n++) {
        IcoDrawCB cb = base;
        cb.aux1[0] = n | 8u | (n >= 2u ? 1u << 5 : 0u);
        const int want = n >= 1u && n <= 4u ? RD_SSTR_TEX_FADES : -1;
        CHECK(rd__sstr_case(0u, &cb) == want, "%u steps: case %d, want %d", n,
              rd__sstr_case(0u, &cb), want);
        /* the two-pass blend's alpha pass: c0 alone, the same case */
        cb.mode[0] |= (uint32_t)ICO_DF_NODUAL_ALPHA_PASS;
        CHECK(rd__sstr_case(1u, &cb) == want, "%u steps, the alpha pass", n);
        /* the colour pass's As output: none written for the fold */
        cb.mode[0] =
            (cb.mode[0] & ~(uint32_t)ICO_DF_NODUAL_ALPHA_PASS) | (uint32_t)ICO_DF_NODUAL_FACTOR;
        CHECK(rd__sstr_case(1u, &cb) == -1, "%u steps, the colour pass's As taken", n);
    }
    {
        IcoDrawCB cb = base;
        cb.aux1[0] = 4u | (15u << 4); /* every step bars-only, the GS's floor */
        CHECK(rd__sstr_case(0u, &cb) == RD_SSTR_TEX_FADES, "bars-only steps refused");
        cb.aux1[2] = 0u | (0xFFFFu << 16); /* no bar: data */
        CHECK(rd__sstr_case(0u, &cb) == RD_SSTR_TEX_FADES, "no bar refused");
        cb.mode[2] = 6u | (1u << 8);
        CHECK(rd__sstr_case(0u, &cb) == -1, "an alpha test taken");
        cb = base;
        cb.aux1[0] = 2u;
        cb.mode[1] = (uint32_t)ICO_TEXFMT_RGB24 << 8;
        CHECK(rd__sstr_case(0u, &cb) == -1, "RGB24 taken (TEXA's expansion)");
        cb = base;
        cb.aux1[0] = 2u;
        cb.mode[0] &= ~(uint32_t)ICO_DF_TCC_RGBA;
        CHECK(rd__sstr_case(0u, &cb) == -1, "no TCC taken");
        cb = base;
        cb.aux1[0] = 2u;
        cb.mode[0] |= (uint32_t)ICO_DF_FIX_FACTOR;
        CHECK(rd__sstr_case(0u, &cb) == -1, "the FIX output taken");
        cb = base;
        cb.aux1[0] = 2u;
        cb.mode[0] &= ~((uint32_t)ICO_DF_TEXTURED | (uint32_t)ICO_DF_TCC_RGBA);
        CHECK(rd__sstr_case(0u, &cb) == -1, "untextured taken");
    }
    static const uint32_t kHeld[] = {
        ICO_DF_DECAL,     ICO_DF_FBA,
        ICO_DF_PABE,      ICO_DF_PREMUL,
        ICO_DF_C1_DST,    ICO_DF_NEAREST,
        ICO_DF_ABOVE1X,   ICO_DF_GS_LOD,
        ICO_DF_DATM,      ICO_DF_DATE_DST,
        ICO_DF_PLANE,     ICO_DF_AA1_FULL,
        ICO_DF_A1X_PAIRS, ICO_DF_GS_BILINEAR_GRID,
        ICO_DF_DATE,
    };
    for (size_t i = 0; i < sizeof(kHeld) / sizeof(kHeld[0]); i++) {
        IcoDrawCB cb = base;
        cb.aux1[0] = 3u;
        cb.mode[0] |= kHeld[i];
        CHECK(rd__sstr_case(0u, &cb) == -1, "flag 0x%X with the fold taken", kHeld[i]);
    }
    CHECK(rd__sstr_built(RD_SSTR_TEX_FADES, false) && rd__sstr_built(RD_SSTR_TEX_FADES, true),
          "the fades entry or its twin not built");
    CHECK(rd__sstr_fs(RD_SSTR_TEX_FADES) == RD_FS_SSTR_TEX_FADES, "its slot");
    CHECK(strcmp(rd__sstr_name(RD_SSTR_TEX_FADES), "sprite_straight_tex_fades_ps") == 0,
          "its name");
    CHECK(!rd__sstr_fs_tex3(RD_FS_SSTR_TEX_FADES), "the three-texture layout");
    CHECK(rd__sstr_group(RD_SSTR_TEX_FADES) == RD_SSTR_G_TEX_FADES &&
              strcmp(rd__sstr_group_tag(RD_SSTR_G_TEX_FADES), "reducefades") == 0,
          "its group");
    CHECK(rd__sstr_group_test(RD_SSTR_G_TEX_FADES) == RD_SSTR_T_FADES &&
              rd__sstr_group_test(RD_SSTR_G_TEX) == RD_SSTR_T_SPRITE,
          "its self-test not its own");
    /* the lean slot it stands for: the reduction's, beside the plain case's */
    RdPipeKeyInt keys[2];
    memset(keys, 0, sizeof(keys));
    keys[0].fs = RD_FS_SPRITE_REDUCE;
    CHECK(rd__sstr_keys(keys, 2u, 1u) == 1u, "its key added while off");
}

/* the reduction's own run (rd__sstr_own_holds): its run flushed by its own
 * command inside the reduction's window takes its own note; a run flushed by
 * the next command's doScreen never takes that command's note (`ord < cur`
 * kept for it), nor does a run outside the window */
static void t9OwnRun(void)
{
    CHECK(rd__sstr_own_env("") == -1 && rd__sstr_own_env("0") == 0 && rd__sstr_own_env("1") == 1 &&
              rd__sstr_own_env("sabotage") == 2,
          "ICO_RD_SSTR_OWN_RUN words");
    /* opened and flushed by command 7: owner 8, cur 7 */
    CHECK(rd__sstr_own_holds(7u, 8u, 7u, true), "its own note in the window");
    CHECK(!rd__sstr_own_holds(7u, 8u, 7u, false), "outside the reduction's window");
    CHECK(!rd__sstr_own_holds(6u, 8u, 7u, true), "an older command's note");
    /* opened by 5, flushed while 7 is replayed: 7's note is the next run's */
    CHECK(!rd__sstr_own_holds(7u, 6u, 7u, true), "the next run's note taken");
    CHECK(!rd__soft_hw_run_holds(7u, 6u, 7u), "run holds: the next run's note");
    CHECK(rd__soft_hw_run_holds(5u, 6u, 7u), "run holds: the run's opener");
    CHECK(!rd__soft_hw_run_holds(7u, 8u, 7u), "run holds: its own command (the own run's case)");
    CHECK(!rd__sstr_own_holds(7u, 0u, 7u, true), "outside a screen run's draw");
}

int main(void)
{
    t1Env();
    t2Cases();
    t3Refused();
    t4Built();
    t5FoldBlit();
    t6Slots();
    t7Text();
    t8Fades();
    t9OwnRun();
    if (failures) {
        printf("rd_sprite_straight_test: %d failures\n", failures);
        return 1;
    }
    printf("rd_sprite_straight_test: ok\n");
    return 0;
}
