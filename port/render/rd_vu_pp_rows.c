/* rd_vu_pp_rows.c: the VU pre-pass priced on the rc bench, and the content
 * key of its records (rd_vu_pp_rows.h). */
#include "rd_vu_pp_rows.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_native.h"
#include "rd_vu_record.h"
#include "rd_vu_skin_check.h"

static const char *const kWord[RD_PPR_COUNT] = {
    [RD_PPR_OFF] = "off",         [RD_PPR_ON] = "on",         [RD_PPR_TWICE] = "twice",
    [RD_PPR_COMPUTE] = "compute", [RD_PPR_STORES] = "stores", [RD_PPR_SKIN] = "skin",
};

const char *rd__ppr_word(int row)
{
    return row >= 0 && row < RD_PPR_COUNT && kWord[row] ? kWord[row] : "?";
}

static const char *const kName[RD_PPR_COUNT] = {
    [RD_PPR_OFF] = ("the VU pre-pass off: every VU draw evaluates its corners in its own vertex "
                    "shader (the record's two passes not drawn)"),
    [RD_PPR_ON] = "the VU pre-pass on: its record's two passes ahead of the lists (the run's own)",
    [RD_PPR_TWICE] = ("the VU pre-pass recorded twice: its two passes drawn once more, the same "
                      "words (what the passes cost)"),
    [RD_PPR_COMPUTE] = ("the VU pre-pass's record written by compute dispatches (no render pass) "
                        "where the vertex shaders store it"),
    [RD_PPR_STORES] = ("the VU pre-pass's record written by the vertex shaders' stores where "
                       "compute dispatches write it"),
    [RD_PPR_SKIN] = ("the VU pre-pass without the skin check's hold: the skinned commands drawn "
                     "by the native draw where the check does not pick them (priced)"),
};

const char *rd__ppr_name(int row)
{
    return row >= 0 && row < RD_PPR_COUNT ? kName[row] : "";
}

static bool s_first;

void rd__ppr_first(bool first)
{
    s_first = first;
}

bool rd__ppr_first_get(void)
{
    return s_first;
}

static int s_row = RD_PPR_NONE;

bool rd__ppr_can(int row)
{
    if (s_row != RD_PPR_NONE || !g_rd.hasDevice || !g_rd.vuPrepass) {
        return false;
    }
    switch (row) {
    case RD_PPR_OFF:
    case RD_PPR_ON:
    case RD_PPR_TWICE:
        return true;
    case RD_PPR_COMPUTE:
        return g_rdRec.mode == RD_VU_RECORD_STORES && g_rdRec.canCompute;
    case RD_PPR_STORES:
        return g_rdRec.mode == RD_VU_RECORD_COMPUTE && g_rdRec.canStores;
    case RD_PPR_SKIN:
        return rd__vu_skin_check_on() && rd_native_draw_on();
    default:
        return false;
    }
}

static bool s_wasOn; /* the off row: the pre-pass was on before it */

int rd__ppr_row(void)
{
    return s_row;
}

int rd__ppr_force(int row)
{
    if (row < 0) {
        if (s_row == RD_PPR_OFF && s_wasOn) {
            rd__set_vu_prepass(true);
        }
        if (s_row == RD_PPR_COMPUTE || s_row == RD_PPR_STORES) {
            (void)rd__vu_record_bench(-1);
        }
        s_row = RD_PPR_NONE;
        return 1;
    }
    if (row >= RD_PPR_COUNT) {
        return 0;
    }
    (void)rd__ppr_force(-1);
    switch (row) {
    case RD_PPR_OFF:
        s_wasOn = g_rd.vuPrepass;
        if (!s_wasOn) {
            return 0;
        }
        rd__set_vu_prepass(false);
        break;
    case RD_PPR_ON:
    case RD_PPR_TWICE:
        if (!g_rd.vuPrepass) {
            return 0;
        }
        break;
    case RD_PPR_COMPUTE:
        if (!rd__vu_record_bench(RD_VU_RECORD_COMPUTE)) {
            return 0;
        }
        break;
    case RD_PPR_STORES:
        if (!rd__vu_record_bench(RD_VU_RECORD_STORES)) {
            return 0;
        }
        break;
    case RD_PPR_SKIN:
        if (!rd__vu_skin_check_on() || !rd_native_draw_on()) {
            return 0;
        }
        break;
    default:
        return 0;
    }
    s_row = row;
    return 1;
}

void rd__ppr_env(void)
{
    static bool read; /* once a run */
    if (read) {
        return;
    }
    read = true;
    const char *e = getenv("ICO_RD_PP_ROW"); /* the tests' word: no config key */
    if (!e || !e[0]) {
        return;
    }
    for (int k = 0; k < RD_PPR_COUNT; k++) {
        if (strcmp(e, rd__ppr_word(k)) == 0) {
            const int ok = rd__ppr_force(k);
            rd__log("VU pre-pass row: ICO_RD_PP_ROW=%s %s", e,
                    ok ? "held for the run" : "cannot run here (nothing changed)");
            return;
        }
    }
    rd__log("VU pre-pass row: ICO_RD_PP_ROW=%s is not a row (off, on, twice, compute, stores)", e);
}

