/*
 * port/input/test/input_record_test.c
 *
 * The pad recording (port/input/input_record.c): its line
 * format, the round trip through the pad script reader (pad_script.c) for a
 * long varied session, the "only when it changes" rule, a second read in
 * the same tick, the poll's timing, and the sample point in scePadRead
 * (pad_host.c): a scripted session recorded through libpad and loaded back
 * gives the same value at every tick.
 *
 *   input_record_test DIR    (DIR: where the recordings are written)
 */
#include <libpad.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "input_record.h"
#include "pad_script.h"

static int failures;

#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond);               \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

static char dir[1024];

static int same(const IcoPadFrame *a, const IcoPadFrame *b)
{
    return a->buttons == b->buttons && a->lx == b->lx && a->ly == b->ly && a->rx == b->rx &&
           a->ry == b->ry;
}

static void path_in_dir(char *out, size_t size, const char *name)
{
    snprintf(out, size, "%s/%s", dir, name);
}

/* the file's lines that are not comments */
static int data_lines(const char *path, int *comments)
{
    FILE *f = fopen(path, "rb");
    char line[256];
    int n = 0;

    *comments = 0;
    if (f == NULL) {
        return -1;
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        if (line[0] == '#') {
            (*comments)++;
        } else if (line[0] != '\n') {
            n++;
        }
    }
    fclose(f);
    return n;
}

static void test_format(void)
{
    char line[64];
    const IcoPadFrame f = {ICO_PAD_LEFT | ICO_PAD_START | ICO_PAD_CROSS, 0, 0x40, 0xC0, 255};
    const IcoPadFrame r = {0, 128, 128, 128, 128};

    CHECK(ico_input_record_format(line, sizeof(line), 12, &f) == (int)strlen(line));
    CHECK(strcmp(line, "12 8840 0 64 192 255\n") == 0);
    ico_input_record_format(line, sizeof(line), 4000000000u, &r);
    CHECK(strcmp(line, "4000000000 0000 128 128 128 128\n") == 0);
}

/* a deterministic session: runs of held values, sticks sweeping */
static unsigned int rng = 12345u;

static unsigned int next(void)
{
    rng = rng * 1103515245u + 12345u;
    return (rng >> 16) & 0x7FFFu;
}

#define SESSION_TICKS 5000

static IcoPadFrame session[SESSION_TICKS];

static void make_session(void)
{
    IcoPadFrame cur = {0, 128, 128, 128, 128};
    int t;

    for (t = 0; t < SESSION_TICKS; t++) {
        unsigned int r = next();

        if (r % 7 == 0) {
            cur.buttons = next() & 0xFFFFu;
        }
        if (r % 5 == 0) {
            cur.lx = (unsigned char)(next() & 0xFF);
            cur.ly = (unsigned char)(next() & 0xFF);
        }
        if (r % 11 == 0) {
            cur.rx = (unsigned char)(next() & 0xFF);
            cur.ry = (unsigned char)(next() & 0xFF);
        }
        if (r % 13 == 0) {
            cur.buttons = 0;
            cur.lx = cur.ly = cur.rx = cur.ry = 128;
        }
        session[t] = cur;
    }
}

static void test_round_trip(void)
{
    char path[1100];
    IcoPadFrame f;
    int changes = 0;
    int comments = 0;
    int t;
    const IcoPadFrame released = {0, 128, 128, 128, 128};

    make_session();
    for (t = 0; t < SESSION_TICKS; t++) {
        if (!same(&session[t], t == 0 ? &released : &session[t - 1])) {
            changes++;
        }
    }
    path_in_dir(path, sizeof(path), "input-roundtrip.txt");
    CHECK(!ico_input_record_active());
    CHECK(ico_input_record_open(path, "# a header line\n# another\n") == 0);
    CHECK(ico_input_record_active());
    for (t = 0; t < SESSION_TICKS; t++) {
        /* two vsyncs a tick, as in PAL: the read in the first, polls in both */
        ico_input_record_sample((unsigned int)t, &session[t]);
        ico_input_record_poll((unsigned int)t);
        ico_input_record_poll((unsigned int)t + 1);
    }
    ico_input_record_close();
    CHECK(!ico_input_record_active());
    ico_input_record_close(); /* idempotent */
    CHECK(ico_input_record_lines() == (unsigned int)changes);
    CHECK(data_lines(path, &comments) == changes);
    CHECK(comments == 3);                             /* the header's two and the closing line */
    CHECK(changes > 1000 && changes < SESSION_TICKS); /* the session does vary, and repeats */

    CHECK(ico_pad_script_load(path) == 0);
    CHECK(ico_pad_script_count() == changes);
    for (t = 0; t < SESSION_TICKS; t++) {
        ico_pad_script_frame_at((unsigned int)t, &f);
        if (!same(&f, &session[t])) {
            fprintf(stderr, "tick %d differs\n", t);
            failures++;
            break;
        }
    }
    /* past the end the last value holds, as it did */
    ico_pad_script_frame_at(SESSION_TICKS + 100, &f);
    CHECK(same(&f, &session[SESSION_TICKS - 1]));
    ico_pad_script_clear();
}

