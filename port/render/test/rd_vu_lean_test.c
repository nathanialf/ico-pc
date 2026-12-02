/* rd_vu_lean_test.c: list 0's lean pixel entries' pure part (rd_vu_lean.c,
 * rd_vu_lean.h), CPU only.  argv[1]: port/shaders/common.hlsli.
 *   table    the entry a pass of the set takes at its DrawCB: the four forms
 *            of the alpha test (off on an exact native draw: nd; off
 *            elsewhere: s; GREATER split 1 and AFAIL KEEP: a; split 2: b),
 *            each with FBA off and on; the words read at run time (AREF,
 *            the two-pass blend's bits, C1_DST, the one-pass bit) leaving
 *            the entry as it is; every refusal in its order (texture:
 *            untextured, DECAL, TCC off; texel; levels: GS levels, nearest,
 *            the grid; DATE: DATE, DATM, DATE_DST; plane; crop; blend: PABE,
 *            FIX, PREMUL; test: an ATST other than GREATER, split 3); the
 *            sabotage letting DECAL through
 *   none     the passes the entries do not exist for (vu_np_ps's texa twin,
 *            vu_ps, sprite_ps, a destination read, a discard-free twin's
 *            or the fast build's key): -1
 *   mask     the bits the CPU checks against the shader's own
 *            VU_LEAN_FIXED_MASK and VU_LEAN_FIXED lines (common.hlsli): every
 *            held bit flipped refuses or moves the pass, every other bit
 *            leaves it on its entry
 *   roles    a two-pass pass (gs.nodual) by its DrawCB's role words: none the
 *            base slot's single pass, DF_NODUAL_FACTOR the colour pass's
 *            entry of its form (the one-pass carry too; FBA not looked
 *            at), DF_NODUAL_ALPHA_PASS the alpha pass's of its form and
 *            FBA under a mask without RGB; refused (two-pass role): the
 *            alpha pass under a mask with RGB, both words, C1_DST; a
 *            dual-source pass keeps the eight whatever its role words
 *   names    every reason's words, the twenty entries' names, the shader's
 *            VU_LEAN_ROLE_MASK line against the CPU's role words, the
 *            switch's words */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_vu_lean.h"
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
#define Z_A (6u | 0x100u | 0x10000u)
#define Z_B (6u | 0x100u | 0x20000u)

/* list 0's world pass on the phone: vu_np_ps, dual-source, no test */
static RdVlPass base(void)
{
    RdVlPass p;
    memset(&p, 0, sizeof(p));
    p.fs = RD_FS_VU_NP;
    p.dst = RHI_DST_READ_NONE;
    p.mode[0] = TEX;
    p.exact = true;
    return p;
}

static int entryOf(const RdVlPass *p)
{
    int e = -2;
    const int v = rd_vl_eligible(p, &e);
    return v == RD_VL_ENTRY ? e : -100 - v;
}

