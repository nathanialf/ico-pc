/*
 * port/render/rd_walk_keep.c
 *
 * A VU draw pass's DrawCB kept across pictures by its every input word
 * (rd_walk_keep.h).
 */
#include "rd_walk_keep.h"
#include "rd_replay.h"

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_walk_cost.h" /* the 10 s line's clause */

/* ------------------------------------------------------------- the key */

/* the VU pixel shaders' passes (rd_perf_hooks.c vuFs): fillDrawCB reads
   neither the above-1x sprite's words nor the font sheet's for them */
static bool vuFs(uint32_t fs)
{
    return fs == RD_FS_VU || fs == RD_FS_VU_TEXA || fs == RD_FS_VU_NP || fs == RD_FS_VU_TEXA_NP;
}

bool rd__walk_keep_key(const Replay *r, const RdDrawPass *dp, const DrawSetup *ds, RdCbKey *k)
{
    memset(k, 0, sizeof(*k));
    if (!vuFs(dp->key.fs) || ds->texCrop != NULL) {
        return false; /* a Full pixel crop's words, another pixel shader's */
    }
    const RdStateBlock *s = &r->st;
    /* blend .. texEnabled: the TEST fields before them and FBMSK after
       them are not read (the pass's modeZ and aref carry the alpha test) */
    _Static_assert(offsetof(RdDrawState, blend) == 8u && offsetof(RdDrawState, fbmsk) == 24u &&
                       sizeof(k->ds) == 16u,
                   "the key's four state words are RdDrawState's bytes 8 to 23");
    memcpy(k->ds, (const uint8_t *)&s->ds + 8u, sizeof(k->ds));
    if (s->ds.texEnabled) {
        k->tex = s->tex;
        const RdTexRec *t = rd__tex_rec(s->tex);
        if (t) {
            if (t->kind != RD_TEXKIND_IMAGE || rd__texel_is_coverage(t->format)) {
                return false; /* a target's border wrap and fold, a font's or sheet's record */
            }
            k->texRec =
                1u | (uint32_t)t->kind << 8 | (uint32_t)t->format << 16 | (uint32_t)t->src << 24;
            k->texRec2 = (uint32_t)t->replacement | (uint32_t)t->gsLevels << 8 |
                         (uint32_t)t->mipLevels << 16 | (t->gsChain ? 1u << 24 : 0u);
        }
    }
    k->tex1Lod = s->tex1Lod;
    k->setup = (ds->textured ? 1u : 0u) | (ds->mipmapped ? 2u : 0u) | (ds->replacement ? 4u : 0u);
    k->gsLevels = (uint32_t)ds->gsLevels;
    k->tfmt = ds->tfmt;
    k->tw = ds->tw;
    k->th = ds->th;
    k->fs = dp->key.fs;
    k->flags = dp->flags;
    k->modeZ = dp->modeZ;
    k->aref = dp->aref;
    k->fix = dp->fix;
    k->csOnly = dp->csOnly;
    k->dev = (uint32_t)g_rd.settings.preset | (uint32_t)g_rd.filterUpgrade << 8;
    return true;
}

/* ------------------------------------------------------------- the memo */

typedef struct CbSlot {
    RdCbKey key;
    uint32_t used;
    uint32_t grid, texa; /* the counts fillDrawCB added */
    IcoDrawCB cb;
} CbSlot;

static CbSlot *s_slot; /* RD_WALKKEEP_SLOTS of them, made on first use */
static int s_mode = -1, s_modeSet = -1, s_drop = -2, s_sabotage = -1, s_force = -1;
static bool s_lost;             /* ICO_LOSS_ROW above 0 */
static bool s_refused;          /* the start's check found a kept DrawCB differing */
static uint32_t s_startChecked; /* the start's check: kept DrawCBs filled again so far */

/* this replay's counts, and the run's totals */
static uint32_t s_replay;
static bool s_any;
static uint32_t s_asked, s_reach, s_kept, s_checked, s_differ;
static RdWalkKeepTotals s_tot;

