/* rd_native_share.c: shared vertices for the native draw's skinned meshes
 * and its marks form on a later batch: the decision, the forms' choice, the
 * counts and their text (rd_native_share.h says what and why; the lists are
 * rd_vu_share.c's). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_device_rows.h" /* the device table's NATIVE_SHARE */
#include "rd_internal.h"
#include "rd_mesh.h"
#include "rd_native.h"
#include "rd_native_share.h"
#include "rd_vu_share.h"

/* A release candidate (ICO_RC_TOOLS) asks for them where the native draw
   draws and no row or word decides, as it asks for the native draw */
#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
#define RD_NATIVE_SHARE_RC_DEFAULT 1
#define RD_NATIVE_SHARE_RC_WHY "on: a release candidate's default"
#else
#define RD_NATIVE_SHARE_RC_DEFAULT 0
#define RD_NATIVE_SHARE_RC_WHY "off" /* (never said: a release has no such default) */
#endif

static struct {
    int asked; /* -1: not read */
    bool refused, forcedOn, said;
    int force; /* -1 as decided, 0 off */
    char why[160];
    uint64_t draws, skinDraws, marksDraws, tris, values, invocations, skipped, skippedTris;
} s_ns = {.asked = -1, .force = -1};

static bool wordOff(const char *w)
{
    return w != NULL && (strcmp(w, "0") == 0 || strcmp(w, "off") == 0);
}

bool rd__native_share_asked(void)
{
    if (s_ns.asked < 0) {
        const int mode = rd_native_draw_mode();
        if (s_ns.asked >= 0) {
            return s_ns.asked == 1; /* decided inside that first read (its start line) */
        }
        const char *word = getenv("ICO_RD_NATIVE_SHARE");
        const char *tests = getenv("ICO_RD_NATIVE_DRAW");
        const char *lr = getenv("ICO_LOSS_ROW");
        const long lost = lr != NULL ? strtol(lr, NULL, 10) : 0;
        bool asked = false;
        if (lost > 0) {
            snprintf(s_ns.why, sizeof(s_ns.why),
                     "off for this start: the loss ladder (ICO_LOSS_ROW %ld; the native draw is "
                     "off too)",
                     lost);
        } else if (mode == RD_NATIVE_DRAW_OFF) {
            snprintf(s_ns.why, sizeof(s_ns.why), "off: the native draw is off");
        } else if (wordOff(word)) {
            snprintf(s_ns.why, sizeof(s_ns.why), "off (the tests' ICO_RD_NATIVE_SHARE=0)");
        } else if (tests != NULL) {
            asked = true;
            snprintf(s_ns.why, sizeof(s_ns.why), "on (the tests' ICO_RD_NATIVE_DRAW=%s)", tests);
        } else if (rd__device_value(RHI_DC_NATIVE_SHARE) != 0) {
            asked = true;
            snprintf(s_ns.why, sizeof(s_ns.why),
                     "on by the device table's row mali (NATIVE_SHARE)");
        } else if (RD_NATIVE_SHARE_RC_DEFAULT) {
            asked = true;
            snprintf(s_ns.why, sizeof(s_ns.why), "%s", RD_NATIVE_SHARE_RC_WHY);
        } else {
            snprintf(s_ns.why, sizeof(s_ns.why),
                     "off: no device-table row turns them on for this GPU (the row mali does)");
        }
        s_ns.forcedOn = asked && word != NULL && strcmp(word, "1") == 0;
        s_ns.asked = asked ? 1 : 0;
    }
    return s_ns.asked == 1;
}

bool rd__native_share_on(void)
{
    return rd__native_share_asked() && !s_ns.refused && s_ns.force != 0;
}

void rd__native_share_start(bool nativeAsked)
{
    const bool asked = rd__native_share_asked();
    if (s_ns.said || (!nativeAsked && rd_native_draw_mode() == RD_NATIVE_DRAW_OFF)) {
        return;
    }
    s_ns.said = true;
    rd__log("native draw: shared vertices of the skinned and later-marked meshes: %s%s", s_ns.why,
            asked ? ", held to the same bytes as without them by the native draw's start-up check"
                  : "");
}

int rd__native_share_force(int v)
{
    const int before = s_ns.force;
    s_ns.force = v < 0 ? -1 : 0;
    return before;
}

bool rd__native_share_sabotaged(void)
{
    const char *sab = getenv("ICO_RD_NATIVE_SELFTEST_SABOTAGE");
    return sab != NULL && strcmp(sab, "share") == 0;
}

