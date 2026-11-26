/*
 * port/platform/test/exit_bus_test.c: the AppImage's files unreadable
 * while the game closes (exit_bus.c, last_run.c's end, diag_host.c's crash
 * handler).
 *   classify  the table built from a maps text (readable file mappings under
 *             the folder; outside it, a folder whose name only starts the
 *             same, anonymous, unreadable; the second folder; the cap and
 *             its count), the lookup by address and the verdict: in the
 *             table after the quit is the AppImage's files; outside it,
 *             before the quit, or not a BUS_ADRERR is a crash; a maps text
 *             taken after a lazy detach (the paths without the folder) finds
 *             nothing by path while the table of the start still holds the
 *             address; the end's line word for word and cut short
 *   trust     the AppImage's mark, FUSE and the mount's root: each missing
 *             refuses with its words; a file without the mark, and one with
 *             it in a folder that is no FUSE mount's root, refused with
 *             FUSE's words; each folder check alone: a plain folder neither,
 *             /proc a mount's root and not FUSE
 *   quit      the quit's kinds and words (the menu row, a signal, an event
 *             with the signals watched or not)
 *   marks     the new end parsed back from its slot; the install's marks
 *             class it as a clean end and a crash as a crash, in their
 *             words (a mark is a record, never a gate)
 * Linux outside Android, further:
 *   signals   the handler in front of a stand-in for SDL's
 *   populate  a file mapped from a folder noted (one range, its bytes), one
 *             outside it not; the helper thread's result; the line
 *   at_fault  the handler's lookup by the start's table (the Deck's maps)
 *             after the quit, with this process's maps holding nothing there
 *   children  a child maps a file of a folder noted at its start, latches a
 *             quit, writes the clean end as the window's close does, cuts
 *             the file and reads its page from an atexit handler: status 0,
 *             the end's line, the quit's line, no CRASH, last-run's own end,
 *             no report zip; the next start's lines; after a SIGTERM the
 *             quit's words name it; the folder a tmpfs detached lazily
 *             (umount -l) before the fault, in a user namespace where the
 *             system allows one (else reported skipped); two threads
 *             faulting at once, six runs: always status 0 and one end line;
 *             a second thread's fault while the claimant holds after
 *             last-run's end (held): status 0, one line, the claimant's
 *             address;
 *             and as crashes exactly as before: no quit latched, the file
 *             outside the folder, no clean end, a SIGSEGV after the quit
 * argv[1]: a folder the test may write in (the build folder).
 */
#if defined(__linux__) && !defined(__ANDROID__)
#define _GNU_SOURCE 1
#define EXIT_BUS_TEST_LINUX 1
/* the C library's <sched.h> (unshare), not port/platform's (sched.h says why) */
#define ICO_WANT_LIBC_SCHED 1
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ahead_mark.h"
#include "exit_bus.h"
#include "last_run.h"
#include "onepass_mark.h"
#include "vu_zero_mark.h"

#ifdef EXIT_BUS_TEST_LINUX
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "diag_host.h"
#include "host_fs.h"
#include "report.h"
#endif

static int fails;

#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                 \
            fails++;                                                                               \
        }                                                                                          \
    } while (0)

/* --- classify ------------------------------------------------------------------------- */

static const char kMaps[] =
    "00400000-00407000 r--p 00000000 00:3f 12 /tmp/.mount_ico-pcAbCd/usr/bin/ico_pc\n" /* test-paths: ok (a maps fixture's text) */
    "00407000-00a5f000 r-xp 00007000 00:3f 12 /tmp/.mount_ico-pcAbCd/usr/bin/ico_pc\n" /* test-paths: ok (a maps fixture's text) */
    "02069000-020da000 rw-p 01c69000 00:3f 12 /tmp/.mount_ico-pcAbCd/usr/bin/ico_pc\n" /* test-paths: ok (a maps fixture's text) */
    "020da000-03590000 rw-p 00000000 00:00 0 \n"
    "3f2a0000-3f2c0000 r-xp 00000000 00:3f 99 /tmp/.mount_ico-pcAbCdX/usr/bin/other.so\n" /* test-paths: ok (a maps fixture's text) */
    "7fbaa7a00000-7fbaa7a35000 r--p 00000000 00:3f 13 /tmp/.mount_ico-pcAbCd/usr/bin/libSDL3.so.0\n" /* test-paths: ok (a maps fixture's text) */
    "7fbaa7a35000-7fbaa7ccd000 r-xp 00035000 00:3f 13 "
    "/tmp/.mount_ico-pcAbCd/usr/bin/libSDL3.so.0\n" /* test-paths: ok (a maps fixture's text) */
    "7fbab0000000-7fbab0200000 r-xp 00028000 103:02 4242 /usr/lib/libc.so.6\n"
    "7ffd10000000-7ffd10021000 rw-p 00000000 00:00 0                          [stack]\n"
    "7ffd10100000-7ffd10102000 r-xp 00000000 00:00 0                          [vdso]";

/* the same process after the mount's lazy detach: the kernel prints the
   paths relative to the detached mount (the review's tmpfs and umount -l) */
static const char kMapsDetached[] =
    "00400000-00407000 r--p 00000000 00:3f 12 /usr/bin/ico_pc\n"
    "00407000-00a5f000 r-xp 00007000 00:3f 12 /usr/bin/ico_pc\n"
    "02069000-020da000 rw-p 01c69000 00:3f 12 /usr/bin/ico_pc\n"
    "7fbaa7a00000-7fbaa7a35000 r--p 00000000 00:3f 13 /usr/bin/libSDL3.so.0\n"
    "7fbaa7a35000-7fbaa7ccd000 r-xp 00035000 00:3f 13 /usr/bin/libSDL3.so.0\n"
    "7fbab0000000-7fbab0200000 r-xp 00028000 103:02 4242 /usr/lib/libc.so.6\n";

