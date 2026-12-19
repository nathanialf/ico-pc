/* rhi_gl_es_needs_test.c: the OpenGL ES profile's pure parts on the CPU, on
 * every host (no GL, no SDL):
 *
 *  - the requirements (port/rhi/gl/gl_es_needs.c) on made-up devices: a full
 *    OpenGL ES 3.2 device in the style of an Adreno 640 (every item core or
 *    from the extension the backend takes), an OpenGL ES 3.1 device with
 *    every extension, the 3.1 device without each hard item in turn (the
 *    refusal line names it and only it, with its use; the note counts one),
 *    zero vertex storage blocks (ES lets a driver offer none), every hard
 *    item missing at once (each named in one line), issue 253's OpenGL ES
 *    3.2 device without clip control alone (the refusal says why nothing
 *    replaces it and names the way out), and a 3.1 device with
 *    GL_OES_gpu_shader5 only (precise taken from it, and the 3.1 rewrite of
 *    gl_glsl.c writes that extension's #extension line: ESGLSL's open item);
 *  - the read-back plans and the CPU narrowing (gl_es_pixels.c) for every
 *    colour format of the backend's table, tight and wide, with the halves
 *    of RGBA16F and the BGRA swap;
 *  - the varyings' pairing (gl_es_iface.c): the translator's declarations
 *    listed, a pair's differences, the padded text.
 *
 * Prints `rhi_gl_es_needs_test: ok` and exits 0, or names each failure and
 * exits 1. */
#include "gl/gl_es_iface.h"
#include "gl/gl_es_needs.h"
#include "gl/gl_es_pixels.h"
#include "gl/gl_glsl.h"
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

/* ------------------------------------------------------- the devices */
typedef struct Device {
    const char *const *exts; /* NULL-terminated */
    const char *hidden;      /* one name answered no ("" none) */
} Device;

static bool hasExt(const char *name, void *user)
{
    const Device *d = user;
    if (d->hidden && strcmp(name, d->hidden) == 0) {
        return false;
    }
    for (const char *const *e = d->exts; *e; e++) {
        if (strcmp(*e, name) == 0) {
            return true;
        }
    }
    return false;
}

/* the extensions an OpenGL ES 3.2 driver of an Adreno 640's class lists
   among the ones the backend reads (made up for the test, not a driver's
   dump) */
static const char *const s_full32[] = {"GL_NV_shader_noperspective_interpolation",
                                       "GL_EXT_clip_control",
                                       "GL_EXT_buffer_storage",
                                       "GL_EXT_texture_view",
                                       "GL_EXT_blend_func_extended",
                                       "GL_EXT_disjoint_timer_query",
                                       "GL_EXT_texture_filter_anisotropic",
                                       NULL};

/* every extension a 3.1 device needs for each item */
static const char *const s_all31[] = {"GL_NV_shader_noperspective_interpolation",
                                      "GL_EXT_gpu_shader5",
                                      "GL_EXT_clip_control",
                                      "GL_EXT_buffer_storage",
                                      "GL_EXT_copy_image",
                                      "GL_EXT_draw_elements_base_vertex",
                                      "GL_EXT_draw_buffers_indexed",
                                      "GL_EXT_color_buffer_half_float",
                                      "GL_EXT_texture_view",
                                      "GL_OES_sample_variables",
                                      "GL_EXT_blend_func_extended",
                                      "GL_EXT_disjoint_timer_query",
                                      "GL_NV_read_depth",
                                      "GL_OES_viewport_array",
                                      "GL_EXT_texture_compression_s3tc",
                                      "GL_EXT_texture_compression_bptc",
                                      "GL_KHR_debug",
                                      "GL_EXT_texture_filter_anisotropic",
                                      NULL};

static GlEsFacts facts(int major, int minor, const Device *d, int vertexBlocks)
{
    GlEsFacts f;
    memset(&f, 0, sizeof f);
    f.major = major;
    f.minor = minor;
    f.hasExt = hasExt;
    f.user = (void *)d;
    f.vertexStorageBlocks = vertexBlocks;
    f.storageBindings = 24;
    f.version = major == 3 && minor == 2 ? "OpenGL ES 3.2 V@415.0" : "OpenGL ES 3.1 test";
    f.renderer = "Adreno (TM) 640";
    return f;
}

