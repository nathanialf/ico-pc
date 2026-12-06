/* rd_sheet_half_test.c: lists 4-6's sheets at reduced size (rd_sheet_half.c).
 *
 *   rd_sheet_half_test cpu       (ctest rd_sheet_half, ICO_RD_SHEET_HALF=0):
 *                                the gate's every reason; the target's size;
 *                                the sheets target's blend (a lerp's T (1 -
 *                                f), an add's T kept, A written) and no
 *                                other key's; the composite's (ONE,
 *                                SRC_ALPHA, RGB); the switch's words; off,
 *                                the hooks take nothing (the temporaries'
 *                                slots, no depth kept, no key added, the
 *                                state as it was); the --stats words
 *   rd_sheet_half_test selftest  (ctest rd_sheet_half_selftest,
 *                                ICO_RD_SHEET_HALF=1): the start-up
 *                                self-test passed on the device, the unit
 *                                on, no validation error
 *   rd_sheet_half_test sabotage  (ctest rd_sheet_half_sabotage,
 *                                ICO_RD_SHEET_HALF=sabotage): the self-test
 *                                refused, the unit off
 * A device mode without a usable Vulkan device: SKIP (77). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_layer.h"
#include "rd_replay.h"
#include "rd_sheet_half.h"
#include "vk/rhi_vk.h"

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

static RdSheetHalfDraw lerp(void)
{
    RdSheetHalfDraw d;
    memset(&d, 0, sizeof(d));
    d.scene = true;
    d.abe = true;
    d.blend = RD_BLEND_LERP_AS;
    d.mask = 0xF;
    return d;
}

static void testGate(void)
{
    RdSheetHalfDraw d = lerp();
    CHECK(rd__sheet_half_why(&d) == RD_SHH_WHY_NONE, "a lerp onto SCENE: reduced");
    d.blend = RD_BLEND_CS_FIX_ADD_CD;
    CHECK(rd__sheet_half_why(&d) == RD_SHH_WHY_NONE, "an add (mode 0): reduced");
    d.blend = RD_BLEND_CS_AS_ADD_CD;
    CHECK(rd__sheet_half_why(&d) == RD_SHH_WHY_NONE, "an add (mode 5): reduced");
    d.blend = RD_BLEND_LERP_FIX;
    d.mask = 0x7;
    CHECK(rd__sheet_half_why(&d) == RD_SHH_WHY_NONE, "a lerp by FIX, RGB alone: reduced");
    static const uint8_t kRefused[] = {RD_BLEND_CD_SUB_CS_FIX, RD_BLEND_CD_FIX_ADD_CS,
                                       RD_BLEND_CD_SUB_CS_AS,  RD_BLEND_CS_AD_ADD_CD,
                                       RD_BLEND_CD_SUB_CS_AD,  RD_BLEND_LERP_AD,
                                       RD_BLEND_CD_AS_ADD_CD};
    for (size_t i = 0; i < sizeof(kRefused); i++) {
        d = lerp();
        d.blend = kRefused[i];
        CHECK(rd__sheet_half_why(&d) == RD_SHH_WHY_BLEND, "mode %u: refused as a blend",
              kRefused[i]);
    }

    struct {
        int field, why;
    } const kOne[] = {
        {0, RD_SHH_WHY_TARGET},   {1, RD_SHH_WHY_DATE},   {2, RD_SHH_WHY_ZWRITE},
        {3, RD_SHH_WHY_OPAQUE},   {4, RD_SHH_WHY_MASK},   {5, RD_SHH_WHY_READ},
        {6, RD_SHH_WHY_DST},      {7, RD_SHH_WHY_NODUAL}, {8, RD_SHH_WHY_MSAA},
        {9, RD_SHH_WHY_UPSCALER},
    };

    for (size_t i = 0; i < sizeof(kOne) / sizeof(kOne[0]); i++) {
        d = lerp();
        switch (kOne[i].field) {
        case 0:
            d.scene = false;
            break;
        case 1:
            d.date = true;
            break;
        case 2:
            d.zwrite = true;
            break;
        case 3:
            d.abe = false;
            break;
        case 4:
            d.mask = 0xB; /* R, G and A: no B */
            break;
        case 5:
            d.readsTarget = true;
            break;
        case 6:
            d.dst = true;
            break;
        case 7:
            d.nodual = true;
            break;
        case 8:
            d.msaa = true;
            break;
        default:
            d.jitter = true;
            break;
        }
        const int why = rd__sheet_half_why(&d);
        CHECK(why == kOne[i].why, "reason %d: %d (%s)", kOne[i].why, why,
              rd__sheet_half_why_text(why));
    }
    /* the first reason that holds: DATE before the Z write */
    d = lerp();
    d.date = d.zwrite = true;
    CHECK(rd__sheet_half_why(&d) == RD_SHH_WHY_DATE, "DATE named first");
    CHECK(strcmp(rd__sheet_half_why_text(RD_SHH_WHY_COUNT), "?") == 0, "an unknown reason");
}

