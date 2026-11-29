/* rhi_gl_glsl_test.c: the OpenGL backend's GLSL inflate (port/rhi/gl/gl_glsl.c)
 * on the CPU, on every host: a text deflated by miniz (a zlib stream, as
 * embed_shaders.py's zlib.compress writes) round-trips, a larger or smaller
 * text length, a corrupt or truncated stream, no stream and an empty text
 * give NULL, and the result is NUL-terminated.  Then the version line for an
 * OpenGL 4.2 context (rhi_gl_glsl_for_version): each construct's extension
 * found (a storage block, an array of arrays declared, as a type, as a
 * block's instance; imageSize, textureQueryLevels, textureSamples) and nothing found for
 * their look-alikes (an array of vectors or a matrix indexed twice, after
 * `return`, after a closing brace, a word in a comment or on a preprocessor
 * line, a name that starts like a type); the rewritten text "#version 420",
 * the extension lines in their order, then the rest byte for byte, a
 * "#version 450" text the same way; on 4.3 to 4.6 (and 5.0, 3.3) the same
 * pointer and bytes; a first line other than "#version 430" or "#version
 * 450" kept.  (shaders_glsl_rewrite runs it over the table.)
 *
 * Exit 0 on success, 1 on a failure. */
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

/* the bits rhi_gl_glsl_420_needs finds in t */
static unsigned needsOf(const char *t)
{
    return rhi_gl_glsl_420_needs(t);
}

