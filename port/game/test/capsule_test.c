/*
 * port/game/test/capsule_test.c
 *
 * The replay capsule's decisions and manifest (port/game/capsule.h) on the
 * CPU: the run's first room, a stage change and a card save each give one
 * anchor once the load conditions hold and the writer is free, never one at
 * or before the title, never one on a poll the conditions refuse; a stage
 * change within the minute after an anchor is skipped and counted, a card
 * save is not; a save outranks a pending stage change; a trigger whose
 * conditions never hold is dropped after its wait; save states off forget
 * a trigger; the manifest names the identity, the anchor, every simulation
 * key and the replay's steps with the load tick before the anchor's; the
 * 10 s line's clause; the platform rule (no anchor state on the phones).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "capsule.h"

static int failures;

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                           \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

#define TITLE 1
#define SAVED 41
#define PLAY 50

static IcoCapsuleSched s;
static IcoCapsuleSeen in;

/* one poll; the trigger the caller takes (and marks taken) */
static IcoCapsuleWhy poll_once(IcoCapsuleWhy *dropped)
{
    IcoCapsuleWhy d;
    const IcoCapsuleWhy w = ico_capsule_step(&s, &in, &d);

    if (dropped != NULL) {
        *dropped = d;
    }
    if (w != ICO_CAPSULE_NONE) {
        ico_capsule_taken(&s, in.now_ms);
    }
    in.now_ms += 1000.0 / 60.0;
    return w;
}

static void fresh(int stage)
{
    ico_capsule_sched_reset(&s);
    memset(&in, 0, sizeof in);
    in.on = 1;
    in.stage = stage;
    in.stage_title = TITLE;
    in.layout = PLAY;
    in.layout_saved = SAVED;
    in.conds_ok = 1;
    in.writer_free = 1;
    in.now_ms = 1000.0;
}

static void test_stage_changes(void)
{
    int i, n = 0;

    /* the title: nothing, ever */
    fresh(TITLE);
    for (i = 0; i < 100; i++) {
        n += poll_once(NULL) != ICO_CAPSULE_NONE;
    }
    CHECK(n == 0);
    /* the first room: one anchor after the room has loaded */
    in.stage = 22;
    in.conds_ok = 0; /* the stage switch, the drive busy */
    for (i = 0; i < 100; i++) {
        CHECK(poll_once(NULL) == ICO_CAPSULE_NONE);
    }
    in.conds_ok = 1;
    CHECK(poll_once(NULL) == ICO_CAPSULE_STAGE);
    CHECK(poll_once(NULL) == ICO_CAPSULE_NONE); /* once */
    CHECK(s.taken == 1);
    /* the writer busy: waits */
    in.now_ms += 70000.0;
    in.stage = 23;
    in.writer_free = 0;
    CHECK(poll_once(NULL) == ICO_CAPSULE_NONE);
    in.writer_free = 1;
    CHECK(poll_once(NULL) == ICO_CAPSULE_STAGE);
    /* within the minute: skipped, counted */
    in.stage = 24;
    CHECK(poll_once(NULL) == ICO_CAPSULE_NONE);
    CHECK(s.skipped_gap == 1);
    for (i = 0; i < 10; i++) {
        CHECK(poll_once(NULL) == ICO_CAPSULE_NONE);
    }
    /* a minute on: the next change anchors */
    in.now_ms += 60000.0;
    in.stage = 25;
    CHECK(poll_once(NULL) == ICO_CAPSULE_STAGE);
    CHECK(s.taken == 3);
    /* back to the title: none */
    in.now_ms += 60000.0;
    in.stage = TITLE;
    CHECK(poll_once(NULL) == ICO_CAPSULE_NONE);
}

