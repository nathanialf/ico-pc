/*
 * port/diagnose/dg_probe_card.c
 *
 * The probes of the graphics chip through the graphics device's primary
 * node (dg_probe.h; docs/port/DIAGNOSE.md, "The primary node").
 *
 * A graphics device has two nodes in /dev/dri: the render node
 * (renderD128, which Mesa opens for a window's OpenGL and Vulkan) and the
 * primary node (card0).  Where the user may open the primary node and not
 * the render node (ChromeOS's Linux: the user is in the group video and
 * not in render), each probe here says whether one route to the chip
 * through that node works on this system, with nothing changed on it and
 * no rights asked for:
 *
 *   "card"      a GBM device on the node (or, for the same test drawn by
 *               the processor, Mesa's software renderer without a window),
 *               EGL on it, an OpenGL or OpenGL ES context: its strings, what
 *               the game's backend needs of it, a draw test into a 512x448
 *               target (a shaded and a textured pixel by the wall clock
 *               around glFinish) and what reading a picture back costs
 *   "cardshow"  pictures drawn so and shown in a window: read back into
 *               shared memory (X11: SDL's window surface; Wayland: wl_shm
 *               buffers on SDL's window), or on Wayland handed over
 *               without a copy (the GBM surface's buffers as dmabufs through
 *               zwp_linux_dmabuf_v1)
 *   "venus"     whether Mesa's Vulkan driver for the virtual GPU lists a
 *               device (libvulkan with the driver's file alone)
 *
 * dg_card_ns_enter puts the primary node in the render node's place for
 * the calling process alone (a user and mount namespace of its own): Mesa's
 * Vulkan driver opens the render node's path only.  Nothing outside the
 * process changes.
 *
 * Every library is opened at run time (dlopen); one that is absent is
 * reported.  The OpenGL functions come from eglGetProcAddress, so the
 * system's OpenGL ES library (libGLESv2.so.2) is not needed.
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE /* unshare, memfd_create, dlinfo */
#endif
#include "dg_probe.h"

#include <SDL3/SDL.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <linux/sched.h> /* CLONE_NEWUSER, CLONE_NEWNS */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

/* glibc's <sched.h> declares it; that name is port/platform/sched.h's on
   this target's include path */
extern int unshare(int flags);

#include "end_watch.h"
#include "gl/gl_es_needs.h"

#define DG_CARD_W 512 /* the draw test's target: the game's first frame */
#define DG_CARD_H 448
#define DG_SHOW_W 640 /* the pictures shown */
#define DG_SHOW_H 448
#define DG_SHOW_PICTURES 30

static double now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1e3 + (double)ts.tv_nsec / 1e6;
}

static int cmp_d(const void *a, const void *b)
{
    const double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y ? 1 : 0;
}

static double median(double *v, int n)
{
    if (n <= 0) {
        return 0.0;
    }
    qsort(v, (size_t)n, sizeof v[0], cmp_d);
    return n % 2 ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]);
}

/* --- the primary node ---------------------------------------------------- */

int dg_card_node_open(char *path, size_t size)
{
    for (int i = 0; i < 16; i++) {
        char p[64];
        snprintf(p, sizeof p, "/dev/dri/card%d", i);
        const int fd = open(p, O_RDWR | O_CLOEXEC);
        if (fd >= 0) {
            if (path != NULL) {
                snprintf(path, size, "%s", p);
            }
            return fd;
        }
    }
    return -1;
}

int dg_card_ns_enter(const char *card, const char *render, char *why, size_t size)
{
    char map[64];
    const unsigned uid = (unsigned)getuid(), gid = (unsigned)getgid();

    static const struct {
        const char *file;
        int id; /* 0 the fixed word, 1 the user, 2 the group */
    } files[] = {{"/proc/self/setgroups", 0}, {"/proc/self/uid_map", 1}, {"/proc/self/gid_map", 2}};

    if (unshare(CLONE_NEWUSER | CLONE_NEWNS) != 0) {
        snprintf(why, size, "a user namespace is not given to this user (unshare: %s)",
                 strerror(errno));
        return -1;
    }
    for (size_t i = 0; i < sizeof files / sizeof files[0]; i++) {
        const int fd = open(files[i].file, O_WRONLY | O_CLOEXEC);
        int n;
        if (files[i].id == 0) {
            n = snprintf(map, sizeof map, "deny");
        } else {
            const unsigned id = files[i].id == 1 ? uid : gid;
            n = snprintf(map, sizeof map, "%u %u 1", id, id);
        }
        if (fd < 0 || write(fd, map, (size_t)n) != n) {
            snprintf(why, size, "%s: %s", files[i].file, strerror(errno));
            if (fd >= 0) {
                close(fd);
            }
            return -1;
        }
        close(fd);
    }
    /* nothing of this process's mounts reaches the system's */
    if (mount(NULL, "/", NULL, MS_REC | MS_PRIVATE, NULL) != 0) {
        snprintf(why, size, "the mounts of the namespace were not made its own (%s)",
                 strerror(errno));
        return -1;
    }
    if (mount(card, render, NULL, MS_BIND, NULL) != 0) {
        snprintf(why, size, "%s was not put in %s's place (mount: %s)", card, render,
                 strerror(errno));
        return -1;
    }
    {
        const int fd = open(render, O_RDWR | O_CLOEXEC);
        if (fd < 0) {
            snprintf(why, size, "%s in %s's place does not open (%s)", card, render,
                     strerror(errno));
            return -1;
        }
        close(fd);
    }
    why[0] = '\0';
    return 0;
}

/* --- EGL, GBM and OpenGL by name ----------------------------------------- */

typedef unsigned int GLenum, GLuint, GLbitfield;
typedef int GLint, GLsizei;
typedef float GLfloat;
typedef char GLchar;
typedef unsigned char GLubyte;

#define EGL_PLATFORM_GBM_KHR 0x31D7
#define EGL_PLATFORM_SURFACELESS_MESA 0x31DD
#define EGL_OPENGL_ES_API 0x30A0
#define EGL_OPENGL_API 0x30A2
#define EGL_VENDOR 0x3053
#define EGL_VERSION 0x3054
#define EGL_EXTENSIONS 0x3055
#define EGL_CLIENT_APIS 0x308D
#define EGL_SURFACE_TYPE 0x3033
#define EGL_WINDOW_BIT 0x0004
#define EGL_PBUFFER_BIT 0x0001
#define EGL_RENDERABLE_TYPE 0x3040
#define EGL_OPENGL_BIT 0x0008
#define EGL_OPENGL_ES3_BIT 0x0040
#define EGL_RED_SIZE 0x3024
#define EGL_GREEN_SIZE 0x3023
#define EGL_BLUE_SIZE 0x3022
#define EGL_ALPHA_SIZE 0x3021
#define EGL_NATIVE_VISUAL_ID 0x302E
#define EGL_NONE 0x3038
#define EGL_CONTEXT_MAJOR_VERSION 0x3098
#define EGL_CONTEXT_MINOR_VERSION 0x30FB
#define EGL_CONTEXT_OPENGL_PROFILE_MASK 0x30FD
#define EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT 0x1

#define GBM_FORMAT_XRGB8888 0x34325258u /* 'XR24' */
#define GBM_BO_USE_SCANOUT 0x1u
#define GBM_BO_USE_RENDERING 0x4u

#define GL_VENDOR 0x1F00
#define GL_RENDERER 0x1F01
#define GL_VERSION 0x1F02
#define GL_EXTENSIONS 0x1F03
#define GL_SHADING_LANGUAGE_VERSION 0x8B8C
#define GL_MAJOR_VERSION 0x821B
#define GL_MINOR_VERSION 0x821C
#define GL_NUM_EXTENSIONS 0x821D
#define GL_MAX_TEXTURE_SIZE 0x0D33
#define GL_MAX_VERTEX_SHADER_STORAGE_BLOCKS 0x90D6
#define GL_MAX_SHADER_STORAGE_BUFFER_BINDINGS 0x90DD
#define GL_TEXTURE_2D 0x0DE1
#define GL_RGBA 0x1908
#define GL_BGRA 0x80E1
#define GL_RGBA8 0x8058
#define GL_UNSIGNED_BYTE 0x1401
#define GL_TEXTURE_MAG_FILTER 0x2800
#define GL_TEXTURE_MIN_FILTER 0x2801
#define GL_LINEAR 0x2601
#define GL_FRAMEBUFFER 0x8D40
#define GL_COLOR_ATTACHMENT0 0x8CE0
#define GL_FRAMEBUFFER_COMPLETE 0x8CD5
#define GL_COLOR_BUFFER_BIT 0x4000
#define GL_SCISSOR_TEST 0x0C11
#define GL_FRAGMENT_SHADER 0x8B30
#define GL_VERTEX_SHADER 0x8B31
#define GL_COMPILE_STATUS 0x8B81
#define GL_LINK_STATUS 0x8B82
#define GL_TRIANGLES 0x0004
#define GL_PACK_ALIGNMENT 0x0D05

typedef void (*GlProc)(void);

typedef struct Egl {
    void *lib;
    void *(*GetPlatformDisplay)(unsigned, void *, const intptr_t *);
    unsigned (*Initialize)(void *, int *, int *);
    unsigned (*Terminate)(void *);
    const char *(*QueryString)(void *, int);
    unsigned (*BindAPI)(unsigned);
    unsigned (*ChooseConfig)(void *, const int *, void **, int, int *);
    unsigned (*GetConfigAttrib)(void *, void *, int, int *);
    void *(*CreateContext)(void *, void *, void *, const int *);
    unsigned (*DestroyContext)(void *, void *);
    void *(*CreatePlatformWindowSurface)(void *, void *, void *, const intptr_t *);
    unsigned (*DestroySurface)(void *, void *);
    unsigned (*MakeCurrent)(void *, void *, void *, void *);
    unsigned (*SwapBuffers)(void *, void *);
    GlProc (*GetProcAddress)(const char *);
    int (*GetError)(void);
} Egl;

