/* rd_comp_spec_test.c: the pure parts of the shadow composites' and levels'
 * own entry (port/render/rd_comp_spec.c, CPU only, no device).
 *   rd_comp_spec_key_form: the composites' key as the planner makes it from
 *     shadow.c's state (ATST GREATER 0, AFAIL KEEP, Z ALWAYS without write,
 *     the LERP As; with SCENE's depth and without; DATE's stencil test of the
 *     bit) and the levels' (no blend, no alpha test, no depth) take their
 *     forms; each field the forms hold, changed alone, refuses
 *   rd_comp_spec_flags_why: the planner's flags for those keys with the
 *     texture's TEXTURED and TCC pass, DATE by the snapshot (DF_DATE, with or
 *     without DATM) among them; each other flag sprite_ps reads, added alone,
 *     refuses, with or without DATE; a flag it never reads in this build
 *     does not; the TEXA word
 *   rd_comp_spec_flag_of: each refusing flag named, the first in its order;
 *     none for a word the gate takes; the flags' words
 *   rd__comp_spec_twin: the fragment entry alone differs
 *   the two-pass blend (g_rd.noDual): the composite's two passes as
 *     rd__expand_no_dual makes them (the colour pass under mask RGB, the
 *     alpha pass under mask A) and the level's one pass take their forms
 *     with gs.nodual 1, their DrawCB words with the pass bits pass; the
 *     one-pass blend's, the discard-free and the fast builds' bits, a mask
 *     of the other pass and a Z write refuse; their twins keep gs.nodual;
 *     a draw noted on a class whose row does not take the entry is kept
 *     for the device
 *   without a device: a draw noted and its run's bind (rd__comp_spec_turn)
 *     leave the pipeline as it was, counted as seen and kept; the start-up
 *     set gains no twin; the self-test is not asked
 *     ICO_RD_NO_DUAL read once whatever the notes (not at every draw)
 *   ICO_RD_COMP_SPEC's words, the bench's force and its DATE set-up switch,
 *   the reasons' words, the attempt ledger's row */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "attempt_ledger.h"
#include "rd_bench.h"
#include "rd_comp_spec.h"
#include "rd_fastps.h"    /* RD_NODUAL_FAST */
#include "rd_nodiscard.h" /* RD_NODUAL_NODISCARD */
#include "rd_onepass.h"   /* RD_NODUAL_ONEPASS */
#include "shader_consts.h"

static int failures;
#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                 \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

/* the planner's one pass for state s (a sprite command's triangles) */
static RdDrawPass planned(const RdStateBlock *s, uint8_t space, RhiFormat depth)
{
    RdDrawPass dp[2];
    memset(dp, 0, sizeof(dp));
    const int np =
        rd__plan_screen_draw(s, RD_PRIM_TRIANGLES, space, RHI_FMT_RGBA8_UNORM, depth, dp);
    CHECK(np == 1);
    return dp[0];
}

/* shadow.c's composite: ALPHA 0x44 (the LERP As), ABE, TEST ATE ATST
 * GREATER AREF 0 AFAIL KEEP, ZTE ZTST ALWAYS, Z write off (dateOn: DATE,
 * DATM 0) */
static RdStateBlock compositeState(bool dateOn)
{
    RdStateBlock s;
    rd__reset_state_block(&s);
    s.ds.test = rd_test_from_gs(dateOn ? 0x3400Du : 0x3000Du);
    s.ds.zwrite = RD_ZWRITE_OFF;
    s.ds.abe = 1;
    s.ds.blend = RD_BLEND_LERP_AS;
    s.ds.colorMask = 0xF;
    return s;
}

/* a level: ABE 0, TEST ZTE ZTST ALWAYS (no alpha test) */
static RdStateBlock levelState(void)
{
    RdStateBlock s;
    rd__reset_state_block(&s);
    s.ds.test = rd_test_from_gs(RD_TEST_Z_ALWAYS);
    s.ds.zwrite = RD_ZWRITE_OFF;
    s.ds.abe = 0;
    s.ds.colorMask = 0xF;
    return s;
}

