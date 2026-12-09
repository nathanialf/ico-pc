/* gl_glsl.c: inflating the table's GLSL, and its version line for an
 * OpenGL 4.2 context; the OpenGL ES column's text and its version line for
 * an ES 3.1 context (gl_glsl.h). */
#include "gl_glsl.h"
#include "miniz.h"
#include <stdarg.h>
#include <stdio.h>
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

/* ------------------------------------------ the OpenGL ES replacements
 * rhi_gl_glsl_es_fall (gl_glsl.h): the text rewritten line by line (the
 * noperspective declarations), then the storage blocks and their reads,
 * then the main wrapper. */

/* a growing text; bad on no memory */
typedef struct FallText {
    char *p;
    size_t n, cap;
    bool bad;
} FallText;

static void fall_put(FallText *t, const char *s, size_t n)
{
    if (t->bad) {
        return;
    }
    if (t->n + n + 1u > t->cap) {
        size_t cap = t->cap ? t->cap : 4096u;
        while (cap < t->n + n + 1u) {
            cap *= 2u;
        }
        char *g = realloc(t->p, cap);
        if (!g) {
            t->bad = true;
            return;
        }
        t->p = g;
        t->cap = cap;
    }
    memcpy(t->p + t->n, s, n);
    t->n += n;
    t->p[t->n] = '\0';
}

static void fall_str(FallText *t, const char *s)
{
    fall_put(t, s, strlen(s));
}

static void fall_fmt(FallText *t, const char *fmt, ...)
{
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    const int k = vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (k < 0 || (size_t)k >= sizeof buf) {
        t->bad = true;
        return;
    }
    fall_put(t, buf, (size_t)k);
}

/* the most noperspective declarations and storage blocks one text has */
#define FALL_VARYINGS_MAX 32
#define FALL_BLOCKS_MAX 8
#define FALL_NAME_MAX 64

typedef struct FallVarying {
    char type[96]; /* "vec4", or "highp vec4" in a fragment text */
    char name[FALL_NAME_MAX];
} FallVarying;

typedef struct FallBlock {
    char name[FALL_NAME_MAX];
    unsigned binding;
} FallBlock;

/* whether `word` stands at p as a whole word */
static bool fall_word_at(const char *text, const char *p, const char *word)
{
    const size_t n = strlen(word);
    return strncmp(p, word, n) == 0 && !is_ident(p[n]) && (p == text || !is_ident(p[-1]));
}

static bool fall_has_word(const char *text, const char *word)
{
    for (const char *p = strstr(text, word); p; p = strstr(p + 1, word)) {
        if (fall_word_at(text, p, word)) {
            return true;
        }
    }
    return false;
}

/* the next word at *p (spaces skipped) into w; false when there is none */
static bool fall_take_word(const char **p, char *w, size_t cap)
{
    const char *s = *p;
    while (*s == ' ' || *s == '\t') {
        s++;
    }
    size_t n = 0;
    while (is_ident(*s)) {
        if (n + 1u >= cap) {
            return false;
        }
        w[n++] = *s++;
    }
    w[n] = '\0';
    *p = s;
    return n > 0;
}

/* One line (without its newline) of a text with noperspective: written to
 * o rewritten, its varying recorded in v[*nv].  False on a form the rewrite
 * does not know (*err). */
