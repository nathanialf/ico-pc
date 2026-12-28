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

/* a start after a lost one, and the tests' word not given: the rule of
 * rd_aura_lerp.c rd__aura_lerp_asked */
static bool bandLostStart(void)
{
    const char *e = getenv("ICO_RD_AURA_PASTE"), *row = getenv("ICO_LOSS_ROW");
    return !(e && e[0]) && row && strtol(row, NULL, 10) > 0;
}

/* n rectangles of SCENE side by side in a w x h texture of their own, read;
 * NULL where that failed */
static uint8_t *bandGrab(RdTargetRec *t, const RhiRect *from, uint32_t n, uint32_t w, uint32_t h)
{
    RhiTexture tex = rhi_create_texture(&(RhiTextureDesc){
        w, h, 1, t->format, RHI_TEX_COPY_DST | RHI_TEX_COPY_SRC, "rd aura band self-test", 0});
    if (!tex.id) {
        return NULL;
    }
    RhiState state = RHI_STATE_UNDEFINED;
    const size_t bytes = (size_t)w * h * 4u;
    uint8_t *px = (uint8_t *)malloc(bytes);
    RhiCommandList cl = px ? rhi_begin_commands() : (RhiCommandList){0};
    bool ok = cl.id != 0;
    if (ok) {
        rd__transition(cl, t->color, &t->colorState, RHI_STATE_COPY_SRC);
        rd__transition(cl, tex, &state, RHI_STATE_COPY_DST);
        int32_t x = 0;
        for (uint32_t k = 0; k < n; k++) {
            rhi_cmd_copy_texture(cl, t->color, from[k], tex, x, 0);
            x += (int32_t)from[k].w;
        }
        rhi_end_commands(cl);
        rhi_submit(cl);
        ok = rd__read_rhi_texture(tex, &state, w, h, px, bytes);
    }
    rhi_destroy_texture(tex);
    if (!ok) {
        free(px);
        return NULL;
    }
    return px;
}

/* what one replay left in SCENE */
typedef struct BandArm {
    uint8_t *cols; /* RD_AURA_BAND_COLS columns, every row */
    uint8_t *rows; /* the band's rows, every column; NULL where it has none */
    uint32_t tw, th, split, band;
    bool ok;
} BandArm;

static uint32_t bandColumn(uint32_t k, uint32_t tw)
{
    return (2u * k + 1u) * tw / (2u * RD_AURA_BAND_COLS);
}

/* one replay: the paste by its band, which gives the rows [*r0, *r1) that hold
 * every row it shades, or whole, read at the same rows */
static BandArm bandArm(const RdFrame *f, bool band, uint32_t *r0, uint32_t *r1)
{
    BandArm a;
    memset(&a, 0, sizeof(a));
    rd__aura_paste_force(band);
    s_ab.bandArm = band;
    const bool ok = rd__replay_frame(f, 0, false);
    s_ab.bandArm = false;
    rd__aura_paste_force(-1);
    a.split = g_rdPerf.auraPasteSplit;
    a.band = g_rdPerf.auraPasteBand;
    RdTargetRec *t = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
    if (!ok || !t || !t->color.id) {
        return a;
    }
    a.tw = t->tw;
    a.th = t->th;
    if (band) {
        uint32_t c0 = 0, c1 = 0;
        rd__aura_paste_last(&c0, &c1);
        const bool some = a.split == 1u && c0 < c1 && c1 <= a.th && a.band != 0u;
        *r0 = !some ? 0u : c0 > 0u ? 0u : c1;
        *r1 = !some ? 0u : c1 < a.th ? a.th : c0;
    }
    RhiRect from[RD_AURA_BAND_COLS];
    for (uint32_t k = 0; k < RD_AURA_BAND_COLS; k++) {
        from[k] = (RhiRect){(int32_t)bandColumn(k, a.tw), 0, 1, a.th};
    }
    a.cols = bandGrab(t, from, RD_AURA_BAND_COLS, RD_AURA_BAND_COLS, a.th);
    a.ok = a.cols != NULL;
    if (a.ok && *r1 > *r0 && *r1 <= a.th) {
        const RhiRect rows = {0, (int32_t)*r0, a.tw, *r1 - *r0};
        a.rows = bandGrab(t, &rows, 1, a.tw, rows.h);
        a.ok = a.rows != NULL;
    }
    return a;
}

/* the first of n texels that differs, n where none does */
static size_t bandDiffers(const uint8_t *a, const uint8_t *b, size_t n)
{
    size_t k = 0;
    while (k < n && memcmp(a + 4u * k, b + 4u * k, 4) == 0) {
        k++;
    }
    return k;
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
    if (bandLostStart()) {
        (void)refuse("not run: a start after a lost one, the loss ladder");
        return true; /* no check failed */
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
    uint32_t r0 = 0, r1 = 0;
    const BandArm band = bandArm(&f, true, &r0, &r1);
    BandArm whole;
    memset(&whole, 0, sizeof(whole));
    if (band.ok) {
        whole = bandArm(&f, false, &r0, &r1);
    }
    g_rd.msaaBlocked = wasBlocked;
    rd__frame_free(&f);
    rd__aura_frame_restore(owed);
    const bool ran = band.ok && whole.ok && band.tw == whole.tw && band.th == whole.th;
    const uint32_t tw = band.tw, th = band.th;
    char words[200] = "";
    if (!ran) {
        snprintf(words, sizeof(words), "not run: a replay or the readback failed");
    } else if (whole.split != 0u || band.split != 1u) {
        snprintf(words, sizeof(words), "failed: %u pastes by the band when asked, %u when not",
                 band.split, whole.split);
    } else {
        const size_t nRows = (size_t)tw * (r1 - r0), nCols = (size_t)RD_AURA_BAND_COLS * th;
        const size_t inRows = nRows ? bandDiffers(whole.rows, band.rows, nRows) : 0;
        const size_t inCols = bandDiffers(whole.cols, band.cols, nCols);
        const uint8_t *a = NULL, *b = NULL;
        size_t y = 0, x = 0;
        if (inRows < nRows) {
            a = whole.rows + 4u * inRows;
            b = band.rows + 4u * inRows;
            y = r0 + inRows / tw;
            x = inRows % tw;
        } else if (inCols < nCols) {
            a = whole.cols + 4u * inCols;
            b = band.cols + 4u * inCols;
            y = inCols / RD_AURA_BAND_COLS;
            x = bandColumn((uint32_t)(inCols % RD_AURA_BAND_COLS), tw);
        }
        if (a && b) {
            snprintf(words, sizeof(words),
                     "failed at row %zu, column %zu of %ux%u: %02X%02X%02X%02X for "
                     "%02X%02X%02X%02X",
                     y, x, tw, th, b[0], b[1], b[2], b[3], a[0], a[1], a[2], a[3]);
        }
    }
    free(band.cols);
    free(band.rows);
    free(whole.cols);
    free(whole.rows);
    if (words[0]) {
        return refuse(words);
    }
    s_ab.test = 1;
    snprintf(s_ab.words, sizeof(s_ab.words),
             "passed at the start's %ux%u alone: the same bytes in every column of rows %u to %u, "
             "which hold the %u it shades, and in %u columns of every row",
             tw, th, r0, r1 ? r1 - 1u : 0u, band.band, RD_AURA_BAND_COLS);
    rd__log("aura band: on (self-test %s): the aura's paste shades its band alone, through a copy "
            "of the band's rows (no local read here)",
            s_ab.words);
    return true;
}
