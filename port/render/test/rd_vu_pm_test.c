/* rd_vu_pm_test.c: the premultiplied passes' lean entries' pure part
 * (rd_vu_pm.c, rd_vu_pm.h), CPU only.  argv[1]: port/shaders/common.hlsli.
 *   table    the entry a pass takes at its DrawCB: the four forms of the
 *            alpha test (off on an exact native draw: nd; off elsewhere: s;
 *            GREATER split 1 and AFAIL KEEP: a; split 2: b) by the factor
 *            (As: DF_PREMUL alone, pm; FIX: with DF_FIX_FACTOR, pmfix) and
 *            the GS levels (DF_GS_LOD: lod); the words read at run time
 *            (AREF, FIX, TEX1's fields, C1_DST, the one-pass bit) leaving the entry
 *            as it is; every refusal in its order (plain: no DF_PREMUL;
 *            two-pass (a pass bit or the one-pass bit on a two-pass key;
 *            its single pass is the _nodual builds' entry); texture: untextured, DECAL, TCC off; texel; levels:
 *            nearest, the grid; DATE: DATE, DATM, DATE_DST; plane; crop;
 *            blend: PABE, FBA with FIX or the levels; test: an ATST other
 *            than GREATER, split 3); the sabotage letting DECAL through
 *   fba      the As factor with FBA (the boat scene's sea): the four
 *            entries vu_np_pm_fba_<form>_ps by the form, the run-time words
 *            leaving the entry, the two-pass single pass taken and a pass
 *            bit refused; FBA with FIX, the GS levels, PABE or the planes
 *            kept refused ("blend or FBA")
 *   lean     every pass the lean entries take (rd_vl_eligible) is refused
 *            here as plain, and every pass taken here is refused there as
 *            blend: the two sets never meet
 *   planes   vu_ps's passes (the planes kept): on the GS levels the six
 *            entries vu_pm[fix]_lod_<s|a|b>_ps by the factor and the
 *            form (no nd: an exact native draw's flag does not reach
 *            them), without the levels refused ("planes without GS
 *            levels"), the other refusals as vu_np_ps's
 *   none     the passes the entries do not exist for (sprite_ps, vu_texa_ps,
 *            a destination read, a discard-free twin's or the fast build's
 *            key): -1
 *   mask     the shader's VU_LEAN_PM_BITS and VU_LEAN_LOD_BITS lines
 *            (common.hlsli) against the CPU's words, and every bit of the
 *            lean entries' VU_LEAN_FIXED_MASK flipped moves the pass off its
 *            entry (to another of the sixteen for FIX and GS_LOD, refused
 *            for the rest), every other bit leaves it there
 *            (and the same over an FBA entry: FBA moves it to the pm entry)
 *   names    every reason's words, the twenty-six entries' names against the
 *            slots, the switch's words */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_vu_pm.h"
#include "rd_internal.h"
#include "rd_fastps.h"
#include "rd_nodiscard.h"
#include "rd_onepass.h"
#include "shader_consts.h"

static int failures;

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                                    \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

#define TEX ((uint32_t)ICO_DF_TEXTURED | (uint32_t)ICO_DF_TCC_RGBA)
#define PM ((uint32_t)ICO_DF_PREMUL)
#define FIX ((uint32_t)ICO_DF_FIX_FACTOR)
#define LOD ((uint32_t)ICO_DF_GS_LOD)
#define Z_A (6u | 0x100u | 0x10000u)
#define Z_B (6u | 0x100u | 0x20000u)

/* the lamps' light on the phone: vu_np_ps, dual-source, Cs FIX + Cd, the
   alpha plan's one draw without the test, an exact native draw */
static RdVlPass base(void)
{
    RdVlPass p;
    memset(&p, 0, sizeof(p));
    p.fs = RD_FS_VU_NP;
    p.dst = RHI_DST_READ_NONE;
    p.mode[0] = TEX | PM | FIX;
    p.exact = true;
    return p;
}

static int entryOf(const RdVlPass *p)
{
    int e = -2;
    const int v = rd_vpm_eligible(p, &e);
    return v == RD_VPM_ENTRY ? e : -100 - v;
}

