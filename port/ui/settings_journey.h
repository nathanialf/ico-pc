/*
 * port/ui/settings_journey.h
 *
 * The journey's lines on the pause menu's right (play time, area, difficulty,
 * deaths, captures, saves, enemies): settings.c builds them with the pause
 * menu's port rows and calls the rest each pause frame.  In their own file so
 * settings.c stays under the repository's 256 KiB file cap.
 */
#ifndef PORT_UI_SETTINGS_JOURNEY_H
#define PORT_UI_SETTINGS_JOURNEY_H

#ifdef __cplusplus
extern "C" {
#endif

/* where the pause rows' letters start in their boxes at x 40 (settings.c, the
   Photo mode row), in field units; the lines' right margin is as wide */
#define PAUSE_LETTERS_IN 6

/* each line's label and value, hidden; returns the last row, -1 when the
   rows ran out */
int ui__journey_build(void);
/* shows the lines with this moment's values, or hides them; does nothing
   before the build */
void ui__journey_show(int show);
/* How the 3D scenes are drawn, where the game times its two ways on this
   device (rd.h rd_scene_way: 0 not timed here, 1 directly and not timed yet, 2
   directly, the quicker, 3 in two steps, the quicker, 4 directly, no clear
   difference, 5 directly, could not be timed): the last line, left out at 0 and without the query */
void ui_settings_set_scene_way_query(int (*fn)(void));
/* the rows are gone (ui_settings_reset) */
void ui__journey_reset(void);

#ifdef __cplusplus
}
#endif

#endif /* PORT_UI_SETTINGS_JOURNEY_H */
