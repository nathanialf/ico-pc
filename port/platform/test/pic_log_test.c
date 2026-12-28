/*
 * port/platform/test/pic_log_test.c
 *
 * The per-picture ring and its table (pic_log.h), CPU only: the ring
 * wrapped (the newest PIC_LOG_ROWS rows, oldest first, the header's counts
 * and the end line), a row being written skipped and counted, a row's
 * line word for word (a picture, a held row, the estimated queued time,
 * the markers of what was not measured), the parts' reads (whole lines,
 * a buffer too small), the whole text cut at a line, and the 10 s line's
 * rate clause at its 0.9 boundary (against 1000 / max(G, C), against the
 * rate in force, G not timed, nothing known).
 *
 * With a path argument it also writes the constructed table the reader's
 * test reads (tools/test/pic_log_read_test.py: the C output parsed by
 * tools/report_read.py): stage 5 in play at 60 a second with four slow
 * pictures, each with its own cause (the GPU, the queue before it, the
 * walk, two pictures the step rule held before it), a few pictures with
 * one or two on the GPU at their hand-over, and stage 6, a scene at 30.
 */
#include <stdio.h>
#include <string.h>

#include "pic_log.h"

static int failures;
#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                 \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

static void text_is(const char *got, const char *want, int line)
{
    if (strcmp(got, want) != 0) {
        printf("FAIL line %d:\n got  %s\n want %s\n", line, got, want);
        failures++;
    }
}

static PicLog s_log;
static char s_text[PIC_LOG_ROWS * 256u + 16384u];

/* a picture row with steady parts (ms) */
static PicRow picture(double tMs, uint32_t replay, int stage, int scene)
{
    PicRow r;

    memset(&r, 0, sizeof(r));
    r.tMs = tMs;
    r.replay = replay;
    r.frame = replay / 2u;
    r.tris = 52000u;
    r.draws = 300u;
    r.kind = PIC_KIND_PRESENTED;
    r.picture = 1;
    r.stage = (int16_t)stage;
    r.scene = (uint8_t)scene;
    r.onGpu = 1; /* none before it */
    r.queuedHow = 1;
    r.queuedMs = 1.0f;
    const float parts[PIC_CPU_PARTS] = {9.0f, 1.0f, 0.5f, 0.2f, 1.5f, 3.0f,
                                        1.0f, 0.6f, 0.4f, 0.0f, 0.3f};
    memcpy(r.cpuMs, parts, sizeof(parts));
    r.gpuMs = 10.0f;
    r.intervalMs = 16.68f;
    return r;
}

static PicRow held(double tMs, int rule, int stage, int scene)
{
    PicRow r;

    memset(&r, 0, sizeof(r));
    r.tMs = tMs;
    r.kind = PIC_KIND_HELD;
    r.rule = (uint8_t)rule;
    r.stage = (int16_t)stage;
    r.scene = (uint8_t)scene;
    r.gpuMs = -1.0f;
    r.intervalMs = -1.0f;
    return r;
}

static size_t count_lines(const char *s, const char *prefix)
{
    size_t n = 0;
    const size_t k = strlen(prefix);

    for (const char *p = s; p != NULL && *p != '\0';) {
        if (strncmp(p, prefix, k) == 0) {
            n++;
        }
        p = strchr(p, '\n');
        p = p != NULL ? p + 1 : NULL;
    }
    return n;
}