static void classify_cases(void)
{
    static const char dir[] = "/tmp/.mount_ico-pcAbCd"; /* test-paths: ok (a maps fixture's text) */
    static const char dirSlash[] = "/tmp/.mount_ico-pcAbCd/"; /* test-paths: ok (the fixture's) */
    static const char dirShort[] = "/tmp/.mount_ico-pc";      /* test-paths: ok (the fixture's) */
    static ExitBusRange t[EXIT_BUS_RANGES];
    ExitBusWhere w;
    char line[640];
    size_t n, dropped = 99;
    const size_t len = sizeof kMaps - 1;

    /* the five readable mappings under the folder, in order */
    n = exit_bus_table_build(kMaps, len, dir, NULL, t, EXIT_BUS_RANGES, &dropped);
    CHECK(n == 5 && dropped == 0);
    CHECK(t[0].lo == 0x400000u && t[0].hi == 0x407000u && strcmp(t[0].file, "ico_pc") == 0);
    CHECK(t[4].lo == (uintptr_t)0x7fbaa7a35000ull && t[4].off == 0x35000u &&
          strcmp(t[4].file, "libSDL3.so.0") == 0);
    /* libSDL3's clipboard cancel, the Deck's fault: file offset 0x1b02c0 */
    CHECK(exit_bus_classify(1, 1, (uintptr_t)0x7fbaa7bb02c0ull, t, n, &w) == EXIT_BUS_UNREADABLE);
    CHECK(w.found && strcmp(w.file, "libSDL3.so.0") == 0 && w.off == 0x1b02c0ull);
    /* ico_pc's own code and data */
    CHECK(exit_bus_classify(1, 1, (uintptr_t)0x407010u, t, n, &w) == EXIT_BUS_UNREADABLE &&
          strcmp(w.file, "ico_pc") == 0 && w.off == 0x7010u);
    CHECK(exit_bus_classify(1, 1, (uintptr_t)0x0206a000u, t, n, &w) == EXIT_BUS_UNREADABLE &&
          w.off == 0x1c6a000ull);
    /* the C library, a folder whose name only starts the same, anonymous
       memory, the stack, the vdso, no mapping: not in the table */
    CHECK(exit_bus_classify(1, 1, (uintptr_t)0x7fbab0000100ull, t, n, &w) == EXIT_BUS_CRASH &&
          !w.found);
    CHECK(exit_bus_classify(1, 1, (uintptr_t)0x3f2a0010u, t, n, &w) == EXIT_BUS_CRASH);
    CHECK(exit_bus_classify(1, 1, (uintptr_t)0x020db000u, t, n, &w) == EXIT_BUS_CRASH);
    CHECK(exit_bus_classify(1, 1, (uintptr_t)0x7ffd10000100ull, t, n, &w) == EXIT_BUS_CRASH);
    CHECK(exit_bus_classify(1, 1, (uintptr_t)0x7ffd10100100ull, t, n, &w) == EXIT_BUS_CRASH);
    CHECK(exit_bus_classify(1, 1, (uintptr_t)0x1000u, t, n, &w) == EXIT_BUS_CRASH);
    /* the end of a range is outside it */
    CHECK(exit_bus_classify(1, 1, (uintptr_t)0x407000u - 1u, t, n, &w) == EXIT_BUS_UNREADABLE &&
          strcmp(w.file, "ico_pc") == 0 && w.off == 0x6fffu);
    CHECK(exit_bus_classify(1, 1, (uintptr_t)0x020da000u, t, n, &w) == EXIT_BUS_CRASH);
    /* before the quit, or not a SIGBUS with BUS_ADRERR: a crash */
    CHECK(exit_bus_classify(1, 0, (uintptr_t)0x7fbaa7bb02c0ull, t, n, &w) == EXIT_BUS_CRASH &&
          w.found);
    CHECK(exit_bus_classify(0, 1, (uintptr_t)0x7fbaa7bb02c0ull, t, n, &w) == EXIT_BUS_CRASH);
    CHECK(exit_bus_classify(1, 1, (uintptr_t)0x7fbaa7bb02c0ull, NULL, 0, &w) == EXIT_BUS_CRASH);

    /* the folders: none; the second one (APPDIR as written); a trailing
       '/'; one that only starts the same */
    CHECK(exit_bus_table_build(kMaps, len, "", NULL, t, EXIT_BUS_RANGES, NULL) == 0);
    CHECK(exit_bus_table_build(kMaps, len, "/run/elsewhere", dir, t, EXIT_BUS_RANGES, NULL) == 5);
    CHECK(exit_bus_table_build(kMaps, len, dirSlash, NULL, t, EXIT_BUS_RANGES, NULL) == 5);
    CHECK(exit_bus_table_build(kMaps, len, dirShort, NULL, t, EXIT_BUS_RANGES, NULL) == 0);
    CHECK(exit_bus_table_build(NULL, 0, dir, NULL, t, EXIT_BUS_RANGES, NULL) == 0);
    /* the cap: the rest counted, not noted */
    CHECK(exit_bus_table_build(kMaps, len, dir, NULL, t, 2, &dropped) == 2 && dropped == 3);

    /* the lazy detach: a table read from the maps at the fault (the old
       rule) holds nothing, so the Deck's fault would be a crash; the
       table of the start is the only one the handler reads
       (ico_exit_bus_at_fault), and the detach child below runs that
       lookup after a real detach where the system allows it */
    n = exit_bus_table_build(kMapsDetached, sizeof kMapsDetached - 1, dir, NULL, t, EXIT_BUS_RANGES,
                             NULL);
    CHECK(n == 0);
    CHECK(exit_bus_classify(1, 1, (uintptr_t)0x7fbaa7bb02c0ull, t, n, &w) == EXIT_BUS_CRASH);
    n = exit_bus_table_build(kMaps, len, dir, NULL, t, EXIT_BUS_RANGES, NULL);
    CHECK(exit_bus_classify(1, 1, (uintptr_t)0x7fbaa7bb02c0ull, t, n, &w) == EXIT_BUS_UNREADABLE);

    /* the end's line */
    n = exit_bus_end_line(&w, (uintptr_t)0x7fbaa7bb02c0ull,
                          "a signal: SIGTERM from process 4242 (steam)", line, sizeof line);
    CHECK(n == strlen(line));
    CHECK(strcmp(line, "ico_pc: the end: the AppImage's files could not be read while the game "
                       "was closing (most likely its mount was ended from outside; at "
                       "libSDL3.so.0+0x1b02c0, address 0x7fbaa7bb02c0; the quit: a signal: "
                       "SIGTERM from process 4242 (steam)); the saves, save states, achievements "
                       "and settings were written before it, the graphics pipeline cache's "
                       "update may be missing: not a crash, no crash report\n") == 0);
    n = exit_bus_end_line(&w, (uintptr_t)0x7fbaa7bb02c0ull, NULL, line, sizeof line);
    CHECK(strstr(line, "address 0x7fbaa7bb02c0); the saves, save states") != NULL);
    /* cut short: the newline kept, NUL ended */
    n = exit_bus_end_line(&w, (uintptr_t)0x7fbaa7bb02c0ull, NULL, line, 40);
    CHECK(n == 39 && line[38] == '\n' && line[39] == '\0' &&
          strncmp(line, "ico_pc: the end: the AppImage's files", 37) == 0);
    CHECK(exit_bus_end_line(&w, 0, NULL, line, 1) == 0 && line[0] == '\0');
}

