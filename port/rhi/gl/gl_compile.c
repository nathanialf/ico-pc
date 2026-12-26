/* gl_compile.c: the OpenGL backend's shader compiles (gl_internal.h
 * gl_compile_init, gl_compile_program, gl_compile_later_*,
 * gl_compile_shutdown; rhi_gl.h rhi_gl_release_leftovers).
 *
 * The rc2 report: Options > Graphics > Apply to OpenGL on an RTX 3090
 * (driver 610.88) left the game thread inside NVIDIA's GLSL compiler under
 * glCreateShaderProgramv (sprite_aa1_ps, rd_replay.c's start-up shaders) for
 * as long as the player waited; nothing took the window's events meanwhile,
 * so Windows showed it black and "Not Responding".  OpenGL compiles a
 * program on the thread that asks for it, so the compile moves to a thread
 * of its own when the window set its wait hooks (rhi.h RhiWaitHooks):
 *
 *  - gl_compile_init (the end of rhi_init, the device's context current on
 *    the window): a second context made with SDL_GL_SHARE_WITH_CURRENT_CONTEXT
 *    (the same share group: a program it makes is the device's), the
 *    device's context made current again, and a thread that makes the new
 *    context current, without a surface where SDL allows it (EGL with
 *    KHR_surfaceless_context) and otherwise on a hidden 1x1 OpenGL window of
 *    its own, made on the window's thread with the context (issue 233: the
 *    context was current on the game's window, which a failed switch then
 *    destroyed under it; the game's window is taken only where the hidden
 *    one cannot be made, and the line says so).  The thread keeps its own
 *    copies of the entry points it calls (GlProgFns among them), since
 *    rhi_shutdown clears glf.
 *  - gl_compile_program: the text handed to the thread as a job, which makes
 *    the program (from the program cache where it holds the text's,
 *    gl_binprog.c; a hit is no compile: not in the counts or the compile
 *    lines), reads its link status (the compile's end) and its log, and
 *    glFinish-es so the program is complete before the device's context
 *    uses it; the calling thread waits in 50 ms slices and runs the hooks'
 *    pump between them (the window takes its events: port/platform/
 *    window_switch.c), with a direct line once a compile passes 2 s and
 *    every 10 s after, and the start screen's (gl_start_screen.c).
 *  - The limit (RhiWaitHooks.limitNs, the GPU hang limit, 15 s by default)
 *    counts only time without progress (gl_cpu_clock.h: the judged compile
 *    thread's own CPU clock, nothing else; without it the wall time; issue
 *    233's HD Graphics 2500 took 49 s on vu_prelit_vs and returned).  A compile that made no progress for the whole limit is
 *    abandoned: the thread is left inside the driver (a thread blocked in a
 *    driver call cannot be stopped safely) with its context, its window and
 *    one more load of the OpenGL library (SDL_GL_LoadLibrary: SDL unloads it
 *    when the last OpenGL window goes, which would unmap the code the thread
 *    runs in).  The device's start fails (every later compile returns 0 at
 *    once), the window's stalled hook says which shader, and the switch goes
 *    back to the backend before with a box.
 *  - Should an abandoned compile return, its thread deletes the program,
 *    logs the time, its CPU and the link status, releases its context and
 *    marks itself ended; the window's thread then (rhi_gl_release_leftovers:
 *    the window's pump, and every rhi_init and rhi_shutdown of any backend)
 *    joins it, destroys the context and the hidden window, releases the
 *    library load and logs it.  A thread that never returns keeps all of it,
 *    to the process's end: rhi_gl_left_in_driver tells the window's close,
 *    which then leaves SDL's video (its windows, the OpenGL library and the
 *    display connection the thread's context uses) to the process's end.
 *  - After the start (gl_compile_later_post, RhiShaderDesc.later): a module
 *    the renderer does not draw with until later (the VU program entries
 *    under the vertex pre-pass, rd_replay.c) goes to a second thread of the
 *    same form, "ico_gl_later", made at the first such module; its compiles
 *    run in the order asked while the start goes on, and the first pipeline
 *    that names one waits for it (gl_compile_later_take: moved to the front
 *    of the queue, the same slices, pump and limit; the wait counted and
 *    logged).  A module whose compile the thread was left inside (a wait
 *    for another module gave the thread up) is marked dropped when a
 *    pipeline asks for it, never freed under the thread: the thread frees
 *    it should the driver return.  rhi_shutdown drops the queued ones and
 *    waits for the one running under the same limit (then leaves it).
 *
 * ICO_GL_COMPILE_TEST_HOLD=<shader>:busy|blocked|file:<ms>[,...] (the tests
 * only, port/platform/test/gl_compile_hold.cmake, port/rhi/test/
 * rhi_gl_compile_hold_test.c): a compile thread holds that shader's compile
 * for ms before the driver call, using the CPU or blocked, as a slow
 * compiler and a stalled one would; file: asleep while the file named by
 * ICO_GL_COMPILE_TEST_HOLD_FILE is there, ms at most, so a test ends the
 * hold itself, whatever the machine's load; up to GL_HOLD_MAX shaders.
 *
 * Without the hooks (the tests, the replay tool) or with ICO_GL_COMPILE_THREAD=0
 * the threads are not made; KHR_parallel_shader_compile, where the driver
 * offers it and the hooks are set, then lets the calling thread poll
 * GL_COMPLETION_STATUS_KHR with the same pump and limit (no thread of ours
 * to judge: the driver's threads cannot be told from the game's, so the
 * limit is the wall time); a
 * driver that compiles inside glCreateShaderProgramv anyway still blocks;
 * without either the compile blocks as before. */
#include "gl_internal.h"
#include "gl_cpu_clock.h"
#include "gl_current.h"
#include "gl_read_later.h"
#include "../rhi_patience.h"
#include "rhi_gl.h"
#include <stdlib.h>
#include <string.h>

enum { GL_JOB_QUEUED, GL_JOB_RUNNING, GL_JOB_DONE, GL_JOB_FAILED };

/* one compile; owned by its waiter (a gl_compile_program call, a GlShader)
 * until it is dropped while running, then by the thread, which frees it */
typedef struct GlJob {
    struct GlJob *next;
    struct GlCompiler *owner;
    GLenum type;
    char *text;
    char name[96];
    uint64_t postedNs, beganNs, endedNs;
    uint64_t cpuNs; /* the compile thread's CPU over the driver's calls */
    GLuint program;
    GLint linked;
    int state;    /* GL_JOB_* */
    bool wanted;  /* a pipeline waits for it: taken next */
    bool dropped; /* nobody takes it */
    char log[1024];
    /* the program cache (gl_binprog.c): it held this text's program at the
       post (the slow line says it loads one), and the program came from it
       (no compile counted) */
    bool cached, hit;
    GlReadJob *read; /* no compile: a texture read (gl_read_later.h) */
} GlJob;

/* a compile thread's block (g_gl.compiler, g_gl.later); an abandoned one
 * is left on s_left until its thread ends */
typedef struct GlCompiler {
    SDL_Thread *thread;
    SDL_GLContext ctx;
    SDL_Window *window; /* the drawable it is current on without a surface */
    bool ownWindow;     /* window is its own hidden 1x1 one (else the game's) */
    bool later;         /* the after-the-start queue's */
    bool libraryHeld;   /* the extra SDL_GL_LoadLibrary of an abandoned one */
    GlCtxKind kind;     /* what is proven of its context (gl_current.h) */
    SDL_Condition *cond;
    /* its own entry points (glf is cleared at rhi_shutdown; the compile's
       own are prog's) */
    PFNGLDELETEPROGRAMPROC deleteProgram;
    PFNGLFINISHPROC finish;
    PFNGLGETSTRINGPROC getString;
    /* under s_lock */
    int up;         /* 0 starting, 1 its context current, -1 it could not be */
    bool noSurface; /* current without a surface */
    bool quit, abandoned, ended;
    GlCpuThread cpu; /* its CPU clock, captured on it */
    GlJob *head, *tail;
    GlJob *running;
    char leftName[96]; /* the compile it was abandoned in */
    uint64_t leftNs;   /* when */
    /* the entry points gl_prog_begin and gl_prog_end call (gl_binprog.c) */
    GlProgFns prog;
    GlReadFns read; /* and gl_read_run */
    /* OpenGL ES where SDL can make no second window (Android): a context
       made through EGL on SDL's display and config, current without a
       surface (EGL_KHR_surfaceless_context) or on a 1x1 pbuffer of its own
       (the file's end, gl_egl_make); ctx and window unused then */
    bool egl;
    void *eglDisplay, *eglContext, *eglSurface;
} GlCompiler;

/* the EGL context of a compile thread (the file's end) */
static bool gl_egl_make(GlCompiler *c, const char **why);
static bool gl_egl_current(GlCompiler *c, bool on);
static void gl_egl_free(GlCompiler *c);

/* every compiler's and job's state; made once, kept for the run (a left
 * thread may take it at any time) */
