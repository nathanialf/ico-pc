/*
 * port/platform/window_pictures.c
 *
 * The window's pictures (window_pictures.h): F12's frame dump, Settings'
 * picture for a bug report, an rc build's Share a bug report, photo mode's
 * captures and a save state's picture.  Moved out of window_host.c as they
 * were (window_host.c is at its file size gate).
 */
#include "window_pictures.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "diag_host.h"
#include "dump_auto.h"
#include "dump_zip.h"
#include "gpu_access_linux.h"
#include "host_config.h"
#include "host_fs.h"
#include "host_loop.h"
#include "hotkeys.h"
#include "input_record.h"
#include "photo_mode.h"
#include "photo_ui.h"
#include "rd.h"
#include "rd_read_site.h" /* rd_read_display_here */
#include "settings_dumps.h"
#include "state.h"
#include "trace_host.h"
#include "ui_fps.h"
#include "../game/capsule.h" /* the replay capsule's state for a report */
#include "upscale_pictures.h"
#include "window_blended.h"
#include "window_present.h"
#include "window_shot_note.h"
#if ICO_RC_TOOLS && defined(__ANDROID__)
#include "android/host_android.h"
#include "share_report.h"
#include "strings.h"
#include "window_capture.h"
#endif

/* the presentation loop's state, window_present.c's (window_present.h) */
#define s_pres g_windowPres

/* F12's dump (port/render/rd_dump.c; rd.h does not declare it) */
bool rd_dump_on_demand(const char *dumpPath, const char *pngPath);

/* picture limit for the bug-report capture: the presented picture goes in
   the zip at most this wide (rd_capture_presented_max box-downscales it): a
   1920 x 1080 PNG is ~6.2 MB stored, less in the zip */
#define REPORT_PICTURE_MAX_W 1920u

/* F12's files are written and its presented picture is not yet: the notice
   that names the folder waits for it, so it is not in that picture */
static int s_savedNotice;

void dumps_folder_tell(void)
{
    char pref[ICO_PATH_MAX], dir[ICO_PATH_MAX];
    int hidden = 0;

    ico_host_pref_dir(pref, sizeof(pref));
    if (ico_path_join(dir, sizeof(dir), pref, "dumps") != 0) {
        fprintf(stderr, "window: the dumps folder under %s has no usable path\n", pref);
        return;
    }
#if ICO_GPU_ACCESS_BUILD
    hidden = ico_gpu_access_files_hidden(ico_gpu_access_current(), dir);
#endif
    fprintf(stderr, "window: the dumps folder, as the menu and F12's notice name it: %s%s\n", dir,
            hidden ? " (hidden in ChromeOS's Files app: the texts say how to show it)" : "");
    ui_settings_set_dumps_folder(dir, hidden);
}

/* F12, the frame on the screen for a bug report, in <pref>/dumps: a PNG
   and a zip of the rd dump, the tick before's (rd_dump_prev_frame:
   rd_replay_tool --interp rebuilds the pictures between) and the log
   (GitHub takes a .zip, not an .rddump; the PNGs stay loose). The loose
   .rddump is deleted once the zip is written, kept when it fails. With
   --console there is no log file. forReport: Settings' bug-report row
   (the pictures go into the zip too); 2 an rc build's capture (window_capture.h), no bundle */
