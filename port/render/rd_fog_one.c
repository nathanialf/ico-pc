/* rd_fog_one.c: the crack fill in the fog's own pass, fog_crack_ps
 * (rd_fog_one.h says what and why; docs/port/RENDER_PERF.md, "The fog in
 * one pass").  The tile-based order's in-place read, the other part, is in
 * rd_fog_path.c.
 *
 *   rd__fog_fill_gate     the gate, pure: the switch, the modules, the
 *                         self-test, the fog's depth path
 *   rd__fog_fill_take     rd_replay.c doFog: the fill drawn first in the
 *                         fog's pass where every condition holds, counted
 *   rd__fog_fill_selftest the two orders compared byte for byte on the
 *                         device (the file's end)
 *
 * The modules are made here (rd__fog_fill_init, from rd__lamps_init) into
 * g_rd.fs[RD_FS_FOG_CRACK] and g_rd.fsNoDual[RD_FS_FOG_CRACK], an entry
 * past the name table's count (rd_internal.h RD_FS_SLOTS), on every backend
 * whose shader table holds them. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_fastps.h" /* RD_NODUAL_FAST */
#include "rd_check_kept.h"
#include "rd_fog_one.h"
#include "rd_nodiscard.h" /* RD_NODUAL_NODISCARD */
#include "rd_replay.h"
#include "shader_consts.h"
#include "shaders_gen.h"
#include "rd_rc_words.h" /* RD_RC_DEFAULT_WORDS */

static const char *const kWhy[RD_FOG_FILL_WHY_COUNT] = {
    [RD_FOG_FILL_WHY_NONE] = "the crack fill drawn first in the fog's pass",
    [RD_FOG_FILL_WHY_OFF] = "off (ICO_RD_FOG_FILL=0, the build's RD_FOG_FILL_DEFAULT 0, the "
                            "bench's variant or the loss ladder)",
    [RD_FOG_FILL_WHY_MODULE] = "no fog_crack_ps module (or its two-pass twin) in the shader table",
    [RD_FOG_FILL_WHY_TEST] = "its self-test has not passed",
    [RD_FOG_FILL_WHY_PATH] =
        "the fog reads the depth by the local read, in the MSAA epoch, through "
        "the buffer path or from another target",
    [RD_FOG_FILL_WHY_FILL] = "no crack fill armed by this fog (1x, Original, the fill off or "
                             "skipped)",
    [RD_FOG_FILL_WHY_SWAP] = "the fill's swap not allowed here (its self-test, an MSAA epoch, the "
                             "upscaler's split, the exact blend) or not taken",
    [RD_FOG_FILL_WHY_PIPE] = "a pipeline missing (fog_crack_ps's or the fill's)",
};

const char *rd__fog_fill_why_text(int why)
{
    return why >= 0 && why < RD_FOG_FILL_WHY_COUNT ? kWhy[why] : "?";
}

static struct {
    int env;    /* rd__fog_fill_env, read at init */
    long lost;  /* ICO_LOSS_ROW: the lost starts in a row before this one */
    int test;   /* 0 not run, 1 passed, 2 failed or not run with a reason, 3 not
                  applicable (the fog's depth on another path: rd_fog_one.h) */
    bool basic; /* the case without a draw after the fog passed (the bench's row) */
    char words[320];
    int testing;     /* the self-test's replays: 1 the take refused, 2 forced, 0 none */
    uint32_t replay; /* g_rd.replayCounter of rTaken, rSeen */
    uint32_t rTaken, rSeen;
    uint64_t taken, seen;  /* since rd_init */
    uint64_t keyFallbacks; /* a pass drawn by fog_lut_ps after the fill (its twin's pipeline) */
    int lastWhy;
    bool said[RD_FOG_FILL_WHY_COUNT], firstSaid;
    char stateSaid[640];
} s_ff = {.env = -1};

/* the 10 s block's counts (__atomic: the render thread adds, the window's
 * line takes) */
static struct {
    uint64_t taken, seen, why[RD_FOG_FILL_WHY_COUNT];
} s_blk;

/* the bench's variant (rd__fog_fill_force): -1 none, 0, 1; kept apart from
 * s_ff, which each renderer's init clears */
static int s_ffForce = -1;

int rd__fog_fill_env(const char *env)
{
    const char *e = env ? env : getenv("ICO_RD_FOG_FILL"); /* the tests only: no config key */
    if (!e || !e[0]) {
        return -1;
    }
    if (strcmp(e, "sabotage") == 0) {
        return 2;
    }
    if (strcmp(e, "bench") == 0) {
        return 3;
    }
    return e[0] == '0' ? 0 : 1;
}

/* asked for: not after a lost start (the loss ladder), the bench's
 * variant, the switch, else the build's default */
static bool wanted(void)
{
    if (s_ff.lost > 0) {
        return false;
    }
    if (s_ffForce >= 0) {
        return s_ffForce == 1;
    }
    return s_ff.env >= 1 || (s_ff.env < 0 && RD_FOG_FILL_DEFAULT);
}

/* the self-test and the modules: where asked, and in a release candidate
 * where nothing turned it off, so the bench can draw it the other way */
static bool testWanted(void)
{
    return wanted() || (RD_FOG_FILL_BENCH && s_ff.env < 0 && s_ff.lost == 0);
}

/* drawn as the bench's row draws it: its force, or ICO_RD_FOG_FILL=bench */
static bool benchMode(void)
{
    return s_ffForce == 1 || (s_ffForce < 0 && s_ff.env == 3);
}

bool rd__fog_fill_ready(int test, bool basic, bool bench)
{
    return test == 1 || (bench && basic && test == 2);
}

bool rd__fog_fill_bench_ok(void)
{
    return s_ff.test == 1 || (s_ff.test == 2 && s_ff.basic);
}

static int readyTest(void)
{
    return rd__fog_fill_ready(s_ff.test, s_ff.basic, benchMode()) ? 1 : s_ff.test;
}

/* the modules this device draws the fog with: the two-pass twin where the
 * blend has no dual-source (g_rd.noDual), else the plain build */
