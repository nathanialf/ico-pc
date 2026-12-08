/*
 * port/platform/android/host_android.h
 *
 * The Android side of the host layer (host_android.c): the app's folders
 * (the layout is android_paths.h's), free space, the log mirror and the
 * message box, the screen's density and fold, the file picker. Compiled
 * into libmain.so only.
 */
#ifndef ICO_PLATFORM_HOST_ANDROID_H
#define ICO_PLATFORM_HOST_ANDROID_H

#include <stddef.h>
#include "android_paths.h"
#include "thermal_text.h"

/* The logcat tag of every line the program writes there. */
#define ICO_ANDROID_LOG_TAG "ico-pc"

/* The host program's main (main_host.c), run by SDL_main
   (main_android.c) on a thread with a large stack; the end-of-run steps
   (ico_host_shutdown, host_loop.h) have run when it returns. */
int ico_host_main(int argc, char **argv);

/* The layout from SDL's folders, worked out once (the files folder is made
   if missing): the external files folder when the shared storage is
   writable, else the internal one; the cache folder for the pipeline
   cache. NULL when neither folder is known or a path would not fit. */
const IcoAndroidPaths *ico_android_paths(void);

/* The disc is known (main_host.c): the layout's texture pack folder
   becomes textures/<serial>/replacements, made if missing. 0, or -1. */
int ico_android_select_serial(const char *serial);
/* The files folder (where everything the port writes lives) and the cache
   folder; 0, or -1 with out emptied. */
int ico_android_files_dir(char *out, size_t size);
int ico_android_cache_dir(char *out, size_t size);
/* Bytes free to the app on the file system holding dir (statvfs), -1 when
   unknown. */
long long ico_android_free_bytes(const char *dir);

/* Sends stdout and stderr (fds 1 and 2) through a pipe whose reader, an SDL
   thread, appends every byte to log_path (opened O_APPEND) and every line to
   logcat (tag "ico-pc", ANDROID_LOG_INFO). 0, or -1 with the streams left
   as they were. */
int ico_android_log_mirror_start(const char *log_path);
/* Everything written to fds 1 and 2 before the call is in the file when it
   returns (before _exit). A no-op without the mirror. */
void ico_android_log_mirror_flush(void);
/* The same for the end of a crash (diag_host.h ico_diag_set_fatal_ui):
   no stdio, and the mirror's lock only if it comes within half a second
   (the crashing thread may be the reader). */
void ico_android_log_mirror_try_flush(void);

/* The log thread's own cost since the last take (port/platform/log_cost.h):
   its file writes (one a chunk read from the pipe), their ms and the
   longest with the first words of the chunk, those of
   ICO_LOG_MIRROR_SLOW_MS or more one by one (the first
   ICO_LOG_MIRROR_SLOW_KEEP; monotonic ms, ico_thread_now_ms's clock), its
   logcat writes' ms, the bytes read, the most bytes found waiting in the
   pipe and the pipe's size.  Kept under a spinlock of its own (never the
   mirror's lock, which is held through the file write): a take never waits
   for a write. */
#define ICO_LOG_MIRROR_SLOW_MS 8.0
#define ICO_LOG_MIRROR_SLOW_KEEP 32

typedef struct IcoLogMirrorStats {
    unsigned long long bytes;
    unsigned writes, slow, slowN;
    double writeMs, longestMs, logcatMs;
    char longestFamily[48];
    double slowT0[ICO_LOG_MIRROR_SLOW_KEEP], slowT1[ICO_LOG_MIRROR_SLOW_KEEP];
    unsigned pipeMax, pipeCap; /* bytes; pipeCap 0 not known */
} IcoLogMirrorStats;

/* 0 and *out filled (then emptied, the pipe's size kept), -1 without the
   mirror */
int ico_android_log_mirror_take(IcoLogMirrorStats *out);
/* A function the log thread calls about once every ICO_LOG_MIRROR_TICK_MS
   (its poll wakes for it), outside the mirror's lock: the window's asks
   that must not run on the game thread (window_stall.c: the thermal state
   by JNI, /proc).  NULL stops it.  The log thread is an SDL thread, so
   SDL_GetAndroidJNIEnv attaches it.  _running: 1 when the log thread
   exists (the mirror started), so a tick set will run */
#define ICO_LOG_MIRROR_TICK_MS 1000.0
void ico_android_log_mirror_set_tick(void (*tick)(void));
int ico_android_log_mirror_running(void);
/* The error box for the end of a crash or the watchdog (diag_host.h
   ico_diag_set_fatal_ui): ico_android_message_box without stdio. */
void ico_android_fatal_box(const char *text);

/* A blocking message box (SDL_ShowSimpleMessageBox, which works before
   SDL_Init) titled "ICO PC"; the text also goes to logcat. */
void ico_android_message_box(const char *text, int error);
/* The same with buttons (SDL_ShowMessageBox, error style, over the SDL
   window given, or none): labels[0..count-1] (at most 4) left to right;
   enter is the one Enter chooses, quit the one Escape chooses.  Blocks
   until one is picked and returns its index; quit when the box cannot be
   shown. */
