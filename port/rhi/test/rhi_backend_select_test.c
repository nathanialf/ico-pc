/* rhi_backend_select_test.c: the dispatcher's backend selection
 * (port/rhi/rhi_backend.c) over fake backend tables, CPU only, no device,
 * no SDL.  Compiled twice (port/rhi/CMakeLists.txt): with every backend's
 * ICO_RHI_HAVE_* defined (ctest rhi_backend_select) and with OpenGL ES
 * alone (rhi_backend_select_es_only).
 *
 *  - the linked names in the dispatcher's order, OpenGL ES ("opengles")
 *    last;
 *  - every kind's log name ("OpenGL ES" for RHI_BACKEND_OPENGL_ES) and
 *    rhi_backend_is_gl (OpenGL and OpenGL ES, nothing else);
 *  - "opengles", "gles" in any case select the OpenGL library's ES table:
 *    its profile set to ES (rhi_gl_set_profile, faked here as the library
 *    does it) and rhi_backend() RHI_BACKEND_OPENGL_ES; "opengl"/"gl" set it
 *    back;
 *  - no automatic path selects OpenGL ES: the first call without a
 *    selection, rhi_create_backend(NULL) and "" after ES was selected,
 *    ICO_RHI_BACKEND naming nothing linked; names that are not linked
 *    ("opengl es", "gles2", "es", "") change nothing; with OpenGL ES alone
 *    the default is refused (false) rather than ES;
 *  - an OpenGL ES start that fails without a reason of its own notes
 *    "OpenGL ES: it did not start." for the failed-start box
 *    (rhi_start_note.c).
 *
 * Prints `rhi_backend_select_test: ok` and exits 0, or names each failure
 * and exits 1. */
#include "../rhi_backend.h"
#include "../rhi_start_note.h"
#include "../gl/rhi_gl.h"
#include <stdio.h>
#include <stdlib.h>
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

/* ---------------------------------------------------- the fake backends */

static bool s_profileEs;
static int s_profileCalls;
static char s_inited[16]; /* the table whose init ran last */

void rhi_gl_set_profile(bool es)
{
    s_profileEs = es;
    s_profileCalls++;
}

void rhi_gl_release_leftovers(const char *when)
{
    (void)when;
}

uint32_t rhi_gl_left_in_driver(const void *window, bool *holdsWindow)
{
    (void)window;
    if (holdsWindow) {
        *holdsWindow = false;
    }
    return 0;
}

/* the state picture's read by the library's compile thread: none here */
bool rhi_gl_read_later_ok(void)
{
    return false;
}

bool rhi_gl_read_later(uint32_t texture, uint32_t w, uint32_t h)
{
    (void)texture;
    (void)w;
    (void)h;
    return false;
}

int rhi_gl_read_later_take(uint8_t **rgba, double *ms)
{
    (void)rgba;
    (void)ms;
    return -1;
}

void rhi_gl_read_later_drop(void) {}

static RhiBackendKind kindVk(void)
{
    return RHI_BACKEND_VULKAN;
}

static RhiBackendKind kindD3d12(void)
{
    return RHI_BACKEND_D3D12;
}

static RhiBackendKind kindD3d11(void)
{
    return RHI_BACKEND_D3D11;
}

/* the OpenGL library's rhi_backend: by its profile (gl_device.c) */
static RhiBackendKind kindGl(void)
{
    return s_profileEs ? RHI_BACKEND_OPENGL_ES : RHI_BACKEND_OPENGL;
}

static void noAdapter(const char *name)
{
    (void)name;
}

static bool initGl(const RhiDeviceDesc *desc)
{
    (void)desc;
    snprintf(s_inited, sizeof s_inited, "%s", s_profileEs ? "opengles" : "opengl");
    return false; /* no reason of its own: the dispatcher's note */
}

static bool initOther(const RhiDeviceDesc *desc)
{
    (void)desc;
    snprintf(s_inited, sizeof s_inited, "other");
    return false;
}

const RhiBackendTable rhi_backend_vk = {
    .name = "vulkan", .backend = kindVk, .set_adapter_wanted = noAdapter, .init = initOther};
const RhiBackendTable rhi_backend_d3d12 = {
    .name = "d3d12", .backend = kindD3d12, .set_adapter_wanted = noAdapter, .init = initOther};
