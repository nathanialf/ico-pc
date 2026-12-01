/* rd_menu_lean_test: the pause menu's textured draws' entries, their CPU
 * side (port/render/rd_menu_lean.h; port/shaders/menu_lean.hlsl):
 *   - the gate (rd__mlean_case) takes the paused frame's forms: a band of
 *     an RGBA32 image by sprite_ps and a sheet's strip at scale 2, 3, 4 (and
 *     above 4, which font_sheet_ps draws at 4) by font_sheet_ps, LERP As or
 *     no blend, with dual-source blending and as the two-pass blend's
 *     colour and alpha passes; the twin changes the fragment slot alone;
 *   - its refusals, each with its reason: a key of another form (a depth
 *     test, a stencil, an alpha-test split, MSAA, another fragment slot, a
 *     pass bit on a dual-source key), each DrawCB flag the entries leave
 *     out, an alpha test, a target's texture, texels TEXA changes, a 1x
 *     sheet, a scale word out of range;
 *   - the names, slots and the switch's words;
 *   - menu_lean.hlsl holds both entries, takes font_sheet_ps's scaled strip
 *     (sheet_scaled) and has no loop, no discard and no read of g_mode.x
 *     but the two-pass bits. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_menu_lean.h"
#include "rd_nodiscard.h"
#include "shader_consts.h"

static int s_fails;

#define CHECK(cond, ...)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            s_fails++;                                                                             \
        }                                                                                          \
    } while (0)

/* the paused frame's list 11 key: a screen sprite on SCENE with its depth
   (Z ALWAYS, no write), LERP As, the mask whole */
static RdPipeKeyInt menuKey(uint8_t fs, uint32_t nodual, uint8_t mask)
{
    RdPipeKeyInt k;
    memset(&k, 0, sizeof(k));
    k.gs.program = RD_PROG_SCREEN;
    k.gs.blend = RD_BLEND_LERP_AS;
    k.gs.atst = RD_ATST_ALWAYS;
    k.gs.date = RD_DATE_OFF;
    k.gs.ztst = RD_ZTST_ALWAYS;
    k.gs.zwrite = RD_ZWRITE_OFF;
    k.gs.colorMask = mask;
    k.gs.stencil = RD_STENCIL_OFF;
    k.gs.prim = RD_PRIM_TRIANGLES;
    k.gs.nodual = (uint8_t)nodual;
    k.vs = RD_VS_SPRITE_UI;
    k.fs = fs;
    k.colorFmt = RHI_FMT_RGBA8_UNORM;
    k.depthFmt = RHI_FMT_D32F_S8;
    return k;
}

/* the paused frame's DrawCB: MODULATE with TCC, RGBA32, no alpha test; a
   sheet's param the style with the scale above the dither */
static IcoDrawCB menuCb(uint32_t scale)
{
    IcoDrawCB cb;
    memset(&cb, 0, sizeof(cb));
    cb.mode[0] = (uint32_t)ICO_DF_TEXTURED | (uint32_t)ICO_DF_TCC_RGBA;
    cb.mode[1] = (uint32_t)ICO_TEXFMT_RGBA32 << 8;
    cb.param[0] = 16.0f;
    cb.param[1] = 100.0f;
    cb.param[2] = 255.0f;
    cb.param[3] = 1.0f + (float)((scale - 1u) << 1);
    return cb;
}

static const RdMleanTex kImage = {true, RD_TEXEL_RGBA8, 1u, (uint8_t)ICO_TEXFMT_RGBA32};

