/*
 * port/platform/desktop_icon.h
 *
 * The picture of the applications-menu entry (desktop_entry.h), made from the
 * icon the game keeps in the user folder: the title's letter on its dark
 * circle (app_icon_image.h ico_icon_plate); on ChromeOS the letter in black
 * on a clear background, because ChromeOS itself draws a white circle behind
 * it, the same in its light and its dark theme.  The window, the .ico, Steam
 * and Android keep the letter as it is on a clear background.
 *
 * And the id the entry and the window carry.  ChromeOS keeps the first
 * picture it read for an entry's id and reads it again only when the entry
 * goes away or its icon key says that the picture was updated; for Linux
 * programs the key never says so, whatever changed in the entry
 * (docs/port/APP_ICON.md has the sources).  So on ChromeOS alone a new look
 * of the picture needs a new id: ICO_DESKTOP_CHROMEOS_ID, raised by hand
 * with the look (never with the letter's own pixels: every new id costs the
 * player's shelf pin).
 */
#ifndef ICO_PLATFORM_DESKTOP_ICON_H
#define ICO_PLATFORM_DESKTOP_ICON_H

#include <stddef.h>
#include <stdint.h>

/* The present id on ChromeOS.  Raising it: the id it replaces goes into
   desktop_icon.c's s_earlier.  desktop_entry_test holds the look this id
   stands for. */
#define ICO_DESKTOP_CHROMEOS_ID "com.defnf.icopc.icon2"

/* The picture's outline as ChromeOS judges it (Chromium's
   ui/gfx/image/icon_standardizer.cc IsIconRepCircleShaped, done again
   here): the width of the circle through the farthest visible pixel, as a
   part of the image's, and the part of the image's pixels that differ from
   that circle, its edge's band left out.  round: 0.625 to 1.2 wide and under
   2 % off, so no white circle is put behind it.  The dark circle is meant to
   be round; the black letter is not, and needs the white one. */
typedef struct IcoDesktopIconRound {
    double width;
    double off;
    int round;
} IcoDesktopIconRound;

void ico_desktop_icon_round(const uint8_t *rgba, int size, IcoDesktopIconRound *out);

/* The menu's PNG file from the stored icon at iconPath, the letter in black
   (chromeos) or on its dark circle, as one malloc'd blob
   (*out, *n; free() it).  round (NULL: not wanted): its outline.  0, or -1
   with one log line and *out NULL. */
int ico_desktop_icon_png(const char *iconPath, int chromeos, uint8_t **out, size_t *n,
                         IcoDesktopIconRound *round);

/* The id the window carries in this run, asked once at the start before the
   window is made.  Not on ChromeOS: ICO_DESKTOP_APP_ID, nothing read.  On
   it: the present id when its entry is there, else an earlier id whose entry
   is there (ChromeOS finds the window's entry by the id alone, and knows an
   entry this run writes only some seconds later), else the present one.
   First ends what a run that did not close left (ico_desktop_icon_close).
   A run whose window carries an earlier id holds a lock (flock) on that
   entry's file until its own close, so another copy of the game started
   meanwhile leaves the entry.  One log line on ChromeOS. */
const char *ico_desktop_icon_id(const char *dataHome, int chromeos);

/* Extras > Add to the applications menu: the entry for the program at exe
   with the picture from iconPath ("" or not to be read: none yet), under the
   platform's present id.  One log line.  0, or -1. */
int ico_desktop_icon_press(const char *dataHome, int chromeos, const char *exe,
                           const char *iconPath);

/* An entry this game wrote under dataHome on an earlier press gets the
   present picture when it has another one or none
   (ico_desktop_entry_refresh); on ChromeOS an entry under an earlier id is
   written again under the present one (ico_desktop_entry_carry), but with
   wait not in this call: the letter is about to be made again, and ChromeOS
   may keep the first one it reads.  exe: the running program ("" not
   known).  Without such an entry nothing is read or written.  One log line
   when something was written, failed or waits.  1 written, 0 nothing to do,
   -1 failed, ICO_DESKTOP_WAITS. */
#define ICO_DESKTOP_WAITS 2
int ico_desktop_icon_refresh(const char *dataHome, int chromeos, const char *exe,
                             const char *iconPath, int wait);

/* The game's window is gone (or not made yet): on ChromeOS the entries this
   game wrote under earlier ids are removed once the present id's is there.
   Not before: the open window belongs to the earlier one; and not while
   another running copy's window does.  One log line for each.  How many went. */
int ico_desktop_icon_close(const char *dataHome, int chromeos);

#endif