static SDL_Mutex *s_lock;

/* the abandoned compilers whose threads have not been joined */
#define GL_LEFT_MAX 8
static GlCompiler *s_left[GL_LEFT_MAX];
static int s_leftN;

/* the tests' hold (the file's header) */
#define GL_HOLD_MAX 4

typedef struct GlHold {
    char name[96];
    bool busy;
    bool file; /* until s_holdFile is gone */
    uint32_t ms;
} GlHold;

static GlHold s_hold[GL_HOLD_MAX];
static int s_holdN;
static char s_holdFile[1024];
/* compile threads left beyond GL_LEFT_MAX: never watched, counted */
static int s_leftUnwatched;

/* a compile this long writes its line at once; then every GL_COMPILE_EVERY_NS */
#define GL_COMPILE_SLOW_NS 2000000000ull
#define GL_COMPILE_EVERY_NS 10000000000ull
/* a start-up module's compile this long is logged with its time and CPU */
#define GL_COMPILE_NOTE_NS 100000000ull
/* the calling thread's wait slice (the window's pump between two) */
#define GL_COMPILE_SLICE_MS 50
/* the compile thread's context current on it within this */
#define GL_COMPILE_UP_MS 5000ull

static void holdRead(void)
{
    s_holdN = 0;
    const char *path = getenv("ICO_GL_COMPILE_TEST_HOLD_FILE");
    snprintf(s_holdFile, sizeof(s_holdFile), "%s", path ? path : "");
    const char *v = getenv("ICO_GL_COMPILE_TEST_HOLD");
    if (!v || !v[0]) {
        return;
    }
    for (const char *e = v; *e;) {
        const size_t len = strcspn(e, ",");
        char one[160];
        snprintf(one, sizeof(one), "%.*s", (int)(len < sizeof(one) ? len : sizeof(one) - 1), e);
        e += len + (e[len] == ',' ? 1u : 0u);
        const char *a = strchr(one, ':');
        const char *b = a ? strchr(a + 1, ':') : NULL;
        const size_t n = a ? (size_t)(a - one) : 0u;
        const bool busy = a && strncmp(a + 1, "busy:", 5) == 0;
        const bool blocked = a && strncmp(a + 1, "blocked:", 8) == 0;
        const bool file = a && s_holdFile[0] && strncmp(a + 1, "file:", 5) == 0;
        const long ms = b ? strtol(b + 1, NULL, 10) : 0;
        if (!n || n >= sizeof(s_hold[0].name) || !(busy || blocked || file) || ms <= 0 ||
            s_holdN >= GL_HOLD_MAX) {
            GL_LOG_DIRECT(
                "ICO_GL_COMPILE_TEST_HOLD entry %s is not <shader>:busy|blocked|file:<ms> "
                "(or past %d): not held",
                one, GL_HOLD_MAX);
            continue;
        }
        GlHold *h = &s_hold[s_holdN++];
        memcpy(h->name, one, n);
        h->name[n] = '\0';
        h->busy = busy;
        h->file = file;
        h->ms = (uint32_t)ms;
        GL_LOG_DIRECT("ICO_GL_COMPILE_TEST_HOLD: the compile of %s held %u ms before the driver's "
                      "call, %s (the tests' stand-in for a slow compiler and a stalled one)",
                      h->name, h->ms,
                      h->busy   ? "using the CPU"
                      : h->file ? "at most, until the test's file is gone"
                                : "blocked");
    }
}

/* on the compile thread, before the driver's call */
static void holdMaybe(const char *name)
{
    const GlHold *h = NULL;
    for (int i = 0; i < s_holdN; i++) {
        if (strcmp(name, s_hold[i].name) == 0) {
            h = &s_hold[i];
            break;
        }
    }
    if (!h) {
        return;
    }
    const uint64_t end = SDL_GetTicksNS() + (uint64_t)h->ms * 1000000ull;
    if (h->busy) {
        volatile uint32_t x = 1;
        while (SDL_GetTicksNS() < end) {
            for (int i = 0; i < 10000; i++) {
                x = x * 1664525u + 1013904223u;
            }
        }
    } else if (h->file) {
        while (SDL_GetTicksNS() < end && SDL_GetPathInfo(s_holdFile, NULL)) {
            SDL_Delay(2);
        }
    } else {
        SDL_DelayNS(end - SDL_GetTicksNS());
    }
}

static uint64_t threadCpu(const GlCpuThread *t)
{
    uint64_t ns = 0;
    return gl_cpu_thread_ns(t, &ns) ? ns : 0u;
}

/* the first line of a compiler's log, for a line of ours */
static void firstLine(const char *log, char *out, size_t size)
{
    size_t n = strcspn(log, "\r\n");
    if (n >= size) {
        n = size - 1;
    }
    memcpy(out, log, n);
    out[n] = '\0';
}

/* a read's block with what it holds; the fence is the device's own to free
   when the thread did not take it */
static void freeRead(GlReadJob *r)
{
    if (r) {
        if (r->fence && glf.DeleteSync) {
            glf.DeleteSync(r->fence);
        }
        free(r->px);
        free(r);
    }
}

static void unlinkJob(GlCompiler *c, GlJob *j)
{
    GlJob *prev = NULL;
    for (GlJob *k = c->head; k; prev = k, k = k->next) {
        if (k == j) {
            if (prev) {
                prev->next = k->next;
            } else {
                c->head = k->next;
            }
            if (c->tail == k) {
                c->tail = prev;
            }
            k->next = NULL;
            return;
        }
    }
}

/* the next job: a wanted one first, else the oldest (under s_lock) */
static bool gl_compile_later_held(GlCompiler *c);

static void gl_ctx_kind_read(GlCtxKind *k);

static GlJob *takeNext(GlCompiler *c)
{
    GlJob *j = c->head;
    for (GlJob *k = c->head; k; k = k->next) {
        if (k->wanted) {
            j = k;
            break;
        }
    }
    if (j) {
        unlinkJob(c, j);
    }
    return j;
}

/* every queued job of c failed: their waiters see it (under s_lock) */
static void failQueued(GlCompiler *c)
{
    while (c->head) {
        GlJob *j = c->head;
        c->head = j->next;
        j->next = NULL;
        j->state = GL_JOB_FAILED;
        free(j->text);
        j->text = NULL;
    }
    c->tail = NULL;
}

/* on the compile thread: its context released (EGL's or SDL's) */
static void gl_compile_release_current(GlCompiler *c)
{
    if (c->egl) {
        (void)gl_egl_current(c, false);
    } else {
        SDL_GL_MakeCurrent(NULL, NULL);
    }
}

/* on the compile thread: a context is current there (GL_VERSION read) */
static bool contextAnswers(const GlCompiler *c)
{
    return c->getString && c->getString(GL_VERSION) != NULL;
}

/* gl_current.h's ops on SDL */
static bool sdlMakeCurrent(void *user, void *window, void *context)
{
    (void)user;
    return SDL_GL_MakeCurrent((SDL_Window *)window, (SDL_GLContext)context);
}

static bool sdlAnswers(void *user)
{
    return contextAnswers((const GlCompiler *)user);
}

