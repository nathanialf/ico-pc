/* rd_overlap_test.c: the gap in numbers (rd_overlap.h), its pure rule over
 * a faked GPU whose submission n ends at a set time:
 *   - two pictures in flight: the second recorded and handed over while the
 *     first runs, its mesh range and texture written over the first's
 *     reads (one sample each, the reader's end seen by a blocked wait), a
 *     third recorded while the second is still queued, the VU record of
 *     another frame slot not over anything, the line word for word;
 *   - the VU record of the same frame slot written while that slot's last
 *     picture still runs (three in flight): over it;
 *   - a backend that cannot read an end: "not known";
 *   - the samples' shortest and median, and a picture pushed out before
 *     its reader was seen to end (over counted, no sample, its end not
 *     seen);
 *   - the newest picture's figures (rd_overlap_newest).
 * CPU only. */
#include <stdio.h>
#include <string.h>

#include "rd_overlap.h"

static int fails;
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                                    \
            fails++;                                                                               \
        }                                                                                          \
    } while (0)

/* the faked GPU: submission n ends at s_end[n] (0: never), read at s_now */
static double s_end[64];
static double s_now;
static int s_unknown; /* every read fails (the fence ring, OpenGL) */
static unsigned s_reads;

static int readEnd(uint64_t value, void *user)
{
    (void)user;
    s_reads++;
    if (s_unknown) {
        return -1;
    }
    return value < 64 && s_end[value] > 0.0 && s_end[value] <= s_now ? 1 : 0;
}

static void at(double t)
{
    s_now = t;
}

static RdOverlapNote note(uint8_t before, uint8_t slot, uint8_t arena, uint8_t record)
{
    RdOverlapNote n;
    memset(&n, 0, sizeof(n));
    n.recordMs = s_now;
    n.beforeAtRecord = before;
    n.slot = slot;
    n.arenaReads = arena;
    n.record = record;
    n.writes[RD_OV_REC] = record;
    return n;
}

static void handAt(RdOverlap *o, RdOverlapNote *n, double t, uint64_t value, double end)
{
    at(t);
    rd_overlap_hand(o, n, t, readEnd, NULL);
    rd_overlap_kept(o, value);
    s_end[value] = end;
}

static void textIs(const RdOverlapBlock *b, const char *want, int line)
{
    char got[2048];
    (void)rd_overlap_text(b, got, sizeof(got));
    if (strcmp(got, want) != 0) {
        printf("FAIL line %d:\n got  %s\n want %s\n", line, got, want);
        fails++;
    }
}

static void reset(RdOverlap *o)
{
    rd_overlap_reset(o);
    memset(s_end, 0, sizeof(s_end));
    s_unknown = 0;
    s_reads = 0;
    s_now = 0.0;
}

/* a backend that numbers no submission (OpenGL, Direct3D: rhi_last_submitted
   0): nothing is known of the picture before, and the line says so rather
   than "unfinished" at every picture */
static void noNumbers(void)
{
    static RdOverlap o;
    reset(&o);
    for (int k = 0; k < 6; k++) {
        const double t = 10.0 * k + 1.0;
        at(t);
        const uint8_t b = rd_overlap_before(&o, t, false, readEnd, NULL);
        CHECK(b == (k == 0 ? RD_OV_BEFORE_NONE : RD_OV_BEFORE_UNKNOWN));
        RdOverlapNote n = note(b, (uint8_t)(k & 1), 1, 0);
        n.writes[RD_OV_MESH] = 1;
        n.bytes[RD_OV_MESH] = 1024;
        handAt(&o, &n, t + 5.0, 0, 0.0);
        CHECK(rd_overlap_newest(&o)->reader[RD_OV_MESH] == 0);
    }
    CHECK(s_reads == 0u); /* no number: no read */
    CHECK(o.b.subRunning == 0u && o.b.recRunning == 0u && o.b.subUnknown == 4u);
    /* the newest is counted at the next one's hand-over */
    textIs(&o.b,
           "the gap in numbers: not known (5 pictures; the backend cannot read a submission's end "
           "without waiting for it)",
           __LINE__);
}

