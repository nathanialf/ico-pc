/* rhi_gl_shaders_es_test.c (ctest shaders_glsl_es): every entry of the
 * embedded table that has an OpenGL ES text, compiled and linked by the
 * OpenGL backend's OpenGL ES profile (rhi_create_shader: the ES column's
 * deflated text inflated, on an ES 3.1 context its version line rewritten,
 * a separable program of its stage) with the driver's debug output on.  A
 * compile or link failure (the driver's log is the backend's line) or a
 * debug output error fails the run.  The desktop column's twin is
 * port/shaders/test/shaders_glsl_test.c (shaders_glsl).
 *
 * Exit 0 on success, 1 on a failure, 77 (skipped) when no OpenGL ES context
 * can be made or the table was built without the ES column
 * (ICO_SHADERS_GLSL_ES=OFF).  ctest runs it with LIBGL_ALWAYS_SOFTWARE=1 and
 * SDL_VIDEO_DRIVER=offscreen (Mesa's llvmpipe in the container). */
#include "gl/rhi_gl.h"
#include "rhi.h"
#include "shaders_gen.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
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
    unsigned made = 0, failed = 0, none = 0;
    uint64_t ns = 0;
    for (unsigned i = 0; i < g_icoShaderCount; i++) {
        const IcoShaderBlob *b = &g_icoShaders[i];
        if (!b->glsl_es || b->glsl_es_len == 0) {
            none++;
            continue;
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