static uint32_t vuCommands(const RdFrame *f, int first, bool skinnedOnly)
{
    uint32_t n = 0;
    for (int l = first; l < RD_LIST_COUNT; l++) {
        const RdCmdList *list = &f->lists[l];
        for (uint32_t i = 0; i < list->count; i++) {
            const uint8_t t = list->cmds[i].type;
            n += skinnedOnly
                     ? t == RDC_SKINNED
                     : t == RDC_MESH || t == RDC_SKINNED || t == RDC_GRID || t == RDC_PARTICLES;
        }
    }
    return n;
}

bool rd__ppr_frame_has(const RdFrame *f)
{
    return vuCommands(f, 0, false) > 0;
}

void rd__ppr_before(const RdFrame *f, int first)
{
    if (s_row == RD_PPR_OFF && !g_rd.vuPrepass) {
        /* the off row: the frame's VU commands, each drawn the old way */
        g_rdPerf.rowReplaced += vuCommands(f, first, false);
    }
    if (s_row == RD_PPR_SKIN) {
        /* the skin row: the frame's skinned commands, given to the native draw */
        g_rdPerf.rowReplaced += vuCommands(f, first, true);
    }
}

bool rd__ppr_skin_free(void)
{
    return s_row == RD_PPR_SKIN;
}

bool rd__ppr_after(uint32_t n)
{
    if (s_row == RD_PPR_ON || s_row == RD_PPR_COMPUTE || s_row == RD_PPR_STORES) {
        g_rdPerf.rowReplaced += n;
    }
    return s_row == RD_PPR_TWICE && n > 0;
}

void rd__ppr_again(uint32_t n)
{
    g_rdPerf.rowReplaced += n;
}

uint64_t rd__ppr_key(const void *const *parts, const size_t *sizes, uint32_t n)
{
    uint64_t h = 1469598103934665603ull;
    for (uint32_t k = 0; k < n; k++) {
        uint64_t len = sizes[k];
        for (int b = 0; b < 8; b++) {
            h = (h ^ (len & 0xFFu)) * 1099511628211ull;
            len >>= 8;
        }
        const uint8_t *p = (const uint8_t *)parts[k];
        for (size_t i = 0; p && i < sizes[k]; i++) {
            h = (h ^ p[i]) * 1099511628211ull;
        }
    }
    return h;
}

static FILE *s_keys;
static bool s_keysRead;

bool rd__ppr_keys_on(void)
{
    if (!s_keysRead) {
        s_keysRead = true;
        const char *e = getenv("ICO_RD_PP_KEYS"); /* the tests' word: no config key */
        if (e && e[0]) {
            s_keys = fopen(e, "a");
            if (!s_keys) {
                rd__log("VU pre-pass keys: ICO_RD_PP_KEYS=%s could not be opened", e);
            }
        }
    }
    return s_keys != NULL;
}

void rd__ppr_key_note(uint32_t replay, uint32_t entry, uint64_t key, uint32_t vertices)
{
    if (!rd__ppr_keys_on()) {
        return;
    }
    fprintf(s_keys, "replay %u entry %u key %016llx vertices %u\n", replay, entry,
            (unsigned long long)key, vertices);
    fflush(s_keys);
}

static int cmpKey(const void *a, const void *b)
{
    const uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return x < y ? -1 : x > y;
}

uint32_t rd__ppr_unchanged(const uint64_t *prev, uint32_t np, const uint64_t *cur,
                           const uint32_t *vc, uint32_t nc, uint64_t *verts)
{
    *verts = 0;
    if (np == 0 || nc == 0) {
        return 0;
    }
    uint64_t *p = malloc((size_t)np * sizeof(*p));
    uint8_t *used = calloc(np, 1);
    if (!p || !used) {
        free(p);
        free(used);
        return 0;
    }
    memcpy(p, prev, (size_t)np * sizeof(*p));
    qsort(p, np, sizeof(*p), cmpKey);
    uint32_t same = 0;
    for (uint32_t i = 0; i < nc; i++) {
        /* the first unused of prev's equal keys (binary search to the run) */
        uint32_t lo = 0, hi = np;
        while (lo < hi) {
            const uint32_t mid = lo + (hi - lo) / 2u;
            if (p[mid] < cur[i]) {
                lo = mid + 1u;
            } else {
                hi = mid;
            }
        }
        while (lo < np && p[lo] == cur[i] && used[lo]) {
            lo++;
        }
        if (lo < np && p[lo] == cur[i]) {
            used[lo] = 1;
            same++;
            *verts += vc ? vc[i] : 0u;
        }
    }
    free(p);
    free(used);
    return same;
}

bool rd__ppr_default_offer(int row)
{
    return row >= 0 && row < RD_PPR_COUNT && row != RD_PPR_COMPUTE && row != RD_PPR_STORES;
}