static void table(void)
{
    RdVlPass p = base();
    CHECK(entryOf(&p) == 0); /* nd */
    p.exact = false;
    CHECK(entryOf(&p) == 2); /* s */
    p.mode[0] |= (uint32_t)ICO_DF_FBA;
    CHECK(entryOf(&p) == 3); /* s_fba */
    p.exact = true;
    CHECK(entryOf(&p) == 1); /* nd_fba */
    for (int fba = 0; fba < 2; fba++) {
        for (int ex = 0; ex < 2; ex++) {
            p = base();
            p.exact = ex != 0;
            p.mode[0] |= fba ? (uint32_t)ICO_DF_FBA : 0u;
            p.mode[2] = Z_A;
            p.mode[3] = 0x60;
            CHECK(entryOf(&p) == 4 + fba); /* a: the split's first pass */
            p.mode[2] = 6u | 0x100u;       /* AFAIL KEEP: split 0, the same discard */
            CHECK(entryOf(&p) == 4 + fba);
            p.mode[2] = Z_B;
            CHECK(entryOf(&p) == 6 + fba); /* b */
        }
    }
    /* the words read at run time leave the entry */
    const uint32_t free[] = {(uint32_t)ICO_DF_C1_DST, (uint32_t)ICO_DF_NODUAL_FACTOR,
                             (uint32_t)ICO_DF_NODUAL_ALPHA_PASS, (uint32_t)ICO_DF_TEXA_MAG_LINEAR,
                             (uint32_t)ICO_DF_ABOVE1X};
    for (size_t i = 0; i < sizeof(free) / sizeof(free[0]); i++) {
        p = base();
        p.mode[0] |= free[i];
        CHECK(entryOf(&p) == 0);
    }
    p = base();
    p.mode[1] = 2u; /* TEXA's mode in the low byte, RGBA32: never read */
    p.mode[3] = 0xFFu;
    CHECK(entryOf(&p) == 0);
    p = base();
    p.nodual = RD_NODUAL_ON;
    CHECK(entryOf(&p) == 0);
    p.nodual = RD_NODUAL_ON | RD_NODUAL_ONEPASS;
    CHECK(entryOf(&p) == 0);
    /* the refusals, in order */
    p = base();
    p.mode[0] = (uint32_t)ICO_DF_TCC_RGBA;
    CHECK(entryOf(&p) == -100 - RD_VL_TEXTURE);
    p.mode[0] = TEX | (uint32_t)ICO_DF_DECAL;
    CHECK(entryOf(&p) == -100 - RD_VL_TEXTURE);
    p.skipDecal = true; /* the sabotage */
    CHECK(entryOf(&p) == 0);
    p = base();
    p.mode[0] = (uint32_t)ICO_DF_TEXTURED;
    CHECK(entryOf(&p) == -100 - RD_VL_TEXTURE);
    p = base();
    p.mode[1] = 1u << 8;
    CHECK(entryOf(&p) == -100 - RD_VL_TEXEL);
    const uint32_t lev[] = {(uint32_t)ICO_DF_GS_LOD, (uint32_t)ICO_DF_NEAREST,
                            (uint32_t)ICO_DF_GS_BILINEAR_GRID};
    for (size_t i = 0; i < 3; i++) {
        p = base();
        p.mode[0] |= lev[i];
        CHECK(entryOf(&p) == -100 - RD_VL_LEVELS);
    }
    const uint32_t date[] = {(uint32_t)ICO_DF_DATE, (uint32_t)ICO_DF_DATM,
                             (uint32_t)ICO_DF_DATE_DST};
    for (size_t i = 0; i < 3; i++) {
        p = base();
        p.mode[0] |= date[i];
        CHECK(entryOf(&p) == -100 - RD_VL_DATE);
    }
    p = base();
    p.mode[0] |= (uint32_t)ICO_DF_PLANE;
    CHECK(entryOf(&p) == -100 - RD_VL_PLANE);
    p = base();
    p.scaleZ = 0.25f;
    CHECK(entryOf(&p) == -100 - RD_VL_CROP);
    p.scaleZ = -0.0f;
    CHECK(entryOf(&p) == 0);
    const uint32_t blend[] = {(uint32_t)ICO_DF_PABE, (uint32_t)ICO_DF_FIX_FACTOR,
                              (uint32_t)ICO_DF_PREMUL};
    for (size_t i = 0; i < 3; i++) {
        p = base();
        p.mode[0] |= blend[i];
        CHECK(entryOf(&p) == -100 - RD_VL_BLEND);
    }
    for (uint32_t atst = 0; atst < 8; atst++) {
        p = base();
        p.mode[2] = atst | 0x100u | 0x10000u;
        CHECK(entryOf(&p) == (atst == 6u ? 4 : -100 - RD_VL_TEST));
        p.mode[2] = atst; /* the test off: atst never read */
        CHECK(entryOf(&p) == 0);
    }
    p = base();
    p.mode[2] = 6u | 0x100u | 0x30000u;
    CHECK(entryOf(&p) == -100 - RD_VL_TEST);
}