static int SDLCALL gl_compile_main(void *arg)
{
    GlCompiler *c = arg;
    rhi_thread_begin(); /* the process's cores (rhi.h rhi_set_thread_begin) */
    GlCpuThread cpu;
    gl_cpu_thread_capture(&cpu);
    /* without a surface where its context's own kind allows it (an EGL
       context, EGL and its OpenGL both with the surfaceless form: c->kind,
       gl_current.h), else on its window.  Never by asking SDL and taking
       its refusal: after one EGL context in the process SDL passes the
       NULL window of a GLX context on to GLX, which reads it.  Current
       means a context answers: SDL 3.4's EGL drivers that do not allow a
       context without a surface (its offscreen driver, seen on Mesa)
       release the context and still return true for a NULL window, and
       every compile then returned no program */
    bool noSurface = false;
    bool up = false;
    if (c->egl) {
        up = gl_egl_current(c, true) && contextAnswers(c);
        noSurface = up && c->eglSurface == NULL;
    } else {
        const GlCurrentOps ops = {c, sdlMakeCurrent, sdlAnswers};
        up = gl_current_take(&c->kind, &ops, c->window, c->ctx, &noSurface);
    }

    SDL_LockMutex(s_lock);
    c->cpu = cpu;
    c->up = up ? 1 : -1;
    c->noSurface = noSurface;
    SDL_BroadcastCondition(c->cond);
    if (!up || c->abandoned) {
        /* not current, or the device gave up waiting for it */
        SDL_UnlockMutex(s_lock);
        if (up) {
            gl_compile_release_current(c);
        }
        SDL_LockMutex(s_lock);
        c->ended = true;
        SDL_UnlockMutex(s_lock);
        return 0;
    }
    for (;;) {
        while (!c->quit && !c->head) {
            SDL_WaitCondition(c->cond, s_lock);
        }
        while (!c->quit && gl_compile_later_held(c)) {
            (void)SDL_WaitConditionTimeout(c->cond, s_lock, 50);
        }
        if (c->quit) {
            break;
        }
        GlJob *j = takeNext(c);
        j->state = GL_JOB_RUNNING;
        j->beganNs = SDL_GetTicksNS();
        c->running = j;
        char *text = j->text;
        j->text = NULL;
        const GLenum type = j->type;
        char name[sizeof(j->name)];
        memcpy(name, j->name, sizeof(name));
        SDL_UnlockMutex(s_lock);

        holdMaybe(name);
        const uint64_t cpu0 = threadCpu(&cpu);
        /* from the program cache, else compiled (gl_binprog.c) */
        GlProgBuild build;
        memset(&build, 0, sizeof(build));
        GLint linked = GL_FALSE;
        char log[sizeof(j->log)] = "";
        GLuint program = 0;
        if (j->read) {
            gl_read_run(&c->read, j->read);
        } else {
            gl_prog_begin(&c->prog, type, text, name, &build);
            program = gl_prog_end(&c->prog, &build, &linked, log, sizeof(log));
        }
        /* the program complete before another context of the group uses it */
        c->finish();
        free(text);
        const uint64_t cpuNs = threadCpu(&cpu) - cpu0;
        const uint64_t endNs = SDL_GetTicksNS();

        SDL_LockMutex(s_lock);
        c->running = NULL;
        if (c->abandoned || j->dropped) {
            /* nobody takes the program: deleted here; a job nobody holds
               (dropped) freed, one its waiter still holds failed for it;
               an abandoned thread then releases its context and ends (the
               window's thread joins it and frees the rest,
               rhi_gl_release_leftovers) */
            const bool abandoned = c->abandoned;
            const uint64_t posted = j->postedNs;
            if (j->dropped) {
                freeRead(j->read);
                free(j);
            } else {
                j->state = GL_JOB_FAILED;
            }
            SDL_UnlockMutex(s_lock);
            if (program) {
                c->deleteProgram(program);
            }
            if (abandoned) {
                char first[160];
                firstLine(log, first, sizeof(first));
                fprintf(stderr,
                        "rhi_gl: the abandoned compile of %s returned after %.1f s (the compile "
                        "thread's CPU %.1f s of it): %s%s%s; its thread releases its context and "
                        "ends\n",
                        name, (double)(endNs - posted) / 1e9, (double)cpuNs / 1e9,
                        !program            ? "no program"
                        : linked == GL_TRUE ? "linked"
                                            : "not linked",
                        first[0] ? ": " : "", first);
                fflush(stderr);
            }
            if (abandoned) {
                c->finish();
                gl_compile_release_current(c);
                SDL_LockMutex(s_lock);
                c->ended = true;
                SDL_UnlockMutex(s_lock);
                return 0; /* c is the window's thread's from here */
            }
            SDL_LockMutex(s_lock);
            continue;
        }
        j->program = program;
        j->linked = linked;
        j->hit = build.hit;
        j->cpuNs = cpuNs;
        j->endedNs = endNs;
        memcpy(j->log, log, sizeof(j->log));
        j->state = GL_JOB_DONE;
        SDL_BroadcastCondition(c->cond);
    }
    SDL_UnlockMutex(s_lock);
    gl_compile_release_current(c);
    SDL_LockMutex(s_lock);
    c->ended = true;
    SDL_BroadcastCondition(c->cond);
    SDL_UnlockMutex(s_lock);
    return 0;
}

/* a compiler's context, window and block (its thread joined or never
   made); on the window's thread */
static void gl_compile_free(GlCompiler *c)
{
    gl_egl_free(c);
    if (c->ctx) {
        SDL_GL_DestroyContext(c->ctx);
    }
    if (c->ownWindow && c->window) {
        SDL_DestroyWindow(c->window);
    }
    if (c->libraryHeld) {
        SDL_GL_UnloadLibrary();
    }
    gl_cpu_thread_release(&c->cpu);
    if (c->cond) {
        SDL_DestroyCondition(c->cond);
    }
    free(c);
}

/* the window's thread gives c up: left with its thread inside the driver
   (its context, its window and one more load of the library kept) until
   the thread ends (rhi_gl_release_leftovers) */
static void gl_compile_leave(GlCompiler *c, const char *name)
{
    /* SDL unloads the OpenGL library with the last OpenGL window; the
       thread left inside the driver must keep its code mapped */
    c->libraryHeld = SDL_GL_LoadLibrary(NULL);
    if (!c->libraryHeld) {
        GL_LOG_DIRECT("the OpenGL library could not be held loaded (%s)", SDL_GetError());
    }
    snprintf(c->leftName, sizeof(c->leftName), "%s", name);
    c->leftNs = SDL_GetTicksNS();
    if (s_leftN < GL_LEFT_MAX) {
        s_left[s_leftN++] = c;
    } else {
        s_leftUnwatched++;
        GL_LOG_DIRECT("compile thread of %s: %d left already; this one is not watched (its "
                      "context, window and library load kept for the run)",
                      name, s_leftN);
    }
}

static const char *roleWords(const GlCompiler *c)
{
    return c->later ? "the after-the-start compile thread" : "the compile thread";
}

void rhi_gl_release_leftovers(const char *when)
{
    if (!s_lock || s_leftN == 0 || !SDL_IsMainThread()) {
        return;
    }
    for (int i = 0; i < s_leftN;) {
        GlCompiler *c = s_left[i];
        SDL_LockMutex(s_lock);
        const bool ended = c->ended;
        SDL_UnlockMutex(s_lock);
        if (!ended) {
            i++;
            continue;
        }
        SDL_WaitThread(c->thread, NULL); /* it has returned */
        const bool own = c->ownWindow, lib = c->libraryHeld;
        const double after = (double)(SDL_GetTicksNS() - c->leftNs) / 1e9;
        char name[sizeof(c->leftName)];
        memcpy(name, c->leftName, sizeof(name));
        const char *role = roleWords(c);
        gl_compile_free(c);
        GL_LOG_DIRECT("%s left in the compile of %s has ended (%.1f s after it was given up on): "
                      "its context destroyed%s%s (%s)",
                      role, name, after, own ? ", its own 1x1 window destroyed" : "",
                      lib ? ", the extra load of the OpenGL library released" : "",
                      when && when[0] ? when : "the window's pump");
        s_left[i] = s_left[--s_leftN];
        s_left[s_leftN] = NULL;
    }
}

uint32_t rhi_gl_left_in_driver(const void *window, bool *holdsWindow)
{
    if (holdsWindow) {
        *holdsWindow = false;
    }
    if (!s_lock) {
        return 0;
    }
    rhi_gl_release_leftovers("the window's close"); /* the ended ones first */
    uint32_t n = (uint32_t)s_leftUnwatched;
    if (holdsWindow && s_leftUnwatched > 0 && window) {
        *holdsWindow = true; /* not watched: which window is not known */
    }
    SDL_LockMutex(s_lock);
    for (int i = 0; i < s_leftN; i++) {
        const GlCompiler *c = s_left[i];
        if (c->ended) {
            continue; /* reaped at the next pass on the window's thread */
        }
        n++;
        if (holdsWindow && window && (const void *)c->window == window) {
            *holdsWindow = true;
        }
    }
    SDL_UnlockMutex(s_lock);
    return n;
}

/* SDL's error kept for the caller's line: SDL_GetError's own text lasts only
   until the second failure after it (SDL_error.c keeps two), and the swap
   interval asked again and the compiler's parts freed may each add one.  One
   maker at a time (the window's thread) */
static const char *sdlWhy(void)
{
    static char s_why[256];
    snprintf(s_why, sizeof(s_why), "%s", SDL_GetError());
    return s_why;
}

/* a compile thread, NULL (and why) when it cannot be made; on the
   window's thread with the device's context current */