int ico_android_message_box_buttons(void *window, const char *text, const char *const *labels,
                                    int count, int enter, int quit);

/* Vibrates the phone (IcoActivity.vibrate) at amplitude 1 to 255 for ms
   milliseconds; amplitude 0 stops it. Must be called on SDL's main thread
   (the host loop's), the thread SDL_GetAndroidJNIEnv answers for. Does
   nothing when the phone has no vibrator or the call is not available. */
void ico_host_vibrate(int amplitude, int ms);

/* Sets the recents card's (task switcher's) icon from the PNG at pngPath
   (IcoActivity.setTaskIcon).  Returns 1 when the activity took it (and logs
   `window: icon: the recents card is set from <path>`), else 0 with the
   reason logged (`window: icon: <reason>`).  Must be called on SDL's main
   thread, as ico_host_vibrate. */
int ico_android_task_icon(const char *pngPath);

/* The phone's thermal state and screen recording (IcoActivity.thermalHeadroom,
   thermalStatus and the two listeners' last pushes, issue 123;
   thermal_text.h): the headroom and status asked of the Java side now, the
   status from the last push when it cannot be asked, the recording state
   from the last push (-1 never). Anything not reported is thermal_text.h's
   "none". *why, when not NULL, gets the words for the block line's "not
   available (...)". Must be called on SDL's main thread, as
   ico_host_vibrate. A Java side without the methods costs one failed
   lookup, then nothing. */
ThermalState ico_host_thermal(const char **why);

/* The system's game mode (IcoActivity.gameMode: GameManager.getGameMode,
   Android 12 and later), for the performance hints' line only: 0
   unsupported, 1 standard, 2 performance, 3 battery, 4 custom; -1 before
   Android 12; -2 the call could not be made.  On SDL's main thread, as
   ico_host_vibrate. */
int ico_android_game_mode(void);

/* The system told the game is in play (IcoActivity.gameStatePlay:
   GameManager.setGameState(not loading, gameplay that may be interrupted),
   Android 13 and later), once at the window's open: -1 before Android 13,
   -2 the call failed, else 1, plus 2 when the system offers the sustained
   performance mode (read for the line only, never asked for) */
int ico_android_game_state_play(void);

/* Whether Android 12's Java hint manager makes a hint session
   (IcoActivity.hintProbe: PerformanceHintManager.createHintSession for the
   calling thread, closed at once; API 31 and 32, where the NDK's calls are
   absent), once at the window's open for the log: the preferred update rate
   in microseconds (at least 1) when it made one, 0 when it made none, -1
   before API 31, -2 the call failed */
int ico_android_hint_probe(void);

/* The display the activity is on (IcoActivity.displayModes, Android 11 and
   later), for the frame rate pin under Uncapped (window_display_rate.c):
   up to cap floats into out, the current mode's physical width and
   height, the display's refresh rate (Display.getRefreshRate, the rate
   SDL's Java side reads), then each supported mode's width, height and
   rate.
   Returns the floats copied (the array's length when it fits), -1 when the
   list could not be read (before Android 11, no method, a Java exception,
   no display).  On SDL's main thread, as ico_host_vibrate. */
int ico_android_display_modes(float *out, int cap);
/* The battery (IcoActivity.batteryState: BatteryManager's current and
   level, the sticky battery broadcast's voltage and status), read only,
   for the log where /sys/class/power_supply is not readable (window_stall.c,
   power_read.h power_from_android): out[0] the current in uA (INT_MIN
   none), out[1] the voltage in mV, out[2] the level in %, out[3]
   BATTERY_STATUS_* (each < 0 none).  1 when the call answered, 0 not (no
   method, a Java exception, no activity).  From the log thread, as the
   thermal asks. */
int ico_android_battery(int out[4]);
/* The refresh rate the activity's display listener last reported
   (IcoActivity.watchDisplay: at the start of each visible stretch and at
   every change of the display's rate or mode list), 0 before the first;
   *serial (when not NULL) the reports so far, *ms (when not NULL) SDL's
   ticks in ms (SDL_GetTicks) at the last, *modes (when not NULL) the last
   report's mode list hash.  Any thread. */
float ico_android_display_hz(int *serial, unsigned *ms, int *modes);

/* The screen as the activity last reported it (IcoActivity.sendScreen,
   from the system's window-layout callbacks and every configuration
   change): densityDpi is the screen's density in dots per inch; fold is
   the first hinge or fold the system lists, 0 none, 1 vertical (a
   left/right split), 2 horizontal (top/bottom); halfOpened is 1 when it is
   bent part way, separating 1 when the system says it splits the screen in
   two (a hinge with a gap, or bent part way); l, t, r, b its bounds in the
   window's pixels as the activity sees them, and winW, winH that window's
   size, so the bounds can be scaled to SDL's pixel size. */
typedef struct IcoAndroidScreen {
    int densityDpi, fold, halfOpened, separating, l, t, r, b, winW, winH;
} IcoAndroidScreen;

/* Copies the last report into out (when out is not NULL) and returns how
   many reports came in, 0 when none did yet (out is then left as it is).
   A change of the count tells the window loop to lay the touch controls
   out again: folding or unfolding does not always resize the window. Any
   thread. */