/* the ring past its size: the newest PIC_LOG_ROWS rows, oldest first */
static void wrap_cases(void)
{
    char line[PIC_LOG_LINE_MAX];

    pic_log_reset(&s_log, 1000.0);
    for (uint32_t i = 0; i < PIC_LOG_ROWS + 100u; i++) {
        PicRow r = picture(1000.0 + 16.68 * i, i + 1u, 5, 0);
        pic_log_add(&s_log, &r);
    }
    CHECK(pic_log_written(&s_log) == PIC_LOG_ROWS + 100u);
    const size_t n = pic_log_text(&s_log, s_text, sizeof s_text);
    CHECK(n > 0 && n < sizeof s_text);
    CHECK(strstr(s_text, "# pictures: the last 8192 rows of the 8292 written (a ring of 8192") ==
          s_text);
    CHECK(count_lines(s_text, "# columns: t_s kind stage scene replay frame on_gpu queued_ms "
                              "cpu_ms ") == 1u);
    CHECK(strcmp(pic_rule_name(PIC_RULE_LOCK_NOT_IDLE), "lock-not-idle") == 0);
    CHECK(strcmp(pic_rule_name(PIC_RULE_LOCK_NEW_NOT_IDLE), "lock-new-not-idle") == 0);
    CHECK(strstr(s_text, "lock-not-idle lock-new-not-idle") != NULL);
    CHECK(count_lines(s_text, "# ") == 14u); /* the 13 header lines and the end */
    CHECK(strstr(s_text, "\n# end: 8192 rows, 0 left out (changed while they were read)\n") !=
          NULL);
    /* the oldest held is row 101 (replay 101), the newest replay 8292 */
    {
        const PicRow first = picture(1000.0 + 16.68 * 100, 101u, 5, 0);
        const PicRow last =
            picture(1000.0 + 16.68 * (PIC_LOG_ROWS + 99u), PIC_LOG_ROWS + 100u, 5, 0);
        char want[PIC_LOG_LINE_MAX + 16];

        (void)pic_log_row_text(&s_log, &first, line, sizeof line);
        snprintf(want, sizeof want, "\n%s", line);
        const char *at = strstr(s_text, want);
        CHECK(at != NULL);
        /* nothing older than it: replay 100's line is not there */
        const PicRow gone = picture(1000.0 + 16.68 * 99, 100u, 5, 0);
        (void)pic_log_row_text(&s_log, &gone, line, sizeof line);
        snprintf(want, sizeof want, "\n%s", line);
        CHECK(strstr(s_text, want) == NULL);
        (void)pic_log_row_text(&s_log, &last, line, sizeof line);
        snprintf(want, sizeof want, "\n%s# end: ", line);
        CHECK(strstr(s_text, want) != NULL);
        /* in order: 101 before 102 */
        const PicRow next = picture(1000.0 + 16.68 * 101, 102u, 5, 0);
        (void)pic_log_row_text(&s_log, &next, line, sizeof line);
        CHECK(at != NULL && strstr(s_text, line) > at);
    }
    CHECK(count_lines(s_text, "") == PIC_LOG_ROWS + 14u);

    /* a row being written (its seq 0) is left out and counted */
    s_log.rows[(PIC_LOG_ROWS + 50u) & (PIC_LOG_ROWS - 1u)].seq = 0u;
    (void)pic_log_text(&s_log, s_text, sizeof s_text);
    CHECK(strstr(s_text, "\n# end: 8191 rows, 1 left out (changed while they were read)\n") !=
          NULL);
    CHECK(count_lines(s_text, "") == PIC_LOG_ROWS + 13u);

    /* the reads in parts: whole lines, none into a buffer under a line */
    {
        PicLogCursor c;
        char part[PIC_LOG_LINE_MAX * 3];
        size_t total = 0, calls = 0;
        bool whole = true;

        pic_log_cursor_begin(&s_log, &c);
        CHECK(pic_log_read(&s_log, &c, part, PIC_LOG_LINE_MAX - 1u) == 0);
        for (;;) {
            const size_t k = pic_log_read(&s_log, &c, part, sizeof part);
            if (k == 0) {
                break;
            }
            whole = whole && part[k - 1] == '\n';
            total += k;
            calls++;
        }
        CHECK(whole);
        CHECK(calls > 100u);
        CHECK(total == strlen(s_text));
        CHECK(pic_log_read(&s_log, &c, part, sizeof part) == 0); /* done stays done */
    }
    /* a short buffer: cut at a whole line */
    {
        static char small[PIC_LOG_LINE_MAX * 4];
        const size_t k = pic_log_text(&s_log, small, sizeof small);
        CHECK(k > 0 && k < sizeof small && small[k - 1] == '\n' && small[k] == '\0');
        CHECK(strstr(small, "# end:") == NULL);
    }
}