void rd__native_share_verdict(bool same, uint64_t differ, uint64_t pixels, uint64_t draws,
                              uint64_t values, uint64_t invocations)
{
    if (!rd__native_share_asked()) {
        return;
    }
    if (same && draws > 0u) {
        rd__log("native draw: shared vertices of the skinned and later-marked meshes: on "
                "(start-up check: the same bytes through them as through each corner's own "
                "value: %llu draws through them, %llu vertex invocations of %llu index values)",
                (unsigned long long)draws, (unsigned long long)invocations,
                (unsigned long long)values);
        return;
    }
    char why[200];
    if (!same) {
        snprintf(why, sizeof(why),
                 "the picture through them differs from the one through each corner's own "
                 "value: %llu of %llu pixels",
                 (unsigned long long)differ, (unsigned long long)pixels);
    } else {
        snprintf(why, sizeof(why), "no draw of the check took them");
    }
    if (s_ns.forcedOn) {
        rd__log("native draw: shared vertices of the skinned and later-marked meshes: on, forced "
                "by the tests' ICO_RD_NATIVE_SHARE=1 (start-up check: %s)",
                why);
        return;
    }
    s_ns.refused = true;
    snprintf(s_ns.why, sizeof(s_ns.why), "off for the run (its start-up check)");
    rd__log("native draw: shared vertices of the skinned and later-marked meshes: off for the "
            "run (start-up check: %s; the native draw is not changed by it)",
            why);
}

/* the shared list's choice for batches first .. last - 1 over
   [firstIndex, end): the batches' range, not hidden whole */
static bool rangeShared(const RdMeshRec *m, uint32_t first, uint32_t last, uint32_t firstIndex,
                        uint32_t end, uint32_t *saved)
{
    *saved = 0;
    if (!rd__native_share_on() || m == NULL || m->indexShared == NULL || m->shareUnique == NULL ||
        m->batches == NULL || first >= last || last > m->batchCount ||
        m->batches[first].firstIndex != firstIndex ||
        m->batches[last - 1u].firstIndex + m->batches[last - 1u].indexCount != end ||
        rd__vu_share_fillers_only(m, first, last)) {
        return false;
    }
    uint32_t distinct = 0;
    for (uint32_t b = first; b < last; b++) {
        distinct += m->shareUnique[b] & RD_VU_SHARE_COUNT;
    }
    const uint32_t count = end - firstIndex;
    *saved = count > distinct ? count - distinct : 0u;
    return true;
}

bool rd__native_share_skin(const RdMeshRec *m, uint32_t first, uint32_t last, uint32_t firstIndex,
                           uint32_t end, uint32_t *saved)
{
    *saved = 0;
    return m != NULL && m->qwPerVertex == RD_VU_QW_SKIN &&
           rangeShared(m, first, last, firstIndex, end, saved);
}

bool rd__native_share_later(const RdMeshRec *m, uint32_t first, uint32_t last, uint32_t firstIndex,
                            uint32_t end, uint32_t *saved)
{
    *saved = 0;
    return m != NULL && m->qwPerVertex != RD_VU_QW_SKIN &&
           rangeShared(m, first, last, firstIndex, end, saved);
}

void rd__native_share_drawn(bool skin, uint32_t tris, uint32_t values, uint32_t invocations)
{
    s_ns.draws++;
    s_ns.skinDraws += skin ? 1u : 0u;
    s_ns.marksDraws += skin ? 0u : 1u;
    s_ns.tris += tris;
    s_ns.values += values;
    s_ns.invocations += invocations;
}

void rd__native_share_skipped(uint32_t tris)
{
    s_ns.skipped++;
    s_ns.skippedTris += tris;
}

void rd__native_share_totals(uint64_t *draws, uint64_t *values, uint64_t *invocations)
{
    *draws = s_ns.draws;
    *values = s_ns.values;
    *invocations = s_ns.invocations;
}

void rd__native_share_reset(void)
{
    s_ns.draws = s_ns.skinDraws = s_ns.marksDraws = s_ns.tris = 0;
    s_ns.values = s_ns.invocations = s_ns.skipped = s_ns.skippedTris = 0;
}

int rd__native_share_text(char *out, size_t cap)
{
    const bool asked = rd__native_share_asked();
    const char *state = !asked            ? s_ns.why
                        : s_ns.refused    ? "off for the run (its start-up check)"
                        : s_ns.force == 0 ? "off (the bench's candidate)"
                                          : "on";
    return snprintf(out, cap,
                    "shared vertices of the skinned and later-marked meshes: %s: %llu draws "
                    "(%llu skinned, %llu in the marks form), %llu triangles, %llu vertex "
                    "invocations of %llu index values, %llu draws of hidden batches alone drawn "
                    "as nothing (%llu triangles)",
                    state, (unsigned long long)s_ns.draws, (unsigned long long)s_ns.skinDraws,
                    (unsigned long long)s_ns.marksDraws, (unsigned long long)s_ns.tris,
                    (unsigned long long)s_ns.invocations, (unsigned long long)s_ns.values,
                    (unsigned long long)s_ns.skipped, (unsigned long long)s_ns.skippedTris);
}
