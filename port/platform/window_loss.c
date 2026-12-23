/*
 * port/platform/window_loss.c
 *
 * The window's loss dump and the loss bisect's overlap step (window_loss.h).
 * Their own file because window_host.c is at its file size gate.
 */
#include "window_loss.h"
#include "card_route_host.h"
#include "window_patience.h"

#include <SDL3/SDL.h>
#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef __ANDROID__
#include <unistd.h> /* getpid: the app's own system log lines */
#endif
#include "diag_host.h"
#include "dump_zip.h"
#include "host_config.h"
#include "host_fs.h"
#include "rd.h"
#include "rd_loss_pick.h" /* RdLossHow: which picks are guesses */
#include "rd_loss_test.h" /* the start-up checks' frame copies */
#include "rd_shape.h"     /* the optional paths' draw shapes */
#include "rhi.h"
#include "window_present.h" /* window_sdl */
#include "system_log.h"     /* the app's own system log lines (Android) */
#include "gsl_faults.h"     /* the GPU driver's fault lines in them */

/* the overlap step's rounds of the two frames (rd.h rd_loss_overlap): eight
   replays, a few seconds at the most on a phone */
#define WINDOW_BISECT_OVERLAP_ROUNDS 4u
/* a phone (Android, iOS): no overlap step (window_bisect_overlap) */
#if defined(__ANDROID__) || defined(ICO_IOS)
#define WINDOW_BISECT_OVERLAP_PHONE 1
#else
#define WINDOW_BISECT_OVERLAP_PHONE 0
#endif

/* the loss dump's frame number `nth` (0 the lost frame, 1 the one before)
   taken out of the zip to dump (the zip's path and `suffix`) with its size
   and aspect; false with line saying why: the zip cannot be opened (with
   the errno), is not a zip, holds no frame, or the frame cannot be written
   or read by this version (dump_zip.h ico_dump_zip_extract_why) */
bool window_bisect_dump_nth(const char *zip, int nth, const char *suffix, char *dump,
                            size_t dumpSize, uint32_t *gw, uint32_t *gh, float *aspect, char *line,
                            size_t size)
{
    size_t bytes = 0;
    char why[480];
    void *data = ico_dump_zip_extract_why(zip, nth, &bytes, NULL, 0, why, sizeof(why));

    if (data == NULL) {
        snprintf(line, size, "%s", why[0] != '\0' ? why : "the zip gave no frame (no reason)");
        return false;
    }
    snprintf(dump, dumpSize, "%s%s", zip, suffix);
    errno = 0;
    FILE *f = ico_fopen(dump, "wb");
    const int openErr = errno;
    const int wrote = f != NULL && fwrite(data, 1, bytes, f) == bytes;

    if (f != NULL && fclose(f) != 0) {
        ico_remove(dump);
        f = NULL;
    }
    free(data);
    if (!wrote || f == NULL) {
        snprintf(line, size, "the frame could not be written to %s (%s)", dump,
                 f == NULL && openErr != 0 ? strerror(openErr) : "the write failed");
        ico_remove(dump);
        return false;
    }
    if (!rd_dump_frame_size(dump, gw, gh, aspect)) {
        snprintf(line, size, "%s holds a frame (%zu bytes) this version does not read", zip, bytes);
        ico_remove(dump);
        return false;
    }
    return true;
}

