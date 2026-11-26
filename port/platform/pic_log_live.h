/*
 * port/platform/pic_log_live.h
 *
 * The window's per-picture ring (pic_log.h) and its hooks: the records'
 * drain (window_host.c perf_drain), the game's steps (window_perf_rank.c,
 * the stage and the layout's kind), the pacing rules that held or left out
 * a picture (window_present.c, window_lines.c), the report's and the
 * capture zips' tables (registered at the first step).  All on the game
 * thread but the table's reads (pic_log.h).
 */
#ifndef ICO_PLATFORM_PIC_LOG_LIVE_H
#define ICO_PLATFORM_PIC_LOG_LIVE_H

#include <stdbool.h>
#include <stddef.h>

#include "pic_log.h"

struct RdPerfRecord;

/* a drained record: one picture row (its present interval from the
   presented record before's present return) */
void pic_log_window_record(const struct RdPerfRecord *r);
/* the game's step: the stage and the layout's kind the next rows take;
   the first one sets the report's and the zips' table */
void pic_log_window_step(int sceneKind, int stage);
/* a picture held (newFrame false: its frame already shown, an H row) or
   a new frame left out (an L row) by rule (PIC_RULE_*), n rows */
void pic_log_window_hold(bool newFrame, int rule, unsigned n);

/* The table for report.h ico_report_set_pictures (first: from the
   start) and for dump_zip.h ico_dump_zip_set_pictures */
size_t pic_log_window_report_read(char *buf, size_t n, int first);
size_t pic_log_window_text(char *out, size_t cap);
/* the bytes pic_log_window_text needs at most */
#define PIC_LOG_TEXT_MAX ((size_t)PIC_LOG_ROWS * 256u + 16384u)

#endif /* ICO_PLATFORM_PIC_LOG_LIVE_H */