static bool fall_np_line(FallText *o, const char *line, size_t len, bool vertex, FallVarying *v,
                         unsigned *nv, const char **err)
{
    static const char ext[] = "#extension GL_NV_shader_noperspective_interpolation";
    if (len >= sizeof ext - 1u && strncmp(line, ext, sizeof ext - 1u) == 0) {
        return true; /* the extension the device lacks: dropped */
    }
    char buf[256];
    const char *np = NULL;
    if (len < sizeof buf) {
        memcpy(buf, line, len);
        buf[len] = '\0';
        for (const char *q = strstr(buf, "noperspective"); q; q = strstr(q + 1, "noperspective")) {
            if (fall_word_at(buf, q, "noperspective")) {
                np = q;
                break;
            }
        }
    }
    if (!np) {
        for (size_t k = 0; len >= sizeof buf && k + 13u <= len; k++) {
            if (strncmp(line + k, "noperspective", 13) == 0) {
                *err = "a noperspective line longer than the rewrite reads";
                return false;
            }
        }
        fall_put(o, line, len);
        fall_put(o, "\n", 1);
        return true;
    }
    /* layout(location = N) noperspective in|out [highp] TYPE NAME; */
    if (strncmp(buf, "layout(", 7) != 0 || buf[len - 1u] != ';') {
        *err = "noperspective outside a layout(location) declaration";
        return false;
    }
    const char *p = np + 13;
    char dir[8], w1[40], w2[40], name[FALL_NAME_MAX];
    if (!fall_take_word(&p, dir, sizeof dir) || strcmp(dir, vertex ? "out" : "in") != 0) {
        *err = vertex ? "a noperspective varying that is not an output of the vertex text"
                      : "a noperspective varying that is not an input of the fragment text";
        return false;
    }
    if (!fall_take_word(&p, w1, sizeof w1)) {
        *err = "a noperspective declaration without a type";
        return false;
    }
    const bool prec =
        strcmp(w1, "highp") == 0 || strcmp(w1, "mediump") == 0 || strcmp(w1, "lowp") == 0;
    w2[0] = '\0';
    if (prec && !fall_take_word(&p, w2, sizeof w2)) {
        *err = "a noperspective declaration without a type";
        return false;
    }
    if (!fall_take_word(&p, name, sizeof name)) {
        *err = "a noperspective declaration without a name";
        return false;
    }
    while (*p == ' ') {
        p++;
    }
    if (strcmp(p, ";") != 0) {
        *err = "a noperspective array or a declaration of two names";
        return false;
    }
    if (*nv >= FALL_VARYINGS_MAX) {
        *err = "more noperspective varyings than the rewrite holds";
        return false;
    }
    FallVarying *r = &v[(*nv)++];
    snprintf(r->type, sizeof r->type, "%s%s%s", w1, prec ? " " : "", prec ? w2 : "");
    snprintf(r->name, sizeof r->name, "%s", name);
    /* the line without the qualifier: up to it, then what follows it */
    const size_t at = (size_t)(np - buf);
    const char *after = np + 13;
    while (*after == ' ') {
        after++;
    }
    fall_put(o, buf, at);
    if (vertex) {
        fall_str(o, after);
        fall_put(o, "\n", 1);
        return true;
    }
    /* the input renamed, the global of its old name the wrapper writes */
    fall_fmt(o, "%s %s %s_ico_np;\n%s %s;\n", dir, r->type, r->name, r->type, r->name);
    return true;
}

/* The storage blocks of a text: each `layout(binding = N, std430) readonly
 * buffer X { uvec4 _m0[]; } name;` recorded and cut from the text into o,
 * replaced by its texture, base and fetch helper (f: units, locations,
 * width).  Returns the blocks, -1 on a form the rewrite does not know. */
