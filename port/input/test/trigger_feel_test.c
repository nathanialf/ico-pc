/*
 * port/input/test/trigger_feel_test.c
 *
 * ctest trigger_feel: the resistance step on a DualSense's staged trigger
 * (trigger_feel.c), through a fake sender in place of SDL_SendGamepadEffect.
 * The packet byte for byte against the DualSense's 47-byte effects block
 * (SDL 3.4.18 SDL_hidapi_ps5.c DS5EffectsState_t, Linux hid-playstation.c
 * dualsense_output_report_common, the Weapon bytes as dualsensectl's
 * "trigger right weapon 2 8 4" builds them); the gate (a Sony DualSense by
 * its real type and vendor, a Steam Input stand-in or another maker's PS5
 * pad never sent one); a packet only on a change, none while nothing
 * changes and none to a pad never given a step; the clear when the option
 * or the binding goes, at the pad's close and at quit; a refusal stops the
 * slot until it reconnects; the rumble's re-send after a packet, handed so
 * SDL does not skip it; the log text.
 */
#include <stdio.h>
#include <string.h>

#include "pad_caps.h"
#include "pad_kind.h"
#include "trigger_feel.h"

static int s_fail;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            s_fail++;                                                                              \
            fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__);                                   \
            fprintf(stderr, __VA_ARGS__);                                                          \
            fputc('\n', stderr);                                                                   \
        }                                                                                          \
    } while (0)

/* the fake sender: every packet kept, the answer chosen by the test */
typedef struct Fake {
    int calls;
    int slot[16];
    uint8_t bytes[16][ICO_DS_EFFECTS_SIZE];
    int refuse;
} Fake;

static int fake_send(void *ctx, int slot, const IcoDsEffects *e, char *why, size_t n)
{
    Fake *f = ctx;

    if (f->calls < 16) {
        f->slot[f->calls] = slot;
        memcpy(f->bytes[f->calls], e, ICO_DS_EFFECTS_SIZE);
    }
    f->calls++;
    if (f->refuse) {
        snprintf(why, n, "That operation is not supported");
        return 0;
    }
    return 1;
}

/* the 47 bytes expected: zero but for the listed (offset, value) pairs */
static void expect(uint8_t out[ICO_DS_EFFECTS_SIZE], const int *pairs, int n)
{
    memset(out, 0, ICO_DS_EFFECTS_SIZE);
    for (int i = 0; i < n; i++) {
        out[pairs[2 * i]] = (uint8_t)pairs[2 * i + 1];
    }
}

static int same(const uint8_t *a, const uint8_t *b)
{
    return memcmp(a, b, ICO_DS_EFFECTS_SIZE) == 0;
}

/* the layout recorded from SDL, Linux and dualsensectl: the right trigger
   Weapon from zone 2 to zone 8 at strength 4 is byte 0 = 0x04, byte 10 =
   0x25, bytes 11..12 = 0x0104 little endian, byte 13 = 3 */
static const int kRightStep[] = {0, 0x04, 10, 0x25, 11, 0x04, 12, 0x01, 13, 0x03};
static const int kLeftStep[] = {0, 0x08, 21, 0x25, 22, 0x04, 23, 0x01, 24, 0x03};
static const int kBothStep[] = {0,    0x0C, 10,   0x25, 11,   0x04, 12,   0x01, 13,
                                0x03, 21,   0x25, 22,   0x04, 23,   0x01, 24,   0x03};
static const int kRightClear[] = {0, 0x04, 10, 0x05};
static const int kLeftClear[] = {0, 0x08, 21, 0x05};
static const int kBothClear[] = {0, 0x0C, 10, 0x05, 21, 0x05};

