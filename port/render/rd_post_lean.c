/* rd_post_lean.c: the glow's paste and the motion blur by lean entries over
 * the inside their straight-line entries draw (rd_post_lean.h says what,
 * why and how exact; port/shaders/post_lean.hlsl).
 *
 *   rd__post_lean_why   the gate, pure
 *   rd__post_lean_pick  rd_glow_straight.c, rd_fx_straight.c: the inside's
 *                       pipeline swapped for the lean entry's
 *   rd__post_lean_selftest  the spec entry whole against the split with the
 *                       lean entry inside, byte for byte on the device
 *                       (the file's end)
 *
 * The modules are made by the self-test (nothing of them exists on the
 * device before it) into g_rd.fs[RD_FS_PL_PASTE], g_rd.fs[RD_FS_PL_MBLUR],
 * entries past the name table's count (rd_internal.h RD_FS_SLOTS). */
#include "rd_post_lean.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_fx_box.h"        /* rd__fx_box_rest: the rects beside the inside */
#include "rd_fx_straight.h"   /* rd__fx_straight_inside, _view, _why */
#include "rd_glow_straight.h" /* rd__glow_straight_why */
#include "rd_mblur_spec.h"
#include "rd_paste_spec.h"
#include "rd_replay.h"
#include "rd_start_checks.h" /* rd__checks_quiet: another unit's check replaying */
#include "shader_consts.h"
#include "shaders_gen.h"

static const char *const kWhy[RD_PL_WHY_COUNT] = {
    [RD_PL_WHY_NONE] = "its inside drawn by its lean entry",
    [RD_PL_WHY_OFF] = ("off (ICO_RD_POST_LEAN=0, a release's default, the bench's variant or the "
                       "loss ladder)"),
    [RD_PL_WHY_TEST] = "its self-test has not passed",
    [RD_PL_WHY_STRAIGHT] = "the straight-line entry's own gate refused it",
    [RD_PL_WHY_COLOR] = "RGBAQ not 128 128 128 128",
    [RD_PL_WHY_FIX] = "FIX not the case's (the paste's 128, the motion blur's at most 128)",
    [RD_PL_WHY_FBA] = "the paste's FBA on",
    [RD_PL_WHY_PIPE] = "its pipeline not made",
};

static const char *const kName[RD_PL_COUNT] = {RD_PL_PASTE_NAME, RD_PL_MBLUR_NAME};
static const char *const kTag[RD_PL_COUNT] = {"paste", "mblur"};
static const char *const kWhat[RD_PL_COUNT] = {"the glow's paste", "the motion blur"};
static const char *const kStraight[RD_PL_COUNT] = {"fx_paste_straight_ps", "fx_straight_mblur_ps"};
static const char *const kSpec[RD_PL_COUNT] = {"fx_paste_ps", "fx_mblur_ps"};

const char *rd__post_lean_why_text(int why)
{
    return why >= 0 && why < RD_PL_WHY_COUNT ? kWhy[why] : "?";
}

const char *rd__post_lean_entry_name(int e)
{
    return e >= 0 && e < RD_PL_COUNT ? kName[e] : "?";
}

int rd__post_lean_fs(int e)
{
    return e == RD_PL_PASTE ? RD_FS_PL_PASTE : RD_FS_PL_MBLUR;
}

const char *rd__post_lean_fs_name(int fs)
{
    return fs == RD_FS_PL_PASTE ? RD_PL_PASTE_NAME : fs == RD_FS_PL_MBLUR ? RD_PL_MBLUR_NAME : NULL;
}

int rd__post_lean_entry_of(int fs)
{
    return fs == RD_FS_GLS_PASTE ? RD_PL_PASTE : fs == RD_FS_FX_STRAIGHT_MBLUR ? RD_PL_MBLUR : -1;
}

typedef struct PlEntry {
    int test; /* 0 not run, 1 passed, 2 failed or not run with a reason */
    char words[200];
    uint64_t taken, seen, inTexels;
    int lastWhy;
    bool said[RD_PL_WHY_COUNT], firstSaid;
} PlEntry;

static struct {
    int env;
    long lost;
    PlEntry e[RD_PL_COUNT];
    char stateSaid[700];
} s_pl = {.env = -1};

static struct {
    uint64_t taken, seen, inTexels, why[RD_PL_WHY_COUNT];
} s_blk[RD_PL_COUNT];

static int s_force[RD_PL_COUNT] = {-1, -1};

int rd__post_lean_env(const char *env)
{
    const char *e = env ? env : getenv("ICO_RD_POST_LEAN"); /* the tests only: no config key */
    if (!e || !e[0]) {
        return -1;
    }
    if (strcmp(e, "sabotage") == 0) {
        return 2;
    }
    return e[0] == '0' ? 0 : 1;
}

static bool wanted(int e)
{
    if (s_pl.lost > 0) {
        return false;
    }
    if (s_force[e] >= 0) {
        return s_force[e] == 1;
    }
    return s_pl.env >= 1 || (s_pl.env < 0 && RD_POST_LEAN_DEFAULT);
}