static void test_rules(void)
{
    char path[1100];
    char text[512];
    FILE *fp;
    size_t n;
    const IcoPadFrame rel = {0, 128, 128, 128, 128};
    const IcoPadFrame cross = {ICO_PAD_CROSS, 128, 128, 128, 128};
    const IcoPadFrame start = {ICO_PAD_START, 128, 128, 128, 128};

    path_in_dir(path, sizeof(path), "input-rules.txt");
    /* without a recording: nothing happens */
    ico_input_record_sample(3, &cross);
    ico_input_record_poll(4);
    CHECK(ico_input_record_open(path, NULL) == 0);
    ico_input_record_sample(7, &rel); /* the default: no line */
    ico_input_record_poll(8);
    ico_input_record_sample(8, &cross);
    ico_input_record_poll(8); /* tick 8 still running: not written yet */
    CHECK(ico_input_record_lines() == 0);
    ico_input_record_poll(9);
    CHECK(ico_input_record_lines() == 1);
    ico_input_record_sample(9, &cross); /* unchanged: no line */
    ico_input_record_sample(10, &start);
    ico_input_record_sample(10, &cross); /* read twice: the last read is kept */
    ico_input_record_sample(10, &cross);
    ico_input_record_sample(5, &start); /* before the held tick: ignored */
    ico_input_record_sample(11, &rel);
    ico_input_record_close(); /* writes tick 11's line */
    CHECK(ico_input_record_lines() == 2);
    fp = fopen(path, "rb");
    CHECK(fp != NULL);
    if (fp != NULL) {
        n = fread(text, 1, sizeof(text) - 1, fp);
        text[n] = '\0';
        fclose(fp);
        CHECK(strcmp(text, "8 0040 128 128 128 128\n"
                           "11 0000 128 128 128 128\n"
                           "# end at tick 11: 2 lines, 1 ticks read twice with different "
                           "values\n") == 0);
    }
}

/* scePadRead's sample point: a scripted pad read through libpad as the game
   reads it once a tick (pad_host.c), recorded, then loaded as the script:
   the same value at every tick from the first read on. */
static void test_through_libpad(void)
{
    static const char script[] = "0 0800\n"
                                 "8 0040\n"
                                 "11 0\n"
                                 "12 8840 0 0x40 0xC0 255\n"
                                 "13 0\n"
                                 "40 1000 128 0 128 128\n"
                                 "41 1000 128 1 128 128\n"
                                 "60 0\n";
    char path[1100];
    unsigned char buf[32];
    IcoPadFrame want[64], got;
    int t;

    path_in_dir(path, sizeof(path), "input-libpad.txt");
    CHECK(ico_pad_script_parse(script, "libpad") == 0);
    CHECK(scePadInit(0) == 1);
    CHECK(scePadSetMainMode(0, 0, 1, 3) == 1);
    CHECK(ico_input_record_open(path, "# libpad\n") == 0);
    for (t = 0; t < 64; t++) {
        ico_pad_script_set_tick((unsigned int)t);
        ico_pad_script_frame(&want[t]);
        CHECK(scePadRead(0, 0, buf) == 32);
        ico_pad_script_set_tick((unsigned int)t + 1); /* Main's tick is done */
        ico_input_record_poll((unsigned int)t + 1);
    }
    ico_input_record_close();
    CHECK(ico_input_record_lines() == 8);
    CHECK(ico_pad_script_load(path) == 0);
    for (t = 0; t < 64; t++) {
        ico_pad_script_frame_at((unsigned int)t, &got);
        CHECK(same(&got, &want[t]));
    }
    ico_pad_script_clear();
}

