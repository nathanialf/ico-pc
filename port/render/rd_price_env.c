/* rd_price_env.c: the renderer's pricing switches' words (rd_price_env.h). */
#include "rd_price_env.h"

#include <stdlib.h>
#include <string.h>

bool rd__price_tex_first_of(const char *word)
{
    return word != NULL && strcmp(word, "1") == 0;
}

#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
static int s_tex = -1; /* -1 not read */

bool rd__price_tex_first(void)
{
    if (s_tex < 0) {
        s_tex = rd__price_tex_first_of(getenv("ICO_RHI_GL_TEXTURES_FIRST")) ? 1 : 0;
    }
    return s_tex == 1;
}
#else
bool rd__price_tex_first(void)
{
    return false; /* a release candidate's switch alone */
}
#endif