static void stateNote(void);

void rd__post_lean_force(int e, int v)
{
    if (e < 0 || e >= RD_PL_COUNT) {
        return;
    }
    s_force[e] = v < 0 ? -1 : (v ? 1 : 0);
    stateNote();
}

bool rd__post_lean_on(int e)
{
    return e >= 0 && e < RD_PL_COUNT && g_rd.fs[rd__post_lean_fs(e)].id && wanted(e) &&
           s_pl.e[e].test == 1;
}

int rd__post_lean_test_state(int e, const char **words)
{
    if (e < 0 || e >= RD_PL_COUNT) {
        return 0;
    }
    if (words) {
        *words = s_pl.e[e].words[0] ? s_pl.e[e].words : "not run";
    }
    return s_pl.e[e].test;
}

/* ------------------------------------------------------------- pure parts */

int rd__post_lean_why(int e, const IcoDrawCB *cb)
{
    if (e == RD_PL_PASTE) {
        if (rd__glow_straight_why(RD_GLS_PASTE, cb) != RD_GLS_WHY_NONE) {
            return RD_PL_WHY_STRAIGHT;
        }
    } else if (e == RD_PL_MBLUR) {
        if (rd__fx_straight_why(RD_FXS_MBLUR, cb) != RD_FXS_WHY_NONE) {
            return RD_PL_WHY_STRAIGHT;
        }
    } else {
        return RD_PL_WHY_STRAIGHT;
    }
    /* MODULATE by 128 the identity (post_lean.hlsl); the motion blur's
       alpha 128 needs A 128 too */
    for (int k = 0; k < 4; k++) {
        if (cb->col[k] != 128u) {
            return RD_PL_WHY_COLOR;
        }
    }
    if (e == RD_PL_PASTE) {
        if (cb->blend[1] != 128u) {
            return RD_PL_WHY_FIX; /* the premultiplied add by FIX 128: the identity */
        }
        if ((cb->mode[0] & (uint32_t)RD_FXF_FBA) != 0u) {
            return RD_PL_WHY_FBA;
        }
        return RD_PL_WHY_NONE;
    }
    /* the lerp by FIX / 128 stays between Cd and Cs: COLCLAMP never acts */
    return cb->blend[1] <= 128u ? RD_PL_WHY_NONE : RD_PL_WHY_FIX;
}

/* --------------------------------------------------------- the inside's pick */

static RdPipeKeyInt twin(int e, const RdPipeKeyInt *k)
{
    RdPipeKeyInt t = *k;
    t.fs = (uint8_t)rd__post_lean_fs(e);
    return t;
}

uint32_t rd__post_lean_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n, uint32_t n0)
{
    for (uint32_t i = 0; i < n0 && i < max; i++) {
        const int e = rd__post_lean_entry_of(out[i].fs);
        if (e == RD_PL_PASTE && out[i].gs.blend == RD_BLEND_COUNT) {
            continue; /* the blur's steps by the paste's module (rd_glow_straight.c) */
        }
        if (e >= 0 && rd__post_lean_on(e)) {
            const RdPipeKeyInt t = twin(e, &out[i]);
            n = rd__add_pipe_key(out, max, n, &t);
        }
    }
    return n;
}

static void blkAdd(uint64_t *v, uint64_t n)
{
    __atomic_fetch_add(v, n, __ATOMIC_RELAXED);
}

bool rd__post_lean_pick(int e, const IcoDrawCB *cb, uint64_t insideTexels, RdPipeKeyInt *kb,
                        RhiPipeline *pb)
{
    if (e < 0 || e >= RD_PL_COUNT || !cb || !kb || !pb) {
        return false;
    }
    PlEntry *x = &s_pl.e[e];
    /* another unit's start-up check replaying: its draws are not play's
       (rd_start_checks.h rd__checks_quiet): nothing counted or said */
    const bool quiet = rd__checks_quiet(RD_CHECK_POST_LEAN);
    if (!quiet) {
        x->seen++;
        blkAdd(&s_blk[e].seen, 1);
    }
    int why = RD_PL_WHY_NONE;
    if (!wanted(e)) {
        why = RD_PL_WHY_OFF;
    } else if (!g_rd.fs[rd__post_lean_fs(e)].id || x->test != 1) {
        why = RD_PL_WHY_TEST;
    } else {
        why = rd__post_lean_why(e, cb);
    }
    RdPipeKeyInt kl;
    RhiPipeline pl = {0};
    if (why == RD_PL_WHY_NONE) {
        kl = twin(e, kb);
        pl = rd__get_pipeline(&kl);
        why = pl.id ? RD_PL_WHY_NONE : RD_PL_WHY_PIPE;
    }
    if (why != RD_PL_WHY_NONE) {
        if (quiet) {
            return false;
        }
        x->lastWhy = why;
        blkAdd(&s_blk[e].why[why], 1);
        if (why != RD_PL_WHY_OFF && !x->said[why]) {
            x->said[why] = true;
            rd__log("post lean: %s's inside kept by %s: %s (frame %u, flags 0x%X, RGBAQ %u %u %u "
                    "%u, FIX %u; reported once for this reason)",
                    kWhat[e], kStraight[e], kWhy[why], g_rd.replayCounter, cb->mode[0], cb->col[0],
                    cb->col[1], cb->col[2], cb->col[3], cb->blend[1]);
        }
        return false;
    }
    *kb = kl;
    *pb = pl;
    if (quiet) {
        return true;
    }
    x->taken++;
    x->inTexels += insideTexels;
    blkAdd(&s_blk[e].taken, 1);
    blkAdd(&s_blk[e].inTexels, insideTexels);
    if (!x->firstSaid) {
        x->firstSaid = true;
        rd__log("post lean: %s's inside drawn by %s in place of %s (%llu texels), frame %u "
                "(flags 0x%X, RGBAQ 128 128 128 128, FIX %u; reported once)",
                kWhat[e], kName[e], kStraight[e], (unsigned long long)insideTexels,
                g_rd.replayCounter, cb->mode[0], cb->blend[1]);
    }
    return true;
}

