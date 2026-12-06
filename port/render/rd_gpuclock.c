/* rd_gpuclock.c: the rc bench's calibration draw and the GPU clock's files
 * (rd_gpuclock.h says what and why). */
#include "rd_gpuclock.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !defined(_WIN32)
#include <fcntl.h>
#include <unistd.h>
#endif

#include "../shaders/shader_consts.h" /* IcoDrawCB */
#include "rd_internal.h"
#include "rd_mblur_pass.h" /* rd__mblur_pass_bind: the blend constant, RD_NODUAL_CONSTLERP */
#include "rd_replay.h"

_Static_assert(RD_PERF_TS_PASS0 + RD_PERF_PASS_MAX < RD_GPUCLOCK_TS0,
               "the pieces' last end below the calibration's stamps");
_Static_assert(RD_GPUCLOCK_TS1 < RD_PERF_TS_PREPASS_STAGE,
               "the calibration's stamps below the pre-pass's compute-stage stamp");

static int s_held; /* atomic: the bench holds the draw */
static RhiTexture s_tex;
static RhiState s_texState = RHI_STATE_UNDEFINED;
static bool s_said, s_saidNo;

void rd__gpuclock_hold(bool on)
{
    __atomic_store_n(&s_held, on ? 1 : 0, __ATOMIC_RELEASE);
}

bool rd__gpuclock_held(void)
{
    return __atomic_load_n(&s_held, __ATOMIC_ACQUIRE) != 0;
}

int rd_gpuclock_env(void)
{
    static int s_env = -2;
    if (s_env == -2) {
        const char *e = getenv("ICO_RD_BENCH_CAL");
        s_env = e == NULL || e[0] == '\0' ? -1 : (e[0] == '0' ? 0 : 1);
    }
    return s_env;
}

static void notDrawn(const char *why)
{
    if (!s_saidNo) {
        s_saidNo = true;
        rd__log("bench: calibration: not drawn: %s (said once a run)", why);
    }
}

