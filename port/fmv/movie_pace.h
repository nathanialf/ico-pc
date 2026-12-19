/*
 * port/fmv/movie_pace.h
 *
 * The movie's display timing, as ito/mpeg/mv_disp.c's vblankHandler and
 * mv_vobuf.c's ring gave it on the PS2, without the hardware:
 *
 *   - the decoder fills a ring of ICO_MOVIE_SLOTS decoded pictures
 *     (voBufCreate: max = 5) as fast as it can, one picture per free slot;
 *   - once the display runs, each vblank looks at the oldest picture: on a
 *     field-0 vblank a fresh one (status 2) is shown (its even field, status
 *     1); on the next field-1 vblank its odd field is shown and its slot is
 *     freed (handler_endimage's voBufDecCount).  So every picture is on
 *     screen for exactly two vsyncs: 25 pictures a second at 50 Hz;
 *   - the player stops when the decoder has put the last picture into the
 *     ring (readMpeg's flush wait ends there), so the last pictures still in
 *     the ring are never shown, as on the PS2; an abort (the pad's START
 *     through movie_abort_check, polled once 11 pictures are decoded) stops
 *     it at the next freed slot (decBitStrm0 notices the abort only after
 *     its wait for a free slot).
 *
 * Nothing here depends on whether the pictures are actually decoded or
 * drawn, only on how many the stream holds: the movie lasts the same number
 * of vsyncs in the window and headless builds.  movie.c drives it; fmv_test
 * checks it.
 */
#ifndef ICO_PORT_FMV_MOVIE_PACE_H
#define ICO_PORT_FMV_MOVIE_PACE_H

#include <stddef.h>
#include <stdint.h>

#define ICO_MOVIE_SLOTS 5
#define ICO_MOVIE_POLL_AFTER 11 /* readMpeg: dec->mpeg.frameCount >= 11 */

typedef struct IcoMoviePace {
    int running;       /* startDisplay .. endDisplay */
    int count;         /* pictures in the ring (voBuf.count) */
    int head_shown;    /* the oldest picture's even field is on screen (status 1) */
    uint32_t decoded;  /* pictures put into the ring */
    uint32_t shown;    /* pictures whose first field reached the screen */
    uint32_t freed;    /* pictures shown whole and released */
    int abort_pending; /* poll() returned 1 */
    int ended;         /* 1 played out, 2 aborted */
    /* called once per picture shown (ICO_PACE_SHOW), or NULL: movie.c
       gives the watchdog its sign of life here (diag_host.h
       ico_diag_note_progress), since the whole movie runs inside one Main
       tick */
    void (*on_show)(void);
} IcoMoviePace;

enum {
    ICO_PACE_NONE = 0,
    ICO_PACE_SHOW = 1, /* show picture number p->shown - 1 (its even field) */
    ICO_PACE_FREE = 2  /* the shown picture's odd field went out; its slot is free */
};

/* Clears the state, on_show included. */
void ico_movie_pace_init(IcoMoviePace *p);
/* startDisplay: the display runs from the next vblank. */
void ico_movie_pace_start(IcoMoviePace *p);
/* One vblank with the GS's field (GS_CSR.FIELD) of that vsync: returns
   ICO_PACE_SHOW, ICO_PACE_FREE or ICO_PACE_NONE. */
int ico_movie_pace_vblank(IcoMoviePace *p, int field);
/* Whether a slot is free for the next decoded picture. */
int ico_movie_pace_room(const IcoMoviePace *p);
/* A decoded picture went into the ring (decoded or not: the timing is the
   same). */
void ico_movie_pace_put(IcoMoviePace *p);
/* Whether the player polls the pad now (11 pictures decoded). */
int ico_movie_pace_poll_due(const IcoMoviePace *p);
/* After the foreground's work for this vsync: total is the stream's picture
   count once known (-1 before the end of the stream is reached), freed_now
   whether this vsync's vblank freed a slot.  Sets and returns p->ended. */
int ico_movie_pace_check_end(IcoMoviePace *p, int64_t total, int freed_now);

/*
 * Late fields (the window build).  A movie's clock is its sound track: the
 * PCM plays at the device's rate as far as the simulated vsyncs have come,
 * so a movie whose vsyncs fall behind real time plays in slow motion with
 * its sound in pieces.  That happens where the draw and present of one
 * field take several vsyncs (a device that draws with the processor): the
 * player waited for each field inside its vsync's step, where a game
 * frame's picture is handed to the render thread and the step goes on.
 *
 * The rule: once ICO_MOVIE_LATE_RUN fields running each took longer than
 * the vsync they belong to, the device is late for the rest of the run.
 * From then a field is handed to the render thread and not waited for
 * (port/fmv/rd_video.h rd_video_set_late), and a field that comes while the
 * one before is still being drawn is left out, as a game frame is left out
 * while the render thread is busy.  A field that is drawn is drawn exactly
 * as before, from the same three pictures; the movie's timing in vsyncs is
 * untouched.  A device that keeps up never has such a run and waits for
 * every field as before.
 */
#define ICO_MOVIE_LATE_RUN 4

typedef struct IcoMovieLate {
    int run; /* fields running that took longer than their vsync */
    int on;  /* the device is late: latched */
} IcoMovieLate;

/* One field that was waited for took show_ns of a vsync of period_ns:
   returns 1 when this one latched the rule (once), else 0. */
int ico_movie_late_note(IcoMovieLate *l, uint64_t show_ns, uint64_t period_ns);

/* What one movie cost, for movie_proc's second summary line: sums and the
   longest of the timed parts, in nanoseconds. */
typedef struct IcoMovieTimes {
    uint64_t prerollNs;             /* movie_proc's start to the display's start */
    uint64_t decodeNs, decodeMaxNs; /* a vsync's refill of the ring: demux and decode */
    uint32_t decodes;               /* the refills that decoded a picture */
    uint64_t showNs, showMaxNs;     /* the fields waited for: draw and present */
    uint32_t shows;
    uint64_t firstShowNs; /* the first of them (its shaders and targets made) */
    uint32_t handed;      /* fields handed to the render thread, not waited for */
    uint32_t left;        /* fields left out: the one before still being drawn */
    uint64_t playNs;      /* the display's start to its end */
} IcoMovieTimes;

/* One timed part added to its sum, longest and count (max and n may be NULL). */
void ico_movie_times_add(uint64_t *sum, uint64_t *max, uint32_t *n, uint64_t ns);
/* The line's text after "fmv: times: " into buf (size bytes); vsyncs: the
   movie's display vsyncs, period_ns one of them.  Returns buf. */
const char *ico_movie_times_line(const IcoMovieTimes *t, uint32_t vsyncs, uint64_t period_ns,
                                 char *buf, size_t size);

#endif /* ICO_PORT_FMV_MOVIE_PACE_H */
