/* rd_reduce_window.c: the reduction drawn straight into the window's image
 * (rd_reduce_window.h says what and why). */
#include "rd_reduce_window.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "shader_consts.h"
#include "shaders_gen.h"    /* ico_find_shader */
#include "rd_device_rows.h" /* rd__device_value: the row mali's REDUCE_WINDOW_OFF */

static const char *const kPresent[RD_RWIN_P_COUNT] = {
    "taken",
    "the present reads DISPLAY itself",
    "the box blit not one texel a pixel",
    "the box blit's source window not at whole texels and rows",
    "the colour adjustment",
    "no reduce_window_ps pipeline",
};

int rd__rwin_present_why(const RdRwinPresent *p)
{
    if (p->presentWhy != 0) {
        return RD_RWIN_P_PRESENT;
    }
    if (!p->oneTexel) {
        return RD_RWIN_P_SCALED;
    }
    if (!p->whole) {
        return RD_RWIN_P_WHOLE;
    }
    if (p->tone) {
        return RD_RWIN_P_TONE;
    }
    if (!p->pipe) {
        return RD_RWIN_P_PIPE;
    }
    return RD_RWIN_P_TAKEN;
}

const char *rd__rwin_present_text(int why)
{
    return why >= 0 && why < RD_RWIN_P_COUNT ? kPresent[why] : "?";
}

/* ------------------------------------------------------------------ map */

bool rd__rwin_map(uint32_t turns, uint32_t picW, uint32_t picH, RhiRect box, int32_t u0,
                  bool mirror, int32_t dx, int32_t dy, RdRwinMap *out)
{
    if (turns > 3u || box.w == 0 || box.h == 0 || picW == 0 || picH == 0) {
        return false;
    }
    const int32_t w = (int32_t)picW, h = (int32_t)picH;
    /* the picture's pixel (x, y) of the image's (X, Y): rd_prerotate.c's
     * table read backwards (1: (X, Y) = (h - 1 - y, x); 2: (w - 1 - x,
     * h - 1 - y); 3: (y, w - 1 - x)) */
    int32_t xX = 1, xY = 0, xc = 0, yX = 0, yY = 1, yc = 0;
    if (turns == 1u) {
        xX = 0, xY = 1, xc = 0;
        yX = -1, yY = 0, yc = h - 1;
    } else if (turns == 2u) {
        xX = -1, xY = 0, xc = w - 1;
        yX = 0, yY = -1, yc = h - 1;
    } else if (turns == 3u) {
        xX = 0, xY = -1, xc = w - 1;
        yX = 1, yY = 0, yc = 0;
    }
    /* the box blit's texel: column s (x - box.x) + base, row y - box.y */
    const int32_t s = mirror ? -1 : 1;
    const int32_t base = mirror ? u0 + (int32_t)box.w - 1 : u0;
    out->ax = s * xX;
    out->bx = s * xY;
    out->cx = s * (xc - (int32_t)box.x) + base + dx;
    out->ay = yX;
    out->by = yY;
    out->cy = yc - (int32_t)box.y + dy;
    return true;
}

void rd__rwin_map_cb(const RdRwinMap *m, struct IcoDrawCB *cb)
{
    cb->param[0] = (float)m->ax;
    cb->param[1] = (float)m->bx;
    cb->param[2] = (float)m->ay;
    cb->param[3] = (float)m->by;
    cb->scale[0] = (float)m->cx;
    cb->scale[1] = (float)m->cy;
}

/* --------------------------------------------------------------- switch */

static struct {
    int env;   /* -2 not read */
    int force; /* the bench: -1 none */
    long lost; /* ICO_LOSS_ROW */
    bool said;
} s_sw = {.env = -2, .force = -1};

int rd__rwin_env(const char *env)
{
    const char *e = env ? env : getenv("ICO_RD_REDUCE_WINDOW"); /* the tests' word */
    if (!e || !e[0]) {
        return -1;
    }
    if (strcmp(e, "0") == 0) {
        return 0;
    }
    if (strcmp(e, "1") == 0) {
        return 1;
    }
    if (strcmp(e, "sabotage") == 0) {
        return 2;
    }
    return -1;
}

static void readEnv(void)
{
    if (s_sw.env != -2) {
        return;
    }
    s_sw.env = rd__rwin_env(NULL);
    const char *row = getenv("ICO_LOSS_ROW");
    s_sw.lost = row ? strtol(row, NULL, 10) : 0;
}

bool rd__rwin_on(void)
{
    readEnv();
    if (s_sw.force >= 0) {
        return s_sw.force == 1;
    }
    bool on;
    const char *how;
    if (s_sw.env >= 0) {
        on = s_sw.env != 0;
        how = s_sw.env == 0   ? "ICO_RD_REDUCE_WINDOW=0, the tests' switch"
              : s_sw.env == 2 ? "ICO_RD_REDUCE_WINDOW=sabotage, the tests' switch: the map moved "
                                "one SCENE texel right"
                              : "ICO_RD_REDUCE_WINDOW=1, the tests' switch";
    } else if (s_sw.lost > 0) {
        on = false;
        how = "for this start: the loss ladder, a start before this one lost the graphics device";
    } else if (g_rd.hasDevice && rd__device_value(RHI_DC_REDUCE_WINDOW_OFF) != 0) {
        on = false;
        how = "the device table's REDUCE_WINDOW_OFF, row mali: held back on this device";
    } else {
        on = RD_REDUCE_WINDOW_DEFAULT != 0;
        how = "the build's default";
    }
    if (!s_sw.said) {
        s_sw.said = true;
        rd__log("reduce window: the reduction drawn straight into the window's image where only "
                "the present reads DISPLAY (one full-size pass fewer, the same bytes): %s (%s)",
                on ? "on" : "off", how);
    }
    return on;
}