bool window_bisect_overlap(const char *zip, const char *dump, const RdLossBisect *b, uint32_t gw,
                           uint32_t gh, RdLossOverlap *ov)
{
    bool ran = false;

    memset(ov, 0, sizeof(*ov));
    ov->result = RD_BISECT_NOT_RUN;
    if (b->result == RD_BISECT_LOST) {
        fprintf(stderr, "window: loss bisect: overlap step not run (the pass-by-pass replay "
                        "already lost the device)\n");
    } else if (b->result != RD_BISECT_CLEAN || rhi_device_lost()) {
        fprintf(stderr, "window: loss bisect: overlap step not run (the pass-by-pass replay did "
                        "not finish)\n");
    } else if (WINDOW_BISECT_OVERLAP_PHONE) {
        /* a phone: a loss the step reproduced would leave this start
           without a renderer where the driver makes no second device in the
           process that lost one (window_host.c's "-3" path: the start ends
           at a message box), and a phone cannot start the game again by
           itself; the player gets the game, the pass-by-pass result stands */
        fprintf(stderr, "window: loss bisect: overlap step not run (a phone: a loss it reproduced "
                        "could end this start, the driver may make no second device after a "
                        "loss)\n");
    } else {
        char before[ICO_PATH_MAX + 32], note[480] = "";
        uint32_t bw = 0, bh = 0;
        float ba = 0.0f;
        bool haveBefore = window_bisect_dump_nth(zip, 1, ".before.rddump", before, sizeof(before),
                                                 &bw, &bh, &ba, note, sizeof(note));

        if (haveBefore && (bw != gw || bh != gh)) {
            /* written but of another size: removed, and the reason said */
            snprintf(note, sizeof(note), "its size %ux%u is not the lost frame's %ux%u",
                     (unsigned)bw, (unsigned)bh, (unsigned)gw, (unsigned)gh);
            ico_remove(before);
            haveBefore = false;
        }
        if (!haveBefore) {
            before[0] = '\0';
            fprintf(stderr,
                    "window: loss bisect: overlap step: the frame before the lost one is not "
                    "used (%s); the lost frame alone is replayed back to back\n",
                    note);
        }
        fprintf(stderr,
                "window: loss bisect: overlap step: replaying %s back to back, %u times "
                "each, with no wait for the GPU between them\n",
                haveBefore ? "the frame before the lost one and the lost frame" : "the lost frame",
                (unsigned)WINDOW_BISECT_OVERLAP_ROUNDS);
        ico_host_log_flush();
        rd_loss_overlap(dump, before[0] != '\0' ? before : NULL, WINDOW_BISECT_OVERLAP_ROUNDS, ov);
        if (before[0] != '\0') {
            ico_remove(before);
        }
        ran = ov->result != RD_BISECT_NOT_RUN;
        if (!ran) {
            fprintf(stderr, "window: loss bisect: overlap step not run: %s\n", ov->line);
        } else {
            fprintf(stderr,
                    "window: loss bisect: overlap step: frames %u%s%u, %u replays in %.1f s: %s\n",
                    (unsigned)ov->beforeFrame, ov->beforeFrame ? " and " : " (alone) ",
                    (unsigned)ov->lostFrame, (unsigned)ov->replays, ov->ms / 1000.0,
                    ov->result == RD_BISECT_LOST
                        ? (ov->lostAt ? "the device was lost during the replays"
                                      : "the device was lost at the wait after the last replay")
                        : "the device was not lost");
        }
    }
    return ran;
}

/* the start-up checks' copies held at the loss, in one line (rd_loss_test.h) */
static void loss_test_line(const RdLossTestInfo *ti)
{
    if (ti->held == 0) {
        fprintf(stderr, "window: loss dump: start-up check copies: none held (%u made%s)\n",
                (unsigned)ti->made, ti->freed ? ", all freed as play went on" : "");
        return;
    }
    char list[480] = "";
    size_t at = 0;
    for (int i = 0; i < ti->held && at < sizeof(list); i++) {
        const int n = snprintf(list + at, sizeof(list) - at, "%sreplay %u (%s%s, %u KB)",
                               i ? ", " : "", (unsigned)ti->replay[i],
                               ti->test[i] ? ti->test[i] : "another check of the renderer's",
                               ti->test[i] ? " start-up test" : "", (unsigned)ti->kb[i]);
        at += n > 0 ? (size_t)n : 0u;
    }
    const char *how = ti->how == RD_LOSS_TEST_HOW_WAIT   ? "the submission whose wait failed"
                      : ti->how == RD_LOSS_TEST_HOW_OPEN ? "the first submission not seen finished"
                                                         : "the newest copy: a guess, the backend "
                                                           "names no submission";
    if (ti->pick >= 0) {
        fprintf(stderr,
                "window: loss dump: start-up check copies: %d held, oldest first: %s; the lost "
                "one is replay %u (%s)\n",
                ti->held, list, (unsigned)ti->replay[ti->pick], how);
    } else {
        fprintf(stderr,
                "window: loss dump: start-up check copies: %d held, oldest first: %s; none is "
                "the submission the backend names\n",
                ti->held, list);
    }
}

