/* rd_price_env_test.c: the renderer's pricing switches' words
 * (port/render/rd_price_env.c), CPU only: ICO_RHI_GL_TEXTURES_FIRST takes
 * "1" alone (NULL, empty and other words off); outside a release
 * candidate's build (this test's) the switch is not in force whatever the
 * environment says.  Exit 0 passed, 1 failed. */
#include "rd_price_env.h"

#include <stdio.h>
#include <stdlib.h>

static int failures;

#define CHECK(cond, what)                                                                          \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "rd_price_env: FAIL %s:%d: %s\n", __FILE__, __LINE__, what);           \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

int main(void)
{
    CHECK(rd__price_tex_first_of("1"), "ICO_RHI_GL_TEXTURES_FIRST=1 on");
    CHECK(!rd__price_tex_first_of(NULL) && !rd__price_tex_first_of("") &&
              !rd__price_tex_first_of("0") && !rd__price_tex_first_of("yes"),
          "ICO_RHI_GL_TEXTURES_FIRST: every other word off");
#if !(defined(ICO_RC_TOOLS) && ICO_RC_TOOLS) && !defined(_WIN32)
    setenv("ICO_RHI_GL_TEXTURES_FIRST", "1", 1);
    CHECK(!rd__price_tex_first(), "outside a release candidate's build the switch not in force");
#endif
    if (failures) {
        fprintf(stderr, "rd_price_env: %d failures\n", failures);
        return 1;
    }
    printf("rd_price_env: ok\n");
    return 0;
}
