/* rd_ro_stencil.c: SCENE's read-only pass leaves its stencil untouched
 * (rd_ro_stencil.h). */
#include "rd_ro_stencil.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h"
#include "rhi_pass_crumb.h" /* the backend's record of the open pass (the guard) */
#include "rd_device_rows.h" /* rd__device_value: the row mali's RO_STENCIL_OFF */

static const char *const kWhy[RD_ROS_WHY_COUNT] = {
    [RD_ROS_UNTOUCHED] = "untouched",
    [RD_ROS_CAP] = "the device has no form (load op NONE or the layout)",
    [RD_ROS_OFF] = "off",
    [RD_ROS_LIVE] = "its stencil window open",
};

const char *rd__ro_stencil_why_text(int why)
{
    return why >= 0 && why < RD_ROS_WHY_COUNT ? kWhy[why] : "?";
}

static const char *const kForm[RD_ROS_FORM_COUNT] = {
    [RD_ROS_FORM_NONE] = "none",
    [RD_ROS_FORM_LOAD_NONE] = "load op none",
    [RD_ROS_FORM_LAYOUT] = "layout",
};

const char *rd__ro_stencil_form_text(int form)
{
    return form >= 0 && form < RD_ROS_FORM_COUNT ? kForm[form] : "?";
}

/* ------------------------------------------------------------ the form */

int rd__ro_stencil_form(bool loadOpNone, bool attachRo, int env)
{
    if (env == 3) {
        return attachRo ? RD_ROS_FORM_LAYOUT : RD_ROS_FORM_NONE; /* the tests' forced fallback */
    }
    return loadOpNone ? RD_ROS_FORM_LOAD_NONE : attachRo ? RD_ROS_FORM_LAYOUT : RD_ROS_FORM_NONE;
}

/* ------------------------------------------------------------ the rule */

int rd__ro_stencil_rule(bool cap, int env, bool live)
{
    if (!cap) {
        return RD_ROS_CAP;
    }
    if (env == 0) {
        return RD_ROS_OFF;
    }
    if (live && env != 2) {
        return RD_ROS_LIVE; /* the sabotage leaves a live count untouched too */
    }
    return RD_ROS_UNTOUCHED;
}

bool rd__ro_stencil_violates(bool untouched, bool hasDepth, uint8_t stencilMode)
{
    return untouched && hasDepth && stencilMode != RD_STENCIL_OFF;
}

/* ------------------------------------------------------------ the state */

static struct {
    int env; /* -2 not read */
    int force;
    bool said;
    uint32_t replay; /* the replay the counts below are of */
    uint32_t untouched, loaded, guard;
    int why;
    uint64_t texels;
    bool guardSaid;
} s_rs = {-2, -1, false, 0, 0, 0, 0, RD_ROS_UNTOUCHED, 0, false};

/* the 10 s window's sums */
static struct {
    uint64_t untouched, texels, guard;
    uint64_t why[RD_ROS_WHY_COUNT];
} s_blk;

int rd__ro_stencil_env(void)
{
    if (s_rs.env == -2) {
        const char *e = getenv("ICO_RD_RO_STENCIL"); /* the tests' word: no config key */
        s_rs.env = e == NULL || e[0] == '\0'                      ? -1
                   : strcmp(e, "1") == 0 || strcmp(e, "on") == 0  ? 1
                   : strcmp(e, "0") == 0 || strcmp(e, "off") == 0 ? 0
                   : strcmp(e, "sabotage") == 0                   ? 2
                   : strcmp(e, "layout") == 0                     ? 3
                                                                  : -1;
        if (e != NULL && e[0] != '\0' && s_rs.env < 0) {
            rd__log("ro stencil: ICO_RD_RO_STENCIL=%s is none of 0, 1, sabotage, layout: unset", e);
        }
    }
    return s_rs.env;
}

void rd__ro_stencil_force(int v)
{
    s_rs.force = v < 0 ? -1 : (v ? 1 : 0);
}

/* the form the device takes (rd__ro_stencil_form) */
static int form(void)
{
    if (!g_rd.hasDevice) {
        return RD_ROS_FORM_NONE;
    }
    const RhiLimits *l = rhi_limits();
    return rd__ro_stencil_form(l->loadOpNone, l->stencilAttachRo, rd__ro_stencil_env());
}

