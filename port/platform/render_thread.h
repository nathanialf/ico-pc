/*
 * port/platform/render_thread.h
 *
 * The window's render thread (window build; docs/port/PLATFORM.md "The
 * render thread").  The game thread records the frames; the render thread
 * makes every picture: the present whole, the interpolation, the walk, the
 * submit and the present (port/render/rd_thread.h, through the RdThreadHost
 * this file installs), and runs the renderer's calls between pictures.
 * Every backend: with OpenGL the context is this thread's for its jobs and
 * a game-thread RHI call takes it over (the call guard's wait).
 *
 * The rules: while the render thread works on a job, every RHI call from
 * another thread that changes the device's state waits for it first
 * (rhi.h rhi_set_call_guard), so the backend never runs on two threads at
 * once; the renderer's own rules (the hand-over of its state, one picture
 * at a time, the retire list) are rd_thread.h's; the window's surface is
 * made again with the render thread parked (the lifecycle table's park
 * step).  The state the two share is frame_mailbox.h's, under one mutex.
 * The render thread has an 8 MB stack and runs at SDL's high priority.
 */
#ifndef ICO_PLATFORM_RENDER_THREAD_H
#define ICO_PLATFORM_RENDER_THREAD_H

#include <stdbool.h>
#include <stdint.h>
#include "frame_mailbox.h"

/* At the window's open, after the start-up set (and after a renderer
   switch, ico_window_reopen): the mode from [dev] render_thread and the
   backend, the thread started, the hooks installed; one line,
     window: render thread: on (submit and present off the game thread; Vulkan, ...)
     window: render thread: off (<why>)
   Returns the mode in force. */
FmMode ico_render_thread_start(void);
/* Every picture handed over has finished, the thread ended and the hooks
   removed (before rd_suspend, rd_shutdown) */
void ico_render_thread_stop(void);
/* The mode in force (FM_MODE_OFF: no thread) */
FmMode ico_render_thread_mode(void);
/* Returns once everything handed over has finished; the ns it waited
   (0: it was idle, or no thread) */
uint64_t ico_render_thread_drain(void);
/* The calling thread's waits so far inside its own renderer calls (the RHI
   guard): for the render and the submit thread, and OpenGL's context taken
   from them; ico_render_thread_drain called as such is not in it */
uint64_t ico_render_thread_guard_ns(void);
/* Park: what is queued finishes, then the thread holds until unpark;
   meanwhile pictures are submitted on the calling thread as without it */
void ico_render_thread_park(void);
void ico_render_thread_unpark(void);
/* fn(arg) on the render thread (FM_JOB_PICTURE: a picture's submit and
   present, noted as the last present); wait: returns once it ran.  False
   when not taken (no thread, parked, the queue full): the caller runs it */
bool ico_render_thread_post(void (*fn)(void *arg), void *arg, FmJobKind kind, bool wait);
/* The last picture's present as the render thread noted it (its start and
   end on SDL_GetTicksNS's clock); false before one or with no thread */
bool ico_render_thread_last_present(FmPresent *out);

/* The game thread's plan for a further present of a frame already shown
   (window_present.c; pace_policy.h pace_rt_further_hold): when the render
   thread's picture in progress started (sinceNs, SDL_GetTicksNS's clock; 0:
   none), and the estimates of how long a picture handed over holds the
   renderer's state (readsNs: the step's calls wait for its reads), takes in
   all (pictureNs: the next present waits for it) and waits in its present
   call (presentNs: the display's or the GPU's backlog); and of the reads
   the render thread's own (cpuNs: less the waits for the slot's fence, the
   submit thread and the acquire), the interpolation before the first
   graphics call (interpNs) and the submit thread's job (submitNs, 0 with
   none or with the frame slots apart, when the next picture records while
   it runs), by which the game thread predicts a further picture's reads
   (pace_policy.h PaceRtPipe); submitOn: the submit thread runs (the
   present's wait is inside its job: the pipe keeps two pictures in flight,
   pace_policy.h pace_rt_pipe_behind).  False with the thread off or in sync
   mode (every picture waited for: the present's own cost holds it) and
   before the first picture handed over. */
