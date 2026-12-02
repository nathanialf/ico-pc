/*
 * port/platform/window_loss.c
 *
 * The window's loss dump and the loss bisect's overlap step (window_loss.h).
 * Their own file because window_host.c is at its file size gate.
 */
#include "window_loss.h"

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
#include "system_log.h" /* the app's own system log lines (Android) */
#include "gsl_faults.h" /* the GPU driver's fault lines in them */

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
