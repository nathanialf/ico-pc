/* rhi_gl_loader_es_test.c: the OpenGL ES column of the backend's entry
 * points (port/rhi/gl/gl_loader.h), on the CPU without a driver: a fake
 * resolver (gl_loader_set_resolver) answers ANY name with a token, as
 * Mesa's EGL does (it gave glProvokingVertex, glDrawBuffer and glClipControl
 * pointers on an ES context in the llvmpipe probe), and a fake
 * glGetIntegerv gives the version.  Checked:
 *
 *  - OpenGL ES 3.2: the 3.2 core entries by their plain names
 *    (glCopyImageSubData, glEnablei), the extension-only ones by the
 *    extension's suffix (glClipControlEXT, glViewportIndexedfOES), the KHR
 *    entry glMaxShaderCompilerThreadsKHR without a doubled suffix, and no
 *    entry of the GLES_N rows fetched or set (glProvokingVertex,
 *    glDrawBuffer, glGetTexImage, glBindBuffersRange...) although the
 *    resolver would answer them;
 *  - OpenGL ES 3.1 with the EXT extensions: glCopyImageSubDataEXT,
 *    glEnableiEXT, glDrawElementsBaseVertexEXT, glDebugMessageCallbackKHR;
 *    with the OES ones only: the OES names; without an extension: the
 *    entries NULL and counted optional, the load still true;
 *  - a driver without a 3.1 core entry (glGetStringi): the load false;
 *    without a 3.2 core entry on a 3.2 context: false.
 *
 * Prints `rhi_gl_loader_es_test: ok` and exits 0, or names each failure and
 * exits 1. */
#include "gl/gl_loader.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int s_fail;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            s_fail++;                                                                              \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
        }                                                                                          \
    } while (0)

enum { MAX_ASKED = 512, TOKEN_BASE = 0x10000 };

static char s_asked[MAX_ASKED][64];
static unsigned s_askedCount;
static int s_major, s_minor;
static const char *s_refuse;      /* a name the driver does not give */
static const char *const *s_exts; /* the extension list */

static void APIENTRY fakeGetIntegerv(GLenum pname, GLint *v)
{
    *v = pname == GL_MAJOR_VERSION ? s_major : pname == GL_MINOR_VERSION ? s_minor : 0;
}

static SDL_FunctionPointer resolve(const char *name)
{
    SDL_FunctionPointer f = NULL;
    if (s_refuse && strcmp(name, s_refuse) == 0) {
        return NULL;
    }
    if (strcmp(name, "glGetIntegerv") == 0) {
        PFNGLGETINTEGERVPROC g = fakeGetIntegerv;
        memcpy(&f, &g, sizeof f);
        return f;
    }
    if (s_askedCount >= MAX_ASKED) {
        return NULL;
    }
    snprintf(s_asked[s_askedCount], sizeof s_asked[0], "%s", name);
    /* a token, never called: its number names the request */
    const uintptr_t token = TOKEN_BASE + s_askedCount++;
    void *p = (void *)token;
    memcpy(&f, &p, sizeof f);
    return f;
}

static bool hasExt(const char *name)
{
    for (const char *const *e = s_exts; e && *e; e++) {
        if (strcmp(*e, name) == 0) {
            return true;
        }
    }
    return false;
}

/* the name the member's token was given for, NULL for none (or not a token) */
static const char *fetchedAs(const void *member, size_t size)
{
    void *p = NULL;
    memcpy(&p, member, size < sizeof p ? size : sizeof p);
    const uintptr_t t = (uintptr_t)p;
    if (t < TOKEN_BASE || t >= TOKEN_BASE + s_askedCount) {
        return NULL;
    }
    return s_asked[t - TOKEN_BASE];
}

#define AS(member) fetchedAs(&rhi_gl_funcs.member, sizeof rhi_gl_funcs.member)

static bool asked(const char *name)
{
    for (unsigned i = 0; i < s_askedCount; i++) {
        if (strcmp(s_asked[i], name) == 0) {
            return true;
        }
    }
    return false;
}

static bool load(int major, int minor, const char *const *exts, const char *refuse,
                 unsigned *optional, unsigned *absent)
{
    s_askedCount = 0;
    s_major = major;
    s_minor = minor;
    s_exts = exts;
    s_refuse = refuse;
    int ma = 0, mi = 0;
    const bool ok = gl_loader_load_es(hasExt, &ma, &mi, optional, absent);
    CHECK(ma == major && mi == minor, "version read %d.%d, want %d.%d", ma, mi, major, minor);
    return ok;
}

#define NAMED(member, want)                                                                        \
    CHECK(AS(member) && strcmp(AS(member), want) == 0, "gl" #member ": fetched as %s, want %s",    \
          AS(member) ? AS(member) : "(none)", want)
