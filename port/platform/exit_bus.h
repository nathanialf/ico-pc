/*
 * port/platform/exit_bus.h
 *
 * The AppImage's files unreadable while the game closes (Linux).
 *
 * A Steam Deck player's runs ended "CRASH: SIGBUS" during the exit, after
 * everything was saved: an instruction fetch from a page of the AppImage's
 * own libSDL3 that had never run (SDL_Quit's clipboard cancel), inside the
 * atexit chain.  Most likely (inference) the AppImage's mount was ended
 * from outside while the game was closing: Steam's Exit game signalling the
 * game's processes, the mount's helper among them.  Then any page of the
 * program or its libraries not yet read cannot be read any more.
 *
 * Two parts:
 *
 * The start (ico_exit_bus_start, main_host.c after ico_diag_init): inside
 * a validated AppImage (host_fs.h ico_appimage_file), every readable file
 * mapping under APPDIR (the program and libSDL3: their code, read-only data
 * and data) is made resident, madvise(MADV_POPULATE_READ) where the kernel
 * has it (Linux 5.14), else one byte read a page, so the close does not
 * have to read them from the mount.  Logged with the count, the bytes and
 * the time:
 *
 *   ico_pc: start: the AppImage's program files made resident: 8 mappings,
 *     34.2 MB in 41.3 ms (MADV_POPULATE_READ), so closing the game does not
 *     need to read them from the AppImage again
 *
 * Not a guarantee: clean file pages can still be reclaimed under memory
 * pressure.  Nothing outside an AppImage (no line); an APPIMAGE that is not
 * trusted logs "...not made resident: <why>".
 *
 * The end (the crash handler, diag_host.c): a SIGBUS with si_code
 * BUS_ADRERR after the quit was latched (ico_exit_quit_latch, the window's
 * pump) and after the window's close wrote last-run.txt's clean end (which
 * it does after every end-of-run step that saves: the save states, the
 * achievements, the audio, the packs, the summary), at an address inside a
 * file mapping under APPDIR, is logged as one line
 *
 *   ico_pc: the end: the AppImage's files could not be read while the game
 *     was closing (most likely its mount was ended from outside; at
 *     libSDL3.so.0+0x1b02c0, address 0x7fbaa7bb02c0; the quit: a signal:
 *     SIGTERM from process 4242 (steam)); everything was saved before it:
 *     not a crash, no crash report
 *
 * last-run.txt's end becomes LAST_RUN_END_UNREADABLE (last_run.h), which
 * the install's marks treat as a clean end; no crash report is written and
 * the process ends with status 0.  Any other SIGBUS, a SIGBUS before the
 * quit or before the clean end, or one outside APPDIR's mappings, stays a
 * crash exactly as before.
 *
 * The quit's kind (ico_exit_quit_latch): the window's pump says which quit
 * ended the run, once:
 *
 *   ico_pc: exit: the quit came from a signal: SIGTERM from process 4242
 *     (steam)
 *
 * SDL turns SIGINT and SIGTERM into its quit event (SDL_quit.c, when the
 * handlers were the defaults).  ico_exit_quit_watch_signals (after
 * SDL_Init) puts a handler in front of SDL's that notes the signal and its
 * sender and, on its first call, puts SDL's own handler back and calls it;
 * ico_exit_quit_unwatch_signals (before SDL_Quit) puts SDL's back if no
 * signal came, so SDL_Quit restores the defaults as it always did.
 *
 * Linux outside Android only: on every other system each call here is a
 * no-op (no line, no handler) and the crash handler is not touched; the
 * pure parts below compile and are tested everywhere.
 */
#ifndef ICO_PLATFORM_EXIT_BUS_H
#define ICO_PLATFORM_EXIT_BUS_H

#include <stddef.h>
#include <stdint.h>

/* --- The quit's kind ---------------------------------------------------------------- */

enum {
    ICO_EXIT_QUIT_NONE,
    ICO_EXIT_QUIT_EVENT,       /* SDL's quit event, no signal and no close before it */
    ICO_EXIT_QUIT_CLOSE,       /* the window's close request */
    ICO_EXIT_QUIT_SIGNAL,      /* SDL's quit event after a SIGINT or SIGTERM */
    ICO_EXIT_QUIT_PROGRESS,    /* a close or quit while a progress screen ran */
    ICO_EXIT_QUIT_DEVICE_LOST, /* the graphics device was lost */
    ICO_EXIT_QUITS
};

