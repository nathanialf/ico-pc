/* gl_price.c: the OpenGL backends' pricing switches (gl_price.h). */
#include "gl_price.h"

#include <stdlib.h>
#include <string.h>

bool gl_price_swap_zero_of(const char *word)
{
    return word != NULL && strcmp(word, "0") == 0;
}

bool gl_price_ds_invalidate_of(const char *word)
{
    return word != NULL && strcmp(word, "invalidate") == 0;
}

unsigned gl_price_ds_gone(bool on, unsigned loaded, unsigned written)
{
    return on ? (loaded & ~written) & 3u : 0u;
}

#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
static int s_swap = -1, s_ds = -1; /* -1 not read */

bool gl_price_swap_zero(void)
{
    if (s_swap < 0) {
        s_swap = gl_price_swap_zero_of(getenv("ICO_RHI_GL_SWAP")) ? 1 : 0;
    }
    return s_swap == 1;
}

bool gl_price_ds_invalidate(void)
{
    if (s_ds < 0) {
        s_ds = gl_price_ds_invalidate_of(getenv("ICO_RHI_GL_L3_DEPTH")) ? 1 : 0;
    }
    return s_ds == 1;
}
#else
bool gl_price_swap_zero(void)
{
    return false; /* a release candidate's switch alone */
}

bool gl_price_ds_invalidate(void)
{
    return false;
}
#endif
