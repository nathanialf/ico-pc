/*
 * port/input/input_record.c
 *
 * The pad recording (input_record.h).
 */
#include "input_record.h"
#include <stdio.h>
#include <string.h>
#include "host_fs.h"

/* flush the file after this many polls (vsyncs) with something written */
#define FLUSH_POLLS 60

static FILE *s_file;

static IcoPadFrame s_last; /* the value the script holds after the lines written */

static int s_havePending;

static unsigned int s_pendingTick;

static IcoPadFrame s_pending;

static unsigned int s_lines, s_conflicts, s_dirtyPolls, s_lastTick;

static int s_dirty;

static int s_width; /* the frame width last noted, 0 before the first */

static int same(const IcoPadFrame *a, const IcoPadFrame *b)
{
    return a->buttons == b->buttons && a->lx == b->lx && a->ly == b->ly && a->rx == b->rx &&
           a->ry == b->ry;
}

/* The replay capsule's inputs (ico_input_record_anchor_begin): the same
   lines from the anchor's tick on, in a file of their own, written whether
   or not the recording itself is on. */
static FILE *s_anchor;
static unsigned int s_anchorTick, s_anchorLines, s_anchorLast, s_anchorPolls;
static unsigned long s_anchorBytes;
static int s_anchorFirst; /* the anchor tick's own line is still to write */
static int s_anchorFull, s_anchorDirty;
static int s_anchorOff;     /* the last anchor has no inputs: the recording was off */
static char s_header[2048]; /* the recording's header, for the anchor's file */

/* the second port (Yorda's controller or keys) into the anchor's file only,
   as "p1 <tick> <buttons> lx ly rx ry" or "p1 <tick> off" (pad_script.h):
   the value held, and the tick's own read waiting for the tick's end */
static int s_p1First; /* the anchor's first p1 line still to write */
static int s_p1On;
static IcoPadFrame s_p1Last;
static int s_p1Have;
static unsigned int s_p1Tick;
static int s_p1PendOn;
static IcoPadFrame s_p1Pend;

/* past this size the anchor's file takes no more lines (about 9 hours at
   the 8 to 15 KB a minute that players' recordings measure) */
#define ANCHOR_MAX_BYTES (8ul * 1024ul * 1024ul)

static void anchor_line(unsigned int tick, const IcoPadFrame *f)
{
    char line[64];
    const int n = ico_input_record_format(line, sizeof(line), tick, f);

    if (s_anchor == NULL || s_anchorFull || n <= 0) {
        return;
    }
    if (s_anchorBytes + (unsigned long)n > ANCHOR_MAX_BYTES) {
        s_anchorFull = 1;
        fprintf(s_anchor, "# full at %lu bytes: the inputs after tick %u are not here\n",
                s_anchorBytes, s_anchorLast);
        return;
    }
    fputs(line, s_anchor);
    s_anchorBytes += (unsigned long)n;
    s_anchorLines++;
    s_anchorLast = tick;
    s_anchorDirty = 1;
}

/* a committed read at tick of value f (changed: it differs from the value
   held before it): into the anchor's file from the anchor's tick on; the
   first line is the anchor tick's own, so the script holds the right value
   from the tick the state goes back to */
static void anchor_commit(unsigned int tick, const IcoPadFrame *f, int changed)
{
    if (s_anchor == NULL || tick < s_anchorTick) {
        return;
    }
    if (s_anchorFirst) {
        s_anchorFirst = 0;
        if (tick > s_anchorTick) {
            anchor_line(s_anchorTick, &s_last);
            if (changed) {
                anchor_line(tick, f);
            }
        } else {
            anchor_line(tick, f);
        }
        return;
    }
    if (changed) {
        anchor_line(tick, f);
    }
}

static void p1_line(unsigned int tick, int on, const IcoPadFrame *f)
{
    char line[80];
    int n;

    if (s_anchor == NULL || s_anchorFull) {
        return;
    }
    if (on) {
        n = snprintf(line, sizeof(line), "p1 %u %04x %u %u %u %u\n", tick, f->buttons & 0xFFFFu,
                     (unsigned)f->lx, (unsigned)f->ly, (unsigned)f->rx, (unsigned)f->ry);
    } else {
        n = snprintf(line, sizeof(line), "p1 %u off\n", tick);
    }
    if (n <= 0 || s_anchorBytes + (unsigned long)n > ANCHOR_MAX_BYTES) {
        return;
    }
    fputs(line, s_anchor);
    s_anchorBytes += (unsigned long)n;
    s_anchorDirty = 1;
}

