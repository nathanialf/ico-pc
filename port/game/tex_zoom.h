/* port/game/tex_zoom.h: the game camera's zoom for the renderer's texture
 * level (port/render/rd_tex_zoom.h). */
#ifndef PORT_GAME_TEX_ZOOM_H
#define PORT_GAME_TEX_ZOOM_H

struct RdCamera;
struct RdTexZoom;

/* gives the renderer ico_tex_zoom (rd_set_tex_zoom_fn), before the boot */
void ico_tex_zoom_start(void);
/* the zoom of the camera the game has just set (gsb_MakeCommonMatrix), and
   whether this disc's own code scales the textures' K by it */
void ico_tex_zoom(const struct RdCamera *cam, struct RdTexZoom *out);

#endif