static void testPacket(void)
{
    IcoDsEffects e;
    uint8_t want[ICO_DS_EFFECTS_SIZE];
    const uint8_t *b = (const uint8_t *)&e;

    CHECK(sizeof(IcoDsEffects) == 47, "size %zu", sizeof(IcoDsEffects));
    CHECK(ICO_TRIGGER_FEEL_STRENGTH == 4, "strength %d", ICO_TRIGGER_FEEL_STRENGTH);

    CHECK(ico_trigger_feel_packet(ICO_TRIGGER_FEEL_KEEP, ICO_TRIGGER_FEEL_STEP, &e), "right step");
    expect(want, kRightStep, 5);
    CHECK(same(b, want), "right step bytes");
    CHECK(e.enable2 == 0 && e.enable3 == 0, "no light, audio or rumble bits");

    CHECK(ico_trigger_feel_packet(ICO_TRIGGER_FEEL_STEP, ICO_TRIGGER_FEEL_KEEP, &e), "left step");
    expect(want, kLeftStep, 5);
    CHECK(same(b, want), "left step bytes");

    CHECK(ico_trigger_feel_packet(ICO_TRIGGER_FEEL_STEP, ICO_TRIGGER_FEEL_STEP, &e), "both");
    expect(want, kBothStep, 9);
    CHECK(same(b, want), "both step bytes");

    CHECK(ico_trigger_feel_packet(ICO_TRIGGER_FEEL_KEEP, ICO_TRIGGER_FEEL_CLEAR, &e), "clear r");
    expect(want, kRightClear, 2);
    CHECK(same(b, want), "right clear bytes");
    CHECK(ico_trigger_feel_packet(ICO_TRIGGER_FEEL_CLEAR, ICO_TRIGGER_FEEL_KEEP, &e), "clear l");
    expect(want, kLeftClear, 2);
    CHECK(same(b, want), "left clear bytes");
    CHECK(ico_trigger_feel_packet(ICO_TRIGGER_FEEL_CLEAR, ICO_TRIGGER_FEEL_CLEAR, &e), "clear 2");
    expect(want, kBothClear, 3);
    CHECK(same(b, want), "both clear bytes");

    /* a step on one trigger and a clear on the other in one packet */
    CHECK(ico_trigger_feel_packet(ICO_TRIGGER_FEEL_CLEAR, ICO_TRIGGER_FEEL_STEP, &e), "mixed");
    CHECK(b[0] == 0x0C && b[10] == 0x25 && b[13] == 3 && b[21] == 0x05 && b[22] == 0,
          "mixed bytes");

    /* nothing to send, or nonsense: no packet, zeroed */
    memset(&e, 0xAA, sizeof(e));
    CHECK(!ico_trigger_feel_packet(ICO_TRIGGER_FEEL_KEEP, ICO_TRIGGER_FEEL_KEEP, &e), "keep both");
    memset(want, 0, sizeof(want));
    CHECK(same(b, want), "keep both zeroed");
    CHECK(!ico_trigger_feel_packet(ICO_TRIGGER_FEEL_UNSENT, ICO_TRIGGER_FEEL_STEP, &e), "unsent");
    CHECK(!ico_trigger_feel_packet(9, ICO_TRIGGER_FEEL_STEP, &e), "out of range");
    CHECK(!ico_trigger_feel_packet(ICO_TRIGGER_FEEL_STEP, ICO_TRIGGER_FEEL_STEP, NULL), "NULL");
}

static void testGate(void)
{
    CHECK(ico_trigger_feel_is_dualsense(ICO_SDLPAD_PS5, 0x054C), "DualSense");
    CHECK(!ico_trigger_feel_is_dualsense(ICO_SDLPAD_XBOX360, 0x28DE), "Steam stand-in");
    CHECK(!ico_trigger_feel_is_dualsense(ICO_SDLPAD_XBOX360, 0x054C), "real type not PS5");
    CHECK(!ico_trigger_feel_is_dualsense(ICO_SDLPAD_PS5, 0x0F0D), "another maker's PS5 pad");
    CHECK(!ico_trigger_feel_is_dualsense(ICO_SDLPAD_PS4, 0x054C), "DualShock 4");
}

static IcoTriggerFeelPad dualsense(int left, int right)
{
    IcoTriggerFeelPad p;

    memset(&p, 0, sizeof(p));
    p.open = 1;
    p.type = ICO_SDLPAD_PS5;
    p.realType = ICO_SDLPAD_PS5;
    p.vendor = 0x054C;
    p.connection = ICO_PAD_CONN_WIRED;
    p.full[0] = left;
    p.full[1] = right;
    return p;
}

