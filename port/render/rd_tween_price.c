/* rd_tween_price.c: a release candidate's pricing forms for the pictures
 * between ticks (rd_price_env.h ICO_RD_TWEEN_SHADOW=skip).
 *
 * rd__tween_price edits rd__interp_frame's frame after the glow's hold (a
 * later picture of a tick, firstOfTick 0, not a keep frame): list 3's shadow
 * window (RD_TWEEN_LIST) made RDC_NOP, every other field kept as the bench's
 * knock-outs keep them (rd_bench.c rd_bench_mask): the window's reset and
 * count (RDC_SHADOW_RESET, RDC_SHADOW_RESOLVE), the volumes
 * (RDC_SHADOW_STRIP), the levels (an action drawn into SHADOW0, 1 or 2) and
 * the composites (an action on SCENE whose texture, or whose post record's
 * source, is a level): rd_bench.c classOf's WINDOW, VOLUMES, LEVELS and
 * COMPOSITES classes.  The picture has no shadows on those pictures: a price
 * (the upper bound of keeping the shadow between ticks), never a default.
 * The picture's record says so (RdPerfRecord.tweenPrice, rd_perf.c), the
 * 10 s `perf ticks` line counts them (rd_perf_tick.c). */
#include <stdio.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_price_env.h"
#include "rd_tween.h" /* rd__tween_note */

/* the list the shadow window is drawn in (the cost split's "list 3" rows) */
#define RD_TWEEN_LIST 3

#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
static bool isLevel(uint32_t t)
{
    return t && (t == rd_target(RD_TARGET_SHADOW0).id || t == rd_target(RD_TARGET_SHADOW1).id ||
                 t == rd_target(RD_TARGET_SHADOW2).id);
}

/* the target a texture id is (0 an image or none) */
static uint32_t targetOf(uint32_t texId)
{
    const RdTexRec *t = texId ? rd__tex_rec(texId) : NULL;
    return t && t->kind == RD_TEXKIND_TARGET ? t->target : 0u;
}

/* whether c under st is one of the shadow window's actions */
static bool shadowAction(const RdFrame *f, const RdCmd *c, const RdStateBlock *st)
{
    if (c->type == RDC_SHADOW_STRIP || c->type == RDC_SHADOW_RESET ||
        c->type == RDC_SHADOW_RESOLVE) {
        return true;
    }
    if (isLevel(st->color)) {
        return true;
    }
    if (st->color != rd_target(RD_TARGET_SCENE).id) {
        return false;
    }
    uint32_t src = st->ds.texEnabled ? targetOf(st->tex) : 0u;
    if (c->type == RDC_POST_STUB && f->payload &&
        (uint64_t)c->u[1] + sizeof(RdPostRec) <= f->payloadSize) {
        RdPostRec p;
        memcpy(&p, f->payload + c->u[1], sizeof(p));
        if (p.src) {
            src = p.src; /* a source the record names (rd_bench.c reads it so) */
        }
    }
    return isLevel(src);
}

/* list 3's shadow actions made RDC_NOP: how many */
static uint32_t skipShadow(RdFrame *f)
{
    RdStateBlock st = f->startState;
    uint32_t n = 0;
    for (int l = rd__first_list((int)f->keep); l <= RD_TWEEN_LIST; l++) {
        for (uint32_t i = 0; i < f->lists[l].count; i++) {
            RdCmd *c = &f->lists[l].cmds[i];
            if (rd__apply_state(&st, c) || c->type == RDC_NOP || c->type == RDC_OVERLAY_TEXT) {
                continue;
            }
            if (l == RD_TWEEN_LIST && shadowAction(f, c, &st)) {
                c->type = RDC_NOP;
                n++;
            }
        }
    }
    return n;
}

static struct {
    bool said;
    uint64_t pictures, actions; /* since the start */
} s_tw;
#endif

unsigned rd__tween_price(RdFrame *f, int firstOfTick)
{
    rd__tween_note(f, firstOfTick); /* the hold and the stub act at its replay (rd_tween.h) */
#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
    const int mode =
        rd__price_tween_shadow() == RD_TWEEN_SHADOW_SKIP ? RD_TWEEN_SHADOW_SKIP : RD_TWEEN_OFF;
    if (!f || !rd__price_tween_takes(mode, firstOfTick, (int)f->keep, true)) {
        return 0;
    }
    const uint32_t n = skipShadow(f);
    if (!n) {
        return 0; /* no shadow window in the frame: not counted */
    }
    s_tw.pictures++;
    s_tw.actions += n;
    rd__perf_tween_took(RD_TWEEN_TOOK_SHADOW);
    if (!s_tw.said) {
        s_tw.said = true;
        rd__log("ICO_RD_TWEEN_SHADOW=skip: frame %u's picture between ticks drawn without list "
                "3's shadow window (%u actions: its reset, volumes, count, levels and "
                "composites); every such picture so, counted in the perf ticks line (a price: "
                "no shadows on those pictures; reported once)",
                f->number, n);
    }
    return RD_TWEEN_TOOK_SHADOW;
#else
    (void)f;
    (void)firstOfTick;
    return 0;
#endif
}