/* the files beside the game's frames, written loose into paths (at most
   cap; their count): the start-up checks' copies when copies (as
   loss-<stamp>-check-r<replay>.rdtest: the next start's bisect replays
   only .rddump entries) and, on Android, the app's own system log lines
   (loss-<stamp>-system-log.txt, system_log.h) */
static int loss_extras(const char *logs, const char *stamp, const RdLossTestInfo *ti, bool copies,
                       char (*paths)[ICO_PATH_MAX + 64], int cap)
{
    int n = 0;
    for (int i = 0; copies && i < ti->held && n < cap; i++) {
        snprintf(paths[n], sizeof(paths[n]), "%s/loss-%s-check-r%u.rdtest", logs, stamp,
                 (unsigned)ti->replay[i]);
        fprintf(stderr, "window: loss dump: writing the start-up check copy of replay %u to %s\n",
                (unsigned)ti->replay[i], paths[n]);
        ico_host_log_flush();
        if (rd_loss_test_write(i, paths[n])) {
            n++;
        } else {
            fprintf(stderr, "window: loss dump: the copy of replay %u was not written\n",
                    (unsigned)ti->replay[i]);
            ico_remove(paths[n]);
        }
    }
#ifdef __ANDROID__
    if (n < cap) {
        char why[240];
        IcoSyslogCopy c;
        snprintf(paths[n], sizeof(paths[n]), "%s/loss-%s-system-log.txt", logs, stamp);
        ico_host_log_flush();
        if (ico_system_log_save(paths[n], (long)getpid(), &c, why, sizeof(why)) == 0) {
            fprintf(stderr,
                    "window: loss dump: the app's own system log lines: %u lines, %u KB (%u KB "
                    "older left out) in %.0f ms, to %s\n",
                    (unsigned)c.lines, (unsigned)((c.bytes + 1023u) >> 10), (unsigned)(c.cut >> 10),
                    c.ms, paths[n]);
            /* the faults the kernel driver recovered before the loss and
               the submissions it refused (gsl_faults.h) */
            IcoGslFaults g;
            char gl[600];
            if (ico_gsl_faults_scan_file(paths[n], &g) == 0) {
                ico_gsl_faults_line(&g, gl, sizeof gl);
                fprintf(stderr, "window: loss dump: the GPU driver's lines: %s\n", gl);
            }
            n++;
        } else {
            fprintf(stderr, "window: loss dump: the app's own system log lines not read: %s\n",
                    why);
            ico_remove(paths[n]);
        }
    }
#else
    (void)logs;
    (void)stamp;
#endif
    return n;
}

/* The loss dump (docs/port/RENDER.md, "The loss dump"): the frame of the
   submission that failed and the one replayed before it, as one zip in the
   logs folder, logs/loss-<date>-<time>.zip, with a copy of the log
   (rd_loss_plan names the frames; rd_dump_loss_frame writes each, from the
   ring or from the memory copy the renderer made when it reused the slot,
   rd.h; dump_zip.h ico_loss_dump_zip, stored: no deflate), so a report
   carries the frame the next start's loss bisect replays and the developers
   can replay it too. The log says which replay and frame each file is and,
   when the lost frame is not held any more, that it is not and which frame was
   written instead (issue 179: v0.11.3's dump held frames 132 and 131 of a
   loss at 129). Each slow step is logged and flushed before it begins (the
   frames' writes, the zip), so a step that never returns names itself (issue
   123: after a GPU hang no loss dump line ever followed the pass ring). The
   oldest loss zips go beyond ICO_LOSS_DUMP_KEEP, never the one just written.
   Its name (the file name alone) into name, "" when none was written; the
   activity file notes the loss either way (diag_host.h
   ico_diag_note_device_loss). */
