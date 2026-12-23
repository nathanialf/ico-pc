/*
 * port/game/particle_watch.h
 *
 * A log line for a particle whose position is not a place in a room: called
 * by the particle integrator (ico2/sugipon/src/particleEffect.c
 * updateParticle) ahead of its wind sample, which turns the position into a
 * table index (windField.c).  On the PS2 every bit pattern is a number and
 * the index saturates, so nothing there shows such a position.
 */
#ifndef ICO_PARTICLE_WATCH_H
#define ICO_PARTICLE_WATCH_H

struct PEGeo;
struct PEPartRec;

/* Reads p's position; when a component is not finite or lies further out
   than any room, writes one line naming the effect (slot, package, emitter
   origin and turn).  Only the last line's stage is kept: a stage writes one
   line, and another only after a different stage has written one. */
void ico_host_particle_watch(struct PEGeo *geo, const struct PEPartRec *p);

#endif /* ICO_PARTICLE_WATCH_H */
