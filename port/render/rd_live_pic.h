/* rd_live_pic.h: the live picture check's picture (docs/port/
 * ANDROID_DIAGNOSTICS.md, "The live picture check"): a picture exactly as
 * play drew it, read back without a wait of its own.
 *
 * Armed (rd_live_pic_arm, the rc build's window: window_live.c, or
 * rd_replay_tool --live-check; or on the render thread by the flicker
 * watch's jump, rd_live_flick.h, which those two alone turn on), the next
 * presented picture (a tick's own,
 * or one between ticks with its blended frame's dump copied at its record:
 * RdLivePic.frameBytes; not a keep frame, not a bench replay, its DISPLAY
 * drawn: not presented from SCENE; no pipeline made in its replay and no VU
 * draw left to the old path) has its DISPLAY target (the picture the
 * present scales: the window build cannot read the screen's image, rd.h
 * rd_read_presented) copied into a readback buffer in its present's own
 * list (rd_submit.c, before the present's pass) and read when that frame
 * slot's fence has been waited for by the replay that reuses it
 * (rd_perf.c rd__perf_collect_gpu, as the state picture: rd_shot_late.h).
 * No new wait of any kind; the copy is one texture-to-buffer copy on the
 * GPU and one memory copy on a thread of its own (rd_live_pic.c: on the
 * replaying thread it held the GPU's next picture back 30-54 ms on the
 * phone), both timed in the picture's figures.  Beside it, in the same list and buffer, the held
 * targets the frame reads before writing them, or whose bytes are the start
 * of a target its head copies into them (rd_live_held.h rd_live_held_plan:
 * FEED_HELD, the aura's feedback, 106 KB at 848 GS columns), so the quiet
 * redraws can start from the bytes play's picture read.  The buffer is made for the picture and let go after
 * it.  What was in flight is taken with it: the gap in numbers' figures of
 * its replay (rd_overlap.h rd_overlap_now), its uploads and the barrier
 * scopes in force.  Vulkan only (the copy without a wait is the Vulkan
 * backend's, as the state picture's late read): elsewhere a picture is
 * "not offered".
 *
 * The tests' fake (ICO_RD_LIVE_FAKE=1): the picture read back has a 16x16
 * block at a third of its width and height inverted, so the check must
 * catch, box and save it.
 *
 * In ico_render, every build: nothing arms it but the rc build's window and
 * rd_replay_tool, so a release never copies a picture (the record's test is
 * one atomic load a presented picture). */
#ifndef RD_LIVE_PIC_H
#define RD_LIVE_PIC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd.h"
#include "rd_arena_guard.h"
#include "rd_live_held.h"
#include "rd_overlap.h"
#include "rhi.h"

/* the bench's frames are numbered from this (rd_bench_run.h
   RD_BENCH_NUMBER_BASE): never a live picture */
#define RD_LIVE_PIC_BENCH_BASE 0x40000000u
/* the fake's block, pixels a side */
#define RD_LIVE_PIC_FAKE_SIDE 16u

typedef struct RdLivePic {
    uint8_t *px; /* w x h RGBA8, DISPLAY's bytes (the caller frees it) */
    uint32_t w, h;
    uint32_t frame, replay;
    uint32_t recycles; /* the pictures between its record and its read */
    double afterMs;    /* from its record to its read */
    double copyMs;     /* the copy out of the readback, on its own thread */
    bool overlapKnown; /* ov holds its replay's gap figures */
    RdOverlapNow ov;
    uint64_t uploadBytes; /* its replay's uploads (RdPerfRecord.uploadBytes) */
    uint32_t meshUploads, textureUploads;
    int wideScopes; /* the barrier scopes then: 1 wide, 0 narrow */
    bool fake;      /* the tests' fake was applied */
    /* a keep frame's picture (lists 11 and 12 drawn over the picture held
       from the ticks before; taken only when armed by rd_live_pic_arm_keep):
       its frame's dump does not carry the held picture, so no quiet redraw
       can draw it again */
    bool keep;
    /* a picture between ticks: the blended frame it drew, as a dump
       (rd_dump.c's writer, the caller frees it; NULL for a tick's own
       picture, whose frame the renderer still holds), its alpha and the
       copy's time on the replaying thread */
    void *frameBytes;
    size_t frameLen;
    bool between;
    float alpha;
    double dumpMs;
    /* the meshes the next replay wrote into the arena again while this
       picture may have been unfinished (rd_arena_guard.h: into fresh
       ranges, or in place under the tests' word), at its read; nextKnown
       false: that replay's figures not kept any more */
    bool nextKnown;
    RdArenaRewrites next;
    /* the held targets' bytes the picture read (rd_live_held.h): copied
       beside DISPLAY in its present's list, held.bytes the caller's */
    RdLiveHeld held;
} RdLivePic;

/* the next tick's picture copied (the caller's thread; any); false without
   a device */
bool rd_live_pic_arm(void);
/* the same, and a keep frame's picture taken too (the cut watch's arm at a
   cut: rd_live_flick.h) */
bool rd_live_pic_arm_keep(void);
/* an armed or pending copy forgotten, a picture not taken freed (before a
   bench run: its replays are not play's) */
void rd_live_pic_cancel(void);
/* every posted replay ended and a copy that runs waited for: whether a
   picture is there to take.  For a caller that posts no more by itself (the
   replay tool): play's next replay hands the picture over */
bool rd_live_pic_finish(void);
/* a picture read: 1 and *out (out->px the caller's), 0 none yet */
int rd_live_pic_take(RdLivePic *out);
/* whether one is armed or copied and not yet read */
bool rd_live_pic_busy(void);
/* the last reason an armed picture was passed over ("" none), and how many */
const char *rd_live_pic_passed(unsigned *count);

/* the renderer's: the present's list (rd_submit.c, before the present's
   pass), and the slot's recycle (rd_perf.c rd__perf_collect_gpu) */
void rd__live_pic_record(RhiCommandList cl);
/* the frame the replaying thread draws and its alpha (rd_perf.c, around
   each replay; NULL after it): a picture between ticks keeps its blended
   frame's dump (RdLivePic.frameBytes) */
struct RdFrame;
void rd__live_pic_frame(const struct RdFrame *f, float alpha);
void rd__live_pic_collect(uint32_t slot);

/* the flicker watch's hooks (rd_live_flick.h): set by rd_live_flick_on
   alone (the rc program's window, rd_replay_tool), NULL otherwise, so a
   release's pictures meet three tests of an unset pointer and nothing else.
   record: at the end of a presented picture's scene list (rd_submit.c,
   before the present's own list); collect: at a frame slot's recycle, before
   the live picture's own read */
typedef struct RdLivePicWatch {
    void (*record)(RhiCommandList cl);
    void (*collect)(uint32_t slot);
    /* pieces: a timed replay's pieces with their GPU times (rd_perf.c
       passFinish, at the slot's recycle on the render thread), so the watch
       reads its own pass's time as the perf lines measure it */
    void (*pieces)(const RdPerfPass *p, uint32_t n);
} RdLivePicWatch;

void rd__live_pic_watch(const RdLivePicWatch *w);
void rd__live_pic_scene_end(RhiCommandList cl);
void rd__live_pic_pieces(const RdPerfPass *p, uint32_t n);

#endif /* RD_LIVE_PIC_H */