static void trust_cases(void)
{
    CHECK(exit_bus_trust_why(1, 1, 1) == NULL);
    CHECK(strcmp(exit_bus_trust_why(0, 1, 1),
                 "APPIMAGE is not an AppImage file (no \"AI\" 2 mark at byte 8)") == 0);
    CHECK(strcmp(exit_bus_trust_why(1, 0, 1),
                 "APPDIR is not on a FUSE mount (an extracted AppImage: no mount to end)") == 0);
    CHECK(strcmp(exit_bus_trust_why(1, 1, 0), "APPDIR is not the root of its mount") == 0);
    CHECK(exit_bus_trust_why(0, 0, 0) == exit_bus_trust_why(0, 1, 1));
}

static void quit_cases(void)
{
    char words[224];
    CHECK(ico_exit_quit_kind(ICO_EXIT_QUIT_EVENT, 0, 0) == ICO_EXIT_QUIT_EVENT);
    CHECK(ico_exit_quit_kind(ICO_EXIT_QUIT_EVENT, 15, 0) == ICO_EXIT_QUIT_SIGNAL);
    CHECK(ico_exit_quit_kind(ICO_EXIT_QUIT_EVENT, 0, 1) == ICO_EXIT_QUIT_MENU);
    CHECK(ico_exit_quit_kind(ICO_EXIT_QUIT_EVENT, 15, 1) == ICO_EXIT_QUIT_MENU);
    CHECK(ico_exit_quit_kind(ICO_EXIT_QUIT_CLOSE, 15, 1) == ICO_EXIT_QUIT_CLOSE);
    CHECK(ico_exit_quit_kind(ICO_EXIT_QUIT_PROGRESS, 0, 0) == ICO_EXIT_QUIT_PROGRESS);
    CHECK(ico_exit_quit_kind(ICO_EXIT_QUIT_DEVICE_LOST, 2, 0) == ICO_EXIT_QUIT_DEVICE_LOST);
    CHECK(ico_exit_quit_kind(ICO_EXIT_QUIT_NONE, 0, 0) == ICO_EXIT_QUIT_NONE);
    CHECK(ico_exit_quit_kind(99, 0, 0) == ICO_EXIT_QUIT_NONE);
    ico_exit_quit_words(ICO_EXIT_QUIT_EVENT, 0, 0, NULL, 1, words, sizeof words);
    CHECK(strcmp(words, "SDL's quit event, with no window close, no Quit to desktop and no SIGINT "
                        "or SIGTERM noted before it") == 0);
    ico_exit_quit_words(ICO_EXIT_QUIT_EVENT, 0, 0, NULL, 0, words, sizeof words);
    CHECK(strcmp(words, "SDL's quit event, with no window close and no Quit to desktop noted "
                        "before it (SIGINT and SIGTERM were not watched then, so either may have "
                        "sent it)") == 0);
    ico_exit_quit_words(ICO_EXIT_QUIT_MENU, 0, 0, NULL, 0, words, sizeof words);
    CHECK(strcmp(words, "the title's Quit to desktop") == 0);
    ico_exit_quit_words(ICO_EXIT_QUIT_CLOSE, 0, 0, NULL, 1, words, sizeof words);
    CHECK(strcmp(words, "the window's close (its close button, or the desktop or Steam closing "
                        "the window)") == 0);
    ico_exit_quit_words(ICO_EXIT_QUIT_PROGRESS, 0, 0, NULL, 1, words, sizeof words);
    CHECK(strcmp(words, "a close or quit while a progress screen was up") == 0);
    ico_exit_quit_words(ICO_EXIT_QUIT_DEVICE_LOST, 0, 0, NULL, 1, words, sizeof words);
    CHECK(strcmp(words, "the graphics device lost") == 0);
#ifdef EXIT_BUS_TEST_LINUX
    ico_exit_quit_words(ICO_EXIT_QUIT_SIGNAL, SIGTERM, 4242, "steam", 1, words, sizeof words);
    CHECK(strcmp(words, "a signal: SIGTERM from process 4242 (steam)") == 0);
    ico_exit_quit_words(ICO_EXIT_QUIT_SIGNAL, SIGINT, 77, "", 1, words, sizeof words);
    CHECK(strcmp(words, "a signal: SIGINT from process 77 (its name not readable)") == 0);
    ico_exit_quit_words(ICO_EXIT_QUIT_SIGNAL, SIGTERM, 0, NULL, 1, words, sizeof words);
    CHECK(strcmp(words, "a signal: SIGTERM (no sender named)") == 0);
#endif
}

/* --- marks ---------------------------------------------------------------------------- */