/* The header's frame lines, the "# tick N gs_width W" line when the width
   changes mid-run, and the replay's warning when the header's frame differs. */
static void test_frame_lines(void)
{
    char path[1100], line[128], msg[128], text[2048];
    char hdr[256];
    size_t n = 0;
    FILE *f;
    const IcoPadFrame cross = {0x4000, 128, 128, 128, 128};

    CHECK(ico_input_record_frame_lines(line, sizeof(line), 512, 4.0f / 3.0f) ==
          (int)strlen("# effective gs_width = 512\n# effective aspect = 1.3333\n"));
    CHECK(strcmp(line, "# effective gs_width = 512\n# effective aspect = 1.3333\n") == 0);
    ico_input_record_frame_lines(line, sizeof(line), 688, 16.0f / 9.0f);
    CHECK(strcmp(line, "# effective gs_width = 688\n# effective aspect = 1.7778\n") == 0);

    /* the warning: same frame silent, other width or aspect reported, other lines ignored */
    CHECK(ico_input_record_frame_diff("# effective gs_width = 512", 512, 4.0f / 3.0f, msg,
                                      sizeof(msg)) == 0);
    CHECK(ico_input_record_frame_diff("# effective aspect = 1.3333", 512, 4.0f / 3.0f, msg,
                                      sizeof(msg)) == 0);
    CHECK(ico_input_record_frame_diff("# effective gs_width = 688", 512, 4.0f / 3.0f, msg,
                                      sizeof(msg)) == 1);
    CHECK(strcmp(msg, "gs_width = 688; this run has 512") == 0);
    CHECK(ico_input_record_frame_diff("# effective aspect = 1.7778", 512, 4.0f / 3.0f, msg,
                                      sizeof(msg)) == 1);
    CHECK(strcmp(msg, "aspect = 1.7778; this run has 1.3333") == 0);
    CHECK(ico_input_record_frame_diff("# effective stick_fix = 0", 512, 4.0f / 3.0f, msg,
                                      sizeof(msg)) == 0);
    CHECK(ico_input_record_frame_diff("# config video.video_mode = 0", 512, 4.0f / 3.0f, msg,
                                      sizeof(msg)) == 0);

    /* the width noted mid-run: the first call silent, a repeat silent, a change a comment */
    ico_input_record_frame_lines(hdr, sizeof(hdr), 512, 4.0f / 3.0f);
    path_in_dir(path, sizeof(path), "input-width.txt");
    ico_input_record_note_width(1, 600); /* no recording: nothing */
    CHECK(ico_input_record_open(path, hdr) == 0);
    ico_input_record_note_width(0, 512);
    ico_input_record_note_width(5, 512);
    ico_input_record_sample(9, &cross);
    ico_input_record_note_width(10, 688);
    ico_input_record_note_width(11, 688);
    ico_input_record_poll(12);
    ico_input_record_note_width(20, 512);
    ico_input_record_close();
    f = fopen(path, "rb");
    CHECK(f != NULL);
    if (f != NULL) {
        n = fread(text, 1, sizeof(text) - 1, f);
        text[n] = '\0';
        fclose(f);
        CHECK(strstr(text, "# effective gs_width = 512\n# effective aspect = 1.3333\n") == text);
        CHECK(strstr(text, "# tick 10 gs_width 688\n") != NULL);
        CHECK(strstr(text, "# tick 20 gs_width 512\n") != NULL);
        CHECK(strstr(text, "# tick 5 ") == NULL && strstr(text, "# tick 11 ") == NULL);
        CHECK(strstr(text, "9 4000 128 128 128 128\n") != NULL);
    }
    /* the comments do not disturb the script reader */
    CHECK(ico_pad_script_load(path) == 0);
    ico_pad_script_clear();
}

/* With the recording off (`[dev] input_record = 0`, the headless build)
   the capsule has no inputs: the anchor writes no file, removes an earlier
   run's at its path, and its status says so. */
