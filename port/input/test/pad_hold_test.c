/*
 * port/input/test/pad_hold_test.c
 *
 * A controller's press that came and went between two reads of the pad
 * (pad_hold.h), over made-up pumps as the window runs them: SDL's events to
 * the hold and to the presses' count, the polled state sampled, the binding
 * step, then the game's read (scePadRead):
 *   - ten quick taps, each between two reads: ten presses read, none lost in
 *     the presses' line; every button, a button bound to the d-pad;
 *   - a held button one press, no read later than polled and let go as polled;
 *   - press, release, press between two reads: a press, a release, a press;
 *     a double tap whole; a pump with no read keeps what waits; mashing
 *     faster than the reads ends with the buttons, the rest counted lost;
 *   - a trigger's tap at half, and through its stages: the full pull one
 *     press, a half pull no full one; its value the latest;
 *   - a stick flick for a direction bound to a button, the stick itself the
 *     latest; the menus' word and a shortcut as the buttons;
 *   - in time: a tap no read took in 0.5 s, mashing at 100 to 500 ms a read, a
 *     button held through both; under a progress screen: taps, a press still
 *     down, one from before it;
 *   - nothing read for long, the focus lost, a controller opened again:
 *     nothing stays down; a state no event told is the polled one;
 *   - the pad recording has what the game read, kept presses at their read's
 *     tick, and plays back to the same reads.
 *
 *   pad_hold_test DIR    (DIR: where the recording is written)
 */
#include "pad_hold.h"

#include <stdio.h>
#include <string.h>

#include "input_record.h"
#include "pad_script.h"
#include "press_count.h"
#include <libpad.h>

static int failures;

#define CHECK(cond, ...)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

static IcoPadHold h;
static unsigned long long now; /* ns */
#define MS 1000000ull
static IcoPressCount c;
static IcoBindings b;
static IcoInputRaw device, sampled; /* what the controller holds; what the pump sampled */
static const int kAxis[2] = {1, 1};

static void button(int src, int down)
{
    const IcoPressEvent e = {
        1, 3, (unsigned)src, down, down ? ico_press_count_buttons(&b, 1, src) : 0u, 0.0};

    ico_press_count_event(&c, &e, ico_input_pad_reads(0), ico_input_pad_seen());
    device.gp[src] = down ? 1.0f : 0.0f;
    ico_pad_hold_button(&h, src, down, now);
}

static void tap(int src)
{
    button(src, 1);
    button(src, 0);
}

static void trigger(int k, float v)
{
    device.gp[k ? ICO_GP_RTRIGGER : ICO_GP_LTRIGGER] = v;
    ico_pad_hold_trigger(&h, k, v, 1, now);
}

static void stick(int a, float v)
{
    device.axis[a] = v;
    ico_pad_hold_stick(&h, a, v, now);
}

/* the pump's sample */
static void pump(void)
{
    IcoVirtualPad v;

    ico_press_count_sample(&c, ico_input_pad_reads(0), ico_input_pad_seen());
    sampled = device;
    ico_pad_hold_sample(&h, &sampled, kAxis, ico_input_pad_reads(0), now);
    ico_bindings_step(&b, &sampled, &v);
    ico_input_set_vpad(&v);
}

/* the game's read: the buttons it saw */
static unsigned game(void)
{
    unsigned char d[32];

    CHECK(scePadRead(0, 0, d) == 32, "a read");
    CHECK(ico_pad_menu_word(d) == (~((unsigned)d[2] << 8 | d[3]) & 0xFFFFu) || b.trigger_stages ||
              b.gp[ICO_T_UP][1] != 0,
          "the menus' word is the buttons");
    return ~((unsigned)d[2] << 8 | d[3]) & 0xFFFFu;
}

static unsigned step(void)
{
    pump();
    return game();
}

static void reset(void)
{
    memset(&h, 0, sizeof(h));
    memset(&device, 0, sizeof(device));
    memset(&c, 0, sizeof(c));
    ico_bindings_defaults(&b);
    (void)step();
    (void)step();
}

/* the reads of bit from here on, as text: "1010" */
static void reads(unsigned bit, const char *want, int line)
{
    char got[32] = "";

    for (size_t i = 0; want[i] != '\0'; i++) {
        got[i] = (step() & bit) != 0 ? '1' : '0';
        got[i + 1] = '\0';
    }
    CHECK(strcmp(got, want) == 0, "line %d: read %s, want %s", line, got, want);
}

