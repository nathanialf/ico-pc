/* rd_turn_all.c: the present drawn turned in one pass, the scaled box blit
 * and the overlay too (rd_turn_all.h). */
#include "rd_turn_all.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_device_rows.h"
#include "shader_consts.h"
#include "rd_rc_words.h" /* RD_RC_DEFAULT_WORDS */

static const char *const kWords[RD_TA_COUNT] = {
    [RD_TA_FOLD] = "drawn turned in one pass",
    [RD_TA_OFF] = "off",
    [RD_TA_CRT] = "the CRT filter draws the picture",
    [RD_TA_DEPTH] = "the effects depth's blit",
    [RD_TA_SCENE] = "the box blit from SCENE",
    [RD_TA_CAPTURE] = "a capture, a shot or the icon hold",
    [RD_TA_FORMAT] = "the image's format not the self-test's",
    [RD_TA_GRID] = "the overlay on the CRT filter's grid",
    [RD_TA_RANGE] = "an overlay vertex outside the turned range",
};

const char *rd__turn_all_words(int why)
{
    return why >= 0 && why < RD_TA_COUNT ? kWords[why] : "?";
}

int rd__turn_all_why(const RdTurnFoldPresent *fp, bool grid, bool rangeOk)
{
    return fp->crt         ? RD_TA_CRT
           : fp->depth     ? RD_TA_DEPTH
           : fp->scene     ? RD_TA_SCENE
           : fp->capture   ? RD_TA_CAPTURE
           : !fp->formatOk ? RD_TA_FORMAT
           : grid          ? RD_TA_GRID
           : !rangeOk      ? RD_TA_RANGE
                           : RD_TA_FOLD;
}

bool rd__turn_xy16(uint32_t turns, uint32_t w, uint32_t h, int32_t x, int32_t y, int32_t *ox,
                   int32_t *oy)
{
    /* the picture's pixel edges at whole pixels (12.4 x / 16): the point
       (x, y) at the image's 1 (h - y, x), 2 (w - x, h - y), 3 (y, w - x) */
    const int32_t W = (int32_t)w * 16, H = (int32_t)h * 16;
    int32_t X = x, Y = y;
    switch (turns & 3u) {
    case 1u:
        X = H - y;
        Y = x;
        break;
    case 2u:
        X = W - x;
        Y = H - y;
        break;
    case 3u:
        X = y;
        Y = W - x;
        break;
    default:
        break;
    }
    *ox = X;
    *oy = Y;
    return X >= 0 && X <= 65535 && Y >= 0 && Y <= 65535;
}

bool rd__turn_all_range_ok(const RdScreenVtx *v, uint32_t n, uint32_t turns, uint32_t w, uint32_t h)
{
    for (uint32_t i = 0; i < n; i++) {
        int32_t X, Y;
        if (!rd__turn_xy16(turns, w, h, v[i].x, v[i].y, &X, &Y)) {
            return false;
        }
    }
    return true;
}

