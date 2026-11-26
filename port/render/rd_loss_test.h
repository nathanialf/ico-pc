/* rd_loss_test.h: the loss dump's copies of the renderer's own frames
 * (rd_loss_test.c; docs/port/CRASH_LOGS.md; issue 179).
 *
 * Why.  The loss dump writes the frames of the game the renderer holds
 * (rd.h rd_loss_plan).  A start-up self-test replays frames the renderer
 * builds itself (frame number 0), which are freed when the test returns:
 * when issue 179's Mali-G52 lost the device inside the twins' start-up
 * test (v0.11.16), the dump said "no lost frame could be named (the backend
 * names no submission and the renderer holds 0 frames)" and nothing of the
 * replay that failed was kept.
 *
 * What.  Before each replay of a frame numbered 0 that is not presented,
 * until the first replay of a game frame (the start-up checks), the frame is
 * copied into memory in the dump's own format (rd_dump.c, the same bytes
 * an .rddump holds: its command lists, payload, the textures, meshes with
 * their vertex streams and index lists, the target records), at most
 * RD_LOSS_TEST_COPY_MAX bytes a copy (a bigger one is counted, not kept),
 * into a ring of RD_LOSS_TEST_SLOTS (the GPU is at most
 * RHI_FRAMES_IN_FLIGHT replays behind the newest, so the failing one is
 * among them).  After its replay the copy takes the replay's number (the
 * pass ring's), which the backend's tags name at a loss.  The copies are
 * freed at the RD_LOSS_TEST_KEEP_PLAY-th game frame's replay (every
 * check's work is fenced by then) and at rd_shutdown.  What the GPU made of
 * them (the VU pre-pass record, the compaction's lists) is not copied: it
 * is the GPU's work, made again by a replay of the copy; the compacted
 * draws' plan is in the shape lines (rd_shape.h).
 *
 * At a loss the window's dump (window_loss.c) writes every copy held, named
 * loss-<stamp>-check-r<replay>.rdtest, into the loss zip (beside the game's
 * frames when it has any): the .rdtest name keeps them out of the next
 * start's loss bisect, which replays only the zip's .rddump entries, so no
 * new GPU work follows.  rd_replay_tool reads an .rdtest as an .rddump.
 *
 * Cost: the copy walks the frame twice (count, then write) on the caller's
 * thread before the replay is handed over; the start-up checks' frames are
 * small (the largest, the compaction's own test, about 0.5 MB: 8192
 * vertices of 3 quadwords and 24192 indices); bounded at
 * RD_LOSS_TEST_SLOTS x RD_LOSS_TEST_COPY_MAX bytes held.  Logged once when
 * the copies are freed ("rd: start-up check copies for the loss dump: ...")
 * and at the loss.  Nothing changes what is drawn: the copy reads the
 * frame's records only. */
#ifndef PORT_RENDER_RD_LOSS_TEST_H
#define PORT_RENDER_RD_LOSS_TEST_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define RD_LOSS_TEST_SLOTS 3 /* RHI_FRAMES_IN_FLIGHT + 1 */
#define RD_LOSS_TEST_COPY_MAX ((size_t)4u << 20)
#define RD_LOSS_TEST_KEEP_PLAY 3u /* game frames' replays before the copies go */

/* how the copy to name as the failing one was found */
enum {
    RD_LOSS_TEST_HOW_NONE = 0, /* no copy held */
    RD_LOSS_TEST_HOW_WAIT,     /* its replay is the submission whose wait failed */
    RD_LOSS_TEST_HOW_OPEN,     /* ... the first submission not seen finished */
    RD_LOSS_TEST_HOW_NEWEST,   /* the backend names none of them: the newest copy */
};

/* pure: of n copies with these replay numbers (0: not stamped), which the
   loss names: the wait's replay, else the open one's, else (when neither
   is a held copy's and the backend names no other replay newer than every
   copy) the newest; -1 none, *how RD_LOSS_TEST_HOW_* */
int rd_loss_test_choose(const uint32_t *replays, int n, uint32_t waitReplay, uint32_t openReplay,
                        int *how);

typedef struct RdLossTestInfo {
    int held;                            /* copies held (slots 0 .. held-1, oldest first) */
    uint32_t replay[RD_LOSS_TEST_SLOTS]; /* their replays (0: its replay never began) */
    uint32_t kb[RD_LOSS_TEST_SLOTS];     /* their sizes */
    const char
        *test[RD_LOSS_TEST_SLOTS]; /* the start-up test that replayed it (NULL: another check) */
    int pick, how;                 /* rd_loss_test_choose over them */
    uint32_t made, big, failed;    /* copies made, over the bound, not made */
    double ms, maxMs;              /* their time in all, the longest */
    uint32_t maxKB;
    bool freed; /* play went on: the copies are gone */
} RdLossTestInfo;

/* the copies held and what the backend names (rhi_gpu_progress) */
void rd_loss_test_info(RdLossTestInfo *out);
/* copy i of rd_loss_test_info's order written to path; false when gone or
   the write failed */
bool rd_loss_test_write(int i, const char *path);

#ifdef PORT_RENDER_RD_INTERNAL_H
/* before a replay of f (rd_thread.c rd__replay_frame, the caller's thread):
   the copy's slot (-1 none taken) */
int rd__loss_test_take(const RdFrame *f, bool present);
/* after it: the slot's replay number, the pass ring's newest replay when
   one began since the take (else the copy is dropped: never submitted) */
void rd__loss_test_stamp(int slot);
/* rd_dump.c: f in the dump's format in one allocation of at most max
   bytes (*big: over it), the reads-only mode of the loss keep's copies */
bool rd__dump_frame_copy(const RdFrame *f, size_t max, void **buf, size_t *len, bool *big);
/* every copy freed, play taken as not begun (rd_shutdown) */
void rd__loss_test_reset(void);
#endif

#endif /* PORT_RENDER_RD_LOSS_TEST_H */