static void testSize(void)
{
    uint32_t w = 0, h = 0;
    rd__sheet_half_size(3042, 1440, &w, &h);
    CHECK(w == 1521 && h == 720, "SCENE 3042x1440: %ux%u (1521x720)", w, h);
    rd__sheet_half_size(3041, 1441, &w, &h);
    CHECK(w == 1521 && h == 721, "odd sizes round up: %ux%u (1521x721)", w, h);
    rd__sheet_half_size(1, 1, &w, &h);
    CHECK(w == 1 && h == 1, "1x1: %ux%u", w, h);
    CHECK(RD_SHEET_HALF_DIV == 2u, "half in each direction");
}

static RdPipeKeyInt key(uint8_t fmt, uint8_t prog, uint8_t blend)
{
    RdPipeKeyInt k;
    memset(&k, 0, sizeof(k));
    k.colorFmt = fmt;
    k.gs.program = prog;
    k.gs.blend = blend;
    k.gs.colorMask = 0x7; /* RGB: the sheets target's A written anyway */
    k.gs.zwrite = RD_ZWRITE_OFF;
    k.depthFmt = RHI_FMT_D32F_S8;
    return k;
}

static void testBlend(void)
{
    const uint8_t f = (uint8_t)RD_SHEET_HALF_FORMAT, s = (uint8_t)RHI_FMT_RGBA8_UNORM;
    RdPipeKeyInt k = key(f, RD_PROG_PRELIT, RD_BLEND_LERP_AS);
    CHECK(rd__sheet_half_key(&k), "a lerp into the sheets target takes the rule");
    RhiBlendState b = rd__key_blend_state(&k);
    CHECK(b.enable && b.srcColor == RHI_BF_SRC1_COLOR && b.dstColor == RHI_BF_ONE_MINUS_SRC1_COLOR,
          "the lerp's colour is SCENE's own");
    CHECK(b.srcAlpha == RHI_BF_ZERO && b.dstAlpha == RHI_BF_ONE_MINUS_SRC1_ALPHA &&
              b.alphaOp == RHI_BO_ADD,
          "a lerp's T: T (1 - f)");
    CHECK(b.writeMask == 0xF, "RGB and T written: 0x%x", b.writeMask);
    k = key(f, RD_PROG_PARTICLE, RD_BLEND_CS_AS_ADD_CD);
    b = rd__key_blend_state(&k);
    CHECK(b.srcColor == RHI_BF_ONE && b.dstColor == RHI_BF_ONE, "the add's colour: ONE, ONE");
    CHECK(b.srcAlpha == RHI_BF_ZERO && b.dstAlpha == RHI_BF_ONE, "an add's T: kept");
    /* no other key: SCENE's own, the overlay's on the swapchain, a refused mode */
    const RdPipeKeyInt others[] = {key(s, RD_PROG_PRELIT, RD_BLEND_LERP_AS),
                                   key(f, RD_PROG_SCREEN, RD_BLEND_LERP_AS),
                                   key(f, RD_PROG_PRELIT, RD_BLEND_CD_SUB_CS_AS)};
    for (size_t i = 0; i < sizeof(others) / sizeof(others[0]); i++) {
        CHECK(!rd__sheet_half_key(&others[i]), "key %zu: not the sheets target's", i);
        b = rd__key_blend_state(&others[i]);
        CHECK(b.srcAlpha == RHI_BF_ONE && b.dstAlpha == RHI_BF_ZERO && b.writeMask == 0x7,
              "key %zu: the GS's alpha as before", i);
    }
    const RdPipeKeyInt kc = rd__sheet_half_composite_key();
    b = rd__key_blend_state(&kc);
    CHECK(kc.gs.program == RD_PROG_POST && !rd__sheet_half_key(&kc), "the composite is a post");
    CHECK(b.enable && b.srcColor == RHI_BF_ONE && b.dstColor == RHI_BF_SRC_ALPHA &&
              b.colorOp == RHI_BO_ADD && b.writeMask == 0x7,
          "the composite: SCENE T + C, RGB written");
}

static void testEnv(void)
{
    CHECK(rd__sheet_half_env("0") == 0 && rd__sheet_half_env("off") == 0, "0, off");
    CHECK(rd__sheet_half_env("1") == 1 && rd__sheet_half_env("on") == 1, "1, on");
    CHECK(rd__sheet_half_env("sabotage") == 2, "sabotage");
    CHECK(rd__sheet_half_env("") == -1 && rd__sheet_half_env("maybe") == -1, "no word");
}