static void table(void)
{
    for (int fix = 0; fix < 2; fix++) {
        for (int lod = 0; lod < 2; lod++) {
            RdVlPass p = base();
            p.mode[0] = TEX | PM | (fix ? FIX : 0u) | (lod ? LOD : 0u);
            const int at = fix * 8 + lod * 4;
            CHECK(entryOf(&p) == at + RD_VL_FORM_ND);
            p.exact = false;
            CHECK(entryOf(&p) == at + RD_VL_FORM_S);
            p.mode[2] = Z_A;
            CHECK(entryOf(&p) == at + RD_VL_FORM_A);
            p.exact = true; /* the test's forms do not look at the side band */
            CHECK(entryOf(&p) == at + RD_VL_FORM_A);
            p.mode[2] = 6u | 0x100u; /* AFAIL KEEP: split word 0, the a entry's discard */
            CHECK(entryOf(&p) == at + RD_VL_FORM_A);
            p.mode[2] = Z_B;
            CHECK(entryOf(&p) == at + RD_VL_FORM_B);
            /* run-time words: AREF, FIX, TEX1's fields, the one-pass bit */
            p.mode[3] = 0x60u;
            CHECK(entryOf(&p) == at + RD_VL_FORM_B);
            p.mode[1] = 0x41u; /* TEXA's mode with an RGBA32 texel */
            CHECK(entryOf(&p) == at + RD_VL_FORM_B);
            p.mode[0] |= (uint32_t)ICO_DF_C1_DST;
            CHECK(entryOf(&p) == at + RD_VL_FORM_B);
            p.nodual = RD_NODUAL_ONEPASS;
            CHECK(entryOf(&p) == at + RD_VL_FORM_B);
        }
    }
    /* the refusals, each in the enum's order */
    RdVlPass p = base();
    p.mode[0] = TEX; /* not premultiplied: the lean entries' or none */
    CHECK(entryOf(&p) == -100 - RD_VPM_PLAIN);
    p.mode[0] = TEX | FIX; /* FIX without DF_PREMUL: a lerp's FIX, not these */
    CHECK(entryOf(&p) == -100 - RD_VPM_PLAIN);
    /* a two-pass key: the single pass (no pass bit) is the _nodual builds'
       (the device without dual-source blending: whether made is the
       renderer's), a pass bit or the one-pass bit is none of these forms' */
    p = base();
    const int single = entryOf(&p);
    p.nodual = RD_NODUAL_ON;
    CHECK(single >= 0 && entryOf(&p) == single);
    p.mode[0] |= (uint32_t)ICO_DF_NODUAL_FACTOR;
    CHECK(entryOf(&p) == -100 - RD_VPM_NODUAL);
    p.mode[0] ^= (uint32_t)ICO_DF_NODUAL_FACTOR | (uint32_t)ICO_DF_NODUAL_ALPHA_PASS;
    CHECK(entryOf(&p) == -100 - RD_VPM_NODUAL);
    p = base();
    p.nodual = RD_NODUAL_ON | RD_NODUAL_ONEPASS;
    CHECK(entryOf(&p) == -100 - RD_VPM_NODUAL);
    p = base();
    p.mode[0] &= ~(uint32_t)ICO_DF_TEXTURED;
    CHECK(entryOf(&p) == -100 - RD_VPM_TEXTURE);
    p = base();
    p.mode[0] |= (uint32_t)ICO_DF_DECAL;
    CHECK(entryOf(&p) == -100 - RD_VPM_TEXTURE);
    p.skipDecal = true; /* the sabotage: DECAL not looked at */
    CHECK(entryOf(&p) == 8 + RD_VL_FORM_ND);
    p = base();
    p.mode[0] &= ~(uint32_t)ICO_DF_TCC_RGBA;
    CHECK(entryOf(&p) == -100 - RD_VPM_TEXTURE);
    p = base();
    p.mode[1] = 1u << 8; /* a 24-bit texel: TEXA's alpha */
    CHECK(entryOf(&p) == -100 - RD_VPM_TEXEL);
    p = base();
    p.mode[0] |= (uint32_t)ICO_DF_NEAREST;
    CHECK(entryOf(&p) == -100 - RD_VPM_LEVELS);
    p = base();
    p.mode[0] |= LOD | (uint32_t)ICO_DF_GS_BILINEAR_GRID;
    CHECK(entryOf(&p) == -100 - RD_VPM_LEVELS);
    const uint32_t date[3] = {(uint32_t)ICO_DF_DATE, (uint32_t)ICO_DF_DATM,
                              (uint32_t)ICO_DF_DATE_DST};
    for (int i = 0; i < 3; i++) {
        p = base();
        p.mode[0] |= date[i];
        CHECK(entryOf(&p) == -100 - RD_VPM_DATE);
    }
    p = base();
    p.mode[0] |= (uint32_t)ICO_DF_PLANE;
    CHECK(entryOf(&p) == -100 - RD_VPM_PLANE);
    p = base();
    p.scaleZ = 2.5f;
    CHECK(entryOf(&p) == -100 - RD_VPM_CROP);
    /* PABE; FBA with the FIX factor (base's), and with the levels */
    const uint32_t blend[3] = {(uint32_t)ICO_DF_PABE, (uint32_t)ICO_DF_FBA,
                               (uint32_t)ICO_DF_FBA | LOD};
    for (int i = 0; i < 3; i++) {
        p = base();
        p.mode[0] |= blend[i];
        CHECK(entryOf(&p) == -100 - RD_VPM_BLEND);
    }
    p = base();
    p.mode[2] = 5u | 0x100u | 0x10000u; /* GEQUAL */
    CHECK(entryOf(&p) == -100 - RD_VPM_TEST);
    p.mode[2] = 6u | 0x100u | 0x30000u; /* split 3 */
    CHECK(entryOf(&p) == -100 - RD_VPM_TEST);
}