static void rewriteCells(void)
{
    /* found */
    CHECK(needsOf("layout(binding = 21, std430) readonly buffer B { uvec4 _m0[]; } b;\n") ==
          RHI_GL_GLSL_SSBO);
    CHECK(needsOf("void main() { uint _182[6][6]; _182[0][1] = 0u; }\n") ==
          RHI_GL_GLSL_ARRAYS_OF_ARRAYS);
    CHECK(
        needsOf("const uint k[2] [3] = uint[2][3](uint[3](1u, 2u, 3u), uint[3](4u, 5u, 6u));\n") ==
        RHI_GL_GLSL_ARRAYS_OF_ARRAYS);
    CHECK(needsOf("float f(vec4[2][2](x)) {}\n") == RHI_GL_GLSL_ARRAYS_OF_ARRAYS);
    CHECK(needsOf("uniform U { vec4 a; } u[2][2];\n") == RHI_GL_GLSL_ARRAYS_OF_ARRAYS);
    CHECK(needsOf("void main() { ivec2 s = imageSize(img); }\n") == RHI_GL_GLSL_IMAGE_SIZE);
    CHECK(needsOf("void main() { int l = textureQueryLevels(t); }\n") == RHI_GL_GLSL_QUERY_LEVELS);
    CHECK(needsOf("void main() { uint n = uint(textureSamples(t)); int m = imageSamples(i); }\n") ==
          RHI_GL_GLSL_SAMPLES);
    CHECK(needsOf("layout(std430) buffer B { uint a[4][4]; } b;\n") ==
          (RHI_GL_GLSL_SSBO | RHI_GL_GLSL_ARRAYS_OF_ARRAYS));
    /* not found */
    CHECK(needsOf("layout(binding = 0, std140) uniform type_FrameCB { vec4 g_frameRegs[2]; } "
                  "FrameCB;\nvoid main() { float x = FrameCB.g_frameRegs[1][2]; }\n") == 0);
    CHECK(needsOf("mat4 m; void main() { float y = m[0][1]; x = v[1][2]; f(a, m[2][3]); }\n") == 0);
    CHECK(needsOf("float g() { return m[0][1]; }\nvoid h() { if (c) { } else m[0][1] = 2.0; }\n") ==
          0);
    CHECK(needsOf("void h() { if (c) { x = 1; }\n    m[0][1] = 2.0; }\n") == 0);
    CHECK(needsOf("void h() { float material = 1.0; y = material[0][1]; }\n") == 0);
    CHECK(needsOf("// a buffer, std430, imageSize\n/* uint a[2][2]; buffer */\nvoid main() {}\n") ==
          0);
    CHECK(needsOf("#version 430\n#define BUF buffer\n#error std430 a[2][2]\nvoid main() {}\n") ==
          0);
    CHECK(needsOf("uniform type_StructuredBuffer_v4uint x; uint buffers; float imageSizes;\n") ==
          0);
    CHECK(rhi_gl_glsl_ext_name(RHI_GL_GLSL_SSBO) &&
          strcmp(rhi_gl_glsl_ext_name(RHI_GL_GLSL_SSBO), "GL_ARB_shader_storage_buffer_object") ==
              0);
    CHECK(rhi_gl_glsl_ext_name(RHI_GL_GLSL_ARRAYS_OF_ARRAYS) &&
          strcmp(rhi_gl_glsl_ext_name(RHI_GL_GLSL_ARRAYS_OF_ARRAYS), "GL_ARB_arrays_of_arrays") ==
              0);
    CHECK(rhi_gl_glsl_ext_name(RHI_GL_GLSL_SAMPLES) &&
          strcmp(rhi_gl_glsl_ext_name(RHI_GL_GLSL_SAMPLES),
                 "GL_ARB_shader_texture_image_samples") == 0);
    CHECK(rhi_gl_glsl_ext_name(3u) == NULL);
    CHECK(rhi_gl_glsl_ext_name(1u << RHI_GL_GLSL_EXT_COUNT) == NULL);

    /* the rewrite on 4.2 */
    static const char body[] =
        "#define main ico_gl_vertex_main\n"
        "layout(binding = 21, std430) readonly buffer type_StructuredBuffer_v4uint\n"
        "{\n    uvec4 _m0[];\n} vu_ring;\nvoid main() { uint a[6][6]; a[0][0] = vu_ring._m0[0].x; }\n";
    char src[1024];
    snprintf(src, sizeof src, "#version 430\n%s", body);
    unsigned needs = 99;
    bool rewritten = false;
    char *t = rhi_gl_glsl_for_version(dup(src), 4, 2, &needs, &rewritten);
    CHECK(t != NULL && rewritten);
    CHECK(needs == (RHI_GL_GLSL_SSBO | RHI_GL_GLSL_ARRAYS_OF_ARRAYS));
    if (t) {
        char want[1200];
        snprintf(want, sizeof want,
                 "#version 420\n"
                 "#extension GL_ARB_shader_storage_buffer_object : require\n"
                 "#extension GL_ARB_arrays_of_arrays : require\n%s",
                 body);
        CHECK(strcmp(t, want) == 0);
        free(t);
    }
    /* a module that needs nothing: the version line alone */
    t = rhi_gl_glsl_for_version(dup("#version 430\nvoid main() {}\n"), 4, 2, &needs, &rewritten);
    CHECK(t && rewritten && needs == 0 && strcmp(t, "#version 420\nvoid main() {}\n") == 0);
    free(t);
    /* a 4.50 module (the sample count): written the same way */
    t = rhi_gl_glsl_for_version(
        dup("#version 450\nuniform sampler2DMS s;\nvoid main() { uint n = uint(textureSamples(s)); }\n"),
        4, 2, &needs, &rewritten);
    CHECK(t && rewritten && needs == RHI_GL_GLSL_SAMPLES &&
          strcmp(t,
                 "#version 420\n#extension GL_ARB_shader_texture_image_samples : require\n"
                 "uniform sampler2DMS s;\nvoid main() { uint n = uint(textureSamples(s)); }\n") ==
              0);
    free(t);
    /* CRLF after the version, and "core" */
    t = rhi_gl_glsl_for_version(dup("#version 430 core\r\nvoid main() {}\n"), 4, 2, &needs,
                                &rewritten);
    CHECK(t && rewritten && strcmp(t, "#version 420\nvoid main() {}\n") == 0);
    free(t);
    /* kept: 4.3 and later (the same pointer, the same bytes), another first line */
    static const int minors[][2] = {{4, 3}, {4, 4}, {4, 5}, {4, 6}, {5, 0}, {3, 3}};
    for (size_t i = 0; i < sizeof minors / sizeof minors[0]; i++) {
        char *in = dup(src);
        rewritten = true;
        needs = 99;
        char *o = rhi_gl_glsl_for_version(in, minors[i][0], minors[i][1], &needs, &rewritten);
        CHECK(o == in && !rewritten && needs == 0 && strcmp(o, src) == 0);
        free(o);
    }
    static const char *const kept[] = {
        "#version 460\nvoid main() {}\n", "#version 440\nvoid main() {}\n",
        "#version 4300\nvoid main() {}\n", "// x\n#version 430\nvoid main() {}\n", "#version 430"};
    for (size_t i = 0; i < sizeof kept / sizeof kept[0]; i++) {
        char *in = dup(kept[i]);
        rewritten = true;
        char *o = rhi_gl_glsl_for_version(in, 4, 2, &needs, &rewritten);
        CHECK(o == in && !rewritten && strcmp(o, kept[i]) == 0);
        free(o);
    }
    CHECK(rhi_gl_glsl_for_version(NULL, 4, 2, NULL, NULL) == NULL);
}