/* ------------------------------------------------------------ state, lines */

static void stateNote(void)
{
    char line[sizeof(s_pl.stateSaid)];
    size_t at = 0;
    line[0] = '\0';
    for (int e = 0; e < RD_PL_COUNT; e++) {
        const PlEntry *x = &s_pl.e[e];
        const char *how = s_pl.lost > 0          ? "the loss ladder: off for this start"
                          : s_force[e] == 0      ? "the bench's variant: off"
                          : s_force[e] == 1      ? "the bench's variant: on"
                          : s_pl.env == 0        ? "ICO_RD_POST_LEAN=0"
                          : s_pl.env == 1        ? "ICO_RD_POST_LEAN=1"
                          : s_pl.env == 2        ? "ICO_RD_POST_LEAN=sabotage"
                          : RD_POST_LEAN_DEFAULT ? "the build's default, on in a release"
                                                 : "a release's default: off";
        const char *state = !wanted(e)            ? "off"
                            : rd__post_lean_on(e) ? "on"
                            : x->test == 2        ? "off, its self-test refused"
                            : !g_rd.hasDevice     ? "off, no device"
                                                  : "held until its self-test passes";
        const int m =
            snprintf(line + at, sizeof(line) - at, "%s%s %s (%s; self-test %s)", e ? "; " : "",
                     kTag[e], state, how, x->words[0] ? x->words : "not run yet");
        if (m < 0 || (size_t)m >= sizeof(line) - at) {
            break;
        }
        at += (size_t)m;
    }
    if (strcmp(line, s_pl.stateSaid) != 0) {
        snprintf(s_pl.stateSaid, sizeof(s_pl.stateSaid), "%s", line);
        rd__log("post lean: the glow's paste and the motion blur with their straight-line "
                "entries' inside by lean entries (fx_paste_lean_ps, fx_mblur_lean_ps: RGBAQ 128, "
                "the GS bilinear and the blend's lerp in exact floats): %s",
                line);
    }
}

void rd__post_lean_init(void)
{
    rd__post_lean_shutdown(); /* a renderer made again without a shutdown */
    memset(&s_pl, 0, sizeof(s_pl));
    memset(s_blk, 0, sizeof(s_blk));
    s_pl.env = rd__post_lean_env(NULL);
    const char *row = getenv("ICO_LOSS_ROW");
    s_pl.lost = row != NULL ? strtol(row, NULL, 10) : 0;
    s_pl.lost = s_pl.lost > 0 ? s_pl.lost : 0;
    /* nothing made here: the modules are made by the self-test */
    stateNote();
}

void rd__post_lean_shutdown(void)
{
    for (int e = 0; e < RD_PL_COUNT; e++) {
        const int fs = rd__post_lean_fs(e);
        if (g_rd.fs[fs].id && g_rd.hasDevice) {
            rhi_destroy_shader(g_rd.fs[fs]);
        }
        g_rd.fs[fs] = (RhiShader){0};
    }
}

void rd__post_lean_text(int e, char *out, size_t size)
{
    const int k = e >= 0 && e < RD_PL_COUNT ? e : 0;
    const PlEntry *x = &s_pl.e[k];
    snprintf(out, size, "post lean %s %s (self-test %s): %llu of %llu lean, %llu texels by %s%s%s",
             kTag[k], rd__post_lean_on(k) ? "on" : "off", x->words[0] ? x->words : "not run",
             (unsigned long long)x->taken, (unsigned long long)x->seen,
             (unsigned long long)x->inTexels, kName[k], x->taken < x->seen ? "; last kept: " : "",
             x->taken < x->seen ? kWhy[x->lastWhy] : "");
}