static void testTakes(void)
{
    int why = -1;
    /* the bands: sprite_ps over an image */
    RdPipeKeyInt k = menuKey(RD_FS_SPRITE, 0u, 0xFu);
    IcoDrawCB cb = menuCb(1u);
    CHECK(rd__mlean_case(&k, &cb, &kImage, &why) == RD_MLEAN_TEX && why == RD_MLEAN_WHY_NONE,
          "the band refused (%d)", why);
    RdPipeKeyInt t = rd__mlean_twin(&k, RD_MLEAN_TEX);
    CHECK(t.fs == RD_FS_MENU_TEX, "the twin's slot %u", t.fs);
    t.fs = k.fs;
    CHECK(memcmp(&t, &k, sizeof(k)) == 0, "the twin changed more than its slot");
    /* no blend */
    k.gs.blend = RD_BLEND_COUNT;
    CHECK(rd__mlean_case(&k, &cb, &kImage, &why) == RD_MLEAN_TEX, "the unblended band refused");
    /* the words: font_sheet_ps at each scale; above 4 drawn at 4 */
    for (uint32_t s = 2u; s <= 6u; s++) {
        k = menuKey(RD_FS_FONT_SHEET, 0u, 0xFu);
        cb = menuCb(s);
        const int want = RD_MLEAN_SHEET2 + (int)((s > 4u ? 4u : s) - 2u);
        CHECK(rd__mlean_case(&k, &cb, NULL, &why) == want, "scale %u: %d (%d)", s,
              rd__mlean_case(&k, &cb, NULL, NULL), why);
        cb.param[3] -= 1.0f; /* the dither's bit off: the same scale */
        CHECK(rd__mlean_case(&k, &cb, NULL, &why) == want, "scale %u undithered", s);
    }
    /* the two-pass blend's passes: the colour pass (mask RGB, the factor)
       and the alpha pass (mask A), and the one-pass colour pass */
    const uint32_t passBit[2] = {(uint32_t)ICO_DF_NODUAL_FACTOR,
                                 (uint32_t)ICO_DF_NODUAL_ALPHA_PASS};
    const uint8_t passMask[2] = {0x7u, 0x8u};
    for (int p = 0; p < 2; p++) {
        k = menuKey(RD_FS_SPRITE, RD_NODUAL_ON, passMask[p]);
        cb = menuCb(1u);
        cb.mode[0] |= passBit[p];
        CHECK(rd__mlean_case(&k, &cb, &kImage, &why) == RD_MLEAN_TEX, "the band's pass %d", p);
        k.fs = RD_FS_FONT_SHEET;
        cb = menuCb(3u);
        cb.mode[0] |= passBit[p];
        CHECK(rd__mlean_case(&k, &cb, NULL, &why) == RD_MLEAN_SHEET3, "the words' pass %d", p);
    }
}

static void refused(const RdPipeKeyInt *k, const IcoDrawCB *cb, const RdMleanTex *t, int want,
                    const char *what)
{
    int why = -1;
    const int c = rd__mlean_case(k, cb, t, &why);
    CHECK(c < 0 && why == want, "%s: case %d, why %d (want %d)", what, c, why, want);
}

