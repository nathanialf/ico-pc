/* rd_reduce_float.c: the reduction's draw at one SCENE texel a DISPLAY texel
 * in float (rd_reduce_float.h says what and why).
 *
 *   rd__reduce_float_body       the body for a case and the vertex colours, pure
 *   rd__reduce_float_window     rd_present_scene.c: the reduction's sprite
 *   rd__reduce_float_cb         rd_pixel_plan.c: its DrawCB noted, the offset
 *                               written
 *   rd__reduce_float_turn       rd_pipeline.c rd__set_pipeline: the noted
 *                               draw's bind turned, inside the reduction's
 *                               window (rd_reduce_hw.c rd__reduce_hw_window:
 *                               doBlurSpriteDraw flushes the sprite's run
 *                               inside it)
 *   rd__reduce_float_selftest   the float bodies against sprite_ps on the
 *                               device (the file's end) */
#include "rd_reduce_float.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_check_record.h"    /* the self-test's verdict kept between starts */
#include "rd_reduce_hw.h"       /* rd__reduce_hw_key_ok, rd__reduce_hw_window */
#include "rd_replay.h"          /* rd__replay_bind_group */
#include "rd_sprite_straight.h" /* rd__sstr_case: the TEX and TEX_FADES cases */
#include "rd_start_checks.h"    /* rd__above1x_now */
#include "shaders_gen.h"        /* ico_find_shader */

#define RFL_MODS 3
static const int k_fs[RFL_MODS] = {RD_FS_RFL_TEX, RD_FS_RFL_FADES, RD_FS_RFL_COPY};
static const char *const k_mod[RFL_MODS] = {"reduce_float_tex_ps", "reduce_float_fades_ps",
                                            "reduce_float_copy_ps"};

static const char *const kWhy[RD_RFL_WHY_COUNT] = {
    [RD_RFL_WHY_NONE] = "drawn in float",
    [RD_RFL_WHY_OFF] = "off (ICO_RD_REDUCE_FLOAT=0, the bench's variant or the loss ladder)",
    [RD_RFL_WHY_NODUAL] = "a device or a key without dual-source blending (today's entry)",
    [RD_RFL_WHY_MODULE] = "its modules not made (not in the shader table)",
    [RD_RFL_WHY_TEST] = "its self-test has not passed",
    [RD_RFL_WHY_LINEAR] = ("read by linear (not one SCENE texel a DISPLAY texel at a whole "
                           "offset): the Load needs the nearest window"),
    [RD_RFL_WHY_KEY] = "not a key of the reduction's form (rd__reduce_hw_key_ok)",
    [RD_RFL_WHY_CASE] = "its DrawCB neither the TEX nor the TEX_FADES case",
    [RD_RFL_WHY_PIPE] = "its pipeline not made",
    [RD_RFL_WHY_BIND] = ("noted at its DrawCB and never bound with its key inside the "
                         "reduction's window"),
};

const char *rd__reduce_float_why_text(int why)
{
    return why >= 0 && why < RD_RFL_WHY_COUNT ? kWhy[why] : "?";
}

static struct {
    int env;   /* rd__reduce_float_env, read at init */
    long lost; /* ICO_LOSS_ROW */
    int test;  /* 0 not run, 1 passed, 2 failed or not run with a reason */
    char words[240];
    char stateSaid[400];
    /* the reduction's sprite: its window, its identity, the offset */
    bool win, near, ident;
    int32_t dx, dy;
    /* the draw noted at its DrawCB, waiting for its bind */
    bool pend;
    uint32_t replay;
    int8_t c;
    int fs;
    RdPipeKeyInt key;
    bool testing; /* the self-test's own arm: noted and turned whatever the state */
    bool saidWhy[RD_RFL_WHY_COUNT];
    bool saidBody[RFL_MODS];
    uint64_t taken, keptOff;
} s_rf = {.env = -1};

static int s_rfForce = -1; /* the bench's variant, kept apart from s_rf (init clears it) */

int rd__reduce_float_env(const char *env)
{
    const char *e = env ? env : getenv("ICO_RD_REDUCE_FLOAT"); /* the tests only: no config key */
    if (!e || !e[0]) {
        return -1;
    }
    if (strcmp(e, "sabotage") == 0) {
        return 2;
    }
    return e[0] == '0' ? 0 : 1;
}

int rd__reduce_float_body(int c, const uint8_t rgba0[4], const uint8_t rgba1[4])
{
    if (c == RD_SSTR_TEX_FADES) {
        return RD_FS_RFL_FADES;
    }
    if (c != RD_SSTR_TEX) {
        return -1;
    }
    for (int k = 0; k < 4; k++) {
        if (rgba0[k] != 0x80u || rgba1[k] != 0x80u) {
            return RD_FS_RFL_TEX;
        }
    }
    return RD_FS_RFL_COPY; /* MODULATE with TCC at the tint 0x80: the texel itself */
}