static void roles(void)
{
    const uint32_t fac = (uint32_t)ICO_DF_NODUAL_FACTOR;
    const uint32_t alp = (uint32_t)ICO_DF_NODUAL_ALPHA_PASS;
    for (int form = 0; form < RD_VL_FORMS; form++) {
        for (int fba = 0; fba < 2; fba++) {
            for (int one = 0; one < 2; one++) {
                RdVlPass p = base();
                p.nodual = (uint8_t)(RD_NODUAL_ON | (one ? RD_NODUAL_ONEPASS : 0u));
                p.exact = form == RD_VL_FORM_ND;
                p.mode[0] |= fba ? (uint32_t)ICO_DF_FBA : 0u;
                p.mode[2] = form == RD_VL_FORM_A ? Z_A : form == RD_VL_FORM_B ? Z_B : 0u;
                p.mode[3] = 0x60;
                p.mask = 0xFu;
                CHECK(entryOf(&p) == form * 2 + fba); /* the single pass */
                p.mode[0] |= fac;
                p.mask = one ? 0xFu : 0x7u;
                CHECK(entryOf(&p) == RD_VL_COL + form); /* the colour pass, the carry */
                p.mode[0] &= ~fac;
                p.mode[0] |= alp;
                p.mask = 0x8u;
                CHECK(entryOf(&p) == RD_VL_ALP + form * 2 + fba); /* the alpha pass */
                p.mask = 0x0u;
                CHECK(entryOf(&p) == RD_VL_ALP + form * 2 + fba); /* Z alone */
                for (uint8_t m = 1; m < 16; m++) {
                    p.mask = m;
                    CHECK(entryOf(&p) ==
                          ((m & 7u) != 0u ? -100 - RD_VL_ROLE : RD_VL_ALP + form * 2 + fba));
                }
                p.mask = 0x8u;
                p.mode[0] |= fac;
                CHECK(entryOf(&p) == -100 - RD_VL_ROLE); /* both words */
                p.mode[0] &= ~(fac | alp);
                p.mode[0] |= (uint32_t)ICO_DF_C1_DST;
                CHECK(entryOf(&p) == -100 - RD_VL_ROLE);
            }
        }
    }
    /* the refusals before the role keep their order */
    RdVlPass p = base();
    p.nodual = RD_NODUAL_ON;
    p.mode[0] |= (uint32_t)ICO_DF_PABE | (uint32_t)ICO_DF_C1_DST;
    CHECK(entryOf(&p) == -100 - RD_VL_BLEND);
    /* a dual-source pass keeps the eight, its role words never read */
    p = base();
    p.mode[0] |= fac | alp | (uint32_t)ICO_DF_C1_DST;
    p.mask = 0xFu;
    CHECK(entryOf(&p) == 0);
}

static void none(void)
{
    const uint8_t fs[] = {RD_FS_VU_TEXA_NP, RD_FS_VU, RD_FS_VU_TEXA, RD_FS_SPRITE};
    for (size_t i = 0; i < sizeof(fs); i++) {
        RdVlPass p = base();
        p.fs = fs[i];
        CHECK(rd_vl_eligible(&p, NULL) == -1);
    }
    RdVlPass p = base();
    p.dst = RHI_DST_READ_ATTACHMENT;
    CHECK(rd_vl_eligible(&p, NULL) == -1);
    p = base();
    p.dst = RHI_DST_READ_STORAGE;
    CHECK(rd_vl_eligible(&p, NULL) == -1);
    p = base();
    p.nodual = RD_NODUAL_ON | RD_NODUAL_NODISCARD;
    CHECK(rd_vl_eligible(&p, NULL) == -1);
    p.nodual = RD_NODUAL_ON | RD_NODUAL_FAST;
    CHECK(rd_vl_eligible(&p, NULL) == -1);
}

/* the value of the shader's first "#define NAME" line, its continuation
   joined: the OR of its decimal literals (rd_fastps_test.c's reader) */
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
    uint32_t m = 0, v = 0;
    CHECK(n > 0);
    CHECK(shaderBits(text, "VU_LEAN_FIXED_MASK", &m));
    CHECK(shaderBits(text, "VU_LEAN_FIXED", &v)); /* its first: the _fba entries' */
    const uint32_t cpu = (uint32_t)ICO_DF_TEXTURED | (uint32_t)ICO_DF_DECAL |
                         (uint32_t)ICO_DF_TCC_RGBA | (uint32_t)ICO_DF_FBA | (uint32_t)ICO_DF_PABE |
                         (uint32_t)ICO_DF_FIX_FACTOR | (uint32_t)ICO_DF_PREMUL |
                         (uint32_t)ICO_DF_DATE | (uint32_t)ICO_DF_DATM | (uint32_t)ICO_DF_PLANE |
                         (uint32_t)ICO_DF_GS_LOD | (uint32_t)ICO_DF_NEAREST |
                         (uint32_t)ICO_DF_GS_BILINEAR_GRID | (uint32_t)ICO_DF_DATE_DST;
    CHECK(m == cpu);
    CHECK(v == (TEX | (uint32_t)ICO_DF_FBA));
    uint32_t r = 0;
    CHECK(shaderBits(text, "VU_LEAN_ROLE_MASK", &r));
    CHECK(r == ((uint32_t)ICO_DF_C1_DST | (uint32_t)ICO_DF_NODUAL_FACTOR |
                (uint32_t)ICO_DF_NODUAL_ALPHA_PASS));
    printf("  the shader's held bits 0x%08x (the _fba values 0x%08x), the CPU's 0x%08x\n", m, v,
           (unsigned)cpu);
    /* every held bit flipped moves the pass off its entry (FBA: to the
       other entry), every other bit leaves it there */
    for (int b = 0; b < 32; b++) {
        RdVlPass p = base();
        p.mode[0] ^= 1u << b;
        const bool held = (m & (1u << b)) != 0u;
        CHECK((entryOf(&p) != 0) == held);
    }
}

