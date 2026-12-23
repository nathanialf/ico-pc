/*
 * port/platform/diag_ends.h
 *
 * The start-up activity file's counts of ends in a row ("-ends.txt" beside
 * it): the starts that ended without a word while preparing the graphics, by
 * kind, those that lost the graphics device, and the loss ladder's row
 * (docs/port/PLATFORM_DIAGNOSTICS.md).  diag_host.c's own part, in a file of
 * its own; nothing else includes this.
 */
#ifndef ICO_PLATFORM_DIAG_ENDS_H
#define ICO_PLATFORM_DIAG_ENDS_H

#define ACT_END_KINDS 3
/* the counts file's slots: the kinds (ICO_DIAG_END_*), then the mark of a
   start that ran with robust access on for a loss
   (ico_diag_startup_end_persist), which the next start's diag_loss_count_prev
   reads and clears, then the lost starts in a row of the desktop's loss
   order (its relaunched runs, which count nothing in the loss slot: the
   loss ladder's count there, diag_loss_count_prev) */
#define ACT_END_ROBUST_ONCE 3
#define ACT_END_LOSS_CHAIN 4
/* the loss ladder's row: the starts in a row that lost the device, each
   one, fresh or a restart of the desktop's loss order (diag_loss_count_prev);
   the loss slot is the robust step's count, which a start that ran robust
   without a loss keeps */
#define ACT_END_LOSS_ROW 5
#define ACT_END_SLOTS 6

/* the file's path ("" none), and what ico_diag_startup_activity_begin read of
   the previous run before the counts: whether it was in the background */
extern char diag_ends_path[1024 + 16];
extern int diag_prev_background;
/* this run built a pipeline or batch of the VU vertex pre-pass or the
   record path (startup_retry_note_has_vu_pre; its note while recording):
   its clean end clears the count of ends inside one (diag_ends_clean) */
extern int diag_saw_vu_pre;
/* the count the previous run's end reached, by kind (0: that kind's end was
   not counted), and the lost starts in a row before this one */
extern unsigned int diag_end_n[ACT_END_KINDS];
extern unsigned int diag_loss_row;

int diag_note_is_pipelines(const char *note);
/* The starts in a row that ended inside the first draw of one pipeline
   (ICO_FIRST_DRAW_PAIR's name in prev), counted in a file beside the
   activity file (path, for this version): from the third the name goes to
   the backend as ICO_GL_FIRST_DRAW_SKIP, which leaves that first draw out
   (gl_warm.c), for as long as the version lasts.  Another pipeline is
   progress and begins the count again; so does a start that ended elsewhere */
#define DIAG_FIRST_DRAW_MAX 3
void diag_first_draw_count_prev(const char *path, const char *version, const char *prev);
void diag_ends_clear_kind(int kind);
void diag_ends_set_slot(int slot, unsigned int v);
void diag_ends_count_prev(const char *prev, int relaunched);
void diag_ends_clean(void);
void diag_loss_count_prev(int prev_loss, int relaunched);

#endif /* ICO_PLATFORM_DIAG_ENDS_H */