static void testChangeOnly(void)
{
    IcoTriggerFeel f;
    Fake fake;
    uint8_t want[ICO_DS_EFFECTS_SIZE];
    IcoTriggerFeelPad p;

    memset(&f, 0, sizeof(f));
    memset(&fake, 0, sizeof(fake));

    /* option off (no full pull live): nothing, ever, to a pad never given
       a step */
    p = dualsense(0, 0);
    for (int i = 0; i < 100; i++) {
        CHECK(!ico_trigger_feel_step(&f, 0, &p, fake_send, &fake), "off: no packet");
    }
    CHECK(fake.calls == 0, "off: %d calls", fake.calls);

    /* R2's full pull bound: one packet, then none while it stays */
    p = dualsense(0, 1);
    CHECK(ico_trigger_feel_step(&f, 0, &p, fake_send, &fake), "right on");
    for (int i = 0; i < 100; i++) {
        CHECK(!ico_trigger_feel_step(&f, 0, &p, fake_send, &fake), "steady");
    }
    CHECK(fake.calls == 1, "one packet: %d", fake.calls);
    expect(want, kRightStep, 5);
    CHECK(same(fake.bytes[0], want) && fake.slot[0] == 0, "right step sent");

    /* L2's too: a left-only packet, the right left as it is */
    p = dualsense(1, 1);
    CHECK(ico_trigger_feel_step(&f, 0, &p, fake_send, &fake), "left on");
    expect(want, kLeftStep, 5);
    CHECK(fake.calls == 2 && same(fake.bytes[1], want), "left step sent");

    /* the R2 binding goes: a right clear */
    p = dualsense(1, 0);
    CHECK(ico_trigger_feel_step(&f, 0, &p, fake_send, &fake), "right off");
    expect(want, kRightClear, 2);
    CHECK(fake.calls == 3 && same(fake.bytes[2], want), "right clear sent");
    CHECK(!ico_trigger_feel_step(&f, 0, &p, fake_send, &fake), "steady");

    /* the option goes off: the left cleared; then nothing more */
    p = dualsense(0, 0);
    CHECK(ico_trigger_feel_step(&f, 0, &p, fake_send, &fake), "option off");
    expect(want, kLeftClear, 2);
    CHECK(fake.calls == 4 && same(fake.bytes[3], want), "left clear sent");
    for (int i = 0; i < 10; i++) {
        CHECK(!ico_trigger_feel_step(&f, 0, &p, fake_send, &fake), "off again");
    }
    /* back on with both: one packet for both */
    p = dualsense(1, 1);
    CHECK(ico_trigger_feel_step(&f, 0, &p, fake_send, &fake), "both on");
    expect(want, kBothStep, 9);
    CHECK(fake.calls == 5 && same(fake.bytes[4], want), "both in one packet");

    /* the pad closes: both cleared in one packet, the slot forgotten */
    CHECK(ico_trigger_feel_release(&f, 0, fake_send, &fake), "release");
    expect(want, kBothClear, 3);
    CHECK(fake.calls == 6 && same(fake.bytes[5], want), "both cleared at close");
    CHECK(f.slot[0].sent[0] == 0 && f.slot[0].sent[1] == 0 && !f.slot[0].said, "forgotten");
    /* nothing to clear: no packet */
    CHECK(!ico_trigger_feel_release(&f, 0, fake_send, &fake), "second release");
    CHECK(fake.calls == 6, "nothing sent: %d", fake.calls);

    /* a pad that reopens there starts again; the second slot is its own */
    p = dualsense(0, 1);
    CHECK(ico_trigger_feel_step(&f, 0, &p, fake_send, &fake), "reopen");
    CHECK(ico_trigger_feel_step(&f, 1, &p, fake_send, &fake), "slot 1");
    CHECK(fake.calls == 8 && fake.slot[7] == 1, "slot 1's own packet");
    /* quit: each slot with a step cleared */
    CHECK(ico_trigger_feel_release(&f, 0, fake_send, &fake), "quit 0");
    CHECK(ico_trigger_feel_release(&f, 1, fake_send, &fake), "quit 1");
    expect(want, kRightClear, 2);
    CHECK(fake.calls == 10 && same(fake.bytes[8], want) && same(fake.bytes[9], want),
          "right cleared on both at quit");

    /* the slot empties without a release (its close released it): reset */
    p = dualsense(0, 1);
    (void)ico_trigger_feel_step(&f, 2, &p, fake_send, &fake);
    p.open = 0;
    CHECK(!ico_trigger_feel_step(&f, 2, &p, fake_send, &fake), "closed slot");
    CHECK(f.slot[2].sent[1] == 0, "closed slot reset");

    /* out of range, NULLs */
    CHECK(!ico_trigger_feel_step(&f, -1, &p, fake_send, &fake), "slot -1");
    CHECK(!ico_trigger_feel_step(&f, ICO_PAD_CAPS_SLOTS, &p, fake_send, &fake), "slot 8");
    CHECK(!ico_trigger_feel_step(NULL, 0, &p, fake_send, &fake), "NULL feel");
    CHECK(!ico_trigger_feel_step(&f, 0, NULL, fake_send, &fake), "NULL pad");
    CHECK(!ico_trigger_feel_step(&f, 0, &p, NULL, &fake), "NULL sender");
    CHECK(!ico_trigger_feel_release(&f, 9, fake_send, &fake), "release out of range");
}

