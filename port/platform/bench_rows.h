/*
 * port/platform/bench_rows.h
 *
 * The rc bench's rows chosen by the host (docs/port/ANDROID_REMOTE.md,
 * bench-run ROWS; docs/port/ANDROID_DIAGNOSTICS_BENCH.md, "Rows chosen by
 * the host").  The run's cap (300 s) times about two frames of 70 rows on
 * the Pixel 4 XL; a run aimed at one piece names the rows it wants, and
 * every kept frame then times the baseline and those rows alone.
 *
 * ROWS is one word (no spaces): items joined by '+' or ','.  An item is a
 * family's name, every row of that family:
 *   effects  the motion blur, the softening, the aura, the fog and the crack
 *            fill, the reduction and the present, the pause menu (list 11)
 *   scene    list 0 and the scene's draw paths (the native draw, the
 *            one-pass blend, the alpha plan, the culler, the filter, the
 *            stamps, the barrier scopes, the sets' binds)
 *   shadows  list 3: the volumes, the count, the levels, the composites,
 *            DATE, the shadow box
 *   glow     the glow's chain, its lamps, mask and paste
 *   nodual   the scene without dual-source blending and its helpers
 *   floor    the floor's account of the picture (port/render/rd_floor.h),
 *            run only when ROWS names it (or a part of a floor row's name):
 *            never in a run without ROWS or under "all" (ico_bench_rows_offer):
 *            the frame with its layers left out one on another, the
 *            empty frame, list 0's forms, the loads and stores
 *   adreno   the tests of a tile-based GPU's mechanisms (port/render/
 *            rd_adreno_rows.h), run, as the floor's, only when ROWS names
 *            them: the motion blur's module, the constant form's blend,
 *            LRZ ended at list 0 and its control, the blended draws'
 *            Z write
 *   all      every row (as no ROWS)
 * or a part of a row's name: '_' stands for a space, matched without case
 * anywhere in the name ("motion_blur_off" takes "the motion blur off: no
 * swap, no draw (priced: the picture changes)").  The baseline is always
 * run.  Pure C (no SDL, no renderer): the remote's parser (remote_cmd.c),
 * the bench's loop (port/render/rd_bench_run.c) and bench_plan_test.
 */
#ifndef ICO_PLATFORM_BENCH_ROWS_H
#define ICO_PLATFORM_BENCH_ROWS_H

#include <stddef.h>

/* a row's families (port/render/rd_bench.c RdBenchVariant.fam), bits */
#define ICO_BENCH_FAM_EFFECTS 1u
#define ICO_BENCH_FAM_SCENE 2u
#define ICO_BENCH_FAM_SHADOWS 4u
#define ICO_BENCH_FAM_GLOW 8u
#define ICO_BENCH_FAM_NODUAL 16u
#define ICO_BENCH_FAM_FLOOR 32u
#define ICO_BENCH_FAM_ADRENO 64u
#define ICO_BENCH_FAM_VFETCH 128u /* port/render/rd_vfetch_rows.h: run only where named */
#define ICO_BENCH_FAM_ALL 255u

#define ICO_BENCH_ROWS_TEXT 160 /* ROWS's length at most, with its end */
#define ICO_BENCH_ROWS_WORDS 8  /* parts of names at most */
#define ICO_BENCH_ROWS_WORD 48  /* a part's length at most, with its end */

typedef struct IcoBenchRows {
    int any;                                              /* 0: every row (no ROWS, or "all") */
    unsigned fam;                                         /* families named (ICO_BENCH_FAM_*) */
    int nWords;                                           /* parts of names */
    char word[ICO_BENCH_ROWS_WORDS][ICO_BENCH_ROWS_WORD]; /* lower case, '_' made spaces */
    char text[ICO_BENCH_ROWS_TEXT];                       /* ROWS as given ("all" for none) */
} IcoBenchRows;

/* ROWS (NULL or "" every row) into *out: 0, or -1 with why (n bytes): an
   empty item, a part too long, too many parts, a character that is not a
   letter, a digit, '_', '-', '\'', '(', ')', ':' or '.' */
int ico_bench_rows_parse(const char *rows, IcoBenchRows *out, char *why, size_t n);
/* whether a row of that name and families is run under sel (NULL: every
   row); the baseline (name "baseline") always */
int ico_bench_rows_match(const IcoBenchRows *sel, const char *name, unsigned fam);
/* whether a row of that name and families is run under sel: as
   ico_bench_rows_match, but a row of the floor's family alone
   (ICO_BENCH_FAM_FLOOR), the adreno family alone (ICO_BENCH_FAM_ADRENO) or the
   vertex fetch family alone (ICO_BENCH_FAM_VFETCH)
   only where sel chooses rows and takes it, so a run without ROWS (or
   "all") keeps its length */
int ico_bench_rows_offer(const IcoBenchRows *sel, const char *name, unsigned fam);
/* "effects, glow, rows named like \"motion blur off\"" for the lines; "every row" for none */
const char *ico_bench_rows_words(const IcoBenchRows *sel, char *buf, size_t n);
/* the families' names, "effects+scene" ("none" for 0) */
const char *ico_bench_fam_words(unsigned fam, char *buf, size_t n);

#endif /* ICO_PLATFORM_BENCH_ROWS_H */