typedef struct Gbm {
    void *lib;
    void *(*create_device)(int);
    void (*device_destroy)(void *);
    const char *(*device_get_backend_name)(void *);
    void *(*surface_create)(void *, uint32_t, uint32_t, uint32_t, uint32_t);
    void (*surface_destroy)(void *);
    void *(*surface_lock_front_buffer)(void *);
    void (*surface_release_buffer)(void *, void *);
    int (*bo_get_fd)(void *);
    uint32_t (*bo_get_stride)(void *);
    uint64_t (*bo_get_modifier)(void *);
} Gbm;

typedef struct Gl {
    const GLubyte *(*GetString)(GLenum);
    const GLubyte *(*GetStringi)(GLenum, GLuint);
    void (*GetIntegerv)(GLenum, GLint *);
    GLenum (*GetError)(void);
    void (*GenFramebuffers)(GLsizei, GLuint *);
    void (*BindFramebuffer)(GLenum, GLuint);
    void (*FramebufferTexture2D)(GLenum, GLenum, GLenum, GLuint, GLint);
    GLenum (*CheckFramebufferStatus)(GLenum);
    void (*GenTextures)(GLsizei, GLuint *);
    void (*BindTexture)(GLenum, GLuint);
    void (*TexImage2D)(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *);
    void (*TexParameteri)(GLenum, GLenum, GLint);
    void (*Viewport)(GLint, GLint, GLsizei, GLsizei);
    void (*Scissor)(GLint, GLint, GLsizei, GLsizei);
    void (*Enable)(GLenum);
    void (*Disable)(GLenum);
    void (*ClearColor)(GLfloat, GLfloat, GLfloat, GLfloat);
    void (*Clear)(GLbitfield);
    GLuint (*CreateShader)(GLenum);
    void (*ShaderSource)(GLuint, GLsizei, const GLchar *const *, const GLint *);
    void (*CompileShader)(GLuint);
    void (*GetShaderiv)(GLuint, GLenum, GLint *);
    void (*GetShaderInfoLog)(GLuint, GLsizei, GLsizei *, GLchar *);
    GLuint (*CreateProgram)(void);
    void (*AttachShader)(GLuint, GLuint);
    void (*LinkProgram)(GLuint);
    void (*GetProgramiv)(GLuint, GLenum, GLint *);
    void (*UseProgram)(GLuint);
    GLint (*GetUniformLocation)(GLuint, const GLchar *);
    void (*Uniform1i)(GLint, GLint);
    void (*Uniform4f)(GLint, GLfloat, GLfloat, GLfloat, GLfloat);
    void (*GenVertexArrays)(GLsizei, GLuint *);
    void (*BindVertexArray)(GLuint);
    void (*DrawArrays)(GLenum, GLint, GLsizei);
    void (*Finish)(void);
    void (*ReadPixels)(GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void *);
    void (*PixelStorei)(GLenum, GLint);
} Gl;

typedef struct Ctx {
    Egl egl;
    Gbm gbm;
    Gl gl;
    int fd;        /* the node, -1 none */
    void *gbmDev;  /* NULL: the processor's renderer without a window */
    void *gbmSurf; /* the GBM surface, NULL none */
    void *dpy, *config, *ctx, *surf;
    int es, major, minor;
    char node[64];
    char *exts; /* "name name ..." */
    int nexts;
} Ctx;

#define SYM(lib, field, name) (*(void **)&(field) = dlsym((lib), (name)))

static int egl_load(Egl *e, char *why, size_t size)
{
    memset(e, 0, sizeof *e);
    e->lib = dlopen("libEGL.so.1", RTLD_NOW | RTLD_GLOBAL);
    if (e->lib == NULL) {
        snprintf(why, size, "libEGL.so.1 does not load: %s", dlerror());
        return -1;
    }
    SYM(e->lib, e->GetPlatformDisplay, "eglGetPlatformDisplay");
    SYM(e->lib, e->Initialize, "eglInitialize");
    SYM(e->lib, e->Terminate, "eglTerminate");
    SYM(e->lib, e->QueryString, "eglQueryString");
    SYM(e->lib, e->BindAPI, "eglBindAPI");
    SYM(e->lib, e->ChooseConfig, "eglChooseConfig");
    SYM(e->lib, e->GetConfigAttrib, "eglGetConfigAttrib");
    SYM(e->lib, e->CreateContext, "eglCreateContext");
    SYM(e->lib, e->DestroyContext, "eglDestroyContext");
    SYM(e->lib, e->CreatePlatformWindowSurface, "eglCreatePlatformWindowSurface");
    SYM(e->lib, e->DestroySurface, "eglDestroySurface");
    SYM(e->lib, e->MakeCurrent, "eglMakeCurrent");
    SYM(e->lib, e->SwapBuffers, "eglSwapBuffers");
    SYM(e->lib, e->GetProcAddress, "eglGetProcAddress");
    SYM(e->lib, e->GetError, "eglGetError");
    if (e->GetPlatformDisplay == NULL || e->Initialize == NULL || e->QueryString == NULL ||
        e->BindAPI == NULL || e->ChooseConfig == NULL || e->GetConfigAttrib == NULL ||
        e->CreateContext == NULL || e->MakeCurrent == NULL || e->GetProcAddress == NULL ||
        e->GetError == NULL || e->SwapBuffers == NULL || e->CreatePlatformWindowSurface == NULL) {
        snprintf(why, size, "libEGL.so.1 lacks a function of EGL 1.5 this check needs");
        return -1;
    }
    return 0;
}

static int gbm_load(Gbm *g, char *why, size_t size)
{
    memset(g, 0, sizeof *g);
    g->lib = dlopen("libgbm.so.1", RTLD_NOW | RTLD_GLOBAL);
    if (g->lib == NULL) {
        snprintf(why, size, "libgbm.so.1 does not load: %s", dlerror());
        return -1;
    }
    SYM(g->lib, g->create_device, "gbm_create_device");
    SYM(g->lib, g->device_destroy, "gbm_device_destroy");
    SYM(g->lib, g->device_get_backend_name, "gbm_device_get_backend_name");
    SYM(g->lib, g->surface_create, "gbm_surface_create");
    SYM(g->lib, g->surface_destroy, "gbm_surface_destroy");
    SYM(g->lib, g->surface_lock_front_buffer, "gbm_surface_lock_front_buffer");
    SYM(g->lib, g->surface_release_buffer, "gbm_surface_release_buffer");
    SYM(g->lib, g->bo_get_fd, "gbm_bo_get_fd");
    SYM(g->lib, g->bo_get_stride, "gbm_bo_get_stride");
    SYM(g->lib, g->bo_get_modifier, "gbm_bo_get_modifier");
    if (g->create_device == NULL || g->surface_create == NULL ||
        g->surface_lock_front_buffer == NULL || g->surface_release_buffer == NULL ||
        g->bo_get_fd == NULL || g->bo_get_stride == NULL) {
        snprintf(why, size, "libgbm.so.1 lacks a function this check needs");
        return -1;
    }
    return 0;
}

static int gl_load(Ctx *c, char *why, size_t size)
{
    static const struct {
        const char *name;
        size_t at;
    } f[] = {

#define F(n) {"gl" #n, offsetof(Gl, n)}
        F(GetString),
        F(GetStringi),
        F(GetIntegerv),
        F(GetError),
        F(GenFramebuffers),
        F(BindFramebuffer),
        F(FramebufferTexture2D),
        F(CheckFramebufferStatus),
        F(GenTextures),
        F(BindTexture),
        F(TexImage2D),
        F(TexParameteri),
        F(Viewport),
        F(Scissor),
        F(Enable),
        F(Disable),
        F(ClearColor),
        F(Clear),
        F(CreateShader),
        F(ShaderSource),
        F(CompileShader),
        F(GetShaderiv),
        F(GetShaderInfoLog),
        F(CreateProgram),
        F(AttachShader),
        F(LinkProgram),
        F(GetProgramiv),
        F(UseProgram),
        F(GetUniformLocation),
        F(Uniform1i),
        F(Uniform4f),
        F(GenVertexArrays),
        F(BindVertexArray),
        F(DrawArrays),
        F(Finish),
        F(ReadPixels),
        F(PixelStorei),
#undef F
    };
    for (size_t i = 0; i < sizeof f / sizeof f[0]; i++) {
        const GlProc p = c->egl.GetProcAddress(f[i].name);
        if (p == NULL) {
            snprintf(why, size, "eglGetProcAddress gives no %s", f[i].name);
            return -1;
        }
        memcpy((char *)&c->gl + f[i].at, &p, sizeof p);
    }
    return 0;
}

static int has_word(const char *list, const char *word)
{
    const size_t n = strlen(word);
    for (const char *p = list; p != NULL && (p = strstr(p, word)) != NULL; p += n) {
        if ((p == list || p[-1] == ' ') && (p[n] == ' ' || p[n] == '\0')) {
            return 1;
        }
    }
    return 0;
}

static bool ctx_has_ext(const char *name, void *user)
{
    const Ctx *c = user;
    return c->exts != NULL && has_word(c->exts, name);
}

static void ctx_close(Ctx *c)
{
    if (c->dpy != NULL) {
        (void)c->egl.MakeCurrent(c->dpy, NULL, NULL, NULL);
        if (c->surf != NULL && c->egl.DestroySurface != NULL) {
            (void)c->egl.DestroySurface(c->dpy, c->surf);
        }
        if (c->ctx != NULL && c->egl.DestroyContext != NULL) {
            (void)c->egl.DestroyContext(c->dpy, c->ctx);
        }
    }
    if (c->gbmSurf != NULL && c->gbm.surface_destroy != NULL) {
        c->gbm.surface_destroy(c->gbmSurf);
    }
    if (c->dpy != NULL && c->egl.Terminate != NULL) {
        (void)c->egl.Terminate(c->dpy);
    }
    if (c->gbmDev != NULL && c->gbm.device_destroy != NULL) {
        c->gbm.device_destroy(c->gbmDev);
    }
    if (c->fd >= 0) {
        close(c->fd);
    }
    free(c->exts);
    memset(c, 0, sizeof *c);
    c->fd = -1;
}

/* The display: a GBM device on the primary node (soft 0), or Mesa's
   processor renderer without a window (soft 1: the caller has set
   LIBGL_ALWAYS_SOFTWARE).  Its lines are written here.  0, or -1 with why. */
