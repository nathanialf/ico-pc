/*
 * port/platform/gles_probe.c
 *
 * The OpenGL ES probe (gles_probe.h): EGL and OpenGL ES through dlopen, the
 * renderer's own requirement table for the verdict.  Linux and Android; a
 * NONE verdict elsewhere.
 */
#define _GNU_SOURCE /* dl_iterate_phdr */
#include "gles_probe.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../rhi/gl/gl_es_needs.h"
#include "gl_switch_rule.h"
#include "gles_library.h"

/* the probe itself: Linux and Android, in a build that has the OpenGL library
   (ICO_GLES_PROBE_OFF: a window build without it, CMakeLists.txt); elsewhere
   the cache's text and a "no context" answer alone */
#if defined(__linux__) && !defined(ICO_GLES_PROBE_OFF)
#define GLES_PROBE_LIVE 1
#else
#define GLES_PROBE_LIVE 0
#endif

#if GLES_PROBE_LIVE
#include <dlfcn.h>
#include <link.h>
#include <sys/stat.h>
#endif

/* the context's size where there is no surfaceless context: a pbuffer */
#define PROBE_PBUFFER_SIDE 1
/* the extension list's names read (the renderer's own reads them all) */
#define PROBE_MAX_EXTENSIONS 1024
/* the fake's names (ICO_GL_FAKE_NO_EXT) */
#define PROBE_FAKE_MAX 1024

#if GLES_PROBE_LIVE
static double now_ms(void)
{
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1e6;
}
#endif

int gles_probe_cache_format(const GlesProbeResult *r, char *out, size_t n)
{
    const int w =
        snprintf(out, n, "ico-pc gles probe 1\nkey %s\nverdict %d\ncontext %d.%d\nline %s\n",
                 r->key, r->verdict, r->major, r->minor, r->line);
    return w < 0 || (size_t)w >= n ? -1 : 0;
}

int gles_probe_cache_parse(const char *text, GlesProbeResult *r)
{
    const char *p;
    char *e;

    memset(r, 0, sizeof(*r));
    if (text == NULL || strncmp(text, "ico-pc gles probe 1\n", 20) != 0) {
        return -1;
    }
    p = strstr(text, "\nkey ");
    if (p == NULL) {
        return -1;
    }
    p += 5;
    snprintf(r->key, sizeof(r->key), "%.*s", (int)strcspn(p, "\n"), p);
    p = strstr(text, "\nverdict ");
    if (p == NULL) {
        return -1;
    }
    r->verdict = (int)strtol(p + 9, &e, 10);
    p = strstr(text, "\ncontext ");
    if (p != NULL && sscanf(p + 9, "%d.%d", &r->major, &r->minor) != 2) {
        r->major = r->minor = 0;
    }
    p = strstr(text, "\nline ");
    if (p != NULL) {
        p += 6;
        snprintf(r->line, sizeof(r->line), "%.*s", (int)strcspn(p, "\n"), p);
    }
    if (r->key[0] == '\0' || r->verdict < ICO_GLES_PROBE_CAN || r->verdict > ICO_GLES_PROBE_NONE) {
        memset(r, 0, sizeof(*r));
        return -1;
    }
    return 0;
}

#if GLES_PROBE_LIVE

/* EGL 1.4 and OpenGL ES 3.1 values the probe uses (EGL/egl.h, GLES3/gl31.h:
   the headers are not on every host that builds this) */
typedef void *EglDisplay;
typedef void *EglConfig;
typedef void *EglContext;
typedef void *EglSurface;
typedef int32_t EglInt;
#define EGL_DEFAULT_DISPLAY_ ((void *)0)
#define EGL_NONE_ 0x3038
#define EGL_SURFACE_TYPE_ 0x3033
#define EGL_PBUFFER_BIT_ 0x0001
#define EGL_RENDERABLE_TYPE_ 0x3040
#define EGL_OPENGL_ES3_BIT_ 0x0040
#define EGL_WIDTH_ 0x3057
#define EGL_HEIGHT_ 0x3056
#define EGL_OPENGL_ES_API_ 0x30A0
#define EGL_CONTEXT_MAJOR_VERSION_ 0x3098
#define EGL_CONTEXT_MINOR_VERSION_ 0x30FB
#define EGL_VENDOR_ 0x3053
#define EGL_VERSION_ 0x3054
#define EGL_EXTENSIONS_ 0x3055
#define EGL_PLATFORM_SURFACELESS_MESA_ 0x31DD
#define GL_VERSION_ 0x1F02
#define GL_RENDERER_ 0x1F01
#define GL_EXTENSIONS_ 0x1F03
#define GL_NUM_EXTENSIONS_ 0x821D
#define GL_MAJOR_VERSION_ 0x821B
#define GL_MINOR_VERSION_ 0x821C
#define GL_MAX_VERTEX_SHADER_STORAGE_BLOCKS_ 0x90D6
#define GL_MAX_SHADER_STORAGE_BUFFER_BINDINGS_ 0x90DD

