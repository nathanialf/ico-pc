/* rd_live_held.h: the held targets' bytes kept with a live picture and
 * written back before each of its quiet redraws (docs/port/
 * ANDROID_DIAGNOSTICS.md, "The live picture check").
 *
 * A picture between ticks after its tick's first starts from FEED_HELD (the
 * aura's FEED128 as the tick's first present found it: rd_interp.c
 * feedback), and DISPLAY_HELD, WORK3_HELD or PRE_HELD in their effects; a
 * tick's first present copies FEED128 into FEED_HELD at its head and reads
 * FEED128 as the picture before left it.  A frame's dump carries no target's
 * bytes (rd_dump.c), so without them a quiet redraw reads whatever those
 * targets hold at the check.
 *
 * The plan (rd_live_held_plan, pure): per held target H of the frame, the
 * first command touching it either
 *   - reads it (a later present's copy back): its bytes at the frame's end
 *     are the bytes it read, provided no later command writes it (else the
 *     frame cannot be kept: the reason);
 *   - or copies a target X into it where nothing before touched X (the
 *     tick's first present's head copy): its bytes at the frame's end are X's
 *     at the frame's start, provided no later command writes H; X and H are
 *     written back.
 * The moment: the present's own list (rd_live_pic.c, beside DISPLAY's
 * copy), after every scene list of the picture and before the next
 * picture's lists on the queue; no command of the frame after the head
 * writes H, so the copy holds exactly the bytes play's picture read.  One
 * texture-to-buffer copy a target on the GPU into the picture's readback
 * (FEED_HELD: W / 4 x 128 texels, 106 KB at 848 GS columns), one memory copy
 * out at the slot's recycle; counted in the kept set's bytes (window_live.c).
 *
 * The write back (rd_live_held_restore_on, the bench's thread with the
 * threads idle): while on, the head of every replay (rd_upload.c
 * rd__clear_new_targets, after the new targets' clears) copies each kept
 * target's bytes from the bench's upload buffer into H (and X), each target
 * live at the kept size and of a four-byte format, else nothing is copied
 * and rd_live_held_restore_status says why.  Off again before the next
 * sample (rd_live_held_restore_off).  Every quiet redraw of a sample (the
 * same-bytes redraws, the why's, the native draw's and the reference's, the
 * bisect's) is then drawn from the bytes play's picture read. */
#ifndef RD_LIVE_HELD_H
#define RD_LIVE_HELD_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rhi.h"

struct RdFrame;

#define RD_LIVE_HELD_MAX 4
#define RD_LIVE_HELD_NONE 0xFFFFFFFFu

/* one held target of the plan: target ids of the context the frame is in */
typedef struct RdLiveHeldPlan {
    uint32_t held; /* H */
    uint32_t also; /* X (the first present's head copy's source), 0 none */
    int list;      /* the command that first touches H */
    uint32_t cmd;
} RdLiveHeldPlan;

/* The plan of frame f into out (at most max): the count, 0 none, -1 a held
   target that cannot be kept (*why the reason, with its name) */
int rd_live_held_plan(const struct RdFrame *f, RdLiveHeldPlan *out, int max, const char **why);

/* one kept target: slots (rd.h RdTargetId, or a display layer slot), so a
   frame loaded again (its targets' ids remapped) resolves them */
typedef struct RdLiveHeldEntry {
    uint32_t slot, alsoSlot; /* alsoSlot RD_LIVE_HELD_NONE: none */
    uint32_t w, h;           /* texels, four bytes each */
    uint32_t offset;         /* into RdLiveHeld.bytes */
} RdLiveHeldEntry;

typedef struct RdLiveHeld {
    int n;
    RdLiveHeldEntry e[RD_LIVE_HELD_MAX];
    uint8_t *bytes; /* the entries' texels, rows w * 4 bytes (the owner frees it) */
    size_t len;
    const char *why; /* NULL: kept (n may be 0: none to keep); else why not */
    double copyMs;   /* the copy out of the readback */
} RdLiveHeld;

/* a target's slot and id (the id 0 when it is not live) */
uint32_t rd_live_held_slot(uint32_t id);
uint32_t rd_live_held_id(uint32_t slot);
/* a held target's name for the lines */
const char *rd_live_held_name(uint32_t slot);

/* the targets frame f reads before any of its commands writes them that
   kept (may be NULL) neither keeps nor writes back, by name into out (", "
   between them); their count.  A picture that depends on the picture
   before through one of them cannot be compared: the lines name them */
int rd_live_held_unkept(const struct RdFrame *f, const RdLiveHeld *kept, char *out, size_t cap);

/* The bench's compared replays (rd_bench_run.c's picture check): every
   target frame f reads before any of its commands writes it, its picture's
   history (DISPLAY where the motion blur reads the picture before, FEED128
   or FEED_HELD where the aura's feedback does, DISPLAY_HELD, PRE_HELD; any
   other target so read too), read back now as the replay before left it
   into h (slots, sizes, offsets aligned for the copy back, bytes malloc'd:
   free(h->bytes)), at most RD_LIVE_HELD_MAX.  Written back at the head of
   every compared replay (rd_live_held_restore_on), each starts from the
   same bytes.  The count kept (0: the frame reads none so); -1 a target
   could not be kept (h->why, with its name).  names: the kept ones with
   their sizes, ", " between them; *over the ones past RD_LIVE_HELD_MAX
   (not kept, named after the kept with "not kept:") */
int rd_live_held_take(const struct RdFrame *f, RdLiveHeld *h, char *names, size_t cap, int *over);

/* the write back: on with the upload buffer holding h's bytes at 0; off */
void rd_live_held_restore_on(RhiBuffer buf, const RdLiveHeld *h);
void rd_live_held_restore_off(void);
/* the replays that wrote the bytes back since on, and the last reason one
   could not (NULL none) */
uint32_t rd_live_held_restore_status(const char **why);
/* rd_upload.c: the head of every replay */
void rd__live_held_restore_head(void);

#endif /* RD_LIVE_HELD_H */
