/* rd_aura_band.c: the start-up check of the aura's paste by its band alone
 * where there is no local read (rd_aura_band.h). */
#include "rd_aura_band.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_aura_frame.h"
#include "rd_aura_paste.h"
#include "rd_internal.h"

static struct {
    int test;
    bool bandArm;
    char words[200];
} s_ab = {.test = -1};

int rd__aura_band_state(const char **words)
{
    if (words) {
        *words = s_ab.words[0] ? s_ab.words : "not run";
    }
    return s_ab.test;
}

bool rd__aura_band_sabotage(void)
{
    const char *e = getenv("ICO_RD_AURA_PASTE");
    return s_ab.bandArm && e && strcmp(e, "sabotage") == 0;
}

static bool refuse(const char *words)
{
    s_ab.test = 0;
    snprintf(s_ab.words, sizeof(s_ab.words), "%s", words);
    g_rd.profile.auraBand = false;
    rd__log("aura band: off (self-test %s): the aura's paste drawn whole", s_ab.words);
    return false;
}

/* SCENE's columns, every row, copied into a texture of their own and read */
static uint8_t *columns(RdTargetRec *t, size_t *n)
{
    RhiTexture tex = rhi_create_texture(&(RhiTextureDesc){RD_AURA_BAND_COLS, t->th, 1, t->format,
                                                          RHI_TEX_COPY_DST | RHI_TEX_COPY_SRC,
                                                          "rd aura band self-test", 0});
    if (!tex.id) {
        return NULL;
    }
    RhiState state = RHI_STATE_UNDEFINED;
    *n = (size_t)RD_AURA_BAND_COLS * t->th * 4u;
    uint8_t *px = (uint8_t *)malloc(*n);
    RhiCommandList cl = px ? rhi_begin_commands() : (RhiCommandList){0};
    bool ok = cl.id != 0;
    if (ok) {
        rd__transition(cl, t->color, &t->colorState, RHI_STATE_COPY_SRC);
        rd__transition(cl, tex, &state, RHI_STATE_COPY_DST);
        for (uint32_t k = 0; k < RD_AURA_BAND_COLS; k++) {
            const uint32_t x = (2u * k + 1u) * t->tw / (2u * RD_AURA_BAND_COLS);
            rhi_cmd_copy_texture(cl, t->color, (RhiRect){(int32_t)x, 0, 1, t->th}, tex, (int32_t)k,
                                 0);
        }
        rhi_end_commands(cl);
        rhi_submit(cl);
        ok = rd__read_rhi_texture(tex, &state, RD_AURA_BAND_COLS, t->th, px, *n);
    }
    rhi_destroy_texture(tex);
    if (!ok) {
        free(px);
        return NULL;
    }
    return px;
}

/* one replay: the paste whole, or by its band; *split and *rows what it drew */
static uint8_t *arm(const RdFrame *f, bool band, uint32_t *split, uint32_t *rows, size_t *n)
{
    rd__aura_paste_force(band);
    s_ab.bandArm = band;
    const bool ok = rd__replay_frame(f, 0, false);
    s_ab.bandArm = false;
    rd__aura_paste_force(-1);
    *split = g_rdPerf.auraPasteSplit;
    *rows = g_rdPerf.auraPasteBand;
    RdTargetRec *t = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
    return ok && t && t->color.id ? columns(t, n) : NULL;
}

bool rd__aura_band_selftest(void)
{
    if (!g_rd.inited || !g_rd.hasDevice || !rd__aura_paste_on() || !g_rd.profile.auraBand) {
        return true; /* the paste is drawn whole already: nothing to check */
    }
    if (g_rd.profile.fxDstLocal && g_rd.fs[RD_FS_FX_LOCAL].id && g_rd.layoutLocal.id) {
        s_ab.test = 2;
        snprintf(s_ab.words, sizeof(s_ab.words),
                 "not applicable: the paste is split on the local read");
        return true;
    }
    if (!g_rd.profile.fxPlan || rd__uber_on() || g_rd.dstMode != RD_BLEND_EXACT_OFF) {
        return refuse("not run: no frame-size plan, or a blend in the shader");
    }
    RdTargetRec *t = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
    if (!t || !t->withDepth || !t->color.id || t->format != RHI_FMT_RGBA8_UNORM || !t->tw ||
        !t->th) {
        return refuse("not run: no SCENE target");
    }
    static RdFrame f;
    if (!rd__aura_frame_build(&f, RD_AURA_FRAME_CHAIN)) {
        rd__frame_free(&f);
        return refuse("not run: could not build its frame");
    }
    static uint32_t owed[RD_MAX_TARGETS];
    rd__aura_frame_owed(owed);
    const bool wasBlocked = g_rd.msaaBlocked;
    g_rd.msaaBlocked = true;
    uint32_t split0 = 0, split1 = 0, band0 = 0, band1 = 0;
    size_t n0 = 0, n1 = 0;
    uint8_t *whole = arm(&f, false, &split0, &band0, &n0);
    uint8_t *band = whole ? arm(&f, true, &split1, &band1, &n1) : NULL;
    g_rd.msaaBlocked = wasBlocked;
    rd__frame_free(&f);
    rd__aura_frame_restore(owed);
    size_t first = n0;
    for (size_t k = 0; whole && band && n0 == n1 && first == n0 && k < n0; k += 4u) {
        first = memcmp(whole + k, band + k, 4) != 0 ? k : first;
    }
    uint8_t a[4] = {0}, b[4] = {0};
    const bool ran = whole && band && n0 == n1, same = first == n0;
    if (ran && !same) {
        memcpy(a, whole + first, 4);
        memcpy(b, band + first, 4);
    }
    free(whole);
    free(band);
    if (!ran) {
        return refuse("not run: a replay or the readback failed");
    }
    char words[200];
    if (split0 != 0u || split1 != 1u) {
        snprintf(words, sizeof(words), "failed: %u pastes by the band when asked, %u when not",
                 split1, split0);
        return refuse(words);
    }
    t = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
    if (!same) {
        const size_t px = first / 4u;
        snprintf(words, sizeof(words),
                 "failed at row %zu, sample %zu: %02X%02X%02X%02X for %02X%02X%02X%02X",
                 px / RD_AURA_BAND_COLS, px % RD_AURA_BAND_COLS, b[0], b[1], b[2], b[3], a[0], a[1],
                 a[2], a[3]);
        return refuse(words);
    }
    s_ab.test = 1;
    snprintf(s_ab.words, sizeof(s_ab.words),
             "passed: every row of %ux%u the same bytes at %u columns, %u rows shaded for %u",
             t ? t->tw : 0u, t ? t->th : 0u, RD_AURA_BAND_COLS, band1, t ? t->th : 0u);
    rd__log("aura band: on (self-test %s): the aura's paste shades its band alone, through a copy "
            "of the band's rows (no local read here)",
            s_ab.words);
    return true;
}