void rd__post_lean_line(void)
{
    char text[1024];
    size_t at = 0;
    text[0] = '\0';
    for (int e = 0; e < RD_PL_COUNT; e++) {
        const uint64_t taken = __atomic_exchange_n(&s_blk[e].taken, 0, __ATOMIC_RELAXED);
        const uint64_t seen = __atomic_exchange_n(&s_blk[e].seen, 0, __ATOMIC_RELAXED);
        const uint64_t inT = __atomic_exchange_n(&s_blk[e].inTexels, 0, __ATOMIC_RELAXED);
        uint64_t w[RD_PL_WHY_COUNT];
        for (int i = 0; i < RD_PL_WHY_COUNT; i++) {
            w[i] = __atomic_exchange_n(&s_blk[e].why[i], 0, __ATOMIC_RELAXED);
        }
        if (seen == 0) {
            continue;
        }
        char why[400] = "";
        size_t wa = 0;
        for (int i = 1; i < RD_PL_WHY_COUNT; i++) {
            if (!w[i]) {
                continue;
            }
            const int m = snprintf(why + wa, sizeof(why) - wa, "%s%llu %s", wa ? ", " : " (",
                                   (unsigned long long)w[i], kWhy[i]);
            if (m < 0 || (size_t)m >= sizeof(why) - wa) {
                break;
            }
            wa += (size_t)m;
        }
        const int m = snprintf(
            text + at, sizeof(text) - at,
            "%s%s: %llu of %llu insides by %s (%llu texels), %llu kept by %s%s%s", at ? "; " : "",
            kWhat[e], (unsigned long long)taken, (unsigned long long)seen, kName[e],
            (unsigned long long)inT, (unsigned long long)(seen > taken ? seen - taken : 0u),
            kStraight[e], why, wa ? ")" : "");
        if (m < 0 || (size_t)m >= sizeof(text) - at) {
            break;
        }
        at += (size_t)m;
    }
    if (at) {
        fprintf(stderr, "window: post lean: %s\n", text);
    }
}

/* ------------------------------------------------------------ the self-test
 * Per entry, the sprite drawn three times into one random RGBA8 destination
 * re-filled before each arm (arm 0 the spec entry whole, arm 1 the split:
 * the lean entry over the straight-line entry's inside, the spec entry
 * beside it, by the FrameCB this process saw made; arm 2 the spec entry
 * whole again), read back and compared byte for byte: arm 0 against arm 2,
 * arm 1 against arm 0; the inside must hold texels.  Three bands, each a
 * DrawCB form the gate admits (RGBAQ 128 128 128 128 in all):
 *   paste  0 the phone's (FIX 128, CLAMP both), 1 REPEAT, the rect a third
 *          of a texel on, 2 CLAMP_S, U a fifth of a texel on; the source at
 *          scale 1, a quarter of the frame each way (WORK3 magnified)
 *   mblur  0 the phone's (FIX 36, REPEAT), 1 FIX 128 with CLAMP both, 2 FIX
 *          24 with PABE and FBA; DISPLAY's form (the frame's width, half its
 *          rows, stretched), the snapshot a random picture
 * The cases: p4xl (3.75 x 3.214, a GS frame of 204 x 112), 2x (96 x 56) and
 * crop (p4xl's under Full pixel's crop, 9 texels a side: the FrameCB of the
 * lists' passes, vpo.z 9 and the exact viewport; the third render review's
 * L3: the phone's play is cropped, the other two cases are not).
 * Sabotage (ICO_RD_POST_LEAN=sabotage): the split's inside drawn with U one
 * source texel on (uvRect.x + 16), which both entries read. */
#define PL_BANDS 3u
#define PL_CASES 3u

typedef struct PlCase {
    const char *name;
    uint32_t gw, gh;
    float tx, ty;
    uint32_t crop; /* Full pixel's texels left out a side (RdTargetRec.ox), 0 none */
} PlCase;

static const PlCase kCases[PL_CASES] = {
    {"p4xl", 204, 112, 3.75f, 3.214f, 0},
    {"2x", 96, 56, 2.0f, 2.0f, 0},
    {"crop", 204, 112, 3.75f, 3.214f, 9},
};

static uint8_t plLevel(uint32_t i, uint32_t seed)
{
    uint32_t x = i * 2654435761u + seed * 0x9E3779B9u + 0x6A09E667u;
    x ^= x >> 15;
    x *= 2246822519u;
    x ^= x >> 13;
    return (uint8_t)(x >> 24);
}

static uint32_t pow2At(uint32_t v)
{
    uint32_t t = 1u;
    while (t < v && t < 4096u) {
        t <<= 1u;
    }
    return t;
}

static void srcSize(int e, const PlCase *c, uint32_t w, uint32_t h, uint32_t *sw, uint32_t *sh)
{
    if (e == RD_PL_PASTE) {
        *sw = c->gw / 4u;
        *sh = c->gh / 4u;
    } else {
        *sw = w - 2u;
        *sh = h;
    }
}