#ifdef __ANDROID__
#define EGL_LIB "libEGL.so"
#define GLES_LIB "libGLESv2.so"
#else
#define EGL_LIB "libEGL.so.1"
#define GLES_LIB "libGLESv2.so.2"
#endif

typedef struct Egl {
    EglDisplay (*GetDisplay)(void *);
    unsigned (*Initialize)(EglDisplay, EglInt *, EglInt *);
    const char *(*QueryString)(EglDisplay, EglInt);
    unsigned (*BindAPI)(unsigned);
    unsigned (*ChooseConfig)(EglDisplay, const EglInt *, EglConfig *, EglInt, EglInt *);
    EglContext (*CreateContext)(EglDisplay, EglConfig, EglContext, const EglInt *);
    EglSurface (*CreatePbufferSurface)(EglDisplay, EglConfig, const EglInt *);
    unsigned (*MakeCurrent)(EglDisplay, EglSurface, EglSurface, EglContext);
    unsigned (*DestroyContext)(EglDisplay, EglContext);
    unsigned (*DestroySurface)(EglDisplay, EglSurface);
    unsigned (*ReleaseThread)(void);
    EglInt (*GetError)(void);
    void *(*GetProcAddress)(const char *);
    const unsigned char *(*GetString)(unsigned);
    const unsigned char *(*GetStringi)(unsigned, unsigned);
    void (*GetIntegerv)(unsigned, int *);
} Egl;

/* the fake's names, read once a probe */
static char s_fake[PROBE_FAKE_MAX];

static int fake_has(const char *name)
{
    const size_t n = strlen(name);

    for (const char *p = s_fake; *p != '\0';) {
        while (*p == ',' || *p == ' ') {
            p++;
        }
        const size_t k = strcspn(p, ", ");
        if (k == n && k > 0 && strncmp(p, name, n) == 0) {
            return 1;
        }
        p += k;
    }
    return 0;
}

/* the extension list (GL_NUM_EXTENSIONS names), hasExt's user */
typedef struct Exts {
    const Egl *e;
    int n;
} Exts;

static bool has_ext(const char *name, void *user)
{
    const Exts *x = (const Exts *)user;

    if (fake_has(name)) {
        return false;
    }
    for (int i = 0; i < x->n; i++) {
        const unsigned char *s = x->e->GetStringi(GL_EXTENSIONS_, (unsigned)i);
        if (s != NULL && strcmp((const char *)s, name) == 0) {
            return true;
        }
    }
    return false;
}

static int sym(void *lib, const char *name, void *fn, size_t size)
{
    void *p = lib != NULL ? dlsym(lib, name) : NULL;

    memcpy(fn, &p, size);
    return p != NULL;
}

/* the driver's libraries now loaded (EGL's display initialised loads the
   vendor's): by path, size and time into a 64-bit hash, and their count */
typedef struct Ident {
    uint64_t hash;
    unsigned libs;
} Ident;

static void fnv(uint64_t *h, const void *data, size_t n)
{
    const unsigned char *p = (const unsigned char *)data;

    for (size_t i = 0; i < n; i++) {
        *h = (*h ^ p[i]) * 1099511628211ull;
    }
}

static int driver_lib(const char *path)
{
    const char *b = strrchr(path, '/');

    b = b != NULL ? b + 1 : path;
    return strstr(b, "EGL") != NULL || strstr(b, "GLES") != NULL || strstr(b, "gallium") != NULL ||
           strstr(b, "_dri") != NULL || strstr(b, "adreno") != NULL || strstr(b, "mali") != NULL ||
           strstr(b, "GLdispatch") != NULL || strstr(b, "llvm") != NULL;
}