static bool modules(void)
{
    return g_rd.noDual ? g_rd.fsNoDual[RD_FS_FOG_CRACK].id != 0 : g_rd.fs[RD_FS_FOG_CRACK].id != 0;
}

int rd__fog_fill_gate(bool want, bool module, int test, bool otherPath)
{
    if (!want) {
        return RD_FOG_FILL_WHY_OFF;
    }
    if (!module) {
        return RD_FOG_FILL_WHY_MODULE;
    }
    /* the path before the self-test: a fog that reads its depth by the
       local read, the MSAA epoch or the buffer cannot take the fill
       whatever the test said (the Pixel 10 Pro Fold counted its every fog
       as "its self-test has not passed") */
    if (otherPath) {
        return RD_FOG_FILL_WHY_PATH;
    }
    if (test != 1) {
        return RD_FOG_FILL_WHY_TEST;
    }
    return RD_FOG_FILL_WHY_NONE;
}

static void stateNote(void);

void rd__fog_fill_force(int v)
{
    s_ffForce = v < 0 ? -1 : (v ? 1 : 0);
    stateNote();
}

bool rd__fog_fill_on(void)
{
    return wanted() && modules() && readyTest() == 1;
}

bool rd__fog_fill_possible(void)
{
    return modules();
}

RdPipeKeyInt rd__fog_fill_twin(const RdPipeKeyInt *k)
{
    RdPipeKeyInt t = *k;
    if (t.fs == RD_FS_FOG) {
        t.fs = RD_FS_FOG_CRACK;
        /* the plain or two-pass module alone: the fast and discard-free
         * forms are the VU entries' (rd_fastps.h, rd_nodiscard.h) */
        t.gs.nodual = (uint8_t)(t.gs.nodual & ~(RD_NODUAL_FAST | RD_NODUAL_NODISCARD));
    }
    return t;
}

uint32_t rd__fog_fill_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n, uint32_t n0)
{
    if (!testWanted() || !g_rd.fs[RD_FS_FOG_CRACK].id) {
        return n;
    }
    for (uint32_t i = 0; i < n0 && i < max; i++) {
        if (out[i].fs == RD_FS_FOG) {
            const RdPipeKeyInt t = rd__fog_fill_twin(&out[i]);
            n = rd__add_pipe_key(out, max, n, &t);
        }
    }
    return n;
}

static void blkAdd(uint64_t *v, uint64_t n)
{
    __atomic_fetch_add(v, n, __ATOMIC_RELAXED);
}

/* every pass of the fog's plan has its twin's pipeline (before anything is
 * drawn: the fill, once drawn, needs the fog after it to be fog_crack_ps) */
static bool twinPipes(const RdDrawPass *pl, int npl)
{
    RdDrawPass ex[4];
    const int n = rd__expand_no_dual(pl, npl < 2 ? npl : 2, ex);
    for (int i = 0; i < n; i++) {
        const RdPipeKeyInt t = rd__fog_fill_twin(&ex[i].key);
        if (t.fs != RD_FS_FOG_CRACK || !rd__get_pipeline(&t).id) {
            return false;
        }
    }
    return n > 0;
}

bool rd__fog_fill_take(struct Replay *r, RdTargetRec *tc, const RdTargetRec *tz, bool otherPath,
                       const RdDrawPass *pl, int npl, uint32_t aux0[4])
{
    memset(aux0, 0, 4 * sizeof(aux0[0]));
    if (s_ff.testing == 1) {
        return false; /* the self-test's reference: the fill where it is due */
    }
    const bool self = s_ff.testing == 2;
    if (!self) {
        if (s_ff.replay != g_rd.replayCounter) {
            s_ff.replay = g_rd.replayCounter;
            s_ff.rTaken = s_ff.rSeen = 0;
        }
        s_ff.rSeen++;
        s_ff.seen++;
        blkAdd(&s_blk.seen, 1);
    }
    int why = rd__fog_fill_gate(self || wanted(), modules(), self ? 1 : readyTest(),
                                otherPath || !tc || tz != tc);
    if (why == RD_FOG_FILL_WHY_NONE) {
        why = rd__crack_fill_fog_why(tc);
    }
    if (why == RD_FOG_FILL_WHY_NONE && !twinPipes(pl, npl)) {
        why = RD_FOG_FILL_WHY_PIPE;
    }
    if (why == RD_FOG_FILL_WHY_NONE && !rd__crack_fill_at_fog(r, tc, aux0)) {
        why = RD_FOG_FILL_WHY_SWAP;
    }
    if (self) {
        if (why == RD_FOG_FILL_WHY_NONE) {
            s_ff.rTaken++; /* the self-test's own count (rd__fog_fill_selftest) */
        }
        s_ff.lastWhy = why;
        return why == RD_FOG_FILL_WHY_NONE;
    }
    if (why == RD_FOG_FILL_WHY_NONE) {
        s_ff.rTaken++;
        s_ff.taken++;
        blkAdd(&s_blk.taken, 1);
        if (!s_ff.firstSaid) {
            s_ff.firstSaid = true;
            rd__log("fog fill: the crack fill drawn first in the fog's own pass, the fog after it "
                    "by fog_crack_ps, replay %u (reach %ux%u texels; reported once)",
                    g_rd.replayCounter, aux0[0], aux0[1]);
        }
        return true;
    }
    s_ff.lastWhy = why;
    blkAdd(&s_blk.why[why], 1);
    if (why != RD_FOG_FILL_WHY_OFF && why != RD_FOG_FILL_WHY_FILL && !s_ff.said[why]) {
        s_ff.said[why] = true;
        rd__log("fog fill: the crack fill kept out of the fog's pass: %s (replay %u; reported once "
                "for this reason)",
                kWhy[why], g_rd.replayCounter);
    }
    return false;
}

