/*
 * port/diagnose/dg_probe.h
 *
 * The diagnostic program's probes: each runs in a child process of its own
 * (dg_child.h), started as this program again with DG_CHILD_ENV naming the
 * probe, and writes its results with the protocol's lines on its standard
 * output (docs/port/DIAGNOSE.md, "The probes").
 */
#ifndef ICO_DIAGNOSE_DG_PROBE_H
#define ICO_DIAGNOSE_DG_PROBE_H

#include <stddef.h>

/* the child's variable: the probe's name; DG_VIDEO_ENV and DG_API_ENV its
   window system and graphics API (the graphics probe) */
#define DG_CHILD_ENV "ICO_DIAGNOSE_CHILD"
#define DG_VIDEO_ENV "ICO_DIAGNOSE_VIDEO"
#define DG_API_ENV "ICO_DIAGNOSE_API"
/* the progress window's text file (the window probe reads it again and
   again; the parent rewrites it) */
#define DG_PROGRESS_ENV "ICO_DIAGNOSE_PROGRESS"
/* the progress window's marks: a file named as the progress file with this
   suffix, one line added at each step it finishes ("video <driver>" when
   its window system's start returned, "window" when its window was made,
   "shown" at its first picture), so the summary says what is known of the
   window and never "open" for a helper that is merely running */
#define DG_WINDOW_MARKS_SUFFIX ".window"

/* the protocol (dg_child.h): a stage and its limit in seconds; a result */
void dg_out_stage(const char *name, double limitS);
#if defined(__GNUC__)
__attribute__((format(printf, 2, 3)))
#endif
void dg_out_kv(const char *key, const char *fmt, ...);

/* the probes without the renderer (dg_probe_sys.c): the graphics device
   nodes' drivers ("drm"), the X server ("x11"), the Wayland compositor
   ("wayland"), the system's graphics and sound libraries ("libs") */
int dg_probe_drm(void);
int dg_probe_x11(void);
int dg_probe_wayland(void);
int dg_probe_libs(void);
/* the file a dlopen handle's library came from, its links resolved, by the
   loader's own record of that handle; 0, or -1 with words in out */
int dg_lib_file(void *handle, char *out, size_t size);

/* the probes with SDL and the game's renderer (dg_probe_gfx.c): one window
   system and graphics API ("gfx"), the game's own video start ("video"),
   the sound ("audio"), the progress window ("window") */
int dg_probe_gfx(const char *video, const char *api);
int dg_probe_video(void);
int dg_probe_audio(const char *driver);
int dg_probe_window(const char *progressFile);

#endif /* ICO_DIAGNOSE_DG_PROBE_H */