static void testForms(void)
{
    for (int space = 0; space < 2; space++) {
        const uint8_t sp = space ? RD_SPACE_WORLD : RD_SPACE_UI;
        for (int dz = 0; dz < 2; dz++) {
            const RhiFormat depth = dz ? RHI_FMT_D32F_S8 : RHI_FMT_UNKNOWN;
            RdStateBlock c = compositeState(false);
            const RdDrawPass p = planned(&c, sp, depth);
            /* the planner leaves the alpha test out of the key (atst ALWAYS:
             * the test is DrawCB.mode[2]); a form that asked for the
             * state's ATST GREATER took no composite on any device */
            CHECK(p.key.gs.atst == RD_ATST_ALWAYS && p.key.gs.blend == RD_BLEND_LERP_AS);
            CHECK(rd_comp_spec_key_form(&p.key) == RD_COMP_SPEC_FORM_COMPOSITE);
            /* the planner's flags with the texture's (rd_replay.c fillDrawCB:
             * TEXTURED, MODULATE, TCC) */
            CHECK(rd_comp_spec_flags_why(p.flags | ICO_DF_TEXTURED | ICO_DF_TCC_RGBA,
                                         (uint32_t)RD_TEXA_80_80) == RD_COMP_SPEC_WHY_NONE);
            /* each field the form holds, alone */
            RdPipeKeyInt k = p.key;
            k.fs = RD_FS_SPRITE_TEXA;
            CHECK(rd_comp_spec_key_form(&k) == RD_COMP_SPEC_FORM_NONE);
            k = p.key;
            k.gs.nodual = 1;
            CHECK(rd_comp_spec_key_form(&k) == RD_COMP_SPEC_FORM_NONE);
            k = p.key;
            k.dst = RHI_DST_READ_ATTACHMENT;
            CHECK(rd_comp_spec_key_form(&k) == RD_COMP_SPEC_FORM_NONE);
            k = p.key;
            k.gs.msaa = 4;
            CHECK(rd_comp_spec_key_form(&k) == RD_COMP_SPEC_FORM_NONE);
            k = p.key;
            k.gs.aa1 = 1;
            CHECK(rd_comp_spec_key_form(&k) == RD_COMP_SPEC_FORM_NONE);
            k = p.key;
            k.gs.prim = RD_PRIM_LINES;
            CHECK(rd_comp_spec_key_form(&k) == RD_COMP_SPEC_FORM_NONE);
            k = p.key;
            k.colorFmt = RHI_FMT_RGBA16F;
            CHECK(rd_comp_spec_key_form(&k) == RD_COMP_SPEC_FORM_NONE);
            k = p.key;
            k.gs.afailSplit = 1;
            CHECK(rd_comp_spec_key_form(&k) == RD_COMP_SPEC_FORM_NONE);
            k = p.key;
            k.gs.colorMask = 0x7;
            CHECK(rd_comp_spec_key_form(&k) == RD_COMP_SPEC_FORM_NONE);
            k = p.key;
            k.gs.blend = RD_BLEND_CS_AS_ADD_CD;
            CHECK(rd_comp_spec_key_form(&k) == RD_COMP_SPEC_FORM_NONE);
            k = p.key;
            k.gs.atst = RD_ATST_GEQUAL;
            CHECK(rd_comp_spec_key_form(&k) == RD_COMP_SPEC_FORM_NONE);
            k = p.key;
            k.gs.zwrite = RD_ZWRITE_ON;
            CHECK(rd_comp_spec_key_form(&k) == RD_COMP_SPEC_FORM_NONE);
            k = p.key;
            k.gs.stencil = RD_STENCIL_INCR;
            CHECK(rd_comp_spec_key_form(&k) == RD_COMP_SPEC_FORM_NONE);
            k = p.key;
            k.gs.program = RD_PROG_SHADOW_VOLUME;
            CHECK(rd_comp_spec_key_form(&k) == RD_COMP_SPEC_FORM_NONE);
            /* the twin: the fragment entry alone */
            const RdPipeKeyInt t = rd__comp_spec_twin(&p.key);
            CHECK(t.fs == RD_FS_SPRITE_COMP);
            RdPipeKeyInt back = t;
            back.fs = p.key.fs;
            CHECK(memcmp(&back, &p.key, sizeof(back)) == 0);
            CHECK(rd_comp_spec_key_form(&t) == RD_COMP_SPEC_FORM_NONE); /* not twinned again */
            /* DATE through the stencil bit: the bit's test, DATE out of the flags */
            if (dz) {
                RdStateBlock cd = compositeState(true);
                RdDrawPass pd = planned(&cd, sp, depth);
                if (rd__date_stencil_pass(&pd)) {
                    CHECK(pd.key.gs.stencil == RD_STENCIL_DATE_TEST0);
                    CHECK(rd_comp_spec_key_form(&pd.key) == RD_COMP_SPEC_FORM_COMPOSITE);
                    CHECK(rd_comp_spec_flags_why(pd.flags | ICO_DF_TEXTURED | ICO_DF_TCC_RGBA,
                                                 0u) == RD_COMP_SPEC_WHY_NONE);
                } else {
                    printf("FAIL %s:%d: the DATE composite has no stencil twin with a depth\n",
                           __FILE__, __LINE__);
                    failures++;
                }
                /* DATE by the snapshot: in the flags, taken (both entries test it
                 * in the shader, the same first statement) */
                const RdDrawPass ps = planned(&cd, sp, depth);
                CHECK((ps.flags & ICO_DF_DATE) != 0u);
                CHECK(rd_comp_spec_key_form(&ps.key) == RD_COMP_SPEC_FORM_COMPOSITE);
                CHECK(rd_comp_spec_flags_why(ps.flags | ICO_DF_TEXTURED | ICO_DF_TCC_RGBA, 0u) ==
                      RD_COMP_SPEC_WHY_NONE);
            }
            /* the level: no depth alone */
            RdStateBlock l = levelState();
            const RdDrawPass pl = planned(&l, sp, depth);
            CHECK(rd_comp_spec_key_form(&pl.key) ==
                  (dz ? RD_COMP_SPEC_FORM_NONE : RD_COMP_SPEC_FORM_LEVEL));
            if (!dz) {
                CHECK(rd_comp_spec_flags_why(pl.flags | ICO_DF_TEXTURED | ICO_DF_TCC_RGBA, 0u) ==
                      RD_COMP_SPEC_WHY_NONE);
                k = pl.key;
                k.gs.atst = RD_ATST_GREATER;
                CHECK(rd_comp_spec_key_form(&k) == RD_COMP_SPEC_FORM_NONE);
                k = pl.key;
                k.gs.stencil = RD_STENCIL_DATE_TEST0;
                CHECK(rd_comp_spec_key_form(&k) == RD_COMP_SPEC_FORM_NONE);
            }
        }
    }
}

