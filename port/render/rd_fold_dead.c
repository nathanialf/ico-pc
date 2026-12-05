/* rd_fold_dead.c: list 11's dead last sprites, left out where the fades fold
 * is refused (rd_fold_dead.h says what, why and why exact). */
#include "rd_fold_dead.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_replay.h"

static const char *const kKept[RD_FOLD_DEAD_KEPT_COUNT] = {
    "its colour changes SCENE",
    "no later sprite writes its rows' alpha again",
};

/* whether sprite b (later) covers sprite a's rows */
static bool covers(uint8_t b, uint8_t a)
{
    return b == 0u || b == a;
}

uint32_t rd__fold_dead_mask(const uint8_t *k, const uint8_t *side, uint32_t n, bool sabotage,
                            uint32_t kept[RD_FOLD_DEAD_KEPT_COUNT])
{
    uint32_t dead = 0;
    if (n > 32u) {
        n = 32u;
    }
    for (uint32_t m = 0; m < n; m++) {
        bool colourDead = k[m] == 0u, alphaAgain = false;
        for (uint32_t j = m + 1u; j < n; j++) {
            if (!covers(side[j], side[m])) {
                continue;
            }
            alphaAgain = true;
            if (k[j] == 0x80u) {
                colourDead = true;
            }
        }
        if (sabotage && k[m] == 0u) {
            alphaAgain = true; /* the twin: SCENE's alpha taken as rewritten */
        }
        if (colourDead && alphaAgain) {
            dead |= 1u << m;
        } else if (kept) {
            kept[colourDead ? RD_FOLD_DEAD_KEPT_ALPHA : RD_FOLD_DEAD_KEPT_COLOUR]++;
        }
    }
    return dead;
}

static int s_env = -2; /* -2 not read */
static int s_bench = -1;

int rd__fold_dead_mode(void)
{
    if (s_bench >= 0) {
        return s_bench;
    }
    if (s_env == -2) {
        const char *e = getenv("ICO_RD_FOLD_DEAD");
        s_env = !e || !e[0] ? 1 : strcmp(e, "sabotage") == 0 ? 2 : strcmp(e, "0") == 0 ? 0 : 1;
        if (s_env != 1) {
            rd__log("fold dead: %s (ICO_RD_FOLD_DEAD=%s, the tests' switch)",
                    s_env == 0 ? "off: list 11's dead last sprites drawn"
                               : "sabotage: every factor-0 sprite of the run left out",
                    e);
        }
    }
    return s_env;
}

void rd__fold_dead_bench(int force)
{
    s_bench = force;
}

static struct {
    uint64_t dead, kept[RD_FOLD_DEAD_KEPT_COUNT], runs;
} s_blk, s_run;

static uint32_t s_last, s_lastKept[RD_FOLD_DEAD_KEPT_COUNT];

void rd__fold_dead_count(uint32_t dead, bool left, const uint32_t kept[RD_FOLD_DEAD_KEPT_COUNT])
{
    if (s_bench >= 0) {
        g_rdPerf.rowReplaced += dead; /* the bench's row: the sprites it left out or kept */
    }
    if (!left) {
        dead = 0;
    }
    s_blk.dead += dead;
    s_run.dead += dead;
    s_blk.runs++;
    s_run.runs++;
    s_last = dead;
    for (int i = 0; i < RD_FOLD_DEAD_KEPT_COUNT; i++) {
        s_blk.kept[i] += kept[i];
        s_run.kept[i] += kept[i];
        s_lastKept[i] = kept[i];
    }
    static bool said;
    if (dead && !said) {
        said = true;
        rd__log("fold dead: %u of list 11's last sprites left out where the fades fold was "
                "refused: a lerp of factor 0 (or under a later factor 0x80) whose alpha a later "
                "sprite of the run writes again (reported once)",
                dead);
    }
}

static void keptText(const uint64_t *k, char *out, size_t cap)
{
    snprintf(out, cap, "%llu (%s), %llu (%s)", (unsigned long long)k[0], kKept[0],
             (unsigned long long)k[1], kKept[1]);
}

void rd__fold_dead_line(void)
{
    if (!s_blk.runs) {
        return;
    }
    char kt[200];
    keptText(s_blk.kept, kt, sizeof(kt));
    rd__log("window: fold dead: %llu of list 11's last sprites left out over %llu runs the fades "
            "fold refused; drawn: %s",
            (unsigned long long)s_blk.dead, (unsigned long long)s_blk.runs, kt);
    memset(&s_blk, 0, sizeof(s_blk));
}

int rd__fold_dead_stats_text(char *out, size_t cap)
{
    char kt[200];
    keptText(s_run.kept, kt, sizeof(kt));
    return snprintf(
        out, cap,
        "fold dead %s: the last replay %u sprites left out, drawn %u + %u; the run %llu "
        "left out over %llu refused folds, drawn: %s",
        rd__fold_dead_mode() == 0   ? "off"
        : rd__fold_dead_mode() == 2 ? "sabotage"
                                    : "on",
        s_last, s_lastKept[0], s_lastKept[1], (unsigned long long)s_run.dead,
        (unsigned long long)s_run.runs, kt);
}

bool rd__fold_dead_frame_has(const RdFrame *f)
{
    if (!f) {
        return false;
    }
    RdStateBlock st = f->startState;
    const uint32_t scene = rd_target(RD_TARGET_SCENE).id;
    for (int l = 0; l < RD_LIST_COUNT; l++) {
        const RdCmdList *list = &f->lists[l];
        for (uint32_t i = 0; i < list->count; i++) {
            const RdCmd *c = &list->cmds[i];
            if (rd__apply_state(&st, c)) {
                continue;
            }
            /* list 11's lerp of factor 0 on SCENE: the dim at As 0 */
            if (l == 11 && c->type == RDC_SCREEN && st.color == scene && st.ds.abe &&
                !st.ds.texEnabled && c->u[1] > 0u &&
                (st.ds.blend == RD_BLEND_LERP_AS || st.ds.blend == RD_BLEND_LERP_AS_ALT) &&
                c->u[0] + sizeof(RdScreenVtx) <= f->payloadSize &&
                ((const RdScreenVtx *)(f->payload + c->u[0]))->rgba[3] == 0u) {
                return true;
            }
        }
    }
    return false;
}