void rd__gpuclock_draw(struct Replay *r)
{
    if (!rd__gpuclock_held() || !g_rd.hasDevice || g_rdWin.first) {
        return; /* not the bench, no device, or the pass window's replay */
    }
    if (!rhi_timestamps_supported()) {
        notDrawn("no GPU timestamps on this device");
        return;
    }
    if (r->passOpen) {
        notDrawn("a pass still open at the walk's end");
        return;
    }
    if (!s_tex.id) {
        s_tex = rhi_create_texture(&(RhiTextureDesc){RD_GPUCLOCK_W, RD_GPUCLOCK_H, 1,
                                                     RHI_FMT_RGBA8_UNORM, RHI_TEX_RENDER_TARGET,
                                                     "rd gpu clock calibration", 0});
        s_texState = RHI_STATE_UNDEFINED;
        if (!s_tex.id) {
            notDrawn("its scratch target not made");
            return;
        }
    }
    if (!g_rd.fs[RD_FS_ADR_BILINEAR].id) {
        /* the adreno rows' module (rd_adreno_rows.c makes it too, and
           rd__adreno_shutdown destroys it) */
        g_rd.fs[RD_FS_ADR_BILINEAR] = rd__make_shader("adreno_bilinear_ps");
    }
    RdPipeKeyInt key = rd__post_key(RD_VS_FX_RECT, RD_FS_ADR_BILINEAR, RHI_FMT_RGBA8_UNORM);
    /* ONE / ONE_MINUS_CONSTANT with the constant 0 over an output of 0: the
       target's own colour, every layer shaded and blended (the adreno rows'
       exact probe form); the alpha masked */
    key.gs.blend = RD_BLEND_LERP_FIX;
    key.gs.nodual = (uint8_t)RD_NODUAL_CONSTLERP;
    key.gs.colorMask = 7;
    const RhiPipeline pipe =
        g_rd.fs[RD_FS_ADR_BILINEAR].id ? rd__get_pipeline(&key) : (RhiPipeline){0};
    if (!pipe.id) {
        notDrawn("its module or pipeline not made");
        return;
    }
    const RhiCommandList cl = rd__replay_cl();
    rd__transition(cl, s_tex, &s_texState, RHI_STATE_RENDER_TARGET);
    /* the stamp before: once every command of the picture before it is done */
    rhi_cmd_write_timestamp(cl, RD_GPUCLOCK_TS0);
    RhiRenderPassDesc p;
    memset(&p, 0, sizeof(p));
    p.color[0].texture = s_tex;
    p.color[0].load = RHI_LOAD_CLEAR;
    p.color[0].store = RHI_STORE_STORE;
    p.colorCount = 1;
    p.width = RD_GPUCLOCK_W;
    p.height = RD_GPUCLOCK_H;
    rhi_cmd_begin_render_pass(cl, &p);
    const RhiViewport vp = {0.0f, 0.0f, (float)RD_GPUCLOCK_W, (float)RD_GPUCLOCK_H, 0.0f, 1.0f};
    rhi_cmd_set_viewport(cl, &vp);
    const RhiRect full = {0, 0, RD_GPUCLOCK_W, RD_GPUCLOCK_H};
    rhi_cmd_set_scissor(cl, &full);
    IcoDrawCB cb;
    memset(&cb, 0, sizeof(cb));
    cb.blend[0] = 0u;             /* adreno_probe.hlsl: the output scaled to 0 */
    cb.tex[2] = cb.tex[3] = 1.0f; /* the dummy's size: every tap its one texel */
    rd__set_pipeline(cl, pipe, &key);
    rd__mblur_pass_bind(cl, 0u); /* the blend constant 0 */
    rd__bind_uniform(cl, 0, rd__frame_group(RD_GPUCLOCK_W, RD_GPUCLOCK_H, 0.0f, 0.0f));
    rd__bind_uniform(cl, 1, rd__draw_group(&cb));
    const RhiSampler smp =
        rd__sampler(RD_FILTER_LINEAR, RD_FILTER_LINEAR, RD_WRAP_CLAMP, RD_WRAP_CLAMP);
    rhi_cmd_set_bind_group(cl, 2, rd__tex_group_date(g_rd.dummy, smp, g_rd.dummy));
    for (uint32_t i = 0; i < RD_GPUCLOCK_LAYERS; i++) {
        rhi_cmd_draw(cl, 3, 0, 1);
    }
    rhi_cmd_end_render_pass(cl);
    rhi_cmd_write_timestamp(cl, RD_GPUCLOCK_TS1); /* the stamp after: the pass done */
    rhi_cmd_set_scissor(cl, &r->sc);
    if (!s_said) {
        s_said = true;
        rd__log(
            "bench: calibration: every replay of the bench ends its walk with one pass of its "
            "own on a %ux%u scratch target (cleared and stored, so a tiler cannot drop it): %u full-target draws of "
            "adreno_bilinear_ps (one bilinear tap of a 1 x 1 texture a pixel, the constant "
            "blend that keeps the target's colour), timed by two GPU timestamps of its own and "
            "taken out of the picture's GPU time (said once a run)",
            RD_GPUCLOCK_W, RD_GPUCLOCK_H, RD_GPUCLOCK_LAYERS);
    }
}

bool rd_gpuclock_span(uint64_t a, uint64_t b, double *gpuMs, double *waitMs, double *calMs)
{
    if (a == 0 || b == 0 || b < a) {
        return false;
    }
    const double ms = (double)(b - a) / 1e6;
    *calMs = ms;
    *gpuMs = *gpuMs > ms ? *gpuMs - ms : 0.0;
    *waitMs = *waitMs > ms ? *waitMs - ms : 0.0;
    return true;
}

void rd__gpuclock_collect(RdPerfRecord *r, const uint64_t *ts, uint32_t n)
{
    r->gpuCalValid = 0;
    r->gpuCalMs = 0.0;
    if (n <= RD_GPUCLOCK_TS1 || !r->gpuValid) {
        return; /* not drawn in this replay (its stamps are 0 when not written) */
    }
    double cal = 0.0;
    if (rd_gpuclock_span(ts[RD_GPUCLOCK_TS0], ts[RD_GPUCLOCK_TS1], &r->gpuMs, &r->gpuDisplayWaitMs,
                         &cal)) {
        r->gpuCalMs = cal;
        r->gpuCalValid = 1;
    }
}

void rd__gpuclock_shutdown(void)
{
    if (s_tex.id && g_rd.hasDevice) {
        rhi_destroy_texture(s_tex);
    }
    s_tex = (RhiTexture){0};
    s_texState = RHI_STATE_UNDEFINED;
    s_said = s_saidNo = false;
}

/* ------------------------------------------------------- the clock's files */

