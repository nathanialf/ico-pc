/*
 * port/platform/gl_switch_rule.c
 *
 * The renderer switch's rules for OpenGL ES (gl_switch_rule.h).  Pure C.
 */
#include "gl_switch_rule.h"

#include <string.h>

static int isGl(const char *name)
{
    return name != NULL && (strcmp(name, "opengl") == 0 || strcmp(name, "opengles") == 0);
}

static int isEs(const char *name)
{
    return name != NULL && strcmp(name, "opengles") == 0;
}

const char *ico_gl_switch_refusal(const char *want, const char *running, uint32_t leftInDriver)
{
    if (leftInDriver == 0 || !isGl(want) || !isGl(running) || strcmp(want, running) == 0) {
        return NULL;
    }
    return isEs(want) ? "an OpenGL compile the driver never finished still holds the desktop "
                        "OpenGL library; OpenGL ES needs it unloaded (restart the game first)"
                      : "an OpenGL ES compile the driver never finished still holds the OpenGL "
                        "ES library; OpenGL needs it unloaded (restart the game first)";
}

double ico_gl_wait_limit_s(const char *name, double hangLimitS)
{
    if (!isEs(name) || hangLimitS <= 0.0) {
        return hangLimitS;
    }
    return hangLimitS > ICO_GLES_COMPILE_WALL_S ? hangLimitS : ICO_GLES_COMPILE_WALL_S;
}

unsigned ico_switch_watch_s(const char *name, double hangLimitS)
{
    if (!isEs(name)) {
        return ICO_SWITCH_WATCH_S;
    }
    const double limit =
        hangLimitS > 0.0 ? ico_gl_wait_limit_s(name, hangLimitS) : ICO_GLES_COMPILE_WALL_S;
    const unsigned watch = (unsigned)(limit + 0.999) + ICO_SWITCH_WATCH_MARGIN_S;
    return watch > ICO_SWITCH_WATCH_S ? watch : ICO_SWITCH_WATCH_S;
}

const char *ico_gles_start_fallback(const char *backend, int vulkanLinked)
{
    return isEs(backend) && vulkanLinked ? "vulkan" : NULL;
}