const RhiBackendTable rhi_backend_d3d11 = {
    .name = "d3d11", .backend = kindD3d11, .set_adapter_wanted = noAdapter, .init = initOther};
/* the library's two tables share its entry points (gl_device.c) */
const RhiBackendTable rhi_backend_gl = {
    .name = "opengl", .backend = kindGl, .set_adapter_wanted = noAdapter, .init = initGl};
const RhiBackendTable rhi_backend_gles = {
    .name = "opengles", .backend = kindGl, .set_adapter_wanted = noAdapter, .init = initGl};

/* ------------------------------------------------------------ the checks */

static void envSet(const char *v)
{
#if defined(_WIN32)
    _putenv_s("ICO_RHI_BACKEND", v ? v : "");
#else
    if (v) {
        setenv("ICO_RHI_BACKEND", v, 1);
    } else {
        unsetenv("ICO_RHI_BACKEND");
    }
#endif
}

/* the names this compile links, in the dispatcher's order */
static const char *const kLinked[] = {
#ifdef ICO_RHI_HAVE_VK
    "vulkan",
#endif
#ifdef ICO_RHI_HAVE_D3D12
    "d3d12",
#endif
#ifdef ICO_RHI_HAVE_GL
    "opengl",
#endif
#ifdef ICO_RHI_HAVE_D3D11
    "d3d11",
#endif
#ifdef ICO_RHI_HAVE_GLES
    "opengles",
#endif
};
#define LINKED_N (sizeof kLinked / sizeof kLinked[0])

/* the first linked name that is not OpenGL ES: the default; NULL for none */
static const char *expectedDefault(void)
{
    for (size_t i = 0; i < LINKED_N; i++) {
        if (strcmp(kLinked[i], "opengles") != 0) {
            return kLinked[i];
        }
    }
    return NULL;
}

static RhiBackendKind kindOf(const char *name)
{
    return strcmp(name, "vulkan") == 0     ? RHI_BACKEND_VULKAN
           : strcmp(name, "d3d12") == 0    ? RHI_BACKEND_D3D12
           : strcmp(name, "d3d11") == 0    ? RHI_BACKEND_D3D11
           : strcmp(name, "opengles") == 0 ? RHI_BACKEND_OPENGL_ES
                                           : RHI_BACKEND_OPENGL;
}

static void testList(void)
{
    uint32_t i = 0;
    for (const char *n; (n = rhi_backend_name(i)) != NULL; i++) {
        CHECK(i < LINKED_N && strcmp(n, kLinked[i]) == 0, "name %u: %s (%s wanted)", i, n,
              i < LINKED_N ? kLinked[i] : "none");
    }
    CHECK(i == LINKED_N, "%u names listed, %u linked", i, (unsigned)LINKED_N);
#ifdef ICO_RHI_HAVE_GLES
    CHECK(i > 0 && strcmp(rhi_backend_name(i - 1), "opengles") == 0, "OpenGL ES is listed last");
#endif
}

static void testKinds(void)
{
    static const struct {
        RhiBackendKind k;
        const char *name;
        bool gl;
    } kKinds[] = {
        {RHI_BACKEND_VULKAN, "Vulkan", false}, {RHI_BACKEND_D3D12, "D3D12", false},
        {RHI_BACKEND_METAL, "Metal", false},   {RHI_BACKEND_OPENGL, "OpenGL", true},
        {RHI_BACKEND_D3D11, "D3D11", false},   {RHI_BACKEND_OPENGL_ES, "OpenGL ES", true},
    };

    for (size_t i = 0; i < sizeof kKinds / sizeof kKinds[0]; i++) {
        CHECK(strcmp(rhi_backend_kind_name(kKinds[i].k), kKinds[i].name) == 0,
              "kind %d named %s (%s wanted)", (int)kKinds[i].k, rhi_backend_kind_name(kKinds[i].k),
              kKinds[i].name);
        CHECK(rhi_backend_is_gl(kKinds[i].k) == kKinds[i].gl, "rhi_backend_is_gl(%s) %d",
              kKinds[i].name, (int)rhi_backend_is_gl(kKinds[i].k));
    }
    CHECK(RHI_BACKEND_OPENGL_ES == 5, "RHI_BACKEND_OPENGL_ES is 5 (the device table's value)");
}

