/* rd_price_env_test.c: the renderer's pricing switches' words
 * (port/render/rd_price_env.c), CPU only: ICO_RHI_GL_TEXTURES_FIRST takes
 * "1" alone, ICO_RD_TWEEN_SHADOW "skip" alone, ICO_RD_TWEEN_WARP "stub"
 * alone (NULL, empty and other words off); a tween form is taken on a
 * tick's later picture alone (not its first, not a keep frame, not a replay
 * that presents nothing) and never with the switch off; outside a release
 * candidate's build (this test's) no switch is in force whatever the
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
    CHECK(rd__price_tween_shadow_of("skip") == RD_TWEEN_SHADOW_SKIP, "ICO_RD_TWEEN_SHADOW=skip");
    CHECK(rd__price_tween_shadow_of(NULL) == RD_TWEEN_OFF &&
              rd__price_tween_shadow_of("hold") == RD_TWEEN_OFF &&
              rd__price_tween_shadow_of("1") == RD_TWEEN_OFF,
          "ICO_RD_TWEEN_SHADOW: every other word off");
    CHECK(rd__price_tween_warp_of("stub") == RD_TWEEN_WARP_STUB, "ICO_RD_TWEEN_WARP=stub");
    CHECK(rd__price_tween_warp_of(NULL) == RD_TWEEN_OFF &&
              rd__price_tween_warp_of("") == RD_TWEEN_OFF &&
              rd__price_tween_warp_of("skip") == RD_TWEEN_OFF,
          "ICO_RD_TWEEN_WARP: every other word off");
    CHECK(rd__price_tween_takes(RD_TWEEN_SHADOW_SKIP, 0, 0, true), "a later picture takes it");
    CHECK(!rd__price_tween_takes(RD_TWEEN_SHADOW_SKIP, 1, 0, true), "a tick's first does not");
    CHECK(!rd__price_tween_takes(RD_TWEEN_SHADOW_SKIP, 0, 1, true), "a keep frame does not");
    CHECK(!rd__price_tween_takes(RD_TWEEN_SHADOW_SKIP, 0, 0, false),
          "a replay presenting nothing does not");
    CHECK(!rd__price_tween_takes(RD_TWEEN_OFF, 0, 0, true), "the switch off: not taken");
#if !(defined(ICO_RC_TOOLS) && ICO_RC_TOOLS) && !defined(_WIN32)
    setenv("ICO_RHI_GL_TEXTURES_FIRST", "1", 1);
    setenv("ICO_RD_TWEEN_SHADOW", "skip", 1);
    setenv("ICO_RD_TWEEN_WARP", "stub", 1);
    CHECK(!rd__price_tex_first() && rd__price_tween_shadow() == RD_TWEEN_OFF &&
              rd__price_tween_warp() == RD_TWEEN_OFF,
          "outside a release candidate's build no switch in force");
#endif
    if (failures) {
        fprintf(stderr, "rd_price_env: %d failures\n", failures);
        return 1;
    }
    printf("rd_price_env: ok\n");
    return 0;
}
