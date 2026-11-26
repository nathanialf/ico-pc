/*
 * port/platform/exit_bus.h
 *
 * The AppImage's files unreadable while the game closes (Linux).
 *
 * A Steam Deck player's runs ended "CRASH: SIGBUS" during the exit, after
 * the saves were written: an instruction fetch from a page of the
 * AppImage's own libSDL3 that had never run (SDL_Quit's clipboard cancel),
 * inside the atexit chain.  Most likely (inference) the AppImage's mount
 * was ended from outside while the game was closing: Steam's Exit game
 * signalling the game's processes, the mount's helper among them.  Then any
 * page of the program or its libraries not yet read cannot be read any more.
 * The runtime the port ships ends its mount lazily (libfuse's
 * "fusermount -u -q -z" / "umount -l"): after a lazy detach the kernel
 * prints a mapped file's path relative to the detached mount, without
 * APPDIR in front, so the mappings are known by their addresses, noted at
 * the start while the mount is alive, never by the path a fault shows.
 *
 * The start (ico_exit_bus_start, main_host.c after ico_diag_init): only
 * inside an AppImage the port trusts for this (ico_exit_bus_trusted: host_fs
 * .h ico_appimage_file's checks, and APPIMAGE carries the AppImage's mark
 * "AI" 2 at byte 8, and APPDIR is the root of a FUSE mount), every readable
 * file mapping under APPDIR (the program and libSDL3: their code, read-only
 * data and data) goes into a table of at most EXIT_BUS_RANGES address
 * ranges, filled before the game runs and only read after:
 *
 *   ico_pc: start: the AppImage's files noted for the exit: 8 mappings,
 *     34.2 MB (the program and its libraries under /tmp/.mount_ico-pcAbCd);
 *     they are read in on a helper thread once the window is up
 *
 * A mapping made later (a library loaded after the start) is not in the
 * table: a fault there stays a crash.  An APPIMAGE the port does not trust
 * logs "...not noted for the exit: <why>"; outside an AppImage: no line.
 *
 * Once the window is up (ico_exit_bus_populate_begin) a helper thread makes
 * the table's ranges resident, madvise(MADV_POPULATE_READ) (Linux 5.14),
 * else MADV_WILLNEED (read ahead into the page cache; neither can fault),
 * and logs when it ends:
 *
 *   ico_pc: the AppImage's program files made resident on a helper thread
 *     after the window opened: 8 mappings, 34.2 MB in 41.3 ms
 *     (MADV_POPULATE_READ), so closing the game does not need to read them
 *     from the AppImage again
 *
 * Nothing waits for it; the exit does not depend on it.  Not a guarantee:
 * clean file pages can still be reclaimed under memory pressure.
 *
 * The end (the crash handler, diag_host.c): a SIGBUS with si_code
 * BUS_ADRERR after the quit was latched (ico_exit_quit_latch, the window's
 * pump) and after the window's close wrote last-run.txt's end "clean"
 * (which it does after the end-of-run steps that write the player's data:
 * the save states, the achievements, the audio, the packs; the summary's
 * lines and the pipeline cache come after it), at an address in the table,
 * is logged as one line
 *
 *   ico_pc: the end: the AppImage's files could not be read while the game
 *     was closing (most likely its mount was ended from outside; at
 *     libSDL3.so.0+0x1b02c0, address 0x7fbaa7bb02c0; the quit: a signal:
 *     SIGTERM from process 4242 (steam)); the saves, save states,
 *     achievements and settings were written before it, the graphics
 *     pipeline cache's update may be missing: not a crash, no crash report
 *
 * last-run.txt's end becomes LAST_RUN_END_UNREADABLE (last_run.h), which
 * the install's marks treat as a clean end; no crash report is written and
 * the process ends with status 0.  A second thread's fault meanwhile waits
 * for that end.  Any other SIGBUS, one before the quit or before the clean
 * end, or one outside the table, stays a crash exactly as before.
 *
 * The quit's kind (ico_exit_quit_latch): the window's pump says which quit
 * ended the run, once, in the words of what was seen:
 *
 *   ico_pc: exit: the quit came from a signal: SIGTERM from process 4242
 *     (steam)
 *
 * SDL turns SIGINT and SIGTERM into its quit event (SDL_quit.c, when the
 * handlers were the defaults).  ico_exit_quit_watch_signals (the window's
 * start) puts a handler in front of SDL's that notes the signal and its
 * sender and, on its first call, puts SDL's own handler back and calls it;
 * ico_exit_quit_unwatch_signals (before SDL_Quit) puts SDL's back if no
 * signal came, so SDL_Quit restores the defaults as it always did.  The
 * title's Quit to desktop is noted where its row calls the quit handler
 * (ico_exit_quit_note_menu, the window's wrapper of ui_host.c's).
 *
 * Linux outside Android only: on every other system each call here is a
 * no-op (no line, no handler, no thread) and the crash handler is not
 * touched; the pure parts below compile and are tested everywhere.
 */
