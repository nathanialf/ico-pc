/* rd_live_flick.h: the flicker watch, the renderer's side (docs/port/
 * ANDROID_DIAGNOSTICS.md, "The flicker watch"; the rule is port/platform/
 * flick_watch.h).
 *
 * On (rd_live_flick_on: the rc program's window, port/platform/
 * window_live.c, and rd_replay_tool's --live-check under ICO_RD_LIVE_FLICK),
 * every presented picture in play has its DISPLAY target read (or, where
 * the reduction was not drawn and the present samples SCENE, rd_present_
 * scene.c, SCENE as the present reads it: the same tiles and taps over
 * DISPLAY's place, moved by the whole offset, through the reduction's steps;
 * the 10 s line counts each source) at the end of
 * its scene's list, before the present's own list (rd_submit.c: so the pass
 * never waits for the window's image), in one render pass straight into
 * the tile target, one texel a tile (port/shaders/blit.hlsl flick_tiles_ps:
 * ICO_FLICK_TAPS x ICO_FLICK_TAPS bilinear taps a tile, flick_watch.h; in
 * the rc program its module and pipeline made with the start-up set,
 * elsewhere on the first record), and that
 * texel grid (2240 bytes at 2364x1080) copied into a readback buffer of its
 * frame slot.  DISPLAY is left in the shader-read state the present's blit
 * wants.  It is read at that slot's recycle (rd_perf.c rd__perf_collect_gpu,
 * the live check's own place: no wait of its own) and given to the rule on
 * the render thread.  A jump arms the live check's picture (rd_live_pic.h)
 * within its bounds (flick_watch.h ICO_FLICK_HELD, ICO_FLICK_PER_STAGE,
 * ICO_FLICK_ARM_EVERY_MS, the live check's copy not busy; a jump that does
 * not return gives its stage visit's arm back): read at the recycle of the
 * picture before it, the jump is armed at the record of the picture two
 * after the jump's first (ICO_FLICK_REACH), which the copy takes in its own
 * present's list.  The records of jumps and events are kept in a ring the
 * window reads (claim, poll, counts).
 *
 * Cost a picture, by construction: on the GPU one render pass storing the
 * tile target's bytes (2240 at 2364x1080, at most ICO_FLICK_BYTES_MAX) and
 * reading ico_flick_texels texels of DISPLAY (35840 at 35 x 16, at most
 * ICO_FLICK_TEXELS_MAX), one fragment a tile, and one copy of the same
 * bytes; on the render thread the rule over the tiles (the few tiles whose
 * newest step is 6 levels or more in full) and the readback's bytes.  The
 * counts carry the pass's own counters (the RHI's traffic counters around
 * it) and its GPU time by the device's per-pass timing (its piece, sub
 * RD_PERF_SUB_FLICK, read through rd_live_pic.h's pieces hook), so the 10 s
 * line says what it costs.  Vulkan only (the copy read without a wait is
 * the Vulkan backend's, as the live check's); elsewhere nothing is
 * recorded.
 *
 * Not reached from a release: the hooks are set by rd_live_flick_on alone
 * (rd_live_pic.h rd__live_pic_watch), which only the rc program's window
 * and rd_replay_tool call; ico_render is a static library, so a release
 * program links neither this file nor flick_watch.c; its changes are three
 * tests of an unset pointer (a timed replay's pieces too), the shader's
 * blob in the embedded table (never made: rd__gpu_init leaves
 * RD_FS_FLICK_TILES alone outside the rc program) and three integer tests
 * skipping it.
 * tools/check_rc_text.py's absent check looks for the watch's line marks
 * (FLICK_MARKS) in a release program. */
#ifndef RD_LIVE_FLICK_H
#define RD_LIVE_FLICK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "cut_watch.h"
#include "flick_watch.h"

/* the records kept (jumps, events and cuts not yet read by the window) */
#define RD_FLICK_RECS 16

enum {
    RD_FLICK_PENDING = 0, /* a jump, its return not yet seen */
    RD_FLICK_EVENT,       /* it came back: an event */
    RD_FLICK_NO_RETURN,   /* no return in time (or the picture's size changed) */
    RD_FLICK_EVENT_ONLY,  /* an event whose first picture was not seen as a jump */
    RD_FLICK_CUT_PENDING, /* a cut (the cut watch, cut_watch.h), its window open */
    RD_FLICK_CUT_DONE     /* its window closed and judged (RdFlickRec.win) */
};

