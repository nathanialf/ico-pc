/* gl_device.c: the context, the entry points, the version and extension
 * checks, the debug output, the device defaults, limits, the frame model
 * (fences, deferred deletes, bind group arenas, timestamps) and
 * rhi_init/rhi_shutdown of the OpenGL backend (gl_internal.h). */
#include "gl_internal.h"
#include "rhi_gl.h"
#include "../rhi_backend.h"
#include "../rhi_bind_cache.h"
#include "../rhi_device_table.h"
#include "../rhi_patience.h"
#include "../rhi_start_note.h"
#include "gl_sync_wait.h"
#include "gl_cache_note.h"
#include "gl_es_needs.h"
#include <stdlib.h>
#include <string.h>
#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

GlState g_gl;

/* GL_GPU_DISJOINT_EXT (EXT_disjoint_timer_query; SDL's desktop header has
 * no ES enums) */
#define GL_ES_GPU_DISJOINT 0x8FBBu

/* OpenGL ES (the file's end) */
static bool gl_fake_no_ext(const char *name);
static void gl_note_offer_es(const char *version);
static bool gl_create_context_es(SDL_Window *target, bool onWindow, bool debug);
static bool gl_check_version_es(void);
static bool gl_es_has(GlEsItem item);
static void gl_fill_limits_es(RhiLimits *o);
static void gl_es_vertex_stores(RhiLimits *o);
static void gl_es_text_exts_note(void);
static void gl_stencil_view_limit(RhiLimits *o);
static void gl_fake_vendor(RhiLimits *o);
static bool gl_fake_vendor_on(void);
static void gl_fakes_said(void);

/* kept across rhi_shutdown (rhi_gl.h) */
static bool s_fakeNoDual;
static uint32_t s_debugErrors;
static bool s_debugActive;

void rhi_gl_fake_no_dual(bool on)
{
    s_fakeNoDual = on;
}

uint32_t rhi_gl_debug_error_count(void)
{
    return g_gl.initialised ? g_gl.debugErrors : s_debugErrors;
}

bool rhi_gl_debug_active(void)
{
    return s_debugActive;
}

/* the tests' last-vertex convention on desktop OpenGL (the fakes' list below) */
#define GL_FAKE_PROVOKING_LAST_ENV "ICO_GL_FAKE_PROVOKING_LAST"

static bool gl_env_on(const char *name)
{
    const char *v = getenv(name);
    return v && v[0] && v[0] != '0';
}

static void gl_es_tile_exts_note(void); /* the file's end */
static void gl_stencil_mode_limit(RhiLimits *o, const char *noView);
static void gl_vertex_blocks_switch(GLint *vs);
static void gl_es_prepass_limit(RhiLimits *o);
static void gl_es_local_read_limit(RhiLimits *o);

/* ------------------------------------------------------------- queries */
bool gl_has_extension(const char *name)
{
    if (!glf.GetIntegerv || !glf.GetStringi || !name) {
        return false;
    }
    if (gl_fake_no_ext(name)) {
        return false; /* ICO_GL_FAKE_NO_EXT (logged at the start) */
    }
    GLint n = 0;
    glf.GetIntegerv(GL_NUM_EXTENSIONS, &n);
    for (GLint i = 0; i < n; i++) {
        const char *e = (const char *)glf.GetStringi(GL_EXTENSIONS, (GLuint)i);
        if (e && strcmp(e, name) == 0) {
            return true;
        }
    }
    return false;
}

bool gl_check(const char *what)
{
    static uint32_t s_errors;
    if (!glf.GetError) {
        return true;
    }
    bool ok = true;
    for (int i = 0; i < 16; i++) {
        const GLenum e = glf.GetError();
        if (e == GL_NO_ERROR) {
            break;
        }
        ok = false;
        if (gl_log_rate(&s_errors)) {
            GL_LOG("%s: GL error 0x%04x (%u so far)", what ? what : "?", (unsigned)e, s_errors);
        }
    }
    return ok;
}

static GLint gl_int(GLenum pname)
{
    GLint v = 0;
    glf.GetIntegerv(pname, &v);
    return v;
}

static const char *gl_str(GLenum pname)
{
    const char *s = (const char *)glf.GetString(pname);
    return s ? s : "?";
}

static bool gl_version_at_least(int major, int minor)
{
    return g_gl.major > major || (g_gl.major == major && g_gl.minor >= minor);
}

/* --------------------------------------------------------- debug output
 * KHR_debug (core in 4.3) with RhiDeviceDesc.debugLayers: a synchronous
 * callback that counts the driver's errors (rhi_gl_debug_error_count) and
 * prints the first 8 of them and every 100th after, and likewise the other
 * messages of low severity or above (performance, portability, deprecated);
 * notifications are switched off. */
static const char *gl_debug_type_name(GLenum type)
{
    switch (type) {
    case GL_DEBUG_TYPE_ERROR:
        return "error";
    case GL_DEBUG_TYPE_UNDEFINED_BEHAVIOR:
        return "undefined behaviour";
    case GL_DEBUG_TYPE_DEPRECATED_BEHAVIOR:
        return "deprecated";
    case GL_DEBUG_TYPE_PORTABILITY:
        return "portability";
    case GL_DEBUG_TYPE_PERFORMANCE:
        return "performance";
    default:
        return "other";
    }
}

static void APIENTRY gl_debug_message(GLenum source, GLenum type, GLuint id, GLenum severity,
                                      GLsizei length, const GLchar *message, const void *user)
{
    (void)source;
    (void)length;
    (void)user;
    if (severity == GL_DEBUG_SEVERITY_NOTIFICATION || type == GL_DEBUG_TYPE_PUSH_GROUP ||
        type == GL_DEBUG_TYPE_POP_GROUP || type == GL_DEBUG_TYPE_MARKER) {
        return;
    }
    const bool error = type == GL_DEBUG_TYPE_ERROR || type == GL_DEBUG_TYPE_UNDEFINED_BEHAVIOR;
    static uint32_t s_shownErrors, s_shownOther;
    if (error) {
        g_gl.debugErrors++;
        if (gl_log_rate(&s_shownErrors)) {
            GL_LOG("debug: %s #%u (id 0x%x): %s", gl_debug_type_name(type), g_gl.debugErrors,
                   (unsigned)id, message ? message : "");
        }
    } else {
        g_gl.debugOther++;
        if (gl_log_rate(&s_shownOther)) {
            GL_LOG("debug: %s (id 0x%x): %s", gl_debug_type_name(type), (unsigned)id,
                   message ? message : "");
        }
    }
}

/* ICO_GL_DEBUG=0/1 overrides the caller's debugLayers (and a Debug build's
 * default, ICO_RHI_DEBUG_DEFAULT) */
static bool gl_debug_wanted(const RhiDeviceDesc *desc)
{
    const char *env = getenv("ICO_GL_DEBUG");
    if (env && env[0]) {
        return env[0] != '0';
    }
#ifdef ICO_RHI_DEBUG_DEFAULT
    return true;
#else
    return desc && desc->debugLayers;
#endif
}

static void gl_debug_setup(void)
{
    glf.Enable(GL_DEBUG_OUTPUT);
    glf.Enable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
    glf.DebugMessageCallback(gl_debug_message, NULL);
    glf.DebugMessageControl(GL_DONT_CARE, GL_DONT_CARE, GL_DEBUG_SEVERITY_NOTIFICATION, 0, NULL,
                            GL_FALSE);
    glf.GetIntegerv(GL_MAX_DEBUG_GROUP_STACK_DEPTH, &g_gl.maxLabelDepth);
    g_gl.debug = true;
}

/* ------------------------------------------------------------- context
 * The context's attributes before SDL_GL_CreateContext: core 4.<minor>
 * (4.3 first; a driver gives its newest compatible version), the debug flag
 * with debugLayers.  Where the backend owns the window (headless) also its
 * pixel format, before the window is made: double-buffered, no depth or
 * stencil (the backend draws into textures), no sRGB. */
static void gl_context_attributes(bool debug, int minor)
{
    const bool es = gl_profile_es(); /* OpenGL ES 3.<minor> (gl_create_context) */
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, es ? 3 : 4);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, minor);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,
                        es ? SDL_GL_CONTEXT_PROFILE_ES : SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, debug ? SDL_GL_CONTEXT_DEBUG_FLAG : 0);
}

static bool gl_make_own_window(void)
{
    if (!(SDL_WasInit(SDL_INIT_VIDEO) & SDL_INIT_VIDEO)) {
        /* no display needed: SDL's offscreen driver makes its contexts
         * through EGL without one (SDL_VIDEO_DRIVER in the environment
         * still picks another) */
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
        if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
            GL_LOG("headless: SDL's video did not start (%s); no OpenGL context", SDL_GetError());
            return false;
        }
        g_gl.ownVideo = true;
    }
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 0);
    SDL_GL_SetAttribute(SDL_GL_FRAMEBUFFER_SRGB_CAPABLE, 0);
    g_gl.ownWindow = SDL_CreateWindow("ico rhi_gl", 1, 1, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    if (!g_gl.ownWindow) {
        GL_LOG("headless: no hidden window for the context on SDL's %s driver (%s)",
               SDL_GetCurrentVideoDriver() ? SDL_GetCurrentVideoDriver() : "?", SDL_GetError());
        return false;
    }
    return true;
}

/* "4.0" of a GL_VERSION string ("4.0.0 - Build 10.18.10.5161", "4.2
 * (Core Profile) Mesa 25.0.7"): its leading major.minor, "?" when it has
 * none */
static void gl_short_version(const char *version, char *out, size_t cap)
{
    const char *p = version ? version : "";
    size_t n = 0;
    while (p[n] >= '0' && p[n] <= '9') {
        n++;
    }
    if (n > 0 && p[n] == '.' && p[n + 1] >= '0' && p[n + 1] <= '9') {
        n += 2;
        while (p[n] >= '0' && p[n] <= '9') {
            n++;
        }
        snprintf(out, cap, "%.*s", (int)n, p);
    } else {
        snprintf(out, cap, "?");
    }
}

/* the failed-start box's line for OpenGL (rhi_start_note.h): the version
 * the driver offers against the game's need */
static void gl_note_offer(const char *version)
{
    if (gl_profile_es()) {
        gl_note_offer_es(version);
        return;
    }
    if (!version) {
        rhi_start_note("opengl", "the graphics driver gave no OpenGL; the game needs OpenGL 4.3, "
                                 "or OpenGL 4.2 with some additions the log names");
        return;
    }
    char v[32];
    gl_short_version(version, v, sizeof v);
    rhi_start_note("opengl",
                   "the graphics driver offers OpenGL %s; the game needs OpenGL 4.3, or OpenGL 4.2 "
                   "with some additions the log names",
                   v);
}

/* Neither core context: a context of the driver's own choosing (SDL's
 * default attributes: 2.1, no profile asked for, which a driver answers
 * with its newest compatible version), made only to read and log what the
 * driver offers, then destroyed; the start still fails */
static void gl_probe_driver(SDL_Window *target)
{
    /* on OpenGL ES: an ES 2.0 request, which an ES driver answers with its
     * newest compatible version */
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, gl_profile_es() ? 0 : 1);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,
                        gl_profile_es() ? SDL_GL_CONTEXT_PROFILE_ES : 0);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, 0);
    SDL_GLContext c = SDL_GL_CreateContext(target);
    if (!c) {
        GL_LOG_DIRECT("no OpenGL context of any version on this driver (%s)", SDL_GetError());
        gl_note_offer(NULL);
        return;
    }
    PFNGLGETSTRINGPROC getString = NULL;
    if (SDL_GL_MakeCurrent(target, c)) {
        SDL_FunctionPointer fp = SDL_GL_GetProcAddress("glGetString");
        memcpy(&getString, &fp, sizeof getString);
    }
    const char *version = getString ? (const char *)getString(GL_VERSION) : NULL;
    const char *vendor = getString ? (const char *)getString(GL_VENDOR) : NULL;
    const char *renderer = getString ? (const char *)getString(GL_RENDERER) : NULL;
    if (gl_profile_es()) {
        GL_LOG_DIRECT("the driver's OpenGL ES (a context of its own choosing, made only to read "
                      "this): version \"%s\", vendor \"%s\", renderer \"%s\"; the game needs "
                      "OpenGL ES 3.2, or 3.1 with the extensions docs/port/BACKENDS.md lists",
                      version ? version : "?", vendor ? vendor : "?", renderer ? renderer : "?");
    } else {
        GL_LOG_DIRECT(
            "the driver's OpenGL (a context of its own choosing, made only to read "
            "this): version \"%s\", vendor \"%s\", renderer \"%s\"; the game needs "
            "OpenGL 4.3 core, or 4.2 core with the extensions docs/port/BACKENDS.md lists",
            version ? version : "?", vendor ? vendor : "?", renderer ? renderer : "?");
    }
    gl_note_offer(version);
    SDL_GL_MakeCurrent(target, NULL);
    SDL_GL_DestroyContext(c);
}

static bool gl_create_context(const RhiDeviceDesc *desc, bool debug)
{
    SDL_Window *w = desc ? (SDL_Window *)desc->sdlWindow : NULL;
    if (w) {
        if (!(SDL_GetWindowFlags(w) & SDL_WINDOW_OPENGL)) {
            GL_LOG("the window was made without SDL_WINDOW_OPENGL; no OpenGL context on it");
            return false;
        }
        g_gl.window = w;
    } else if (!gl_make_own_window()) {
        return false;
    }
    SDL_Window *target = w ? w : g_gl.ownWindow;
    if (gl_profile_es()) {
        return gl_create_context_es(target, w != NULL, debug);
    }
    gl_context_attributes(debug, 3);
    if (w) {
        /* the driver's context start: a hang here leaves the line */
        GL_LOG_DIRECT("creating the OpenGL 4.3 core context on the window");
    }
    g_gl.context = SDL_GL_CreateContext(target);
    if (!g_gl.context) {
        /* a 4.2 driver (Mesa's crocus on Ivy Bridge): its core context,
         * taken when every 4.3 feature the backend uses is an extension
         * there (gl_check_version) */
        GL_LOG_DIRECT("no OpenGL 4.3 core context (%s); asking for an OpenGL 4.2 core context",
                      SDL_GetError());
        g_gl.refused43 = true;
        gl_context_attributes(debug, 2);
        g_gl.context = SDL_GL_CreateContext(target);
        if (!g_gl.context) {
            GL_LOG_DIRECT("no OpenGL 4.2 core context either (%s)", SDL_GetError());
            gl_probe_driver(target);
            return false;
        }
    }
    if (!SDL_GL_MakeCurrent(target, g_gl.context)) {
        GL_LOG_DIRECT("the OpenGL context is not current (%s)", SDL_GetError());
        return false;
    }
    return true;
}

