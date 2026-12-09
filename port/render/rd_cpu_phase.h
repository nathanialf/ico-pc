/* rd_cpu_phase.h: the render thread's CPU phases a picture (rd_cpu_phase.c;
 * docs/port/RENDER_PERF.md "The CPU phases").  The interpolation, the
 * upload and the walk are timed whole by the record (RdPerfRecord.interpMs,
 * uploadMs, walkMs); these split them by phase, a clock read at each
 * phase's end (never a draw's), and count the per-draw look-ups. */
#ifndef ICO_RD_CPU_PHASE_H
#define ICO_RD_CPU_PHASE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* the phases, in the order a picture runs them */
enum {
    /* rd_interp.c rd__interp_frame */
    RD_CPU_I_COPY = 0,  /* copyFrame, the snap test, the keyed draws' count */
    RD_CPU_I_INDEX,     /* buildIndex (prev) and indexCur: the pairing's tables */
    RD_CPU_I_BLEND,     /* the cameras, then every draw: matchOf and the blends */
    RD_CPU_I_MORPH,     /* the other mesh draws' streams (morphDraw) */
    RD_CPU_I_UNMATCHED, /* unmatchedPass */
    RD_CPU_I_HASH,      /* the still picture's hash (outHash) */
    RD_CPU_I_REST,      /* feedback, the held glow, the velocity's attach */
    /* rd_replay.c replayFrame, the upload */
    RD_CPU_U_CULL,    /* rd__vis_frame */
    RD_CPU_U_RING,    /* the overlay's collection, the ring's size */
    RD_CPU_U_BEGIN,   /* the acquire, the command list, the late uploads' reserve */
    RD_CPU_U_JOIN,    /* rd__join_parts */
    RD_CPU_U_MESHES,  /* rd__upload_meshes */
    RD_CPU_U_LAYER,   /* rd_store_plan.c: rd__layer_scan */
    RD_CPU_U_FADES,   /* rd__fades_fold_scan */
    RD_CPU_U_SCANS,   /* the store plan's one walk and its consumers */
    RD_CPU_U_PRESENT, /* rd__present_scene_begin */
    RD_CPU_U_CLEARS,  /* rd__clear_new_targets */
    /* the walk */
    RD_CPU_W_PREPASS, /* rd__vu_prepass (its recording) */
    RD_CPU_W_LATE,    /* rd__upload_late (the textures) */
    RD_CPU_W_LISTS,   /* the lists, to rd__store_plan_end */
    /* RD_CPU_U_BEGIN's own parts (a release candidate's, rd_cpu_mark_begin; what is left of
       it stays RD_CPU_U_BEGIN, "the rest"): the line's "acquire and begin" is their sum */
    RD_CPU_UB_DISPLAY,  /* rd__present_acquire's display wait (rd__room_ahead_take) */
    RD_CPU_UB_DRAIN,    /* the picture before's submit drained (rd__submit_drain_acquire) */
    RD_CPU_UB_ACQUIRE,  /* the rest of rd__present_acquire: the swapchain image (rd_present.c) */
    RD_CPU_UB_COMMANDS, /* rhi_begin_commands, to the begin's stamp (rd_perf.c) */
    RD_CPU_UB_STAMP,    /* the begin's GPU stamp (rd__perf_stamp RD_PERF_TS_BEGIN) */
    RD_CPU_UB_PASSRING, /* the pass ring's push and the uploads' pass mark */
    RD_CPU_UB_SETTLE,   /* rdtex_settle: the texture lock and the decodes in flight */
    RD_CPU_UB_TEXTURES, /* the wide scopes' texture uploads and tables (rd_upload.c) */
    RD_CPU_UB_RING,     /* the late uploads' ring window */
    RD_CPU_PHASES
};

/* the per-draw look-ups, counted on the render thread (folded a picture) */
typedef struct RdCpuCounts {
    uint32_t pipeLookups, pipeHits; /* rd_pipeline.c rd__get_pipeline */
    uint32_t pipeLast; /* of the hits, those the thread's last hit's entry answered (no hash) */
    uint32_t uniformLookups, uniformHits; /* rd_replay.c uniformOffset, blocks of 256 B or less */
} RdCpuCounts;

extern RdCpuCounts g_rdCpu;

/* a phase group begins: the clock read */
void rd_cpu_start(void);
/* the time since the last start or mark charged to phase */
void rd_cpu_mark(int phase);
/* one of RD_CPU_U_BEGIN's parts (RD_CPU_UB_*): the time since the last mark charged to it,
 * only between RD_CPU_U_RING's mark and RD_CPU_U_BEGIN's and only in a release candidate
 * (elsewhere nothing, no clock read: the same call sites serve the video's present and the
 * walk's late uploads) */
void rd_cpu_mark_begin(int phase);
/* rd_cpu_mark_begin counts in this build (a release candidate) */
bool rd_cpu_begin_marks_on(void);
/* RD_CPU_I_HASH's mark, and whether the still picture's hash was taken */
void rd_cpu_mark_hash(bool hashed);
/* a blended picture's pairing (rd_interp_pair.c rd__pair_begin): made, or
 * kept from the tick pair's first picture */
void rd_cpu_pairing(bool made);
/* the walk's end: RD_CPU_W_LISTS's mark, and the picture folded into the
 * 10 s sums (frame: the frame replayed, the ticks' count) */
void rd_cpu_picture(uint32_t frame);

/* the 10 s sums, taken (and emptied) by rd_cpu_phase_line */
typedef struct RdCpuWindow {
    uint64_t ns[RD_CPU_PHASES];
    uint64_t pictures, ticks, hashed, reads;
    uint64_t pipeLookups, pipeHits, uniformLookups, uniformHits;
    uint64_t pairings, paired; /* pairings made, blended pictures (rd_cpu_pairing) */
} RdCpuWindow;

void rd_cpu_phase_take(RdCpuWindow *w);
/* "CPU phases ms a picture ..." (no "window: "), false with no picture */
bool rd_cpu_phase_format(const RdCpuWindow *w, char *out, size_t size);
/* rd.h rd_cpu_phase_line: the window's 10 s line */

#endif