static int ctx_display(Ctx *c, int soft, char *why, size_t size)
{
    int major = 0, minor = 0;
    const char *ext;
    memset(c, 0, sizeof *c);
    c->fd = -1;
    if (egl_load(&c->egl, why, size) != 0) {
        return -1;
    }
    if (!soft) {
        if (gbm_load(&c->gbm, why, size) != 0) {
            return -1;
        }
        c->fd = dg_card_node_open(c->node, sizeof c->node);
        if (c->fd < 0) {
            snprintf(why, size, "no /dev/dri/card* opens for reading and writing (%s)",
                     strerror(errno));
            return -1;
        }
        dg_out_kv("card_node", "%s", c->node);
        c->gbmDev = c->gbm.create_device(c->fd);
        if (c->gbmDev == NULL) {
            snprintf(why, size, "gbm_create_device on %s gave no device", c->node);
            return -1;
        }
        dg_out_kv("card_gbm", "a GBM device on %s (backend %s)", c->node,
                  c->gbm.device_get_backend_name != NULL ? c->gbm.device_get_backend_name(c->gbmDev)
                                                         : "not named");
        c->dpy = c->egl.GetPlatformDisplay(EGL_PLATFORM_GBM_KHR, c->gbmDev, NULL);
    } else {
        c->dpy = c->egl.GetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, NULL, NULL);
    }
    if (c->dpy == NULL) {
        snprintf(why, size, "eglGetPlatformDisplay gave no display (EGL error 0x%x)",
                 (unsigned)c->egl.GetError());
        return -1;
    }
    if (!c->egl.Initialize(c->dpy, &major, &minor)) {
        snprintf(why, size, "eglInitialize failed (EGL error 0x%x)", (unsigned)c->egl.GetError());
        c->dpy = NULL;
        return -1;
    }
    ext = c->egl.QueryString(c->dpy, EGL_EXTENSIONS);
    {
        static const char *const want[] = {
            "EGL_KHR_surfaceless_context",  "EGL_KHR_no_config_context",
            "EGL_KHR_create_context",       "EGL_MESA_image_dma_buf_export",
            "EGL_EXT_image_dma_buf_import", "EGL_KHR_image_base",
            "EGL_KHR_fence_sync",           "EGL_ANDROID_native_fence_sync",
            "EGL_EXT_buffer_age",           "EGL_MESA_query_driver",
        };
        char line[600];
        size_t at = 0;
        int n = 0;
        for (const char *p = ext; p != NULL && *p != '\0'; p++) {
            n += (p == ext || p[-1] == ' ') && *p != ' ';
        }
        line[0] = '\0';
        for (size_t i = 0; i < sizeof want / sizeof want[0]; i++) {
            const int w =
                snprintf(line + at, sizeof line - at, "%s%s %s", at ? ", " : "", want[i] + 4,
                         ext != NULL && has_word(ext, want[i]) ? "yes" : "no");
            if (w > 0 && (size_t)w < sizeof line - at) {
                at += (size_t)w;
            }
        }
        dg_out_kv("egl", "EGL %d.%d, vendor %s, client APIs %s; %d extensions; %s", major, minor,
                  c->egl.QueryString(c->dpy, EGL_VENDOR),
                  c->egl.QueryString(c->dpy, EGL_CLIENT_APIS), n, line);
    }
    return 0;
}

/* A context of the API on the display: OpenGL 4.3 core as the game asks,
   then 4.2 and 3.3 (so a lesser driver's strings are still read); OpenGL ES
   3.2, 3.1, 3.0.  With a GBM surface of w by h when asked (the window's
   stand-in), else without a surface.  0, or -1 with why. */
static int ctx_context(Ctx *c, int es, int w, int h, uint32_t gbmUse, char *why, size_t size)
{
    static const int glTry[][2] = {{4, 3}, {4, 2}, {3, 3}};
    static const int esTry[][2] = {{3, 2}, {3, 1}, {3, 0}};
    const int (*tries)[2] = es ? esTry : glTry;
    void *configs[256];
    int n = 0;
    char asked[160];
    size_t at = 0;
    const int attrs[] = {EGL_SURFACE_TYPE,
                         c->gbmDev != NULL ? EGL_WINDOW_BIT : EGL_PBUFFER_BIT,
                         EGL_RENDERABLE_TYPE,
                         es ? EGL_OPENGL_ES3_BIT : EGL_OPENGL_BIT,
                         EGL_RED_SIZE,
                         8,
                         EGL_GREEN_SIZE,
                         8,
                         EGL_BLUE_SIZE,
                         8,
                         EGL_NONE};
    c->es = es;
    if (!c->egl.BindAPI(es ? EGL_OPENGL_ES_API : EGL_OPENGL_API)) {
        snprintf(why, size, "eglBindAPI refuses %s (EGL error 0x%x)", es ? "OpenGL ES" : "OpenGL",
                 (unsigned)c->egl.GetError());
        return -1;
    }
    if (!c->egl.ChooseConfig(c->dpy, attrs, configs, 256, &n) || n <= 0) {
        snprintf(why, size, "eglChooseConfig gave no 8-bit colour format for %s (EGL error 0x%x)",
                 es ? "OpenGL ES" : "OpenGL", (unsigned)c->egl.GetError());
        return -1;
    }
    c->config = configs[0];
    if (c->gbmDev != NULL) {
        /* the format the GBM surface is made in, without alpha first */
        int found = 0;
        for (int pass = 0; pass < 2 && !found; pass++) {
            for (int i = 0; i < n && !found; i++) {
                int vis = 0, alpha = 0;
                (void)c->egl.GetConfigAttrib(c->dpy, configs[i], EGL_NATIVE_VISUAL_ID, &vis);
                (void)c->egl.GetConfigAttrib(c->dpy, configs[i], EGL_ALPHA_SIZE, &alpha);
                if ((uint32_t)vis == GBM_FORMAT_XRGB8888 && (pass == 1 || alpha == 0)) {
                    c->config = configs[i];
                    found = 1;
                }
            }
        }
    }
    asked[0] = '\0';
    for (int t = 0; t < 3 && c->ctx == NULL; t++) {
        int ca[8], k = 0;
        ca[k++] = EGL_CONTEXT_MAJOR_VERSION;
        ca[k++] = tries[t][0];
        ca[k++] = EGL_CONTEXT_MINOR_VERSION;
        ca[k++] = tries[t][1];
        if (!es) {
            ca[k++] = EGL_CONTEXT_OPENGL_PROFILE_MASK;
            ca[k++] = EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT;
        }
        ca[k] = EGL_NONE;
        c->ctx = c->egl.CreateContext(c->dpy, c->config, NULL, ca);
        const int w2 =
            snprintf(asked + at, sizeof asked - at, "%s%d.%d%s %s", at ? ", " : "", tries[t][0],
                     tries[t][1], es ? "" : " core", c->ctx != NULL ? "made" : "refused");
        if (w2 > 0 && (size_t)w2 < sizeof asked - at) {
            at += (size_t)w2;
        }
    }
    dg_out_kv("context", "%s asked: %s", es ? "OpenGL ES" : "OpenGL", asked);
    if (c->ctx == NULL) {
        snprintf(why, size, "no %s context (EGL error 0x%x)", es ? "OpenGL ES" : "OpenGL",
                 (unsigned)c->egl.GetError());
        return -1;
    }
    if (c->gbmDev != NULL && w > 0) {
        c->gbmSurf =
            c->gbm.surface_create(c->gbmDev, (uint32_t)w, (uint32_t)h, GBM_FORMAT_XRGB8888, gbmUse);
        if (c->gbmSurf == NULL) {
            snprintf(why, size, "gbm_surface_create gave no %dx%d surface (use 0x%x)", w, h,
                     (unsigned)gbmUse);
            return -1;
        }
        c->surf = c->egl.CreatePlatformWindowSurface(c->dpy, c->config, c->gbmSurf, NULL);
        if (c->surf == NULL) {
            snprintf(why, size, "eglCreatePlatformWindowSurface failed (EGL error 0x%x)",
                     (unsigned)c->egl.GetError());
            return -1;
        }
    }
    if (!c->egl.MakeCurrent(c->dpy, c->surf, c->surf, c->ctx)) {
        snprintf(why, size, "eglMakeCurrent failed%s (EGL error 0x%x)",
                 c->surf == NULL ? " without a surface" : "", (unsigned)c->egl.GetError());
        return -1;
    }
    if (gl_load(c, why, size) != 0) {
        return -1;
    }
    c->gl.GetIntegerv(GL_MAJOR_VERSION, &c->major);
    c->gl.GetIntegerv(GL_MINOR_VERSION, &c->minor);
    {
        GLint count = 0;
        size_t cap = 1, len = 0;
        c->gl.GetIntegerv(GL_NUM_EXTENSIONS, &count);
        for (GLint i = 0; i < count; i++) {
            const char *e = (const char *)c->gl.GetStringi(GL_EXTENSIONS, (GLuint)i);
            cap += e != NULL ? strlen(e) + 1 : 0;
        }
        c->exts = malloc(cap + 1);
        if (c->exts != NULL) {
            c->exts[0] = '\0';
            for (GLint i = 0; i < count; i++) {
                const char *e = (const char *)c->gl.GetStringi(GL_EXTENSIONS, (GLuint)i);
                if (e != NULL && len + strlen(e) + 2 <= cap + 1) {
                    len +=
                        (size_t)snprintf(c->exts + len, cap + 1 - len, "%s%s", len ? " " : "", e);
                }
            }
        }
        c->nexts = (int)count;
    }
    return 0;
}

static const char *gl_text(const Ctx *c, GLenum what)
{
    const char *s = (const char *)c->gl.GetString(what);
    return s != NULL ? s : "not given";
}

/* a renderer that is the processor, by its name (Mesa's: llvmpipe,
   softpipe, swrast; a GBM device on a primary node falls back to one of
   them, as "kms_swrast", when the device's own driver does not start) */
static int renderer_soft(const char *r)
{
    static const char *const names[] = {"llvmpipe", "softpipe", "swrast", "SwiftShader",
                                        "Software Rasterizer"};
    for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) {
        if (strstr(r, names[i]) != NULL) {
            return 1;
        }
    }
    return 0;
}

