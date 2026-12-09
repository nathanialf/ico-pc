/* gl_es_fix.c: a release candidate's A/B on the OpenGL ES shader texts,
 * ICO_RHI_GL_TEXT_FIX=fetch|mix|both (no config key): each text rewritten
 * before it is compiled into a form the GLSL ES 3.20 specification gives
 * the same value, so a self-test that fails on one driver with the text as
 * SPIRV-Cross wrote it and passes with the rewrite names the construct the
 * driver gets wrong:
 *   fetch  texelFetchOffset(s, P, lod, offset) written as
 *          texelFetch(s, (P) + (offset), lod) (section 8.9.2: "Fetch a single
 *          texel as in texelFetch, offset by offset");
 *   mix    mix(ivecN(...), ivecN(...), bvecN(...)) (and uvecN) written as a
 *          function of the text's own selecting each component by its bool
 *          (section 8.3: "Selects which vector each returned component comes
 *          from").
 * The crack straight self-test (rd_crack_straight.c) failed on the Adreno
 * 640 with every rc on OpenGL ES and passed on Vulkan and llvmpipe; its
 * texts hold both constructs, and on that driver it passed with the fetch
 * rewrite alone.  The first rewritten text and its counts are logged once.
 *
 * The module's own (RhiShaderDesc.textFix, RHI_TEXT_FIX_FETCH): the
 * renderer makes a module again with the fetch rewrite where its self-test
 * failed with the text as written (rd_crack_straight.c), each such text
 * logged.  The tests' ICO_GL_FAKE_FETCH_OFFSET=<name,...|*> makes the
 * named modules' texelFetchOffset calls that are left after the rewrites
 * read the texel at P, the offset dropped: a driver that reads the
 * constant-offset fetch wrong, the build host's way to the renderer's
 * retry. */
#include "gl_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { FIX_FETCH = 1, FIX_MIX = 2 };

static int fx_mode(void);
static char *fx_fetch(char *text, unsigned *count, bool drop);
static bool fx_fake(const char *name);
static char *fx_mix(char *text, unsigned *count);

char *gl_es_text_fix(char *text, const char *name, uint32_t asked)
{
    if (!gl_profile_es() || !text) {
        return text;
    }
    const int mode = fx_mode() | ((asked & RHI_TEXT_FIX_FETCH) ? FIX_FETCH : 0);
    unsigned fetch = 0, mix = 0, dropped = 0;
    if (mode & FIX_FETCH) {
        text = fx_fetch(text, &fetch, false);
    }
    if (text && (asked & RHI_TEXT_FIX_FETCH)) {
        GL_LOG_DIRECT("shader %s: its ES text's %u texelFetchOffset calls written as "
                      "texelFetch(P + offset), the renderer's ask (its self-test)",
                      name ? name : "?", fetch);
    }
    if (text && fx_fake(name)) {
        text = fx_fetch(text, &dropped, true);
        if (text && dropped) {
            GL_LOG_DIRECT("shader %s: ICO_GL_FAKE_FETCH_OFFSET: %u texelFetchOffset calls read "
                          "the texel at P, the offset dropped (tests)",
                          name ? name : "?", dropped);
        }
    }
    if (!fx_mode()) {
        return text; /* the env switch's log below only */
    }
    if (text && (mode & FIX_MIX)) {
        text = fx_mix(text, &mix);
    }
    static unsigned s_texts;
    if (text && (fetch || mix)) {
        if (s_texts++ == 0) {
            GL_LOG_DIRECT("ICO_RHI_GL_TEXT_FIX: the ES texts' texelFetchOffset calls written as "
                          "texelFetch(P + offset) %s, their integer mix by a bool vector as a "
                          "selecting function %s (the first: %s, %u and %u)",
                          (mode & FIX_FETCH) ? "on" : "off", (mode & FIX_MIX) ? "on" : "off",
                          name ? name : "?", fetch, mix);
        }
    }
    return text;
}

/* ------------------------------------------------------------- helpers */

