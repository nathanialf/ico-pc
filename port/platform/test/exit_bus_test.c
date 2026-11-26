/*
 * port/platform/test/exit_bus_test.c: the AppImage's files unreadable
 * while the game closes (exit_bus.c, last_run.c's end, diag_host.c's crash
 * handler).
 *   classify  the pure classifier over a maps text: a fault in a file under
 *             the folder after the quit is the AppImage's files; outside
 *             the folder, a folder whose name only starts the same, an
 *             anonymous mapping, no mapping, before the quit, or not a
 *             BUS_ADRERR is a crash; the second folder (APPDIR as written);
 *             the file's offset; the end's line word for word and cut short
 *   quit      the quit's kinds and words (a quit event after a signal is
 *             the signal)
 *   marks     the new end parsed back from its slot; the install's marks
 *             take it as a clean end (the zero-area cull's table at every
 *             stage, the one-pass blend's decision, the next picture
 *             submitted ahead's), a crash still blocks
 * Linux outside Android, further:
 *   signals   the handler in front of a stand-in for SDL's: a SIGTERM
 *             noted with its sender and handed on, SDL's own put back by
 *             it; without a signal ico_exit_quit_unwatch_signals puts it
 *             back; a default handler is left alone
 *   populate  a file mapped from a folder taken as APPDIR made resident
 *             (one mapping, its bytes), one outside it not; the line
 *   children  a child maps a file of a folder taken as APPDIR, latches a
 *             quit, writes the clean end as the window's close does,
 *             truncates the file and reads its page from an atexit handler:
 *             status 0, the end's line, the quit's line, no CRASH, last-run
 *             end LAST_RUN_END_UNREADABLE, no report zip; the next start's
 *             lines (the end, the one-pass blend tried again); after a
 *             SIGTERM the quit's words name it; and as crashes exactly as
 *             before (status 3, CRASH: SIGBUS, last-run "crash (signal 7)",
 *             a report zip, the one-pass blend blocked at the next start):
 *             no quit latched, the file outside the folder, no clean end,
 *             a SIGSEGV after the quit
 * argv[1]: a folder the test may write in (the build folder).
 */
#if defined(__linux__) && !defined(__ANDROID__)
#define _GNU_SOURCE 1
#define EXIT_BUS_TEST_LINUX 1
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
#include <fcntl.h>
#include <signal.h>
#include <sys/mman.h>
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
    "00400000-00407000 r--p 00000000 00:3f 12 /tmp/.mount_ico-pcAbCd/usr/bin/ico_pc\n"
    "00407000-00a5f000 r-xp 00007000 00:3f 12 /tmp/.mount_ico-pcAbCd/usr/bin/ico_pc\n"
    "02069000-020da000 rw-p 01c69000 00:3f 12 /tmp/.mount_ico-pcAbCd/usr/bin/ico_pc\n"
    "020da000-03590000 rw-p 00000000 00:00 0 \n"
    "3f2a0000-3f2c0000 r-xp 00000000 00:3f 99 /tmp/.mount_ico-pcAbCdX/usr/bin/other.so\n"
    "7fbaa7a00000-7fbaa7a35000 r--p 00000000 00:3f 13 /tmp/.mount_ico-pcAbCd/usr/bin/libSDL3.so.0\n"
    "7fbaa7a35000-7fbaa7ccd000 r-xp 00035000 00:3f 13 "
    "/tmp/.mount_ico-pcAbCd/usr/bin/libSDL3.so.0\n"
    "7fbab0000000-7fbab0200000 r-xp 00028000 103:02 4242 /usr/lib/libc.so.6\n"
    "7ffd10000000-7ffd10021000 rw-p 00000000 00:00 0                          [stack]\n"
    "7ffd10100000-7ffd10102000 r-xp 00000000 00:00 0                          [vdso]";