#ifndef ICO_PLATFORM_EXIT_BUS_H
#define ICO_PLATFORM_EXIT_BUS_H

#include <stddef.h>
#include <stdint.h>

/* --- The quit's kind ---------------------------------------------------------------- */

enum {
    ICO_EXIT_QUIT_NONE,
    ICO_EXIT_QUIT_EVENT,       /* SDL's quit event, no signal, menu row or close before it */
    ICO_EXIT_QUIT_CLOSE,       /* the window's close request */
    ICO_EXIT_QUIT_SIGNAL,      /* SDL's quit event after a SIGINT or SIGTERM was noted */
    ICO_EXIT_QUIT_PROGRESS,    /* a close or quit while a progress screen ran */
    ICO_EXIT_QUIT_DEVICE_LOST, /* the graphics device was lost */
    ICO_EXIT_QUIT_MENU,        /* SDL's quit event after the title's Quit to desktop */
    ICO_EXIT_QUITS
};

/* The kind from the event the pump saw (EVENT, CLOSE, PROGRESS,
   DEVICE_LOST), the signal noted (0 none) and whether the title's Quit to
   desktop was noted: an EVENT after the menu row is MENU, else after a
   signal SIGNAL */
int ico_exit_quit_kind(int event, int sig, int menu);
/* The kind's words after "the quit came from " ("a signal: SIGTERM from
   process 4242 (steam)"; pid <= 0: no sender; comm NULL or "": no name);
   watched: the signals were watched when the quit came (an EVENT's words
   say whether a signal could have gone unseen) */
void ico_exit_quit_words(int kind, int sig, long pid, const char *comm, int watched, char *out,
                         size_t size);

/* The window's start / before SDL_Quit (above); no-ops off Linux */
void ico_exit_quit_watch_signals(void);
void ico_exit_quit_unwatch_signals(void);
/* The title's Quit to desktop asked to quit */
void ico_exit_quit_note_menu(void);
/* The pump decided to quit (event as for ico_exit_quit_kind): the exit has
   begun; the line, once */
void ico_exit_quit_latch(int event);
/* 1 once ico_exit_quit_latch ran (async-signal-safe) */
int ico_exit_quit_latched(void);

/* --- The table and the end's classifier (pure, async-signal-safe: no library call) ---- */

#define EXIT_BUS_RANGES 64
#define EXIT_BUS_FILE_MAX 48

/* One mapping noted at the start */
typedef struct ExitBusRange {
    uintptr_t lo, hi;             /* [lo, hi) */
    unsigned long long off;       /* the file's offset at lo */
    char file[EXIT_BUS_FILE_MAX]; /* the file's name (its last part) */
} ExitBusRange;

/* Where an address lies in the table */
typedef struct ExitBusWhere {
    int found;
    char file[EXIT_BUS_FILE_MAX];
    unsigned long long off; /* the address's offset in that file */
} ExitBusWhere;

enum {
    EXIT_BUS_CRASH,      /* a crash as ever */
    EXIT_BUS_UNREADABLE, /* the AppImage's files unreadable at the exit */
};

/* The table from a /proc/self/maps text (n bytes): every readable file
   mapping whose path is under dir or dir2 ("" or NULL none; "<dir>/..."),
   at most max into t; the count, *dropped (NULL allowed) those past max */
size_t exit_bus_table_build(const char *maps, size_t n, const char *dir, const char *dir2,
                            ExitBusRange *t, size_t max, size_t *dropped);
