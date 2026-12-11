/*
 * port/render/rd_glow_hold.c
 *
 * The glow held between ticks (docs/port/WORK_BUFFERS.md, "The glow
 * between ticks"; DIVERGENCES.md VD-25).  Above Frame rate Original every
 * present of a tick replays the whole frame, and list 7's glow (the flare
 * and the bloom, staticBlur.c makeFullScreenFlareBefore/After and
 * pasteFullScreenFlare) is a chain of about 31 passes: the mask SCENE ->
 * WORK2 (with fillWork2's band WORK2_PAD and the sun's fans into WORK2),
 * the reduction WORK2 -> WORK0, the ten blur pairs WORK0 <-> WORK1, the eye
 * blur WORK0 -> WORK3 with the sun's ghosts, shrink and tint (WORK3 <->
 * WORK1), the WORK0 alpha fill, then the paste WORK3 -> SCENE.
 *
 * A tick's first present draws the chain as ever and copies WORK3 into
 * WORK3_HELD right after the chain's last write of it.  A later present of
 * the same tick turns the chain's draws (the FLARE, BLOOM and EYE_BLUR
 * sprites and the screen draws into WORK0, WORK1, WORK2, WORK2_PAD or
 * WORK3 in the chain's list) into RDC_NOP and copies WORK3_HELD back into
 * WORK3 in the last one's place, so the paste reads the tick's glow.  The
 * flare's own draws into SCENE (cleanUpFB), the depth of field, the motion
 * blur and everything else still run.  The later present's glow is then
 * the tick's: identical on a still tick (the chain is a function of the
 * frame), half a tick behind the scene during a pan, as the motion blur's
 * old frame and the aura's feedback already are (rd_interp.c feedback).
 *
 * Kept exact: a later present draws the chain after all when its frame's
 * other draws read one of the chain's buffers before drawing into it
 * (RD_GLOW_READ: the sun's glare onto SCENE from WORK1, eyeBlur mode 1),
 * when this tick's copy is missing or its targets were made again
 * (RD_GLOW_NO_COPY), under Options > Effects > Glow between frames: Smooth
 * (RdSettings.glowSmooth, RD_GLOW_SMOOTH) and under [dev] glow_redraw = true
 * (ICO_RD_GLOW_REDRAW=1, RD_GLOW_DEV), the A/B, which an explicit
 * ICO_RD_GLOW_REDRAW wins over the row with, either way (=0 holds under a
 * Smooth row).  Either leaves the first present without its copy, so that
 * run draws as before.  The
 * depth of field's copies leave column 0 of WORK0 and WORK1 undrawn
 * (WORK_BUFFERS.md); a held present's depth of field reads the chain's
 * column 0 of the tick's first present there, part of the held glow.
 *
 * The still re-present (rd_reshow.c) hashes the frame before this edit,
 * as before feedback's head copies: two presents of a tick whose frames
 * hash alike draw the same glow either way (both held, or the first
 * present's chain and the copy of its result), so showing the rendered
 * one again stays exact.
 *
 * SCENE's outer columns (rd_blur_border.c, issue 129): the fog arms their
 * repeat for the frame's first post sprite that reads SCENE, the glow's mask
 * when the chain is drawn, so the paste lands on the repeated columns.  The
 * mask turned RDC_NOP keeps that place: rd__glow_hold marks it (b[6]
 * HELD_SCENE_READ, unused by every command type) and the list loop's RDC_NOP
 * (rd__glow_hold_nop) does the repeat there.  The crack fill's walk
 * (rd_crack_fill.c rd__crack_fill_at) takes that NOP as the sprite it was
 * (rd__glow_hold_mask): a fill not placed yet lands before it, as before the
 * mask, not after the repeat over the repeated columns' own depth (an RDC_NOP
 * is a state command to its placement: rd__cmd_is_state).  Without it a held present
 * repeated them at the next sprite reading SCENE, after the paste, or not at
 * all, on every frame wider than the PS2's 512 GS pixels (the columns differ
 * from the chain drawn by up to 121 levels).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rd_blind.h"
#include "rd_glow_offset.h"
#include "rd_internal.h"
#include "rd_replay.h"
#include "rd_tween.h" /* the pricing units between ticks: their 10 s clause */

/* RDC_NOP's b[6]: a held glow's sprite that read SCENE (rd__glow_hold_nop) */
#define HELD_SCENE_READ 0x5Au

