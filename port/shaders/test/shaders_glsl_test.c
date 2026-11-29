/* shaders_glsl_test.c: every entry of the embedded table that has GLSL,
 * compiled and linked by the OpenGL backend (rhi_create_shader: the
 * deflated text inflated, a separable program of its stage) with the
 * driver's debug output on.  A compile or link failure (the driver's log is
 * the backend's line) or a debug output error fails the run.  The _dstrov
 * builds need a fragment shader interlock extension (their text stops with
 * #error without one): on a device without RhiLimits.fragmentInterlock they
 * are counted as skipped, not compiled.  --list prints each entry's sizes.
 *
 * --rewrite (shaders_glsl_rewrite, CPU only, no context): every entry's
 * text through the OpenGL 4.2 context's version line
 * (port/rhi/gl/gl_glsl.c rhi_gl_glsl_for_version): each starts "#version
 * 430"; on 4.2 the result starts "#version 420", then exactly one
 * "#extension <name> : require" line per construct found, in order, then
 * the text after its first line byte for byte; the storage-block extension
 * exactly where the text has a std430 block (an independent count); only
 * the storage-block and arrays-of-arrays extensions in the table (a module
 * that needs another fails here until it is reviewed); fx_blur4_ps's array
 * of arrays found; on 4.3, 4.5 and 4.6 the same pointer and bytes.
 *
 * Exit 0 on success, 1 on a failure, 77 (skipped) when no OpenGL context
 * can be made or the table was built without GLSL (ICO_SHADERS_GLSL=OFF).
 * ctest runs it with LIBGL_ALWAYS_SOFTWARE=1 and SDL_VIDEO_DRIVER=offscreen
 * (Mesa's llvmpipe in the container); shaders_glsl_gl42 with llvmpipe held
 * to OpenGL 4.2 and GLSL 4.20 (port/shaders/test/CMakeLists.txt), where
 * every module compiles only through the rewritten version line. */
#include "gl/gl_glsl.h"
#include "gl/rhi_gl.h"
#include "rhi.h"
#include "shaders_gen.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef ICO_SHADERS_NO_GLSL
static int endsWith(const char *s, const char *tail)
{
    const size_t n = strlen(s), k = strlen(tail);
    return n >= k && strcmp(s + n - k, tail) == 0;
}
#endif

#ifndef ICO_SHADERS_NO_GLSL
/* --rewrite: the table's texts through rhi_gl_glsl_for_version */
static int rewriteTable(void)
{
    unsigned modules = 0, ssbo = 0, aoa = 0, failed = 0;
    bool blurSeen = false;
    for (unsigned i = 0; i < g_icoShaderCount; i++) {
        const IcoShaderBlob *b = &g_icoShaders[i];
        if (!b->glsl) {
            continue;
        }
        char *text = rhi_gl_inflate_glsl(b->glsl, b->glsl_len, b->glsl_text_len);
        if (!text) {
            printf("FAIL %s: its GLSL does not inflate\n", b->name);
            failed++;
            continue;
        }
        modules++;
        static const char v430[] = "#version 430\n";
        if (strncmp(text, v430, sizeof v430 - 1) != 0) {
            printf("FAIL %s: does not start with #version 430\n", b->name);
            failed++;
            free(text);
            continue;
        }
        /* on 4.3 and later: untouched */
        static const int later[][2] = {{4, 3}, {4, 5}, {4, 6}};
        for (size_t k = 0; k < sizeof later / sizeof later[0]; k++) {
            bool rw = true;
            unsigned nd = 99;
            char *same = rhi_gl_glsl_for_version(text, later[k][0], later[k][1], &nd, &rw);
            if (same != text || rw || nd != 0) {
                printf("FAIL %s: rewritten on OpenGL %d.%d\n", b->name, later[k][0], later[k][1]);
                failed++;
            }
        }
        const size_t len = strlen(text);
        char *orig = malloc(len + 1);
        if (!orig) {
            printf("FAIL %s: no memory\n", b->name);
            failed++;
            free(text);
            continue;
        }
        memcpy(orig, text, len + 1);
        const bool hasStd430 = strstr(orig, "std430") != NULL;
        unsigned needs = 0;
        bool rewritten = false;
        char *t = rhi_gl_glsl_for_version(text, 4, 2, &needs, &rewritten);
        if (!t || !rewritten) {
            printf("FAIL %s: not rewritten on OpenGL 4.2\n", b->name);
            failed++;
            free(t);
            free(orig);
            continue;
        }
        /* the expected head: #version 420 and one line per bit, in order */
        char head[512];
        size_t hl = (size_t)snprintf(head, sizeof head, "#version 420\n");
        for (unsigned e = 0; e < RHI_GL_GLSL_EXT_COUNT; e++) {
            if (needs & (1u << e)) {
                hl += (size_t)snprintf(head + hl, sizeof head - hl, "#extension %s : require\n",
                                       rhi_gl_glsl_ext_name(1u << e));
            }
        }
        const char *rest = orig + (sizeof v430 - 1);
        if (strncmp(t, head, hl) != 0 || strcmp(t + hl, rest) != 0) {
            printf("FAIL %s: the rewritten text is not \"#version 420\", its extension lines and "
                   "the rest byte for byte\n",
                   b->name);
            failed++;
        }
        if (((needs & RHI_GL_GLSL_SSBO) != 0) != hasStd430) {
            printf("FAIL %s: the storage-block extension %s, a std430 block %s\n", b->name,
                   (needs & RHI_GL_GLSL_SSBO) ? "written" : "not written",
                   hasStd430 ? "in the text" : "not in it");
            failed++;
        }
        if (needs & ~(unsigned)(RHI_GL_GLSL_SSBO | RHI_GL_GLSL_ARRAYS_OF_ARRAYS)) {
            printf("FAIL %s: needs an extension no module needed before (bits 0x%x): check it "
                   "against the 4.2 context's list (port/rhi/gl/gl_device.c s_gl42Needs)\n",
                   b->name, needs);
            failed++;
        }
        ssbo += (needs & RHI_GL_GLSL_SSBO) ? 1u : 0u;
        aoa += (needs & RHI_GL_GLSL_ARRAYS_OF_ARRAYS) ? 1u : 0u;
        if (strcmp(b->name, "fx_blur4_ps") == 0) {
            blurSeen = true;
            if (!(needs & RHI_GL_GLSL_ARRAYS_OF_ARRAYS)) {
                printf("FAIL fx_blur4_ps: its array of arrays (uint _182[6][6]) not found\n");
                failed++;
            }
        }
        free(t);
        free(orig);
    }
    printf("shaders_glsl --rewrite: %u modules, %u with a storage block, %u with an array of "
           "arrays, fx_blur4_ps %s, %u failed\n",
           modules, ssbo, aoa, blurSeen ? "seen" : "not in the table", failed);
    if (modules == 0) {
        printf("FAIL shaders_glsl --rewrite: no module with GLSL\n");
        return 1;
    }
    return failed ? 1 : 0;
}
#endif

