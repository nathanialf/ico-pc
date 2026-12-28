/* rd_aura_local.h: the aura's paste on the local read by a straight-line entry
 * of its own (rd_aura_local.c; port/shaders/fx_straight.hlsl
 * fx_local_straight_aura_ps; docs/port/RENDER_POST.md, "The aura's paste on
 * the local read").
 *
 * Where the device reads SCENE inside the pass (Vulkan's local read, OpenGL
 * ES's framebuffer fetch) rd_fx_plan.c drew the paste, whole or its band, by
 * fx_local_ps: the general module, with the above-1x loops, the wrap modes,
 * DATE, the alpha test and every blend chosen at each texel.  Without the
 * local read the same paste has had fx_straight_aura_ps since v0.11.5.  This
 * is that entry with its destination by the local read: one block, no loop, no
 * branch, four loads at constant offsets.  It draws the texels whose taps lie
 * inside the source (rd_fx_straight.h rd__fx_straight_inside), fx_local_ps the
 * rects beside them, in the same pass.  The same bytes, held to them by a
 * start-up check on SCENE at its own size and scale. */
#ifndef PORT_RENDER_RD_AURA_LOCAL_H
#define PORT_RENDER_RD_AURA_LOCAL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_internal.h"

struct IcoDrawCB;
struct Replay;

#define RD_AURA_LOCAL_NAME "fx_local_straight_aura_ps"

/* why a paste on the local read was left to fx_local_ps */
enum {
    RD_AL_WHY_NONE,
    RD_AL_WHY_OFF,    /* ICO_RD_AURA_LOCAL=0, or a start after a lost one */
    RD_AL_WHY_TEST,   /* its self-test has not passed */
    RD_AL_WHY_KEY,    /* another pipeline state than the paste's, or a multisampled pass */
    RD_AL_WHY_FORM,   /* a flag, format, blend or test the entry holds otherwise */
    RD_AL_WHY_SCALE,  /* SCENE at 1x */
    RD_AL_WHY_VIEW,   /* a view of SCENE the entry does not take */
    RD_AL_WHY_INSIDE, /* no texel with every tap inside the source */
    RD_AL_WHY_PIPE,   /* its pipeline not made */
    RD_AL_WHY_COUNT
};

const char *rd__aura_local_why_text(int why);

void rd__aura_local_init(void);
void rd__aura_local_shutdown(void);

/* the paste is drawn by the entry where its gate takes it */
bool rd__aura_local_on(void);

/* rd_fx_plan.c fxDraw, a sprite of the aura on the local read, its pass open,
 * the general entry's pipeline (general, key), the uniforms and the group
 * bound: drawn over sc by the entry inside and the general one beside it, the
 * scissor sc again after.  False: nothing recorded, the caller draws */
bool rd__aura_local_draw(struct Replay *r, RhiCommandList cl, const struct IcoDrawCB *cb,
                         const RdPipeKeyInt *key, RhiPipeline general, const RdTargetRec *tc,
                         RhiRect sc, RdUniform draw, RhiBindGroup g2);

/* the tests' arm: 0 the general entry whole, -1 as the gate says */
void rd__aura_local_force(int form);

/* the entry's key once its self-test passed (rd__fx_enumerate) */
uint32_t rd__aura_local_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n);

bool rd__aura_local_selftest(void);
/* -1 not run, 0 failed, 1 passed, 2 not applicable */
int rd__aura_local_test_state(const char **words);

typedef struct RdAuraLocalCounts {
    uint64_t taken, seen;    /* pastes (a band is one) */
    uint64_t inside, beside; /* texels by the entry, by fx_local_ps beside it */
    uint64_t why[RD_AL_WHY_COUNT];
} RdAuraLocalCounts;

/* the run's, and the 10 s line of the window's (cleared) */
void rd__aura_local_counts(RdAuraLocalCounts *c);
void rd__aura_local_line(void);

#endif