void window_loss_dump(char *name, size_t name_size)
{
    char logs[ICO_PATH_MAX], zip[ICO_PATH_MAX], lost[ICO_PATH_MAX + 64], before[ICO_PATH_MAX + 64],
        stamp[32], why[160], text[900];
    const time_t now = time(NULL);
    const struct tm *tm = localtime(&now);
    const uint64_t t0 = SDL_GetTicksNS();
    uint32_t lostFrame = 0, beforeFrame = 0;
    bool lostCopy = false, beforeCopy = false;
    RdLossPlan plan;

    name[0] = '\0';
    if (tm == NULL || strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", tm) == 0) {
        snprintf(stamp, sizeof(stamp), "unknown");
    }
    if (ico_host_logs_dir(logs, sizeof(logs)) != 0 ||
        ico_loss_dump_path(zip, sizeof(zip), logs, stamp) != 0) {
        fprintf(stderr, "window: loss dump: no usable logs folder\n");
        ico_diag_note_device_loss(NULL);
        return;
    }
    snprintf(lost, sizeof(lost), "%s/loss-%s-lost.rddump", logs, stamp);
    snprintf(before, sizeof(before), "%s/loss-%s-before.rddump", logs, stamp);
    rd_loss_plan(&plan);
    rd_loss_plan_text(&plan, text, sizeof(text));
    fprintf(stderr, "window: loss dump: %s\n", text);
    if (plan.copiesUnused) {
        fprintf(stderr, "window: loss dump: copies in memory: not used (a copy in progress did "
                        "not finish; the frames come from the ring)\n");
    } else {
        fprintf(stderr,
                "window: loss dump: copies in memory (made only while a slot wait had blocked "
                "%u ms or more): %u held (%u KB; the most %u KB), %llu made in %llu recycled "
                "frames, %llu too big, %llu failed, %llu held back by the throttle\n",
                (unsigned)(RD_LOSS_KEEP_STALL_NS / 1000000ull), plan.copies, plan.copyKB,
                plan.copyMaxKB, (unsigned long long)plan.copiesTaken,
                (unsigned long long)plan.copiesSeen, (unsigned long long)plan.copiesBig,
                (unsigned long long)plan.copiesFailed, (unsigned long long)plan.copiesThrottled);
    }
    /* the optional paths' draw shapes (rd_shape.h) and the start-up
       checks' copies (rd_loss_test.h): written beside the game's frames
       when one is the named submission, alone when the game's are none */
    rd_shape_print(stderr);
    RdLossTestInfo ti;
    rd_loss_test_info(&ti);
    loss_test_line(&ti);
    const bool copies = ti.held > 0 && (plan.writeFrame == 0 ||
                                        (ti.pick >= 0 && ti.how != RD_LOSS_TEST_HOW_NEWEST));
    char extra[ICO_LOSS_DUMP_FILES_MAX][ICO_PATH_MAX + 64];
    const char *files[ICO_LOSS_DUMP_FILES_MAX];
    if (plan.writeFrame == 0) {
        fprintf(stderr, "window: loss dump: the renderer holds no frame to write\n");
        const int ne = loss_extras(logs, stamp, &ti, copies, extra, ICO_LOSS_DUMP_FILES_MAX);
        for (int i = 0; i < ne; i++) {
            files[i] = extra[i];
        }
        ico_host_log_flush();
        if (ne == 0 ||
            ico_loss_dump_zip_files(zip, files, ne, ico_diag_log_path(), 1, why, sizeof(why)) < 0) {
            if (ne > 0) {
                fprintf(stderr, "window: loss dump: zip not written: %s\n", why);
            }
            for (int i = 0; i < ne; i++) {
                ico_remove(extra[i]);
            }
            ico_diag_note_device_loss(NULL);
            return;
        }
        (void)ico_loss_dump_prune_except(logs, ICO_LOSS_DUMP_KEEP, zip, NULL);
        fprintf(stderr,
                "window: loss dump: no frame of the game; %d file%s (the start-up check copies "
                "and the system log lines above) written to %s in %.1f s\n",
                ne, ne == 1 ? "" : "s", zip, (double)(SDL_GetTicksNS() - t0) / 1e9);
        snprintf(name, name_size, "loss-%s.zip", stamp);
        ico_diag_note_device_loss(zip);
        return;
    }
    /* a submit that failed outside a picture, or no submission named: the
       frame is the best guess, not the failed one (rd_loss_pick.h) */
    const bool guess = plan.how == RD_LOSS_HOW_SIDE || plan.how == RD_LOSS_HOW_NEWEST;
    const char *lostWords = guess ? "the best guess at the lost one" : "the lost one";
    if (plan.frameHeld) {
        fprintf(stderr, "window: loss dump: writing frame %u, %s (replay %u)%s, to %s\n",
                (unsigned)plan.writeFrame, lostWords, (unsigned)plan.replay,
                plan.writeFromCopy ? ", from the copy made in memory" : "", lost);
    } else {
        fprintf(stderr,
                "window: loss dump: the lost frame %u is not held any more (the renderer keeps the "
                "last three frames and the copies above): writing frame %u instead, the nearest "
                "held, to %s; it is NOT the frame whose submission failed\n",
                (unsigned)plan.frame, (unsigned)plan.writeFrame, lost);
    }
    ico_host_log_flush();
    if (!rd_dump_loss_frame(plan.writeFrame, lost, &lostFrame, &lostCopy)) {
        fprintf(stderr,
                "window: loss dump: frame %u not written (not held any more, or the write "
                "failed)\n",
                (unsigned)plan.writeFrame);
        ico_remove(lost);
        ico_diag_note_device_loss(NULL);
        return;
    }
    if (plan.writeBefore != 0) {
        if (plan.writeFrame == plan.frame && plan.writeBefore == plan.before) {
            fprintf(stderr,
                    "window: loss dump: writing frame %u (the one replayed before it)%s to %s\n",
                    (unsigned)plan.writeBefore,
                    plan.writeBeforeFromCopy ? ", from the copy made in memory," : "", before);
        } else {
            fprintf(stderr,
                    "window: loss dump: writing frame %u (the newest held below the one above; "
                    "the frame replayed before the lost one was %u%s) to %s\n",
                    (unsigned)plan.writeBefore, (unsigned)plan.before,
                    plan.beforeHeld ? "" : ", not held any more", before);
        }
        ico_host_log_flush();
        if (!rd_dump_loss_frame(plan.writeBefore, before, &beforeFrame, &beforeCopy)) {
            beforeFrame = 0;
        }
    } else {
        fprintf(stderr, "window: loss dump: no older frame is held to write as the one before\n");
    }
    if (beforeFrame == 0) {
        ico_remove(before);
    }
    {
        unsigned long long a = 0, b = 0, l = 0;

        (void)ico_path_kind(lost, &a, NULL);
        if (beforeFrame) {
            (void)ico_path_kind(before, &b, NULL);
        }
        if (ico_diag_log_path() != NULL && ico_diag_log_path()[0] != '\0') {
            (void)ico_path_kind(ico_diag_log_path(), &l, NULL);
        }
        fprintf(stderr, "window: loss dump: zipping %.1f MB (%s and the log) at store level\n",
                (double)(a + b + l) / (1024.0 * 1024.0),
                beforeFrame ? "the two frames" : "the frame");
    }
    int nf = 0;
    files[nf++] = lost;
    if (beforeFrame) {
        files[nf++] = before;
    }
    const int ne = loss_extras(logs, stamp, &ti, copies, extra, ICO_LOSS_DUMP_FILES_MAX - nf);
    for (int i = 0; i < ne; i++) {
        files[nf++] = extra[i];
    }
    ico_host_log_flush();
    if (ico_loss_dump_zip_files(zip, files, nf, ico_diag_log_path(), 1, why, sizeof(why)) < 0) {
        fprintf(stderr, "window: loss dump: zip not written: %s\n", why);
        for (int i = 0; i < nf; i++) {
            ico_remove(files[i]);
        }
        ico_remove(before);
        ico_diag_note_device_loss(NULL);
        return;
    }
    IcoPruneInfo pruned;

    (void)ico_loss_dump_prune_except(logs, ICO_LOSS_DUMP_KEEP, zip, &pruned);
    const double secs = (double)(SDL_GetTicksNS() - t0) / 1e9;
    if (beforeFrame) {
        fprintf(stderr,
                "window: loss dump: frames %u (%s) and %u (the one before) written to %s in "
                "%.1f s\n",
                (unsigned)lostFrame,
                plan.frameHeld && lostFrame == plan.frame ? lostWords : "NOT the lost one",
                (unsigned)beforeFrame, zip, secs);
    } else {
        fprintf(stderr, "window: loss dump: frame %u (%s) written to %s in %.1f s\n",
                (unsigned)lostFrame,
                plan.frameHeld && lostFrame == plan.frame ? lostWords : "NOT the lost one", zip,
                secs);
    }
    (void)lostCopy;
    (void)beforeCopy;
    fprintf(stderr,
            "window: loss dump: %d loss zip%s in the logs folder before the oldest were deleted "
            "(newest %d kept, this one always): %d deleted%s%s%s\n",
            pruned.found, pruned.found == 1 ? "" : "s", ICO_LOSS_DUMP_KEEP, pruned.removed,
            pruned.removed > 0 ? " (" : "", pruned.removed > 0 ? pruned.names : "",
            pruned.removed > 0 ? ")" : "");
    if (pruned.saved) {
        fprintf(stderr,
                "window: loss dump: the name order alone would have deleted this zip (the clock "
                "went back or the zone changed: the older zips carry later times); it was kept\n");
    }
    snprintf(name, name_size, "loss-%s.zip", stamp);
    ico_diag_note_device_loss(zip);
}