void frame_dump(int forReport)
{
    char pref[ICO_PATH_MAX], dir[ICO_PATH_MAX], dump[ICO_PATH_MAX], png[ICO_PATH_MAX],
        zip[ICO_PATH_MAX], prev[ICO_PATH_MAX + 8], why[160];
    char stamp[32];
    const time_t now = time(NULL);
    const struct tm *tm = localtime(&now);

    if (tm == NULL || strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", tm) == 0) {
        snprintf(stamp, sizeof(stamp), "unknown");
    }
    ico_host_pref_dir(pref, sizeof(pref));
    if (ico_path_join(dir, sizeof(dir), pref, "dumps") != 0 || ico_make_dir(dir) != 0) {
        fprintf(stderr, "window: F12: no usable dumps folder under %s\n", pref);
        return;
    }
    if (ico_frame_dump_paths(dir, stamp, ico_host_vsync_count(), dump, sizeof(dump), png,
                             sizeof(png), zip, sizeof(zip)) != 0) {
        fprintf(stderr, "window: F12: the dumps folder %s is too deep for the file names\n", dir);
        return;
    }
    /* a picture for a report, F12's or Settings': the replay capsule's state
       to disk at the next poll (capsule.h; the rc build's own captures not) */
    if (forReport != 2) {
        ico_state_anchor_write(forReport ? "a picture for a bug report" : "F12's frame dump");
    }
    const int ok = rd_dump_on_demand(dump, png);
    /* the tick before, <name>-prev.rddump (none when it is not the tick
       right before, or not closed) */
    const size_t stem = strlen(dump) > 7 ? strlen(dump) - 7 : 0;
    snprintf(prev, sizeof(prev), "%.*s-prev.rddump", (int)stem, dump);
    const int havePrev = ok && rd_dump_prev_frame(prev);
    /* the picture as presented, frame-<stamp>-present.png, at the next
       present (the .png above is the whole DISPLAY frame, which at 16:9 is
       wider than the window's picture; tools/native_frame_check.py reads
       that one) */
    s_pres.reportZip[0] = '\0';
    if (ico_frame_present_path(dir, stamp, s_pres.presentPng, sizeof(s_pres.presentPng)) == 0 &&
        !(forReport ? rd_capture_presented_max(s_pres.presentPng, REPORT_PICTURE_MAX_W)
                    : rd_capture_presented(s_pres.presentPng))) {
        fprintf(stderr, "window: F12: the presented picture could not be armed\n");
        s_pres.presentPng[0] = '\0';
    }
    s_pres.presentInfoPending = s_pres.presentPng[0] != '\0';
    ico_upscale_pictures_arm(s_pres.presentPng, forReport); /* issue 203 */
    s_pres.presentInfoHave = 0;
    s_pres.presentDumpFrame = rd_frame_number();
    s_pres.presentDumpPrev = 0;
    /* the recording up to this moment, for the same report */
    ico_input_record_flush();
    /* the zip is made after the dump is closed; with --console the log
       "path" is not a file, so the zip holds the dump alone */
    int zr = -1;

    snprintf(why, sizeof(why), "no dump");
    if (ok) {
        ico_host_log_flush();
        zr = ico_frame_dump_zip(zip, dump, havePrev ? prev : NULL, ico_diag_log_path(), why,
                                sizeof(why));
    }
    s_pres.presentDumpPrev = havePrev && zr >= 0;
    if (zr >= 0) {
        window_shot_note(dump, zip); /* scene.txt: the zoom, the rates, the characters */
    }
    if (forReport == 1 && zr >= 0) {
        /* the run's automatic zips still on disk, so one attachment brings
           them (the slow-scene and skin-check zips stay on a phone) */
        char bl[320];

        (void)ico_dump_auto_bundle(zip, bl, sizeof(bl));
        fprintf(stderr, "window: bug report: %s\n", bl);
    }
    if (forReport && zr >= 0 && s_pres.presentPng[0] != '\0') {
        snprintf(s_pres.reportZip, sizeof(s_pres.reportZip), "%s", zip);
    }
    if (zr < 0) {
        fprintf(stderr, "window: dump: zip not written: %s%s\n", why,
                ok ? "; the .rddump is kept" : "");
    }
    /* the next present's own frame when drawn between the ticks (issue
       163), the zip's third .rddump (rd_replay_tool takes the first two) */
    const int blended = window_blended_arm(dump, zr >= 0 && s_pres.presentDumpPrev ? zip : NULL);
    fprintf(stderr, "window: F12 at vsync %u, Main tick %u, frame %u: %s %s%s%s (%s%s)\n",
            ico_host_vsync_count(), ico_host_main_ticks(), (unsigned)rd_frame_number(),
            ok ? "wrote" : "could not write all of", png, zr >= 0 ? " and " : "",
            zr >= 0 ? zip : "",
            havePrev ? "with the tick before: rd_replay_tool --interp rebuilds the pictures between"
                     : "without the tick before",
            blended ? "; the next present's frame if between the ticks" : "");
    ui_fps_gap(); /* the time it held the window */
    if (forReport == 0 && ok) {
        /* on the screen after the presented picture (photo_pump), at once
           when none was armed */
        s_savedNotice = s_pres.presentPng[0] != '\0';
        if (!s_savedNotice) {
            ui_settings_dumps_saved();
        }
    }
    if (forReport) {
        fprintf(stderr, "window: bug report: %s\n",
                s_pres.reportZip[0] != '\0'
                    ? "the presented picture goes into the zip when it is written (at most 1920 "
                      "px wide)"
                    : "the zip or the picture was not made, the zip has no picture");
    }
}

