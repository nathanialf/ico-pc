/* rd_check_kept.h: a check's verdict kept within one run of the renderer.
 *
 * The checks that run again at a new SCENE size (rd_fog_path.c kSceneRerun)
 * and have no line in the record file (rd_check_record.h) keep their verdicts
 * here, in memory: a size that comes back (1x, 2x, 1x) takes the verdict it
 * had.  A verdict is taken only where everything it can depend on is the
 * same: the check, the targets' sizes and scales, the settings its frame is
 * drawn under, and the start-up checks' results before it
 * (rd_start_checks.h rd__checks_digest_any).  The second-source guard's level
 * (rd_flat_hw.h) counts for the checks whose passes it can change alone, and
 * is the one in force at the check's end.  Nothing here outlives the
 * renderer, so nor the device, the driver or the build
 * (rd__checks_init forgets it all).
 *
 * A unit calls RD_CHECK_KEPT at the top of its check, after its "not asked"
 * return, with the state its check decides: the verdict first, then
 * whatever else it sets, its words the last. */
#ifndef RD_CHECK_KEPT_H
#define RD_CHECK_KEPT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct RdKeptPart {
    void *at;
    size_t size;
} RdKeptPart;

#define RD_KEPT_PARTS 4
#define RD_KEPT_BYTES 448 /* a unit's parts together */
#define RD_KEPT_SLOTS 512 /* verdicts kept, the oldest given up for a new one */

/* true: the unit's state is as its check left it under the same key, *ok
 * what the check returned; the unit logs its state line and returns *ok.
 * false: the check runs, and its state is kept once it ends
 * (rd__kept_end).  Always false outside the table's own run of a check
 * (rd__checks_run): a test's direct call runs the check. */
bool rd__kept_take(const RdKeptPart *parts, int n, bool *ok);

/* rd__checks_run's bracket around a check's function */
void rd__kept_begin(int check);
/* the bracket of a check the start calls by name (the blend's, the fog's):
 * it runs whatever is kept, and its verdict is kept */
void rd__kept_begin_fresh(int check);
/* returns whether the verdict was taken from here.  A check that says "not
 * run" in its words, or that a lost device ended, decided nothing: not kept,
 * unless the check called rd__kept_decided */
bool rd__kept_end(int check, bool ok);
/* inside a check: it has nothing to run at this size and state (SCENE at 1x,
 * another path drawn), which its key holds, so asking again at the same key
 * gives the same answer: kept.  Not for a frame, a buffer or a readback that
 * failed: that may work the next time */
void rd__kept_decided(void);
/* inside a check: what it leaves is not to be taken again (it changed more
 * than its parts say) */
void rd__kept_not(void);
/* a check's kept verdicts, all given up */
void rd__kept_drop(int check);
/* the targets' sizes and the settings a check's frame is drawn under, as one
 * number: a display change back to one was made before (rd_change_plan.h) */
uint64_t rd__kept_state(void);
/* a change that did not ask for check again left its verdict in force: the one
 * kept for the state before (rd__kept_state then) is kept for the state now
 * too, so that a change back to it takes it.  The caller asks
 * rd_check_state.h rd__cs_carries first.  A verdict judged in the state now is
 * never replaced.  False: none was kept there */
bool rd__kept_carry(int check, uint64_t before);
void rd__kept_forget(void);

#define RD_KEPT_P(x) {&(x), sizeof(x)}
#define RD_CHECK_KEPT(ok, ...)                                                                     \
    rd__kept_take((const RdKeptPart[]){__VA_ARGS__},                                               \
                  (int)(sizeof((const RdKeptPart[]){__VA_ARGS__}) / sizeof(RdKeptPart)), (ok))

#endif