static void add_word(char *out, size_t size, size_t *at, const char *sep, const char *a,
                     const char *b)
{
    const int w = snprintf(out + *at, size - *at, "%s%s%s", *at ? sep : "", a, b);
    if (w > 0 && (size_t)w < size - *at) {
        *at += (size_t)w;
    }
}

/* the context's strings and what the game's backend needs of it */
static void ctx_say(Ctx *c)
{
    dg_out_kv("gl_vendor", "%s", gl_text(c, GL_VENDOR));
    dg_out_kv("gl_renderer", "%s", gl_text(c, GL_RENDERER));
    dg_out_kv("gl_version", "%s", gl_text(c, GL_VERSION));
    dg_out_kv("gl_glsl", "%s", gl_text(c, GL_SHADING_LANGUAGE_VERSION));
    dg_out_kv("gl_extensions", "%d", c->nexts);
    dg_out_kv("software", "%d", renderer_soft(gl_text(c, GL_RENDERER)));
    if (c->es) {
        GlEsFacts f;
        static GlEsNeeds needs;
        memset(&f, 0, sizeof f);
        f.major = c->major;
        f.minor = c->minor;
        f.hasExt = ctx_has_ext;
        f.user = c;
        c->gl.GetIntegerv(GL_MAX_VERTEX_SHADER_STORAGE_BLOCKS, &f.vertexStorageBlocks);
        c->gl.GetIntegerv(GL_MAX_SHADER_STORAGE_BUFFER_BINDINGS, &f.storageBindings);
        (void)c->gl.GetError(); /* OpenGL ES 3.0 has neither limit */
        f.version = gl_text(c, GL_VERSION);
        f.renderer = gl_text(c, GL_RENDERER);
        gl_es_needs_judge(&f, &needs);
        dg_out_kv("needs_ok", "%d", needs.ok ? 1 : 0);
        dg_out_kv("needs", "%.900s", needs.line);
        if (!needs.ok) {
            dg_out_kv("needs_missing", "%.900s", needs.refusal);
        }
    } else {
        /* gl_device.c: OpenGL 4.3 core, or 4.2 core with every extension of
           its s_gl42Needs; GL_ARB_clip_control below 4.5 on any context;
           without GL_ARB_buffer_storage below 4.4 the buffers' CPU copies */
        static const char *const need42[] = {
            "GL_ARB_shader_storage_buffer_object",
            "GL_ARB_vertex_attrib_binding",
            "GL_ARB_texture_view",
            "GL_ARB_copy_image",
            "GL_ARB_invalidate_subdata",
            "GL_ARB_framebuffer_no_attachments",
            "GL_ARB_program_interface_query",
            "GL_ARB_texture_storage_multisample",
            "GL_ARB_ES3_compatibility",
            "GL_KHR_debug",
            "GL_ARB_arrays_of_arrays",
        };

        static const struct {
            const char *name;
            int major, minor; /* core from */
        } opt[] = {{"GL_ARB_buffer_storage", 4, 4},
                   {"GL_ARB_timer_query", 3, 3},
                   {"GL_ARB_blend_func_extended", 3, 3},
                   {"GL_ARB_stencil_texturing", 4, 3},
                   {"GL_ARB_texture_barrier", 4, 5},
                   {"GL_ARB_multi_bind", 4, 4},
                   {"GL_ARB_fragment_shader_interlock", 99, 0}};

        char missing[500], line[500], num[64];
        size_t at = 0, lat = 0;
        const int v = c->major * 10 + c->minor;
        int ok = v >= 42;
        missing[0] = line[0] = '\0';
        if (v < 42) {
            snprintf(num, sizeof num, "OpenGL 4.2 (the context is %d.%d)", c->major, c->minor);
            add_word(missing, sizeof missing, &at, ", ", num, "");
        }
        if (v < 43) {
            for (size_t i = 0; i < sizeof need42 / sizeof need42[0]; i++) {
                if (!ctx_has_ext(need42[i], c)) {
                    add_word(missing, sizeof missing, &at, ", ", need42[i], "");
                    ok = 0;
                }
            }
        }
        if (v < 45 && !ctx_has_ext("GL_ARB_clip_control", c)) {
            add_word(missing, sizeof missing, &at, ", ", "GL_ARB_clip_control", "");
            ok = 0;
        }
        for (size_t i = 0; i < sizeof opt / sizeof opt[0]; i++) {
            const int has = v >= opt[i].major * 10 + opt[i].minor || ctx_has_ext(opt[i].name, c);
            add_word(line, sizeof line, &lat, ", ", opt[i].name + 3, has ? " yes" : " no");
        }
        dg_out_kv("needs_ok", "%d", ok);
        dg_out_kv("needs",
                  "OpenGL %d.%d requirements (4.3 core, or 4.2 core with its additions; clip "
                  "control): %s; the additions the game goes without: %s",
                  c->major, c->minor, ok ? "every hard requirement met" : "refused", line);
        if (!ok) {
            dg_out_kv("needs_missing", "%s", missing);
        }
    }
}

/* --- the draw test ---------------------------------------------------- */

static GLuint shader(const Ctx *c, GLenum kind, const char *body, char *why, size_t size)
{
    const char *src[2] = {
        c->es ? "#version 300 es\nprecision highp float;\n" : "#version 330 core\n", body};
    const GLuint s = c->gl.CreateShader(kind);
    GLint ok = 0;
    c->gl.ShaderSource(s, 2, src, NULL);
    c->gl.CompileShader(s);
    c->gl.GetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[200] = "";
        c->gl.GetShaderInfoLog(s, (GLsizei)sizeof log - 1, NULL, log);
        snprintf(why, size, "a shader of the draw test did not compile: %s", log);
        return 0;
    }
    return s;
}

static GLuint program(const Ctx *c, const char *fs, char *why, size_t size)
{
    /* one triangle over the whole target, from the vertex's number */
    static const char vs[] =
        "out vec2 vUv;\nout vec4 vCol;\nvoid main() {\n"
        "  vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));\n"
        "  vUv = p * 2.0;\n  vCol = vec4(p * 0.5, 0.5, 1.0);\n"
        "  gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);\n}\n";
    const GLuint v = shader(c, GL_VERTEX_SHADER, vs, why, size);
    const GLuint f = v != 0 ? shader(c, GL_FRAGMENT_SHADER, fs, why, size) : 0;
    GLuint p;
    GLint ok = 0;
    if (f == 0) {
        return 0;
    }
    p = c->gl.CreateProgram();
    c->gl.AttachShader(p, v);
    c->gl.AttachShader(p, f);
    c->gl.LinkProgram(p);
    c->gl.GetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        snprintf(why, size, "a program of the draw test did not link");
        return 0;
    }
    return p;
}

static GLuint target(const Ctx *c, int w, int h, GLuint *tex)
{
    GLuint fb = 0;
    c->gl.GenTextures(1, tex);
    c->gl.BindTexture(GL_TEXTURE_2D, *tex);
    c->gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    c->gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    c->gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    c->gl.GenFramebuffers(1, &fb);
    c->gl.BindFramebuffer(GL_FRAMEBUFFER, fb);
    c->gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, *tex, 0);
    if (c->gl.CheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        return 0;
    }
    c->gl.Viewport(0, 0, w, h);
    return fb;
}

/* The cost of one pixel of the program: whole layers drawn over the target
   and waited for (glFinish), doubled until a batch takes 120 ms (4096
   layers at most), then the median of three such batches.  ns a pixel. */
static double pixel_ns(const Ctx *c, GLuint prog, int *layersOut)
{
    int layers = 4;
    double batch[3];
    c->gl.UseProgram(prog);
    c->gl.DrawArrays(GL_TRIANGLES, 0, 3); /* the program's first use */
    c->gl.Finish();
    for (;;) {
        const double t0 = now_ms();
        for (int i = 0; i < layers; i++) {
            c->gl.DrawArrays(GL_TRIANGLES, 0, 3);
        }
        c->gl.Finish();
        if (now_ms() - t0 >= 120.0 || layers >= 4096) {
            break;
        }
        layers *= 2;
    }
    for (int k = 0; k < 3; k++) {
        const double t0 = now_ms();
        for (int i = 0; i < layers; i++) {
            c->gl.DrawArrays(GL_TRIANGLES, 0, 3);
        }
        c->gl.Finish();
        batch[k] = now_ms() - t0;
    }
    *layersOut = layers;
    return median(batch, 3) * 1e6 / ((double)layers * DG_CARD_W * DG_CARD_H);
}

/* reading a w by h picture back (glReadPixels after a layer drawn and
   waited for): the median of five, ms; 0 when the target cannot be made */
static double read_ms(const Ctx *c, GLuint prog, int w, int h, double *firstMs)
{
    GLuint tex = 0, fb;
    double ms[5];
    GLint maxSize = 0;
    unsigned char *px;
    c->gl.GetIntegerv(GL_MAX_TEXTURE_SIZE, &maxSize);
    if (w <= 0 || h <= 0 || w > maxSize || h > maxSize) {
        return 0.0;
    }
    px = malloc((size_t)w * (size_t)h * 4);
    fb = px != NULL ? target(c, w, h, &tex) : 0;
    if (fb == 0) {
        free(px);
        return 0.0;
    }
    c->gl.UseProgram(prog);
    c->gl.PixelStorei(GL_PACK_ALIGNMENT, 4);
    for (int i = 0; i < 6; i++) {
        c->gl.DrawArrays(GL_TRIANGLES, 0, 3);
        c->gl.Finish();
        const double t0 = now_ms();
        c->gl.ReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px);
        if (i == 0) {
            *firstMs = now_ms() - t0;
        } else {
            ms[i - 1] = now_ms() - t0;
        }
    }
    free(px);
    return median(ms, 5);
}