static int fx_mode(void)
{
    static int s_mode = -1;
    if (s_mode < 0) {
        const char *e = getenv("ICO_RHI_GL_TEXT_FIX");
        s_mode = !e                        ? 0
                 : strcmp(e, "fetch") == 0 ? FIX_FETCH
                 : strcmp(e, "mix") == 0   ? FIX_MIX
                 : strcmp(e, "both") == 0  ? FIX_FETCH | FIX_MIX
                                           : 0;
        if (e && e[0] && s_mode == 0) {
            GL_LOG_DIRECT("ICO_RHI_GL_TEXT_FIX=%.16s is not fetch, mix or both: the texts as "
                          "written",
                          e);
        }
    }
    return s_mode;
}

/* the argument spans of the call whose '(' is at open: up to max, each
 * [start, end) at the call's top level; the index just after ')' in *close.
 * 0 where the text ends first */
static int fx_args(const char *t, size_t open, size_t *start, size_t *end, int max, size_t *close)
{
    int depth = 0, n = 0;
    size_t a = open + 1;
    for (size_t i = open; t[i]; i++) {
        const char c = t[i];
        if (c == '(' || c == '[') {
            depth++;
        } else if (c == ')' || c == ']') {
            depth--;
            if (depth == 0) {
                if (n < max) {
                    start[n] = a;
                    end[n] = i;
                }
                *close = i + 1;
                return n + 1;
            }
        } else if (c == ',' && depth == 1) {
            if (n < max) {
                start[n] = a;
                end[n] = i;
            }
            n++;
            a = i + 1;
        }
    }
    return 0;
}

/* a growing output text */
typedef struct FxBuf {
    char *p;
    size_t n, cap;
    bool bad;
} FxBuf;

static void fx_put(FxBuf *b, const char *s, size_t k)
{
    if (b->bad) {
        return;
    }
    if (b->n + k + 1 > b->cap) {
        size_t cap = b->cap ? b->cap : 4096u;
        while (b->n + k + 1 > cap) {
            cap *= 2u;
        }
        char *q = realloc(b->p, cap);
        if (!q) {
            b->bad = true;
            return;
        }
        b->p = q;
        b->cap = cap;
    }
    memcpy(b->p + b->n, s, k);
    b->n += k;
    b->p[b->n] = '\0';
}

static void fx_puts(FxBuf *b, const char *s)
{
    fx_put(b, s, strlen(s));
}

/* the text freed; the new one (NULL: no memory) */
static char *fx_done(char *text, FxBuf *b)
{
    free(text);
    if (b->bad) {
        free(b->p);
        return NULL;
    }
    return b->p;
}

