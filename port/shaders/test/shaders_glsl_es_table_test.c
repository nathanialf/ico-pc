/* shaders_glsl_es_table_test.c: the embedded table's OpenGL ES column on the
 * CPU (no context), ctest shaders_glsl_es_table.  For every entry:
 *   - an ES text exactly where one is expected: none for a compute entry,
 *     the input-attachment builds of the destination read (every *_dstatt),
 *     the interlock builds (*_dstrov) and the Vulkan-only builds
 *     (ico_add_shader NO_GLSL_ES); every name of the lists is in the
 *     table; the vertex-store builds (*_store_pre_vs) have one, with a
 *     written block at u6's point; where the
 *     desktop column is built, an entry without GLSL has no ES text either
 *     (but the local-read builds)
 *   - the text inflates (rhi_gl_inflate_glsl_es: it starts "#version 320
 *     es"), has no mediump or lowp, has "#extension
 *     GL_EXT_blend_func_extended : require" as its second line exactly when
 *     it has an `index = 1` output, declares its storage blocks only at the
 *     points of port/rhi/gl/gl_es_bind.h, and IcoShaderBlob.
 *     glsl_es_noperspective equals the locations of its noperspective
 *     declarations; the five local-read builds named below (and no other)
 *     have IcoShaderBlob.glsl_es_local_read set and read by the framebuffer
 *     fetch: the colour ones through an `inout` output 0 under
 *     GL_EXT_shader_framebuffer_fetch, the depth ones gl_LastFragDepthARM
 *     under GL_ARM_shader_framebuffer_fetch_depth_stencil, no sampler of the
 *     attachment left
 *   - against the desktop column (when built): the same count of `precise`
 *     and the same storage blocks in the same order, each at
 *     gl_es_storage_point of its desktop binding (16 + register; written
 *     when the desktop block is not readonly)
 *   - no ESSL 3.20 construct that the ES 3.1 rewrite does not know (a module
 *     that needs one fails here until gl_glsl.c's list takes it)
 *   - through rhi_gl_glsl_es_for_version on ES 3.1: "#version 310 es", one
 *     extension line per construct found (GL_EXT_gpu_shader5 exactly when it
 *     has `precise`), then the rest byte for byte; on 3.2 the same pointer
 *   - the OpenGL ES replacements' rewrites (rhi_gl_glsl_es_fall,
 *     port/rhi/gl/gl_es_fall.c) for a device without
 *     GL_NV_shader_noperspective_interpolation and with no vertex storage
 *     block, and with two: a text with noperspective varyings rewritten
 *     (no noperspective word, no extension line, its count of declarations
 *     the mask's, each product `precise`, a vertex text wrapped once), every
 *     other text untouched (the same bytes); a vertex text with more
 *     storage blocks than the limit has none left, one texture and one base
 *     per block at its point, no `._m0[` read left (not for a text with a
 *     written block: a store build, made only where the vertex stage takes
 *     its blocks, port/rhi/gl/gl_device.c gl_es_vertex_stores); then on ES 3.1
 *     GL_EXT_gpu_shader5 asked for (the `precise` added).
 *
 * Exit 0 on success, 1 on a failure, 77 (skipped) when the table was built
 * without the ES column (ICO_SHADERS_GLSL_ES=OFF). */
#include "gl/gl_es_bind.h"
#include "gl/gl_glsl.h"
#include "shaders_gen.h"
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef ICO_SHADERS_NO_GLSL_ES
static void checkFall(const IcoShaderBlob *b, const char *es, unsigned *np, unsigned *vb);
static unsigned checkLocal(const IcoShaderBlob *b, const char *es);
static unsigned writtenBlocks(const char *text);

static bool endsWith(const char *s, const char *tail)
{
    const size_t n = strlen(s), k = strlen(tail);
    return n >= k && strcmp(s + n - k, tail) == 0;
}

static bool inList(const char *name, const char *const *list, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        if (strcmp(name, list[i]) == 0) {
            return true;
        }
    }
    return false;
}

/* the local read's input-attachment builds (an ES text by the framebuffer
   fetch, tools/spirv_to_glsl.py); the first four read the colour */
static const char *const s_attach[] = {"date_stencil_ps",   "fx_local_ps",
                                       "fx_local_mblur_ps", "fx_local_straight_aura_ps",
                                       "fog_lut_local_ps",  "fog_lut_local_ps_nodual"};
