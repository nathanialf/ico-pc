/* rhi_gl_shaders_es_test.c (ctest shaders_glsl_es): every entry of the
 * embedded table that has an OpenGL ES text, compiled and linked by the
 * OpenGL backend's OpenGL ES profile (rhi_create_shader: the ES column's
 * deflated text inflated, on an ES 3.1 context its version line rewritten,
 * a separable program of its stage) with the driver's debug output on.  A
 * compile or link failure (the driver's log is the backend's line) or a
 * debug output error fails the run.  The desktop column's twin is
 * port/shaders/test/shaders_glsl_test.c (shaders_glsl).
 *
 * With --fall WORD,WORD... (the replacements for a device that lacks a
 * feature, under the tests' fakes: ICO_GL_FAKE_NO_EXT, ICO_GL_FAKE_VERTEX_SSBO;
 * docs/port/BACKENDS.md "Replacements") the device must use each named one
 * (noperspective, vertex-blocks, buffers) and the backend's
 * counts of the texts each rewrite changed (rhi_gl_es_fall_counts) must
 * equal this program's own count from the texts: the ones with
 * noperspective, the vertex ones with more storage blocks than the device's
 * vertex limit; with --only also --fall's texts alone
 * are compiled (each one the rewrites change).
 *
 * Exit 0 on success, 1 on a failure, 77 (skipped) when no OpenGL ES context
 * can be made or the table was built without the ES column
 * (ICO_SHADERS_GLSL_ES=OFF).  ctest runs it with LIBGL_ALWAYS_SOFTWARE=1 and
 * SDL_VIDEO_DRIVER=offscreen (Mesa's llvmpipe in the container). */
#include "gl/gl_glsl.h"
#include "gl/rhi_gl.h"
#include "rhi.h"
#include "shaders_gen.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* whether a whole word stands in text */
static bool hasWord(const char *text, const char *w)
{
    const size_t n = strlen(w);
    for (const char *p = strstr(text, w); p; p = strstr(p + 1, w)) {
        const bool before =
            p == text || !(p[-1] == '_' || (p[-1] >= 'a' && p[-1] <= 'z') ||
                           (p[-1] >= 'A' && p[-1] <= 'Z') || (p[-1] >= '0' && p[-1] <= '9'));
        const char a = p[n];
        const bool after = !(a == '_' || (a >= 'a' && a <= 'z') || (a >= 'A' && a <= 'Z') ||
                             (a >= '0' && a <= '9'));
        if (before && after) {
            return true;
        }
    }
    return false;
}

/* a storage block the text writes: a "buffer" declaration without
   readonly before the word on its line (gl_glsl.c's rule) */
static bool writesBlock(const char *text)
{
    for (const char *p = strstr(text, "buffer"); p; p = strstr(p + 1, "buffer")) {
        const char *ls = p;
        while (ls > text && ls[-1] != '\n') {
            ls--;
        }
        if (strncmp(ls, "layout(", 7) != 0 || !hasWord(p, "buffer") || p[6] != ' ') {
            continue;
        }
        bool ro = false;
        for (const char *q = ls; q + 8 <= p && !ro; q++) {
            ro = strncmp(q, "readonly", 8) == 0;
        }
        if (!ro) {
            return true;
        }
    }
    return false;
}

static int countWord(const char *text, const char *w)
{
    int n = 0;
    const size_t len = strlen(w);
    for (const char *p = strstr(text, w); p; p = strstr(p + len, w)) {
        n += (p == text || p[-1] == ' ' || p[-1] == '\n') && (p[len] == ' ' || p[len] == '\n');
    }
    return n;
}

int main(int argc, char **argv)
{
    const char *fall = NULL;
    bool only = false;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--fall") == 0 && i + 1 < argc) {
            fall = argv[++i];
        } else if (strcmp(argv[i], "--only") == 0) {
            only = true;
        }
    }
#ifdef ICO_SHADERS_NO_GLSL_ES
    printf("SKIP shaders_glsl_es: the table was built without the OpenGL ES column\n");
    return 77;