static bool wanted(void)
{
    if (s_rf.lost > 0) {
        return false;
    }
    if (s_rfForce >= 0) {
        return s_rfForce == 1;
    }
    return s_rf.env != 0;
}

static bool made(void)
{
    for (int i = 0; i < RFL_MODS; i++) {
        if (!g_rd.fs[k_fs[i]].id) {
            return false;
        }
    }
    return true;
}

bool rd__reduce_float_on(void)
{
    return !g_rd.noDual && made() && wanted() && (s_rf.test == 1 || s_rf.env == 2);
}

static void stateNote(void);

void rd__reduce_float_force(int v)
{
    s_rfForce = v < 0 ? -1 : (v ? 1 : 0);
    stateNote();
}

void rd__reduce_float_counts(uint64_t *taken, uint64_t *keptOff)
{
    if (taken) {
        *taken = s_rf.taken;
    }
    if (keptOff) {
        *keptOff = s_rf.keptOff;
    }
}

static void kept(int why)
{
    if (s_rf.testing || why <= RD_RFL_WHY_NONE || why >= RD_RFL_WHY_COUNT || s_rf.saidWhy[why]) {
        return;
    }
    s_rf.saidWhy[why] = true;
    rd__log("reduce float: the reduction's draw kept today's entry: %s, frame %u (reported once "
            "a reason)",
            kWhy[why], g_rd.replayCounter);
}

void rd__reduce_float_window(const RdScreenVtx v[2], bool near, int32_t dx, int32_t dy)
{
    if (s_rf.pend && !s_rf.testing) {
        kept(RD_RFL_WHY_BIND); /* the last one noted, never bound */
    }
    s_rf.pend = false;
    s_rf.win = true;
    s_rf.near = near;
    s_rf.dx = dx;
    s_rf.dy = dy;
    s_rf.ident =
        v != NULL && rd__reduce_float_body(RD_SSTR_TEX, v[0].rgba, v[1].rgba) == RD_FS_RFL_COPY;
}

void rd__reduce_float_window_end(void)
{
    s_rf.win = false;
}

void rd__reduce_float_cb(const RdPipeKeyInt *key, IcoDrawCB *cb)
{
    if (!s_rf.win || !key || !cb) {
        return; /* not the reduction's sprite */
    }
    s_rf.win = false; /* the sprite's one draw */
    /* the bench's off variant: the draws the form would have taken, counted */
    const bool off = !s_rf.testing && s_rfForce == 0 && s_rf.lost == 0;
    int why = RD_RFL_WHY_NONE;
    if (!s_rf.testing && !wanted() && !off) {
        why = RD_RFL_WHY_OFF;
    } else if (g_rd.noDual || key->gs.nodual != 0u) {
        why = RD_RFL_WHY_NODUAL;
    } else if (!made()) {
        why = RD_RFL_WHY_MODULE;
    } else if (!s_rf.near) {
        why = RD_RFL_WHY_LINEAR;
    } else if (g_rd.passSamples > 1 || !rd__reduce_hw_key_ok(key)) {
        why = RD_RFL_WHY_KEY;
    }
    const int c = why == RD_RFL_WHY_NONE ? rd__sstr_case(key->gs.nodual, cb) : -1;
    if (why == RD_RFL_WHY_NONE && c != RD_SSTR_TEX && c != RD_SSTR_TEX_FADES) {
        why = RD_RFL_WHY_CASE;
    }
    if (why == RD_RFL_WHY_NONE && !s_rf.testing && s_rf.test != 1 && s_rf.env != 2) {
        why = RD_RFL_WHY_TEST;
    }
    if (why != RD_RFL_WHY_NONE) {
        kept(why);
        return;
    }
    if (off) {
        s_rf.keptOff++; /* the form would have taken it: the bench's off variant keeps it */
        g_rdPerf.rowReplaced++;
        return;
    }
    s_rf.pend = true;
    s_rf.replay = g_rd.replayCounter;
    s_rf.c = (int8_t)c;
    s_rf.fs = c == RD_SSTR_TEX_FADES ? RD_FS_RFL_FADES
              : s_rf.ident           ? RD_FS_RFL_COPY
                                     : RD_FS_RFL_TEX;
    if (s_rf.env == 2) {
        s_rf.fs = RD_FS_RFL_COPY; /* the sabotage: the copy whatever the tint and the steps */
    }
    s_rf.key = *key;
    cb->param[0] = (float)s_rf.dx; /* reduce_float.hlsl's offset; no sprite entry reads param */
    cb->param[1] = (float)s_rf.dy;
}

static int modIndex(int fs)
{
    for (int i = 0; i < RFL_MODS; i++) {
        if (k_fs[i] == fs) {
            return i;
        }
    }
    return 0;
}