static void classify_cases(void)
{
    static const char dir[] = "/tmp/.mount_ico-pcAbCd";
    ExitBusWhere w;
    char line[640];
    size_t n;
    const size_t len = sizeof kMaps - 1;

    /* libSDL3's clipboard cancel, the Deck's fault: file offset 0x1b02c0 */
    CHECK(exit_bus_classify(1, 1, (uintptr_t)0x7fbaa7bb02c0ull, kMaps, len, dir, NULL, &w) ==
          EXIT_BUS_UNREADABLE);
    CHECK(w.found && w.inDir && strcmp(w.file, "libSDL3.so.0") == 0 && w.off == 0x1b02c0ull);
    /* ico_pc's own code and data, and the last line without a newline */
    CHECK(exit_bus_classify(1, 1, (uintptr_t)0x407010u, kMaps, len, dir, "", &w) ==
              EXIT_BUS_UNREADABLE &&
          strcmp(w.file, "ico_pc") == 0 && w.off == 0x7010u);
    CHECK(exit_bus_classify(1, 1, (uintptr_t)0x0206a000u, kMaps, len, dir, NULL, &w) ==
              EXIT_BUS_UNREADABLE &&
          w.off == 0x1c6a000ull);
    /* the C library: outside the folder */
    CHECK(exit_bus_classify(1, 1, (uintptr_t)0x7fbab0000100ull, kMaps, len, dir, NULL, &w) ==
              EXIT_BUS_CRASH &&
          w.found && !w.inDir && strcmp(w.file, "libc.so.6") == 0 && w.off == 0x28100ull);
    /* a folder whose name only starts the same */
    CHECK(exit_bus_classify(1, 1, (uintptr_t)0x3f2a0010u, kMaps, len, dir, NULL, &w) ==
              EXIT_BUS_CRASH &&
          w.found && !w.inDir);
    /* anonymous, the stack, the vdso, no mapping */
    CHECK(exit_bus_classify(1, 1, (uintptr_t)0x020db000u, kMaps, len, dir, NULL, &w) ==
              EXIT_BUS_CRASH &&
          w.found && !w.inDir && w.file[0] == '\0');
    CHECK(exit_bus_classify(1, 1, (uintptr_t)0x7ffd10000100ull, kMaps, len, dir, NULL, &w) ==
          EXIT_BUS_CRASH);
    CHECK(exit_bus_classify(1, 1, (uintptr_t)0x7ffd10100100ull, kMaps, len, dir, NULL, &w) ==
              EXIT_BUS_CRASH &&
          w.found);
    CHECK(exit_bus_classify(1, 1, (uintptr_t)0x1000u, kMaps, len, dir, NULL, &w) ==
              EXIT_BUS_CRASH &&
          !w.found);
    /* before the quit, or not a SIGBUS with BUS_ADRERR: a crash, the
       mapping found all the same */
    CHECK(exit_bus_classify(1, 0, (uintptr_t)0x7fbaa7bb02c0ull, kMaps, len, dir, NULL, &w) ==
              EXIT_BUS_CRASH &&
          w.found && w.inDir);
    CHECK(exit_bus_classify(0, 1, (uintptr_t)0x7fbaa7bb02c0ull, kMaps, len, dir, NULL, &w) ==
          EXIT_BUS_CRASH);
    /* no folder; the second folder (APPDIR as written, a link to it) */
    CHECK(exit_bus_classify(1, 1, (uintptr_t)0x7fbaa7bb02c0ull, kMaps, len, "", NULL, &w) ==
          EXIT_BUS_CRASH);
    CHECK(exit_bus_classify(1, 1, (uintptr_t)0x7fbaa7bb02c0ull, kMaps, len, "/run/elsewhere", dir,
                            &w) == EXIT_BUS_UNREADABLE);
    CHECK(exit_bus_classify(1, 1, (uintptr_t)0x7fbaa7bb02c0ull, kMaps, len, "/tmp/.mount_ico-pc/",
                            NULL, &w) == EXIT_BUS_CRASH);
    CHECK(exit_bus_classify(1, 1, (uintptr_t)0x7fbaa7bb02c0ull, kMaps, len,
                            "/tmp/.mount_ico-pcAbCd/", NULL, &w) == EXIT_BUS_UNREADABLE);
    CHECK(exit_bus_classify(1, 1, (uintptr_t)0x7fbaa7bb02c0ull, NULL, 0, dir, NULL, &w) ==
              EXIT_BUS_CRASH &&
          !w.found);

    /* the end's line */
    (void)exit_bus_classify(1, 1, (uintptr_t)0x7fbaa7bb02c0ull, kMaps, len, dir, NULL, &w);
    n = exit_bus_end_line(&w, (uintptr_t)0x7fbaa7bb02c0ull,
                          "a signal: SIGTERM from process 4242 (steam)", line, sizeof line);
    CHECK(n == strlen(line));
    CHECK(strcmp(line, "ico_pc: the end: the AppImage's files could not be read while the game "
                       "was closing (most likely its mount was ended from outside; at "
                       "libSDL3.so.0+0x1b02c0, address 0x7fbaa7bb02c0; the quit: a signal: "
                       "SIGTERM from process 4242 (steam)); everything was saved before it: not "
                       "a crash, no crash report\n") == 0);
    n = exit_bus_end_line(&w, (uintptr_t)0x7fbaa7bb02c0ull, NULL, line, sizeof line);
    CHECK(strstr(line, "address 0x7fbaa7bb02c0); everything was saved before it") != NULL);
    /* cut short: the newline kept, NUL ended */
    n = exit_bus_end_line(&w, (uintptr_t)0x7fbaa7bb02c0ull, NULL, line, 40);
    CHECK(n == 39 && line[38] == '\n' && line[39] == '\0' &&
          strncmp(line, "ico_pc: the end: the AppImage's files", 37) == 0);
    CHECK(exit_bus_end_line(&w, 0, NULL, line, 1) == 0 && line[0] == '\0');
}