/* name selects want (NULL: refused, the selection unchanged) */
static void selects(const char *name, const char *want)
{
    const bool ok = rhi_create_backend(name);
    if (want == NULL) {
        CHECK(!ok, "\"%s\" was selected", name ? name : "(null)");
        return;
    }
    CHECK(ok, "\"%s\" was refused", name ? name : "(null)");
    CHECK(rhi_backend() == kindOf(want), "\"%s\": kind %s, %s wanted", name ? name : "(null)",
          rhi_backend_kind_name(rhi_backend()), want);
}

static void testExplicit(void)
{
#ifdef ICO_RHI_HAVE_GLES
    static const char *const kEs[] = {"opengles", "gles", "GLES", "OpenGLES", "Gles"};
    for (size_t i = 0; i < sizeof kEs / sizeof kEs[0]; i++) {
        const int calls = s_profileCalls;
        selects(kEs[i], "opengles");
        CHECK(s_profileCalls == calls + 1 && s_profileEs, "\"%s\" set the ES profile", kEs[i]);
    }
#endif
#ifdef ICO_RHI_HAVE_GL
    selects("gl", "opengl");
    CHECK(!s_profileEs, "\"gl\" set the desktop profile back");
#ifdef ICO_RHI_HAVE_GLES
    selects("opengles", "opengles");
#endif
    selects("OpenGL", "opengl");
    CHECK(!s_profileEs, "\"OpenGL\" set the desktop profile back");
#endif
#ifdef ICO_RHI_HAVE_VK
    selects("vk", "vulkan");
#endif
}

static void testAutomatic(void)
{
    const char *def = expectedDefault();
    envSet(NULL);
    /* after OpenGL ES was chosen, no name: the default, never ES */
#ifdef ICO_RHI_HAVE_GLES
    selects("gles", "opengles");
#endif
    selects(NULL, def);
#ifdef ICO_RHI_HAVE_GLES
    selects("gles", "opengles");
#endif
    selects("", def);
    if (def != NULL) {
        CHECK(rhi_backend() != RHI_BACKEND_OPENGL_ES, "no name selected OpenGL ES");
    }
    /* ICO_RHI_BACKEND naming nothing linked: the default */
    envSet("bogus");
#ifdef ICO_RHI_HAVE_GLES
    selects("gles", "opengles");
#endif
    selects(NULL, def);
    envSet(NULL);
    /* names that are not linked change nothing */
    static const char *const kNot[] = {"opengl es", "gles2", "es", "glesx", "metal"};
#ifdef ICO_RHI_HAVE_VK
    selects("vulkan", "vulkan");
    for (size_t i = 0; i < sizeof kNot / sizeof kNot[0]; i++) {
        selects(kNot[i], NULL);
        CHECK(rhi_backend() == RHI_BACKEND_VULKAN, "\"%s\" changed the selection to %s", kNot[i],
              rhi_backend_kind_name(rhi_backend()));
    }
#else
    for (size_t i = 0; i < sizeof kNot / sizeof kNot[0]; i++) {
        selects(kNot[i], NULL);
    }
#endif
}

static void testStartNote(void)
{
#ifdef ICO_RHI_HAVE_GLES
    char notes[512];
    rhi_start_note_reset();
    selects("gles", "opengles");
    s_inited[0] = '\0';
    CHECK(!rhi_init(NULL), "the fake OpenGL ES started");
    CHECK(strcmp(s_inited, "opengles") == 0, "the library's init ran as %s", s_inited);
    CHECK(rhi_start_note_has("opengles"), "no note for opengles");
    rhi_start_note_text(notes, sizeof notes);
    CHECK(strcmp(notes, "OpenGL ES: it did not start.\n") == 0, "the note: %s", notes);
#endif
}

int main(void)
{
    envSet(NULL);
    /* the first call without a selection takes the default, never ES */
    const char *def = expectedDefault();
    if (def != NULL) {
        CHECK(rhi_backend() == kindOf(def), "the first call's kind %s, %s wanted",
              rhi_backend_kind_name(rhi_backend()), def);
    }
    testList();
    testKinds();
    testExplicit();
    testAutomatic();
    testStartNote();
    if (s_fail) {
        printf("rhi_backend_select_test: %d failure(s)\n", s_fail);
        return 1;
    }
    printf("rhi_backend_select_test: ok (%u backends linked)\n", (unsigned)LINKED_N);
    return 0;
}
