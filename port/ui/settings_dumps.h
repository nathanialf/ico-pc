/*
 * port/ui/settings_dumps.h
 *
 * The bug-report dumps folder by its full path, wherever the game speaks of
 * it (settings_dumps.c): the note and the popup of Main's Save a picture for
 * a bug report, and the notice after F12's save.  The window host gives the
 * path as the running game resolves it (ui_settings_set_dumps_folder); every
 * platform shows it.  On ChromeOS's Linux environment, with the folder under
 * a dot folder, one sentence more says how the Files app shows it: Ctrl + .
 * is ChromeOS's own shortcut "Display hidden files in the Files app"
 * (https://support.google.com/chromebook/answer/183101), and it covers the
 * Linux files as any other folder there: the command has no condition on the
 * volume, and the filter it lifts is every name that starts with a dot
 * (ToggleHiddenFilesCommand and FileFilter,
 * https://chromium.googlesource.com/chromium/src/+/main/ui/file_manager/file_manager/foreground/js/file_manager_commands.ts,
 * .../directory_contents.ts).  Read there, not tried on a Chromebook.
 * The texture and model exports' folders (textures/<disc>/dumps,
 * models/<disc>/dumps) are not this one.
 */
#ifndef PORT_UI_SETTINGS_DUMPS_H
#define PORT_UI_SETTINGS_DUMPS_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* how long the notice after F12 stays up, seconds: a path to read */
#define UI_DUMPS_SAVED_SECONDS 8

/* The folder's full path (copied), and whether the system's file manager is
   ChromeOS's Files app and hides it (gpu_access_linux.h
   ico_gpu_access_files_hidden).  NULL or "": the bare name "dumps" (the
   headless build, tests), no sentence. */
void ui_settings_set_dumps_folder(const char *path, int hidden);
/* F12's files are written: the notice with the folder.  One still up is not
   queued again. */
void ui_settings_dumps_saved(void);

/* settings.c: the row's popup after its press */
void ui__dumps_armed(void);
/* settings.c: the row's note into note row `row`, in the room under the
   page's rows: at the notes' size when it fits, else set smaller, the
   ChromeOS sentence left out before the path is shortened.  Written again
   only when the folder, the language or the row's text changed. */
void ui__dumps_note(int row);
/* the note's words with the path put in, on lines of their own at the
   notes' size (no ChromeOS sentence) */
const char *ui__dumps_note_text(char *out, size_t size);

#ifdef __cplusplus
}
#endif

#endif /* PORT_UI_SETTINGS_DUMPS_H */