void rd__turn_all_nudge(uint32_t turns, bool lx, bool ly, float *nx, float *ny)
{
    /* each image axis: the picture's axis it comes from (0 x, 1 y) and
       whether the turn reverses it (rd__turn_xy16: 1 X = H - y, Y = x;
       2 X = W - x, Y = H - y; 3 X = y, Y = W - x) */
    static const uint8_t from[4][2] = {{0, 1}, {1, 0}, {0, 1}, {1, 0}};
    static const uint8_t rev[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    const bool rule[2] = {lx, ly};
    float n[2];
    for (int a = 0; a < 2; a++) {
        const uint32_t q = turns & 3u;
        /* the picture covers a tie at its axis's low edge iff rule[from];
           reversed, that edge is the image axis's high one */
        const bool low = rev[q][a] ? !rule[from[q][a]] : rule[from[q][a]];
        /* the image covers its low edge's tie iff rule[a]; otherwise moved
           toward the low side (the low edge's tie inside, the high one's
           out) or away from it */
        n[a] = low == rule[a] ? 0.0f : (low ? -RD_TA_NUDGE : RD_TA_NUDGE);
    }
    *nx = n[0];
    *ny = n[1];
}

/* the device's rule at a tie (rd__turn_all_nudge's lx, ly): -1 not
   measured */
static struct {
    int lx, ly;
} s_rule = {-1, -1};

/* the nudge in force for turns quarter turns: 0 where none or the rule is
   not measured */
static void taNudgeNow(uint32_t turns, float *nx, float *ny)
{
    *nx = *ny = 0.0f;
    if ((turns & 3u) && s_rule.lx >= 0 && s_rule.ly >= 0) {
        rd__turn_all_nudge(turns, s_rule.lx != 0, s_rule.ly != 0, nx, ny);
    }
}

RdUniform rd__turn_all_frame(uint32_t turns, uint32_t iw, uint32_t ih)
{
    float nx, ny;
    taNudgeNow(turns, &nx, &ny);
    /* sprite_ui_vs: x / 16 - origin + 0.5, so the origin less the nudge
       moves the drawing by it */
    return rd__frame_group(iw, ih, 0.5f - nx, 0.5f - ny);
}

static struct {
    uint32_t turns, w, h;
} s_ov;

void rd__turn_all_overlay_set(uint32_t turns, uint32_t w, uint32_t h)
{
    s_ov.turns = turns & 3u;
    s_ov.w = w;
    s_ov.h = h;
}

/* one attribute's plane over a triangle (12.4 positions): its change a
   pixel along x and y; false where the triangle has no area */
static bool taPlane(const IcoSpriteVertex *t, float a0, float a1, float a2, double *gx, double *gy)
{
    const double ex1 = ((double)t[1].x - (double)t[0].x) / 16.0;
    const double ey1 = ((double)t[1].y - (double)t[0].y) / 16.0;
    const double ex2 = ((double)t[2].x - (double)t[0].x) / 16.0;
    const double ey2 = ((double)t[2].y - (double)t[0].y) / 16.0;
    const double det = ex1 * ey2 - ex2 * ey1;
    if (det == 0.0) {
        return false;
    }
    const double d1 = (double)a1 - (double)a0, d2 = (double)a2 - (double)a0;
    *gx = (d1 * ey2 - d2 * ey1) / det;
    *gy = (ex1 * d2 - ex2 * d1) / det;
    return true;
}

void rd__turn_all_shift_attrs(IcoSpriteVertex *v, uint32_t n, uint8_t topo, float nx, float ny)
{
    if (nx == 0.0f && ny == 0.0f) {
        return;
    }
    if (topo == RD_PRIM_TRIANGLES) {
        for (uint32_t i = 0; i + 2 < n; i += 3) {
            IcoSpriteVertex *t = v + i;
            double gux, guy, gvx, gvy;
            if (!taPlane(t, t[0].u, t[1].u, t[2].u, &gux, &guy) ||
                !taPlane(t, t[0].v, t[1].v, t[2].v, &gvx, &gvy)) {
                continue;
            }
            const float du = (float)(gux * nx + guy * ny), dv = (float)(gvx * nx + gvy * ny);
            for (int j = 0; j < 3; j++) {
                t[j].u += du;
                t[j].v += dv;
            }
        }
    } else if (topo == RD_PRIM_LINES) {
        for (uint32_t i = 0; i + 1 < n; i += 2) {
            IcoSpriteVertex *l = v + i;
            const double dx = ((double)l[1].x - (double)l[0].x) / 16.0;
            const double dy = ((double)l[1].y - (double)l[0].y) / 16.0;
            const double len2 = dx * dx + dy * dy;
            if (len2 == 0.0) {
                continue;
            }
            /* along the line alone: the change a pixel along it, projected */
            const double along = (dx * nx + dy * ny) / len2;
            const float du = (float)(((double)l[1].u - (double)l[0].u) * along);
            const float dv = (float)(((double)l[1].v - (double)l[0].v) * along);
            for (int j = 0; j < 2; j++) {
                l[j].u += du;
                l[j].v += dv;
            }
        }
    }
}

void rd__turn_all_overlay_apply(IcoSpriteVertex *v, uint32_t n, uint8_t topo)
{
    if (!s_ov.turns) {
        return;
    }
    for (uint32_t i = 0; i < n; i++) {
        int32_t X, Y;
        (void)rd__turn_xy16(s_ov.turns, s_ov.w, s_ov.h, v[i].x, v[i].y, &X, &Y);
        v[i].x = (uint16_t)(X < 0 ? 0 : (X > 65535 ? 65535 : X));
        v[i].y = (uint16_t)(Y < 0 ? 0 : (Y > 65535 ? 65535 : Y));
    }
    /* the nudge (rd__turn_all_frame) moves the drawing, so its texture
       coordinates would be read 1/32 pixel off at every pixel centre: a
       linear tap's weight moves with it (the overlay's textured sprites'
       edges, up to 14 levels on lavapipe); taken back along each
       primitive's plane, so only the coverage at a tie moves */
    float nx, ny;
    taNudgeNow(s_ov.turns, &nx, &ny);
    rd__turn_all_shift_attrs(v, n, topo, nx, ny);
}

void rd__turn_all_gate(const uint8_t *a, size_t pitchA, const uint8_t *b, size_t pitchB, uint32_t w,
                       uint32_t h, RdTurnAllGate *g)
{
    memset(g, 0, sizeof(*g));
    g->pixels = w * h;
    /* the wide pixels of the row above, for the 2 x 2 test */
    uint8_t *prev = calloc(w ? w : 1u, 1), *cur = calloc(w ? w : 1u, 1);
    for (uint32_t y = 0; y < h && prev && cur; y++) {
        const uint8_t *ra = a + (size_t)y * pitchA, *rb = b + (size_t)y * pitchB;
        for (uint32_t x = 0; x < w; x++) {
            uint32_t d = 0;
            for (int c = 0; c < 4; c++) {
                const int e = (int)ra[x * 4u + (uint32_t)c] - (int)rb[x * 4u + (uint32_t)c];
                const uint32_t m = (uint32_t)(e < 0 ? -e : e);
                d = m > d ? m : d;
            }
            cur[x] = d > RD_TA_GATE_LEVELS;
            g->differ += d > 0;
            g->wide += cur[x];
            g->largest = d > g->largest ? d : g->largest;
            if (x > 0 && y > 0 && cur[x] && cur[x - 1] && prev[x] && prev[x - 1]) {
                g->block = true;
            }
        }
        uint8_t *t = prev;
        prev = cur;
        cur = t;
    }
    free(prev);
    free(cur);
    const uint64_t px = g->pixels;
    const uint64_t wideMax = px * RD_TA_GATE_WIDE_PPM / 1000000u;
    g->holds =
        !g->block &&
        (uint64_t)g->wide <= (wideMax > RD_TA_GATE_WIDE_MIN ? wideMax : RD_TA_GATE_WIDE_MIN) &&
        ((uint64_t)g->differ * 1000000u <= px * RD_TA_GATE_ANY_PPM ||
         g->differ <= RD_TA_GATE_ANY_MIN);
}

/* ------------------------------------------------------------ the mode */

static struct {
    int env;   /* -2 not read */
    int asked; /* -1 not read */
    int force; /* -1 none */
    int test;  /* -1 not run, 0 failed, 1 passed */
    RhiFormat fmt;
    char words[200];
    bool said[RD_TA_COUNT];
    uint64_t folded, kept;
    int lastWhy;
} s_ta = {.env = -2, .asked = -1, .force = -1, .test = -1};

static struct {
    uint64_t folded, scaled, overlay;
    uint64_t why[RD_TA_COUNT];
    uint32_t w, h;
} s_blk;

int rd__turn_all_env(void)
{
    if (s_ta.env == -2) {
        const char *e = getenv("ICO_RD_TURN_ALL");
        s_ta.env = e == NULL || e[0] == '\0'                      ? -1
                   : strcmp(e, "1") == 0 || strcmp(e, "on") == 0  ? 1
                   : strcmp(e, "0") == 0 || strcmp(e, "off") == 0 ? 0
                   : strcmp(e, "sabotage") == 0                   ? 2
                                                                  : -1;
        if (e != NULL && e[0] != '\0' && s_ta.env < 0) {
            rd__log("present: turn all: ICO_RD_TURN_ALL=%s is none of 0, 1, sabotage: unset", e);
        }
    }
    return s_ta.env;
}

bool rd__turn_all_asked(void)
{
    if (s_ta.asked < 0) {
        const int e = rd__turn_all_env();
        const bool row = e < 0 && rd__device_value(RHI_DC_TURN_ALL) != 0;
        const bool rc = e < 0 && !row && RD_TURN_ALL_RC_DEFAULT;
        const char *lr = getenv("ICO_LOSS_ROW");
        const bool lost = e < 0 && lr != NULL && strtol(lr, NULL, 10) > 0;
        s_ta.asked = (e >= 1 || row || rc) && !lost ? 1 : 0;
        rd__log("present: turn all: %s (%s): the present drawn turned into the swapchain's image "
                "in one pass, the scaled box blit and the overlay too, held to the gate (%u level, "
                "wide %u ppm or %u pixels, no 2 x 2 wide block, any %u ppm)",
                s_ta.asked ? "asked, held until its start-up self-test passes" : "off",
                e == 0   ? "ICO_RD_TURN_ALL=0"
                : e == 1 ? "ICO_RD_TURN_ALL=1"
                : e == 2 ? "ICO_RD_TURN_ALL=sabotage"
                : lost   ? "the loss ladder: a start after a lost one"
                : row    ? "the device table's TURN_ALL"
                : rc     ? RD_RC_DEFAULT_WORDS
                         : "the build's default",
                RD_TA_GATE_LEVELS, RD_TA_GATE_WIDE_PPM, RD_TA_GATE_WIDE_MIN, RD_TA_GATE_ANY_PPM);
    }
    return s_ta.asked != 0;
}

bool rd__turn_all_on(void)
{
    if (s_ta.force >= 0) {
        return s_ta.force == 1 && s_ta.test == 1;
    }
    return rd__turn_all_asked() && s_ta.test == 1;
}

void rd__turn_all_force(int v)
{
    s_ta.force = v < 0 ? -1 : (v ? 1 : 0);
}

int rd__turn_all_test_state(const char **words)
{
    if (words) {
        *words = s_ta.words[0] ? s_ta.words : "not run";
    }
    return s_ta.test;
}

RhiFormat rd__turn_all_format(void)
{
    return s_ta.fmt;
}

/* ------------------------------------------------------------ the counts */

void rd__turn_all_note(int why, bool scaled, uint32_t batches, uint32_t w, uint32_t h)
{
    if (why == RD_TA_FOLD) {
        s_ta.folded++;
        __atomic_add_fetch(&s_blk.folded, 1, __ATOMIC_RELAXED);
        if (scaled) {
            __atomic_add_fetch(&s_blk.scaled, 1, __ATOMIC_RELAXED);
        }
        if (batches) {
            __atomic_add_fetch(&s_blk.overlay, 1, __ATOMIC_RELAXED);
        }
    } else {
        s_ta.kept++;
        s_ta.lastWhy = why;
        if (why >= 0 && why < RD_TA_COUNT) {
            __atomic_add_fetch(&s_blk.why[why], 1, __ATOMIC_RELAXED);
        }
    }
    __atomic_store_n(&s_blk.w, w, __ATOMIC_RELAXED);
    __atomic_store_n(&s_blk.h, h, __ATOMIC_RELAXED);
    if (why < 0 || why >= RD_TA_COUNT || s_ta.said[why]) {
        return;
    }
    s_ta.said[why] = true;
    if (why == RD_TA_FOLD) {
        rd__log("present: turn all: the %ux%u picture drawn turned into the image in one pass%s%s "
                "(no turn pass; reported once)",
                w, h, scaled ? ", the box blit scaled" : "", batches ? ", with the overlay" : "");
    } else if (why != RD_TA_OFF) {
        rd__log("present: turn all: a present keeps the turn pass: %s (reported once for each "
                "reason)",
                kWords[why]);
    }
}

void rd__turn_all_counts(uint64_t *folded, uint64_t *kept, int *lastWhy)
{
    *folded = s_ta.folded;
    *kept = s_ta.kept;
    *lastWhy = s_ta.lastWhy;
}

int rd__turn_all_line_text(char *buf, size_t n, uint64_t folded, uint64_t scaled, uint64_t overlay,
                           const uint64_t why[RD_TA_COUNT], uint32_t w, uint32_t h)
{
    char whyText[512] = "";
    size_t at = 0;
    uint64_t kept = 0;
    for (int i = 1; i < RD_TA_COUNT; i++) {
        kept += why[i];
        if (!why[i]) {
            continue;
        }
        const int m = snprintf(whyText + at, sizeof(whyText) - at, "%s%llu %s", at ? ", " : " (",
                               (unsigned long long)why[i], kWords[i]);
        if (m < 0 || (size_t)m >= sizeof(whyText) - at) {
            break;
        }
        at += (size_t)m;
    }
    return snprintf(buf, n,
                    "window: turn all: %llu presents drawn turned in one pass (%llu with the box "
                    "blit scaled, %llu with the overlay), %llu kept the turn pass%s%s; %llu "
                    "full-window passes fewer (%.1f Mpx of %ux%u not written and read again)",
                    (unsigned long long)folded, (unsigned long long)scaled,
                    (unsigned long long)overlay, (unsigned long long)kept, whyText, at ? ")" : "",
                    (unsigned long long)folded, (double)folded * (double)w * (double)h / 1e6, w, h);
}

void rd__turn_all_line(void)
{
    const uint64_t folded = __atomic_exchange_n(&s_blk.folded, 0, __ATOMIC_RELAXED);
    const uint64_t scaled = __atomic_exchange_n(&s_blk.scaled, 0, __ATOMIC_RELAXED);
    const uint64_t overlay = __atomic_exchange_n(&s_blk.overlay, 0, __ATOMIC_RELAXED);
    uint64_t why[RD_TA_COUNT];
    uint64_t kept = 0;
    for (int i = 0; i < RD_TA_COUNT; i++) {
        why[i] = __atomic_exchange_n(&s_blk.why[i], 0, __ATOMIC_RELAXED);
        kept += i ? why[i] : 0u;
    }
    if (folded + kept == 0 || (folded == 0 && why[RD_TA_OFF] == kept)) {
        return; /* no turned present, or the path off: nothing to say */
    }
    char line[1024];
    (void)rd__turn_all_line_text(line, sizeof(line), folded, scaled, overlay, why,
                                 __atomic_load_n(&s_blk.w, __ATOMIC_RELAXED),
                                 __atomic_load_n(&s_blk.h, __ATOMIC_RELAXED));
    fprintf(stderr, "%s\n", line);
}

/* ------------------------------------------------------------ the self-test
 * For each quarter turn and two cases (linear mirrored, the 11 x 7 pattern
 * into a 23 x 15 box; nearest, into a 17 x 13 box with a scissor inset):
 * the two-pass form (the blit upright into the 48 x 30 picture, the overlay
 * sprites upright over it, the turn pass) against the one-pass form (the
 * blit turned into the image, the overlay sprites turned), held to the gate.
 * The sprites: opaque and LERP_AS half-alpha, corners at whole pixels, at
 * a quarter and at a half pixel (the fill rule's ties). */
enum { TA_W = 48, TA_H = 30, TA_PW = 11, TA_PH = 7 };

static void taPat(uint32_t x, uint32_t y, float c[4])
{
    c[0] = (float)((x * 37u + y * 101u + 3u) & 255u) / 255.0f;
    c[1] = (float)((x * 13u + y * 59u + 50u) & 255u) / 255.0f;
    c[2] = (float)((x * 89u + y * 29u + 100u) & 255u) / 255.0f;
    c[3] = 1.0f;
}

static void taSprites(RhiCommandList cl, RhiTexture t, RhiFormat fmt, uint32_t tw, uint32_t th,
                      uint32_t turns)
{
    RhiRenderPassDesc p;
    memset(&p, 0, sizeof(p));
    p.color[0].texture = t;
    p.color[0].load = RHI_LOAD_LOAD;
    p.colorCount = 1;
    p.width = tw;
    p.height = th;
    rhi_cmd_begin_render_pass(cl, &p);
    const RhiViewport vp = {0.0f, 0.0f, (float)tw, (float)th, 0.0f, 1.0f};
    rhi_cmd_set_viewport(cl, &vp);
    const RhiRect all = {0, 0, tw, th};
    rhi_cmd_set_scissor(cl, &all);
    const RdUniform frame = rd__turn_all_frame(turns, tw, th);
    /* corners in 12.4: whole, a quarter, a half pixel */
    static const int32_t k[4][4] = {
        {3 * 16, 2 * 16, 20 * 16, 9 * 16},
        {24 * 16 + 4, 3 * 16 + 4, 41 * 16 + 4, 12 * 16 + 4},
        {6 * 16 + 8, 14 * 16 + 8, 30 * 16 + 8, 27 * 16 + 8},
        {33 * 16, 16 * 16 + 8, 46 * 16 + 4, 28 * 16},
    };
    static const uint8_t col[4][4] = {{0xFF, 0x20, 0x20, 0x80},
                                      {0x20, 0xFF, 0x40, 0x40},
                                      {0xF0, 0xF0, 0xF0, 0x60},
                                      {0x10, 0x30, 0xE0, 0x80}};
    rd__turn_all_overlay_set(turns, TA_W, TA_H);
    for (int i = 0; i < 4; i++) {
        RdScreenVtx v[2];
        memset(v, 0, sizeof(v));
        v[0].x = k[i][0];
        v[0].y = k[i][1];
        v[1].x = k[i][2];
        v[1].y = k[i][3];
        v[0].q = v[1].q = 1.0f;
        memcpy(v[0].rgba, col[i], 4);
        memcpy(v[1].rgba, col[i], 4);
        rd__overlay_draw(cl, fmt, frame, RD_PRIM_SPRITES, v, 2, 0, RD_BLEND_LERP_AS);
    }
    rd__turn_all_overlay_set(0, 0, 0);
    rhi_cmd_end_render_pass(cl);
}

/* the device's rule at a tie (s_rule): an opaque sprite from (1.5, 1.5) to
 * (3.5, 3.5) upright into an 8 x 8 target, read back: row 2 covers columns
 * 1 and 2 (the left edge's tie in, lx 1) or 2 and 3 (the right edge's, lx
 * 0), column 2 rows 1 and 2 or 2 and 3 (ly); anything else and the rule is
 * unknown (NULL measured) */
enum { TR_N = 8 };

static const char *taRule(RhiFormat fmt, uint8_t *buf, size_t bufSize)
{
    RhiTexture t = rhi_create_texture(&(RhiTextureDesc){
        TR_N, TR_N, 1, fmt, RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED | RHI_TEX_COPY_SRC,
        "rd turn all rule", 0});
    if (!t.id) {
        return "its rule's texture not made";
    }
    const char *why = NULL;
    RhiCommandList cl =
        rd__begin_own_frame(64u * 1024u) ? rhi_begin_commands() : (RhiCommandList){0};
    if (!cl.id) {
        why = "no command list";
    } else {
        RhiState s = RHI_STATE_UNDEFINED;
        rd__transition(cl, t, &s, RHI_STATE_RENDER_TARGET);
        RhiRenderPassDesc p;
        memset(&p, 0, sizeof(p));
        p.color[0].texture = t;
        p.color[0].load = RHI_LOAD_CLEAR; /* black */
        p.colorCount = 1;
        p.width = TR_N;
        p.height = TR_N;
        rhi_cmd_begin_render_pass(cl, &p);
        const RhiViewport vp = {0.0f, 0.0f, (float)TR_N, (float)TR_N, 0.0f, 1.0f};
        rhi_cmd_set_viewport(cl, &vp);
        const RhiRect all = {0, 0, TR_N, TR_N};
        rhi_cmd_set_scissor(cl, &all);
        RdScreenVtx v[2];
        memset(v, 0, sizeof(v));
        v[0].x = v[0].y = 1 * 16 + 8;
        v[1].x = v[1].y = 3 * 16 + 8;
        v[0].q = v[1].q = 1.0f;
        static const uint8_t white[4] = {0xFF, 0xFF, 0xFF, 0x80};
        memcpy(v[0].rgba, white, 4);
        memcpy(v[1].rgba, white, 4);
        rd__turn_all_overlay_set(0, 0, 0);
        rd__overlay_draw(cl, fmt, rd__frame_group(TR_N, TR_N, 0.5f, 0.5f), RD_PRIM_SPRITES, v, 2, 0,
                         RD_BLEND_LERP_AS);
        rhi_cmd_end_render_pass(cl);
        rd__transition(cl, t, &s, RHI_STATE_COPY_SRC);
        rhi_end_commands(cl);
        rhi_submit(cl);
        rhi_wait_idle();
        uint32_t pitch = 0;
        if (!rhi_readback_texture(t, RHI_ASPECT_COLOR, buf, bufSize, &pitch) || pitch < TR_N * 4u ||
            (size_t)pitch * TR_N > bufSize) {
            why = "its rule's readback failed";
        } else {
            /* covered: a colour channel past half (white over black) */
            uint32_t row = 0, col = 0;
            for (uint32_t i = 0; i < TR_N; i++) {
                const uint8_t *r = buf + 2u * pitch + i * 4u, *c = buf + (size_t)i * pitch + 8u;
                row |= (uint32_t)(r[0] > 0x80 || r[1] > 0x80 || r[2] > 0x80) << i;
                col |= (uint32_t)(c[0] > 0x80 || c[1] > 0x80 || c[2] > 0x80) << i;
            }
            s_rule.lx = row == 0x06u ? 1 : row == 0x0Cu ? 0 : -1;
            s_rule.ly = col == 0x06u ? 1 : col == 0x0Cu ? 0 : -1;
            if (s_rule.lx < 0 || s_rule.ly < 0) {
                why = "the device's edge rule at a tie not one side an axis";
            }
        }
    }
    rhi_wait_idle();
    rhi_destroy_texture(t);
    return why;
}

static const char *taCase(RhiTexture pat, RhiTexture pic, RhiTexture a, RhiTexture b, RhiFormat fmt,
                          uint32_t turns, int k, uint8_t *bufA, uint8_t *bufB, size_t bufSize,
                          RdTurnAllGate *g)
{
    const uint32_t tw = (turns & 1u) ? TA_H : TA_W, th = (turns & 1u) ? TA_W : TA_H;
    RhiCommandList cl =
        rd__begin_own_frame(256u * 1024u) ? rhi_begin_commands() : (RhiCommandList){0};
    if (!cl.id) {
        return "no command list";
    }
    const RhiRect box = k ? (RhiRect){5, 4, 23, 15} : (RhiRect){21, 9, 17, 13};
    const RhiRect sc = {22, 10, 15, 11};
    const int filter = k ? RD_FILTER_LINEAR : RD_FILTER_NEAREST;
    /* the sabotage: the one-pass overlay turned the wrong way */
    const uint32_t sab = rd__turn_all_env() == 2 ? (turns ^ 2u) : turns;
    RhiState picS = RHI_STATE_UNDEFINED, as = RHI_STATE_UNDEFINED, bs = RHI_STATE_UNDEFINED;
    rd__transition(cl, pic, &picS, RHI_STATE_RENDER_TARGET);
    rd__present_blit_turned(cl, pat, TA_PW, TA_PH, pic, fmt, TA_W, TA_H, &box, k ? NULL : &sc,
                            filter, k, 0u);
    taSprites(cl, pic, fmt, TA_W, TA_H, 0u);
    rd__prerotate_turn_pass(cl, pic, &picS, TA_W, TA_H, a, &as, fmt, turns);
    rd__transition(cl, b, &bs, RHI_STATE_RENDER_TARGET);
    rd__present_blit_turned(cl, pat, TA_PW, TA_PH, b, fmt, TA_W, TA_H, &box, k ? NULL : &sc, filter,
                            k, turns);
    taSprites(cl, b, fmt, tw, th, sab);
    rd__transition(cl, a, &as, RHI_STATE_COPY_SRC);
    rd__transition(cl, b, &bs, RHI_STATE_COPY_SRC);
    rhi_end_commands(cl);
    rhi_submit(cl);
    rhi_wait_idle();
    uint32_t pa = 0, pb = 0;
    if (!rhi_readback_texture(a, RHI_ASPECT_COLOR, bufA, bufSize, &pa) ||
        !rhi_readback_texture(b, RHI_ASPECT_COLOR, bufB, bufSize, &pb) || pa < tw * 4u ||
        pb < tw * 4u || (size_t)pa * th > bufSize || (size_t)pb * th > bufSize) {
        return "its readback failed";
    }
    rd__turn_all_gate(bufA, pa, bufB, pb, tw, th, g);
    return g->holds ? NULL : "the one pass outside the gate";
}

bool rd__turn_all_selftest(void)
{
    if (!rd__turn_all_asked() || !g_rd.hasDevice) {
        return false;
    }
    const RhiFormat swf = rhi_swapchain_format();
    const RhiFormat fmt = swf != RHI_FMT_UNKNOWN ? swf : RHI_FMT_RGBA8_UNORM;
    const uint32_t use = RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED | RHI_TEX_COPY_SRC;
    RhiTexture pat = rhi_create_texture(
        &(RhiTextureDesc){TA_PW, TA_PH, 1, RHI_FMT_RGBA8_UNORM, use, "rd turn all pattern", 0});
    RhiTexture pic =
        rhi_create_texture(&(RhiTextureDesc){TA_W, TA_H, 1, fmt, use, "rd turn all picture", 0});
    RhiTexture ta =
        rhi_create_texture(&(RhiTextureDesc){TA_H, TA_W, 1, fmt, use, "rd turn all pass (odd)", 0});
    RhiTexture tb =
        rhi_create_texture(&(RhiTextureDesc){TA_H, TA_W, 1, fmt, use, "rd turn all one (odd)", 0});
    RhiTexture ua = rhi_create_texture(
        &(RhiTextureDesc){TA_W, TA_H, 1, fmt, use, "rd turn all pass (half)", 0});
    RhiTexture ub =
        rhi_create_texture(&(RhiTextureDesc){TA_W, TA_H, 1, fmt, use, "rd turn all one (half)", 0});
    const size_t bufSize = (size_t)TA_W * TA_H * 4u + 4096u * TA_W;
    uint8_t *bufA = malloc(bufSize), *bufB = malloc(bufSize);
    const char *why = NULL;
    RdTurnAllGate g, worst;
    memset(&worst, 0, sizeof(worst));
    uint32_t cases = 0, failTurns = 0;
    if (!pat.id || !pic.id || !ta.id || !tb.id || !ua.id || !ub.id || !bufA || !bufB) {
        why = "its textures not made";
    } else {
        RhiCommandList cl =
            rd__begin_own_frame(64u * 1024u) ? rhi_begin_commands() : (RhiCommandList){0};
        if (!cl.id) {
            why = "no command list";
        } else {
            RhiState s = RHI_STATE_UNDEFINED;
            rd__transition(cl, pat, &s, RHI_STATE_RENDER_TARGET);
            for (uint32_t y = 0; y < TA_PH; y++) {
                for (uint32_t x = 0; x < TA_PW; x++) {
                    RhiRenderPassDesc p;
                    memset(&p, 0, sizeof(p));
                    p.color[0].texture = pat;
                    p.color[0].load = RHI_LOAD_CLEAR;
                    taPat(x, y, p.color[0].clear);
                    p.colorCount = 1;
                    p.width = TA_PW;
                    p.height = TA_PH;
                    p.area = (RhiRect){(int32_t)x, (int32_t)y, 1u, 1u};
                    rhi_cmd_begin_render_pass(cl, &p);
                    rhi_cmd_end_render_pass(cl);
                }
            }
            rd__transition(cl, pat, &s, RHI_STATE_SHADER_READ);
            rhi_end_commands(cl);
            rhi_submit(cl);
            rhi_wait_idle();
        }
        if (!why) {
            why = taRule(fmt, bufA, bufSize); /* the nudge's rule (rd__turn_all_frame) */
        }
        for (uint32_t turns = 1u; turns <= 3u && !why; turns++) {
            const RhiTexture a = (turns & 1u) ? ta : ua, b = (turns & 1u) ? tb : ub;
            for (int k = 0; k < 2 && !why; k++) {
                why = taCase(pat, pic, a, b, fmt, turns, k, bufA, bufB, bufSize, &g);
                if (g.differ > worst.differ || g.largest > worst.largest) {
                    worst = g;
                }
                failTurns = why ? turns : 0u;
                cases += why ? 0u : 1u;
            }
        }
    }
    rhi_wait_idle();
    const RhiTexture made[6] = {pat, pic, ta, tb, ua, ub};
    for (int i = 0; i < 6; i++) {
        if (made[i].id) {
            rhi_destroy_texture(made[i]);
        }
    }
    free(bufA);
    free(bufB);
    s_ta.test = why ? 0 : 1;
    s_ta.fmt = fmt;
    if (why && !failTurns) {
        snprintf(s_ta.words, sizeof(s_ta.words), "failed before its cases: %s", why);
        rd__log("present: turn all: off for the run (self-test %s): every turned present keeps "
                "the turn pass but where the turn fold takes it",
                s_ta.words);
    } else if (why) {
        snprintf(s_ta.words, sizeof(s_ta.words),
                 "failed at %u degrees: %s (%u of %u pixels differ, the largest by %u, %u wide%s)",
                 failTurns * 90u, why, g.differ, g.pixels, g.largest, g.wide,
                 g.block ? ", a 2 x 2 wide block" : "");
        rd__log("present: turn all: off for the run (self-test %s%s): every turned present keeps "
                "the turn pass but where the turn fold takes it",
                s_ta.words, rd__turn_all_env() == 2 ? "; ICO_RD_TURN_ALL=sabotage" : "");
    } else {
        snprintf(s_ta.words, sizeof(s_ta.words),
                 "passed: %u cases, at most %u of %u pixels differ, the largest by %u, %u wide",
                 cases, worst.differ, worst.pixels, worst.largest, worst.wide);
        rd__log("present: turn all: on (self-test %s: 90, 180 and 270 degrees, the box blit scaled "
                "linear mirrored and nearest with a scissor inset, overlay sprites at whole, "
                "quarter and half pixels; format %d; the device covers a tie at the %s and %s "
                "edge, the turned overlay moved 1/32 pixel where a turn would give it the other "
                "side)",
                s_ta.words, (int)fmt, s_rule.lx ? "left" : "right", s_rule.ly ? "top" : "bottom");
    }
    return why == NULL;
}