RhiPipeline rd__reduce_float_turn(RhiPipeline p, const RdPipeKeyInt *k)
{
    if (!s_rf.pend || !k || !p.id || memcmp(k, &s_rf.key, sizeof(*k)) != 0) {
        return p; /* not the noted reduction's bind */
    }
    if (!s_rf.testing && (!rd__reduce_hw_window() || s_rf.replay != g_rd.replayCounter)) {
        return p; /* outside the reduction's window: another draw of the same key */
    }
    s_rf.pend = false;
    RdPipeKeyInt u = *k;
    u.fs = (uint8_t)s_rf.fs;
    const RhiPipeline tp = rd__get_pipeline(&u);
    if (!tp.id) {
        kept(RD_RFL_WHY_PIPE);
        return p;
    }
    if (s_rf.testing) {
        return tp;
    }
    s_rf.taken++;
    if (s_rfForce == 1) {
        g_rdPerf.rowReplaced++; /* the bench's on row turned it */
    }
    const int m = modIndex(s_rf.fs);
    if (!s_rf.saidBody[m]) {
        s_rf.saidBody[m] = true;
        rd__log("reduce float: the reduction's draw by %s (case %d, Load at the pixel plus the "
                "whole offset (%d, %d)%s), frame %u (reported once a body)",
                k_mod[m], (int)s_rf.c, s_rf.dx, s_rf.dy,
                s_rf.env == 2 ? "; ICO_RD_REDUCE_FLOAT=sabotage: the copy for every draw" : "",
                g_rd.replayCounter);
    }
    return tp;
}

uint32_t rd__reduce_float_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n, uint32_t n0)
{
    if (g_rd.noDual || !made() || !wanted() || !rd__above1x_now() || s_rf.test == 2) {
        return n;
    }
    for (uint32_t i = 0; i < n0 && i < max; i++) {
        if (out[i].gs.nodual == 0u && rd__reduce_hw_key_ok(&out[i])) {
            for (int j = 0; j < RFL_MODS; j++) {
                RdPipeKeyInt t = out[i];
                t.fs = (uint8_t)k_fs[j];
                n = rd__add_pipe_key(out, max, n, &t);
            }
        }
    }
    return n;
}

const char *rd__reduce_float_fs_name(int fs)
{
    for (int i = 0; i < RFL_MODS; i++) {
        if (fs == k_fs[i]) {
            return k_mod[i];
        }
    }
    return NULL;
}

static void stateNote(void)
{
    char line[sizeof(s_rf.stateSaid)];
    const char *how = s_rf.lost > 0    ? "the loss ladder's rung for this start"
                      : s_rfForce == 0 ? "the bench's variant: off"
                      : s_rfForce == 1 ? "the bench's variant: on"
                      : s_rf.env == 0  ? "ICO_RD_REDUCE_FLOAT=0"
                      : s_rf.env == 1  ? "ICO_RD_REDUCE_FLOAT=1"
                      : s_rf.env == 2  ? "ICO_RD_REDUCE_FLOAT=sabotage"
                                       : "the build's default";
    if (!wanted()) {
        snprintf(line, sizeof(line), "off (%s)", how);
    } else if (!g_rd.hasDevice) {
        snprintf(line, sizeof(line), "off (%s): no device", how);
    } else if (g_rd.noDual) {
        snprintf(line, sizeof(line), "off (%s): the device blends without dual source", how);
    } else if (!made()) {
        snprintf(line, sizeof(line), "off (%s): its modules not in the shader table", how);
    } else if (s_rf.test == 1) {
        snprintf(line, sizeof(line), "on (%s; self-test %s)", how, s_rf.words);
    } else {
        snprintf(line, sizeof(line), "%s (%s; self-test %s)",
                 s_rf.env == 2 ? "on for the sabotage" : "off until its self-test passes", how,
                 s_rf.words[0] ? s_rf.words : "not run yet");
    }
    if (strcmp(line, s_rf.stateSaid) != 0) {
        snprintf(s_rf.stateSaid, sizeof(s_rf.stateSaid), "%s", line);
        rd__log("reduce float: the reduction's draw at one SCENE texel a pixel in float "
                "(reduce_float_tex_ps, reduce_float_fades_ps; the identity by "
                "reduce_float_copy_ps): %s",
                line);
    }
}

void rd__reduce_float_init(void)
{
    rd__reduce_float_shutdown(); /* a renderer made again without a shutdown */
    const int force = s_rfForce;
    memset(&s_rf, 0, sizeof(s_rf));
    s_rf.fs = -1;
    s_rfForce = force < 0 ? -1 : force;
    s_rf.env = rd__reduce_float_env(NULL);
    const char *row = getenv("ICO_LOSS_ROW");
    s_rf.lost = row != NULL ? strtol(row, NULL, 10) : 0;
    s_rf.lost = s_rf.lost > 0 ? s_rf.lost : 0;
    /* the dual-source build alone (rd_core.c sets g_rd.noDual from the same
       limit after this init: read the limit here) */
    if (g_rd.hasDevice && wanted() && rhi_limits()->dualSourceBlend) {
        for (int i = 0; i < RFL_MODS; i++) {
            if (ico_find_shader(k_mod[i])) {
                g_rd.fs[k_fs[i]] = rd__make_shader(k_mod[i]);
            }
        }
    }
    stateNote();
}