/* --- The loss bisect's two levels (moved from window_host.c, at its size cap) --- */

/* window_loss.h */
void window_activity(const char *note)
{
    note = window_patience_note(note); /* a device that compiles at a first draw */
    if (note != NULL) {
        ico_diag_set_activity("%s", note);
    } else {
        ico_diag_clear_activity();
        card_route_pipeline_made(); /* ChromeOS's Linux: how far this start got */
    }
}

/* The loss bisect (docs/port/RENDER.md, "The loss bisect";
   diag_host.h ico_diag_loss_bisect): the lost frame of the previous run's
   loss dump (the zip's first .rddump, taken out to a file beside it)
   replayed by a renderer of its own on this window, one pass longer each
   time with a wait for the GPU after each (rd.h rd_loss_bisect); that
   renderer is shut down after, the device lost or not, and the game's
   own starts as at any start. Diagnostics only: whatever happens, the
   game starts. user: the game's RdSettings. */
/* the start-up screen's progress function while the bisect creates the
   lost frame's pipelines (rd.h rd_loss_bisect): the same screen and event
   pump as the start-up set's, but never a present on a lost device (the
   bisect reports a loss itself; device_lost_quit's box and dump are the
   game's) */
static int bisect_progress(void *ctx, uint32_t done, uint32_t total)
{
    if (rhi_device_lost()) {
        return 1;
    }
    return window_pipeline_progress(ctx, done, total);
}