static void p1_commit(void)
{
    if (!s_p1Have) {
        return;
    }
    s_p1Have = 0;
    if (s_anchor == NULL || s_p1Tick < s_anchorTick) {
        s_p1On = s_p1PendOn;
        s_p1Last = s_p1Pend;
        return;
    }
    if (s_p1First || s_p1PendOn != s_p1On || (s_p1PendOn && !same(&s_p1Pend, &s_p1Last))) {
        p1_line(s_p1Tick, s_p1PendOn, &s_p1Pend);
    }
    s_p1First = 0;
    s_p1On = s_p1PendOn;
    s_p1Last = s_p1Pend;
}

static void anchor_close(const char *why)
{
    if (s_anchor == NULL) {
        return;
    }
    if (s_anchorFirst) {
        s_anchorFirst = 0;
        anchor_line(s_anchorTick, &s_last);
    }
    fprintf(s_anchor, "# end: %s; %u lines, ticks %u to %u\n", why, s_anchorLines, s_anchorTick,
            s_anchorLast);
    fclose(s_anchor);
    s_anchor = NULL;
}

int ico_input_record_format(char *out, size_t size, unsigned int tick, const IcoPadFrame *f)
{
    return snprintf(out, size, "%u %04x %u %u %u %u\n", tick, f->buttons & 0xFFFFu, (unsigned)f->lx,
                    (unsigned)f->ly, (unsigned)f->rx, (unsigned)f->ry);
}

int ico_input_record_open(const char *path, const char *header)
{
    ico_input_record_close();
    s_file = ico_fopen(path, "wb");
    if (s_file == NULL) {
        fprintf(stderr, "input: cannot write the pad recording %s\n", path);
        return -1;
    }
    if (header != NULL) {
        fputs(header, s_file);
    }
    snprintf(s_header, sizeof(s_header), "%s", header != NULL ? header : "");
    fflush(s_file);
    memset(&s_last, 0, sizeof(s_last));
    s_last.lx = s_last.ly = s_last.rx = s_last.ry = ICO_PAD_STICK_CENTRE;
    s_havePending = 0;
    s_lines = s_conflicts = s_dirtyPolls = s_lastTick = 0;
    s_dirty = 0;
    s_width = 0;
    return 0;
}

int ico_input_record_active(void)
{
    return s_file != NULL;
}

static void commit(void)
{
    char line[64];
    int changed;

    if (!s_havePending) {
        return;
    }
    s_havePending = 0;
    changed = !same(&s_pending, &s_last);
    anchor_commit(s_pendingTick, &s_pending, changed);
    if (!changed) {
        return;
    }
    s_last = s_pending;
    if (s_file == NULL) {
        return;
    }
    ico_input_record_format(line, sizeof(line), s_pendingTick, &s_pending);
    fputs(line, s_file);
    s_lines++;
    s_dirty = 1;
}

void ico_input_record_sample(unsigned int tick, const IcoPadFrame *f)
{
    if (s_file == NULL && s_anchor == NULL) {
        return;
    }
    if (s_havePending && tick == s_pendingTick) {
        /* a second read in the same tick: the script holds one value a
           tick, so the last read's is kept and the case counted */
        if (!same(f, &s_pending)) {
            s_conflicts++;
            s_pending = *f;
        }
        return;
    }
    if (s_havePending && tick < s_pendingTick) {
        return; /* not after the tick already held: cannot be scripted */
    }
    commit();
    s_havePending = 1;
    s_pendingTick = tick;
    s_pending = *f;
    s_lastTick = tick;
}

void ico_input_record_poll(unsigned int current_tick)
{
    if (s_file == NULL && s_anchor == NULL) {
        return;
    }
    if (s_havePending && s_pendingTick < current_tick) {
        commit();
    }
    if (s_p1Have && s_p1Tick < current_tick) {
        p1_commit();
    }
    if (s_anchorDirty && ++s_anchorPolls >= FLUSH_POLLS) {
        fflush(s_anchor);
        s_anchorDirty = 0;
        s_anchorPolls = 0;
    }
    if (s_file == NULL) {
        return;
    }
    if (s_dirty && ++s_dirtyPolls >= FLUSH_POLLS) {
        fflush(s_file);
        s_dirty = 0;
        s_dirtyPolls = 0;
    }
}

void ico_input_record_flush(void)
{
    if (s_anchor != NULL) {
        fflush(s_anchor);
        s_anchorDirty = 0;
    }
    if (s_file != NULL) {
        fflush(s_file);
        s_dirty = 0;
        s_dirtyPolls = 0;
    }
}

void ico_input_record_close(void)
{
    commit();
    p1_commit();
    anchor_close("the program ended");
    if (s_file == NULL) {
        return;
    }
    fprintf(s_file, "# end at tick %u: %u lines, %u ticks read twice with different values\n",
            s_lastTick, s_lines, s_conflicts);
    fclose(s_file);
    s_file = NULL;
}

