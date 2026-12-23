/*
 * port/ui/settings_dev_rows.h
 *
 * Options > Developer's two Off/On rows with a [developer] key of their own:
 * Free movement (UI_OPT_FREE_MOVEMENT, port/game/ico_rows.h) and Keep stage
 * settings between areas (UI_OPT_STAGE_KEEP, port/game/stage_tool_keep.h).
 * settings.c builds the page and draws the values; these are its helpers, in
 * their own file so settings.c stays under the repository's 256 KiB file cap.
 */
#ifndef PORT_UI_SETTINGS_DEV_ROWS_H
#define PORT_UI_SETTINGS_DEV_ROWS_H

#ifdef __cplusplus
extern "C" {
#endif

/* the row's value, Developer mode or not: 1 On */
int ui__dev_row_on(int opt);
/* Off and On around: sets the option and writes its key; settings.c marks
   the config dirty */
void ui__dev_row_step(int opt);

#ifdef __cplusplus
}
#endif

#endif /* PORT_UI_SETTINGS_DEV_ROWS_H */