static void row_cases(void)
{
    char line[PIC_LOG_LINE_MAX];

    pic_log_reset(&s_log, 1000.0);
    {
        PicRow r = picture(13345.6789, 4711u, 22, 0);
        r.onGpu = 2;
        r.queuedHow = 2;
        r.queuedMs = 3.25f;
        r.kind = PIC_KIND_KEEP;
        (void)pic_log_row_text(&s_log, &r, line, sizeof line);
        text_is(line,
                "12.346 K 22 play 4711 2355 1 ~3.25 9.00 1.00 0.50 0.20 1.50 3.00 1.00 0.60 0.40 "
                "0.00 0.30 10.00 52000 300 16.68 none\n",
                __LINE__);
        /* not measured: no submit thread, no queued time, no GPU time, no
           interval (the first presented, or not presented) */
        r.kind = PIC_KIND_REPLAYED;
        r.onGpu = 0;
        r.queuedHow = 0;
        r.gpuMs = -1.0f;
        r.intervalMs = -1.0f;
        r.stage = -1;
        r.scene = PIC_SCENE_UNKNOWN;
        (void)pic_log_row_text(&s_log, &r, line, sizeof line);
        text_is(line,
                "12.346 R - ? 4711 2355 - - 9.00 1.00 0.50 0.20 1.50 3.00 1.00 0.60 0.40 0.00 "
                "0.30 - 52000 300 - none\n",
                __LINE__);
        CHECK(pic_log_row_text(&s_log, &r, line, 40) == 0 && line[0] == '\0');
    }
    {
        PicRow h = held(2500.0, PIC_RULE_STEP_MISS, 22, 0);
        (void)pic_log_row_text(&s_log, &h, line, sizeof line);
        text_is(line, "1.500 H 22 play - - - - - - - - - - - - - - - - - - - step-miss\n",
                __LINE__);
        h.kind = PIC_KIND_LEFT;
        h.rule = PIC_RULE_ORIG_BUSY;
        h.scene = 1;
        (void)pic_log_row_text(&s_log, &h, line, sizeof line);
        text_is(line, "1.500 L 22 scene - - - - - - - - - - - - - - - - - - - orig-busy\n",
                __LINE__);
    }
    /* Frame rate Original's busy rows by what was busy (rd.h RD_BUSY_*) */
    CHECK(pic_rule_orig_busy(PIC_BUSY_RENDER) == PIC_RULE_ORIG_BUSY_RENDER &&
          strcmp(pic_rule_name(PIC_RULE_ORIG_BUSY_RENDER), "orig-busy-render") == 0);
    CHECK(pic_rule_orig_busy(PIC_BUSY_SLOT) == PIC_RULE_ORIG_BUSY_SLOT &&
          strcmp(pic_rule_name(PIC_RULE_ORIG_BUSY_SLOT), "orig-busy-slot") == 0);
    CHECK(pic_rule_orig_busy(PIC_BUSY_SUBMIT) == PIC_RULE_ORIG_BUSY_SUBMIT &&
          strcmp(pic_rule_name(PIC_RULE_ORIG_BUSY_SUBMIT), "orig-busy-submit") == 0);
    CHECK(pic_rule_orig_busy(0) == PIC_RULE_ORIG_BUSY &&
          pic_rule_orig_busy(4) == PIC_RULE_ORIG_BUSY);
    /* a step that presented and then ended by rule: a row for the step
       rule's and the allowance's holds only, not for the step's own end */
    for (int k = 0; k < PIC_RULE_COUNT; k++) {
        const bool want = k == PIC_RULE_STEP_LATE || k == PIC_RULE_STEP_OVERRUN ||
                          k == PIC_RULE_STEP_BEHIND || k == PIC_RULE_STEP_MISS ||
                          k == PIC_RULE_ALLOWANCE;
        CHECK(pic_rule_after_present(k) == want);
    }
    /* every rule and kind has its word */
    for (int k = 0; k < PIC_RULE_COUNT; k++) {
        CHECK(strcmp(pic_rule_name(k), "?") != 0 && strchr(pic_rule_name(k), ' ') == NULL);
    }
    CHECK(strcmp(pic_rule_name(PIC_RULE_COUNT), "?") == 0);
    CHECK(strcmp(pic_scene_word(10), "other") == 0 && strcmp(pic_scene_word(11), "?") == 0);
}