int main(void)
{
    static const char text[] =
        "#version 430\n"
        "layout(binding = 1, std140) uniform type_DrawCB { vec4 g_col; } DrawCB;\n"
        "layout(location = 0, index = 1) out vec4 o;\n"
        "void main() { o = DrawCB.g_col; o = o * 0.5; o = o + o; o = o; }\n";
    size_t textLen = sizeof text - 1;
    unsigned char deflated[512] = {0};
    mz_ulong dn = sizeof deflated;
    CHECK(mz_compress2(deflated, &dn, (const unsigned char *)text, (mz_ulong)textLen, 9) == MZ_OK);
    CHECK(dn > 8 && deflated[0] == 0x78); /* a zlib header, what the table's check expects */

    char *out = rhi_gl_inflate_glsl(deflated, dn, textLen);
    CHECK(out != NULL);
    if (out) {
        CHECK(strlen(out) == textLen);
        CHECK(memcmp(out, text, textLen + 1) == 0); /* with the NUL */
        free(out);
    }

    /* a wrong length either way fails */
    CHECK(rhi_gl_inflate_glsl(deflated, dn, textLen + 1) == NULL);
    CHECK(rhi_gl_inflate_glsl(deflated, dn, textLen - 1) == NULL);
    CHECK(rhi_gl_inflate_glsl(deflated, dn, 0) == NULL);
    /* no stream, an empty stream, a truncated one, a corrupt one */
    CHECK(rhi_gl_inflate_glsl(NULL, dn, textLen) == NULL);
    CHECK(rhi_gl_inflate_glsl(deflated, 0, textLen) == NULL);
    CHECK(rhi_gl_inflate_glsl(deflated, dn / 2, textLen) == NULL);
    unsigned char bad[512];
    memcpy(bad, deflated, dn);
    bad[0] = 0x00;
    CHECK(rhi_gl_inflate_glsl(bad, dn, textLen) == NULL);
    memcpy(bad, deflated, dn);
    bad[dn - 1] ^= 0xff; /* the Adler-32 */
    CHECK(rhi_gl_inflate_glsl(bad, dn, textLen) == NULL);

    rewriteCells();
    if (failures) {
        printf("rhi_gl_glsl_test: %d failures\n", failures);
        return 1;
    }
    printf("rhi_gl_glsl_test: ok (%zu bytes of text in %lu deflated)\n", textLen,
           (unsigned long)dn);
    return 0;
}