static void names(void)
{
    static const char *const kEntries[RD_VL_ALL] = {
        "vu_np_lean_nd_ps",        "vu_np_lean_nd_fba_ps",     "vu_np_lean_s_ps",
        "vu_np_lean_s_fba_ps",     "vu_np_lean_a_ps",          "vu_np_lean_a_fba_ps",
        "vu_np_lean_b_ps",         "vu_np_lean_b_fba_ps",      "vu_np_lean_nd_col_ps",
        "vu_np_lean_s_col_ps",     "vu_np_lean_a_col_ps",      "vu_np_lean_b_col_ps",
        "vu_np_lean_nd_alp_ps",    "vu_np_lean_nd_fba_alp_ps", "vu_np_lean_s_alp_ps",
        "vu_np_lean_s_fba_alp_ps", "vu_np_lean_a_alp_ps",      "vu_np_lean_a_fba_alp_ps",
        "vu_np_lean_b_alp_ps",     "vu_np_lean_b_fba_alp_ps"};
    for (int i = 0; i < RD_VL_ALL; i++) {
        CHECK(strcmp(rd_vl_entry_name(i), kEntries[i]) == 0);
    }
    CHECK(strcmp(rd_vl_entry_name(RD_VL_ALL), "?") == 0);
    for (int i = 0; i < RD_VL_REASONS; i++) {
        CHECK(strcmp(rd_vl_reason_name(i), "?") != 0);
    }
    CHECK(strcmp(rd_vl_reason_name(RD_VL_REASONS), "?") == 0);
    CHECK(rd_vl_env("0") == 0);
    CHECK(rd_vl_env("1") == 1);
    CHECK(rd_vl_env("sabotage") == 2);
    CHECK(rd_vl_env("held") == 3);
    CHECK(rd_vl_env("leak") == 4);
    CHECK(rd_vl_env("") == -1);
    CHECK(RD_FS_VU_LEAN_B_FBA == RD_FS_VU_LEAN_ND + RD_VL_ENTRIES - 1);
    CHECK(RD_FS_VU_LEAN_B_FBA < RD_FS_SLOTS);
    CHECK(RD_FS_VU_LEAN_COL_ND == RD_FS_VU_LEAN_ND + RD_VL_COL);
    CHECK(RD_FS_VU_LEAN_ALP_ND == RD_FS_VU_LEAN_ND + RD_VL_ALP);
    CHECK(RD_FS_VU_LEAN_ALP_B_FBA == RD_FS_VU_LEAN_ND + RD_VL_ALL - 1);
    CHECK(RD_FS_VU_LEAN_ALP_B_FBA < RD_FS_SLOTS && RD_FS_SLOTS <= 256);
    CHECK(rd__vl_key_is_lean(RD_FS_VU_LEAN_ALP_B_FBA));
    CHECK(!rd__vl_key_is_lean(RD_FS_VU_LEAN_ALP_B_FBA + 1));
    CHECK(rd__vl_key_is_lean(RD_FS_VU_LEAN_ND) && rd__vl_key_is_lean(RD_FS_VU_LEAN_B_FBA));
    CHECK(!rd__vl_key_is_lean(RD_FS_VU_NP));
}

int main(int argc, char **argv)
{
    table();
    roles();
    none();
    mask(argc > 1 ? argv[1] : NULL);
    names();
    printf("rd_vu_lean_test: %s\n", failures ? "FAILED" : "ok");
    return failures ? 1 : 0;
}
