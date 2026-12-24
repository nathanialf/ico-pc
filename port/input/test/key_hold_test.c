/*
 * port/input/test/key_hold_test.c
 *
 * A key pressed and let go before the game read the pad (key_hold.h), over
 * made-up pumps: events, then the sample (input_sdl.c's), then the step's
 * reads (pad_host.c's count), as the window runs them:
 *   - a press and release inside one pump (Android's injected key, a quick
 *     tap on a slow phone) is down in that pump's sample and in every later
 *     one until a read came after its press, then up: the read sees it once;
 *   - a pump whose step reads nothing keeps it down (the next read takes it);
 *   - a key held past a read and let go is let go at once (the keyboard's);
 *   - a release with no press seen keeps nothing; a repeat keeps the first
 *     press's count; a new press of a kept key is the keyboard's;
 *   - one no read took within the bound is let go and counted;
 *   - the focus lost lets every kept key go;
 *   - without the rule (the samples alone, as before) the quick key is
 *     never down in a sample: what the rule fixes.
 */
#include <stdio.h>
#include <string.h>
#include "key_hold.h"

static int fails;

#define CHECK(cond, ...)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            fails++;                                                                               \
        }                                                                                          \
    } while (0)

#define KEYS 64
#define ENTER 12
#define SPACE 13
#define MAXS 30

static IcoKeyHold h;
static unsigned char keys[KEYS];
static unsigned long reads;
static unsigned long long now;

static void ev(int key, int down)
{
    keys[key] = (unsigned char)ico_key_hold_event(&h, key, down, reads, now);
}

static int sample(void)
{
    return ico_key_hold_sample(&h, keys, KEYS, reads, now);
}

static void reset(void)
{
    ico_key_hold_init(&h);
    memset(keys, 0, sizeof(keys));
    reads = 100;
}

int main(void)
{
    /* the quick key: down and up in one pump */
    reset();
    ev(ENTER, 1);
    ev(ENTER, 0);
    CHECK(keys[ENTER] == 1, "the quick key stays down after its release (%d)", keys[ENTER]);
    CHECK(sample() == 0 && keys[ENTER] == 1, "the pump's sample sees it down");
    reads++; /* the step's read takes it */
    CHECK(sample() == 1 && keys[ENTER] == 0, "the next sample lets it go after the read");
    CHECK(h.kept == 1 && h.dropped == 0, "counted kept once (%lu, %lu)", h.kept, h.dropped);
    CHECK(sample() == 0 && keys[ENTER] == 0, "and it stays up");

    /* a step with no read: still down until a read */
    reset();
    ev(SPACE, 1);
    ev(SPACE, 0);
    CHECK(sample() == 0 && keys[SPACE] == 1, "sampled down");
    CHECK(sample() == 0 && keys[SPACE] == 1, "no read in the step: still down");
    CHECK(sample() == 0 && keys[SPACE] == 1, "no read again: still down");
    reads += 2;
    CHECK(sample() == 1 && keys[SPACE] == 0, "the read came: up");

    /* held past a read: the keyboard's own release */
    reset();
    ev(ENTER, 1);
    CHECK(sample() == 0 && keys[ENTER] == 1, "held, sampled");
    reads++;
    ev(ENTER, 0);
    CHECK(keys[ENTER] == 0 && h.kept == 0, "let go at once after a read (%d, %lu)", keys[ENTER],
          h.kept);
    CHECK(sample() == 0 && keys[ENTER] == 0, "and the sample keeps it up");

    /* a release with no press seen; a repeat; a new press of a kept key */
    reset();
    ev(ENTER, 0);
    CHECK(keys[ENTER] == 0 && h.kept == 0, "a release with no press keeps nothing");
    ev(SPACE, 1);
    reads++;
    ev(SPACE, 1); /* a repeat after a read: the first press's count stays */
    ev(SPACE, 0);
    CHECK(keys[SPACE] == 0, "a repeat keeps the first press's count: let go at once");
    ev(ENTER, 1);
    ev(ENTER, 0);
    CHECK(keys[ENTER] == 1, "kept");
    ev(ENTER, 1);
    CHECK(keys[ENTER] == 1 && h.held[ENTER] == 0, "pressed again: the keyboard's");
    reads++;
    CHECK(sample() == 0 && keys[ENTER] == 1, "held by the keyboard after the read");

    /* the bound */
    reset();
    ev(ENTER, 1);
    ev(ENTER, 0);
    for (int i = 0; i < MAXS; i++) {
        CHECK(sample() == 0 && keys[ENTER] == 1, "sample %d: kept", i + 1);
    }
    CHECK(sample() == 0 && keys[ENTER] == 0, "past the bound: let go");
    CHECK(h.dropped == 1, "counted dropped (%lu)", h.dropped);

    /* by time: slow pumps, no read */
    reset();
    ev(ENTER, 1);
    ev(ENTER, 0);
    (void)sample();
    now += 3000000000ull;
    CHECK(sample() == 0 && keys[ENTER] == 0, "3 s and two samples without a read: let go");
    CHECK(h.dropped == 1, "counted dropped (%lu)", h.dropped);
    ev(ENTER, 1);
    ev(ENTER, 0);
    (void)sample();
    now += 500000000ull;
    reads++;
    CHECK(sample() == 1, "reads 0.5 s apart take it");

    /* the focus lost */
    reset();
    ev(ENTER, 1);
    ev(ENTER, 0);
    ico_key_hold_clear(&h);
    keys[ENTER] = 0; /* clear_held's memset */
    CHECK(sample() == 0 && keys[ENTER] == 0, "nothing kept after the focus went");

    /* the rule's reason: the samples alone never see the quick key */
    {
        unsigned char raw[KEYS] = {0};
        raw[ENTER] = 1;
        raw[ENTER] = 0; /* both events before the sample, as one pump takes them */
        CHECK(raw[ENTER] == 0, "without the rule the quick key is up at the sample");
    }

    if (fails) {
        printf("key_hold: %d failures\n", fails);
        return 1;
    }
    printf("key_hold: ok\n");
    return 0;
}