/* ------------------------------------------------------------- limits */
/* The sample counts (2, 4, 8) one internal format takes as a multisampled
 * texture, as RhiLimits.msaaCounts bits. */
static uint32_t gl_format_samples(GLenum internal)
{
    GLint n = 0;
    glf.GetInternalformativ(GL_TEXTURE_2D_MULTISAMPLE, internal, GL_NUM_SAMPLE_COUNTS, 1, &n);
    if (n <= 0) {
        return 0;
    }
    GLint counts[32];
    memset(counts, 0, sizeof(counts));
    if (n > 32) {
        n = 32;
    }
    glf.GetInternalformativ(GL_TEXTURE_2D_MULTISAMPLE, internal, GL_SAMPLES, n, counts);
    uint32_t bits = 0;
    for (GLint i = 0; i < n; i++) {
        if (counts[i] == 2 || counts[i] == 4 || counts[i] == 8) {
            bits |= (uint32_t)counts[i];
        }
    }
    return bits;
}

/* every multisampled target the renderer makes: RGBA8, RGBA8UI (held to
 * GL_MAX_INTEGER_SAMPLES as well) and the D32F_S8 depth-stencil, each with
 * GL_MAX_SAMPLES; 1 always */
static uint32_t gl_msaa_counts(void)
{
    if (gl_env_on("ICO_GL_FAKE_NO_MSAA")) {
        return 1u;
    }
    uint32_t bits = gl_format_samples(GL_RGBA8) & gl_format_samples(GL_RGBA8UI) &
                    gl_format_samples(GL_DEPTH32F_STENCIL8);
    const GLint maxSamples = gl_int(GL_MAX_SAMPLES);
    const GLint maxInt = gl_int(GL_MAX_INTEGER_SAMPLES);
    const GLint maxDepth = gl_int(GL_MAX_DEPTH_TEXTURE_SAMPLES);
    const GLint maxColor = gl_int(GL_MAX_COLOR_TEXTURE_SAMPLES);
    for (uint32_t c = 2; c <= 8; c <<= 1) {
        if ((GLint)c > maxSamples || (GLint)c > maxInt || (GLint)c > maxDepth ||
            (GLint)c > maxColor) {
            bits &= ~c;
        }
    }
    return bits | 1u;
}

static uint32_t gl_vendor_id(const char *vendor, const char *renderer)
{
    char v[160];
    snprintf(v, sizeof(v), "%s %s", vendor ? vendor : "", renderer ? renderer : "");
    for (char *p = v; *p; p++) {
        if (*p >= 'A' && *p <= 'Z') {
            *p = (char)(*p - 'A' + 'a');
        }
    }
    if (strstr(v, "nvidia")) {
        return 0x10DEu;
    }
    if (strstr(v, "amd") || strstr(v, "ati technologies") || strstr(v, "advanced micro") ||
        strstr(v, "radeon")) {
        return 0x1002u;
    }
    if (strstr(v, "intel")) {
        return 0x8086u;
    }
    /* the phone GPUs' PCI vendor ids (an OpenGL ES driver's strings) */
    if (strstr(v, "qualcomm") || strstr(v, "adreno")) {
        return 0x5143u;
    }
    if (strstr(v, "arm") || strstr(v, "mali")) {
        return 0x13B5u;
    }
    if (strstr(v, "imagination") || strstr(v, "powervr")) {
        return 0x1010u;
    }
    return 0u;
}

/* the device table's start-up lines (../rhi_device_table.h,
   docs/port/DEVICE_TABLE.md): no row is keyed on OpenGL, so the header
   names the rows a GL identity matches (vendor-unknown on a driver whose
   vendor the strings do not name), with no fakes (the tests' are Vulkan's);
   the summary's clause noted */
static void gl_device_table_line(const char *line, void *user)
{
    (void)user;
    GL_LOG_DIRECT("%s", line);
}

static void gl_device_table(void)
{
    RhiDeviceId id;
    memset(&id, 0, sizeof id);
    id.backend = gl_profile_es() ? RHI_DT_OPENGL_ES : RHI_DT_OPENGL;
    id.os = RHI_DT_OS_BUILD;
    id.vendorId = g_gl.limits.vendorId;
    id.deviceName = g_gl.adapterName[0] ? g_gl.adapterName : NULL;
    id.driverText = g_gl.limits.driverText;
    const RhiDeviceChoices *c = rhi_device_table_start(&id, NULL, gl_device_table_line, NULL);
    /* RhiLimits.tiler from the table (vk_device.c's way): OpenGL ES on a
       tile-based vendor's GPU, never desktop OpenGL (its rows are Vulkan's
       and OpenGL ES's) */
    g_gl.limits.tiler = c != NULL && c->value[RHI_DC_TILER] != 0;
    if (gl_profile_es()) {
        GL_LOG_DIRECT("OpenGL ES device: vendor id 0x%04x%s; %s", (unsigned)g_gl.limits.vendorId,
                      gl_fake_vendor_on() ? " (ICO_GL_FAKE_VENDOR_ID, tests)" : "",
                      g_gl.limits.tiler
                          ? "a tile-based GPU: the tiler rows and the tile-based profile class "
                            "apply (the device table's tile-vendors row)"
                          : "not a tile-based vendor: the device table's OpenGL profile column "
                            "applies");
    }
}

static void gl_fill_limits(void)
{
    RhiLimits *o = &g_gl.limits;
    memset(o, 0, sizeof(*o));
    g_gl.uboAlign = gl_int(GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT);
    g_gl.ssboAlign = gl_int(GL_SHADER_STORAGE_BUFFER_OFFSET_ALIGNMENT);
    g_gl.maxUniformBlockSize = gl_int(GL_MAX_UNIFORM_BLOCK_SIZE);
    g_gl.maxImageUnits = gl_int(GL_MAX_IMAGE_UNITS);
    uint32_t align = g_gl.uboAlign > 16 ? (uint32_t)g_gl.uboAlign : 16u;
    o->uniformAlign = align;
    const GLint maxTex = gl_int(GL_MAX_TEXTURE_SIZE);
    o->maxTextureSize = maxTex > 0 ? (uint32_t)maxTex : 0u;
    /* a target's side: the texture, renderbuffer, framebuffer and
     * viewport limits, the smallest */
    GLint rt = maxTex;
    const GLint lims[3] = {gl_int(GL_MAX_RENDERBUFFER_SIZE), gl_int(GL_MAX_FRAMEBUFFER_WIDTH),
                           gl_int(GL_MAX_FRAMEBUFFER_HEIGHT)};
    for (int i = 0; i < 3; i++) {
        if (lims[i] > 0 && lims[i] < rt) {
            rt = lims[i];
        }
    }
    GLint vp[2] = {0, 0};
    glf.GetIntegerv(GL_MAX_VIEWPORT_DIMS, vp);
    for (int i = 0; i < 2; i++) {
        if (vp[i] > 0 && vp[i] < rt) {
            rt = vp[i];
        }
    }
    o->maxRenderTargetSize = rt > 0 ? (uint32_t)rt : 0u;
    /* on OpenGL ES only with GL_EXT_blend_func_extended (the query is its
       enum: without it an error) */
    o->dualSourceBlend = (!gl_profile_es() || gl_es_has(GL_ES_DUAL_SOURCE)) &&
                         gl_int(GL_MAX_DUAL_SOURCE_DRAW_BUFFERS) >= 1 && !s_fakeNoDual &&
                         !gl_env_on("ICO_GL_FAKE_NO_DUAL");
    o->depth32Attachment = true;
    o->stencilWrap = true; /* GL_INCR_WRAP / GL_DECR_WRAP: core since 1.4 */
    o->depthReadback = true;
    o->depthStencilFormatName = "D32S8"; /* GL_DEPTH32F_STENCIL8, required of every 3.0 driver */
    o->depthSampled = true;
    o->copyRowPitchAlign = 16;
    o->copyOffsetAlign = 4;
    o->textureMips = true;
    o->maxAnisotropy = 1.0f;
    if (g_gl.hasAnisotropy) {
        GLfloat a = 1.0f;
        glf.GetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY, &a);
        o->maxAnisotropy = a > 1.0f ? a : 1.0f;
    }
    /* four uniform ranges a pipeline's layouts bind at a bind-time offset
     * (glBindBufferRange at each draw that changes one) */
    o->maxDynamicUniforms = 4;
    GLint64 ssbo = 0;
    glf.GetInteger64v(GL_MAX_SHADER_STORAGE_BLOCK_SIZE, &ssbo);
    o->maxStorageRange = ssbo > 0 ? (uint64_t)ssbo : 0u;
    o->bcTextures = g_gl.hasS3tc && g_gl.hasBptc;
    o->tiler = false;
    o->singleThreadCommands =
        true; /* rhi.h: each rhi_cmd_* runs at once on the context this thread has current */
    o->msaaCounts = gl_msaa_counts();
    o->sampleRateShading = true; /* glMinSampleShading, core since 4.0 */
    /* the destination read through a storage image in rasterization order:
     * ARB_fragment_shader_interlock, and the image unit the translated
     * shaders name (u, tools/spirv_to_glsl.py takes the SPIR-V's 48 off)
     * within GL_MAX_IMAGE_UNITS (8 at least on 4.3) */
    o->fragmentInterlock = g_gl.hasInterlock && g_gl.maxImageUnits > (GLint)GL_UNIT_IMAGE_BASE &&
                           !gl_env_on("ICO_GL_FAKE_NO_DST");
    o->rov = false;
    o->depthSampledReadOnly = false; /* rhi.h: the caller samples a copy */
    o->loadOpNone = false;           /* rhi.h: not wired */
    o->stencilAttachRo = false;      /* rhi.h: not wired */
    o->rasterOrderAttachment = false;
    o->rasterOrderOff = NULL;
    /* no vertex stores on desktop OpenGL this release (rhi.h
     * RhiLimits.vertexStores): the bracket is a no-op there, the record
     * drawn into render targets; OpenGL ES's set by gl_es_vertex_stores */
    o->vertexStores = false;
    /* no compute dispatches either (rhi.h RhiLimits.computeStores) */
    o->computeStores = false;
    o->computeStoresOff = "OpenGL: not in this release";
    o->moltenvk = false;
    o->localRead = false;
    o->vendorId = gl_vendor_id(gl_str(GL_VENDOR), gl_str(GL_RENDERER));
    gl_fake_vendor(o);
    /* depth and blend state are plain GL state, set at any draw */
    o->dynamicDepth = true;
    o->dynamicBlend = true;
    o->uintView = true; /* glTextureView, core in 4.3 (ARB_texture_view on 4.2) */
    /* the stencil read: a texture view in the stencil-index mode
     * (GL_DEPTH_STENCIL_TEXTURE_MODE, core in 4.3, ARB_stencil_texturing on
     * a 4.2 context, which Mesa's crocus lacks: the seven draws there;
     * gl_resource.c), the value in red */
    o->stencilView = gl_version_at_least(4, 3) || gl_has_extension("GL_ARB_stencil_texturing");
    o->stencilViewChannel = 0;
    o->stencilGather = true; /* textureGather on the usampler2D view */
    o->vuFallbackPlain = NULL;
    o->compilerVersion = NULL;
    o->carefulPipelines = NULL;
    o->serialPipelines = NULL;
    GLint64 maxIndex = 0;
    glf.GetInteger64v(GL_MAX_ELEMENT_INDEX, &maxIndex);
    o->maxDrawIndexedIndexValue =
        (maxIndex <= 0 || maxIndex >= (GLint64)0xFFFFFFFF) ? 0xFFFFFFFFu : (uint32_t)maxIndex;
    o->fullDrawIndexUint32 = o->maxDrawIndexedIndexValue == 0xFFFFFFFFu;
    o->colorBytesPerPixel = 0; /* no stated bound: the VU vertex pre-pass stays on */
    o->driverText = g_gl.driverText;
    o->robustText = "off (OpenGL)";
    o->robustDefaultOff = false;
    /* the tests' ICO_GL_FAKE_PROVOKING_LAST=1 (desktop OpenGL alone): flat
       attributes from the last vertex as OpenGL ES takes them (gl_defaults),
       so rd_gles_ab compares the two profiles under one convention */
    o->provokingLast = !gl_profile_es() && gl_env_on(GL_FAKE_PROVOKING_LAST_ENV);
    if (gl_profile_es()) {
        gl_fill_limits_es(o);
        gl_es_vertex_stores(o);
        gl_es_prepass_limit(o);
        gl_es_local_read_limit(o);
    }
    gl_stencil_view_limit(o);
    gl_es_text_exts_note();
    gl_es_tile_exts_note();
}

/* --------------------------------------------------------- frame model */
GlCmdList *gl_get_cmd(RhiCommandList cl)
{
    GlFrame *f = gl_cur_frame();
    const uint32_t idx = cl.id & D3DP_INDEX_MASK;
    if (idx == 0 || idx > f->listCount || (cl.id >> D3DP_GEN_SHIFT) != gl_frame_tag()) {
        return NULL;
    }
    return &f->lists[idx - 1];
}

void gl_frame_fence(void)
{
    if (!g_gl.initialised) {
        return;
    }
    GlFrame *f = gl_cur_frame();
    GLsync s = glf.FenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    if (!s) {
        static uint32_t s_failed;
        if (gl_log_rate(&s_failed)) {
            GL_LOG("glFenceSync failed (%u so far): the frame slot waits with glFinish", s_failed);
        }
    }
    /* a later fence of the same frame covers the earlier one; a failed one
       leaves the slot to glFinish at its recycle, until a later submit's
       fence covers it */
    if (f->fence) {
        glf.DeleteSync(f->fence);
    }
    f->fence = s;
    f->needFinish = !s;
    glf.Flush(); /* the fence reaches the GPU without a wait's flush */
}