static void anchor_off_case(unsigned int anchor)
{
    char path[1100];
    IcoInputAnchorStatus st;
    FILE *fp;
    int t;

    make_session();
    CHECK(!ico_input_record_active());
    path_in_dir(path, sizeof(path), "anchor-norec.txt");
    fp = fopen(path, "wb");
    CHECK(fp != NULL);
    if (fp != NULL) {
        fputs("# an earlier run's inputs\n10 0040 128 128 128 128\n", fp);
        fclose(fp);
    }
    for (t = 0; t < SESSION_TICKS; t++) {
        if ((unsigned int)t == anchor) {
            CHECK(ico_input_record_anchor_begin(path, anchor) == -1);
        }
        ico_input_record_sample((unsigned int)t, &session[t]);
        ico_input_record_poll((unsigned int)t);
        ico_input_record_poll((unsigned int)t + 1);
    }
    ico_input_record_anchor_status(&st);
    CHECK(st.off && !st.open && st.first == anchor && st.lines == 0 && st.bytes == 0);
    fp = fopen(path, "rb");
    CHECK(fp == NULL);
    if (fp != NULL) {
        fclose(fp);
    }
}

/* The replay capsule's inputs (ico_input_record_anchor_begin) with the
   recording on: the anchor's file loaded as a pad script gives the
   session's value at every tick from the anchor on, its first line is the
   anchor tick's own (also when the pad does not change there), a newer
   anchor replaces it, a state's load ends it with its comment, and the
   status counts its lines. */
static void anchor_case(int recording, unsigned int anchor)
{
    static char text[1 << 20];
    char path[1100], rec[1100];
    IcoInputAnchorStatus st;
    IcoPadFrame f;
    FILE *fp;
    size_t n;
    int t;

    make_session();
    path_in_dir(path, sizeof(path), recording ? "anchor-rec.txt" : "anchor-norec.txt");
    path_in_dir(rec, sizeof(rec), "anchor-recording.txt");
    if (recording) {
        CHECK(ico_input_record_open(rec, "# the recording's header\n") == 0);
    }
    for (t = 0; t < SESSION_TICKS; t++) {
        if ((unsigned int)t == anchor) {
            /* the host poll after tick anchor - 1, as state_host.c takes it */
            CHECK(ico_input_record_anchor_begin(path, anchor) == 0);
        }
        ico_input_record_sample((unsigned int)t, &session[t]);
        ico_input_record_poll((unsigned int)t);
        ico_input_record_poll((unsigned int)t + 1);
    }
    ico_input_record_anchor_status(&st);
    CHECK(st.open && st.first == anchor && st.lines > 0 && st.bytes > 0 && !st.full && !st.off);
    ico_input_record_state_loaded(2, anchor);
    ico_input_record_anchor_status(&st);
    CHECK(!st.open);
    fp = fopen(path, "rb");
    CHECK(fp != NULL);
    if (fp != NULL) {
        n = fread(text, 1, sizeof(text) - 1, fp);
        text[n] = '\0';
        fclose(fp);
        /* the recording's header first (kept for the run once a recording
           was opened), then the anchor's comment */
        CHECK(!recording || strstr(text, "# the recording's header\n") == text);
        CHECK(strstr(text, "# the replay capsule's inputs from the anchor at Main tick") != NULL);
        CHECK(strstr(text, "# end: a save state (slot 2) was loaded") != NULL);
        {
            /* the first data line is the anchor's tick */
            const char *p = text;
            unsigned int first = 0;

            while (*p == '#') {
                p = strchr(p, '\n') + 1;
            }
            CHECK(sscanf(p, "%u", &first) == 1 && first == anchor);
        }
    }
    CHECK(ico_pad_script_load(path) == 0);
    for (t = (int)anchor; t < SESSION_TICKS; t++) {
        ico_pad_script_frame_at((unsigned int)t, &f);
        if (!same(&f, &session[t])) {
            fprintf(stderr, "anchor %u: tick %d differs\n", anchor, t);
            failures++;
            break;
        }
    }
    ico_pad_script_clear();
    if (recording) {
        int comments = 0;

        ico_input_record_close();
        /* the recording itself is as without an anchor: every change, the
           header, the load's comment and the end */
        CHECK(data_lines(rec, &comments) > 1000 && comments == 3);
    }
}

/* The second port into the anchor's file alone: present, gone, back, a
   value change; read back as the script's port 1 at every tick from the
   anchor on; the recording itself has no p1 line. */