/* two pictures in flight (the PowerVR phone's queue) */
static void twoInFlight(void)
{
    static RdOverlap o;
    reset(&o);
    at(1.0);
    CHECK(rd_overlap_before(&o, 1.0, false, readEnd, NULL) == RD_OV_BEFORE_NONE);
    RdOverlapNote n1 = note(RD_OV_BEFORE_NONE, 0, 1, 1);
    handAt(&o, &n1, 10.0, 1, 30.0);
    /* picture 2's record begins with picture 1 on the GPU */
    at(12.0);
    const uint8_t b2 = rd_overlap_before(&o, 12.0, false, readEnd, NULL);
    CHECK(b2 == RD_OV_BEFORE_RUNNING);
    RdOverlapNote n2 = note(b2, 1, 1, 1);
    n2.writes[RD_OV_MESH] = 2;
    n2.bytes[RD_OV_MESH] = 2048;
    n2.writes[RD_OV_TEX] = 1;
    n2.bytes[RD_OV_TEX] = 4096;
    /* both mesh writes in place over a range picture 1 drew (the tests'
       ICO_RD_ARENA_IN_PLACE=1): picture 1 runs, so over an unfinished reader */
    n2.inPlace = 2;
    n2.inPlaceBytes = 2048;
    handAt(&o, &n2, 20.0, 2, 50.0);
    const RdOverlapPic *p2 = rd_overlap_newest(&o);
    CHECK(p2 != NULL && p2->beforeAtSubmit == RD_OV_BEFORE_RUNNING);
    CHECK(p2 != NULL && p2->reader[RD_OV_MESH] != 0 && p2->reader[RD_OV_TEX] != 0);
    CHECK(p2 != NULL && p2->reader[RD_OV_REC] == 0); /* picture 1 is frame slot 0's */
    /* the frame slot's wait for picture 1 blocks until its end */
    at(31.0);
    rd_overlap_observe(&o, 31.0, true, readEnd, NULL);
    /* picture 3 recorded while picture 2 is still queued, handed over while
       picture 2 runs; its record is frame slot 0's, whose last picture (1)
       has ended */
    at(32.0);
    const uint8_t b3 = rd_overlap_before(&o, 32.0, true, readEnd, NULL);
    CHECK(b3 == RD_OV_BEFORE_QUEUED);
    RdOverlapNote n3 = note(b3, 0, 0, 1);
    handAt(&o, &n3, 40.0, 3, 60.0);
    CHECK(rd_overlap_newest(&o)->reader[RD_OV_REC] == 0);
    /* picture 2's end found by a read */
    at(55.0);
    rd_overlap_observe(&o, 55.0, false, readEnd, NULL);
    /* picture 4: its mesh range's reader (picture 2, the newest with VU
       draws) has ended; picture 3 is found done by the hand-over's read */
    RdOverlapNote n4 = note(RD_OV_BEFORE_DONE, 1, 1, 0);
    n4.writes[RD_OV_MESH] = 1;
    n4.bytes[RD_OV_MESH] = 1024;
    n4.inPlace = 1; /* in place, its reader ended (not over; not yet in the block) */
    n4.inPlaceBytes = 1024;
    handAt(&o, &n4, 70.0, 4, 80.0);
    const RdOverlapPic *p4 = rd_overlap_newest(&o);
    CHECK(p4 != NULL && p4->beforeAtSubmit == RD_OV_BEFORE_DONE && p4->reader[RD_OV_MESH] == 0);
    const RdOverlapBlock *b = &o.b;
    CHECK(b->pictures == 3);
    CHECK(b->gapN == 2 && b->gapWait == 2);
    double lo = 0.0, med = 0.0;
    CHECK(rd_overlap_gap_stats(b, &lo, &med) && lo == 11.0 && med == 11.0);
    textIs(b,
           "the gap in numbers (3 pictures; the CPU's monotonic clock: each picture's first "
           "submit call against the end of the picture before as the CPU saw it, by the frame "
           "slot's wait that blocked until it in 1, by the first counter read that found it done "
           "in 2 (a bound: at most that read late), not seen in 0): recorded while the picture "
           "before was unfinished 2 (of them 1 not yet handed to the GPU), submitted while it "
           "was unfinished 2; written while an earlier picture that reads the same buffer was "
           "unfinished: mesh ranges again 1 of 1 pictures (2 of 2 KB), textures in place 1 of 1 "
           "(4 of 4 KB), the VU record 0 of 3; from such a write's submission to that picture's "
           "end: shortest 11.00 ms, median 11.00 ms (2 writes, 2 of them against an end seen by "
           "a blocked wait); mesh ranges written again in place while an earlier picture that "
           "may read them through the vertex stage was unfinished 1 of 1 pictures (2 of 2 KB)",
           __LINE__);
    rd_overlap_block_reset(&o);
    char empty[64] = "x";
    CHECK(rd_overlap_text(&o.b, empty, sizeof(empty)) == 0 && empty[0] == '\0');
}

/* three in flight: picture 3's VU record is frame slot 0's while picture 1,
   that slot's last, still runs */