static void testRefusals(void)
{
    const IcoDrawCB cb0 = menuCb(1u);
    /* keys */
    RdPipeKeyInt k = menuKey(RD_FS_SPRITE, 0u, 0xFu);
    k.gs.ztst = RD_ZTST_GEQUAL;
    refused(&k, &cb0, &kImage, RD_MLEAN_WHY_KEY, "a depth test");
    k = menuKey(RD_FS_SPRITE, 0u, 0xFu);
    k.gs.zwrite = RD_ZWRITE_ON;
    refused(&k, &cb0, &kImage, RD_MLEAN_WHY_KEY, "a depth write");
    k = menuKey(RD_FS_SPRITE, 0u, 0xFu);
    k.gs.afailSplit = 1;
    refused(&k, &cb0, &kImage, RD_MLEAN_WHY_KEY, "an alpha-test split");
    k = menuKey(RD_FS_SPRITE, 0u, 0xFu);
    k.gs.msaa = 4;
    refused(&k, &cb0, &kImage, RD_MLEAN_WHY_KEY, "MSAA");
    k = menuKey(RD_FS_SPRITE, 0u, 0x7u);
    refused(&k, &cb0, &kImage, RD_MLEAN_WHY_KEY, "a mask on a dual-source key");
    k = menuKey(RD_FS_SPRITE, 0u, 0xFu);
    k.dst = RHI_DST_READ_STORAGE;
    refused(&k, &cb0, &kImage, RD_MLEAN_WHY_KEY, "the destination read");
    k = menuKey(RD_FS_FONT, 0u, 0xFu);
    refused(&k, &cb0, &kImage, RD_MLEAN_WHY_KEY, "font_ps");
    k = menuKey(RD_FS_FONT_SHEET_BAKED, 0u, 0xFu);
    refused(&k, &cb0, &kImage, RD_MLEAN_WHY_KEY, "the baked sheet");
    k = menuKey(RD_FS_SPRITE_TEXA, 0u, 0xFu);
    refused(&k, &cb0, &kImage, RD_MLEAN_WHY_KEY, "sprite_texa_ps");
    /* the DrawCB's flags */
    const uint32_t flags[] = {
        ICO_DF_DECAL,      ICO_DF_FBA,           ICO_DF_PABE,
        ICO_DF_FIX_FACTOR, ICO_DF_PREMUL,        ICO_DF_DATE,
        ICO_DF_DATM,       ICO_DF_C1_DST,        ICO_DF_GS_LOD,
        ICO_DF_NEAREST,    ICO_DF_ABOVE1X,       ICO_DF_GS_BILINEAR_GRID,
        ICO_DF_FOLD,       ICO_DF_DATE_DST,      ICO_DF_PLANE,
        ICO_DF_A1X_PAIRS,  ICO_DF_NODUAL_FACTOR, ICO_DF_NODUAL_ALPHA_PASS,
    };
    for (size_t i = 0; i < sizeof(flags) / sizeof(flags[0]); i++) {
        IcoDrawCB cb = cb0;
        cb.mode[0] |= flags[i];
        k = menuKey(RD_FS_SPRITE, 0u, 0xFu);
        char what[64];
        snprintf(what, sizeof(what), "the band with flag 0x%X", flags[i]);
        refused(&k, &cb, &kImage, RD_MLEAN_WHY_FLAGS, what);
        k.fs = RD_FS_FONT_SHEET;
        cb.param[3] = 5.0f;
        snprintf(what, sizeof(what), "the words with flag 0x%X", flags[i]);
        refused(&k, &cb, NULL, RD_MLEAN_WHY_FLAGS, what);
    }
    {
        IcoDrawCB cb = cb0;
        cb.mode[0] &= ~(uint32_t)ICO_DF_TCC_RGBA;
        k = menuKey(RD_FS_SPRITE, 0u, 0xFu);
        refused(&k, &cb, &kImage, RD_MLEAN_WHY_FLAGS, "TCC RGB");
        cb = cb0;
        cb.mode[0] &= ~(uint32_t)ICO_DF_TEXTURED;
        refused(&k, &cb, &kImage, RD_MLEAN_WHY_FLAGS, "untextured");
        cb = cb0;
        cb.mode[2] = 6u | (1u << 8); /* ATST GREATER, ATE */
        refused(&k, &cb, &kImage, RD_MLEAN_WHY_FLAGS, "an alpha test");
    }
    /* the texture */
    {
        k = menuKey(RD_FS_SPRITE, 0u, 0xFu);
        const RdMleanTex target = {false, 0u, 1u, (uint8_t)ICO_TEXFMT_RGBA32};
        refused(&k, &cb0, &target, RD_MLEAN_WHY_TEXTURE, "a target's view");
        refused(&k, &cb0, NULL, RD_MLEAN_WHY_TEXTURE, "no texture record");
        IcoDrawCB cb = cb0;
        cb.mode[1] = (uint32_t)ICO_TEXFMT_RGB24 << 8;
        refused(&k, &cb, &kImage, RD_MLEAN_WHY_TEXTURE, "RGB24 texels");
        cb.mode[1] = (uint32_t)ICO_TEXFMT_RGBA16 << 8;
        refused(&k, &cb, &kImage, RD_MLEAN_WHY_TEXTURE, "RGBA16 texels");
        k.fs = RD_FS_FONT_SHEET;
        cb = menuCb(1u);
        refused(&k, &cb, NULL, RD_MLEAN_WHY_TEXTURE, "a 1x sheet");
        cb.param[3] = -1.0f;
        refused(&k, &cb, NULL, RD_MLEAN_WHY_TEXTURE, "a negative scale word");
        cb.param[3] = 1.0e9f;
        refused(&k, &cb, NULL, RD_MLEAN_WHY_TEXTURE, "a scale word out of range");
    }
    refused(NULL, &cb0, &kImage, RD_MLEAN_WHY_KEY, "no key");
}

