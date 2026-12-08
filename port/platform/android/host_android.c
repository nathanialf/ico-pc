/*
 * port/platform/android/host_android.c
 *
 * The Android side of the host layer (host_android.h).
 */
#ifdef __ANDROID__

#define _GNU_SOURCE 1 /* pipe2 */

#include "host_android.h"
#include "diag_host.h"
#include "ico_thread.h" /* ico_thread_now_ms: the log thread's write times */
#include "report.h"
#include "thermal_text.h"
#include <android/asset_manager.h>
#include <android/asset_manager_jni.h>
#include <android/log.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <poll.h>
#include <pthread.h> /* the restart's stack check (pthread_getattr_np) */
#include <sys/ioctl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>
#include <SDL3/SDL.h>
#include <jni.h>

#define LOG_TAG ICO_ANDROID_LOG_TAG

/* --- folders -------------------------------------------------------------- */

static IcoAndroidPaths s_paths;
static int s_paths_state; /* 0 not tried, 1 ready, -1 unavailable */

static void copy_out(char *out, size_t size, const char *s)
{
    size_t n = strlen(s);

    if (size == 0) {
        return;
    }
    if (n >= size) {
        n = size - 1;
    }
    memcpy(out, s, n);
    out[n] = '\0';
}

/* mkdir -p */
static int make_dirs(const char *path)
{
    char buf[ICO_ANDROID_PATH_MAX];
    size_t i, n = strlen(path);

    if (n == 0 || n >= sizeof(buf)) {
        return -1;
    }
    memcpy(buf, path, n + 1);
    for (i = 1; i <= n; i++) {
        if (buf[i] == '/' || buf[i] == '\0') {
            char c = buf[i];

            buf[i] = '\0';
            if (mkdir(buf, 0770) != 0 && errno != EEXIST) {
                return -1;
            }
            buf[i] = c;
        }
    }
    return 0;
}

const IcoAndroidPaths *ico_android_paths(void)
{
    const char *files = NULL;
    const char *cache;

    if (s_paths_state != 0) {
        return s_paths_state > 0 ? &s_paths : NULL;
    }
    s_paths_state = -1;
    if ((SDL_GetAndroidExternalStorageState() & SDL_ANDROID_EXTERNAL_STORAGE_WRITE) != 0) {
        files = SDL_GetAndroidExternalStoragePath();
        if (files != NULL && make_dirs(files) != 0) {
            files = NULL;
        }
    }
    if (files == NULL) {
        __android_log_print(ANDROID_LOG_WARN, LOG_TAG,
                            "the shared storage is not writable; using the app's internal folder");
        files = SDL_GetAndroidInternalStoragePath();
        if (files != NULL && make_dirs(files) != 0) {
            files = NULL;
        }
    }
    cache = SDL_GetAndroidCachePath();
    if (files == NULL || cache == NULL || ico_android_layout(files, cache, NULL, &s_paths) != 0) {
        __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, "no usable files folder (%s, %s): %s",
                            files ? files : "none", cache ? cache : "none", SDL_GetError());
        return NULL;
    }
    /* the texture pack's folder, so the player finds where a pack goes
       (the memory cards' and the log's are made when first written) */
    if (make_dirs(s_paths.textures) != 0) {
        __android_log_print(ANDROID_LOG_WARN, LOG_TAG, "cannot create %s", s_paths.textures);
    }
    s_paths_state = 1;
    return &s_paths;
}

int ico_android_select_serial(const char *serial)
{
    IcoAndroidPaths q;

    if (ico_android_paths() == NULL ||
        ico_android_layout(s_paths.files, s_paths.cache, serial, &q) != 0) {
        return -1;
    }
    s_paths = q;
    if (make_dirs(s_paths.textures) != 0) {
        __android_log_print(ANDROID_LOG_WARN, LOG_TAG, "cannot create %s", s_paths.textures);
    }
    return 0;
}

int ico_android_files_dir(char *out, size_t size)
{
    const IcoAndroidPaths *p = ico_android_paths();

    copy_out(out, size, p != NULL ? p->files : "");
    return p != NULL ? 0 : -1;
}

int ico_android_cache_dir(char *out, size_t size)
{
    const IcoAndroidPaths *p = ico_android_paths();

    copy_out(out, size, p != NULL ? p->cache : "");
    if (p != NULL) {
        make_dirs(p->cache);
    }
    return p != NULL ? 0 : -1;
}

long long ico_android_free_bytes(const char *dir)
{
    struct statvfs s;

    if (dir == NULL || statvfs(dir, &s) != 0) {
        return -1;
    }
    return (long long)s.f_bavail * (long long)s.f_frsize;
}

/* --- the log mirror ----------------------------------------------------- */

static int s_pipe_r = -1;
static int s_log_fd = -1;
static SDL_Mutex *s_mirror_lock;
static char s_line[1024];
static size_t s_line_len;
/* the log thread's own cost (host_android.h ico_android_log_mirror_take) */
static SDL_SpinLock s_statLock;
static IcoLogMirrorStats s_stat;

/* the first words of a chunk, up to the second ':' (the line's family:
   "window: perf classes", "rd: GPU clock") */
static void chunk_family(const char *b, size_t n, char *out, size_t size)
{
    size_t k = 0;
    int colons = 0;

    while (k < n && k + 1 < size && b[k] != '\n') {
        if (b[k] == ':' && ++colons == 2) {
            break;
        }
        out[k] = b[k];
        k++;
    }
    out[k] = '\0';
}

static void logcat_line(void)
{
    s_line[s_line_len] = '\0';
    __android_log_write(ANDROID_LOG_INFO, LOG_TAG, s_line);
    s_line_len = 0;
}

/* one chunk read from the pipe: the file whole, logcat a line at a time */
static void mirror_chunk(const char *b, size_t n)
{
    size_t i, off = 0;
    const double t0 = ico_thread_now_ms();

    while (off < n) {
        ssize_t w = write(s_log_fd, b + off, n - off);

        if (w <= 0) {
            break;
        }
        off += (size_t)w;
    }
    const double t1 = ico_thread_now_ms();
    for (i = 0; i < n; i++) {
        if (b[i] == '\n') {
            logcat_line();
        } else if (b[i] != '\r') {
            s_line[s_line_len++] = b[i];
            if (s_line_len == sizeof(s_line) - 1) {
                logcat_line();
            }
        }
    }
    const double t2 = ico_thread_now_ms();
    SDL_LockSpinlock(&s_statLock);
    s_stat.bytes += n;
    s_stat.writes++;
    s_stat.writeMs += t1 - t0;
    s_stat.logcatMs += t2 - t1;
    if (t1 - t0 > s_stat.longestMs) {
        s_stat.longestMs = t1 - t0;
        chunk_family(b, n, s_stat.longestFamily, sizeof(s_stat.longestFamily));
    }
    if (t1 - t0 >= ICO_LOG_MIRROR_SLOW_MS) {
        if (s_stat.slowN < ICO_LOG_MIRROR_SLOW_KEEP) {
            s_stat.slowT0[s_stat.slowN] = t0;
            s_stat.slowT1[s_stat.slowN] = t1;
            s_stat.slowN++;
        }
        s_stat.slow++;
    }
    SDL_UnlockSpinlock(&s_statLock);
}

/* reads what the pipe holds now (non-blocking), under the lock; 0 at its
   end (every writer closed) */
static int mirror_drain(void)
{
    char buf[4096];

    for (;;) {
        int waiting = 0;

        /* what waits in the pipe before this read: a writer waits only
           once it holds the pipe's size */
        if (ioctl(s_pipe_r, FIONREAD, &waiting) == 0 && waiting > 0) {
            SDL_LockSpinlock(&s_statLock);
            if ((unsigned)waiting > s_stat.pipeMax) {
                s_stat.pipeMax = (unsigned)waiting;
            }
            SDL_UnlockSpinlock(&s_statLock);
        }
        ssize_t n = read(s_pipe_r, buf, sizeof(buf));

        if (n > 0) {
            mirror_chunk(buf, (size_t)n);
            continue;
        }
        if (n == 0) {
            return 0;
        }
        return 1; /* EAGAIN (empty for now) or EINTR */
    }
}

