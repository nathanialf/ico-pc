/*
 * port/platform/desktop_entry.h
 *
 * Extras > Add to the applications menu (Linux): a desktop entry for the
 * freedesktop menus and the application's icon, written into the user's
 * data folder ($XDG_DATA_HOME, default ~/.local/share).  Pure functions
 * over a base folder and a program path, so the tests run on a fake folder.
 * Nothing is written before the player presses the row; after it, a start
 * may bring those same two files up to date (ico_desktop_entry_refresh) or,
 * on ChromeOS, write them under another id (ico_desktop_entry_carry).
 *
 * The files are named after the application id the window carries
 * (SDL.app.metadata.identifier): Wayland compositors match a window to its
 * desktop entry by that name.  It is ICO_DESKTOP_APP_ID everywhere but in
 * ChromeOS's Linux environment (desktop_icon.h ico_desktop_icon_id).
 */
#ifndef ICO_PLATFORM_DESKTOP_ENTRY_H
#define ICO_PLATFORM_DESKTOP_ENTRY_H

#include <stddef.h>
#include <stdint.h>

#define ICO_DESKTOP_APP_ID "com.defnf.icopc"

/* The entry's text under the id for the program at exe into out: the desktop entry
   specification's Exec quoting (the path in double quotes; inside them
   backslash, double quote, backtick and dollar are backslash-escaped and a
   percent sign is doubled), then the string value's escaping over that
   (every backslash doubled: a literal backslash is written as four, a
   dollar as two backslashes and the dollar).  0, or -1 when exe is NULL or empty, holds a
   control character (a newline would end the line) or the text does not
   fit in size (out is then "").  icon (non-zero): the entry has its picture,
   which adds the line "Keywords=ICO;" (an entry's text says so whether its
   picture is in place). */
int ico_desktop_entry_text(char *out, size_t size, const char *id, const char *exe, int icon);

/* The data folder as the freedesktop base directory rules give it:
   $XDG_DATA_HOME when it is an absolute path, else $HOME/.local/share.
   0, or -1 (nothing fits, or neither variable is usable; out is then ""). */
int ico_desktop_entry_data_home(char *out, size_t size);

/* <dataHome>/applications/<id>.desktop into out: 0, or -1 (no room). */
int ico_desktop_entry_path(char *out, size_t size, const char *dataHome, const char *id);

/* Writes <dataHome>/applications/<id>.desktop for the program at exe and the
   PNG file png[0..pngN) (desktop_icon.h) to
   <dataHome>/icons/hicolor/256x256/apps/<id>.png, making the folders; each
   file goes to a .tmp name and is renamed over the old one.
   A NULL or empty png writes the entry alone (the Icon= name then finds
   no picture; the caller says so).  The picture goes first, so a failure
   there leaves no entry pointing at a missing icon.  0, or -1 (a .tmp is
   never left behind). */
int ico_desktop_entry_install(const char *dataHome, const char *id, const char *exe,
                              const unsigned char *png, size_t pngN);

/* What is at <dataHome>/applications/<id>.desktop: nothing; byte for byte
   but for the program's path an entry this game wrote (with or without the
   keywords line); one whose Exec line alone is the player's (anything but
   one quoted absolute path as the game writes it: a wrapper, arguments, an
   environment, a sign not escaped); or one changed or made otherwise. */
typedef enum IcoDesktopEntryKind {
    ICO_DESKTOP_ENTRY_NONE = 0,
    ICO_DESKTOP_ENTRY_OURS,
    ICO_DESKTOP_ENTRY_OWN_EXEC,
    ICO_DESKTOP_ENTRY_CHANGED
} IcoDesktopEntryKind;

IcoDesktopEntryKind ico_desktop_entry_kind(const char *dataHome, const char *id);

/* What a refresh or a carry wrote, for the log. */
typedef struct IcoDesktopEntryChange {
    int picture;     /* the picture's file written */
    int keywords;    /* the keywords line added (a carry: with the new entry) */
    int hadPicture;  /* there was a picture of the game's before */
    uint32_t oldCrc; /* its crc32 */
    uint32_t newCrc; /* the crc32 of png[0..pngN) */
    int program;     /* the program's path replaced by the running one */
    int ownExec;     /* the Exec line is the player's: kept as it is */
    char was[1024];  /* the path that stood there, or the player's Exec line */
} IcoDesktopEntryChange;

/* Whether the programs at was and now are the game: the same file name, or
   two AppImage files whose names agree up to their first digit (the
   version). */
int ico_desktop_entry_same_program(const char *was, const char *now);

/* Brings the two files of an entry this game wrote up to date: the icon when
   it is missing or differs from png[0..pngN), then the entry's keywords
   line.  The program's path in it stays as it is, but for one that starts
   nothing any more: no file is there and the running program exe ("" or not
   there: not known) is the same one (ico_desktop_entry_same_program).  Of an
   entry with the player's own Exec line only the picture is written.  Nothing is touched when
   the entry is not the game's (ico_desktop_entry_kind) or the picture there
   is not a file this game writes (ico_app_icon_png_flat -1: the player's
   own).  1 when something was written, 0 when nothing was to do, -1 on a
   failure. */
int ico_desktop_entry_refresh(const char *dataHome, const char *id, const char *exe,
                              const unsigned char *png, size_t pngN, IcoDesktopEntryChange *ch);

/* Writes the entry the game wrote as `from` a second time as `to`, with the
   picture png[0..pngN); the old one stays (ico_desktop_entry_remove).  It
   starts the running program exe when the old path is the same program (an
   older version's folder, whose window would carry the old id) or is not
   there any more; another file that is there (a script of the player's)
   stays the one to start, and the player's own Exec line is copied as it
   is.  0 and nothing written when there
   is something at `to`, when `from` is not the game's, or when a picture of
   either is the player's own; 1 written, -1 on a failure. */
int ico_desktop_entry_carry(const char *dataHome, const char *from, const char *to, const char *exe,
                            const unsigned char *png, size_t pngN, IcoDesktopEntryChange *ch);

/* Removes the entry id and its picture when both are the game's (a missing
   picture is fine), and one with the player's own Exec line when the entry
   next (NULL: none) has the same line: 1 removed, 0 nothing touched, -1 on a
   failure. */
int ico_desktop_entry_remove(const char *dataHome, const char *id, const char *next);

#endif