/* The kind from the event the pump saw (EVENT, CLOSE, PROGRESS,
   DEVICE_LOST) and whether a SIGINT or SIGTERM was seen (sig 0: none): an
   EVENT after a signal is SIGNAL */
int ico_exit_quit_kind(int event, int sig);
/* The kind's words after "the quit came from " ("a signal: SIGTERM from
   process 4242 (steam)"; pid <= 0: no sender; comm NULL or "": no name) */
void ico_exit_quit_words(int kind, int sig, long pid, const char *comm, char *out, size_t size);

/* After SDL_Init / before SDL_Quit (above); no-ops off Linux */
void ico_exit_quit_watch_signals(void);
void ico_exit_quit_unwatch_signals(void);
/* The pump decided to quit (event as for ico_exit_quit_kind): the exit has
   begun; the line, once */
void ico_exit_quit_latch(int event);
/* 1 once ico_exit_quit_latch ran (async-signal-safe) */
int ico_exit_quit_latched(void);

/* --- The end's classifier (pure, async-signal-safe: no library call) ------------------ */

/* Where an address lies, from /proc/self/maps */
typedef struct ExitBusWhere {
    int found;              /* a mapping holds the address */
    int inDir;              /* ... and it is of a file under the folder */
    char file[128];         /* the file's name (its last part), "" none */
    unsigned long long off; /* the address's offset in that file */
} ExitBusWhere;

enum {
    EXIT_BUS_CRASH,      /* a crash as ever */
    EXIT_BUS_UNREADABLE, /* the AppImage's files unreadable at the exit */
};

/* One line of /proc/self/maps (n bytes, no newline needed): 1 when its range
   holds addr, with w filled (inDir: its path is under dir or dir2, each
   "" or NULL for none, as "<dir>/..."); 0 else (w untouched) */
int exit_bus_maps_line(const char *line, size_t n, uintptr_t addr, const char *dir,
                       const char *dir2, ExitBusWhere *w);
/* The verdict: busAdrErr (a SIGBUS with si_code BUS_ADRERR), exiting (the
   quit latched), the fault's address, the maps text (n bytes) and the
   folders: EXIT_BUS_UNREADABLE only when all hold and the address is in a
   file mapping under a folder; w says where (found 0 when no line holds
   it) */
int exit_bus_classify(int busAdrErr, int exiting, uintptr_t addr, const char *maps, size_t n,
                      const char *dir, const char *dir2, ExitBusWhere *w);
/* The end's line, newline included ("ico_pc: the end: ..."), into out:
   its length (cut to fit, never past size - 1, NUL ended) */
size_t exit_bus_end_line(const ExitBusWhere *w, uintptr_t addr, const char *quit, char *out,
                         size_t size);

/* --- The run's (Linux; elsewhere nothing) ------------------------------------------------ */

/* What the start made resident */
typedef struct ExitBusPopulate {
    unsigned maps;            /* the mappings handled */
    unsigned failed;          /* ... of them not made resident (the call failed) */
    unsigned long long bytes; /* their bytes */
    int touched;              /* 1: a byte read a page (no MADV_POPULATE_READ) */
    int error;                /* the first failure's errno, 0 none */
    double ms;                /* the time it took */
} ExitBusPopulate;

/* The folder whose file mappings count (realpath'd; "" or NULL none) and
   the same as written in APPDIR when that differs: the start's, or a
   test's own folder */
void ico_exit_bus_set_dir(const char *dir, const char *dir2);
/* Every readable file mapping of this process under dir made resident
   (above): 0, or -1 when /proc/self/maps could not be read or not on Linux */
int ico_exit_bus_populate(const char *dir, ExitBusPopulate *out);
/* The start's line from a result, without "ico_pc: " */
void ico_exit_bus_populate_text(const ExitBusPopulate *p, char *out, size_t size);
/* The start's step (above) */
void ico_exit_bus_start(void);
/* The crash handler's question (async-signal-safe: open, read, close):
   1 when a fault of busAdrErr at addr is the AppImage's files unreadable at
   the exit, with the end's line in line; 0 else */
int ico_exit_bus_at_fault(int busAdrErr, uintptr_t addr, char *line, size_t size);

#endif /* ICO_PLATFORM_EXIT_BUS_H */