static void fullDevices(void)
{
    static GlEsNeeds n;
    const Device a640 = {s_full32, NULL};
    GlEsFacts f = facts(3, 2, &a640, 16);
    gl_es_needs_judge(&f, &n);
    CHECK(n.ok && n.missingHard == 0, "3.2: refused: %s", n.refusal);
    CHECK(n.refusal[0] == '\0' && n.note[0] == '\0', "3.2: a refusal written");
    CHECK(n.item[GL_ES_PRECISE].how == GL_ES_HOW_CORE, "3.2: precise %d",
          n.item[GL_ES_PRECISE].how);
    CHECK(n.item[GL_ES_COPY_IMAGE].how == GL_ES_HOW_CORE, "3.2: copy image");
    CHECK(n.item[GL_ES_CLIP_CONTROL].how == GL_ES_HOW_EXT &&
              strcmp(n.item[GL_ES_CLIP_CONTROL].ext, "GL_EXT_clip_control") == 0,
          "3.2: clip control");
    CHECK(n.item[GL_ES_VERTEX_STORAGE].how == GL_ES_HOW_LIMIT &&
              n.item[GL_ES_VERTEX_STORAGE].value == 16,
          "3.2: vertex storage");
    CHECK(n.item[GL_ES_DEPTH_READ].how == GL_ES_HOW_REPLACED, "3.2: depth read not replaced");
    CHECK(n.item[GL_ES_BC].how == GL_ES_HOW_OFF, "3.2: BC without the extensions");
    CHECK(n.item[GL_ES_PROVOKING_VERTEX].how == GL_ES_HOW_REPLACED, "3.2: provoking vertex");
    static const char head[] = "OpenGL ES 3.2 requirements: noperspective varyings "
                               "GL_NV_shader_noperspective_interpolation; precise core; ";
    CHECK(strncmp(n.line, head, sizeof head - 1) == 0, "3.2 line: %s", n.line);
    CHECK(strstr(n.line, "; verdict: every hard requirement met") != NULL, "3.2 line: %s", n.line);
    CHECK(strstr(n.line, "BC textures off (texture packs decoded)") != NULL, "3.2 line: %s",
          n.line);

    const Device all31 = {s_all31, NULL};
    f = facts(3, 1, &all31, 4);
    gl_es_needs_judge(&f, &n);
    CHECK(n.ok, "3.1: refused: %s", n.refusal);
    CHECK(n.item[GL_ES_PRECISE].how == GL_ES_HOW_EXT &&
              strcmp(n.item[GL_ES_PRECISE].ext, "GL_EXT_gpu_shader5") == 0,
          "3.1: precise");
    CHECK(n.item[GL_ES_DEPTH_READ].how == GL_ES_HOW_EXT, "3.1: depth read");
    CHECK(n.item[GL_ES_BC].how == GL_ES_HOW_EXT, "3.1: BC");
    CHECK(n.item[GL_ES_DEBUG].how == GL_ES_HOW_EXT, "3.1: debug");
    CHECK(strstr(n.line, "OpenGL ES 3.1 requirements: ") == n.line, "3.1 line: %s", n.line);
}