/* a wait this long gets a line when it comes back (gl_sync_wait.c says it waits) */
#define GL_FENCE_SLOW_NS 2000000000ull

/* a fence wait in progress: the fence, its name for the lines, the time it
 * is given */
typedef struct GlFenceWait {
    GLsync sync;
    const char *what;
    uint64_t limitNs;
    uint64_t holdUntilNs; /* the tests' slow driver (gl_warm.c): not signalled before */
} GlFenceWait;

/* gl_sync_wait.h's slice: one glClientWaitSync on the fence */
static GlswSlice gl_sync_slice(void *user, uint64_t timeoutNs)
{
    const GlFenceWait *w = user;
    const uint64_t now = w->holdUntilNs ? gl_now_ns() : 0u;
    if (w->holdUntilNs > now) {
        const uint64_t left = w->holdUntilNs - now;
        SDL_DelayNS(left < timeoutNs ? left : timeoutNs);
        return GLSW_SLICE_TIMEOUT;
    }
    const GLenum r = glf.ClientWaitSync(w->sync, GL_SYNC_FLUSH_COMMANDS_BIT, timeoutNs);
    return r == GL_TIMEOUT_EXPIRED ? GLSW_SLICE_TIMEOUT
           : r == GL_WAIT_FAILED   ? GLSW_SLICE_FAILED
                                   : GLSW_SLICE_SIGNALED;
}

/* the limit's clock */
static uint64_t gl_sync_now(void *user)
{
    (void)user;
#if defined(_WIN32)
    /* without the time the system slept, which the other systems' clock
       leaves out by itself: a sleep is no wait for the driver.  It moves in
       steps of up to 15.6 ms, so no wait is reported on it (gl_sync_fine) */
    ULONGLONG t = 0;
    if (QueryUnbiasedInterruptTime(&t)) {
        return (uint64_t)t * 100u;
    }
#endif
    return gl_now_ns();
}

/* the clock of RhiStats.fenceWaitNs, which the window holds against a
 * quarter of a refresh (window_present.c) */
static uint64_t gl_sync_fine(void *user)
{
    (void)user;
    return gl_now_ns();
}

static void gl_sync_pump(void *user, uint64_t heldNs)
{
    const GlFenceWait *w = user;
    if (g_gl.hasWaits && g_gl.waits.pump) {
        g_gl.waits.pump(g_gl.waits.ctx, w->what, heldNs);
    }
}

/* on a driver known to be slow and alive the wait's own limit, which may be
 * longer than the switch's watch, ends a dead fence: the watch leaves it to it.
 * On every other device a fence is no progress, and the watch counts on. */
static void gl_sync_moved(void *user)
{
    (void)user;
    if (g_gl.hasWaits && g_gl.waits.moved) {
        g_gl.waits.moved(g_gl.waits.ctx);
    }
}

static void gl_sync_slow(void *user, uint64_t heldNs)
{
    const GlFenceWait *w = user;
    char until[32] = "no limit";
    if (w->limitNs != 0) {
        snprintf(until, sizeof(until), "until %.0f s", (double)w->limitNs / 1e9);
    }
    GL_LOG_DIRECT("%s has not signalled after %.1f s; still waiting (%s; the game does not ask "
                  "the driver to report a reset of the device)",
                  w->what, (double)heldNs / 1e9, until);
}

/* the GPU hang limit for a fence: the window's compile limit (it is the
 * hang limit, and on OpenGL ES at least a minute, gl_switch_rule.h), else
 * ICO_GPU_HANG_LIMIT's seconds where set (port/platform/main_host.c sets it
 * for the game), else none (the tests and tools) */
static uint64_t gl_hang_limit_ns(void)
{
    if (g_gl.hasWaits && g_gl.waits.limitNs) {
        return g_gl.waits.limitNs;
    }
    const char *v = getenv("ICO_GPU_HANG_LIMIT");
    const double s = v && v[0] ? atof(v) : 0.0;
    return s > 0.0 ? (uint64_t)(s * 1e9) : 0u;
}

/* Waits for a fence; the time blocked counts (RhiStats.fenceWaitNs).  No
 * fence (its creation failed): glFinish.  The device counts as lost
 * (rhi_device_lost: the window's loss path, or the switch going back) past
 * the GPU hang limit, or the longer time a driver known to be slow and alive
 * is given (rhi_patience.h); the line says so, and no later wait blocks.
 * A reset the driver reports is not asked for: the context would have to be
 * made with GL_LOSE_CONTEXT_ON_RESET, under which a reset that the driver
 * recovers from ends the context.
 * In 50 ms slices with the window's pump between them where the window set
 * its hooks (the self-tests' readbacks inside a switch run on its thread),
 * else 1 s slices as before. */
static uint64_t gl_wait_sync(GLsync s, const char *what, uint64_t holdNs)
{
    uint64_t held = 0;
    if (g_gl.lost) {
        return 0;
    }
    if (!s) {
        const uint64_t t0 = gl_now_ns();
        glf.Finish();
        held = gl_now_ns() - t0;
        g_gl.fenceWaitNs += held;
        g_gl.fenceWaits++;
        return held;
    }
    GLenum r = holdNs ? GL_TIMEOUT_EXPIRED : glf.ClientWaitSync(s, GL_SYNC_FLUSH_COMMANDS_BIT, 0);
    if (r == GL_TIMEOUT_EXPIRED) {
        const uint64_t hang = gl_hang_limit_ns();
        const uint64_t limit = rhi_patience_ns(hang);
        GlFenceWait fw = {s, what, limit, holdNs ? gl_now_ns() + holdNs : 0u};
        const GlswOps ops = {.user = &fw,
                             .wait = gl_sync_slice,
                             .now = gl_sync_now,
                             .fine = gl_sync_fine,
                             .pump = gl_sync_pump,
                             .moved = gl_sync_moved,
                             .alive = rhi_patience_alive(hang),
                             .slow = gl_sync_slow,
                             .againNs = hang};
        uint64_t waited = 0;
        const GlswResult w = gl_sync_wait_limited(
            &ops, limit, g_gl.hasWaits && g_gl.waits.pump ? 50000000ull : 1000000000ull, &held,
            &waited, NULL);
        g_gl.fenceWaitNs += waited;
        g_gl.fenceWaits++;
        if (w == GLSW_LIMIT) {
            g_gl.lost = true;
            GL_LOG_DIRECT("%s has not signalled after %.1f s (the limit %.1f s; the GPU hang limit "
                          "%.1f s%s): the GPU or its driver stopped; the device counts as lost "
                          "from now on (replay %u, frame %u)",
                          what, (double)held / 1e9, (double)limit / 1e9, (double)hang / 1e9,
                          limit > hang ? ", stretched for a driver that was slow and alive" : "",
                          g_gl.tagReplay, g_gl.tagFrame);
            return held;
        }
        rhi_patience_note(held);
        if (held >= GL_FENCE_SLOW_NS) {
            GL_LOG_DIRECT("%s signalled after %.1f s: the driver was slow and went on (the limit "
                          "from here: %.0f s, 0 none)",
                          what, (double)held / 1e9, (double)rhi_patience_ns(hang) / 1e9);
        }
        r = w == GLSW_FAILED ? GL_WAIT_FAILED : GL_CONDITION_SATISFIED;
    }
    if (r == GL_WAIT_FAILED) {
        static uint32_t s_failed;
        if (gl_log_rate(&s_failed)) {
            GL_LOG("glClientWaitSync failed (%u so far); waiting with glFinish", s_failed);
        }
        glf.Finish();
    }
    return held;
}

uint64_t gl_wait_fence(GLsync s, const char *what, uint64_t holdNs)
{
    return gl_wait_sync(s, what, holdNs);
}

/* The slot just recycled (its fence waited for): its stamps into
 * g_gl.tsResult (GL_TIMESTAMP results are ns); rhi_read_timestamps hands
 * them back. */
static void gl_collect_busy(GlFrame *f);

/* ICO_GL_FAKE_CLOCK_STEP=<ms>,<n>[,<k>] (the tests): the time the driver gives
 * steps by ms (under 0 back) in the n-th slot read that has stamps, from its
 * k-th stamp in the order written (0, the first, when left out), and stays
 * there: a counter begun again, or one that jumps ahead */
static void fake_clock_step(const GlFrame *f)
{
    static uint32_t s_reads;
    const char *e = getenv("ICO_GL_FAKE_CLOCK_STEP");
    if (e == NULL || e[0] == '\0' || f->tsOrderCount == 0) {
        return;
    }
    char *at = NULL;
    const long long ns = strtoll(e, &at, 10) * 1000000ll;
    const unsigned long n = *at == ',' ? strtoul(at + 1, &at, 10) : 1ul;
    const unsigned long from = *at == ',' ? strtoul(at + 1, &at, 10) : 0ul;
    if (++s_reads < n) {
        return;
    }
    for (uint32_t k = s_reads == n ? (uint32_t)from : 0u; k < f->tsOrderCount; k++) {
        uint64_t *t = &g_gl.tsResult[f->tsOrder[k]];
        *t = *t != 0u ? (uint64_t)((int64_t)*t + ns) : 0u;
    }
}

/* the driver's current GL time in ns, 0 without one;
 * ICO_GL_FAKE_ISSUE_CLOCK=<ms> (the tests): that far off the stamps' clock */
static uint64_t gl_driver_time_ns(void)
{
    GLint64 now = 0;
    glf.GetInteger64v(GL_TIMESTAMP, &now);
    const char *e = getenv("ICO_GL_FAKE_ISSUE_CLOCK");
    now += e != NULL && e[0] != '\0' ? (GLint64)strtoll(e, NULL, 10) * 1000000 : 0;
    return now > 0 ? (uint64_t)now : 0u;
}

/* Whether the stamps' times and the issue times are of one clock, from the
 * slot itself: a stamp's time cannot be before the time read ahead of its
 * hand-over (the stamp before's issue time), nor after the time read now, when
 * every stamp has its result.  Mesa's virgl fails it: a stamp's time there is
 * the machine's that draws, GL_TIMESTAMP the guest's own clock
 * (virgl_screen.c get_timestamp = u_default_get_timestamp). */
static bool gl_issue_clock_fits(const GlFrame *f)
{
    const uint64_t now = gl_driver_time_ns();
    uint64_t ahead = 0;
    bool fits = now != 0u;
    for (uint32_t k = 0; fits && k < f->tsOrderCount; k++) {
        const uint32_t i = f->tsOrder[k];
        const uint64_t t = g_gl.tsResult[i];
        fits = f->tsIssued[i] != 0u && (t == 0u || (t >= ahead && t <= now));
        ahead = f->tsIssued[i];
    }
    static bool s_said;
    if (!fits && !s_said) {
        s_said = true;
        GL_LOG("GPU timestamps: this slot's stamps and the driver's current time (GL_TIMESTAMP) "
               "are not of one clock: no GPU busy time where that is so, the GPU times hold the "
               "GPU's waits for the CPU");
    }
    return fits;
}

static void gl_collect_timestamps_body(GlFrame *f)
{
    g_gl.tsCount = 0;
    memset(g_gl.tsResult, 0, sizeof(g_gl.tsResult));
    g_gl.tsBusyCount = 0;
    memset(g_gl.tsBusy, 0, sizeof(g_gl.tsBusy));
    if (!g_gl.timestamps) {
        memset(f->tsWritten, 0, sizeof(f->tsWritten));
        f->tsOrderCount = 0;
        f->tsNoIssue = 0;
        return;
    }
    for (uint32_t i = 0; i < RHI_MAX_TIMESTAMPS; i++) {
        if (!rhi_ts_has(f->tsWritten, i) || !f->tsQuery[i]) {
            continue;
        }
        GLuint avail = 0; /* the uiv form: OpenGL ES has no glGetQueryObjectiv */
        glf.GetQueryObjectuiv(f->tsQuery[i], GL_QUERY_RESULT_AVAILABLE, &avail);
        if (!avail) {
            continue;
        }
        GLuint64 t = 0;
        glf.GetQueryObjectui64v(f->tsQuery[i], GL_QUERY_RESULT, &t);
        if (t) {
            g_gl.tsResult[i] = t;
            g_gl.tsCount = i + 1;
        }
    }
    fake_clock_step(f);
    if (gl_profile_es() && gl_int(GL_ES_GPU_DISJOINT) != 0) {
        /* EXT_disjoint_timer_query: the GPU's clock jumped (a frequency
         * change, a power state) since the last read; the slot's stamps are
         * not comparable and read 0 */
        g_gl.tsCount = 0;
        memset(g_gl.tsResult, 0, sizeof(g_gl.tsResult));
    }
    if (f->tsNoIssue == 0 && f->tsOrderCount != 0 && gl_issue_clock_fits(f)) {
        gl_collect_busy(f);
    }
    memset(f->tsWritten, 0, sizeof(f->tsWritten));
    f->tsOrderCount = 0;
    f->tsNoIssue = 0;
}

/* The slot's busy clock (rhi.h rhi_read_timestamps_busy) from its stamps
 * and their issue times (every stamp written with
 * RHI_TIMESTAMP_ISSUE_TIME and the two of one clock, gl_issue_clock_fits, else no clock),
 * walked in the order written: it starts at the
 * first stamp's time and each stretch adds its span less the part before
 * its last command was handed over (the GPU waiting for the CPU), at least
 * 0 and at most the span.  A command list here executes while it is
 * recorded, so a slow walk leaves the GPU idle inside the timestamps' span;
 * a GL_TIME_ELAPSED query would not tell that apart: its timer starts and
 * stops when the earlier commands have completed (ARB_timer_query), the
 * same span.  A stamp without a result (or before the one ahead of it)
 * reads 0 and the walk goes on past it. */
