/*
 * port/game/particle_watch.c
 *
 * The particle integrator's log line for a position that is not a place in
 * a room (particle_watch.h).
 */
#include <stdint.h>
#include <stdio.h>

#include "particle_watch.h"

#include "typedef.h" /* the PS2 float helpers (port/math/ps2float.h) */
#include "particleEffect.h"

extern int stage_no; /* main.c */

/* past any room: the game holds its objects to 100000 on each axis
   (geometryManager.c LimitExistGeometry); ten times that leaves a particle
   thrown from the edge its flight */
#define FAR_AWAY 1000000.0f

#define EFFECT_SLOTS 128  /* particleEffect.c particleEffects */
#define PACKAGE_BYTES 160 /* one package, SetParticleEffectPackage's stride */

/* bit compares: true for Inf and NaN too, and no float operation on them
   (the fptrap build stops at one) */
static int farAway(const float *v)
{
    const uint32_t limit = ps2_float_bits(FAR_AWAY);

    return (ps2_float_bits(v[0]) & 0x7FFFFFFFu) > limit ||
           (ps2_float_bits(v[1]) & 0x7FFFFFFFu) > limit ||
           (ps2_float_bits(v[2]) & 0x7FFFFFFFu) > limit;
}

void ico_host_particle_watch(struct PEGeo *geo, const struct PEPartRec *p)
{
    static int reported = -1; /* the last line's stage: quiet until another writes one */
    int slot = 0;

    if (!farAway(p->pos) || reported == stage_no) {
        return;
    }
    reported = stage_no;
    while (slot < EFFECT_SLOTS && GetParticleEffectData(slot) != geo) {
        slot++;
    }
    const float *o = geo->pos;
    const float *q = geo->quat;
    const int package =
        (int)(((const char *)geo->pkg - (const char *)GetParticleEffectPackage(0)) / PACKAGE_BYTES);
    fprintf(stderr,
            "particleEffect: stage %d: a particle is outside every room, at (%g, %g, %g), speed "
            "(%g, %g, %g): effect slot %d, package %d, its emitter at (%g, %g, %g) turned (%g, %g, "
            "%g, %g)%s (once per stage)\n",
            stage_no, (double)p->pos[0], (double)p->pos[1], (double)p->pos[2], (double)p->vel[0],
            (double)p->vel[1], (double)p->vel[2], slot < EFFECT_SLOTS ? slot : -1, package,
            (double)o[0], (double)o[1], (double)o[2], (double)q[0], (double)q[1], (double)q[2],
            (double)q[3], farAway(o) ? ": the emitter itself is out there" : "");
}