static GlCompiler *gl_compile_thread_make(bool later, const char **why)
{
    GlCompiler *c = calloc(1, sizeof(*c));
    if (!c) {
        *why = "out of memory";
        return NULL;
    }
    c->later = later;
    c->deleteProgram = glf.DeleteProgram;
    c->finish = glf.Finish;
    c->getString = glf.GetString;
    gl_prog_fns(&c->prog);
    gl_read_fns(&c->read);
    c->cond = SDL_CreateCondition();
    if (!c->cond) {
        *why = "no condition variable";
        gl_compile_free(c);
        return NULL;
    }
    /* its own drawable (issue 233): a hidden 1x1 OpenGL window made here,
       on the window's thread, with the attributes the device's window was
       made with; the game's window only where it cannot be made */
    const char *noWindow = getenv("ICO_GL_FAKE_NO_HIDDEN_WINDOW");
    const bool fakeNoWindow = noWindow && noWindow[0] == '1';
    if (SDL_IsMainThread() && !fakeNoWindow) {
        c->window = SDL_CreateWindow("ico_gl_compile", 1, 1, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
        c->ownWindow = c->window != NULL;
    }
    if (!c->window && gl_profile_es()) {
        /* OpenGL ES without a second window (Android: SDL makes one window):
           a context of the device's share group made through EGL, current
           on the thread without a surface or on a pbuffer of its own (the
           game's window surface is current on the window's thread, and EGL
           lets a surface be current on one thread at a time) */
        const char *eglWhy = NULL;
        if (gl_egl_make(c, &eglWhy)) {
            goto made;
        }
        GL_LOG_DIRECT("%s: no hidden window of its own (%s) and no EGL context (%s)", roleWords(c),
                      fakeNoWindow ? "ICO_GL_FAKE_NO_HIDDEN_WINDOW=1, tests" : SDL_GetError(),
                      eglWhy ? eglWhy : "?");
    }
    if (!c->window) {
        if (!gl_profile_es()) {
            GL_LOG_DIRECT("%s: no hidden window of its own (%s): its context goes current on the "
                          "game's window where it has no surface",
                          roleWords(c),
                          fakeNoWindow ? "ICO_GL_FAKE_NO_HIDDEN_WINDOW=1, tests" : SDL_GetError());
        }
        c->window = g_gl.window;
    }
    /* what the device's context is, read while it is current here: the
       thread's own is made by the same driver in its share group */
    gl_ctx_kind_read(&c->kind);
    /* a context of the device's share group, made on its own window; SDL
       makes it current here, so the device's own is made current again */
    SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, 1);
    c->ctx = SDL_GL_CreateContext(c->window);
    SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, 0);
    if (!SDL_GL_MakeCurrent(g_gl.window, g_gl.context)) {
        GL_LOG_DIRECT("the device's context is not current again after the compile thread's "
                      "(%s)",
                      SDL_GetError());
    }
    if (!c->ctx) {
        *why = sdlWhy();
        gl_swap_interval_again("a compile thread's context was refused");
        gl_compile_free(c);
        return NULL;
    }
    gl_swap_interval_again(later ? "the second compile thread's context"
                                 : "the compile thread's context");
made:
    c->thread = SDL_CreateThread(gl_compile_main, later ? "ico_gl_later" : "ico_gl_compile", c);
    if (!c->thread) {
        *why = sdlWhy();
        gl_compile_free(c);
        return NULL;
    }
    /* its context current there within GL_COMPILE_UP_MS, else the thread
       is left to itself (a driver call that does not return) */
    const uint64_t t0 = gl_now_ns();
    SDL_LockMutex(s_lock);
    while (c->up == 0 && gl_now_ns() - t0 < GL_COMPILE_UP_MS * 1000000ull) {
        (void)SDL_WaitConditionTimeout(c->cond, s_lock, GL_COMPILE_SLICE_MS);
    }
    const int up = c->up;
    if (up == 0) {
        c->abandoned = true;
    }
    SDL_UnlockMutex(s_lock);
    if (up == 0) {
        *why = "its context did not become current on the thread in 5 s (the thread is left)";
        gl_compile_leave(c, "(its context's start)");
        return NULL;
    }
    if (up < 0) {
        *why = "its context could not be made current on the thread";
        SDL_WaitThread(c->thread, NULL);
        gl_compile_free(c);
        return NULL;
    }
    return c;
}

/* the time without progress a compile is given: the window's (the GPU hang
   limit), and longer on a virtual device (gl_warm.c, rhi_patience.h): there the compile thread's last call waits, without the
   CPU, behind whatever the other side of the machine compiles for a
   pipeline's first draw */
static uint64_t gl_compile_limit(void)
{
    return g_gl.warm ? rhi_patience_ns(g_gl.waits.limitNs) : g_gl.waits.limitNs;
}

void gl_compile_init(void)
{
    g_gl.compiler = NULL;
    g_gl.later = NULL;
    g_gl.parallelKhr = false;
    if (!s_lock) {
        s_lock = SDL_CreateMutex();
    }
    rhi_gl_release_leftovers("the next OpenGL start");
    if (!g_gl.hasWaits || !g_gl.window) {
        return; /* the tests and tools: the calling thread compiles, no line */
    }
    holdRead();
    const double limitS = (double)gl_compile_limit() / 1e9;
    const char *env = getenv("ICO_GL_COMPILE_THREAD");
    const char *why = "ICO_GL_COMPILE_THREAD=0";
    if (!s_lock) {
        why = "no mutex";
    } else if (!(env && env[0] == '0')) {
        g_gl.compiler = gl_compile_thread_make(false, &why);
    }
    if (g_gl.compiler) {
        GL_LOG_DIRECT("shaders: compiled on a thread of their own (a context of the same share "
                      "group, %s); the window takes its events meanwhile; a compile is given up "
                      "on after %.0f s without progress (%s; progress is the compile thread's "
                      "own CPU, the wall time without its clock), past it OpenGL does not "
                      "start",
                      g_gl.compiler->egl
                          ? (g_gl.compiler->noSurface
                                 ? "made through EGL on SDL's display and config, without a surface"
                                 : "made through EGL on SDL's display and config, on a 1x1 pbuffer "
                                   "of its own")
                      : g_gl.compiler->noSurface ? "without a surface"
                      : g_gl.compiler->ownWindow ? "on a hidden 1x1 window of its own"
                                                 : "on the game's window",
                      limitS,
                      !(limitS > 0.0) ? "no limit"
                      : g_gl.warm     ? "longer than the GPU hang limit: a virtual device's"
                                      : "the GPU hang limit");
        if (!g_gl.compiler->egl) {
            GL_LOG_DIRECT("shaders: the compile thread's context: %s",
                          gl_current_kind_words(&g_gl.compiler->kind));
        }
        return;
    }
    g_gl.parallelKhr =
        glf.MaxShaderCompilerThreadsKHR && (gl_has_extension("GL_KHR_parallel_shader_compile") ||
                                            gl_has_extension("GL_ARB_parallel_shader_compile"));
    if (g_gl.parallelKhr) {
        glf.MaxShaderCompilerThreadsKHR(0xFFFFFFFFu);
    }
    GL_LOG_DIRECT("shaders: no compile thread (%s); %s", why ? why : "?",
                  g_gl.parallelKhr ? "the driver's parallel compile (KHR_parallel_shader_compile) "
                                     "is polled with the window's events between, the same limit"
                                   : "each compile blocks the window until it returns");
}

/* the compile thread used the CPU in a window since the last call (*seen:
   the caller's count of such windows): the window's moved hook (rhi.h
   RhiWaitHooks.moved: the switch's watch, issue 233: one compile of 58.8 s
   and, on the next run, one past 60 s on an HD Graphics 2500, which the
   switch's 60 s watch ended the run in while the compile still used the
   CPU) */
static void gl_compile_moved(const GlProgress *pr, uint32_t *seen)
{
    if (pr->windowsThread != *seen) {
        *seen = pr->windowsThread;
        if (g_gl.waits.moved) {
            g_gl.waits.moved(g_gl.waits.ctx);
        }
    }
}

/* between two slices: the slow lines, the window's pump and moved hooks,
   the screen */
static void gl_compile_tick(const char *name, bool cached, uint64_t heldNs, uint64_t idleNs,
                            const GlProgress *pr, uint64_t *saidNs, uint32_t *seen)
{
    gl_compile_moved(pr, seen);
    if (g_gl.warm && g_gl.waits.moved) {
        g_gl.waits.moved(g_gl.waits.ctx); /* gl_compile_limit ends the wait, not the watch */
    }
    if (heldNs >= GL_COMPILE_SLOW_NS && (*saidNs == 0 || heldNs - *saidNs >= GL_COMPILE_EVERY_NS)) {
        *saidNs = heldNs;
        GL_LOG_DIRECT("shader %s: %s for %.1f s (the window takes its events meanwhile): "
                      "the compile thread's CPU %.1f s%s, the process's other threads %.1f s; "
                      "the last progress: %s; %.1f s without it of the limit %.0f s",
                      name,
                      cached ? "loading its program from the program cache (or compiling it, "
                               "should the driver refuse it)"
                             : "compiling",
                      (double)heldNs / 1e9, (double)gl_progress_thread_used(pr) / 1e9,
                      pr->haveThr ? "" : " (no clock)", (double)gl_progress_others_used(pr) / 1e9,
                      pr->lastBy == GL_PROGRESS_NONE ? "none yet" : gl_progress_by_text(pr->lastBy),
                      (double)idleNs / 1e9, (double)gl_compile_limit() / 1e9);
    }
    if (g_gl.waits.pump) {
        char what[128];
        snprintf(what, sizeof(what), "shader %s", name);
        g_gl.waits.pump(g_gl.waits.ctx, what, heldNs);
    }
    gl_start_screen_wait(heldNs, idleNs); /* the progress screen moves (gl_start_screen.c) */
}

