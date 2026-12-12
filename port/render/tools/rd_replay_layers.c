/* rd_replay_layers.c: rd_replay_tool's --layers (rd_replay_layers.h). */
#include "rd_replay_layers.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rhi.h"
#include "rhi_ledger.h"
#include "rd_layers_tag.h"

#define LAYER_PX 4377600.0 /* 3040x1440, the phone's Enhanced picture */

static struct {
    bool armed, taken;
    bool read[RHI_FRAMES_IN_FLIGHT];
    uint64_t *counts[RHI_FRAMES_IN_FLIGHT];
} s_l;

/* the list and the command being drawn (rd_layers_tag.h) */
static int tagList(void)
{
    return rd_layers_tag(rd__replay_list(), g_rdDrawOwner ? g_rdDrawOwner - 1u : g_rdStoreOrd);
}

void rd_replay_layers_arm(void)
{
    s_l.armed = true;
    g_rhiLedgerLayers = true;
    rhi_ledger_set_tagger(tagList);
}

bool rd_replay_layers_armed(void)
{
    return s_l.armed;
}

void rd_replay_layers_take(void)
{
    if (!s_l.armed) {
        return;
    }
    /* each slot recycled in turn: its counts are then rhi_read_occlusion's */
    for (uint32_t k = 0; k < RHI_FRAMES_IN_FLIGHT; k++) {
        rd__wait_frame();
        const uint32_t s = rhi_frame_slot();
        if (s >= RHI_FRAMES_IN_FLIGHT || s_l.read[s]) {
            continue;
        }
        s_l.counts[s] = calloc(RHI_MAX_OCCLUSION, sizeof(uint64_t));
        if (s_l.counts[s]) {
            const uint32_t n = rhi_read_occlusion(s_l.counts[s], RHI_MAX_OCCLUSION);
            for (uint32_t i = n; i < RHI_MAX_OCCLUSION; i++) {
                s_l.counts[s][i] = RHI_OCCLUSION_NONE;
            }
            s_l.read[s] = true;
        }
    }
    s_l.taken = true;
    g_rhiLedgerLayers = false; /* the next pictures without queries */
}

static const char *const k_unit[RD_LU_COUNT] = {
    [RD_LU_LIST0] = "list 0",
    [RD_LU_LISTS12] = "lists 1-2",
    [RD_LU_VOLUMES] = "shadow volumes (stencil, no colour)",
    [RD_LU_SHADOW_CHAIN] = "shadow count, levels, DATE snapshot",
    [RD_LU_SHADOW_COMP] = "shadow composites",
    [RD_LU_FOG] = "fog (and its flat tint)",
    [RD_LU_LIST3_OTHER] = "list 3 other",
    [RD_LU_SHEETS] = "lists 4-6 sheets",
    [RD_LU_CRACK] = "crack fill",
    [RD_LU_AURA] = "aura",
    [RD_LU_GLOW] = "glow",
    [RD_LU_MOTION_BLUR] = "motion blur",
    [RD_LU_SOFTEN] = "softening",
    [RD_LU_LIST7_10] = "lists 7-10 other",
    [RD_LU_LIST11] = "list 11",
    [RD_LU_REDUCTION] = "reduction",
    [RD_LU_PRESENT] = "present",
    [RD_LU_2D] = "2D",
    [RD_LU_OTHER] = "other",
};

const char *rd_layers_unit_name(int unit)
{
    return unit >= 0 && unit < RD_LU_COUNT ? k_unit[unit] : "?";
}

static bool starts(const char *s, const char *p)
{
    return strncmp(s, p, strlen(p)) == 0;
}

int rd_layers_unit(const char *label, const char *fs, int list)
{
    if (!label) {
        label = "";
    }
    if (!fs) {
        fs = "";
    }
    if (starts(label, "crack fill")) {
        return RD_LU_CRACK;
    }
    if (starts(label, "glow")) {
        return RD_LU_GLOW;
    }
    if (starts(label, "aura")) {
        return RD_LU_AURA;
    }
    if (starts(label, "motion blur")) {
        return RD_LU_MOTION_BLUR;
    }
    if (list == 11) {
        return RD_LU_LIST11; /* list 11's draws in the softening's pass too */
    }
    if (starts(label, "soften")) {
        return RD_LU_SOFTEN;
    }
    if (starts(label, "reduction")) {
        return RD_LU_REDUCTION;
    }
    if (starts(label, "present") || starts(label, "window")) {
        return RD_LU_PRESENT;
    }
    if (strstr(fs, "reduce") != NULL) {
        return RD_LU_REDUCTION; /* DISPLAY drawn on demand at a replay's start */
    }
    if (starts(label, "shadow count") || starts(label, "DATE snapshot") ||
        strstr(label, "SHADOW") != NULL) {
        return RD_LU_SHADOW_CHAIN;
    }
    if (strstr(fs, "date_clear") != NULL) {
        return RD_LU_VOLUMES;
    }
    if (strstr(fs, "date_gt") != NULL || strstr(fs, "comp") != NULL) {
        return RD_LU_SHADOW_COMP;
    }
    if (strstr(fs, "fog") != NULL || strstr(fs, "flat") != NULL) {
        return RD_LU_FOG;
    }
    switch (list) {
    case 0:
        return RD_LU_LIST0;
    case 1:
    case 2:
        return RD_LU_LISTS12;
    case 3:
        return RD_LU_LIST3_OTHER;
    case 4:
    case 5:
    case 6:
        return RD_LU_SHEETS;
    case 7:
    case 8:
    case 9:
    case 10:
        return RD_LU_LIST7_10;
    case 11:
        return RD_LU_LIST11;
    default:
        break;
    }
    if (starts(label, "2D")) {
        return RD_LU_2D;
    }
    return RD_LU_OTHER;
}

