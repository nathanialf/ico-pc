/*
 * port/platform/window_remote.h
 *
 * A release candidate's remote, the window's side (docs/port/
 * ANDROID_REMOTE.md; remote_cmd.h has the commands, remote_status.h the
 * signals out): a host drives the game over adb with command files in the
 * app's own files folder (<files>/remote/cmd-<id>.txt) and reads
 * <files>/remote/status.txt, the bench's manifest.txt and the system log's
 * IcoRemote lines.  The presses go into the port's pad as a pad script
 * (port/input/pad_script.h), read by the game at its own Main ticks, so
 * they do not depend on the frame rate or on the touch controls.
 *
 * ICO_RC_TOOLS on Android alone: the source and every call are inside
 * "#if ICO_RC_TOOLS && defined(__ANDROID__)", the root CMakeLists.txt adds
 * window_remote.c, remote_cmd.c, remote_status.c and rd_rc_paths.c under
 * "if(ICO_RC_TOOLS AND ANDROID)" alone, and tools/check_rc_text.py
 * --selftest (the rc_tools_gate ctest) checks both; the package check
 * (check_rc_text.py --label) fails a release whose program holds the
 * remote's marks.  No component of the app is exported for it: only adb
 * (the shell user) and the app itself can write into the app's folder on
 * the phone's shared storage (Android 11 and later).  window_host.c calls
 *   window_remote_start    beside window_bench_start (the folder, the
 *                          commands left there before the start)
 *   window_remote_picture  for each replay's record (the rate and GPU time)
 *   window_remote_pump     in the pump, beside window_bench_pump
 * and window_bench.c calls window_remote_bench_tick between the bench's
 * replays (the pump is held while it runs).  All on the window's thread.
 */
#ifndef ICO_PLATFORM_WINDOW_REMOTE_H
#define ICO_PLATFORM_WINDOW_REMOTE_H

#ifndef ICO_RC_TOOLS
#define ICO_RC_TOOLS 0
#endif

#if ICO_RC_TOOLS && defined(__ANDROID__)
struct RdPerfRecord;

void window_remote_start(void);
/* at the window's opening, before the renderer and its device: the start's
   switch file <files>/remote/env.txt (tools/phone_run.py --env), each
   NAME=VALUE line ico_remote_env_line takes put into the environment for
   this start, a line each; the file removed so the next start is plain */
void window_remote_env_early(void);
void window_remote_picture(const struct RdPerfRecord *r);
void window_remote_pump(void);
/* while a bench run holds the pump: the status (at least once a second),
   and the commands bench-stop and quit taken at once (the rest wait) */
void window_remote_bench_tick(void);
#endif

#endif /* ICO_PLATFORM_WINDOW_REMOTE_H */
