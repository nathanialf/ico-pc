/* rd_price_env.c: the renderer's pricing switches' words (rd_price_env.h). */
#include "rd_price_env.h"

#include <stdlib.h>
#include <string.h>

bool rd__price_tex_first_of(const char *word)
{
    return word != NULL && strcmp(word, "1") == 0;
}

int rd__price_tween_shadow_of(const char *word)
{
    if (word == NULL) {
        return RD_TWEEN_OFF;
    }
    return strcmp(word, "skip") == 0            ? RD_TWEEN_SHADOW_SKIP
           : strcmp(word, "hold") == 0          ? RD_TWEEN_SHADOW_HOLD
           : strcmp(word, "hold-any") == 0      ? RD_TWEEN_SHADOW_HOLD_ANY
           : strcmp(word, "hold-sabotage") == 0 ? RD_TWEEN_SHADOW_HOLD_SAB
                                                : RD_TWEEN_OFF;
}

int rd__price_tween_warp_of(const char *word)
{
    return word != NULL && strcmp(word, "stub") == 0 ? RD_TWEEN_WARP_STUB : RD_TWEEN_OFF;
}

bool rd__price_tween_takes(int mode, int firstOfTick, int keep, bool present)
{
    return mode != RD_TWEEN_OFF && !firstOfTick && !keep && present;
}

/* -1 not read; the tool's words (rd__price_tween_set, at the file's end) in
   any build */
static int s_tex = -1, s_shadow = -1, s_warp = -1;

#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
bool rd__price_tex_first(void)
{
    if (s_tex < 0) {
        s_tex = rd__price_tex_first_of(getenv("ICO_RHI_GL_TEXTURES_FIRST")) ? 1 : 0;
    }
    return s_tex == 1;
}

int rd__price_tween_shadow(void)
{
    if (s_shadow < 0) {
        s_shadow = rd__price_tween_shadow_of(getenv("ICO_RD_TWEEN_SHADOW"));
    }
    return s_shadow;
}

int rd__price_tween_warp(void)
{
    if (s_warp < 0) {
        s_warp = rd__price_tween_warp_of(getenv("ICO_RD_TWEEN_WARP"));
    }
    return s_warp;
}
#else
bool rd__price_tex_first(void)
{
    (void)s_tex;
    return false; /* a release candidate's switch alone */
}

int rd__price_tween_shadow(void)
{
    return s_shadow > 0 ? s_shadow : RD_TWEEN_OFF; /* the tool's word alone */
}

int rd__price_tween_warp(void)
{
    return s_warp > 0 ? s_warp : RD_TWEEN_OFF;
}
#endif

bool rd__price_tween_is_hold(int mode)
{
    return mode == RD_TWEEN_SHADOW_HOLD || mode == RD_TWEEN_SHADOW_HOLD_ANY ||
           mode == RD_TWEEN_SHADOW_HOLD_SAB;
}

void rd__price_tween_set(int shadow, int warp)
{
    /* the skip is a release candidate's alone: never from here */
    s_shadow = rd__price_tween_is_hold(shadow) ? shadow : RD_TWEEN_OFF;
    s_warp = warp == RD_TWEEN_WARP_STUB ? warp : RD_TWEEN_OFF;
}
