/* rd_bench_test: the rc bench's classes and masks (rd_bench.h) over a frame
 * built by hand, no device.
 *
 * The frame holds, list by list, a command of every class the bench knocks
 * out, and the table kWant gives each command's classes as the rules in
 * rd_bench.h say them (an action has RD_BENCH_C_ACTION; a state command,
 * a NOP and the deferred text none).  Checked:
 *   - rd_bench_classify gives exactly kWant (its texture sources and list
 *     0's screen boxes from the test's own functions);
 *   - rd_bench_frame_classes (the rc window's effects' pick) gives the
 *     frame's effects as kWant has them (the aura);
 *   - each class's mask makes NOPs of exactly the commands kWant puts in
 *     it, the others left byte for byte;
 *   - a list's mask takes that list's actions and none of its state;
 *   - the baseline's mask makes the lists whole again;
 *   - rd_bench_variants without a device: the baseline, each list with an
 *     action, each class with a command, in the table's order, no switch
 *     (the shadow chain's draw-at-a-time rows after the levels': the count's
 *     draw, the level the frame has, SHADOW0, and its composite's source,
 *     SHADOW2);
 *   - the rows' marks (rd_bench_variant_marks): a list's, list 0's and list 3's
 *     knock-outs pinned, an effect's not, every knock-out leaving work out, the
 *     families; the pinned form (rd_bench_pin_skips): the NOPs put back and marked,
 *     the walk's test (rd_bench_skip.h) true at exactly those until cleared;
 *   - this release's experiment rows (rd_try_rows.h, "v124:"): the adreno
 *     family alone, the paste row with its knocked class leaving work out;
 *     the next release's ("v125:"): the adreno family alone, lists 1 and 2's
 *     knock-out pinned, the list rows leaving work out, the frame rate
 *     counter's rows and the flat entry's row over a refused self-test not;
 *   - the hidden-by-depth rows (rd_zhide.h): their marks (the scene family,
 *     the draws row leaving work out, both counted as rows that replace
 *     draws); the hook
 *     (rd__zhide_arm, rd__zhide_skip): the draws row leaves out exactly the
 *     hidden commands by mesh and payload offset and counts each, the
 *     triangles row leaves out none and counts each command's marked ones, off
 *     leaves out and counts nothing;
 *   - rd_bench_held_read (the live check's held verdict): a tick's later
 *     present's head copies from FEED_HELD and DISPLAY_HELD and the held
 *     glow's copy back from WORK3_HELD found at their place; the first
 *     present's copies into them, a held target written before its read, a
 *     keep frame's skipped lists, no held target and no frame give none;
 *   - rd_live_held_plan (the held targets kept with a live picture and
 *     written back): a later present's FEED_HELD alone, a first present's
 *     FEED_HELD with FEED128 to write back into, none where FEED128 was
 *     drawn before the head copy or FEED_HELD written after it, refused
 *     where FEED_HELD is written after its read; rd_live_held_unkept: the
 *     targets read before written less the kept ones.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rd_bench.h"
#include "rd_bench_fx.h"   /* the frame's classes for the effects' pick */
#include "rd_bench_skip.h" /* the pinned rows' actions passed over at the walk */
#include "rd_live_held.h"
#include "rd_try_rows.h" /* this release's experiment rows' marks */
#include "rd_zhide.h"    /* the hidden-by-depth rows' hook */

static int s_fail;

#define CHECK(cond, ...)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            s_fail++;                                                                              \
        }                                                                                          \
    } while (0)

#define B(c) RD_BENCH_BIT(RD_BENCH_C_##c)
#define ACT B(ACTION)

enum { TEX_SHADOW2 = 100, TEX_WORK3 = 101, TEX_WORK2 = 102 };

#define TEMP_COUNT 0x10014u

typedef struct Want {
    int l;
    uint8_t type;
    uint32_t u0, u1;
    uint8_t b0;
    uint32_t cls;
} Want;

static uint32_t T(RdTargetId t)
{
    return rd_target(t).id;
}

static uint32_t srcOf(uint32_t tex, void *user)
{
    (void)user;
    switch (tex) {
    case TEX_SHADOW2:
        return T(RD_TARGET_SHADOW2);
    case TEX_WORK3:
        return T(RD_TARGET_WORK3);
    case TEX_WORK2:
        return T(RD_TARGET_WORK2);
    default:
        return 0;
    }
}

/* mesh 7 covers half its target, every other draw a tenth */
static double areaOf(const RdFrame *f, const RdCmd *c, const RdStateBlock *st, void *user)
{
    (void)f;
    (void)st;
    (void)user;
    return c->u[0] == 7 ? 0.5 : 0.1;
}

/* a frame of up to four commands a list, each {list, type, u0, u1}, and its
   held read: want the target (0 none) at list wl command wc */
typedef struct HeldCmd {
    int l;
    uint8_t type;
    uint32_t u0, u1;
} HeldCmd;

