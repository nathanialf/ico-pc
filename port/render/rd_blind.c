/* rd_blind.c: the blind test's rows on the renderer's side, all but the
 * glow's (rd_blind.h says what the word is, when it is taken and what a flip
 * makes again; docs/port/PICTURE_GATE.md, "The blind test").
 *
 * The word: two bits a unit, 0 no arm (the player's settings and the
 * switches as ever), else the arm's form:
 *   the shared side quads (bits 0-1)   1 the exact form (arm A), 2 every
 *                                      shared pair (arm B, as
 *                                      ICO_RD_VOLUME_PAIRS=all)
 *   the shadow levels between ticks    1 the window drawn at every picture
 *   (bits 2-3)                         (arm A), 2 held, the camera still
 *                                      (as ICO_RD_TWEEN_SHADOW=hold), 3 held,
 *                                      the camera moving or not (as =hold-any)
 * A row sets its units' bits in one store, so v124pic's two units flip at
 * the same latch.  In every build and dormant: nothing sets the word but an
 * rc build's switches (rd_blind.h) and the replay tool's test words. */
#include "rd_blind.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_price_env.h"    /* RD_TWEEN_SHADOW_HOLD, _HOLD_ANY */
#include "rd_volume_pairs.h" /* the every-pair form's self-test */

#define BL_PAIRS_SHIFT 0
#define BL_TWEEN_SHIFT 2
#define BL_UNIT_MASK 3u
#define BL_PAIRS_A 1u
#define BL_PAIRS_B 2u
#define BL_TWEEN_A 1u
#define BL_TWEEN_HOLD 2u
#define BL_TWEEN_ANY 3u
/* the test words' longest schedule (one letter a picture) */
#define BL_TOOL_ARMS_MAX 64

/* each row: its name (blind_rows.h's), and per unit its arm A and arm B
   values (0: the row does not flip that unit) */
static const struct {
    const char *name;
    uint8_t pairs[2], tween[2];
} k_rows[RD_BLIND_ROW_COUNT] = {
    [RD_BLIND_ROW_TWEENHOLD] = {"tweenhold", {0, 0}, {BL_TWEEN_A, BL_TWEEN_HOLD}},
    [RD_BLIND_ROW_PAIRSALL] = {"pairsall", {BL_PAIRS_A, BL_PAIRS_B}, {0, 0}},
    [RD_BLIND_ROW_TWEENHOLDANY] = {"tweenholdany", {0, 0}, {BL_TWEEN_A, BL_TWEEN_ANY}},
    [RD_BLIND_ROW_V124PIC] = {"v124pic", {BL_PAIRS_A, BL_PAIRS_B}, {BL_TWEEN_A, BL_TWEEN_ANY}},
};

static uint32_t s_word; /* set on any thread (__atomic) */

static struct {
    uint32_t taken; /* the latch's (the renderer's thread) */
    uint64_t latches, deferred;
    bool saidDeferred;
    /* the replay tool's test words */
    int toolRow;
    char toolArms[BL_TOOL_ARMS_MAX + 1];
    uint32_t toolAt;
} s_bl = {.toolRow = -1};

void rd__blind_row_set(int row, int arm)
{
    if (row < 0 || row >= RD_BLIND_ROW_COUNT) {
        return;
    }
    uint32_t mask = 0, val = 0;
    const int a = arm < 0 ? -1 : arm ? 1 : 0;
    if (k_rows[row].pairs[1]) {
        mask |= BL_UNIT_MASK << BL_PAIRS_SHIFT;
        val |= (a < 0 ? 0u : (uint32_t)k_rows[row].pairs[a]) << BL_PAIRS_SHIFT;
    }
    if (k_rows[row].tween[1]) {
        mask |= BL_UNIT_MASK << BL_TWEEN_SHIFT;
        val |= (a < 0 ? 0u : (uint32_t)k_rows[row].tween[a]) << BL_TWEEN_SHIFT;
    }
    uint32_t old = __atomic_load_n(&s_word, __ATOMIC_ACQUIRE);
    while (!__atomic_compare_exchange_n(&s_word, &old, (old & ~mask) | val, true, __ATOMIC_ACQ_REL,
                                        __ATOMIC_ACQUIRE)) {}
}

int rd__blind_row_find(const char *name)
{
    for (int i = 0; name && i < RD_BLIND_ROW_COUNT; i++) {
        if (strcmp(name, k_rows[i].name) == 0) {
            return i;
        }
    }
    return -1;
}

const char *rd__blind_row_name(int row)
{
    return row >= 0 && row < RD_BLIND_ROW_COUNT ? k_rows[row].name : "?";
}

static uint32_t unitOf(uint32_t word, int shift)
{
    return (word >> shift) & BL_UNIT_MASK;
}

static const char *pairsWords(uint32_t v)
{
    if (v == BL_PAIRS_A) {
        return "left out where exact (arm A)";
    }
    if (v == BL_PAIRS_B) {
        return rd__volume_pairs_test_all() == 1
                   ? "every shared pair left out (arm B, as ICO_RD_VOLUME_PAIRS=all)"
                   : "every shared pair asked (arm B), its self-test not run or refused: "
                     "drawn as arm A";
    }
    return "as the switches say (no arm)";
}