/* what is still in the pipe, then a line not yet ended; the caller holds
   s_mirror_lock */
static void mirror_flush_locked(void)
{
    mirror_drain();
    if (s_line_len > 0) {
        logcat_line();
    }
}

/* the log thread's once-a-second work (ico_android_log_mirror_set_tick):
   run outside the mirror's lock, so a slow ask never holds a flush */
static void (*volatile s_tick)(void);

void ico_android_log_mirror_set_tick(void (*tick)(void))
{
    __atomic_store_n(&s_tick, tick, __ATOMIC_RELEASE);
}

int ico_android_log_mirror_running(void)
{
    return s_pipe_r >= 0 && s_mirror_lock != NULL;
}

static int SDLCALL mirror_main(void *user)
{
    struct pollfd pf;
    double tickAt = 0.0;

    (void)user;
    pf.fd = s_pipe_r;
    pf.events = POLLIN;
    for (;;) {
        int more;
        void (*tick)(void) = __atomic_load_n(&s_tick, __ATOMIC_ACQUIRE);

        if (tick != NULL) {
            const double now = ico_thread_now_ms();

            if (now - tickAt >= ICO_LOG_MIRROR_TICK_MS) {
                tickAt = now;
                tick();
            }
        }
        pf.revents = 0;
        const int r = poll(&pf, 1, tick != NULL ? (int)ICO_LOG_MIRROR_TICK_MS : -1);
        if (r == 0) {
            continue; /* the tick's time */
        }
        if (r < 0) {
            if (errno == EINTR) {
                continue;
            }
            break;
        }
        SDL_LockMutex(s_mirror_lock);
        more = mirror_drain();
        SDL_UnlockMutex(s_mirror_lock);
        if (!more || (pf.revents & (POLLERR | POLLNVAL)) != 0) {
            break;
        }
    }
    return 0;
}

int ico_android_log_mirror_start(const char *log_path)
{
    int fds[2];
    SDL_Thread *t;

    if (s_pipe_r >= 0) {
        return 0;
    }
    s_log_fd = open(log_path, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0660);
    if (s_log_fd < 0) {
        return -1;
    }
    s_mirror_lock = SDL_CreateMutex();
    if (s_mirror_lock == NULL || pipe2(fds, O_CLOEXEC) != 0) {
        goto fail;
    }
    fcntl(fds[0], F_SETFL, fcntl(fds[0], F_GETFL) | O_NONBLOCK);
    s_pipe_r = fds[0];
    fflush(stdout);
    fflush(stderr);
    if (dup2(fds[1], 1) < 0 || dup2(fds[1], 2) < 0) {
        close(fds[0]);
        close(fds[1]);
        s_pipe_r = -1;
        goto fail;
    }
    close(fds[1]);
#ifdef F_GETPIPE_SZ
    {
        const int cap = fcntl(fds[0], F_GETPIPE_SZ);

        s_stat.pipeCap = cap > 0 ? (unsigned)cap : 0u;
    }
#endif
    /* each call one write, as on Linux, so lines arrive whole and in order */
    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);
    t = SDL_CreateThread(mirror_main, "ico-log", NULL);
    if (t == NULL) {
        /* the pipe would fill and block the game: give the streams the
           file itself */
        dup2(s_log_fd, 1);
        dup2(s_log_fd, 2);
        close(s_pipe_r);
        s_pipe_r = -1;
        return 0;
    }
    SDL_DetachThread(t);
    return 0;
fail:
    if (s_mirror_lock != NULL) {
        SDL_DestroyMutex(s_mirror_lock);
        s_mirror_lock = NULL;
    }
    close(s_log_fd);
    s_log_fd = -1;
    return -1;
}

void ico_android_log_mirror_flush(void)
{
    if (s_pipe_r < 0 || s_mirror_lock == NULL) {
        return;
    }
    fflush(stdout);
    fflush(stderr);
    /* what the reader already took is written before it lets go of the
       lock; what is still in the pipe is drained here */
    SDL_LockMutex(s_mirror_lock);
    mirror_flush_locked();
    SDL_UnlockMutex(s_mirror_lock);
}

int ico_android_log_mirror_take(IcoLogMirrorStats *out)
{
    if (s_pipe_r < 0) {
        return -1;
    }
    SDL_LockSpinlock(&s_statLock);
    *out = s_stat;
    const unsigned cap = s_stat.pipeCap;
    memset(&s_stat, 0, sizeof(s_stat));
    s_stat.pipeCap = cap;
    SDL_UnlockSpinlock(&s_statLock);
    return 0;
}

void ico_android_log_mirror_try_flush(void)
{
    int i;

    if (s_pipe_r < 0 || s_mirror_lock == NULL) {
        return;
    }
    for (i = 0; i < 50; i++) {
        if (SDL_TryLockMutex(s_mirror_lock)) {
            mirror_flush_locked();
            SDL_UnlockMutex(s_mirror_lock);
            return;
        }
        SDL_Delay(10);
    }
}

/* --- the message box and the version ------------------------------------ */

void ico_android_fatal_box(const char *text)
{
    ico_android_message_box(text, 1);
}

void ico_android_message_box(const char *text, int error)
{
    __android_log_write(error ? ANDROID_LOG_ERROR : ANDROID_LOG_INFO, LOG_TAG, text);
    if (!SDL_ShowSimpleMessageBox(error ? SDL_MESSAGEBOX_ERROR : SDL_MESSAGEBOX_INFORMATION,
                                  "ICO PC", text, NULL)) {
        __android_log_print(ANDROID_LOG_WARN, LOG_TAG, "message box: %s", SDL_GetError());
    }
}

int ico_android_message_box_buttons(void *window, const char *text, const char *const *labels,
                                    int count, int enter, int quit)
{
    SDL_MessageBoxButtonData buttons[4];
    SDL_MessageBoxData box;
    int chosen = quit;

    __android_log_write(ANDROID_LOG_ERROR, LOG_TAG, text);
    if (count < 1 || count > (int)SDL_arraysize(buttons) || quit < 0 || quit >= count ||
        enter < 0 || enter >= count) {
        return quit;
    }
    for (int i = 0; i < count; i++) {
        buttons[i].flags = (i == enter ? SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT : 0) |
                           (i == quit ? SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT : 0);
        buttons[i].buttonID = i;
        buttons[i].text = labels[i];
    }
    SDL_zero(box);
    box.flags = SDL_MESSAGEBOX_ERROR;
    box.window = (SDL_Window *)window;
    box.title = "ICO PC";
    box.message = text;
    box.numbuttons = count;
    box.buttons = buttons;
    if (!SDL_ShowMessageBox(&box, &chosen)) {
        __android_log_print(ANDROID_LOG_WARN, LOG_TAG, "message box: %s", SDL_GetError());
        return quit;
    }
    return chosen >= 0 && chosen < count ? chosen : quit;
}

void ico_android_log_version(void)
{
    SDL_IOStream *io = SDL_IOFromFile("VERSION.txt", "rb");
    char buf[512];
    char *line, *next;
    size_t n;

    if (io == NULL) {
        fprintf(stderr, "ico_pc: no VERSION.txt in the app: %s\n", SDL_GetError());
        return;
    }
    n = SDL_ReadIO(io, buf, sizeof(buf) - 1);
    SDL_CloseIO(io);
    buf[n] = '\0';
    /* the report file's report.txt takes the lines (report.h) */
    ico_report_set_version_text(buf);
    /* "ico-pc <label>", "built <date>", "commit <hash>" */
    for (line = buf; line != NULL && *line != '\0'; line = next) {
        next = strchr(line, '\n');
        if (next != NULL) {
            *next++ = '\0';
        }
        line[strcspn(line, "\r")] = '\0';
        if (line[0] != '\0') {
            fprintf(stderr, "ico_pc: VERSION.txt: %s\n", line);
        }
    }
}