int ico_android_screen(IcoAndroidScreen *out);

/* Logs the APK's assets/VERSION.txt (a relative SDL_IOFromFile path reads
   the assets) to stderr. */
void ico_android_log_version(void);
/* Opens the APK's assets/libmain.syms.gz for the crash report's symbol
   lines (diag_host.h ico_diag_set_symbols_fd); not read until a report. */
void ico_android_open_symbols(void);

/* The app's own file picker (IcoActivity.pickFile, issue 135), not SDL's,
   whose one pending-dialog slot the app cannot clear. The answer comes on
   the activity's thread (Android's main thread, not the game's): uri the
   chosen file's content URI, or NULL; why NULL, or why the picker gave no
   usable answer; both NULL when the picker was closed without a file. The
   strings live for the call only. */
typedef void (*IcoAndroidPickFn)(void *user, int gen, const char *uri, const char *why);

/* Starts the system's document picker (ACTION_OPEN_DOCUMENT, else
   ACTION_GET_CONTENT) for pick number gen, from the game's thread (the JNI
   environment is SDL's for the calling thread). fn(user, gen, ...) is
   called once with its answer, unless a later call replaced the pick
   first: then that answer is logged as late and dropped. The pending pick
   is cleared before fn runs, so fn may start the next one. 0 when the
   picker was started; else -1 with the reason in why and *noApp 1 when no
   app on the device takes either intent (0 when the start failed some
   other way). */
int ico_android_pick_file(int gen, IcoAndroidPickFn fn, void *user, int *noApp, char *why,
                          size_t n);

/* The system's "save as" screen (IcoActivity.createFile:
   ACTION_CREATE_DOCUMENT, CATEGORY_OPENABLE, type mime, name suggested)
   for pick number gen, from the game's thread: the answer is
   ico_android_pick_file's, through the same pending pick (fn with the new
   document's content URI, or NULL), and the result the same: 0 started,
   else -1 with why and *noApp 1 when no app takes the intent. */
int ico_android_create_file(int gen, const char *name, const char *mime, IcoAndroidPickFn fn,
                            void *user, int *noApp, char *why, size_t n);
/* A file descriptor for a content URI a picker answered, opened through
   the content resolver (IcoActivity.openFd: ParcelFileDescriptor's
   detached descriptor) in mode "r", "w" or "wt" (written from the start,
   cut to its new length); the caller closes it. -1 when it cannot be
   opened, the reason's kind logged ("ico_pc: file picker: open <mode>
   failed: <exception>"). On any thread SDL made (the JNI environment is
   SDL's for it). The descriptor may be a pipe: read or write it from the
   start to the end, without seeking. */
int ico_android_open_fd(const char *uri, const char *mode);
/* The name the system shows for a content URI (IcoActivity.displayName,
   OpenableColumns.DISPLAY_NAME) into out: 0, or -1 with out "" when there
   is none. Any thread SDL made. */
int ico_android_display_name(const char *uri, char *out, size_t n);

/* How many times the activity has come back to the front since the process
   started (IcoActivity.onResume). A picker closed without any answer still
   ends in one more resume. */
int ico_android_resume_count(void);

/* ICO_RC_TOOLS: the release candidates' tooling (port/ui/settings.h); 0 in
   every other build, which has none of what follows */
#ifndef ICO_RC_TOOLS
#define ICO_RC_TOOLS 0
#endif
#if ICO_RC_TOOLS
/* An rc build's Share a bug report (window_host.c share_report_pump): the
   n files at paths (UTF-8, under the app's files folder) to the system's
   share menu, titled title, through IcoActivity.shareReport (an
   ACTION_SEND_MULTIPLE chooser of FileProvider content URIs, the provider
   enabled in an rc build's manifest alone).  On SDL's main thread.  0 when
   the menu was asked for, else -1 with the reason in why. */
#if ICO_DIAG179
/* Issue 179's test build: the app started again by itself (the Java side's
   DiagRestart, in that variant alone): 0 when asked for (the process ends
   moments later), else -1 with why */
int ico_android_diag_restart(char *why, size_t n);
#endif
int ico_android_share_files(const char *title, const char *const *paths, int n, char *why,
                            size_t why_size);
#endif

/* The app started again by itself (IcoActivity.restartApp: the launch
   intent in a new task, then this process ends from the UI thread moments
   later): Options > Graphics between Vulkan and OpenGL ES
   (port/platform/gfx_trial.h).  On SDL's main thread, never a game fiber.
   0 when asked; -1 with why. */
int ico_android_restart(char *why, size_t n);

/* A Java exception left pending on the calling thread (a Java call made
   from a game fiber's stack is refused with a StackOverflowError that SDL's
   own calls never clear; left there, it ends the process when the thread
   ends): named and cleared, where says when (the pump, the thread's end).
   Only on the thread's own stack.  1 when there was one; its line the
   first ICO_JNI_PENDING_SAID times. */
#define ICO_JNI_PENDING_SAID 8u
int ico_android_jni_clear_pending(const char *where);

#endif