/* the boat scene's sea on the phone: vu_np_ps, dual-source, Cs As + Cd with
   FBA, no levels, the AFAIL split's first pass */
static RdVlPass fbaBase(void)
{
    RdVlPass p = base();
    p.mode[0] = TEX | PM | (uint32_t)ICO_DF_FBA;
    p.mode[2] = Z_A;
    return p;
}

static void fba(void)
{
    RdVlPass p = fbaBase();
    p.mode[2] = 0u;
    CHECK(entryOf(&p) == RD_VPM_FBA + RD_VL_FORM_ND);
    p.exact = false;
    CHECK(entryOf(&p) == RD_VPM_FBA + RD_VL_FORM_S);
    p.mode[2] = Z_A;
    CHECK(entryOf(&p) == RD_VPM_FBA + RD_VL_FORM_A);
    p.mode[2] = 6u | 0x100u; /* AFAIL KEEP */
    CHECK(entryOf(&p) == RD_VPM_FBA + RD_VL_FORM_A);
    p.mode[2] = Z_B;
    CHECK(entryOf(&p) == RD_VPM_FBA + RD_VL_FORM_B);
    /* run-time words: AREF, TEXA's mode, C1_DST, the one-pass bit */
    p.mode[3] = 0x60u;
    p.mode[1] = 0x41u;
    p.mode[0] |= (uint32_t)ICO_DF_C1_DST;
    CHECK(entryOf(&p) == RD_VPM_FBA + RD_VL_FORM_B);
    p.nodual = RD_NODUAL_ONEPASS;
    CHECK(entryOf(&p) == RD_VPM_FBA + RD_VL_FORM_B);
    /* the single pass of a two-pass key: its _nodual build; a pass bit not */
    p = fbaBase();
    p.nodual = RD_NODUAL_ON;
    CHECK(entryOf(&p) == RD_VPM_FBA + RD_VL_FORM_A);
    p.mode[0] |= (uint32_t)ICO_DF_NODUAL_ALPHA_PASS;
    CHECK(entryOf(&p) == -100 - RD_VPM_NODUAL);
    /* FBA beside a word its entries do not hold */
    const uint32_t other[3] = {FIX, LOD, (uint32_t)ICO_DF_PABE};
    for (int i = 0; i < 3; i++) {
        p = fbaBase();
        p.mode[0] |= other[i];
        CHECK(entryOf(&p) == -100 - RD_VPM_BLEND);
    }
    p = fbaBase();
    p.fs = RD_FS_VU; /* the planes kept */
    p.mode[0] |= LOD;
    CHECK(entryOf(&p) == -100 - RD_VPM_BLEND);
    /* the refusals before the blend's, as for every entry */
    p = fbaBase();
    p.mode[0] |= (uint32_t)ICO_DF_DECAL;
    CHECK(entryOf(&p) == -100 - RD_VPM_TEXTURE);
    p = fbaBase();
    p.mode[1] = 2u << 8;
    CHECK(entryOf(&p) == -100 - RD_VPM_TEXEL);
    p = fbaBase();
    p.mode[0] |= (uint32_t)ICO_DF_NEAREST;
    CHECK(entryOf(&p) == -100 - RD_VPM_LEVELS);
    p = fbaBase();
    p.mode[0] |= (uint32_t)ICO_DF_DATE;
    CHECK(entryOf(&p) == -100 - RD_VPM_DATE);
    p = fbaBase();
    p.mode[0] |= (uint32_t)ICO_DF_PLANE;
    CHECK(entryOf(&p) == -100 - RD_VPM_PLANE);
    p = fbaBase();
    p.scaleZ = 1.0f;
    CHECK(entryOf(&p) == -100 - RD_VPM_CROP);
    p = fbaBase();
    p.mode[2] = 4u | 0x100u | 0x10000u; /* ATST GEQUAL */
    CHECK(entryOf(&p) == -100 - RD_VPM_TEST);
    /* FBA without the premultiplied form: the lean entries' _fba ones */
    p = fbaBase();
    p.mode[0] &= ~PM;
    CHECK(entryOf(&p) == -100 - RD_VPM_PLAIN);
}