static int draw_test(const Ctx *c, int dispW, int dispH, char *why, size_t size)
{
    static const char fsShade[] = "in vec2 vUv;\nin vec4 vCol;\nuniform vec4 uTint;\nout vec4 o;\n"
                                  "void main() { o = vCol * uTint; }\n";
    static const char fsTex[] =
        "in vec2 vUv;\nin vec4 vCol;\nuniform vec4 uTint;\nuniform sampler2D uTex;\nout vec4 o;\n"
        "void main() { o = texture(uTex, vUv) * vCol * uTint; }\n";
    GLuint vao = 0, tex = 0, fbTex = 0, fb, pShade, pTex;
    static unsigned char texels[256 * 256 * 4];
    int layers = 0;
    double pass[5], first = 0.0, ns, rd;
    c->gl.GenVertexArrays(1, &vao);
    c->gl.BindVertexArray(vao);
    pShade = program(c, fsShade, why, size);
    pTex = pShade != 0 ? program(c, fsTex, why, size) : 0;
    if (pTex == 0) {
        return -1;
    }
    for (int i = 0; i < 256 * 256; i++) {
        texels[4 * i] = (unsigned char)(i * 7);
        texels[4 * i + 1] = (unsigned char)((i >> 8) * 5);
        texels[4 * i + 2] = (unsigned char)(i ^ (i >> 8));
        texels[4 * i + 3] = 255;
    }
    c->gl.GenTextures(1, &tex);
    c->gl.BindTexture(GL_TEXTURE_2D, tex);
    c->gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 256, 256, 0, GL_RGBA, GL_UNSIGNED_BYTE, texels);
    c->gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    c->gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    fb = target(c, DG_CARD_W, DG_CARD_H, &fbTex);
    if (fb == 0) {
        snprintf(why, size, "the draw test's %dx%d target is not complete (GL error 0x%x)",
                 DG_CARD_W, DG_CARD_H, (unsigned)c->gl.GetError());
        return -1;
    }
    c->gl.BindTexture(GL_TEXTURE_2D, tex);
    c->gl.UseProgram(pShade);
    c->gl.Uniform4f(c->gl.GetUniformLocation(pShade, "uTint"), 1.0f, 0.9f, 0.8f, 1.0f);
    c->gl.UseProgram(pTex);
    c->gl.Uniform4f(c->gl.GetUniformLocation(pTex, "uTint"), 1.0f, 0.9f, 0.8f, 1.0f);
    c->gl.Uniform1i(c->gl.GetUniformLocation(pTex, "uTex"), 0);
    ns = pixel_ns(c, pShade, &layers);
    dg_out_kv("draw_shade", "%.3f ns (a shaded pixel: %d layers of %dx%d a batch)", ns, layers,
              DG_CARD_W, DG_CARD_H);
    ns = pixel_ns(c, pTex, &layers);
    dg_out_kv("draw_tex", "%.3f ns (a textured pixel, a linear filter: %d layers a batch)", ns,
              layers);
    for (int i = 0; i < 5; i++) {
        const double t0 = now_ms();
        c->gl.ClearColor(0.1f, 0.2f, 0.3f, 1.0f);
        c->gl.Clear(GL_COLOR_BUFFER_BIT);
        c->gl.Finish();
        pass[i] = now_ms() - t0;
    }
    dg_out_kv("draw_pass", "%.3f ms (the target cleared and waited for)", median(pass, 5));
    rd = read_ms(c, pShade, DG_SHOW_W, DG_SHOW_H, &first);
    dg_out_kv("read_448", "%.2f ms (a %dx%d picture read back; the first %.2f)", rd, DG_SHOW_W,
              DG_SHOW_H, first);
    if (dispW > 0 && dispH > 0) {
        rd = read_ms(c, pShade, dispW, dispH, &first);
        if (rd > 0.0) {
            dg_out_kv("read_display",
                      "%.2f ms (a %dx%d picture, the display's size, read back; the first %.2f)",
                      rd, dispW, dispH, first);
        } else {
            dg_out_kv("read_display", "not measured (no %dx%d target)", dispW, dispH);
        }
    }
    if (c->gl.GetError() != 0) {
        dg_out_kv("draw_note", "OpenGL reported an error during the draw test");
    }
    return 0;
}

static void size_env(int *w, int *h)
{
    const char *s = getenv(DG_SIZE_ENV);
    *w = *h = 0;
    if (s != NULL && sscanf(s, "%dx%d", w, h) != 2) {
        *w = *h = 0;
    }
    if (*w < 64 || *h < 64 || *w > 16384 || *h > 16384) {
        *w = *h = 0;
    }
}

int dg_probe_card(const char *mode, const char *api)
{
    Ctx c;
    char why[400] = "";
    const int soft = strcmp(mode, "soft") == 0;
    const int es = strcmp(api, "opengles") == 0;
    int dw, dh;
    end_watch_install(-1, NULL, NULL);
    size_env(&dw, &dh);
    dg_out_kv("card", "%s %s", mode, api);
    dg_out_stage("display", 20);
    if (soft) {
        (void)setenv("LIBGL_ALWAYS_SOFTWARE", "1", 1);
    }
    if (ctx_display(&c, soft, why, sizeof why) != 0) {
        dg_out_kv("fail", "display: %s", why);
        return 2;
    }
    dg_out_kv("step", "display");
    dg_out_stage("context", 20);
    if (ctx_context(&c, es, 0, 0, 0, why, sizeof why) != 0) {
        dg_out_kv("fail", "context: %s", why);
        return 3;
    }
    ctx_say(&c);
    dg_out_kv("step", "context");
    dg_out_stage("draw", 60);
    if (draw_test(&c, dw, dh, why, sizeof why) != 0) {
        dg_out_kv("fail", "draw: %s", why);
        return 4;
    }
    dg_out_kv("step", "drawn");
    ctx_close(&c);
    return 0;
}

/* --- Wayland by name: buffers on SDL's window ----------------------------- */

struct dg_wl_message {
    const char *name;
    const char *signature;
    const void **types;
};

struct dg_wl_interface {
    const char *name;
    int version;
    int method_count;
    const struct dg_wl_message *methods;
    int event_count;
    const struct dg_wl_message *events;
};

/* zwp_linux_dmabuf_v1 and zwp_linux_buffer_params_v1 as of version 3
   (wayland-protocols, linux-dmabuf-v1.xml: its requests and events in
   order), written out as wayland-scanner writes them: libwayland-client
   carries the core protocol's interfaces only */
static const void *s_tNone[6];
static const void *s_tParams[1];
static const void *s_tBuffer[1];
static const void *s_tImmed[5];
static const struct dg_wl_message s_dmabufMethods[] = {{"destroy", "", s_tNone},
                                                       {"create_params", "n", s_tParams}};
static const struct dg_wl_message s_dmabufEvents[] = {{"format", "u", s_tNone},
                                                      {"modifier", "3uuu", s_tNone}};
static const struct dg_wl_message s_paramsMethods[] = {{"destroy", "", s_tNone},
                                                       {"add", "huuuuu", s_tNone},
                                                       {"create", "iiuu", s_tNone},
                                                       {"create_immed", "2niiuu", s_tImmed}};
static const struct dg_wl_message s_paramsEvents[] = {{"created", "n", s_tBuffer},
                                                      {"failed", "", s_tNone}};
static const struct dg_wl_interface s_dmabufIface = {"zwp_linux_dmabuf_v1", 3, 2,
                                                     s_dmabufMethods,       2, s_dmabufEvents};
static const struct dg_wl_interface s_paramsIface = {
    "zwp_linux_buffer_params_v1", 3, 4, s_paramsMethods, 2, s_paramsEvents};

typedef struct Wl {
    void *lib;
    void *(*marshal)(void *, uint32_t, const void *, uint32_t, uint32_t, ...);
    int (*add_listener)(void *, void (**)(void), void *);
    uint32_t (*get_version)(void *);
    void *(*create_wrapper)(void *);
    void (*wrapper_destroy)(void *);
    void (*set_queue)(void *, void *);
    void (*proxy_destroy)(void *);
    void *(*create_queue)(void *);
    int (*roundtrip_queue)(void *, void *);
    int (*dispatch_queue_pending)(void *, void *);
    int (*prepare_read_queue)(void *, void *);
    int (*read_events)(void *);
    void (*cancel_read)(void *);
    int (*flush)(void *);
    int (*get_fd)(void *);
    int (*get_error)(void *);
    uint32_t (*get_protocol_error)(void *, const struct dg_wl_interface **, uint32_t *);
    const void *registryIface, *callbackIface, *bufferIface, *shmIface, *poolIface;
    /* the window's */
    void *dpy, *surface, *queue, *surfaceW, *registry;
    void *shm, *dmabuf;
    uint32_t shmName, dmabufName, dmabufVersion;
    int formats, haveXrgb, modifiers;
    int frameDone;
    void *created;
    int failed;
} Wl;

static void wl_reg_global(void *data, void *reg, uint32_t name, const char *iface, uint32_t ver)
{
    Wl *w = data;
    (void)reg;
    if (strcmp(iface, "wl_shm") == 0) {
        w->shmName = name;
    } else if (strcmp(iface, "zwp_linux_dmabuf_v1") == 0) {
        w->dmabufName = name;
        w->dmabufVersion = ver;
    }
}

static void wl_reg_remove(void *data, void *reg, uint32_t name)
{
    (void)data;
    (void)reg;
    (void)name;
}

static void wl_dmabuf_format(void *data, void *d, uint32_t format)
{
    Wl *w = data;
    (void)d;
    w->formats++;
    w->haveXrgb |= format == GBM_FORMAT_XRGB8888;
}

static void wl_dmabuf_modifier(void *data, void *d, uint32_t format, uint32_t hi, uint32_t lo)
{
    Wl *w = data;
    (void)d;
    (void)hi;
    (void)lo;
    if (format == GBM_FORMAT_XRGB8888) {
        w->modifiers++;
        w->haveXrgb = 1;
    }
}

static void wl_params_created(void *data, void *params, void *buffer)
{
    Wl *w = data;
    (void)params;
    w->created = buffer;
}

static void wl_params_failed(void *data, void *params)
{
    Wl *w = data;
    (void)params;
    w->failed = 1;
}

static void wl_frame_done(void *data, void *cb, uint32_t time)
{
    Wl *w = data;
    (void)time;
    w->frameDone = 1;
    w->proxy_destroy(cb);
}

static void wl_buffer_release(void *data, void *buffer)
{
    (void)data;
    (void)buffer;
}

