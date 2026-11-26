/*
 * port/platform/pic_log_live.c
 *
 * The window's per-picture ring and its hooks (pic_log_live.h).
 */
#include "pic_log_live.h"

#include <stdint.h>
#include <string.h>

#include "diag_host.h" /* ico_diag_uptime: the heartbeat's clock */
#include "dump_zip.h"  /* the capture zips' pictures.txt */
#include "ico_thread.h"
#include "rd.h" /* RdPerfRecord */
#include "report.h"
#include "window_scene.h" /* SceneKind */

/* static: its pages are touched as the rows come (768 KiB at most) */
static PicLog s_pic;
static bool s_origin;
static int s_stage = PIC_STAGE_UNKNOWN;
static int s_scene = (int)PIC_SCENE_UNKNOWN;
static double s_lastEndMs; /* the presented record before's present return (0: none) */

/* t_s on the heartbeat's clock (both monotonic: the window's ms clock
   less the seconds the diagnostics have counted) */
static void origin(void)
{
    if (!s_origin) {
        s_origin = true;
        s_pic.originMs = ico_thread_now_ms() - ico_diag_uptime() * 1000.0;
    }
}

static void place(PicRow *row)
{
    row->stage = (int16_t)(s_stage >= 0 && s_stage <= INT16_MAX ? s_stage : PIC_STAGE_UNKNOWN);
    row->scene = (uint8_t)(s_scene >= 0 && s_scene < PIC_SCENE_KINDS ? (unsigned)s_scene
                                                                     : PIC_SCENE_UNKNOWN);
}

void pic_log_window_record(const RdPerfRecord *r)
{
    PicRow row;

    origin();
    memset(&row, 0, sizeof(row));
    row.tMs = r->startMs;
    row.replay = r->replay;
    row.frame = r->frame;
    row.tris = r->vuTris;
    row.draws = r->draws;
    row.picture = 1;
    row.kind = r->presented ? (r->keep ? PIC_KIND_KEEP : PIC_KIND_PRESENTED) : PIC_KIND_REPLAYED;
    row.rule = PIC_RULE_NONE;
    row.onGpu = r->handOnGpu; /* rd.h: the count + 1, 0 not known */
    if (r->gpuLateValid == 1u || r->gpuLateValid == 2u) {
        row.queuedHow = r->gpuLateValid;
        row.queuedMs = (float)r->gpuLateMs;
    }
    row.cpuMs[PIC_CPU_TOTAL] = (float)r->totalMs;
    row.cpuMs[PIC_CPU_INTERP] = (float)r->interpMs;
    row.cpuMs[PIC_CPU_WAIT] = (float)r->waitMs;
    row.cpuMs[PIC_CPU_ACQUIRE] = (float)r->acquireMs;
    row.cpuMs[PIC_CPU_UPLOAD] = (float)r->uploadMs;
    row.cpuMs[PIC_CPU_WALK] = (float)r->walkMs;
    row.cpuMs[PIC_CPU_BIND] = (float)r->bindMs;
    row.cpuMs[PIC_CPU_SUBMIT] = (float)r->submitMs;
    row.cpuMs[PIC_CPU_PRESENT] = (float)r->presentMs;
    row.cpuMs[PIC_CPU_READBACK] = (float)r->readbackMs;
    row.cpuMs[PIC_CPU_FENCE] = (float)r->fenceWaitMs;
    row.gpuMs = r->gpuValid ? (float)r->gpuMs : -1.0f;
    row.intervalMs = -1.0f;
    if (r->presented && r->presentEndMs > 0.0) {
        if (s_lastEndMs > 0.0 && r->presentEndMs >= s_lastEndMs) {
            row.intervalMs = (float)(r->presentEndMs - s_lastEndMs);
        }
        s_lastEndMs = r->presentEndMs;
    }
    place(&row);
    pic_log_add(&s_pic, &row);
}

void pic_log_window_hold(bool newFrame, int rule, unsigned n)
{
    PicRow row;

    origin();
    memset(&row, 0, sizeof(row));
    row.tMs = ico_thread_now_ms();
    row.kind = newFrame ? PIC_KIND_LEFT : PIC_KIND_HELD;
    row.rule = (uint8_t)(rule > PIC_RULE_NONE && rule < PIC_RULE_COUNT ? rule : PIC_RULE_NONE);
    row.gpuMs = -1.0f;
    row.intervalMs = -1.0f;
    place(&row);
    for (unsigned i = 0; i < n && i < 8u; i++) {
        pic_log_add(&s_pic, &row);
    }
}

void pic_log_window_step(int sceneKind, int stage)
{
    static bool s_set;

    s_scene = sceneKind;
    s_stage = stage;
    if (!s_set) {
        s_set = true;
        origin();
        /* the bug report's pictures.txt and every capture zip's beside its
           log (report.h, dump_zip.h) */
        ico_report_set_pictures(pic_log_window_report_read);
        ico_dump_zip_set_pictures(pic_log_window_text, PIC_LOG_TEXT_MAX);
    }
}

size_t pic_log_window_report_read(char *buf, size_t n, int first)
{
    static PicLogCursor s_cur;

    if (first) {
        pic_log_cursor_begin(&s_pic, &s_cur);
    }
    return pic_log_read(&s_pic, &s_cur, buf, n);
}

size_t pic_log_window_text(char *out, size_t cap)
{
    return pic_log_text(&s_pic, out, cap);
}
