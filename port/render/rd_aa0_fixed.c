/* rd_aa0_fixed.c: the softening's SCENE into AA0 by the area box's taps
 * loaded at fixed offsets (rd_aa0_fixed.h says what, why and why exact). */
#include "rd_aa0_fixed.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_a1x_form.h"    /* the fixed taps' entries and their self-test */
#include "rd_a1x_hw.h"      /* rd__a1x_hw_on */
#include "rd_device_rows.h" /* rd__device_value: AA0_FIXED */
#include "rd_replay.h"
#include "shader_consts.h"

static struct {
    int env;   /* -2 not read */
    int asked; /* -1 not read */
    int force; /* -1 none */
    int test;  /* -1 not run, 0 failed or not run with a reason, 1 passed */
    char words[240];
    bool inSelftest, saidDrawn;
    uint64_t drawn;
} s_af = {.env = -2, .asked = -1, .force = -1, .test = -1};

static uint64_t s_afBlock; /* drawn since the last 10 s line */

int rd__aa0_fixed_env(void)
{
    if (s_af.env == -2) {
        const char *e = getenv("ICO_RD_AA0_FIXED"); /* the tests' word: no config key */
        s_af.env = e == NULL || e[0] == '\0'                      ? -1
                   : strcmp(e, "1") == 0 || strcmp(e, "on") == 0  ? 1
                   : strcmp(e, "0") == 0 || strcmp(e, "off") == 0 ? 0
                   : strcmp(e, "sabotage") == 0                   ? 2
                                                                  : -1;
        if (e != NULL && e[0] != '\0' && s_af.env < 0) {
            rd__log("aa0 fixed: ICO_RD_AA0_FIXED=%s is none of 0, 1, sabotage: unset", e);
        }
    }
    return s_af.env;
}

bool rd__aa0_fixed_asked(void)
{
    if (s_af.asked < 0) {
        const int e = rd__aa0_fixed_env();
        const bool row = e < 0 && rd__device_value(RHI_DC_AA0_FIXED) != 0;
        const bool rc = e < 0 && !row && RD_AA0_FIXED_RC_DEFAULT;
        const char *lr = getenv("ICO_LOSS_ROW");
        const bool lost = e < 0 && lr != NULL && strtol(lr, NULL, 10) > 0;
        s_af.asked = (e >= 1 || row || rc) && !lost ? 1 : 0;
        rd__log("aa0 fixed: %s (%s): the softening's SCENE into AA0 above 1x by sprite_a1x_ps "
                "with the area box's taps loaded at fixed offsets from one texel over a window "
                "of 9 x 8 or 13 x 8 taps, the loops unrolled, held to the same bytes as the box "
                "by loads",
                s_af.asked ? "asked, held until its start-up self-test passes" : "off",
                e == 0   ? "ICO_RD_AA0_FIXED=0"
                : e == 1 ? "ICO_RD_AA0_FIXED=1"
                : e == 2 ? "ICO_RD_AA0_FIXED=sabotage"
                : lost   ? "the loss ladder: a start after a lost one"
                : row    ? "the device table's AA0_FIXED"
                : rc     ? "the build's default, on in a release"
                         : "the build's default");
    }
    return s_af.asked != 0;
}

bool rd__aa0_fixed_on(void)
{
    if (s_af.force >= 0) {
        return s_af.force == 1 && s_af.test == 1;
    }
    return rd__aa0_fixed_asked() && s_af.test == 1;
}

void rd__aa0_fixed_force(int v)
{
    s_af.force = v < 0 ? -1 : (v ? 1 : 0);
}

int rd__aa0_fixed_test_state(const char **words)
{
    if (words) {
        *words = s_af.words[0] ? s_af.words : "not run";
    }
    return s_af.test;
}

bool rd__aa0_fixed_due(const RdTargetRec *tc, uint32_t tfmt)
{
    if (!tc || tfmt != 0u || s_af.inSelftest || !rd__aa0_fixed_on() || !rd__a1x_hw_on() ||
        tc != rd__target_rec(rd_target(RD_TARGET_AA0).id)) {
        return false;
    }
    s_af.drawn++;
    __atomic_fetch_add(&s_afBlock, 1u, __ATOMIC_RELAXED);
    if (!s_af.saidDrawn) {
        s_af.saidDrawn = true;
        rd__log("aa0 fixed: the softening's SCENE into AA0 (%ux%u) drawn with the box's taps at "
                "fixed offsets, frame %u (reported once)",
                tc->tw, tc->th, g_rd.replayCounter);
    }
    return true;
}

uint64_t rd__aa0_fixed_drawn(void)
{
    return s_af.drawn;
}

void rd__aa0_fixed_line(void)
{
    const uint64_t n = __atomic_exchange_n(&s_afBlock, 0, __ATOMIC_RELAXED);
    if (n == 0) {
        return;
    }
    fprintf(stderr,
            "window: aa0 fixed: %llu of the softening's SCENE into AA0 drawn with the box's taps "
            "at fixed offsets (the run: %llu)\n",
            (unsigned long long)n, (unsigned long long)s_af.drawn);
}

/* ------------------------------------------------------------ the self-test
 * The fixed taps are three entries of their own (rd_a1x_form.c: each at one
 * of the Pixel 4 XL's logged steps); the forms' self-test draws each against
 * sprite_a1x_ps's loads at its steps, byte for byte.  Passed where all three
 * passed. */
static bool afFail(const char *words)
{
    s_af.test = 0;
    snprintf(s_af.words, sizeof(s_af.words), "%s", words);
    rd__log("aa0 fixed: off for the run (self-test %s): the box by its loops", s_af.words);
    return false;
}

bool rd__aa0_fixed_selftest(void)
{
    if (!g_rd.inited || !g_rd.hasDevice || !rd__aa0_fixed_asked()) {
        return true; /* not asked here: nothing to check */
    }
    (void)rd__a1x_form_selftest(); /* once a renderer: the entries' */
    static const char *const kStep[3] = {"240x206", "239x180", "380x161"};
    for (int f = RD_A1XF_FIX240; f <= RD_A1XF_FIX380; f++) {
        const char *w = NULL;
        if (rd__a1x_form_test_state(f, &w) != 1) {
            char words[240];
            snprintf(words, sizeof(words), "%s (the entry at %s)", w ? w : "not run",
                     kStep[f - RD_A1XF_FIX240]);
            return afFail(words);
        }
    }
    s_af.test = 1;
    snprintf(s_af.words, sizeof(s_af.words),
             "passed: the entries at 240x206, 239x180 and 380x161 the same bytes as "
             "sprite_a1x_ps's loads, three forms each");
    rd__log("aa0 fixed: %s (self-test %s)", rd__aa0_fixed_asked() ? "on" : "off", s_af.words);
    return true;
}