static void plCb(int e, IcoDrawCB *cb, uint32_t b, const PlCase *c, uint32_t w, uint32_t h,
                 bool sabotage)
{
    const uint32_t bi = b < PL_BANDS ? b : 0u;
    uint32_t sw, sh;
    srcSize(e, c, w, h, &sw, &sh);
    memset(cb, 0, sizeof(*cb));
    const int32_t ox = (int32_t)(2048u - (c->gw >> 1)), oy = (int32_t)(2048u - (c->gh >> 1));
    for (int k = 0; k < 4; k++) {
        cb->col[k] = 128u;
    }
    cb->param[0] = (float)(16 * ox - 4);
    cb->param[1] = (float)(16 * oy - 4);
    cb->param[2] = (float)(16 * ox - 4 + 16 * (int32_t)c->gw);
    cb->param[3] = (float)(16 * oy - 4 + 16 * (int32_t)c->gh);
    cb->blend[2] = 1u;
    if (e == RD_PL_PASTE) {
        static const uint32_t kMore[PL_BANDS] = {RD_FXF_CLAMP_S | RD_FXF_CLAMP_T, 0u,
                                                 RD_FXF_CLAMP_S};
        static const int32_t kDu[PL_BANDS] = {0, 5, 3};
        cb->mode[0] = RD_FXF_TEXTURED | RD_FXF_OUT_PREMUL | RD_FXF_TCC | RD_FXF_LINEAR | kMore[bi];
        cb->blend[0] = RD_GLS_PASTE_REG;
        cb->blend[1] = 128u;
        cb->uvRect[0] = (float)(8 + kDu[bi]);
        cb->uvRect[1] = 8.0f;
        cb->uvRect[2] = (float)(16 * (int32_t)sw - 8 - kDu[bi]);
        cb->uvRect[3] = (float)(16 * (int32_t)sh - 8);
        cb->tex[0] = (float)pow2At(sw);
        cb->tex[1] = (float)pow2At(sh);
        cb->scale[0] = 1.0f;
        cb->scale[1] = 1.0f;
    } else {
        static const uint32_t kMore[PL_BANDS] = {0u, RD_FXF_CLAMP_S | RD_FXF_CLAMP_T,
                                                 RD_FXF_PABE | RD_FXF_FBA};
        static const uint32_t kFix[PL_BANDS] = {36u, 128u, 24u};
        cb->mode[0] = RD_FXS_MBLUR_FLAGS | kMore[bi];
        cb->mode[1] = RD_FXS_MBLUR_TEXA; /* RGB24 under TEXA mode 0 */
        cb->blend[0] = RD_FXS_MBLUR_REG;
        cb->blend[1] = kFix[bi];
        cb->uvRect[0] = 4.0f;
        cb->uvRect[1] = 4.0f;
        cb->uvRect[2] = 4.0f + 16.0f * (float)c->gw;
        cb->uvRect[3] = 4.0f + 16.0f * (float)(c->gh / 2u);
        cb->tex[0] = (float)pow2At(c->gw);
        cb->tex[1] = 512.0f;
        cb->scale[0] = (float)sw / (float)c->gw;
        cb->scale[1] = (float)sh / (float)(c->gh / 2u);
    }
    if (sabotage && b == 0u) {
        cb->uvRect[0] += 16.0f; /* U one source texel on: the picture moves */
    }
    cb->tex[2] = (float)sw;
    cb->tex[3] = (float)sh;
    rd__replay_blur_aux1(cb);
}

/* the spec entry's start-up key (its own unit's): the reference */
static RdPipeKeyInt refKey(int e)
{
    return e == RD_PL_PASTE ? rd__paste_spec_key() : rd__mblur_spec_key();
}

static RhiBinding texBinding(uint32_t slot, RhiTexture t)
{
    RhiBinding b;
    memset(&b, 0, sizeof(b));
    b.slot = slot;
    b.type = RHI_BIND_SAMPLED_TEXTURE;
    b.texture = t;
    b.aspect = RHI_ASPECT_COLOR;
    return b;
}

static RhiRect clipTo(RhiRect a, RhiRect b)
{
    const int32_t x0 = a.x > b.x ? a.x : b.x, y0 = a.y > b.y ? a.y : b.y;
    const int32_t ax1 = a.x + (int32_t)a.w, bx1 = b.x + (int32_t)b.w;
    const int32_t ay1 = a.y + (int32_t)a.h, by1 = b.y + (int32_t)b.h;
    const int32_t x1 = ax1 < bx1 ? ax1 : bx1, y1 = ay1 < by1 ? ay1 : by1;
    if (x1 <= x0 || y1 <= y0) {
        return (RhiRect){0, 0, 0, 0};
    }
    return (RhiRect){x0, y0, (uint32_t)(x1 - x0), (uint32_t)(y1 - y0)};
}

typedef struct PlOut {
    const char *why; /* not run */
    int bad;         /* the first texel apart, -1 none */
    int badArm;      /* 1 the split, 2 the reference again */
    uint8_t got[4], want[4];
} PlOut;

/* the split of one band: the spec entry (pr, kr) beside the inside, the lean
   entry (ps, ks) over it, each under its scissor */