static void (*s_regListener[])(void) = {(void (*)(void))wl_reg_global,
                                        (void (*)(void))wl_reg_remove};
static void (*s_dmabufListener[])(void) = {(void (*)(void))wl_dmabuf_format,
                                           (void (*)(void))wl_dmabuf_modifier};
static void (*s_paramsListener[])(void) = {(void (*)(void))wl_params_created,
                                           (void (*)(void))wl_params_failed};
static void (*s_frameListener[])(void) = {(void (*)(void))wl_frame_done};
static void (*s_bufferListener[])(void) = {(void (*)(void))wl_buffer_release};

/* the connection's error in words ("" none): a protocol error names the
   interface and its code */
static void wl_error_words(Wl *w, char *out, size_t size)
{
    const int err = w->get_error(w->dpy);
    if (err == 0) {
        snprintf(out, size, "the compositor's answer did not come");
        return;
    }
    if (err == EPROTO && w->get_protocol_error != NULL) {
        const struct dg_wl_interface *iface = NULL;
        uint32_t id = 0;
        const uint32_t code = w->get_protocol_error(w->dpy, &iface, &id);
        snprintf(out, size, "a protocol error: %s, code %u (object %u)",
                 iface != NULL ? iface->name : "an interface not named", code, id);
    } else {
        snprintf(out, size, "the connection failed: %s", strerror(err));
    }
}

/* waits for *flag on the check's own queue, limitMs at most: 0 set, -1 the
   limit, -2 the connection's error */
static int wl_wait(Wl *w, const int *flag, int limitMs)
{
    const double end = now_ms() + limitMs;
    while (!*flag) {
        struct pollfd pfd;
        while (w->prepare_read_queue(w->dpy, w->queue) != 0) {
            (void)w->dispatch_queue_pending(w->dpy, w->queue);
        }
        if (*flag) {
            w->cancel_read(w->dpy);
            break;
        }
        (void)w->flush(w->dpy);
        pfd.fd = w->get_fd(w->dpy);
        pfd.events = POLLIN;
        pfd.revents = 0;
        const double left = end - now_ms();
        if (left <= 0.0 || poll(&pfd, 1, (int)left + 1) <= 0) {
            w->cancel_read(w->dpy);
            if (now_ms() >= end) {
                return -1;
            }
            continue;
        }
        if (w->read_events(w->dpy) < 0 || w->dispatch_queue_pending(w->dpy, w->queue) < 0 ||
            w->get_error(w->dpy) != 0) {
            return -2;
        }
    }
    return 0;
}

/* SDL's Wayland window as this check's: the display and the surface, a
   queue of the check's own (SDL's objects stay on SDL's), the registry's
   wl_shm and zwp_linux_dmabuf_v1 */
static int wl_open(Wl *w, SDL_Window *win, char *why, size_t size)
{
    const SDL_PropertiesID props = SDL_GetWindowProperties(win);
    memset(w, 0, sizeof *w);
    w->dpy = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_WAYLAND_DISPLAY_POINTER, NULL);
    w->surface = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_WAYLAND_SURFACE_POINTER, NULL);
    if (w->dpy == NULL || w->surface == NULL) {
        snprintf(why, size, "SDL's window names no Wayland display or surface");
        return -1;
    }
    /* the library SDL itself loaded */
    w->lib = dlopen("libwayland-client.so.0", RTLD_NOW | RTLD_LOCAL);
    if (w->lib == NULL) {
        snprintf(why, size, "libwayland-client.so.0 does not load: %s", dlerror());
        return -1;
    }
    SYM(w->lib, w->marshal, "wl_proxy_marshal_flags");
    SYM(w->lib, w->add_listener, "wl_proxy_add_listener");
    SYM(w->lib, w->get_version, "wl_proxy_get_version");
    SYM(w->lib, w->create_wrapper, "wl_proxy_create_wrapper");
    SYM(w->lib, w->wrapper_destroy, "wl_proxy_wrapper_destroy");
    SYM(w->lib, w->set_queue, "wl_proxy_set_queue");
    SYM(w->lib, w->proxy_destroy, "wl_proxy_destroy");
    SYM(w->lib, w->create_queue, "wl_display_create_queue");
    SYM(w->lib, w->roundtrip_queue, "wl_display_roundtrip_queue");
    SYM(w->lib, w->dispatch_queue_pending, "wl_display_dispatch_queue_pending");
    SYM(w->lib, w->prepare_read_queue, "wl_display_prepare_read_queue");
    SYM(w->lib, w->read_events, "wl_display_read_events");
    SYM(w->lib, w->cancel_read, "wl_display_cancel_read");
    SYM(w->lib, w->flush, "wl_display_flush");
    SYM(w->lib, w->get_fd, "wl_display_get_fd");
    SYM(w->lib, w->get_error, "wl_display_get_error");
    SYM(w->lib, w->get_protocol_error, "wl_display_get_protocol_error");
    w->registryIface = dlsym(w->lib, "wl_registry_interface");
    w->callbackIface = dlsym(w->lib, "wl_callback_interface");
    w->bufferIface = dlsym(w->lib, "wl_buffer_interface");
    w->shmIface = dlsym(w->lib, "wl_shm_interface");
    w->poolIface = dlsym(w->lib, "wl_shm_pool_interface");
    if (w->marshal == NULL || w->add_listener == NULL || w->get_version == NULL ||
        w->create_wrapper == NULL || w->wrapper_destroy == NULL || w->set_queue == NULL ||
        w->proxy_destroy == NULL || w->create_queue == NULL || w->roundtrip_queue == NULL ||
        w->dispatch_queue_pending == NULL || w->prepare_read_queue == NULL ||
        w->read_events == NULL || w->cancel_read == NULL || w->flush == NULL || w->get_fd == NULL ||
        w->get_error == NULL || w->registryIface == NULL || w->callbackIface == NULL ||
        w->bufferIface == NULL || w->shmIface == NULL || w->poolIface == NULL) {
        snprintf(why, size,
                 "libwayland-client.so.0 lacks a function this check needs (it is older than "
                 "1.20)");
        return -1;
    }
    s_tParams[0] = &s_paramsIface;
    s_tBuffer[0] = w->bufferIface;
    s_tImmed[0] = w->bufferIface;
    w->queue = w->create_queue(w->dpy);
    {
        void *dw = w->create_wrapper(w->dpy);
        if (w->queue == NULL || dw == NULL) {
            snprintf(why, size, "no event queue on SDL's Wayland connection");
            return -1;
        }
        w->set_queue(dw, w->queue);
        w->registry = w->marshal(dw, 1, w->registryIface, w->get_version(dw), 0, NULL);
        w->wrapper_destroy(dw);
    }
    w->surfaceW = w->create_wrapper(w->surface);
    if (w->registry == NULL || w->surfaceW == NULL) {
        snprintf(why, size, "the registry of SDL's Wayland connection was not asked for");
        return -1;
    }
    w->set_queue(w->surfaceW, w->queue);
    (void)w->add_listener(w->registry, s_regListener, w);
    if (w->roundtrip_queue(w->dpy, w->queue) < 0) {
        wl_error_words(w, why, size);
        return -1;
    }
    if (w->shmName != 0) {
        w->shm = w->marshal(w->registry, 0, w->shmIface, 1, 0, w->shmName, "wl_shm", 1u, NULL);
    }
    if (w->dmabufName != 0) {
        const uint32_t v = w->dmabufVersion < 3 ? w->dmabufVersion : 3;
        w->dmabuf = w->marshal(w->registry, 0, &s_dmabufIface, v, 0, w->dmabufName,
                               "zwp_linux_dmabuf_v1", v, NULL);
        if (w->dmabuf != NULL) {
            (void)w->add_listener(w->dmabuf, s_dmabufListener, w);
        }
    }
    if (w->roundtrip_queue(w->dpy, w->queue) < 0) {
        wl_error_words(w, why, size);
        return -1;
    }
    return 0;
}

/* the buffer attached, the whole surface damaged, a frame callback asked
   for, committed; then the callback waited for (1 s at most): 1 shown, 0
   not by the limit, -1 the connection's error */
/* the waits for the compositor's frame after each hand-over (wl_show), ms:
   the compositor's own pace and its work on the picture, apart from what
   the hand-over costs this process */
static double s_waitMs[DG_SHOW_PICTURES];
static int s_nWait;

static int wl_show(Wl *w, void *buffer)
{
    void *cb;
    double t0;
    w->frameDone = 0;
    (void)w->marshal(w->surface, 1, NULL, w->get_version(w->surface), 0, buffer, 0, 0);
    (void)w->marshal(w->surface, 2, NULL, w->get_version(w->surface), 0, 0, 0, INT_MAX, INT_MAX);
    cb = w->marshal(w->surfaceW, 3, w->callbackIface, w->get_version(w->surfaceW), 0, NULL);
    if (cb != NULL) {
        (void)w->add_listener(cb, s_frameListener, w);
    }
    (void)w->marshal(w->surface, 6, NULL, w->get_version(w->surface), 0);
    t0 = now_ms();
    const int r = wl_wait(w, &w->frameDone, 1000);
    if (s_nWait < DG_SHOW_PICTURES) {
        s_waitMs[s_nWait++] = now_ms() - t0;
    }
    return r == 0 ? 1 : r == -1 ? 0 : -1;
}

/* --- pictures in a window --------------------------------------------- */

static void picture(const Ctx *c, int i, int w, int h)
{
    const int x = (i * 16) % (w - 64);
    c->gl.Disable(GL_SCISSOR_TEST);
    c->gl.ClearColor(0.10f, 0.20f + 0.01f * (float)i, 0.35f, 1.0f);
    c->gl.Clear(GL_COLOR_BUFFER_BIT);
    c->gl.Enable(GL_SCISSOR_TEST);
    c->gl.Scissor(x, h / 4, 64, h / 2);
    c->gl.ClearColor(0.95f, 0.85f, 0.55f, 1.0f);
    c->gl.Clear(GL_COLOR_BUFFER_BIT);
    c->gl.Disable(GL_SCISSOR_TEST);
}