static void heldCase(const char *name, const HeldCmd *cmds, int n, uint32_t keep, uint32_t want,
                     int wl, uint32_t wc)
{
    static RdCmd store[RD_LIST_COUNT][4];
    RdFrame f;
    memset(&f, 0, sizeof(f));
    memset(store, 0, sizeof(store));
    f.keep = keep;
    for (int k = 0; k < n; k++) {
        RdCmdList *cl = &f.lists[cmds[k].l];
        cl->cmds = store[cmds[k].l];
        RdCmd *c = &cl->cmds[cl->count++];
        c->type = cmds[k].type;
        c->u[0] = cmds[k].u0;
        c->u[1] = cmds[k].u1;
    }
    int l = 99;
    uint32_t i = 99;
    const uint32_t got = rd_bench_held_read(&f, &l, &i);
    CHECK(got == want, "%s: the held read %u, want %u", name, got, want);
    CHECK(l == wl && i == wc, "%s: at list %d command %u, want list %d command %u", name, l, i, wl,
          wc);
}

/* rd_bench_held_read over frames built by hand */
static void heldReads(void)
{
    const uint32_t feed = T(RD_TARGET_FEED128), feedHeld = T(RD_TARGET_FEED_HELD),
                   disp = T(RD_TARGET_DISPLAY), dispHeld = T(RD_TARGET_DISPLAY_HELD),
                   work3 = T(RD_TARGET_WORK3), work3Held = T(RD_TARGET_WORK3_HELD),
                   scene = T(RD_TARGET_SCENE);
    {
        /* the rc23 phone's frames 5036 and 4919 begin so (list 0 command 0) */
        const HeldCmd c[] = {{0, RDC_COPY, feedHeld, feed},
                             {0, RDC_TEST, 0, 0},
                             {0, RDC_TARGET, scene, scene},
                             {8, RDC_TARGET, feed, 0}};
        heldCase("a later present's aura feedback", c, 4, 0, feedHeld, 0, 0);
    }
    {
        const HeldCmd c[] = {{0, RDC_COPY, feed, feedHeld}, {8, RDC_TARGET, feed, 0}};
        heldCase("the tick's first present (FEED128 into FEED_HELD)", c, 2, 0, 0, -1, 0);
    }
    {
        const HeldCmd c[] = {{0, RDC_COPY, dispHeld, disp}, {0, RDC_COPY, feedHeld, feed}};
        heldCase("the motion blur's old frame first", c, 2, 0, dispHeld, 0, 0);
    }
    {
        const HeldCmd c[] = {
            {7, RDC_TARGET, scene, scene}, {7, RDC_NOP, 0, 0}, {7, RDC_COPY, work3Held, work3}};
        heldCase("the held glow's copy back", c, 3, 0, work3Held, 7, 2);
    }
    {
        const HeldCmd c[] = {{0, RDC_CLEAR, feedHeld, 0}, {0, RDC_COPY, feedHeld, feed}};
        heldCase("written before it is read", c, 2, 0, 0, -1, 0);
    }
    {
        const HeldCmd c[] = {{0, RDC_COPY, feedHeld, feed}, {11, RDC_TARGET, scene, scene}};
        heldCase("a keep frame (lists 11-12 alone)", c, 2, 1, 0, -1, 0);
    }
    {
        const HeldCmd c[] = {{0, RDC_COPY, scene, feed}, {8, RDC_COPY, feed, scene}};
        heldCase("no held target", c, 2, 0, 0, -1, 0);
    }
    int l = 5;
    uint32_t i = 5;
    CHECK(rd_bench_held_read(NULL, &l, &i) == 0 && l == -1 && i == 0, "no frame: none");
}

/* one frame (HeldCmd as above) for the plan */
static RdFrame *planFrame(const HeldCmd *cmds, int n)
{
    static RdCmd store[RD_LIST_COUNT][4];
    static RdFrame f;
    memset(&f, 0, sizeof(f));
    memset(store, 0, sizeof(store));
    for (int k = 0; k < n; k++) {
        RdCmdList *cl = &f.lists[cmds[k].l];
        cl->cmds = store[cmds[k].l];
        RdCmd *c = &cl->cmds[cl->count++];
        c->type = cmds[k].type;
        c->u[0] = cmds[k].u0;
        c->u[1] = cmds[k].u1;
    }
    return &f;
}

/* rd_live_held_plan: what the live check keeps with a picture and writes
   back (rd_live_held.h) */
