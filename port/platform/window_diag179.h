/*
 * port/platform/window_diag179.h
 *
 * Issue 179's test build, the window's side (docs/port/
 * ANDROID_DIAGNOSTICS_TEST_BUILD.md, "The test build for one report";
 * diag179_plan.h has the sequence's rules).  Compiled with ICO_DIAG179
 * alone (CMake ICO_DIAG179, an Android release candidate's variant:
 * tools/package_android.sh with ICO_PKG_VARIANT=diag179); a release and
 * the normal candidate have none of it.  The calls:
 *   window_diag179_env      before the renderer starts (window_switch.c
 *                           ico_window_switch_wait_hooks, right before
 *                           rd_init): the progress file read, a step the
 *                           last start ended inside marked, this start's
 *                           group chosen and its settings set as
 *                           environment words, the whole run a named
 *                           probe (no loss step, no setting written)
 *   window_diag179_start    from window_bench_start: the first screen
 *   window_diag179_picture  from window_bench_picture: the frames' picks
 *   window_diag179_pump     from window_bench_pump: the journey's presses,
 *                           the frames kept, the steps, the screens
 *   window_diag179_saved    from the bench's save of a difference
 * All on the window's thread but the first (the window's too, earlier).
 */
#ifndef ICO_PLATFORM_WINDOW_DIAG179_H
#define ICO_PLATFORM_WINDOW_DIAG179_H

#ifndef ICO_DIAG179
#define ICO_DIAG179 0
#endif

#if ICO_DIAG179
struct RdPerfRecord;
/* first thing in the process (main_android.c): logs/diag179 made and set as
   the only place a file may be written (host_fs.h ico_fs_diag179_root) */
void window_diag179_fs_root(void);
/* the settings the test build's answers need, in memory alone, before the
   renderer's settings are taken from them (window_host.c): the scene at a
   whole-number scale (the zero-area cull's start-up test needs one: a
   window-sized or fractional scale gives no lattice), anti-aliasing and
   upscaling off; the player's other settings are kept, and the results
   say which answers depend on them.  w, h: the window in pixels */
void window_diag179_video(int w, int h);
void window_diag179_env(void);
void window_diag179_start(void);
void window_diag179_picture(const struct RdPerfRecord *r);
void window_diag179_pump(void);
/* the window's loss or hang handler saw a lost device (gpu_driver_android.c
   ico_gpu_driver_android_device_lost, either thread): the step in flight
   marked lost with its breadcrumbs, the progress saved, the app started
   again by itself where Android lets it (else the loss box: reopen) */
void window_diag179_device_lost(void);
/* a difference's zip saved (name NULL: not saved) for variant on frame */
void window_diag179_saved(const char *name, const char *variant, int frame);
#endif

#endif /* ICO_PLATFORM_WINDOW_DIAG179_H */