#if ICO_DIAG179
/* issue 179's test build (host_android.h): DiagRestart.restart(activity),
   the class found through the activity's own class loader (a thread SDL
   started cannot FindClass the app's classes) */
int ico_android_diag_restart(char *why, size_t n)
{
    JNIEnv *env = (JNIEnv *)SDL_GetAndroidJNIEnv();
    jobject act = env != NULL ? (jobject)SDL_GetAndroidActivity() : NULL;
    if (env == NULL || act == NULL) {
        snprintf(why, n, "no activity");
        return -1;
    }
    int rc = -1;
    jclass actCls = (*env)->GetObjectClass(env, act);
    jclass classCls = (*env)->FindClass(env, "java/lang/Class");
    jclass loaderCls = (*env)->FindClass(env, "java/lang/ClassLoader");
    jmethodID getLoader =
        classCls ? (*env)->GetMethodID(env, classCls, "getClassLoader", "()Ljava/lang/ClassLoader;")
                 : NULL;
    jmethodID load = loaderCls ? (*env)->GetMethodID(env, loaderCls, "loadClass",
                                                     "(Ljava/lang/String;)Ljava/lang/Class;")
                               : NULL;
    jobject loader = actCls && getLoader ? (*env)->CallObjectMethod(env, actCls, getLoader) : NULL;
    jstring name = (*env)->NewStringUTF(env, "com.defnf.icopc.DiagRestart");
    jclass cls =
        loader && load && name ? (jclass)(*env)->CallObjectMethod(env, loader, load, name) : NULL;
    if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
        cls = NULL;
    }
    jmethodID mid =
        cls ? (*env)->GetStaticMethodID(env, cls, "restart", "(Landroid/app/Activity;)V") : NULL;
    if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
        mid = NULL;
    }
    if (mid) {
        (*env)->CallStaticVoidMethod(env, cls, mid, act);
        if ((*env)->ExceptionCheck(env)) {
            (*env)->ExceptionClear(env);
            snprintf(why, n, "DiagRestart.restart threw");
        } else {
            rc = 0;
        }
    } else {
        snprintf(why, n, "no DiagRestart class in this build");
    }
    jobject refs[] = {actCls, classCls, loaderCls, loader, name, cls};
    for (size_t i = 0; i < sizeof(refs) / sizeof(refs[0]); i++) {
        if (refs[i]) {
            (*env)->DeleteLocalRef(env, refs[i]);
        }
    }
    (*env)->DeleteLocalRef(env, act);
    return rc;
}
#endif

/* The crash report's symbol table (diag_host.h ico_diag_set_symbols_fd):
   assets/libmain.syms.gz, which tools/package_android.sh stores
   uncompressed in the APK, so the asset is a range of the APK file the
   report reads directly with a file descriptor (AAsset_openFileDescriptor64,
   the asset manager from the activity through JNI). Opened here, read only
   by a crash or watchdog report. A debug build has no table: one line. */
void ico_android_open_symbols(void)
{
    JNIEnv *env = (JNIEnv *)SDL_GetAndroidJNIEnv();
    jobject act = env != NULL ? (jobject)SDL_GetAndroidActivity() : NULL;
    jobject jam = NULL;
    AAssetManager *am = NULL;
    AAsset *a = NULL;
    off64_t start = 0, len = 0;
    int fd = -1;

    if (env == NULL || act == NULL) {
        return;
    }
    {
        jclass cls = (*env)->GetObjectClass(env, act);
        jmethodID mid = cls != NULL ? (*env)->GetMethodID(env, cls, "getAssets",
                                                          "()Landroid/content/res/AssetManager;")
                                    : NULL;

        if (mid != NULL) {
            jam = (*env)->CallObjectMethod(env, act, mid);
        }
        if ((*env)->ExceptionCheck(env)) {
            (*env)->ExceptionClear(env);
            jam = NULL;
        }
        if (cls != NULL) {
            (*env)->DeleteLocalRef(env, cls);
        }
    }
    if (jam != NULL) {
        am = AAssetManager_fromJava(env, jam);
    }
    if (am != NULL) {
        a = AAssetManager_open(am, "libmain.syms.gz", AASSET_MODE_UNKNOWN);
    }
    if (a != NULL) {
        fd = AAsset_openFileDescriptor64(a, &start, &len);
        AAsset_close(a);
    }
    if (fd >= 0) {
        ico_diag_set_symbols_fd(fd, (long long)start, (long long)len, 1, "libmain.syms.gz");
    } else {
        fprintf(stderr, "ico_pc: symbols: %s; a crash report's offsets stay as they are\n",
                a == NULL ? "no libmain.syms.gz in the app (a build without one)"
                          : "libmain.syms.gz is compressed in the app and cannot be read directly");
    }
    if (jam != NULL) {
        (*env)->DeleteLocalRef(env, jam);
    }
    (*env)->DeleteLocalRef(env, act);
}

/* --- the phone's vibrator ------------------------------------------------- */

/* Calls the static Java method IcoActivity.vibrate(int ms, int amplitude).
   The JNI environment SDL_GetAndroidJNIEnv returns belongs to the calling
   thread, so this runs only on SDL's main thread (the host loop's, where
   the input layer's rumble is sent). The class comes from the activity
   object, the method id is looked up once (a failed lookup is remembered
   and the call then does nothing), and every local reference is deleted. */
void ico_host_vibrate(int amplitude, int ms)
{
    static jmethodID s_mid;
    static int s_failed;
    JNIEnv *env;
    jobject act;
    jclass cls;

    if (s_failed) {
        return;
    }
    env = (JNIEnv *)SDL_GetAndroidJNIEnv();
    act = env != NULL ? (jobject)SDL_GetAndroidActivity() : NULL;
    if (env == NULL || act == NULL) {
        return;
    }
    cls = (*env)->GetObjectClass(env, act);
    if (cls != NULL) {
        if (s_mid == NULL) {
            s_mid = (*env)->GetStaticMethodID(env, cls, "vibrate", "(II)V");
            if (s_mid == NULL) {
                s_failed = 1;
            }
        }
        if (s_mid != NULL) {
            (*env)->CallStaticVoidMethod(env, cls, s_mid, (jint)ms, (jint)amplitude);
        }
        if ((*env)->ExceptionCheck(env)) {
            (*env)->ExceptionClear(env);
        }
        (*env)->DeleteLocalRef(env, cls);
    } else if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
    }
    (*env)->DeleteLocalRef(env, act);
}

/* --- the recents card's icon (app_icon_window.c) -------------------------- */

/* Calls the static Java method IcoActivity.setTaskIcon(String path) -> String
   (null when the card's icon was started, else the reason), as ico_host_vibrate
   calls its method: on SDL's main thread, the method id looked up once (a
   failed lookup is remembered), every local reference deleted, a pending
   exception cleared.  Logs the outcome; returns 1 when the icon was started. */