int rd__walk_keep_mode(void)
{
    if (s_modeSet >= 0) {
        return s_modeSet;
    }
    if (s_mode < 0) {
        const char *e = getenv("ICO_RD_WALKKEEP");
        const char *row = getenv("ICO_LOSS_ROW");
        const long lost = row != NULL ? strtol(row, NULL, 10) : 0;
        s_mode = e == NULL || strcmp(e, "1") == 0 ? RD_WALKKEEP_ON
                 : strcmp(e, "check") == 0        ? RD_WALKKEEP_CHECK
                                                  : RD_WALKKEEP_OFF;
        if (s_mode != RD_WALKKEEP_OFF && lost > 0) {
            s_mode = RD_WALKKEEP_OFF;
            s_lost = true;
            rd__log("VU DrawCBs kept: off for this start (the loss ladder: %ld start%s in a row "
                    "before this one lost the graphics device or hung its driver, ICO_LOSS_ROW "
                    "%ld; nothing written to the settings)",
                    lost, lost == 1 ? "" : "s", lost);
        } else if (s_mode != RD_WALKKEEP_ON) {
            rd__log("VU DrawCBs kept: %s (ICO_RD_WALKKEEP=%s)",
                    s_mode == RD_WALKKEEP_CHECK ? "a kept DrawCB filled again and compared"
                                                : "every DrawCB filled, none kept",
                    e);
        }
    }
    return s_mode;
}

void rd__walk_keep_set_mode(int mode)
{
    s_modeSet = mode;
}

static int dropWord(void)
{
    if (s_drop == -2) {
        const char *e = getenv("ICO_RD_WALKKEEP_DROP");
        s_drop = e != NULL && e[0] != '\0' ? atoi(e) : -1;
        if (s_drop >= 0) {
            rd__log("VU DrawCBs kept: key word %d left out of the key (ICO_RD_WALKKEEP_DROP, the "
                    "tests' mutation)",
                    s_drop);
        }
    }
    return s_drop;
}

void rd__walk_keep_set_drop(int word)
{
    s_drop = word < 0 ? -1 : word;
}

static bool sabotage(void)
{
    if (s_sabotage < 0) {
        const char *e = getenv("ICO_RD_WALKKEEP_SABOTAGE");
        s_sabotage = e != NULL && strcmp(e, "1") == 0 ? 1 : 0;
        if (s_sabotage) {
            rd__log("VU DrawCBs kept: the tests' sabotage (ICO_RD_WALKKEEP_SABOTAGE=1: every kept "
                    "DrawCB stored with a flag bit flipped; the start's check must refuse it)");
        }
    }
    return s_sabotage != 0;
}

void rd__walk_keep_set_sabotage(int on)
{
    s_sabotage = on ? 1 : 0;
}

static void handOver(void);

void rd__walk_keep_forget(void)
{
    handOver(); /* the replay being counted, before the start's check begins again */
    if (s_slot) {
        memset(s_slot, 0, sizeof(CbSlot) * RD_WALKKEEP_SLOTS);
    }
    s_refused = false;
    s_startChecked = 0; /* the start's check again */
}

void rd__walk_keep_bench_force(int on)
{
    s_force = on < 0 ? -1 : (on ? 1 : 0);
}

bool rd__walk_keep_on(void)
{
    if (s_force >= 0) {
        return s_force != 0;
    }
    return rd__walk_keep_mode() != RD_WALKKEEP_OFF && !s_refused;
}

const char *rd__walk_keep_tag(void)
{
    if (s_force >= 0) {
        return s_force ? "on: the bench" : "off: the bench";
    }
    const int mode = rd__walk_keep_mode();
    if (s_refused) {
        return "off: the start's check";
    }
    if (mode == RD_WALKKEEP_OFF) {
        return s_lost && s_modeSet < 0 ? "off: the loss ladder" : "off";
    }
    return mode == RD_WALKKEEP_CHECK ? "check" : "on";
}

/* the replay's counts into the totals and the 10 s line */
static void handOver(void)
{
    if (!s_any) {
        return;
    }
    s_tot.replays++;
    s_tot.asked += s_asked;
    s_tot.reach += s_reach;
    s_tot.kept += s_kept;
    s_tot.checked += s_checked;
    s_tot.differ += s_differ;
    rd_walk_cost_cbs(1u, s_asked, s_reach, s_kept);
    s_any = false;
    s_asked = s_reach = s_kept = s_checked = s_differ = 0;
}

void rd_walk_keep_totals(RdWalkKeepTotals *out)
{
    handOver();
    *out = s_tot;
}

static uint32_t slotOf(const RdCbKey *k)
{
    /* every word times its own odd constant, summed (the products
       independent of each other), then mixed; the whole key is compared */
    const uint32_t *w = (const uint32_t *)(const void *)k;
    uint32_t h = 0;
    for (uint32_t i = 0; i < RD_WALKKEEP_KEY_WORDS; i++) {
        h += w[i] * (0x9E3779B1u + 2u * i);
    }
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    return (h >> 16) % RD_WALKKEEP_SLOTS;
}