static bool bisect_dump_file(const char *zip, char *dump, size_t dumpSize, uint32_t *gw,
                             uint32_t *gh, float *aspect, char *line, size_t size)
{
    return window_bisect_dump_nth(zip, 0, ".rddump", dump, dumpSize, gw, gh, aspect, line, size);
}

/* what the first level found, for the second (window_bisect_step) */
static WindowBisectFirst s_bisect1;

const WindowBisectFirst *window_bisect_first(void)
{
    return &s_bisect1;
}

int window_loss_bisect(const char *zip, char *line, size_t size, void *user)
{
    const RdSettings *game = (const RdSettings *)user;
    char dump[ICO_PATH_MAX + 32];
    uint32_t gw = 0, gh = 0;
    float aspect = 0.0f;
    RdLossBisect b;

    memset(&s_bisect1, 0, sizeof(s_bisect1));
    if (!bisect_dump_file(zip, dump, sizeof(dump), &gw, &gh, &aspect, line, size)) {
        return ICO_DIAG_BISECT_NOT_RUN;
    }
    /* the frame's own size and aspect, the game's other settings */
    RdSettings rs = *game;
    rs.aspect = aspect;
    rd_set_activity_fn(window_activity);
    if (!rd_init(gw, gh, &rs, window_sdl())) {
        snprintf(line, size, "the renderer did not start (the lines above say why)");
        ico_remove(dump);
        return ICO_DIAG_BISECT_NOT_RUN;
    }
    /* the frame's pipelines compile on worker threads behind the
       start-up screen, which takes the window's events */
    static PipeScreen screen;
    rd_set_pipeline_progress(bisect_progress, &screen);
    rd_loss_bisect(dump, &b);
    /* the last step, with the renderer still up: the two frames of the zip
       back to back with no wait between them, as the game's pictures
       overlap (the passes above each wait for the GPU, so they never do) */
    RdLossOverlap ov;
    const bool overlapRan = window_bisect_overlap(zip, dump, &b, gw, gh, &ov);

    rd_set_pipeline_progress(NULL, NULL);
    ico_diag_set_pipelines(0, 0, 0);
    rd_shutdown();
    ico_remove(dump);
    fprintf(stderr,
            "window: loss bisect: frame %u, %u passes, %u replays in %.1f s; the bisect's "
            "renderer is shut down\n",
            (unsigned)b.frame, (unsigned)b.passes, (unsigned)b.replays, b.ms / 1000.0);
    if (overlapRan && ov.result == RD_BISECT_LOST) {
        /* no pass to narrow (the second level has nothing to replay draw by
           draw: s_bisect1 stays empty) */
        snprintf(line, size,
                 "pass by pass with a wait after each, the whole frame (%u passes) did not lose "
                 "the device, but frames %u%s%u replayed back to back %u times with no wait "
                 "between them lost it%s (the game's pictures overlap like that)",
                 (unsigned)b.passes, (unsigned)ov.beforeFrame,
                 ov.beforeFrame ? " and " : " (alone) ", (unsigned)ov.lostFrame,
                 (unsigned)ov.rounds, ov.lostAt ? "" : ", at the wait after the last");
        return ICO_DIAG_BISECT_LOST;
    }
    switch (b.result) {
    case RD_BISECT_LOST:
        s_bisect1.pass = b.pass;
        s_bisect1.draws = b.draws;
        s_bisect1.passes = b.passes;
        if (b.next[0] != '\0') {
            fprintf(stderr,
                    "window: loss bisect: the replay stopped as %s began (drawing nothing "
                    "in it)\n",
                    b.next);
        }
        snprintf(line, size, "%s", b.line);
        return ICO_DIAG_BISECT_LOST;
    case RD_BISECT_CLEAN:
        snprintf(line, size,
                 "the whole frame (%u passes) ran one more pass at a time without losing the "
                 "device%s",
                 (unsigned)b.passes,
                 overlapRan ? "; then the frames back to back with no wait between them "
                              "(overlapping like the game's pictures) did not lose it either"
                            : "; the overlap step did not run (the lines above say why)");
        return ICO_DIAG_BISECT_CLEAN;
    default:
        snprintf(line, size, "%s", b.line);
        return ICO_DIAG_BISECT_NOT_RUN;
    }
}