static void recordSameSlot(void)
{
    static RdOverlap o;
    reset(&o);
    RdOverlapNote n1 = note(RD_OV_BEFORE_NONE, 0, 1, 1);
    handAt(&o, &n1, 10.0, 1, 100.0);
    RdOverlapNote n2 = note(RD_OV_BEFORE_RUNNING, 1, 1, 1);
    handAt(&o, &n2, 20.0, 2, 110.0);
    RdOverlapNote n3 = note(RD_OV_BEFORE_RUNNING, 0, 1, 1);
    handAt(&o, &n3, 30.0, 3, 120.0);
    const RdOverlapPic *p3 = rd_overlap_newest(&o);
    CHECK(p3 != NULL && p3->reader[RD_OV_REC] != 0);
    at(101.0);
    rd_overlap_observe(&o, 101.0, true, readEnd, NULL);
    at(121.0);
    rd_overlap_observe(&o, 121.0, false, readEnd, NULL);
    CHECK(o.b.pictures == 3 && o.b.over[RD_OV_REC] == 1 && o.b.pics[RD_OV_REC] == 3);
    /* the sample: picture 3's submit (30) to picture 1's end (101) */
    CHECK(o.b.gapN == 1 && o.b.gap[0] == 71.0f && o.b.gapHow[0] == RD_OV_END_WAIT);
}

/* the backend cannot read an end */
static void notKnown(void)
{
    static RdOverlap o;
    reset(&o);
    s_unknown = 1;
    RdOverlapNote n1 = note(RD_OV_BEFORE_NONE, 0, 1, 0);
    handAt(&o, &n1, 10.0, 1, 20.0);
    RdOverlapNote n2 = note(RD_OV_BEFORE_UNKNOWN, 1, 1, 0);
    n2.writes[RD_OV_MESH] = 1;
    handAt(&o, &n2, 20.0, 2, 30.0);
    RdOverlapNote n3 = note(RD_OV_BEFORE_UNKNOWN, 0, 1, 0);
    handAt(&o, &n3, 30.0, 3, 40.0);
    CHECK(s_reads > 0);
    CHECK(rd_overlap_newest(&o)->beforeAtSubmit == RD_OV_BEFORE_UNKNOWN);
    textIs(&o.b,
           "the gap in numbers: not known (2 pictures; the backend cannot read a submission's "
           "end without waiting for it)",
           __LINE__);
}

/* five writes with gaps 1, 2, 3, 4, 5 ms; then a picture whose reader
   never ends, pushed out of the RD_OV_OPEN followed */
static void samplesAndPushOut(void)
{
    static RdOverlap o;
    reset(&o);
    double t = 10.0;
    uint64_t v = 1;
    RdOverlapNote first = note(RD_OV_BEFORE_NONE, 0, 1, 0);
    handAt(&o, &first, t, v, t + 1.0);
    for (int i = 1; i <= 5; i++) {
        /* picture v + 1 handed over at t + 0.5, while v runs to t + 0.5 + i */
        RdOverlapNote n = note(RD_OV_BEFORE_RUNNING, (uint8_t)(v % 2u), 1, 0);
        n.writes[RD_OV_MESH] = 1;
        n.bytes[RD_OV_MESH] = 1024;
        s_end[v] = t + 0.5 + i;
        handAt(&o, &n, t + 0.5, v + 1, 0.0);
        at(t + 0.5 + i);
        rd_overlap_observe(&o, t + 0.5 + i, false, readEnd, NULL);
        t = t + 0.5 + i;
        v++;
    }
    /* the last picture (v) runs on; RD_OV_OPEN more are handed over with no
       end read, pushing it out */
    s_end[v] = 0.0;
    for (int i = 0; i < RD_OV_OPEN; i++) {
        RdOverlapNote n = note(RD_OV_BEFORE_RUNNING, 0, 1, 0);
        n.writes[RD_OV_MESH] = 1;
        handAt(&o, &n, t + 1.0 + i, v + 1, 0.0);
        v++;
    }
    /* a read after them: the first of the eight, whose reader (the sixth
       picture) is no longer followed, is counted over it with no sample */
    at(t + 20.0);
    rd_overlap_observe(&o, t + 20.0, false, readEnd, NULL);
    double lo = 0.0, med = 0.0;
    CHECK(rd_overlap_gap_stats(&o.b, &lo, &med));
    CHECK(lo == 1.0 && med == 3.0);
    CHECK(o.b.gapAll == 5 && o.b.gapWait == 0);
    /* the five and the first of the eight over a running reader; the sixth
       picture pushed out with its end not seen */
    CHECK(o.b.over[RD_OV_MESH] >= 6);
    CHECK(o.b.endsUnseen >= 1);
}

int main(void)
{
    noNumbers();
    twoInFlight();
    recordSameSlot();
    notKnown();
    samplesAndPushOut();
    if (fails) {
        printf("rd_overlap_test: %d failures\n", fails);
        return 1;
    }
    printf("rd_overlap_test: ok\n");
    return 0;
}