#else
    if (!rhi_create_backend("opengles")) {
        printf("SKIP shaders_glsl_es: the OpenGL ES backend is not linked into this build\n");
        return 77;
    }
    RhiDeviceDesc dd = {NULL, false, true, "shaders_glsl_es_test", NULL};
    if (!rhi_init(&dd)) {
        printf("SKIP shaders_glsl_es: no OpenGL ES context (see messages above)\n");
        return 77;
    }
    printf("shaders_glsl_es: %s, debug output %s\n", rhi_adapter_name(),
           rhi_gl_debug_active() ? "on" : "off");
    unsigned made = 0, failed = 0, none = 0, refusedWrites = 0;
    uint64_t ns = 0;
    RhiGlEsFallCounts used;
    rhi_gl_es_fall_counts(&used);
    const int vertexLimit = (int)rhi_limits()->vertexStorageBlocks;
    uint32_t wantNp = 0, wantVb = 0;
    for (unsigned i = 0; i < g_icoShaderCount; i++) {
        const IcoShaderBlob *b = &g_icoShaders[i];
        if (!b->glsl_es || b->glsl_es_len == 0) {
            none++;
            continue;
        }
        if (fall) {
            /* what the rewrites should change in this text */
            char *t = rhi_gl_inflate_glsl_es(b->glsl_es, b->glsl_es_len, b->glsl_es_text_len);
            if (!t) {
                printf("FAIL %s: its ES text does not inflate\n", b->name);
                failed++;
                continue;
            }
            const bool vertex = b->stage == RHI_STAGE_VERTEX;
            const bool np =
                (used.used & RHI_GL_ES_FALL_NOPERSPECTIVE) && hasWord(t, "noperspective");
            const bool over = (used.used & RHI_GL_ES_FALL_VERTEX_BLOCKS) && vertex &&
                              countWord(t, "buffer") > vertexLimit;
            /* a vertex text that writes a storage block past the limit (the
               VU record's store modules, made only where the vertex stage
               takes their blocks: rd_vu_record.c) has no replacement: the
               backend refuses it (gl_glsl.c), and must */
            const bool writes = over && writesBlock(t);
            const bool vb = over && !writes;
            free(t);
            wantNp += np;
            wantVb += vb;
            if (writes) {
                RhiShaderDesc w;
                memset(&w, 0, sizeof(w));
                w.stage = (RhiShaderStage)b->stage;
                w.bytecode = b->glsl_es;
                w.bytecodeSize = b->glsl_es_len;
                w.textSize = b->glsl_es_text_len;
                w.entryPoint = b->entry;
                w.debugName = b->name;
                const RhiShader r = rhi_create_shader(&w);
                if (r.id) {
                    printf("FAIL %s: writes a storage block past the vertex limit %d, compiled\n",
                           b->name, vertexLimit);
                    failed++;
                    rhi_destroy_shader(r);
                } else {
                    refusedWrites++;
                }
                continue;
            }
            if (only && !np && !vb) {
                continue;
            }
        }
        RhiShaderDesc d;
        memset(&d, 0, sizeof(d));
        d.stage = (RhiShaderStage)b->stage; /* ICO_SHADER_STAGE_* equal RhiShaderStage */
        d.bytecode = b->glsl_es;
        d.bytecodeSize = b->glsl_es_len;
        d.textSize = b->glsl_es_text_len;
        d.entryPoint = b->entry;
        d.debugName = b->name;
        const uint64_t t0 = SDL_GetTicksNS();
        const RhiShader s = rhi_create_shader(&d);
        ns += SDL_GetTicksNS() - t0;
        if (!s.id) {
            printf("FAIL %s: not compiled (the backend's line above)\n", b->name);
            failed++;
            continue;
        }
        made++;
        rhi_destroy_shader(s);
    }
    rhi_wait_idle();
    rhi_shutdown();
    if (fall) {
        /* each replacement named is the device's, and rewrote every text
           that needs it */
        RhiGlEsFallCounts c;
        rhi_gl_es_fall_counts(&c);

        static const struct {
            const char *word;
            unsigned bit;
        } kinds[] = {{"noperspective", RHI_GL_ES_FALL_NOPERSPECTIVE},
                     {"vertex-blocks", RHI_GL_ES_FALL_VERTEX_BLOCKS},
                     {"buffers", RHI_GL_ES_FALL_BUFFERS}};

        for (size_t k = 0; k < sizeof kinds / sizeof kinds[0]; k++) {
            const bool named = strstr(fall, kinds[k].word) != NULL;
            if (named != ((c.used & kinds[k].bit) != 0)) {
                printf("FAIL shaders_glsl_es: the replacement %s is %s on this device, %s\n",
                       kinds[k].word, (c.used & kinds[k].bit) ? "used" : "not used",
                       named ? "--fall names it" : "--fall does not name it");
                failed++;
            }
        }
        if (c.noperspective != wantNp || c.vertexBlocks != wantVb) {
            printf("FAIL shaders_glsl_es: texts rewritten: noperspective %u (want %u), vertex "
                   "blocks %u (want %u)\n",
                   c.noperspective, wantNp, c.vertexBlocks, wantVb);
            failed++;
        }
        if (!c.noperspective && !c.vertexBlocks && !(c.used & RHI_GL_ES_FALL_BUFFERS)) {
            printf("FAIL shaders_glsl_es: --fall %s, and no text was rewritten\n", fall);
            failed++;
        }
        printf("shaders_glsl_es: replacements %s: texts rewritten: noperspective %u, vertex "
               "blocks %u (the device's vertex limit %d); %u vertex texts that write a storage "
               "block past it refused\n",
               fall, c.noperspective, c.vertexBlocks, vertexLimit, refusedWrites);
    }
    const uint32_t errors = rhi_gl_debug_error_count();
    printf("shaders_glsl_es: %u compiled in %.0f ms, %u failed, %u without an ES text, %u debug "
           "output errors\n",
           made, (double)ns / 1e6, failed, none, errors);
    if (made == 0) {
        printf("FAIL shaders_glsl_es: nothing compiled\n");
        return 1;
    }
    if (failed || errors) {
        return 1;
    }
    printf("shaders_glsl_es: all checks passed\n");
    return 0;
#endif
}
