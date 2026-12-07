/*
 * port/ui/settings_light.h
 *
 * Options > Controls > Light bar ([input] light_bar, port/input/input.h;
 * the colours are port/input/pad_light.h's): whether the row shows, from
 * the host's query (settings.h ui_settings_set_light_query: a connected pad
 * with an RGB light).  settings.c builds the page, draws the value and
 * steps the live table; this is its helper, kept in its own file so
 * settings.c stays under the repository's 256 KiB file cap.
 */
#ifndef PORT_UI_SETTINGS_LIGHT_H
#define PORT_UI_SETTINGS_LIGHT_H

#ifdef __cplusplus
extern "C" {
#endif

/* 1 while the query reports a pad with an RGB light; 0 without a query */
int ui__light_shown(void);

#ifdef __cplusplus
}
#endif

#endif /* PORT_UI_SETTINGS_LIGHT_H */
