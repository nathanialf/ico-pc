/* gl_es_iface.c: OpenGL ES varyings paired between the stages
 * (gl_es_iface.h).  No GL call. */
#include "gl_es_iface.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char gl_es_iface_empty_fragment[] = "#version 310 es\n"
                                          "precision highp float;\n"
                                          "precision highp int;\n"
                                          "void main()\n"
                                          "{\n"
                                          "}\n";

/* the next word of s (letters, digits, '_') into w; s past it */
static const char *gl_es_word(const char *s, char *w, size_t cap)
{
    while (*s == ' ' || *s == '\t') {
        s++;
    }
    size_t n = 0;
    while (isalnum((unsigned char)*s) || *s == '_') {
        if (n + 1 < cap) {
            w[n++] = *s;
        }
        s++;
    }
    w[n] = '\0';
    return s;
}

/* w into a field of cap bytes, cut to fit */
static void gl_es_copy(char *dst, size_t cap, const char *w)
{
    size_t n = strlen(w);
    if (n >= cap) {
        n = cap - 1u;
    }
    memcpy(dst, w, n);
    dst[n] = '\0';
}

static bool gl_es_is(const char *w, const char *const *set)
{
    for (; *set; set++) {
        if (strcmp(w, *set) == 0) {
            return true;
        }
    }
    return false;
}

/* one line (len bytes) into v when it declares a varying in the wanted
 * direction */
static bool gl_es_parse(const char *line, size_t len, bool outputs, GlEsVarying *v)
{
    static const char *const interps[] = {"flat", "noperspective", "smooth", NULL};
    static const char *const auxs[] = {"centroid", "sample", NULL};
    static const char *const precs[] = {"highp", "mediump", "lowp", NULL};
    char buf[192];
    while (len > 0 && (*line == ' ' || *line == '\t')) {
        line++;
        len--;
    }
    while (len > 0 && (line[len - 1] == ' ' || line[len - 1] == '\r' || line[len - 1] == '\t')) {
        len--;
    }
    if (len == 0 || len >= sizeof buf || line[len - 1] != ';' || strncmp(line, "layout(", 7) != 0) {
        return false;
    }
    memcpy(buf, line, len);
    buf[len] = '\0';
    const char *close = strchr(buf, ')');
    const char *loc = strstr(buf, "location");
    if (!close || !loc || loc > close || strstr(buf, "index") != NULL) {
        return false; /* no location, or a fragment output's index */
    }
    const char *eq = strchr(loc, '=');
    if (!eq || eq > close) {
        return false;
    }
    memset(v, 0, sizeof(*v));
    v->location = atoi(eq + 1);
    v->count = 1;
    const char *p = close + 1;
    char w[32];
    bool dirSeen = false;
    for (int guard = 0; guard < 8; guard++) {
        const char *q = gl_es_word(p, w, sizeof w);
        if (!w[0]) {
            return false;
        }
        if (gl_es_is(w, interps)) {
            gl_es_copy(v->interp, sizeof v->interp, w);
        } else if (gl_es_is(w, auxs)) {
            gl_es_copy(v->aux, sizeof v->aux, w);
        } else if (gl_es_is(w, precs)) {
            /* not compared (gl_es_iface.h) */
        } else if (strcmp(w, "in") == 0 || strcmp(w, "out") == 0) {
            if (dirSeen || (strcmp(w, "out") == 0) != outputs) {
                return false;
            }
            dirSeen = true;
        } else if (!dirSeen) {
            return false; /* a uniform, a buffer block... */
        } else {
            gl_es_copy(v->type, sizeof v->type, w);
            p = q;
            break;
        }
        p = q;
    }
    if (!v->type[0]) {
        return false;
    }
    const char *q = gl_es_word(p, w, sizeof w); /* the name */
    if (!w[0] || strncmp(w, "gl_", 3) == 0) {
        return false;
    }
    while (*q == ' ') {
        q++;
    }
    if (*q == '[') {
        v->count = atoi(q + 1);
        if (v->count < 1) {
            return false;
        }
    }
    /* a matrix takes a location per column */
    if (strncmp(v->type, "mat", 3) == 0 && isdigit((unsigned char)v->type[3])) {
        v->count *= v->type[3] - '0';
    }
    gl_es_copy(v->line, sizeof v->line, buf);
    return true;
}

int gl_es_iface_list(const char *text, bool outputs, GlEsVarying *out, int max)
{
    int n = 0;
    for (const char *p = text; p && *p && n < max;) {
        const char *e = strchr(p, '\n');
        const size_t len = e ? (size_t)(e - p) : strlen(p);
        if (gl_es_parse(p, len, outputs, &out[n])) {
            n++;
        }
        p = e ? e + 1 : p + len;
    }
    return n;
}