typedef struct IcoRtPlan {
    uint64_t sinceNs, readsNs, pictureNs, presentNs;
    uint64_t cpuNs, interpNs, submitNs;
    bool submitOn;
    /* The idle ask (pace_policy.h pace_rt_pipe_idle): the last picture's job
       ended at endNs (SDL_GetTicksNS's clock; 0: none yet), byFence: by its
       slot ahead's wait, which blocked (rd_thread_take_ahead_ns at least
       ICO_RT_FENCE_WAIT_NS); slotAhead: the jobs end with the slot ahead
       (rd_thread_slot_ahead_on) */
    uint64_t endNs;
    bool byFence, slotAhead;
} IcoRtPlan;

/* A slot ahead that waited this long (0.2 ms) or more blocked for the GPU:
   one that found the slot free returns in microseconds */
#define ICO_RT_FENCE_WAIT_NS 200000ull

/* The idle ask (window_present.c, pace_policy.h pace_rt_fill): waits until the
   render thread has finished every job handed over, or untilNs
   (SDL_GetTicksNS's clock) passes.  True when it is idle by then; with no
   thread at once true */
bool ico_render_thread_wait_idle(uint64_t untilNs);
/* The game thread's waits so far, before its presents, for the render thread
   still on the picture before (rd_thread.h RdThreadHost.idle), left out or
   not: the waits with a limit (pace_policy.h pace_present_until), no other */
uint64_t ico_render_thread_present_waited_ns(void);
/* The idle ask's events for the block's step rule line (pace_policy.h
   PaceRtTraceSum): a wait for the render thread before an ask (waitNs, late:
   not idle by the step's deadline), the pipe corrected at an ask (fixNs: how
   far its ends moved, 0: not moved) */
void ico_render_thread_note_fill(uint64_t waitNs, bool late);
void ico_render_thread_note_fix(uint64_t fixNs);
/* The pipe's newer GPU end pulled back at an idle ask (pace_policy.h
   pace_rt_pipe_cap_ns; 0 counts nothing), for the step rule's 10 s line */
void ico_render_thread_note_cap(uint64_t capNs);
/* And cut at a hand-over (pace_policy.h pace_rt_pipe_hand; 0 counts nothing) */
void ico_render_thread_note_hand(uint64_t cutNs);
/* The longest picture handed over since the last call whose own reads (its
   reads less their waits) ran over 7/4 of their typical before it, and that
   typical; false (both 0) when none did.  The game thread's, each step: a
   miss around it is an outlier miss (pace_policy.h pace_step_est_reads) */
bool ico_render_thread_take_reads_over(uint64_t *ownNs, uint64_t *typNs);

/* The threads that make a picture, for Android's performance hint session
   (window_perf_hint.h): the render thread's and the submit thread's ids (0:
   not running; -1: running, its id not known yet: a thread stores it at
   its start, the submit thread at its first job).  The game thread's */
void ico_render_thread_tids(long *render, long *submit);

/* The game thread, once a step: the core it ran on, for the 10 s line's
   cores (cpu_place.h) */
void ico_render_thread_note_game_core(void);

bool ico_render_thread_plan(IcoRtPlan *out);
/* A further present held back by that plan (why: pace_policy.h
   PaceRtHold, not PACE_RT_GO), counted for the 10 s line */
void ico_render_thread_note_held(int why);
struct PaceRtAsk;
struct PaceRtTrace;
/* A further present asked of the step rule (window_present.c
   rt_further_hold; q the ask, t the rule's working, why its answer:
   PACE_RT_GO or PACE_RT_MISS, pace_policy.h): into the block's sums
   (pace_rt_trace_sum_add, the line after the 10 s clause), and a hold's
   decision trace, the block's first 8 then every 100th:
     window: step rule: held (hold 3 in this 10 s block): asked 9.4 ms
     before the next step's due time, ... (pace_policy.h pace_rt_trace_text) */