static void mark_cases(void)
{
    char slot[256], file[LAST_RUN_BYTES], out[192], line[768];
    const char *values[LAST_RUN_SLOTS] = {0};
    static LastRunFacts f;
    int block = 1, kind;

    /* the slot fits the words whole, and they parse back as their kind */
    CHECK(strlen("end: " LAST_RUN_END_UNREADABLE_WORDS) + LAST_RUN_TAIL <=
          last_run_slot_width(LAST_RUN_END));
    last_run_slot_build(LAST_RUN_END, LAST_RUN_END_UNREADABLE_WORDS, slot);
    slot[last_run_slot_width(LAST_RUN_END)] = '\0';
    CHECK(strstr(slot, "end: " LAST_RUN_END_UNREADABLE_WORDS " ") == slot);
    values[LAST_RUN_HEADER] = LAST_RUN_FORMAT;
    values[LAST_RUN_END] = LAST_RUN_END_UNREADABLE_WORDS;
    last_run_text(values, file);
    CHECK(last_run_parse(file, sizeof file, &f) == LAST_RUN_SLOTS && f.found);
    CHECK(f.end == LAST_RUN_END_UNREADABLE && f.endSignal == -1);
    CHECK(strcmp(f.value[LAST_RUN_END], LAST_RUN_END_UNREADABLE_WORDS) == 0);
    CHECK(last_run_previous_line(&f, LAST_RUN_END, line, sizeof line) &&
          strcmp(line, "the previous run: end: " LAST_RUN_END_UNREADABLE_WORDS) == 0);
    /* "clean" and "crash" keep their kinds beside it */
    values[LAST_RUN_END] = "clean";
    last_run_text(values, file);
    CHECK(last_run_parse(file, sizeof file, &f) > 0 && f.end == LAST_RUN_END_CLEAN);
    values[LAST_RUN_END] = "crash (signal 7)";
    last_run_text(values, file);
    CHECK(last_run_parse(file, sizeof file, &f) > 0 && f.end == LAST_RUN_END_CRASH &&
          f.endSignal == 7);

    /* the zero-area cull's table, and every mark that classes ends by it */
    kind = vu_zero_mark_end_kind(LAST_RUN_END_UNREADABLE, LAST_RUN_END_UNREADABLE_WORDS, -1, 0);
    CHECK(kind == VU_ZERO_END_CLEAN);
    CHECK(!vu_zero_mark_blocks(VU_ZERO_STAGE_TRYING, kind));
    CHECK(!vu_zero_mark_blocks(VU_ZERO_STAGE_COUNTING, kind));
    CHECK(!vu_zero_mark_blocks(VU_ZERO_STAGE_ON, kind));
    kind = vu_zero_mark_end_kind(LAST_RUN_END_CRASH, "crash (signal 7)", -1, 0);
    CHECK(kind == VU_ZERO_END_CRASH && vu_zero_mark_blocks(VU_ZERO_STAGE_ON, kind));
    onepass_mark_decide("on v0.11.17", VU_ZERO_END_CLEAN, "closed normally", "v0.11.17", out,
                        sizeof out, line, sizeof line, &block);
    /* a mark is a record, never a gate (v0.11.17): the end's class is in
       its words, and neither end blocks */
    CHECK(block == 0 &&
          strstr(line, "was on when it ended (closed normally) (v0.11.17): " VU_ZERO_MARK_RECORD) !=
              NULL);
    onepass_mark_decide("on v0.11.17", VU_ZERO_END_CRASH, "a crash", "v0.11.17", out, sizeof out,
                        line, sizeof line, &block);
    CHECK(block == 0 && out[0] == '\0' &&
          strstr(line, "was on when it ended (a crash) (v0.11.17): " VU_ZERO_MARK_RECORD) != NULL);
    CHECK(!ahead_mark_bad_end(LAST_RUN_END_UNREADABLE, -1));
    CHECK(ahead_mark_bad_end(LAST_RUN_END_CRASH, -1));
}

#ifdef EXIT_BUS_TEST_LINUX

/* --- signals -------------------------------------------------------------------------- */

static volatile sig_atomic_t s_standIn;

/* SDL_HandleSIG's stand-in: a plain handler */
static void stand_in(int sig)
{
    s_standIn = sig;
}

static int handler_is(int sig, void (*fn)(int))
{
    struct sigaction cur;
    return sigaction(sig, NULL, &cur) == 0 && (cur.sa_flags & SA_SIGINFO) == 0 &&
           cur.sa_handler == fn;
}

static void signal_cases(void)
{
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = stand_in;
    sigemptyset(&sa.sa_mask);
    CHECK(sigaction(SIGTERM, &sa, NULL) == 0);
    /* SIGINT at the default: left alone */
    signal(SIGINT, SIG_DFL);
    ico_exit_quit_watch_signals();
    CHECK(!handler_is(SIGTERM, stand_in));
    CHECK(handler_is(SIGINT, SIG_DFL));
    /* without a signal: the stand-in back */
    ico_exit_quit_unwatch_signals();
    CHECK(handler_is(SIGTERM, stand_in));
    CHECK(handler_is(SIGINT, SIG_DFL));
    signal(SIGTERM, SIG_DFL);
}

/* --- populate ------------------------------------------------------------------------- */

static int write_file(const char *path, size_t bytes)
{
    FILE *f = fopen(path, "wb");
    if (f == NULL) {
        return -1;
    }
    for (size_t i = 0; i < bytes; i++) {
        fputc((int)(i * 7u & 0xffu), f);
    }
    return fclose(f);
}

static void *map_file(const char *path, size_t bytes)
{
    const int fd = open(path, O_RDONLY | O_CLOEXEC);
    void *p;
    if (fd < 0) {
        return NULL;
    }
    p = mmap(NULL, bytes, PROT_READ, MAP_PRIVATE, fd, 0);
    close(fd);
    return p == MAP_FAILED ? NULL : p;
}