static void testNotDualSense(void)
{
    IcoTriggerFeel f;
    Fake fake;
    IcoTriggerFeelPad p;

    memset(&f, 0, sizeof(f));
    memset(&fake, 0, sizeof(fake));

    /* a Steam Input stand-in: reports PS5, real type Xbox 360, Valve's
       vendor; the full pull bound: never a packet, one line */
    p = dualsense(1, 1);
    p.realType = ICO_SDLPAD_XBOX360;
    p.vendor = 0x28DE;
    for (int i = 0; i < 10; i++) {
        CHECK(!ico_trigger_feel_step(&f, 0, &p, fake_send, &fake), "stand-in");
    }
    CHECK(fake.calls == 0 && f.slot[0].said, "stand-in: no packet, said once");

    /* another maker's pad on the PS5 driver */
    memset(&f, 0, sizeof(f));
    p = dualsense(0, 1);
    p.vendor = 0x0F0D;
    CHECK(!ico_trigger_feel_step(&f, 0, &p, fake_send, &fake), "other maker");
    CHECK(fake.calls == 0, "other maker: no packet");

    /* a DualShock 4 and an Xbox pad: nothing, and no line */
    memset(&f, 0, sizeof(f));
    p = dualsense(1, 1);
    p.type = p.realType = ICO_SDLPAD_PS4;
    CHECK(!ico_trigger_feel_step(&f, 0, &p, fake_send, &fake), "DS4");
    p.type = p.realType = ICO_SDLPAD_XBOXONE;
    p.vendor = 0x045E;
    CHECK(!ico_trigger_feel_step(&f, 0, &p, fake_send, &fake), "Xbox");
    CHECK(fake.calls == 0 && !f.slot[0].said, "DS4 / Xbox: nothing");
}

static void testRefused(void)
{
    IcoTriggerFeel f;
    Fake fake;
    IcoTriggerFeelPad p;

    memset(&f, 0, sizeof(f));
    memset(&fake, 0, sizeof(fake));
    fake.refuse = 1;
    p = dualsense(0, 1);
    p.connection = ICO_PAD_CONN_WIRELESS;
    CHECK(!ico_trigger_feel_step(&f, 0, &p, fake_send, &fake), "refused");
    CHECK(fake.calls == 1 && f.slot[0].refused && f.slot[0].said, "one try");
    CHECK(f.slot[0].sent[1] == ICO_TRIGGER_FEEL_UNSENT && !f.slot[0].owed, "nothing kept");
    /* never again on that pad, whatever changes */
    fake.refuse = 0;
    p = dualsense(1, 1);
    for (int i = 0; i < 10; i++) {
        CHECK(!ico_trigger_feel_step(&f, 0, &p, fake_send, &fake), "no retry");
    }
    CHECK(fake.calls == 1, "no retry: %d", fake.calls);
    /* nothing to clear at its close; a reconnect tries again */
    CHECK(!ico_trigger_feel_release(&f, 0, fake_send, &fake), "refused release");
    CHECK(fake.calls == 1, "no clear for a refused pad");
    CHECK(ico_trigger_feel_step(&f, 0, &p, fake_send, &fake), "reconnect");
    CHECK(fake.calls == 2, "tried again");

    /* a clear refused at close: the slot is still forgotten */
    fake.refuse = 1;
    CHECK(!ico_trigger_feel_release(&f, 0, fake_send, &fake), "clear refused");
    CHECK(fake.calls == 3 && f.slot[0].sent[0] == 0 && f.slot[0].sent[1] == 0, "forgotten");
}