enum {
    F_GPUCLK = 0,
    F_CUR_FREQ,
    F_BUSY_PCT,
    F_GPUBUSY,
    F_GOVERNOR,
    F_MAX_GPUCLK,
    F_FREQS,
    F_COUNT
};

static const char *const k_files[F_COUNT] = {
    "/sys/class/kgsl/kgsl-3d0/gpuclk",
    "/sys/class/kgsl/kgsl-3d0/devfreq/cur_freq",
    "/sys/class/kgsl/kgsl-3d0/gpu_busy_percentage",
    "/sys/class/kgsl/kgsl-3d0/gpubusy",
    "/sys/class/kgsl/kgsl-3d0/devfreq/governor",
    "/sys/class/kgsl/kgsl-3d0/max_gpuclk",
    "/sys/class/kgsl/kgsl-3d0/devfreq/available_frequencies",
};

static struct {
    bool probed;
    int clockFile; /* F_GPUCLK or F_CUR_FREQ where it read, -1 none */
    int busyFile;  /* F_BUSY_PCT where it read, -1 none */
    char line[1536];
} s_files = {false, -1, -1, ""};

/* the file's first line into buf (trimmed); 0, or the errno of the open or
   the read */
static int readFile(const char *path, char *buf, size_t cap)
{
    buf[0] = '\0';
#if defined(_WIN32)
    (void)path;
    (void)cap;
    return ENOENT;
#else
    const int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        return errno;
    }
    const ssize_t got = read(fd, buf, cap - 1);
    const int err = got < 0 ? errno : 0;
    close(fd);
    if (got < 0) {
        buf[0] = '\0';
        return err != 0 ? err : EIO;
    }
    buf[got] = '\0';
    char *nl = strchr(buf, '\n');
    if (nl) {
        *nl = '\0';
    }
    return 0;
#endif
}

static const char *errWords(int e)
{
    switch (e) {
    case ENOENT:
        return "absent";
    case EACCES:
        return "permission denied";
    case EPERM:
        return "not permitted";
    default:
        return "not read";
    }
}

int rd_gpuclock_probe_line(char *out, size_t cap)
{
    if (!s_files.probed) {
        s_files.probed = true;
        size_t at = (size_t)snprintf(s_files.line, sizeof(s_files.line),
                                     "rd: GPU clock files from inside the app:");
        for (int i = 0; i < F_COUNT && at < sizeof(s_files.line); i++) {
            char v[96];
            const int e = readFile(k_files[i], v, sizeof(v));
            if (e == 0) {
                at += (size_t)snprintf(s_files.line + at, sizeof(s_files.line) - at,
                                       "%s %s \"%.64s\"", i ? ";" : "", k_files[i], v);
                if ((i == F_GPUCLK || i == F_CUR_FREQ) && s_files.clockFile < 0 &&
                    strtoll(v, NULL, 10) > 0) {
                    s_files.clockFile = i;
                }
                if (i == F_BUSY_PCT) {
                    s_files.busyFile = i;
                }
            } else {
                at += (size_t)snprintf(s_files.line + at, sizeof(s_files.line) - at,
                                       "%s %s %s (errno %d)", i ? ";" : "", k_files[i], errWords(e),
                                       e);
            }
        }
        if (at < sizeof(s_files.line)) {
            snprintf(s_files.line + at, sizeof(s_files.line) - at,
                     "; %s (Android gives an app no API that names the GPU's clock)",
                     s_files.clockFile >= 0
                         ? "the bench reads the clock at each replay (its rows' GPU clock)"
                         : "the bench cannot read the clock: the calibration draw's time stands "
                           "for it");
        }
    }
    return snprintf(out, cap, "%s", s_files.line);
}

void rd_gpuclock_sample(int *mhz, int *busy)
{
    *mhz = *busy = -1;
    char v[64];
    if (s_files.clockFile >= 0 && readFile(k_files[s_files.clockFile], v, sizeof(v)) == 0) {
        const long long hz = strtoll(v, NULL, 10);
        *mhz = hz > 0 ? (int)(hz / 1000000) : -1;
    }
    if (s_files.busyFile >= 0 && readFile(k_files[s_files.busyFile], v, sizeof(v)) == 0) {
        const long b = strtol(v, NULL, 10);
        *busy = b >= 0 && b <= 100 ? (int)b : -1;
    }
}
