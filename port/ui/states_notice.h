/*
 * port/ui/states_notice.h
 *
 * The save states' notices on the screen: one popup a result, and the loaded
 * notice, which can offer the way back (the Load state shortcut pressed
 * again).  That offer is on the screen only while the press goes back: a load
 * whose way back is still to open (a checkpoint's, its room loading) shows
 * its notice without it, and the offer comes when it opens; the notice is
 * withdrawn, showing or still waiting, at the host step the way back closes,
 * and a newer loaded notice takes the place of the one before, so loads made
 * in a row leave one.  main_host.c calls it, on the host loop's
 * thread.
 */
#ifndef PORT_UI_STATES_NOTICE_H
#define PORT_UI_STATES_NOTICE_H

#include "state.h" /* IcoStateWay */

#ifdef __cplusplus
extern "C" {
#endif

/* popup.h ui_popup_push_tagged's kind of the loaded notice */
#define UI_POPUP_TAG_STATE_LOADED 1
/* a checkpoint load's offer is held until its way back closes: longer than
   that is open (port/game/state_keys.h ICO_STATE_BACK_MS) */
#define UI_STATES_BACK_SECONDS 11

/* Any result but a load's success, in words */
void ui_states_notice(const char *body);
/* A state was loaded from slot: checkpoint NULL, or the notice of a load that
   continued from one; way: state.h ico_state_way_back() */
void ui_states_notice_loaded(int slot, const char *checkpoint, IcoStateWay way);
/* Once a host step, after the states' own (state.h ico_state_host_poll) */
void ui_states_notice_tick(IcoStateWay way);

#ifdef __cplusplus
}
#endif

#endif /* PORT_UI_STATES_NOTICE_H */
