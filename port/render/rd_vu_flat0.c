/* rd_vu_flat0.c: the main vertex shader's flat outputs at the provoking
 * corner, the tests' switch and the start line (rd_vu_flat0.h says what
 * and why). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "attempt_ledger.h"
#include "rd_gles.h"
#include "rd_internal.h"
#include "rd_vu_flat0.h"

/* RhiLimits.provokingLast of the device (file end) */
static bool flat0Last(void);

bool rd_vu_flat0_word(const char *e, bool *bad)
{
    if (bad) {
        *bad = false;
    }
    if (e == NULL || e[0] == '\0' || strcmp(e, "1") == 0) {
        return true;
    }
    if (strcmp(e, "0") == 0) {
        return false;
    }
    if (bad) {
        *bad = true;
    }
    return true;
}

int rd_vu_flat0_line(char *buf, size_t size, bool on, const char *missing)
{
    if (on) {
        return snprintf(
            buf, size,
            "VU flat outputs: provoking corner only (%u loads a corner-0 invocation, %u "
            "at the others: the planes read at the triangle's first corner alone, its "
            "provoking vertex on every backend; the later bias's own corner not read "
            "twice)%s%s%s",
            RD_VU_FLAT0_LOADS_FIRST, RD_VU_FLAT0_LOADS_OTHER,
            missing ? "; ICO_RD_VU_FLAT0=0 asked, but " : "", missing ? missing : "",
            missing ? " could not be made" : "");
    }
    return snprintf(buf, size,
                    "VU flat outputs: every corner (ICO_RD_VU_FLAT0=0, the tests' twins "
                    "vu_all_main_vs and vu_merge_all_main_vs: %u loads an invocation)",
                    RD_VU_FLAT0_LOADS_ALL);
}

void rd__vu_flat0_init(void)
{
    const char *e = getenv("ICO_RD_VU_FLAT0");
    bool bad = false;
    const bool asked = rd_vu_flat0_word(e, &bad);
    if (bad) {
        rd__log("VU flat outputs: ICO_RD_VU_FLAT0=%s is not 0 or 1: 1", e);
    }
    /* a device that takes a flat output from the triangle's last corner
       (OpenGL ES): the twins, every corner computing the planes, whatever
       the switch says (the shipped build leaves corner 2's lanes empty) */
    const bool last = flat0Last();
    const bool on = asked && !last;
    const char *missing = NULL;
    if (!on) {
        RhiShader *mainVs = &g_rd.vs[RD_VS_VU_MAIN];
        RhiShader *mergeVs = &g_rd.vsMerge[RD_VS_VU_MAIN];
        const bool hasMain = mainVs->id != 0, hasMerge = mergeVs->id != 0;
        rhi_plan_shaders((hasMain ? 1u : 0u) + (hasMerge ? 1u : 0u));
        RhiShader all = {0}, mergeAll = {0};
        if (hasMain) {
            all = rd__make_shader("vu_all_main_vs");
            missing = all.id ? NULL : "vu_all_main_vs";
        }
        if (hasMerge && !missing) {
            mergeAll = rd__make_shader("vu_merge_all_main_vs");
            missing = mergeAll.id ? NULL : "vu_merge_all_main_vs";
        }
        if (missing) {
            /* the shipped ones kept (the line says so) */
            if (all.id) {
                rhi_destroy_shader(all);
            }
        } else {
            /* each twin in place of the shipped module it was made for
             * (rd_gpu_init.c rd__gpu_shutdown and the merge's free destroy
             * them as theirs); before any pipeline is made */
            if (hasMain) {
                rhi_destroy_shader(*mainVs);
                *mainVs = all;
            }
            if (hasMerge) {
                rhi_destroy_shader(*mergeVs);
                *mergeVs = mergeAll;
            }
        }
    }
    char line[512];
    if (last) {
        (void)rd_vu_flat0_last_line(line, sizeof(line), missing);
    } else {
        (void)rd_vu_flat0_line(line, sizeof(line), on || missing != NULL, missing);
    }
    rd__log("%s", line);
    if (last) {
        /* the attempt is not this device's: its row says why (not
           ico_attempt_decide_flat0, whose words are the tests' switch) */
        ico_attempt_state(ICO_ATT_FLAT0, ICO_ATT_NA,
                          "the device takes a flat output from the triangle's last corner "
                          "(OpenGL ES's rule): every corner computes the planes");
        rd__gles_line(missing == NULL); /* the device's other choices with it (rd_gles.h) */
        return;
    }
    /* not applicable where the pre-pass is off: vu_main_vs runs only
       through its record (the window says it again each block) */
    ico_attempt_decide_flat0(on || missing != NULL, g_rd.vuPrepass);
}

int rd_vu_flat0_last_line(char *buf, size_t size, const char *missing)
{
    if (missing) {
        return snprintf(
            buf, size,
            "VU flat outputs: the device takes them from the triangle's last corner "
            "(OpenGL ES's rule), but %s could not be made: the provoking-corner build kept, "
            "its planes at corner 0 alone (the picture loses them)",
            missing);
    }
    return snprintf(
        buf, size,
        "VU flat outputs: every corner (the device takes them from the triangle's "
        "last corner, OpenGL ES's rule: vu_all_main_vs and vu_merge_all_main_vs in place "
        "of the provoking-corner build, %u loads an invocation)",
        RD_VU_FLAT0_LOADS_ALL);
}

/* (rd__vu_flat0_init runs inside rd__gpu_init: the device is up, though
   g_rd.hasDevice is set only after it) */
static bool flat0Last(void)
{
    const RhiLimits *l = rhi_limits();
    return l != NULL && l->provokingLast;
}