static void quit_cases(void)
{
    char words[192];
    CHECK(ico_exit_quit_kind(ICO_EXIT_QUIT_EVENT, 0) == ICO_EXIT_QUIT_EVENT);
    CHECK(ico_exit_quit_kind(ICO_EXIT_QUIT_EVENT, 15) == ICO_EXIT_QUIT_SIGNAL);
    CHECK(ico_exit_quit_kind(ICO_EXIT_QUIT_CLOSE, 15) == ICO_EXIT_QUIT_CLOSE);
    CHECK(ico_exit_quit_kind(ICO_EXIT_QUIT_PROGRESS, 0) == ICO_EXIT_QUIT_PROGRESS);
    CHECK(ico_exit_quit_kind(ICO_EXIT_QUIT_DEVICE_LOST, 2) == ICO_EXIT_QUIT_DEVICE_LOST);
    CHECK(ico_exit_quit_kind(ICO_EXIT_QUIT_NONE, 0) == ICO_EXIT_QUIT_NONE);
    CHECK(ico_exit_quit_kind(99, 0) == ICO_EXIT_QUIT_NONE);
    ico_exit_quit_words(ICO_EXIT_QUIT_EVENT, 0, 0, NULL, words, sizeof words);
    CHECK(strcmp(words, "a quit event, with no signal and no window close before it (the title's "
                        "Quit to desktop)") == 0);
    ico_exit_quit_words(ICO_EXIT_QUIT_CLOSE, 0, 0, NULL, words, sizeof words);
    CHECK(strcmp(words, "the window's close (its close button, or the desktop or Steam closing "
                        "the window)") == 0);
    ico_exit_quit_words(ICO_EXIT_QUIT_PROGRESS, 0, 0, NULL, words, sizeof words);
    CHECK(strcmp(words, "a close or quit while a progress screen was up") == 0);
    ico_exit_quit_words(ICO_EXIT_QUIT_DEVICE_LOST, 0, 0, NULL, words, sizeof words);
    CHECK(strcmp(words, "the graphics device lost") == 0);
#ifdef EXIT_BUS_TEST_LINUX
    ico_exit_quit_words(ICO_EXIT_QUIT_SIGNAL, SIGTERM, 4242, "steam", words, sizeof words);
    CHECK(strcmp(words, "a signal: SIGTERM from process 4242 (steam)") == 0);
    ico_exit_quit_words(ICO_EXIT_QUIT_SIGNAL, SIGINT, 77, "", words, sizeof words);
    CHECK(strcmp(words, "a signal: SIGINT from process 77 (its name not readable)") == 0);
    ico_exit_quit_words(ICO_EXIT_QUIT_SIGNAL, SIGTERM, 0, NULL, words, sizeof words);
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
    CHECK(block == 0 && strstr(line, "no sign of a bad end: tried again") != NULL);
    onepass_mark_decide("on v0.11.17", VU_ZERO_END_CRASH, "a crash", "v0.11.17", out, sizeof out,
                        line, sizeof line, &block);
    CHECK(block == 1 && strcmp(out, "blocked v0.11.17") == 0);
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
    CHECK(ico_exit_bus_populate(dir, &p) == 0);
    /* the one mapping under the folder, page-rounded; none failed */
    CHECK(p.maps == 1 && p.bytes == 4ull * page && p.failed == 0 && p.error == 0);
    CHECK(p.ms >= 0.0);
    ico_exit_bus_populate_text(&p, text, sizeof text);
    CHECK(strstr(text, "start: the AppImage's program files made resident: 1 mapping, ") == text);
    CHECK(strstr(text, " MB in ") != NULL &&
          strstr(text, ", so closing the game does not need to read them from the AppImage "
                       "again") != NULL);
    CHECK(strstr(text, p.touched ? "(a byte read a page: no MADV_POPULATE_READ)"
                                 : "(MADV_POPULATE_READ)") != NULL);
    /* the line's failure part */
    p.failed = 1;
    p.error = 14;
    ico_exit_bus_populate_text(&p, text, sizeof text);
    CHECK(strstr(text, "; 1 of them not (error 14), so closing") != NULL);
    /* a folder nothing is mapped from */
    CHECK(ico_exit_bus_populate("/nonexistent-exit-bus-folder", &p) == 0 && p.maps == 0 &&
          p.bytes == 0);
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

/* mode: unreadable, signal (a SIGTERM first), early (no quit), outside (the
   file outside the folder), noclean (no clean end), segv (a SIGSEGV after
   the quit), next (the next start's lines) */
static int child(const char *mode, const char *dir)
{
    char log[700], act[700], appdir[700], file[800];
    const size_t page = (size_t)sysconf(_SC_PAGESIZE);
    const int outside = strcmp(mode, "outside") == 0;
    unsigned char *m;

    snprintf(log, sizeof log, "%s/ico-pc.log", dir);
    snprintf(act, sizeof act, "%s/startup-activity.txt", dir);
    snprintf(appdir, sizeof appdir, "%s/appdir", dir);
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
    if (write_file(file, 4 * page) != 0 || (m = map_file(file, 4 * page)) == NULL) {
        ico_diag_log("test: no file mapped");
        return 9;
    }
    ico_exit_bus_set_dir(appdir, NULL);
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
    if (strcmp(mode, "early") != 0) {
        ico_exit_quit_latch(ICO_EXIT_QUIT_EVENT);
    }
    if (strcmp(mode, "noclean") != 0) {
        /* the window's close: the clean end, after every end step that saves */
        ico_diag_startup_activity_exit();
    }
    /* the mount gone: the file's pages cannot be read any more */
    if (truncate(file, 0) != 0) {
        ico_diag_log("test: not truncated");
        return 9;
    }
    s_page = m + page + 0x10;
    atexit(strcmp(mode, "segv") == 0 ? segv_at_exit : touch_page);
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
    static const char kQuit[] = "ico_pc: exit: the quit came from a quit event, with no signal "
                                "and no window close before it (the title's Quit to desktop)\n";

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
    CHECK(strstr(s, "; the quit: a quit event, with no signal and no window close before it "
                    "(the title's Quit to desktop)); everything was saved before it: not a "
                    "crash, no crash report\n") != NULL);
    CHECK(strstr(s, kQuit) < strstr(s, "ico_pc: the end: "));
    CHECK(strstr(s, "CRASH:") == NULL && strstr(s, "ico_pc: report:") == NULL);
    CHECK(last_end(dir, &f) == LAST_RUN_END_UNREADABLE);
    CHECK(strcmp(f.value[LAST_RUN_END], LAST_RUN_END_UNREADABLE_WORDS) == 0);
    CHECK(!has_report(dir));
    s = next_start(self, dir);
    CHECK(strstr(s, "ico_pc: the previous run: end: " LAST_RUN_END_UNREADABLE_WORDS "\n") != NULL);
    CHECK(strstr(s, "ico_pc: the previous run: one-pass blend: was on when it ended (closed "
                    "normally): no sign of a bad end: tried again") != NULL);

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
                            "crash): off on this install until the version changes (blocked "
                            "v0.11.17)") != NULL);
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
    quit_cases();
    mark_cases();
#ifdef EXIT_BUS_TEST_LINUX
    {
        const char *base = argc > 1 ? argv[1] : ".";
        signal_cases();
        populate_cases(base);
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