static void heldPlans(void)
{
    const uint32_t feed = T(RD_TARGET_FEED128), feedHeld = T(RD_TARGET_FEED_HELD),
                   work0 = T(RD_TARGET_WORK0), scene = T(RD_TARGET_SCENE);
    RdLiveHeldPlan p[RD_LIVE_HELD_MAX];
    const char *why = "x";
    {
        const HeldCmd c[] = {
            {0, RDC_COPY, feedHeld, feed}, {8, RDC_TARGET, feed, 0}, {8, RDC_CLEAR, feed, 0}};
        const int n = rd_live_held_plan(planFrame(c, 3), p, RD_LIVE_HELD_MAX, &why);
        CHECK(n == 1 && p[0].held == feedHeld && p[0].also == 0 && p[0].list == 0 &&
                  p[0].cmd == 0 && why == NULL,
              "a later present: FEED_HELD kept, written back alone (%d)", n);
    }
    {
        const HeldCmd c[] = {{0, RDC_COPY, feed, feedHeld}, {8, RDC_CLEAR, feed, 0}};
        const int n = rd_live_held_plan(planFrame(c, 2), p, RD_LIVE_HELD_MAX, &why);
        CHECK(n == 1 && p[0].held == feedHeld && p[0].also == feed,
              "the tick's first present: FEED_HELD kept, written back into FEED128 too (%d)", n);
    }
    {
        const HeldCmd c[] = {{0, RDC_CLEAR, feed, 0}, {0, RDC_COPY, feed, feedHeld}};
        const int n = rd_live_held_plan(planFrame(c, 2), p, RD_LIVE_HELD_MAX, &why);
        CHECK(n == 0, "FEED128 drawn before the head copy: its start is not FEED_HELD's (%d)", n);
    }
    {
        const HeldCmd c[] = {{0, RDC_COPY, feed, feedHeld}, {9, RDC_CLEAR, feedHeld, 0}};
        const int n = rd_live_held_plan(planFrame(c, 2), p, RD_LIVE_HELD_MAX, &why);
        CHECK(n == 0, "FEED_HELD written again after the first present's copy: none (%d)", n);
    }
    {
        const HeldCmd c[] = {{0, RDC_COPY, feedHeld, feed}, {9, RDC_CLEAR, feedHeld, 0}};
        why = NULL;
        const int n = rd_live_held_plan(planFrame(c, 2), p, RD_LIVE_HELD_MAX, &why);
        CHECK(n == -1 && why != NULL, "FEED_HELD written after its read: not kept (%d)", n);
    }
    {
        const HeldCmd c[] = {{0, RDC_COPY, scene, feed}};
        const int n = rd_live_held_plan(planFrame(c, 1), p, RD_LIVE_HELD_MAX, &why);
        CHECK(n == 0 && why == NULL, "no held target: none (%d)", n);
    }
    {
        /* what a carried picture reads before writing it, not kept */
        const HeldCmd c[] = {{0, RDC_COPY, feedHeld, feed}, {0, RDC_COPY, work0, scene}};
        char names[128];
        RdLiveHeld kept;
        memset(&kept, 0, sizeof(kept));
        kept.n = 1;
        kept.e[0].slot = RD_TARGET_FEED_HELD;
        kept.e[0].alsoSlot = RD_LIVE_HELD_NONE;
        const int all = rd_live_held_unkept(planFrame(c, 2), NULL, names, sizeof(names));
        const int left = rd_live_held_unkept(planFrame(c, 2), &kept, names, sizeof(names));
        CHECK(all == 2 && left == 1 && names[0] != '\0',
              "unkept: FEED_HELD and WORK0, WORK0 alone with FEED_HELD kept (%d, %d)", all, left);
    }
}