static void test_saves(void)
{
    IcoCapsuleWhy d;
    int i;

    fresh(30);
    CHECK(poll_once(NULL) == ICO_CAPSULE_NONE); /* the first poll notes the room */
    CHECK(poll_once(NULL) == ICO_CAPSULE_STAGE);
    /* a card save at once after it: not skipped for the gap */
    in.layout = SAVED;
    CHECK(poll_once(NULL) == ICO_CAPSULE_SAVE);
    CHECK(poll_once(NULL) == ICO_CAPSULE_NONE); /* the layout stays: once */
    in.layout = PLAY;
    CHECK(poll_once(NULL) == ICO_CAPSULE_NONE);
    /* a save while a stage change waits: the save's anchor */
    in.now_ms += 70000.0;
    in.conds_ok = 0;
    in.stage = 31;
    CHECK(poll_once(NULL) == ICO_CAPSULE_NONE);
    in.layout = SAVED;
    CHECK(poll_once(NULL) == ICO_CAPSULE_NONE);
    in.conds_ok = 1;
    CHECK(poll_once(NULL) == ICO_CAPSULE_SAVE);
    CHECK(poll_once(NULL) == ICO_CAPSULE_NONE);
    /* never held: dropped after its wait */
    in.layout = PLAY;
    in.now_ms += 70000.0;
    in.conds_ok = 0;
    in.stage = 32;
    d = ICO_CAPSULE_NONE;
    for (i = 0; i < ICO_CAPSULE_WAIT_POLLS && d == ICO_CAPSULE_NONE; i++) {
        CHECK(poll_once(&d) == ICO_CAPSULE_NONE);
    }
    CHECK(d == ICO_CAPSULE_STAGE && i == ICO_CAPSULE_WAIT_POLLS && s.dropped == 1);
    in.conds_ok = 1;
    CHECK(poll_once(NULL) == ICO_CAPSULE_NONE); /* gone */
    /* save states off: a trigger is forgotten */
    in.now_ms += 70000.0;
    in.stage = 33;
    in.on = 0;
    CHECK(poll_once(NULL) == ICO_CAPSULE_NONE);
    in.on = 1;
    CHECK(poll_once(NULL) == ICO_CAPSULE_NONE);
}

static void test_manifest(void)
{
    char text[4096];
    IcoCapsuleManifest m;
    int n;

    memset(&m, 0, sizeof m);
    m.commit = "v0.12.0-test";
    m.build_id = "0123456789abcdef";
    m.platform = "linux-x64";
    m.slug = "ntsc";
    m.disc_id = "SCUS-97113";
    m.stage = 22;
    m.tick = 9000;
    m.vsync = 18000;
    m.why = ICO_CAPSULE_STAGE;
    m.saved_at = 1795000000;
    m.copy_ms = 22.1;
    m.syms_ms = 5.0;
    m.keys = "video.video_mode=60hz\ngameplay.stick_fix=false\n";
    m.inputs_header = "# a header\n";
    n = ico_capsule_manifest_text(text, sizeof text, &m);
    CHECK(n > 0 && (size_t)n < sizeof text);
    CHECK(strstr(text, "version v0.12.0-test\nbuild 0123456789abcdef\nplatform linux-x64\n"
                       "disc ntsc SCUS-97113\n") != NULL);
    CHECK(strstr(text, "anchor: stage 22, Main tick 9000, vsync 18000, taken at a stage change") !=
          NULL);
    /* taken: the copy's time; the symbols record waits for the write */
    CHECK(strstr(text, "anchor cost: copy 22.1 ms on the host loop's thread (into new buffers); "
                       "the symbols record is built when a report writes the state\n") != NULL);
    CHECK(strstr(text, "symbols 5.0") == NULL);
    /* written: both, the copy into the held buffers */
    m.copy_reused = 1;
    m.syms_built = 1;
    ico_capsule_manifest_text(text, sizeof text, &m);
    CHECK(strstr(text, "anchor cost: copy 22.1 ms on the host loop's thread (into the held "
                       "buffers); symbols 5.0 ms on the host loop's thread when the state was "
                       "written\n") != NULL);
    CHECK(strstr(text, "  video.video_mode=60hz\n  gameplay.stick_fix=false\n") != NULL);
    CHECK(strstr(text, "# a header\n") != NULL);
    CHECK(strstr(text, "start_stage=22, state_load_at=200:4, pad_script=") != NULL);
    CHECK(strstr(text, "fixed_clock=1") != NULL);
    CHECK(strstr(text, "states/ntsc/slot4.ics") != NULL);
    CHECK(ico_capsule_load_tick(9000) == 200 && ico_capsule_load_tick(200) == 0);
    m.tick = 150;
    ico_capsule_manifest_text(text, sizeof text, &m);
    CHECK(strstr(text, "load slot 4 by hand") != NULL);
    /* cut, never overrun */
    n = ico_capsule_manifest_text(text, 40, &m);
    CHECK(n > 40 && strlen(text) == 39);
}

