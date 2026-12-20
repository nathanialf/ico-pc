/*
 * port/platform/end_watch.h
 *
 * The ends of a run that no other handler names (issue 243: on a
 * Chromebook with ChromeOS's GPU setting on, two starts ended inside SDL's
 * video start-up with no crash line, no exit line and no clean end).
 *
 * The crash handlers (diag_host.c) take the faults: SIGSEGV, SIGBUS,
 * SIGILL, SIGFPE, SIGTRAP and SIGABRT.  Every other signal whose default
 * ends the process did so without a word, and so did an exit() from a
 * library before the game's own end-of-run steps were registered.  This
 * file closes those holes on Linux and macOS (desktop builds; Android has
 * the system's exit records and tombstones, Windows its own handlers):
 *
 *  - end_watch_install: a handler for SIGTERM, SIGINT, SIGHUP, SIGQUIT,
 *    SIGPIPE, SIGSYS, SIGXCPU, SIGXFSZ, SIGUSR1, SIGVTALRM, SIGPROF and,
 *    on Linux, SIGSTKFLT and SIGPWR.  Not SIGALRM: the watchdog's and the
 *    GPU hang's box (diag_host.c) sets alarm(30) and relies on that
 *    signal's default action to end a process whose box does not return.
 *    It writes one line to
 *    the log ("ico_pc: the run ended: SIGPIPE (...), sent by the kernel"),
 *    hands the short words to the end callback (last-run.txt's end slot),
 *    then puts the signal's default back and raises it again: the process
 *    ends exactly as it would have, with the same status.  Async-signal-
 *    safe: write(), sigaction(), raise() and hand-built text only.  On the
 *    alternate signal stack when the thread has one.  SIGKILL and SIGSTOP
 *    cannot be caught: only the next start can name those (the run's
 *    last-run.txt says "running" and its seconds stop).
 *  - The first end stands: when last-run.txt's end is already written (the
 *    watchdog's, a GPU hang's, a crash's, a clean end) a later signal's
 *    words are not written over it; the log gets the signal's line and
 *    "ico_pc: last-run.txt keeps the end written before this one".  The
 *    next start then names the first cause, and start_guard.h does not
 *    count a watchdog or hang end as a start that ended by itself.
 *  - SDL's quit: SDL 3 puts its own handler on SIGINT and SIGTERM at its
 *    first events start-up only when the signal is at its default
 *    (SDL_quit.c SDL_EventSignal_Init), and the window then closes as for a
 *    quit (exit_bus.c watches that handler).  end_watch_sdl_before puts the
 *    two back to their default just before SDL's video start-up
 *    (video_start.c), end_watch_sdl_after puts ours back when SDL did not
 *    take them, so a SIGTERM before the window ends the run with a word and
 *    one after it closes the window as before.
 *  - An exit marker (on_exit on glibc, atexit elsewhere, and at_quick_exit
 *    where the C library has it): when the process ends through exit() and
 *    the game did not say it was its own end (end_watch_exit_known: main's
 *    return, the fatal box, the game's Exit), one line with the status
 *    (glibc) and the calling frames (backtrace, each described by the
 *    describe callback: module+offset and symbol) and the end words
 *    "exit(N) outside the game's own ends, from <first frame outside the C
 *    library>".  Registered first, so it runs after every end-of-run step
 *    (they are registered later and run first): the words override a
 *    "clean" a step wrote on the way out, and no other end (the first end
 *    stands, as for the signals).
 *
 * A library's own last words (Xlib's "X Error of failed request", "XIO:
 * fatal IO error", Mesa's and the Vulkan loader's) reach the log already:
 * stdout and stderr are the log file (host_config.c redirect_output:
 * glibc's and the BSD C library's freopen keep descriptor 2, so a raw
 * write(2, ...) lands there too), unbuffered.  The next start quotes the
 * previous log's last lines when that run ended without a word
 * (start_guard.h).
 */
#ifndef ICO_PLATFORM_END_WATCH_H
#define ICO_PLATFORM_END_WATCH_H

#include <stddef.h>
#include <stdint.h>

/* the end callback's words: at most this long, with the NUL */
#define END_WATCH_WORDS_MAX 192
/* a log line: at most this long, with the NUL */
#define END_WATCH_LINE_MAX 1024

/* Installs the handlers and the exit marker (once; later calls only change
   the log descriptor).  logFd: the log file, -1 for stderr.  endWords:
   called with the short words from the handler (fromExit 0; async-signal-
   safe there) and from the exit marker (fromExit 1); it returns 1 when it
   wrote them and 0 when an end written earlier stands
   (last_run_end_async_first); NULL none.  describe: an address in words for the
   exit marker's frames (not called from a signal handler); NULL prints the
   bare address.  A no-op on Windows and Android. */
void end_watch_install(int logFd, int (*endWords)(const char *words, int fromExit),
                       void (*describe)(uintptr_t addr, char *out, size_t size));
/* The game's own end is under way (why: a short phrase for nothing but a
   debugger; NULL is taken as "the game's end"): the exit marker stays
   silent from here. */
void end_watch_exit_known(const char *why);
/* 1 once end_watch_exit_known was called */
int end_watch_exit_is_known(void);
/* Before and after the first start-up of SDL's events (SDL's video
   start-up, video_start.c): see above.  No-ops where nothing is
   installed. */
void end_watch_sdl_before(void);
void end_watch_sdl_after(void);

/* --- The pure part (tested) --------------------------------------------- */

/* "SIGPIPE" for a signal, "signal N" for one not known */
const char *end_watch_signal_name(int sig);
/* what the signal usually means, in plain words ("a write to a pipe or
   socket whose other end is closed, such as the display server's
   connection") */
const char *end_watch_signal_meaning(int sig);
/* The words for an end by sig: "SIGTERM (a request to end the program),
   sent by process 1234 (user 1000)" / "..., sent by the kernel" /
   "..., raised by the game's own process".  code, pid, uid: siginfo's
   si_code (SI_USER 0, SI_KERNEL 0x80, SI_TKILL -6, ...: givenByUser
   1 when si_code says a process sent it), si_pid, si_uid; ownPid this
   process's.  Async-signal-safe: no library call.  Returns the length. */
size_t end_watch_signal_words(int sig, int givenByUser, long pid, long uid, long ownPid, char *out,
                              size_t size);
/* "exit(1) outside the game's own ends, from <where>" (status -1: "exit()"
   with no number; where NULL or "": no " from" part).  Returns the
   length. */
size_t end_watch_exit_words(int status, const char *where, char *out, size_t size);
/* Whether a described frame is the C library's or this file's own (the
   frames skipped to find the caller of exit()): its text names libc,
   libSystem or the exit marker. */
int end_watch_frame_is_runtime(const char *described);

#endif /* ICO_PLATFORM_END_WATCH_H */
