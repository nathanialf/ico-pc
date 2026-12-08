/* gl_glsl.c: inflating the table's GLSL, and its version line for an
 * OpenGL 4.2 context; the OpenGL ES column's text and its version line for
 * an ES 3.1 context (gl_glsl.h). */
#include "gl_glsl.h"
#include "miniz.h"
#include <stdlib.h>
#include <string.h>

char *rhi_gl_inflate_glsl(const void *deflated, size_t len, size_t textLen)
{
    if (!deflated || len == 0 || textLen == 0 || len > 0x7fffffffu || textLen > 0x7fffffffu) {
        return NULL;
    }
    char *text = malloc(textLen + 1);
    if (!text) {
        return NULL;
    }
    mz_ulong n = (mz_ulong)textLen;
    int rc =
        mz_uncompress((unsigned char *)text, &n, (const unsigned char *)deflated, (mz_ulong)len);
    if (rc != MZ_OK || n != (mz_ulong)textLen) {
        free(text);
        return NULL;
    }
    text[textLen] = '\0';
    return text;
}

/* ---------------------------------------------------- GLSL 4.20 rewrite */
static const char *const s_extNames[RHI_GL_GLSL_EXT_COUNT] = {
    "GL_ARB_shader_storage_buffer_object", /* RHI_GL_GLSL_SSBO */
    "GL_ARB_arrays_of_arrays",             /* RHI_GL_GLSL_ARRAYS_OF_ARRAYS */
    "GL_ARB_shader_image_size",            /* RHI_GL_GLSL_IMAGE_SIZE */
    "GL_ARB_texture_query_levels",         /* RHI_GL_GLSL_QUERY_LEVELS */
    "GL_ARB_shader_texture_image_samples", /* RHI_GL_GLSL_SAMPLES */
};

const char *rhi_gl_glsl_ext_name(unsigned bit)
{
    for (unsigned i = 0; i < RHI_GL_GLSL_EXT_COUNT; i++) {
        if (bit == (1u << i)) {
            return s_extNames[i];
        }
    }
    return NULL;
}