static int fall_blocks(FallText *o, const char *text, const RhiGlEsFall *f, const char *only,
                       FallBlock *bl, const char **err)
{
    int nb = 0;
    const char *from = text;
    for (const char *p = strstr(text, "buffer"); p; p = strstr(p + 1, "buffer")) {
        if (!fall_word_at(text, p, "buffer")) {
            continue;
        }
        /* the declaration's line */
        const char *ls = p;
        while (ls > text && ls[-1] != '\n') {
            ls--;
        }
        if (strncmp(ls, "layout(", 7) != 0) {
            *err = "a storage block not declared with layout(binding)";
            return -1;
        }
        const char *close = strchr(ls, ')');
        const char *bind = strstr(ls, "binding");
        if (!close || close > p || !bind || bind > close) {
            *err = "a storage block without a binding";
            return -1;
        }
        const char *eq = strchr(bind, '=');
        if (!eq || eq > close) {
            *err = "a storage block without a binding";
            return -1;
        }
        const unsigned binding = (unsigned)strtoul(eq + 1, NULL, 10);
        bool readonly = false;
        for (const char *q = close + 1; q < p; q++) {
            readonly = readonly || fall_word_at(text, q, "readonly");
        }
        if (!readonly) {
            *err = "a storage block the vertex text writes";
            return -1;
        }
        const char *q = p + 6;
        char word[FALL_NAME_MAX];
        if (!fall_take_word(&q, word, sizeof word)) {
            *err = "a storage block without a type name";
            return -1;
        }
        if (only && strcmp(word, only) != 0) {
            continue; /* kept a storage block */
        }
        while (*q == ' ' || *q == '\n' || *q == '\r' || *q == '\t') {
            q++;
        }
        if (*q != '{') {
            *err = "a storage block without its members";
            return -1;
        }
        const char *end = strchr(q, '}');
        if (!end) {
            *err = "a storage block without its members";
            return -1;
        }
        /* the one member */
        const char *m = q + 1;
        while (*m == ' ' || *m == '\n' || *m == '\r' || *m == '\t') {
            m++;
        }
        const char *me = end;
        while (me > m && (me[-1] == ' ' || me[-1] == '\n' || me[-1] == '\r' || me[-1] == '\t')) {
            me--;
        }
        static const char member[] = "uvec4 _m0[];";
        if ((size_t)(me - m) != sizeof member - 1u || strncmp(m, member, sizeof member - 1u) != 0) {
            *err = "a storage block whose member is not uvec4 _m0[]";
            return -1;
        }
        const char *n = end + 1;
        char name[FALL_NAME_MAX];
        if (!fall_take_word(&n, name, sizeof name)) {
            *err = "a storage block without an instance name";
            return -1;
        }
        while (*n == ' ') {
            n++;
        }
        if (*n != ';') {
            *err = "a storage block array";
            return -1;
        }
        if (nb >= FALL_BLOCKS_MAX || binding >= 32u) {
            *err = "more storage blocks (or a higher binding) than the rewrite holds";
            return -1;
        }
        for (int i = 0; i < nb; i++) {
            if (bl[i].binding == binding) {
                *err = "two storage blocks at one binding";
                return -1;
            }
        }
        snprintf(bl[nb].name, sizeof bl[nb].name, "%s", name);
        bl[nb].binding = binding;
        nb++;
        fall_put(o, from, (size_t)(ls - from));
        if (f->bufferTex) {
            fall_fmt(o,
                     "layout(binding = %u) uniform highp usamplerBuffer ico_vsb_tex%u;\n"
                     "layout(location = %u) uniform highp uint ico_vsb_base%u;\n"
                     "highp uvec4 ico_vsb_fetch%u(highp uint i)\n{\n"
                     "    return texelFetch(ico_vsb_tex%u, int(ico_vsb_base%u + i));\n"
                     "}\n",
                     f->unitBase + binding, binding, f->locationBase + binding, binding, binding,
                     binding, binding);
            from = n + 1;
            p = n;
            continue;
        }
        const unsigned mask = (1u << f->texShift) - 1u;
        fall_fmt(o,
                 "layout(binding = %u) uniform highp usampler2D ico_vsb_tex%u;\n"
                 "layout(location = %u) uniform highp uint ico_vsb_base%u;\n",
                 f->unitBase + binding, binding, f->locationBase + binding, binding);
        fall_fmt(o,
                 "highp uvec4 ico_vsb_fetch%u(highp uint i)\n{\n"
                 "    highp uint j = ico_vsb_base%u + i;\n"
                 "    return texelFetch(ico_vsb_tex%u, ivec2(int(j & %uu), int(j >> %uu)), 0);\n"
                 "}\n",
                 binding, binding, binding, mask, f->texShift);
        from = n + 1;
        p = n;
    }
    fall_str(o, from);
    return nb;
}