/* the two sets never meet: a pass the lean entries take is plain here, and
   one taken here is the lean entries' "blend" */
static void lean(void)
{
    const uint32_t forms[4] = {0u, Z_A, Z_B, 6u | 0x100u};
    for (int f = 0; f < 4; f++) {
        for (uint32_t extra = 0; extra < 8u; extra++) {
            RdVlPass p = base();
            p.mode[0] = TEX | ((extra & 1u) ? (uint32_t)ICO_DF_FBA : 0u) |
                        ((extra & 2u) ? PM : 0u) | ((extra & 4u) ? FIX : 0u);
            p.mode[2] = forms[f];
            int e = -1;
            const int vl = rd_vl_eligible(&p, &e);
            const int vpm = rd_vpm_eligible(&p, &e);
            CHECK(!(vl == RD_VL_ENTRY && vpm == RD_VPM_ENTRY));
            if (vl == RD_VL_ENTRY) {
                CHECK(vpm == RD_VPM_PLAIN);
            }
            if (vpm == RD_VPM_ENTRY) {
                CHECK(vl == RD_VL_BLEND);
            }
        }
    }
}

static void planes(void)
{
    for (int fix = 0; fix < 2; fix++) {
        RdVlPass p = base();
        p.fs = RD_FS_VU;
        p.mode[0] = TEX | PM | (fix ? FIX : 0u) | LOD;
        const int at = RD_VPM_NP + fix * 3;
        CHECK(entryOf(&p) == at); /* exact or not: the s form */
        p.exact = false;
        CHECK(entryOf(&p) == at);
        p.mode[2] = Z_A;
        CHECK(entryOf(&p) == at + 1);
        p.mode[2] = 6u | 0x100u; /* AFAIL KEEP */
        CHECK(entryOf(&p) == at + 1);
        p.mode[2] = Z_B;
        CHECK(entryOf(&p) == at + 2);
        p.mode[3] = 0x60u;
        p.mode[0] |= (uint32_t)ICO_DF_C1_DST;
        CHECK(entryOf(&p) == at + 2);
        p.mode[0] &= ~LOD; /* a whole scale's reference pass */
        CHECK(entryOf(&p) == -100 - RD_VPM_FLAT);
    }
    RdVlPass p = base();
    p.fs = RD_FS_VU;
    p.mode[0] |= LOD | (uint32_t)ICO_DF_PLANE; /* a clip plane: vu_ps's discard */
    CHECK(entryOf(&p) == -100 - RD_VPM_PLANE);
    p = base();
    p.fs = RD_FS_VU;
    p.mode[0] |= LOD | (uint32_t)ICO_DF_FBA;
    CHECK(entryOf(&p) == -100 - RD_VPM_BLEND);
    p = base();
    p.fs = RD_FS_VU;
    p.mode[0] = TEX | LOD; /* not premultiplied */
    CHECK(entryOf(&p) == -100 - RD_VPM_PLAIN);
    p = base();
    p.fs = RD_FS_VU;
    p.mode[0] |= LOD;
    p.nodual = RD_NODUAL_ON; /* vu_ps_nodual's single pass: its entry's _nodual build */
    CHECK(entryOf(&p) >= RD_VPM_NP);
    p.mode[0] |= (uint32_t)ICO_DF_NODUAL_ALPHA_PASS;
    CHECK(entryOf(&p) == -100 - RD_VPM_NODUAL);
}