int ico_android_task_icon(const char *pngPath)
{
    static jmethodID s_mid;
    static int s_failed;
    JNIEnv *env;
    jobject act;
    jclass cls;
    jstring jpath = NULL;
    jstring answer = NULL;
    char reason[160] = "";
    int ok = 0;

    if (pngPath == NULL || s_failed) {
        return 0;
    }
    env = (JNIEnv *)SDL_GetAndroidJNIEnv();
    act = env != NULL ? (jobject)SDL_GetAndroidActivity() : NULL;
    if (env == NULL || act == NULL) {
        fprintf(stderr, "window: icon: the recents card could not be set (no activity)\n");
        return 0;
    }
    cls = (*env)->GetObjectClass(env, act);
    if (cls != NULL) {
        if (s_mid == NULL) {
            s_mid = (*env)->GetStaticMethodID(env, cls, "setTaskIcon",
                                              "(Ljava/lang/String;)Ljava/lang/String;");
            if (s_mid == NULL) {
                s_failed = 1;
                snprintf(reason, sizeof(reason), "this app has no IcoActivity.setTaskIcon");
            }
        }
        if (s_mid != NULL) {
            jpath = (*env)->NewStringUTF(env, pngPath);
            if (jpath == NULL) {
                snprintf(reason, sizeof(reason), "no memory for the file's name");
            } else {
                answer = (jstring)(*env)->CallStaticObjectMethod(env, cls, s_mid, jpath);
                if ((*env)->ExceptionCheck(env)) {
                    snprintf(reason, sizeof(reason), "a Java exception in setTaskIcon");
                } else if (answer == NULL) {
                    ok = 1;
                } else {
                    const char *s = (*env)->GetStringUTFChars(env, answer, NULL);
                    snprintf(reason, sizeof(reason), "%s", s != NULL ? s : "setTaskIcon failed");
                    if (s != NULL) {
                        (*env)->ReleaseStringUTFChars(env, answer, s);
                    }
                }
            }
        }
    } else {
        snprintf(reason, sizeof(reason), "no activity class");
    }
    if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
    }
    if (answer != NULL) {
        (*env)->DeleteLocalRef(env, answer);
    }
    if (jpath != NULL) {
        (*env)->DeleteLocalRef(env, jpath);
    }
    if (cls != NULL) {
        (*env)->DeleteLocalRef(env, cls);
    }
    (*env)->DeleteLocalRef(env, act);
    if (ok) {
        fprintf(stderr, "window: icon: the recents card is set from %s\n", pngPath);
    } else {
        fprintf(stderr, "window: icon: %s\n", reason);
    }
    return ok;
}

/* --- the phone's thermal state and screen recording (issue 123) ----------- */

/* The static Java methods IcoActivity.thermalHeadroom ()F and thermalStatus
   ()I, called as ico_host_vibrate calls its method: on SDL's main thread
   only (the thread SDL_GetAndroidJNIEnv answers for), the method id looked
   up once, a failed lookup remembered (the app's Java without them, one
   line, then silence), local references deleted, a pending exception
   cleared. Returns 0 when the call could not be made. kind 0 float into
   *f, 1 int into *i. */
static int call_thermal(const char *name, const char *sig, jmethodID *mid, int *failed, int kind,
                        float *f, int *i)
{
    JNIEnv *env;
    jobject act;
    jclass cls;
    int ok = 0;

    if (*failed) {
        return 0;
    }
    env = (JNIEnv *)SDL_GetAndroidJNIEnv();
    act = env != NULL ? (jobject)SDL_GetAndroidActivity() : NULL;
    if (env == NULL || act == NULL) {
        return 0;
    }
    cls = (*env)->GetObjectClass(env, act);
    if (cls != NULL) {
        if (*mid == NULL) {
            *mid = (*env)->GetStaticMethodID(env, cls, name, sig);
            if (*mid == NULL) {
                *failed = 1;
            }
        }
        if (*mid != NULL) {
            if (kind == 0) {
                *f = (*env)->CallStaticFloatMethod(env, cls, *mid);
            } else {
                *i = (*env)->CallStaticIntMethod(env, cls, *mid);
            }
            ok = 1;
        }
        if ((*env)->ExceptionCheck(env)) {
            (*env)->ExceptionClear(env);
            ok = 0;
        }
        (*env)->DeleteLocalRef(env, cls);
    } else if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
    }
    (*env)->DeleteLocalRef(env, act);
    return ok;
}

/* the last values the Java listeners pushed (nativeThermalStatus,
   nativeScreenRecording), -1 before the first */
static SDL_AtomicInt s_thermalPushed = {-1};
static SDL_AtomicInt s_recordingPushed = {-1};

ThermalState ico_host_thermal(const char **why)
{
    static jmethodID s_midHeadroom, s_midStatus;
    static int s_failedHeadroom, s_failedStatus;
    /* the headroom asked at most once a second: PowerManager answers NaN
       when asked more often, and one drain can write several around lines
       and the block line together; the answer kept is reused between */
    static Uint64 s_headroomAskedMs;
    static int s_headroomAsked;
    static double s_headroom = NAN;
    const Uint64 nowMs = SDL_GetTicks();
    ThermalState t = thermal_state_none();
    float f = 0.0f;
    int st = -1;

    if (!s_headroomAsked || nowMs - s_headroomAskedMs >= 1000u) {
        s_headroomAsked = 1;
        s_headroomAskedMs = nowMs;
        s_headroom = NAN;
        if (call_thermal("thermalHeadroom", "()F", &s_midHeadroom, &s_failedHeadroom, 0, &f,
                         NULL) &&
            !isnan(f) && f >= 0.0f) {
            s_headroom = (double)f;
        }
    }
    t.headroom = s_headroom;
    if (call_thermal("thermalStatus", "()I", &s_midStatus, &s_failedStatus, 1, NULL, &st) &&
        st >= 0) {
        t.status = st;
    } else {
        t.status = SDL_GetAtomicInt(&s_thermalPushed);
    }
    t.recording = SDL_GetAtomicInt(&s_recordingPushed);
    if (why != NULL) {
        *why = s_failedHeadroom && s_failedStatus
                   ? "the app's Java side has no thermal methods"
                   : "this Android version reports neither a headroom nor a status";
    }
    return t;
}

/* IcoActivity.gameMode ()I: GameManager.getGameMode, for the performance
   hints' line only (window_perf_hint.c); the same call rules as the thermal
   asks */
int ico_android_game_mode(void)
{
    static jmethodID s_mid;
    static int s_failed;
    int mode = -2;

    if (!call_thermal("gameMode", "()I", &s_mid, &s_failed, 1, NULL, &mode)) {
        return -2;
    }
    return mode;
}

/* IcoActivity.gameStatePlay ()I: GameManager.setGameState (in play) and
   the sustained performance mode's offer, the same call rules */
int ico_android_game_state_play(void)
{
    static jmethodID s_mid;
    static int s_failed;
    int v = -2;

    if (!call_thermal("gameStatePlay", "()I", &s_mid, &s_failed, 1, NULL, &v)) {
        return -2;
    }
    return v;
}

/* IcoActivity.hintProbe ()I (host_android.h ico_android_hint_probe): whether
   Android 12's Java hint manager makes a session, the same call rules */
int ico_android_hint_probe(void)
{
    static jmethodID s_mid;
    static int s_failed;
    int v = -2;

    if (!call_thermal("hintProbe", "()I", &s_mid, &s_failed, 1, NULL, &v)) {
        return -2;
    }
    return v;
}

/* IcoActivity.batteryState ()[I (host_android.h ico_android_battery): the
   call rules of ico_android_display_modes (the method id once, a failed
   lookup remembered, local references deleted, an exception cleared), but
   called from the log thread, which SDL_GetAndroidJNIEnv attaches as it
   does for the thermal asks */
int ico_android_battery(int out[4])
{
    static jmethodID s_mid;
    static int s_failed;
    JNIEnv *env;
    jobject act;
    jclass cls;
    int got = 0;

    if (s_failed) {
        return 0;
    }
    env = (JNIEnv *)SDL_GetAndroidJNIEnv();
    act = env != NULL ? (jobject)SDL_GetAndroidActivity() : NULL;
    if (env == NULL || act == NULL) {
        return 0;
    }
    cls = (*env)->GetObjectClass(env, act);
    if (cls != NULL) {
        if (s_mid == NULL) {
            s_mid = (*env)->GetStaticMethodID(env, cls, "batteryState", "()[I");
            if (s_mid == NULL) {
                s_failed = 1;
            }
        }
        if (s_mid != NULL) {
            jintArray arr = (jintArray)(*env)->CallStaticObjectMethod(env, cls, s_mid);

            if (!(*env)->ExceptionCheck(env) && arr != NULL &&
                (*env)->GetArrayLength(env, arr) >= 4) {
                jint v[4];

                (*env)->GetIntArrayRegion(env, arr, 0, 4, v);
                if (!(*env)->ExceptionCheck(env)) {
                    for (int i = 0; i < 4; i++) {
                        out[i] = (int)v[i];
                    }
                    got = 1;
                }
            }
            if (arr != NULL) {
                (*env)->DeleteLocalRef(env, arr);
            }
        }
        if ((*env)->ExceptionCheck(env)) {
            (*env)->ExceptionClear(env);
            got = 0;
        }
        (*env)->DeleteLocalRef(env, cls);
    } else if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
    }
    (*env)->DeleteLocalRef(env, act);
    return got;
}