/* the pictures shown: the game's window size, or DG_SIZE_ENV's */
static int s_showW = 960, s_showH = 720;

static void say_show(const char *how, int shown, double totalMs, double *draw, double *read,
                     double *show, int n)
{
    const double d = median(draw, n), r = median(read, n), s = median(show, n);
    const double w = s_nWait > 0 ? median(s_waitMs, s_nWait) : 0.0;
    const double hand = s > w ? s - w : 0.0;
    dg_out_kv("shown", "%d of %d", shown, DG_SHOW_PICTURES);
    dg_out_kv("show_ms", "%.0f", totalMs);
    dg_out_kv("show_work_ms", "%.2f", d + r + hand);
    dg_out_kv("show_draw_ms", "%.2f", d);
    dg_out_kv("show_present_ms", "%.2f", r + hand);
    dg_out_kv("show_wait_ms", "%.2f", w);
    dg_out_kv("show_size", "%dx%d", s_showW, s_showH);
    dg_out_kv("show",
              "%s: %d of %d pictures of %dx%d in %.0f ms; a picture: drawn %.2f ms, read back "
              "%.2f ms, handed to the window %.2f ms, then %.2f ms until the window system's "
              "frame (medians; that last wait is the window system's pace and its own work on "
              "the picture; on X11 the hand-over returns when the server has the picture and "
              "there is no such wait)",
              how, shown, DG_SHOW_PICTURES, s_showW, s_showH, totalMs, d, r, hand, w);
}

/* read back into shared memory: X11 through SDL's window surface (MIT-SHM
   where the server has it), Wayland through wl_shm buffers of the check's
   own on SDL's window */
static int show_shm(Ctx *c, SDL_Window *win, int wayland, char *why, size_t size)
{
    Wl w;
    void *buf[2] = {NULL, NULL};
    unsigned char *mem[2] = {NULL, NULL};
    const int W = s_showW, H = s_showH, stride = W * 4;
    double draw[DG_SHOW_PICTURES], rd[DG_SHOW_PICTURES], sh[DG_SHOW_PICTURES];
    GLuint tex = 0;
    int shown = 0, n = 0;
    SDL_Surface *surf = NULL;
    const GLenum fmt = c->es ? GL_RGBA : GL_BGRA;
    memset(&w, 0, sizeof w);
    if (target(c, W, H, &tex) == 0) {
        snprintf(why, size, "the %dx%d target is not complete", W, H);
        return -1;
    }
    c->gl.PixelStorei(GL_PACK_ALIGNMENT, 4);
    if (wayland) {
        if (wl_open(&w, win, why, size) != 0) {
            return -1;
        }
        if (w.shm == NULL) {
            snprintf(why, size, "the compositor offers no wl_shm");
            return -1;
        }
        for (int i = 0; i < 2; i++) {
            const int fd = memfd_create("ico-pc-diagnose", MFD_CLOEXEC);
            void *pool;
            if (fd < 0 || ftruncate(fd, (off_t)stride * H) != 0) {
                snprintf(why, size, "no shared memory for a picture (%s)", strerror(errno));
                return -1;
            }
            mem[i] = mmap(NULL, (size_t)stride * H, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
            if (mem[i] == MAP_FAILED) {
                snprintf(why, size, "the shared memory does not map (%s)", strerror(errno));
                return -1;
            }
            pool = w.marshal(w.shm, 0, w.poolIface, 1, 0, NULL, fd, stride * H);
            /* WL_SHM_FORMAT_XRGB8888 is 1; with OpenGL ES the bytes are
               read as RGBA: red and blue change places in the picture,
               which the timing does not mind */
            buf[i] = pool != NULL
                         ? w.marshal(pool, 0, w.bufferIface, 1, 0, NULL, 0, W, H, stride, 1u)
                         : NULL;
            close(fd);
            if (buf[i] == NULL) {
                snprintf(why, size, "no wl_shm buffer");
                return -1;
            }
            (void)w.add_listener(buf[i], s_bufferListener, &w);
        }
    } else {
        surf = SDL_GetWindowSurface(win);
        if (surf == NULL) {
            snprintf(why, size, "SDL gives the window no surface: %s", SDL_GetError());
            return -1;
        }
        dg_out_kv("show_surface", "%dx%d, %s, pitch %d", surf->w, surf->h,
                  SDL_GetPixelFormatName(surf->format), surf->pitch);
    }
    const double tAll = now_ms();
    for (int i = 0; i < DG_SHOW_PICTURES; i++) {
        double t0 = now_ms();
        SDL_PumpEvents();
        picture(c, i, W, H);
        c->gl.Finish();
        draw[n] = now_ms() - t0;
        t0 = now_ms();
        if (wayland) {
            c->gl.ReadPixels(0, 0, W, H, fmt, GL_UNSIGNED_BYTE, mem[i & 1]);
            rd[n] = now_ms() - t0;
            t0 = now_ms();
            const int r = wl_show(&w, buf[i & 1]);
            sh[n] = now_ms() - t0;
            if (r < 0) {
                wl_error_words(&w, why, size);
                return -1;
            }
            shown += r;
        } else {
            const int direct = !c->es && surf->w == W && surf->h == H && surf->pitch == stride &&
                               (surf->format == SDL_PIXELFORMAT_XRGB8888 ||
                                surf->format == SDL_PIXELFORMAT_ARGB8888);
            if (direct) {
                c->gl.ReadPixels(0, 0, W, H, GL_BGRA, GL_UNSIGNED_BYTE, surf->pixels);
            } else {
                static unsigned char *px;
                SDL_Surface *src = NULL;
                if (px == NULL) {
                    px = malloc((size_t)stride * (size_t)H);
                }
                if (px != NULL) {
                    c->gl.ReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px);
                    src = SDL_CreateSurfaceFrom(W, H, SDL_PIXELFORMAT_RGBA32, px, stride);
                }
                if (src != NULL) {
                    (void)SDL_BlitSurfaceScaled(src, NULL, surf, NULL, SDL_SCALEMODE_NEAREST);
                    SDL_DestroySurface(src);
                }
            }
            rd[n] = now_ms() - t0;
            t0 = now_ms();
            if (!SDL_UpdateWindowSurface(win)) {
                snprintf(why, size, "SDL did not show the window's surface: %s", SDL_GetError());
                return -1;
            }
            sh[n] = now_ms() - t0;
            shown++;
        }
        n++;
    }
    say_show(wayland ? "read back into wl_shm buffers on the window"
                     : "read back into the window's surface (SDL's, shared memory)",
             shown, now_ms() - tAll, draw, rd, sh, n);
    return 0;
}

/* handed over without a copy: the GBM surface's buffers as dmabufs through
   zwp_linux_dmabuf_v1, attached to SDL's window */
static int show_dmabuf(Ctx *c, SDL_Window *win, char *why, size_t size)
{
    Wl w;

    struct {
        void *bo, *buffer;
    } known[8];

    int nknown = 0, shown = 0, n = 0;
    void *held[2] = {NULL, NULL};
    double draw[DG_SHOW_PICTURES], rd[DG_SHOW_PICTURES], sh[DG_SHOW_PICTURES];
    const int W = s_showW, H = s_showH;
    if (wl_open(&w, win, why, size) != 0) {
        return -1;
    }
    if (w.dmabuf == NULL) {
        snprintf(why, size, "the compositor offers no zwp_linux_dmabuf_v1");
        return -1;
    }
    dg_out_kv("dmabuf_offer",
              "zwp_linux_dmabuf_v1 v%u: %d formats, XRGB8888 %s, its modifiers %d%s",
              w.dmabufVersion, w.formats, w.haveXrgb ? "yes" : "no", w.modifiers,
              w.dmabufVersion < 3 ? " (before version 3 none are named)" : "");
    const double tAll = now_ms();
    for (int i = 0; i < DG_SHOW_PICTURES; i++) {
        void *bo, *buffer = NULL;
        double t0 = now_ms();
        SDL_PumpEvents();
        picture(c, i, W, H);
        if (!c->egl.SwapBuffers(c->dpy, c->surf)) {
            snprintf(why, size, "eglSwapBuffers failed (EGL error 0x%x)",
                     (unsigned)c->egl.GetError());
            return -1;
        }
        bo = c->gbm.surface_lock_front_buffer(c->gbmSurf);
        if (bo == NULL) {
            snprintf(why, size, "the GBM surface gave no front buffer");
            return -1;
        }
        draw[n] = now_ms() - t0;
        rd[n] = 0.0;
        t0 = now_ms();
        for (int k = 0; k < nknown; k++) {
            if (known[k].bo == bo) {
                buffer = known[k].buffer;
            }
        }
        if (buffer == NULL) {
            const int fd = c->gbm.bo_get_fd(bo);
            const uint32_t stride = c->gbm.bo_get_stride(bo);
            const uint64_t mod =
                c->gbm.bo_get_modifier != NULL ? c->gbm.bo_get_modifier(bo) : 0x00ffffffffffffffull;
            void *params;
            if (fd < 0) {
                snprintf(why, size, "the buffer has no dmabuf (gbm_bo_get_fd: %s)",
                         strerror(errno));
                return -1;
            }
            if (nknown == 0) {
                dg_out_kv("dmabuf", "%dx%d XRGB8888, stride %u, modifier 0x%llx%s", W, H, stride,
                          (unsigned long long)mod,
                          mod == 0x00ffffffffffffffull ? " (none named)" : "");
            }
            params = w.marshal(w.dmabuf, 1, &s_paramsIface, w.get_version(w.dmabuf), 0, NULL);
            if (params == NULL) {
                close(fd);
                snprintf(why, size, "no buffer parameters object");
                return -1;
            }
            (void)w.add_listener(params, s_paramsListener, &w);
            w.created = NULL;
            w.failed = 0;
            (void)w.marshal(params, 1, NULL, w.get_version(params), 0, fd, 0u, 0u, stride,
                            (uint32_t)(mod >> 32), (uint32_t)(mod & 0xffffffffu));
            (void)w.marshal(params, 2, NULL, w.get_version(params), 0, W, H, GBM_FORMAT_XRGB8888,
                            0u);
            const int rt = w.roundtrip_queue(w.dpy, w.queue);
            close(fd);
            if (rt < 0 || w.get_error(w.dpy) != 0) {
                wl_error_words(&w, why, size);
                return -1;
            }
            if (w.failed || w.created == NULL) {
                snprintf(why, size, "the compositor refused the buffer (%s)",
                         w.failed ? "zwp_linux_buffer_params_v1.failed"
                                  : "neither created nor failed came");
                return -1;
            }
            if (nknown == 0) {
                dg_out_kv("dmabuf_buffer", "accepted (zwp_linux_buffer_params_v1.created)");
            }
            buffer = w.created;
            (void)w.add_listener(buffer, s_bufferListener, &w);
            if (nknown < 8) {
                known[nknown].bo = bo;
                known[nknown].buffer = buffer;
                nknown++;
            }
        }
        const int r = wl_show(&w, buffer);
        sh[n] = now_ms() - t0;
        if (r < 0) {
            wl_error_words(&w, why, size);
            return -1;
        }
        shown += r;
        /* the buffer before the last goes back to the surface */
        if (held[1] != NULL) {
            c->gbm.surface_release_buffer(c->gbmSurf, held[1]);
        }
        held[1] = held[0];
        held[0] = bo;
        n++;
    }
    dg_out_kv("dmabuf_buffers", "%d", nknown);
    say_show("the GBM surface's buffers handed to the window as dmabufs (no copy)", shown,
             now_ms() - tAll, draw, rd, sh, n);
    return 0;
}