static bool cap(void)
{
    return form() != RD_ROS_FORM_NONE;
}

/* held back by the device table (RO_STENCIL_OFF, the row mali: the read-only
   depth forms resemble that device's loss history, docs/port/DEVICE_TABLE.md)
   where no test word decides */
static bool held(void)
{
    return rd__ro_stencil_env() < 0 && g_rd.hasDevice &&
           rd__device_value(RHI_DC_RO_STENCIL_OFF) != 0;
}

/* the env as the rule takes it: the bench's force first, then the device
   table's hold (off) */
static int envNow(void)
{
    const int env = rd__ro_stencil_env();
    if (s_rs.force >= 0) {
        return env == 2 && s_rs.force ? 2 : s_rs.force;
    }
    return held() ? 0 : env;
}

void rd__ro_stencil_start(void)
{
    if (s_rs.said) {
        return;
    }
    s_rs.said = true;
    const int env = rd__ro_stencil_env();
    const int f = form();
    rd__log("ro stencil: a read-only pass's stencil (the shadow count's, read before it) not "
            "loaded (the same picture): %s; form %s",
            !cap()     ? "off (the device has neither the load op NONE nor the layout "
                         "DEPTH_READ_ONLY_STENCIL_ATTACHMENT_OPTIMAL: the stencil loaded)"
            : env == 0 ? "off (ICO_RD_RO_STENCIL=0)"
            : held()   ? ("off (the device table's RO_STENCIL_OFF, row mali: held back on this "
                          "device, the stencil loaded as before)")
            : env == 2 ? "sabotage (ICO_RD_RO_STENCIL=sabotage: a live count untouched too)"
            : env == 1 ? "on (ICO_RD_RO_STENCIL=1)"
            : env == 3 ? "on (ICO_RD_RO_STENCIL=layout: the layout form forced)"
                       : "on (the build's default)",
            f == RD_ROS_FORM_LOAD_NONE
                ? "load op none (LOAD_OP_NONE and STORE_OP_NONE: the stencil's bytes kept)"
            : f == RD_ROS_FORM_LAYOUT
                ? "layout (DEPTH_READ_ONLY_STENCIL_ATTACHMENT_OPTIMAL, the stencil's load "
                  "DONT_CARE: its contents discarded, no later reader before the next shadow "
                  "reset's clear)"
                : "none");
}

static void countsFresh(void)
{
    if (s_rs.replay != g_rd.replayCounter) {
        s_rs.replay = g_rd.replayCounter;
        s_rs.untouched = s_rs.loaded = s_rs.guard = 0;
        s_rs.why = RD_ROS_UNTOUCHED;
        s_rs.texels = 0;
    }
}

void rd__ro_stencil_pass(void *pv)
{
    RhiRenderPassDesc *p = pv;
    if (!p || !p->depth.texture.id || !p->depth.readOnlyDepth) {
        return;
    }
    rd__ro_stencil_start();
    countsFresh();
    const bool live = rd__stencil_live(rd__replay_stencil(), p->depth.texture.id);
    const int why = rd__ro_stencil_rule(cap(), envNow(), live);
    const uint64_t texels = (uint64_t)p->width * p->height;
    __atomic_add_fetch(&s_blk.why[why], 1, __ATOMIC_RELAXED);
    if (why != RD_ROS_UNTOUCHED) {
        s_rs.loaded++;
        s_rs.why = why;
        if (s_rs.force == 0 && rd__ro_stencil_rule(cap(), 1, live) == RD_ROS_UNTOUCHED) {
            g_rdPerf.rowReplaced++; /* the bench's off row: a pass it kept loading */
        }
        return;
    }
    if (form() == RD_ROS_FORM_LAYOUT) {
        p->depth.stencilDiscard = true; /* the stencil writable, its load DONT_CARE */
    } else {
        p->depth.stencilUntouched = true;
    }
    s_rs.untouched++;
    s_rs.texels += texels;
    __atomic_add_fetch(&s_blk.untouched, 1, __ATOMIC_RELAXED);
    __atomic_add_fetch(&s_blk.texels, texels, __ATOMIC_RELAXED);
    if (s_rs.force == 1) {
        g_rdPerf.rowReplaced++; /* the bench's on row: a pass it left untouched */
    }
}