/* --- the display's modes and rate (the frame rate pin) -------------------- */

/* IcoActivity.displayModes ()[F, called as ico_host_vibrate calls its
   method: on SDL's main thread, the method id looked up once (a failed
   lookup is remembered), local references deleted, a pending exception
   cleared */
int ico_android_display_modes(float *out, int cap)
{
    static jmethodID s_mid;
    static int s_failed;
    JNIEnv *env;
    jobject act;
    jclass cls;
    int got = -1;

    if (s_failed || out == NULL || cap <= 0) {
        return -1;
    }
    env = (JNIEnv *)SDL_GetAndroidJNIEnv();
    act = env != NULL ? (jobject)SDL_GetAndroidActivity() : NULL;
    if (env == NULL || act == NULL) {
        return -1;
    }
    cls = (*env)->GetObjectClass(env, act);
    if (cls != NULL) {
        if (s_mid == NULL) {
            s_mid = (*env)->GetStaticMethodID(env, cls, "displayModes", "()[F");
            if (s_mid == NULL) {
                s_failed = 1;
            }
        }
        if (s_mid != NULL) {
            jfloatArray arr = (jfloatArray)(*env)->CallStaticObjectMethod(env, cls, s_mid);

            if (!(*env)->ExceptionCheck(env) && arr != NULL) {
                const jsize len = (*env)->GetArrayLength(env, arr);
                const jsize n = len < (jsize)cap ? len : (jsize)cap;

                (*env)->GetFloatArrayRegion(env, arr, 0, n, (jfloat *)out);
                got = (*env)->ExceptionCheck(env) ? -1 : (int)n;
            }
            if (arr != NULL) {
                (*env)->DeleteLocalRef(env, arr);
            }
        }
        if ((*env)->ExceptionCheck(env)) {
            (*env)->ExceptionClear(env);
            got = -1;
        }
        (*env)->DeleteLocalRef(env, cls);
    } else if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
    }
    (*env)->DeleteLocalRef(env, act);
    return got;
}

/* the last rate the activity's display listener pushed (its float's bits),
   the pushes so far and SDL's ticks at the last */
static SDL_AtomicU32 s_displayHzBits;
static SDL_AtomicInt s_displaySerial;
static SDL_AtomicU32 s_displayMs;
static SDL_AtomicInt s_displayModes;

float ico_android_display_hz(int *serial, unsigned *ms, int *modes)
{
    const Uint32 bits = SDL_GetAtomicU32(&s_displayHzBits);
    float hz;

    if (serial != NULL) {
        *serial = SDL_GetAtomicInt(&s_displaySerial);
    }
    if (ms != NULL) {
        *ms = (unsigned)SDL_GetAtomicU32(&s_displayMs);
    }
    if (modes != NULL) {
        *modes = SDL_GetAtomicInt(&s_displayModes);
    }
    memcpy(&hz, &bits, sizeof hz);
    return hz;
}

/* IcoActivity.nativeDisplayRate (a static native method): the display the
   activity is on has this refresh rate now, or its mode list changed
   (DisplayManager.DisplayListener.onDisplayChanged, filtered on the Java
   side to a change of the rate or the list; modes the list's hash), on
   the activity's thread.  Counted; under Uncapped the window's pump asks
   the frame rate pin again and the 10 s refresh line writes the change
   (window_display_rate.c). */
JNIEXPORT void JNICALL Java_com_defnf_icopc_IcoActivity_nativeDisplayRate(JNIEnv *env, jclass cls,
                                                                          jfloat hz, jint modes)
{
    const float f = (float)hz;
    Uint32 bits;

    (void)env;
    (void)cls;
    memcpy(&bits, &f, sizeof bits);
    SDL_SetAtomicU32(&s_displayMs, (Uint32)SDL_GetTicks());
    SDL_SetAtomicInt(&s_displayModes, (int)modes);
    SDL_SetAtomicU32(&s_displayHzBits, bits);
    (void)SDL_AddAtomicInt(&s_displaySerial, 1);
}

/* IcoActivity.nativeThermalStatus (a static native method): the system's
   thermal status changed (PowerManager.OnThermalStatusChangedListener,
   Android 10 and later), on the activity's thread. Logged at once. */
JNIEXPORT void JNICALL Java_com_defnf_icopc_IcoActivity_nativeThermalStatus(JNIEnv *env, jclass cls,
                                                                            jint status)
{
    char line[160];
    const int old = SDL_SetAtomicInt(&s_thermalPushed, (int)status);

    (void)env;
    (void)cls;
    if (old != (int)status) {
        thermal_change_text(old, (int)status, (double)SDL_GetTicks() / 1000.0, line, sizeof line);
        ico_diag_log("%s", line);
    }
}

/* IcoActivity.nativeScreenRecording (Android 15 and later): 1 when the
   window is visible in a screen recording, 0 when not; called with the
   state at registration and at every change. Logged at once. */
JNIEXPORT void JNICALL Java_com_defnf_icopc_IcoActivity_nativeScreenRecording(JNIEnv *env,
                                                                              jclass cls,
                                                                              jint state)
{
    char line[160];
    const int now = state != 0;
    const int old = SDL_SetAtomicInt(&s_recordingPushed, now);

    (void)env;
    (void)cls;
    if (old != now) {
        thermal_recording_text(now, (double)SDL_GetTicks() / 1000.0, line, sizeof line);
        ico_diag_log("%s", line);
    }
}

/* --- the file picker --------------------------------------------------------- */

/* The pending pick: set by the game's thread before the picker starts,
   taken by the activity's thread when the answer comes, under the spin
   lock. s_pickLatest is the last pick asked for, for the late-answer
   line. */
static SDL_SpinLock s_pickLock;
static IcoAndroidPickFn s_pickFn;
static void *s_pickUser;
static int s_pickGen;
static int s_pickPending;
static int s_pickLatest;

/* clears the pending pick if it is still gen's */
static void pick_slot_drop(int gen)
{
    SDL_LockSpinlock(&s_pickLock);
    if (s_pickPending && s_pickGen == gen) {
        s_pickPending = 0;
        s_pickFn = NULL;
        s_pickUser = NULL;
    }
    SDL_UnlockSpinlock(&s_pickLock);
}

/* Calls the static Java method IcoActivity.pickFile(int gen), which answers
   null when a picker was started, else the reason; local references are
   deleted and a Java exception is cleared and named, as in
   ico_android_share_files. */