static void eachHardMissing(void)
{
    static GlEsNeeds n;
    unsigned hardSeen = 0;
    for (int i = 0; i < GL_ES_ITEM_COUNT; i++) {
        if (!gl_es_item_hard((GlEsItem)i)) {
            continue;
        }
        hardSeen++;
        const char *name = gl_es_item_name((GlEsItem)i);
        GlEsFacts f;
        Device d = {s_all31, NULL};
        if (i == GL_ES_STORAGE_BINDINGS) {
            f = facts(3, 1, &d, 4);
            f.storageBindings = GL_ES_STORAGE_BINDINGS_NEEDED - 1;
        } else {
            /* every extension that gives the item hidden: the first one the
               table tries and, for the items with two, the second */
            static const char *const second[][2] = {
                {"GL_EXT_gpu_shader5", "GL_OES_gpu_shader5"},
                {"GL_EXT_copy_image", "GL_OES_copy_image"},
                {"GL_EXT_draw_elements_base_vertex", "GL_OES_draw_elements_base_vertex"},
                {"GL_EXT_draw_buffers_indexed", "GL_OES_draw_buffers_indexed"},
                {"GL_EXT_color_buffer_half_float", "GL_EXT_color_buffer_float"},
            };
            static const char *const only[] = {
                [GL_ES_CLIP_CONTROL] = "GL_EXT_clip_control",
                [GL_ES_PRECISE] = "GL_EXT_gpu_shader5",
                [GL_ES_COPY_IMAGE] = "GL_EXT_copy_image",
                [GL_ES_BASE_VERTEX] = "GL_EXT_draw_elements_base_vertex",
                [GL_ES_INDEXED_BLEND] = "GL_EXT_draw_buffers_indexed",
                [GL_ES_HALF_FLOAT_TARGETS] = "GL_EXT_color_buffer_half_float",
            };
            d.hidden = (size_t)i < sizeof only / sizeof only[0] ? only[i] : NULL;
            CHECK(d.hidden != NULL, "no extension named for hard item %s", name);
            f = facts(3, 1, &d, 4);
            (void)second; /* s_all31 lists the first of each pair only */
        }
        gl_es_needs_judge(&f, &n);
        CHECK(!n.ok && n.missingHard == 1, "%s missing: ok %d, %u missing", name, (int)n.ok,
              n.missingHard);
        CHECK(n.item[i].how == GL_ES_HOW_MISSING, "%s: how %d", name, (int)n.item[i].how);
        char want[160];
        snprintf(want, sizeof want, "the driver lacks 1 of the features the game needs: %s", name);
        CHECK(strstr(n.refusal, want) != NULL, "%s: refusal \"%s\"", name, n.refusal);
        CHECK(strstr(n.refusal, gl_es_item_use((GlEsItem)i)) != NULL, "%s: no use in \"%s\"", name,
              n.refusal);
        CHECK(strstr(n.refusal, "it offers OpenGL ES 3.1 test (Adreno (TM) 640)") != NULL,
              "%s: refusal \"%s\"", name, n.refusal);
        CHECK(strstr(n.note, "without 1 of the features") != NULL, "%s: note \"%s\"", name, n.note);
        CHECK(strstr(n.line, "verdict: refused") != NULL, "%s: line", name);
    }
    /* the hard list after the replacements (gl_es_fall.c): precise, copy
       image, base vertex, indexed blend, RGBA16F targets, storage bindings,
       and clip control (its replacement measured, not taken: BACKENDS.md) */
    CHECK(hardSeen == 7, "%u hard items (7 after the replacements)", hardSeen);
    static const GlEsItem replaced[] = {GL_ES_NOPERSPECTIVE, GL_ES_BUFFER_STORAGE,
                                        GL_ES_VERTEX_STORAGE};
    for (size_t r = 0; r < sizeof replaced / sizeof replaced[0]; r++) {
        CHECK(!gl_es_item_hard(replaced[r]), "%s still hard", gl_es_item_name(replaced[r]));
    }

    /* zero vertex storage blocks: the textures' replacement on a 3.2 device */
    const Device a640 = {s_full32, NULL};
    GlEsFacts f = facts(3, 2, &a640, 0);
    gl_es_needs_judge(&f, &n);
    CHECK(n.ok && n.item[GL_ES_VERTEX_STORAGE].how == GL_ES_HOW_REPLACED &&
              n.item[GL_ES_VERTEX_STORAGE].value == 0,
          "zero vertex storage blocks: %s", n.line);
    CHECK(strstr(n.line, "vertex storage blocks 0, replacement (3 needed): the data through "
                         "textures") != NULL,
          "line: %s", n.line);
    /* two: the same (the shaders that read three take the textures) */
    f = facts(3, 2, &a640, 2);
    gl_es_needs_judge(&f, &n);
    CHECK(n.ok && n.item[GL_ES_VERTEX_STORAGE].how == GL_ES_HOW_REPLACED, "two blocks: %s", n.line);

    /* the two extensions replaced: each away alone */
    static const struct {
        GlEsItem item;
        const char *ext, *said;
    } gone[] = {
        {GL_ES_NOPERSPECTIVE, "GL_NV_shader_noperspective_interpolation",
         "noperspective varyings replacement: "},
        {GL_ES_BUFFER_STORAGE, "GL_EXT_buffer_storage", "buffer storage replacement: "},
    };

    for (size_t g = 0; g < sizeof gone / sizeof gone[0]; g++) {
        Device d = {s_full32, gone[g].ext};
        f = facts(3, 2, &d, 16);
        gl_es_needs_judge(&f, &n);
        CHECK(n.ok && n.item[gone[g].item].how == GL_ES_HOW_REPLACED, "no %s: %s", gone[g].ext,
              n.line);
        CHECK(strstr(n.line, gone[g].said) != NULL, "no %s: line %s", gone[g].ext, n.line);
    }

    /* nothing at all: every hard item in one line */
    static const char *const none[] = {NULL};
    const Device bare = {none, NULL};
    f = facts(3, 1, &bare, 0);
    f.storageBindings = 0;
    gl_es_needs_judge(&f, &n);
    CHECK(!n.ok && n.missingHard == hardSeen, "bare 3.1: %u missing", n.missingHard);
    for (int i = 0; i < GL_ES_ITEM_COUNT; i++) {
        if (gl_es_item_hard((GlEsItem)i)) {
            CHECK(strstr(n.refusal, gl_es_item_name((GlEsItem)i)) != NULL, "bare 3.1: %s not named",
                  gl_es_item_name((GlEsItem)i));
        }
    }
    CHECK(strstr(n.refusal, "GL_EXT_copy_image or GL_OES_copy_image (core in OpenGL ES 3.2)") !=
              NULL,
          "bare 3.1: \"%s\"", n.refusal);
    for (size_t r = 0; r < sizeof replaced / sizeof replaced[0]; r++) {
        CHECK(n.item[replaced[r]].how == GL_ES_HOW_REPLACED, "bare 3.1: %s not replaced",
              gl_es_item_name(replaced[r]));
    }
    CHECK(n.item[GL_ES_TEXTURE_VIEW].how == GL_ES_HOW_OFF &&
              n.item[GL_ES_DEPTH_READ].how == GL_ES_HOW_REPLACED &&
              n.item[GL_ES_VIEWPORT].how == GL_ES_HOW_REPLACED,
          "bare 3.1: optional items");
}