static void rate_cases(void)
{
    char t[256];

    /* G 20 ms, C 10 ms, 60 in force: the lower is 50, the mark under 45 */
    CHECK(!pic_rate_marked(45.0, 20.0, 10.0, 60.0, 0.0, 0.0));
    CHECK(pic_rate_marked(44.99, 20.0, 10.0, 60.0, 0.0, 0.0));
    (void)pic_rate_clause(45.0, 20.0, 10.0, 60.0, 0.0, 0.0, t, sizeof t);
    text_is(t,
            "; rate: shown 45.0 a second, the pictures' times allow 50.0 (1000 / max(G 20.0 ms, C "
            "10.0 ms)), the rate in force 60.0: 90 % of the lower",
            __LINE__);
    (void)pic_rate_clause(44.9, 20.0, 10.0, 60.0, 0.0, 0.0, t, sizeof t);
    text_is(t,
            "; rate: shown 44.9 a second, the pictures' times allow 50.0 (1000 / max(G 20.0 ms, C "
            "10.0 ms)), the rate in force 60.0: 90 % of the lower <0.9",
            __LINE__);
    /* the rate in force the lower: 60 of 200, the mark under 54 */
    CHECK(!pic_rate_marked(54.0, 5.0, 4.0, 60.0, 0.0, 0.0));
    CHECK(pic_rate_marked(53.9, 5.0, 4.0, 60.0, 0.0, 0.0));
    /* the CPU the larger: 1000 / C */
    CHECK(!pic_rate_marked(36.0, 10.0, 25.0, 60.0, 0.0, 0.0));
    CHECK(pic_rate_marked(35.9, 10.0, 25.0, 60.0, 0.0, 0.0));
    /* G not timed: 1000 / C, no rate in force */
    (void)pic_rate_clause(20.0, -1.0, 40.0, 0.0, 0.0, 0.0, t, sizeof t);
    text_is(t,
            "; rate: shown 20.0 a second, the pictures' times allow 25.0 (1000 / C 40.0 ms; G not "
            "timed): 80 % of it <0.9",
            __LINE__);
    CHECK(pic_rate_marked(22.4, -1.0, 40.0, 0.0, 0.0, 0.0) &&
          !pic_rate_marked(22.5, -1.0, 40.0, 0.0, 0.0, 0.0));
    /* nothing known: no clause, never marked */
    CHECK(pic_rate_clause(20.0, -1.0, 0.0, 60.0, 0.0, 0.0, t, sizeof t) == 0 && t[0] == '\0');
    CHECK(!pic_rate_marked(1.0, -1.0, 0.0, 60.0, 0.0, 0.0));
    /* pictures between frames (2x, NTSC's frame of two 16.683 ms periods):
       the game's steps and the reads in series, (2P - S) / C a frame, the
       rate a pacing can reach (PERF): the Steam Deck's slow seconds, S 5.4
       ms the frame's steps, C 19 ms, G 14.7 ms, 60 in force: 1000 / max(G,
       C) gives 52.6 and marks 44 a second; the chain gives 44.1, and 44 is
       99 % of it, not marked */
    {
        const double fr = 2.0 * 16.683333;
        const double chain = (fr - 5.4) / 19.0 * 1000.0 / fr;

        CHECK(pic_rate_marked(44.0, 14.7, 19.0, 60.0, 0.0, 0.0));
        CHECK(!pic_rate_marked(44.0, 14.7, 19.0, 60.0, fr, 5.4));
        CHECK(pic_rate_marked(0.9 * chain - 0.01, 14.7, 19.0, 60.0, fr, 5.4) &&
              !pic_rate_marked(0.9 * chain + 0.01, 14.7, 19.0, 60.0, fr, 5.4));
        (void)pic_rate_clause(44.0, 14.7, 19.0, 60.0, fr, 5.4, t, sizeof t);
        text_is(t,
                "; rate: shown 44.0 a second, the pictures' times allow 44.1 (the lower of 1000 / "
                "G 14.7 ms and the game's steps and the pictures' reads one after another, (33.4 - "
                "S 5.4 ms) / C 19.0 ms a frame of 33.4 ms), the rate in force 60.0: 100 % of the "
                "lower",
                __LINE__);
        /* the GPU the lower: 1000 / G (a 30 ms GPU, C 5 ms: chain 186) */
        CHECK(pic_rate_marked(29.9, 30.0, 5.0, 60.0, fr, 5.4) &&
              !pic_rate_marked(30.1, 30.0, 5.0, 60.0, fr, 5.4));
        /* G not timed: the chain alone */
        (void)pic_rate_clause(40.0, -1.0, 19.0, 0.0, fr, 5.4, t, sizeof t);
        text_is(t,
                "; rate: shown 40.0 a second, the pictures' times allow 44.1 (G not timed; the "
                "game's steps and the pictures' reads one after another, (33.4 - S 5.4 ms) / C "
                "19.0 ms a frame of 33.4 ms): 91 % of it",
                __LINE__);
        /* the steps' CPU past the frame (a stall): the plain 1000 / C */
        CHECK(pic_rate_marked(40.0, 14.7, 19.0, 60.0, fr, 40.0) ==
              pic_rate_marked(40.0, 14.7, 19.0, 60.0, 0.0, 0.0));
    }
    /* too small a buffer: nothing */
    CHECK(pic_rate_clause(45.0, 20.0, 10.0, 60.0, 0.0, 0.0, t, 20) == 0 && t[0] == '\0');

    /* the keep frames' clause: a stage load's held pictures apart from the
       pictures drawn anew (tools/phone_report.py rate reads this form) */
    CHECK(pic_keep_clause(99, 397, 5.74, 25.06, 24.5, t, sizeof t) == strlen(t));
    text_is(t,
            "; keep frames: 99 of the 397 timed pictures, their GPU work 5.7 ms a picture; the "
            "pictures drawn anew 25.1 ms a picture (median 24.5 ms)",
            __LINE__);
    (void)pic_keep_clause(12, 12, 1.0, 0.0, 0.0, t, sizeof t);
    text_is(t,
            "; keep frames: 12 of the 12 timed pictures, their GPU work 1.0 ms a picture; no "
            "picture drawn anew timed",
            __LINE__);
    /* no timed keep frame (or a count past the timed): no clause */
    CHECK(pic_keep_clause(0, 400, 0.0, 20.0, 19.5, t, sizeof t) == 0 && t[0] == '\0');
    CHECK(pic_keep_clause(5, 4, 1.0, 20.0, 19.5, t, sizeof t) == 0 && t[0] == '\0');
    /* too small a buffer: nothing */
    CHECK(pic_keep_clause(99, 397, 5.7, 25.1, 24.5, t, 40) == 0 && t[0] == '\0');
}

