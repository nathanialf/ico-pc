/* rd_check_record.h: a start-up self-test's verdict kept between starts
 * (docs/port/RENDER_PERF_4.md, "The five exact units on in a release").
 *
 * The slow self-tests of the units on in a release (the VU passes' early
 * twins, the last step without SCENE's dead depth, the shadows over the
 * volumes' rectangles) run once per key, as the rate card measures once per
 * key (rd_ratecard.h): the verdict, passed or failed, is written to the
 * record file (ICO_CHECKS_FILE, logs/checks.txt beside the rate card's,
 * from the platform: ratecard_env.c) under a key of everything the verdict
 * can depend on, and a later start with the same key takes it instead of
 * running the test:
 *   key  the device as the rate card names it (the adapter, the driver and
 *        its version, the graphics API: rd__rc_device), the port's build
 *        (ICO_RATECARD_VERSION: the version and its commit), the unit's own
 *        inputs (SCENE's size, the blend's form, the units its frame draws
 *        through) and the start-up checks' results before it this run
 *        (rd__checks_digest).
 * A recorded failure is kept too: the unit off, not tried again until the
 * key changes.  The record is not read, and the test runs, where:
 *   - the unit's tests' word is set (ICO_RD_TAIL_DEPTH and the rest: A/B,
 *     sabotage and held runs test the unit itself; nothing is written);
 *   - the run before ended badly or lost the device (ICO_RATECARD_SKIP, the
 *     platform's words for it, or ICO_LOSS_ROW above 0): the verdict is
 *     written again;
 *   - there is no record file (the tests' tools without ICO_CHECKS_FILE).
 * Up to RD_CKR_PER_UNIT keys a unit (the last step's test runs again at a new
 * SCENE size within a run: both sizes kept), the newest first.  No setting.
 *
 * The file: one line a verdict, "<unit>\t<passed|failed>\t<date>\t<detail>\t<key>". */
#ifndef RD_CHECK_RECORD_H
#define RD_CHECK_RECORD_H

#include <stdbool.h>
#include <stddef.h>

enum { RD_CKR_RUN = 0, RD_CKR_PASSED, RD_CKR_FAILED };

#define RD_CKR_PER_UNIT 4 /* keys kept for one unit */
#define RD_CKR_LINES 32   /* lines kept in all */

/* the key: "<device> | <version> | <inputs>" ("?" for a part not given); the
 * count written, as snprintf */
size_t rd_ckr_key(char *out, size_t cap, const char *device, const char *version,
                  const char *inputs);

/* the record's verdict for unit under key (pure): RD_CKR_PASSED or
 * RD_CKR_FAILED with its date and detail, else RD_CKR_RUN (no file, no line
 * of this unit and key, a line this program does not read) */
int rd_ckr_decide(const char *text, const char *unit, const char *key, char *date, size_t dateCap,
                  char *detail, size_t detailCap);

/* the file's text with unit's verdict under key put first (pure): its own
 * line for that key replaced, the unit's lines past RD_CKR_PER_UNIT and any
 * past RD_CKR_LINES dropped, the other lines kept in order; the count
 * written */
size_t rd_ckr_put(const char *text, const char *unit, bool pass, const char *date,
                  const char *detail, const char *key, char *out, size_t cap);

/* why the record is not taken (pure): word the unit's tests' word ("NAME=value"
 * when set, else NULL), skip the platform's words for a bad end before
 * (ICO_RATECARD_SKIP, NULL or empty: none), lossRow ICO_LOSS_ROW; NULL when
 * the record is taken.  Its words fill out. */
const char *rd_ckr_rerun(const char *word, const char *skip, long lossRow, char *out, size_t cap);

/* The renderer's side.  The unit's verdict from the record: RD_CKR_PASSED or
 * RD_CKR_FAILED (date and detail set) to take it, RD_CKR_RUN to run the test
 * (logged when a recorded verdict for this key is not taken, and why).
 * wordName the unit's tests' words (one or two, NULL ended), inputs the
 * unit's part of the key. */
int rd__ckr_lookup(const char *unit, const char *const *wordNames, const char *inputs, char *date,
                   size_t dateCap, char *detail, size_t detailCap);
/* The verdict of a test that ran, written under the same key (nothing where
 * the record is not taken for the tests' word or the loss ladder, or there
 * is no file) */
void rd__ckr_store(const char *unit, const char *const *wordNames, const char *inputs, bool pass,
                   const char *detail);
/* the version words the key holds, for the log ("?" when not given) */
const char *rd__ckr_version(void);

#endif
