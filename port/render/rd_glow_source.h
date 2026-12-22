/* rd_glow_source.h: the light sources with the glow off, the renderer's side
 * (rd_glow_source.c; docs/port/RENDER_POST.md, "The light sources with the
 * glow off").  staticBlur.c's calls are in rd.h. */
#ifndef PORT_RENDER_RD_GLOW_SOURCE_H
#define PORT_RENDER_RD_GLOW_SOURCE_H

#include <stdbool.h>
#include <stdint.h>

#include "rd_internal.h"

/* The mark of a light source's draws, a value of FRAME.FBMSK (it travels in
 * the draw state, so a dump and the plans' keys hold it): the game masks
 * whole channels alone and never writes either.  LIGHT: its light added to
 * the picture's RGB (colour mask 0x7).  DEPTH: its depth alone (mask 0),
 * before the LIGHT draws where two surfaces overlap on the screen */
#define RD_FBMSK_SOURCE_LIGHT 0xFF010101u
#define RD_FBMSK_SOURCE_DEPTH 0xFFFEFEFEu

enum { RD_GLOW_SOURCE_NONE = 0, RD_GLOW_SOURCE_LIGHT, RD_GLOW_SOURCE_DEPTH };

/* The state a light source's draw under s is planned from, into own; which
 * mark it has (RD_GLOW_SOURCE_NONE: own untouched) */
int rd__glow_source_state(const RdStateBlock *s, RdStateBlock *own);

/* c under st is a light source added to SCENE that writes no depth and reads
 * nothing of SCENE's colour: it may stay in SCENE's open pass */
bool rd__glow_source_in_pass(const RdCmd *c, const RdStateBlock *st);

/* vuDraw: a LIGHT pass whose DrawCB is the disc's own state by
 * vu_source_lean_ps (key and pipe changed), else nothing changes */
struct IcoDrawCB;
void rd__glow_source_pass(RdPipeKeyInt *key, RhiPipeline *pipe, const struct IcoDrawCB *cb);

/* the draws' keys for the start-up set, through vertex shader vs */
uint32_t rd__glow_source_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n, uint8_t prog,
                              uint8_t vs);

/* Why the surfaces of a frame need their depth first (pure but for the mesh
 * table) */
enum {
    RD_GLOW_LAYER_ONE = 0, /* no pixel of the picture has two: added as they are */
    RD_GLOW_LAYER_OVERLAP, /* two triangles overlap on the screen */
    RD_GLOW_LAYER_MANY,    /* more triangles on the screen than are compared */
    RD_GLOW_LAYER_SHAPE,   /* a draw whose triangles are not known here */
    RD_GLOW_LAYER_COUNT
};

#define RD_GLOW_LAYER_TRIS 128 /* the triangles compared pair by pair */

typedef struct RdGlowTri {
    double v[3][3]; /* the corners as rays from the eye: x, y (1 at the picture's edge), w */
    double e[3][3]; /* the planes through the eye and an edge, the third corner's side positive */
} RdGlowTri;

/* a triangle of three rays; false: edge on, or no triangle */
bool rd__glow_tri(RdGlowTri *t, const double v[3][3]);
/* whether some pixel can lie in both (a shared edge is no overlap) */
bool rd__glow_tris_overlap(const RdGlowTri *a, const RdGlowTri *b);

#endif