/* who asks for the chain drawn at every present: nobody (the held glow),
 * the environment switch ([dev] glow_redraw), or Options > Effects > Glow
 * between frames: Smooth (RdSettings.glowSmooth).  An explicit
 * ICO_RD_GLOW_REDRAW ("1" or "0") wins over the row, both ways; the row
 * is read at every present (it changes while the game runs) */
enum { SRC_NONE, SRC_ENV, SRC_ROW };

#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
static int blindArm(void); /* the blind test's arm (rd_blind.h), at the file's end */
#endif

static int redrawSource(void)
{
    static int env = -1;
#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
    /* a release candidate's blind test (rd_glow_blind_set) wins over both
       while it runs: arm A the chain redrawn (counted as the A/B switch's),
       arm B held */
    const int blind = blindArm();
    if (blind >= 0) {
        return blind == 0 ? SRC_ENV : SRC_NONE;
    }
#endif
    if (env < 0) {
        const char *e = getenv("ICO_RD_GLOW_REDRAW");
        env = e && e[0] == '1' ? 1 : e && e[0] == '0' ? 0 : 2; /* 2: not set */
    }
    if (env != 2) {
        return env ? SRC_ENV : SRC_NONE;
    }
    return g_rd.settings.glowSmooth ? SRC_ROW : SRC_NONE;
}

static bool redrawOn(void)
{
    return redrawSource() != SRC_NONE;
}

/* the chain's buffers */
enum { B_WORK0, B_WORK1, B_WORK2, B_PAD, B_WORK3, B_COUNT };

static void bufferIds(uint32_t id[B_COUNT])
{
    id[B_WORK0] = rd_target(RD_TARGET_WORK0).id;
    id[B_WORK1] = rd_target(RD_TARGET_WORK1).id;
    id[B_WORK2] = rd_target(RD_TARGET_WORK2).id;
    id[B_PAD] = rd_target(RD_TARGET_WORK2_PAD).id;
    id[B_WORK3] = rd_target(RD_TARGET_WORK3).id;
}

/* the bit of the chain's buffer c draws into when c is one of the chain's
 * draws (a FLARE, BLOOM or EYE_BLUR sprite; with screens, also a screen
 * draw: the sun's fans), else 0 */
static unsigned chainBit(const RdCmd *c, const RdStateBlock *st, const uint32_t id[B_COUNT],
                         bool screens)
{
    if (c->type == RDC_POST_STUB) {
        if (c->b[0] != RD_POST_FLARE && c->b[0] != RD_POST_BLOOM && c->b[0] != RD_POST_EYE_BLUR) {
            return 0;
        }
    } else if (c->type != RDC_SCREEN || !screens) {
        return 0;
    }
    for (int b = 0; b < B_COUNT; b++) {
        if (id[b] && st->color == id[b]) {
            return 1u << b;
        }
    }
    return 0;
}

static bool texOf(uint32_t id, uint32_t v[3])
{
    const RdTargetRec *t = rd__target_rec(id);
    if (!t || !t->color.id) {
        return false;
    }
    v[0] = t->color.id;
    v[1] = t->tw;
    v[2] = t->th;
    return true;
}

/* this tick's copy: the frame, and WORK3_HELD's and WORK3's textures, and
   the first present's screen-view (the held glow's camera, rd_glow_offset.h) */
static struct {
    bool valid;
    uint32_t number, held[3], work[3];
    float sv[16];
} s_copy;

/* the held presents' camera offsets in the window (rd__glow_hold_block) */
static RdGlowOffsets s_off;

static int s_last = RD_GLOW_NONE;
static uint64_t s_why[RD_GLOW_COUNT];

static int outcome(int why)
{
    s_last = why;
    s_why[why]++;
    if (why == RD_GLOW_HELD) {
        rd__perf_glow_held();
    }
    return why;
}