/* The 10 s line's clause: none without an anchor, then the block's count,
   time, longest and its stage and the bytes held, then none again. */
static void test_cost_line(void)
{
    char line[256];

    strcpy(line, "untouched");
    CHECK(ico_capsule_cost_line(line, sizeof line) == 0 && strcmp(line, "untouched") == 0);
    ico_capsule_cost_note(22.5, 54525952ull, 22);
    ico_capsule_cost_note(263.9, 54525952ull, 30);
    ico_capsule_cost_note(30.0, 54525952ull, 31);
    CHECK(ico_capsule_cost_line(line, sizeof line) > 0);
    CHECK(strcmp(line, "capsule: 3 anchors in the block, 316.4 ms on the host loop's thread (the "
                       "longest 263.9 ms at stage 30), 52.0 MB held in memory") == 0);
    CHECK(ico_capsule_cost_line(line, sizeof line) == 0);
    ico_capsule_cost_note(1.0, 1048576ull, 5);
    CHECK(ico_capsule_cost_line(line, sizeof line) > 0 &&
          strstr(line, "capsule: 1 anchor in the block, 1.0 ms") == line);
}

/* The held buffers: the next anchor's copy goes into the last one's
   buffer while it is large enough (the same pointer, its capacity kept),
   a larger section gets a new one, and the first has none. */
static void test_buf(void)
{
    void *p = NULL;
    void *first;
    uint64_t cap = 0;

    first = ico_capsule_buf(&p, &cap, 4096);
    CHECK(first != NULL && first == p && cap == 4096);
    memset(p, 0x5A, 4096);
    CHECK(ico_capsule_buf(&p, &cap, 4096) == first && cap == 4096);
    CHECK(((unsigned char *)p)[4095] == 0x5A); /* kept, not freed and made again */
    CHECK(ico_capsule_buf(&p, &cap, 100) == first && cap == 4096);
    CHECK(ico_capsule_buf(&p, &cap, 8192) != NULL && cap == 8192);
    memset(p, 1, 8192); /* a new buffer that holds the larger size (ASan checks it) */
    CHECK(ico_capsule_buf(&p, &cap, 0) != NULL && cap == 8192);
    free(p);
    p = NULL;
    cap = 0;
    CHECK(ico_capsule_buf(&p, &cap, 0) != NULL && cap == 0);
    free(p);
}

/* AddressSanitizer ends the program at a size malloc refuses */
#if defined(__SANITIZE_ADDRESS__)
#define TEST_ASAN 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define TEST_ASAN 1
#endif
#endif

/* The buffers made at the start: the first copy finds them, a section with
   no size is left alone, and one that memory runs out for stays empty with
   the sections after it still made. */