int gl_es_iface_differs(const GlEsVarying *a, const GlEsVarying *b)
{
    if (strcmp(a->type, b->type) != 0 || a->count != b->count) {
        return 1;
    }
    /* no qualifier is smooth's default */
    const char *ia = a->interp[0] ? a->interp : "smooth";
    const char *ib = b->interp[0] ? b->interp : "smooth";
    if (strcmp(ia, ib) != 0 || strcmp(a->aux, b->aux) != 0) {
        return 2;
    }
    return 0;
}

/* the declaration of v in the other direction, named ico_es_pad_<loc> */
static int gl_es_pad_line(const GlEsVarying *v, bool asOutputs, char *out, size_t cap)
{
    char arr[16] = "";
    if (v->count > 1 && strncmp(v->type, "mat", 3) != 0) {
        snprintf(arr, sizeof arr, "[%d]", v->count);
    }
    const char *prec = strstr(v->line, "highp")     ? "highp "
                       : strstr(v->line, "mediump") ? "mediump "
                       : strstr(v->line, "lowp")    ? "lowp "
                                                    : "";
    return snprintf(out, cap, "layout(location = %d) %s%s%s%s%s %s%s ico_es_pad_%d%s;\n",
                    v->location, v->interp, v->interp[0] ? " " : "", v->aux, v->aux[0] ? " " : "",
                    asOutputs ? "out" : "in", prec, v->type, v->location, arr);
}

char *gl_es_iface_pad(const char *text, const GlEsVarying *add, int n, bool asOutputs)
{
    static const char ext[] = "#extension GL_NV_shader_noperspective_interpolation : require\n";
    if (!text) {
        return NULL;
    }
    const size_t tl = strlen(text);
    bool needExt = false;
    for (int i = 0; i < n; i++) {
        needExt |= strcmp(add[i].interp, "noperspective") == 0;
    }
    needExt = needExt && strstr(text, "GL_NV_shader_noperspective_interpolation") == NULL;
    /* the end of the header: #version, #extension (and #if lines around
       them), precision statements, blank lines */
    size_t at = 0, versionEnd = 0;
    for (const char *p = text; *p;) {
        const char *e = strchr(p, '\n');
        const size_t len = e ? (size_t)(e - p + 1) : strlen(p);
        const char *s = p;
        while (*s == ' ' || *s == '\t') {
            s++;
        }
        const bool header = *s == '#' || strncmp(s, "precision ", 10) == 0 || *s == '\n' ||
                            *s == '\r' || *s == '\0';
        if (!header) {
            break;
        }
        if (strncmp(s, "#version", 8) == 0) {
            versionEnd = (size_t)(p - text) + len;
        }
        at = (size_t)(p - text) + len;
        p += len;
    }
    size_t cap = tl + sizeof ext + (size_t)n * 160u + 1u;
    char *out = malloc(cap);
    if (!out) {
        return NULL;
    }
    size_t o = 0;
    if (needExt) {
        memcpy(out, text, versionEnd);
        o = versionEnd;
        memcpy(out + o, ext, sizeof ext - 1);
        o += sizeof ext - 1;
        memcpy(out + o, text + versionEnd, at - versionEnd);
        o += at - versionEnd;
    } else {
        memcpy(out, text, at);
        o = at;
    }
    for (int i = 0; i < n; i++) {
        const int k = gl_es_pad_line(&add[i], asOutputs, out + o, cap - o);
        if (k <= 0 || (size_t)k >= cap - o) {
            free(out);
            return NULL;
        }
        o += (size_t)k;
    }
    memcpy(out + o, text + at, tl - at);
    o += tl - at;
    out[o] = '\0';
    return out;
}

/* gl_es_iface.h gl_es_text_version */
int gl_es_text_version(const char *text)
{
    static const char v[] = "#version ";
    if (text == NULL || strncmp(text, v, sizeof v - 1u) != 0) {
        return 0;
    }
    int n = 0;
    for (const char *s = text + sizeof v - 1u; *s >= '0' && *s <= '9' && n < 10000; s++) {
        n = n * 10 + (*s - '0');
    }
    return n;
}

char *gl_es_iface_empty_fragment_for(const char *vsText)
{
    const char *nl = vsText != NULL ? strchr(vsText, '\n') : NULL;
    const char *body = strchr(gl_es_iface_empty_fragment, '\n');
    if (gl_es_text_version(vsText) == 0 || nl == NULL || body == NULL) {
        return NULL;
    }
    const size_t a = (size_t)(nl - vsText), b = strlen(body);
    char *out = malloc(a + b + 1u);
    if (out != NULL) {
        memcpy(out, vsText, a);
        memcpy(out + a, body, b + 1u);
    }
    return out;
}
