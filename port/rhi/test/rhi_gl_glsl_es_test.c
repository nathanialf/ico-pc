/* rhi_gl_glsl_es_test.c: the OpenGL ES column's text on the CPU, on every
 * host (port/rhi/gl/gl_glsl.c): rhi_gl_inflate_glsl_es round-trips an ESSL
 * 3.20 text and refuses a desktop one; the constructs ESSL 3.10 has only
 * from an extension found (`precise`, the sample variables) and nothing
 * found for their look-alikes (a word in a comment or on a preprocessor
 * line, a longer name); on an ES 3.1 context (rhi_gl_glsl_es_for_version)
 * the text becomes "#version 310 es", the extension lines in their order,
 * then the rest byte for byte; on ES 3.2 (and 3.3, 4.0, 3.0) the same
 * pointer and bytes; a first line other than "#version 320 es" kept.  Then
 * the storage binding table (gl_es_bind.h): t0, t4, t5 and u6 at 0 to 3,
 * every other register without a point, every point below the count ES 3.1
 * guarantees.  (shaders_glsl_es_table runs the rewrite over the table.)
 *
 * Exit 0 on success, 1 on a failure. */
#include "gl/gl_es_bind.h"
#include "gl/gl_glsl.h"
#include "miniz.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                                    \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

static char *dup(const char *t)
{
    const size_t n = strlen(t);
    char *c = malloc(n + 1);
    if (c) {
        memcpy(c, t, n + 1);
    }
    return c;
}

static void inflateCells(void)
{
    static const char es[] = "#version 320 es\nprecision highp float;\nvoid main() {}\n";
    static const char desk[] = "#version 430\nvoid main() {}\n";
    unsigned char deflated[256];
    mz_ulong dn = sizeof deflated;
    CHECK(mz_compress2(deflated, &dn, (const unsigned char *)es, (mz_ulong)(sizeof es - 1), 9) ==
          MZ_OK);
    char *t = rhi_gl_inflate_glsl_es(deflated, dn, sizeof es - 1);
    CHECK(t && strcmp(t, es) == 0);
    free(t);
    CHECK(rhi_gl_inflate_glsl_es(deflated, dn, sizeof es) == NULL); /* a wrong length */
    CHECK(rhi_gl_inflate_glsl_es(NULL, dn, sizeof es - 1) == NULL);
    dn = sizeof deflated;
    CHECK(mz_compress2(deflated, &dn, (const unsigned char *)desk, (mz_ulong)(sizeof desk - 1),
                       9) == MZ_OK);
    CHECK(rhi_gl_inflate_glsl_es(deflated, dn, sizeof desk - 1) == NULL); /* the desktop column */
}

static void needsCells(void)
{
    CHECK(rhi_gl_glsl_es_310_needs("void main() { precise highp float a = b * c + d; }\n") ==
          RHI_GL_GLSL_ES_GPU_SHADER5);
    CHECK(rhi_gl_glsl_es_310_needs("void main() { int s = gl_SampleID; }\n") ==
          RHI_GL_GLSL_ES_SAMPLE_VARIABLES);
    CHECK(rhi_gl_glsl_es_310_needs("void main() { vec2 p = gl_SamplePosition; }\n") ==
          RHI_GL_GLSL_ES_SAMPLE_VARIABLES);
    CHECK(rhi_gl_glsl_es_310_needs("void main() { gl_SampleMask[0] = gl_SampleMaskIn[0]; }\n") ==
          RHI_GL_GLSL_ES_SAMPLE_VARIABLES);
    CHECK(rhi_gl_glsl_es_310_needs(
              "precise vec4 x;\nvoid main() { uint s = uint(gl_SampleID); }\n") ==
          (RHI_GL_GLSL_ES_GPU_SHADER5 | RHI_GL_GLSL_ES_SAMPLE_VARIABLES));
    /* not found */
    CHECK(rhi_gl_glsl_es_310_needs("// precise gl_SampleID\n/* precise */\nvoid main() {}\n") == 0);
    CHECK(rhi_gl_glsl_es_310_needs("#version 320 es\n#define P precise\n#if gl_SampleID\n#endif\n"
                                   "void main() {}\n") == 0);
    CHECK(rhi_gl_glsl_es_310_needs("float precisely; int gl_SampleIDs; int my_precise;\n") == 0);
    CHECK(rhi_gl_glsl_es_310_needs(NULL) == 0);
    CHECK(rhi_gl_glsl_es_ext_name(RHI_GL_GLSL_ES_GPU_SHADER5) &&
          strcmp(rhi_gl_glsl_es_ext_name(RHI_GL_GLSL_ES_GPU_SHADER5), "GL_EXT_gpu_shader5") == 0);
    CHECK(rhi_gl_glsl_es_ext_name(RHI_GL_GLSL_ES_SAMPLE_VARIABLES) &&
          strcmp(rhi_gl_glsl_es_ext_name(RHI_GL_GLSL_ES_SAMPLE_VARIABLES),
                 "GL_OES_sample_variables") == 0);
    CHECK(rhi_gl_glsl_es_ext_name(3u) == NULL);
    CHECK(rhi_gl_glsl_es_ext_name(1u << RHI_GL_GLSL_ES_EXT_COUNT) == NULL);
}