void rd_replay_layers_print(const char *dump, const RdFrame *rf)
{
    if (!s_l.taken) {
        printf("%s: layers: not measured (the queries were not read)\n", dump);
        return;
    }
    const uint32_t n = rhi_ledger_draws(1u, NULL, 0);
    RhiLedgerDrawInfo *d = n ? calloc(n, sizeof(*d)) : NULL;
    if (n && !d) {
        return;
    }
    rhi_ledger_draws(1u, d, n);
    double passed[RD_LU_COUNT] = {0}, box[RD_LU_COUNT] = {0};
    uint32_t draws[RD_LU_COUNT] = {0}, unread = 0;
    uint32_t counts[RD_LIST_COUNT];
    for (int l = 0; l < RD_LIST_COUNT; l++) {
        counts[l] = rf ? rf->lists[l].count : 0u;
    }
    const int first = rf ? rd__first_list((int)rf->keep) : 0;
    for (uint32_t i = 0; i < n; i++) {
        const RhiLedgerDrawInfo *e = &d[i];
        const char *label = rhi_ledger_pass_label(e->pass);
        const int list = rd_layers_tag_list(e->tag);
        const int u = rd_layers_unit(label, e->fs, list);
        uint64_t px = RHI_OCCLUSION_NONE;
        if (e->query >= 0 && e->slot < RHI_FRAMES_IN_FLIGHT && s_l.counts[e->slot]) {
            px = s_l.counts[e->slot][e->query];
        }
        const double area = (double)e->box.w * (double)e->box.h;
        draws[u]++;
        box[u] += area;
        if (px != RHI_OCCLUSION_NONE) {
            passed[u] += (double)px;
        } else if (strcmp(e->fs, "(no raster)") != 0) {
            unread++;
        }
        /* the command that drew it, as the --list lines number it */
        char cmd[48];
        const int64_t ci = rf ? rd_layers_tag_cmd(e->tag, counts, RD_LIST_COUNT, first) : -1;
        if (ci < 0) {
            snprintf(cmd, sizeof(cmd), "-");
        } else if ((uint64_t)ci >= counts[list]) {
            snprintf(cmd, sizeof(cmd), "%d:end", list); /* after the list's last command */
        } else {
            snprintf(cmd, sizeof(cmd), "%d:%lld", list, (long long)ci);
        }
        char pxs[32];
        if (px == RHI_OCCLUSION_NONE) {
            snprintf(pxs, sizeof(pxs), "-");
        } else {
            snprintf(pxs, sizeof(pxs), "%llu (%.3f)", (unsigned long long)px,
                     (double)px / LAYER_PX);
        }
        printf("%s: layers: pass %u draw %u: %s, list %d, %s, %u %s, %s%s%s%s, box %ux%u at %d,%d "
               "(%.3f), passed %s, unit %s, command %s\n",
               dump, e->pass, e->draw, label, list, e->fs, e->vertices,
               e->indexed ? "indices" : "vertices",
               e->blend ? "blends" : (e->writeMask ? "writes" : "no colour"),
               e->depthTest ? ", depth-tested" : "", e->depthWrite ? ", depth written" : "",
               e->stencilTest ? ", stencil-tested" : "", e->box.w, e->box.h, e->box.x, e->box.y,
               area / LAYER_PX, pxs, k_unit[u], cmd);
    }
    double tp = 0.0, tb = 0.0;
    for (int u = 0; u < RD_LU_COUNT; u++) {
        if (!draws[u]) {
            continue;
        }
        if (u != RD_LU_VOLUMES && u != RD_LU_OTHER) {
            tp += passed[u]; /* colour layers alone */
            tb += box[u];
        }
        printf("%s: layers: unit %s: %u draws, %.2f layers written or blended (%.0f px), boxes "
               "%.2f\n",
               dump, k_unit[u], draws[u], passed[u] / LAYER_PX, passed[u], box[u] / LAYER_PX);
    }
    printf("%s: layers: total %.2f full-screen colour layers written or blended (of 4,377,600 "
           "px; the volumes' stencil and the pre-pass apart), boxes %.2f, %u draws, %u not "
           "counted\n",
           dump, tp / LAYER_PX, tb / LAYER_PX, n, unread);
    free(d);
}