int main(void)
{
    const uint32_t scene = T(RD_TARGET_SCENE), gs = 848u | (448u << 16);
    /* u1 of a TARGET: the depth; of a POST_STUB: the RdPostRec's offset (0) */
    const Want kWant[] = {
        {0, RDC_TARGET, scene, scene, 0, 0},
        {0, RDC_CLEAR, scene, 0, 0, ACT},
        {0, RDC_TEST, 0, 0, 0, 0},
        {0, RDC_MESH, 5, 0, 0, ACT},
        {0, RDC_TEST, 0, 0, 1, 0},
        {0, RDC_MESH, 6, 0, 0, ACT | B(L0_ALPHA)},
        {0, RDC_TEST, 0, 0, 0, 0},
        {0, RDC_MESH, 7, 0, 0, ACT | B(L0_LARGE)},
        {0, RDC_ABE, 0, 0, 1, 0},
        {0, RDC_SKINNED, 8, 0, 0, ACT | B(L0_ALPHA)},
        {0, RDC_ABE, 0, 0, 0, 0},
        {3, RDC_TARGET, TEMP_COUNT, scene, 0, 0},
        {3, RDC_SHADOW_RESET, 0, 0, 0, ACT | B(WINDOW)},
        {3, RDC_SHADOW_STRIP, 0, 0, 0, ACT | B(VOLUMES)},
        {3, RDC_SHADOW_RESOLVE, 0, 0, 0, ACT | B(WINDOW) | B(RESOLVE)},
        {3, RDC_TARGET, 0, 0, 0, 0}, /* SHADOW0 below */
        {3, RDC_TEXTURE, TEX_SHADOW2, 0, 0, 0},
        {3, RDC_SCREEN, 0, 0, 0, ACT | B(LEVELS) | B(LEVEL0)},
        {3, RDC_TARGET, scene, scene, 0, 0},
        {3, RDC_TEXTURE, TEX_SHADOW2, 0, 0, 0},
        {3, RDC_SCREEN, 0, 0, 0, ACT | B(COMPOSITES) | B(COMP2)},
        {4, RDC_TEXTURE_OFF, 0, 0, 0, 0},
        {4, RDC_POST_STUB, 0, 0, RD_POST_FOG, ACT | B(FOG) | B(FOG_ALONE) | B(FOG_SPRITE)},
        {4, RDC_SCREEN, 0, 0, 0, ACT | B(FOG) | B(FOG_ALONE)},
        {4, RDC_TARGET, scene, scene, 0, 0},
        {4, RDC_SCREEN, 0, 0, 0, ACT | B(L46_REST)},
        {7, RDC_TARGET, scene, scene, 0, 0},
        {7, RDC_TEXTURE_OFF, 0, 0, 0, 0},
        {7, RDC_POST_STUB, 0, 0, RD_POST_FLARE, ACT | B(MASK)},
        {7, RDC_TARGET, 0, scene, 0, 0}, /* WORK2 below */
        {7, RDC_POST_STUB, 0, 0, RD_POST_FLARE, ACT | B(LAMPS_SETUP)},
        {7, RDC_MESH, 9, 0, 0, ACT | B(LAMPS)},
        {7, RDC_TARGET, 0, 0, 0, 0}, /* WORK0 below */
        {7, RDC_TEXTURE, TEX_WORK2, 0, 0, 0},
        {7, RDC_POST_STUB, 0, 0, RD_POST_FLARE, ACT | B(CHAIN)},
        {7, RDC_TARGET, 0, 0, 0, 0}, /* WORK3 below */
        {7, RDC_POST_STUB, 0, 0, RD_POST_EYE_BLUR, ACT | B(CHAIN)},
        {7, RDC_TARGET, scene, scene, 0, 0},
        {7, RDC_TEXTURE, TEX_WORK3, 0, 0, 0},
        {7, RDC_POST_STUB, 0, 0, RD_POST_FLARE, ACT | B(PASTE)},
        {7, RDC_TARGET, 0, 0, 0, 0}, /* AURA_WORK below: the aura by its target */
        {7, RDC_SCREEN, 0, 0, 0, ACT | B(AURA)},
        {11, RDC_TARGET, scene, scene, 0, 0},
        {11, RDC_TEXTURE, TEX_WORK3, 0, 0, 0},
        {11, RDC_SCREEN, 0, 0, 0, ACT | B(PASTE)},
        {11, RDC_OVERLAY_TEXT, 0, 0, 0, 0},
        {11, RDC_NOP, 0, 0, 0, 0},
        {12, RDC_TARGET, 0, 0, 0, 0}, /* DISPLAY below */
        {12, RDC_POST_STUB, 0, 0, RD_POST_REDUCTION, ACT | B(REDUCTION)},
        {12, RDC_UPSCALE_POINT, 0, 0, 0, 0},
    };
    const int nWant = (int)(sizeof(kWant) / sizeof(kWant[0]));

    /* the targets the table leaves 0 */
    static const struct {
        int at;
        RdTargetId t;
    } kTargets[] = {{15, RD_TARGET_SHADOW0}, {29, RD_TARGET_WORK2},     {32, RD_TARGET_WORK0},
                    {35, RD_TARGET_WORK3},   {40, RD_TARGET_AURA_WORK}, {47, RD_TARGET_DISPLAY}};

    static RdFrame f;
    static RdCmd store[RD_LIST_COUNT][32];
    static uint32_t clsStore[RD_LIST_COUNT][32];
    static RdCmd origStore[RD_LIST_COUNT][32];
    uint32_t *cls[RD_LIST_COUNT];
    RdCmd *orig[RD_LIST_COUNT];
    int at[64][2]; /* the table's row -> list, index */
    memset(&f, 0, sizeof(f));
    static uint8_t payload[sizeof(RdPostRec)];
    memset(payload, 0, sizeof(payload)); /* src 0: the state's texture names the source */
    f.payload = payload;
    f.payloadSize = (uint32_t)sizeof(payload);
    for (int l = 0; l < RD_LIST_COUNT; l++) {
        f.lists[l].cmds = store[l];
        f.lists[l].cap = 32;
        cls[l] = clsStore[l];
        orig[l] = origStore[l];
    }
    for (int r = 0; r < nWant; r++) {
        const Want *w = &kWant[r];
        RdCmd *c = &f.lists[w->l].cmds[f.lists[w->l].count];
        memset(c, 0, sizeof(*c));
        c->type = w->type;
        c->u[0] = w->u0;
        c->u[1] = w->u1;
        c->b[0] = w->b0;
        if (w->type == RDC_TARGET) {
            c->u[2] = gs;
        }
        if (w->type == RDC_TEXTURE) {
            c->b[0] = 0; /* RdTexFn */
        }
        at[r][0] = w->l;
        at[r][1] = (int)f.lists[w->l].count;
        f.lists[w->l].count++;
    }
    for (size_t k = 0; k < sizeof(kTargets) / sizeof(kTargets[0]); k++) {
        f.lists[at[kTargets[k].at][0]].cmds[at[kTargets[k].at][1]].u[0] = T(kTargets[k].t);
    }
    for (int l = 0; l < RD_LIST_COUNT; l++) {
        memcpy(orig[l], f.lists[l].cmds, sizeof(RdCmd) * f.lists[l].count);
    }

    rd_bench_classify(&f, srcOf, areaOf, NULL, cls);
    for (int r = 0; r < nWant; r++) {
        const uint32_t got = cls[at[r][0]][at[r][1]];
        CHECK(got == kWant[r].cls, "row %d (list %d command %d, type %u): classes 0x%x, want 0x%x",
              r, at[r][0], at[r][1], kWant[r].type, got, kWant[r].cls);
    }

    /* the effects' pick's classes of the whole frame (rd_bench_fx.c, the
       renderer's sources, no area test): the motion blur, the softening
       and the aura as the table's, the aura among them */
    {
        const uint32_t fx = RD_BENCH_BIT(RD_BENCH_C_MOTION_BLUR) | RD_BENCH_BIT(RD_BENCH_C_SOFTEN) |
                            RD_BENCH_BIT(RD_BENCH_C_AURA);
        uint32_t want = 0;
        for (int r = 0; r < nWant; r++) {
            want |= kWant[r].cls & fx;
        }
        const uint32_t got = rd_bench_frame_classes(&f) & fx;
        CHECK(got == want && (want & RD_BENCH_BIT(RD_BENCH_C_AURA)) != 0,
              "the frame's effects 0x%x, want 0x%x with the aura", got, want);
        CHECK(rd_bench_frame_classes(NULL) == 0, "no frame: no class");
    }
    /* each class's mask: exactly its commands */
    for (int c = 1; c < RD_BENCH_C_COUNT; c++) {
        const uint32_t n = rd_bench_mask(&f, orig, cls, RD_BENCH_BIT(c), 0);
        uint32_t want = 0;
        for (int r = 0; r < nWant; r++) {
            const RdCmd *got = &f.lists[at[r][0]].cmds[at[r][1]];
            const RdCmd *was = &orig[at[r][0]][at[r][1]];
            if (kWant[r].cls & RD_BENCH_BIT(c)) {
                want++;
                CHECK(got->type == RDC_NOP, "class %d: row %d not a NOP", c, r);
                RdCmd x = *got;
                x.type = was->type;
                CHECK(memcmp(&x, was, sizeof(x)) == 0, "class %d: row %d changed past its type", c,
                      r);
            } else {
                CHECK(memcmp(got, was, sizeof(*got)) == 0, "class %d: row %d changed", c, r);
            }
        }
        CHECK(n == want, "class %d: %u NOPs, want %u", c, n, want);
    }
    /* list 7's mask: its actions, none of its state */
    {
        const uint32_t n = rd_bench_mask(&f, orig, cls, 0, 1u << 7);
        uint32_t want = 0;
        for (int r = 0; r < nWant; r++) {
            const RdCmd *got = &f.lists[at[r][0]].cmds[at[r][1]];
            const bool knocked = kWant[r].l == 7 && (kWant[r].cls & ACT);
            want += knocked;
            CHECK(knocked ? got->type == RDC_NOP : got->type == kWant[r].type,
                  "list 7: row %d type %u", r, got->type);
        }
        CHECK(n == want && want == 7, "list 7: %u NOPs, want %u (7)", n, want);
    }
    /* the baseline: whole again */
    CHECK(rd_bench_mask(&f, orig, cls, 0, 0) == 0, "the baseline makes no NOP");
    for (int l = 0; l < RD_LIST_COUNT; l++) {
        CHECK(memcmp(f.lists[l].cmds, orig[l], sizeof(RdCmd) * f.lists[l].count) == 0,
              "list %d whole again", l);
    }

    /* the variants without a device */
    {
        static RdBenchFrame b;
        memset(&b, 0, sizeof(b));
        b.f = f;
        for (int l = 0; l < RD_LIST_COUNT; l++) {
            b.orig[l] = orig[l];
            b.cls[l] = cls[l];
            for (uint32_t i = 0; i < f.lists[l].count; i++) {
                for (int c = 0; c < RD_BENCH_C_COUNT; c++) {
                    b.classCount[c] += (cls[l][i] >> c) & 1u;
                }
                b.listActions[l] += cls[l][i] & 1u;
            }
        }
        static const char *const kNames[] = {
            "baseline",
            "without list 0",
            "without list 3",
            "without list 4",
            "without list 7",
            "without list 11",
            "without list 12",
            "without the shadow volumes' draws",
            "without the shadow window (reset, volumes, count, levels)",
            "without the shadow levels",
            "without the shadow count's draw (the levels read the count as it was)",
            "without the shadow level SHADOW0",
            "without the shadow composite of SHADOW2 (the first)",
            "without the shadow composites",
            "without the fog (and the crack fill it arms)",
            "without the lamps' set-up (WORK2's clears, the depth fill)",
            "without the lamps' meshes",
            "without the glow mask",
            "without the blur chain",
            "without the glow paste",
            "without the aura",
            "without the reduction (its draws: DISPLAY not drawn)",
            "list 0 without its alpha-tested and blended draws",
            "list 0 without its draws over a quarter of the picture",
        };
        const int want = (int)(sizeof(kNames) / sizeof(kNames[0]));
        RdBenchVariant v[48];
        const int n = rd_bench_variants(&b, v, 48);
        CHECK(n == want, "%d variants, want %d", n, want);
        for (int i = 0; i < n && i < want; i++) {
            CHECK(strcmp(v[i].name, kNames[i]) == 0, "variant %d: \"%s\", want \"%s\"", i,
                  v[i].name, kNames[i]);
            CHECK(v[i].sw == RD_BENCH_S_NONE, "variant %d: a switch without a device", i);
        }
        CHECK(n > 8 &&
                  v[8].classes ==
                      (RD_BENCH_BIT(RD_BENCH_C_WINDOW) | RD_BENCH_BIT(RD_BENCH_C_VOLUMES) |
                       RD_BENCH_BIT(RD_BENCH_C_LEVELS)) &&
                  v[8].sum == 2,
              "the window's knock-out holds the volumes and the levels, in the parts' sum");
        CHECK(n > 4 && v[4].lists == (1u << 7) && v[4].sum == 1 && v[4].knock,
              "list 7's knock-out");
        CHECK(v[0].knock == 0 && v[0].classes == 0 && v[0].lists == 0, "the baseline");
        /* the list counts the variants took: one action each in a list */
        CHECK(b.listActions[11] == 1 && b.listActions[12] == 1, "lists 11 and 12: one action");
    }

    /* the rows' marks (rd_bench_variant_marks): a list's and list 0's and
       list 3's knock-outs pinned (passed over at the walk, every plan the baseline's), an
       effect's not; every knock-out leaves work out; the families the host chooses rows by */
    {
        static const struct {
            const char *name;
            uint32_t classes, lists;
            int pin, removes;
            unsigned fam;
        } kMarks[] = {
            {"baseline", 0, 0, 0, 0, ICO_BENCH_FAM_ALL},
            {"without list 11", 0, 1u << 11, 1, 1, ICO_BENCH_FAM_EFFECTS},
            {"without list 3", 0, 1u << 3, 1, 1, ICO_BENCH_FAM_SHADOWS},
            {"without list 0", 0, 1u << 0, 1, 1, ICO_BENCH_FAM_SCENE},
            {"without the fog", B(FOG), 0, 0, 1, ICO_BENCH_FAM_EFFECTS},
            {"without the glow mask", B(MASK), 0, 0, 1, ICO_BENCH_FAM_GLOW},
            {"the softening not drawn", B(SOFTEN), 0, 0, 1, ICO_BENCH_FAM_EFFECTS},
            {"list 0 alpha", B(L0_ALPHA), 0, 1, 1, ICO_BENCH_FAM_SCENE},
            {"the count", B(RESOLVE), 0, 1, 1, ICO_BENCH_FAM_SHADOWS},
            {"the window", B(WINDOW) | B(VOLUMES) | B(LEVELS), 0, 1, 1, ICO_BENCH_FAM_SHADOWS},
            {"a mixed knock-out", B(VOLUMES) | B(AURA), 0, 0, 1,
             ICO_BENCH_FAM_SHADOWS | ICO_BENCH_FAM_EFFECTS},
        };

        for (size_t i = 0; i < sizeof(kMarks) / sizeof(kMarks[0]); i++) {
            RdBenchVariant v;
            memset(&v, 0, sizeof(v));
            snprintf(v.name, sizeof(v.name), "%s", kMarks[i].name);
            v.classes = kMarks[i].classes;
            v.lists = kMarks[i].lists;
            rd_bench_variant_marks(&v);
            CHECK(v.pin == kMarks[i].pin && v.removes == kMarks[i].removes &&
                      v.fam == kMarks[i].fam,
                  "%s: pin %u removes %u families 0x%x, want %d %d 0x%x", kMarks[i].name, v.pin,
                  v.removes, v.fam, kMarks[i].pin, kMarks[i].removes, kMarks[i].fam);
        }
        CHECK(!rd_bench_pins(0, 0), "nothing knocked out: not pinned");
    }

    /* the pinned form (rd_bench_pin_skips, rd_bench_skip.h): list 0's alpha-tested draws
       made NOPs by the mask, then put back in the frame with a skip mark each; the walk's
       test true at exactly those, false after the clear */
    {
        uint8_t *sk[RD_LIST_COUNT];
        for (int l = 0; l < RD_LIST_COUNT; l++) {
            sk[l] = calloc(f.lists[l].count ? f.lists[l].count : 1u, 1);
        }
        const uint32_t knocked = rd_bench_mask(&f, orig, cls, B(L0_ALPHA), 0);
        const uint32_t marked = rd_bench_pin_skips(&f, orig, sk);
        CHECK(knocked > 0 && marked == knocked, "pinned: %u marked, %u knocked out", marked,
              knocked);
        for (int l = 0; l < RD_LIST_COUNT; l++) {
            CHECK(memcmp(f.lists[l].cmds, orig[l], sizeof(RdCmd) * f.lists[l].count) == 0,
                  "pinned: list %d whole in the frame (every scan sees it)", l);
            rd__bench_skip_set(l, sk[l], f.lists[l].count);
        }
        uint32_t seen = 0;
        for (int r = 0; r < nWant; r++) {
            const bool want = (kWant[r].cls & B(L0_ALPHA)) != 0;
            const bool got = rd__bench_skip(at[r][0], (uint32_t)at[r][1]);
            seen += got;
            CHECK(got == want, "pinned: row %d passed over %d, want %d", r, got, want);
        }
        CHECK(seen == marked && rd__bench_skip_taken() == marked, "pinned: %u passed over", seen);
        rd__bench_skip_clear();
        for (int r = 0; r < nWant; r++) {
            CHECK(!rd__bench_skip(at[r][0], (uint32_t)at[r][1]), "cleared: row %d drawn", r);
        }
        for (int l = 0; l < RD_LIST_COUNT; l++) {
            free(sk[l]);
        }
    }

    /* the hidden-by-depth rows (rd_zhide.h): their marks, then the hook */
    {
        static const int kSw[2] = {RD_BENCH_S_ZHIDE_DRAWS, RD_BENCH_S_ZHIDE_TRIS};
        static const char *const kName[2] = {
            "lists 4-6's draws wholly hidden by depth left out",
            "lists 4-6's triangles wholly hidden by depth left out (marked hidden in their "
            "meshes as the content table marks)"};
        for (int i = 0; i < 2; i++) {
            RdBenchVariant v;
            memset(&v, 0, sizeof(v));
            snprintf(v.name, sizeof(v.name), "%s", kName[i]);
            v.sw = kSw[i];
            v.exact = 1;
            rd_bench_variant_marks(&v);
            CHECK(v.fam == ICO_BENCH_FAM_SCENE && v.removes == (i == 0) && v.replaces == 1 &&
                      v.pin == 0,
                  "zhide row %d: families 0x%x removes %u replaces %u pin %u", i, v.fam, v.removes,
                  v.replaces, v.pin);
        }
        /* three VU commands of two meshes: the first and third hidden, the
           second with two triangles marked hidden */
        RdZhideCmd k[3];
        memset(k, 0, sizeof(k));
        RdCmd c[4];
        memset(c, 0, sizeof(c));
        const uint32_t mesh[4] = {3, 3, 7, 7}, off[4] = {64, 512, 128, 4096};
        for (int i = 0; i < 4; i++) {
            c[i].type = RDC_MESH;
            c[i].u[0] = mesh[i];
            c[i].u[1] = off[i];
        }
        k[0] = (RdZhideCmd){rd__zhide_key(&c[0]), 1, 0};
        k[1] = (RdZhideCmd){rd__zhide_key(&c[2]), 0, 2};
        k[2] = (RdZhideCmd){rd__zhide_key(&c[1]), 1, 5};
        /* sorted by key: (3, 64), (3, 512), (7, 128) */
        const RdZhideCmd sorted[3] = {k[0], k[2], k[1]};
        RdCmd other = c[0];
        other.type = RDC_SKINNED; /* a skinned command of a hidden key: never left out */
        for (int mode = RD_ZHIDE_OFF; mode <= RD_ZHIDE_TRIS; mode++) {
            rd__zhide_arm(mode, sorted, 3);
            g_rdPerf.rowReplaced = 0;
            int out = 0;
            for (int i = 0; i < 4; i++) {
                out += rd__zhide_skip(&c[i]) ? 1 << i : 0;
            }
            out += rd__zhide_skip(&other) ? 16 : 0;
            const int wantOut = mode == RD_ZHIDE_DRAWS ? 1 | 2 : 0;
            const uint32_t wantN = mode == RD_ZHIDE_DRAWS ? 2u : mode == RD_ZHIDE_TRIS ? 7u : 0u;
            CHECK(out == wantOut && g_rdPerf.rowReplaced == wantN,
                  "zhide hook mode %d: left out 0x%x (want 0x%x), counted %u (want %u)", mode, out,
                  wantOut, g_rdPerf.rowReplaced, wantN);
        }
        rd__zhide_arm(RD_ZHIDE_OFF, NULL, 0);
        g_rdPerf.rowReplaced = 0;
        CHECK(!rd__zhide_skip(&c[0]) && g_rdPerf.rowReplaced == 0, "zhide hook disarmed");
    }

    /* list 0's Hi-Z rows (rd_vis.h rd__vis_bench_row): their marks */
    {
        static const int kSw[2] = {RD_BENCH_S_HIZ0_ON, RD_BENCH_S_HIZ0_OFF};
        static const char *const kName[2] = {"list 0: the Hi-Z test on (tile profile)",
                                             "list 0: the Hi-Z test off (the frustum skip alone)"};
        for (int i = 0; i < 2; i++) {
            RdBenchVariant v;
            memset(&v, 0, sizeof(v));
            snprintf(v.name, sizeof(v.name), "%s", kName[i]);
            v.sw = kSw[i];
            v.exact = 1;
            rd_bench_variant_marks(&v);
            CHECK(v.fam == ICO_BENCH_FAM_SCENE && v.removes == (i == 0) && v.replaces == 1 &&
                      v.pin == 0,
                  "hiz0 row %d: families 0x%x removes %u replaces %u pin %u", i, v.fam, v.removes,
                  v.replaces, v.pin);
        }
    }

    /* this release's experiment rows (rd_try_rows.h, "v124:"): the adreno
       family alone whatever classes the bench knocks out with them (the paste
       row's PASTE: not the glow family), the paste, tint and one-draw rows
       leaving work out, the half scissor and the fog by the depth test on and
       off not; all replace (TRYREV's count); every try row within the bench's
       switches */
    {
        static const int kRow[7] = {RD_TR_V124_VOL_HALF, RD_TR_V124_PASTE_CRACK, RD_TR_V124_TINT,
                                    RD_TR_V124_L0_ONE,   RD_TR_V124_L3_ONE,      RD_TR_V124_FZT_ON,
                                    RD_TR_V124_FZT_OFF};
        static const bool kRemoves[7] = {false, true, true, true, true, false, false};
        for (int i = 0; i < 7; i++) {
            RdBenchVariant v;
            memset(&v, 0, sizeof(v));
            snprintf(v.name, sizeof(v.name), "%s", rd__tr_name(kRow[i]));
            v.sw = RD_BENCH_S_TR0 + kRow[i];
            v.classes = i == 1 ? RD_BENCH_BIT(RD_BENCH_C_PASTE) : 0u;
            v.priced = rd__tr_exact(kRow[i]) ? 0 : 1;
            rd_bench_variant_marks(&v);
            CHECK(strncmp(v.name, "v124: ", 6) == 0 && v.fam == ICO_BENCH_FAM_ADRENO &&
                      v.removes == kRemoves[i] && v.replaces == 1,
                  "v124 row %d: families 0x%x removes %u replaces %u", i, v.fam, v.removes,
                  v.replaces);
        }
        CHECK(RD_BENCH_S_TR0 + RD_TR_ROWS - 1 <= RD_BENCH_S_TR_LAST,
              "the try rows past the bench's switches (%d rows)", (int)RD_TR_ROWS);
    }

    /* the next release's rows (rd_try_rows.h, "v125:"): the adreno family
       alone, lists 1 and 2's knock-out pinned with its lists, the three
       list rows leaving work out, the frame rate counter's adding it */
    {
        /* and the second-source guard's five: none leaves work out; no guard
           priced (a bound), the four levels held to the picture */
        static const int kRow[11] = {
            RD_TR_V125_LISTS12,   RD_TR_V125_L2_SECOND,   RD_TR_V125_L2_LARGEST,
            RD_TR_V125_FPS_PLAIN, RD_TR_V125_FPS_OUTLINE, RD_TR_V125_FLAT_REFUSED,
            RD_TR_V125_GUARD_OFF, RD_TR_V125_GUARD_1,     RD_TR_V125_GUARD_2,
            RD_TR_V125_GUARD_3,   RD_TR_V125_GUARD_4};
        static const bool kRemoves[11] = {true,  true,  true,  false, false, false,
                                          false, false, false, false, false};
        CHECK(rd__tr_exact(RD_TR_V125_GUARD_2) && !rd__tr_exact(RD_TR_V125_GUARD_OFF) &&
                  RD_TR_V125_GUARD_4 == RD_TR_ROWS - 1,
              "the guard's rows: the levels exact, no guard priced, the last rows");
        for (int i = 0; i < 11; i++) {
            RdBenchVariant v;
            memset(&v, 0, sizeof(v));
            snprintf(v.name, sizeof(v.name), "%s", rd__tr_name(kRow[i]));
            v.sw = RD_BENCH_S_TR0 + kRow[i];
            v.lists = i == 0 ? (1u << 1) | (1u << 2) : 0u;
            v.priced = rd__tr_exact(kRow[i]) ? 0 : 1; /* the entry's row: held to the picture */
            rd_bench_variant_marks(&v);
            CHECK(strncmp(v.name, "v125: ", 6) == 0 && v.fam == ICO_BENCH_FAM_ADRENO &&
                      v.removes == kRemoves[i] && v.replaces == 1 && v.pin == (i == 0),
                  "v125 row %d: families 0x%x removes %u replaces %u pin %u", i, v.fam, v.removes,
                  v.replaces, v.pin);
        }
    }

    heldReads();
    heldPlans();

    if (s_fail) {
        printf("rd_bench_test: %d failures\n", s_fail);
        return 1;
    }
    printf("rd_bench_test: ok\n");
    return 0;
}