static void gl_collect_busy(GlFrame *f)
{
    uint64_t clock = 0, prev = 0;
    bool started = false;
    for (uint32_t k = 0; k < f->tsOrderCount; k++) {
        const uint32_t i = f->tsOrder[k];
        const uint64_t t = g_gl.tsResult[i];
        if (!t || (started && t < prev)) {
            continue; /* no result, or out of order: skipped, as rd_perf.c does */
        }
        if (!started) {
            clock = t;
            started = true;
        } else {
            const uint64_t from = f->tsIssued[i] > prev ? f->tsIssued[i] : prev;
            clock += t > from ? t - from : 0u;
        }
        prev = t;
        g_gl.tsBusy[i] = clock;
        if (i + 1u > g_gl.tsBusyCount) {
            g_gl.tsBusyCount = i + 1u;
        }
    }
}

static void gl_recycle_frame(GlFrame *f)
{
    if (f->needFinish) {
        gl_wait_sync(NULL, "a frame", 0u); /* a submit without a fence: glFinish */
        f->needFinish = false;
    }
    if (f->fence) {
        gl_wait_sync(f->fence, "a frame's fence", 0u);
        glf.DeleteSync(f->fence);
        f->fence = NULL;
    }
    const uint64_t qt = gl_calls_begin();
    gl_collect_timestamps_body(f); /* the queries' results read: a query's time */
    gl_calls_end(GL_CALL_QUERY, qt);
    gl_destroy_garbage(f);
    memset(f->lists, 0, sizeof(f->lists));
    f->listCount = 0;
    f->groupCount = 0;
    f->entryCount = 0;
}

void rhi_wait_frame(void)
{
    if (!g_gl.initialised) {
        return;
    }
    g_gl.frameIndex++;
    gl_recycle_frame(gl_cur_frame());
    gl_draw_clock_frame(); /* OpenGL ES's draw clock (gl_cmd.c) */
}

uint32_t rhi_frame_slot(void)
{
    return (uint32_t)(g_gl.frameIndex % RHI_FRAMES_IN_FLIGHT);
}

bool rhi_commands_left(void)
{
    return true; /* no list limit a slot on this backend */
}

void rhi_wait_idle(void)
{
    if (!g_gl.initialised) {
        return;
    }
    g_gl.counts.waitIdles++;
    const uint64_t t0 = gl_now_ns();
    if (!g_gl.lost) {
        glf.Finish(); /* not on a device that stopped (gl_wait_sync): it may not return */
    }
    g_gl.fenceWaitNs += gl_now_ns() - t0;
    /* the other slots' deletes are safe now; the current frame's are not
     * (a bind group made this frame may still be bound) */
    for (uint32_t i = 0; i < RHI_FRAMES_IN_FLIGHT; i++) {
        if (&g_gl.frames[i] != gl_cur_frame()) {
            gl_destroy_garbage(&g_gl.frames[i]);
        }
    }
    gl_check("rhi_wait_idle");
}

void rhi_collect_garbage_now(void)
{
    rhi_wait_idle();
    if (g_gl.initialised) {
        gl_destroy_garbage(gl_cur_frame());
    }
}

/* ---------------------------------------------------------- timestamps
 * One query object per index and frame slot, made at its first use;
 * rhi_cmd_write_timestamp is glQueryCounter(GL_TIMESTAMP), read at the
 * slot's recycle once its fence has passed, like the other backends', so a
 * slot is never read while the GPU can still write it. */
static void gl_timestamps_init(void)
{
    g_gl.timestamps = false;
    g_gl.tsCount = 0;
    if (gl_env_on("ICO_GL_FAKE_NO_TIMESTAMPS")) {
        GL_LOG("GPU timestamps: off (ICO_GL_FAKE_NO_TIMESTAMPS)");
        return;
    }
    if (!g_gl.hasTimerQuery) {
        GL_LOG("GPU timestamps: off (no %s)",
               gl_profile_es() ? "GL_EXT_disjoint_timer_query" : "ARB_timer_query");
        return;
    }
    g_gl.timestamps = true;
    GL_LOG(
        "GPU timestamps: on (glQueryCounter, %u per frame slot; in the replays timed pass "
        "by pass or in a trial each stamp's issue time is read with "
        "glGetInteger64v(GL_TIMESTAMP), so the logs give their GPU busy time, what the GPU ran after the work was handed over, "
        "apart from the span between stamps, which also counts the GPU waiting for the CPU)",
        (unsigned)RHI_MAX_TIMESTAMPS);
}

bool rhi_timestamps_supported(void)
{
    return g_gl.timestamps;
}

static void gl_write_timestamp_body(RhiCommandList cl, uint32_t index)
{
    /* the barrier flag (Vulkan's held-back image barriers) has no meaning here */
    const bool issue = (index & RHI_TIMESTAMP_ISSUE_TIME) != 0;
    index &= ~(RHI_TIMESTAMP_KEEP_BARRIERS | RHI_TIMESTAMP_ISSUE_TIME);
    GlFrame *f = gl_cur_frame();
    if (!g_gl.timestamps || index >= RHI_MAX_TIMESTAMPS || !gl_get_cmd(cl) ||
        rhi_ts_has(f->tsWritten, index)) {
        return;
    }
    if (!f->tsQuery[index]) {
        glf.GenQueries(1, &f->tsQuery[index]);
        if (!f->tsQuery[index]) {
            return;
        }
    }
    glf.QueryCounter(f->tsQuery[index], GL_TIMESTAMP);
    rhi_ts_add(f->tsWritten, index);
    /* the GL time with the stamp handed over (the busy clock's issue time):
       it does not wait for the GPU, but may for the driver to take the
       commands before it (a threaded driver), so only when asked */
    f->tsIssued[index] = 0;
    if (issue) {
        f->tsIssued[index] = gl_driver_time_ns();
    } else {
        f->tsNoIssue++;
    }
    if (f->tsOrderCount < RHI_MAX_TIMESTAMPS) {
        f->tsOrder[f->tsOrderCount++] = (uint8_t)index;
    }
}

uint32_t rhi_read_timestamps(uint64_t *ns, uint32_t max)
{
    if (!ns || !g_gl.timestamps) {
        return 0;
    }
    const uint32_t n = g_gl.tsCount < max ? g_gl.tsCount : max;
    memcpy(ns, g_gl.tsResult, (size_t)n * sizeof(uint64_t));
    return n;
}

uint32_t rhi_read_timestamps_busy(uint64_t *ns, uint32_t max)
{
    if (!ns || !g_gl.timestamps) {
        return 0;
    }
    const uint32_t n = g_gl.tsBusyCount < max ? g_gl.tsBusyCount : max;
    memcpy(ns, g_gl.tsBusy, (size_t)n * sizeof(uint64_t));
    return n;
}

/* no slot clock here (rhi.h rhi_read_timestamp_clock: Vulkan's) */
bool rhi_read_timestamp_clock(RhiTimestampClock *out)
{
    memset(out, 0, sizeof(*out));
    return false;
}

/* ------------------------------------------------------- occlusion queries
 * Not supported here (rhi.h rhi_cmd_begin_occlusion: the replay tool's
 * measurement is Vulkan's); GL_SAMPLES_PASSED queries (glBeginQuery/glEndQuery per index and slot, read once the slot's fence has passed, as the timestamps) would be the form. */
bool rhi_occlusion_supported(void)
{
    return false;
}

bool rhi_occlusion_prepare(uint32_t count)
{
    (void)count;
    return false;
}

void rhi_cmd_begin_occlusion(RhiCommandList cl, uint32_t index)
{
    (void)cl;
    (void)index;
}

void rhi_cmd_end_occlusion(RhiCommandList cl, uint32_t index)
{
    (void)cl;
    (void)index;
}

uint32_t rhi_read_occlusion(uint64_t *samples, uint32_t max)
{
    (void)samples;
    (void)max;
    return 0;
}

/* ------------------------------------------------- labels, diagnostics */
void rhi_cmd_begin_label(RhiCommandList cl, const char *name)
{
    if (!g_gl.debug || !name || !gl_get_cmd(cl)) {
        return;
    }
    if (g_gl.maxLabelDepth > 0 && g_gl.labelDepth + 1u >= (uint32_t)g_gl.maxLabelDepth) {
        return;
    }
    glf.PushDebugGroup(GL_DEBUG_SOURCE_APPLICATION, 0, -1, name);
    g_gl.labelDepth++;
}

void rhi_cmd_end_label(RhiCommandList cl)
{
    if (!g_gl.debug || g_gl.labelDepth == 0 || !gl_get_cmd(cl)) {
        return;
    }
    glf.PopDebugGroup();
    g_gl.labelDepth--;
}

/* no GPU-written markers in OpenGL (rhi.h: a no-op without them) */
void rhi_cmd_checkpoint(RhiCommandList cl, const void *marker)
{
    (void)cl;
    (void)marker;
}

void rhi_set_submit_tag(uint32_t replay, uint32_t frame)
{
    g_gl.tagReplay = replay;
    g_gl.tagFrame = frame;
}

/* not tracked on OpenGL (rhi.h): a driver's own watchdog ends a hung
 * context */
bool rhi_gpu_progress(RhiGpuProgress *out)
{
    if (out) {
        memset(out, 0, sizeof(*out));
    }
    return false;
}

/* ------------------------------------------------------------ lifecycle */
/* What OpenGL 4.3 core gives that a 4.2 core context takes from an
 * extension, and where the backend uses it: a 4.2 context is accepted only
 * with all of them (gl_check_version), ARB_clip_control and
 * ARB_buffer_storage included (needed below 4.5 and 4.4 on any context).
 * docs/port/BACKENDS.md, "OpenGL 4.2", lists them for the players' log. */
typedef struct GlExtNeed {
    const char *name;
    const char *what;
} GlExtNeed;

static const GlExtNeed s_gl42Needs[] = {
    {"GL_ARB_shader_storage_buffer_object",
     "storage buffers (the VU vertex shaders' stream, record and ring, gl_cmd.c; their GLSL's "
     "std430 blocks)"},
    {"GL_ARB_vertex_attrib_binding", "vertex formats apart from buffers (gl_pipeline.c, gl_cmd.c)"},
    {"GL_ARB_texture_view", "the UINT and stencil views (gl_resource.c)"},
    {"GL_ARB_copy_image", "texture copies (gl_cmd.c)"},
    {"GL_ARB_invalidate_subdata", "framebuffer invalidation (gl_cmd.c)"},
    {"GL_ARB_framebuffer_no_attachments", "a pass without attachments (gl_cmd.c)"},
    {"GL_ARB_program_interface_query", "the vertex inputs' locations (gl_pipeline.c)"},
    {"GL_ARB_texture_storage_multisample", "multisampled textures (gl_resource.c)"},
    {"GL_ARB_ES3_compatibility", "the index limit and fixed-index restart (gl_device.c)"},
    {"GL_KHR_debug", "labels and the debug output (gl_device.c, gl_resource.c)"},
    {"GL_ARB_arrays_of_arrays", "an array of arrays in a blur shader's GLSL"},
    {"GL_ARB_clip_control", "the clip origin and depth range (gl_device.c)"},
    {"GL_ARB_buffer_storage", "persistent buffers (gl_resource.c)"},
};

/* ICO_GL_EXPECT_CONTEXT=4.2 (the tests' check, no setting): the context
 * this rhi_init made must be OpenGL 4.2, reached after the 4.3 request was
 * refused (=4.3: a 4.3 context at the first request); anything else, a
 * failed start included, ends the process with exit code 3 so that a test
 * held to a 4.2 driver fails loudly instead of skipping or passing on
 * another version */
static void gl_expect_context(bool made)
{
    const char *want = getenv("ICO_GL_EXPECT_CONTEXT");
    if (!want || !want[0]) {
        return;
    }
    /* es3.2 / es3.1 on OpenGL ES (es3.1: reached after the 3.2 request was
       refused) */
    const bool es = gl_profile_es();
    char got[16];
    snprintf(got, sizeof got, "%s%d.%d", es ? "es" : "", made ? g_gl.major : 0,
             made ? g_gl.minor : 0);
    const bool refusedOk = es ? (strcmp(want, "es3.1") == 0 ? g_gl.refused32 : !g_gl.refused32)
                              : (strcmp(want, "4.2") == 0 ? g_gl.refused43 : !g_gl.refused43);
    if (made && strcmp(want, got) == 0 && refusedOk) {
        GL_LOG_DIRECT("ICO_GL_EXPECT_CONTEXT=%s: the context is OpenGL %s as expected (tests)",
                      want, got);
        return;
    }
    const bool refused = es ? g_gl.refused32 : g_gl.refused43;
    GL_LOG_DIRECT(
        "ICO_GL_EXPECT_CONTEXT=%s: %s (tests): ending the process with exit code 3", want,
        !made
            ? "no context was made"
            : (strcmp(want, got) != 0
                   ? "the context is another version"
                   : (refused ? (es ? "the 3.2 request was refused" : "the 4.3 request was refused")
                              : (es ? "the 3.2 request was not refused"
                                    : "the 4.3 request was not refused"))));
    if (made) {
        GL_LOG_DIRECT("ICO_GL_EXPECT_CONTEXT: the context made is OpenGL %s", got);
    }
    fflush(stdout);
    exit(3);
}

/* Issue 243: the context's device draws with the processor (Mesa's
 * llvmpipe, rhi_start_note.h rhi_soft_name): said for the on-screen notice
 * and the Graphics API row; while Automatic asks for a graphics chip first
 * (rhi_soft_refused) the start is refused here, before any shader, so the
 * window tries the next API.  kind: "opengl" or "opengles". */
static bool gl_software_ok(const char *kind)
{
    const char *r = gl_str(GL_RENDERER);
    const bool soft = rhi_soft_name(r);

    rhi_soft_note_device(soft, r);
    if (soft && rhi_soft_refused()) {
        GL_LOG_DIRECT("passed over \"%s\": a software renderer, the processor draws every "
                      "picture; Automatic tries the next graphics API for a graphics chip first",
                      r);
        rhi_soft_note_passed(kind, r);
        rhi_start_note(kind,
                       "the graphics driver is a software renderer (%s), which draws "
                       "with the processor",
                       r);
        return false;
    }
    return true;
}

