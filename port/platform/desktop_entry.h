/*
 * port/platform/desktop_entry.h
 *
 * Extras > Add to the applications menu (Linux): a desktop entry for the
 * freedesktop menus and the application's icon, written into the user's
 * data folder ($XDG_DATA_HOME, default ~/.local/share).  Pure functions
 * over a base folder and a program path, so the tests run on a fake folder.
 * Nothing is written before the player presses the row; after it, a start
 * may bring those same two files up to date (ico_desktop_entry_refresh).
 *
 * The files are named after the application id the window carries
 * (SDL.app.metadata.identifier, "com.defnf.icopc"): Wayland compositors
 * match a window to its desktop entry by that name.
 */
#ifndef ICO_PLATFORM_DESKTOP_ENTRY_H
#define ICO_PLATFORM_DESKTOP_ENTRY_H

#include <stddef.h>

#define ICO_DESKTOP_APP_ID "com.defnf.icopc"

/* The entry's text for the program at exe into out: the desktop entry
   specification's Exec quoting (the path in double quotes; inside them
   backslash, double quote, backtick and dollar are backslash-escaped and a
   percent sign is doubled), then the string value's escaping over that
   (every backslash doubled: a literal backslash is written as four, a
   dollar as two backslashes and the dollar).  0, or -1 when exe is NULL or empty, holds a
   control character (a newline would end the line) or the text does not
   fit in size (out is then "").  icon (non-zero): the entry has its picture,
   which adds the line "Keywords=ICO;".  ChromeOS asks for an entry's icon
   again only when a field of the entry changed (Chromium's
   guest_os_registry_service.cc compares them, the keywords among them), so
   an entry that gains its picture, or its plate, has to change too. */
int ico_desktop_entry_text(char *out, size_t size, const char *exe, int icon);

/* The data folder as the freedesktop base directory rules give it:
   $XDG_DATA_HOME when it is an absolute path, else $HOME/.local/share.
   0, or -1 (nothing fits, or neither variable is usable; out is then ""). */
int ico_desktop_entry_data_home(char *out, size_t size);

/* Writes <dataHome>/applications/com.defnf.icopc.desktop for the program at
   exe and the PNG file png[0..pngN) (desktop_icon.h) to
   <dataHome>/icons/hicolor/256x256/apps/com.defnf.icopc.png, making the
   folders; each file goes to a .tmp name and is renamed over the old one.
   A NULL or empty png writes the entry alone (the Icon= name then finds
   no picture; the caller says so).  The picture goes first, so a failure
   there leaves no entry pointing at a missing icon.  0, or -1 (a .tmp is
   never left behind). */
int ico_desktop_entry_install(const char *dataHome, const char *exe, const unsigned char *png,
                              size_t pngN);

/* 1 when <dataHome>/applications/com.defnf.icopc.desktop is there and is,
   byte for byte but for the program's path, an entry this game wrote (with
   or without the keywords line); 0 for none, or one the player or another
   program made or changed. */
int ico_desktop_entry_ours(const char *dataHome);

/* Brings the two files of an entry this game wrote up to date: the icon when
   it is missing or differs from png[0..pngN), then the entry's keywords
   line; the program's path in it stays as it is.  Nothing is touched when
   the entry is not the game's (ico_desktop_entry_ours) or the picture there
   is not a file this game writes (ico_app_icon_png_flat -1: the player's
   own).  1 when something was written, 0 when nothing was to do, -1 on a
   failure. */
int ico_desktop_entry_refresh(const char *dataHome, const unsigned char *png, size_t pngN);

#endif
