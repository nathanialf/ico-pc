/*
 * port/platform/test/share_report_test.c
 *
 * The rc builds' share menu's files (share_report.h), over a fake logs and
 * dumps folder under the build folder: the log first, the run before's when
 * it is there, the newest zip of dumps (by modification time, a loss zip
 * included, an .rddump left out), the newest presented picture, the newest
 * report zip of logs (not another file that starts with report-); a tie in
 * time goes to the greater name; missing folders and files are skipped;
 * the names line for the log; the newest skin check capture of logs last
 * (vu-skin-fail-*.bin, issue 123) and the slow-scene zip (slow-*.zip, issue
 * 179: the newest) and the rc bench's tables (bench-*.csv, the newest)
 * after it; with the run's start (ico_share_report_collect_run),
 * every zip of dumps modified since in place of the newest, the newest four
 * oldest first (the count at ICO_SHARE_REPORT_MAX), the newest zip when the
 * run has none; issue 179's three mark files last (the count at
 * ICO_SHARE_REPORT_MAX with every kind), and the replay capsule's newest set
 * after them (its state only when it is there).
 * argv[1]: a folder the test may write in (the build folder).
 */
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <utime.h>
#include "host_fs.h"
#include "share_report.h"

static int fails;

#define CHECK(cond, ...)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            fails++;                                                                               \
        }                                                                                          \
    } while (0)

static char s_logs[1024], s_dumps[1024];

/* dir/name with a few bytes, its modification time t (Unix seconds) */
static void put(const char *dir, const char *name, long long t)
{
    char path[1200];
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    FILE *f = ico_fopen(path, "wb");
    if (f == NULL) {
        CHECK(0, "cannot write %s", path);
        return;
    }
    fputs(name, f);
    fclose(f);
    struct utimbuf u;
    u.actime = (time_t)t;
    u.modtime = (time_t)t;
    CHECK(utime(path, &u) == 0, "cannot set the time of %s", path);
}

static const char *base(const char *p)
{
    const char *s = strrchr(p, '/');
    return s != NULL ? s + 1 : p;
}

static void expect(const IcoShareReport *r, const char *const *names, int n, const char *what)
{
    CHECK(r->count == n, "%s: %d files, %d expected", what, r->count, n);
    for (int i = 0; i < n && i < r->count; i++) {
        CHECK(strcmp(base(r->path[i]), names[i]) == 0, "%s: file %d is %s, %s expected", what, i,
              r->path[i], names[i]);
    }
}

