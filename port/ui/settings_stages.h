/*
 * port/ui/settings_stages.h
 *
 * Options > Controls > Trigger stages ([input] trigger_stages,
 * port/input/trigger_stages.h): whether the row shows and its step
 * (settings_stages.c).  settings.c builds the page and draws the value;
 * these are its helpers, kept in their own file so settings.c stays under
 * the repository's 256 KiB file cap.
 */
#ifndef PORT_UI_SETTINGS_STAGES_H
#define PORT_UI_SETTINGS_STAGES_H

#ifdef __cplusplus
extern "C" {
#endif

/* 1 while the query (settings.h ui_settings_set_trigger_stages_query)
   reports a pad with a trigger on an axis; 0 without a query or a pad.  A
   hidden row keeps its value: the option stays as the file has it */
int ui__stages_shown(void);
/* Off and On around in the live bindings (applied from the next vsync);
   settings.c marks the bindings dirty, so the save writes the key */
void ui__stages_step(void);

#ifdef __cplusplus
}
#endif

#endif /* PORT_UI_SETTINGS_STAGES_H */