bool rd__rwin_sabotage(void)
{
    readEnv();
    return s_sw.force < 0 && s_sw.env == 2;
}

void rd__rwin_force(int v)
{
    s_sw.force = v < 0 ? -1 : (v ? 1 : 0);
}

int rd__rwin_forced(void)
{
    return s_sw.force;
}

/* --------------------------------------------------------------- module */

void rd__rwin_init(void)
{
    rd__rwin_shutdown();
    if (g_rd.hasDevice && ico_find_shader(RD_RWIN_MODULE)) {
        g_rd.fs[RD_FS_RWIN] = rd__make_shader(RD_RWIN_MODULE);
    }
}

void rd__rwin_shutdown(void)
{
    if (g_rd.hasDevice && g_rd.fs[RD_FS_RWIN].id) {
        rhi_destroy_shader(g_rd.fs[RD_FS_RWIN]);
    }
    g_rd.fs[RD_FS_RWIN] = (RhiShader){0};
}

int rd__rwin_fs(void)
{
    return g_rd.fs[RD_FS_RWIN].id ? (int)RD_FS_RWIN : -1;
}

uint32_t rd__rwin_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n)
{
    if (!g_rd.fs[RD_FS_RWIN].id || !rd__rwin_on()) {
        return n;
    }
    const RdPipeKeyInt a = rd__post_key(RD_VS_BLIT, RD_FS_RWIN, RHI_FMT_RGBA8_UNORM);
    const RdPipeKeyInt b = rd__post_key(RD_VS_BLIT, RD_FS_RWIN, RHI_FMT_BGRA8_UNORM);
    n = rd__add_pipe_key(out, max, n, &a);
    return rd__add_pipe_key(out, max, n, &b);
}

/* --------------------------------------------------------------- counts */

static struct {
    uint64_t taken, kept[RD_RWIN_P_COUNT], skipped, would;
} s_blk, s_run;

void rd__rwin_present_note(int why, uint32_t w, uint32_t h, uint32_t turns)
{
    if (why < 0 || why >= RD_RWIN_P_COUNT) {
        return;
    }
    if (why == RD_RWIN_P_TAKEN) {
        s_blk.taken++;
        s_run.taken++;
        static bool said;
        if (!said) {
            said = true;
            rd__log("reduce window: the reduction drawn into the %ux%u window's image%s in the "
                    "present's pass, DISPLAY not drawn (reported once)",
                    w, h, turns ? " turned" : "");
        }
        return;
    }
    s_blk.kept[why]++;
    s_run.kept[why]++;
    static bool said[RD_RWIN_P_COUNT];
    if (!said[why]) {
        said[why] = true;
        rd__log("reduce window: DISPLAY drawn from SCENE first, the present as before: %s "
                "(reported once for this reason)",
                kPresent[why]);
    }
}

void rd__rwin_skip_note(void)
{
    s_blk.skipped++;
    s_run.skipped++;
    if (rd__rwin_forced() == 1) {
        g_rdPerf.rowReplaced++; /* the bench's on row: the reductions it left undrawn */
    }
}

void rd__rwin_would(void)
{
    s_blk.would++;
    s_run.would++;
    g_rdPerf.rowReplaced++; /* the bench's off row: the passes it kept */
}

static size_t keptText(const uint64_t *k, char *out, size_t cap)
{
    size_t at = 0;
    out[0] = '\0';
    for (int i = 1; i < RD_RWIN_P_COUNT; i++) {
        if (!k[i]) {
            continue;
        }
        const int m = snprintf(out + at, cap - at, "%s%llu %s", at ? ", " : "",
                               (unsigned long long)k[i], kPresent[i]);
        if (m < 0 || (size_t)m >= cap - at) {
            break;
        }
        at += (size_t)m;
    }
    if (!at) {
        snprintf(out, cap, "none");
    }
    return at;
}

void rd__rwin_line(void)
{
    uint64_t kept = 0;
    for (int i = 1; i < RD_RWIN_P_COUNT; i++) {
        kept += s_blk.kept[i];
    }
    if (!s_blk.taken && !kept && !s_blk.skipped && !s_blk.would) {
        return;
    }
    char kt[400];
    keptText(s_blk.kept, kt, sizeof(kt));
    rd__log("window: reduce window: %llu reductions left undrawn, %llu presents drew the "
            "reduction into the window (that many full-size passes fewer), %llu drew DISPLAY "
            "first (%s); %llu reductions the bench's off row kept",
            (unsigned long long)s_blk.skipped, (unsigned long long)s_blk.taken,
            (unsigned long long)kept, kt, (unsigned long long)s_blk.would);
    memset(&s_blk, 0, sizeof(s_blk));
}

void rd__rwin_stats(char *out, unsigned cap)
{
    char kt[400];
    keptText(s_run.kept, kt, sizeof(kt));
    snprintf(out, cap,
             "reduce window %s: %llu reductions left undrawn, %llu presents drew the reduction "
             "into the window, kept DISPLAY: %s",
             rd__rwin_on() ? (rd__rwin_sabotage() ? "sabotage" : "on") : "off",
             (unsigned long long)s_run.skipped, (unsigned long long)s_run.taken, kt);
}