static void testFlags(void)
{
    const uint32_t fixed = (uint32_t)ICO_DF_TEXTURED | (uint32_t)ICO_DF_TCC_RGBA;
    CHECK(RD_COMP_SPEC_FIXED == fixed);
    CHECK(rd_comp_spec_flags_why(fixed, 0u) == RD_COMP_SPEC_WHY_NONE);
    /* every TEXA mode word with an RGBA32 texel; a 24- or 16-bit one refused */
    CHECK(rd_comp_spec_flags_why(fixed, 0xFFu) == RD_COMP_SPEC_WHY_NONE);
    CHECK(rd_comp_spec_flags_why(fixed, 1u << 8) == RD_COMP_SPEC_WHY_TEXFMT);
    CHECK(rd_comp_spec_flags_why(fixed, 2u << 8) == RD_COMP_SPEC_WHY_TEXFMT);

    /* each flag sprite_ps reads, alone over the fixed ones, and each fixed
     * one taken away */
    static const struct {
        uint32_t bit;
        int flag;
    } kRead[] = {
        {ICO_DF_DECAL, RD_COMP_SPEC_FLAG_DECAL},     {ICO_DF_FBA, RD_COMP_SPEC_FLAG_FBA},
        {ICO_DF_PABE, RD_COMP_SPEC_FLAG_PABE},       {ICO_DF_FIX_FACTOR, RD_COMP_SPEC_FLAG_FIX},
        {ICO_DF_PREMUL, RD_COMP_SPEC_FLAG_PREMUL},   {ICO_DF_C1_DST, RD_COMP_SPEC_FLAG_PREMUL},
        {ICO_DF_GS_LOD, RD_COMP_SPEC_FLAG_GS_LOD},   {ICO_DF_NEAREST, RD_COMP_SPEC_FLAG_NEAREST},
        {ICO_DF_ABOVE1X, RD_COMP_SPEC_FLAG_ABOVE1X}, {ICO_DF_FOLD, RD_COMP_SPEC_FLAG_FOLD},
    };

    const uint32_t date = (uint32_t)ICO_DF_DATE;
    for (size_t i = 0; i < sizeof(kRead) / sizeof(kRead[0]); i++) {
        CHECK((RD_COMP_SPEC_READ & kRead[i].bit) != 0u);
        CHECK(rd_comp_spec_flags_why(fixed | kRead[i].bit, 0u) == RD_COMP_SPEC_WHY_FLAGS);
        CHECK(rd_comp_spec_flags_why(fixed | date | kRead[i].bit, 0u) == RD_COMP_SPEC_WHY_FLAGS);
        CHECK(rd_comp_spec_flag_of(fixed | kRead[i].bit) == kRead[i].flag);
        CHECK(rd_comp_spec_flag_of(fixed | date | kRead[i].bit) == kRead[i].flag);
    }
    /* DATE by the snapshot: read, and taken with or without DATM */
    CHECK(RD_COMP_SPEC_DATE == date && (RD_COMP_SPEC_READ & date) != 0u);
    CHECK(rd_comp_spec_flags_why(fixed | date, 0u) == RD_COMP_SPEC_WHY_NONE);
    CHECK(rd_comp_spec_flags_why(fixed | date | ICO_DF_DATM, 0u) == RD_COMP_SPEC_WHY_NONE);
    CHECK(rd_comp_spec_flags_why(fixed | date, 1u << 8) == RD_COMP_SPEC_WHY_TEXFMT);
    CHECK(rd_comp_spec_flags_why(ICO_DF_TEXTURED | date, 0u) == RD_COMP_SPEC_WHY_FLAGS);
    /* the flag named: the first in the order; none for a word taken */
    CHECK(rd_comp_spec_flag_of(fixed) == RD_COMP_SPEC_FLAG_COUNT);
    CHECK(rd_comp_spec_flag_of(fixed | date | ICO_DF_DATM) == RD_COMP_SPEC_FLAG_COUNT);
    CHECK(rd_comp_spec_flag_of(0u) == RD_COMP_SPEC_FLAG_UNTEXTURED);
    CHECK(rd_comp_spec_flag_of(ICO_DF_TCC_RGBA | ICO_DF_FIX_FACTOR) ==
          RD_COMP_SPEC_FLAG_UNTEXTURED);
    CHECK(rd_comp_spec_flag_of(ICO_DF_TEXTURED) == RD_COMP_SPEC_FLAG_RGB);
    CHECK(rd_comp_spec_flag_of(fixed | ICO_DF_FIX_FACTOR | ICO_DF_PABE) == RD_COMP_SPEC_FLAG_FIX);
    CHECK(rd_comp_spec_flag_of(fixed | ICO_DF_ABOVE1X | ICO_DF_FIX_FACTOR) ==
          RD_COMP_SPEC_FLAG_ABOVE1X);
    for (int f = 0; f < RD_COMP_SPEC_FLAG_COUNT; f++) {
        CHECK(rd__comp_spec_flag_text(f)[0] != '?');
    }
    CHECK(strcmp(rd__comp_spec_flag_text(RD_COMP_SPEC_FLAG_COUNT), "?") == 0);
    CHECK(rd_comp_spec_flags_why(ICO_DF_TEXTURED, 0u) == RD_COMP_SPEC_WHY_FLAGS);
    CHECK(rd_comp_spec_flags_why(ICO_DF_TCC_RGBA, 0u) == RD_COMP_SPEC_WHY_FLAGS);
    CHECK(rd_comp_spec_flags_why(0u, 0u) == RD_COMP_SPEC_WHY_FLAGS);
    /* bits read only by other builds, or under a refused one: taken */
    static const uint32_t kOther[] = {
        ICO_DF_DATM,
        ICO_DF_TEXA_MAG_LINEAR,
        ICO_DF_TEXA_MIN_LINEAR,
        ICO_DF_TEXA_CLAMP_S,
        ICO_DF_TEXA_CLAMP_T,
        ICO_DF_PLANE,
        ICO_DF_GS_BILINEAR_GRID,
        ICO_DF_NODUAL_FACTOR,
        ICO_DF_NODUAL_ALPHA_PASS,
    };
    for (size_t i = 0; i < sizeof(kOther) / sizeof(kOther[0]); i++) {
        CHECK((RD_COMP_SPEC_READ & kOther[i]) == 0u);
        CHECK(rd_comp_spec_flags_why(fixed | kOther[i], 0u) == RD_COMP_SPEC_WHY_NONE);
    }
}