#define READS(bit, want) reads(bit, want, __LINE__)

static const char *line(void)
{
    static char t[640];

    t[0] = '\0';
    (void)ico_press_count_block(&c, ico_input_pad_reads(0), ico_input_pad_seen(), t, sizeof t);
    return t;
}

static void test_buttons(void)
{
    reset();
    for (int i = 0; i < 10; i++) {
        tap(ICO_GP_SOUTH);
        READS(ICO_PAD_CROSS, "10");
    }
    CHECK(
        strcmp(
            line(),
            "10 presses arrived (keyboard 0, controllers 10); of 10 on player 1's buttons "
            "the game took 10, 10 of them let go before its next read; lost between two "
            "reads: 0 on a controller, 0 keys; read past (a menu or a shortcut had them): 0; "
            "longest from the press to the program 0 ms; the controllers' hold: 0 left out behind "
            "others, 0 dropped") == 0,
        "the presses' line: %s", line());
    CHECK(h.kept == 10 && h.leftOut == 0 && h.dropped == 0, "kept %lu", h.kept);
    /* every button and the d-pad */
    for (int s = 1; s < ICO_GP_BUTTONS; s++) {
        const unsigned bit = ico_bindings_gp_default_target(s);

        if (s != ICO_GP_LTRIGGER && s != ICO_GP_RTRIGGER && bit != 0) {
            tap(s);
            READS(bit, "100");
        }
    }
    /* two buttons in one pump: neither waits for the other */
    tap(ICO_GP_SOUTH);
    tap(ICO_GP_EAST);
    CHECK(step() == (ICO_PAD_CROSS | ICO_PAD_CIRCLE), "both at once");
    CHECK(step() == 0, "and both up");

    /* held: down from its own pump, up in the one it is let go in */
    reset();
    button(ICO_GP_SOUTH, 1);
    READS(ICO_PAD_CROSS, "11111");
    button(ICO_GP_SOUTH, 0);
    READS(ICO_PAD_CROSS, "000");
    CHECK(h.kept == 0 && strstr(line(), "took 1, 0 of them") != NULL, "a held one is one press");
}

static void test_between(void)
{
    /* press, release, press, held on */
    reset();
    tap(ICO_GP_SOUTH);
    button(ICO_GP_SOUTH, 1);
    READS(ICO_PAD_CROSS, "10111");
    button(ICO_GP_SOUTH, 0);
    READS(ICO_PAD_CROSS, "00");
    CHECK(strstr(line(), "of 2 on player 1's buttons the game took 2,") != NULL, "%s", line());
    /* a held one let go and pressed again between two reads */
    button(ICO_GP_SOUTH, 1);
    READS(ICO_PAD_CROSS, "11");
    button(ICO_GP_SOUTH, 0);
    button(ICO_GP_SOUTH, 1);
    READS(ICO_PAD_CROSS, "011");
    button(ICO_GP_SOUTH, 0);
    READS(ICO_PAD_CROSS, "0");
    /* a double tap */
    (void)line();
    tap(ICO_GP_SOUTH);
    tap(ICO_GP_SOUTH);
    READS(ICO_PAD_CROSS, "101000");
    CHECK(strstr(line(), "took 2, 2 of them") != NULL, "a double tap");
    /* pumps without a read keep it for the next */
    tap(ICO_GP_SOUTH);
    for (int i = 0; i < 5; i++) {
        pump();
        CHECK(sampled.gp[ICO_GP_SOUTH] == 1.0f, "kept in pump %d", i);
    }
    CHECK(game() == ICO_PAD_CROSS, "taken");
    READS(ICO_PAD_CROSS, "00");
    /* pressed in one pump, let go in the next, no read between */
    button(ICO_GP_SOUTH, 1);
    pump();
    button(ICO_GP_SOUTH, 0);
    READS(ICO_PAD_CROSS, "10");
    (void)line();
    /* twenty taps in one pump: it ends soon after them */
    for (int i = 0; i < 20; i++) {
        tap(ICO_GP_SOUTH);
    }
    READS(ICO_PAD_CROSS, "1010000000");
    CHECK(h.leftOut == 18, "left out %lu", h.leftOut);
    for (int i = 0; i < 60; i++) {
        (void)step();
    }
    CHECK(strstr(line(), "took 2, 2 of them") != NULL, "the ones left out are not taken");
}