static void rewriteCells(void)
{
    static const char body[] =
        "#extension GL_EXT_blend_func_extended : require\n"
        "#extension GL_NV_shader_noperspective_interpolation : require\n"
        "precision highp float;\nprecision highp int;\n"
        "layout(binding = 2, std430) readonly buffer type_StructuredBuffer_v4uint\n"
        "{\n    uvec4 _m0[];\n} vu_ring;\n"
        "layout(location = 0) noperspective in highp vec4 in_var_COLOR0;\n"
        "layout(location = 0, index = 1) out highp vec4 out_var_SV_Target1;\n"
        "void main() { precise highp float a = in_var_COLOR0.x * 2.0; uint s = uint(gl_SampleID); "
        "out_var_SV_Target1 = vec4(a); }\n";
    char src[2048];
    snprintf(src, sizeof src, "#version 320 es\n%s", body);
    unsigned needs = 99;
    bool rewritten = false;
    char *t = rhi_gl_glsl_es_for_version(dup(src), 3, 1, &needs, &rewritten);
    CHECK(t != NULL && rewritten);
    CHECK(needs == (RHI_GL_GLSL_ES_GPU_SHADER5 | RHI_GL_GLSL_ES_SAMPLE_VARIABLES));
    if (t) {
        char want[2300];
        snprintf(want, sizeof want,
                 "#version 310 es\n"
                 "#extension GL_EXT_gpu_shader5 : require\n"
                 "#extension GL_OES_sample_variables : require\n%s",
                 body);
        CHECK(strcmp(t, want) == 0);
        free(t);
    }
    /* a module that needs nothing: the version line alone */
    t = rhi_gl_glsl_es_for_version(dup("#version 320 es\nvoid main() {}\n"), 3, 1, &needs,
                                   &rewritten);
    CHECK(t && rewritten && needs == 0 && strcmp(t, "#version 310 es\nvoid main() {}\n") == 0);
    free(t);
    /* `precise` alone */
    t = rhi_gl_glsl_es_for_version(dup("#version 320 es\nprecise float x;\n"), 3, 1, &needs,
                                   &rewritten);
    CHECK(
        t && rewritten && needs == RHI_GL_GLSL_ES_GPU_SHADER5 &&
        strcmp(t, "#version 310 es\n#extension GL_EXT_gpu_shader5 : require\nprecise float x;\n") ==
            0);
    free(t);
    /* kept: ES 3.2 and later, and contexts this rewrite is not for (the same
     * pointer, the same bytes) */
    static const int kept[][2] = {{3, 2}, {3, 3}, {4, 0}, {3, 0}, {2, 0}, {4, 6}};
    for (size_t i = 0; i < sizeof kept / sizeof kept[0]; i++) {
        char *in = dup(src);
        rewritten = true;
        needs = 99;
        char *o = rhi_gl_glsl_es_for_version(in, kept[i][0], kept[i][1], &needs, &rewritten);
        CHECK(o == in && !rewritten && needs == 0 && strcmp(o, src) == 0);
        free(o);
    }
    /* kept: any other first line on 3.1 */
    static const char *const other[] = {"#version 310 es\nprecise float x;\n",
                                        "#version 430\nprecise float x;\n",
                                        "#version 320\nvoid main() {}\n",
                                        "// x\n#version 320 es\nvoid main() {}\n",
                                        "#version 320 es",
                                        "#version 320 es \nvoid main() {}\n",
                                        "#version 3200 es\nvoid main() {}\n"};
    for (size_t i = 0; i < sizeof other / sizeof other[0]; i++) {
        char *in = dup(other[i]);
        rewritten = true;
        char *o = rhi_gl_glsl_es_for_version(in, 3, 1, &needs, &rewritten);
        CHECK(o == in && !rewritten && needs == 0 && strcmp(o, other[i]) == 0);
        free(o);
    }
    CHECK(rhi_gl_glsl_es_for_version(NULL, 3, 1, NULL, NULL) == NULL);
}

static void bindCells(void)
{
    CHECK(gl_es_storage_point(false, 0) == 0);
    CHECK(gl_es_storage_point(false, 4) == 1);
    CHECK(gl_es_storage_point(false, 5) == 2);
    CHECK(gl_es_storage_point(true, 6) == 3);
    unsigned points = 0, seen = 0;
    for (uint32_t slot = 0; slot < 64; slot++) {
        for (int w = 0; w < 2; w++) {
            const int p = gl_es_storage_point(w != 0, slot);
            if (p == GL_ES_STORAGE_NONE) {
                continue;
            }
            CHECK(p >= 0 && (unsigned)p < GL_ES_STORAGE_POINT_COUNT);
            CHECK(!(seen & (1u << p))); /* one register a point */
            seen |= 1u << p;
            points++;
        }
    }
    CHECK(points == 4 && seen == 0xFu);
    CHECK(gl_es_storage_point(true, 0) == GL_ES_STORAGE_NONE);
    CHECK(gl_es_storage_point(false, 6) == GL_ES_STORAGE_NONE);
    CHECK(gl_es_storage_point(false, 1) == GL_ES_STORAGE_NONE);
}

int main(void)
{
    inflateCells();
    needsCells();
    rewriteCells();
    bindCells();
    if (failures) {
        printf("rhi_gl_glsl_es_test: %d failures\n", failures);
        return 1;
    }
    printf("rhi_gl_glsl_es_test: ok\n");
    return 0;
}
