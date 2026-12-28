/* rd_submit.h: a replay's end (rd_replay.c is at its file size gate): the
 * present's pass recorded into the replay's list, the walk's time closed,
 * then the list ended and submitted and the picture presented, with the
 * capture a present copied written out.
 *
 * With the window's render thread the whole replay runs there (rd_thread.h):
 * the end of the walk and of the present's pass is where its reads of the
 * renderer's state end (rd__reads_done), so the game thread's calls go on
 * while the list is submitted and the picture presented.  The calls below
 * are the window's view of the pictures handed over (port/platform/
 * window_present.c). */
#ifndef RD_SUBMIT_H
#define RD_SUBMIT_H

#include <stdbool.h>
#include <stdint.h>
#include "rhi.h"

/* replayFrame's end (rd_replay.c): cl the replay's list, present whether
 * the replay presents (an image acquired), walkStart the rd__now_ms the
 * walk's time counts from and bind0 g_rdPerf.bindMs then (the walk's time
 * leaves the binds out).  Sets g_rdPerf.walkMs, submitMs and presentMs. */
void rd__submit_frame(RhiCommandList cl, bool present, double walkStart, double bind0);
/* The pictures handed to the render thread finished (rd__wait_frame;
 * rd__present_acquire); on the render thread the submit thread's
 * (rd_submit_thread.h), then the background pipelines' step a picture
 * kept for it (rd__submit_pipe_tick) */
void rd__submit_drain(void);
/* rd__wait_frame's for a slot waited for ahead (rd_thread.h
 * rd__slot_ahead_take): the waits were made then; what rd__submit_drain
 * does after them here (the textures to retire, the kept pipelines' step) */
void rd__submit_drain_kept(void);
/* rd__present_acquire's: rd__submit_drain, but with the frame slots apart
 * on the render thread nothing waits (the acquire is the picture's own
 * slot's; rd_submit_thread.h "the slots") */
void rd__submit_drain_acquire(void);
/* a picture was presented, a held one or not (rd_held_make.h; rd_pipeline.c) */
void rd__held_picture_note(bool keep);
/* rd__pipe_finish_tick(pictureMs) after a presented replay: at once, or,
 * while the render thread keeps the replay's list for the submit thread
 * (its graphics calls would wait for that thread, and the walk's end would
 * not leave the backend to it), at the next rd__submit_drain there, the
 * render thread's next picture's first graphics call: one picture late */
void rd__submit_pipe_tick(double pictureMs);

/* The display's timing of a picture handed over (rhi.h rhi_present_timing):
 * its present is made on another thread after the call returned, so its id
 * comes later.  rd_present_posted_no: the number of the present the last
 * rd_present_post handed over (from 1; 0: none, or it was waited for and
 * rhi_present_last_id answers).  rd_present_id_take: the next one made
 * since with an id, oldest first; false: none yet.  Only presents that
 * carry ids are noted (rhi_present_timing_use) */
typedef struct RdPresentId {
    uint32_t no;
    uint64_t id;     /* rhi_present_last_id's */
    uint64_t tookNs; /* from the call that handed it over to its present's end */
} RdPresentId;

uint32_t rd_present_posted_no(void);
bool rd_present_id_take(RdPresentId *out);
/* The thread that presents: the number of the picture its job presents
 * (0 none), and its note after rhi_present, before the id
 * rhi_present_last_id gave before it */
uint32_t rd__present_no(void);
void rd__present_id_note(uint32_t no, uint64_t before);
/* The last rd_present_post left its present out (rd_thread.h "a slow
 * picture"); asked once */
bool rd_present_left_out(void);
/* The last picture went to the render thread and its present is still to
 * come when the call that handed it over returned */
bool rd_submit_async(void);
/* The time the pictures waited for the one before them on the render
 * thread, in ns, summed since the start (a present's wait for the one
 * before) */
uint64_t rd_submit_waited_ns(void);

#endif /* RD_SUBMIT_H */
