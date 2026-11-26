/*
 * port/ui/settings_wrap.h
 *
 * A menu note broken into lines (settings_wrap.c; settings.c's notes,
 * popups and status lines).
 */
#ifndef PORT_UI_SETTINGS_WRAP_H
#define PORT_UI_SETTINGS_WRAP_H

#ifdef __cplusplus
extern "C" {
#endif

/* text into out (outSize bytes) as lines of at most width x units at
   size: broken at a space, or between two characters where the language's
   text may break (strings.h ui_break_before, ui_hangul_char). */
void ui__settings_wrap_text(const char *text, float size, float width, char *out, unsigned outSize);

#ifdef __cplusplus
}
#endif

#endif /* PORT_UI_SETTINGS_WRAP_H */
