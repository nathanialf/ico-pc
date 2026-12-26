/* rd_pp_judge_run.h: the VU pre-pass timed in play, the renderer's side
 * (rd_pp_judge.h the judge; docs/port/PIPELINES.md, "The pre-pass timed in
 * play").  Called by the attempts' judge (rd_ab_run.c) at the same places: a
 * replay's record begins, its GPU times are read, a renderer is made, a
 * device lost, the stage and the scenery its own.
 *
 * Where it applies (rd__ppj_wanted) the 3D scenes start without the pre-pass,
 * and the start-up set is a device's that draws without it: the programs' own
 * entries.  The pipelines of the draws with it (the record's stages and the two
 * main shaders, rd__vu_second_keys the ones that can be reached) are made as
 * the pictures ask for them, while a stage load holds the picture
 * (rd_held_make.h): a picture drawn without it looks each up and queues the
 * ones missing (rd__ppj_pipeline).  A trial begins once RD_PP's pictures in a
 * row missed none.  A picture with the pre-pass must not make one either: each
 * command the pre-pass would take is known by its state, its program and the
 * pipelines planned for it before any draw (rd__ppj_command), and a picture
 * with a command not seen before, or with a pipeline missing, is drawn without
 * it (vuPrepassRun asks rd__ppj_cmd_known before the form is settled) and
 * learns the command.  The planned ones are asked for whether or not the
 * command draws (a cull or an effect that adds nothing may leave it out now and
 * not in the next picture).  No trial without the device's GPU times.  A replay
 * without the pre-pass records nothing and draws every command through its
 * program's own entry (vuPrepassRun returns before the record, as [dev]
 * vu_prepass_min does).  Everywhere else nothing here runs
 * and the pre-pass is as before.  The start-up checks' replays, also those a
 * display change runs in play, always draw with it. */
#ifndef PORT_RENDER_RD_PP_JUDGE_RUN_H
#define PORT_RENDER_RD_PP_JUDGE_RUN_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct RdPerfRecord;
struct RdPipeKeyInt;
struct RdDrawState;
struct RdFrame;
struct RdCmd;
struct RdStateBlock;
struct RdMeshRec;
struct IcoVuCB;
struct RhiLimits;

/* the pre-pass is timed in play on this device (rd_pp_judge.h rd_pp_wanted) */
bool rd__ppj_wanted(void);
/* the start-up set draws with the pre-pass: it is on, and not timed */
bool rd__ppj_base_with(void);
/* the pre-pass settled for this start (rd__vu_prepass_init, and its self-test
   when it turned it off): the form in force, and on a virtual device the line
   that says why it is timed, or not */
void rd__ppj_decide(const struct RhiLimits *l);
/* a program's own entry's main shader with the pre-pass */
uint8_t rd__ppj_with_vs(uint8_t progVs);

/* a replay's record begins: its form into r.  mode: ICO_RD_AB's (rd_ab.h);
   otherBusy: another attempt is on trial */
void rd__ppj_begin(struct RdPerfRecord *r, int32_t stage, bool scenery, int mode, bool otherBusy);
void rd__ppj_end(void); /* the replay's record ends */
void rd__ppj_collect(const struct RdPerfRecord *r);
void rd__ppj_renderer(void); /* a renderer made again */
/* no trial any more on this renderer (rd_pp_judge.h rd_pp_stop) */
void rd__ppj_stop(const char *why, bool lost);
/* a trial runs: the other attempts begin none */
bool rd__ppj_busy(void);
/* the pictures jump (a save state loaded; any thread) */
void rd__ppj_jump(void);

/* the replay being made is drawn without the pre-pass */
bool rd__ppj_off(void);
/* the pre-pass has work in the replay being made (its slots counted):
   whether it is left out.  velocity: a command's velocity needs the record,
   so it is not; known: rd__ppj_cmd_known held for each of its commands */
bool rd__ppj_skip(bool velocity, bool known);
/* the replay being made asks for the pipelines with the pre-pass */
bool rd__ppj_asks(void);
/* a command the pre-pass would take, as it is known from picture to picture, 0
   where nothing is decided here (rd_pp_ahead.c): its state block, program,
   that program's entry, whether it has code 36's cut draws, its mesh (NULL
   none) and its VuCB; pre, npre: the record's stages it goes through.  Its
   pipelines with the pre-pass are planned */
uint64_t rd__ppj_command(const struct RdFrame *f, const struct RdCmd *c,
                         const struct RdStateBlock *st, uint8_t prog, uint8_t progVs, bool cuts,
                         const struct RdMeshRec *m, const struct IcoVuCB *vcb,
                         const struct RdPipeKeyInt *pre, uint32_t npre);
/* its second half: from the state ds, the targets, the type, the entry and the
   n keys planned, of which the ones not made are queued for the next load */
uint64_t rd__ppj_cmd_sig(const struct RdDrawState *ds, uint32_t color, uint32_t depth, uint8_t type,
                         uint8_t progVs, const struct RdPipeKeyInt *keys, uint32_t n);
/* it may be drawn with the pre-pass: an earlier picture had it and every
   pipeline it asks for so, or would, is made */
bool rd__ppj_cmd_known(uint64_t sig);
/* its draws, between which rd__ppj_pipeline is asked */
void rd__ppj_cmd_begin(uint64_t sig);
void rd__ppj_cmd_end(void);
/* a pass of the replay being made drawn through the record (recorded) or
   not: whether the main shader's pipeline is made */
void rd__ppj_pipeline(const struct RdPipeKeyInt *k, bool recorded, uint8_t progVs, uint8_t prog);
/* the ones asked for and not made yet */
uint32_t rd__ppj_own_left(void);
bool rd__ppj_own_has(const struct RdPipeKeyInt *k);
/* one of them could not be made: no trial any more this run */
void rd__ppj_own_fault(const char *what);
/* the start-up set was made or named anew: other keys, perhaps */
void rd__ppj_set_changed(void);
/* every such key that can be reached (the tests and --keys): rd_mesh.c as the
   families plan them; rd_pipeline.c: as the draws'
   pipelines are made from them, as the start-up set's (the draws with the
   pre-pass where it is timed; elsewhere those without it) */
uint32_t rd__vu_second_raw(struct RdPipeKeyInt *out, uint32_t max);
uint32_t rd__vu_second_keys(struct RdPipeKeyInt *out, uint32_t max);
/* a pass took a build only because a pipeline was not made (rd__ab_unmade) */
void rd__ppj_unmade(void);

/* "VU pre-pass timed in play (on): N replays with it, M without, P pipelines
   missing; passes recorded: A with it, B without" (rd_replay_tool --stats), ""
   where it is not timed */
size_t rd__ppj_stats_text(char *out, size_t cap);

#endif