/* the two-pass blend's passes (g_rd.noDual, set by hand: no device) */
static void testTwoPass(void)
{
    const bool was = g_rd.noDual;
    g_rd.noDual = true;
    const uint32_t tex = (uint32_t)ICO_DF_TEXTURED | (uint32_t)ICO_DF_TCC_RGBA;
    for (int dz = 0; dz < 2; dz++) {
        const RhiFormat depth = dz ? RHI_FMT_D32F_S8 : RHI_FMT_UNKNOWN;
        RdStateBlock c = compositeState(false);
        const RdDrawPass p = planned(&c, RD_SPACE_WORLD, depth);
        RdDrawPass ex[4];
        const int m = rd__expand_no_dual(&p, 1, ex);
        CHECK(m == 2);
        if (m != 2) {
            continue;
        }
        CHECK(ex[0].key.gs.nodual == 1 && ex[0].key.gs.colorMask == 0x7);
        CHECK((ex[0].flags & ICO_DF_NODUAL_FACTOR) != 0u);
        CHECK(rd_comp_spec_key_form(&ex[0].key) == RD_COMP_SPEC_FORM_COMPOSITE);
        CHECK(rd_comp_spec_flags_why(ex[0].flags | tex, 0u) == RD_COMP_SPEC_WHY_NONE);
        CHECK(ex[1].key.gs.nodual == 1 && ex[1].key.gs.colorMask == 0x8);
        CHECK((ex[1].flags & ICO_DF_NODUAL_ALPHA_PASS) != 0u);
        CHECK(rd_comp_spec_key_form(&ex[1].key) == RD_COMP_SPEC_FORM_ALPHA);
        CHECK(rd_comp_spec_flags_why(ex[1].flags | tex, 0u) == RD_COMP_SPEC_WHY_NONE);
        for (int j = 0; j < 2; j++) {
            /* the twin keeps gs.nodual: the pipeline takes sprite_comp_ps_nodual */
            const RdPipeKeyInt t = rd__comp_spec_twin(&ex[j].key);
            CHECK(t.fs == RD_FS_SPRITE_COMP && t.gs.nodual == 1);
            RdPipeKeyInt k = ex[j].key;
            static const uint8_t kBits[] = {RD_NODUAL_ONEPASS, RD_NODUAL_NODISCARD, RD_NODUAL_FAST};
            for (size_t b = 0; b < sizeof(kBits); b++) {
                k = ex[j].key;
                k.gs.nodual = (uint8_t)(k.gs.nodual | kBits[b]);
                CHECK(rd_comp_spec_key_form(&k) == RD_COMP_SPEC_FORM_NONE);
            }
            k = ex[j].key;
            k.gs.zwrite = RD_ZWRITE_ON;
            CHECK(rd_comp_spec_key_form(&k) == RD_COMP_SPEC_FORM_NONE);
            k = ex[j].key;
            k.gs.stencil = RD_STENCIL_INCR;
            CHECK(rd_comp_spec_key_form(&k) == RD_COMP_SPEC_FORM_NONE);
        }
        /* the colour pass under mask RGBA, the alpha pass's form without the two-pass bit */
        RdPipeKeyInt k = ex[0].key;
        k.gs.colorMask = 0xF;
        CHECK(rd_comp_spec_key_form(&k) == RD_COMP_SPEC_FORM_NONE);
        k = ex[1].key;
        k.gs.nodual = 0;
        CHECK(rd_comp_spec_key_form(&k) == RD_COMP_SPEC_FORM_NONE);
        k = ex[1].key;
        k.gs.colorMask = 0x9;
        CHECK(rd_comp_spec_key_form(&k) == RD_COMP_SPEC_FORM_NONE);
        /* the level: one pass, the *_nodual entry */
        RdStateBlock l = levelState();
        const RdDrawPass pl = planned(&l, RD_SPACE_WORLD, RHI_FMT_UNKNOWN);
        const int ml = rd__expand_no_dual(&pl, 1, ex);
        CHECK(ml == 1 && ex[0].key.gs.nodual == 1);
        CHECK(rd_comp_spec_key_form(&ex[0].key) == RD_COMP_SPEC_FORM_LEVEL);
        CHECK(rd_comp_spec_flags_why(ex[0].flags | tex, 0u) == RD_COMP_SPEC_WHY_NONE);
    }
    /* no device and no class row: a composite's pass noted is kept for the
     * device (the class does not take the two-pass entry), no twin in the set */
    rd__comp_spec_init();
    RdStateBlock c = compositeState(false);
    const RdDrawPass p = planned(&c, RD_SPACE_WORLD, RHI_FMT_D32F_S8);
    RdDrawPass ex[4];
    const int m = rd__expand_no_dual(&p, 1, ex);
    CHECK(m == 2);
    IcoDrawCB cb;
    memset(&cb, 0, sizeof(cb));
    cb.mode[0] = ex[0].flags | tex;
    rd__comp_spec_note(&ex[0].key, &cb);
    uint64_t taken = 9, seen = 9;
    int last = -1;
    rd__comp_spec_counts(&taken, &seen, &last);
    CHECK(taken == 0 && seen == 1);
    CHECK(last == (RD_COMP_SPEC_DEFAULT ? RD_COMP_SPEC_WHY_DEVICE : RD_COMP_SPEC_WHY_OFF));
    RdPipeKeyInt keys[4];
    keys[0] = p.key;
    CHECK(rd__comp_spec_keys(keys, 4, 1, 1) == 1);
    CHECK(!rd__comp_spec_on());
    g_rd.noDual = was;
}

