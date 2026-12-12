/* rd_price_env.h: the renderer's pricing switches for a release candidate
 * (docs/port/ANDROID_DIAGNOSTICS_BENCH.md, "Platform switches for one
 * start"): each read once from the environment, in a release candidate's
 * build alone (ICO_RC_TOOLS; rd_price_env.c), logged once, never a default,
 * no config key.
 *
 *   ICO_RHI_GL_TEXTURES_FIRST=1  OpenGL and OpenGL ES record the texture
 *       uploads and the fog's table before the meshes and the VU pre-pass,
 *       the wide scopes' order Vulkan takes on a tile-based phone
 *       (rd_upload.c rd__upload_late_reserve).  Exact: the pre-pass reads no
 *       texture.  The replay tool sets it from the same word in every build
 *       (rd__upload_tex_first_set), for the OpenGL ES A/B
 *
 * Pure parsing here (rd_price_env_test). */
#ifndef PORT_RENDER_RD_PRICE_ENV_H
#define PORT_RENDER_RD_PRICE_ENV_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* the word: ICO_RHI_GL_TEXTURES_FIRST "1" alone */
bool rd__price_tex_first_of(const char *word);

/* the switch in force: read once in a release candidate's build, off in
   every other (rd__upload_tex_first_set wins) */
bool rd__price_tex_first(void);

#ifdef __cplusplus
}
#endif

#endif
