/* rd_check_record.h: a start-up self-test's verdict kept between starts
 * (docs/port/RENDER_PERF_4.md, "The five exact units on in a release").
 *
 * The slow self-tests of the units on in a release (rd_ckr_units: the VU
 * passes' lean and premultiplied entries, the shadow count, the volumes'
 * stencil entry, the reduction above 1x, the softening's composite, the flat
 * screen draws, the motion blur's four units, the screen draws above 1x, the
 * straight sprites, the reduction's float bodies, the menu's entries, the
 * last step without SCENE's dead depth, the early twins, the shadows over the
 * volumes' rectangles) run once per key, as the rate card measures once per
 * key (rd_ratecard.h): the verdict, passed or failed, is written to the
 * record file (ICO_CHECKS_FILE, checks.txt in the user folder, from the
 * platform: ratecard_env.c) under a key of everything the verdict
 * can depend on, and a later start with the same key takes it instead of
 * running the test:
 *   key  the device as the rate card names it (the adapter, the driver and
 *        its version, the graphics API: rd__rc_device; where the driver
 *        gives no version there, as on OpenGL and Direct3D 11, its own
 *        words beside: GL_VERSION, the driver version), the port's build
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
 * SCENE size within a run: both sizes kept), the newest first; the lines the
 * start used stay whatever sizes the run goes through after it.  A verdict
 * this run wrote is taken by the run itself even after a bad end before: a
 * size chosen again does not test again.  No setting.
 *
 * The file: one line a verdict, "<unit>\t<passed|failed>\t<date>\t<detail>\t<key>". */
#ifndef RD_CHECK_RECORD_H
#define RD_CHECK_RECORD_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { RD_CKR_RUN = 0, RD_CKR_PASSED, RD_CKR_FAILED };

#define RD_CKR_PER_UNIT 8 /* keys kept for one unit (sprite straight: four tests a blend form) */

/* The recorded units: each one's name (its state line's and the record's) and
 * its tests' words (A/B, sabotage and held runs: the record not taken while
 * one is set).  rd_ckr_units[i] for i below RD_CKR_UNITS. */
#define RD_CKR_WORDS_MAX 3

typedef struct RdCkrUnit {
    const char *name;
    const char *words[RD_CKR_WORDS_MAX + 1]; /* NULL ended */
} RdCkrUnit;

#define RD_CKR_UNITS 18
/* lines kept in all: every unit's, so no unit's push out another's (the ones
 * at the end were the start's own, once a run had changed its size often) */
#define RD_CKR_LINES (RD_CKR_UNITS * RD_CKR_PER_UNIT)
#define RD_CKR_TEXT 131072 /* the record file's bytes read (RD_CKR_LINES lines of a key each) */
extern const RdCkrUnit rd_ckr_units[RD_CKR_UNITS];
/* a recorded unit's words by its name (NULL: not a recorded unit) */
const char *const *rd_ckr_unit_words(const char *unit);

/* what a start takes from the record (pure): the verdict for unit under key
 * in text, and why it is not taken (rd_ckr_rerun's words: word, skip,
 * lossRow) into why: RD_CKR_PASSED or RD_CKR_FAILED (date and detail set) to
 * take it, RD_CKR_RUN to run the test (*recorded the verdict a line held,
 * RD_CKR_RUN where none: a verdict not taken is said) */
int rd_ckr_choose(const char *text, const char *unit, const char *key, const char *word,
                  const char *skip, long lossRow, int *recorded, char *date, size_t dateCap,
                  char *detail, size_t detailCap, char *why, size_t whyCap);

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

/* the same where some lines are held: held(line, its length) true for one
 * that stays whatever its unit's count (the lines this run's start used or
 * wrote: the next start asks for them again, and a run that went through
 * more sizes than RD_CKR_PER_UNIT would push them out).  The unit's other
 * lines make room, the oldest first; the new one always goes in. */