static bool is_ident_start(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

static bool is_ident(char c)
{
    return is_ident_start(c) || (c >= '0' && c <= '9');
}

/* The words before an expression that are not a type: "return a[0][1]",
 * "else a[0][1] = x" index a vector or matrix of an array, they declare
 * nothing */
static bool is_statement_word(const char *w, size_t n)
{
    static const char *const words[] = {"return", "else", "case", "do"};
    for (size_t i = 0; i < sizeof words / sizeof words[0]; i++) {
        if (strlen(words[i]) == n && memcmp(words[i], w, n) == 0) {
            return true;
        }
    }
    return false;
}

/* GLSL's basic type names: "uint[6][6](...)" or "uint[2][2] a" is an
 * array of arrays as a type */
static bool is_matrix_name(const char *w, size_t n)
{
    /* matN, matNxM, dmatN, dmatNxM with N, M in 2..4 */
    size_t i = 0;
    if (n > 0 && w[0] == 'd') {
        i = 1;
    }
    if (n < i + 4 || memcmp(w + i, "mat", 3) != 0 || w[i + 3] < '2' || w[i + 3] > '4') {
        return false;
    }
    if (n == i + 4) {
        return true;
    }
    return n == i + 6 && w[i + 4] == 'x' && w[i + 5] >= '2' && w[i + 5] <= '4';
}

static bool is_basic_type(const char *w, size_t n)
{
    static const char *const types[] = {
        "float", "int",   "uint",  "bool",  "double", "vec2",  "vec3",  "vec4",  "ivec2", "ivec3",
        "ivec4", "uvec2", "uvec3", "uvec4", "bvec2",  "bvec3", "bvec4", "dvec2", "dvec3", "dvec4"};
    for (size_t i = 0; i < sizeof types / sizeof types[0]; i++) {
        if (strlen(types[i]) == n && memcmp(types[i], w, n) == 0) {
            return true;
        }
    }
    return is_matrix_name(w, n);
}

static bool word_is(const char *w, size_t n, const char *lit)
{
    return strlen(lit) == n && memcmp(lit, w, n) == 0;
}

/* p at '[': past its matching ']' and the blanks after it, or NULL */
static const char *skip_brackets(const char *p)
{
    int depth = 0;
    for (; *p; p++) {
        if (*p == '[') {
            depth++;
        } else if (*p == ']' && --depth == 0) {
            p++;
            while (*p == ' ' || *p == '\t') {
                p++;
            }
            return p;
        } else if (*p == ';' || *p == '{' || *p == '}') {
            return NULL;
        }
    }
    return NULL;
}

unsigned rhi_gl_glsl_420_needs(const char *text)
{
    unsigned needs = 0;
    if (!text) {
        return 0;
    }
    /* the last two identifiers seen in the code (not in a comment or a
     * preprocessor line) with nothing but blanks between them and after
     * them; afterBrace: a block's closing brace came just before the last
     * one (its instance name: "} name[a][b];") */
    const char *prevW = NULL, *lastW = NULL;
    size_t prevN = 0, lastN = 0;
    bool lineStart = true, braceBefore = false, afterBrace = false;
    for (const char *p = text; *p;) {
        const char c = *p;
        if (c == '\n') {
            lineStart = true;
            p++;
            continue;
        }
        if (c == ' ' || c == '\t' || c == '\r') {
            p++;
            continue;
        }
        if (lineStart && c == '#') {
            /* a preprocessor line (its continuation lines too) */
            while (*p && !(*p == '\n' && p[-1] != '\\')) {
                p++;
            }
            continue;
        }
        lineStart = false;
        if (c == '/' && p[1] == '/') {
            while (*p && *p != '\n') {
                p++;
            }
            continue;
        }
        if (c == '/' && p[1] == '*') {
            const char *e = strstr(p + 2, "*/");
            p = e ? e + 2 : p + strlen(p);
            continue;
        }
        if (is_ident_start(c)) {
            const char *w = p;
            while (is_ident(*p)) {
                p++;
            }
            const size_t n = (size_t)(p - w);
            if (word_is(w, n, "buffer") || word_is(w, n, "std430")) {
                needs |= RHI_GL_GLSL_SSBO;
            } else if (word_is(w, n, "imageSize")) {
                needs |= RHI_GL_GLSL_IMAGE_SIZE;
            } else if (word_is(w, n, "textureQueryLevels")) {
                needs |= RHI_GL_GLSL_QUERY_LEVELS;
            } else if (word_is(w, n, "textureSamples") || word_is(w, n, "imageSamples")) {
                needs |= RHI_GL_GLSL_SAMPLES;
            }
            prevW = lastW;
            prevN = lastN;
            lastW = w;
            lastN = n;
            afterBrace = braceBefore && !prevW;
            braceBefore = false;
            /* a declarator or a type with two sizes: "T name[a][b]" or
             * "basic[a][b]" */
            const char *q = p;
            while (*q == ' ' || *q == '\t') {
                q++;
            }
            if (*q == '[') {
                const bool declarator = prevW && !is_statement_word(prevW, prevN);
                const bool typed = is_basic_type(w, n);
                const char *r = skip_brackets(q);
                if (r && *r == '[') {
                    if (declarator || typed) {
                        needs |= RHI_GL_GLSL_ARRAYS_OF_ARRAYS;
                    } else if (afterBrace) {
                        /* a block's instance ("} b[2][2];"), not a statement
                         * after a closing brace ("}\n m[0][1] = x;") */
                        while (r && *r == '[') {
                            r = skip_brackets(r);
                        }
                        if (r && *r == ';') {
                            needs |= RHI_GL_GLSL_ARRAYS_OF_ARRAYS;
                        }
                    }
                }
            }
            continue;
        }
        /* any other character ends the pair of identifiers */
        prevW = lastW = NULL;
        prevN = lastN = 0;
        braceBefore = c == '}';
        afterBrace = false;
        p++;
    }
    return needs;
}

/* the length of a "#version 430" or "#version 450" first line with its
 * newline, 0 when the text does not start with one */
static size_t version_line(const char *text)
{
    static const char v[] = "#version 4";
    const size_t n = sizeof v - 1u;
    if (strncmp(text, v, n) != 0 || !((text[n] == '3' || text[n] == '5') && text[n + 1] == '0')) {
        return 0;
    }
    const char *p = text + n + 2;
    while (*p == ' ' || *p == '\t' || *p == '\r') {
        p++;
    }
    if (*p == 'c' && strncmp(p, "core", 4) == 0) {
        p += 4;
        while (*p == ' ' || *p == '\t' || *p == '\r') {
            p++;
        }
    }
    if (*p != '\n') {
        return 0;
    }
    return (size_t)(p + 1 - text);
}

char *rhi_gl_glsl_for_version(char *text, int major, int minor, unsigned *needs, bool *rewritten)
{
    if (needs) {
        *needs = 0;
    }
    if (rewritten) {
        *rewritten = false;
    }
    if (!text || major != 4 || minor != 2) {
        return text; /* OpenGL 4.3 or later: the table's text as it is */
    }
    const size_t head = version_line(text);
    if (head == 0) {
        return text; /* neither a 4.30 nor a 4.50 module: as it is, which 4.2 refuses */
    }
    const unsigned bits = rhi_gl_glsl_420_needs(text);
    static const char v420[] = "#version 420\n";
    static const char pre[] = "#extension ";
    static const char post[] = " : require\n";
    size_t add = sizeof v420 - 1u;
    for (unsigned i = 0; i < RHI_GL_GLSL_EXT_COUNT; i++) {
        if (bits & (1u << i)) {
            add += sizeof pre - 1u + strlen(s_extNames[i]) + sizeof post - 1u;
        }
    }
    const size_t len = strlen(text);
    char *out = malloc(len - head + add + 1u);
    if (!out) {
        free(text);
        return NULL;
    }
    char *o = out;
    memcpy(o, v420, sizeof v420 - 1u);
    o += sizeof v420 - 1u;
    for (unsigned i = 0; i < RHI_GL_GLSL_EXT_COUNT; i++) {
        if (bits & (1u << i)) {
            const size_t k = strlen(s_extNames[i]);
            memcpy(o, pre, sizeof pre - 1u);
            o += sizeof pre - 1u;
            memcpy(o, s_extNames[i], k);
            o += k;
            memcpy(o, post, sizeof post - 1u);
            o += sizeof post - 1u;
        }
    }
    memcpy(o, text + head, len - head + 1u);
    free(text);
    if (needs) {
        *needs = bits;
    }
    if (rewritten) {
        *rewritten = true;
    }
    return out;
}

/* ------------------------------------------------- the OpenGL ES column */
static const char s_esVersion320[] = "#version 320 es\n";

static const char *const s_esExtNames[RHI_GL_GLSL_ES_EXT_COUNT] = {
    "GL_EXT_gpu_shader5",      /* RHI_GL_GLSL_ES_GPU_SHADER5 */
    "GL_OES_sample_variables", /* RHI_GL_GLSL_ES_SAMPLE_VARIABLES */
};

char *rhi_gl_inflate_glsl_es(const void *deflated, size_t len, size_t textLen)
{
    char *text = rhi_gl_inflate_glsl(deflated, len, textLen);
    if (text && strncmp(text, s_esVersion320, sizeof s_esVersion320 - 1u) != 0) {
        free(text); /* the desktop column's text, or a stale table */
        return NULL;
    }
    return text;
}

const char *rhi_gl_glsl_es_ext_name(unsigned bit)
{
    for (unsigned i = 0; i < RHI_GL_GLSL_ES_EXT_COUNT; i++) {
        if (bit == (1u << i)) {
            return s_esExtNames[i];
        }
    }
    return NULL;
}

unsigned rhi_gl_glsl_es_310_needs(const char *text)
{
    unsigned needs = 0;
    if (!text) {
        return 0;
    }
    bool lineStart = true;
    for (const char *p = text; *p;) {
        const char c = *p;
        if (c == '\n') {
            lineStart = true;
            p++;
            continue;
        }
        if (c == ' ' || c == '\t' || c == '\r') {
            p++;
            continue;
        }
        if (lineStart && c == '#') {
            /* a preprocessor line (its continuation lines too) */
            while (*p && !(*p == '\n' && p[-1] != '\\')) {
                p++;
            }
            continue;
        }
        lineStart = false;
        if (c == '/' && p[1] == '/') {
            while (*p && *p != '\n') {
                p++;
            }
            continue;
        }
        if (c == '/' && p[1] == '*') {
            const char *e = strstr(p + 2, "*/");
            p = e ? e + 2 : p + strlen(p);
            continue;
        }
        if (is_ident_start(c)) {
            const char *w = p;
            while (is_ident(*p)) {
                p++;
            }
            const size_t n = (size_t)(p - w);
            if (word_is(w, n, "precise")) {
                needs |= RHI_GL_GLSL_ES_GPU_SHADER5;
            } else if (word_is(w, n, "gl_SampleID") || word_is(w, n, "gl_SamplePosition") ||
                       word_is(w, n, "gl_SampleMaskIn") || word_is(w, n, "gl_SampleMask")) {
                needs |= RHI_GL_GLSL_ES_SAMPLE_VARIABLES;
            }
            continue;
        }
        p++;
    }
    return needs;
}

char *rhi_gl_glsl_es_for_version(char *text, int major, int minor, unsigned *needs, bool *rewritten)
{
    return rhi_gl_glsl_es_for_device(text, major, minor, NULL, needs, rewritten);
}

char *rhi_gl_glsl_es_for_device(char *text, int major, int minor, const char *gpuShader5,
                                unsigned *needs, bool *rewritten)
{
    if (needs) {
        *needs = 0;
    }
    if (rewritten) {
        *rewritten = false;
    }
    if (!text || major != 3 || minor != 1) {
        return text; /* OpenGL ES 3.2 or later: the table's text as it is */
    }
    const size_t head = sizeof s_esVersion320 - 1u;
    if (strncmp(text, s_esVersion320, head) != 0) {
        return text; /* not an ESSL 3.20 text: as it is, which 3.1 refuses */
    }
    const unsigned bits = rhi_gl_glsl_es_310_needs(text);
    /* the names written: the device's gpu_shader5 where it gave one */
    const char *names[RHI_GL_GLSL_ES_EXT_COUNT];
    for (unsigned i = 0; i < RHI_GL_GLSL_ES_EXT_COUNT; i++) {
        names[i] = s_esExtNames[i];
    }
    if (gpuShader5 && gpuShader5[0]) {
        names[0] = gpuShader5; /* bit 0: RHI_GL_GLSL_ES_GPU_SHADER5 */
    }
    static const char v310[] = "#version 310 es\n";
    static const char pre[] = "#extension ";
    static const char post[] = " : require\n";
    size_t add = sizeof v310 - 1u;
    for (unsigned i = 0; i < RHI_GL_GLSL_ES_EXT_COUNT; i++) {
        if (bits & (1u << i)) {
            add += sizeof pre - 1u + strlen(names[i]) + sizeof post - 1u;
        }
    }
    const size_t len = strlen(text);
    char *out = malloc(len - head + add + 1u);
    if (!out) {
        free(text);
        return NULL;
    }
    char *o = out;
    memcpy(o, v310, sizeof v310 - 1u);
    o += sizeof v310 - 1u;
    for (unsigned i = 0; i < RHI_GL_GLSL_ES_EXT_COUNT; i++) {
        if (bits & (1u << i)) {
            const size_t k = strlen(names[i]);
            memcpy(o, pre, sizeof pre - 1u);
            o += sizeof pre - 1u;
            memcpy(o, names[i], k);
            o += k;
            memcpy(o, post, sizeof post - 1u);
            o += sizeof post - 1u;
        }
    }
    memcpy(o, text + head, len - head + 1u);
    free(text);
    if (needs) {
        *needs = bits;
    }
    if (rewritten) {
        *rewritten = true;
    }
    return out;
}