static void populate_cases(const char *base)
{
    char dir[600], in[700], out[700], text[512];
    const size_t page = (size_t)sysconf(_SC_PAGESIZE);
    const size_t bytes = 3 * page + 100;
    unsigned long long noted = 0;
    size_t dropped = 9;
    ExitBusPopulate p;
    void *a, *b;

    snprintf(dir, sizeof dir, "%s/exit_bus_populate_%d", base, (int)getpid());
    mkdir(dir, 0755);
    snprintf(in, sizeof in, "%s/libpopulate.so", dir);
    snprintf(out, sizeof out, "%s/exit_bus_populate_%d_outside.so", base, (int)getpid());
    CHECK(write_file(in, bytes) == 0 && write_file(out, bytes) == 0);
    a = map_file(in, bytes);
    b = map_file(out, bytes);
    CHECK(a != NULL && b != NULL);
    /* the one mapping under the folder, page-rounded */
    CHECK(ico_exit_bus_note(dir, NULL, &noted, &dropped) == 1 && noted == 4ull * page &&
          dropped == 0);
    CHECK(ico_exit_bus_populate(&p) == 0);
    CHECK(p.maps == 1 && p.bytes == 4ull * page && p.failed == 0 && p.error == 0);
    CHECK(p.ms >= 0.0);
    ico_exit_bus_populate_text(&p, text, sizeof text);
    CHECK(strstr(text, "the AppImage's program files made resident on a helper thread after the "
                       "window opened: 1 mapping, ") == text);
    CHECK(strstr(text, " MB in ") != NULL &&
          strstr(text, ", so closing the game does not need to read them from the AppImage "
                       "again") != NULL);
    CHECK(strstr(text, p.willneed ? "(MADV_WILLNEED, read ahead into the page cache: no "
                                    "MADV_POPULATE_READ)"
                                  : "(MADV_POPULATE_READ)") != NULL);
    /* the helper thread: the same result when it ends */
    ico_exit_bus_populate_begin();
    memset(&p, 0, sizeof p);
    CHECK(ico_exit_bus_populate_wait(&p, 10000) == 1 && p.maps == 1 && p.bytes == 4ull * page);
    /* the line's failure part */
    p.failed = 1;
    p.error = 14;
    ico_exit_bus_populate_text(&p, text, sizeof text);
    CHECK(strstr(text, "; 1 of them not (error 14), so closing") != NULL);
    /* a folder nothing is mapped from: an empty table */
    CHECK(ico_exit_bus_note("/nonexistent-exit-bus-folder", NULL, &noted, NULL) == 0 && noted == 0);
    CHECK(ico_exit_bus_populate(&p) == 0 && p.maps == 0 && p.bytes == 0);
    /* the trust: no mark; the mark in a folder that is no FUSE mount's root */
    {
        static const unsigned char kHead[16] = {0x7f, 'E', 'L', 'F', 2, 1, 1, 0, 'A', 'I', 2};
        const char *why = NULL;
        FILE *f;
        CHECK(!ico_exit_bus_trusted(out, dir, &why) && why != NULL &&
              strstr(why, "no \"AI\" 2 mark") != NULL);
        f = fopen(in, "wb");
        if (f != NULL) {
            fwrite(kHead, 1, sizeof kHead, f);
            fclose(f);
        }
        why = NULL;
        /* the mark, then FUSE: this folder is not on FUSE, so FUSE's words
           (the root check after it would refuse it too) */
        CHECK(!ico_exit_bus_trusted(in, dir, &why) && why != NULL &&
              strcmp(why, "APPDIR is not on a FUSE mount (an extracted AppImage: no mount to "
                          "end)") == 0);
        /* each folder check on its own: a plain folder is neither on FUSE
           nor a mount's root; /proc is a mount's root and not FUSE */
        CHECK(!exit_bus_on_fuse(dir) && !exit_bus_mount_root(dir));
        CHECK(exit_bus_mount_root("/proc") && !exit_bus_on_fuse("/proc"));
        CHECK(!exit_bus_mount_root(NULL) && !exit_bus_on_fuse(NULL));
        CHECK(!exit_bus_mount_root("/nonexistent-exit-bus-folder"));
        why = NULL;
        CHECK(!ico_exit_bus_trusted("/nonexistent-exit-bus-file", dir, &why) && why != NULL);
    }
    if (a != NULL) {
        munmap(a, bytes);
    }
    if (b != NULL) {
        munmap(b, bytes);
    }
    remove(in);
    remove(out);
    rmdir(dir);
}

/* The handler's own lookup (ico_exit_bus_at_fault) after the mount went:
   the start's table (the Deck's maps, noted as ico_exit_bus_note notes
   them) still names the Deck's address once the quit is latched, though
   this process's maps hold nothing there now, so the handler reads no maps
   at the fault (a lookup by the maps of the fault's time, the old rule,
   finds nothing: classify_cases).  The table and the latch stay for this
   process; the children run in their own. */
static void at_fault_after_detach(void)
{
    static const char dir[] = "/tmp/.mount_ico-pcAbCd"; /* test-paths: ok (a maps fixture's text) */
    char line[640];
    CHECK(ico_exit_bus__note_maps(kMaps, sizeof kMaps - 1, dir) == 5);
    CHECK(!ico_exit_bus_at_fault(1, (uintptr_t)0x7fbaa7bb02c0ull, line, sizeof line));
    ico_exit_quit_latch(ICO_EXIT_QUIT_EVENT);
    CHECK(ico_exit_bus_at_fault(1, (uintptr_t)0x7fbaa7bb02c0ull, line, sizeof line) &&
          strstr(line, "at libSDL3.so.0+0x1b02c0, address 0x7fbaa7bb02c0") != NULL);
    CHECK(!ico_exit_bus_at_fault(0, (uintptr_t)0x7fbaa7bb02c0ull, line, sizeof line));
    CHECK(!ico_exit_bus_at_fault(1, (uintptr_t)0x7fbab0000100ull, line, sizeof line));
}

/* --- children ------------------------------------------------------------------------- */

static volatile const unsigned char *s_page;

/* the fault from the exit chain, as SDL_Quit's in the Deck's runs */
static void touch_page(void)
{
    (void)*s_page;
}

/* a null page's address the compiler cannot see through */
static volatile uintptr_t s_null = 8;

static void segv_at_exit(void)
{
    *(volatile int *)s_null = 1;
}