static bool gl_check_version(void)
{
    if (!glf.GetString || !glf.GetIntegerv || !glf.GetStringi) {
        GL_LOG_DIRECT("the driver gives no glGetString, glGetIntegerv or glGetStringi");
        gl_note_offer(NULL);
        return false;
    }
    const char *version = gl_str(GL_VERSION);
    g_gl.major = gl_int(GL_MAJOR_VERSION);
    g_gl.minor = gl_int(GL_MINOR_VERSION);
    g_gl.core = (gl_int(GL_CONTEXT_PROFILE_MASK) & GL_CONTEXT_CORE_PROFILE_BIT) != 0;
    /* the driver's own words and the context this start made (any build,
     * any driver: the line a report of a refused OpenGL needs) */
    GL_LOG_DIRECT("driver: OpenGL version \"%s\", vendor \"%s\", renderer \"%s\", GLSL \"%s\"; "
                  "context made: OpenGL %d.%d %s (asked for %s)",
                  version, gl_str(GL_VENDOR), gl_str(GL_RENDERER),
                  gl_str(GL_SHADING_LANGUAGE_VERSION), g_gl.major, g_gl.minor,
                  g_gl.core ? "core" : "compatibility",
                  g_gl.refused43 ? "4.3 core, refused, then 4.2 core" : "4.3 core");
    if (!gl_software_ok("opengl")) {
        return false;
    }
    if (!gl_version_at_least(4, 2)) {
        GL_LOG("OpenGL 4.3, or 4.2 with the extensions docs/port/BACKENDS.md lists, is needed; "
               "this driver offers %s (%s)",
               version, gl_str(GL_RENDERER));
        gl_note_offer(version);
        return false;
    }
    if (!gl_version_at_least(4, 3)) {
        /* a 4.2 context: every 4.3 feature the backend uses from its
         * extension, or the start is refused naming the missing ones */
        char missing[640] = "", taken[1536] = "";
        size_t ml = 0, tl = 0;
        unsigned nMissing = 0;
        for (size_t i = 0; i < sizeof s_gl42Needs / sizeof s_gl42Needs[0]; i++) {
            const GlExtNeed *e = &s_gl42Needs[i];
            const bool has = gl_has_extension(e->name);
            char *buf = has ? taken : missing;
            size_t *len = has ? &tl : &ml;
            const size_t cap = has ? sizeof taken : sizeof missing;
            if (*len < cap) {
                const int k = snprintf(buf + *len, cap - *len, "%s%s (%s)", *len ? ", " : "",
                                       e->name, e->what);
                if (k > 0) {
                    *len += (size_t)k;
                }
            }
            nMissing += has ? 0u : 1u;
        }
        if (nMissing) {
            GL_LOG_DIRECT("OpenGL 4.2 context: refused: the driver lacks %u of the extensions the "
                          "game takes there in place of OpenGL 4.3: %s; it offers %s (%s)",
                          nMissing, missing, version, gl_str(GL_RENDERER));
            char v[32];
            gl_short_version(version, v, sizeof v);
            rhi_start_note("opengl",
                           "the graphics driver offers OpenGL %s without %u of the additions the "
                           "game needs there (the log names them); the game needs OpenGL 4.3, or "
                           "OpenGL 4.2 with those additions",
                           v, nMissing);
            return false;
        }
        GL_LOG_DIRECT("OpenGL 4.2 context: taken from extensions: %s; stencil texturing "
                      "(GL_ARB_stencil_texturing, optional: without it the shadow count takes "
                      "the seven draws) %s; the shaders' #version 430 is written as #version 420 "
                      "with the extensions each one uses",
                      taken, gl_has_extension("GL_ARB_stencil_texturing") ? "yes" : "no");
    }
    if (!(gl_version_at_least(4, 5) || gl_has_extension("GL_ARB_clip_control")) ||
        !glf.ClipControl) {
        GL_LOG_DIRECT("OpenGL %d.%d context: refused: the driver lacks GL_ARB_clip_control (the "
                      "clip origin and depth range; core from OpenGL 4.5); it offers %s (%s)",
                      g_gl.major, g_gl.minor, version, gl_str(GL_RENDERER));
        /* not gl_note_offer: "offers OpenGL 4.3; the game needs OpenGL 4.3"
         * would tell the player nothing */
        char v[32];
        gl_short_version(version, v, sizeof v);
        rhi_start_note("opengl",
                       "the graphics driver offers OpenGL %s without an addition the game needs "
                       "there (clip control; the log names it)",
                       v);
        return false;
    }
    if (!(gl_version_at_least(4, 4) || gl_has_extension("GL_ARB_buffer_storage")) ||
        !glf.BufferStorage) {
        /* a driver below 4.4 without persistent buffers (Mesa's virgl in a
         * virtual machine whose host cannot share the buffers' memory, as
         * ChromeOS's Linux environment may be): the buffers' CPU copies,
         * the replacement OpenGL ES takes without GL_EXT_buffer_storage
         * (gl_es_fall.c), instead of a refused start */
        if (!gl_es_fall_start(GL_ES_FALL_BUFFER_COPIES)) {
            return false;
        }
    }
    g_gl.hasTextureBarrier =
        (gl_version_at_least(4, 5) || gl_has_extension("GL_ARB_texture_barrier")) &&
        glf.TextureBarrier;
    g_gl.hasInterlock = gl_has_extension("GL_ARB_fragment_shader_interlock");
    g_gl.hasAnisotropy = gl_version_at_least(4, 6) ||
                         gl_has_extension("GL_ARB_texture_filter_anisotropic") ||
                         gl_has_extension("GL_EXT_texture_filter_anisotropic");
    g_gl.hasTimerQuery = gl_version_at_least(3, 3) || gl_has_extension("GL_ARB_timer_query");
    g_gl.hasMultiBind = (gl_version_at_least(4, 4) || gl_has_extension("GL_ARB_multi_bind")) &&
                        glf.BindBuffersRange;
    g_gl.hasS3tc = gl_has_extension("GL_EXT_texture_compression_s3tc");
    g_gl.hasBptc = gl_version_at_least(4, 2) || gl_has_extension("GL_ARB_texture_compression_bptc");
    snprintf(g_gl.adapterName, sizeof(g_gl.adapterName), "%s", gl_str(GL_RENDERER));
    snprintf(g_gl.versionText, sizeof(g_gl.versionText), "%s", version);
    /* the summary line's driver part: renderer and version */
    snprintf(g_gl.driverText, sizeof(g_gl.driverText), "%s %s", gl_str(GL_RENDERER), version);
    return true;
}

/* The device's fixed state: depth 0..1 at the lower-left clip origin (the
 * vertex programs negate gl_Position.y, gl_resource.c gl_flip_vertex_y, so
 * the renderer's D3D-style clip y lands on the same rows as on the other
 * backends), no dithering or sRGB conversion, the vertex shader's point
 * size, no culling or depth clamp, the scissor test always on (the passes
 * set the scissor), the first vertex's flat attributes (D3D's and Vulkan's
 * provoking vertex), tightly packed pixel rows.
 *
 * Why not GL_UPPER_LEFT, which needs no negation: the fill rule.  An edge
 * through pixel centres (every GS sprite and screen edge, rd_replay.c's half
 * pixel) is a tie, and Mesa (llvmpipe, radeonsi, iris: the state tracker's
 * bottom_edge_rule) flips its rule under GL_UPPER_LEFT, so a framebuffer
 * object then takes the bottom edge's row and leaves the top edge's: every
 * sprite one row low.  At GL_LOWER_LEFT a framebuffer object keeps D3D's and
 * Vulkan's top-left rule in memory rows (rhi_test_common.c fillRuleCell).
 * Window coordinates, gl_FragCoord and the viewport arithmetic are the same
 * either way; only the clip-to-window step's sign moves into the shader. */
static void gl_defaults(void)
{
    /* OpenGL ES (GL_EXT_clip_control, the same enums): no sRGB, point size
     * or depth clamp enable (off there: the shader's point size, no
     * conversion, no clamp), no primitive restart but the fixed index's, and
     * no glProvokingVertex: flat attributes come from the LAST vertex
     * (RhiLimits.provokingLast) */
    const bool es = gl_profile_es();
    glf.ClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE);
    glf.Disable(GL_DITHER);
    if (!es) {
        glf.Disable(GL_FRAMEBUFFER_SRGB);
        glf.Enable(GL_PROGRAM_POINT_SIZE);
        glf.Disable(GL_DEPTH_CLAMP);
        glf.Disable(GL_PRIMITIVE_RESTART);
    }
    glf.Disable(GL_CULL_FACE);
    glf.Enable(GL_SCISSOR_TEST);
    glf.Disable(GL_PRIMITIVE_RESTART_FIXED_INDEX);
    if (!es) {
        glf.ProvokingVertex(gl_env_on(GL_FAKE_PROVOKING_LAST_ENV) ? GL_LAST_VERTEX_CONVENTION
                                                                  : GL_FIRST_VERTEX_CONVENTION);
    }
    glf.DepthRangef(0.0f, 1.0f);
    glf.PixelStorei(GL_PACK_ALIGNMENT, 1);
    glf.PixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glf.ActiveTexture(GL_TEXTURE0);
}

static bool gl_pools_init(void)
{
    return d3dp_pool_init(&g_gl.buffers, "buffer", 4096, sizeof(GlBuffer)) &&
           d3dp_pool_init(&g_gl.textures, "texture", 8192, sizeof(GlTexture)) &&
           d3dp_pool_init(&g_gl.samplers, "sampler", 1024, sizeof(GlSampler)) &&
           d3dp_pool_init(&g_gl.shaders, "shader", 512, sizeof(GlShader)) &&
           d3dp_pool_init(&g_gl.layouts, "bind group layout", 64, sizeof(GlLayout)) &&
           d3dp_pool_init(&g_gl.pipelines, "pipeline", RHI_PIPELINE_POOL_MAX, sizeof(GlPipeline));
}

static void gl_pools_free(void)
{
    d3dp_pool_free(&g_gl.buffers);
    d3dp_pool_free(&g_gl.textures);
    d3dp_pool_free(&g_gl.samplers);
    d3dp_pool_free(&g_gl.shaders);
    d3dp_pool_free(&g_gl.layouts);
    d3dp_pool_free(&g_gl.pipelines);
}

/* a failed rhi_init: the device's parts released (and the tests' check of
 * the context, which ends the process when it expected one) */
static bool gl_init_failed(void)
{
    rhi_shutdown();
    gl_expect_context(false);
    return false;
}