typedef bool (*RdCkrHeldFn)(const char *line, size_t len);
size_t rd_ckr_put_held(const char *text, const char *unit, bool pass, const char *date,
                       const char *detail, const char *key, char *out, size_t cap,
                       RdCkrHeldFn held);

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
 * the record is not taken for the tests' word or the loss ladder, there is
 * no file, or the device was lost by now, which is no verdict: logged) */
void rd__ckr_store(const char *unit, const char *const *wordNames, const char *inputs, bool pass,
                   const char *detail);
/* What the start did with the record, once (rd_start_checks.c, the first round's
 * end): the file and whether it was there, the verdicts taken, the units whose
 * test ran and why, a result that could not be written; then forgotten.  The
 * words apart (0 where no unit looked: the tests' tools) */
size_t rd__ckr_text(char *out, size_t cap);
void rd__ckr_line(void);
/* a display change's checks (rd_start_checks.c): from hold(true) the file is
 * read once and the verdicts stored are kept back, written together at
 * hold(false), one write the disk confirms for all.  A run that dies between
 * loses only that change's verdicts: they are checked again */
void rd__ckr_hold(bool on);
/* since the start (rd__ckr_forget): the lookups that took a verdict and the
 * ones whose test ran (rd_start_checks.c rd__checks_display_run) */
void rd__ckr_counts(uint32_t *took, uint32_t *ran);
/* a renderer made again (rd__checks_init): its start's lines are its own */
void rd__ckr_forget(void);
/* the version words the key holds, for the log ("?" when not given) */
const char *rd__ckr_version(void);
/* The units recorded after the first three, in one form: the record's
 * verdict for a recorded unit (rd_ckr_units' words) under inputs, its words
 * "passed on <date> under <version>, not rerun" (or "failed ...") into was;
 * RD_CKR_RUN to run the test (was empty) */
int rd__ckr_take(const char *unit, const char *inputs, char *was, size_t wasCap, char *detail,
                 size_t detailCap);
/* rd__ckr_take with the taken verdict's state line logged in the first three
 * units' form: "<unit>: on (self-test passed on <date> under <version>, not
 * rerun)" or "<unit>: off for the run (self-test failed on ...)" */
int rd__ckr_front(const char *unit, const char *inputs, char *was, size_t wasCap, char *detail,
                  size_t detailCap);
/* A change that did not ask for check again left its recorded units' verdicts in force: this run
 * takes them at the targets it has now too (in memory, not in the file; rd_check_kept.h
 * rd__kept_carry is the same for the others).  sameDigest: what the check stands under is what it
 * was, so a unit whose key does not hold the targets is found as it is.  A verdict judged at the
 * targets it has now (this run's, or a line of the file) is never replaced.  False: it has none,
 * or one that does not hold here */
bool rd__ckr_carry(int check, bool sameDigest);
/* a recorded unit's verdict written (rd__ckr_store with its words) */
void rd__ckr_keep(const char *unit, const char *inputs, bool pass, const char *detail);
/* the same under the checks' digest as it stood at the unit's own lookup (digest: what
 * rd__checks_digest returned then), for a verdict's detail changed by a later check in the
 * same run (the second-source guard's raised level, rd_flat_hw.h): written with the digest of
 * the moment it would lie under a key no later start looks up.  check: the unit's own; the
 * check that runs meanwhile has kept nothing by it */
void rd__ckr_keep_at(int check, const char *unit, const char *inputs, bool pass, const char *detail,
                     uint64_t digest);
/* the inputs most units' tests read, for their keys: SCENE's size in texels
 * and in GS pixels, DISPLAY's in texels, the blend's form ("SCENE 3042x1440
 * GS 816x448, DISPLAY 3040x1440, dual-source blend") */
void rd__ckr_targets(char *out, size_t cap);
/* the VU entries' tests' inputs: rd__ckr_targets' and the units before them their frame draws
 * through, which the checks' digest does not hold (their checks are bracketed, not the table's):
 * the VU pre-pass and its record, the zero-area cull, the discard-free twins, the fast pixel
 * build, the one-pass blend, the destination read's form, the native draw */
void rd__ckr_vu_inputs(char *out, size_t cap);

#endif