void rd__reduce_float_shutdown(void)
{
    for (int i = 0; i < RFL_MODS; i++) {
        if (g_rd.hasDevice && g_rd.fs[k_fs[i]].id) {
            rhi_destroy_shader(g_rd.fs[k_fs[i]]);
        }
        g_rd.fs[k_fs[i]] = (RhiShader){0};
    }
}

int rd__reduce_float_test_state(const char **words)
{
    if (words) {
        *words = s_rf.words[0] ? s_rf.words : "not run";
    }
    return s_rf.test;
}

/* ------------------------------------------------------------ the self-test
 * A ramp source (texel (x, y): R x + y, G 3x + 5y, B 255 - x - 7y, A 11x + y,
 * each mod 256: every value 0..255 on every channel along every row of 256
 * texels or more) of the target's size plus the offset, drawn over a random
 * destination by sprite_ps (the planner's key of the reduction's state, the
 * replay's nearest sampler in the window) and by the float bodies (the
 * window, the note and the turn as the replay takes them), read back and
 * compared byte for byte.  The sprite covers the target at one texel a
 * pixel: its UVs from the offset at the frame's origin, one texel a target
 * pixel.  Six bands of rows, each its vertex colour and DrawCB:
 *   0  TEX at the tint 0x80: the identity, reduce_float_copy_ps
 *   1  TEX at 95 8e 8b 80          2  TEX at 00 ff 01 fe (the edges)
 *   3  TEX_FADES at 0x80: two steps, the rounding 64, the second bars-only
 *   4  TEX_FADES at 64 b4 28 5a: four steps, the floor, the second and
 *      fourth bars-only, edge words (k 0x80 toward white, k 0 and k 1)
 *   5  TEX_FADES at ff ff ff ff: three steps, the rounding
 * the bars' rows inside each fades band (rows on both sides of each edge).
 * The cases: p4xl (3040 x 1440 at 3.725 x 3.214, exactly the target over
 * the 816 x 448 frame, the offset (1, 0)) and 2x
 * (1024 x 896 at 2, (1, 1)).  Sabotage: every band of the float arm by the
 * copy (the tinted and stepped bands must differ). */
#define RF_BANDS 6u

typedef struct RfCase {
    const char *name;
    uint32_t w, h;     /* the target's texels (the source's: plus the offset) */
    uint32_t gsW, gsH; /* the GS frame */
    float sx, sy;
    int32_t dx, dy;
} RfCase;

static const struct {
    uint8_t rgba[4];
    uint32_t meta; /* the fades fold's aux1.x, 0: the TEX case */
    uint32_t steps[4];
} kRfBand[RF_BANDS] = {
    {{0x80, 0x80, 0x80, 0x80}, 0u, {0, 0, 0, 0}},
    {{0x95, 0x8E, 0x8B, 0x80}, 0u, {0, 0, 0, 0}},
    {{0x00, 0xFF, 0x01, 0xFE}, 0u, {0, 0, 0, 0}},
    {{0x80, 0x80, 0x80, 0x80},
     2u | 8u | (1u << 5),
     {0x3CC83Cu | (0x50u << 24), 0x8C1EDCu | (0x33u << 24), 0, 0}},
    {{0x64, 0xB4, 0x28, 0x5A},
     4u | (1u << 5) | (1u << 7),
     {0xFFFFFFu | (0x80u << 24), 0x000000u | (0x00u << 24), 0x10F0A0u | (0x01u << 24),
      0xE0602Au | (0x6Au << 24)}},
    {{0xFF, 0xFF, 0xFF, 0xFF},
     3u | 8u,
     {0x000000u | (0x7Fu << 24), 0x7F80FFu | (0x21u << 24), 0xFF0000u | (0x80u << 24), 0}},
};

static uint8_t rfLevel(uint32_t i, uint32_t seed)
{
    uint32_t x = i * 2654435761u + seed * 0x9E3779B9u + 0x2545F491u;
    x ^= x >> 15;
    x *= 2246822519u;
    x ^= x >> 13;
    return (uint8_t)(x >> 24);
}

static void rfRamp(uint32_t x, uint32_t y, uint8_t o[4])
{
    o[0] = (uint8_t)(x + y);
    o[1] = (uint8_t)(3u * x + 5u * y);
    o[2] = (uint8_t)(255u - x - 7u * y);
    o[3] = (uint8_t)(11u * x + y);
}

/* band b's DrawCB for the planner's pass dp (ssCb's form: the TEX case's
   flags, an RGBA32 texel, the fades fold's words) */