static void test_reserve(void)
{
    static const unsigned char from[4096] = {1, 2, 3};
    const void *src[3] = {from, NULL, NULL};
    const size_t n[3] = {sizeof from, 8192, 0};
    void *p[3] = {NULL, NULL, NULL};
    uint64_t cap[3] = {0, 0, 0};
    void *first;
    int i;

    CHECK(ico_capsule_reserve(p, cap, src, n, 3) == 4096 + 8192);
    CHECK(p[0] != NULL && memcmp(p[0], from, sizeof from) == 0);
    CHECK(p[1] != NULL && ((unsigned char *)p[1])[8191] == 0);
    CHECK(p[2] == NULL && cap[2] == 0);
    first = p[0];
    CHECK(ico_capsule_buf(&p[0], &cap[0], 4096) == first); /* the first copy: no new buffer */
    for (i = 0; i < 3; i++) {
        free(p[i]);
        p[i] = NULL;
        cap[i] = 0;
    }
#ifndef TEST_ASAN
    {
        const size_t huge[3] = {SIZE_MAX / 2, 8192, 0};

        CHECK(ico_capsule_reserve(p, cap, src, huge, 3) == 8192);
        CHECK(p[0] == NULL && cap[0] == 0 && p[1] != NULL && cap[1] == 8192);
        free(p[1]);
    }
#endif
}

/* The anchor a report describes: a newer anchor's copy running (or
   failed) leaves the anchor before described, its set, cause, stage and
   tick with its own state words; only a finished copy moves the report
   to the new set; a new anchor always goes into the set not described. */
static void test_slot(void)
{
    IcoCapsuleSlot s;

    memset(&s, 0, sizeof s);
    CHECK(ico_capsule_slot_next_set(&s) == 0);
    ico_capsule_slot_taken(&s, ICO_CAPSULE_STAGE, 22, 900, 1);
    CHECK(s.n == 1 && s.set == 0 && s.stage == 22 && s.tick == 900 && s.held);
    CHECK(strstr(ico_capsule_slot_state_words(&s, 1), "keeps it in memory") != NULL);
    CHECK(ico_capsule_slot_next_set(&s) == 1);
    /* the next copy runs: still anchor 1, set a, its own stage and tick */
    ico_capsule_slot_replacing(&s);
    CHECK(s.set == 0 && s.stage == 22 && s.tick == 900 && s.why == ICO_CAPSULE_STAGE && !s.held);
    CHECK(strstr(ico_capsule_slot_state_words(&s, 1), "a newer anchor's copy was going into its "
                                                      "memory") != NULL);
    ico_capsule_slot_taken(&s, ICO_CAPSULE_SAVE, 23, 1900, 1);
    CHECK(s.n == 2 && s.set == 1 && s.stage == 23 && s.tick == 1900 && s.why == ICO_CAPSULE_SAVE);
    /* a copy that fails: anchor 2 still described, its state gone */
    ico_capsule_slot_replacing(&s);
    ico_capsule_slot_copy_failed(&s);
    CHECK(s.set == 1 && s.stage == 23 && !s.held && !s.replacing);
    CHECK(strstr(ico_capsule_slot_state_words(&s, 1), "which failed") != NULL);
    CHECK(ico_capsule_slot_next_set(&s) == 0); /* the set not described */
    ico_capsule_slot_taken(&s, ICO_CAPSULE_STAGE, 30, 3000, 1);
    CHECK(s.set == 0 && s.held);
    ico_capsule_slot_released(&s);
    CHECK(strstr(ico_capsule_slot_state_words(&s, 1), "low on memory") != NULL);
    s.written = 1;
    CHECK(strstr(ico_capsule_slot_state_words(&s, 1), "written to disk") != NULL);
    CHECK(strstr(ico_capsule_slot_state_words(&s, 0), "none on this platform") != NULL);
    /* a phone: taken with no state */
    ico_capsule_slot_taken(&s, ICO_CAPSULE_STAGE, 31, 3100, 0);
    CHECK(s.set == 1 && !s.held && !s.written);
}

/* A report's reads of the slot are told when they may mix two anchors
   (REVIEW-last L3): reads with no switch are one anchor's; reads made while
   a switch is under way (the writer stopped there, say by a crash) are not;
   reads a whole switch happened during are not; the next reads are. */