/* Issue 253's device (a Mali-G31 handheld, driver g29p1): OpenGL ES 3.2
   with everything but GL_EXT_clip_control.  Refused for that one item; the
   refusal says why the backend has no replacement for it and names the way
   out (another Graphics API), and no other hard item carries a reason.  The
   reason's figure is checked against float arithmetic: a depth of the
   game's 3D range on a float depth buffer (gs_math.hlsli GS_ZSCALE_32F:
   Z about 2^24 times 2^-33, so 2^-9) steps 2^-32, and written as 2 d - 1
   for a -1 to 1 range it steps 2^-24, which is 2^-25 of depth: 128 times
   coarser. */
static void noClipControl(void)
{
    static GlEsNeeds n;
    const Device g31 = {s_full32, "GL_EXT_clip_control"};
    GlEsFacts f = facts(3, 2, &g31, 16);
    f.version = "OpenGL ES 3.2 v1.g29p1-12eac0";
    f.renderer = "Mali-G31";
    gl_es_needs_judge(&f, &n);
    CHECK(!n.ok && n.missingHard == 1, "no clip control: ok %d, %u missing", (int)n.ok,
          n.missingHard);
    CHECK(n.item[GL_ES_CLIP_CONTROL].how == GL_ES_HOW_MISSING, "no clip control: how %d",
          (int)n.item[GL_ES_CLIP_CONTROL].how);
    for (int i = 0; i < GL_ES_ITEM_COUNT; i++) {
        CHECK(i == GL_ES_CLIP_CONTROL || n.item[i].how != GL_ES_HOW_MISSING,
              "no clip control: %s missing too", gl_es_item_name((GlEsItem)i));
        CHECK((gl_es_item_why((GlEsItem)i) != NULL) == (i == GL_ES_CLIP_CONTROL), "a reason for %s",
              gl_es_item_name((GlEsItem)i));
    }
    const char *why = gl_es_item_why(GL_ES_CLIP_CONTROL);
    CHECK(why && strstr(why, "no replacement") != NULL && strstr(why, "128 times") != NULL,
          "no clip control: the reason \"%s\"", why ? why : "(null)");
    CHECK(why && strstr(n.refusal, why) != NULL, "no clip control: no reason in \"%s\"", n.refusal);
    CHECK(strstr(n.refusal, "clip control: GL_EXT_clip_control for the clip origin and the 0 to "
                            "1 depth range (no replacement") != NULL,
          "no clip control: refusal \"%s\"", n.refusal);
    CHECK(strstr(n.refusal, "it offers OpenGL ES 3.2 v1.g29p1-12eac0 (Mali-G31); the game needs "
                            "another Graphics API on this driver (Vulkan") != NULL,
          "no clip control: no way out in \"%s\"", n.refusal);
    CHECK(strlen(n.refusal) < 1000, "no clip control: the refusal is %zu characters",
          strlen(n.refusal));
    /* the figure, in float arithmetic (volatile: no wider intermediate): at
       2^-9 a float takes a step of 2^-32 and not of 2^-33; at 2 * 2^-9 - 1 it
       takes 2^-24 and not 2^-25, and half of that is 128 steps of the first */
    volatile float d = 0x1p-9f, ndc = 2.0f * 0x1p-9f - 1.0f;
    volatile float d1 = d + 0x1p-32f, d0 = d + 0x1p-33f;
    volatile float n1 = ndc + 0x1p-24f, n0 = ndc + 0x1p-25f;
    CHECK(d1 > d && d0 == d && n1 > ndc && n0 == ndc && (0x1p-24f / 2.0f) / 0x1p-32f == 128.0f,
          "the steps: depth %a %a, -1 to 1 %a %a", (double)d1, (double)d0, (double)n1, (double)n0);
}

