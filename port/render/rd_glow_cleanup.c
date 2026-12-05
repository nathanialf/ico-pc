/* rd_glow_cleanup.c: the glow's cleanUpFB not drawn in a lamps picture
 * (what, why exact and where: rd_glow_cleanup.h). */
#include "rd_glow_cleanup.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_rc_words.h" /* RD_RC_DEFAULT_WORDS */
#include "rd_replay.h"

static const char *const kWhy[RD_GCLN_WHY_COUNT] = {
    "not drawn",
    "off",
    "its self-test has not passed",
    "not a LAMPS picture",
    "SCENE read between the clean-up and the paste, or the paste not rewriting its alpha",
};

const char *rd__glow_cleanup_why_text(int why)
{
    return why >= 0 && why < RD_GCLN_WHY_COUNT ? kWhy[why] : "?";
}

enum { GN_NOT_RUN = 0, GN_PASSED = 1, GN_FAILED = 2 };

static struct {
    int env, asked, force, test;
    char words[256];
    /* the scan's: the sprites, a read that blocks the picture */
    const RdCmd *c[RD_GLOW_CLEANUP_MAX];
    uint32_t ord[RD_GLOW_CLEANUP_MAX];
    uint32_t n;
    const char *block;
    /* the verdict of the replay that scanned (replay) */
    uint32_t replay;
    int why;
    bool would; /* the picture would skip them without the bench's force */
    uint64_t skipped, frames, kept, why_[RD_GCLN_WHY_COUNT];
    bool firstSaid, whySaid[RD_GCLN_WHY_COUNT];
} s_gn = {.env = -2, .asked = -1, .force = -1, .replay = UINT32_MAX};

/* the 10 s block's (__atomic: the render thread adds, the window's line takes) */
static struct {
    uint64_t skipped, frames, kept;
} s_blk;

static void blkAdd(uint64_t *v, uint64_t n)
{
    __atomic_fetch_add(v, n, __ATOMIC_RELAXED);
}

int rd__glow_cleanup_env(const char *env)
{
    if (env == NULL) {
        if (s_gn.env == -2) {
            const char *w = getenv("ICO_RD_GLOW_CLEANUP_SKIP"); /* the tests' word */
            s_gn.env = w ? rd__glow_cleanup_env(w) : -1;
        }
        return s_gn.env;
    }
    if (strcmp(env, "sabotage") == 0) {
        return 2;
    }
    if (strcmp(env, "1") == 0 || strcmp(env, "on") == 0) {
        return 1;
    }
    if (strcmp(env, "0") == 0 || strcmp(env, "off") == 0) {
        return 0;
    }
    return -1;
}

bool rd__glow_cleanup_asked(void)
{
    if (s_gn.asked < 0) {
        const int e = rd__glow_cleanup_env(NULL);
        const char *lr = getenv("ICO_LOSS_ROW");
        const bool lost = e < 0 && lr != NULL && strtol(lr, NULL, 10) > 0;
        s_gn.asked = (e >= 1 || (e < 0 && RD_GLOW_CLEANUP_DEFAULT)) && !lost ? 1 : 0;
        rd__log("glow clean-up skip: %s (%s): the glow's clean-up (two sprites of SCENE's alpha "
                "alone) not drawn in a lamps picture whose paste rewrites SCENE's alpha with "
                "nothing reading SCENE between them; on where its self-test finds SCENE's RGB "
                "the same bytes both ways and the alpha the same wherever the paste writes it",
                s_gn.asked ? "asked, held until its start-up self-test passes" : "off",
                e == 0                    ? "ICO_RD_GLOW_CLEANUP_SKIP=0"
                : e == 1                  ? "ICO_RD_GLOW_CLEANUP_SKIP=1"
                : e == 2                  ? "ICO_RD_GLOW_CLEANUP_SKIP=sabotage"
                : lost                    ? "the loss ladder: a start after a lost one"
                : RD_GLOW_CLEANUP_DEFAULT ? RD_RC_DEFAULT_WORDS
                                          : "the build's default");
    }
    return s_gn.asked != 0;
}

static bool sessionOn(void)
{
    return rd__glow_cleanup_asked() && s_gn.test == GN_PASSED;
}

static int switchWhy(void)
{
    if (s_gn.force >= 0) {
        return s_gn.force == 1 ? RD_GCLN_WHY_NONE : RD_GCLN_WHY_OFF;
    }
    if (!rd__glow_cleanup_asked()) {
        return RD_GCLN_WHY_OFF;
    }
    return s_gn.test == GN_PASSED ? RD_GCLN_WHY_NONE : RD_GCLN_WHY_TEST;
}

bool rd__glow_cleanup_on(void)
{
    return switchWhy() == RD_GCLN_WHY_NONE;
}

void rd__glow_cleanup_force(int v)
{
    s_gn.force = v < 0 ? -1 : (v ? 1 : 0);
}

int rd__glow_cleanup_test_state(const char **words)
{
    if (words) {
        *words = s_gn.words[0] ? s_gn.words : "not run";
    }
    return s_gn.test;
}

void rd__glow_cleanup_set_test(int state, const char *words)
{
    s_gn.test = state == 1 ? GN_PASSED : (state == 2 ? GN_FAILED : GN_NOT_RUN);
    snprintf(s_gn.words, sizeof(s_gn.words), "%s", words ? words : "");
}

/* ------------------------------------------------------------ the scan */

void rd__glow_cleanup_scan_begin(void)
{
    s_gn.n = 0;
    s_gn.block = NULL;
    s_gn.replay = UINT32_MAX;
}