static void test_anchor_port1(void)
{
    char path[1100], rec[1100], line[256];
    const IcoPadFrame rel = {0, 128, 128, 128, 128};
    const IcoPadFrame circle = {ICO_PAD_CIRCLE, 10, 20, 30, 40};
    IcoPadFrame f;
    FILE *fp;
    unsigned int t;
    int p1_in_recording = 0;

    path_in_dir(path, sizeof(path), "anchor-p1.txt");
    path_in_dir(rec, sizeof(rec), "anchor-p1-recording.txt");
    CHECK(ico_input_record_open(rec, NULL) == 0);
    for (t = 0; t < 200; t++) {
        const int present = t < 150 || t >= 170;

        if (t == 100) {
            CHECK(ico_input_record_anchor_begin(path, 100) == 0);
        }
        ico_input_record_sample(t, &rel);
        ico_input_record_sample_port1(t, present, NULL);
        if (present) {
            ico_input_record_sample_port1(t, 1, t >= 120 ? &circle : &rel);
        }
        ico_input_record_poll(t);
        ico_input_record_poll(t + 1);
    }
    ico_input_record_close();
    CHECK(ico_pad_script_load(path) == 0);
    CHECK(ico_pad_script_port1());
    for (t = 100; t < 200; t++) {
        const int present = t < 150 || t >= 170;
        const int on = ico_pad_script_port1_at(t, &f);

        if (on != present || (on && !same(&f, t >= 120 ? &circle : &rel))) {
            fprintf(stderr, "port 1 at tick %u differs\n", t);
            failures++;
            break;
        }
    }
    ico_pad_script_clear();
    fp = fopen(rec, "rb");
    CHECK(fp != NULL);
    if (fp != NULL) {
        while (fgets(line, sizeof(line), fp) != NULL) {
            p1_in_recording += strncmp(line, "p1 ", 3) == 0;
        }
        fclose(fp);
    }
    CHECK(p1_in_recording == 0);
}

static void test_anchor(void)
{
    int t;
    unsigned int same_tick = 0;

    make_session();
    /* a tick whose value is the one before's: its line is still written */
    for (t = 2000; t < SESSION_TICKS && same_tick == 0; t++) {
        if (same(&session[t], &session[t - 1])) {
            same_tick = (unsigned int)t;
        }
    }
    CHECK(same_tick != 0);
    anchor_case(1, same_tick);
    anchor_case(1, 3001);
    anchor_off_case(same_tick);
    {
        /* a newer anchor ends the one before */
        char a[1100], b[1100], rec[1100], text[512];
        const IcoPadFrame cross = {ICO_PAD_CROSS, 128, 128, 128, 128};
        FILE *fp;
        size_t n;

        path_in_dir(a, sizeof(a), "anchor-a.txt");
        path_in_dir(b, sizeof(b), "anchor-b.txt");
        path_in_dir(rec, sizeof(rec), "anchor-ab-recording.txt");
        CHECK(ico_input_record_open(rec, NULL) == 0);
        CHECK(ico_input_record_anchor_begin(a, 10) == 0);
        ico_input_record_sample(10, &cross);
        ico_input_record_poll(11);
        CHECK(ico_input_record_anchor_begin(b, 20) == 0);
        ico_input_record_poll(21);
        ico_input_record_close();
        fp = fopen(a, "rb");
        CHECK(fp != NULL);
        if (fp != NULL) {
            n = fread(text, 1, sizeof(text) - 1, fp);
            text[n] = '\0';
            fclose(fp);
            CHECK(strstr(text, "\n10 0040 128 128 128 128\n# end: a newer anchor was taken; 1 "
                               "lines, ticks 10 to 10\n") != NULL);
        }
        fp = fopen(b, "rb");
        CHECK(fp != NULL);
        if (fp != NULL) {
            n = fread(text, 1, sizeof(text) - 1, fp);
            text[n] = '\0';
            fclose(fp);
            /* no read at its tick: the held value is its line */
            CHECK(strstr(text, "\n20 0040 128 128 128 128\n# end: the program ended") != NULL);
        }
    }
}

int main(int argc, char **argv)
{
    snprintf(dir, sizeof(dir), "%s", argc > 1 ? argv[1] : ".");
    test_format();
    test_round_trip();
    test_rules();
    test_through_libpad();
    test_frame_lines();
    test_anchor();
    test_anchor_port1();
    printf("input_record_test: %s\n", failures ? "FAILED" : "ok");
    return failures ? 1 : 0;
}