static void test_triggers(void)
{
    /* without the stages: a button at half */
    reset();
    trigger(1, 0.3f);
    trigger(1, 0.9f);
    trigger(1, 0.1f);
    READS(ICO_PAD_R2, "100");
    trigger(1, 0.45f); /* near half between samples: no presses */
    READS(ICO_PAD_R2, "0");
    CHECK(sampled.gp[ICO_GP_RTRIGGER] == 0.45f, "the value is the latest");
    trigger(1, 0.7f);
    READS(ICO_PAD_R2, "11");
    trigger(1, 0.4f);
    READS(ICO_PAD_R2, "00");

    /* with them: the full pull on Cross, the half pull on L2 */
    reset();
    b.trigger_stages = 1;
    memset(b.gp[ICO_T_CROSS], 0, sizeof(b.gp[ICO_T_CROSS]));
    b.gp[ICO_T_CROSS][0] = ICO_GP_LTRIGGER_FULL;
    trigger(0, 0.3f);
    trigger(0, 0.6f);
    trigger(0, 1.0f);
    trigger(0, 0.6f);
    trigger(0, 0.0f);
    CHECK((step() & (ICO_PAD_CROSS | ICO_PAD_L2)) == (ICO_PAD_CROSS | ICO_PAD_L2),
          "the full pull and its half in one read");
    CHECK((step() & (ICO_PAD_CROSS | ICO_PAD_L2)) == 0, "and both gone in the next");
    trigger(0, 0.4f);
    trigger(0, 0.0f);
    CHECK((step() & (ICO_PAD_CROSS | ICO_PAD_L2)) == ICO_PAD_L2, "a half pull is no full one");
    CHECK((step() & (ICO_PAD_CROSS | ICO_PAD_L2)) == 0, "gone");
    /* half in one pump, full in the next, no read between: one read has both */
    trigger(0, 0.5f);
    pump();
    trigger(0, 1.0f);
    CHECK((step() & (ICO_PAD_CROSS | ICO_PAD_L2)) == (ICO_PAD_CROSS | ICO_PAD_L2), "both");
    trigger(0, 0.0f);
    CHECK((step() & (ICO_PAD_CROSS | ICO_PAD_L2)) == 0, "gone");
    /* held at half, the full pull twice: the half stays down */
    trigger(0, 0.5f);
    CHECK((step() & (ICO_PAD_CROSS | ICO_PAD_L2)) == ICO_PAD_L2, "half");
    trigger(0, 1.0f);
    trigger(0, 0.5f);
    trigger(0, 1.0f);
    trigger(0, 0.5f);
    for (int i = 0; i < 6; i++) {
        const unsigned want = ICO_PAD_L2 | (i == 0 || i == 2 ? ICO_PAD_CROSS : 0u);
        const unsigned got = step() & (ICO_PAD_CROSS | ICO_PAD_L2);

        CHECK(got == want, "read %d of the full pulls: %#x, want %#x", i, got, want);
    }
    trigger(0, 0.0f);
    CHECK((step() & (ICO_PAD_CROSS | ICO_PAD_L2)) == 0, "let go");
}

static void test_sticks(void)
{
    unsigned char d[32];

    /* a direction bound to a button, flicked */
    reset();
    b.gp[ICO_T_UP][1] = ICO_GP_LY_NEG;
    stick(1, -0.4f);
    stick(1, -1.0f);
    stick(1, -0.1f);
    pump();
    CHECK(sampled.axis[1] == -0.1f, "the stick is the latest");
    CHECK(scePadRead(0, 0, d) == 32 && (~d[3] & 0xFF) == 0 && (~d[2] & 0xFF) == (ICO_PAD_UP >> 8),
          "the flick is up (%#x %#x)", d[2], d[3]);
    READS(ICO_PAD_UP, "00");
    stick(1, -0.8f);
    READS(ICO_PAD_UP, "11");
    stick(1, 0.0f);
    READS(ICO_PAD_UP, "0");

    /* a shortcut on a button */
    reset();
    b.gp[ICO_T_STATE_SAVE][0] = ICO_GP_MISC1;
    ico_pad_hold_button(&h, ICO_GP_MISC1, 1, now);
    ico_pad_hold_button(&h, ICO_GP_MISC1, 0, now);
    pump();
    CHECK((b.shortcut_down & 1u) != 0, "the shortcut's press");
    (void)game();
    pump();
    CHECK((b.shortcut_down & 1u) == 0, "and its release");
}