static void testNoDevice(void)
{
    rd__comp_spec_init(); /* no device: no module, the state cleared */
    CHECK(!rd__comp_spec_on());
    const char *w = NULL;
    CHECK(rd__comp_spec_test_state(&w) == 0 && w && strcmp(w, "not run") == 0);
    CHECK(rd__comp_spec_selftest()); /* not offered: nothing to check */
    CHECK(rd__comp_spec_test_state(NULL) == 0);
    RdStateBlock c = compositeState(false);
    const RdDrawPass p = planned(&c, RD_SPACE_WORLD, RHI_FMT_D32F_S8);
    IcoDrawCB cb;
    memset(&cb, 0, sizeof(cb));
    cb.mode[0] = p.flags | ICO_DF_TEXTURED | ICO_DF_TCC_RGBA;
    rd__comp_spec_note(&p.key, &cb);
    rd__comp_spec_note(&p.key, NULL); /* nothing */
    /* not of the forms: not seen */
    RdPipeKeyInt other = p.key;
    other.fs = RD_FS_FONT;
    rd__comp_spec_note(&other, &cb);
    uint64_t taken = 9, seen = 9;
    int last = -1;
    rd__comp_spec_counts(&taken, &seen, &last);
    CHECK(taken == 0 && seen == 1);
    /* the default build wants it, so the reason is the missing module */
    CHECK(last == (RD_COMP_SPEC_DEFAULT ? RD_COMP_SPEC_WHY_MODULE : RD_COMP_SPEC_WHY_OFF));
    uint32_t rt = 9, rs = 9;
    rd__comp_spec_replay(&rt, &rs);
    CHECK(rt == 0 && rs == 1);
    /* a join with nothing noted: nothing moves; the split all 0 */
    rd__comp_spec_joined(1u);
    uint32_t sd = 9, sj = 9, sf[RD_COMP_SPEC_FLAG_COUNT];
    rd__comp_spec_replay_split(&sd, &sj, sf);
    CHECK(sd == 0 && sj == 0);
    /* a draw the device keeps first (no module) is not counted by a flag */
    cb.mode[0] = p.flags | ICO_DF_TEXTURED | ICO_DF_TCC_RGBA | ICO_DF_FIX_FACTOR;
    rd__comp_spec_note(&p.key, &cb);
    rd__comp_spec_replay_split(&sd, &sj, sf);
    CHECK(sf[RD_COMP_SPEC_FLAG_FIX] == 0u);
    /* ICO_RD_NO_DUAL read once for every note since the init, not a draw */
    CHECK(rd__comp_spec_env_reads() <= 1u);
    cb.mode[0] = p.flags | ICO_DF_TEXTURED | ICO_DF_TCC_RGBA;
    /* the run's bind: the pipeline as it was */
    const RhiPipeline general = {0x1234u};
    const RhiPipeline got = rd__comp_spec_turn(general, &p.key);
    CHECK(got.id == general.id);
    /* the start-up set: no twin without the module */
    RdPipeKeyInt keys[4];
    keys[0] = p.key;
    CHECK(rd__comp_spec_keys(keys, 4, 1, 1) == 1);
    /* the bench's force: still no module */
    rd__comp_spec_force(1);
    CHECK(!rd__comp_spec_on());
    rd__comp_spec_force(-1);
    rd__date_setup_bench_skip(1);
    CHECK(rd__date_setup_bench_skipped());
    rd__date_setup_bench_skip(0);
    CHECK(!rd__date_setup_bench_skipped());
}