/* ESGLSL's open item: a 3.1 device with GL_OES_gpu_shader5 only */
static void oesGpuShader5(void)
{
    static GlEsNeeds n;
    static const char *const exts[] = {"GL_NV_shader_noperspective_interpolation",
                                       "GL_OES_gpu_shader5",
                                       "GL_EXT_clip_control",
                                       "GL_EXT_buffer_storage",
                                       "GL_OES_copy_image",
                                       "GL_OES_draw_elements_base_vertex",
                                       "GL_OES_draw_buffers_indexed",
                                       "GL_EXT_color_buffer_float",
                                       NULL};
    const Device d = {exts, NULL};
    GlEsFacts f = facts(3, 1, &d, 3);
    gl_es_needs_judge(&f, &n);
    CHECK(n.ok, "OES only: refused: %s", n.refusal);
    CHECK(n.item[GL_ES_PRECISE].how == GL_ES_HOW_EXT &&
              strcmp(n.item[GL_ES_PRECISE].ext, "GL_OES_gpu_shader5") == 0,
          "OES only: precise from %s", n.item[GL_ES_PRECISE].ext ? n.item[GL_ES_PRECISE].ext : "-");
    const char src[] = "#version 320 es\nvoid main() { precise highp float a = 1.0; }\n";
    char *t = malloc(sizeof src);
    memcpy(t, src, sizeof src);
    unsigned needs = 0;
    bool rewritten = false;
    t = rhi_gl_glsl_es_for_device(t, 3, 1, n.item[GL_ES_PRECISE].ext, &needs, &rewritten);
    CHECK(t && rewritten && strncmp(t, "#version 310 es\n", 16) == 0, "OES only: rewrite");
    CHECK(t && strstr(t, "#extension GL_OES_gpu_shader5 : require") != NULL &&
              strstr(t, "GL_EXT_gpu_shader5") == NULL,
          "OES only: the text names %s", t ? t : "(null)");
    free(t);
}