/* the reader's table (pic_log_read_test.py names what it must find) */
static int write_table(const char *path)
{
    double t = 10000.0;
    uint32_t replay = 1;

    pic_log_reset(&s_log, 0.0);
    for (int i = 0; i < 200; i++) {
        PicRow r = picture(t, replay++, 5, 0);
        if (i == 40) {
            r.gpuMs = 45.0f; /* the GPU */
            r.intervalMs = 50.0f;
        } else if (i == 80) {
            r.queuedMs = 31.0f; /* the queue before the GPU began it */
            r.intervalMs = 50.0f;
        } else if (i == 120) {
            r.cpuMs[PIC_CPU_WALK] = 33.0f; /* the walk */
            r.cpuMs[PIC_CPU_TOTAL] = 39.0f;
            r.intervalMs = 50.0f;
        } else if (i == 160) {
            r.intervalMs = 50.0f; /* two further pictures the step rule held before it */
        }
        /* its hand-over its interval after the one before's */
        t += i > 0 ? r.intervalMs : 0.0f;
        r.tMs = t;
        if (i == 160) {
            PicRow h = held(t - 30.0, PIC_RULE_STEP_MISS, 5, 0);
            pic_log_add(&s_log, &h);
            h.tMs = t - 14.0;
            pic_log_add(&s_log, &h);
        }
        if (i % 50 == 7) {
            r.onGpu = 2; /* one on the GPU before it: two in flight */
        }
        if (i == 199) {
            r.onGpu = 3; /* two before it */
        }
        pic_log_add(&s_log, &r);
    }
    for (int i = 0; i < 60; i++) {
        t += 33.37;
        PicRow r = picture(t, replay++, 6, 1);
        r.intervalMs = 33.37f;
        r.gpuMs = 6.0f;
        r.onGpu = 0; /* no submit thread there */
        pic_log_add(&s_log, &r);
    }
    {
        PicRow l = held(t, PIC_RULE_LATE_SKIP, 6, 1);
        l.kind = PIC_KIND_LEFT;
        pic_log_add(&s_log, &l);
    }
    const size_t n = pic_log_text(&s_log, s_text, sizeof s_text);
    FILE *f = fopen(path, "wb");
    if (f == NULL || fwrite(s_text, 1, n, f) != n) {
        printf("FAIL: %s could not be written\n", path);
        if (f != NULL) {
            fclose(f);
        }
        return 1;
    }
    return fclose(f) != 0;
}

int main(int argc, char **argv)
{
    CHECK(sizeof(PicRow) <= 96u); /* the ring's 768 KiB */
    wrap_cases();
    row_cases();
    rate_cases();
    if (argc > 1 && write_table(argv[1]) != 0) {
        failures++;
    }
    if (failures) {
        printf("pic_log_test: %d failures\n", failures);
        return 1;
    }
    printf("pic_log_test: ok%s\n", argc > 1 ? " (the reader's table written)" : "");
    return 0;
}