static void none(void)
{
    RdVlPass p = base();
    p.fs = RD_FS_VU_TEXA;
    CHECK(rd_vpm_eligible(&p, NULL) == -1);
    p.fs = RD_FS_SPRITE;
    CHECK(rd_vpm_eligible(&p, NULL) == -1);
    p = base();
    p.dst = RHI_DST_READ_ATTACHMENT;
    CHECK(rd_vpm_eligible(&p, NULL) == -1);
    p = base();
    p.nodual = RD_NODUAL_ON | RD_NODUAL_NODISCARD;
    CHECK(rd_vpm_eligible(&p, NULL) == -1);
    p.nodual = RD_NODUAL_ON | RD_NODUAL_FAST;
    CHECK(rd_vpm_eligible(&p, NULL) == -1);
}

/* the value of the shader's first "#define NAME" line, its continuation
   joined: the OR of its decimal literals (rd_vu_lean_test.c's reader) */
static bool shaderBits(const char *text, const char *name, uint32_t *out)
{
    char head[64];
    snprintf(head, sizeof(head), "#define %s", name);
    const char *at = text;
    for (;;) {
        at = strstr(at, head);
        if (!at) {
            return false;
        }
        at += strlen(head);
        if (*at == ' ' || *at == '\\') {
            break;
        }
    }
    uint32_t v = 0;
    bool any = false;
    for (const char *c = at; *c; c++) {
        if (*c == '\n' && c > at && c[-1] != '\\') {
            break;
        }
        if (*c == '/' && c[1] == '/') {
            break;
        }
        if (*c >= '0' && *c <= '9') {
            char *end = NULL;
            v |= (uint32_t)strtoul(c, &end, 10);
            any = true;
            c = end - 1;
        }
    }
    *out = v;
    return any;
}

static void mask(const char *path)
{
    if (!path) {
        printf("FAIL no common.hlsli given\n");
        failures++;
        return;
    }
    FILE *f = fopen(path, "rb");
    static char text[1 << 17];
    size_t n = 0;
    if (f) {
        n = fread(text, 1, sizeof(text) - 1, f);
        fclose(f);
    }
    text[n] = '\0';
    uint32_t m = 0, pmBits = 0, lodBits = 0;
    CHECK(n > 0);
    CHECK(shaderBits(text, "VU_LEAN_FIXED_MASK", &m));
    /* the first VU_LEAN_PM_BITS line is ICO_VU_LEAN_PM 2's, the first
       VU_LEAN_LOD_BITS line ICO_VU_LEAN_LOD 1's */
    CHECK(shaderBits(text, "VU_LEAN_PM_BITS", &pmBits));
    CHECK(shaderBits(text, "VU_LEAN_LOD_BITS", &lodBits));
    CHECK(pmBits == (PM | FIX));
    CHECK(lodBits == LOD);
    CHECK((m & (PM | FIX | LOD)) == (PM | FIX | LOD)); /* the bits are the mask's to hold */
    printf("  the shader's held bits 0x%08x, the premultiplied FIX form's 0x%08x, the levels' "
           "0x%08x\n",
           m, pmBits, lodBits);
    /* every bit of the mask flipped moves the pass off its entry, every
       other bit leaves it there */
    for (int b = 0; b < 32; b++) {
        RdVlPass p = base();
        p.exact = false;
        const int e0 = entryOf(&p);
        p.mode[0] ^= 1u << b;
        const bool held = (m & (1u << b)) != 0u;
        CHECK((entryOf(&p) != e0) == held);
    }
    /* the same over an FBA entry (its own FBA word held set) */
    for (int b = 0; b < 32; b++) {
        RdVlPass p = fbaBase();
        const int e0 = entryOf(&p);
        CHECK(e0 == RD_VPM_FBA + RD_VL_FORM_A);
        p.mode[0] ^= 1u << b;
        const bool held = (m & (1u << b)) != 0u;
        CHECK((entryOf(&p) != e0) == held);
    }
}