void ico_input_record_state_loaded(int slot, unsigned int tick)
{
    char why[96];

    commit();
    p1_commit();
    snprintf(why, sizeof(why), "a save state (slot %d) was loaded, back to Main tick %u", slot,
             tick);
    anchor_close(why);
    if (s_file == NULL) {
        return;
    }
    fprintf(s_file, "# state loaded slot %d (Main tick %u)\n", slot, tick);
    s_lastTick = tick;
    s_dirty = 1;
}

unsigned int ico_input_record_lines(void)
{
    return s_lines;
}

int ico_input_record_frame_lines(char *out, size_t size, int gs_width, float aspect)
{
    return snprintf(out, size, "# effective gs_width = %d\n# effective aspect = %.4f\n", gs_width,
                    (double)aspect);
}

int ico_input_record_frame_diff(const char *line, int gs_width, float aspect, char *msg,
                                size_t size)
{
    int w;
    char a[32], b[32];

    if (sscanf(line, "# effective gs_width = %d", &w) == 1) {
        if (w != gs_width) {
            snprintf(msg, size, "gs_width = %d; this run has %d", w, gs_width);
            return 1;
        }
    } else if (sscanf(line, "# effective aspect = %31s", a) == 1) {
        snprintf(b, sizeof(b), "%.4f", (double)aspect);
        if (strcmp(a, b) != 0) {
            snprintf(msg, size, "aspect = %s; this run has %s", a, b);
            return 1;
        }
    }
    return 0;
}

void ico_input_record_note_width(unsigned int tick, int gs_width)
{
    if (s_file == NULL) {
        return;
    }
    if (s_width != 0 && gs_width != s_width) {
        fprintf(s_file, "# tick %u gs_width %d\n", tick, gs_width);
        s_dirty = 1;
    }
    s_width = gs_width;
}

int ico_input_record_anchor_begin(const char *path, unsigned int tick)
{
    char tmp[64];

    /* the read held so far belongs before the anchor */
    if (s_havePending && s_pendingTick < tick) {
        commit();
    }
    if (s_p1Have && s_p1Tick < tick) {
        p1_commit();
    }
    anchor_close("a newer anchor was taken");
    s_anchorTick = tick;
    s_anchorLines = 0;
    s_anchorLast = tick;
    s_anchorBytes = 0;
    s_anchorFull = 0;
    s_anchorOff = s_file == NULL;
    if (s_anchorOff) {
        static int said;

        (void)ico_remove(path); /* an earlier run's inputs are not this anchor's */
        if (!said) {
            said = 1;
            fprintf(stderr, "input: the replay capsule has no inputs: the pad recording is off "
                            "([dev] input_record, off in the headless build, or its file could "
                            "not be opened)\n");
        }
        return -1;
    }
    s_anchor = ico_fopen(path, "wb");
    if (s_anchor == NULL) {
        fprintf(stderr, "input: cannot write the replay capsule's inputs %s\n", path);
        return -1;
    }
    fputs(s_header, s_anchor);
    ico_input_record_format(tmp, sizeof(tmp), tick, &s_last);
    tmp[strcspn(tmp, "\n")] = '\0';
    fprintf(s_anchor,
            "# the replay capsule's inputs from the anchor at Main tick %u on (the pad held "
            "\"%s\" before it); docs/port/REPLAY_CAPSULE.md\n",
            tick, tmp);
    s_anchorFirst = 1;
    s_p1First = 1;
    s_anchorDirty = 1;
    s_anchorPolls = 0;
    return 0;
}

void ico_input_record_anchor_status(IcoInputAnchorStatus *out)
{
    out->open = s_anchor != NULL;
    out->first = s_anchorTick;
    out->last = s_anchorLast;
    out->lines = s_anchorLines;
    out->bytes = s_anchorBytes;
    out->full = s_anchorFull;
    out->off = s_anchorOff;
}

const char *ico_input_record_header(void)
{
    return s_header;
}

void ico_input_record_sample_port1(unsigned int tick, int present, const IcoPadFrame *f)
{
    if (s_anchor == NULL) {
        return;
    }
    if (s_p1Have && tick != s_p1Tick) {
        if (tick < s_p1Tick) {
            return; /* not after the tick already held */
        }
        p1_commit();
    }
    if (!s_p1Have) {
        s_p1Have = 1;
        s_p1Tick = tick;
        s_p1PendOn = s_p1On;
        s_p1Pend = s_p1Last;
    }
    if (!present) {
        s_p1PendOn = 0;
    } else {
        s_p1PendOn = 1;
        if (f != NULL) {
            s_p1Pend = *f;
        }
    }
}