static void splitBand(RhiCommandList cl, RhiPipeline pr, const RdPipeKeyInt *kr, RhiPipeline ps,
                      const RdPipeKeyInt *ks, RdUniform frame, RdUniform du, RdUniform duIn,
                      RhiBindGroup g, RhiRect band, RhiRect in)
{
    RhiRect rest[4];
    const uint32_t nRest = rd__fx_box_rest(band, in, rest);
    rd__set_pipeline(cl, pr, kr);
    rd__bind_uniform(cl, 0, frame);
    rd__bind_uniform(cl, 1, du);
    rhi_cmd_set_bind_group(cl, 2, g);
    for (uint32_t k = 0; k < nRest; k++) {
        if (rest[k].w && rest[k].h) {
            rhi_cmd_set_scissor(cl, &rest[k]);
            rhi_cmd_draw(cl, 3, 0, 1);
        }
    }
    rd__set_pipeline(cl, ps, ks);
    rd__bind_uniform(cl, 0, frame);
    rd__bind_uniform(cl, 1, duIn);
    rhi_cmd_set_bind_group(cl, 2, g);
    rhi_cmd_set_scissor(cl, &in);
    rhi_cmd_draw(cl, 3, 0, 1);
}

/* one case of entry e, its three arms; false with o->why when it could not run */
static bool plRun(int e, const PlCase *c, bool sabotage, PlOut *o, uint64_t *texels,
                  uint64_t *inside)
{
    const RhiFormat fmt = RHI_FMT_RGBA8_UNORM;
    const uint32_t usage = RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED | RHI_TEX_COPY_SRC |
                           RHI_TEX_COPY_DST | rd__dst_target_usage(fmt, NULL);
    /* Full pixel: the texture holds the frame's width less the crop a side */
    const uint32_t w = (uint32_t)((float)c->gw * c->tx + 0.5f) - 2u * c->crop;
    const uint32_t h = (uint32_t)((float)c->gh * c->ty + 0.5f);
    uint32_t sw, sh;
    srcSize(e, c, w, h, &sw, &sh);
    RdTargetRec crop; /* the cropped target frameGroupOf reads */
    memset(&crop, 0, sizeof(crop));
    crop.w = c->gw;
    crop.h = c->gh;
    crop.tw = w;
    crop.th = h;
    crop.sx = c->tx;
    crop.sy = c->ty;
    crop.ox = (float)c->crop;
    const uint32_t a = rhi_limits()->copyRowPitchAlign ? rhi_limits()->copyRowPitchAlign : 1u;
    const uint32_t dPitch = (w * 4u + a - 1u) / a * a, sPitch = (sw * 4u + a - 1u) / a * a;
    const uint64_t dBytes = (uint64_t)dPitch * h, sBytes = (uint64_t)sPitch * sh;
    RhiTexture src =
        rhi_create_texture(&(RhiTextureDesc){sw, sh, 1, fmt, usage, "rd post lean source", 0});
    RhiTexture snap =
        rhi_create_texture(&(RhiTextureDesc){w, h, 1, fmt, usage, "rd post lean snapshot", 0});
    RhiTexture dst =
        rhi_create_texture(&(RhiTextureDesc){w, h, 1, fmt, usage, "rd post lean test", 0});
    RhiBuffer up = rhi_create_buffer(
        &(RhiBufferDesc){dBytes + sBytes, RHI_BUF_COPY_SRC, RHI_MEM_UPLOAD, "rd post lean"});
    uint8_t *m = up.id ? (uint8_t *)rhi_map_buffer(up) : NULL;
    const size_t backSize = (size_t)(w * 4u + 1024u) * h + 4096u;
    uint8_t *back[3] = {malloc(backSize), malloc(backSize), malloc(backSize)};
    uint32_t pitch[3] = {0, 0, 0};
    const RdPipeKeyInt kr = refKey(e), ks = twin(e, &kr);
    const RhiPipeline pr = rd__get_pipeline(&kr), ps = rd__get_pipeline(&ks);
    o->why = NULL;
    if (!src.id || !snap.id || !dst.id || !m || !back[0] || !back[1] || !back[2]) {
        o->why = "no memory for its textures";
    } else if (!pr.id || !ps.id) {
        o->why = "its pipelines missing";
    } else {
        for (uint32_t y = 0; y < h; y++) {
            for (uint32_t x = 0; x < w * 4u; x++) {
                m[(size_t)y * dPitch + x] = plLevel(y * w * 4u + x, 61u + (uint32_t)e);
            }
        }
        for (uint32_t y = 0; y < sh; y++) {
            for (uint32_t x = 0; x < sw * 4u; x++) {
                m[dBytes + (size_t)y * sPitch + x] = plLevel(y * sw * 4u + x, 71u + (uint32_t)e);
            }
        }
        rhi_unmap_buffer(up);
        m = NULL;
    }
    RhiState ss = RHI_STATE_UNDEFINED, cs = RHI_STATE_UNDEFINED, ds = RHI_STATE_UNDEFINED;
    const int32_t ox = (int32_t)(2048u - (c->gw >> 1)), oy = (int32_t)(2048u - (c->gh >> 1));
    for (uint32_t arm = 0; !o->why && arm < 3u; arm++) {
        RhiCommandList cl =
            rd__begin_own_frame(64u * 1024u) ? rhi_begin_commands() : (RhiCommandList){0};
        if (!cl.id) {
            o->why = "no command list";
            break;
        }
        rd__upload_textures(cl);
        if (arm == 0u) {
            rd__transition(cl, src, &ss, RHI_STATE_COPY_DST);
            rhi_cmd_copy_buffer_to_texture(cl, up, dBytes, sPitch, src, 0, (RhiRect){0, 0, sw, sh});
            rd__transition(cl, src, &ss, RHI_STATE_SHADER_READ);
            rd__transition(cl, snap, &cs, RHI_STATE_COPY_DST);
            rhi_cmd_copy_buffer_to_texture(cl, up, 0, dPitch, snap, 0, (RhiRect){0, 0, w, h});
            rd__transition(cl, snap, &cs, RHI_STATE_SHADER_READ);
        }
        const RdUniform frame =
            c->crop
                ? rd__replay_frame_of_target(&crop, (float)ox, (float)oy, 1.0f / 16777216.0f, true)
                : rd__frame_group_ex(c->gw, c->gh, (float)ox, (float)oy, 1.0f / 16777216.0f, 1.0f,
                                     c->tx, c->ty);
        RdFxsView view; /* the FrameCB just made, as the replay finds it */
        memset(&view, 0, sizeof(view));
        if (!rd__fx_straight_view(frame, &view)) {
            o->why = "its frame constants not seen made";
        }
        const RhiViewport vp = c->crop ? rd__replay_exact_viewport(w, h)
                                       : (RhiViewport){0.0f, 0.0f, (float)w, (float)h, 0.0f, 1.0f};
        RhiBinding bd[3];
        bd[0] = texBinding(1, src);
        memset(&bd[1], 0, sizeof(bd[1]));
        bd[1].slot = 1;
        bd[1].type = RHI_BIND_SAMPLER;
        bd[1].sampler =
            rd__sampler(RD_FILTER_NEAREST, RD_FILTER_NEAREST, RD_WRAP_CLAMP, RD_WRAP_CLAMP);
        bd[2] = texBinding(2, snap); /* the motion blur's snapshot (the paste reads none) */
        const RhiBindGroup g = rd__replay_bind_group(g_rd.layoutTex, bd, 3);
        if (!g.id || !frame.group.id) {
            o->why = "no bind group";
        }
        rd__transition(cl, dst, &ds, RHI_STATE_COPY_DST);
        rhi_cmd_copy_buffer_to_texture(cl, up, 0, dPitch, dst, 0, (RhiRect){0, 0, w, h});
        rd__transition(cl, dst, &ds, RHI_STATE_RENDER_TARGET);
        RhiRenderPassDesc p;
        memset(&p, 0, sizeof(p));
        p.color[0].texture = dst;
        p.color[0].load = RHI_LOAD_LOAD; /* the random destination */
        p.color[0].store = RHI_STORE_STORE;
        p.colorCount = 1;
        p.width = w;
        p.height = h;
        rhi_cmd_begin_render_pass(cl, &p);
        rhi_cmd_set_viewport(cl, &vp);
        for (uint32_t b = 0; !o->why && b < PL_BANDS; b++) {
            const uint32_t y0 = h * b / PL_BANDS, y1 = h * (b + 1u) / PL_BANDS;
            const RhiRect band = {0, (int32_t)y0, w, y1 - y0};
            IcoDrawCB cb;
            plCb(e, &cb, b, c, w, h, false);
            if (rd__post_lean_why(e, &cb) != RD_PL_WHY_NONE) {
                o->why = "a band refused by the gate";
                break;
            }
            const RdUniform du = rd__draw_group(&cb);
            if (arm != 1u) {
                rd__set_pipeline(cl, pr, &kr);
                rd__bind_uniform(cl, 0, frame);
                rd__bind_uniform(cl, 1, du);
                rhi_cmd_set_bind_group(cl, 2, g);
                rhi_cmd_set_scissor(cl, &band);
                rhi_cmd_draw(cl, 3, 0, 1);
                continue;
            }
            /* the straight-line entry's inside (rd_glow_straight.c reads the
               paste's by the aura's form: the same GS bilinear) */
            RhiRect in = {0, 0, 0, 0};
            if (!rd__fx_straight_inside(e == RD_PL_PASTE ? RD_FXS_AURA : RD_FXS_MBLUR, &cb, &view,
                                        w, h, &in) ||
                !(in = clipTo(in, band)).w) {
                o->why = "no inside in a band";
                break;
            }
            *inside += (uint64_t)in.w * in.h;
            IcoDrawCB cbIn;
            plCb(e, &cbIn, b, c, w, h, sabotage);
            const RdUniform duIn = sabotage ? rd__draw_group(&cbIn) : du;
            splitBand(cl, pr, &kr, ps, &ks, frame, du, duIn, g, band, in);
        }
        rhi_cmd_end_render_pass(cl);
        rd__transition(cl, dst, &ds, RHI_STATE_COPY_SRC);
        rhi_end_commands(cl);
        rhi_submit(cl);
        rhi_wait_idle();
        if (!o->why &&
            (!rhi_readback_texture(dst, RHI_ASPECT_COLOR, back[arm], backSize, &pitch[arm]) ||
             pitch[arm] < w * 4u || (size_t)pitch[arm] * h > backSize)) {
            o->why = "its readback failed";
        }
    }
    /* arm 0 against arm 2 first (a reference that does not give its own
       bytes twice is no verdict), then the split against arm 0 */
    for (uint32_t k = 2u; !o->why && k >= 1u && o->bad < 0; k--) {
        for (uint32_t i = 0; i < w * h; i++) {
            const uint32_t x = i % w, y = i / w;
            const uint8_t *r0 = back[0] + (size_t)y * pitch[0] + x * 4u;
            const uint8_t *rk = back[k] + (size_t)y * pitch[k] + x * 4u;
            if (memcmp(r0, rk, 4) != 0) {
                o->bad = (int)i;
                o->badArm = (int)k;
                memcpy(o->want, r0, 4);
                memcpy(o->got, rk, 4);
                break;
            }
        }
    }
    if (!o->why) {
        *texels += (uint64_t)w * h;
    }
    if (m) {
        rhi_unmap_buffer(up);
    }
    rhi_wait_idle();
    if (src.id) {
        rhi_destroy_texture(src);
    }
    if (snap.id) {
        rhi_destroy_texture(snap);
    }
    if (dst.id) {
        rhi_destroy_texture(dst);
    }
    if (up.id) {
        rhi_destroy_buffer(up);
    }
    for (int k = 0; k < 3; k++) {
        free(back[k]);
    }
    return o->why == NULL;
}

