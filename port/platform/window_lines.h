/*
 * port/platform/window_lines.h
 *
 * Log line writers of the window's 10 s block (window_host.c is at its file
 * size gate): the slow-replay line, the memory line and the late step's
 * held-sound line.  They read the renderer's records, the RHI's counters
 * and the step's profile only; no window state.
 */
#ifndef ICO_PLATFORM_WINDOW_LINES_H
#define ICO_PLATFORM_WINDOW_LINES_H

#include "rd.h"

/* A replay over a refresh: where its time went, with its own counters.
   `note` ends the line ("" or "; the block's longest, ...") */
void window_slow_replay_line(const RdPerfRecord *r, unsigned vsync, const char *note);

/* The block's "window: memory:" line: the graphics allocations, the
   process's and the device's memory, the pipeline pool */
void window_memory_line(void);

/* The block's "window: index compaction: ..." line (port/render/
   rd_vu_compact.h rd_vu_cmp_block_text): the triangles the compute
   record's index compaction left out as drawing nothing, a picture, list 0
   and the others, from the counters read back in the block; nothing where
   none was read back */
void window_vu_compact_line(void);

/* Once a block: writes the line "video memory N MB of M MB: the driver may
   be paging; ..." the first time the card's local memory use is at 90 % of
   its budget or more in the block (Direct3D 11 and 12; nothing elsewhere).
   Called from the perf drain and at the block's end */
void window_video_memory_watch(void);

/* Every step (window_host.c ico_window_pace): a step that ended more than
   HOLD_LATE_MS late (lateMs: its time past the refresh period) while the
   audio held sound back (heldMs: ico_audio_sdl_held_ms, rising since the
   last call) names what the game was doing in it, from the step's profile
   (host_loop.h) and the decode and pipeline counts since the step began
   (decodes0, pipes0); the first 8 such steps, then every 100th:
     window: the game step was late by 123 ms (loading: 1 disc reads of 64
     sectors, 1 texture decodes, 0 pipelines, achievements 0.1 ms): the
     sound was held back for 98 ms (1 such steps) */
void window_hold_line(double lateMs, unsigned long long heldMs, unsigned decodes0, unsigned pipes0);

/* At a 10 s block's end (window_host.c pace_log): the audio held sound back
   for over HOLD_BLOCK_MS in the block (heldMs, the block's own) while no
   step was over HOLD_LATE_MS late (stepMaxLateMs: the longest step against
   the period), so window_hold_line named none: a steady shortfall, the
   steps longer than their period on average (a picture slower than the
   step at Frame rate Original before its late skip).  Names the steps'
   average, the period, the frame rate (rateWords: "Original", or the
   option's name) and the replay's average; the first 8 such blocks, then
   every 30th:
     window: the game step was late (steady: steps average 31.2 ms against a
     period of 20.0 ms at Original (the picture takes 29.8 ms on this GPU)):
     the sound was held back for 640 ms in this block (1 such blocks) */
void window_hold_block_line(unsigned long long heldMs, double stepAvgMs, double stepMaxLateMs,
                            double periodMs, double pictureMs, const char *rateWords);

/* Frame rate Original's skip (pace_policy.h pace_original_gate), kept here
   so window_host.c stays under the repository's file size cap.
   window_orig_gate: the replay gate's answer (rd.h rd_set_replay_gate,
   RD_GATE_*) for a frame of the step due at dueNs at the simulation's rate
   hz (50: 20 ms, else 16.683 ms), with the render thread busy with the
   picture before or not, counting the frames it leaves out by reason.
   RD_GATE_WAIT: the picture before still has its tick's time to end in
   (pace_policy.h pace_original_ask): asked again after a short sleep; a
   frame left out at that wait's end is a busy one, not a late one.
   gpuNs: a picture's GPU time (s_pres.gpuNs; 0: not known).
   window_orig_slept: the Original pace's sleep, a pause of the host or a
   display change, not the tick's own time.
   window_orig_step: after each Original pace, whether the step ran past
   its period.  window_orig_words: the 10 s line's "; steps late N (frames
   not presented M: the step late L, the render thread busy B; frames
   handed over while the picture before waited for its GPU work G; frames
   that waited for the rest of the picture before R, their time)" (G: rd.h
   rd_thread_gpu_wait_posts_take, taken at each call; empty unless
   original; a static buffer).  window_hold_block: at the block's
   end, window_hold_block_line from the sound held back since the last
   block (the first: since the open), the steps' time (sum, count,
   longest, in ms), the picture's time (replaySumMs / replays: the replays'
   block mean, the submit thread's times in it) and the frame rate's words;
   then the counts start again. */
int window_orig_gate(int keep, bool busy, uint64_t nowNs, uint64_t dueNs, int hz, uint64_t gpuNs);
/* the gate's answer for a faster game's frame past one a period
   (speed_group.h speed_group_leave): RD_GATE_LATE, counted apart */
int window_orig_leave(uint64_t nowNs);
/* the simulation's period at hz: 50: 20 ms, else 16.683 ms */
uint64_t window_period_ns(int hz);
void window_orig_slept(uint64_t ns);
void window_orig_step(bool late);
const char *window_orig_words(bool original);
/* The block's frames left out because the render thread was busy with the
   picture before (window_orig_gate's RD_GATE_BUSY), until the block's end:
   the GPU-bound hint counts them with the late ones (issue 179: a phone
   whose GPU cannot keep up shows no late skips, only busy ones) */
unsigned window_orig_skip_busy(void);
/* PC port: the end of the 10 s GPU lines on a tile-based GPU (where a pass's time and the
 * display wait land; issues 95, 123), "" elsewhere */
const char *window_tiler_words(void);

/* The logging's own cost a block (log_cost.h): window_log_cost_begin and
   _end around the 10 s block's prints (window_host.c window_pace_log), the
   end writing "window: logging: ..."; the block's events: a present that
   blocked (its call's span, ms on the monotonic clock), an automatic
   capture's result (its game-thread ms, its worker's span).  The window's
   thread only; window_hold_line notes the late steps itself */
void window_log_cost_begin(void);
/* the print's time since the last part into part (LOG_COST_*); nothing
   outside the block's print */
void window_log_cost_part(int part);
/* the same into the other lines' part, named what (a static string: the
   lines since the last mark) */
void window_log_cost_mark(const char *what);
void window_log_cost_end(void);
void window_log_cost_present(double t0Ms, double t1Ms);
void window_log_cost_job(double gameMs, double t0Ms, double t1Ms);
void window_hold_block(double stepSumMs, unsigned steps, double stepMaxMs, int hz,
                       double replaySumMs, unsigned replays, bool original, const char *rateName);

#endif /* ICO_PLATFORM_WINDOW_LINES_H */