/* Settings > Save a picture for a bug report (the Main page; settings.h
   ui_settings_set_frame_dump_handler): F12's dump 3 s after the press,
   time to leave the menu, from the pump (report_picture_pump). A phone has
   no F12; the zip lands in the same dumps folder. */
static Uint64 s_reportDumpAt;

void report_picture_arm(void)
{
    s_reportDumpAt = SDL_GetTicksNS() + 3000000000ull;
}

void report_picture_pump(void)
{
#if ICO_RC_TOOLS && defined(__ANDROID__)
    if (window_capture_due()) {
        frame_dump(2);
        window_capture_taken();
    }
#endif
    if (s_reportDumpAt == 0 || SDL_GetTicksNS() < s_reportDumpAt) {
        return;
    }
    s_reportDumpAt = 0;
    fprintf(stderr, "window: the picture for a bug report (Settings, 3 s after the press):\n");
    frame_dump(1);
}

#if ICO_RC_TOOLS && defined(__ANDROID__)
/* Settings > Share a bug report (the Main page, an rc build's row alone:
   ICO_RC_TOOLS; settings.h ui_settings_set_share_report_handler): the
   report's files (share_report.h: the log, the run before's, this run's
   dump zips and the newest presented picture, the newest report zip) to the system's
   share menu (host_android.c ico_android_share_files), from the pump on
   SDL's main thread, whose JNI environment the call takes.  The files
   folder is out of reach on a phone without a computer.  The line naming
   the files is logged and the log flushed first, so the log shared holds
   it. */
static int s_shareArmed;
static Uint64 s_shareAt;

void share_report_arm(void)
{
    s_shareArmed = 1;
    /* the replay capsule's state to disk first (capsule.h); the pump waits
       for it, at most 10 s */
    ico_state_anchor_write("Share a bug report");
    s_shareAt = SDL_GetTicksNS();
}

