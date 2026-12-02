/* rd_glow_box.c: the glow's WORK2 into WORK0 in two passes: the switch, the
 * counts and the lines (rd_glow_box.h says what, why and why exact; the
 * passes are rd_aura_box.c's). */
#include "rd_glow_box.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h"

static const char *const kWhy[RD_GB_WHY_COUNT] = {
    "off",
    "a destination read, DATE, a depth target, a part mask or another entry",
    "WORK0 not at its GS size",
    "its pipelines missing",
    "no memory for ROWBOX",
};

static struct {
    int env;   /* -2 not read */
    int asked; /* -1 not read */
    int force; /* -1 none */
    uint64_t taken, kept, why[RD_GB_WHY_COUNT];
    uint32_t w, h;
    bool said[RD_GB_WHY_COUNT], saidTaken;
} s_gb = {.env = -2, .asked = -1, .force = -1};

/* the 10 s line's sums (the window's thread takes them) */
static struct {
    uint64_t taken, kept, why[RD_GB_WHY_COUNT];
} s_blk;

int rd__glow_box_env(void)
{
    if (s_gb.env == -2) {
        const char *e = getenv("ICO_RD_GLOW_BOX"); /* the tests' word: no config key */
        s_gb.env = e == NULL || e[0] == '\0'                      ? -1
                   : strcmp(e, "1") == 0 || strcmp(e, "on") == 0  ? 1
                   : strcmp(e, "0") == 0 || strcmp(e, "off") == 0 ? 0
                   : strcmp(e, "sabotage") == 0                   ? 2
                                                                  : -1;
        if (e != NULL && e[0] != '\0' && s_gb.env < 0) {
            rd__log("glow box: ICO_RD_GLOW_BOX=%s is none of 0, 1, sabotage: unset", e);
        }
    }
    return s_gb.env;
}

static bool asked(void)
{
    if (s_gb.asked < 0) {
        const int e = rd__glow_box_env();
        const char *lr = getenv("ICO_LOSS_ROW");
        const bool lost = e < 0 && lr != NULL && strtol(lr, NULL, 10) > 0;
        s_gb.asked = (e >= 1 || (e < 0 && RD_GLOW_BOX_DEFAULT)) && !lost ? 1 : 0;
        rd__log("glow box: %s (%s): the glow's WORK2 into WORK0 above 1x in two passes, the area "
                "box's rounded rows into a ROWBOX of its own (fx_aura_rows16_ps's 16 loads a "
                "texel, or fx_aura_rows_ps) then WORK0's sum of them (fx_aura_sum_ps), in place "
                "of fx_box9x13_ps's 117 loads a WORK0 texel: the aura's feedback read's two "
                "passes, the same bytes",
                s_gb.asked ? "on" : "off",
                e == 0                ? "ICO_RD_GLOW_BOX=0"
                : e == 1              ? "ICO_RD_GLOW_BOX=1"
                : e == 2              ? "ICO_RD_GLOW_BOX=sabotage"
                : lost                ? "the loss ladder: a start after a lost one"
                : RD_GLOW_BOX_DEFAULT ? "the build's default, on in a release"
                                      : "the build's default");
    }
    return s_gb.asked != 0;
}

bool rd__glow_box_wanted(void)
{
    if (s_gb.force >= 0) {
        return s_gb.force == 1;
    }
    return asked();
}

void rd__glow_box_force(int v)
{
    s_gb.force = v < 0 ? -1 : (v ? 1 : 0);
}

float rd__glow_box_sabotage_du(void)
{
    return rd__glow_box_env() == 2 && s_gb.force < 0 ? 16.0f : 0.0f;
}

bool rd__glow_box_kept(int why)
{
    if (why < 0 || why >= RD_GB_WHY_COUNT) {
        why = RD_GB_WHY_FORM;
    }
    s_gb.kept++;
    s_gb.why[why]++;
    __atomic_fetch_add(&s_blk.kept, 1u, __ATOMIC_RELAXED);
    __atomic_fetch_add(&s_blk.why[why], 1u, __ATOMIC_RELAXED);
    if (why != RD_GB_WHY_OFF && !s_gb.said[why]) {
        s_gb.said[why] = true;
        rd__log("glow box: the glow's WORK2 into WORK0 kept its one pass: %s, frame %u (reported "
                "once for this reason)",
                kWhy[why], g_rd.replayCounter);
    }
    return false;
}

void rd__glow_box_taken(uint32_t w, uint32_t h)
{
    s_gb.taken++;
    s_gb.w = w;
    s_gb.h = h;
    __atomic_fetch_add(&s_blk.taken, 1u, __ATOMIC_RELAXED);
    if (!s_gb.saidTaken) {
        s_gb.saidTaken = true;
        rd__log("glow box: the glow's WORK2 into WORK0 in two passes (ROWBOX %ux%u, then WORK0's "
                "sum), frame %u (reported once)",
                w, h, g_rd.replayCounter);
    }
}

void rd__glow_box_init(void)
{
    s_gb.taken = s_gb.kept = 0;
    memset(s_gb.why, 0, sizeof(s_gb.why));
    memset(s_gb.said, 0, sizeof(s_gb.said));
    s_gb.saidTaken = false;
    memset(&s_blk, 0, sizeof(s_blk));
}

void rd__glow_box_line(void)
{
    const uint64_t t = __atomic_exchange_n(&s_blk.taken, 0, __ATOMIC_RELAXED);
    const uint64_t k = __atomic_exchange_n(&s_blk.kept, 0, __ATOMIC_RELAXED);
    uint64_t w[RD_GB_WHY_COUNT];
    for (int i = 0; i < RD_GB_WHY_COUNT; i++) {
        w[i] = __atomic_exchange_n(&s_blk.why[i], 0, __ATOMIC_RELAXED);
    }
    if (t == 0 && k == w[RD_GB_WHY_OFF]) {
        return;
    }
    fprintf(stderr,
            "window: glow box: %llu of %llu glow reductions in two passes (ROWBOX %ux%u), %llu "
            "in one (%llu off, %llu form, %llu scale, %llu pipelines, %llu memory)\n",
            (unsigned long long)t, (unsigned long long)(t + k), s_gb.w, s_gb.h,
            (unsigned long long)k, (unsigned long long)w[RD_GB_WHY_OFF],
            (unsigned long long)w[RD_GB_WHY_FORM], (unsigned long long)w[RD_GB_WHY_SCALE],
            (unsigned long long)w[RD_GB_WHY_PIPES], (unsigned long long)w[RD_GB_WHY_MEMORY]);
}

void rd__glow_box_text(char *out, size_t size)
{
    snprintf(out, size,
             "glow box %s: %llu glow reductions in two passes, %llu in one (%llu form, %llu "
             "scale, %llu pipelines)",
             rd__glow_box_wanted() ? "on" : "off", (unsigned long long)s_gb.taken,
             (unsigned long long)s_gb.kept, (unsigned long long)s_gb.why[RD_GB_WHY_FORM],
             (unsigned long long)s_gb.why[RD_GB_WHY_SCALE],
             (unsigned long long)s_gb.why[RD_GB_WHY_PIPES]);
}

void rd__glow_box_counts(uint64_t *taken, uint64_t *kept)
{
    if (taken) {
        *taken = s_gb.taken;
    }
    if (kept) {
        *kept = s_gb.kept;
    }
}
