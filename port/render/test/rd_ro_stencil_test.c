/* rd_ro_stencil_test: the rule that leaves a read-only pass's stencil
 * untouched (rd_ro_stencil.c rd__ro_stencil_rule), and the form it takes
 * (rd__ro_stencil_form: the load op NONE, else the layout, ICO_RD_RO_STENCIL=
 * layout the layout alone; the table), against a model of the
 * stencil's users (docs/port/RENDER_PERF_3.md, "The shadow break's
 * stencil").
 *
 * The model generates frames of passes on SCENE's depth as the replay
 * builds them: a shadow reset opens the stencil window, the volumes count
 * into it (INCR/DECR draws), the resolve's draws test it (RESOLVE_BIT0..,
 * TEST_NONZERO) and close it; DATE's stencil bit and the shadow tiles' bit
 * 7 are set and then tested in one pass; PRIM.AA1's pairs write it.  Each
 * pass is read-only or not; the construction the replay keeps is that a
 * pass with a stencil write is never read-only (rd__fog_ro_breaks ends it),
 * and that a stencil test reads either the count (inside the window) or a
 * bit set earlier in the same pass.  Read-only passes inside a live window
 * holding the resolve's tests are generated too (the replay's scan refuses
 * them; the rule must not lean on that).  Each pass also draws stencil-free
 * draws.
 *
 * Asserts: for every pass the rule leaves untouched, no draw of the pass
 * has a stencil mode (the guard's test, rd__ro_stencil_violates, finds
 * nothing); the rule left some passes untouched (the path ran); without
 * the device's load op, or off, nothing is untouched; and the sabotage
 * twin (ICO_RD_RO_STENCIL=sabotage's rule, env 2: a live window untouched
 * too) breaks the model in some case, so the check catches a rule without
 * the window's test.  Also the guard's truth table and the why texts.
 * Exit 0 on success. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_ro_stencil.h"

static int s_fail;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__);                                   \
            fprintf(stderr, __VA_ARGS__);                                                          \
            fprintf(stderr, "\n");                                                                 \
            s_fail++;                                                                              \
        }                                                                                          \
    } while (0)

static uint32_t s_rng = 4242u;

static uint32_t rnd(uint32_t n)
{
    s_rng = s_rng * 1664525u + 1013904223u;
    return (s_rng >> 8) % n;
}

#define MAX_DRAWS 12

typedef struct {
    bool readOnly;
    bool live; /* the window open at the pass's begin */
    int n;
    uint8_t mode[MAX_DRAWS];
} Pass;

/* one pass of the model, the window's state carried in *live */
static void makePass(Pass *p, bool *live)
{
    memset(p, 0, sizeof(*p));
    p->live = *live;
    const uint32_t kind = rnd(8);
    int n = 1 + (int)rnd(MAX_DRAWS - 3);
    for (int i = 0; i < n; i++) {
        p->mode[p->n++] = RD_STENCIL_OFF;
    }
    bool writes = false;
    switch (kind) {
    case 0: /* a reset and the volumes (the window opens) */
        *live = true;
        p->live = true;
        p->mode[p->n++] = RD_STENCIL_INCR;
        p->mode[p->n++] = RD_STENCIL_DECR;
        writes = true;
        break;
    case 1: /* the resolve's tests (inside the window), then it closes */
        if (*live) {
            p->mode[p->n++] = RD_STENCIL_RESOLVE_BIT0 + (uint8_t)rnd(6);
            p->mode[p->n++] = RD_STENCIL_TEST_NONZERO;
            *live = false;
        }
        break;
    case 2: /* DATE's bit set and tested in the pass */
        p->mode[p->n++] = RD_STENCIL_DATE_TEST0_SET;
        p->mode[p->n++] = RD_STENCIL_DATE_TEST0;
        writes = true;
        break;
    case 3: /* the shadow tiles' marks and tests */
        p->mode[p->n++] = RD_STENCIL_TILE_LIVE7;
        p->mode[p->n++] = RD_STENCIL_TILE_TEST7;
        writes = true;
        break;
    default: /* stencil-free draws alone */
        break;
    }
    /* a pass with a stencil write is never read-only; a read-only pass
       holding the resolve's tests inside a live window is generated (the
       scan refuses it; the rule must not need that) */
    p->readOnly = !writes && rnd(3) != 0;
}

/* the frames under the rule with env; *untouched the passes left untouched,
 * returns the passes where the rule left a stencil untouched that a draw
 * reads */