bool rhi_init(const RhiDeviceDesc *desc)
{
    if (g_gl.initialised) {
        return true;
    }
    memset(&g_gl, 0, sizeof(g_gl));
    gl_calls_forget();
    gl_es_fall_start(0); /* the replacements of a device before cleared */
    s_debugErrors = 0;
    s_debugActive = false;
    if (desc && desc->waits) {
        g_gl.waits = *desc->waits;
        g_gl.hasWaits = true;
    }
    const bool debug = gl_debug_wanted(desc);
    if (!gl_create_context(desc, debug)) {
        return gl_init_failed();
    }
    unsigned optionalMissing = 0, absent = 0;
    gl_fakes_said();
    /* the version and extensions are checked even when an entry point is
     * missing, so a 4.2 driver without an extension is refused by its name;
     * OpenGL ES: the ES column of the entry points (gl_loader.h) and the
     * requirements (gl_es_needs.h) */
    const bool es = gl_profile_es();
    const bool loaded =
        es ? gl_loader_load_es(gl_has_extension, NULL, NULL, &optionalMissing, &absent)
           : gl_loader_load(&optionalMissing);
    const bool versionOk = es ? gl_check_version_es() : gl_check_version();
    if (!loaded || !versionOk) {
        if (!loaded && versionOk) {
            rhi_start_note(es ? "opengles" : "opengl",
                           "the graphics driver lacks a part of OpenGL%s the game needs (the log "
                           "names it)",
                           es ? " ES" : "");
        }
        gl_loader_clear(); /* nothing of a partial load is called at the shutdown */
        return gl_init_failed();
    }
    if (debug && glf.DebugMessageCallback && glf.DebugMessageControl) {
        gl_debug_setup(); /* OpenGL ES 3.1: only with GL_KHR_debug */
    } else if (debug) {
        GL_LOG("debug output: off (no GL_KHR_debug on this OpenGL ES 3.1 context)");
    }
    gl_defaults();
    gl_fill_limits();
    if (!gl_pools_init()) {
        GL_LOG("out of memory for the object pools");
        return gl_init_failed();
    }
    glf.GenFramebuffers(1, &g_gl.scratchRead);
    glf.GenFramebuffers(1, &g_gl.scratchDraw);
    gl_timestamps_init();
    GL_LOG("bind cache: %s", rhi_bind_cache_words());
    g_gl.initialised = true;
    gl_cmd_init();
    gl_es_read_copy_test(); /* OpenGL ES: copies into read-back buffers (gl_es_readcopy.c) */
    if (g_gl.window) {
        int pw = 0, ph = 0;
        SDL_GetWindowSizeInPixels(g_gl.window, &pw, &ph);
        g_gl.vsync = desc->vsync;
        if (!gl_swapchain_create(pw > 0 ? (uint32_t)pw : 0u, ph > 0 ? (uint32_t)ph : 0u,
                                 desc->vsync)) {
            GL_LOG("no backbuffer for the window (%dx%d)", pw, ph);
            return gl_init_failed();
        }
    }
    s_debugActive = g_gl.debug;
    const RhiLimits *l = &g_gl.limits;
    char msaa[16];
    snprintf(msaa, sizeof(msaa), "1%s%s%s", (l->msaaCounts & 2u) ? "|2" : "",
             (l->msaaCounts & 4u) ? "|4" : "", (l->msaaCounts & 8u) ? "|8" : "");
    GL_LOG_DIRECT("%s (OpenGL %s%d.%d %s, %s; GLSL %s)%s; index values up to %u", g_gl.adapterName,
                  es ? "ES " : "", g_gl.major, g_gl.minor,
                  es ? "context" : (g_gl.core ? "core" : "compatibility"), g_gl.versionText,
                  gl_str(GL_SHADING_LANGUAGE_VERSION), g_gl.window ? "" : ", headless",
                  l->maxDrawIndexedIndexValue);
    gl_device_table();
    char esPart[512] = "";
    if (es) {
        snprintf(esPart, sizeof esPart,
                 "; OpenGL ES: vertex storage blocks %u (%d needed), flat attributes from the "
                 "last vertex, depth read %s, texture views %s, sample variables %s, timestamps "
                 "%s, %u entry points not loaded (desktop only or unused), storage blocks up to "
                 "%llu bytes at offsets of %u",
                 l->vertexStorageBlocks, GL_ES_VERTEX_STORAGE_NEEDED,
                 g_gl.hasReadDepth ? "GL_NV_read_depth" : "by a draw", l->uintView ? "yes" : "no",
                 l->sampleRateShading ? "yes" : "no", g_gl.hasTimerQuery ? "yes" : "no", absent,
                 (unsigned long long)l->maxStorageRange, (unsigned)g_gl.ssboAlign);
    }
    GL_LOG_DIRECT(
        "limits: uniform align %u, dual-source %s, MSAA %s, interlock %s (image units %d), "
        "texture barrier %s, multi bind %s, BC %s, anisotropy %.0f, max texture %u, entry "
        "points %u (%u optional missing), debug output %s, clip origin lower left (vertex y "
        "negated)%s",
        l->uniformAlign, l->dualSourceBlend ? "yes" : (s_fakeNoDual ? "no (faked)" : "no"), msaa,
        l->fragmentInterlock ? "yes" : "no", g_gl.maxImageUnits,
        g_gl.hasTextureBarrier ? "yes" : "no", g_gl.hasMultiBind ? "yes" : "no",
        l->bcTextures ? "yes" : "no", (double)l->maxAnisotropy, l->maxTextureSize,
        gl_loader_count(), optionalMissing, g_gl.debug ? "on" : "off", esPart);
    {
        /* what keeps the compiled shaders for the next start (gl_cache_note.h;
         * issue 233: minutes of compiles on every start of a Mesa driver) */
        const char *const v[GL_CACHE_NOTE_VARS] = {
            getenv("MESA_SHADER_CACHE_DISABLE"), getenv("MESA_GLSL_CACHE_DISABLE"),
            getenv("MESA_SHADER_CACHE_DIR"), getenv("XDG_CACHE_HOME"), getenv("INTEL_DEBUG")};
        char note[1024];
        /* program binaries: core in OpenGL 4.1 and OpenGL ES 3.0 */
        const bool has41 = es || g_gl.major > 4 || (g_gl.major == 4 && g_gl.minor >= 1);
        const int formats = has41 ? (int)gl_int(GL_NUM_PROGRAM_BINARY_FORMATS) : -1;
        gl_cache_note(note, sizeof(note), formats, strstr(g_gl.versionText, "Mesa") != NULL, v);
        GL_LOG_DIRECT("shader cache: %s", note);
        /* the game's own program cache (gl_binprog.c): its file, its line */
        gl_binprog_open(formats);
    }
    /* the translated shaders' storage buffers (bindings 16 + t, t up to 5,
     * read by the VU vertex shaders: the stream t0, the record t4, the
     * ring t5 in the pre-pass's batch builds, three in one vertex shader;
     * and 16 + 6, the record the store builds write, u6, which tools/
     * spirv_to_glsl.py moves from the SPIR-V's 48 + 6) against limits
     * OpenGL 4.3 lets a driver keep small (8 bindings, no vertex storage
     * blocks) */
    const GLint ssboBindings = gl_int(GL_MAX_SHADER_STORAGE_BUFFER_BINDINGS);
    const GLint vertexSsbos = gl_int(GL_MAX_VERTEX_SHADER_STORAGE_BLOCKS);
    const GLint units = gl_int(GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS);
    /* OpenGL ES: the storage limits are requirements (gl_es_needs.h), the
       ES column's compact points; the texture units as here */
    if ((!es && (ssboBindings <= (GLint)GL_UNIT_STORAGE_BASE + 6 || vertexSsbos < 3)) ||
        units <= (GLint)GL_UNIT_TEXTURE_BASE + 4) {
        GL_LOG("this driver's limits are below the shaders' bindings: storage buffer bindings %d "
               "(23 needed), vertex shader storage blocks %d (3 needed), texture units %d (21 "
               "needed); the draws that use them will fail",
               ssboBindings, vertexSsbos, units);
    }
    gl_warm_init();    /* a driver that compiles at the first draw (gl_warm.c) */
    gl_compile_init(); /* the shaders' compile thread (gl_compile.c) */
    gl_check("rhi_init");
    gl_expect_context(true);
    return true;
}

void rhi_shutdown(void)
{
    rhi_patience_device(false);
    gl_compile_shutdown(); /* before the contexts go (gl_compile.c) */
    gl_binprog_close();    /* the program cache written if anything is new, then freed */
    const bool loaded = glf.GetString != NULL;
    if (loaded && g_gl.context) {
        if (!g_gl.lost) {
            glf.Finish();
        }
        if (g_gl.initialised) {
            gl_warm_shutdown();
            gl_cmd_shutdown();
            gl_es_read_shutdown(); /* nothing made on desktop OpenGL */
            gl_es_read_copy_shutdown();
        }
        gl_swapchain_destroy();
        for (uint32_t i = 0; i < RHI_FRAMES_IN_FLIGHT; i++) {
            GlFrame *f = &g_gl.frames[i];
            gl_destroy_garbage(f);
            if (f->fence) {
                glf.DeleteSync(f->fence);
            }
            for (uint32_t q = 0; q < RHI_MAX_TIMESTAMPS; q++) {
                if (f->tsQuery[q]) {
                    glf.DeleteQueries(1, &f->tsQuery[q]);
                }
            }
        }
        gl_release_all_objects();
        if (g_gl.scratchRead) {
            glf.DeleteFramebuffers(1, &g_gl.scratchRead);
        }
        if (g_gl.scratchDraw) {
            glf.DeleteFramebuffers(1, &g_gl.scratchDraw);
        }
        if (g_gl.debug) {
            glf.Disable(GL_DEBUG_OUTPUT);
            GL_LOG("debug output: %u errors, %u other messages", g_gl.debugErrors, g_gl.debugOther);
        }
    }
    for (uint32_t i = 0; i < RHI_FRAMES_IN_FLIGHT; i++) {
        GlFrame *f = &g_gl.frames[i];
        free(f->groups);
        free(f->entries);
        free(f->garbage);
    }
    gl_pools_free();
    gl_loader_clear();
    if (g_gl.context) {
        SDL_GL_MakeCurrent(g_gl.window ? g_gl.window : g_gl.ownWindow, NULL);
        SDL_GL_DestroyContext(g_gl.context);
    }
    if (g_gl.ownWindow) {
        SDL_DestroyWindow(g_gl.ownWindow);
    }
    if (g_gl.ownVideo) {
        /* not under a compile thread left inside the driver (gl_compile.c:
           video's quit unloads the library and closes the display it uses) */
        if (rhi_gl_left_in_driver(NULL, NULL) > 0) {
            GL_LOG_DIRECT("SDL's video, started for the device, left to the process's end (a "
                          "compile thread is still inside the driver)");
        } else {
            SDL_QuitSubSystem(SDL_INIT_VIDEO);
        }
    }
    s_debugErrors = g_gl.debugErrors; /* readable after shutdown, for tests */
    memset(&g_gl, 0, sizeof(g_gl));
}

RhiBackendKind rhi_backend(void)
{
    return gl_profile_es() ? RHI_BACKEND_OPENGL_ES : RHI_BACKEND_OPENGL;
}

const RhiLimits *rhi_limits(void)
{
    return &g_gl.limits;
}

const char *rhi_adapter_name(void)
{
    return g_gl.adapterName;
}

/* the one device the context runs on (GL_RENDERER, empty before the first
   rhi_init); OpenGL cannot choose another, so [video] adapter is not read */
uint32_t rhi_adapter_list(RhiAdapterInfo *out, uint32_t max)
{
    if (g_gl.adapterName[0] == '\0') {
        return 0;
    }
    if (out != NULL && max > 0) {
        memset(&out[0], 0, sizeof(out[0]));
        snprintf(out[0].name, sizeof(out[0].name), "%s", g_gl.adapterName);
        out[0].suitable = out[0].current = out[0].automatic = true;
    }
    return 1;
}

void rhi_set_adapter_wanted(const char *name)
{
    (void)name;
}

/* A context reset is not asked for (gl_wait_sync says why); a fence not
 * signalled in its time counts as a loss */
bool rhi_device_lost(void)
{
    return g_gl.lost;
}

/* The counts the Vulkan backend keeps, at the same points (g_gl.counts:
 * draws, passes, binds, barriers, copies, submits by gl_cmd.c; buffers,
 * textures and bind groups by gl_resource.c), the fence waits, swapchains
 * and presents; the memory gauges read zero (GL hides its allocations). */
void rhi_get_stats(RhiStats *out)
{
    if (!out) {
        return;
    }
    *out = g_gl.counts;
    out->swapchains = g_gl.swapchains;
    out->presents = g_gl.presents;
    out->presentNs = g_gl.presentNs;
    out->acquireNs = g_gl.acquireNs;
    out->fenceWaits = g_gl.fenceWaits;
    out->fenceWaitNs = g_gl.fenceWaitNs;
    /* the display's wait is in presentNs where the swap itself waits (some
     * drivers) and in fenceWaitNs where the swap returns at once
     * and the driver waits for FIFO's queue in the next fence wait
     * (gl_wait_sync): both are taken as the display's */
    out->fenceWaitsHoldDisplay = !gl_swap_unwaited(); /* no display wait in either then */
    out->pipelinePoolSize = g_gl.pipelines.cap;
    out->pipelinesLive = g_gl.pipelines.next - g_gl.pipelines.freeCount;
    out->pipelinesPeak = g_gl.pipelines.next;
    out->pipelinePoolFull = g_gl.pipelines.full;
}

/* ------------------------------------------------------ present modes
 * The swap interval is the only control GL gives: vsync on is FIFO, off
 * immediate; no exclusive fullscreen choice, no display timing (rhi.h's
 * answers for a backend without them).  On Wayland vsync on is mailbox: the
 * interval is 0 on purpose (gl_swap_watch.h gl_swap_whole_pictures). */
void rhi_prefer_mailbox(bool on)
{
    if (on != g_gl.preferMailbox) {
        GL_LOG("mailbox presents asked for %s: nothing to switch in OpenGL (vsync on is mailbox on "
               "Wayland and FIFO elsewhere, off immediate)",
               on ? "on" : "off");
    }
    g_gl.preferMailbox = on;
}

bool rhi_present_mailbox(void)
{
    /* interval 0 under vsync on, paced by the port as Vulkan's mailbox:
       Wayland, whatever rhi_prefer_mailbox asked, and the price's switch */
    return g_gl.surface && gl_swap_unwaited();
}

/* rhi.h: no mailbox here, so no FIFO fallback either */
void rhi_present_fifo_fallback(bool on)
{
    (void)on;
}

bool rhi_present_fifo_fallback_on(void)
{
    return false;
}

/* rhi.h: no mailbox here, so no FIFO start either */
void rhi_present_fifo_start(RhiFifoStartFn eligible)
{
    (void)eligible;
}

void rhi_set_exclusive_fullscreen(bool allowed)
{
    g_gl.exclusiveFullscreen = allowed; /* stored: the driver decides */
}

bool rhi_present_timing(void)
{
    return false;
}

void rhi_present_timing_use(bool on)
{
    (void)on;
}

uint64_t rhi_present_last_id(void)
{
    return 0;
}

/* rhi.h: no display times read back on this backend */
uint32_t rhi_present_glass(uint64_t *lastId, uint64_t *refreshNs, RhiGlassTime *out, uint32_t max)
{
    (void)out;
    (void)max;
    if (lastId != NULL) {
        *lastId = 0;
    }
    if (refreshNs != NULL) {
        *refreshNs = 0;
    }
    return 0;
}

/* rhi.h: no desired present time on this backend */
void rhi_present_desire(uint64_t desiredNs)
{
    (void)desiredNs;
}

/* rhi.h: no display times on this backend */
void rhi_present_glass_use(bool on)
{
    (void)on;
}

int rhi_present_timing_next(uint64_t *id, uint64_t *ns)
{
    (void)id;
    (void)ns;
    return -1;
}

/* ------------------------------------------------------- pipeline cache
 * The program cache (gl_binprog.c, gl_bincache.h): the linked programs'
 * binaries kept in programs.glcache (programs.glescache on OpenGL ES) beside
 * the path the window sets, loaded at rhi_init, written here and at
 * rhi_shutdown. */
void rhi_set_pipeline_cache_path(const char *path)
{
    gl_binprog_set_path(path);
}

bool rhi_pipeline_cache_loaded(void)
{
    return gl_binprog_loaded();
}

bool rhi_pipeline_cache_save(void)
{
    return gl_binprog_save(false);
}

uint64_t rhi_pipeline_cache_size(void)
{
    return gl_binprog_size();
}

void rhi_set_vulkan_loader(void *getInstanceProcAddr)
{
    (void)getInstanceProcAddr; /* Vulkan only */
}

const char *rhi_injector_name(void)
{
    return NULL;
}

const char *rhi_overlay_name(void)
{
    return NULL;
}

/* The rhi_create_backend entry (port/rhi/rhi_backend.h). */
/* The native handles of rhi_native.h: not offered here (the FidelityFX
 * compute backends exist for Vulkan and D3D12 only). */
bool rhi_native_device(RhiNativeDevice *out)
{
    (void)out;
    return false;
}

bool rhi_native_texture(RhiTexture t, RhiNativeTexture *out)
{
    (void)t;
    (void)out;
    return false;
}

bool rhi_native_command_list(RhiCommandList cl, void **out)
{
    (void)cl;
    (void)out;
    return false;
}

bool rhi_cmd_external_begin(RhiCommandList cl)
{
    (void)cl;
    return false;
}

void rhi_cmd_external_end(RhiCommandList cl)
{
    (void)cl;
}

bool rhi_device_compute_caps(RhiComputeCaps *out)
{
    out->ok = out->apiVersionOk = out->subgroupOk = out->storageFormatsOk = out->float16 = false;
    out->externalExts = false;
    out->why = "not offered by the OpenGL backend";
    return false;
}

