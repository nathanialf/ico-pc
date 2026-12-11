/* rd_gl_lean_test.c: which lean entries made under Vulkan the OpenGL
 * library's backends make (port/render/rd_gl_lean.c), CPU only:
 * ICO_RD_GL_LEAN's words (comma-separated paste, volumes, composites, all;
 * none, off or 0; an unknown word ignored), and the units each backend
 * kind makes: Vulkan every one; OpenGL and OpenGL ES every one by default,
 * outside a release candidate's build whatever the word, inside one the
 * named units alone, none for none, off or 0, the default for a word
 * naming none; Direct3D none.  Exit 0 passed, 1 failed. */
#include "rd_gl_lean.h"

#include <stdio.h>

#include "rhi.h"

static int failures;

#define CHECK(cond, what)                                                                          \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "rd_gl_lean: FAIL %s:%d: %s\n", __FILE__, __LINE__, what);             \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

int main(void)
{
    bool none = true;
    CHECK(rd__gl_lean_of(NULL, &none) == 0u && !none, "no word: no unit");
    CHECK(rd__gl_lean_of("", &none) == 0u && !none, "an empty word: no unit");
    CHECK(rd__gl_lean_of("paste", NULL) == RD_GL_LEAN_PASTE, "paste");
    CHECK(rd__gl_lean_of("volumes", NULL) == RD_GL_LEAN_VOLUMES, "volumes");
    CHECK(rd__gl_lean_of("composites", NULL) == RD_GL_LEAN_COMPOSITES, "composites");
    CHECK(rd__gl_lean_of("all", NULL) == RD_GL_LEAN_ALL, "all");
    CHECK(rd__gl_lean_of("volumes,composites", NULL) ==
              (RD_GL_LEAN_VOLUMES | RD_GL_LEAN_COMPOSITES),
          "a comma-separated pair");
    CHECK(rd__gl_lean_of("volume,composites,", NULL) == RD_GL_LEAN_COMPOSITES,
          "an unknown word ignored, the known one kept, a trailing comma");
    CHECK(rd__gl_lean_of("none", &none) == 0u && none, "none");
    CHECK(rd__gl_lean_of("off", &none) == 0u && none, "off");
    CHECK(rd__gl_lean_of("0", &none) == 0u && none, "0");
    CHECK(rd__gl_lean_of("00", &none) == 0u && !none, "00 is no word");
    CHECK(rd__gl_lean_of("Volumes", NULL) == 0u, "the words are lower case");

    /* Vulkan: every unit, whatever the word */
    CHECK(rd__gl_lean_units(RHI_BACKEND_VULKAN, NULL, false) == RD_GL_LEAN_ALL, "Vulkan");
    CHECK(rd__gl_lean_units(RHI_BACKEND_VULKAN, "none", true) == RD_GL_LEAN_ALL,
          "Vulkan ignores the word");
    /* OpenGL and OpenGL ES */
    static const int kGl[2] = {RHI_BACKEND_OPENGL, RHI_BACKEND_OPENGL_ES};
    CHECK(RD_GL_LEAN_DEFAULT == RD_GL_LEAN_ALL, "the default is every unit");
    for (int i = 0; i < 2; i++) {
        CHECK(rd__gl_lean_units(kGl[i], NULL, false) == RD_GL_LEAN_ALL,
              "OpenGL: every unit by default");
        CHECK(rd__gl_lean_units(kGl[i], "paste", false) == RD_GL_LEAN_ALL,
              "OpenGL outside a release candidate: the word not read");
        CHECK(rd__gl_lean_units(kGl[i], "0", false) == RD_GL_LEAN_ALL,
              "OpenGL outside a release candidate: 0 not read");
        CHECK(rd__gl_lean_units(kGl[i], NULL, true) == RD_GL_LEAN_ALL,
              "a release candidate without the word: the default");
        CHECK(rd__gl_lean_units(kGl[i], "", true) == RD_GL_LEAN_ALL,
              "a release candidate, an empty word: the default");
        CHECK(rd__gl_lean_units(kGl[i], "paste", true) == RD_GL_LEAN_PASTE,
              "a release candidate: the paste alone");
        CHECK(rd__gl_lean_units(kGl[i], "volumes", true) == RD_GL_LEAN_VOLUMES,
              "a release candidate: the volumes alone");
        CHECK(rd__gl_lean_units(kGl[i], "paste,composites", true) ==
                  (RD_GL_LEAN_PASTE | RD_GL_LEAN_COMPOSITES),
              "a release candidate: the paste and the composites");
        CHECK(rd__gl_lean_units(kGl[i], "all", true) == RD_GL_LEAN_ALL, "a release candidate: all");
        CHECK(rd__gl_lean_units(kGl[i], "none", true) == 0u, "a release candidate: none");
        CHECK(rd__gl_lean_units(kGl[i], "off", true) == 0u, "a release candidate: off");
        CHECK(rd__gl_lean_units(kGl[i], "0", true) == 0u, "a release candidate: 0");
        CHECK(rd__gl_lean_units(kGl[i], "volume", true) == RD_GL_LEAN_ALL,
              "a release candidate, a word naming no unit: the default");
    }
    /* Direct3D: none */
    CHECK(rd__gl_lean_units(RHI_BACKEND_D3D11, "all", true) == 0u, "Direct3D 11");
    CHECK(rd__gl_lean_units(RHI_BACKEND_D3D12, NULL, false) == 0u, "Direct3D 12");
    if (failures) {
        fprintf(stderr, "rd_gl_lean: %d failures\n", failures);
        return 1;
    }
    printf("rd_gl_lean: ok\n");
    return 0;
}