void rd__fog_fill_cb(IcoDrawCB *cb, const uint32_t aux0[4])
{
    memcpy(cb->aux0, aux0, sizeof(cb->aux0));
    memset(cb->aux1, 0, sizeof(cb->aux1));
    if (s_ff.testing == 2 && s_ff.env == 2) {
        cb->aux1[0] = RD_FOG_FILL_AUX_NO_SHIFT; /* the self-test's sabotage */
    }
}

void rd__fog_fill_key(RdPipeKeyInt *k)
{
    const RdPipeKeyInt t = rd__fog_fill_twin(k);
    if (t.fs != RD_FS_FOG_CRACK) {
        return;
    }
    if (rd__get_pipeline(&t).id) {
        *k = t;
        return;
    }
    /* checked before the fill was drawn (twinPipes): a key the plan's
     * expansion gave otherwise; fog_lut_ps draws it (a crack then takes its
     * own depth's fog), counted and said */
    s_ff.keyFallbacks++;
    if (s_ff.keyFallbacks <= 8u || s_ff.keyFallbacks % 100u == 0u) {
        rd__log("fog fill: a fog pass after the fill drawn by fog_lut_ps: no fog_crack_ps "
                "pipeline for its key (blend %u, mask %u, two-pass %u; %llu so far)",
                (unsigned)t.gs.blend, (unsigned)t.gs.colorMask, (unsigned)t.gs.nodual,
                (unsigned long long)s_ff.keyFallbacks);
    }
}

/* the state's line, when it changes */
static void stateNote(void)
{
    char line[sizeof(s_ff.stateSaid)];
    char lostWords[192];
    snprintf(lostWords, sizeof(lostWords),
             "for this start: the loss ladder, %ld start%s in a row before this one lost the "
             "graphics device or hung its driver, ICO_LOSS_ROW %ld; nothing written to the "
             "settings",
             s_ff.lost, s_ff.lost == 1 ? "" : "s", s_ff.lost);
    const char *how = s_ff.lost > 0         ? lostWords
                      : s_ffForce == 0      ? "the bench's variant: off"
                      : s_ffForce == 1      ? "the bench's variant: on"
                      : s_ff.env == 0       ? "ICO_RD_FOG_FILL=0"
                      : s_ff.env == 1       ? "ICO_RD_FOG_FILL=1"
                      : s_ff.env == 2       ? "ICO_RD_FOG_FILL=sabotage"
                      : s_ff.env == 3       ? "ICO_RD_FOG_FILL=bench"
                      : RD_FOG_FILL_DEFAULT ? "the build's RD_FOG_FILL_DEFAULT"
                      : RD_FOG_FILL_BENCH ? RD_RC_DEFAULT_WORDS ": off, its self-test run for the "
                                                                "bench's priced row"
                                          : "a release's default: off";
    if (!wanted() && testWanted() && s_ff.words[0]) {
        snprintf(line, sizeof(line), "off (%s; self-test %s)", how, s_ff.words);
    } else if (!wanted()) {
        snprintf(line, sizeof(line), "off (%s)", how);
    } else if (!modules()) {
        snprintf(line, sizeof(line), "off (%s): %s", how,
                 !g_rd.hasDevice ? "no device"
                                 : "no fog_crack_ps module for this blend in the shader table; "
                                   "the fill keeps a pass of its own");
    } else if (s_ff.test == 1) {
        snprintf(line, sizeof(line), "on (%s; self-test %s)", how, s_ff.words);
    } else if (readyTest() == 1) {
        snprintf(line, sizeof(line),
                 "on as the bench's row draws it, although its self-test refuses it (%s; "
                 "self-test %s)",
                 how, s_ff.words);
    } else if (s_ff.test == 3) {
        snprintf(line, sizeof(line), "not applicable here (%s; %s)", how, s_ff.words);
    } else {
        snprintf(line, sizeof(line), "off until its self-test passes (%s; self-test %s)", how,
                 s_ff.words[0] ? s_ff.words : "not run yet");
    }
    if (strcmp(line, s_ff.stateSaid) != 0) {
        snprintf(s_ff.stateSaid, sizeof(s_ff.stateSaid), "%s", line);
        rd__log("fog fill: the crack fill as the first draw of the fog's own pass (fog_crack_ps "
                "after it; no pass of its own after lists 4-6, the fog's pass not loaded): %s",
                line);
    }
}

void rd__fog_fill_init(void)
{
    rd__fog_fill_shutdown(); /* a renderer made again without a shutdown */
    memset(&s_ff, 0, sizeof(s_ff));
    s_ff.env = rd__fog_fill_env(NULL);
    /* the loss ladder (port/rhi/rhi_tile_rule.h: a start after a lost one
     * draws with every attempt off; the platform's count, nothing written) */
    const char *row = getenv("ICO_LOSS_ROW");
    s_ff.lost = row != NULL ? strtol(row, NULL, 10) : 0;
    s_ff.lost = s_ff.lost > 0 ? s_ff.lost : 0;
    /* both builds where the fog's own are made (rd_init sets g_rd.noDual
     * after this: the one its blend draws with is picked then, modules()) */
    if (g_rd.hasDevice && testWanted()) {
        if (g_rd.fs[RD_FS_FOG].id && ico_find_shader(RD_FOG_FILL_NAME)) {
            g_rd.fs[RD_FS_FOG_CRACK] = rd__make_shader(RD_FOG_FILL_NAME);
        }
        if (g_rd.fsNoDual[RD_FS_FOG].id && ico_find_shader(RD_FOG_FILL_NAME_NODUAL)) {
            g_rd.fsNoDual[RD_FS_FOG_CRACK] = rd__make_shader(RD_FOG_FILL_NAME_NODUAL);
        }
    }
    stateNote();
}

void rd__fog_fill_shutdown(void)
{
    if (g_rd.fs[RD_FS_FOG_CRACK].id && g_rd.hasDevice) {
        rhi_destroy_shader(g_rd.fs[RD_FS_FOG_CRACK]);
    }
    if (g_rd.fsNoDual[RD_FS_FOG_CRACK].id && g_rd.hasDevice) {
        rhi_destroy_shader(g_rd.fsNoDual[RD_FS_FOG_CRACK]);
    }
    g_rd.fs[RD_FS_FOG_CRACK] = (RhiShader){0};
    g_rd.fsNoDual[RD_FS_FOG_CRACK] = (RhiShader){0};
}