void rd__glow_cleanup_note(const RdCmd *c, uint32_t ord)
{
    if (s_gn.n >= RD_GLOW_CLEANUP_MAX) {
        s_gn.block = s_gn.block ? s_gn.block : "more alpha-only sprites than the scan holds";
        return;
    }
    s_gn.c[s_gn.n] = c;
    s_gn.ord[s_gn.n] = ord;
    s_gn.n++;
}

void rd__glow_cleanup_forget(void)
{
    s_gn.n = 0; /* SCENE read after them: they are seen */
}

void rd__glow_cleanup_block(const char *why)
{
    s_gn.block = s_gn.block ? s_gn.block : why;
}

void rd__glow_cleanup_scan_end(bool glow, int plan, uint32_t frameNo)
{
    s_gn.replay = UINT32_MAX;
    if (!glow || s_gn.n == 0) {
        return; /* no glow, or no clean-up sprite before it */
    }
    const bool planOk = plan == RD_GLOW_LIGHT_LAMPS && s_gn.block == NULL;
    int why =
        !planOk ? (plan == RD_GLOW_LIGHT_LAMPS ? RD_GCLN_WHY_READ : RD_GCLN_WHY_PLAN) : switchWhy();
    if (rd__glow_cleanup_env(NULL) == 2 && switchWhy() == RD_GCLN_WHY_NONE) {
        why = RD_GCLN_WHY_NONE; /* the sabotage: whatever the plan and the reads */
    }
    s_gn.replay = g_rd.replayCounter;
    s_gn.why = why;
    s_gn.would = planOk && sessionOn();
    if (why == RD_GCLN_WHY_NONE) {
        s_gn.frames++;
        blkAdd(&s_blk.frames, 1);
        if (!s_gn.firstSaid) {
            s_gn.firstSaid = true;
            rd__log("glow clean-up skip: the first picture without its clean-up (frame %u, %u "
                    "sprites, commands %u to %u); reported once",
                    frameNo, s_gn.n, s_gn.ord[0], s_gn.ord[s_gn.n - 1]);
        }
        return;
    }
    s_gn.kept++;
    s_gn.why_[why]++;
    blkAdd(&s_blk.kept, 1);
    if (why != RD_GCLN_WHY_OFF && !(why == RD_GCLN_WHY_TEST && s_gn.test == GN_NOT_RUN) &&
        !s_gn.whySaid[why]) {
        s_gn.whySaid[why] = true;
        rd__log("glow clean-up skip: the clean-up drawn: %s%s%s (frame %u; reported once for "
                "this reason)",
                kWhy[why], why == RD_GCLN_WHY_READ && s_gn.block ? ": " : "",
                why == RD_GCLN_WHY_READ && s_gn.block ? s_gn.block : "", frameNo);
    }
}

bool rd__glow_cleanup_take(const RdCmd *c)
{
    if (s_gn.replay != g_rd.replayCounter) {
        return false;
    }
    bool mine = false;
    for (uint32_t i = 0; i < s_gn.n && !mine; i++) {
        mine = s_gn.c[i] == c && s_gn.ord[i] == g_rdStoreOrd;
    }
    if (!mine) {
        return false;
    }
    if (s_gn.why != RD_GCLN_WHY_NONE) {
        if (s_gn.force == 0 && s_gn.would) {
            g_rdPerf.rowReplaced++; /* the bench's row drew it */
        }
        return false;
    }
    if (s_gn.force == 1 && !s_gn.would) {
        g_rdPerf.rowReplaced++; /* the bench's row left it out */
    }
    s_gn.skipped++;
    blkAdd(&s_blk.skipped, 1);
    return true;
}

/* ------------------------------------------------------------ the lines */

void rd__glow_cleanup_line(void)
{
    const uint64_t skipped = __atomic_exchange_n(&s_blk.skipped, 0, __ATOMIC_RELAXED);
    const uint64_t frames = __atomic_exchange_n(&s_blk.frames, 0, __ATOMIC_RELAXED);
    const uint64_t keptN = __atomic_exchange_n(&s_blk.kept, 0, __ATOMIC_RELAXED);
    if (!frames && !keptN) {
        return;
    }
    rd__log("glow clean-up skip: %llu sprites not drawn in %llu pictures, %llu pictures drew "
            "their clean-up",
            (unsigned long long)skipped, (unsigned long long)frames, (unsigned long long)keptN);
}

void rd__glow_cleanup_text(char *out, size_t size)
{
    snprintf(out, size,
             "glow clean-up skip %s: %llu sprites not drawn in %llu pictures, %llu drawn (off "
             "%llu, test %llu, plan %llu, read %llu)",
             rd__glow_cleanup_on() ? "on" : "off", (unsigned long long)s_gn.skipped,
             (unsigned long long)s_gn.frames, (unsigned long long)s_gn.kept,
             (unsigned long long)s_gn.why_[RD_GCLN_WHY_OFF],
             (unsigned long long)s_gn.why_[RD_GCLN_WHY_TEST],
             (unsigned long long)s_gn.why_[RD_GCLN_WHY_PLAN],
             (unsigned long long)s_gn.why_[RD_GCLN_WHY_READ]);
}

void rd__glow_cleanup_counts(uint64_t *skipped, uint64_t *frames, uint64_t *kept)
{
    *skipped = s_gn.skipped;
    *frames = s_gn.frames;
    *kept = s_gn.kept;
}