/* ------------------------------------------------------- read-back */
enum {
    RED = 0x1903,
    RED_INTEGER = 0x8D94,
    RGBA = 0x1908,
    RGBA_INTEGER = 0x8D99,
    BGRA = 0x80E1,
    UNSIGNED_BYTE = 0x1401,
    UNSIGNED_SHORT = 0x1403,
    UNSIGNED_INT = 0x1405,
    FLOAT = 0x1406,
    HALF_FLOAT = 0x140B
};

static void pixels(void)
{
    /* the backend's colour formats (gl_resource.c s_formats): format, type,
       texel bytes, integer, and the read OpenGL ES gives without the
       implementation's pair */
    static const struct {
        const char *name;
        unsigned format, type;
        uint32_t texel;
        bool integer;
        GlEsPixWide wide;
    } k[] = {
        {"RGBA8", RGBA, UNSIGNED_BYTE, 4, false, GL_ES_PIX_TIGHT},
        {"RGBA8_UINT", RGBA_INTEGER, UNSIGNED_BYTE, 4, true, GL_ES_PIX_WORDS},
        {"R8", RED, UNSIGNED_BYTE, 1, false, GL_ES_PIX_BYTES},
        {"R8_UINT", RED_INTEGER, UNSIGNED_BYTE, 1, true, GL_ES_PIX_WORDS},
        {"R16_UINT", RED_INTEGER, UNSIGNED_SHORT, 2, true, GL_ES_PIX_WORDS},
        {"RGBA16F", RGBA, HALF_FLOAT, 8, false, GL_ES_PIX_FLOATS},
        {"BGRA8", BGRA, UNSIGNED_BYTE, 4, false, GL_ES_PIX_BYTES},
        {"R32_UINT", RED_INTEGER, UNSIGNED_INT, 4, true, GL_ES_PIX_WORDS},
        {"RGBA32_UINT", RGBA_INTEGER, UNSIGNED_INT, 16, true, GL_ES_PIX_TIGHT},
        {"RGBA16_UINT", RGBA_INTEGER, UNSIGNED_SHORT, 8, true, GL_ES_PIX_WORDS},
    };

    enum { W = 3, H = 2 };

    for (size_t i = 0; i < sizeof k / sizeof k[0]; i++) {
        const GlEsPixPlan p =
            gl_es_pix_plan(k[i].format, k[i].type, k[i].texel, k[i].integer, 0, 0);
        CHECK(p.wide == k[i].wide, "%s: plan %d, want %d", k[i].name, (int)p.wide, (int)k[i].wide);
        /* the implementation's own pair makes any read tight */
        const GlEsPixPlan own = gl_es_pix_plan(k[i].format, k[i].type, k[i].texel, k[i].integer,
                                               k[i].format, k[i].type);
        CHECK(own.wide == GL_ES_PIX_TIGHT && own.format == k[i].format && own.type == k[i].type,
              "%s: the implementation's pair not taken", k[i].name);
        /* the texture's bytes, the wide read the driver would give, narrowed
           back: the same bytes */
        uint8_t want[W * H * 16], wide[W * H * 16], got[W * H * 16 + 8];
        const uint32_t ch = p.channels, comp = k[i].texel / ch;
        for (uint32_t b = 0; b < W * H * k[i].texel; b++) {
            want[b] = (uint8_t)(29u * b + 7u * (uint32_t)i + 5u);
        }
        if (k[i].type == HALF_FLOAT) {
            for (uint32_t h = 0; h < W * H * 4; h++) {
                const uint16_t v = (uint16_t)((h & 1u ? 0x8000u : 0u) | (0x0400u + 977u * h));
                memcpy(want + 2 * h, &v, 2);
            }
        }
        memset(wide, 0xEE, sizeof wide);
        for (uint32_t t = 0; t < W * H; t++) {
            const uint8_t *s = want + t * k[i].texel;
            uint8_t *d = wide + t * p.readTexel;
            if (p.wide == GL_ES_PIX_TIGHT) {
                memcpy(d, s, k[i].texel);
            } else if (p.wide == GL_ES_PIX_BYTES) {
                const uint8_t rgba[4] = {k[i].format == BGRA ? s[2] : s[0], ch > 1 ? s[1] : 0u,
                                         k[i].format == BGRA ? s[0] : (ch > 1 ? s[2] : 0u),
                                         ch > 1 ? s[3] : 255u};
                memcpy(d, rgba, 4);
            } else if (p.wide == GL_ES_PIX_FLOATS) {
                for (uint32_t c = 0; c < 4; c++) {
                    uint16_t h;
                    memcpy(&h, s + 2 * c, 2);
                    /* the half's value as a float (normal halves here) */
                    const uint32_t sign = (uint32_t)(h & 0x8000u) << 16;
                    const uint32_t e = (h >> 10) & 0x1Fu, m = h & 0x3FFu;
                    const uint32_t bits = sign | ((e - 15u + 127u) << 23) | (m << 13);
                    memcpy(d + 4 * c, &bits, 4);
                }
            } else {
                for (uint32_t c = 0; c < 4; c++) {
                    uint32_t v = 0;
                    if (c < ch) {
                        memcpy(&v, s + comp * c, comp);
                    }
                    memcpy(d + 4 * c, &v, 4);
                }
            }
        }
        memset(got, 0xA5, sizeof got);
        gl_es_pix_narrow(&p, wide, (size_t)W * p.readTexel, W, H, got, (size_t)W * k[i].texel);
        CHECK(memcmp(got, want, (size_t)W * H * k[i].texel) == 0, "%s: narrowed bytes differ",
              k[i].name);
        CHECK(got[W * H * k[i].texel] == 0xA5, "%s: written past the rows", k[i].name);
    }
    /* halves: the specials and rounding */
    CHECK(gl_es_half_from_float(1.0f) == 0x3C00u, "half 1.0");
    CHECK(gl_es_half_from_float(-2.0f) == 0xC000u, "half -2.0");
    CHECK(gl_es_half_from_float(65504.0f) == 0x7BFFu, "half max");
    CHECK(gl_es_half_from_float(1.0e6f) == 0x7C00u, "half overflow");
    CHECK(gl_es_half_from_float(5.9604645e-8f) == 0x0001u, "half smallest subnormal");
    CHECK(gl_es_half_from_float(0.0f) == 0x0000u, "half 0");
    CHECK((gl_es_half_from_float(0.0f / 0.0f) & 0x7C00u) == 0x7C00u &&
              (gl_es_half_from_float(0.0f / 0.0f) & 0x3FFu) != 0,
          "half NaN");
    /* the BGRA upload swap */
    const uint8_t bgra[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    uint8_t rgba[8];
    gl_es_pix_swap_rb(bgra, 8, 2, 1, rgba, 8);
    CHECK(rgba[0] == 3 && rgba[1] == 2 && rgba[2] == 1 && rgba[3] == 4 && rgba[4] == 7 &&
              rgba[7] == 8,
          "BGRA swap");
}

/* ------------------------------------------------------- varyings */
static void varyings(void)
{
    static const char vs[] = "#version 320 es\n"
                             "#extension GL_NV_shader_noperspective_interpolation : require\n"
                             "\n"
                             "layout(location = 0) in vec3 in_var_POSITION;\n"
                             "layout(location = 0) noperspective out vec4 out_var_COLOR0;\n"
                             "layout(location = 1) flat out uvec4 out_var_TAG;\n"
                             "layout(location = 2) out vec2 out_var_TEXCOORD0;\n"
                             "uniform highp vec4 notOne;\n"
                             "void main() { gl_Position = vec4(in_var_POSITION, 1.0); }\n";
    static const char fs[] = "#version 320 es\n"
                             "precision highp float;\n"
                             "precision highp int;\n"
                             "\n"
                             "layout(location = 2) in highp vec2 in_var_TEXCOORD0;\n"
                             "layout(location = 3) flat in highp vec4 in_var_EXTRA;\n"
                             "layout(location = 0, index = 0) out highp vec4 o0;\n"
                             "layout(location = 0, index = 1) out highp vec4 o1;\n"
                             "void main() { o0 = vec4(in_var_TEXCOORD0, 0.0, 1.0); o1 = o0; }\n";
    GlEsVarying outs[GL_ES_IFACE_MAX], ins[GL_ES_IFACE_MAX];
    const int no = gl_es_iface_list(vs, true, outs, GL_ES_IFACE_MAX);
    const int ni = gl_es_iface_list(fs, false, ins, GL_ES_IFACE_MAX);
    CHECK(no == 3, "%d vertex outputs", no);
    CHECK(ni == 2, "%d fragment inputs", ni);
    if (no == 3 && ni == 2) {
        CHECK(outs[0].location == 0 && strcmp(outs[0].interp, "noperspective") == 0 &&
                  strcmp(outs[0].type, "vec4") == 0,
              "output 0");
        CHECK(outs[1].location == 1 && strcmp(outs[1].interp, "flat") == 0 &&
                  strcmp(outs[1].type, "uvec4") == 0,
              "output 1");
        CHECK(ins[0].location == 2 && gl_es_iface_differs(&outs[2], &ins[0]) == 0,
              "location 2 the same");
        CHECK(ins[1].location == 3 && strcmp(ins[1].interp, "flat") == 0, "input 3");
        GlEsVarying other = outs[2];
        memcpy(other.type, "vec3", 5);
        CHECK(gl_es_iface_differs(&other, &ins[0]) == 1, "type difference");
        other = outs[2];
        memcpy(other.interp, "flat", 5);
        CHECK(gl_es_iface_differs(&other, &ins[0]) == 2, "qualifier difference");
        /* the fragment text with locations 0 and 1 declared: the
           noperspective extension added after #version */
        char *pf = gl_es_iface_pad(fs, outs, 2, false);
        CHECK(pf != NULL, "padded fragment text");
        if (pf) {
            CHECK(strncmp(pf,
                          "#version 320 es\n#extension "
                          "GL_NV_shader_noperspective_interpolation : require\n",
                          78) == 0,
                  "fragment pad head: %s", pf);
            const char *a =
                strstr(pf, "layout(location = 0) noperspective in vec4 ico_es_pad_0;\n");
            const char *b = strstr(pf, "layout(location = 1) flat in uvec4 ico_es_pad_1;\n");
            const char *prec = strstr(pf, "precision highp int;\n");
            const char *first = strstr(pf, "layout(location = 2)");
            CHECK(a && b && prec && first && prec < a && b < first, "fragment pad places: %s", pf);
            GlEsVarying again[GL_ES_IFACE_MAX];
            CHECK(gl_es_iface_list(pf, false, again, GL_ES_IFACE_MAX) == 4, "padded inputs");
            free(pf);
        }
        /* the vertex text with location 3 declared as an output */
        char *pv = gl_es_iface_pad(vs, &ins[1], 1, true);
        CHECK(pv && strstr(pv, "layout(location = 3) flat out highp vec4 ico_es_pad_3;\n") &&
                  strstr(pv, "#extension GL_NV_shader_noperspective_interpolation : require\n"
                             "\nlayout(location = 3)") != NULL,
              "vertex pad: %s", pv ? pv : "(null)");
        free(pv);
    }
    /* a pipeline without a fragment shader: the empty text, padded */
    GlEsVarying none[GL_ES_IFACE_MAX];
    CHECK(gl_es_iface_list(gl_es_iface_empty_fragment, false, none, GL_ES_IFACE_MAX) == 0,
          "the empty fragment declares inputs");
    char *pe = gl_es_iface_pad(gl_es_iface_empty_fragment, outs, no, false);
    CHECK(pe && gl_es_iface_list(pe, false, none, GL_ES_IFACE_MAX) == 3, "padded empty fragment");
    free(pe);
}

int main(void)
{
    fullDevices();
    eachHardMissing();
    noClipControl();
    oesGpuShader5();
    pixels();
    varyings();
    if (s_fail) {
        printf("rhi_gl_es_needs_test: %d failure(s)\n", s_fail);
        return 1;
    }
    printf("rhi_gl_es_needs_test: ok\n");
    return 0;
}