void ico_render_thread_note_ask(const struct PaceRtAsk *q, const struct PaceRtTrace *t, int why);
/* One game step on the timer path, for the 10 s line (window_present.c):
   its first renderer call waited readWaitNs for a picture's reads (0:
   none: not started late by the pictures), it missed its period (ended
   missNs past its deadline), it was planned at the whole period after a
   miss (backedOff: pace_policy.h PaceStepEst), the steps' times the rule
   plans further presents by (pace_step_plan_ns: planCloseNs a step that
   closes a frame, planBetweenNs one between frames, widenNs the margin's
   widening inside both; closeMeanNs and closeDevNs the closing kind's mean
   and deviation, pace_policy.h PaceStepTyp), leftOut: the step was left out of its kind's
   typical time (the game's loading work, an isolated long step:
   pace_step_typ_note); act: what a miss of the pictures' did to the plan
   (pace_policy.h PaceStepAct: PACE_STEP_NONE for none, a miss then the
   game's own); ev: what the step rule judged, began and ended at this
   step (pace_policy.h PaceStepEvent: a miss two steps old counted toward
   the back-off or an outlier one, with its picture's GPU time and the
   typical; a back-off begun, ended by the pictures fitting or at its
   limit) */
struct PaceStepEvent;
void ico_render_thread_note_step(uint64_t readWaitNs, bool missed, uint64_t missNs, bool backedOff,
                                 uint64_t planCloseNs, uint64_t planBetweenNs, uint64_t widenNs,
                                 uint64_t closeMeanNs, uint64_t closeDevNs, bool leftOut, int act,
                                 const struct PaceStepEvent *ev);

/* The 10 s line (window_host.c window_pace_log): the game thread's mean
   step and pump per call in ms, the step's mean CPU time (stepCpuMs,
   cpu_place.h cpu_place_thread_cpu_ns: "step 38.4 ms (CPU 12.1 ms of it;
   closing a frame ...", left out when 0: not known), its own cost of
   closing a frame
   (rd_frame_close_take; at Frame rate Original with its pictures,
   rd_frame_post_text: "; its picture handed over in 0.6 ms (longest 14.2
   ms; 3 waited for the picture before, 31.0 ms in all; 12 skipped: render
   thread busy); presents waited inside the step: 0 (0.0 ms)" before the
   parenthesis closes), the slot waits it made (waits for the render
   thread, split by whose: a new frame's present, a further present's, the
   rest) and the read waits, then the render thread's block with its CPU
   time a picture (pictureCpuMs: the window's replays line):
     window: game thread: step 3.1 ms (closing a frame 0.4 ms of it, longest 1.2 ms, 300
     frames), pump 0.4 ms, slot waits 12 (8.2 ms; 9 (7.9 ms) by a new frame's present, 2
     (0.3 ms) by a further present's, 1 other), read waits 0 (0.0 ms, longest 0.0 ms);
     render thread: CPU 9.3 ms a picture, idle 71 %, waited for a frame 14.2 ms, heartbeat
     max 4.9 ms (590 pictures); ...; 12 further presents held back (12 would have made the
     step miss its period, 0 while a picture ran past its estimate, 0 while the presents
     waited for the display or the GPU; a picture holds the renderer for 11.5 ms (10.9 ms
     of its own, 3.2 ms before its first graphics call), takes 11.6 ms, its present waits
     0.3 ms, the submit thread's part 3.2 ms; the step planned at 6.1 ms); steps started
     late by the pictures: 280 (longest 9.6 ms); steps that missed their period: 0 (latest
     0.0 ms past it; 0 steps planned at the whole period after them)
   or "...; render thread: off (CPU 9.3 ms a picture on the game thread)" with no thread;
   at the end, after the cores, the game, render and submit threads' time
   on a core and waiting for one in the block (thread_stat.h: "; ran /
   waited for a core: game 3.9 s / 0.4 s, render 2.1 s / 1.8 s, submit 0.0
   s / 0.0 s"; once "schedstat not readable (EACCES)" where it is not; on
   Linux and Android only);
   then, when the step rule was asked in the block, its sums (pace_policy.h
   pace_rt_trace_sum_text):
     window: step rule: in 10 s 1214 further presents asked of the rule, 581 held by a
     step's period (575 the next step's start past its slack, by 6.1 ms on average; ...)
   and last, when the process's threads or the cores they may run on changed
   since it was last written (once at the start, after the game thread's
   pin; cpu_place.h cpu_place_threads_format):
     window: threads: 31; kept to cores 6-7: ico_pc (the game thread), ico-render; on 0-7:
     ico-submit, mali-cmar-backend, mali-utility-wo, mali-mem-purge, ico-gpu-sysfs and 24 more
   *readWaits and *readWaitMs: the block's waits for a picture's reads and
   their time, for the performance lines (window_perf_rank.h) */