static void test_ends(void)
{
    /* no read for long */
    reset();
    tap(ICO_GP_SOUTH);
    for (int i = 0; i < ICO_INPUT_TAP_MAX_CALLS + 2; i++) {
        pump();
    }
    CHECK(sampled.gp[ICO_GP_SOUTH] == 0.0f && h.dropped == 1, "dropped (%lu)", h.dropped);
    READS(ICO_PAD_CROSS, "00");
    /* the focus lost with one waiting and one held */
    tap(ICO_GP_SOUTH);
    button(ICO_GP_EAST, 1);
    ico_pad_hold_clear(&h);
    CHECK(step() == ICO_PAD_CIRCLE, "only what is down");
    button(ICO_GP_EAST, 0);
    CHECK(step() == 0, "let go");
    /* the controller gone and back */
    tap(ICO_GP_SOUTH);
    ico_pad_hold_reset(&h);
    READS(ICO_PAD_CROSS, "00");
    /* held as it was opened: no event told */
    device.gp[ICO_GP_SOUTH] = 1.0f;
    READS(ICO_PAD_CROSS, "11");
    device.gp[ICO_GP_SOUTH] = 0.0f;
    READS(ICO_PAD_CROSS, "00");
    /* the polled state ahead of its events */
    device.gp[ICO_GP_SOUTH] = 1.0f;
    READS(ICO_PAD_CROSS, "1");
    ico_pad_hold_button(&h, ICO_GP_SOUTH, 1, now);
    READS(ICO_PAD_CROSS, "1");
    device.gp[ICO_GP_SOUTH] = 0.0f;
    ico_pad_hold_button(&h, ICO_GP_SOUTH, 0, now);
    READS(ICO_PAD_CROSS, "00");
}

/* a clock: what waits too long, and mashing past the reads */
static void test_time(void)
{
    /* a tap as the game stops reading, in slow pumps: not seconds later */
    reset();
    tap(ICO_GP_SOUTH);
    pump();
    now += 250 * MS;
    pump();
    CHECK(sampled.gp[ICO_GP_SOUTH] == 1.0f, "0.25 s: kept");
    now += 251 * MS;
    pump();
    CHECK(sampled.gp[ICO_GP_SOUTH] == 0.0f && h.dropped == 1, "over 0.5 s, no read: dropped");
    READS(ICO_PAD_CROSS, "000");
    /* one pump blocked for seconds counts as no more than one */
    tap(ICO_GP_SOUTH);
    pump();
    pump();
    now += 3000 * MS;
    READS(ICO_PAD_CROSS, "00");
    /* reads 0.6 s apart, two pumps to a read: a tap still reaches one */
    for (int i = 0; i < 4; i++) {
        tap(ICO_GP_SOUTH);
        pump();
        now += 300 * MS;
        CHECK(step() == ICO_PAD_CROSS, "tap %d", i);
        now += 300 * MS;
        CHECK(step() == 0, "let go");
    }
    /* held through it: never dropped */
    button(ICO_GP_SOUTH, 1);
    for (int i = 0; i < 40; i++) {
        now += 250 * MS;
        pump();
    }
    READS(ICO_PAD_CROSS, "11");
    button(ICO_GP_SOUTH, 0);
    READS(ICO_PAD_CROSS, "0");
    /* a full pull waiting while the trigger rests at half: the half stays */
    reset();
    b.trigger_stages = 1;
    trigger(0, 0.5f);
    (void)step();
    trigger(0, 1.0f);
    trigger(0, 0.5f);
    pump();
    pump();
    now += 600 * MS;
    CHECK((step() & ICO_PAD_L2) != 0, "half still down");
    CHECK((sampled.stage[0] & ICO_STAGE_FULL) == 0, "the old full pull gone");

    /* eight taps a second for 3 s, a read every 100 to 500 ms, then none */
    for (unsigned every = 100; every <= 500; every += 100) {
        unsigned t, last = 0, lastPress = 0;

        reset();
        for (t = 0; t < 6000; t += 50) {
            now += 50 * MS;
            if (t < 3000 && t % 125 / 50 == 0) {
                tap(ICO_GP_SOUTH);
                lastPress = t;
            }
            if (t % every == 0 && (step() & ICO_PAD_CROSS) != 0) {
                last = t;
            }
        }
        CHECK(last <= lastPress + 500 + every, "a read every %u ms: %u ms after the last press",
              every, last - lastPress);
        CHECK(every == 100 || h.leftOut > 0, "left out %lu", h.leftOut);
    }
}

