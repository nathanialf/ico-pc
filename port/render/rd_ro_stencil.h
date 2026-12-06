/* rd_ro_stencil.h: SCENE's read-only pass leaves its stencil untouched
 * (port/render/rd_ro_stencil.c; docs/port/RENDER_PERF_3.md, "The shadow
 * break's stencil").
 *
 * The shadow chain ends SCENE's pass after the volumes (the count reads the
 * stencil and the DATE snapshot SCENE's alpha as textures) and begins it
 * again for the composites and lists 4-6.  Where the fog reads SCENE's depth
 * in place (rd_fog_ro.h) that second pass is begun read-only: both aspects
 * loaded (a DONT_CARE or CLEAR load is a write under the read-only layout),
 * neither stored.  The stencil it loads is the volumes' count, which the
 * count's pass has already read: no draw of the read-only pass tests it (a
 * draw that writes the stencil ends the pass, rd__fog_ro_breaks; a draw
 * that tests it, DATE's stencil bit, the shadow tiles' marks, PRIM.AA1,
 * writes it in the same pass first), and nothing after the pass reads it
 * before the next shadow reset clears it.  On a 3042 x 1440 S8 stencil that
 * load is 4.38 MB a picture on a tile-based GPU.
 *
 * The rule (rd__ro_stencil_rule, pure): a read-only pass on a depth whose
 * stencil window is closed (rd__stencil_live false: the count read) leaves
 * the stencil untouched (RhiDepthAttachment.stencilUntouched: Vulkan
 * LOAD_OP_NONE and STORE_OP_NONE, no access, the bytes in memory kept),
 * where the device has the load op (RhiLimits.loadOpNone).  Exact: no draw
 * of the pass reads the stencil, and its bytes in memory are not changed.
 * The guard (rd__ro_stencil_bind, from rd__set_pipeline): a pipeline with a
 * stencil mode bound in a pass begun so (the backend's breadcrumb) is
 * counted and logged once; the tests require none.
 *
 * ICO_RD_RO_STENCIL=0|1|sabotage (the tests' switch; unset: on, as 1):
 * sabotage also leaves the stencil of a live window untouched (the unit
 * test's twin must catch it).  The rc bench's pair (RD_BENCH_S_RO_STENCIL_ON,
 * _OFF, the shadows family) forces it each way and counts the passes it
 * changed in rowReplaced.
 *
 * The lines:
 *   ro stencil: a read-only pass's stencil left untouched: on|off (...)
 *       (start, with the device's load op)
 *   ro stencil: a pipeline with a stencil mode bound in a pass whose
 *       stencil is untouched (... ; reported once)
 *   window: ro stencil: P read-only passes left their stencil untouched
 *       (T stencil texels not loaded), K loaded (reasons); G guard (10 s) */
#ifndef PORT_RENDER_RD_RO_STENCIL_H
#define PORT_RENDER_RD_RO_STENCIL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* why a read-only pass loaded its stencil (RD_ROS_UNTOUCHED: it did not) */
enum {
    RD_ROS_UNTOUCHED = 0,
    RD_ROS_CAP,  /* the device has no load op NONE (RhiLimits.loadOpNone) */
    RD_ROS_OFF,  /* ICO_RD_RO_STENCIL=0 or the rc bench's off row */
    RD_ROS_LIVE, /* the depth's stencil window is open (a count not read yet) */
    RD_ROS_WHY_COUNT
};

/* the rule (pure): cap RhiLimits.loadOpNone; env -1 unset, 0, 1, 2
 * sabotage; live rd__stencil_live of the pass's depth */
int rd__ro_stencil_rule(bool cap, int env, bool live);
/* the guard's test (pure): a pipeline with stencil mode stencilMode (RD_STENCIL_*,
 * RD_STENCIL_OFF 0) on a depth attachment (hasDepth) bound in a pass whose
 * stencil is untouched (untouched) */
bool rd__ro_stencil_violates(bool untouched, bool hasDepth, uint8_t stencilMode);
const char *rd__ro_stencil_why_text(int why);

/* ICO_RD_RO_STENCIL: -1 unset, 0, 1, 2 sabotage */
int rd__ro_stencil_env(void);
/* the rc bench: 0 off, 1 on, -1 the run's own */
void rd__ro_stencil_force(int v);

/* rd_fog_ro.c rd__fog_ro_pass: a pass about to begin; where its depth is
 * read-only, the rule decides its stencil (p a RhiRenderPassDesc *) */
void rd__ro_stencil_pass(void *p);
/* rd_pipeline.c rd__set_pipeline: the guard (k a const RdPipeKeyInt *) */
void rd__ro_stencil_bind(const void *k);

/* this replay's counts (--stats): passes untouched, loaded (and the last
 * reason), texels not loaded, guard hits */
void rd__ro_stencil_replay(uint32_t *untouched, uint32_t *loaded, int *why, uint64_t *texels,
                           uint32_t *guard);
/* the --stats line */
int rd__ro_stencil_text(char *buf, size_t n);
/* the 10 s line (rd_fog_ro.c rd__fog_ro_line) */
void rd__ro_stencil_line(void);
/* the start line (once a renderer) */
void rd__ro_stencil_start(void);

#endif /* PORT_RENDER_RD_RO_STENCIL_H */