static void rfCb(IcoDrawCB *cb, uint32_t b, const RdDrawPass *dp, const RfCase *c)
{
    memset(cb, 0, sizeof(*cb));
    cb->mode[0] = dp->flags | (uint32_t)ICO_DF_TEXTURED | (uint32_t)ICO_DF_TCC_RGBA;
    cb->mode[1] = (uint32_t)ICO_TEXFMT_RGBA32 << 8;
    cb->mode[2] = dp->modeZ;
    cb->mode[3] = dp->aref;
    cb->blend[0] = rd__alpha_register(RD_BLEND_LERP_AS);
    cb->blend[1] = dp->fix;
    cb->blend[2] = 1u; /* COLCLAMP */
    const uint32_t sw = c->w + (uint32_t)c->dx, sh = c->h + (uint32_t)c->dy;
    cb->tex[0] = (float)sw;
    cb->tex[1] = (float)sh;
    cb->tex[2] = 1.0f / (float)sw;
    cb->tex[3] = 1.0f / (float)sh;
    cb->scale[0] = c->sx;
    cb->scale[1] = c->sy;
    if (kRfBand[b].meta) {
        const uint32_t y0 = c->h * b / RF_BANDS + (uint32_t)c->dy;
        const uint32_t y1 = c->h * (b + 1u) / RF_BANDS + (uint32_t)c->dy;
        cb->mode[0] |= (uint32_t)ICO_DF_FOLD;
        for (int k = 0; k < 4; k++) {
            cb->aux0[k] = kRfBand[b].steps[k];
        }
        cb->aux1[0] = kRfBand[b].meta;
        cb->aux1[1] = 0x90A0B0C0u;
        cb->aux1[2] = (y0 + 3u) | ((y1 - 3u) << 16);
    }
}

/* band b's six corners over the case's frame (rd_reduce_hw.c rhVerts' form,
   the band's colour).  The frame's pixel X has its centre at GS ox + X / sx
   (gs_px_to_ndc: the GS's pixel centres on its whole coordinates), so a UV
   from u0 at the corner, one texel a target pixel, is u0 + X there: u0 the
   offset plus half a texel puts every pixel's sample on the centre of
   source texel X + dx (at u0 = dx itself every sample lies on a texel's
   edge, which nearest may round either way) */
static void rfVerts(const RfCase *c, uint32_t b, IcoSpriteVertex v[6])
{
    const uint32_t ox = 2048u - (c->gsW >> 1), oy = 2048u - (c->gsH >> 1);
    const uint16_t x0 = (uint16_t)(16u * ox), y0 = (uint16_t)(16u * oy);
    const uint16_t x1 = (uint16_t)(16u * (ox + c->gsW)), y1 = (uint16_t)(16u * (oy + c->gsH));
    const float u0 = (float)c->dx + 0.5f, v0 = (float)c->dy + 0.5f;
    const float u1 = (float)c->gsW * c->sx + u0;
    const float v1 = (float)c->gsH * c->sy + v0;
    const uint16_t px[6] = {x0, x1, x0, x1, x1, x0};
    const uint16_t py[6] = {y0, y0, y1, y0, y1, y1};
    const float pu[6] = {u0, u1, u0, u1, u1, u0};
    const float pv[6] = {v0, v0, v1, v0, v1, v1};
    for (int i = 0; i < 6; i++) {
        memset(&v[i], 0, sizeof(v[i]));
        v[i].x = px[i];
        v[i].y = py[i];
        memcpy(v[i].rgba, kRfBand[b].rgba, 4);
        v[i].u = pu[i];
        v[i].v = pv[i];
    }
}

/* the reduction's state as the screen planner sees it (rd_reduce_hw.c
   rhPasses' form): its one dual-source pass */
static int rfPasses(RdDrawPass out[2])
{
    RdStateBlock s;
    rd__reset_state_block(&s);
    s.ds.texEnabled = 1;
    s.ds.texFn = RD_TEXFN_MODULATE;
    s.ds.tcc = RD_TCC_RGBA;
    s.ds.abe = 0;
    s.ds.colorMask = 0xF;
    s.ds.test = rd_test_from_gs(RD_TEST_Z_ALWAYS);
    s.ds.test.ztst = RD_ZTST_ALWAYS;
    s.ds.zwrite = RD_ZWRITE_OFF;
    return rd__plan_screen_draw(&s, RD_PRIM_TRIANGLES, RD_SPACE_FULLFRAME, RHI_FMT_RGBA8_UNORM,
                                RHI_FMT_UNKNOWN, out);
}

typedef struct RfOut {
    const char *why;
    int bad;
    uint32_t badCase;
    uint8_t got[4], want[4];
    uint64_t texels;
    uint32_t drawn[RFL_MODS];
} RfOut;

