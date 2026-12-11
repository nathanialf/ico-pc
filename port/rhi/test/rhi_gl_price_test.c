/* rhi_gl_price_test.c: the OpenGL backends' pricing switches' words
 * (port/rhi/gl/gl_price.c), CPU only: ICO_RHI_GL_SWAP takes "0" alone,
 * ICO_RHI_GL_L3_DEPTH "invalidate" alone (NULL, empty and other words off);
 * the aspects a pass end invalidates are those loaded and not written, none
 * with the switch off; outside a release candidate's build (this test's)
 * neither switch is in force whatever the environment says.  Exit 0 passed,
 * 1 failed. */
#include "gl/gl_price.h"

#include <stdio.h>
#include <stdlib.h>

static int failures;

#define CHECK(cond, what)                                                                          \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "rhi_gl_price: FAIL %s:%d: %s\n", __FILE__, __LINE__, what);           \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

int main(void)
{
    CHECK(gl_price_swap_zero_of("0"), "ICO_RHI_GL_SWAP=0 on");
    CHECK(!gl_price_swap_zero_of(NULL) && !gl_price_swap_zero_of("") &&
              !gl_price_swap_zero_of("1") && !gl_price_swap_zero_of("00"),
          "ICO_RHI_GL_SWAP: every other word off");
    CHECK(gl_price_ds_invalidate_of("invalidate"), "ICO_RHI_GL_L3_DEPTH=invalidate on");
    CHECK(!gl_price_ds_invalidate_of(NULL) && !gl_price_ds_invalidate_of("") &&
              !gl_price_ds_invalidate_of("1") && !gl_price_ds_invalidate_of("Invalidate"),
          "ICO_RHI_GL_L3_DEPTH: every other word off");
    CHECK(gl_price_ds_gone(true, 3u, 0u) == 3u, "both loaded, none written: both gone");
    CHECK(gl_price_ds_gone(true, 3u, 2u) == 1u, "the stencil written: the depth alone gone");
    CHECK(gl_price_ds_gone(true, 1u, 0u) == 1u, "the stencil not loaded (cleared): not gone");
    CHECK(gl_price_ds_gone(true, 3u, 3u) == 0u, "both written: none gone");
    CHECK(gl_price_ds_gone(false, 3u, 0u) == 0u, "the switch off: none gone");
#if !(defined(ICO_RC_TOOLS) && ICO_RC_TOOLS) && !defined(_WIN32)
    setenv("ICO_RHI_GL_SWAP", "0", 1);
    setenv("ICO_RHI_GL_L3_DEPTH", "invalidate", 1);
    CHECK(!gl_price_swap_zero() && !gl_price_ds_invalidate(),
          "outside a release candidate's build neither switch in force");
#endif
    if (failures) {
        fprintf(stderr, "rhi_gl_price: %d failures\n", failures);
        return 1;
    }
    printf("rhi_gl_price: ok\n");
    return 0;
}