/* two threads at the page at once (twothreads) */
static volatile int s_go;

static void *touch_thread(void *arg)
{
    (void)arg;
    while (!s_go) {}
    (void)*s_page;
    return NULL;
}

static void touch_two(void)
{
    pthread_t th;
    if (pthread_create(&th, NULL, touch_thread, NULL) != 0) {
        return;
    }
    s_go = 1;
    (void)*s_page;
}

static int write_text(const char *path, const char *text)
{
    const int fd = open(path, O_WRONLY | O_CLOEXEC);
    const size_t n = strlen(text);
    int ok;
    if (fd < 0) {
        return -1;
    }
    ok = write(fd, text, n) == (ssize_t)n;
    close(fd);
    return ok ? 0 : -1;
}

/* a user and mount namespace of its own with a tmpfs on appdir: 0, or
   -1 where the system allows none (no root needed where it does) */
static int own_tmpfs(const char *appdir)
{
    char map[64];
    const unsigned uid = (unsigned)getuid(), gid = (unsigned)getgid();
    if (unshare(CLONE_NEWUSER | CLONE_NEWNS) != 0) {
        return -1;
    }
    (void)write_text("/proc/self/setgroups", "deny");
    snprintf(map, sizeof map, "0 %u 1", uid);
    if (write_text("/proc/self/uid_map", map) != 0) {
        return -1;
    }
    snprintf(map, sizeof map, "0 %u 1", gid);
    if (write_text("/proc/self/gid_map", map) != 0) {
        return -1;
    }
    (void)mount(NULL, "/", NULL, MS_REC | MS_PRIVATE, NULL);
    mkdir(appdir, 0755);
    return mount("none", appdir, "tmpfs", 0, "size=1m") == 0 ? 0 : -1;
}

/* the maps line of the mapping at p into out ("" none) */
static void maps_line_of(const void *p, char *out, size_t size)
{
    char line[1200];
    FILE *f = fopen("/proc/self/maps", "r");
    out[0] = '\0';
    while (f != NULL && fgets(line, sizeof line, f) != NULL) {
        unsigned long lo, hi;
        if (sscanf(line, "%lx-%lx", &lo, &hi) == 2 && (uintptr_t)p >= lo && (uintptr_t)p < hi) {
            line[strcspn(line, "\n")] = '\0';
            snprintf(out, size, "%s", line);
        }
    }
    if (f != NULL) {
        fclose(f);
    }
}

/* a second fault after the claimant wrote last-run's end (held): the
   claimant holds there (ico_exit_bus__test_hold), and only then does the
   other thread fault, at another address of the page */
static void *touch_late(void *arg)
{
    (void)arg;
    while (!ico_exit_bus__test_held()) {}
    (void)*(s_page + 0x40);
    return NULL;
}

static void touch_held(void)
{
    pthread_t th;
    ico_exit_bus__test_hold_set(1);
    if (pthread_create(&th, NULL, touch_late, NULL) != 0) {
        return;
    }
    (void)*s_page;
}

/* mode: unreadable (the title's Quit to desktop), signal (a SIGTERM first),
   detach (the folder a tmpfs detached lazily), twothreads, held (a second
   fault while the claimant holds after last-run's end), early (no
   quit), outside (the file outside the folder), noclean (no clean end),
   segv (a SIGSEGV after the quit), next (the next start's lines) */
static int child(const char *mode, const char *dir)
{
    char log[700], act[700], appdir[700], file[800];
    const size_t page = (size_t)sysconf(_SC_PAGESIZE);
    const int outside = strcmp(mode, "outside") == 0;
    const int detach = strcmp(mode, "detach") == 0;
    unsigned char *m;
    int fd;

    snprintf(log, sizeof log, "%s/ico-pc.log", dir);
    snprintf(act, sizeof act, "%s/startup-activity.txt", dir);
    snprintf(appdir, sizeof appdir, "%s/appdir", dir);
    if (detach && own_tmpfs(appdir) != 0) {
        printf("exit_bus: the lazy detach child skipped: no user namespace with a tmpfs here "
               "(%s)\n",
               strerror(errno));
        return 77;
    }
    ico_diag_init(log);
    ico_report_set_paths(dir, NULL, dir, NULL);
    ico_diag_set_version("v0.11.17");
    ico_diag_log("test: child %s", mode);
    (void)ico_diag_startup_activity_begin(act, 0);
    if (strcmp(mode, "next") == 0) {
        return 0;
    }
    mkdir(appdir, 0755);
    snprintf(file, sizeof file, "%s/%s", outside ? dir : appdir, "libexit_bus_fake.so");
    if (write_file(file, 4 * page) != 0 || (m = map_file(file, 4 * page)) == NULL ||
        (fd = open(file, O_RDWR | O_CLOEXEC)) < 0) {
        ico_diag_log("test: no file mapped");
        return 9;
    }
    /* the start: the folder's mappings noted while it is mounted */
    ico_diag_log("test: noted %d", ico_exit_bus_note(appdir, NULL, NULL, NULL));
    if (strcmp(mode, "signal") == 0) {
        struct sigaction sa;
        memset(&sa, 0, sizeof sa);
        sa.sa_handler = stand_in;
        sigemptyset(&sa.sa_mask);
        sigaction(SIGTERM, &sa, NULL);
        ico_exit_quit_watch_signals();
        raise(SIGTERM);
        /* noted and handed on; SDL's (the stand-in) back in place */
        ico_diag_log("test: the stand-in ran %d, back in place %d", (int)s_standIn,
                     handler_is(SIGTERM, stand_in));
    }
    if (strcmp(mode, "unreadable") == 0) {
        ico_exit_quit_note_menu();
    }
    if (strcmp(mode, "early") != 0) {
        ico_exit_quit_latch(ICO_EXIT_QUIT_EVENT);
    }
    if (strcmp(mode, "noclean") != 0) {
        /* the window's close: the clean end, after the end steps that save */
        ico_diag_startup_activity_exit();
    }
    if (detach) {
        char line[1200];
        /* the runtime's way: a lazy unmount, the file still mapped */
        if (umount2(appdir, MNT_DETACH) != 0) {
            ico_diag_log("test: not detached (%s)", strerror(errno));
            return 9;
        }
        maps_line_of(m, line, sizeof line);
        ico_diag_log("test: maps after the detach: %s", line);
    }
    /* the mount gone: the file's pages cannot be read any more */
    if (ftruncate(fd, 0) != 0) {
        ico_diag_log("test: not cut");
        return 9;
    }
    s_page = m + page + 0x10;
    atexit(strcmp(mode, "segv") == 0         ? segv_at_exit
           : strcmp(mode, "twothreads") == 0 ? touch_two
           : strcmp(mode, "held") == 0       ? touch_held
                                             : touch_page);
    exit(0);
}