static void testNames(void)
{
    CHECK(strcmp(rd__mlean_name(RD_MLEAN_TEX), "menu_tex_ps") == 0, "the image entry's name");
    CHECK(strcmp(rd__mlean_name(RD_MLEAN_SHEET3), "menu_sheet3_ps") == 0, "scale 3's name");
    for (int c = 0; c < RD_MLEAN_COUNT; c++) {
        const int fs = rd__mlean_fs(c);
        CHECK(fs == RD_FS_MENU_TEX + c, "entry %d's slot %d", c, fs);
        CHECK(fs >= 0 && fs < RD_FS_SLOTS && fs <= 255, "entry %d's slot %d is no byte", c, fs);
        CHECK(rd__mlean_fs_name((uint32_t)fs) &&
                  strcmp(rd__mlean_fs_name((uint32_t)fs), rd__mlean_name(c)) == 0,
              "slot %d's name", fs);
    }
    CHECK(rd__mlean_fs_name(RD_FS_SPRITE) == NULL, "sprite_ps's slot named by this unit");
    CHECK(rd__mlean_env("0") == 0 && rd__mlean_env("1") == 1 && rd__mlean_env("sabotage") == 2,
          "the switch's words");
    CHECK(rd__mlean_env("") == -1, "an empty switch");
    for (int w = 0; w < RD_MLEAN_WHY_COUNT; w++) {
        CHECK(strcmp(rd__mlean_why_text(w), "?") != 0, "reason %d has no words", w);
    }
}

static char *readAll(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) {
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *b = n > 0 ? malloc((size_t)n + 1u) : NULL;
    if (b && fread(b, 1, (size_t)n, f) == (size_t)n) {
        b[n] = '\0';
    } else {
        free(b);
        b = NULL;
    }
    fclose(f);
    return b;
}

static void testShader(void)
{
    char *s = readAll(ICO_TEST_MENU_LEAN_HLSL);
    CHECK(s != NULL, "no %s", ICO_TEST_MENU_LEAN_HLSL);
    if (!s) {
        return;
    }
    CHECK(strstr(s, "DualOut menu_tex_ps(SpriteVSOut i)") != NULL, "no menu_tex_ps");
    CHECK(strstr(s, "DualOut menu_sheet_ps(SpriteVSOut i)") != NULL, "no menu_sheet_ps");
    CHECK(strstr(s, "sheet_scaled(p0, size, style, dither, (uint)ML_SCALE, v)") != NULL,
          "the strip not font_sheet_ps's sheet_scaled at the constant scale");
    CHECK(strstr(s, "for (") == NULL && strstr(s, "while") == NULL, "a loop in the entries");
    CHECK(strstr(s, "discard;") == NULL && strstr(s, "GS_DISCARD") == NULL, "a discard");
    /* g_mode.x read for the two-pass bits alone (the _nodual builds) */
    const char *p = s;
    int reads = 0;
    while ((p = strstr(p, "g_mode.x")) != NULL) {
        reads++;
        p += 8;
    }
    CHECK(reads == 1, "g_mode.x read %d times (the pass bits' once)", reads);
    free(s);
}

int main(void)
{
    testTakes();
    testRefusals();
    testNames();
    testShader();
    if (s_fails) {
        printf("rd_menu_lean_test: %d failures\n", s_fails);
        return 1;
    }
    printf("rd_menu_lean_test: ok\n");
    return 0;
}