int rd__fog_fill_test_state(const char **words)
{
    if (words) {
        *words = s_ff.words[0] ? s_ff.words : "not run";
    }
    return s_ff.test;
}

void rd__fog_fill_counts(uint64_t *taken, uint64_t *seen, int *lastWhy)
{
    *taken = s_ff.taken;
    *seen = s_ff.seen;
    *lastWhy = s_ff.lastWhy;
}

void rd__fog_fill_replay(uint32_t *taken, uint32_t *seen)
{
    const bool now = s_ff.replay == g_rd.replayCounter;
    *taken = now ? s_ff.rTaken : 0u;
    *seen = now ? s_ff.rSeen : 0u;
}

void rd__fog_fill_line(void)
{
    const uint64_t taken = __atomic_exchange_n(&s_blk.taken, 0, __ATOMIC_RELAXED);
    const uint64_t seen = __atomic_exchange_n(&s_blk.seen, 0, __ATOMIC_RELAXED);
    uint64_t w[RD_FOG_FILL_WHY_COUNT];
    for (int i = 0; i < RD_FOG_FILL_WHY_COUNT; i++) {
        w[i] = __atomic_exchange_n(&s_blk.why[i], 0, __ATOMIC_RELAXED);
    }
    /* nothing to say where it is not asked for (a release's default), nor
       where it does not apply (the start line said why: every fog on
       another depth path) */
    if (seen == 0 || (taken == 0 && w[RD_FOG_FILL_WHY_OFF] == seen) ||
        (taken == 0 && s_ff.test == 3 && w[RD_FOG_FILL_WHY_PATH] == seen)) {
        return;
    }
    char why[1024] = "";
    size_t at = 0;
    for (int i = 1; i < RD_FOG_FILL_WHY_COUNT; i++) {
        if (!w[i]) {
            continue;
        }
        const int m = snprintf(why + at, sizeof(why) - at, "%s%llu %s", at ? ", " : " (",
                               (unsigned long long)w[i], kWhy[i]);
        if (m < 0 || (size_t)m >= sizeof(why) - at) {
            break;
        }
        at += (size_t)m;
    }
    fprintf(stderr,
            "window: fog fill: %llu fogs drew the crack fill first in their own pass of %llu, "
            "%llu without%s%s\n",
            (unsigned long long)taken, (unsigned long long)seen, (unsigned long long)(seen - taken),
            why, at ? ")" : "");
}

/* ------------------------------------------------------------ the self-test
 * A frame of its own (never recorded: no frame number, no game LUT) on
 * SCENE at its real size and scale, replayed three times with the fog's
 * self-test's helpers (rd_fog_path.c rd__st_*):
 *   list 0  SCENE cleared (GS Z 0), FF_COLS x FF_ROWS cells of their own
 *           colour and fog index drawn with Z as triangles, each column of
 *           cells apart from the next by a slit FF_SLIT sixteenths of a GS
 *           pixel wide placed around a texel centre (ffSlit), so every slit
 *           holds a texel no triangle covers at any scale above 1x: a crack
 *           of depth 0 between two drawn texels, the fill's own case.
 *           Triangles, not sprites: a sprite on a scaled target has its
 *           corners snapped up to whole GS pixels (rd_replay.c snapAxis),
 *           which closes a slit under a pixel wide and leaves a whole
 *           pixel's (about sx texels, more than the fill's reach of
 *           ceil(sx / 2) from 2x up) where it does not; the game's cracks
 *           are triangles' (rd_crack's frames)
 *   list 4  the fog (ZFog.c fogHostDraw, as the fog's self-test records
 *           it) with a table whose every entry differs
 * and nothing after it, so the fill drawn after the fog (the reference: the
 * fill where it is due, at the walk's end) and the fill drawn first in the
 * fog's pass with fog_crack_ps after it must give the same bytes: a crack
 * takes its end's fogged colour either way.  A band of SCENE's rows across
 * the slits is read back after each: the reference, the fill in the fog's
 * pass (taken, counted), and the frame without any fill (the slits must
 * differ from the reference there, or the frame proved nothing).  Under
 * ICO_RD_FOG_FILL=sabotage the second replay's fog leaves the crack's shift
 * out (fog_crack_ps's g_aux1.x bit 0): its cracks take their own depth's fog
 * (the table's entry 0), so the test must refuse.
 * The second case, the play frame's situation (rd_fog_one_ab's
 * fx-phone-4657: lists 4-6 draw on SCENE after the fog): the same frame
 * with list 5 drawing a blended rectangle (LERP As, As one half) that tests
 * and writes the depth in front of the cells, over the right half of the
 * first row of cells and so over its slits, replayed with the fill where it
 * is due and with the fill in the fog's pass.  Due after lists 4-6, the
 * fill finds those slits no cracks (list 5 wrote their depth) and they keep
 * list 5's blend over the crack's own fogged colour; in the fog's pass the
 * fill coloured them first, and list 5 blends over the end's.  They must
 * give the same bytes too; the form does not, so this case refuses it on
 * every device (the bench's priced row may still draw it where the first
 * case passed).  MSAA is held off and the fog's probes stand down
 * (rd__fog_timing) for the five replays. */
#define FF_COLS RD_FOG_FILL_COLS
#define FF_ROWS 2u
#define FF_BAND 32u

static const uint8_t kFfClear[4] = {30, 60, 90, 0x80};

static void ffLut(uint32_t i, uint8_t out[4])
{
    out[0] = (uint8_t)(i * 7u + 3u);
    out[1] = (uint8_t)(255u - i);
    out[2] = (uint8_t)(i * 151u + 40u);
    out[3] = (uint8_t)(0x18u + i * 0x60u / 255u); /* As within 1.0 */
}

