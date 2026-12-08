/* gl_loader.c: the OpenGL entry points of the OpenGL backend (gl_loader.h),
 * fetched with SDL_GL_GetProcAddress; no system GL library is linked. */
#include "gl_loader.h"
#include <SDL3/SDL.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

GlFuncs rhi_gl_funcs;

typedef struct GlEntry {
    const char *name; /* "glName" */
    size_t offset;    /* of the member in GlFuncs */
    bool required;    /* OpenGL 4.3 core (on a 4.2 context: its extension's) */
    unsigned char es; /* GLES_N, GLES_R, GLES_32, GLES_X */
    const char *exts; /* the ES extensions, space-separated, without "GL_" */
} GlEntry;

#define GL__ENTRY(req, es, ext, type, n) {"gl" #n, offsetof(GlFuncs, n), (req) != 0, (es), (ext)},

static const GlEntry s_entries[] = {GL_FUNCS(GL__ENTRY)};

#undef GL__ENTRY

unsigned gl_loader_count(void)
{
    return (unsigned)(sizeof(s_entries) / sizeof(s_entries[0]));
}

bool gl_loader_load(unsigned *optionalMissing)
{
    unsigned missing = 0, requiredMissing = 0;
    memset(&rhi_gl_funcs, 0, sizeof(rhi_gl_funcs));
    for (unsigned i = 0; i < gl_loader_count(); i++) {
        const GlEntry *e = &s_entries[i];
        SDL_FunctionPointer p = SDL_GL_GetProcAddress(e->name);
        if (!p) {
            if (e->required) {
                /* every one named (the first 8), the load goes on so the
                 * version check can name the extension a 4.2 driver lacks */
                if (++requiredMissing <= 8u) {
                    fprintf(stderr,
                            "rhi_gl: the driver has no %s (OpenGL 4.3 core; on a 4.2 context "
                            "its extension)\n",
                            e->name);
                }
                continue;
            }
            missing++;
            continue;
        }
        /* every member is a function pointer of the same size; the
         * pointer's bits go in as they are */
        memcpy((char *)&rhi_gl_funcs + e->offset, &p, sizeof(p));
    }
    if (optionalMissing) {
        *optionalMissing = missing;
    }
    return requiredMissing == 0;
}

void gl_loader_clear(void)
{
    memset(&rhi_gl_funcs, 0, sizeof(rhi_gl_funcs));
}

/* ---------------------------------------------------------- OpenGL ES */
/* gl_loader.h gl_loader_set_resolver: SDL's, or the test's */
static SDL_FunctionPointer (*s_resolver)(const char *);

void gl_loader_set_resolver(SDL_FunctionPointer (*resolve)(const char *name))
{
    s_resolver = resolve;
}

static SDL_FunctionPointer s_resolve(const char *name)
{
    return s_resolver ? s_resolver(name) : SDL_GL_GetProcAddress(name);
}

static void gl_loader_put(const GlEntry *e, SDL_FunctionPointer p)
{
    memcpy((char *)&rhi_gl_funcs + e->offset, &p, sizeof(p));
}

/* One GLES_32 / GLES_X entry from the first of its extensions the driver
 * offers: glName plus the extension's vendor prefix ("EXT_copy_image":
 * glCopyImageSubDataEXT; a name already ending in it is kept:
 * glMaxShaderCompilerThreadsKHR); NULL for none. */
static SDL_FunctionPointer gl_loader_from_ext(const GlEntry *e, bool (*hasExt)(const char *))
{
    const char *p = e->exts;
    while (p && *p) {
        while (*p == ' ') {
            p++;
        }
        const char *end = strchr(p, ' ');
        const size_t len = end ? (size_t)(end - p) : strlen(p);
        if (len == 0) {
            break;
        }
        char ext[96], name[128], suffix[16];
        const char *under = memchr(p, '_', len);
        const size_t sl = under ? (size_t)(under - p) : 0u;
        if (len + 4u < sizeof ext && sl > 0 && sl < sizeof suffix) {
            snprintf(ext, sizeof ext, "GL_%.*s", (int)len, p);
            memcpy(suffix, p, sl);
            suffix[sl] = '\0';
            const size_t nl = strlen(e->name);
            const bool hasSuffix = nl > sl && strcmp(e->name + nl - sl, suffix) == 0;
            snprintf(name, sizeof name, "%s%s", e->name, hasSuffix ? "" : suffix);
            if (hasExt && hasExt(ext)) {
                SDL_FunctionPointer f = s_resolve(name);
                if (f) {
                    return f;
                }
            }
        }
        p += len;
    }
    return NULL;
}

bool gl_loader_load_es(bool (*hasExt)(const char *name), int *major, int *minor,
                       unsigned *optionalMissing, unsigned *absent)
{
    unsigned missing = 0, requiredMissing = 0, notLoaded = 0;
    memset(&rhi_gl_funcs, 0, sizeof(rhi_gl_funcs));
    /* the ES 3.1 core first: the version and extension queries are among them */
    for (unsigned i = 0; i < gl_loader_count(); i++) {
        const GlEntry *e = &s_entries[i];
        if (e->es != GLES_R) {
            continue;
        }
        SDL_FunctionPointer p = s_resolve(e->name);
        if (!p) {
            if (++requiredMissing <= 8u) {
                fprintf(stderr, "rhi_gl: the driver has no %s (OpenGL ES 3.1 core)\n", e->name);
            }
            continue;
        }
        gl_loader_put(e, p);
    }
    GLint ma = 0, mi = 0;
    if (rhi_gl_funcs.GetIntegerv) {
        rhi_gl_funcs.GetIntegerv(GL_MAJOR_VERSION, &ma);
        rhi_gl_funcs.GetIntegerv(GL_MINOR_VERSION, &mi);
    }
    const bool es32 = ma > 3 || (ma == 3 && mi >= 2);
    for (unsigned i = 0; i < gl_loader_count(); i++) {
        const GlEntry *e = &s_entries[i];
        if (e->es == GLES_N) {
            notLoaded++;
            continue;
        }
        if (e->es == GLES_R) {
            continue;
        }
        SDL_FunctionPointer p = NULL;
        if (e->es == GLES_32 && es32) {
            p = s_resolve(e->name);
            if (!p) {
                if (++requiredMissing <= 8u) {
                    fprintf(stderr, "rhi_gl: the driver has no %s (OpenGL ES 3.2 core)\n", e->name);
                }
                continue;
            }
        } else {
            p = gl_loader_from_ext(e, hasExt);
        }
        if (!p) {
            missing++;
            continue;
        }
        gl_loader_put(e, p);
    }
    if (major) {
        *major = (int)ma;
    }
    if (minor) {
        *minor = (int)mi;
    }
    if (optionalMissing) {
        *optionalMissing = missing;
    }
    if (absent) {
        *absent = notLoaded;
    }
    return requiredMissing == 0;
}
