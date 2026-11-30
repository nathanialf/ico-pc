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

#include "flick_watch.h"

/* the records kept (jumps and events not yet read by the window) */
#define RD_FLICK_RECS 16

enum {
    RD_FLICK_PENDING = 0, /* a jump, its return not yet seen */
    RD_FLICK_EVENT,       /* it came back: an event */
    RD_FLICK_NO_RETURN,   /* no return in time (or the picture's size changed) */
    RD_FLICK_EVENT_ONLY   /* an event whose first picture was not seen as a jump */
};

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
/* the record's picture inside the jump (its kept replay from the jump's
   first picture to its last) */
bool rd_live_flick_in_jump(const RdFlickRec *r);
/* "event 2: frame ...; its picture: kept (replay 8912, in the jump: the
   picture shows it)" and the like (a picture not kept says why: let go
   after the jump, with the jump's length when it was shorter than
   ICO_FLICK_REACH; not armed, with the arm that held it back); the length
   written, as snprintf */
int rd_live_flick_words(char *out, size_t size, const RdFlickRec *r);

#endif /* RD_LIVE_FLICK_H */