int ico_android_pick_file(int gen, IcoAndroidPickFn fn, void *user, int *noApp, char *why, size_t n)
{
    JNIEnv *env = (JNIEnv *)SDL_GetAndroidJNIEnv();
    jobject act = env != NULL ? (jobject)SDL_GetAndroidActivity() : NULL;
    jclass cls = NULL;
    jstring answer = NULL;
    int rc = -1;

    *noApp = 0;
    snprintf(why, n, "no JNI environment or activity");
    if (env == NULL || act == NULL) {
        if (act != NULL) {
            (*env)->DeleteLocalRef(env, act);
        }
        return -1;
    }
    /* the slot first: the answer can only come after the start, on the
       activity's thread */
    SDL_LockSpinlock(&s_pickLock);
    s_pickFn = fn;
    s_pickUser = user;
    s_pickGen = gen;
    s_pickPending = 1;
    s_pickLatest = gen;
    SDL_UnlockSpinlock(&s_pickLock);
    cls = (*env)->GetObjectClass(env, act);
    jmethodID mid = cls != NULL
                        ? (*env)->GetStaticMethodID(env, cls, "pickFile", "(I)Ljava/lang/String;")
                        : NULL;
    if (mid == NULL) {
        snprintf(why, n, "no IcoActivity.pickFile(int)");
        goto out;
    }
    answer = (jstring)(*env)->CallStaticObjectMethod(env, cls, mid, (jint)gen);
    if ((*env)->ExceptionCheck(env)) {
        snprintf(why, n, "a Java exception in pickFile");
        goto out;
    }
    if (answer != NULL) {
        const char *s = (*env)->GetStringUTFChars(env, answer, NULL);
        snprintf(why, n, "%s", s != NULL ? s : "pickFile failed");
        if (s != NULL) {
            (*env)->ReleaseStringUTFChars(env, answer, s);
        }
        /* IcoActivity.pickFile's words when neither intent has an app */
        *noApp = strncmp(why, "no app", 6) == 0;
        goto out;
    }
    why[0] = '\0';
    rc = 0;
out:
    if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
    }
    if (rc != 0) {
        pick_slot_drop(gen);
    }
    if (answer != NULL) {
        (*env)->DeleteLocalRef(env, answer);
    }
    if (cls != NULL) {
        (*env)->DeleteLocalRef(env, cls);
    }
    (*env)->DeleteLocalRef(env, act);
    return rc;
}

/* Calls the static Java method IcoActivity.createFile(int gen, String name,
   String mime), the "save as" screen, with the pick's slot as
   ico_android_pick_file sets it; the same answer path */
int ico_android_create_file(int gen, const char *name, const char *mime, IcoAndroidPickFn fn,
                            void *user, int *noApp, char *why, size_t n)
{
    JNIEnv *env = (JNIEnv *)SDL_GetAndroidJNIEnv();
    jobject act = env != NULL ? (jobject)SDL_GetAndroidActivity() : NULL;
    jclass cls = NULL;
    jstring jname = NULL, jmime = NULL, answer = NULL;
    int rc = -1;

    *noApp = 0;
    snprintf(why, n, "no JNI environment or activity");
    if (env == NULL || act == NULL) {
        if (act != NULL) {
            (*env)->DeleteLocalRef(env, act);
        }
        return -1;
    }
    SDL_LockSpinlock(&s_pickLock);
    s_pickFn = fn;
    s_pickUser = user;
    s_pickGen = gen;
    s_pickPending = 1;
    s_pickLatest = gen;
    SDL_UnlockSpinlock(&s_pickLock);
    cls = (*env)->GetObjectClass(env, act);
    jmethodID mid =
        cls != NULL
            ? (*env)->GetStaticMethodID(env, cls, "createFile",
                                        "(ILjava/lang/String;Ljava/lang/String;)Ljava/lang/String;")
            : NULL;
    if (mid == NULL) {
        snprintf(why, n, "no IcoActivity.createFile(int, String, String)");
        goto out;
    }
    jname = (*env)->NewStringUTF(env, name);
    jmime = (*env)->NewStringUTF(env, mime);
    if (jname == NULL || jmime == NULL) {
        snprintf(why, n, "no memory for the file's name");
        goto out;
    }
    answer = (jstring)(*env)->CallStaticObjectMethod(env, cls, mid, (jint)gen, jname, jmime);
    if ((*env)->ExceptionCheck(env)) {
        snprintf(why, n, "a Java exception in createFile");
        goto out;
    }
    if (answer != NULL) {
        const char *s = (*env)->GetStringUTFChars(env, answer, NULL);
        snprintf(why, n, "%s", s != NULL ? s : "createFile failed");
        if (s != NULL) {
            (*env)->ReleaseStringUTFChars(env, answer, s);
        }
        *noApp = strncmp(why, "no app", 6) == 0;
        goto out;
    }
    why[0] = '\0';
    rc = 0;
out:
    if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
    }
    if (rc != 0) {
        pick_slot_drop(gen);
    }
    if (answer != NULL) {
        (*env)->DeleteLocalRef(env, answer);
    }
    if (jname != NULL) {
        (*env)->DeleteLocalRef(env, jname);
    }
    if (jmime != NULL) {
        (*env)->DeleteLocalRef(env, jmime);
    }
    if (cls != NULL) {
        (*env)->DeleteLocalRef(env, cls);
    }
    (*env)->DeleteLocalRef(env, act);
    return rc;
}

/* IcoActivity's static String-taking methods for a picked URI: openFd
   (String uri, String mode) -> int and displayName(String uri) -> String */
static jclass uri_call_begin(JNIEnv **envOut, jobject *actOut)
{
    JNIEnv *env = (JNIEnv *)SDL_GetAndroidJNIEnv();
    jobject act = env != NULL ? (jobject)SDL_GetAndroidActivity() : NULL;
    jclass cls = act != NULL ? (*env)->GetObjectClass(env, act) : NULL;
    *envOut = env;
    *actOut = act;
    return cls;
}

static void uri_call_end(JNIEnv *env, jobject act, jclass cls)
{
    if (env == NULL) {
        return;
    }
    if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
    }
    if (cls != NULL) {
        (*env)->DeleteLocalRef(env, cls);
    }
    if (act != NULL) {
        (*env)->DeleteLocalRef(env, act);
    }
}

int ico_android_open_fd(const char *uri, const char *mode)
{
    JNIEnv *env;
    jobject act;
    jclass cls = uri_call_begin(&env, &act);
    int fd = -1;
    jmethodID mid = cls != NULL ? (*env)->GetStaticMethodID(
                                      env, cls, "openFd", "(Ljava/lang/String;Ljava/lang/String;)I")
                                : NULL;
    if (mid != NULL) {
        jstring ju = (*env)->NewStringUTF(env, uri);
        jstring jm = (*env)->NewStringUTF(env, mode);
        if (ju != NULL && jm != NULL) {
            fd = (int)(*env)->CallStaticIntMethod(env, cls, mid, ju, jm);
            if ((*env)->ExceptionCheck(env)) {
                fd = -1;
            }
        }
        if (ju != NULL) {
            (*env)->DeleteLocalRef(env, ju);
        }
        if (jm != NULL) {
            (*env)->DeleteLocalRef(env, jm);
        }
    } else {
        fprintf(stderr, "ico_pc: file picker: no IcoActivity.openFd(String, String)\n");
    }
    uri_call_end(env, act, cls);
    return fd;
}

int ico_android_display_name(const char *uri, char *out, size_t n)
{
    JNIEnv *env;
    jobject act;
    jclass cls = uri_call_begin(&env, &act);
    int rc = -1;
    jmethodID mid = cls != NULL
                        ? (*env)->GetStaticMethodID(env, cls, "displayName",
                                                    "(Ljava/lang/String;)Ljava/lang/String;")
                        : NULL;
    out[0] = '\0';
    if (mid != NULL) {
        jstring ju = (*env)->NewStringUTF(env, uri);
        jstring answer =
            ju != NULL ? (jstring)(*env)->CallStaticObjectMethod(env, cls, mid, ju) : NULL;
        if (!(*env)->ExceptionCheck(env) && answer != NULL) {
            const char *s = (*env)->GetStringUTFChars(env, answer, NULL);
            if (s != NULL) {
                snprintf(out, n, "%s", s);
                (*env)->ReleaseStringUTFChars(env, answer, s);
                rc = out[0] != '\0' ? 0 : -1;
            }
        }
        if (answer != NULL) {
            (*env)->DeleteLocalRef(env, answer);
        }
        if (ju != NULL) {
            (*env)->DeleteLocalRef(env, ju);
        }
    }
    uri_call_end(env, act, cls);
    return rc;
}