static int run(const char *self, const char *mode, const char *dir)
{
    pid_t pid;
    int st;
    pid = fork();
    if (pid == 0) {
        execl(self, self, "--child", mode, dir, (char *)NULL);
        _exit(99);
    }
    if (pid < 0 || waitpid(pid, &st, 0) != pid) {
        return -1;
    }
    return WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st);
}

static char *read_all(const char *path)
{
    static char buf[1 << 20];
    FILE *f = fopen(path, "rb");
    size_t n = 0;
    buf[0] = '\0';
    if (f != NULL) {
        n = fread(buf, 1, sizeof buf - 1, f);
        fclose(f);
    }
    buf[n] = '\0';
    return buf;
}

static int has_report(const char *dir)
{
    DIR *d = opendir(dir);
    struct dirent *e;
    int found = 0;
    if (d == NULL) {
        return 0;
    }
    while ((e = readdir(d)) != NULL) {
        if (strncmp(e->d_name, "report-", 7) == 0) {
            found = 1;
        }
    }
    closedir(d);
    return found;
}

static int last_end(const char *dir, LastRunFacts *f)
{
    char path[700];
    const char *s;
    snprintf(path, sizeof path, "%s/last-run.txt", dir);
    s = read_all(path);
    return last_run_parse(s, strlen(s), f) > 0 && f->found ? f->end : -1;
}

/* a clean folder for one child */
static void fresh(const char *base, const char *mode, char *dir, size_t size)
{
    snprintf(dir, size, "%s/exit_bus_child_%d_%s", base, (int)getpid(), mode);
    (void)ico_remove_tree(dir);
    mkdir(dir, 0755);
}

/* a child's folder removed when its case passed (kept to read otherwise) */
static void done(const char *dir, int failsBefore)
{
    if (fails == failsBefore) {
        (void)ico_remove_tree(dir);
    }
}

/* the child's log */
static const char *log_of(const char *dir)
{
    char path[720];
    snprintf(path, sizeof path, "%s/ico-pc.log", dir);
    return read_all(path);
}

/* the next start in the same folder, the one-pass blend's mark on */
static const char *next_start(const char *self, const char *dir)
{
    char path[700];
    FILE *f;
    snprintf(path, sizeof path, "%s/onepass-mark.txt", dir);
    f = fopen(path, "wb");
    if (f != NULL) {
        fputs("on v0.11.17\n", f);
        fclose(f);
    }
    snprintf(path, sizeof path, "%s/ico-pc.log", dir);
    remove(path);
    CHECK(run(self, "next", dir) == 0);
    return read_all(path);
}