static void rfArm(RhiCommandList cl, const RfCase *c, uint32_t arm, const RdDrawPass *dp,
                  RhiBuffer vb, RdUniform frame, RhiBindGroup g, bool sabotage, RfOut *o)
{
    for (uint32_t b = 0; !o->why && b < RF_BANDS; b++) {
        const uint32_t y0 = c->h * b / RF_BANDS, y1 = c->h * (b + 1u) / RF_BANDS;
        const RhiRect band = {0, (int32_t)y0, c->w, y1 - y0};
        rhi_cmd_set_scissor(cl, &band);
        rhi_cmd_set_vertex_buffer(cl, 0, vb, (uint64_t)(6u * b * sizeof(IcoSpriteVertex)));
        IcoDrawCB cb;
        rfCb(&cb, b, dp, c);
        const int cs = rd__sstr_case(dp->key.gs.nodual, &cb);
        if (cs != (kRfBand[b].meta ? RD_SSTR_TEX_FADES : RD_SSTR_TEX)) {
            o->why = "a band's DrawCB not its case"; /* the test's own premise */
            break;
        }
        const RhiPipeline pg = rd__get_pipeline(&dp->key);
        if (!pg.id) {
            o->why = "its pipelines missing";
            break;
        }
        if (arm == 1u) {
            /* the window, the note and the turn as the replay takes them */
            RdScreenVtx sv[2];
            memset(sv, 0, sizeof(sv));
            memcpy(sv[0].rgba, kRfBand[b].rgba, 4);
            memcpy(sv[1].rgba, kRfBand[b].rgba, 4);
            s_rf.testing = true;
            rd__reduce_float_window(sv, true, c->dx, c->dy);
            rd__reduce_float_cb(&dp->key, &cb);
            if (s_rf.pend && sabotage) {
                s_rf.fs = RD_FS_RFL_COPY;
            }
            const int fs = s_rf.fs;
            if (!s_rf.pend) {
                o->why = "the band's draw not noted";
            } else {
                o->drawn[modIndex(fs)]++;
            }
        }
        if (!o->why) {
            rd__set_pipeline(cl, pg, &dp->key);
            if (arm == 1u && s_rf.pend) {
                o->why = "the float body's bind not taken";
            }
            rd__bind_uniform(cl, 0, frame);
            rd__bind_uniform(cl, 1, rd__draw_group(&cb));
            rhi_cmd_set_bind_group(cl, 2, g);
            rhi_cmd_draw(cl, 6, 0, 1);
        }
        s_rf.testing = s_rf.pend = s_rf.win = false;
    }
}

