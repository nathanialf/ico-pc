/* rd_gpuclock.h: the rc bench's calibration draw and the GPU clock's files
 * (port/render/rd_gpuclock.c; docs/port/ANDROID_DIAGNOSTICS_BENCH.md, "The
 * calibration draw"; docs/port/RENDER_PERF_3.md, "Does the GPU's clock
 * follow its load?").
 *
 * Why.  On the Pixel 4 XL (Adreno 640) nearly every bench row that leaves
 * work out priced inside the noise (the glow not drawn, a full-target pass
 * at half its area, list 0 writing a constant colour), while rows that add
 * work cost about what they add.  One explanation: the GPU's clock follows
 * its load (the kgsl devfreq governor, msm-adreno-tz), so work taken out is
 * paid back by a lower clock and the picture takes as long as before.  The
 * bench's "GPU ms" is the time between the picture's first and last
 * timestamps, wall time on the GPU's counter, not the work at a known clock.
 * The governor's files are not readable over adb, so the clock is measured
 * from inside the app by a fixed piece of work.
 *
 * The calibration draw.  While the bench holds it (rd__gpuclock_hold, for
 * one kept frame's run: rd_bench_run.c rd_bench_run_frame), every replay
 * ends its walk (rd_replay.c, after the walk's last pass and the rc rows'
 * passes there, before the present's pass and the submit) with one render
 * pass of its own on a scratch target of RD_GPUCLOCK_W x RD_GPUCLOCK_H
 * (RGBA8, cleared at its load, its store DONT_CARE: no attachment bytes
 * loaded or stored), RD_GPUCLOCK_LAYERS full-target draws of the adreno
 * rows' adreno_bilinear_ps behind fx_rect_vs (one bilinear tap of the
 * renderer's 1 x 1 dummy texture a pixel, the constant blend whose output
 * is the target's own colour: the adreno rows' exact form, so every layer is
 * shaded and blended), the same every replay of every row.  Two timestamps
 * bracket it (RD_GPUCLOCK_TS0 before the pass, RD_GPUCLOCK_TS1 after it),
 * outside the order the picture's GPU time is read from; their difference
 * is RdPerfRecord.gpuCalMs (rd__gpuclock_collect), and the picture's gpuMs
 * and gpuDisplayWaitMs (the stretch from the last list's stamp to the
 * present's list, which holds the pass) are given without it.  The
 * timestamps wait for the work before them, so the span is the pass alone:
 * a fixed amount of work, timed at whatever clock the GPU ran it.  If the
 * clock follows the load, a row that leaves work out times the calibration
 * slower than the baseline on the same frame; if not, the same.
 *
 * The GPU clock's files.  rd_gpuclock_probe_line opens the kgsl files
 * (/sys/class/kgsl/kgsl-3d0/gpuclk, its devfreq/cur_freq,
 * gpu_busy_percentage, ...) from inside the app's process, once, and says
 * what each open and read answered (the value, or the error: SELinux keeps
 * them from an app on most Android builds).  Where the clock's file reads,
 * rd_gpuclock_sample gives its MHz and the busy percentage at each bench
 * replay (rd_bench_run.c post).  Android has no public API that names the
 * GPU's clock.
 *
 * Off: ICO_RD_BENCH_CAL=0 (tests and the replay tool; the phone's window
 * bench draws it by default, rd_bench_run_kept), ICO_RD_BENCH_CAL=1 turns
 * it on in rd_replay_tool's bench (off there by default: the host's
 * lavapipe tests keep their length).  No config key. */
#ifndef PORT_RENDER_RD_GPUCLOCK_H
#define PORT_RENDER_RD_GPUCLOCK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd.h"
#include "rhi.h"

#ifdef __cplusplus
extern "C" {
#endif

struct Replay;

#define RD_GPUCLOCK_W 2048u
#define RD_GPUCLOCK_H 2048u
#define RD_GPUCLOCK_LAYERS 16u
/* the two stamps: above the pieces' last end (rd_internal.h
   RD_PERF_PASS_MAX leaves them), below the pre-pass's compute-stage stamp */
#define RD_GPUCLOCK_TS0 (RHI_MAX_TIMESTAMPS - 3u)
#define RD_GPUCLOCK_TS1 (RHI_MAX_TIMESTAMPS - 2u)

/* the bench holds the calibration draw for its replays (on) or not (off) */
void rd__gpuclock_hold(bool on);
bool rd__gpuclock_held(void);
/* ICO_RD_BENCH_CAL: 0 off, 1 on, -1 unset (read once) */
int rd_gpuclock_env(void);
/* rd_replay.c replayFrame at the walk's end, outside every pass: the
   calibration pass where held (and a device with timestamps), else nothing */
void rd__gpuclock_draw(struct Replay *r);
/* rd_perf.c rd__perf_collect_gpu, after the picture's GPU time: the span of
   the two stamps into r->gpuCalMs (gpuCalValid), taken out of r->gpuMs and
   r->gpuDisplayWaitMs (ts: the slot's stamps, n: 1 + the highest written) */
void rd__gpuclock_collect(RdPerfRecord *r, const uint64_t *ts, uint32_t n);
/* the scratch target (rd_adreno_rows.c rd__adreno_shutdown, the device's
   end) */
void rd__gpuclock_shutdown(void);

/* The pure part (rd_gpuclock_test.c): the span of stamps a and b in ms, and
   what it takes out of the picture's time and display wait; false (nothing
   changed) when either stamp is missing or b is before a */
bool rd_gpuclock_span(uint64_t a, uint64_t b, double *gpuMs, double *waitMs, double *calMs);

/* the files' line, read once (later calls give the first answer): `rd: GPU
   clock files from inside the app: ...`; returns its length */
int rd_gpuclock_probe_line(char *out, size_t cap);
/* the clock in MHz and the busy percentage now, each -1 where its file did
   not read at the probe (rd_gpuclock_probe_line is made first) */
void rd_gpuclock_sample(int *mhz, int *busy);

#ifdef __cplusplus
}
#endif

#endif