int main(int argc, char **argv)
{
    char root[1000]; /* 24 under s_logs/s_dumps: gcc's format-truncation check */
    snprintf(root, sizeof(root), "%s/share_report_files", argc > 1 ? argv[1] : ".");
    snprintf(s_logs, sizeof(s_logs), "%s/logs", root);
    snprintf(s_dumps, sizeof(s_dumps), "%s/dumps", root);
    ico_mkdir(root);
    ico_mkdir(s_logs);
    ico_mkdir(s_dumps);
    /* a run before this one's files would change the answers */
    static const char *const kOld[] = {"ico-pc.log",
                                       "ico-pc-previous.log",
                                       "report-20261020-101010.zip",
                                       "report-20261021-101010.zip",
                                       "report-notes.txt",
                                       "vu-skin-fail-10-0-611.bin",
                                       "vu-skin-fail-20-0-602.bin",
                                       "slow-20261106-100000.zip",
                                       "slow-20261106-120000.zip",
                                       "slow-notes.txt",
                                       "bench-20261113-100000.csv",
                                       "bench-20261113-120000.csv",
                                       "bench-notes.txt",
                                       "bench-pictures-20261127-100000-1.zip",
                                       "bench-pictures-20261127-100000-2.zip",
                                       "bench-pictures-20261127-100000-3.zip",
                                       "bench-pictures-20261127-100000-4.zip",
                                       "bench-pictures-20261127-100000-5.zip",
                                       "vu-zero-mark.txt",
                                       "ahead-mark.txt",
                                       "nodiscard-mark.txt",
                                       "fastps-mark.txt",
                                       "cut-watch-tiles.txt",
                                       "cut-watch-20261130-100000.zip",
                                       "cut-watch-20261130-110000.zip"};
    for (unsigned i = 0; i < sizeof(kOld) / sizeof(kOld[0]); i++) {
        char p[1200];
        snprintf(p, sizeof(p), "%s/%s", s_logs, kOld[i]);
        ico_remove(p);
    }
    static const char *const kOldDumps[] = {
        "frame-20261023-100000-v1.zip",      "frame-20261023-110000-v2.zip",
        "loss-20261023-103000.zip",          "frame-20261023-100000-present.png",
        "frame-20261023-110000-present.png", "rd-00001.rddump",
        "frame-20261023-120000-v3.zip",      "frame-20261023-115959-v3.zip",
        "frame-20261023-130000-v4.zip",      "frame-20261023-140000-v5.zip"};
    for (unsigned i = 0; i < sizeof(kOldDumps) / sizeof(kOldDumps[0]); i++) {
        char p[1200];
        snprintf(p, sizeof(p), "%s/%s", s_dumps, kOldDumps[i]);
        ico_remove(p);
    }

    IcoShareReport r;
    char names[512];

    /* nothing there */
    CHECK(ico_share_report_collect(s_logs, s_dumps, &r) == 0, "empty folders: %d files", r.count);
    ico_share_report_names(&r, names, sizeof(names));
    CHECK(strcmp(names, "none") == 0, "empty folders: names \"%s\"", names);

    put(s_logs, "ico-pc.log", 5000);
    put(s_logs, "report-20261020-101010.zip", 100);
    put(s_logs, "report-20261021-101010.zip", 200);
    put(s_logs, "report-notes.txt", 9000);
    put(s_dumps, "frame-20261023-100000-v1.zip", 1000);
    put(s_dumps, "frame-20261023-110000-v2.zip", 2000);
    put(s_dumps, "loss-20261023-103000.zip", 1500);
    put(s_dumps, "frame-20261023-100000-present.png", 1001);
    put(s_dumps, "frame-20261023-110000-present.png", 2001);
    put(s_dumps, "rd-00001.rddump", 9000);
    {
        static const char *const want[] = {"ico-pc.log", "frame-20261023-110000-v2.zip",
                                           "frame-20261023-110000-present.png",
                                           "report-20261021-101010.zip"};
        ico_share_report_collect(s_logs, s_dumps, &r);
        expect(&r, want, 4, "no run before");
        ico_share_report_names(&r, names, sizeof(names));
        CHECK(strcmp(names, "ico-pc.log, frame-20261023-110000-v2.zip, "
                            "frame-20261023-110000-present.png, report-20261021-101010.zip") == 0,
              "names \"%s\"", names);
    }

    /* the run before's log second; a newer loss zip wins; a tie in time
       goes to the greater name */
    put(s_logs, "ico-pc-previous.log", 4000);
    put(s_dumps, "loss-20261023-103000.zip", 3000);
    {
        static const char *const want[] = {
            "ico-pc.log", "ico-pc-previous.log", "loss-20261023-103000.zip",
            "frame-20261023-110000-present.png", "report-20261021-101010.zip"};
        ico_share_report_collect(s_logs, s_dumps, &r);
        expect(&r, want, 5, "with the run before");
    }
    put(s_dumps, "frame-20261023-115959-v3.zip", 3000);
    put(s_dumps, "frame-20261023-120000-v3.zip", 3000);
    {
        static const char *const want[] = {
            "ico-pc.log", "ico-pc-previous.log", "loss-20261023-103000.zip",
            "frame-20261023-110000-present.png", "report-20261021-101010.zip"};
        ico_share_report_collect(s_logs, s_dumps, &r);
        expect(&r, want, 5, "a tie: the greater name (loss- after frame-)");
    }

    /* the skin check's capture last, the newest of them */
    put(s_logs, "vu-skin-fail-10-0-611.bin", 6000);
    put(s_logs, "vu-skin-fail-20-0-602.bin", 5500);
    {
        static const char *const want[] = {"ico-pc.log",
                                           "ico-pc-previous.log",
                                           "loss-20261023-103000.zip",
                                           "frame-20261023-110000-present.png",
                                           "report-20261021-101010.zip",
                                           "vu-skin-fail-10-0-611.bin"};
        ico_share_report_collect(s_logs, s_dumps, &r);
        expect(&r, want, 6, "with the skin check's capture");
    }

    /* the slow-scene zip after the skin check's capture, the newest of them
       (issue 179) */
    put(s_logs, "slow-20261106-100000.zip", 7000);
    put(s_logs, "slow-20261106-120000.zip", 7500);
    put(s_logs, "slow-notes.txt", 9500);
    {
        static const char *const want[] = {"ico-pc.log",
                                           "ico-pc-previous.log",
                                           "loss-20261023-103000.zip",
                                           "frame-20261023-110000-present.png",
                                           "report-20261021-101010.zip",
                                           "vu-skin-fail-10-0-611.bin",
                                           "slow-20261106-120000.zip"};
        ico_share_report_collect(s_logs, s_dumps, &r);
        expect(&r, want, 7, "with the slow-scene zip");
        /* every kind but the bench's tables and the four marks, one zip */
        CHECK(r.count == ICO_SHARE_REPORT_MAX - ICO_SHARE_REPORT_RUN_ZIPS - 4 -
                             ICO_SHARE_REPORT_BENCH_PICS,
              "every kind but four fits (%d of %d)", r.count, ICO_SHARE_REPORT_MAX);
    }

    /* no logs folder: the dumps alone; no dumps folder: the logs alone */
    {
        static const char *const want[] = {"loss-20261023-103000.zip",
                                           "frame-20261023-110000-present.png"};
        ico_share_report_collect(NULL, s_dumps, &r);
        expect(&r, want, 2, "no logs folder");
    }
    {
        char missing[1100];
        snprintf(missing, sizeof(missing), "%s/no-such-folder", root);
        static const char *const want[] = {"ico-pc.log", "ico-pc-previous.log",
                                           "report-20261021-101010.zip",
                                           "vu-skin-fail-10-0-611.bin", "slow-20261106-120000.zip"};
        ico_share_report_collect(s_logs, missing, &r);
        expect(&r, want, 5, "a missing dumps folder");
    }

    /* this run's zips (an rc build's frames of the opening, capture_trigger.h):
       every zip modified at the run's start or later, oldest first (a tie in
       time by name), in place of the newest one */
    {
        static const char *const want[] = {"ico-pc.log",
                                           "ico-pc-previous.log",
                                           "frame-20261023-115959-v3.zip",
                                           "frame-20261023-120000-v3.zip",
                                           "loss-20261023-103000.zip",
                                           "frame-20261023-110000-present.png",
                                           "report-20261021-101010.zip",
                                           "vu-skin-fail-10-0-611.bin",
                                           "slow-20261106-120000.zip"};
        ico_share_report_collect_run(s_logs, s_dumps, 2500, &r);
        expect(&r, want, 9, "this run's three zips");
    }
    /* five of the run's: the newest four, oldest first, the count at
       ICO_SHARE_REPORT_MAX */
    put(s_dumps, "frame-20261023-130000-v4.zip", 4000);
    put(s_dumps, "frame-20261023-140000-v5.zip", 5000);
    {
        static const char *const want[] = {"ico-pc.log",
                                           "ico-pc-previous.log",
                                           "frame-20261023-120000-v3.zip",
                                           "loss-20261023-103000.zip",
                                           "frame-20261023-130000-v4.zip",
                                           "frame-20261023-140000-v5.zip",
                                           "frame-20261023-110000-present.png",
                                           "report-20261021-101010.zip",
                                           "vu-skin-fail-10-0-611.bin",
                                           "slow-20261106-120000.zip"};
        ico_share_report_collect_run(s_logs, s_dumps, 2500, &r);
        expect(&r, want, 10, "the run's newest four zips");
        CHECK(r.count == ICO_SHARE_REPORT_MAX - 5 - ICO_SHARE_REPORT_BENCH_PICS,
              "every kind but the bench's and the marks and four zips fit (%d of %d)", r.count,
              ICO_SHARE_REPORT_MAX);
    }
    /* the run's start at a zip's own second counts it; a run with none
       falls back to the newest zip; a start below 0 is the plain collect */
    {
        static const char *const want[] = {"ico-pc.log",
                                           "ico-pc-previous.log",
                                           "frame-20261023-140000-v5.zip",
                                           "frame-20261023-110000-present.png",
                                           "report-20261021-101010.zip",
                                           "vu-skin-fail-10-0-611.bin",
                                           "slow-20261106-120000.zip"};
        ico_share_report_collect_run(s_logs, s_dumps, 5000, &r);
        expect(&r, want, 7, "the run's start at the zip's second");
        ico_share_report_collect_run(s_logs, s_dumps, 5001, &r);
        expect(&r, want, 7, "no zip this run: the newest");
        ico_share_report_collect_run(s_logs, s_dumps, -1, &r);
        expect(&r, want, 7, "no run start");
        ico_share_report_collect(s_logs, s_dumps, &r);
        expect(&r, want, 7, "the plain collect");
    }
    {
        static const char *const want[] = {"frame-20261023-130000-v4.zip",
                                           "frame-20261023-140000-v5.zip",
                                           "frame-20261023-110000-present.png"};
        ico_share_report_collect_run(NULL, s_dumps, 4000, &r);
        expect(&r, want, 3, "the run's zips without a logs folder");
    }

    /* the rc bench's tables last (window_bench.h), the newest of them; with
       them every kind and four zips fill ICO_SHARE_REPORT_MAX */
    put(s_logs, "bench-20261113-100000.csv", 7600);
    put(s_logs, "bench-20261113-120000.csv", 7700);
    put(s_logs, "bench-notes.txt", 9600);
    {
        static const char *const want[] = {"ico-pc.log",
                                           "ico-pc-previous.log",
                                           "frame-20261023-140000-v5.zip",
                                           "frame-20261023-110000-present.png",
                                           "report-20261021-101010.zip",
                                           "vu-skin-fail-10-0-611.bin",
                                           "slow-20261106-120000.zip",
                                           "bench-20261113-120000.csv"};
        ico_share_report_collect(s_logs, s_dumps, &r);
        expect(&r, want, 8, "with the bench's tables");
    }
    {
        static const char *const want[] = {"ico-pc.log",
                                           "ico-pc-previous.log",
                                           "frame-20261023-120000-v3.zip",
                                           "loss-20261023-103000.zip",
                                           "frame-20261023-130000-v4.zip",
                                           "frame-20261023-140000-v5.zip",
                                           "frame-20261023-110000-present.png",
                                           "report-20261021-101010.zip",
                                           "vu-skin-fail-10-0-611.bin",
                                           "slow-20261106-120000.zip",
                                           "bench-20261113-120000.csv"};
        ico_share_report_collect_run(s_logs, s_dumps, 2500, &r);
        expect(&r, want, 11, "the run's newest four zips and the bench's tables");
        CHECK(r.count == ICO_SHARE_REPORT_MAX - 4 - ICO_SHARE_REPORT_BENCH_PICS,
              "every kind but the marks and four zips fit (%d of %d)", r.count,
              ICO_SHARE_REPORT_MAX);
    }

    /* issue 179's mark files last, each when it is there (as report.c
       takes them); with them every kind and four zips fill
       ICO_SHARE_REPORT_MAX */
    put(s_logs, "ahead-mark.txt", 7800);
    {
        static const char *const want[] = {"ico-pc.log",
                                           "ico-pc-previous.log",
                                           "frame-20261023-140000-v5.zip",
                                           "frame-20261023-110000-present.png",
                                           "report-20261021-101010.zip",
                                           "vu-skin-fail-10-0-611.bin",
                                           "slow-20261106-120000.zip",
                                           "bench-20261113-120000.csv",
                                           "ahead-mark.txt"};
        ico_share_report_collect(s_logs, s_dumps, &r);
        expect(&r, want, 9, "one mark file");
    }
    put(s_logs, "vu-zero-mark.txt", 7800);
    put(s_logs, "nodiscard-mark.txt", 7800);
    put(s_logs, "fastps-mark.txt", 7800);
    /* the bench's picture-check zips after its tables: the newest four,
       oldest first (window_bench.c, one a variant's first difference) */
    put(s_logs, "bench-pictures-20261127-100000-1.zip", 7710);
    put(s_logs, "bench-pictures-20261127-100000-2.zip", 7720);
    put(s_logs, "bench-pictures-20261127-100000-3.zip", 7730);
    put(s_logs, "bench-pictures-20261127-100000-4.zip", 7740);
    put(s_logs, "bench-pictures-20261127-100000-5.zip", 7750);
    {
        static const char *const want[] = {"ico-pc.log",
                                           "ico-pc-previous.log",
                                           "frame-20261023-120000-v3.zip",
                                           "loss-20261023-103000.zip",
                                           "frame-20261023-130000-v4.zip",
                                           "frame-20261023-140000-v5.zip",
                                           "frame-20261023-110000-present.png",
                                           "report-20261021-101010.zip",
                                           "vu-skin-fail-10-0-611.bin",
                                           "slow-20261106-120000.zip",
                                           "bench-20261113-120000.csv",
                                           "bench-pictures-20261127-100000-2.zip",
                                           "bench-pictures-20261127-100000-3.zip",
                                           "bench-pictures-20261127-100000-4.zip",
                                           "bench-pictures-20261127-100000-5.zip",
                                           "vu-zero-mark.txt",
                                           "ahead-mark.txt",
                                           "nodiscard-mark.txt",
                                           "fastps-mark.txt"};
        ico_share_report_collect_run(s_logs, s_dumps, 2500, &r);
        expect(&r, want, 19, "every kind, four zips, the bench's four pictures and the marks");
        CHECK(r.count == ICO_SHARE_REPORT_MAX, "every kind and four zips fit (%d of %d)", r.count,
              ICO_SHARE_REPORT_MAX);
    }

    /* the replay capsule's newest set after a full list: its manifest and
       inputs, its state only when it is there; the older set not */
    {
        char states[1100];

        snprintf(states, sizeof(states), "%s/states", root);
        ico_mkdir(states);
        {
            /* a run before this one's capsule files would change the answers */
            static const char *const kCap[] = {"capsule-a.txt",        "capsule-a-inputs.txt",
                                               "capsule-a.ics",        "capsule-b.txt",
                                               "capsule-b-inputs.txt", "capsule-b.ics"};
            char p[1200];

            for (int i = 0; i < 6; i++) {
                snprintf(p, sizeof(p), "%s/%s", states, kCap[i]);
                (void)ico_remove(p);
            }
        }
        CHECK(ico_share_report_add_capsule(&r, states) == 0, "no capsule: nothing added");
        put(states, "capsule-a.txt", 8000);
        put(states, "capsule-a-inputs.txt", 8100);
        put(states, "capsule-a.ics", 8050);
        put(states, "capsule-b.txt", 8200);
        put(states, "capsule-b-inputs.txt", 8300);
        {
            static const char *const tail[] = {"capsule-b.txt", "capsule-b-inputs.txt"};

            CHECK(ico_share_report_add_capsule(&r, states) == 2, "the b set without its state");
            CHECK(r.count == ICO_SHARE_REPORT_MAX + 2, "after the full list (%d)", r.count);
            for (int i = 0; i < 2; i++) {
                CHECK(strcmp(base(r.path[ICO_SHARE_REPORT_MAX + i]), tail[i]) == 0, "file %d: %s",
                      i, r.path[ICO_SHARE_REPORT_MAX + i]);
            }
        }
        ico_share_report_collect_run(s_logs, s_dumps, 2500, &r);
        put(states, "capsule-b.ics", 8400);
        CHECK(ico_share_report_add_capsule(&r, states) == 3, "the b set with its state");
        const int capEnd = ICO_SHARE_REPORT_MAX + ICO_SHARE_REPORT_CAPSULE;
        CHECK(r.count == capEnd && strcmp(base(r.path[capEnd - 1]), "capsule-b.ics") == 0,
              "the state last (%d)", r.count);
        /* the cut watch's two files after them (an rc's): none there, none
           added; then the tiles' file and the newest of its zips */
        CHECK(ico_share_report_add_cut_watch(&r, s_logs) == 0, "no cut watch files: none");
        put(s_logs, "cut-watch-tiles.txt", 8500);
        put(s_logs, "cut-watch-20261130-100000.zip", 8500);
        put(s_logs, "cut-watch-20261130-110000.zip", 8600);
        CHECK(ico_share_report_add_cut_watch(&r, s_logs) == 2 &&
                  r.count == ICO_SHARE_REPORT_SLOTS &&
                  strcmp(base(r.path[capEnd]), "cut-watch-tiles.txt") == 0 &&
                  strcmp(base(r.path[capEnd + 1]), "cut-watch-20261130-110000.zip") == 0,
              "the cut watch's files last (%d)", r.count);
        CHECK(ico_share_report_add_cut_watch(&r, s_logs) == 0, "no slot left: none added");
    }

    /* a short names buffer is cut, never overrun */
    ico_share_report_collect(s_logs, s_dumps, &r);
    char shortNames[12];
    memset(shortNames, 'x', sizeof(shortNames));
    ico_share_report_names(&r, shortNames, sizeof(shortNames));
    CHECK(strlen(shortNames) < sizeof(shortNames), "a short buffer holds a cut line");

    if (fails) {
        printf("share_report_test: %d failures\n", fails);
        return 1;
    }
    printf("share_report_test: ok\n");
    return 0;
}