/* off (ICO_RD_SHEET_HALF=0): nothing the hooks take */
static void testOff(void)
{
    CHECK(rd__sheet_half_env(NULL) == 0, "the ctest's ICO_RD_SHEET_HALF=0");
    CHECK(!rd__sheet_half_asked() && !rd__sheet_half_on(), "off");
    CHECK(rd__sheet_half_temp_end() == RD_LAYER_SLOT_FIRST,
          "the temporaries' slots as before: %d (%d)", rd__sheet_half_temp_end(),
          RD_LAYER_SLOT_FIRST);
    CHECK(!rd__sheet_half_keeps_depth(rd_target(RD_TARGET_SCENE).id), "no depth kept");
    RdPipeKeyInt set[4];
    set[0] = key((uint8_t)RHI_FMT_RGBA8_UNORM, RD_PROG_PRELIT, RD_BLEND_CS_FIX_ADD_CD);
    CHECK(rd__sheet_half_keys(set, 4, 1) == 1, "no key added");
    static Replay r;
    memset(&r, 0, sizeof(r));
    r.st.color = rd_target(RD_TARGET_SCENE).id;
    r.st.depth = r.st.color;
    r.st.ds.abe = 1;
    const Replay before = r;
    CHECK(!rd__sheet_half_enter(&r), "a sheet not taken");
    rd__sheet_half_leave(&r, false);
    RdCmd c;
    memset(&c, 0, sizeof(c));
    c.type = RDC_POST_STUB;
    c.b[0] = RD_POST_FOG;
    rd__sheet_half_cmd(&r, &c);
    rd__sheet_half_list_end(&r, RD_SHEET_HALF_LIST_LAST);
    CHECK(memcmp(&r, &before, sizeof(r)) == 0, "the replay's state as it was");
    rd__sheet_half_force(1);
    CHECK(!rd__sheet_half_on(), "the bench's on without the switch: still off");
    rd__sheet_half_force(-1);
    CHECK(rd__sheet_half_selftest(), "not asked: nothing asked of the self-test");
    CHECK(rd__sheet_half_test_state(NULL) == 0, "the self-test not run");
    uint64_t t = 1, n = 1, k = 1;
    rd__sheet_half_counts(&t, &n, &k);
    CHECK(t == 0 && n == 0 && k == 0, "nothing counted: %llu %llu %llu", (unsigned long long)t,
          (unsigned long long)n, (unsigned long long)k);
    char text[600];
    rd__sheet_half_text(text, sizeof text);
    printf("  --stats: %s\n", text);
    static const char kWant[] = "sheet half off (self-test not run): 0 sheets reduced, 0 refused, "
                                "0 composites; refused by reason: none";
    CHECK(strcmp(text, kWant) == 0, "the stats words: %s", text);
}

static int device(bool sabotage)
{
    RdSettings st;
    memset(&st, 0, sizeof(st));
    st.preset = RD_PRESET_ENHANCED;
    st.aspect = 16.0f / 9.0f;
    st.sceneScale = 2.0f;
    st.fullPixel = 1;
    st.outputWidth = 1280;
    st.outputHeight = 720;
    if (!rd_init(640, 448, &st, NULL)) {
        printf("rd_sheet_half_test: SKIP: no usable Vulkan device\n");
        return failures ? 1 : 77;
    }
    const bool passed = rd__sheet_half_selftest();
    const char *words = NULL;
    const int state = rd__sheet_half_test_state(&words);
    printf("  the start-up self-test: %s\n", words);
    CHECK(rd__sheet_half_temp_end() == RD_SHEET_HALF_SLOT, "asked: the sheets' slot reserved");
    if (sabotage) {
        CHECK(!passed && state == 2 && strncmp(words, "failed", 6) == 0,
              "the sabotaged self-test refused: %s", words);
        CHECK(!rd__sheet_half_on(), "the unit off after a refused self-test");
    } else if (!passed && state == 2 && strncmp(words, "failed at texel", 15) == 0) {
        /* a device whose filter is past the bound (the arm64 runner's
           lavapipe: 187 for 190, bound 2): the unit's own verdict, the unit
           off for the run; nothing more to hold here */
        CHECK(!rd__sheet_half_on(), "the unit off after a refused self-test");
        CHECK(rhi_vk_validation_error_count() == 0, "%u validation errors",
              rhi_vk_validation_error_count());
        rd_shutdown();
        printf("rd_sheet_half_test: SKIP: this device's self-test refused the unit (%s)\n", words);
        return failures ? 1 : 77;
    } else {
        CHECK(passed && state == 1, "the start-up self-test passed: %s", words);
        CHECK(rd__sheet_half_on(), "the unit on (ICO_RD_SHEET_HALF=1)");
        char text[600];
        rd__sheet_half_text(text, sizeof text);
        printf("  --stats: %s\n", text);
        CHECK(strncmp(text, "sheet half on (self-test passed", 31) == 0, "the stats words: %s",
              text);
    }
    CHECK(rhi_vk_validation_error_count() == 0, "%u validation errors",
          rhi_vk_validation_error_count());
    rd_shutdown();
    return -1;
}

int main(int argc, char **argv)
{
    printf("rd_sheet_half_test\n");
    const char *mode = argc > 1 ? argv[1] : "cpu";
    testGate();
    testSize();
    testBlend();
    testEnv();
    if (strcmp(mode, "cpu") == 0) {
        testOff();
    } else {
        const int skip = device(strcmp(mode, "sabotage") == 0);
        if (skip >= 0) {
            return skip;
        }
    }
    if (failures) {
        printf("rd_sheet_half_test: %d failures\n", failures);
        return 1;
    }
    printf("rd_sheet_half_test: ok\n");
    return 0;
}