static int ident_lib(struct dl_phdr_info *info, size_t size, void *user)
{
    Ident *id = (Ident *)user;
    struct stat st;

    (void)size;
    if (info->dlpi_name == NULL || info->dlpi_name[0] == '\0' || !driver_lib(info->dlpi_name) ||
        stat(info->dlpi_name, &st) != 0) {
        return 0;
    }
    const long long sz = (long long)st.st_size, mt = (long long)st.st_mtime;
    fnv(&id->hash, info->dlpi_name, strlen(info->dlpi_name));
    fnv(&id->hash, &sz, sizeof(sz));
    fnv(&id->hash, &mt, sizeof(mt));
    id->libs++;
    return 0;
}

/* the OpenGL ES library's name: SDL's own, or on a Linux desktop the first
   of gles_library.h's that loads */
static const char *gles_lib_name(void)
{
#if defined(__linux__) && !defined(__ANDROID__)
    const char *lib = ico_gles_library_system();
    return lib != NULL ? lib : GLES_LIB;
#else
    return GLES_LIB;
#endif
}

/* an OpenGL ES entry point: the library's, else EGL's own answer for the
   name (a library that holds none of them, such as EGL's) */
static int gl_sym(Egl *e, void *lib, const char *name, void *fn, size_t size)
{
    if (sym(lib, name, fn, size)) {
        return 1;
    }
    if (e->GetProcAddress != NULL) {
        void *p = e->GetProcAddress(name);
        if (p != NULL && size == sizeof p) {
            memcpy(fn, &p, size);
            return 1;
        }
    }
    return 0;
}

static int load(Egl *e, char *why, size_t n)
{
    void *egl = dlopen(EGL_LIB, RTLD_NOW | RTLD_LOCAL);
    /* the library the window will name to SDL (gles_library.h): SDL's own
       where it loads */
    const char *glesName = gles_lib_name();
    void *gles = glesName != NULL ? dlopen(glesName, RTLD_NOW | RTLD_LOCAL) : NULL;
    int ok;

    memset(e, 0, sizeof(*e));
    if (egl == NULL || gles == NULL) {
        snprintf(why, n, "no %s (%s)", egl == NULL ? EGL_LIB : GLES_LIB, dlerror());
        return 0;
    }
    /* never closed: the driver stays loaded for SDL's own use later */
    ok = sym(egl, "eglGetDisplay", &e->GetDisplay, sizeof(e->GetDisplay)) &
         sym(egl, "eglInitialize", &e->Initialize, sizeof(e->Initialize)) &
         sym(egl, "eglQueryString", &e->QueryString, sizeof(e->QueryString)) &
         sym(egl, "eglBindAPI", &e->BindAPI, sizeof(e->BindAPI)) &
         sym(egl, "eglChooseConfig", &e->ChooseConfig, sizeof(e->ChooseConfig)) &
         sym(egl, "eglCreateContext", &e->CreateContext, sizeof(e->CreateContext)) &
         sym(egl, "eglCreatePbufferSurface", &e->CreatePbufferSurface,
             sizeof(e->CreatePbufferSurface)) &
         sym(egl, "eglMakeCurrent", &e->MakeCurrent, sizeof(e->MakeCurrent)) &
         sym(egl, "eglDestroyContext", &e->DestroyContext, sizeof(e->DestroyContext)) &
         sym(egl, "eglDestroySurface", &e->DestroySurface, sizeof(e->DestroySurface)) &
         sym(egl, "eglReleaseThread", &e->ReleaseThread, sizeof(e->ReleaseThread)) &
         sym(egl, "eglGetError", &e->GetError, sizeof(e->GetError)) &
         sym(egl, "eglGetProcAddress", &e->GetProcAddress, sizeof(e->GetProcAddress));
    /* after EGL's (gl_sym asks eglGetProcAddress for what the library lacks) */
    ok = ok && gl_sym(e, gles, "glGetString", &e->GetString, sizeof(e->GetString));
    ok = ok && gl_sym(e, gles, "glGetStringi", &e->GetStringi, sizeof(e->GetStringi));
    ok = ok && gl_sym(e, gles, "glGetIntegerv", &e->GetIntegerv, sizeof(e->GetIntegerv));
    if (!ok) {
        snprintf(why, n, "an EGL or OpenGL ES 3 entry point is missing from %s or %s", EGL_LIB,
                 GLES_LIB);
    }
    return ok;
}