/* NO_GLSL_ES "Vulkan only" (port/shaders/CMakeLists.txt) */
static const char *const s_vulkan[] = {"snap_tile_quad_vs",   "shadow_tile_mask_ps",
                                       "shadow_tile_mark_ps", "fx_blur4_ps",
                                       "snap_tile_comp_ps",   "snap_tile_comp_ps_nodual"};
#define NAMES(a) (sizeof(a) / sizeof((a)[0]))

static const char *expectedNone(const IcoShaderBlob *b)
{
    if (b->stage == ICO_SHADER_STAGE_COMPUTE) {
        return "compute";
    }
    if (endsWith(b->name, "_dstatt")) {
        return "input attachment";
    }
    if (endsWith(b->name, "_dstrov")) {
        return "interlock";
    }
    if (inList(b->name, s_vulkan, NAMES(s_vulkan))) {
        return "Vulkan only";
    }
    return NULL;
}

static bool isIdent(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

/* occurrences of `word` as a whole identifier */
static unsigned countWord(const char *text, const char *word)
{
    unsigned n = 0;
    const size_t k = strlen(word);
    for (const char *p = strstr(text, word); p; p = strstr(p + k, word)) {
        if ((p == text || !isIdent(p[-1])) && !isIdent(p[k])) {
            n++;
        }
    }
    return n;
}

/* the storage blocks' bindings in order ("layout(binding = N, std430)"),
 * with whether each line says readonly; returns the count */
static unsigned storageBlocks(const char *text, int *bind, bool *readonlyBlock, unsigned max)
{
    static const char key[] = "layout(binding = ";
    unsigned n = 0;
    for (const char *p = strstr(text, key); p; p = strstr(p + 1, key)) {
        if (p != text && p[-1] != '\n') {
            continue;
        }
        char *end = NULL;
        const long v = strtol(p + sizeof key - 1, &end, 10);
        if (!end || strncmp(end, ", std430)", 9) != 0) {
            continue;
        }
        const char *eol = strchr(p, '\n');
        const size_t len = eol ? (size_t)(eol - p) : strlen(p);
        if (n < max) {
            bind[n] = (int)v;
            readonlyBlock[n] = false;
            for (const char *q = p; q + 8 <= p + len; q++) {
                if (strncmp(q, "readonly", 8) == 0) {
                    readonlyBlock[n] = true;
                    break;
                }
            }
        }
        n++;
    }
    return n;
}

/* bit n per "layout(location = n) noperspective in|out" line */
static uint32_t noperspectiveMask(const char *text)
{
    static const char key[] = "layout(location = ";
    uint32_t mask = 0;
    for (const char *p = strstr(text, key); p; p = strstr(p + 1, key)) {
        if (p != text && p[-1] != '\n') {
            continue;
        }
        char *end = NULL;
        const long v = strtol(p + sizeof key - 1, &end, 10);
        if (end && (strncmp(end, ") noperspective in ", 19) == 0 ||
                    strncmp(end, ") noperspective out ", 20) == 0)) {
            mask |= v >= 0 && v < 32 ? 1u << v : 0u;
        }
    }
    return mask;
}

/* ESSL 3.20 constructs (or extension-only ones) gl_glsl.c's 3.1 rewrite
 * does not handle: none may appear */
static const char *const s_unknown310[] = {"samplerBuffer",
                                           "isamplerBuffer",
                                           "usamplerBuffer",
                                           "imageBuffer",
                                           "uimageBuffer",
                                           "iimageBuffer",
                                           "sampler2DMSArray",
                                           "isampler2DMSArray",
                                           "usampler2DMSArray",
                                           "samplerCubeArray",
                                           "isamplerCubeArray",
                                           "usamplerCubeArray",
                                           "samplerCubeArrayShadow",
                                           "gl_PrimitiveID",
                                           "gl_Layer",
                                           "gl_in",
                                           "gl_BoundingBox",
                                           "interpolateAtCentroid",
                                           "interpolateAtSample",
                                           "interpolateAtOffset",
                                           "textureGatherOffsets",
                                           "fma",
                                           "sample",
                                           "patch",
                                           "imageAtomicAdd",
                                           "imageAtomicExchange",
                                           "imageAtomicCompSwap",
                                           "blend_support_all_equations"};

static unsigned s_failed;

#define FAIL(...)                                                                                  \
    do {                                                                                           \
        printf("FAIL " __VA_ARGS__);                                                               \
        printf("\n");                                                                              \
        s_failed++;                                                                                \
    } while (0)

static void checkText(const IcoShaderBlob *b, const char *es, unsigned *precise310)
{
    const char *name = b->name;
    if (countWord(es, "mediump") || countWord(es, "lowp")) {
        FAIL("%s: a mediump or lowp in the ES text", name);
    }
    static const char v320[] = "#version 320 es\n";
    static const char blend[] = "#extension GL_EXT_blend_func_extended : require\n";
    const bool dual = strstr(es, ", index = 1) out ") != NULL;
    const bool blendLine = strncmp(es + sizeof v320 - 1, blend, sizeof blend - 1) == 0;
    if (dual != blendLine) {
        FAIL("%s: the blend_func_extended line %s, an index = 1 output %s", name,
             blendLine ? "written" : "not written", dual ? "in the text" : "not in it");
    }
    if (countWord(es, "GL_EXT_blend_func_extended") != (dual ? 1u : 0u)) {
        FAIL("%s: GL_EXT_blend_func_extended named other than once with a dual output", name);
    }
    int bind[16];
    bool ro[16];
    const unsigned nb = storageBlocks(es, bind, ro, 16);
    for (unsigned i = 0; i < nb && i < 16; i++) {
        bool known = false;
        for (uint32_t s = 0; s < 64 && !known; s++) {
            known =
                gl_es_storage_point(false, s) == bind[i] || gl_es_storage_point(true, s) == bind[i];
        }
        if (!known || bind[i] < 0 || (unsigned)bind[i] >= GL_ES_STORAGE_POINT_COUNT) {
            FAIL("%s: a storage block at binding %d, not a point of gl_es_bind.h", name, bind[i]);
        }
    }
    const bool store = endsWith(name, "_store_pre_vs");
    if ((writtenBlocks(es) != 0) != store) {
        FAIL("%s: %u written storage blocks in the ES text (%s)", name, writtenBlocks(es),
             store ? "a store build has one" : "only the store builds write one");
    }
    if (noperspectiveMask(es) != b->glsl_es_noperspective) {
        FAIL("%s: glsl_es_noperspective 0x%x, the text's noperspective locations 0x%x", name,
             (unsigned)b->glsl_es_noperspective, (unsigned)noperspectiveMask(es));
    }
    for (size_t i = 0; i < NAMES(s_unknown310); i++) {
        if (countWord(es, s_unknown310[i])) {
            FAIL("%s: uses %s, which the ES 3.1 rewrite (rhi_gl_glsl_es_310_needs) does not know",
                 name, s_unknown310[i]);
        }
    }
#ifndef ICO_SHADERS_NO_GLSL
    if (b->glsl) {
        char *desk = rhi_gl_inflate_glsl(b->glsl, b->glsl_len, b->glsl_text_len);
        if (!desk) {
            FAIL("%s: its desktop GLSL does not inflate", name);
        } else {
            const unsigned pe = countWord(es, "precise"), pd = countWord(desk, "precise");
            if (pe != pd) {
                FAIL("%s: %u precise in the ES text, %u in the desktop GLSL", name, pe, pd);
            }
            int dbind[16];
            bool dro[16];
            const unsigned nd = storageBlocks(desk, dbind, dro, 16);
            if (nd != nb) {
                FAIL("%s: %u storage blocks in the ES text, %u in the desktop GLSL", name, nb, nd);
            }
            for (unsigned i = 0; i < nb && i < nd && i < 16; i++) {
                const int want = dbind[i] >= 16
                                     ? gl_es_storage_point(!dro[i], (uint32_t)(dbind[i] - 16))
                                     : GL_ES_STORAGE_NONE;
                if (want == GL_ES_STORAGE_NONE || want != bind[i]) {
                    FAIL("%s: storage block %u at ES binding %d, desktop %d (%s) maps to %d", name,
                         i, bind[i], dbind[i], dro[i] ? "read" : "written", want);
                }
            }
            free(desk);
        }
    } else if (!b->glsl_es_local_read) {
        /* the local-read builds: an ES text alone (desktop OpenGL has no
           framebuffer fetch here) */
        FAIL("%s: an ES text without desktop GLSL", name);
    }
#endif
    /* ES 3.2: untouched; ES 3.1: the version line and the extensions */
    const size_t len = strlen(es);
    char *copy = malloc(len + 1);
    if (!copy) {
        FAIL("%s: no memory", name);
        return;
    }
    memcpy(copy, es, len + 1);
    bool rw = true;
    unsigned needs = 99;
    char *same = rhi_gl_glsl_es_for_version(copy, 3, 2, &needs, &rw);
    if (same != copy || rw || needs != 0) {
        FAIL("%s: rewritten on OpenGL ES 3.2", name);
    }
    char *t = rhi_gl_glsl_es_for_version(same, 3, 1, &needs, &rw);
    if (!t || !rw) {
        FAIL("%s: not rewritten on OpenGL ES 3.1", name);
        free(t);
        return;
    }
    char head[256];
    size_t hl = (size_t)snprintf(head, sizeof head, "#version 310 es\n");
    for (unsigned e = 0; e < RHI_GL_GLSL_ES_EXT_COUNT; e++) {
        if (needs & (1u << e)) {
            hl += (size_t)snprintf(head + hl, sizeof head - hl, "#extension %s : require\n",
                                   rhi_gl_glsl_es_ext_name(1u << e));
        }
    }
    if (strncmp(t, head, hl) != 0 || strcmp(t + hl, es + sizeof v320 - 1) != 0) {
        FAIL("%s: the 3.1 text is not \"#version 310 es\", its extension lines and the rest byte "
             "for byte",
             name);
    }
    if (((needs & RHI_GL_GLSL_ES_GPU_SHADER5) != 0) != (countWord(es, "precise") != 0)) {
        FAIL("%s: GL_EXT_gpu_shader5 %s, precise %s", name,
             (needs & RHI_GL_GLSL_ES_GPU_SHADER5) ? "written" : "not written",
             countWord(es, "precise") ? "in the text" : "not in it");
    }
    *precise310 += (needs & RHI_GL_GLSL_ES_GPU_SHADER5) ? 1u : 0u;
    free(t);
}
#endif

int main(void)
{
#ifdef ICO_SHADERS_NO_GLSL_ES
    printf("SKIP shaders_glsl_es_table: the table was built without the OpenGL ES column "
           "(ICO_SHADERS_GLSL_ES=OFF)\n");
    return 77;
#else
    unsigned modules = 0, none = 0, dual = 0, noperspective = 0, precise = 0, sampleVars = 0;
    unsigned fallNp = 0, fallVb = 0, localRead = 0;
    size_t text = 0, deflated = 0;
    bool attachSeen[NAMES(s_attach)] = {false}, vulkanSeen[NAMES(s_vulkan)] = {false};
    for (unsigned i = 0; i < g_icoShaderCount; i++) {
        const IcoShaderBlob *b = &g_icoShaders[i];
        for (size_t k = 0; k < NAMES(s_attach); k++) {
            attachSeen[k] = attachSeen[k] || strcmp(b->name, s_attach[k]) == 0;
        }
        for (size_t k = 0; k < NAMES(s_vulkan); k++) {
            vulkanSeen[k] = vulkanSeen[k] || strcmp(b->name, s_vulkan[k]) == 0;
        }
        const char *why = expectedNone(b);
        if (!b->glsl_es) {
            none++;
            if (!why) {
                FAIL("%s: no ES text, none expected", b->name);
            }
            if (b->glsl_es_len || b->glsl_es_text_len || b->glsl_es_noperspective ||
                b->glsl_es_local_read) {
                FAIL("%s: no ES text but its lengths or mask set", b->name);
            }
            continue;
        }
        if (why) {
            FAIL("%s: an ES text, none expected (%s)", b->name, why);
        }
        if (b->glsl_es_len < 8 || b->glsl_es[0] != 0x78) {
            FAIL("%s: the ES column is not a zlib stream", b->name);
            continue;
        }
        char *es = rhi_gl_inflate_glsl_es(b->glsl_es, b->glsl_es_len, b->glsl_es_text_len);
        if (!es) {
            FAIL("%s: the ES text does not inflate to a #version 320 es text", b->name);
            continue;
        }
        modules++;
        text += b->glsl_es_text_len;
        deflated += b->glsl_es_len;
        dual += strstr(es, ", index = 1) out ") != NULL;
        noperspective += b->glsl_es_noperspective != 0;
        sampleVars += (rhi_gl_glsl_es_310_needs(es) & RHI_GL_GLSL_ES_SAMPLE_VARIABLES) != 0;
        checkText(b, es, &precise);
        localRead += checkLocal(b, es);
        checkFall(b, es, &fallNp, &fallVb);
        free(es);
    }
    for (size_t k = 0; k < NAMES(s_attach); k++) {
        if (!attachSeen[k]) {
            FAIL("%s: in the expected list, not in the table", s_attach[k]);
        }
    }
    for (size_t k = 0; k < NAMES(s_vulkan); k++) {
        if (!vulkanSeen[k]) {
            FAIL("%s: in the expected list, not in the table", s_vulkan[k]);
        }
    }
    printf("shaders_glsl_es_table: %u ES texts (%zu bytes, %zu deflated), %u without, %u dual "
           "source, %u noperspective, %u precise (GL_EXT_gpu_shader5 on 3.1), %u sample "
           "variables, %u failed\n",
           modules, text, deflated, none, dual, noperspective, precise, sampleVars, s_failed);
    printf("shaders_glsl_es_table: %u local-read texts (the framebuffer fetch)\n", localRead);
    if (localRead != NAMES(s_attach)) {
        printf("FAIL shaders_glsl_es_table: %u local-read texts, %zu named\n", localRead,
               NAMES(s_attach));
        return 1;
    }
    printf("shaders_glsl_es_table: the replacements' rewrites: %u texts without noperspective, "
           "%u vertex texts through textures with no vertex storage block\n",
           fallNp, fallVb);
    if (fallNp != noperspective || fallVb == 0) {
        printf("FAIL shaders_glsl_es_table: %u noperspective texts rewritten of %u, %u vertex "
               "texts through textures\n",
               fallNp, noperspective, fallVb);
        return 1;
    }
    if (modules == 0) {
        printf("FAIL shaders_glsl_es_table: no module with an ES text\n");
        return 1;
    }
    return s_failed ? 1 : 0;
#endif
}

#ifndef ICO_SHADERS_NO_GLSL_ES
/* one rewrite of es (copied) for a device of what and vertexBlocks; NULL on
 * a failure (said) */
static char *fallOne(const IcoShaderBlob *b, const char *es, unsigned what, int vertexBlocks,
                     RhiGlEsFallDone *d, bool *same)
{
    const size_t len = strlen(es);
    char *copy = malloc(len + 1);
    if (!copy) {
        FAIL("%s: no memory", b->name);
        return NULL;
    }
    memcpy(copy, es, len + 1);
    RhiGlEsFall f;
    memset(&f, 0, sizeof f);
    f.what = what;
    f.vertexBlocks = vertexBlocks;
    f.texShift = 12;
    f.unitBase = 1;
    f.locationBase = 0;
    char *t = rhi_gl_glsl_es_fall(copy, b->stage == ICO_SHADER_STAGE_VERTEX, &f, d);
    if (!t) {
        FAIL("%s: the replacements' rewrite refused it: %s", b->name,
             d->error ? d->error : "no memory");
        return NULL;
    }
    /* untouched: no rewrite said, the bytes the same (the pointer may
       come back for a new text once the old one is freed) */
    *same = !d->done && strcmp(t, es) == 0;
    return t;
}

static void checkFall(const IcoShaderBlob *b, const char *es, unsigned *np, unsigned *vb)
{
    const char *name = b->name;
    const bool vertex = b->stage == ICO_SHADER_STAGE_VERTEX;
    RhiGlEsFallDone d;
    bool same = false;
    /* noperspective */
    char *t = fallOne(b, es, RHI_GL_ES_FALL_NOPERSPECTIVE, 16, &d, &same);
    if (!t) {
        return;
    }
    const unsigned want = (unsigned)__builtin_popcount(b->glsl_es_noperspective);
    if (want == 0) {
        if (!same) {
            FAIL("%s: no noperspective varying, and the text was rewritten", name);
        }
    } else {
        (*np)++;
        if (!(d.done & RHI_GL_ES_FALL_NOPERSPECTIVE) || d.varyings != want ||
            countWord(t, "noperspective") ||
            strstr(t, "GL_NV_shader_noperspective_interpolation")) {
            FAIL("%s: noperspective: %u declarations rewritten of %u, the word or the extension "
                 "left",
                 name, d.varyings, want);
        }
        const char *w = vertex ? "* gl_Position.w;" : "* gl_FragCoord.w;";
        unsigned products = 0;
        for (const char *p = strstr(t, w); p; p = strstr(p + 1, w)) {
            products++;
        }
        if (products != want || countWord(t, "precise") < countWord(es, "precise") + want) {
            FAIL("%s: noperspective: %u products by %s, %u wanted, each precise", name, products,
                 vertex ? "w" : "gl_FragCoord.w", want);
        }
        if (vertex && (!d.wrapped || countWord(t, "ico_gl_vertex_main") < 2)) {
            FAIL("%s: noperspective: a vertex text not wrapped", name);
        }
        unsigned needs = 0;
        bool rw = false;
        char *t31 = rhi_gl_glsl_es_for_version(t, 3, 1, &needs, &rw);
        t = NULL;
        if (!t31 || !(needs & RHI_GL_GLSL_ES_GPU_SHADER5)) {
            FAIL("%s: noperspective: on ES 3.1 no GL_EXT_gpu_shader5 for the products", name);
        }
        t = t31;
    }
    free(t);
    /* vertex storage blocks: none, then two */
    int bind[16];
    bool ro[16];
    const unsigned nb = storageBlocks(es, bind, ro, 16);
    if (writtenBlocks(es) != 0) {
        return; /* a store build: never under the replacement (above) */
    }
    for (int limit = 0; limit <= 2; limit += 2) {
        t = fallOne(b, es, RHI_GL_ES_FALL_VERTEX_BLOCKS, limit, &d, &same);
        if (!t) {
            return;
        }
        if (!vertex || nb <= (unsigned)limit) {
            if (!same) {
                FAIL("%s: %u storage blocks under a vertex limit of %d, and rewritten", name, nb,
                     limit);
            }
            free(t);
            continue;
        }
        *vb += limit == 0;
        uint32_t points = 0;
        for (unsigned i = 0; i < nb && i < 16; i++) {
            points |= 1u << bind[i];
        }
        int left[16];
        bool leftRo[16];
        char fetch[48];
        unsigned fetches = 0;
        for (unsigned i = 0; i < nb && i < 16; i++) {
            snprintf(fetch, sizeof fetch, "ico_vsb_fetch%d(", bind[i]);
            fetches += strstr(t, fetch) != NULL;
        }
        if (!(d.done & RHI_GL_ES_FALL_VERTEX_BLOCKS) || d.points != points ||
            storageBlocks(t, left, leftRo, 16) != 0 || strstr(t, "._m0[") || fetches != nb) {
            FAIL("%s: vertex limit %d: points 0x%x of 0x%x, blocks left %u, reads left %s, %u of "
                 "%u fetch helpers",
                 name, limit, d.points, points, storageBlocks(t, left, leftRo, 16),
                 strstr(t, "._m0[") ? "yes" : "no", fetches, nb);
        }
        free(t);
    }
}
#endif
#ifndef ICO_SHADERS_NO_GLSL_ES
/* the storage blocks of a text without readonly, each at the ES point of
 * u6 (gl_es_storage_point(true, 6)); a block elsewhere counts twice, so a
 * wrong point fails the store builds' check */
static unsigned writtenBlocks(const char *text)
{
    int bind[16];
    bool ro[16];
    const unsigned nb = storageBlocks(text, bind, ro, 16);
    unsigned n = 0;
    for (unsigned i = 0; i < nb && i < 16; i++) {
        if (!ro[i]) {
            n += bind[i] == gl_es_storage_point(true, 6) ? 1u : 2u;
        }
    }
    return n;
}
#endif

#ifndef ICO_SHADERS_NO_GLSL_ES
/* a local-read build's text (1) or another's (0): the flag, the extension,
   the read's form */
static unsigned checkLocal(const IcoShaderBlob *b, const char *es)
{
    const char *name = b->name;
    size_t k = 0;
    while (k < NAMES(s_attach) && strcmp(name, s_attach[k]) != 0) {
        k++;
    }
    const bool local = k < NAMES(s_attach), colour = k < 4;
    const bool fetch = strstr(es, "#extension GL_EXT_shader_framebuffer_fetch : require\n") != NULL;
    const bool depth =
        strstr(es, "#extension GL_ARM_shader_framebuffer_fetch_depth_stencil : require\n") != NULL;
    if (b->glsl_es_local_read != local) {
        FAIL("%s: glsl_es_local_read %d, %s", name, (int)b->glsl_es_local_read,
             local ? "a local-read build" : "not one");
    }
    if (!local) {
        if (fetch || depth || strstr(es, "inout")) {
            FAIL("%s: a framebuffer fetch in a text that is not a local-read build", name);
        }
        return 0;
    }
    const bool form = colour ? fetch && !depth &&
                                   strstr(es, "layout(location = 0) inout highp "
                                              "vec4 ") != NULL
                             : depth && !fetch && countWord(es, "gl_LastFragDepthARM") > 0 &&
                                   !strstr(es, "inout");
    if (!form || countWord(es, "g_fogDepthIn") || strstr(es, "sampler2D g_dateIn") ||
        strstr(es, "sampler2D g_destIn")) {
        FAIL("%s: the local read is not the %s fetch's form", name, colour ? "colour" : "depth");
    }
    return 1;
}
#endif