/* send_rumble's rule (input_sdl.c) with the trigger packet's debt: what it
   would hand SDL, or 0 for no call */
static int rumble_pump(IcoTriggerFeel *f, int slot, unsigned short high, unsigned short low,
                       unsigned short *sentHigh, unsigned short *sentLow, unsigned short lastHigh,
                       unsigned short lastLow, int age)
{
    unsigned short h = high, l = low;
    const int owed = ico_trigger_feel_rumble_take(f, slot, &h, &l);
    const int changed =
        owed || high != lastHigh || low != lastLow || ((high != 0 || low != 0) && age >= 8);

    *sentHigh = h;
    *sentLow = l;
    return changed;
}

static void testRumbleResend(void)
{
    IcoTriggerFeel f;
    Fake fake;
    IcoTriggerFeelPad p;
    unsigned short h, l, h2, l2;

    memset(&f, 0, sizeof(f));
    memset(&fake, 0, sizeof(fake));

    /* running rumble, nothing owed: the port's refresh 3 vsyncs in hands
       SDL nothing (SDL would skip the same values anyway) */
    CHECK(!rumble_pump(&f, 0, 0x8000, 0x4000, &h, &l, 0x8000, 0x4000, 3), "not due");

    /* a packet: the next pump hands SDL the rumble at once, the low motor's
       value with one low bit changed, the same top byte */
    p = dualsense(0, 1);
    CHECK(ico_trigger_feel_step(&f, 0, &p, fake_send, &fake), "packet");
    CHECK(f.slot[0].owed, "owed after a packet");
    CHECK(rumble_pump(&f, 0, 0x8000, 0x4000, &h, &l, 0x8000, 0x4000, 3), "re-sent at once");
    CHECK(h == 0x8000 && l != 0x4000 && (l >> 8) == (0x4000 >> 8), "nudged %04X %04X", h, l);
    CHECK(!f.slot[0].owed, "paid");
    CHECK(!rumble_pump(&f, 0, 0x8000, 0x4000, &h, &l, 0x8000, 0x4000, 1), "once only");

    /* two packets in a row: the second hand-out differs from the first, so
       SDL (holding the first) sends again */
    p = dualsense(1, 1);
    CHECK(ico_trigger_feel_step(&f, 0, &p, fake_send, &fake), "second packet");
    CHECK(rumble_pump(&f, 0, 0x8000, 0x4000, &h2, &l2, 0x8000, 0x4000, 1), "again");
    CHECK(l2 != l && l2 != 0x4000 && (l2 >> 8) == 0x40, "a new value %04X after %04X", l2, l);

    /* only the high motor running: it is the one changed */
    p = dualsense(0, 1);
    CHECK(ico_trigger_feel_step(&f, 0, &p, fake_send, &fake), "third packet");
    CHECK(rumble_pump(&f, 0, 0x0100, 0, &h, &l, 0x0100, 0, 1), "high only");
    CHECK(l == 0 && h != 0x0100 && h != 0 && (h >> 8) == 1, "high nudged %04X", h);

    /* a value of 1 never becomes 0 (which would stop the rumble in SDL) */
    p = dualsense(1, 1);
    CHECK(ico_trigger_feel_step(&f, 0, &p, fake_send, &fake), "fourth packet");
    CHECK(rumble_pump(&f, 0, 0, 1, &h, &l, 0, 1, 1), "low 1");
    CHECK(l != 0 && l != 1 && (l >> 8) == 0, "low 1 nudged to %04X", l);

    /* no rumble running: the debt is paid with no call */
    p = dualsense(0, 0);
    CHECK(ico_trigger_feel_step(&f, 0, &p, fake_send, &fake), "clear packet");
    CHECK(!rumble_pump(&f, 0, 0, 0, &h, &l, 0, 0, 1), "nothing to re-send");
    CHECK(!f.slot[0].owed && h == 0 && l == 0, "paid, values untouched");

    /* a refused packet owes nothing */
    fake.refuse = 1;
    p = dualsense(0, 1);
    CHECK(!ico_trigger_feel_step(&f, 0, &p, fake_send, &fake), "refused");
    CHECK(!rumble_pump(&f, 0, 0x8000, 0, &h, &l, 0x8000, 0, 1), "no debt after a refusal");
    CHECK(!ico_trigger_feel_rumble_take(&f, 99, &h, &l), "out of range");
    CHECK(!ico_trigger_feel_rumble_take(NULL, 0, &h, &l), "NULL");
}