/* One step of the loss bisect's second level (diag_host.h
   IcoBisect2StepFn): the lost frame taken out of the zip again, a renderer
   of its own (rd_init; NOINIT when it does not start: the step runs again
   at the next start), the progress screen on it before the replay (never
   on a lost device), the replay with the step's draw window
   (rd_loss_bisect_step), then that renderer shut down, the device lost or
   not. */
int window_bisect_step(const char *zip, uint32_t pass, uint32_t number, const RdBisectStep *step,
                       RdBisectKey *key, char *note, size_t noteSize, double *ms, void *user)
{
    const RdSettings *game = (const RdSettings *)user;
    const Uint64 t0 = SDL_GetTicksNS();
    char dump[ICO_PATH_MAX + 32], phase[64];
    uint32_t gw = 0, gh = 0;
    float aspect = 0.0f;
    RdLossStep o;

    if (!bisect_dump_file(zip, dump, sizeof(dump), &gw, &gh, &aspect, note, noteSize)) {
        return ICO_DIAG_BISECT2_NOT_RUN;
    }
    RdSettings rs = *game;
    rs.aspect = aspect;
    rd_set_activity_fn(window_activity);
    if (!rd_init(gw, gh, &rs, window_sdl())) {
        ico_remove(dump);
        *ms = (double)(SDL_GetTicksNS() - t0) / 1e6;
        return ICO_DIAG_BISECT2_NOINIT;
    }
    snprintf(phase, sizeof(phase), "Checking the graphics problem (step %u of %u)",
             (unsigned)number, (unsigned)RD_BISECT_PLAN_STEPS);
    if (!rhi_device_lost()) {
        window_progress_present_notes("Starting ICO", phase,
                                      (int)(number * 100u / RD_BISECT_PLAN_STEPS), 0, NULL, NULL);
    }
    static PipeScreen screen;
    rd_set_pipeline_progress(bisect_progress, &screen);
    rd_loss_bisect_step(dump, pass, step->drawFirst, step->drawLast, step->filter, step->arg, &o);
    rd_set_pipeline_progress(NULL, NULL);
    ico_diag_set_pipelines(0, 0, 0);
    rd_shutdown();
    ico_remove(dump);
    *ms = (double)(SDL_GetTicksNS() - t0) / 1e6;
    if (o.result == RD_BISECT_NOT_RUN) {
        snprintf(note, noteSize, "%s", o.line);
        return ICO_DIAG_BISECT2_NOT_RUN;
    }
    memset(key, 0, sizeof(*key));
    key->valid = o.note.valid;
    key->vu = o.note.vu;
    key->skinned = o.note.skinned;
    key->vs = o.note.vs;
    key->clip = o.note.clip;
    key->tex = o.note.tex;
    rd_draw_note_text(&o.note, note, noteSize);
    return o.result == RD_BISECT_LOST ? ICO_DIAG_BISECT2_LOST : ICO_DIAG_BISECT2_CLEAN;
}