static void ffCell(uint32_t c, uint8_t rgba[4], uint32_t *z)
{
    rgba[0] = (uint8_t)(c * 61u + 23u);
    rgba[1] = (uint8_t)(c * 109u + 90u);
    rgba[2] = (uint8_t)(c * 37u + 180u);
    rgba[3] = 0x40;
    /* fog indices 20 .. 241: never entry 0, so a crack fogged at its own
     * depth 0 differs from its end */
    *z = ((20u + c * 13u) << 16) | 0x8000u;
}

/* the slit after cell column k (1 .. FF_COLS - 1), in 12.4 from the frame's
 * left edge: [g, g + FF_SLIT).  FrameCB's half texel puts GS coordinate x
 * at texel coordinate x sx - ox + 1/2 (rd_replay.c rd__frame_group_ex:
 * GS integers on texel centres), so texel i's centre is GS (i + ox) / sx;
 * i is the texel at column k's place (k w / FF_COLS GS pixels,
 * rd__gs_texel_x).  g puts that centre between half a sixteenth and a
 * sixteenth and a half inside the slit, at least sx / 32 texels (1/32 of a
 * texel) from either edge, past the rasteriser's sub-pixel snap at every
 * scale.  The slit is sx / 8 texels wide: one texel centre in it up to 8x,
 * at most ceil(sx / 8) above (within the fill's reach, ceil(sx / 2)).  (Its
 * first form put the centre at (i + 1/2 + ox) / sx, half a texel off: the
 * slit then held a centre only where the phase let it, three of sixteen at
 * the Pixel 4 XL's 5.938 and none at its play scale 3.75 with SCENE's 9
 * texels left out.) */
#define FF_SLIT RD_FOG_FILL_SLIT

int32_t rd__fog_fill_slit(uint32_t k, uint32_t w, float sx, float ox)
{
    const float x = (float)(k * w / FF_COLS) * sx - ox; /* rd__gs_texel_x */
    const double i = floor((double)x);
    const double centre16 = (i + (double)ox) / (double)sx * 16.0;
    return (int32_t)floor(centre16 - 0.5);
}

static int32_t ffSlit(uint32_t k, uint32_t w, const RdTargetRec *t)
{
    return rd__fog_fill_slit(k, w, t->sx, t->ox);
}

/* list 5 of the second case: a rectangle over the right half of the
 * first row of cells (GS x from w / 2, y to h / 2), LERP As with As one
 * half, Z GEQUAL and written in front of every cell */
static bool ffAfter(RdFrame *f, uint32_t scene, uint32_t w, uint32_t h)
{
    bool ok = rd__st_target(f, 5, scene, w, h) && rd__st_push(f, 5, RDC_TEXTURE_OFF) &&
              rd__st_push1(f, 5, RDC_PABE, 0);
    RdCmd *c = rd__st_push(f, 5, RDC_ALPHA);
    if (c) {
        c->b[0] = RD_BLEND_LERP_AS;
        c->b[1] = 128;
    }
    ok = ok && c && rd__st_push1(f, 5, RDC_ABE, 1) && rd__st_test(f, 5, RD_TEST_Z_GEQUAL) &&
         rd__st_push1(f, 5, RDC_ZWRITE, RD_ZWRITE_ON) && rd__st_push1(f, 5, RDC_FBA, 0) &&
         rd__st_push1(f, 5, RDC_SHADE, 0);
    const int32_t ox = (2048 - (int32_t)(w / 2)) * 16, oy = (2048 - (int32_t)(h / 2)) * 16;
    const int32_t x0 = (int32_t)(w / 2u) * 16, x1 = (int32_t)w * 16;
    const int32_t y0 = 0, y1 = (int32_t)(h / FF_ROWS) * 16;
    static const uint8_t kRight[6] = {0, 1, 0, 0, 1, 1}, kDown[6] = {0, 0, 1, 1, 0, 1};
    static const uint8_t kRgba[4] = {200, 40, 120, 0x40};
    RdScreenVtx v[6];
    memset(v, 0, sizeof(v));
    for (int k = 0; k < 6; k++) {
        v[k].x = ox + (kRight[k] ? x1 : x0);
        v[k].y = oy + (kDown[k] ? y1 : y0);
        v[k].z = (240u << 16) | 0x8000u; /* in front of every cell (20 .. 228 in row 0) */
        v[k].q = 1.0f;
        memcpy(v[k].rgba, kRgba, 4);
    }
    c = rd__st_push(f, 5, RDC_SCREEN);
    if (c) {
        c->b[0] = RD_PRIM_TRIANGLES;
        c->b[1] = RD_SPACE_WORLD;
        c->u[0] = rd__frame_payload(f, v, (uint32_t)sizeof(v));
        c->u[1] = 6;
    }
    return ok && c;
}