int dg_probe_cardshow(const char *video, const char *how)
{
    Ctx c;
    SDL_Window *win;
    char why[400] = "";
    const int wayland = strcmp(video, "wayland") == 0;
    const int dmabuf = strcmp(how, "dmabuf") == 0;
    const uint32_t use = GBM_BO_USE_RENDERING | GBM_BO_USE_SCANOUT;
    int rc;
    end_watch_install(-1, NULL, NULL);
    SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
    {
        int w, h;
        size_env(&w, &h);
        if (w > 0) {
            s_showW = w;
            s_showH = h;
        }
    }
    dg_out_kv("cardshow", "%s %s %dx%d", video, how, s_showW, s_showH);
    if (dmabuf && !wayland) {
        dg_out_kv("fail", "window: a buffer without a copy is Wayland's way only");
        return 2;
    }
    dg_out_stage("video", 20);
    SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, video, SDL_HINT_OVERRIDE);
    /* the window's surface through shared memory itself: by default SDL
       first tries a texture of a hardware 2D renderer, which here would be
       OpenGL drawn by the processor (SDL_video.c SDL_GetWindowSurface) */
    SDL_SetHint(SDL_HINT_FRAMEBUFFER_ACCELERATION, "0");
    end_watch_sdl_before();
    const bool up = SDL_InitSubSystem(SDL_INIT_VIDEO);
    end_watch_sdl_after();
    if (!up) {
        dg_out_kv("fail", "video: SDL's %s video driver did not start: %s", video, SDL_GetError());
        return 2;
    }
    dg_out_stage("window", 20);
    win = SDL_CreateWindow("ICO PC diagnostic: the graphics device's primary node", s_showW,
                           s_showH, 0);
    if (win == NULL) {
        dg_out_kv("fail", "window: %s", SDL_GetError());
        SDL_Quit();
        return 3;
    }
    SDL_PumpEvents();
    dg_out_kv("step", "window");
    dg_out_stage("context", 30);
    rc = ctx_display(&c, 0, why, sizeof why);
    if (rc == 0) {
        /* OpenGL first (its BGRA read-back is the window's own byte
           order); OpenGL ES where the node gives no OpenGL */
        rc = ctx_context(&c, 0, dmabuf ? s_showW : 0, s_showH, use, why, sizeof why);
        if (rc != 0) {
            char first[400];
            snprintf(first, sizeof first, "%s", why);
            dg_out_kv("context_note", "OpenGL: %s; OpenGL ES tried", first);
            ctx_close(&c);
            rc = ctx_display(&c, 0, why, sizeof why);
            if (rc == 0) {
                rc = ctx_context(&c, 1, dmabuf ? s_showW : 0, s_showH, use, why, sizeof why);
            }
        }
    }
    if (rc != 0) {
        dg_out_kv("fail", "context: %s", why);
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 4;
    }
    dg_out_kv("gl_renderer", "%s", gl_text(&c, GL_RENDERER));
    dg_out_kv("gl_version", "%s", gl_text(&c, GL_VERSION));
    dg_out_kv("software", "%d", renderer_soft(gl_text(&c, GL_RENDERER)));
    dg_out_kv("step", "context");
    dg_out_stage("pictures", 60);
    rc = dmabuf ? show_dmabuf(&c, win, why, sizeof why)
                : show_shm(&c, win, wayland, why, sizeof why);
    if (rc != 0) {
        dg_out_kv("fail", "pictures: %s", why);
        /* the process ends here: the connection may hold an error, and
           SDL's own shutdown on it is not this check's business */
        return 5;
    }
    dg_out_kv("step", "shown");
    ctx_close(&c);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}

/* --- Vulkan through the virtual GPU's driver (Venus) ---------------------- */

typedef struct DgVkAppInfo {
    int sType;
    const void *pNext;
    const char *pApplicationName;
    uint32_t applicationVersion;
    const char *pEngineName;
    uint32_t engineVersion;
    uint32_t apiVersion;
} DgVkAppInfo;

typedef struct DgVkInstanceInfo {
    int sType;
    const void *pNext;
    uint32_t flags;
    const DgVkAppInfo *pApplicationInfo;
    uint32_t enabledLayerCount;
    const char *const *ppEnabledLayerNames;
    uint32_t enabledExtensionCount;
    const char *const *ppEnabledExtensionNames;
} DgVkInstanceInfo;

/* the head of VkPhysicalDeviceProperties (vulkan_core.h); the limits and
   the sparse properties follow it */
typedef struct DgVkDeviceHead {
    uint32_t apiVersion, driverVersion, vendorID, deviceID;
    int deviceType;
    char deviceName[256];
} DgVkDeviceHead;

int dg_probe_venus(void)
{
    typedef void *(*GetProcFn)(void *, const char *);
    typedef int (*CreateFn)(const DgVkInstanceInfo *, const void *, void **);
    typedef int (*EnumFn)(void *, uint32_t *, void **);
    typedef void (*PropsFn)(void *, void *);
    typedef void (*DestroyFn)(void *, const void *);
    static const char *const types[] = {"other", "an integrated graphics chip",
                                        "a discrete graphics chip", "a virtual graphics chip",
                                        "the processor"};
    void *lib, *inst = NULL, *devs[8];
    uint32_t n = 0;
    DgVkAppInfo app;
    DgVkInstanceInfo info;
    int r;
    const char *files = getenv("VK_DRIVER_FILES");
    end_watch_install(-1, NULL, NULL);
    dg_out_stage("instance", 30);
    dg_out_kv("venus_driver_file", "%s: %s", files != NULL ? files : "not named",
              files != NULL && access(files, R_OK) == 0 ? "there" : "not there");
    lib = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_LOCAL);
    if (lib == NULL) {
        dg_out_kv("fail", "libvulkan.so.1 does not load: %s", dlerror());
        return 2;
    }
    const GetProcFn gp = (GetProcFn)dlsym(lib, "vkGetInstanceProcAddr");
    const CreateFn create = gp != NULL ? (CreateFn)gp(NULL, "vkCreateInstance") : NULL;
    if (create == NULL) {
        dg_out_kv("fail", "libvulkan.so.1 gives no vkCreateInstance");
        return 2;
    }
    memset(&app, 0, sizeof app);
    memset(&info, 0, sizeof info);
    app.sType = 0; /* VK_STRUCTURE_TYPE_APPLICATION_INFO */
    app.pApplicationName = "ICO PC diagnostic";
    app.apiVersion = (1u << 22) | (1u << 12); /* Vulkan 1.1 */
    info.sType = 1;                           /* VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO */
    info.pApplicationInfo = &app;
    r = create(&info, NULL, &inst);
    if (r != 0 || inst == NULL) {
        dg_out_kv("vk_devices", "0");
        dg_out_kv("fail", "vkCreateInstance with that driver alone: error %d%s", r,
                  r == -9 ? " (VK_ERROR_INCOMPATIBLE_DRIVER: the driver found no device it can "
                            "use)"
                          : "");
        return 3;
    }
    dg_out_stage("devices", 30);
    const EnumFn enumerate = (EnumFn)gp(inst, "vkEnumeratePhysicalDevices");
    const PropsFn props = (PropsFn)gp(inst, "vkGetPhysicalDeviceProperties");
    const DestroyFn destroy = (DestroyFn)gp(inst, "vkDestroyInstance");
    n = 8;
    r = enumerate != NULL ? enumerate(inst, &n, devs) : -3;
    if (r != 0 && r != 5 /* VK_INCOMPLETE */) {
        n = 0;
    }
    dg_out_kv("vk_devices", "%u", n);
    for (uint32_t i = 0; i < n && props != NULL; i++) {
        /* the whole structure is 824 bytes on x86-64; room to spare */
        static uint64_t room[512];
        DgVkDeviceHead *h = (DgVkDeviceHead *)room;
        memset(room, 0, sizeof room);
        props(devs[i], room);
        h->deviceName[sizeof h->deviceName - 1] = '\0';
        dg_out_kv("vk_device", "%s; %s; Vulkan %u.%u.%u; device %04x:%04x", h->deviceName,
                  h->deviceType >= 0 && h->deviceType < 5 ? types[h->deviceType] : "other",
                  (h->apiVersion >> 22) & 0x7Fu, (h->apiVersion >> 12) & 0x3FFu,
                  h->apiVersion & 0xFFFu, h->vendorID, h->deviceID);
        if (i == 0) {
            dg_out_kv("vk_first", "%s", h->deviceName);
            dg_out_kv("software", "%d", h->deviceType == 4);
        }
    }
    if (destroy != NULL) {
        destroy(inst, NULL);
    }
    if (n == 0) {
        dg_out_kv("fail", "the driver lists no device (vkEnumeratePhysicalDevices: %d)", r);
        return 4;
    }
    return 0;
}