/* the loss ladder (ICO_LOSS_ROW): off for this start, said in the state,
 * the module not asked for; unset again, as before */
static void testLossRung(void)
{
#ifdef _WIN32
    (void)_putenv_s("ICO_LOSS_ROW", "1");
#else
    (void)setenv("ICO_LOSS_ROW", "1", 1);
#endif
    rd__comp_spec_init();
    CHECK(!rd__comp_spec_on());
    RdStateBlock c = compositeState(false);
    const RdDrawPass p = planned(&c, RD_SPACE_WORLD, RHI_FMT_D32F_S8);
    IcoDrawCB cb;
    memset(&cb, 0, sizeof(cb));
    cb.mode[0] = p.flags | ICO_DF_TEXTURED | ICO_DF_TCC_RGBA;
    rd__comp_spec_note(&p.key, &cb);
    uint64_t taken = 9, seen = 9;
    int last = -1;
    rd__comp_spec_counts(&taken, &seen, &last);
    CHECK(taken == 0 && seen == 1 && last == RD_COMP_SPEC_WHY_OFF);
    CHECK(ico_attempt_state_of(ICO_ATT_COMP_SPEC) == ICO_ATT_OFF_DEFAULT);
    CHECK(ico_attempt_why_of(ICO_ATT_COMP_SPEC) != NULL &&
          strstr(ico_attempt_why_of(ICO_ATT_COMP_SPEC), "the loss ladder") != NULL);
#ifdef _WIN32
    (void)_putenv_s("ICO_LOSS_ROW", "");
#else
    (void)unsetenv("ICO_LOSS_ROW");
#endif
    rd__comp_spec_init();
    rd__comp_spec_note(&p.key, &cb);
    rd__comp_spec_counts(&taken, &seen, &last);
    CHECK(last == (RD_COMP_SPEC_DEFAULT ? RD_COMP_SPEC_WHY_MODULE : RD_COMP_SPEC_WHY_OFF));
}