static const char *tweenWords(uint32_t v)
{
    switch (v) {
    case BL_TWEEN_A:
        return "the window drawn at every picture (arm A)";
    case BL_TWEEN_HOLD:
        return "the tick's levels held, the camera still (arm B, as ICO_RD_TWEEN_SHADOW=hold)";
    case BL_TWEEN_ANY:
        return "the tick's levels held, the camera moving or not (arm B, as "
               "ICO_RD_TWEEN_SHADOW=hold-any)";
    default:
        return "as the switches say (no arm)";
    }
}

void rd__blind_latch(uint32_t frame)
{
    const uint32_t w = __atomic_load_n(&s_word, __ATOMIC_ACQUIRE);
    if (w == s_bl.taken) {
        return;
    }
    s_bl.taken = w;
    s_bl.latches++;
    rd__log("blind: frame %u: the arms taken at this replay (%llu since the start): the shadow "
            "volumes' shared side quads %s; the shadow levels between ticks %s",
            frame, (unsigned long long)s_bl.latches, pairsWords(unitOf(w, BL_PAIRS_SHIFT)),
            tweenWords(unitOf(w, BL_TWEEN_SHIFT)));
}

void rd__blind_deferred(uint32_t frame)
{
    if (__atomic_load_n(&s_word, __ATOMIC_ACQUIRE) == s_bl.taken) {
        return;
    }
    s_bl.deferred++;
    if (!s_bl.saidDeferred) {
        s_bl.saidDeferred = true;
        rd__log("blind: frame %u's picture between ticks: a flip asked since the tick's first "
                "picture waits for the next tick's first picture (the first such picture)",
                frame);
    }
}

int rd__blind_pairs(void)
{
    const uint32_t v = unitOf(s_bl.taken, BL_PAIRS_SHIFT);
    return v == BL_PAIRS_A ? 0 : v == BL_PAIRS_B ? 1 : -1;
}

int rd__blind_tween(void)
{
    switch (unitOf(s_bl.taken, BL_TWEEN_SHIFT)) {
    case BL_TWEEN_A:
        return 0;
    case BL_TWEEN_HOLD:
        return RD_TWEEN_SHADOW_HOLD;
    case BL_TWEEN_ANY:
        return RD_TWEEN_SHADOW_HOLD_ANY;
    default:
        return -1;
    }
}

uint32_t rd__blind_key(void)
{
    return s_bl.taken;
}

/* ------------------------------------------------- the replay tool's words */

void rd__blind_tool_env(void)
{
    const char *e = getenv("ICO_RD_BLIND_TEST"); /* the tests only: no config key */
    s_bl.toolRow = -1;
    s_bl.toolAt = 0;
    if (!e || !e[0]) {
        return;
    }
    char name[32];
    const char *colon = strchr(e, ':');
    const size_t n = colon ? (size_t)(colon - e) : 0u;
    if (!colon || n == 0 || n >= sizeof(name) || strlen(colon + 1) > BL_TOOL_ARMS_MAX ||
        strspn(colon + 1, "AB-") != strlen(colon + 1)) {
        rd__log("blind: ICO_RD_BLIND_TEST=%s not taken (ROW:ARMS, ARMS one of A, B or - a "
                "picture, at most %d)",
                e, BL_TOOL_ARMS_MAX);
        return;
    }
    memcpy(name, e, n);
    name[n] = '\0';
    s_bl.toolRow = rd__blind_row_find(name);
    if (s_bl.toolRow < 0) {
        rd__log("blind: ICO_RD_BLIND_TEST: no row \"%s\" on the renderer's side", name);
        return;
    }
    snprintf(s_bl.toolArms, sizeof(s_bl.toolArms), "%s", colon + 1);
    rd__log("blind: the replay tool's test words: row %s, the arms %s, one a picture",
            k_rows[s_bl.toolRow].name, s_bl.toolArms);
}

void rd__blind_tool_step(void)
{
    if (s_bl.toolRow < 0 || s_bl.toolAt >= strlen(s_bl.toolArms)) {
        return;
    }
    const char c = s_bl.toolArms[s_bl.toolAt++];
    rd__blind_row_set(s_bl.toolRow, c == 'A' ? 0 : c == 'B' ? 1 : -1);
}

bool rd__blind_tool_wants_pairs(void)
{
    return s_bl.toolRow >= 0 && k_rows[s_bl.toolRow].pairs[1] != 0;
}

bool rd__blind_tool_wants_tween(void)
{
    return s_bl.toolRow >= 0 && k_rows[s_bl.toolRow].tween[1] != 0;
}

bool rd__blind_asks_pairs(void)
{
#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
    return true;
#else
    return rd__blind_tool_wants_pairs();
#endif
}

#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
/* the rows' switches (rd_blind.h; port/platform/blind_rows.h) */
void rd_pairsall_blind_set(int arm)
{
    rd__blind_row_set(RD_BLIND_ROW_PAIRSALL, arm);
}

void rd_tween_hold_any_blind_set(int arm)
{
    rd__blind_row_set(RD_BLIND_ROW_TWEENHOLDANY, arm);
}

void rd_v124pic_blind_set(int arm)
{
    rd__blind_row_set(RD_BLIND_ROW_V124PIC, arm);
}
#endif