/* a progress screen over the game, and a loaded state */
static void test_cover(void)
{
    /* two taps under it */
    reset();
    tap(ICO_GP_SOUTH);
    tap(ICO_GP_SOUTH);
    ico_pad_hold_cover(&h);
    READS(ICO_PAD_CROSS, "00000");
    CHECK(h.dropped == 2, "dropped %lu", h.dropped);
    /* pressed under it and still down: up until let go, then as ever */
    button(ICO_GP_SOUTH, 1);
    ico_pad_hold_cover(&h);
    READS(ICO_PAD_CROSS, "000");
    button(ICO_GP_SOUTH, 0);
    tap(ICO_GP_SOUTH);
    READS(ICO_PAD_CROSS, "10");
    /* the same, polled down before its event */
    ico_pad_hold_cover(&h);
    device.gp[ICO_GP_SOUTH] = 1.0f;
    READS(ICO_PAD_CROSS, "00");
    button(ICO_GP_SOUTH, 0);
    READS(ICO_PAD_CROSS, "0");
    ico_pad_hold_cover(&h);
    READS(ICO_PAD_CROSS, "0");
    ico_pad_hold_cover_press(&h, ICO_GP_SOUTH);
    device.gp[ICO_GP_SOUTH] = 1.0f;
    READS(ICO_PAD_CROSS, "00");
    button(ICO_GP_SOUTH, 0);
    READS(ICO_PAD_CROSS, "0");
    /* down before the screen and through it: goes on */
    button(ICO_GP_RSHOULDER, 1);
    READS(ICO_PAD_R1, "1");
    ico_pad_hold_cover(&h);
    READS(ICO_PAD_R1, "11");
    button(ICO_GP_RSHOULDER, 0);
    READS(ICO_PAD_R1, "0");
    /* a trigger */
    trigger(1, 1.0f);
    ico_pad_hold_cover(&h);
    READS(ICO_PAD_R2, "00");
    trigger(1, 0.0f);
    trigger(1, 1.0f);
    READS(ICO_PAD_R2, "11");
}

static void test_recording(const char *dir)
{
    char path[1100];
    unsigned char buf[32];
    unsigned got[12];

    reset();
    snprintf(path, sizeof(path), "%s/pad-hold.txt", dir);
    CHECK(ico_input_record_open(path, "# kept presses\n") == 0, "%s", path);
    for (unsigned t = 0; t < 12; t++) {
        ico_pad_script_set_tick(t);
        if (t == 2 || t == 5) {
            tap(ICO_GP_SOUTH);
            tap(ICO_GP_SOUTH);
        }
        got[t] = step();
        CHECK(got[t] == (t == 2 || t == 4 || t == 6 || t == 8 ? ICO_PAD_CROSS : 0u), "tick %u: %#x",
              t, got[t]);
        ico_pad_script_set_tick(t + 1);
        ico_input_record_poll(t + 1);
    }
    ico_input_record_close();
    CHECK(ico_input_record_lines() == 8, "%u lines", ico_input_record_lines());
    CHECK(ico_pad_script_load(path) == 0, "the recording loads");
    for (unsigned t = 0; t < 12; t++) {
        ico_pad_script_set_tick(t);
        if (t == 7) {
            tap(ICO_GP_EAST); /* a live press during a replay is not in it */
        }
        pump();
        CHECK(scePadRead(0, 0, buf) == 32 &&
                  (~((unsigned)buf[2] << 8 | buf[3]) & 0xFFFFu) == got[t],
              "tick %u played back", t);
    }
    ico_pad_script_clear();
    CHECK(step() == 0, "and nothing of it after");
    remove(path);
}

int main(int argc, char **argv)
{
    static unsigned char dma[256] __attribute__((aligned(64)));

    CHECK(scePadInit(0) == 1 && scePadPortOpen(0, 0, dma) == 1, "libpad");
    ico_input_set_live(1);
    test_buttons();
    test_between();
    test_triggers();
    test_sticks();
    test_ends();
    test_time();
    test_cover();
    test_recording(argc > 1 ? argv[1] : ".");
    printf("pad_hold_test: %s\n", failures ? "FAILED" : "ok");
    return failures != 0;
}