/* the progress rule's readings (gl_cpu_clock.h) */
static void readings(const GlCpuThread *thr, bool *haveThr, uint64_t *t, bool *haveProc,
                     uint64_t *p, uint64_t *s)
{
    *haveThr = gl_cpu_thread_ns(thr, t);
    *haveProc = gl_cpu_process_ns(p);
    if (!gl_cpu_self_ns(s)) {
        *s = 0;
    }
}

static void progressBegin(GlProgress *pr, const GlCpuThread *thr, uint64_t now)
{
    bool ht, hp;
    uint64_t t = 0, p = 0, s = 0;
    readings(thr, &ht, &t, &hp, &p, &s);
    gl_progress_begin(pr, now, ht, t, hp, p, s);
}

static uint64_t progressStep(GlProgress *pr, const GlCpuThread *thr, uint64_t now)
{
    bool ht, hp;
    uint64_t t = 0, p = 0, s = 0;
    readings(thr, &ht, &t, &hp, &p, &s);
    return gl_progress_step(pr, now, t, p, s);
}

/* the abandon line: the compile made no progress for the limit */
static void abandonLine(const char *name, uint64_t heldNs, uint64_t idleNs, const GlProgress *pr,
                        const char *what)
{
    GL_LOG_DIRECT("shader %s: no progress for %.1f s, the limit (the GPU hang limit), in a "
                  "compile of %.1f s (the compile thread's CPU %.1f s%s, the process's other "
                  "threads %.1f s; the last progress: %s): %s",
                  name, (double)idleNs / 1e9, (double)heldNs / 1e9,
                  (double)gl_progress_thread_used(pr) / 1e9, pr->haveThr ? "" : " (no clock)",
                  (double)gl_progress_others_used(pr) / 1e9,
                  pr->lastBy == GL_PROGRESS_NONE ? "none" : gl_progress_by_text(pr->lastBy), what);
}

/* a compile of the start-up set given up on (the file's header says how) */
static void gl_compile_stalled(const char *name, uint64_t heldNs)
{
    g_gl.compileStalled = true;
    snprintf(g_gl.stalledName, sizeof(g_gl.stalledName), "%s", name);
    if (g_gl.waits.stalled) {
        g_gl.waits.stalled(g_gl.waits.ctx, name, heldNs);
    }
}

/* c's wait gave up on job j (may be NULL; under s_lock, unlocked on
   return): j freed or left to the thread, the queued ones failed for their
   waiters, a running one of another waiter failed by the thread if it
   returns; c left */
static void giveUp(GlCompiler *c, GlJob *j)
{
    c->abandoned = true;
    /* the compile the thread is inside: the one the reap line names */
    char name[96];
    snprintf(name, sizeof(name), "%s", c->running ? c->running->name : j ? j->name : "?");
    if (j && j->state == GL_JOB_QUEUED) {
        unlinkJob(c, j);
        free(j->text);
        free(j);
    } else if (j && j->state == GL_JOB_RUNNING) {
        j->dropped = true; /* its thread frees it if it returns */
    }
    failQueued(c);
    SDL_UnlockMutex(s_lock);
    gl_compile_leave(c, name);
}

/* the job's end on c's thread, waited for from the calling thread; false:
   given up on (c left, *idle and *held the times) */
static bool waitJob(GlCompiler *c, GlJob *j, uint64_t t0, uint64_t *heldOut)
{
    const uint64_t limit = gl_compile_limit();
    uint64_t said = 0;
    uint32_t seen = 0; /* the compile thread's windows with progress, told (gl_compile_moved) */
    GlProgress pr;
    SDL_LockMutex(s_lock);
    GlCpuThread thr = c->cpu;
    SDL_UnlockMutex(s_lock);
    progressBegin(&pr, &thr, gl_now_ns());
    SDL_LockMutex(s_lock);
    for (;;) {
        if (j->state != GL_JOB_DONE && j->state != GL_JOB_FAILED) {
            (void)SDL_WaitConditionTimeout(c->cond, s_lock, GL_COMPILE_SLICE_MS);
        }
        if (j->state == GL_JOB_DONE || j->state == GL_JOB_FAILED) {
            SDL_UnlockMutex(s_lock);
            *heldOut = gl_now_ns() - t0;
            rhi_patience_note(*heldOut); /* a long one that came back */
            return true;
        }
        /* the thread's progress, on this job or on one queued before it */
        const uint64_t now = gl_now_ns();
        const uint64_t idle = progressStep(&pr, &thr, now);
        const uint64_t held = now - t0;
        if (limit && idle >= limit) {
            *heldOut = held;
            char name[96];
            snprintf(name, sizeof(name), "%s", j->name);
            abandonLine(name, held, idle, &pr,
                        c->later ? "the compile is abandoned on the after-the-start thread (left "
                                   "inside the driver with its context, its window and the "
                                   "OpenGL library; the modules queued behind it are not made)"
                                 : "the compile is abandoned on its thread (left inside the "
                                   "driver with its context, its window and the OpenGL library), "
                                   "and OpenGL does not start");
            giveUp(c, j);
            return false;
        }
        SDL_UnlockMutex(s_lock);
        gl_compile_tick(j->name, j->cached, held, idle, &pr, &said, &seen);
        SDL_LockMutex(s_lock);
    }
}

static GlJob *newJob(GlCompiler *c, GLenum type, char *text, const char *name)
{
    GlJob *j = calloc(1, sizeof(*j));
    if (!j) {
        return NULL;
    }
    j->owner = c;
    j->type = type;
    j->text = text;
    snprintf(j->name, sizeof(j->name), "%s", name);
    j->postedNs = gl_now_ns();
    j->state = GL_JOB_QUEUED;
    return j;
}

/* queued on c (under s_lock) */
static void postJob(GlCompiler *c, GlJob *j)
{
    if (c->tail) {
        c->tail->next = j;
    } else {
        c->head = j;
    }
    c->tail = j;
    SDL_BroadcastCondition(c->cond);
}

/* on the compile thread; 0 when it was abandoned */
static GLuint gl_compile_on_thread(GlCompiler *c, GLenum type, char *text, const char *name,
                                   GLint *linked, char *log, size_t logSize, uint64_t *cpuNs,
                                   bool *hit)
{
    const uint64_t t0 = gl_now_ns();
    const bool cached = gl_binprog_has(type, text);
    GlJob *j = newJob(c, type, text, name);
    if (!j) {
        free(text);
        return 0;
    }
    j->cached = cached;
    SDL_LockMutex(s_lock);
    postJob(c, j);
    SDL_UnlockMutex(s_lock);
    uint64_t held = 0;
    if (!waitJob(c, j, t0, &held)) {
        g_gl.compiler = NULL; /* left to its thread (rhi_shutdown does not wait) */
        gl_compile_stalled(name, held);
        return 0;
    }
    const GLuint program = j->program;
    *linked = j->linked;
    *cpuNs = j->cpuNs;
    *hit = j->hit;
    snprintf(log, logSize, "%s", j->log);
    free(j);
    return program;
}

/* on this thread with KHR_parallel_shader_compile: polled; the driver
   compiles on threads of its own, so the progress is theirs */
static GLuint gl_compile_polled(GLenum type, char *text, const char *name, GLint *linked, char *log,
                                size_t logSize, bool *hit)
{
    const uint64_t t0 = gl_now_ns();
    const uint64_t limit = gl_compile_limit();
    uint64_t said = 0;
    uint32_t seen = 0; /* the compile thread's windows with progress, told (gl_compile_moved) */
    const bool cached = gl_binprog_has(type, text);
    GlProgFns fns;
    gl_prog_fns(&fns);
    GlProgBuild build;
    gl_prog_begin(&fns, type, text, name, &build); /* the program cache's, else compiled */
    free(text);
    const GLuint program = build.program;
    if (!program) {
        return gl_prog_end(&fns, &build, linked, log, logSize);
    }
    GlProgress pr;
    progressBegin(&pr, NULL, gl_now_ns());
    for (;;) {
        GLint done = GL_FALSE;
        glf.GetProgramiv(program, GL_COMPLETION_STATUS_KHR, &done);
        if (done) {
            break;
        }
        const uint64_t now = gl_now_ns();
        const uint64_t idle = progressStep(&pr, NULL, now);
        const uint64_t held = now - t0;
        if (limit && idle >= limit) {
            if (build.shader) {
                glf.DeleteShader(build.shader);
            }
            glf.DeleteProgram(program);
            abandonLine(name, held, idle, &pr,
                        "the compile is abandoned (the program deleted), and OpenGL does not "
                        "start");
            gl_compile_stalled(name, held);
            return 0;
        }
        gl_compile_tick(name, cached, held, idle, &pr, &said, &seen);
        SDL_DelayNS(2000000ull);
    }
    *hit = build.hit;
    return gl_prog_end(&fns, &build, linked, log, logSize);
}