static int runModel(bool cap, int env, int frames, int *untouched)
{
    int bad = 0;
    *untouched = 0;
    for (int f = 0; f < frames; f++) {
        bool live = false;
        const int passes = 2 + (int)rnd(10);
        for (int i = 0; i < passes; i++) {
            Pass p;
            makePass(&p, &live);
            if (!p.readOnly) {
                continue;
            }
            if (rd__ro_stencil_rule(cap, env, p.live) != RD_ROS_UNTOUCHED) {
                continue;
            }
            (*untouched)++;
            for (int d = 0; d < p.n; d++) {
                if (rd__ro_stencil_violates(true, true, p.mode[d])) {
                    bad++;
                    break;
                }
            }
        }
    }
    return bad;
}

int main(void)
{
    /* the form's table: the load op NONE first, the layout where the device
     * has no load op, env 3 (layout) the layout alone */
    for (int env = -1; env <= 3; env++) {
        for (int ln = 0; ln < 2; ln++) {
            for (int ar = 0; ar < 2; ar++) {
                const int f = rd__ro_stencil_form(ln != 0, ar != 0, env);
                const int want = env == 3 ? (ar ? RD_ROS_FORM_LAYOUT : RD_ROS_FORM_NONE)
                                 : ln     ? RD_ROS_FORM_LOAD_NONE
                                 : ar     ? RD_ROS_FORM_LAYOUT
                                          : RD_ROS_FORM_NONE;
                CHECK(f == want, "form: env %d load op none %d layout %d: %d, want %d", env, ln, ar,
                      f, want);
            }
        }
    }
    for (int i = 0; i < RD_ROS_FORM_COUNT; i++) {
        CHECK(strcmp(rd__ro_stencil_form_text(i), "?") != 0, "form %d has no text", i);
    }
    /* the rule's table (env 3, the layout forced, as 1) */
    for (int env = -1; env <= 3; env++) {
        for (int live = 0; live < 2; live++) {
            const int w0 = rd__ro_stencil_rule(false, env, live != 0);
            CHECK(w0 == RD_ROS_CAP, "no load op: %d for env %d live %d", w0, env, live);
            const int w1 = rd__ro_stencil_rule(true, env, live != 0);
            const int want = env == 0             ? RD_ROS_OFF
                             : (live && env != 2) ? RD_ROS_LIVE
                                                  : RD_ROS_UNTOUCHED;
            CHECK(w1 == want, "env %d live %d: %d, want %d", env, live, w1, want);
        }
    }
    /* the guard's test */
    CHECK(!rd__ro_stencil_violates(false, true, RD_STENCIL_DATE_TEST0), "guard: pass loaded");
    CHECK(!rd__ro_stencil_violates(true, false, RD_STENCIL_DATE_TEST0), "guard: no depth");
    CHECK(!rd__ro_stencil_violates(true, true, RD_STENCIL_OFF), "guard: no stencil mode");
    CHECK(rd__ro_stencil_violates(true, true, RD_STENCIL_TILE_TEST7), "guard: a test missed");
    CHECK(rd__ro_stencil_violates(true, true, RD_STENCIL_RESOLVE_BIT0), "guard: resolve missed");
    /* the model */
    const int frames = 20000;
    int untouched = 0;
    int bad = runModel(true, -1, frames, &untouched);
    CHECK(bad == 0, "the rule left %d read stencils untouched", bad);
    CHECK(untouched > frames / 4, "the rule left only %d passes untouched (the path ran)",
          untouched);
    printf("rd_ro_stencil_test: %d frames, %d read-only passes left untouched, %d read\n", frames,
           untouched, bad);
    int u1 = 0;
    bad = runModel(true, 1, frames, &u1);
    CHECK(bad == 0 && u1 > 0, "env 1: %d read, %d untouched", bad, u1);
    int u3 = 0;
    bad = runModel(true, 3, frames, &u3);
    CHECK(bad == 0 && u3 > 0, "env 3 (layout): %d read, %d untouched", bad, u3);
    int u0 = 0;
    bad = runModel(true, 0, frames, &u0);
    CHECK(bad == 0 && u0 == 0, "env 0: %d untouched", u0);
    bad = runModel(false, -1, frames, &u0);
    CHECK(bad == 0 && u0 == 0, "no load op: %d untouched", u0);
    /* the sabotage twin must be caught */
    int us = 0;
    const int sab = runModel(true, 2, frames, &us);
    CHECK(sab > 0, "the sabotage twin (a live window untouched) was not caught");
    printf("rd_ro_stencil_test: sabotage: %d read stencils left untouched (caught)\n", sab);
    for (int i = 0; i < RD_ROS_WHY_COUNT; i++) {
        CHECK(strcmp(rd__ro_stencil_why_text(i), "?") != 0, "why %d has no text", i);
    }
    CHECK(strcmp(rd__ro_stencil_why_text(RD_ROS_WHY_COUNT), "?") == 0, "why out of range");
    if (s_fail) {
        fprintf(stderr, "rd_ro_stencil_test: %d failures\n", s_fail);
        return 1;
    }
    printf("rd_ro_stencil_test: ok\n");
    return 0;
}