static bool ffBuildFrame(RdFrame *f, uint32_t scene, uint32_t w, uint32_t h, bool after)
{
    memset(f, 0, sizeof(*f));
    rd__reset_state_block(&f->startState);
    f->gsW = w;
    f->gsH = h;
    bool ok = rd__st_target(f, 0, scene, w, h);
    RdCmd *c = rd__st_push(f, 0, RDC_CLEAR);
    if (c) {
        c->u[0] = scene;
        memcpy(c->b, kFfClear, 4);
        c->b[4] = 1;
        c->u[1] = 0;
    }
    ok = ok && c && rd__st_push(f, 0, RDC_TEXTURE_OFF) && rd__st_push1(f, 0, RDC_ABE, 0) &&
         rd__st_test(f, 0, RD_TEST_Z_ALWAYS) && rd__st_push1(f, 0, RDC_ZWRITE, RD_ZWRITE_ON) &&
         rd__st_push1(f, 0, RDC_FBA, 0) && rd__st_push1(f, 0, RDC_SHADE, 0);
    const RdTargetRec *t = rd__target_rec(scene);
    if (!t || t->sx <= 0.0f) {
        return false;
    }
    RdScreenVtx v[FF_COLS * FF_ROWS * 6];
    memset(v, 0, sizeof(v));
    const int32_t ox = (2048 - (int32_t)(w / 2)) * 16, oy = (2048 - (int32_t)(h / 2)) * 16;
    for (uint32_t cell = 0; cell < FF_COLS * FF_ROWS; cell++) {
        const uint32_t cx = cell % FF_COLS, cy = cell / FF_COLS;
        const int32_t x0 = cx == 0 ? 0 : ffSlit(cx, w, t) + FF_SLIT;
        const int32_t x1 = cx + 1 == FF_COLS ? (int32_t)w * 16 : ffSlit(cx + 1, w, t);
        const int32_t y0 = (int32_t)(cy * h / FF_ROWS) * 16;
        const int32_t y1 = (int32_t)((cy + 1) * h / FF_ROWS) * 16;
        uint8_t rgba[4];
        uint32_t z;
        ffCell(cell, rgba, &z);
        /* two triangles: (x0 y0, x1 y0, x0 y1) and (x0 y1, x1 y0, x1 y1) */
        static const uint8_t kRight[6] = {0, 1, 0, 0, 1, 1}, kDown[6] = {0, 0, 1, 1, 0, 1};
        for (int k = 0; k < 6; k++) {
            RdScreenVtx *p = &v[cell * 6 + (uint32_t)k];
            p->x = ox + (kRight[k] ? x1 : x0);
            p->y = oy + (kDown[k] ? y1 : y0);
            p->z = z;
            p->q = 1.0f;
            memcpy(p->rgba, rgba, 4);
        }
    }
    c = rd__st_push(f, 0, RDC_SCREEN);
    if (c) {
        c->b[0] = RD_PRIM_TRIANGLES;
        c->b[1] = RD_SPACE_WORLD; /* geometry, as rd_crack's triangles */
        c->u[0] = rd__frame_payload(f, v, (uint32_t)sizeof(v));
        c->u[1] = FF_COLS * FF_ROWS * 6;
    }
    ok = ok && c;
    /* ZFog.c fogHostDraw (rd_fog_path.c stBuildFrame's list 4) */
    const RdTex depthView = rd_target_texture((RdTarget){scene}, RD_VIEW_DEPTH);
    ok = ok && depthView.id && rd__st_target(f, 4, scene, w, h) && rd__st_push1(f, 4, RDC_PABE, 0);
    c = rd__st_push(f, 4, RDC_ALPHA);
    if (c) {
        c->b[0] = RD_BLEND_LERP_AS;
        c->b[1] = 128;
    }
    ok = ok && c;
    c = rd__st_push(f, 4, RDC_TEXTURE);
    if (c) {
        c->u[0] = depthView.id;
        c->b[0] = RD_TEXFN_MODULATE;
        c->b[1] = RD_TCC_RGBA;
    }
    ok = ok && c && rd__st_push1(f, 4, RDC_ZWRITE, RD_ZWRITE_OFF) &&
         rd__st_test(f, 4, RD_TEST_Z_GEQUAL);
    c = rd__st_push(f, 4, RDC_FILTER);
    if (c) {
        c->b[0] = RD_FILTER_NEAREST;
        c->b[1] = RD_FILTER_NEAREST;
    }
    ok = ok && c && rd__st_push1(f, 4, RDC_ABE, 1) && rd__st_push1(f, 4, RDC_SHADE, 0);
    uint8_t lut[256 * 4];
    for (uint32_t i = 0; i < 256; i++) {
        ffLut(i, &lut[i * 4]);
    }
    RdPostRec p;
    memset(&p, 0, sizeof(p));
    p.rgba[0] = p.rgba[1] = p.rgba[2] = 0x80;
    p.rgba[3] = 0x80; /* fogStrength */
    p.z = 0xFFFFFF;
    p.rect[0] = (float)(0x8000 - (int32_t)w * 8);
    p.rect[1] = (float)(0x8000 - (int32_t)h * 8);
    p.rect[2] = (float)(0x8000 + (int32_t)w * 8);
    p.rect[3] = (float)(0x8000 + (int32_t)h * 8);
    p.uv[0] = 8.0f;
    p.uv[1] = 8.0f;
    p.uv[2] = (float)(8 + w * 16);
    p.uv[3] = (float)(8 + h * 16);
    p.lutOffset = rd__frame_payload(f, lut, sizeof(lut));
    c = rd__st_push(f, 4, RDC_POST_STUB);
    if (c) {
        c->b[0] = RD_POST_FOG;
        c->u[1] = rd__frame_payload(f, &p, (uint32_t)sizeof(p));
        c->u[2] = (uint32_t)sizeof(p);
    }
    ok = ok && c;
    return ok && (!after || ffAfter(f, scene, w, h));
}

static struct {
    RhiTexture tex;
    RhiState state;
} s_band;

/* the fill not applicable on this device's fog path (path: RD_FOG_LOCAL,
 * RD_FOG_BUFFER, or -1 the self-test's fog refused the take for its path):
 * test state 3, every fog counted under the path's reason (rd__fog_fill_gate
 * puts the path before the test), the line says so.  No brackets in the
 * words (the tool's stats line holds them in its own) */
static void notApplicable(int path)
{
    s_ff.test = 3;
    snprintf(s_ff.words, sizeof(s_ff.words), "not applicable: %s",
             path == RD_FOG_LOCAL ? "the fog reads SCENE's depth by the local read inside "
                                    "SCENE's pass, where the crack fill has no pass of its own "
                                    "to save"
             : path == RD_FOG_BUFFER
                 ? "the fog reads the depth through the buffer path"
                 : "the self-test's fog read its depth by the local read, the MSAA epoch or "
                   "the buffer path");
    rd__log("fog fill: %s", s_ff.words);
    stateNote();
}

/* one replay of f, then SCENE's rows y0 .. y0 + FF_BAND into out (tw x
 * FF_BAND RGBA8, tightly packed) */