static void test_slot_read(void)
{
    IcoCapsuleSlot s;
    unsigned g;

    memset(&s, 0, sizeof s);
    g = ico_capsule_slot_read_begin(&s);
    CHECK(ico_capsule_slot_read_end(&s, g) == 1);
    ico_capsule_slot_change_begin(&s);
    g = ico_capsule_slot_read_begin(&s);
    CHECK(ico_capsule_slot_read_end(&s, g) == 0); /* under way */
    ico_capsule_slot_taken(&s, ICO_CAPSULE_STAGE, 22, 900, 1);
    ico_capsule_slot_change_end(&s);
    g = ico_capsule_slot_read_begin(&s);
    CHECK(ico_capsule_slot_read_end(&s, g) == 1);
    ico_capsule_slot_change_begin(&s);
    ico_capsule_slot_taken(&s, ICO_CAPSULE_SAVE, 23, 1900, 1);
    ico_capsule_slot_change_end(&s);
    CHECK(ico_capsule_slot_read_end(&s, g) == 0); /* a whole switch between */
    g = ico_capsule_slot_read_begin(&s);
    CHECK(ico_capsule_slot_read_end(&s, g) == 1 && s.n == 2 && s.set == 1 && s.tick == 1900);
}

/* The platform rule: the desktops keep an anchor state, the phones none
   (no copy, no memory); a stateless manifest says so and has no cost and no
   replay steps. */
static void test_platform(void)
{
    static const char *const kKeep[] = {"windows-x64", "linux-x64", "linux-arm64", "macos-arm64",
                                        "macos-x64"};
    static const char *const kNone[] = {"android-arm64", "android-x64", "ios-arm64"};
    char text[4096];
    IcoCapsuleManifest m;
    size_t i;

    for (i = 0; i < sizeof kKeep / sizeof kKeep[0]; i++) {
        CHECK(ico_capsule_keeps_state(kKeep[i]) == 1);
    }
    for (i = 0; i < sizeof kNone / sizeof kNone[0]; i++) {
        CHECK(ico_capsule_keeps_state(kNone[i]) == 0);
    }
    CHECK(ico_capsule_keeps_state(NULL) == 0);
    memset(&m, 0, sizeof m);
    m.commit = "c";
    m.build_id = "b";
    m.platform = "android-arm64";
    m.slug = "pal";
    m.disc_id = "SCES-50760";
    m.stage = 22;
    m.tick = 9000;
    m.why = ICO_CAPSULE_STAGE;
    m.keys = "video.video_mode=60hz\n";
    m.no_state = 1;
    ico_capsule_manifest_text(text, sizeof text, &m);
    CHECK(strstr(text, "no state on this platform: its copy would pause the game") != NULL);
    CHECK(strstr(text, "anchor cost") == NULL && strstr(text, "state_load_at") == NULL);
    CHECK(strstr(text, "  video.video_mode=60hz\n") != NULL);
    /* the pad recording off: no inputs, so no replay steps on any platform */
    m.no_inputs = 1;
    ico_capsule_manifest_text(text, sizeof text, &m);
    CHECK(strstr(text, "no inputs: the pad recording is off ([dev] input_record = 0") != NULL);
    m.no_state = 0;
    m.platform = "linux-x64";
    ico_capsule_manifest_text(text, sizeof text, &m);
    CHECK(strstr(text, "no inputs: the pad recording is off") != NULL &&
          strstr(text, "state_load_at") == NULL && strstr(text, "anchor cost") != NULL);
}

int main(void)
{
    test_stage_changes();
    test_saves();
    test_manifest();
    test_cost_line();
    test_buf();
    test_reserve();
    test_slot();
    test_slot_read();
    test_platform();
    if (failures != 0) {
        fprintf(stderr, "capsule_test: %d failure(s)\n", failures);
        return 1;
    }
    printf("capsule_test: ok\n");
    return 0;
}