/* a cut's record's id: this bit and the cut's number (a jump's ids are the
   rule's, an event's own 0x80000000 and its number) */
#define RD_FLICK_CUT_ID 0x40000000u

/* The cut watch (docs/port/ANDROID_DIAGNOSTICS.md "The cut watch"; its rule
 * port/platform/cut_watch.h): on with the flicker watch, over the same tile
 * means.  At each watched picture whose frame snapped against the one
 * before by a cut or a fade (rd_last_present_info's snap at the tick's
 * first picture: RD_SNAP_CUT, _CAMERA, _WALL, _FADE) or whose stage
 * changed, a window opens (the picture before, the cut's own and the next
 * ICO_CUTW_AFTER + 2) and the live check's picture is armed for the cut's
 * own picture (the copy taken in its present's list; one a cut, at least
 * ICO_CUTW_ARM_EVERY_MS apart, ICO_CUTW_PER_STAGE a stage visit, in the
 * flicker watch's held places); each closed window is a record (state
 * RD_FLICK_CUT_DONE) the window polls as the flicker watch's: its words,
 * its picture kept where an event's pictures hold it (rank 8, the quiet
 * redraw and the native draw against the reference at the next check), let
 * go otherwise.  Cost: no GPU work of its own (the flicker watch's pass
 * reads the tiles); on the render thread each watched picture's 2240 bytes
 * copied while a window is open and the rule once a window (ICO_CUTW_PICS
 * pictures, at most ICO_CUTW_AFTER + 1 starts and ICO_CUTW_RUN lengths over
 * 560 tiles); 27 KB of state; one live picture copy a cut armed (the
 * hitch of the live check's take).
 *
 * The bisect (rd_live_cut_bisect, the rc window): one switch a window
 * (ICO_CUTW_SWITCHES: none, then one change put back to its earlier
 * behaviour each), the next one set when a window closes whole (its
 * ICO_CUTW_PICS pictures), applied at a replay's head with no command list recording
 * (the frame slot's recycle), only in play (put back with the render thread
 * drained when play stops, so the bench and the checks run without it);
 * each window counted under the switch its pictures were recorded with
 * (RdFlickRec.win.sw; a window with two counted apart). */
#define RD_CUT_SW_NONE 0
#define RD_CUT_SW_SHARE 1     /* the native draw's skinned and later-marked shared vertices off */
#define RD_CUT_SW_SETS 2      /* the descriptor sets bound one a call */
#define RD_CUT_SW_DRV 3       /* the driver's recording not timed */
#define RD_CUT_SW_ROUNDTRIP 4 /* the flicker watch's pass leaves DISPLAY as it found it */

typedef struct RdFlickRec {
    uint32_t id;   /* the jump's id (the rule's), or an event's own */
    uint32_t evNo; /* the event's number in the run (from 1), 0 not an event */
    int state;     /* RD_FLICK_* */
    IcoFlickJump jump;
    IcoFlickEvent ev;
    int gx, gy;
    uint32_t w, h;
    int stage;  /* the jump's stage */
    bool armed; /* the live check's picture armed for it */
    uint32_t armReplay;
    const char *notArmed; /* why not, NULL armed */
    uint32_t blockReplay; /* "too soon after the last arm": that arm's replay */
    bool claimed;         /* its picture taken (rd_live_flick_claim) */
    uint32_t keptReplay;
    bool lapsed; /* armed, no picture taken within ICO_FLICK_CLAIM pictures */
    bool polled; /* read by rd_live_flick_poll */
    bool used;
    /* a cut's (state RD_FLICK_CUT_*): its number, its own picture's replay
       and, closed, its window */
    bool cut;
    uint32_t cutNo, cutReplay;
    IcoCutWindow win;
} RdFlickRec;

/* the hooks set and the watch reset (the render thread idle); false without
   a device or on another backend than Vulkan (said once) */
bool rd_live_flick_on(void);
void rd_live_flick_off(void);
bool rd_live_flick_is_on(void);
/* the window's state at each pump: the game's stage and cutscene, in play
   (not a title, pause or menu: pictures then are not watched, a gap) */