static void testText(void)
{
    char t[384];
    int n;

    n = ico_trigger_feel_text(t, sizeof(t), 0, ICO_PAD_CONN_WIRED, ICO_TRIGGER_FEEL_KEEP,
                              ICO_TRIGGER_FEEL_STEP, 1, NULL);
    CHECK(strcmp(t, "gamepad slot 0 (DualSense, wired): sent (right trigger: resistance from "
                    "about 22 % of the pull, giving way at about 89 %, strength 4 of 8)") == 0,
          "sent: %s", t);
    CHECK(n == (int)strlen(t), "length");
    ico_trigger_feel_text(t, sizeof(t), 1, ICO_PAD_CONN_WIRELESS, ICO_TRIGGER_FEEL_STEP,
                          ICO_TRIGGER_FEEL_STEP, 1, NULL);
    CHECK(strstr(t, "slot 1 (DualSense, wireless): sent (both triggers: resistance") != NULL,
          "both: %s", t);
    ico_trigger_feel_text(t, sizeof(t), 0, ICO_PAD_CONN_WIRELESS, ICO_TRIGGER_FEEL_CLEAR,
                          ICO_TRIGGER_FEEL_STEP, 1, NULL);
    CHECK(strstr(t, "left trigger: no resistance; right trigger: resistance") != NULL, "mixed: %s",
          t);
    ico_trigger_feel_text(t, sizeof(t), 0, ICO_PAD_CONN_WIRELESS, ICO_TRIGGER_FEEL_KEEP,
                          ICO_TRIGGER_FEEL_STEP, 0, "That operation is not supported");
    CHECK(strcmp(t, "gamepad slot 0 (DualSense, wireless): refused (That operation is not "
                    "supported): no resistance step on this pad until it reconnects") == 0,
          "refused: %s", t);
    ico_trigger_feel_text(t, sizeof(t), 0, ICO_PAD_CONN_UNKNOWN, ICO_TRIGGER_FEEL_CLEAR,
                          ICO_TRIGGER_FEEL_KEEP, 0, "");
    CHECK(strstr(t, "unknown): refused (no reason given)") != NULL, "no reason: %s", t);
    /* a short buffer and none */
    n = ico_trigger_feel_text(t, 8, 0, ICO_PAD_CONN_WIRED, ICO_TRIGGER_FEEL_KEEP,
                              ICO_TRIGGER_FEEL_STEP, 1, NULL);
    CHECK(strlen(t) == 7 && n > 7, "short");
    CHECK(ico_trigger_feel_text(NULL, 0, 0, ICO_PAD_CONN_WIRED, ICO_TRIGGER_FEEL_KEEP,
                                ICO_TRIGGER_FEEL_STEP, 1, NULL) > 0,
          "NULL buffer");
}

int main(void)
{
    testPacket();
    testGate();
    testChangeOnly();
    testNotDualSense();
    testRefused();
    testRumbleResend();
    testText();
    if (s_fail != 0) {
        fprintf(stderr, "trigger_feel_test: %d failures\n", s_fail);
        return 1;
    }
    printf("trigger_feel_test: ok\n");
    return 0;
}