static void rfRun(const RfCase *c, uint32_t ci, bool sabotage, RfOut *o)
{
    const RhiFormat fmt = RHI_FMT_RGBA8_UNORM;
    const uint32_t usage = RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED | RHI_TEX_COPY_SRC |
                           RHI_TEX_COPY_DST | rd__dst_target_usage(fmt, NULL);
    const uint32_t sw = c->w + (uint32_t)c->dx, sh = c->h + (uint32_t)c->dy;
    const uint32_t a = rhi_limits()->copyRowPitchAlign ? rhi_limits()->copyRowPitchAlign : 1u;
    const uint32_t pitch = (c->w * 4u + a - 1u) / a * a;
    const uint32_t sPitch = (sw * 4u + a - 1u) / a * a;
    const uint64_t bytes = ((uint64_t)pitch * c->h + 4095u) & ~(uint64_t)4095u;
    RhiTexture src = rhi_create_texture(&(RhiTextureDesc){
        sw, sh, 1, fmt, RHI_TEX_SAMPLED | RHI_TEX_COPY_DST, "rd reduce float test source", 0});
    RhiTexture dst[2];
    for (int k = 0; k < 2; k++) {
        dst[k] = rhi_create_texture(
            &(RhiTextureDesc){c->w, c->h, 1, fmt, usage, "rd reduce float test", 0});
    }
    RhiBuffer up = rhi_create_buffer(&(RhiBufferDesc){
        bytes + (uint64_t)sPitch * sh, RHI_BUF_COPY_SRC, RHI_MEM_UPLOAD, "rd reduce float test"});
    RhiBuffer vb =
        rhi_create_buffer(&(RhiBufferDesc){RF_BANDS * 6u * sizeof(IcoSpriteVertex), RHI_BUF_VERTEX,
                                           RHI_MEM_UPLOAD, "rd reduce float test corners"});
    uint8_t *m = up.id ? (uint8_t *)rhi_map_buffer(up) : NULL;
    IcoSpriteVertex *vm = vb.id ? (IcoSpriteVertex *)rhi_map_buffer(vb) : NULL;
    const size_t backSize = (size_t)(c->w * 4u + 1024u) * c->h + 4096u;
    uint8_t *back[2] = {(uint8_t *)malloc(backSize), (uint8_t *)malloc(backSize)};
    RdDrawPass dp[2];
    const int np = rfPasses(dp);
    if (!src.id || !dst[0].id || !dst[1].id || !m || !vm || !back[0] || !back[1]) {
        o->why = "no memory for its textures";
    } else if (np != 1 || dp[0].key.gs.nodual != 0u || !rd__reduce_hw_key_ok(&dp[0].key)) {
        o->why = "the planner's pass not one dual-source key of the reduction's form";
    }
    if (!o->why) {
        for (uint32_t b = 0; b < RF_BANDS; b++) {
            rfVerts(c, b, vm + 6u * b);
        }
        rhi_unmap_buffer(vb);
        vm = NULL;
        for (uint32_t y = 0; y < c->h; y++) {
            for (uint32_t x = 0; x < c->w * 4u; x++) {
                m[(size_t)y * pitch + x] = rfLevel(y * c->w * 4u + x, 5u + ci);
            }
        }
        for (uint32_t y = 0; y < sh; y++) {
            for (uint32_t x = 0; x < sw; x++) {
                rfRamp(x, y, m + bytes + (size_t)y * sPitch + x * 4u);
            }
        }
        rhi_unmap_buffer(up);
        m = NULL;
        RhiCommandList cl =
            rd__begin_own_frame(64u * 1024u) ? rhi_begin_commands() : (RhiCommandList){0};
        if (!cl.id) {
            o->why = "no command list";
        } else {
            rd__upload_textures(cl);
            RhiState ss = RHI_STATE_UNDEFINED, ds[2] = {RHI_STATE_UNDEFINED, RHI_STATE_UNDEFINED};
            rd__transition(cl, src, &ss, RHI_STATE_COPY_DST);
            rhi_cmd_copy_buffer_to_texture(cl, up, bytes, sPitch, src, 0, (RhiRect){0, 0, sw, sh});
            rd__transition(cl, src, &ss, RHI_STATE_SHADER_READ);
            const RdUniform frame = rd__frame_group_ex(
                c->gsW, c->gsH, (float)(2048u - (c->gsW >> 1)), (float)(2048u - (c->gsH >> 1)),
                1.0f / 16777216.0f, 1.0f, c->sx, c->sy);
            const RhiViewport vp = {0.0f, 0.0f, (float)c->w, (float)c->h, 0.0f, 1.0f};
            RhiBinding bd[3];
            memset(bd, 0, sizeof(bd));
            bd[0].slot = 1;
            bd[0].type = RHI_BIND_SAMPLED_TEXTURE;
            bd[0].texture = src;
            bd[0].aspect = RHI_ASPECT_COLOR;
            bd[1].slot = 1;
            bd[1].type = RHI_BIND_SAMPLER;
            /* the replay's sampler in the nearest window (rd__reduce_nearest_filter) */
            bd[1].sampler =
                rd__sampler(RD_FILTER_NEAREST, RD_FILTER_NEAREST, RD_WRAP_CLAMP, RD_WRAP_CLAMP);
            bd[2].slot = 2;
            bd[2].type = RHI_BIND_SAMPLED_TEXTURE;
            bd[2].texture = g_rd.dummy;
            bd[2].aspect = RHI_ASPECT_COLOR;
            const RhiBindGroup g = rd__replay_bind_group(g_rd.layoutTex, bd, 3);
            if (!g.id || !frame.group.id) {
                o->why = "no bind group";
            }
            for (uint32_t k = 0; k < 2u; k++) {
                rd__transition(cl, dst[k], &ds[k], RHI_STATE_COPY_DST);
                rhi_cmd_copy_buffer_to_texture(cl, up, 0, pitch, dst[k], 0,
                                               (RhiRect){0, 0, c->w, c->h});
                rd__transition(cl, dst[k], &ds[k], RHI_STATE_RENDER_TARGET);
                RhiRenderPassDesc p;
                memset(&p, 0, sizeof(p));
                p.color[0].texture = dst[k];
                p.color[0].load = RHI_LOAD_LOAD; /* the random destination */
                p.color[0].store = RHI_STORE_STORE;
                p.colorCount = 1;
                p.width = c->w;
                p.height = c->h;
                rhi_cmd_begin_render_pass(cl, &p);
                rhi_cmd_set_viewport(cl, &vp);
                rfArm(cl, c, k, &dp[0], vb, frame, g, sabotage, o);
                rhi_cmd_end_render_pass(cl);
                rd__transition(cl, dst[k], &ds[k], RHI_STATE_COPY_SRC);
            }
            rhi_end_commands(cl);
            rhi_submit(cl);
            rhi_wait_idle();
        }
        uint32_t rp[2] = {0, 0};
        for (int k = 0; k < 2 && !o->why; k++) {
            if (!rhi_readback_texture(dst[k], RHI_ASPECT_COLOR, back[k], backSize, &rp[k]) ||
                rp[k] < c->w * 4u || (size_t)rp[k] * c->h > backSize) {
                o->why = "its readback failed";
            }
        }
        for (uint32_t i = 0; !o->why && i < c->w * c->h && o->bad < 0; i++) {
            const uint32_t x = i % c->w, y = i / c->w;
            const uint8_t *w0 = back[0] + (size_t)y * rp[0] + x * 4u;
            const uint8_t *g1 = back[1] + (size_t)y * rp[1] + x * 4u;
            if (memcmp(w0, g1, 4) != 0) {
                o->bad = (int)i;
                o->badCase = ci;
                memcpy(o->want, w0, 4);
                memcpy(o->got, g1, 4);
            }
        }
        if (!o->why) {
            o->texels += (uint64_t)c->w * c->h;
        }
    }
    if (m) {
        rhi_unmap_buffer(up);
    }
    if (vm) {
        rhi_unmap_buffer(vb);
    }
    rhi_wait_idle();
    if (src.id) {
        rhi_destroy_texture(src);
    }
    for (int k = 0; k < 2; k++) {
        if (dst[k].id) {
            rhi_destroy_texture(dst[k]);
        }
    }
    if (up.id) {
        rhi_destroy_buffer(up);
    }
    if (vb.id) {
        rhi_destroy_buffer(vb);
    }
    free(back[0]);
    free(back[1]);
}