static bool fall_has_block(const char *text, const char *type);

/* the text's blocks counted (the vertex limit's question) */
static int fall_count_blocks(const char *text)
{
    int n = 0;
    for (const char *p = strstr(text, "buffer"); p; p = strstr(p + 1, "buffer")) {
        n += fall_word_at(text, p, "buffer") ? 1 : 0;
    }
    return n;
}

/* [from, to) of text into o with each `name._m0[i]` of a block read as
 * ico_vsb_fetch<binding>(uint(i)) (nested reads too).  False on a block
 * name used otherwise or an unclosed index (*err). */
static bool fall_reads(FallText *o, const char *text, size_t from, size_t to, const FallBlock *bl,
                       int nb, unsigned *fetches, const char **err)
{
    size_t i = from, run = from;
    while (i < to) {
        if (!is_ident_start(text[i]) || (i > 0 && is_ident(text[i - 1]))) {
            i++;
            continue;
        }
        size_t e = i;
        while (e < to && is_ident(text[e])) {
            e++;
        }
        int hit = -1;
        for (int b = 0; b < nb && hit < 0; b++) {
            const size_t n = strlen(bl[b].name);
            hit = (e - i == n && strncmp(text + i, bl[b].name, n) == 0) ? b : -1;
        }
        if (hit < 0) {
            i = e;
            continue;
        }
        if (to - e < 5u || strncmp(text + e, "._m0[", 5) != 0) {
            *err = "a storage block used other than by an element read";
            return false;
        }
        size_t k = e + 5u, depth = 1;
        size_t j = k;
        for (; j < to && depth > 0; j++) {
            depth += text[j] == '[' ? 1u : 0u;
            depth -= text[j] == ']' ? 1u : 0u;
        }
        if (depth != 0) {
            *err = "a storage block read without its closing bracket";
            return false;
        }
        j--; /* the closing bracket */
        fall_put(o, text + run, i - run);
        fall_fmt(o, "ico_vsb_fetch%u(uint(", bl[hit].binding);
        if (!fall_reads(o, text, k, j, bl, nb, fetches, err)) {
            return false;
        }
        fall_str(o, "))");
        (*fetches)++;
        i = run = j + 1u;
    }
    fall_put(o, text + run, to - run);
    return true;
}

