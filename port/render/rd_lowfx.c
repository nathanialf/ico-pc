/* rd_lowfx.c: the low effects' switch, its counts and its lines (rd_lowfx.h
 * says what the path is, where it is asked and how its gate holds it).
 *
 *   rd__lowfx_init          the words, the device table's SHADOW_PS2, a
 *                           release candidate's default, the loss ladder;
 *                           the start line
 *   rd__lowfx_shadow_takes  rd_shadowres.c fineMode: the levels at the PS2's
 *                           sizes above 1x now
 *   rd__lowfx_shadow_drawn  rd_shadowres.c: a shadow the path drew so
 *   rd__lowfx_verdict       rd_lowfx_selftest.c: the start-up check's verdict
 *   rd__lowfx_line          the 10 s line (rd_lamps.c rd_lamps_line)
 *   rd__lowfx_stats         rd_replay_tool's --stats words */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_device_rows.h" /* rd__device_value: SHADOW_PS2 */
#include "rd_internal.h"
#include "rd_lowfx.h"
#include "rd_shadowres.h" /* rd_sr_level_scale */

/* A release candidate (ICO_RC_TOOLS: an rc build alone) draws the shadow
 * levels at the PS2's sizes above 1x by default, held until the start-up
 * check passes, so the owner sees the picture on his own phone; a release
 * has it off but where a device-table row sets SHADOW_PS2 (none does). */
#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
#define RD_LOWFX_RC_DEFAULT 1
#else
#define RD_LOWFX_RC_DEFAULT 0
#endif

static struct {
    int mode; /* RD_LOWFX_ON/OFF, -1 not read yet */
    int by;
    bool forced, held, sabotage;
    long lost;
    char env[24];
    int self;       /* the check's arm: 0 none, 1 the reference, 2 the low arm */
    int benchForce; /* the bench's variant: -1 as asked, 0 off, 1 on */
    int test;       /* 0 not run, 1 passed, 2 failed, 3 not run at this scale */
    char words[512];
    uint32_t selfLow; /* the low arm's shadows drawn at the PS2's sizes */
    uint32_t replay, rChains;
    uint64_t chains, texels;
} s_lf = {.mode = -1, .benchForce = -1};

/* the 10 s block's (the render thread adds, the window's line takes) */
static struct {
    uint64_t chains, texels;
} s_blk;

static void readMode(void)
{
    if (s_lf.mode >= 0) {
        return;
    }
    const char *e = getenv("ICO_RD_LOWFX_SHADOW"); /* the tests' word: no config key */
    snprintf(s_lf.env, sizeof(s_lf.env), "%s", e ? e : "");
    const char *lr = getenv("ICO_LOSS_ROW");
    s_lf.lost = lr != NULL ? strtol(lr, NULL, 10) : 0;
    s_lf.lost = s_lf.lost > 0 ? s_lf.lost : 0;
    /* the row is read through the live limits (rd_device_rows.h): before a
       device none matches, so a run without a device reads no row */
    const bool row =
        (e == NULL || e[0] == '\0') && g_rd.hasDevice && rd__device_value(RHI_DC_SHADOW_PS2) != 0;
    s_lf.mode = rd_lowfx_mode_of(e, row, RD_LOWFX_RC_DEFAULT != 0, s_lf.lost, &s_lf.by,
                                 &s_lf.forced, &s_lf.held, &s_lf.sabotage);
}

static const char *howWords(char *buf, size_t size)
{
    switch (s_lf.by) {
    case RD_LOWFX_BY_ENV:
        snprintf(buf, size, "ICO_RD_LOWFX_SHADOW=%s, the tests' word%s", s_lf.env,
                 s_lf.forced     ? ": on whatever its start-up check finds"
                 : s_lf.sabotage ? ": the check's low arm drawn wrong, so it must refuse"
                                 : "");
        break;
    case RD_LOWFX_BY_ROW:
        snprintf(buf, size, "the device table's SHADOW_PS2");
        break;
    case RD_LOWFX_BY_RC:
        snprintf(buf, size, "a release candidate's default");
        break;
    case RD_LOWFX_BY_LOST:
        snprintf(buf, size,
                 "for this start: the loss ladder, %ld start%s in a row before this one lost the "
                 "graphics device or hung its driver, ICO_LOSS_ROW %ld; nothing written to the "
                 "settings",
                 s_lf.lost, s_lf.lost == 1 ? "" : "s", s_lf.lost);
        break;
    default:
        snprintf(buf, size, "no test word, no device-table row, not a release candidate");
        break;
    }
    return buf;
}

static const char *stateWord(void)
{
    if (s_lf.mode != RD_LOWFX_ON) {
        return "off";
    }
    return s_lf.held ? "held" : "on";
}

