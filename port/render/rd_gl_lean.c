/* rd_gl_lean.c: which lean entries made under Vulkan the OpenGL library's
 * backends make too (rd_gl_lean.h says what and why). */
#include "rd_gl_lean.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h"

/* one comma-separated word against a name */
static bool wordIs(const char *w, size_t n, const char *name)
{
    return strlen(name) == n && strncmp(w, name, n) == 0;
}

unsigned rd__gl_lean_of(const char *word, bool *none)
{
    unsigned units = 0;
    if (none) {
        *none = false;
    }
    if (!word) {
        return 0;
    }
    const char *p = word;
    while (*p) {
        const char *e = strchr(p, ',');
        const size_t n = e ? (size_t)(e - p) : strlen(p);
        if (wordIs(p, n, "paste")) {
            units |= RD_GL_LEAN_PASTE;
        } else if (wordIs(p, n, "volumes")) {
            units |= RD_GL_LEAN_VOLUMES;
        } else if (wordIs(p, n, "composites")) {
            units |= RD_GL_LEAN_COMPOSITES;
        } else if (wordIs(p, n, "all")) {
            units |= RD_GL_LEAN_ALL;
        } else if ((wordIs(p, n, "none") || wordIs(p, n, "off") || wordIs(p, n, "0")) && none) {
            *none = true;
        }
        p += n;
        if (*p == ',') {
            p++;
        }
    }
    return units;
}

unsigned rd__gl_lean_units(int kind, const char *word, bool rc)
{
    if (kind == (int)RHI_BACKEND_VULKAN) {
        return RD_GL_LEAN_ALL;
    }
    if (!rhi_backend_is_gl((RhiBackendKind)kind)) {
        return 0;
    }
    if (!rc) {
        return RD_GL_LEAN_DEFAULT;
    }
    bool none = false;
    const unsigned named = rd__gl_lean_of(word, &none);
    return none ? 0u : (named != 0u ? named : RD_GL_LEAN_DEFAULT);
}

/* ------------------------------------------------------------ the device's
 * (new statics at the file's end) */

static struct {
    bool read; /* the word read (a release candidate's build alone) */
    bool said; /* the units' line logged (for saidKind) */
    const char *word;
    /* the backend the line named: logged again after a Graphics API switch
       to the library's other backend (OpenGL to OpenGL ES or back) */
    RhiBackendKind saidKind;
} s_gl;

bool rd__gl_lean_backend(unsigned unit)
{
    const RhiBackendKind kind = rhi_backend();
#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
    const bool rc = true;
    if (!s_gl.read) {
        s_gl.read = true;
        s_gl.word = getenv("ICO_RD_GL_LEAN"); /* a release candidate's price: no config key */
    }
#else
    const bool rc = false;
#endif
    const unsigned units = rd__gl_lean_units((int)kind, s_gl.word, rc);
    if (rhi_backend_is_gl(kind) && (!s_gl.said || s_gl.saidKind != kind)) {
        s_gl.said = true;
        s_gl.saidKind = kind;
        char how[96];
        if (s_gl.word && s_gl.word[0]) {
            snprintf(how, sizeof(how), "ICO_RD_GL_LEAN=%.48s", s_gl.word);
        } else {
            snprintf(how, sizeof(how), "%s",
                     rc ? "the build's default; ICO_RD_GL_LEAN=0 takes them away"
                        : "the build's default");
        }
        rd__log("gl lean: %s makes the lean entries made under Vulkan for:%s%s%s%s (%s; each "
                "behind its own start-up self-test)",
                rhi_backend_kind_name(kind), (units & RD_GL_LEAN_PASTE) ? " the glow's paste" : "",
                (units & RD_GL_LEAN_VOLUMES) ? " the shadow volumes" : "",
                (units & RD_GL_LEAN_COMPOSITES) ? " the shadow composites" : "",
                units ? "" : " none", how);
    }
    return (units & unit) != 0u;
}