int main(int argc, char **argv)
{
    const int list = argc > 1 && strcmp(argv[1], "--list") == 0;
    const int rewrite = argc > 1 && strcmp(argv[1], "--rewrite") == 0;
#ifdef ICO_SHADERS_NO_GLSL
    (void)list;
    (void)rewrite;
    printf("SKIP shaders_glsl: the table was built without GLSL (ICO_SHADERS_GLSL=OFF)\n");
    return 77;
#else
    if (rewrite) {
        return rewriteTable();
    }
    if (!rhi_create_backend("opengl")) {
        printf("SKIP shaders_glsl: the OpenGL backend is not linked into this build\n");
        return 77;
    }
    RhiDeviceDesc dd = {NULL, false, true, "shaders_glsl_test", NULL};
    if (!rhi_init(&dd)) {
        printf("SKIP shaders_glsl: no OpenGL context (see messages above)\n");
        return 77;
    }
    const RhiLimits *lim = rhi_limits();
    printf("shaders_glsl: %s, fragment interlock %s, debug output %s\n", rhi_adapter_name(),
           lim->fragmentInterlock ? "yes" : "no", rhi_gl_debug_active() ? "on" : "off");
    unsigned made = 0, failed = 0, skipped = 0, none = 0;
    uint64_t ns = 0;
    for (unsigned i = 0; i < g_icoShaderCount; i++) {
        const IcoShaderBlob *b = &g_icoShaders[i];
        if (!b->glsl) {
            none++;
            continue;
        }
        const int interlock = endsWith(b->name, "_dstrov");
        if (list) {
            printf("  %-28s %-8s glsl %6zu B deflated, %7zu B text%s\n", b->name,
                   b->stage == ICO_SHADER_STAGE_VERTEX ? "vertex" : "fragment", b->glsl_len,
                   b->glsl_text_len, interlock ? ", interlock" : "");
        }
        if (interlock && !lim->fragmentInterlock) {
            skipped++;
            continue;
        }
        RhiShaderDesc d;
        memset(&d, 0, sizeof(d));
        d.stage = (RhiShaderStage)b->stage; /* ICO_SHADER_STAGE_* equal RhiShaderStage */
        d.bytecode = b->glsl;
        d.bytecodeSize = b->glsl_len;
        d.textSize = b->glsl_text_len;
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
    const uint32_t errors = rhi_gl_debug_error_count();
    printf("shaders_glsl: %u compiled in %.0f ms, %u failed, %u skipped (no interlock), %u "
           "without GLSL, %u debug output errors\n",
           made, (double)ns / 1e6, failed, skipped, none, errors);
    if (made == 0) {
        printf("FAIL shaders_glsl: nothing compiled\n");
        return 1;
    }
    if (failed || errors) {
        return 1;
    }
    printf("shaders_glsl: all checks passed\n");
    return 0;
#endif
}