bool window_loss_bisect_start(bool retryNone, RdSettings *rs,
                              void (*setenv_fn)(const char *name, const char *value))
{
    /* the previous run lost the device and left its loss dump: the pass
       that loses it, found before the game starts (once). Only on a start
       with the player's own blending and backend: a restart step's run
       (the fixed-function blend, or Direct3D 12 after Vulkan) would replay
       the frame on another path than the one that lost it, and a loss it
       reproduced would add a GPU reset to the restart chain */
    bool bisectLost = false;
    {
        char logs[ICO_PATH_MAX], st[ICO_PATH_MAX + 32];

        if (ico_host_logs_dir(logs, sizeof(logs)) == 0 &&
            ico_path_join(st, sizeof(st), logs, "loss-bisect.txt") == 0) {
            ico_diag_loss_bisect2_path(st);
        }
    }
    /* the bisect's renderers replay under what the lost start ran (the
       loss ladder's row one less than this start's: rhi_tile_rule.h), this
       start's row back after them (diag_host.c loss_ladder_export) */
    const unsigned lossRow = ico_diag_startup_loss_row();
    char lossRowText[16];
    snprintf(lossRowText, sizeof(lossRowText), "%u", lossRow > 1u ? lossRow - 1u : 0u);
    setenv_fn("ICO_LOSS_ROW", lossRow > 1u ? lossRowText : "");
    if (retryNone && ico_diag_loss_bisect2_pending()) {
        /* the second level a start before left unfinished goes first; a
           newer loss dump stays in logs */
        if (ico_diag_loss_dump() != NULL) {
            ico_diag_log("ico_pc: loss bisect: the unfinished one goes first; the loss dump %s "
                         "stays in logs",
                         ico_diag_loss_dump());
        }
        const int r2 =
            ico_diag_loss_bisect2(NULL, 0, 0, 0, window_bisect_step, rs, WINDOW_BISECT2_BUDGET_MS);
        bisectLost = r2 == ICO_DIAG_BISECT2_LOST || r2 == ICO_DIAG_BISECT2_NOINIT;
    } else if (ico_diag_loss_dump() != NULL) {
        if (retryNone) {
            char zip[ICO_PATH_MAX + 32];

            snprintf(zip, sizeof(zip), "%s", ico_diag_loss_dump());
            bisectLost = ico_diag_loss_bisect(window_loss_bisect, rs) == ICO_DIAG_BISECT_LOST;
            if (bisectLost && window_bisect_first()->pass > 0 && window_bisect_first()->draws > 0) {
                /* the pass drew: the second level narrows it to the draw,
                   in this start (a renderer of its own a step) */
                (void)ico_diag_loss_bisect2(zip, window_bisect_first()->pass,
                                            window_bisect_first()->draws,
                                            window_bisect_first()->passes, window_bisect_step, rs,
                                            WINDOW_BISECT2_BUDGET_MS);
            }
        } else {
            ico_diag_log("ico_pc: loss bisect: not run (this start changed the blending or "
                         "backend after the loss); the loss dump stays in logs: %s",
                         ico_diag_loss_dump());
        }
    }
    snprintf(lossRowText, sizeof(lossRowText), "%u", lossRow);
    setenv_fn("ICO_LOSS_ROW", lossRow ? lossRowText : "");
    return bisectLost;
}