/* the rc bench's barrier scopes (rhi_native.h): none on this backend */
int rhi_bench_scopes(int wide)
{
    (void)wide;
    return -1;
}

/* the rc bench's pipeline made again (rhi_native.h): no driver cache to
   choose here, made as any other */
RhiPipeline rhi_bench_pipeline(const RhiPipelineDesc *d, int driverCache, int *viaCache)
{
    (void)driverCache;
    if (viaCache != NULL) {
        *viaCache = -1;
    }
    return rhi_create_pipeline(d);
}

RHI_BACKEND_DEFINE(rhi_backend_gl, "opengl");
/* the same entry points with the OpenGL ES profile (rhi_gl.h
   rhi_gl_set_profile); registered by the dispatcher on Linux and Android
   only (port/rhi/CMakeLists.txt ICO_RHI_HAVE_GLES) */
RHI_BACKEND_DEFINE(rhi_backend_gles, "opengles");

/* rhi_gl_set_profile's (rhi_gl.h): kept across rhi_shutdown */
static bool s_profileEs;

void rhi_gl_set_profile(bool es)
{
    s_profileEs = es;
}

bool gl_profile_es(void)
{
    return s_profileEs;
}

/* ---------------------------------------------------------- OpenGL ES
 * The OpenGL ES profile of the backend (rhi_gl_set_profile): the context
 * ladder (3.2, else 3.1, else the probe of what the driver offers), the
 * requirements (gl_es_needs.h, judged once the ES entry points are loaded)
 * and the limits that differ from desktop OpenGL's. */

/* the tests' fakes (no settings), each logged at the start when set:
 *   ICO_GL_FAKE_NO_EXT=<name,name,...>  gl_has_extension answers no for
 *                                       each (either profile)
 *   ICO_GL_FAKE_VERTEX_SSBO=<n>         an OpenGL ES context's
 *                                       GL_MAX_VERTEX_SHADER_STORAGE_BLOCKS
 *   ICO_GL_FAKE_PROVOKING_LAST=1        desktop OpenGL takes flat
 *                                       attributes from the last vertex, as
 *                                       OpenGL ES does (RhiLimits.
 *                                       provokingLast set) */
#define GL_FAKE_NO_EXT_ENV "ICO_GL_FAKE_NO_EXT"
#define GL_FAKE_VERTEX_SSBO_ENV "ICO_GL_FAKE_VERTEX_SSBO"

static GlEsNeeds s_esNeeds;

static bool gl_fake_no_ext(const char *name)
{
    const char *list = getenv(GL_FAKE_NO_EXT_ENV);
    if (!list || !list[0] || !name) {
        return false;
    }
    const size_t n = strlen(name);
    for (const char *p = list; *p;) {
        while (*p == ',' || *p == ' ') {
            p++;
        }
        const char *end = p;
        while (*end && *end != ',' && *end != ' ') {
            end++;
        }
        if ((size_t)(end - p) == n && n > 0 && strncmp(p, name, n) == 0) {
            return true;
        }
        p = end;
    }
    return false;
}

static void gl_fakes_said(void)
{
    const char *noExt = getenv(GL_FAKE_NO_EXT_ENV);
    if (noExt && noExt[0]) {
        GL_LOG_DIRECT("%s=%s: the driver's extension list read without them (tests)",
                      GL_FAKE_NO_EXT_ENV, noExt);
    }
    const char *vs = getenv(GL_FAKE_VERTEX_SSBO_ENV);
    if (vs && vs[0]) {
        GL_LOG_DIRECT("%s=%s: an OpenGL ES context's vertex shader storage blocks read as %d "
                      "(tests)",
                      GL_FAKE_VERTEX_SSBO_ENV, vs, atoi(vs));
    }
    if (!gl_profile_es() && gl_env_on(GL_FAKE_PROVOKING_LAST_ENV)) {
        GL_LOG_DIRECT("%s=1: flat attributes from the triangle's last vertex, as OpenGL ES "
                      "takes them (tests)",
                      GL_FAKE_PROVOKING_LAST_ENV);
    }
}

static bool gl_es_has(GlEsItem item)
{
    return (unsigned)item < GL_ES_ITEM_COUNT && s_esNeeds.item[item].how != GL_ES_HOW_OFF &&
           s_esNeeds.item[item].how != GL_ES_HOW_MISSING &&
           s_esNeeds.item[item].how != GL_ES_HOW_REPLACED;
}

static void gl_note_offer_es(const char *version)
{
    if (!version) {
        rhi_start_note("opengles", "the graphics driver gave no OpenGL ES; the game needs OpenGL "
                                   "ES 3.2, or OpenGL ES 3.1 with some additions the log names");
        return;
    }
    rhi_start_note("opengles",
                   "the graphics driver offers %s; the game needs OpenGL ES 3.2, or OpenGL ES 3.1 "
                   "with some additions the log names",
                   version);
}

static bool gl_create_context_es(SDL_Window *target, bool onWindow, bool debug)
{
    gl_context_attributes(debug, 2);
    /* the driver's context start: a hang here leaves the line */
    GL_LOG_DIRECT("creating the OpenGL ES 3.2 context%s", onWindow ? " on the window" : "");
    g_gl.context = SDL_GL_CreateContext(target);
    if (!g_gl.context) {
        GL_LOG_DIRECT("no OpenGL ES 3.2 context (%s); asking for an OpenGL ES 3.1 context",
                      SDL_GetError());
        g_gl.refused32 = true;
        gl_context_attributes(debug, 1);
        g_gl.context = SDL_GL_CreateContext(target);
        if (!g_gl.context) {
            GL_LOG_DIRECT("no OpenGL ES 3.1 context either (%s)", SDL_GetError());
            gl_probe_driver(target);
            return false;
        }
    }
    if (!SDL_GL_MakeCurrent(target, g_gl.context)) {
        GL_LOG_DIRECT("the OpenGL ES context is not current (%s)", SDL_GetError());
        return false;
    }
    return true;
}

static bool gl_es_has_ext(const char *name, void *user)
{
    (void)user;
    return gl_has_extension(name);
}

/* the entry points a hard item taken from an extension needs (the loader
 * leaves them NULL when the suffixed name is not given) */
static bool gl_es_entries_present(char *missing, size_t cap)
{
    /* a replaced item's entry point is not called (gl_es_fall.c) */
    const bool storage = s_esNeeds.item[GL_ES_BUFFER_STORAGE].how == GL_ES_HOW_REPLACED;

    struct {
        const void *fn;
        const char *name;
        bool replaced;
    } const need[] = {
        {(const void *)glf.ClipControl, "glClipControl", false},
        {(const void *)glf.BufferStorage, "glBufferStorage", storage},
        {(const void *)glf.CopyImageSubData, "glCopyImageSubData", false},
        {(const void *)glf.DrawElementsBaseVertex, "glDrawElementsBaseVertex", false},
        {(const void *)glf.DrawElementsInstancedBaseVertex, "glDrawElementsInstancedBaseVertex",
         false},
        {(const void *)glf.Enablei, "glEnablei", false},
        {(const void *)glf.Disablei, "glDisablei", false},
        {(const void *)glf.BlendFuncSeparatei, "glBlendFuncSeparatei", false},
        {(const void *)glf.BlendEquationSeparatei, "glBlendEquationSeparatei", false},
        {(const void *)glf.ColorMaski, "glColorMaski", false},
    };

    size_t len = 0;
    missing[0] = '\0';
    for (size_t i = 0; i < sizeof need / sizeof need[0]; i++) {
        if (!need[i].fn && !need[i].replaced && len < cap) {
            const int k = snprintf(missing + len, cap - len, "%s%s", len ? ", " : "", need[i].name);
            len += k > 0 ? (size_t)k : 0u;
        }
    }
    return len == 0;
}

static bool gl_check_version_es(void)
{
    if (!glf.GetString || !glf.GetIntegerv || !glf.GetStringi) {
        GL_LOG_DIRECT("the driver gives no glGetString, glGetIntegerv or glGetStringi");
        gl_note_offer(NULL);
        return false;
    }
    const char *version = gl_str(GL_VERSION);
    g_gl.major = gl_int(GL_MAJOR_VERSION);
    g_gl.minor = gl_int(GL_MINOR_VERSION);
    g_gl.core = false; /* no profile mask on OpenGL ES */
    GL_LOG_DIRECT("driver: OpenGL ES version \"%s\", vendor \"%s\", renderer \"%s\", GLSL \"%s\"; "
                  "context made: OpenGL ES %d.%d (asked for %s)",
                  version, gl_str(GL_VENDOR), gl_str(GL_RENDERER),
                  gl_str(GL_SHADING_LANGUAGE_VERSION), g_gl.major, g_gl.minor,
                  g_gl.refused32 ? "3.2, refused, then 3.1" : "3.2");
    if (!gl_software_ok("opengles")) {
        return false;
    }
    if (!gl_version_at_least(3, 1)) {
        GL_LOG("OpenGL ES 3.2, or 3.1 with the extensions docs/port/BACKENDS.md lists, is needed; "
               "this driver offers %s (%s)",
               version, gl_str(GL_RENDERER));
        gl_note_offer(version);
        return false;
    }
    GLint vs = gl_int(GL_MAX_VERTEX_SHADER_STORAGE_BLOCKS);
    const char *fakeVs = getenv(GL_FAKE_VERTEX_SSBO_ENV);
    if (fakeVs && fakeVs[0]) {
        vs = (GLint)atoi(fakeVs);
    }
    gl_vertex_blocks_switch(&vs); /* ICO_RHI_GL_VERTEX_BLOCKS=0 (a release candidate's A/B) */
    GlEsFacts facts;
    memset(&facts, 0, sizeof facts);
    facts.major = g_gl.major;
    facts.minor = g_gl.minor;
    facts.hasExt = gl_es_has_ext;
    facts.vertexStorageBlocks = vs;
    facts.storageBindings = gl_int(GL_MAX_SHADER_STORAGE_BUFFER_BINDINGS);
    facts.version = version;
    facts.renderer = gl_str(GL_RENDERER);
    gl_es_needs_judge(&facts, &s_esNeeds);
    GL_LOG_DIRECT("%s", s_esNeeds.line);
    if (!s_esNeeds.ok) {
        GL_LOG_DIRECT("%s", s_esNeeds.refusal);
        rhi_start_note("opengles", "%s", s_esNeeds.note);
        return false;
    }
    char missing[384];
    if (!gl_es_entries_present(missing, sizeof missing)) {
        GL_LOG_DIRECT("OpenGL ES %d.%d context: refused: the driver lists the extensions but "
                      "gives no %s; it offers %s (%s)",
                      g_gl.major, g_gl.minor, missing, version, gl_str(GL_RENDERER));
        rhi_start_note("opengles", "the graphics driver lacks a part of OpenGL ES the game needs "
                                   "(the log names it)");
        return false;
    }
    g_gl.vertexStorageBlocks = vs;
    /* the replacements for what the device lacks (gl_es_fall.c), a line
       each */
    const unsigned fall =
        (s_esNeeds.item[GL_ES_NOPERSPECTIVE].how == GL_ES_HOW_REPLACED ? GL_ES_FALL_NOPERSPECTIVE
                                                                       : 0u) |
        (s_esNeeds.item[GL_ES_VERTEX_STORAGE].how == GL_ES_HOW_REPLACED ? GL_ES_FALL_VERTEX_BLOCKS
                                                                        : 0u) |
        (s_esNeeds.item[GL_ES_BUFFER_STORAGE].how == GL_ES_HOW_REPLACED ? GL_ES_FALL_BUFFER_COPIES
                                                                        : 0u);
    if (!gl_es_fall_start(fall)) {
        return false;
    }
    g_gl.hasReadDepth = s_esNeeds.item[GL_ES_DEPTH_READ].how == GL_ES_HOW_EXT;
    g_gl.esGpuShader5 = s_esNeeds.item[GL_ES_PRECISE].how == GL_ES_HOW_EXT
                            ? s_esNeeds.item[GL_ES_PRECISE].ext
                            : NULL;
    g_gl.hasTextureBarrier = false;
    g_gl.hasInterlock = false;
    g_gl.hasMultiBind = false;
    g_gl.hasAnisotropy = gl_es_has(GL_ES_ANISOTROPY);
    g_gl.hasTimerQuery = gl_es_has(GL_ES_TIMESTAMPS) && glf.QueryCounter && glf.GetQueryObjectui64v;
    g_gl.hasS3tc = g_gl.hasBptc = gl_es_has(GL_ES_BC);
    snprintf(g_gl.adapterName, sizeof(g_gl.adapterName), "%s", gl_str(GL_RENDERER));
    snprintf(g_gl.versionText, sizeof(g_gl.versionText), "%s", version);
    snprintf(g_gl.driverText, sizeof(g_gl.driverText), "%s %s", gl_str(GL_RENDERER), version);
    return true;
}

static void gl_fill_limits_es(RhiLimits *o)
{
    o->vertexStorageBlocks = g_gl.vertexStorageBlocks > 0 ? (uint32_t)g_gl.vertexStorageBlocks : 0u;
    o->provokingLast = true; /* no glProvokingVertex on OpenGL ES */
    o->sampleRateShading = gl_es_has(GL_ES_SAMPLE_VARIABLES);
    o->uintView = gl_es_has(GL_ES_TEXTURE_VIEW) && glf.TextureView;
    o->stencilView = o->uintView;
    o->fragmentInterlock = false;
    o->bcTextures = g_gl.hasS3tc && g_gl.hasBptc;
    o->robustText = "off (OpenGL ES)";
    /* the phone GPUs' vendor ids feed the device table's identity: a
       tile-based vendor's takes the tiler rows (rhi_device_table.c
       tile-vendors, other-tiler: the tile-based profile class), RhiLimits
       .tiler set from the table's TILER (gl_device_table) */
    o->tiler = false;
}

/* rhi_gl.h: the tests' check of the OpenGL ES depth read */
uint32_t rhi_gl_es_depth_draws(void)
{
    return g_gl.esDepthDraws;
}

bool rhi_gl_es_reads_depth(void)
{
    return g_gl.hasReadDepth;
}