void share_report_pump(void)
{
    static IcoShareReport s_files;
    char logs[ICO_PATH_MAX], pref[ICO_PATH_MAX], dumps[ICO_PATH_MAX], names[768], why[256];
    const char *paths[ICO_SHARE_REPORT_SLOTS];

    if (!s_shareArmed) {
        return;
    }
    if (ico_state_anchor_busy() && SDL_GetTicksNS() - s_shareAt < 10000000000ull) {
        return; /* the capsule's state still being written */
    }
    s_shareArmed = 0;
    if (ico_host_logs_dir(logs, sizeof(logs)) != 0) {
        logs[0] = '\0';
    }
    ico_host_pref_dir(pref, sizeof(pref));
    if (ico_path_join(dumps, sizeof(dumps), pref, "dumps") != 0) {
        dumps[0] = '\0';
    }
    ico_share_report_collect_run(logs, dumps, window_capture_run_start(), &s_files);
    (void)ico_share_report_add_capsule(&s_files, ico_state_dir());
    (void)ico_share_report_add_cut_watch(&s_files, logs); /* the rc's cut watch */
    ico_share_report_names(&s_files, names, sizeof(names));
    fprintf(stderr, "window: share: %d files offered (%s)\n", s_files.count, names);
    if (s_files.count == 0) {
        fprintf(stderr, "window: share: nothing to share (no log, dump or report in %s, %s)\n",
                logs[0] ? logs : "no logs folder", dumps[0] ? dumps : "no dumps folder");
        return;
    }
    ico_host_log_flush();
    for (int i = 0; i < s_files.count; i++) {
        paths[i] = s_files.path[i];
    }
    if (ico_android_share_files(ui_str(UI_STR_OPT_SHARE_REPORT), paths, s_files.count, why,
                                sizeof(why)) != 0) {
        fprintf(stderr, "window: share: the share menu did not open: %s\n", why);
    }
}
#endif

/* Cross in photo mode: the picture shown at the next present into
   <pref>/<[photo] png_dir>/ico-<time>.png (rd_capture_presented); the
   result comes back at a later pump (photo_pump) */
static void photo_capture(void)
{
    static char lastName[64];
    static int seq;
    char pref[ICO_PATH_MAX], dir[ICO_PATH_MAX], path[ICO_PATH_MAX], name[64];
    const time_t now = time(NULL);
    const struct tm *tm = localtime(&now);
    struct tm zero;

    if (tm == NULL) {
        memset(&zero, 0, sizeof(zero));
        tm = &zero;
    }
    ico_photo_file_name(name, sizeof(name), tm->tm_year + 1900, tm->tm_mon + 1, tm->tm_mday,
                        tm->tm_hour, tm->tm_min, tm->tm_sec, 1);
    /* two captures in one second: -2, -3, ... */
    if (strcmp(name, lastName) == 0) {
        ico_photo_file_name(name, sizeof(name), tm->tm_year + 1900, tm->tm_mon + 1, tm->tm_mday,
                            tm->tm_hour, tm->tm_min, tm->tm_sec, ++seq);
    } else {
        snprintf(lastName, sizeof(lastName), "%s", name);
        seq = 1;
    }
    ico_host_pref_dir(pref, sizeof(pref));
    if (ico_path_join(dir, sizeof(dir), pref, ico_photo_png_dir()) != 0 || ico_make_dir(dir) != 0 ||
        ico_path_join(path, sizeof(path), dir, name) != 0) {
        fprintf(stderr, "photo: no usable folder %s under %s\n", ico_photo_png_dir(), pref);
        ui_photo_capture_done(0, name);
        return;
    }
    if (!rd_capture_presented(path)) {
        fprintf(stderr, "photo: the capture could not be armed (%s)\n", path);
        ui_photo_capture_done(0, name);
    }
}

/* Cross in photo mode arms a capture of the next present
   (the paused game draws from the photo camera itself, port/game/
   photo_view.c); the captures' results become a popup */
