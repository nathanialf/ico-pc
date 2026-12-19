/*
 * port/ui/settings_pause_rows.h
 *
 * The pause menu's port rows under Options (Photo mode, Save states,
 * Achievements): their places, End Game's place in the data, the
 * Achievements row and where its page was opened from, the Achievements
 * page's shortcut latch and the test the shortcuts ask before they act
 * (settings_pause_rows.c), for settings.c's placePause, pauseRowsOk,
 * repoint, entryProc and the page's proc.  Kept in its own file so
 * settings.c stays under the repository's 256 KiB file cap.  The public
 * side is settings.h's ui_settings_achievements_key,
 * ui_settings_achievements_row and ui_settings_shortcut_blocked.
 */
#ifndef PORT_UI_SETTINGS_PAUSE_ROWS_H
#define PORT_UI_SETTINGS_PAUSE_ROWS_H

#ifdef __cplusplus
extern "C" {
#endif

/* the pause menu's pitch in the data (Options 50, Back 70 on the European
   disc; Back one pitch under Options on every disc) */
#define UI_PAUSE_PITCH 20
/* the pitch with two or more port rows shown: the boxes are 20 lines tall,
   the letters stay where they are in them */
#define UI_PAUSE_PITCH_CLOSE 16
/* the port rows: Photo mode, Save states, Achievements */
#define UI_PAUSE_PORT_ROWS 3
/* how far End Game moves below its place in the data with all three rows
   shown (Back at Options + 64 would reach into it) */
#define UI_PAUSE_END_DROP 16
/* the least room from Back's line to End Game's with port rows shown: the
   European disc's with all three (Back 64, End Game 70 + 16 under Options).
   The North American disc and the 2001 discs have End Game 60 under Options
   in the data, which the drop alone left 12 lines under Back */
#define UI_PAUSE_END_GAP 22

/* the places for `shown` port rows (0..3), under Options' line: the
   pitch, Back's offset and how far End Game is moved from its data place.
   0: Back at 20, nothing moved; 1: 20, Back at 40; 2: 16, Back at 48;
   3: 16, Back at 64, End Game 16 lower */
typedef struct UiPauseGeom {
    int pitch;
    int back;
    int endDrop;
} UiPauseGeom;

UiPauseGeom ui__pause_geom(int shown);
/* whether Back's offset under Options is one the data or placePause gives
   (20, 40, or 16 times 1 to 4) */
int ui__pause_back_ok(int dy);
/* End Game's place in the data, under Options (repoint, on tables the
   check accepted): its place less the drop when Back is where three rows
   put it.  ui__pause_end_dy: that offset, or -1 before one was found */
void ui__pause_end_capture(int optionsY, int backY, int endY);
int ui__pause_end_dy(void);
/* End Game's place under Options for `shown` port rows: its data place
   with the drop, and at least UI_PAUSE_END_GAP under Back while rows are
   shown (the European disc's places either way) */
int ui__pause_end_at(int shown);

/* the Achievements row (-1 none) and whether the page was opened from the
   pause menu (its row or the shortcut: Back returns to the row) */
int ui__pause_ach_row(void);
void ui__pause_set_ach_row(int row);
int ui__ach_from_pause(void);
void ui__ach_set_from_pause(int on);
/* the menus uninstalled: no row, no place found, no latch */
void ui__pause_rows_reset(void);

/* The shortcut's latch, as the Save states page's (settings_states.c): the flip a press came
   at, taken within UI_ACH_KEY_TICKS of it.  On the pause menu once its
   fade-in is done (entryProc): the page opens.  On the page after its
   fade-in: 1 is returned and the caller closes it into the game
   (ui__ach_key_close).  A late press is dropped with its line. */
#define UI_ACH_KEY_TICKS 60
void ui__ach_key_pause(int pageLayout);
int ui__ach_key_take(void);
/* the page closed by the shortcut: what changed saved, the cancel sound,
   back into the game as the pause menu's Back does; the layout to go to */
int ui__ach_key_close(void);

/* settings.c's: the Remap capture waiting for a press (1), in the ticks
   after one (2), neither (0) */
int ui__settings_capture_phase(void);

#ifdef __cplusplus
}
#endif

#endif /* PORT_UI_SETTINGS_PAUSE_ROWS_H */