void rd__walk_keep_draw_cb(const Replay *r, const RdDrawPass *dp, const DrawSetup *ds,
                           IcoDrawCB *cb)
{
    if (s_replay != g_rd.replayCounter) {
        handOver();
        s_replay = g_rd.replayCounter;
    }
    s_any = true;
    s_asked++;
    RdCbKey k;
    if (!rd__walk_keep_on() || !rd__walk_keep_key(r, dp, ds, &k)) {
        rd__replay_fill_draw_cb(r, dp, ds, cb);
        return;
    }
    s_reach++;
    const int drop = dropWord();
    if (drop >= 0 && (uint32_t)drop < RD_WALKKEEP_KEY_WORDS) {
        ((uint32_t *)(void *)&k)[drop] = 0u; /* the tests' mutation */
    }
    if (!s_slot) {
        s_slot = calloc(RD_WALKKEEP_SLOTS, sizeof(CbSlot));
        if (!s_slot) {
            rd__replay_fill_draw_cb(r, dp, ds, cb);
            return;
        }
    }
    CbSlot *e = &s_slot[slotOf(&k)];
    const bool hit = e->used && memcmp(&e->key, &k, sizeof(k)) == 0;
    /* the start's check (the first RD_WALKKEEP_START_CHECKS kept DrawCBs;
       the bench's force aside) and the tests' check mode fill a kept
       DrawCB again */
    const bool startCheck = s_force < 0 && s_startChecked < RD_WALKKEEP_START_CHECKS;
    bool check = rd__walk_keep_mode() == RD_WALKKEEP_CHECK || startCheck;
#ifndef NDEBUG
    /* a debug build's cross-check: every RD_WALKKEEP_DEBUG_EVERY-th kept
       DrawCB filled again and compared too */
    static uint32_t s_hits;
    check = check || (hit && ++s_hits % RD_WALKKEEP_DEBUG_EVERY == 0u);
#endif
    if (hit && !check) {
        *cb = e->cb;
        g_rdPerf.gridDraws += e->grid;
        g_rdPerf.texaDraws += e->texa;
        rd__fill_draw_cb_extra(r, dp, ds, cb); /* its notes (they leave such a DrawCB as it is) */
        s_kept++;
        return;
    }
    const uint32_t grid0 = g_rdPerf.gridDraws, texa0 = g_rdPerf.texaDraws;
    rd__replay_fill_draw_cb(r, dp, ds, cb);
    const uint32_t grid = g_rdPerf.gridDraws - grid0, texa = g_rdPerf.texaDraws - texa0;
    if (hit) {
        /* the kept DrawCB against the one just filled */
        const bool same =
            memcmp(&e->cb, cb, sizeof(*cb)) == 0 && e->grid == grid && e->texa == texa;
        s_checked++;
        s_startChecked += startCheck ? 1u : 0u;
        if (!same) {
            s_differ++;
            if (startCheck && rd__walk_keep_mode() != RD_WALKKEEP_CHECK && !s_refused) {
                s_refused = true;
                rd__log("VU DrawCBs kept: off for this run (the start's check: a kept DrawCB "
                        "differs from the one filled: mode %08x/%08x, key: fs %u flags %08x tex "
                        "%u texRec %08x %08x setup %08x; every DrawCB filled from here)",
                        e->cb.mode[0], cb->mode[0], k.fs, k.flags, k.tex, k.texRec, k.texRec2,
                        k.setup);
            } else {
                static bool logged; /* once a run */
                if (!logged) {
                    logged = true;
                    rd__log("VU DrawCBs kept: check: a kept DrawCB differs from the one filled "
                            "(mode %08x/%08x; key: fs %u flags %08x tex %u texRec %08x %08x "
                            "setup %08x; the filled one drawn)",
                            e->cb.mode[0], cb->mode[0], k.fs, k.flags, k.tex, k.texRec, k.texRec2,
                            k.setup);
                }
            }
        }
        return;
    }
    e->key = k;
    e->used = 1;
    e->grid = grid;
    e->texa = texa;
    e->cb = *cb;
    if (sabotage()) {
        e->cb.mode[0] ^= ICO_DF_NEAREST; /* the self-test's sabotage arm */
    }
}