char *rhi_gl_glsl_es_fall(char *text, bool vertex, const RhiGlEsFall *f, RhiGlEsFallDone *out)
{
    RhiGlEsFallDone none;
    if (!out) {
        out = &none;
    }
    memset(out, 0, sizeof(*out));
    if (!text || !f) {
        return text;
    }
    const bool np =
        (f->what & RHI_GL_ES_FALL_NOPERSPECTIVE) && fall_has_word(text, "noperspective");
    const bool allBlocks = vertex && (f->what & RHI_GL_ES_FALL_VERTEX_BLOCKS) &&
                           fall_count_blocks(text) > (f->vertexBlocks > 0 ? f->vertexBlocks : 0);
    const char *only = !allBlocks && vertex && (f->what & RHI_GL_ES_FALL_ONLY_BLOCK) && f->only &&
                               fall_has_block(text, f->only)
                           ? f->only
                           : NULL;
    const bool blocks = allBlocks || only;
    const bool remap = vertex && (f->what & RHI_GL_ES_FALL_DEPTH_REMAP);
    if (!np && !blocks && !remap) {
        return text;
    }
    if (strncmp(text, "#version ", 9) != 0 || !strchr(text, '\n')) {
        out->error = "a text without its version line";
        free(text);
        return NULL;
    }
    FallVarying v[FALL_VARYINGS_MAX];
    unsigned nv = 0;
    const char *err = NULL;
    FallText a = {0};
    /* 1: the noperspective lines */
    if (np) {
        for (const char *p = text; *p;) {
            const char *e = strchr(p, '\n');
            const size_t len = e ? (size_t)(e - p) : strlen(p);
            if (!fall_np_line(&a, p, len, vertex, v, &nv, &err)) {
                break;
            }
            p = e ? e + 1 : p + len;
        }
    } else {
        fall_str(&a, text);
    }
    free(text);
    text = NULL;
    if (err || a.bad) {
        out->error = err ? err : "no memory";
        free(a.p);
        return NULL;
    }
    /* 2: the storage blocks and their reads */
    if (blocks) {
        FallBlock bl[FALL_BLOCKS_MAX];
        FallText b = {0}, c = {0};
        const int nb = fall_blocks(&b, a.p, f, only, bl, &err);
        free(a.p);
        if (nb > 0 && !b.bad && fall_reads(&c, b.p, 0, b.n, bl, nb, &out->fetches, &err) &&
            !c.bad) {
            for (int i = 0; i < nb; i++) {
                out->points |= 1u << bl[i].binding;
            }
            out->done |= RHI_GL_ES_FALL_VERTEX_BLOCKS;
        }
        free(b.p);
        if (err || b.bad || c.bad || nb <= 0) {
            out->error = err ? err : nb <= 0 ? "no storage block found" : "no memory";
            free(c.p);
            return NULL;
        }
        a = c;
    }
    if (nv > 0) {
        out->done |= RHI_GL_ES_FALL_NOPERSPECTIVE;
        out->varyings = nv;
    }
    if (remap) {
        out->done |= RHI_GL_ES_FALL_DEPTH_REMAP;
    }
    /* 3: the wrapper, where a rewrite runs after or before the main */
    const bool wrap = vertex ? (nv > 0 || remap) : nv > 0;
    if (!wrap) {
        return a.p;
    }
    FallText w = {0};
    const char *nl = strchr(a.p, '\n');
    const char *mainName = vertex ? "ico_gl_vertex_main" : "ico_gl_fragment_main";
    fall_put(&w, a.p, (size_t)(nl + 1 - a.p));
    fall_fmt(&w, "#define main %s\n", mainName);
    fall_str(&w, nl + 1);
    fall_str(&w, "\n#undef main\nvoid main()\n{\n");
    if (vertex) {
        fall_fmt(&w, "    %s();\n", mainName);
        for (unsigned i = 0; i < nv; i++) {
            fall_fmt(&w,
                     "    {\n        precise %s ico_np = %s * gl_Position.w;\n"
                     "        %s = ico_np;\n    }\n",
                     v[i].type, v[i].name, v[i].name);
        }
        if (remap) {
            fall_str(&w,
                     "    {\n        precise float ico_z = 2.0 * gl_Position.z - gl_Position.w;\n"
                     "        gl_Position.z = ico_z;\n    }\n");
        }
        fall_str(&w, "    gl_Position.y = -gl_Position.y;\n");
        out->wrapped = true;
    } else {
        for (unsigned i = 0; i < nv; i++) {
            fall_fmt(&w,
                     "    {\n        precise %s ico_np = %s_ico_np * gl_FragCoord.w;\n"
                     "        %s = ico_np;\n    }\n",
                     v[i].type, v[i].name, v[i].name);
        }
        fall_fmt(&w, "    %s();\n", mainName);
    }
    fall_str(&w, "}\n");
    free(a.p);
    if (w.bad) {
        out->error = "no memory";
        free(w.p);
        return NULL;
    }
    return w.p;
}

/* a read-only storage block of this type name in the text (`readonly
 * buffer <type>`: rhi_gl_glsl_es_fall's ONLY_BLOCK) */
static bool fall_has_block(const char *text, const char *type)
{
    const size_t n = strlen(type);
    for (const char *p = strstr(text, "readonly buffer "); p;
         p = strstr(p + 1, "readonly buffer ")) {
        const char *w = p + 16;
        if (strncmp(w, type, n) == 0 && !is_ident(w[n])) {
            return true;
        }
    }
    return false;
}
