/* port/ui/layout_hide.h: a menu that stands without being drawn (layout_ext.c);
 * apart from layout_ext.h, whose game headers the host's files do not take. */
#ifndef ICO_UI_LAYOUT_HIDE_H
#define ICO_UI_LAYOUT_HIDE_H

#ifdef __cplusplus
extern "C" {
#endif

/* The menu on screen not drawn while on (the Quick save shortcut's pause,
   settings_states_key.h): lt_ext_draw_text_row draws nothing, and
   lt_ext_hides says 1 for what the game's own drawing of a layout is keyed
   by (GifHost.h gif_HostDrawKey: a row's texProperty entry), and for a
   full-frame sprite (the menu's dark backdrop); the presenter's recorder
   asks it (rd.h rd_set_screen_hide_fn). */
void lt_ext_set_hidden(int on);
int lt_ext_hides(const void *obj, int fullFrame);

#ifdef __cplusplus
}
#endif

#endif /* ICO_UI_LAYOUT_HIDE_H */