/* entry e's self-test; its words and state set */
static void selftestOne(int e)
{
    PlEntry *x = &s_pl.e[e];
    x->test = 0;
    x->words[0] = '\0';
    if (!wanted(e)) {
        return; /* not asked here: nothing made, nothing to check */
    }
    const bool refOn = e == RD_PL_PASTE ? rd__paste_spec_on() : rd__mblur_spec_on();
    if (!refOn) {
        x->test = 2;
        snprintf(x->words, sizeof(x->words), "not run: %s not in force", kSpec[e]);
        return;
    }
    const int fs = rd__post_lean_fs(e);
    /* its module made here, in its own check: nothing of it existed on the
       device before */
    if (!g_rd.fs[fs].id && ico_find_shader(kName[e])) {
        g_rd.fs[fs] = rd__make_shader(kName[e]);
    }
    if (!g_rd.fs[fs].id) {
        x->test = 2;
        snprintf(x->words, sizeof(x->words), "not run: no %s module in the shader table", kName[e]);
        return;
    }
    x->test = 2;
    const bool sabotage = s_pl.env == 2;
    uint64_t texels = 0, inside = 0;
    PlOut o;
    memset(&o, 0, sizeof(o));
    o.bad = -1;
    uint32_t at = 0;
    for (uint32_t i = 0; i < PL_CASES && !o.why && o.bad < 0; i++) {
        at = i;
        (void)plRun(e, &kCases[i], sabotage, &o, &texels, &inside);
    }
    if (!o.why && o.bad < 0 && inside == 0) {
        o.why = "no texel inside: the path did not run";
    }
    /* no brackets in the words: the tests read them up to the next ')' */
    if (!o.why && o.bad < 0) {
        x->test = 1;
        snprintf(
            x->words, sizeof(x->words),
            "passed: %llu texels the same, %llu of them by %s, at 3.75x3.214, 2x and 3.75x3.214 "
            "cropped 9 a side, three "
            "forms each",
            (unsigned long long)texels, (unsigned long long)inside, kName[e]);
    } else if (o.why) {
        snprintf(x->words, sizeof(x->words), "not run: %s, case %s", o.why, kCases[at].name);
    } else {
        snprintf(x->words, sizeof(x->words),
                 "failed at texel %d of case %s, %s: %02X%02X%02X%02X for %02X%02X%02X%02X%s",
                 o.bad, kCases[at].name,
                 o.badArm == 2 ? "the replaced entry not steady" : "the split apart", o.got[0],
                 o.got[1], o.got[2], o.got[3], o.want[0], o.want[1], o.want[2], o.want[3],
                 sabotage ? ", ICO_RD_POST_LEAN=sabotage" : "");
    }
    rd__log("post lean: self-test of %s against %s whole: %s", kName[e], kSpec[e], x->words);
}

bool rd__post_lean_selftest(void)
{
    bool ok = true;
    if (g_rd.inited && g_rd.hasDevice && s_pl.lost == 0) {
        for (int e = 0; e < RD_PL_COUNT; e++) {
            selftestOne(e);
            ok = ok && s_pl.e[e].test != 2;
        }
    }
    stateNote();
    return ok;
}