void photo_pump(void)
{
    if (ico_photo_active()) {
        while (ico_photo_take_capture()) {
            photo_capture();
        }
    }
    window_blended_pump();       /* F12's blended present's frame into its zip */
    ico_upscale_pictures_pump(); /* the upscaler's pictures that came later */
    {
        char path[ICO_PATH_MAX];
        const int r = rd_capture_result(path, sizeof(path));

        if (r != 0) {
            ui_fps_gap(); /* the PNG written here */
            const char *base = strrchr(path, '/');
#ifdef _WIN32
            const char *b2 = strrchr(path, '\\');

            base = b2 != NULL && (base == NULL || b2 > base) ? b2 : base;
#endif
            if (s_pres.presentPng[0] != '\0' && strcmp(path, s_pres.presentPng) == 0) {
                /* F12's presented picture: no photo popup.  The capture is
                   taken by the first present after F12 armed it, and this
                   pump can follow several more presents, so the present it
                   names is the one present_once noted then; without one
                   (interpolation off: rd_end_frame's present in the step
                   before this pump) the last present, which is it */
                RdPresentInfo pi;
                const int have = s_pres.presentInfoHave ? (pi = s_pres.presentInfo, 1)
                                                        : rd_last_present_info(&pi);
                char what[192] = "";

                if (have && pi.frame == s_pres.presentDumpFrame && pi.keep) {
                    /* a keep frame's present shows DISPLAY again: nothing
                       interpolated to rebuild */
                    snprintf(what, sizeof(what),
                             " (the present of frame %u at alpha %.9g, keep 1: the picture shown "
                             "again)",
                             pi.frame, (double)pi.alpha);
                } else if (have && pi.frame == s_pres.presentDumpFrame && s_pres.presentDumpPrev) {
                    snprintf(what, sizeof(what),
                             " (the present of frame %u at alpha %.9g, keep 0: rd_replay_tool "
                             "--interp %.9g rebuilds it from the zip)",
                             pi.frame, (double)pi.alpha, (double)pi.alpha);
                } else if (have && pi.frame == s_pres.presentDumpFrame) {
                    snprintf(what, sizeof(what),
                             " (the present of frame %u at alpha %.9g, keep 0; the zip has no "
                             "tick before to rebuild it from)",
                             pi.frame, (double)pi.alpha);
                } else if (have) {
                    snprintf(what, sizeof(what),
                             " (the present of frame %u at alpha %.9g, a later frame than the "
                             "zip's %u)",
                             pi.frame, (double)pi.alpha, s_pres.presentDumpFrame);
                }
                fprintf(stderr, "window: F12: %s %s%s\n", r > 0 ? "wrote" : "could not write", path,
                        what);
                ico_upscale_pictures_after_present(path, s_pres.reportZip);
                if (s_pres.reportZip[0] != '\0') {
                    char why[160], entry[ICO_PATH_MAX];
                    size_t bytes = 0;
                    const char *b = strrchr(path, '/');
#ifdef _WIN32
                    const char *b2 = strrchr(path, '\\');

                    b = b2 != NULL && (b == NULL || b2 > b) ? b2 : b;
#endif
                    snprintf(entry, sizeof(entry), "%s", b != NULL ? b + 1 : path);
                    why[0] = '\0';
                    if (r > 0 && ico_zip_add_file(s_pres.reportZip, path, entry, why, sizeof(why),
                                                  &bytes) == 0) {
                        fprintf(stderr, "window: bug report: %s (%zu bytes) added to %s\n", entry,
                                bytes, s_pres.reportZip);
                    } else {
                        fprintf(stderr, "window: bug report: the picture is not in %s: %s\n",
                                s_pres.reportZip, r > 0 ? why : "it could not be written");
                    }
                    s_pres.reportZip[0] = '\0';
                }
                s_pres.presentPng[0] = '\0';
                s_pres.presentInfoPending = s_pres.presentInfoHave = 0;
                if (s_savedNotice) {
                    s_savedNotice = 0;
                    ui_settings_dumps_saved();
                }
            } else {
                ui_photo_capture_done(r > 0, base != NULL ? base + 1 : path);
            }
        }
    }
}

/* a save state's picture: the frame shown after the save (state.h) */
void state_thumb_pump(void)
{
    uint32_t w = 0, h = 0;
    uint8_t *px;

    if (!ico_state_wants_thumbnail() || !rd_read_display_here(NULL, &w, &h) ||
        (px = malloc((size_t)w * h * 4)) == NULL) {
        return;
    }
    if (rd_read_display_here(px, &w, &h)) {
        ico_state_thumbnail(px, (int)w, (int)h);
    }
    free(px);
}