int rd__glow_hold(RdFrame *f, int firstOfTick)
{
    uint32_t id[B_COUNT];
    bufferIds(id);
    const uint32_t held = rd_target(RD_TARGET_WORK3_HELD).id;
    const int head = rd__first_list((int)f->keep);
    /* the chain's list and its last sprite into WORK3 (the eye blur's, or
     * its sun's tint) */
    int list = -1;
    uint32_t last = 0;
    RdStateBlock st = f->startState;
    for (int l = head; l < RD_LIST_COUNT; l++) {
        for (uint32_t i = 0; i < f->lists[l].count; i++) {
            const RdCmd *c = &f->lists[l].cmds[i];
            if (rd__apply_state(&st, c)) {
                continue;
            }
            if (c->type == RDC_POST_STUB && (chainBit(c, &st, id, false) & (1u << B_WORK3))) {
                list = l;
                last = i;
            }
        }
    }
    uint32_t heldTex[3], workTex[3];
    const bool targets = held && texOf(held, heldTex) && texOf(id[B_WORK3], workTex) &&
                         heldTex[1] == workTex[1] && heldTex[2] == workTex[2];
    if (firstOfTick) {
        s_copy.valid = false;
        if (list >= 0 && targets && !redrawOn() &&
            rd__interp_copy_at(list, last + 1, id[B_WORK3], held, id[B_WORK3])) {
            s_copy.valid = true;
            s_copy.number = f->number;
            memcpy(s_copy.held, heldTex, sizeof(heldTex));
            memcpy(s_copy.work, workTex, sizeof(workTex));
            memcpy(s_copy.sv, f->vu.screenView, sizeof(s_copy.sv));
        }
        return outcome(list >= 0 ? RD_GLOW_FIRST : RD_GLOW_NONE);
    }
    if (list < 0) {
        return outcome(RD_GLOW_NONE);
    }
    if (redrawOn()) {
        return outcome(redrawSource() == SRC_ENV ? RD_GLOW_DEV : RD_GLOW_SMOOTH);
    }
    if (!s_copy.valid || s_copy.number != f->number || !targets ||
        memcmp(s_copy.held, heldTex, sizeof(heldTex)) != 0 ||
        memcmp(s_copy.work, workTex, sizeof(workTex)) != 0) {
        return outcome(RD_GLOW_NO_COPY);
    }
    /* what the frame reads of the buffers once the chain is gone: a buffer
     * the chain drew is stale until another draw writes it (WORK3 from the
     * copy back, after the chain's last write).  Any write counts as
     * covering the buffer: this scan cannot decide a draw's covered texels
     * or the texels a sampling draw reads (both follow from the replay's
     * transforms and UVs), so a partial write followed by a wider read
     * reads, outside the write, what earlier presents left there: the
     * tick's chain on a still tick (the same bytes as a redraw), the tick's
     * first present's during a pan, as the held glow itself.  The one such
     * case known is the depth of field's column 0 of WORK0 and WORK1
     * (WORK_BUFFERS.md, VD-25); an exact rule would redraw the chain at
     * every present with the depth of field */
    unsigned stale = 0;
    st = f->startState;
    for (int l = head; l < RD_LIST_COUNT; l++) {
        for (uint32_t i = 0; i < f->lists[l].count; i++) {
            const RdCmd *c = &f->lists[l].cmds[i];
            if (rd__apply_state(&st, c)) {
                continue;
            }
            const unsigned bit = l == list ? chainBit(c, &st, id, true) : 0u;
            if (bit) {
                stale |= bit;
                if (i == last) {
                    stale &= ~(1u << B_WORK3);
                }
                continue;
            }
            for (int b = 0; b < B_COUNT; b++) {
                if ((stale & (1u << b)) && rd__interp_reads(c, &st, id[b])) {
                    return outcome(RD_GLOW_READ);
                }
            }
            for (int b = 0; b < B_COUNT; b++) {
                if (rd__interp_writes(c, &st, id[b])) {
                    stale &= ~(1u << b);
                }
            }
        }
    }
    if (!rd__interp_copy_at(list, last + 1, held, id[B_WORK3], id[B_WORK3])) {
        return outcome(RD_GLOW_NO_COPY);
    }
    const uint32_t scene = rd_target(RD_TARGET_SCENE).id;
    st = f->startState;
    for (int l = head; l <= list; l++) {
        for (uint32_t i = 0; i < f->lists[l].count; i++) {
            RdCmd *c = &f->lists[l].cmds[i];
            if (rd__apply_state(&st, c)) {
                continue;
            }
            if (l == list && chainBit(c, &st, id, true)) {
                /* the mask's place: SCENE's columns repeated there */
                const bool readsScene =
                    c->type == RDC_POST_STUB && scene && rd__interp_reads(c, &st, scene);
                c->type = RDC_NOP; /* the copy back at last + 1 is an RDC_COPY: kept */
                c->b[6] = readsScene ? HELD_SCENE_READ : c->b[6];
            }
        }
    }
    {
        /* how far the pasted glow's camera is from this present's */
        double px;
        if (rd_glow_offset(s_copy.sv, f->vu.screenView, &px)) {
            rd_glow_offsets_add(&s_off, px);
        } else {
            s_off.refused++;
        }
    }
    return outcome(RD_GLOW_HELD);
}