/* 1 when a range of t (n of them) holds addr, w filled; 0 else */
int exit_bus_table_find(const ExitBusRange *t, size_t n, uintptr_t addr, ExitBusWhere *w);
/* The verdict: busAdrErr (a SIGBUS with si_code BUS_ADRERR), exiting (the
   quit latched), the fault's address and the table: EXIT_BUS_UNREADABLE
   only when all hold and the table holds the address */
int exit_bus_classify(int busAdrErr, int exiting, uintptr_t addr, const ExitBusRange *t, size_t n,
                      ExitBusWhere *w);
/* The end's line, newline included ("ico_pc: the end: ..."), into out:
   its length (cut to fit, never past size - 1, NUL ended) */
size_t exit_bus_end_line(const ExitBusWhere *w, uintptr_t addr, const char *quit, char *out,
                         size_t size);
/* Why an AppImage is not trusted for this (NULL: trusted): mark, APPIMAGE
   carries "AI" 2 at byte 8; fuse, APPDIR is on a FUSE file system; root,
   APPDIR is that mount's root (its device differs from its parent's) */
const char *exit_bus_trust_why(int mark, int fuse, int root);

/* --- The run's (Linux; elsewhere nothing) ------------------------------------------------ */

/* What the helper made resident */
typedef struct ExitBusPopulate {
    unsigned maps;            /* the table's ranges handled */
    unsigned failed;          /* ... of them the call failed for */
    unsigned long long bytes; /* their bytes */
    int willneed;             /* 1: MADV_WILLNEED (no MADV_POPULATE_READ) */
    int error;                /* the first failure's errno, 0 none */
    double ms;                /* the time it took */
} ExitBusPopulate;

/* APPIMAGE and APPDIR trusted for this (above): 1, else 0 with *why */
int ico_exit_bus_trusted(const char *appimage, const char *appdir, const char **why);
/* Its two folder checks (Linux; elsewhere 0): dir is on a FUSE file system
   (statfs's f_type); dir is the root of its mount (its device differs from
   its parent's) */
int exit_bus_on_fuse(const char *dir);
int exit_bus_mount_root(const char *dir);
/* The table from this process's /proc/self/maps for dir (realpath'd) and
   dir2 (APPDIR as written; NULL none): the count, -1 when the maps could
   not be read (the start's, or a test's own folder); *bytes their size,
   *dropped those past EXIT_BUS_RANGES (each NULL allowed) */
int ico_exit_bus_note(const char *dir, const char *dir2, unsigned long long *bytes,
                      size_t *dropped);
/* The table's ranges made resident, on this thread */
int ico_exit_bus_populate(ExitBusPopulate *out);
/* The helper's line from a result, without "ico_pc: " */
void ico_exit_bus_populate_text(const ExitBusPopulate *p, char *out, size_t size);
/* The helper thread started (the window's start; nothing with an empty
   table), detached; its line when it ends */
void ico_exit_bus_populate_begin(void);
/* Tests: 1 with *out once the helper ended, waiting at most ms */
int ico_exit_bus_populate_wait(ExitBusPopulate *out, int ms);
/* The start's step (above) */
void ico_exit_bus_start(void);
/* The crash handler's question (async-signal-safe, no system call): 1
   when a fault of busAdrErr at addr is the AppImage's files unreadable at
   the exit, with the end's line in line; 0 else */
int ico_exit_bus_at_fault(int busAdrErr, uintptr_t addr, char *line, size_t size);
/* Tests only (no setting; Linux, elsewhere nothing): with the hold on, the
   thread that claimed the end (diag_host.c exit_unreadable_end) stops for
   500 ms after last-run's end is written and before its line, and
   ico_exit_bus__test_held turns 1, so a test's second thread faults in
   that window (a second fault after the end was written; its line must
   not change the claimant's).  The claimant calls ico_exit_bus__test_hold
   (async-signal-safe: nanosleep only). */
void ico_exit_bus__test_hold_set(int on);
/* Tests only: the start's table from a maps text for dir, as
   ico_exit_bus_note builds it from /proc/self/maps (Linux; elsewhere 0):
   the count. */
int ico_exit_bus__note_maps(const char *maps, size_t n, const char *dir);
int ico_exit_bus__test_held(void);
void ico_exit_bus__test_hold(void);

#endif /* ICO_PLATFORM_EXIT_BUS_H */