/* how many times the activity came back to the front (IcoActivity.onResume
   -> nativeResumed), counted from the process start; the picker watch in
   gpu_driver_android.c compares it with the count at the pick's start: a
   picker that was closed without an answer (some ROMs' pickers) still ends
   in a resume */
static SDL_AtomicInt s_resumes;

int ico_android_resume_count(void)
{
    return SDL_GetAtomicInt(&s_resumes);
}

/* IcoActivity.nativeResumed (a static native method), on the activity's
   thread */
JNIEXPORT void JNICALL Java_com_defnf_icopc_IcoActivity_nativeResumed(JNIEnv *env, jclass cls)
{
    (void)env;
    (void)cls;
    SDL_AddAtomicInt(&s_resumes, 1);
}

/* a Java string's UTF-8 copy (SDL_free), NULL for null or no memory */
static char *pick_string(JNIEnv *env, jstring s)
{
    char *copy = NULL;

    if (s != NULL) {
        const char *c = (*env)->GetStringUTFChars(env, s, NULL);
        if (c != NULL) {
            copy = SDL_strdup(c);
            (*env)->ReleaseStringUTFChars(env, s, c);
        }
    }
    return copy;
}

/* IcoActivity.nativePickDone (a static native method), on the activity's
   thread: the answer for pick gen. The pending pick is taken and cleared
   under the lock, then its callback runs outside it. */
JNIEXPORT void JNICALL Java_com_defnf_icopc_IcoActivity_nativePickDone(JNIEnv *env, jclass cls,
                                                                       jint gen, jstring uri,
                                                                       jstring why)
{
    IcoAndroidPickFn fn = NULL;
    void *user = NULL;
    int latest;

    (void)cls;
    char *u = pick_string(env, uri);
    char *w = pick_string(env, why);
    if (uri != NULL && u == NULL && w == NULL) {
        w = SDL_strdup("the chosen file's address could not be read");
    }
    SDL_LockSpinlock(&s_pickLock);
    latest = s_pickLatest;
    if (s_pickPending && s_pickGen == (int)gen) {
        fn = s_pickFn;
        user = s_pickUser;
        s_pickPending = 0;
        s_pickFn = NULL;
        s_pickUser = NULL;
    }
    SDL_UnlockSpinlock(&s_pickLock);
    if (fn == NULL) {
        fprintf(stderr, "ico_pc: file picker: a late answer for pick %d (now %d) ignored\n",
                (int)gen, latest);
    } else {
        fn(user, (int)gen, u, w);
    }
    SDL_free(u);
    SDL_free(w);
}

/* IcoActivity.nativePickNote (a static native method): one line from the
   Java side for the log */
JNIEXPORT void JNICALL Java_com_defnf_icopc_IcoActivity_nativePickNote(JNIEnv *env, jclass cls,
                                                                       jstring line)
{
    (void)cls;
    char *s = pick_string(env, line);
    fprintf(stderr, "ico_pc: file picker: %s\n", s != NULL ? s : "(no text)");
    SDL_free(s);
}

#if ICO_RC_TOOLS
/* --- an rc build's share menu --------------------------------------------- */

/* Calls the static Java method IcoActivity.shareReport(String title,
   String[] paths), which answers null when the chooser was started, else
   the reason.  The JNI environment is the calling thread's (SDL's main
   thread, the pump's); every local reference is deleted and a Java
   exception is cleared and named. */
int ico_android_share_files(const char *title, const char *const *paths, int n, char *why,
                            size_t why_size)
{
    JNIEnv *env = (JNIEnv *)SDL_GetAndroidJNIEnv();
    jobject act = env != NULL ? (jobject)SDL_GetAndroidActivity() : NULL;
    jclass cls = NULL, str = NULL;
    jobjectArray arr = NULL;
    jstring jtitle = NULL, answer = NULL;
    int rc = -1;

    snprintf(why, why_size, "no JNI environment or activity");
    if (env == NULL || act == NULL) {
        if (act != NULL) {
            (*env)->DeleteLocalRef(env, act);
        }
        return -1;
    }
    cls = (*env)->GetObjectClass(env, act);
    str = (*env)->FindClass(env, "java/lang/String");
    jmethodID mid =
        cls != NULL
            ? (*env)->GetStaticMethodID(env, cls, "shareReport",
                                        "(Ljava/lang/String;[Ljava/lang/String;)Ljava/lang/String;")
            : NULL;
    if (mid == NULL || str == NULL) {
        snprintf(why, why_size, "no IcoActivity.shareReport(String, String[])");
        goto out;
    }
    arr = (*env)->NewObjectArray(env, (jsize)n, str, NULL);
    jtitle = (*env)->NewStringUTF(env, title != NULL ? title : "");
    if (arr == NULL || jtitle == NULL) {
        snprintf(why, why_size, "out of Java memory");
        goto out;
    }
    for (int i = 0; i < n; i++) {
        jstring p = (*env)->NewStringUTF(env, paths[i]);
        if (p == NULL) {
            snprintf(why, why_size, "out of Java memory");
            goto out;
        }
        (*env)->SetObjectArrayElement(env, arr, (jsize)i, p);
        (*env)->DeleteLocalRef(env, p);
    }
    answer = (jstring)(*env)->CallStaticObjectMethod(env, cls, mid, jtitle, arr);
    if ((*env)->ExceptionCheck(env)) {
        snprintf(why, why_size, "a Java exception in shareReport");
        goto out;
    }
    if (answer != NULL) {
        const char *s = (*env)->GetStringUTFChars(env, answer, NULL);
        snprintf(why, why_size, "%s", s != NULL ? s : "shareReport failed");
        if (s != NULL) {
            (*env)->ReleaseStringUTFChars(env, answer, s);
        }
        goto out;
    }
    why[0] = '\0';
    rc = 0;
out:
    if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
    }
    if (answer != NULL) {
        (*env)->DeleteLocalRef(env, answer);
    }
    if (jtitle != NULL) {
        (*env)->DeleteLocalRef(env, jtitle);
    }
    if (arr != NULL) {
        (*env)->DeleteLocalRef(env, arr);
    }
    if (str != NULL) {
        (*env)->DeleteLocalRef(env, str);
    }
    if (cls != NULL) {
        (*env)->DeleteLocalRef(env, cls);
    }
    (*env)->DeleteLocalRef(env, act);
    return rc;
}
#endif

/* --- the screen's density and fold ---------------------------------------- */

/* Written by the activity's thread (the Java UI thread), read by SDL's main
   thread: the copy is guarded by the spin lock and the count goes up after
   it, so a reader that sees a new count finds the new values. */
static IcoAndroidScreen s_screen;
static SDL_SpinLock s_screenLock;
static SDL_AtomicInt s_screenGen;

int ico_android_screen(IcoAndroidScreen *out)
{
    int gen;

    if (out == NULL) {
        return SDL_GetAtomicInt(&s_screenGen);
    }
    SDL_LockSpinlock(&s_screenLock);
    gen = SDL_GetAtomicInt(&s_screenGen);
    if (gen > 0) {
        *out = s_screen;
    }
    SDL_UnlockSpinlock(&s_screenLock);
    return gen;
}

/* IcoActivity.nativeScreen (a static native method): the activity's report.
   It may come before SDL's main thread starts, or while it is paused; the
   values only wait here for the next layout. */