int gles_probe_run(GlesProbeResult *out, const GlesProbeResult *cache)
{
    static const int minors[2] = {2, 1};
    const double t0 = now_ms();
    char why[256] = "";
    Egl e;
    EglDisplay dpy = NULL;
    EglConfig cfg = NULL;
    EglContext ctx = NULL;
    EglSurface surf = NULL;
    EglInt major = 0, minor = 0, nCfg = 0;

    memset(out, 0, sizeof(*out));
    out->verdict = ICO_GLES_PROBE_NONE;
    snprintf(s_fake, sizeof(s_fake), "%s",
             getenv("ICO_GL_FAKE_NO_EXT") != NULL ? getenv("ICO_GL_FAKE_NO_EXT") : "");
    if (!load(&e, why, sizeof(why))) {
        goto none;
    }
    dpy = e.GetDisplay(EGL_DEFAULT_DISPLAY_);
    if (dpy == NULL || !e.Initialize(dpy, &major, &minor)) {
        const unsigned err = (unsigned)e.GetError();
#ifndef __ANDROID__
        /* a Linux host without a display server (CI, a build host): Mesa's
           surfaceless platform, the device the window would use */
        EglDisplay (*platform)(unsigned, void *, const EglInt *) = NULL;
        void *p = e.GetProcAddress("eglGetPlatformDisplayEXT");

        memcpy(&platform, &p, sizeof(p));
        dpy = platform != NULL ? platform(EGL_PLATFORM_SURFACELESS_MESA_, NULL, NULL) : NULL;
        if (dpy == NULL || !e.Initialize(dpy, &major, &minor))
#endif
        {
            snprintf(why, sizeof(why), "EGL's default display did not initialise (EGL error 0x%x)",
                     err);
            goto none;
        }
    }
    {
        Ident id = {1469598103934665603ull, 0};
        const char *ven = e.QueryString(dpy, EGL_VENDOR_);
        const char *ver = e.QueryString(dpy, EGL_VERSION_);

        dl_iterate_phdr(ident_lib, &id);
        snprintf(out->key, sizeof(out->key), "EGL %.120s %.120s; %u driver libraries %016llx",
                 ven != NULL ? ven : "?", ver != NULL ? ver : "?", id.libs,
                 (unsigned long long)id.hash);
    }
    if (cache != NULL && s_fake[0] == '\0' && cache->key[0] != '\0' &&
        strcmp(cache->key, out->key) == 0) {
        char key[GLES_PROBE_KEY];

        snprintf(key, sizeof(key), "%s", out->key);
        *out = *cache;
        snprintf(out->key, sizeof(out->key), "%s", key);
        out->cached = 1;
        out->ms = now_ms() - t0;
        return out->verdict;
    }
    {
        const char *exts = e.QueryString(dpy, EGL_EXTENSIONS_);
        const int surfaceless = exts != NULL && strstr(exts, "EGL_KHR_surfaceless_context") != NULL;
        const EglInt want[] = {EGL_RENDERABLE_TYPE_, EGL_OPENGL_ES3_BIT_, EGL_SURFACE_TYPE_,
                               surfaceless ? 0 : EGL_PBUFFER_BIT_, EGL_NONE_};
        const EglInt pb[] = {EGL_WIDTH_, PROBE_PBUFFER_SIDE, EGL_HEIGHT_, PROBE_PBUFFER_SIDE,
                             EGL_NONE_};

        if (!e.BindAPI(EGL_OPENGL_ES_API_) || !e.ChooseConfig(dpy, want, &cfg, 1, &nCfg) ||
            nCfg < 1) {
            snprintf(why, sizeof(why), "no OpenGL ES 3 configuration (EGL error 0x%x)",
                     (unsigned)e.GetError());
            goto none;
        }
        for (int i = 0; i < 2 && ctx == NULL; i++) {
            const EglInt attrs[] = {EGL_CONTEXT_MAJOR_VERSION_, 3, EGL_CONTEXT_MINOR_VERSION_,
                                    minors[i], EGL_NONE_};
            ctx = e.CreateContext(dpy, cfg, NULL, attrs);
            if (ctx != NULL) {
                out->major = 3;
                out->minor = minors[i];
            }
        }
        if (ctx == NULL) {
            snprintf(why, sizeof(why), "no OpenGL ES 3.2 or 3.1 context (EGL error 0x%x)",
                     (unsigned)e.GetError());
            goto none;
        }
        if (!surfaceless) {
            surf = e.CreatePbufferSurface(dpy, cfg, pb);
        }
        if ((!surfaceless && surf == NULL) || !e.MakeCurrent(dpy, surf, surf, ctx)) {
            snprintf(why, sizeof(why), "the context was not made current (%s, EGL error 0x%x)",
                     surfaceless ? "surfaceless" : "a 1x1 pbuffer", (unsigned)e.GetError());
            goto none;
        }
    }
    {
        static GlEsNeeds needs; /* 9 KB of lines: not on the thread's stack */
        int gmaj = 0, gmin = 0, nExt = 0, vsb = 0, binds = 0;
        const unsigned char *ver = e.GetString(GL_VERSION_);
        const unsigned char *ren = e.GetString(GL_RENDERER_);
        Exts x;
        GlEsFacts f;

        e.GetIntegerv(GL_MAJOR_VERSION_, &gmaj);
        e.GetIntegerv(GL_MINOR_VERSION_, &gmin);
        e.GetIntegerv(GL_NUM_EXTENSIONS_, &nExt);
        e.GetIntegerv(GL_MAX_VERTEX_SHADER_STORAGE_BLOCKS_, &vsb);
        e.GetIntegerv(GL_MAX_SHADER_STORAGE_BUFFER_BINDINGS_, &binds);
        x.e = &e;
        x.n = nExt < 0 ? 0 : nExt > PROBE_MAX_EXTENSIONS ? PROBE_MAX_EXTENSIONS : nExt;
        memset(&f, 0, sizeof(f));
        f.major = gmaj;
        f.minor = gmin;
        f.hasExt = has_ext;
        f.user = &x;
        f.vertexStorageBlocks = vsb;
        f.storageBindings = binds;
        f.version = ver != NULL ? (const char *)ver : "?";
        f.renderer = ren != NULL ? (const char *)ren : "?";
        gl_es_needs_judge(&f, &needs);
        out->verdict = needs.ok ? ICO_GLES_PROBE_CAN : ICO_GLES_PROBE_CANNOT;
        if (needs.ok) {
            snprintf(out->line, sizeof(out->line),
                     "can run (OpenGL ES %d.%d, \"%.160s\", \"%.160s\"; every requirement the "
                     "game has is met%s%.200s)",
                     gmaj, gmin, f.version, f.renderer, s_fake[0] ? "; ICO_GL_FAKE_NO_EXT=" : "",
                     s_fake);
        } else {
            snprintf(out->line, sizeof(out->line), "cannot run: %.2800s%s%.200s", needs.refusal,
                     s_fake[0] ? "; ICO_GL_FAKE_NO_EXT=" : "", s_fake);
        }
    }
    e.MakeCurrent(dpy, NULL, NULL, NULL);
    if (surf != NULL) {
        e.DestroySurface(dpy, surf);
    }
    e.DestroyContext(dpy, ctx);
    e.ReleaseThread();
    out->ms = now_ms() - t0;
    return out->verdict;
none:
    if (ctx != NULL) {
        e.MakeCurrent(dpy, NULL, NULL, NULL);
        if (surf != NULL) {
            e.DestroySurface(dpy, surf);
        }
        e.DestroyContext(dpy, ctx);
    }
    if (e.ReleaseThread != NULL) {
        e.ReleaseThread();
    }
    out->verdict = ICO_GLES_PROBE_NONE;
    out->major = out->minor = 0;
    snprintf(out->line, sizeof(out->line), "no context: %s", why);
    out->ms = now_ms() - t0;
    return out->verdict;
}

#else

int gles_probe_run(GlesProbeResult *out, const GlesProbeResult *cache)
{
    (void)cache;
    memset(out, 0, sizeof(*out));
    out->verdict = ICO_GLES_PROBE_NONE;
    snprintf(out->line, sizeof(out->line), "no context: OpenGL ES is probed on Linux and Android");
    return out->verdict;
}

#endif