bool rd__glow_hold_mask(const RdCmd *c)
{
    return c->type == RDC_NOP && c->b[6] == HELD_SCENE_READ &&
           (c->b[0] == RD_POST_FLARE || c->b[0] == RD_POST_BLOOM || c->b[0] == RD_POST_EYE_BLUR);
}

void rd__glow_hold_nop(Replay *r, const RdCmd *c)
{
    if (rd__glow_hold_mask(c)) {
        rd__scene_border_due(r);
    }
}

const char *rd__glow_hold_text(int why)
{
    switch (why) {
    case RD_GLOW_HELD:
        return "glow held";
    case RD_GLOW_FIRST:
        return "glow drawn (the tick's first present)";
    case RD_GLOW_DEV:
        return "glow redrawn ([dev] glow_redraw)";
    case RD_GLOW_SMOOTH:
        return "glow redrawn (Glow between frames: Smooth)";
    case RD_GLOW_NO_COPY:
        return "glow redrawn (no copy of this tick's)";
    case RD_GLOW_READ:
        return "glow redrawn (another draw reads the chain's buffers)";
    default:
        return "no glow";
    }
}

int rd__glow_hold_last(void)
{
    return s_last;
}

uint64_t rd__glow_hold_count(int why)
{
    return why >= 0 && why < RD_GLOW_COUNT ? s_why[why] : 0;
}

void rd__glow_hold_block(void)
{
    {
        /* the pricing units between ticks (rd_tween.h), on the same beat */
        char tw[640];
        rd__tween_block_text(tw, sizeof(tw));
        if (tw[0]) {
            rd__log("interp: between ticks%s", tw);
        }
    }
    const uint64_t *w = s_why;
    if (w[RD_GLOW_HELD] + w[RD_GLOW_FIRST] + w[RD_GLOW_DEV] + w[RD_GLOW_SMOOTH] +
            w[RD_GLOW_NO_COPY] + w[RD_GLOW_READ] ==
        0) {
        memset(s_why, 0, sizeof(s_why));
        rd_glow_offsets_reset(&s_off);
        return; /* no glow drawn in the block */
    }
    char off[192];
    (void)rd_glow_offsets_text(&s_off, off, sizeof(off));
    rd_glow_offsets_reset(&s_off);
    rd__log("interp: glow between ticks: %s: %llu later presents pasted the tick's glow without "
            "its chain; the chain drawn at %llu first presents, %llu later ones with [dev] "
            "glow_redraw, %llu later ones with Glow between frames: Smooth, %llu without this "
            "tick's copy, %llu whose other draws read its buffers; %llu presents without a glow%s",
            redrawSource() == SRC_ENV   ? "redrawn ([dev] glow_redraw = true)"
            : redrawSource() == SRC_ROW ? "redrawn (Glow between frames: Smooth)"
                                        : "held",
            (unsigned long long)w[RD_GLOW_HELD], (unsigned long long)w[RD_GLOW_FIRST],
            (unsigned long long)w[RD_GLOW_DEV], (unsigned long long)w[RD_GLOW_SMOOTH],
            (unsigned long long)w[RD_GLOW_NO_COPY], (unsigned long long)w[RD_GLOW_READ],
            (unsigned long long)w[RD_GLOW_NONE], off);
    memset(s_why, 0, sizeof(s_why));
}

#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
/* the blind test's arm (rd_blind.h): -1 none, set on the window's thread,
   read by the renderer at its next present */
static int s_blindArm = -1;

static int blindArm(void)
{
    return __atomic_load_n(&s_blindArm, __ATOMIC_ACQUIRE);
}

void rd_glow_blind_set(int arm)
{
    __atomic_store_n(&s_blindArm, arm < 0 ? -1 : arm ? 1 : 0, __ATOMIC_RELEASE);
}
#endif
