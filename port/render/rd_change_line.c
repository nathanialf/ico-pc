/* rd_change_line.c: a display change's one line (rd_change_line.h). */
#include "rd_change_line.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "rd_internal.h"

/* the change's, written by the game's thread with the render thread idle and
   read by the one that replays once s_waits is set */
static struct {
    double t0, tEnd, targetsMs, pipesMs;
    float wasSx, wasSy;
    bool targets;
    uint32_t pipes;
    RdDisplayChecks ck;
} s_chg;

static double s_tookMs = -1.0; /* the last whole change's (rd_display_change_ms) */

static double s_sumMs; /* every change's since rd_display_change_take_ns; the game's thread */

static int s_waits; /* a change's line waits for its first picture */

static void line(double pictureMs)
{
    char ck[160] = "0 checks", pic[80];
    const RdTargetRec *t = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
    if (s_chg.ck.run + s_chg.ck.kept > 0u) {
        snprintf(ck, sizeof(ck), "%u checks %.1f ms (%u run, %u kept; the longest: %s %.1f ms)",
                 s_chg.ck.run + s_chg.ck.kept, s_chg.ck.ms, s_chg.ck.run, s_chg.ck.kept,
                 s_chg.ck.longest != NULL ? s_chg.ck.longest : "none", s_chg.ck.longestMs);
    }
    if (pictureMs >= 0.0) {
        snprintf(pic, sizeof(pic), "the first picture %.1f ms after it", pictureMs);
    } else {
        snprintf(pic, sizeof(pic), "no picture before the next change");
    }
    rd__log("display change: scene %gx%g -> %gx%g (%ux%u texels), %.1f ms before its first "
            "picture: targets %.1f ms, %u pipelines %.1f ms, %s; %s",
            (double)s_chg.wasSx, (double)s_chg.wasSy, (double)g_rd.sceneSx, (double)g_rd.sceneSy,
            t ? t->tw : 0u, t ? t->th : 0u, s_chg.tEnd - s_chg.t0, s_chg.targetsMs, s_chg.pipes,
            s_chg.pipesMs, ck, pic);
}

void rd__change_begin(void)
{
    if (__atomic_exchange_n(&s_waits, 0, __ATOMIC_ACQ_REL)) {
        line(-1.0);
    }
    memset(&s_chg, 0, sizeof(s_chg));
    s_chg.t0 = rd__now_ms();
    s_chg.wasSx = g_rd.sceneSx;
    s_chg.wasSy = g_rd.sceneSy;
}

void rd__change_targets(void)
{
    s_chg.targets = true;
    s_chg.targetsMs = rd__now_ms() - s_chg.t0;
}

void rd__change_pipelines(uint32_t made, double ms)
{
    s_chg.pipes += made;
    s_chg.pipesMs += ms;
}

void rd__change_checks(const RdDisplayChecks *c)
{
    s_chg.ck = *c;
}

void rd__change_end(void)
{
    s_chg.tEnd = rd__now_ms();
    s_sumMs += s_chg.tEnd - s_chg.t0;
    if (s_chg.targets && s_chg.ck.run + s_chg.ck.kept > 0u) {
        s_tookMs = s_chg.tEnd - s_chg.t0; /* before the checks' first round it says nothing */
    }
    if (s_chg.targets || s_chg.pipes > 0u || s_chg.ck.run + s_chg.ck.kept > 0u) {
        __atomic_store_n(&s_waits, 1, __ATOMIC_RELEASE);
    }
}

double rd_display_change_ms(void)
{
    return s_tookMs;
}

uint64_t rd_display_change_take_ns(void)
{
    const double ms = s_sumMs;
    s_sumMs = 0.0;
    return ms > 0.0 ? (uint64_t)(ms * 1e6) : 0u;
}

void rd__change_forget(void)
{
    __atomic_store_n(&s_waits, 0, __ATOMIC_RELEASE);
    s_tookMs = -1.0;
}

void rd__change_picture(void)
{
    if (__atomic_load_n(&s_waits, __ATOMIC_ACQUIRE) &&
        __atomic_exchange_n(&s_waits, 0, __ATOMIC_ACQ_REL)) {
        line(rd__now_ms() - s_chg.tEnd);
    }
}