JNIEXPORT void JNICALL Java_com_defnf_icopc_IcoActivity_nativeScreen(JNIEnv *env, jclass cls,
                                                                     jint dpi, jint fold, jint half,
                                                                     jint sep, jint l, jint t,
                                                                     jint r, jint b, jint winW,
                                                                     jint winH)
{
    (void)env;
    (void)cls;
    SDL_LockSpinlock(&s_screenLock);
    s_screen.densityDpi = (int)dpi;
    s_screen.fold = (int)fold;
    s_screen.halfOpened = half != 0;
    s_screen.separating = sep != 0;
    s_screen.l = (int)l;
    s_screen.t = (int)t;
    s_screen.r = (int)r;
    s_screen.b = (int)b;
    s_screen.winW = (int)winW;
    s_screen.winH = (int)winH;
    SDL_AddAtomicInt(&s_screenGen, 1);
    SDL_UnlockSpinlock(&s_screenLock);
}

/* IcoActivity.nativeTrimMemory (a static native method, issue 93): the
   system's onTrimMemory with its level, before SDL's own handler turns it
   into SDL_EVENT_LOW_MEMORY (which carries no level). On the activity's
   thread: diag_host.c logs it at once with the pipelines made and the
   process's memory, and the main thread's next poll puts it in the
   activity file, so a start the system ends shows whether a low-memory
   signal came first. */
JNIEXPORT void JNICALL Java_com_defnf_icopc_IcoActivity_nativeTrimMemory(JNIEnv *env, jclass cls,
                                                                         jint level)
{
    (void)env;
    (void)cls;
    ico_diag_note_low_memory((int)level);
}

/* the helpers at the file's end (the stack, a pending exception) */
static int jni_on_thread_stack(char *where, size_t n);
static int jni_pending(JNIEnv *env, char *what, size_t n);

/* IcoActivity.restartApp ()Ljava/lang/String; (host_android.h
   ico_android_restart), as ico_android_task_icon calls its method, from the
   window's pump between two steps of the game (window_gfx_restart.c): on
   the host loop's own stack, checked here first, since Android refuses a
   Java call from a game fiber's stack with a StackOverflowError.  An
   exception another call left pending on this thread (SDL's own calls do
   not clear theirs) is named and cleared before the lookup, so it is not
   taken for the lookup's; a lookup or call that fails names its own. */
int ico_android_restart(char *why, size_t n)
{
    char where[200], what[200];
    JNIEnv *env = (JNIEnv *)SDL_GetAndroidJNIEnv();
    jobject act = NULL;
    jclass cls = NULL;
    jstring answer = NULL;
    jmethodID mid = NULL;
    int rc = -1;

    if (env == NULL) {
        snprintf(why, n, "no Java environment on this thread");
        return -1;
    }
    if (!jni_on_thread_stack(where, sizeof(where))) {
        snprintf(why, n, "asked %s, where Java refuses calls", where);
        return -1;
    }
    if (jni_pending(env, what, sizeof(what))) {
        fprintf(stderr,
                "host: a Java exception was pending on this thread before restartApp (an "
                "earlier call left it): %s; cleared\n",
                what);
    }
    act = (jobject)SDL_GetAndroidActivity();
    if (act == NULL) {
        snprintf(why, n, "no activity%s%s", jni_pending(env, what, sizeof(what)) ? ": " : "",
                 what[0] != '\0' ? what : "");
        return -1;
    }
    cls = (*env)->GetObjectClass(env, act);
    if (cls != NULL) {
        mid = (*env)->GetStaticMethodID(env, cls, "restartApp", "()Ljava/lang/String;");
    }
    if (jni_pending(env, what, sizeof(what)) || mid == NULL) {
        snprintf(why, n, "IcoActivity.restartApp not found (%s)",
                 what[0] != '\0' ? what : "no exception named");
        mid = NULL;
    } else {
        answer = (jstring)(*env)->CallStaticObjectMethod(env, cls, mid);
        if (jni_pending(env, what, sizeof(what))) {
            snprintf(why, n, "restartApp threw %s", what);
            answer = NULL;
        } else if (answer == NULL) {
            rc = 0;
        } else {
            const char *s = (*env)->GetStringUTFChars(env, answer, NULL);
            snprintf(why, n, "%s", s != NULL ? s : "restartApp failed");
            if (s != NULL) {
                (*env)->ReleaseStringUTFChars(env, answer, s);
            }
        }
    }
    if (answer != NULL) {
        (*env)->DeleteLocalRef(env, answer);
    }
    if (cls != NULL) {
        (*env)->DeleteLocalRef(env, cls);
    }
    (*env)->DeleteLocalRef(env, act);
    return rc;
}

/* 1 when this call runs on the calling thread's own stack (net_android.c's
   rule: Android's runtime compares a Java call's frame with the thread's
   stack end and, on a game fiber's stack in the fiber pool, throws
   StackOverflowError and returns null); where says which stack */
static int jni_on_thread_stack(char *where, size_t n)
{
    pthread_attr_t attr;
    void *lo = NULL;
    size_t size = 0;
    const char *here = (const char *)__builtin_frame_address(0);
    int ok;

    if (pthread_getattr_np(pthread_self(), &attr) != 0) {
        snprintf(where, n, "the thread's stack could not be read");
        return 1; /* not known: let Java decide */
    }
    ok = pthread_attr_getstack(&attr, &lo, &size) == 0;
    pthread_attr_destroy(&attr);
    if (!ok || (here >= (const char *)lo && here < (const char *)lo + size)) {
        snprintf(where, n, "on the thread's stack");
        return 1;
    }
    snprintf(where, n, "on a stack at %p outside the thread's %p..%p (a game fiber's)",
             (const void *)here, lo, (const void *)((const char *)lo + size));
    return 0;
}

/* a pending Java exception: cleared, its class's name (and message) into
   what; 1 when there was one, else 0 with what "".  Only on the thread's
   own stack (its name is a Java call: Class.getName) */
static int jni_pending(JNIEnv *env, char *what, size_t n)
{
    jthrowable ex;
    jclass exCls = NULL, classCls = NULL;
    jmethodID getName = NULL;
    jstring name = NULL;

    what[0] = '\0';
    if (!(*env)->ExceptionCheck(env)) {
        return 0;
    }
    ex = (*env)->ExceptionOccurred(env);
    (*env)->ExceptionClear(env);
    snprintf(what, n, "an exception");
    if (ex == NULL) {
        return 1;
    }
    exCls = (*env)->GetObjectClass(env, ex);
    classCls = exCls != NULL ? (*env)->GetObjectClass(env, exCls) : NULL;
    getName = classCls != NULL
                  ? (*env)->GetMethodID(env, classCls, "getName", "()Ljava/lang/String;")
                  : NULL;
    name = getName != NULL ? (jstring)(*env)->CallObjectMethod(env, exCls, getName) : NULL;
    if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
        name = NULL;
    }
    if (name != NULL) {
        const char *s = (*env)->GetStringUTFChars(env, name, NULL);
        if (s != NULL) {
            snprintf(what, n, "%s", s);
            (*env)->ReleaseStringUTFChars(env, name, s);
        }
        (*env)->DeleteLocalRef(env, name);
    }
    if (classCls != NULL) {
        (*env)->DeleteLocalRef(env, classCls);
    }
    if (exCls != NULL) {
        (*env)->DeleteLocalRef(env, exCls);
    }
    (*env)->DeleteLocalRef(env, ex);
    return 1;
}

/* host_android.h ico_android_jni_clear_pending */
int ico_android_jni_clear_pending(const char *where)
{
    static unsigned s_said;
    char here[200], what[200];
    JNIEnv *env = (JNIEnv *)SDL_GetAndroidJNIEnv();

    if (env == NULL || !(*env)->ExceptionCheck(env)) {
        return 0;
    }
    if (!jni_on_thread_stack(here, sizeof(here))) {
        return 0; /* named only where Java can be called */
    }
    (void)jni_pending(env, what, sizeof(what));
    if (s_said++ < ICO_JNI_PENDING_SAID) {
        fprintf(stderr,
                "host: a Java exception was left pending on this thread by an earlier call "
                "(a Java call made from a game fiber, or SDL's own): %s; cleared %s\n",
                what, where);
    }
    return 1;
}

#endif /* __ANDROID__ */