/* a compile's time into the counts and its lines */
static void noteTime(const char *name, uint64_t ns, uint64_t cpuNs, bool haveCpu,
                     uint32_t planIndex)
{
    g_gl.compiles++;
    g_gl.compileNs += ns;
    g_gl.compileCpuNs += cpuNs;
    if (ns > g_gl.compileLongestNs) {
        g_gl.compileLongestNs = ns;
        snprintf(g_gl.compileLongestName, sizeof(g_gl.compileLongestName), "%s", name);
    }
    if (ns >= GL_COMPILE_SLOW_NS || (planIndex && ns >= GL_COMPILE_NOTE_NS)) {
        char cpu[64] = "";
        if (haveCpu) {
            snprintf(cpu, sizeof(cpu), "; the compile thread's CPU %.3f s", (double)cpuNs / 1e9);
        }
        char plan[48] = "";
        if (planIndex) {
            snprintf(plan, sizeof(plan), "; start-up shader %u", planIndex);
        }
        GL_LOG_DIRECT("shader %s: compiled in %.3f s%s%s", name, (double)ns / 1e9, cpu, plan);
    }
}

/* a read (rhi_gl_read_later) queued or running on c, a dropped one too: it
   can take as long as the host's answer, so a shader wanted now is not
   queued behind it but compiled by the calling thread */
static bool readBusy(GlCompiler *c)
{
    SDL_LockMutex(s_lock);
    bool busy = c->running && c->running->read;
    for (const GlJob *k = c->head; k && !busy; k = k->next) {
        busy = k->read != NULL;
    }
    SDL_UnlockMutex(s_lock);
    return busy;
}

GLuint gl_compile_program(GLenum type, char *text, const char *name, GLint *linked, char *log,
                          size_t logSize, uint32_t planIndex)
{
    *linked = GL_FALSE;
    if (logSize > 0) {
        log[0] = '\0';
    }
    if (g_gl.compileStalled) {
        free(text); /* the device's start has failed already */
        g_gl.notTried++;
        return 0;
    }
    const uint64_t t0 = gl_now_ns();
    uint64_t cpuNs = 0;
    bool haveCpu = false;
    bool hit = false; /* from the program cache (gl_binprog.c): no compile to count */
    GLuint program;
    if (g_gl.compiler && !readBusy(g_gl.compiler)) {
        program = gl_compile_on_thread(g_gl.compiler, type, text, name, linked, log, logSize,
                                       &cpuNs, &hit);
        haveCpu = true;
    } else if (g_gl.parallelKhr) {
        program = gl_compile_polled(type, text, name, linked, log, logSize, &hit);
    } else {
        uint64_t c0 = 0, c1 = 0;
        haveCpu = gl_cpu_self_ns(&c0);
        GlProgFns fns;
        gl_prog_fns(&fns);
        GlProgBuild build;
        gl_prog_begin(&fns, type, text, name, &build);
        free(text);
        program = gl_prog_end(&fns, &build, linked, log, logSize);
        hit = build.hit;
        haveCpu = haveCpu && gl_cpu_self_ns(&c1);
        cpuNs = haveCpu ? c1 - c0 : 0u;
    }
    if (!g_gl.compileStalled && !hit) {
        noteTime(name, gl_now_ns() - t0, cpuNs, haveCpu, planIndex);
    }
    return program;
}

/* ------------------------------------------------ a read off the device's thread
 * (rhi.h rhi_read_later): one at a time, on the start-up compile thread; a
 * shader made meanwhile is compiled by the calling thread (readBusy) */
static GlJob *s_read;
/* ICO_GL_FAKE_READ_LATER=1 (the tests without a window, so without a compile
 * thread): the read made on the calling thread, at the second look for it */
static GlReadJob s_fakeRead;
static int s_fakeLooks; /* 0: none asked for */

static bool readFake(void)
{
    const char *v = getenv("ICO_GL_FAKE_READ_LATER");
    return !g_gl.compiler && v && v[0] == '1';
}

bool rhi_gl_read_later_ok(void)
{
    if (readFake()) {
        return s_fakeLooks == 0;
    }
    return g_gl.compiler && s_lock && !s_read && !g_gl.compileStalled;
}

bool rhi_gl_read_later(uint32_t texture, uint32_t w, uint32_t h)
{
    const GlTexture *t = gl_get_texture((RhiTexture){texture});
    GlCompiler *c = g_gl.compiler;
    if (!rhi_gl_read_later_ok() || !t || !t->name || !w || !h || w > t->width || h > t->height) {
        return false;
    }
    if (readFake()) {
        s_fakeRead = (GlReadJob){t->name, glf.FenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0), w, h, 0};
        s_fakeLooks = 1;
        return true;
    }
    GlReadJob *r = calloc(1, sizeof(*r));
    GlJob *j = r ? newJob(c, 0, NULL, "the state picture's read") : NULL;
    if (!j) {
        free(r);
        return false;
    }
    r->tex = t->name;
    r->w = w;
    r->h = h;
    r->fence = glf.FenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    if (!r->fence) {
        free(r);
        free(j);
        return false;
    }
    glf.Flush(); /* another context waits for the fence: it must be on its way */
    j->read = r;
    SDL_LockMutex(s_lock);
    postJob(c, j);
    SDL_UnlockMutex(s_lock);
    s_read = j;
    return true;
}

int rhi_gl_read_later_take(uint8_t **rgba, double *ms)
{
    GlJob *j = s_read;
    if (s_fakeLooks) {
        if (s_fakeLooks++ == 1) {
            return 0;
        }
        s_fakeLooks = 0;
        GlReadFns f;
        gl_read_fns(&f);
        gl_read_run(&f, &s_fakeRead);
        *rgba = s_fakeRead.px;
        *ms = 0.0;
        return *rgba ? 1 : -1;
    }
    if (!j) {
        return -1;
    }
    SDL_LockMutex(s_lock);
    if (j->state == GL_JOB_RUNNING && j->owner->abandoned) {
        j->dropped = true; /* a compile's wait gave the thread up: it frees the job */
        SDL_UnlockMutex(s_lock);
        s_read = NULL;
        return -1;
    }
    const int state = j->state;
    SDL_UnlockMutex(s_lock);
    if (state == GL_JOB_QUEUED || state == GL_JOB_RUNNING) {
        return 0;
    }
    s_read = NULL;
    *rgba = state == GL_JOB_DONE ? j->read->px : NULL;
    *ms = (double)(j->endedNs - j->beganNs) / 1e6;
    if (*rgba) {
        j->read->px = NULL; /* the caller's */
    }
    freeRead(j->read);
    free(j);
    return *rgba ? 1 : -1;
}

void rhi_gl_read_later_drop(void)
{
    GlJob *j = s_read;
    if (s_fakeLooks) {
        s_fakeLooks = 0;
        glf.DeleteSync(s_fakeRead.fence);
    }
    if (!j) {
        return;
    }
    s_read = NULL;
    SDL_LockMutex(s_lock);
    if (j->state == GL_JOB_RUNNING) {
        j->dropped = true; /* its thread frees it */
        SDL_UnlockMutex(s_lock);
        return;
    }
    if (j->state == GL_JOB_QUEUED) {
        unlinkJob(j->owner, j);
    }
    SDL_UnlockMutex(s_lock);
    freeRead(j->read);
    free(j);
}

/* ------------------------------------------------------- after the start */

GlJob *gl_compile_later_post(GLenum type, char *text, const char *name)
{
    if (!g_gl.compiler || g_gl.compileStalled || g_gl.laterStalled || !s_lock) {
        return NULL; /* compiled now, as before */
    }
    if (!g_gl.later) {
        if (!SDL_IsMainThread()) {
            return NULL;
        }
        const char *why = "?";
        g_gl.later = gl_compile_thread_make(true, &why);
        if (!g_gl.later) {
            g_gl.laterStalled = true; /* not tried again this device */
            GL_LOG_DIRECT("shaders after the start: no thread of their own (%s): each is "
                          "compiled when it is made, as before",
                          why);
            return NULL;
        }
        GL_LOG_DIRECT("shaders after the start: a second compile thread (%s) takes the modules "
                      "the renderer draws with only later (the VU program entries under the "
                      "vertex pre-pass), in the order asked; a pipeline that needs one before it "
                      "is ready waits for it",
                      g_gl.later->egl
                          ? (g_gl.later->noSurface ? "made through EGL, without a surface"
                                                   : "made through EGL, on a 1x1 pbuffer")
                      : g_gl.later->noSurface ? "without a surface"
                      : g_gl.later->ownWindow ? "on a hidden 1x1 window of its own"
                                              : "on the game's window");
    }
    const bool cached = gl_binprog_has(type, text);
    GlJob *j = newJob(g_gl.later, type, text, name);
    if (!j) {
        return NULL;
    }
    j->cached = cached;
    SDL_LockMutex(s_lock);
    postJob(g_gl.later, j);
    SDL_UnlockMutex(s_lock);
    g_gl.laterPosted++;
    return j;
}