static void child_cases(const char *self, const char *base)
{
    static LastRunFacts f;
    char dir[700];
    const char *s;
    static const char kQuit[] = "ico_pc: exit: the quit came from the title's Quit to desktop\n";

    int before = fails;

    /* the Deck's case: not a crash */
    fresh(base, "unreadable", dir, sizeof dir);
    CHECK(run(self, "unreadable", dir) == 0);
    s = log_of(dir);
    CHECK(strstr(s, kQuit) != NULL);
    CHECK(strstr(s, "ico_pc: the end: the AppImage's files could not be read while the game was "
                    "closing (most likely its mount was ended from outside; at "
                    "libexit_bus_fake.so+0x") != NULL);
    {
        char want[64];
        snprintf(want, sizeof want, "libexit_bus_fake.so+0x%lx, address 0x",
                 (unsigned long)(sysconf(_SC_PAGESIZE) + 0x10));
        CHECK(strstr(s, want) != NULL);
    }
    CHECK(strstr(s, "test: noted 1\n") != NULL);
    CHECK(strstr(s, "; the quit: the title's Quit to desktop); the saves, save states, "
                    "achievements and settings were written before it, the graphics pipeline "
                    "cache's update may be missing: not a crash, no crash report\n") != NULL);
    CHECK(strstr(s, kQuit) < strstr(s, "ico_pc: the end: "));
    CHECK(strstr(s, "CRASH:") == NULL && strstr(s, "ico_pc: report:") == NULL);
    CHECK(last_end(dir, &f) == LAST_RUN_END_UNREADABLE);
    CHECK(strcmp(f.value[LAST_RUN_END], LAST_RUN_END_UNREADABLE_WORDS) == 0);
    CHECK(!has_report(dir));
    s = next_start(self, dir);
    CHECK(strstr(s, "ico_pc: the previous run: end: " LAST_RUN_END_UNREADABLE_WORDS "\n") != NULL);
    CHECK(strstr(s, "ico_pc: the previous run: one-pass blend: was on when it ended (closed "
                    "normally) (v0.11.17): " VU_ZERO_MARK_RECORD) != NULL);

    done(dir, before);

    /* after a SIGTERM: the quit's words name it and its sender */
    before = fails;
    fresh(base, "signal", dir, sizeof dir);
    CHECK(run(self, "signal", dir) == 0);
    s = log_of(dir);
    CHECK(strstr(s, "test: the stand-in ran 15, back in place 1\n") != NULL);
    CHECK(strstr(s, "ico_pc: exit: the quit came from a signal: SIGTERM from process ") != NULL);
    CHECK(strstr(s, " (exit_bus_test)\n") != NULL);
    CHECK(strstr(s, "; the quit: a signal: SIGTERM from process ") != NULL);
    CHECK(strstr(s, "CRASH:") == NULL);
    CHECK(last_end(dir, &f) == LAST_RUN_END_UNREADABLE && !has_report(dir));
    done(dir, before);

    /* the folder detached lazily before the fault, as the runtime ends
       its mount: the maps no longer show the folder, the start's table
       still holds the address */
    before = fails;
    fresh(base, "detach", dir, sizeof dir);
    {
        const int r = run(self, "detach", dir);
        if (r == 77) {
            printf("exit_bus: the lazy detach child skipped (no user namespace): the table's "
                   "lookup after a detach is covered by the maps fixture only\n");
        } else {
            char app[760];
            snprintf(app, sizeof app, "%s/appdir/", dir);
            CHECK(r == 0);
            s = log_of(dir);
            CHECK(strstr(s, "test: maps after the detach: ") != NULL &&
                  strstr(s, "libexit_bus_fake.so") != NULL);
            CHECK(strstr(strstr(s, "test: maps after the detach: "), app) == NULL);
            CHECK(strstr(s, "ico_pc: the end: the AppImage's files could not be read") != NULL);
            CHECK(strstr(s, "CRASH:") == NULL && !has_report(dir));
            CHECK(last_end(dir, &f) == LAST_RUN_END_UNREADABLE);
            if (r != 0) {
                printf("  the detach child: status %d\n", r);
            }
        }
    }
    done(dir, before);

    /* two threads at the page at once: always the one end, status 0 */
    for (int k = 0; k < 6; k++) {
        const char *first;
        before = fails;
        fresh(base, "twothreads", dir, sizeof dir);
        const int r = run(self, "twothreads", dir);
        CHECK(r == 0);
        s = log_of(dir);
        first = strstr(s, "ico_pc: the end: ");
        CHECK(first != NULL && strstr(first + 1, "ico_pc: the end: ") == NULL);
        CHECK(strstr(s, "CRASH:") == NULL && !has_report(dir));
        CHECK(last_end(dir, &f) == LAST_RUN_END_UNREADABLE);
        if (r != 0) {
            printf("  the two threads' child, run %d: status %d\n", k, r);
        }
        done(dir, before);
    }

    /* a second thread's fault after the claimant wrote last-run's end
       (that end no longer clean for it): it waits for the claimant
       (crash_handler's wait) rather than ending the run with status 3 and
       no line, and its own classify does not change the claimant's line
       (built in the claimant's own buffer): status 0, one end, the
       claimant's address (page + 0x10), not the other's (page + 0x50) */
    {
        char mine[64], other[64];
        const char *first;
        const unsigned long pg = (unsigned long)sysconf(_SC_PAGESIZE);
        before = fails;
        fresh(base, "held", dir, sizeof dir);
        const int r = run(self, "held", dir);
        CHECK(r == 0);
        s = log_of(dir);
        first = strstr(s, "ico_pc: the end: ");
        CHECK(first != NULL && strstr(first + 1, "ico_pc: the end: ") == NULL);
        snprintf(mine, sizeof mine, "libexit_bus_fake.so+0x%lx, address 0x", pg + 0x10);
        snprintf(other, sizeof other, "libexit_bus_fake.so+0x%lx, address 0x", pg + 0x50);
        CHECK(first != NULL && strstr(first, mine) != NULL && strstr(s, other) == NULL);
        CHECK(strstr(s, "CRASH:") == NULL && !has_report(dir));
        CHECK(last_end(dir, &f) == LAST_RUN_END_UNREADABLE);
        if (r != 0) {
            printf("  the held child: status %d\n", r);
        }
        done(dir, before);
    }

    /* each of these stays a crash exactly as before */
    static const char *const kCrash[] = {"early", "outside", "noclean", "segv"};
    for (size_t i = 0; i < sizeof kCrash / sizeof kCrash[0]; i++) {
        const int segv = strcmp(kCrash[i], "segv") == 0;
        before = fails;
        fresh(base, kCrash[i], dir, sizeof dir);
        const int r = run(self, kCrash[i], dir);
        CHECK(r == 3);
        s = log_of(dir);
        CHECK(strstr(s, segv ? "ico_pc: CRASH: SIGSEGV" : "ico_pc: CRASH: SIGBUS (0x7)") != NULL);
        CHECK(strstr(s, "ico_pc: the end: ") == NULL);
        CHECK(strstr(s, "ico_pc: report: report-") != NULL);
        CHECK(has_report(dir));
        CHECK(last_end(dir, &f) == LAST_RUN_END_CRASH && f.endSignal == (segv ? 11 : 7));
        if (strcmp(kCrash[i], "early") == 0) {
            CHECK(strstr(s, "ico_pc: exit: the quit came from") == NULL);
            s = next_start(self, dir);
            CHECK(strstr(s, "ico_pc: the previous run: end: crash (signal 7)") != NULL);
            CHECK(strstr(s, "ico_pc: the previous run: one-pass blend: was on when it ended (a "
                            "crash) (v0.11.17): " VU_ZERO_MARK_RECORD) != NULL);
        }
        if (r != 3) {
            printf("  the %s child: status %d\n", kCrash[i], r);
        }
        done(dir, before);
    }
}

#endif

int main(int argc, char **argv)
{
#ifdef EXIT_BUS_TEST_LINUX
    if (argc == 4 && strcmp(argv[1], "--child") == 0) {
        return child(argv[2], argv[3]);
    }
#endif
    classify_cases();
    trust_cases();
    quit_cases();
    mark_cases();
#ifdef EXIT_BUS_TEST_LINUX
    {
        const char *base = argc > 1 ? argv[1] : ".";
        signal_cases();
        populate_cases(base);
        at_fault_after_detach();
        child_cases(argv[0], base);
    }
#else
    (void)argc;
    (void)argv;
    printf("exit_bus: the signal, populate and child cases are Linux's only\n");
#endif
    if (fails != 0) {
        printf("exit_bus: %d failure(s)\n", fails);
        return 1;
    }
    printf("exit_bus: ok\n");
    return 0;
}
