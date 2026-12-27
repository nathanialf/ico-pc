/* rd_ring.h: the upload ring's size (rd_ring.c).
 *
 * One upload buffer a frame slot (g_rd.ring), append-only within a replay
 * (rd_replay.c rd__ring_alloc).  Making a larger one is a stop on a computer
 * where each graphics call is slow (OpenGL through a virtual machine's
 * driver: 100 to 500 ms), so a ring is sized by what the picture writes:
 *
 *   the estimate   rd__estimate_ring, before the replay's list is begun: the
 *                  uploads this replay makes (a texture that changed, a mesh
 *                  the device does not hold, once a mesh) and each command's
 *                  own blocks and lists, as it is most likely drawn, a
 *                  quarter more.  (The worst case of every command instead
 *                  is 7 to 18 times what the settled fixtures write.)
 *   the safeguard  rd__ring_room, where no draw is half recorded (before the
 *                  pre-pass, before each command of the walk, before the
 *                  present): when what is left is less than the most the
 *                  command can write, a larger ring takes over in the middle
 *                  of the picture.  The bytes written so far are copied to
 *                  the same offsets, so every offset kept stays right; the
 *                  old ring lives until its frame slot comes round (the
 *                  commands recorded so far read it).  So an estimate that
 *                  is too small costs a growth, never a draw.
 *
 * Each growth is one line in the log with the estimate's terms, what the
 * slot's last picture wrote and the time the growth took; rd_ring_block is
 * the 10 s line. */
#ifndef PORT_RENDER_RD_RING_H
#define PORT_RENDER_RD_RING_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* bytes by what they are for */
typedef struct RdRingTerms {
    uint64_t base;    /* the replay's own blocks, a command's alignment */
    uint64_t screen;  /* 2D commands' vertices, the shadow's, the fog's */
    uint64_t blocks;  /* the VU draws' uniform blocks and table entries */
    uint64_t lists;   /* index lists written again (merged runs, grids) */
    uint64_t streams; /* bones, grids' and particles' streams */
    uint64_t mesh;    /* meshes the device does not hold */
    uint64_t tex;     /* textures that changed */
    uint64_t other;   /* the overlay, the start-up checks */
} RdRingTerms;

uint64_t rd__ring_terms_sum(const RdRingTerms *t);

/* what the last estimate counted (the tests, the grow line) */
const RdRingTerms *rd__ring_terms(void);

/* room for `need` more bytes in the slot's ring, else a larger ring takes
 * over (above).  Only where no draw is half recorded.  False: it could not
 * be made (logged); the ring stays. */
bool rd__ring_room(uint64_t need);
/* (rd__ring_short, the walk's question of it, is in rd_internal.h) */
/* for the pre-pass, after the meshes' upload took `meshTook` bytes */
void rd__ring_room_prepass(uint64_t meshTook);

/* the bytes written this replay (rd_replay.c) */
uint64_t rd__ring_at(void);

/* the replay's start, after its frame slot was waited for: the rings a
 * growth in the slot's last picture left are destroyed */
void rd__ring_begin(void);
/* the replay's end: `used` bytes written */
void rd__ring_end(uint64_t used);
/* rd_shutdown, the device idle: what is still kept, the notes */
void rd__ring_shutdown(void);

/* since rd_init (the tests): rings made larger, those in the middle of a
 * picture, rings made smaller */
typedef struct RdRingCounts {
    uint32_t grown, mid, shrunk;
    double growMs, growMaxMs;
} RdRingCounts;

void rd__ring_counts(RdRingCounts *out);

/* the 10 s line: the rings' sizes, the pictures' largest use and estimate,
 * the growths and their time; 0 when no picture was replayed.  Any thread. */
int rd_ring_block(char *out, size_t size);

#endif