static void testWords(void)
{
    CHECK(rd__comp_spec_env("0") == 0);
    CHECK(rd__comp_spec_env("1") == 1);
    CHECK(rd__comp_spec_env("sabotage") == 2);
    CHECK(rd__comp_spec_env("sabotage-date") == 3);
    CHECK(rd__comp_spec_env("") == -1);
    for (int w = 0; w < RD_COMP_SPEC_WHY_COUNT; w++) {
        CHECK(rd__comp_spec_why_text(w) != NULL && rd__comp_spec_why_text(w)[0] != '?');
    }
    CHECK(strcmp(rd__comp_spec_why_text(RD_COMP_SPEC_WHY_COUNT), "?") == 0);
    CHECK(strcmp(rd__comp_spec_why_text(-1), "?") == 0);
}

static void testLedger(void)
{
    CHECK(ico_attempt_decide_comp_spec(1, 1, -1, 1, 1, 0) == 1);
    CHECK(ico_attempt_state_of(ICO_ATT_COMP_SPEC) == ICO_ATT_ON);
    CHECK(ico_attempt_decide_comp_spec(0, 1, -1, 1, -1, 0) == 0);
    CHECK(ico_attempt_state_of(ICO_ATT_COMP_SPEC) == ICO_ATT_NA);
    CHECK(ico_attempt_decide_comp_spec(1, 1, -1, 1, 0, 0) == 0);
    CHECK(ico_attempt_state_of(ICO_ATT_COMP_SPEC) == ICO_ATT_REFUSED);
}

int main(void)
{
    testForms();
    testFlags();
    testTwoPass();
    testNoDevice();
    testLossRung();
    testWords();
    testLedger();
    printf("rd_comp_spec_test: %s\n", failures ? "FAILED" : "ok");
    return failures ? 1 : 0;
}