static bool fx_ident_before(const char *t, size_t at)
{
    if (at == 0) {
        return false;
    }
    const char c = t[at - 1];
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

static char *fx_fetch(char *text, unsigned *count, bool drop)
{
    static const char kCall[] = "texelFetchOffset(";
    if (!strstr(text, kCall)) {
        return text;
    }
    FxBuf b = {0};
    size_t from = 0;
    for (const char *hit = strstr(text, kCall); hit; hit = strstr(text + from, kCall)) {
        const size_t at = (size_t)(hit - text);
        size_t s[4], e[4], close = 0;
        if (fx_ident_before(text, at) ||
            fx_args(text, at + sizeof kCall - 2u, s, e, 4, &close) != 4) {
            fx_put(&b, text + from, at + sizeof kCall - 1u - from);
            from = at + sizeof kCall - 1u;
            continue;
        }
        fx_put(&b, text + from, at - from);
        fx_puts(&b, "texelFetch(");
        fx_put(&b, text + s[0], e[0] - s[0]);
        fx_puts(&b, ", (");
        fx_put(&b, text + s[1], e[1] - s[1]);
        if (!drop) {
            fx_puts(&b, ") + (");
            fx_put(&b, text + s[3], e[3] - s[3]);
        }
        fx_puts(&b, "), ");
        fx_put(&b, text + s[2], e[2] - s[2]);
        fx_puts(&b, ")");
        from = close;
        (*count)++;
    }
    fx_puts(&b, text + from);
    return fx_done(text, &b);
}

/* the type of an argument written as a constructor ("ivec2(...)"), its
 * leading blanks skipped: "ivec2", ... or NULL */
static const char *fx_ctor(const char *t, size_t s, size_t e)
{
    static const char *const kTypes[] = {"ivec2", "ivec3", "ivec4", "uvec2", "uvec3",
                                         "uvec4", "bvec2", "bvec3", "bvec4"};
    while (s < e && (t[s] == ' ' || t[s] == '\t')) {
        s++;
    }
    for (size_t i = 0; i < sizeof kTypes / sizeof kTypes[0]; i++) {
        if (e - s > 6 && strncmp(t + s, kTypes[i], 5) == 0 && t[s + 5] == '(') {
            return kTypes[i];
        }
    }
    return NULL;
}

static char *fx_mix(char *text, unsigned *count)
{
    static const char kCall[] = "mix(";
    if (!strstr(text, kCall)) {
        return text;
    }
    FxBuf b = {0};
    size_t from = 0;
    unsigned used = 0; /* the helpers the text calls: bit (type, size) */
    for (const char *hit = strstr(text, kCall); hit; hit = strstr(text + from, kCall)) {
        const size_t at = (size_t)(hit - text);
        size_t s[3], e[3], close = 0;
        const char *ta = NULL, *tb = NULL, *tc = NULL;
        if (!fx_ident_before(text, at) &&
            fx_args(text, at + sizeof kCall - 2u, s, e, 3, &close) == 3) {
            ta = fx_ctor(text, s[0], e[0]);
            tb = fx_ctor(text, s[1], e[1]);
            tc = fx_ctor(text, s[2], e[2]);
        }
        if (!ta || !tb || !tc || ta[0] == 'b' || strcmp(ta, tb) != 0 || tc[0] != 'b' ||
            ta[4] != tc[4]) {
            fx_put(&b, text + from, at + sizeof kCall - 1u - from);
            from = at + sizeof kCall - 1u;
            continue;
        }
        const unsigned bit = 1u << ((ta[0] == 'u' ? 3u : 0u) + (unsigned)(ta[4] - '2'));
        used |= bit;
        fx_put(&b, text + from, at - from);
        char head[24];
        snprintf(head, sizeof head, "ico_mix_%s(", ta);
        fx_puts(&b, head);
        from = at + sizeof kCall - 1u;
        (*count)++;
    }
    fx_puts(&b, text + from);
    char *out = fx_done(text, &b);
    /* the helpers, before main */
    char *main = out && used ? strstr(out, "\nvoid main()") : NULL;
    if (!main) {
        return out;
    }
    FxBuf h = {0};
    fx_put(&h, out, (size_t)(main - out) + 1u);
    static const char *const kComp[] = {"x", "y", "z", "w"};
    for (unsigned k = 0; k < 6u; k++) {
        if (!(used & (1u << k))) {
            continue;
        }
        const unsigned n = 2u + k % 3u;
        const char *ty = k < 3u ? "ivec" : "uvec";
        char line[320];
        int l = snprintf(line, sizeof line,
                         "%s%u ico_mix_%s%u(%s%u a, %s%u b, bvec%u c)\n{\n"
                         "    return %s%u(",
                         ty, n, ty, n, ty, n, ty, n, n, ty, n);
        for (unsigned i = 0; i < n && l > 0 && (size_t)l < sizeof line; i++) {
            l += snprintf(line + l, sizeof line - (size_t)l, "%sc.%s ? b.%s : a.%s", i ? ", " : "",
                          kComp[i], kComp[i], kComp[i]);
        }
        if (l > 0 && (size_t)l < sizeof line) {
            snprintf(line + l, sizeof line - (size_t)l, ");\n}\n\n");
        }
        fx_puts(&h, line);
    }
    fx_puts(&h, main + 1);
    return fx_done(out, &h);
}

/* ICO_GL_FAKE_FETCH_OFFSET names the module (or is "*") */
static bool fx_fake(const char *name)
{
    const char *list = getenv("ICO_GL_FAKE_FETCH_OFFSET");
    if (!list || !list[0] || !name) {
        return false;
    }
    const size_t nl = strlen(name);
    for (const char *p = list; p && *p;) {
        const char *e = strchr(p, ',');
        const size_t k = e ? (size_t)(e - p) : strlen(p);
        if ((k == nl && strncmp(p, name, k) == 0) || (k == 1 && p[0] == '*')) {
            return true;
        }
        p = e ? e + 1 : NULL;
    }
    return false;
}