void rd__lowfx_init(void)
{
    const int keepBench = s_lf.benchForce;
    memset(&s_lf, 0, sizeof(s_lf));
    s_lf.mode = -1;
    s_lf.benchForce = keepBench;
    readMode();
    char how[256];
    howWords(how, sizeof(how));
#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
    if (s_lf.by == RD_LOWFX_BY_RC && s_lf.mode == RD_LOWFX_ON) {
        rd__log("low effects: on: release candidate default (no test word, no device-table row "
                "on this GPU), held until its start-up check passes");
    }
#endif
    rd__log("low effects: the shadow levels at the PS2's sizes above 1x (the levels at the "
            "scene's scale left out where the scale is above 1 and within %u, held to a picture "
            "gate against them: edges within %u GS pixels, %u levels and %u %% of a pixel's "
            "change, at most %u GS pixels of area unmatched, darkness within %u %%): %s (%s)",
            RD_SR_LEVEL_CAP, RD_LOWFX_SHADOW_REACH_GS, RD_LOWFX_SHADOW_NEAR,
            RD_LOWFX_SHADOW_REL_PCT, RD_LOWFX_SHADOW_MOVED_GS2, RD_LOWFX_SHADOW_DARK_PCT,
            s_lf.mode != RD_LOWFX_ON ? "off"
            : s_lf.held              ? "on, held until its start-up check passes"
                                     : "on",
            how);
}

bool rd__lowfx_shadow_takes(void)
{
    if (s_lf.self == 1) {
        return false; /* the check's reference arm */
    }
    if (s_lf.self == 2) {
        return true; /* the check's low arm */
    }
    readMode();
    if (s_lf.benchForce >= 0) {
        return s_lf.benchForce == 1;
    }
    return s_lf.mode == RD_LOWFX_ON && !s_lf.held;
}

bool rd__lowfx_shadow_on(void)
{
    readMode();
    return s_lf.mode == RD_LOWFX_ON && !s_lf.held;
}

bool rd__lowfx_shadow_held(void)
{
    readMode();
    return s_lf.mode == RD_LOWFX_ON && s_lf.held;
}

bool rd__lowfx_shadow_asked(void)
{
    readMode();
    return s_lf.mode == RD_LOWFX_ON;
}

bool rd__lowfx_sabotaged(void)
{
    readMode();
    return s_lf.sabotage;
}

void rd__lowfx_self_arm(int arm)
{
    s_lf.self = arm;
    if (arm == 2) {
        s_lf.selfLow = 0;
    }
}

uint32_t rd__lowfx_self_low_chains(void)
{
    return s_lf.selfLow;
}

void rd__lowfx_shadow_bench_force(int v)
{
    s_lf.benchForce = v < 0 ? -1 : (v != 0);
}

void rd__lowfx_shadow_drawn(float cx, float cy, uint32_t w0, uint32_t h0)
{
    if (s_lf.self == 2) {
        s_lf.selfLow++;
        return;
    }
    if (s_lf.self == 1) {
        return;
    }
    /* the fine levels' passes not drawn: a step and the tent's two passes
       over each level at L x L texels a GS pixel (rd_shadowres.c) */
    const uint64_t lx = rd_sr_level_scale(cx), ly = rd_sr_level_scale(cy);
    const uint64_t gs =
        (uint64_t)w0 * h0 + (uint64_t)(w0 / 2u) * (h0 / 2u) + (uint64_t)(w0 / 4u) * (h0 / 4u);
    const uint64_t texels = 3u * gs * lx * ly;
    if (s_lf.replay != g_rd.replayCounter) {
        s_lf.replay = g_rd.replayCounter;
        s_lf.rChains = 0;
    }
    s_lf.rChains++;
    s_lf.chains++;
    s_lf.texels += texels;
    __atomic_fetch_add(&s_blk.chains, 1, __ATOMIC_RELAXED);
    __atomic_fetch_add(&s_blk.texels, texels, __ATOMIC_RELAXED);
}

void rd__lowfx_verdict(int state, const char *words)
{
    s_lf.test = state;
    snprintf(s_lf.words, sizeof(s_lf.words), "%s", words ? words : "");
    if (s_lf.mode != RD_LOWFX_ON || s_lf.forced) {
        return; /* the tests' 1 keeps it on whatever the check says */
    }
    if (state == 1) {
        s_lf.held = false;
    } else if (state == 2) {
        s_lf.mode = RD_LOWFX_OFF; /* for the run */
    }
    /* 3 (not run at this scale): held, the check runs again at a new size */
}

int rd__lowfx_test_state(const char **words)
{
    if (words) {
        *words = s_lf.words[0] ? s_lf.words : "not run";
    }
    return s_lf.test;
}

void rd__lowfx_line(void)
{
    const uint64_t chains = __atomic_exchange_n(&s_blk.chains, 0, __ATOMIC_RELAXED);
    const uint64_t texels = __atomic_exchange_n(&s_blk.texels, 0, __ATOMIC_RELAXED);
    if (chains == 0) {
        return;
    }
    fprintf(stderr,
            "window: low effects: %llu shadows above 1x drawn with the levels at the PS2's sizes "
            "(%.1f Mpx of the levels' passes at the scene's scale not drawn); the path %s\n",
            (unsigned long long)chains, (double)texels / 1.0e6, stateWord());
}

void rd__lowfx_stats(char *out, size_t size)
{
    readMode();
    char how[256];
    howWords(how, sizeof(how));
    const bool now = s_lf.replay == g_rd.replayCounter;
    snprintf(out, size,
             "low effects: shadow levels at the PS2's sizes %s (%s; start-up check %s): %u "
             "shadows above 1x drawn at the PS2's sizes this replay; the run: %llu, %.2f Mpx of "
             "the levels' passes not drawn",
             stateWord(), how, s_lf.words[0] ? s_lf.words : "not run", now ? s_lf.rChains : 0u,
             (unsigned long long)s_lf.chains, (double)s_lf.texels / 1.0e6);
}