static void names(void)
{
    static const char *const kEntries[RD_VPM_ENTRIES] = {
        "vu_np_pm_nd_ps",        "vu_np_pm_s_ps",        "vu_np_pm_a_ps",
        "vu_np_pm_b_ps",         "vu_np_pm_lod_nd_ps",   "vu_np_pm_lod_s_ps",
        "vu_np_pm_lod_a_ps",     "vu_np_pm_lod_b_ps",    "vu_np_pmfix_nd_ps",
        "vu_np_pmfix_s_ps",      "vu_np_pmfix_a_ps",     "vu_np_pmfix_b_ps",
        "vu_np_pmfix_lod_nd_ps", "vu_np_pmfix_lod_s_ps", "vu_np_pmfix_lod_a_ps",
        "vu_np_pmfix_lod_b_ps",  "vu_pm_lod_s_ps",       "vu_pm_lod_a_ps",
        "vu_pm_lod_b_ps",        "vu_pmfix_lod_s_ps",    "vu_pmfix_lod_a_ps",
        "vu_pmfix_lod_b_ps",     "vu_np_pm_fba_nd_ps",   "vu_np_pm_fba_s_ps",
        "vu_np_pm_fba_a_ps",     "vu_np_pm_fba_b_ps"};
    for (int i = 0; i < RD_VPM_ENTRIES; i++) {
        const int slot = rd_vpm_slot(i);
        CHECK(strcmp(rd_vpm_entry_name(i), kEntries[i]) == 0);
        CHECK(slot == (i < RD_VPM_NP    ? RD_FS_VU_PM + i
                       : i < RD_VPM_FBA ? RD_FS_VU_PM_PLANES + i - RD_VPM_NP
                                        : RD_FS_VU_PM_FBA + i - RD_VPM_FBA));
        CHECK(rd__vpm_key_is_pm((uint8_t)slot));
        CHECK(strcmp(rd__vpm_fs_name((uint8_t)slot), kEntries[i]) == 0);
    }
    CHECK(strcmp(rd_vpm_entry_name(RD_VPM_ENTRIES), "?") == 0);
    CHECK(!rd__vpm_key_is_pm(RD_FS_VU_NP));
    CHECK(!rd__vpm_key_is_pm(RD_FS_VU));
    CHECK(!rd__vpm_key_is_pm((uint8_t)(RD_FS_VU_PM - 1)));
    CHECK(!rd__vpm_key_is_pm((uint8_t)(RD_FS_VU_PM_LAST + 1)));
    CHECK(!rd__vpm_key_is_pm((uint8_t)(RD_FS_VU_PM_PLANES - 1)));
    CHECK(rd__vpm_fs_name(RD_FS_VU_NP) == NULL);
    CHECK(RD_FS_VU_PM_LAST == RD_FS_VU_PM + RD_VPM_NP - 1);
    CHECK(RD_FS_VU_PM_PLANES_LAST == RD_FS_VU_PM_PLANES + RD_VPM_FBA - RD_VPM_NP - 1);
    CHECK(RD_FS_VU_PM_FBA_LAST == RD_FS_VU_PM_FBA + RD_VPM_ENTRIES - RD_VPM_FBA - 1);
    CHECK(!rd__vpm_key_is_pm((uint8_t)(RD_FS_VU_PM_FBA - 1)));
    CHECK(!rd__vpm_key_is_pm((uint8_t)(RD_FS_VU_PM_FBA_LAST + 1)));
    CHECK(RD_FS_VU_PM_PLANES_LAST < RD_FS_SLOTS && RD_FS_VU_PM_FBA_LAST < RD_FS_SLOTS &&
          RD_FS_SLOTS <= 256);
    for (int i = 0; i < RD_VPM_REASONS; i++) {
        CHECK(strcmp(rd_vpm_reason_name(i), "?") != 0);
    }
    CHECK(strcmp(rd_vpm_reason_name(RD_VPM_REASONS), "?") == 0);
    CHECK(rd_vpm_env("0") == 0);
    CHECK(rd_vpm_env("1") == 1);
    CHECK(rd_vpm_env("sabotage") == 2);
    CHECK(rd_vpm_env("held") == 3);
    CHECK(rd_vpm_env("") == -1);
}

int main(int argc, char **argv)
{
    table();
    fba();
    lean();
    planes();
    none();
    mask(argc > 1 ? argv[1] : NULL);
    names();
    printf("rd_vu_pm_test: %s\n", failures ? "FAILED" : "ok");
    return failures ? 1 : 0;
}