void ico_render_thread_block_line(double stepMs, double stepCpuMs, double pictureCpuMs,
                                  double pumpMs, unsigned *readWaits, double *readWaitMs);

/* The log thread's once-a-second tick (Android, window_stall.c asks_tick):
   the three threads' schedstat into cells and, every tenth, the thread
   list, which the 10 s block then reads instead of the files */
void ico_render_thread_tick(void);

/* The keeper's requests (cpu_keep.h; Android, nothing elsewhere): the
   game thread at each step says whether the game is in its play layout (a
   3D scene begun asks the threads' cores again), and at the window's
   focus gained; back from the background is asked by
   ico_render_thread_unpark itself.  A bit set, no call to the system */
void ico_render_thread_place_scene(bool play);
void ico_render_thread_place_focus(void);
/* The pins let go or taken again (pin_release.h; the game thread, at a
   second's close in window_clock_trap.c): the wish is an atomic the
   keeper's next tick reads (cpu_keep_release), so the threads move within
   a second.  Nothing where the keeper is off */
void ico_render_thread_pin_release(bool on);
/* The keeper's rule in force: 0 off (not Android, [dev] big_cores = false,
   or no core faster than the slowest), 1 the rule for three or more faster
   cores (the pins may be let go), 2 the few-cores rule (its pins stand) */
int ico_render_thread_pin_release_rule(void);
/* The render thread's id (0 not running yet) */
long ico_render_thread_render_tid(void);

/* The pipeline set's span (window_host.c around rd_precreate_pipelines, at
   the start and at a switch of the graphics API; the game thread): while
   it runs under the few-cores rule its workers ("rhi-pipelines") keep
   every core of the process (cpu_keep.h cpu_keep_set_cores) and the sweep
   leaves them there; at its end one line, "window: pipeline set: ..."
   (cpu_keep_set_text: the set's time, its workers' cores, the process's
   CPU time over it, where later workers run), and the attempt ledger's
   row (attempt_ledger.h ICO_ATT_PIPE_SET_CORES).  At a device's first
   start the set runs before the cores' rule (place_init): the line says
   so */
void ico_render_thread_pipeline_set(bool on);

/* What a stall coincided with (stall_coincide.h; window_stall.c): the
   render thread's core at its last picture (-1 not known); the core waits
   of the game, render, submit, SDL audio and system audio threads over the
   log thread's last tick (about a second; -1 for one not read; false when
   none was, *ageMs the oldest read's age); the threads named like the
   graphics driver's (stall_coincide.h stall_driver_name: at most cap, the
   first STALL_DRIVERS of the list) with their run and wait ms over the
   last tick, the count; every such name of the first list that had one
   ("" none yet), for the once line.  Android with the log thread's tick;
   nothing elsewhere */
int ico_render_thread_render_core(void);
bool ico_render_thread_last_second(double waitMs[5], double *ageMs);
int ico_render_thread_driver_threads(char names[][16], double *runMs, double *waitMs, int cap);
size_t ico_render_thread_driver_names(char *out, size_t cap);

#endif /* ICO_PLATFORM_RENDER_THREAD_H */
