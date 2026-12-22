/*
 * port/platform/window_pictures.h
 *
 * The window's pictures, moved out of window_host.c (its file size gate):
 * F12's frame dump, Settings' picture for a bug report, an rc build's Share
 * a bug report, photo mode's captures and a save state's picture.  The
 * window's thread (its pump and its F12 key).
 */
#ifndef ICO_PLATFORM_WINDOW_PICTURES_H
#define ICO_PLATFORM_WINDOW_PICTURES_H

/* F12, the frame on the screen for a bug report, in <pref>/dumps (the PNG,
   the zip of the dump, the tick before's and the log).  forReport:
   Settings' bug-report row (the pictures go into the zip too); 2 an rc
   build's capture (window_capture.h), no bundle */
void frame_dump(int forReport);

/* Settings > Save a picture for a bug report's handler (settings.h
   ui_settings_set_frame_dump_handler): F12's dump 3 s after the press, from
   the pump (report_picture_pump) */
void report_picture_arm(void);
void report_picture_pump(void);

/* The dumps folder's full path given to the menus (port/ui/settings_dumps.h)
   with whether ChromeOS's Files app hides it, one log line; at the start,
   after ico_gpu_access_start.  Nothing is made or moved. */
void dumps_folder_tell(void);

#if ICO_RC_TOOLS && defined(__ANDROID__)
/* Settings > Share a bug report's handler, an rc build's alone (settings.h
   ui_settings_set_share_report_handler), and its pump on SDL's main thread */
void share_report_arm(void);
void share_report_pump(void);
#endif

/* Cross in photo mode arms a capture of the next present; the captures'
   results (and F12's presented picture) are taken here, at a later pump */
void photo_pump(void);

/* a save state's picture: the frame shown after the save (state.h) */
void state_thumb_pump(void);

#endif /* ICO_PLATFORM_WINDOW_PICTURES_H */
