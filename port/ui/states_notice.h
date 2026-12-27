/*
 * port/ui/states_notice.h
 *
 * The save states' notices on the screen: one popup a result, and the loaded
 * notice, which can offer the way back (the Load state shortcut pressed
 * again).  That offer is on the screen only while the press goes back: the
 * notice is withdrawn, showing or still waiting, at the host step the way
 * back closes, and a newer loaded notice takes the place of the one before,
 * so loads made in a row leave one.  main_host.c calls it, on the host loop's
 * thread.
 */
#ifndef PORT_UI_STATES_NOTICE_H
#define PORT_UI_STATES_NOTICE_H

#ifdef __cplusplus
extern "C" {
#endif

/* popup.h ui_popup_push_tagged's kind of the loaded notice */
#define UI_POPUP_TAG_STATE_LOADED 1

/* Any result but a load's success, in words */
void ui_states_notice(const char *body);
/* A state was loaded from slot: checkpoint NULL, or the notice of a load that
   continued from one; offersBack: the same press goes back now */
void ui_states_notice_loaded(int slot, const char *checkpoint, int offersBack);
/* Once a host step, after the states' own (state.h ico_state_host_poll);
   backOpen: ico_state_last_load_kept() */
void ui_states_notice_tick(int backOpen);

#ifdef __cplusplus
}
#endif

#endif /* PORT_UI_STATES_NOTICE_H */