void rd_live_flick_play(int stage, int scene, bool inPlay);
/* the live check's places left for the watch's pictures (ICO_FLICK_HELD
   less those held): a jump arms only while armed ones not yet taken are
   fewer */
void rd_live_flick_room(int room);
/* a live picture of replay taken: 1 and *out when a jump armed it (taken
   within ICO_FLICK_CLAIM pictures of its arm), else 0 */
int rd_live_flick_claim(uint32_t replay, RdFlickRec *out);
/* a record resolved (an event, an event of its own, a jump that did not
   return) whose picture is settled (not armed, taken, or lapsed): 1 and
   *out, once each; 0 none */
int rd_live_flick_poll(RdFlickRec *out);
/* the record's current state (by id): 1 found */
int rd_live_flick_find(uint32_t id, RdFlickRec *out);
/* the counts since the watch was turned on */
void rd_live_flick_counts(IcoFlickCounts *out);
/* the lone pictures' counts since the watch began (flick_watch.h's lone
   picture's rule, over every picture watched) */
void rd_live_flick_lone_counts(IcoFlickLoneCounts *out);
/* the next of the first lone pictures' words not yet read (at most twelve
   a watch): false none */
bool rd_live_flick_lone_poll(char *out, size_t size);
/* the record's picture inside the jump (its kept replay from the jump's
   first picture to its last) */
bool rd_live_flick_in_jump(const RdFlickRec *r);
/* "event 2: frame ...; its picture: kept (replay 8912, in the jump: the
   picture shows it)" and the like (a picture not kept says why: let go
   after the jump, with the jump's length when it was shorter than
   ICO_FLICK_REACH; not armed, with the arm that held it back); the length
   written, as snprintf */
int rd_live_flick_words(char *out, size_t size, const RdFlickRec *r);

/* the cut watch's counts since the watch was turned on */
void rd_live_cut_counts(IcoCutCounts *out);
/* a bisect switch's words (RD_CUT_SW_*): "none", "the native draw's
   skinned and later-marked shared vertices off", ... */
const char *rd_live_cut_switch_words(int sw);
/* the bisect on (the rc window, the tests' sequence) or off (every switch
   put back); the render thread drained */
void rd_live_cut_bisect(bool on);
/* "cut 3: ...; its picture: kept (replay N, in the event's pictures)" and
   the like (cut_watch.h ico_cutw_window_text and the picture's fate); as
   snprintf */
int rd_live_cut_words(char *out, size_t size, const RdFlickRec *r);
/* the tests (rd_bench_live.c's cut sequence): the next picture watched is
   a cut (ICO_CUTW_WHY_TEST); the planted side fault: in the first pictures
   pictures from a cut (the cut's own first) recorded under switch sw (-1
   any), cut number once alone where once is above 0 (0 every cut),
   DISPLAY's right quarter cleared
   to magenta before the watch reads it (a render pass of that area alone:
   the presented picture and the live check's copy hold it, a quiet
   redraw, a bench replay, does not); pictures 0 none */
void rd_live_cut_mark(void);
/* the bisect's start: it waits (every window under none, play's own
   settings) until a window under none closes with an event not on keep
   frames alone (cut_watch.h ico_cutw_event_on_keep), then rotates; the
   tests' word starts it at once.  The state: 0 off, 1 on and waiting, 2
   started (*startNo the cut that started it, 0 the tests' word) */
void rd_live_cut_bisect_start(void);
int rd_live_cut_bisect_state(uint32_t *startNo);
/* the windows with an event, their tiles for the report's file: at most
   RD_CUT_TILES_HELD waiting (the oldest given up); 1 and the oldest
   waiting, 0 none */
#define RD_CUT_TILES_HELD 4
int rd_live_cut_tiles_take(IcoCutTiles *out, IcoCutWindow *win, uint32_t *no);
void rd_live_cut_fault(int pictures, int sw, int once);

/* The tests' pan (rd_bench_live.h's flicker sequence, ICO_RD_LIVE_FLICK=
   pan): px > 0 reads a window two thirds narrower than the picture, moved
   px pixels right a picture (a camera turning steadily, as the lone
   picture's rule must pass over); 0 the whole picture again.  The render
   thread idle. */
void rd_live_flick_test_pan(int px);

#endif /* RD_LIVE_FLICK_H */