GLuint gl_compile_later_take(GlJob *j)
{
    const uint64_t t0 = gl_now_ns();
    SDL_LockMutex(s_lock);
    GlCompiler *c = g_gl.later;
    if (j->state == GL_JOB_RUNNING && (!c || c->abandoned)) {
        /* its compile is the one the thread was left inside (a wait for
           another module gave the thread up): the thread still writes to
           the job should the driver return, so it is the thread's to free
           (dropped), as gl_compile_later_forget does */
        j->dropped = true;
        char left[sizeof(j->name)];
        memcpy(left, j->name, sizeof(left));
        SDL_UnlockMutex(s_lock);
        g_gl.laterFailed++;
        GL_LOG("shader %s: not made (its compile was left inside the driver on the "
               "after-the-start thread, given up on; the thread frees it if the driver returns)",
               left);
        return 0;
    }
    const bool waits = j->state == GL_JOB_QUEUED || j->state == GL_JOB_RUNNING;
    if (waits && j->state == GL_JOB_QUEUED) {
        j->wanted = true;
        if (c) {
            SDL_BroadcastCondition(c->cond);
        }
    }
    SDL_UnlockMutex(s_lock);
    char name[sizeof(j->name)];
    memcpy(name, j->name, sizeof(name));
    if (waits && c) {
        uint64_t held = 0;
        if (!waitJob(c, j, t0, &held)) {
            g_gl.later = NULL;
            g_gl.laterStalled = true;
            g_gl.laterFailed++;
            return 0; /* j is the thread's (dropped) or freed */
        }
        g_gl.laterWaits++;
        g_gl.laterWaitNs += held;
        GL_LOG_DIRECT("shader %s: a pipeline waited %.2f s for its compile after the start (%s)",
                      name, (double)held / 1e9,
                      j->state == GL_JOB_DONE ? "made" : "its thread had stopped");
    }
    GLuint program = 0;
    if (j->state == GL_JOB_DONE) {
        program = j->program;
        if (!j->hit) {
            noteTime(name, j->endedNs - j->beganNs, j->cpuNs, true, 0u);
        }
        if (program && j->linked != GL_TRUE) {
            char first[256];
            firstLine(j->log, first, sizeof(first));
            GL_LOG("shader %s: %s", name, first[0] ? first : "not linked");
            glf.DeleteProgram(program);
            program = 0;
        }
    } else {
        GL_LOG("shader %s: not made (the after-the-start compile thread had stopped)", name);
    }
    if (!program) {
        g_gl.laterFailed++;
    } else {
        g_gl.laterMade++;
    }
    free(j->text);
    free(j);
    return program;
}

void gl_compile_later_forget(GlJob *j)
{
    if (!j) {
        return;
    }
    SDL_LockMutex(s_lock);
    if (j->state == GL_JOB_QUEUED && j->owner) {
        unlinkJob(j->owner, j);
    } else if (j->state == GL_JOB_RUNNING) {
        j->dropped = true; /* its thread frees it */
        SDL_UnlockMutex(s_lock);
        return;
    }
    SDL_UnlockMutex(s_lock);
    if (j->state == GL_JOB_DONE && j->program && glf.DeleteProgram) {
        glf.DeleteProgram(j->program);
    }
    free(j->text);
    free(j);
}

/* rhi_shutdown: c's queued compiles dropped, the one running waited for
   under the limit (then left), the thread ended and freed */
static void gl_compile_stop(GlCompiler *c)
{
    const uint64_t t0 = gl_now_ns();
    const uint64_t limit = gl_compile_limit();
    uint64_t said = 0;
    uint32_t seen = 0; /* the compile thread's windows with progress, told (gl_compile_moved) */
    GlProgress pr;
    SDL_LockMutex(s_lock);
    c->quit = true;
    failQueued(c);
    SDL_BroadcastCondition(c->cond);
    GlCpuThread thr = c->cpu;
    SDL_UnlockMutex(s_lock);
    progressBegin(&pr, &thr, t0);
    SDL_LockMutex(s_lock);
    while (!c->ended) {
        (void)SDL_WaitConditionTimeout(c->cond, s_lock, GL_COMPILE_SLICE_MS);
        if (c->ended) {
            break;
        }
        const uint64_t now = gl_now_ns();
        const uint64_t idle = progressStep(&pr, &thr, now);
        GlJob *r = c->running;
        char name[96];
        snprintf(name, sizeof(name), "%s", r ? r->name : "?");
        if (limit && idle >= limit) {
            abandonLine(name, now - t0, idle, &pr,
                        "left inside the driver as the device goes (its context, its window and "
                        "the OpenGL library kept)");
            giveUp(c, NULL); /* the running job stays its shader's: failed if it returns */
            return;
        }
        SDL_UnlockMutex(s_lock);
        if (now - t0 >= GL_COMPILE_SLOW_NS &&
            (said == 0 || now - t0 - said >= GL_COMPILE_EVERY_NS)) {
            said = now - t0;
            GL_LOG_DIRECT("shaders: %s waited for before the device goes: %.1f s so far in the "
                          "compile of %s (the compile thread's CPU %.1f s)",
                          roleWords(c), (double)(now - t0) / 1e9, name,
                          (double)gl_progress_thread_used(&pr) / 1e9);
        }
        gl_compile_moved(&pr, &seen);
        if (g_gl.waits.pump) {
            g_gl.waits.pump(g_gl.waits.ctx, "a shader compile", now - t0);
        }
        SDL_LockMutex(s_lock);
    }
    SDL_UnlockMutex(s_lock);
    SDL_WaitThread(c->thread, NULL);
    gl_compile_free(c); /* the thread released its context before it ended */
}

void gl_compile_shutdown(void)
{
    rhi_gl_read_later_drop();
    GlCompiler *c = g_gl.compiler;
    if (g_gl.compiles || g_gl.compileStalled) {
        char stalled[200] = "";
        if (g_gl.compileStalled) {
            snprintf(stalled, sizeof(stalled), "; %s given up on, %u not tried after it",
                     g_gl.stalledName, g_gl.notTried);
        }
        GL_LOG("shaders: %u compiled in %.1f s (the compile thread's CPU %.1f s), the longest %s "
               "%.0f ms%s%s",
               g_gl.compiles, (double)g_gl.compileNs / 1e9, (double)g_gl.compileCpuNs / 1e9,
               g_gl.compileLongestName[0] ? g_gl.compileLongestName : "?",
               (double)g_gl.compileLongestNs / 1e6, c ? " (on the compile thread)" : "", stalled);
    }
    if (g_gl.laterPosted) {
        GL_LOG("shaders after the start: %u queued, %u taken by a pipeline (%u waited for, %.1f s "
               "in all), %u failed",
               g_gl.laterPosted, g_gl.laterMade + g_gl.laterFailed, g_gl.laterWaits,
               (double)g_gl.laterWaitNs / 1e9, g_gl.laterFailed);
    }
    if (g_gl.later) {
        GlCompiler *l = g_gl.later;
        g_gl.later = NULL;
        gl_compile_stop(l);
    }
    if (c) {
        g_gl.compiler = NULL;
        gl_compile_stop(c);
    }
    rhi_gl_release_leftovers("the OpenGL device's end");
}

/* ------------------------------------------------- the EGL compile context
 * OpenGL ES where SDL makes no second window (Android): the Pixel 4 XL's
 * first OpenGL ES run had no compile thread ("its context could not be made
 * current on the thread": the context was made for the game's window, whose
 * surface the window's thread holds current, and EGL makes a surface current
 * on one thread at a time), so each of the start's 150 compiles blocked the
 * window (55.8 s).  Here, on the window's thread with the device's context
 * current: SDL's EGL display and config (SDL_EGL_GetCurrentDisplay,
 * SDL_EGL_GetCurrentConfig), a context of the device's share group of the
 * same OpenGL ES version made with eglCreateContext, and a surface only
 * where EGL_KHR_surfaceless_context is missing (a 1x1 pbuffer of the same
 * config, which must allow one).  The entry points come from SDL's EGL
 * library (SDL_EGL_GetProcAddress) */
#if !defined(EGL_CONTEXT_MAJOR_VERSION)
#define EGL_CONTEXT_MAJOR_VERSION 0x3098
#endif
#if !defined(EGL_CONTEXT_MINOR_VERSION)
#define EGL_CONTEXT_MINOR_VERSION 0x30FB
#endif

typedef struct GlEgl {
    bool loaded, ok;
    void *(*createContext)(void *, void *, void *, const int32_t *);
    unsigned (*destroyContext)(void *, void *);
    unsigned (*makeCurrent)(void *, void *, void *, void *);
    void *(*createPbuffer)(void *, void *, const int32_t *);
    unsigned (*destroySurface)(void *, void *);
    const char *(*queryString)(void *, int32_t);
    unsigned (*getConfigAttrib)(void *, void *, int32_t, int32_t *);
    int32_t (*getError)(void);
    unsigned (*bindApi)(unsigned);
} GlEgl;

static GlEgl s_egl;