#define NONE(member)                                                                               \
    CHECK(rhi_gl_funcs.member == NULL, "gl" #member " set (%s)", AS(member) ? AS(member) : "?")

int main(void)
{
    gl_loader_set_resolver(resolve);
    static const char *const ext32[] = {"GL_EXT_clip_control",
                                        "GL_EXT_buffer_storage",
                                        "GL_EXT_texture_view",
                                        "GL_EXT_disjoint_timer_query",
                                        "GL_OES_viewport_array",
                                        "GL_KHR_parallel_shader_compile",
                                        "GL_KHR_robustness",
                                        "GL_QCOM_shader_framebuffer_fetch_noncoherent",
                                        NULL};
    unsigned optional = 99, absent = 0;
    CHECK(load(3, 2, ext32, NULL, &optional, &absent), "3.2: the load failed");
    CHECK(optional == 0, "3.2: %u optional entries missing", optional);
    CHECK(absent > 20, "3.2: %u entries not loaded", absent);
    NAMED(GetString, "glGetString");
    NAMED(CopyImageSubData, "glCopyImageSubData");
    NAMED(Enablei, "glEnablei");
    NAMED(DrawElementsBaseVertex, "glDrawElementsBaseVertex");
    NAMED(DebugMessageCallback, "glDebugMessageCallback");
    NAMED(ClipControl, "glClipControlEXT");
    NAMED(BufferStorage, "glBufferStorageEXT");
    NAMED(TextureView, "glTextureViewEXT");
    NAMED(QueryCounter, "glQueryCounterEXT");
    NAMED(GetQueryObjectui64v, "glGetQueryObjectui64vEXT");
    NAMED(ViewportIndexedf, "glViewportIndexedfOES");
    NAMED(MaxShaderCompilerThreadsKHR, "glMaxShaderCompilerThreadsKHR");
    NAMED(GetGraphicsResetStatus, "glGetGraphicsResetStatusKHR");
    NAMED(FramebufferFetchBarrierQCOM, "glFramebufferFetchBarrierQCOM");
    NAMED(GetQueryObjectuiv, "glGetQueryObjectuiv");
    /* the replacements' (gl_es_fall.c): the buffers' copies sent, the
       vertex textures' bases */
    NAMED(BufferSubData, "glBufferSubData");
    NAMED(ProgramUniform1ui, "glProgramUniform1ui");
    /* the read copy's unbind of its storage point (gl_es_readcopy.c) */
    NAMED(BindBufferBase, "glBindBufferBase");
    NONE(ProvokingVertex);
    NONE(DrawBuffer);
    NONE(GetTexImage);
    NONE(BindBuffersRange);
    NONE(TextureBarrier);
    NONE(MinSampleShading);
    NONE(DrawElementsInstancedBaseVertexBaseInstance);
    CHECK(!asked("glProvokingVertex") && !asked("glDrawBuffer") && !asked("glGetTexImage") &&
              !asked("glViewportIndexedf") && !asked("glMaxShaderCompilerThreadsKHRKHR") &&
              !asked("glFramebufferFetchBarrierQCOMQCOM"),
          "a GLES_N name or a doubled suffix asked of the driver");

    /* 3.1, the EXT and KHR extensions */
    static const char *const ext31[] = {"GL_EXT_copy_image",
                                        "GL_EXT_draw_buffers_indexed",
                                        "GL_EXT_draw_elements_base_vertex",
                                        "GL_KHR_debug",
                                        "GL_EXT_clip_control",
                                        "GL_EXT_buffer_storage",
                                        NULL};
    CHECK(load(3, 1, ext31, NULL, &optional, &absent), "3.1 EXT: the load failed");
    NAMED(CopyImageSubData, "glCopyImageSubDataEXT");
    NAMED(Enablei, "glEnableiEXT");
    NAMED(ColorMaski, "glColorMaskiEXT");
    NAMED(DrawElementsBaseVertex, "glDrawElementsBaseVertexEXT");
    NAMED(DebugMessageCallback, "glDebugMessageCallbackKHR");
    NAMED(PushDebugGroup, "glPushDebugGroupKHR");
    NONE(TextureView);
    NONE(QueryCounter);
    NONE(ViewportIndexedf);
    NONE(FramebufferFetchBarrierQCOM);
    CHECK(optional >= 4, "3.1 EXT: %u optional entries missing (views, timer, viewport...)",
          optional);
    CHECK(!asked("glCopyImageSubData"), "3.1: the 3.2 core name asked");

    /* 3.1, the OES ones only */
    static const char *const oes31[] = {"GL_OES_copy_image", "GL_OES_draw_buffers_indexed",
                                        "GL_OES_draw_elements_base_vertex", "GL_OES_texture_view",
                                        NULL};
    CHECK(load(3, 1, oes31, NULL, &optional, &absent), "3.1 OES: the load failed");
    NAMED(CopyImageSubData, "glCopyImageSubDataOES");
    NAMED(BlendFuncSeparatei, "glBlendFuncSeparateiOES");
    NAMED(DrawElementsInstancedBaseVertex, "glDrawElementsInstancedBaseVertexOES");
    NAMED(TextureView, "glTextureViewOES");
    NONE(DebugMessageCallback);
    NONE(ClipControl);

    /* 3.1 without any: every 3.2 entry NULL, still loaded */
    static const char *const none[] = {NULL};
    CHECK(load(3, 1, none, NULL, &optional, &absent), "3.1 bare: the load failed");
    NONE(CopyImageSubData);
    NONE(Enablei);
    CHECK(optional > 15, "3.1 bare: %u optional", optional);

    /* a missing core entry fails the load */
    CHECK(!load(3, 1, ext31, "glGetStringi", &optional, &absent), "no glGetStringi: loaded");
    CHECK(!load(3, 2, ext32, "glCopyImageSubData", &optional, &absent),
          "3.2 without glCopyImageSubData: loaded");

    gl_loader_set_resolver(NULL);
    gl_loader_clear();
    if (s_fail) {
        printf("rhi_gl_loader_es_test: %d failure(s)\n", s_fail);
        return 1;
    }
    printf("rhi_gl_loader_es_test: ok (%u entry points listed)\n", gl_loader_count());
    return 0;
}