static bool ffRun(const RdFrame *f, uint32_t y0, uint8_t *out, size_t size)
{
    if (!rd__replay_frame(f, 0, false)) {
        return false;
    }
    RdTargetRec *t = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
    if (!t || !t->color.id) {
        return false;
    }
    if (!s_band.tex.id) {
        s_band.tex = rhi_create_texture(&(RhiTextureDesc){t->tw, FF_BAND, 1, t->format,
                                                          RHI_TEX_COPY_DST | RHI_TEX_COPY_SRC,
                                                          "rd fog fill self-test", 0});
        s_band.state = RHI_STATE_UNDEFINED;
        if (!s_band.tex.id) {
            return false;
        }
    }
    RhiCommandList cl = rhi_begin_commands();
    if (!cl.id) {
        return false;
    }
    rd__transition(cl, t->color, &t->colorState, RHI_STATE_COPY_SRC);
    rd__transition(cl, s_band.tex, &s_band.state, RHI_STATE_COPY_DST);
    rhi_cmd_copy_texture(cl, t->color, (RhiRect){0, (int32_t)y0, t->tw, FF_BAND}, s_band.tex, 0, 0);
    rhi_end_commands(cl);
    rhi_submit(cl);
    return rd__read_rhi_texture(s_band.tex, &s_band.state, t->tw, FF_BAND, out, size);
}

/* the band's first texel that differs between a and b, their bytes, the
 * count and the largest channel difference */
static long ffCompare(const uint8_t *a, const uint8_t *b, size_t n, uint8_t want[4], uint8_t got[4],
                      uint64_t *count, int *largest)
{
    long first = -1;
    *count = 0;
    *largest = 0;
    for (size_t i = 0; i < n; i++) {
        if (memcmp(a + i * 4u, b + i * 4u, 4) == 0) {
            continue;
        }
        ++*count;
        for (int ch = 0; ch < 4; ch++) {
            const int d = abs((int)a[i * 4u + (size_t)ch] - (int)b[i * 4u + (size_t)ch]);
            *largest = d > *largest ? d : *largest;
        }
        if (first < 0) {
            first = (long)i;
            memcpy(want, a + i * 4u, 4);
            memcpy(got, b + i * 4u, 4);
        }
    }
    return first;
}