bool rd__reduce_float_selftest(void)
{
    s_rf.test = 0;
    s_rf.words[0] = '\0';
    if (!g_rd.inited || !g_rd.hasDevice || g_rd.noDual || !made() || !wanted()) {
        stateNote();
        return true; /* not asked here: nothing to check */
    }
    s_rf.test = 2;
    /* the record (rd_check_record.h): fixed cases, so the blend's form alone */
    const char *ckIn = g_rd.noDual ? "two-pass blend" : "dual-source blend";
    const int ckRec = rd__ckr_front("reduce float", ckIn, s_rf.words, sizeof(s_rf.words), NULL, 0);
    if (ckRec != RD_CKR_RUN) {
        s_rf.test = ckRec == RD_CKR_PASSED ? 1 : 2;
        stateNote();
        return s_rf.test == 1;
    }
    static const RfCase cases[2] = {
        /* the scales the target's texels over the frame's GS pixels exactly: the
           frame fills the target, so the UV's span is the target's texels */
        {"p4xl", 3040, 1440, 816, 448, 3040.0f / 816.0f, 1440.0f / 448.0f, 1, 0},
        {"2x", 1024, 896, 512, 448, 2.0f, 2.0f, 1, 1},
    };
    const bool sabotage = s_rf.env == 2;
    RfOut o;
    memset(&o, 0, sizeof(o));
    o.bad = -1;
    for (uint32_t i = 0; i < 2u && !o.why && o.bad < 0; i++) {
        o.badCase = i;
        rfRun(&cases[i], i, sabotage, &o);
    }
    const RfCase *c = &cases[o.badCase];
    if (!o.why && o.bad < 0) {
        s_rf.test = 1;
        snprintf(s_rf.words, sizeof(s_rf.words),
                 "passed: %llu texels the same at 3040x1440 and 2x, six bands each (%u by "
                 "reduce_float_tex_ps, %u by reduce_float_fades_ps, %u by reduce_float_copy_ps)",
                 (unsigned long long)o.texels, o.drawn[0], o.drawn[1], o.drawn[2]);
        rd__log("reduce float: self-test: %llu texels the same as sprite_ps at the Pixel 4 XL's "
                "3040x1440 (offset (1, 0)) and 2x (offset (1, 1)), a ramp of every value on every "
                "channel under three tints and three fades fold forms: the same bytes",
                (unsigned long long)o.texels);
    } else if (o.why) {
        snprintf(s_rf.words, sizeof(s_rf.words), "not run: %s, case %s", o.why, c->name);
        rd__log("reduce float: self-test not run (%s, case %s): today's entry draws the "
                "reduction",
                o.why, c->name);
    } else {
        const uint32_t x = (uint32_t)o.bad % c->w, y = (uint32_t)o.bad / c->w;
        snprintf(s_rf.words, sizeof(s_rf.words), "failed at texel (%u, %u) of case %s", x, y,
                 c->name);
        rd__log("reduce float: self-test failed at texel (%u, %u) of case %s (%ux%u, band %u): "
                "the float body's %02X%02X%02X%02X, sprite_ps's %02X%02X%02X%02X%s: today's entry "
                "draws the reduction",
                x, y, c->name, c->w, c->h, y * RF_BANDS / c->h, o.got[0], o.got[1], o.got[2],
                o.got[3], o.want[0], o.want[1], o.want[2], o.want[3],
                sabotage ? " (ICO_RD_REDUCE_FLOAT=sabotage: the copy for every band, its draws "
                           "taken all the same)"
                         : "");
    }
    if (s_rf.test == 1 || strncmp(s_rf.words, "failed", 6) == 0) {
        rd__ckr_keep("reduce float", ckIn, s_rf.test == 1, "-");
    }
    stateNote();
    return s_rf.test == 1;
}
