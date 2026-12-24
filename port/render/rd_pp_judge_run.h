/* rd_pp_judge_run.h: the VU pre-pass timed in play, the renderer's side
 * (rd_pp_judge.h the judge; docs/port/PIPELINES.md, "The pre-pass timed in
 * play").  Called by the attempts' judge (rd_ab_run.c) at the same places: a
 * replay's record begins, its GPU times are read, a renderer is made, a
 * device lost, the stage and the scenery its own.
 *
 * Where it applies (rd__ppj_wanted) the start-up set holds the pipelines of
 * both forms (rd_mesh.c enumerateVuDraws), made behind the start-up screen,
 * so changing the form makes nothing; a trial does not begin while a
 * picture asks for one that is missing, and a trial's picture that met one is
 * not counted.  A replay without the pre-pass records nothing and draws every
 * command through its program's own entry (vuPrepassRun returns before the
 * record, as [dev] vu_prepass_min does).  Everywhere else nothing here runs
 * and the pre-pass is as before.  The start-up tests' replays always draw
 * with it. */
#ifndef PORT_RENDER_RD_PP_JUDGE_RUN_H
#define PORT_RENDER_RD_PP_JUDGE_RUN_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct RdPerfRecord;
struct RdPipeKeyInt;

/* the pre-pass is timed in play on this device (rd_pp_judge.h rd_pp_wanted) */
bool rd__ppj_wanted(void);
/* its self-test's two pictures were a level apart somewhere (a virtual
   device's translation): the forms are never exchanged */
void rd__ppj_inexact(bool inexact);

/* a replay's record begins: its form into r.  mode: ICO_RD_AB's (rd_ab.h);
   otherBusy: another attempt is on trial */
void rd__ppj_begin(struct RdPerfRecord *r, int32_t stage, bool scenery, int mode, bool otherBusy);
void rd__ppj_end(void); /* the replay's record ends */
void rd__ppj_collect(const struct RdPerfRecord *r);
void rd__ppj_renderer(void); /* a renderer made again */
void rd__ppj_lost(void);     /* the device was lost: no trial any more */
/* a trial runs: the other attempts begin none */
bool rd__ppj_busy(void);
/* the pictures jump (a save state loaded; any thread) */
void rd__ppj_jump(void);

/* the replay being made is drawn without the pre-pass */
bool rd__ppj_off(void);
/* the pre-pass has work in the replay being made (its slots counted):
   whether it is left out.  velocity: a command's velocity needs the record,
   so it is not */
bool rd__ppj_skip(bool velocity);
/* a pass of the replay being made drawn through the record (recorded) or
   not: whether the pipeline of the program's own entry is made */
void rd__ppj_pipeline(const struct RdPipeKeyInt *k, bool recorded, uint8_t progVs, uint8_t prog);
/* a pass took a build only because a pipeline was not made (rd__ab_unmade) */
void rd__ppj_unmade(void);

/* "VU pre-pass timed in play (on): N replays with it, M without, P pipelines
   missing" (rd_replay_tool --stats), "" where it is not timed */
size_t rd__ppj_stats_text(char *out, size_t cap);

#endif