bool rd__fog_fill_selftest(void)
{
    s_ff.test = 0;
    s_ff.basic = false;
    s_ff.words[0] = '\0';
    if (!g_rd.inited || !g_rd.hasDevice || !modules() || !testWanted()) {
        stateNote();
        return true; /* not asked here, nor a release candidate's bench: nothing to check */
    }
    if (g_rd.fogPath == RD_FOG_LOCAL || g_rd.fogPath == RD_FOG_BUFFER) {
        notApplicable(g_rd.fogPath);
        return true;
    }
    bool kept;
    if (RD_CHECK_KEPT(&kept, RD_KEPT_P(s_ff.test), RD_KEPT_P(s_ff.basic), RD_KEPT_P(s_ff.words))) {
        stateNote();
        return kept; /* this size, drawn under the same state, before in this run */
    }
    RdTargetRec *t = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
    const char *notRun = NULL;
    if (!t || !t->withDepth || !t->color.id || !t->depth.id || t->format != RHI_FMT_RGBA8_UNORM ||
        t->th < FF_BAND || t->w < 2u * FF_COLS) {
        notRun = "no SCENE target to run it on";
    } else if (!(t->sx > 1.0f || t->sy > 1.0f)) {
        notRun = "SCENE at 1x, no crack fill to draw: run again at the next size";
        rd__kept_decided();
    }
    if (notRun) {
        snprintf(s_ff.words, sizeof(s_ff.words), "not run: %s", notRun);
        stateNote();
        return false;
    }
    /* the frames: [0] nothing after the fog, [1] list 5's blended draw */
    static RdFrame f[2];
    const size_t size = (size_t)t->tw * FF_BAND * 4u;

    enum { NPX = 5 };

    uint8_t *px[NPX];
    bool mem = true;
    for (int i = 0; i < NPX; i++) {
        px[i] = (uint8_t *)malloc(size);
        mem = mem && px[i];
    }
    const uint32_t y0 = t->th / 4u; /* inside the first row of cells, across every slit */
    /* the first texel list 5 covers in the band (GS x w / 2) */
    const double coverX = (double)(t->w / 2u) * (double)t->sx - (double)t->ox;
    const char *why = NULL;
    if (!mem) {
        why = "no memory for its readback";
    } else if (!ffBuildFrame(&f[0], rd_target(RD_TARGET_SCENE).id, t->w, t->h, false) ||
               !ffBuildFrame(&f[1], rd_target(RD_TARGET_SCENE).id, t->w, t->h, true)) {
        why = "could not build its frames";
    }
    uint32_t taken = 0, takenAfter = 0;
    int lastWhy = RD_FOG_FILL_WHY_NONE;
    if (!why) {
        const bool wasBlocked = g_rd.msaaBlocked;
        g_rd.msaaBlocked = true; /* the frame single-sampled, as the fill needs */
        rd__fog_timing(true);    /* no probe; the fog as in a game frame */
        /* the reference, the fill in the fog's pass, no fill; then the
           second case's reference and its fill in the fog's pass */
        static const int kTesting[NPX] = {1, 2, 1, 1, 2};
        static const int kMode[NPX] = {1, 1, 2, 1, 1};
        static const int kFrame[NPX] = {0, 0, 0, 1, 1};
        for (int arm = 0; arm < NPX && !why; arm++) {
            s_ff.testing = kTesting[arm];
            rd__crack_fill_test_mode(kMode[arm]);
            s_ff.rTaken = 0;
            s_ff.lastWhy = RD_FOG_FILL_WHY_NONE;
            if (!ffRun(&f[kFrame[arm]], y0, px[arm], size)) {
                why = "a replay or its readback failed";
            }
            if (arm == 1) {
                taken = s_ff.rTaken;
                lastWhy = s_ff.lastWhy;
            } else if (arm == 4) {
                takenAfter = s_ff.rTaken;
            }
        }
        s_ff.testing = 0;
        rd__crack_fill_test_mode(0);
        rd__fog_timing(false);
        g_rd.msaaBlocked = wasBlocked;
        /* the next replay starts SCENE from its clear, not from the cells */
        t = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
        if (t) {
            t->clearPending = 1;
        }
    }
    rd__frame_free(&f[0]);
    rd__frame_free(&f[1]);
    if (s_band.tex.id) {
        rhi_destroy_texture(s_band.tex);
    }
    s_band.tex = (RhiTexture){0};
    const uint32_t tw = t ? t->tw : 0u;
    long bad = -1, badAfter = -1;
    uint64_t slits = 0, covered = 0, apart = 0, apartAfter = 0;
    int largest = 0, largestAfter = 0;
    uint8_t got[4] = {0}, want[4] = {0}, gotA[4] = {0}, wantA[4] = {0};
    char whyTaken[96];
    if (!why && taken == 0 && lastWhy == RD_FOG_FILL_WHY_PATH) {
        /* the frame's fog took another depth path (the local read, the
           MSAA epoch, the buffer): the fill has no place there */
        for (int i = 0; i < NPX; i++) {
            free(px[i]);
        }
        notApplicable(-1);
        return true;
    }
    if (!why && taken == 0) {
        /* no brackets: the tool's stats line holds the words in its own */
        snprintf(whyTaken, sizeof(whyTaken), "the fill not drawn in the fog's pass, reason %d",
                 lastWhy);
        why = whyTaken;
    }
    if (!why) {
        for (size_t i = 0; i < (size_t)tw * FF_BAND; i++) {
            if (memcmp(px[0] + i * 4u, px[2] + i * 4u, 4) != 0) {
                slits++;
                covered += (double)(i % tw) >= coverX + 1.0;
            }
        }
        bad = ffCompare(px[0], px[1], (size_t)tw * FF_BAND, want, got, &apart, &largest);
        if (slits == 0 && bad < 0) {
            why = "no crack in its frame at this scale";
        }
    }
    if (!why && bad < 0) {
        /* the second case, run only where the first passed */
        if (takenAfter == 0) {
            why = "the fill not drawn in the fog's pass with a draw after the fog";
        } else if (covered == 0) {
            why = "no crack under the draw after the fog at this scale";
        } else {
            badAfter = ffCompare(px[3], px[4], (size_t)tw * FF_BAND, wantA, gotA, &apartAfter,
                                 &largestAfter);
        }
    }
    for (int i = 0; i < NPX; i++) {
        free(px[i]);
    }
    const bool sabotage = s_ff.env == 2;
    if (why) {
        s_ff.test = 2;
        snprintf(s_ff.words, sizeof(s_ff.words), "not run: %s", why);
        rd__log("fog fill: self-test not run (%s): the crack fill keeps a pass of its own", why);
    } else if (bad >= 0) {
        s_ff.test = 2;
        snprintf(s_ff.words, sizeof(s_ff.words), "failed at texel %ld", bad);
        rd__log("fog fill: self-test failed at texel %ld (%lu, %lu of the band from row %u, "
                "%ux%u texels): %02X%02X%02X%02X for %02X%02X%02X%02X%s: the crack fill keeps a "
                "pass of its own",
                bad, (unsigned long)((unsigned long)bad % tw),
                (unsigned long)((unsigned long)bad / tw), y0, tw, FF_BAND, got[0], got[1], got[2],
                got[3], want[0], want[1], want[2], want[3],
                sabotage ? " (ICO_RD_FOG_FILL=sabotage)" : "");
    } else if (badAfter >= 0) {
        s_ff.test = 2;
        s_ff.basic = true;
        /* no brackets in the words: the tool's stats line holds them in its own */
        snprintf(s_ff.words, sizeof(s_ff.words),
                 "failed with a draw after the fog: %llu of %u texels differ, the largest by %d, "
                 "first at texel %ld; without it the same bytes, %llu cracks",
                 (unsigned long long)apartAfter, tw * FF_BAND, largestAfter, badAfter,
                 (unsigned long long)slits);
        rd__log("fog fill: self-test failed with a draw after the fog: %llu of %u texels of the "
                "band differ, the largest by %d, the first at (%lu, %lu of the band from row %u): "
                "%02X%02X%02X%02X for %02X%02X%02X%02X, over %llu cracks a blended draw of list 5 "
                "covers (a crack the fill coloured in the fog's pass is still a crack to the "
                "depth test of lists 4-6, so a draw that blends over it blends over its end's "
                "colour; drawn after lists 4-6 the fill finds no crack where that draw wrote the "
                "depth); without the draw the same bytes, %llu cracks: the crack fill keeps a "
                "pass of its own (a release candidate's bench may still price it)",
                (unsigned long long)apartAfter, tw * FF_BAND, largestAfter,
                (unsigned long)((unsigned long)badAfter % tw),
                (unsigned long)((unsigned long)badAfter / tw), y0, gotA[0], gotA[1], gotA[2],
                gotA[3], wantA[0], wantA[1], wantA[2], wantA[3], (unsigned long long)covered,
                (unsigned long long)slits);
    } else {
        s_ff.test = 1;
        s_ff.basic = true;
        /* no brackets in the words: the tool's stats line holds them in its own */
        snprintf(s_ff.words, sizeof(s_ff.words),
                 "passed: %u texels the same as the fill drawn after the fog, %llu of them "
                 "cracks the fill filled, %llu under a draw after the fog, at %ux%u texels",
                 tw * FF_BAND, (unsigned long long)slits, (unsigned long long)covered,
                 t ? t->tw : 0u, t ? t->th : 0u);
        rd__log("fog fill: self-test: the fill first in the fog's pass gives the bytes of the fill "
                "drawn after the fog (%u texels of SCENE, %llu of them cracks, %llu under a draw "
                "after the fog, at %ux%u texels)",
                tw * FF_BAND, (unsigned long long)slits, (unsigned long long)covered,
                t ? t->tw : 0u, t ? t->th : 0u);
    }
    stateNote();
    return s_ff.test == 1;
}