void rd__ro_stencil_bind(const void *kv)
{
    const RdPipeKeyInt *k = kv;
    const RhiPassCrumb *b = rhi_pass_crumb_last();
    if (!k || !b || b->phase != RHI_PASS_CRUMB_BEGUN ||
        !rd__ro_stencil_violates(b->stencilNone != 0, k->depthFmt != RHI_FMT_UNKNOWN,
                                 k->gs.stencil)) {
        return;
    }
    countsFresh();
    s_rs.guard++;
    __atomic_add_fetch(&s_blk.guard, 1, __ATOMIC_RELAXED);
    if (!s_rs.guardSaid) {
        s_rs.guardSaid = true;
        rd__log("ro stencil: a pipeline with a stencil mode (%u) bound in a pass whose stencil is "
                "untouched (pass %llu, frame %u): the rule's premise broken (reported once)",
                (unsigned)k->gs.stencil, (unsigned long long)b->seq, g_rd.replayCounter);
    }
}

/* ------------------------------------------------------------ the lines */

void rd__ro_stencil_replay(uint32_t *untouched, uint32_t *loaded, int *why, uint64_t *texels,
                           uint32_t *guard)
{
    const bool now = s_rs.replay == g_rd.replayCounter;
    *untouched = now ? s_rs.untouched : 0u;
    *loaded = now ? s_rs.loaded : 0u;
    *why = now ? s_rs.why : RD_ROS_UNTOUCHED;
    *texels = now ? s_rs.texels : 0u;
    *guard = now ? s_rs.guard : 0u;
}

int rd__ro_stencil_text(char *buf, size_t n)
{
    uint32_t u, l, g;
    int why;
    uint64_t t;
    rd__ro_stencil_replay(&u, &l, &why, &t, &g);
    return snprintf(buf, n,
                    "ro stencil %s: %u read-only passes left their stencil untouched (%llu "
                    "stencil texels not loaded), %u loaded%s%s; %u guard; form %s",
                    cap() && envNow() != 0 ? "on" : "off", u, (unsigned long long)t, l,
                    l ? ", the last: " : "", l ? rd__ro_stencil_why_text(why) : "", g,
                    rd__ro_stencil_form_text(form()));
}

void rd__ro_stencil_line(void)
{
    const uint64_t u = __atomic_exchange_n(&s_blk.untouched, 0, __ATOMIC_RELAXED);
    const uint64_t t = __atomic_exchange_n(&s_blk.texels, 0, __ATOMIC_RELAXED);
    const uint64_t g = __atomic_exchange_n(&s_blk.guard, 0, __ATOMIC_RELAXED);
    uint64_t why[RD_ROS_WHY_COUNT];
    uint64_t loaded = 0;
    for (int i = 0; i < RD_ROS_WHY_COUNT; i++) {
        why[i] = __atomic_exchange_n(&s_blk.why[i], 0, __ATOMIC_RELAXED);
        loaded += i ? why[i] : 0u;
    }
    if (u + loaded + g == 0) {
        return;
    }
    char whyText[300] = "";
    size_t at = 0;
    for (int i = 1; i < RD_ROS_WHY_COUNT; i++) {
        if (!why[i]) {
            continue;
        }
        const int m = snprintf(whyText + at, sizeof(whyText) - at, "%s%llu %s", at ? ", " : " (",
                               (unsigned long long)why[i], kWhy[i]);
        if (m < 0 || (size_t)m >= sizeof(whyText) - at) {
            break;
        }
        at += (size_t)m;
    }
    fprintf(stderr,
            "window: ro stencil: %llu read-only passes left their stencil untouched (%llu stencil "
            "texels not loaded), %llu loaded%s%s; %llu guard\n",
            (unsigned long long)u, (unsigned long long)t, (unsigned long long)loaded, whyText,
            at ? ")" : "", (unsigned long long)g);
}
