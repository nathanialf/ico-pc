/*
 * port/ui/settings_zoom_keep.h
 *
 * Options > Gameplay > Cutscenes > Keep zoom between shots ([gameplay]
 * zoom_keep_on_cut, port/game/options.h; the rule is zoom_toggle.h
 * ico_zoom_cut): whether the row shows on the running disc and its step
 * (settings_zoom_keep.c).  settings.c builds the page and draws the value;
 * these are its helpers, kept in their own file so settings.c stays under
 * the repository's 256 KiB file cap.
 */
#ifndef PORT_UI_SETTINGS_ZOOM_KEEP_H
#define PORT_UI_SETTINGS_ZOOM_KEEP_H

#ifdef __cplusplus
extern "C" {
#endif

/* 1 on the discs whose cutscenes have the look-around (European, Japanese,
   Korean, Asian); 0 on the North American disc and the two 2001 previews,
   whose cutscenes take no zoom from R2 and never reset one (the first
   refusal on a disc logs "settings: no Keep zoom between shots row on
   <disc> (its cutscenes have no look-around)") */
int ui__zoom_keep_shown(void);
/* Off and On around: sets the option and writes [gameplay]
   zoom_keep_on_cut; settings.c marks the config dirty */
void ui__zoom_keep_step(void);

#ifdef __cplusplus
}
#endif

#endif /* PORT_UI_SETTINGS_ZOOM_KEEP_H */
