/* rd_ab_run.h: the in-play A/B judge in the renderer (rd_ab.h the judge;
 * docs/port/ZERO_AREA_CULL.md, "The zero-area cull timed in play").
 *
 * The judge lives for the run, but a renderer made again (a Graphics API
 * switch, the one path that makes it again: rd_resume from
 * window_host.c ico_window_reopen; rd__ab_renderer from rd__vu_prepass_init)
 * forgets every verdict and ends a trial unjudged, so
 * no verdict of one backend or device decides another's (the trials run
 * still count toward the cap).  The measure is the scene's GPU work: the
 * span less the present's pass and the display wait (rd_ab_scene_ms).
 * A replay's arms are chosen at its record's start (rd__perf_begin:
 * rd__ab_begin) and kept in its record (RdPerfRecord abTrial, abSeq,
 * abStage, abOff), so its GPU span, read back RHI_FRAMES_IN_FLIGHT replays
 * later (rd__perf_collect_gpu: rd__ab_collect), is the arm's it was
 * recorded with.  A subject reads its arm while the replay is made
 * (rd__ab_off) and says when it changed anything (rd__ab_used).  The
 * stage comes from the scene ledger's stage switch (rd_ledger_live.c
 * rd_ledger_scene: rd__ab_scene), the first frame of the new stage with it.
 *
 * The ways back: a device lost at a replay's start stops every trial and
 * leaves each subject at its off arm for the run (logged; the tests fake
 * one with ICO_RD_AB_FAKE_LOSS=N, the loss found at replay N's start).
 * A subject's own self-test, mark and run-time checks still decide whether
 * it is used at all: one that is off is never put on trial (rd_ab_allow).
 * The attempt ledger's rows (attempt_ledger.h ICO_ATT_AB_ZERO,
 * ICO_ATT_AB_NODISCARD, ICO_ATT_AB_FASTPS, ICO_ATT_AB_ND_CAMERA,
 * ICO_ATT_AB_ONEPASS).  The judge tries one subject at a time in their
 * registration order (the cull, the twins, the fast pixel build, the
 * twins' camera rule class, the one-pass blend), each timed once a run.  The camera rule class may be tried where the twins may and
 * the device's clipper check was clean (rd__nd_class_on); its way back
 * after a bad end is the twins' own mark (nodiscard_mark.h), which keeps
 * every class of them off. */
#ifndef PORT_RENDER_RD_AB_RUN_H
#define PORT_RENDER_RD_AB_RUN_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* the subjects, in their registration order (rd_ab_run.c k_subj: one row
   each; RD_AB_SUBJECTS of them, the registry full) */
enum {
    RD_AB_ZERO = 0,      /* the zero-area cull (rd_vu_zero.h) */
    RD_AB_NODISCARD = 1, /* the discard-free twins' proven classes (rd_nodiscard.h: clip
                            mode none, proven in front of the eye) */
    RD_AB_FASTPS = 2,    /* the fast pixel build (rd_fastps.h) */
    RD_AB_ND_CAMERA = 3, /* the discard-free twins' camera rule class (rd_nodiscard.h: taken on
                            the device's clean clipper check, RD_ND_BY_CLIPPER), its own
                            subject: the twins' verdict, taken where the class may barely
                            appear, does not decide for it, nor its for the proven classes */
    RD_AB_ONEPASS = 4    /* the one-pass blend (rd_onepass.h): its off arm draws every pair in
                            two passes and fuses code 36 as before */
};

struct RdPerfRecord;

/* the scene ledger's stage switch (any thread): stage from frame first on */
void rd__ab_scene(int stage, uint32_t first);
bool rd__ab_in_game(void); /* a stage was named: the start-up screen is over */
/* no trial of these attempts may begin: the pre-pass or the zero cut's sprite
   check is being timed (rd_ab_hold's last word, the replaying thread) */
bool rd__ab_held(void);
/* a replay's record begins (rd__perf_begin, r its record with replay,
   frame and keep set): its arms into r */
void rd__ab_begin(struct RdPerfRecord *r);
/* a renderer made (rd__vu_prepass_init): from the second on, everything
   the judge learnt forgotten (rd_ab_forget), logged */
void rd__ab_renderer(void);
/* whether the game shows scenery now (any thread: the window's step,
   port/platform/window_perf_rank.c, rd_ab.h rd_ab_scenery_of: play or a
   cutscene's scene layout in a stage that is not the boot logo and
   title's, not the title, a menu, the memory card's pages; a movie has no
   work for any attempt): a trial starts only then, and one running ends
   with no verdict when it stops (rd_ab.h rd_ab_set_scenery); 0 until said
   (the replay tool, which has no stage either) */
void rd_ab_scenery(int scenery);
/* the title's scene is shown (any thread, the same step; rd_pp_judge.h
   rd_pp_title_scene): scenery for the pre-pass's timing alone */
void rd_ab_title_scene(int title);
/* the replay's record ends (rd__perf_end): no arm read after it */
void rd__ab_end(void);
/* a record's GPU times read back (rd__perf_collect_gpu) */
void rd__ab_collect(const struct RdPerfRecord *r);
/* subject's arm in the replay being made: true at its off arm (false
   outside a replay) */
bool rd__ab_off(int subject);
/* subject changed something in the replay being made */
void rd__ab_used(int subject);
/* the replay being made is not one to time subject on after all (the
   discard-free twins: a pass found its twin not made yet) */
void rd__ab_unused(int subject);
/* a pass of the replay being made drew through a build only because a
   pipeline was not made yet (the twins' or the fast pixel build's): the
   replay is timed for no subject (rd_ab.h rd_ab_use_note) */
void rd__ab_unmade(void);
#if ICO_DIAG179
/* issue 179's test build (port/platform/window_diag179.c, rd_bench.h's
   RD_BENCH_S_AB_*): every replay with subject at its on arm and the others
   at their off arms (-1: the judge's arms again), set between replays with
   the threads idle; whether subject may be drawn at all in this start (its
   own self-test, mark and run-time checks: the judge's triable) */
void rd__ab_bench_force(int subject);
bool rd__ab_bench_triable(int subject);
/* the subject forced (-1 none), and the replays it changed something in
   since the process began (rd__ab_used while forced; the host test's proof) */
int rd__ab_bench_forced(void);
uint32_t rd__ab_bench_used(void);
#endif
/* the judge's start line (after the self-tests: rd__vu_zero_start_line)
   and the attempt ledger's row */
void rd__ab_start_line(void);
/* the run's arms ("A/B (alt): zero-area cull: N replays with it, M
   without ..."; rd_replay_tool --stats); the length */
size_t rd__ab_stats_text(char *out, size_t cap);

#endif
