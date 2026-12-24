/*
 * port/platform/desktop_icon.h
 *
 * The picture of the applications-menu entry (desktop_entry.h): the title's
 * letter on its dark circle (app_icon_image.h ico_icon_plate), made from the
 * icon the game keeps in the user folder.  The window, the .ico, Steam and
 * Android keep the letter on a clear background.
 */
#ifndef ICO_PLATFORM_DESKTOP_ICON_H
#define ICO_PLATFORM_DESKTOP_ICON_H

#include <stddef.h>
#include <stdint.h>

/* The menu's PNG file from the stored icon at iconPath, as one malloc'd blob
   (*out, *n; free() it).  0, or -1 with one log line and *out NULL. */
int ico_desktop_icon_png(const char *iconPath, uint8_t **out, size_t *n);

/* An entry this game wrote under dataHome on an earlier press gets the
   present picture when it has another one or none
   (ico_desktop_entry_refresh); without such an entry nothing is read or
   written.  One log line when something was written or failed.  1 written, 0
   nothing to do, -1 failed. */
int ico_desktop_icon_refresh(const char *dataHome, const char *iconPath);

#endif