#define GL_EGL_EXTENSIONS 0x3055
#define GL_EGL_SURFACE_TYPE 0x3033
#define GL_EGL_PBUFFER_BIT 0x0001
#define GL_EGL_WIDTH 0x3057
#define GL_EGL_HEIGHT 0x3056
#define GL_EGL_NONE 0x3038
#define GL_EGL_OPENGL_ES_API 0x30A0

static bool gl_egl_load(void)
{
    if (s_egl.loaded) {
        return s_egl.ok;
    }
    s_egl.loaded = true;
    s_egl.createContext = (void *(*)(void *, void *, void *,
                                     const int32_t *))SDL_EGL_GetProcAddress("eglCreateContext");
    s_egl.destroyContext =
        (unsigned (*)(void *, void *))SDL_EGL_GetProcAddress("eglDestroyContext");
    s_egl.makeCurrent =
        (unsigned (*)(void *, void *, void *, void *))SDL_EGL_GetProcAddress("eglMakeCurrent");
    s_egl.createPbuffer = (void *(*)(void *, void *, const int32_t *))SDL_EGL_GetProcAddress(
        "eglCreatePbufferSurface");
    s_egl.destroySurface =
        (unsigned (*)(void *, void *))SDL_EGL_GetProcAddress("eglDestroySurface");
    s_egl.queryString = (const char *(*)(void *, int32_t))SDL_EGL_GetProcAddress("eglQueryString");
    s_egl.getConfigAttrib = (unsigned (*)(void *, void *, int32_t,
                                          int32_t *))SDL_EGL_GetProcAddress("eglGetConfigAttrib");
    s_egl.getError = (int32_t (*)(void))SDL_EGL_GetProcAddress("eglGetError");
    s_egl.bindApi = (unsigned (*)(unsigned))SDL_EGL_GetProcAddress("eglBindAPI");
    s_egl.ok = s_egl.createContext && s_egl.destroyContext && s_egl.makeCurrent &&
               s_egl.createPbuffer && s_egl.destroySurface && s_egl.queryString &&
               s_egl.getConfigAttrib && s_egl.getError && s_egl.bindApi;
    return s_egl.ok;
}

/* an extension in EGL's list for the display, as a whole word */
static bool gl_egl_has(void *dpy, const char *name)
{
    const char *list = s_egl.queryString(dpy, GL_EGL_EXTENSIONS);
    const size_t n = strlen(name);
    for (const char *p = list; p && (p = strstr(p, name)) != NULL; p += n) {
        if ((p == list || p[-1] == ' ') && (p[n] == ' ' || p[n] == '\0')) {
            return true;
        }
    }
    return false;
}

static bool gl_egl_make(GlCompiler *c, const char **why)
{
    static char err[160];
    void *dpy = (void *)SDL_EGL_GetCurrentDisplay();
    void *cfg = (void *)SDL_EGL_GetCurrentConfig();
    if (!dpy || !cfg) {
        *why = "SDL's video driver is not on EGL";
        return false;
    }
    if (!gl_egl_load()) {
        *why = "EGL's entry points not found through SDL";
        return false;
    }
    if (!g_gl.context) {
        *why = "no device context to share with";
        return false;
    }
    /* the device's context is SDL's EGLContext (SDL_GLContext is it on
       SDL's EGL drivers) */
    const int32_t attrs[] = {EGL_CONTEXT_MAJOR_VERSION, g_gl.major, EGL_CONTEXT_MINOR_VERSION,
                             g_gl.minor, GL_EGL_NONE};
    (void)s_egl.bindApi(GL_EGL_OPENGL_ES_API);
    void *ctx = s_egl.createContext(dpy, cfg, (void *)g_gl.context, attrs);
    if (!ctx) {
        snprintf(err, sizeof err, "eglCreateContext failed, EGL error 0x%04x",
                 (unsigned)s_egl.getError());
        *why = err;
        return false;
    }
    void *surf = NULL;
    if (!gl_egl_has(dpy, "EGL_KHR_surfaceless_context")) {
        int32_t types = 0;
        (void)s_egl.getConfigAttrib(dpy, cfg, GL_EGL_SURFACE_TYPE, &types);
        const int32_t pb[] = {GL_EGL_WIDTH, 1, GL_EGL_HEIGHT, 1, GL_EGL_NONE};
        surf = (types & GL_EGL_PBUFFER_BIT) ? s_egl.createPbuffer(dpy, cfg, pb) : NULL;
        if (!surf) {
            (void)s_egl.destroyContext(dpy, ctx);
            snprintf(err, sizeof err,
                     "no EGL_KHR_surfaceless_context and no 1x1 pbuffer of SDL's config (%s)",
                     (types & GL_EGL_PBUFFER_BIT) ? "eglCreatePbufferSurface failed"
                                                  : "the config allows none");
            *why = err;
            return false;
        }
    }
    c->egl = true;
    c->eglDisplay = dpy;
    c->eglContext = ctx;
    c->eglSurface = surf;
    return true;
}

static bool gl_egl_current(GlCompiler *c, bool on)
{
    if (on) {
        (void)s_egl.bindApi(GL_EGL_OPENGL_ES_API); /* per thread */
        return s_egl.makeCurrent(c->eglDisplay, c->eglSurface, c->eglSurface, c->eglContext) != 0;
    }
    return s_egl.makeCurrent(c->eglDisplay, NULL, NULL, NULL) != 0;
}

static void gl_egl_free(GlCompiler *c)
{
    if (!c->egl) {
        return;
    }
    if (c->eglContext) {
        (void)s_egl.destroyContext(c->eglDisplay, c->eglContext);
    }
    if (c->eglSurface) {
        (void)s_egl.destroySurface(c->eglDisplay, c->eglSurface);
    }
    c->egl = false;
    c->eglContext = c->eglSurface = NULL;
}

/* OpenGL ES (under s_lock, on the after-the-start thread): its queue held
 * while the start-up thread has a module queued or compiling, unless a
 * pipeline waits for one of its own (wanted).  The Pixel 4 XL's first
 * OpenGL ES run with both threads (rc6, the second made through EGL) took
 * 88.4 s to the start screen's end against rc5's 59.3 s with the start-up
 * thread alone: vu_particle_vs compiled in 4.49 s on 0.196 s of the
 * thread's CPU (rc5: 0.116 s on 0.115 s), the other threads on a core
 * meanwhile, so Qualcomm's driver ran one compile at a time and the
 * start-up set waited behind the later VU modules.  The first hold logged */
static bool gl_compile_later_held(GlCompiler *c)
{
    static bool said;
    const GlCompiler *start = g_gl.compiler;
    if (!c->later || !gl_profile_es() || !start) {
        return false;
    }
    /* a compile there, not a read (rhi_gl_read_later) */
    bool compiles = start->running && !start->running->read;
    for (const GlJob *k = start->head; k && !compiles; k = k->next) {
        compiles = k->read == NULL;
    }
    if (!compiles) {
        return false;
    }
    for (const GlJob *k = c->head; k; k = k->next) {
        if (k->wanted) {
            return false;
        }
    }
    if (!said) {
        said = true;
        GL_LOG_DIRECT("shaders after the start: held while the start-up shaders compile (OpenGL "
                      "ES: one compile at a time in the driver; a pipeline that waits for one "
                      "of them takes it at once)");
    }
    return true;
}

/* ------------------------------------------------------ the context's kind
 * On the window's thread with the device's context current: whether that
 * context is EGL's (SDL has an EGL display and eglGetCurrentContext
 * answers the context itself: SDL_GLContext is the EGLContext on SDL's EGL
 * drivers, a GLXContext, an HGLRC or an NSOpenGLContext elsewhere), and
 * whether its display and its OpenGL allow it current without a surface
 * (gl_current.h; the conditions SDL_EGL_CreateContext sets its flag by,
 * here for this context alone) */
#define GL_EGL_VERSION 0x3054

static void gl_ctx_kind_read(GlCtxKind *k)
{
    memset(k, 0, sizeof *k);
    void *dpy = (void *)SDL_EGL_GetCurrentDisplay();
    if (!dpy || !g_gl.context) {
        return;
    }
    void *(*currentContext)(void) = (void *(*)(void))SDL_EGL_GetProcAddress("eglGetCurrentContext");
    const char *(*queryString)(void *, int32_t) =
        (const char *(*)(void *, int32_t))SDL_EGL_GetProcAddress("eglQueryString");
    if (!currentContext || !queryString || currentContext() != (void *)g_gl.context) {
        return;
    }
    k->egl = true;
    k->eglNoSurface =
        gl_current_egl_15(queryString(dpy, GL_EGL_VERSION)) ||
        gl_current_listed(queryString(dpy, GL_EGL_EXTENSIONS), "EGL_KHR_surfaceless_context");
    k->clientNoSurface =
        gl_profile_es() ? gl_has_extension("GL_OES_surfaceless_context") : g_gl.major >= 3;
}