/* RhiLimits.stencilView where the API offers it, held to the probe
 * (gl_resource.c gl_stencil_view_probe): a driver that refuses a view of a
 * depth-stencil texture, or its stencil mode, keeps the seven draws of the
 * shadow count (rd_profile.c shadowOne) from the start, with the refusing
 * step and its error named once, and no GL error is left for a texture's
 * creation to report */
static void gl_stencil_view_limit(RhiLimits *o)
{
    if (!o->stencilView) {
        gl_stencil_mode_limit(o, "no texture view extension");
        return;
    }
    char why[200];
    o->stencilView = gl_stencil_view_probe(why, sizeof why);
    if (!o->stencilView) {
        if (gl_profile_es()) {
            gl_stencil_mode_limit(o, why);
            return;
        }
        GL_LOG_DIRECT("stencil view: off: %s; the shadow count takes the seven stencil-tested "
                      "draws (the same picture)",
                      why);
    } else if (gl_profile_es()) {
        GL_LOG_DIRECT("stencil view: on (a view of a depth-stencil texture in the stencil mode "
                      "made and dropped at the start)");
    }
}

/* the tests' ICO_GL_FAKE_VENDOR_ID=<hex id> (OpenGL ES alone): the identity's
 * vendor id replaced, so llvmpipe takes a phone vendor's device-table rows
 * (the tile-based profile on 0x5143) and its pictures are compared with the
 * OpenGL column's; named on the OpenGL ES device line */
static bool gl_fake_vendor_on(void)
{
    const char *e = getenv("ICO_GL_FAKE_VENDOR_ID");
    return gl_profile_es() && e && e[0];
}

static void gl_fake_vendor(RhiLimits *o)
{
    if (gl_fake_vendor_on()) {
        o->vendorId = (uint32_t)strtoul(getenv("ICO_GL_FAKE_VENDOR_ID"), NULL, 16);
    }
}

/* OpenGL ES: the extensions the shaders' ES texts name under #if or with
 * require, as the driver lists them (the Adreno 640's self-tests failed in
 * modules with and without GL_EXT_control_flow_attributes' loop and branch
 * hints, rc6: which form each module compiled in is this line's answer) */
static void gl_es_text_exts_note(void)
{
    if (!gl_profile_es()) {
        return;
    }
    static const char *const kExt[] = {"GL_EXT_control_flow_attributes",
                                       "GL_EXT_blend_func_extended",
                                       "GL_EXT_shader_io_blocks",
                                       "GL_EXT_texture_buffer",
                                       "GL_OES_shader_image_atomic",
                                       "GL_EXT_shader_framebuffer_fetch",
                                       "GL_NV_shader_noperspective_interpolation"};
    char line[400];
    size_t n = 0;
    for (size_t i = 0; i < sizeof kExt / sizeof kExt[0] && n < sizeof line; i++) {
        const int k = snprintf(line + n, sizeof line - n, "%s%s %s", i ? ", " : "", kExt[i],
                               gl_has_extension(kExt[i]) ? "yes" : "no");
        n += k > 0 ? (size_t)k : 0u;
    }
    GL_LOG("OpenGL ES shader text extensions offered: %s", line);
}

/* rhi.h; timed as a query (gl_cmd.c gl_calls_picture) */
void rhi_cmd_write_timestamp(RhiCommandList cl, uint32_t index)
{
    gl_passes_stamp();
    const uint64_t t = gl_calls_begin();
    gl_write_timestamp_body(cl, index);
    gl_calls_end(GL_CALL_QUERY, t);
}

/* RhiLimits.vertexStores on OpenGL ES: OpenGL ES 3.1 lets a vertex shader
 * write a storage block where GL_MAX_VERTEX_SHADER_STORAGE_BLOCKS is above
 * 0; the record's store builds name 3 in the vertex stage (t0 vu_stream, t5
 * vu_ring, u6 vu_rec_out at the points of gl_es_bind.h, the 4 storage
 * bindings ES 3.1 guarantees), the count of GL_ES_VERTEX_STORAGE_NEEDED.  Off
 * where the vertex blocks are replaced by textures (gl_es_fall.c: a written
 * block has no texture form), where the device names fewer, and under the
 * tests' ICO_GL_FAKE_NO_VERTEX_STORES=1; the why in vertexStoresOff, logged
 * once a start */
static void gl_es_vertex_stores(RhiLimits *o)
{
    static char why[160];
    const GLint bindings = gl_int(GL_MAX_SHADER_STORAGE_BUFFER_BINDINGS);
    why[0] = '\0';
    if (gl_env_on("ICO_GL_FAKE_NO_VERTEX_STORES")) {
        snprintf(why, sizeof why, "OpenGL ES: ICO_GL_FAKE_NO_VERTEX_STORES");
    } else if (g_gl.esFall & GL_ES_FALL_VERTEX_BLOCKS) {
        snprintf(why, sizeof why,
                 "OpenGL ES: the vertex storage blocks replaced by textures (%d of %u)",
                 g_gl.vertexStorageBlocks, (unsigned)GL_ES_VERTEX_STORAGE_NEEDED);
    } else if (g_gl.vertexStorageBlocks < (GLint)GL_ES_VERTEX_STORAGE_NEEDED) {
        snprintf(why, sizeof why, "OpenGL ES: vertex storage blocks %d (%u needed)",
                 g_gl.vertexStorageBlocks, (unsigned)GL_ES_VERTEX_STORAGE_NEEDED);
    } else if (bindings < (GLint)GL_ES_STORAGE_POINT_COUNT) {
        snprintf(why, sizeof why, "OpenGL ES: storage bindings %d (%u needed)", (int)bindings,
                 (unsigned)GL_ES_STORAGE_POINT_COUNT);
    }
    o->vertexStores = why[0] == '\0';
    o->vertexStoresOff = o->vertexStores ? NULL : why;
    GL_LOG_DIRECT("vertex stores on OpenGL ES: %s (vertex storage blocks %d, %u needed; storage "
                  "bindings %d)",
                  o->vertexStores ? "on: the VU record written by the vertex shaders" : why,
                  g_gl.vertexStorageBlocks, (unsigned)GL_ES_VERTEX_STORAGE_NEEDED, (int)bindings);
}

/* OpenGL ES: the extensions that would let a pass read its own attachments
 * in place on a tile-based GPU (the colour, the depth and the stencil by
 * framebuffer fetch), view a packed depth-stencil's stencil, keep a pass in
 * tile memory across a flush, or render multisampled into a single-sampled
 * texture, as the driver lists them: what of Vulkan's in-place reads
 * (the fog in place, the stencil view of the shadow count, the read-only
 * depth pass) this device could take on OpenGL ES (docs/port/BACKENDS.md
 * "OpenGL ES: the passes after list 0") */
static void gl_es_tile_exts_note(void)
{
    if (!gl_profile_es()) {
        return;
    }
    static const char *const kExt[] = {"GL_EXT_shader_framebuffer_fetch",
                                       "GL_EXT_shader_framebuffer_fetch_non_coherent",
                                       "GL_ARM_shader_framebuffer_fetch",
                                       "GL_ARM_shader_framebuffer_fetch_depth_stencil",
                                       "GL_QCOM_shader_framebuffer_fetch_noncoherent",
                                       "GL_QCOM_shader_framebuffer_fetch_rate",
                                       "GL_QCOM_tiled_rendering",
                                       "GL_QCOM_frame_extrapolation",
                                       "GL_EXT_shader_pixel_local_storage",
                                       "GL_EXT_shader_pixel_local_storage2",
                                       "GL_OES_texture_view",
                                       "GL_EXT_texture_view",
                                       "GL_OES_texture_stencil8",
                                       "GL_EXT_multisampled_render_to_texture",
                                       "GL_EXT_multisampled_render_to_texture2",
                                       "GL_EXT_discard_framebuffer",
                                       "GL_QCOM_render_shared_exponent",
                                       "GL_EXT_depth_clamp"};
    char line[1100];
    size_t n = 0;
    for (size_t i = 0; i < sizeof kExt / sizeof kExt[0] && n < sizeof line; i++) {
        const int k = snprintf(line + n, sizeof line - n, "%s%s %s", i ? ", " : "", kExt[i],
                               gl_has_extension(kExt[i]) ? "yes" : "no");
        n += k > 0 ? (size_t)k : 0u;
    }
    GLint count = 0;
    glf.GetIntegerv(GL_NUM_EXTENSIONS, &count);
    GL_LOG("OpenGL ES tile extensions offered (%d extensions in all): %s", (int)count, line);
}

/* OpenGL ES without a view of a depth-stencil storage (no
 * GL_EXT_texture_view or GL_OES_texture_view, or a driver that refuses the
 * view): the stencil read through the texture itself, its
 * GL_DEPTH_STENCIL_TEXTURE_MODE (core in OpenGL ES 3.1) switched to
 * GL_STENCIL_INDEX where a draw binds its stencil and back where one binds
 * its depth (gl_cmd.c gl_ds_mode), held to the start's probe
 * (gl_resource.c gl_stencil_mode_probe).  RhiLimits.stencilView on: the
 * shadow count's one draw where the renderer's check finds it equal to
 * the seven draws (rd_shadow_selftest.c), the Vulkan backend's count (the
 * Adreno 640 under Vulkan: the count's own pass 0.01 ms with no draws,
 * against the seven draws' full-size pass and its reduction under OpenGL
 * ES, rc16).  ICO_RHI_GL_STENCIL_MODE=0 (a release candidate's switch)
 * keeps the seven draws */
static void gl_stencil_mode_limit(RhiLimits *o, const char *noView)
{
    o->stencilView = false;
    g_gl.stencilByMode = false;
    if (!gl_profile_es()) {
        return;
    }
    const char *e = getenv("ICO_RHI_GL_STENCIL_MODE");
    if (e && strcmp(e, "0") == 0) {
        GL_LOG_DIRECT("stencil view: off (%s; the texture's own stencil mode switched off by "
                      "ICO_RHI_GL_STENCIL_MODE=0): the shadow count takes the seven "
                      "stencil-tested draws (the same picture)",
                      noView);
        return;
    }
    char why[200];
    if (!gl_stencil_mode_probe(why, sizeof why)) {
        GL_LOG_DIRECT("stencil view: off (%s; the texture's own stencil mode: %s): the shadow "
                      "count takes the seven stencil-tested draws (the same picture)",
                      noView, why);
        return;
    }
    o->stencilView = true;
    g_gl.stencilByMode = true;
    GL_LOG_DIRECT("stencil view: on by the texture's own mode (%s: GL_DEPTH_STENCIL_TEXTURE_MODE "
                  "switched to the stencil index where a draw reads the stencil, back to the "
                  "depth where one reads the depth, probed at the start)",
                  noView);
}

/* ICO_RHI_GL_VERTEX_BLOCKS=0 (a release candidate's A/B; ICO_GL_FAKE_VERTEX_SSBO=0 is the
 * tests' form of the same): the context's vertex shader storage blocks taken as 0, so the
 * vertex shaders read their storage through vertex textures (gl_es_fall.c, the
 * rd_*_gles_vertex_blocks twins: the same bytes) and the VU record is drawn into render
 * targets and copied (no vertex stores): the draws after the record read it through a
 * texture, not a storage block, and no glMemoryBarrier orders the record */
static void gl_vertex_blocks_switch(GLint *vs)
{
    const char *e = getenv("ICO_RHI_GL_VERTEX_BLOCKS");
    if (e && strcmp(e, "0") == 0) {
        GL_LOG_DIRECT("ICO_RHI_GL_VERTEX_BLOCKS=0: the vertex shaders' storage blocks taken as 0 "
                      "(%d offered): their storage read through vertex textures, the VU record "
                      "drawn into render targets",
                      (int)*vs);
        *vs = 0;
    }
}

/* OpenGL ES: the VU pre-pass off by default (RhiLimits.vuPrepassOff, the
 * renderer's line "VU pre-pass: off by the device table (<this>)").
 * Measured on the Adreno 640 at the title: 26.6 fps and 37.0 ms of GPU time
 * a picture without it, 19.0 fps and 51.7 ms with it (the render thread 16
 * ms against 47): the main draws that read the record cost about 29 ms in
 * list 0 there against 10 ms evaluating the VU program themselves, whether
 * the record is read as a storage block or a buffer texture, stored by the
 * vertex shaders or drawn into render targets.  ICO_RD_VU_PREPASS=1 (a
 * release candidate's measurement) or =on ([dev] vu_prepass = true) draws
 * with it */
static void gl_es_prepass_limit(RhiLimits *o)
{
    const char *e = getenv("ICO_RD_VU_PREPASS");
    if (e && (strcmp(e, "1") == 0 || strcmp(e, "on") == 0)) {
        return;
    }
    o->vuPrepassOff = "OpenGL ES: off by default, the main draws that read the record measured "
                      "slower than without it: the Adreno 640's title 26.6 fps without it, 19.0 "
                      "with it; ICO_RD_VU_PREPASS=1 draws with it";
}

/* RhiLimits.localRead on OpenGL ES: the framebuffer fetch's reads, held to
 * gl_es_local.c's self-test; the line says which and why */
static void gl_es_local_read_limit(RhiLimits *o)
{
    char why[200];
    o->localRead = gl_es_local_read_test(why, sizeof why);
    if (o->localRead) {
        GL_LOG_DIRECT("local read: on (the pass's colour by GL_EXT_shader_framebuffer_fetch, "
                      "its depth by GL_ARM_shader_framebuffer_fetch_depth_stencil, %s; "
                      "self-test passed: %s and the depth's bits the same on 64 texels; "
                      "ICO_RHI_GL_LOCAL_READ=0 draws without it)",
                      g_gl.localNonCoherent
                          ? "non-coherent (ICO_RHI_GL_LOCAL_READ=noncoherent): "
                            "GL_QCOM_shader_framebuffer_fetch_noncoherent, "
                            "glFramebufferFetchBarrierQCOM at each local read barrier"
                          : "coherent: no barrier",
                      g_gl.localNonCoherent ? "two colour reads in two draws, a barrier before each"
                                            : "two colour reads in one draw");
    } else {
        GL_LOG_DIRECT("local read: off (%s): the passes' own reads through snapshots and copies",
                      why);
    }
}
