/*
 * port/input/test/pad_caps_test.c
 *
 * ctest pad_caps: what each connected controller can do (pad_caps.c), the
 * per-slot records input_sdl.c fills at a pad's open.  Set, get and clear;
 * the any-pad queries (an RGB light, an axis trigger, the PS5 slots); the
 * log's text form; a slot reused by another pad; slots out of range; and
 * the ICO_PAD_FAKE test fake, read from the environment at the first call
 * and through ico_pad_caps_apply_fake.  The start summary's controller
 * field: four fake pads with long names joined whole or not at all in every
 * room, the ones left out counted, and the summary's later fields never cut.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pad_caps.h"
#include "pad_kind.h"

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

static void set_env(const char *name, const char *value)
{
#ifdef _WIN32
    _putenv_s(name, value != NULL ? value : "");
#else
    if (value != NULL) {
        setenv(name, value, 1);
    } else {
        unsetenv(name);
    }
#endif
}

static IcoPadCaps caps(int type, int light, int conn, int left, int right, int rumble)
{
    IcoPadCaps c;

    memset(&c, 0, sizeof(c));
    c.type = type;
    c.realType = type;
    c.rgbLight = light;
    c.connection = conn;
    c.trigger[ICO_PAD_CAPS_LEFT] = left;
    c.trigger[ICO_PAD_CAPS_RIGHT] = right;
    c.triggerRumble = rumble;
    return c;
}

static int none_open(void)
{
    for (int i = 0; i < ICO_PAD_CAPS_SLOTS; i++) {
        if (ico_pad_caps_get(i, NULL)) {
            return 0;
        }
    }
    return 1;
}

static void test_set_clear_queries(void)
{
    const IcoPadCaps ds = caps(ICO_SDLPAD_PS5, 1, ICO_PAD_CONN_WIRELESS, ICO_PAD_TRIGGER_AXIS,
                               ICO_PAD_TRIGGER_AXIS, 0);
    const IcoPadCaps pro = caps(ICO_SDLPAD_NINTENDO_SWITCH_PRO, 0, ICO_PAD_CONN_WIRED,
                                ICO_PAD_TRIGGER_BUTTON, ICO_PAD_TRIGGER_BUTTON, 0);
    IcoPadCaps got;

    ico_pad_caps_reset();
    CHECK(none_open(), "no pad before any open");
    CHECK(!ico_pad_caps_any_rgb_light() && !ico_pad_caps_any_axis_trigger() &&
              ico_pad_caps_ps5_slots() == 0,
          "no pad: no light, no axis trigger, no PS5 slot");

    /* a Switch Pro Controller in slot 0: button triggers, no light */
    ico_pad_caps_set(0, &pro);
    CHECK(ico_pad_caps_get(0, &got) && memcmp(&got, &pro, sizeof(got)) == 0, "slot 0 read back");
    CHECK(!ico_pad_caps_any_rgb_light(), "a Switch Pro Controller has no light");
    CHECK(!ico_pad_caps_any_axis_trigger(), "its triggers are buttons: no axis trigger");
    CHECK(ico_pad_caps_ps5_slots() == 0, "no PS5 slot");

    /* a DualSense in slot 3 beside it */
    ico_pad_caps_set(3, &ds);
    CHECK(ico_pad_caps_get(3, &got) && memcmp(&got, &ds, sizeof(got)) == 0, "slot 3 read back");
    CHECK(ico_pad_caps_any_rgb_light(), "a DualSense: a light");
    CHECK(ico_pad_caps_any_axis_trigger(), "a DualSense: axis triggers");
    CHECK(ico_pad_caps_ps5_slots() == (1u << 3), "PS5 slots 0x%x", ico_pad_caps_ps5_slots());
    CHECK(!ico_pad_caps_get(1, &got) && got.type == ICO_SDLPAD_UNKNOWN && !got.rgbLight,
          "slot 1 empty, its record zeroed");

    /* one axis trigger is enough */
    {
        const IcoPadCaps half = caps(ICO_SDLPAD_STANDARD, 0, ICO_PAD_CONN_UNKNOWN,
                                     ICO_PAD_TRIGGER_NONE, ICO_PAD_TRIGGER_AXIS, 0);

        ico_pad_caps_clear(3);
        CHECK(!ico_pad_caps_any_axis_trigger() && !ico_pad_caps_any_rgb_light() &&
                  ico_pad_caps_ps5_slots() == 0,
              "the DualSense closed: its light, triggers and PS5 slot gone");
        ico_pad_caps_set(5, &half);
        CHECK(ico_pad_caps_any_axis_trigger(), "a pad with its right trigger on an axis");
        ico_pad_caps_clear(5);
    }

    /* slot reuse: the slot's next pad replaces the record whole */
    ico_pad_caps_set(1, &ds);
    CHECK(ico_pad_caps_ps5_slots() == (1u << 1), "a DualSense in slot 1");
    ico_pad_caps_clear(1);
    {
        const IcoPadCaps xb = caps(ICO_SDLPAD_XBOXONE, 0, ICO_PAD_CONN_WIRED, ICO_PAD_TRIGGER_AXIS,
                                   ICO_PAD_TRIGGER_AXIS, 1);

        ico_pad_caps_set(1, &xb);
        CHECK(ico_pad_caps_get(1, &got) && got.type == ICO_SDLPAD_XBOXONE && !got.rgbLight &&
                  got.triggerRumble,
              "slot 1 reused by an Xbox One pad");
        CHECK(ico_pad_caps_ps5_slots() == 0 && !ico_pad_caps_any_rgb_light(),
              "nothing of the DualSense left in slot 1");
        /* set again without a clear (a record re-read): replaced too */
        ico_pad_caps_set(1, &ds);
        CHECK(ico_pad_caps_ps5_slots() == (1u << 1) && ico_pad_caps_any_rgb_light(),
              "set over a set: the newer record");
    }

    /* every slot, then out of range */
    for (int i = 0; i < ICO_PAD_CAPS_SLOTS; i++) {
        ico_pad_caps_set(i, &ds);
    }
    CHECK(ico_pad_caps_ps5_slots() == (1u << ICO_PAD_CAPS_SLOTS) - 1u, "every slot: mask 0x%x",
          ico_pad_caps_ps5_slots());
    ico_pad_caps_reset();
    ico_pad_caps_set(-1, &ds);
    ico_pad_caps_set(ICO_PAD_CAPS_SLOTS, &ds);
    ico_pad_caps_set(2, NULL);
    CHECK(none_open() && !ico_pad_caps_any_rgb_light() && ico_pad_caps_ps5_slots() == 0,
          "slots out of range and a NULL record set nothing");
    got.type = 99;
    CHECK(!ico_pad_caps_get(-1, &got) && got.type == 0, "get out of range: 0, zeroed");
    CHECK(!ico_pad_caps_get(ICO_PAD_CAPS_SLOTS, NULL), "get out of range with NULL");
    ico_pad_caps_clear(-1);
    ico_pad_caps_clear(ICO_PAD_CAPS_SLOTS);
    ico_pad_caps_set(0, &pro);
    ico_pad_caps_clear(0);
    CHECK(none_open(), "cleared");
}

/* SDL's type against the real type (a Steam virtual pad reporting PS5),
   and the properties read again after the open */
static void test_real_type_refresh(void)
{
    IcoPadCaps virt = caps(ICO_SDLPAD_PS5, 0, ICO_PAD_CONN_UNKNOWN, ICO_PAD_TRIGGER_AXIS,
                           ICO_PAD_TRIGGER_AXIS, 0);
    IcoPadCaps ds = caps(ICO_SDLPAD_PS5, 0, ICO_PAD_CONN_WIRELESS, ICO_PAD_TRIGGER_AXIS,
                         ICO_PAD_TRIGGER_AXIS, 0);
    IcoPadCaps props, got;
    char buf[128];

    ico_pad_caps_reset();
    virt.realType = ICO_SDLPAD_XBOX360;
    ico_pad_caps_set(0, &virt);
    CHECK(ico_pad_caps_ps5_slots() == 0, "a virtual pad reporting PS5 is not a PS5 slot");
    ico_pad_caps_text(&virt, buf, sizeof buf);
    CHECK(strcmp(buf, "type ps5 (real xbox360), unknown, light none, triggers axis/axis, "
                      "trigger rumble no") == 0,
          "both types in the text: \"%s\"", buf);
    /* the reverse: SDL reports a type other than PS5 for a real DualSense */
    virt.type = ICO_SDLPAD_XBOX360;
    virt.realType = ICO_SDLPAD_PS5;
    ico_pad_caps_set(0, &virt);
    CHECK(ico_pad_caps_ps5_slots() == 1u, "the real type answers: 0x%x", ico_pad_caps_ps5_slots());
    ico_pad_caps_clear(0);

    /* a Bluetooth DualSense whose light shows up after the open */
    ico_pad_caps_set(2, &ds);
    CHECK(!ico_pad_caps_any_rgb_light(), "no light at open");
    memset(&props, 0, sizeof(props));
    props.connection = ICO_PAD_CONN_WIRELESS;
    CHECK(ico_pad_caps_refresh(2, &props) == 0, "nothing changed: 0");
    props.rgbLight = 1;
    props.type = ICO_SDLPAD_UNKNOWN; /* types and triggers are not taken */
    props.trigger[ICO_PAD_CAPS_LEFT] = ICO_PAD_TRIGGER_NONE;
    CHECK(ico_pad_caps_refresh(2, &props) == 1, "the light appeared: 1");
    CHECK(ico_pad_caps_any_rgb_light(), "the light now");
    CHECK(ico_pad_caps_get(2, &got) && got.type == ICO_SDLPAD_PS5 &&
              got.realType == ICO_SDLPAD_PS5 &&
              got.trigger[ICO_PAD_CAPS_LEFT] == ICO_PAD_TRIGGER_AXIS,
          "types and triggers kept");
    CHECK(ico_pad_caps_refresh(2, &props) == 0, "again: no change");
    props.connection = ICO_PAD_CONN_WIRED;
    CHECK(ico_pad_caps_refresh(2, &props) == 1, "the connection changed: 1");
    props.triggerRumble = 1;
    CHECK(ico_pad_caps_refresh(2, &props) == 1 && ico_pad_caps_get(2, &got) && got.triggerRumble,
          "trigger rumble changed: 1");
    CHECK(ico_pad_caps_refresh(3, &props) == 0 && !ico_pad_caps_get(3, NULL),
          "an empty slot: 0, still empty");
    CHECK(ico_pad_caps_refresh(-1, &props) == 0 &&
              ico_pad_caps_refresh(ICO_PAD_CAPS_SLOTS, &props) == 0 &&
              ico_pad_caps_refresh(2, NULL) == 0,
          "out of range, NULL: 0");
    ico_pad_caps_reset();
}

static void test_text(void)
{
    char buf[128];
    const IcoPadCaps ds = caps(ICO_SDLPAD_PS5, 1, ICO_PAD_CONN_WIRELESS, ICO_PAD_TRIGGER_AXIS,
                               ICO_PAD_TRIGGER_AXIS, 0);
    const IcoPadCaps jc = caps(ICO_SDLPAD_NINTENDO_SWITCH_JOYCON_PAIR, 0, ICO_PAD_CONN_UNKNOWN,
                               ICO_PAD_TRIGGER_BUTTON, ICO_PAD_TRIGGER_NONE, 1);
    static const char kDs[] =
        "type ps5, wireless, light rgb, triggers axis/axis, trigger rumble no";
    int n;

    n = ico_pad_caps_text(&ds, buf, sizeof buf);
    CHECK(strcmp(buf, kDs) == 0 && n == (int)strlen(kDs), "DualSense text \"%s\"", buf);
    ico_pad_caps_text(&jc, buf, sizeof buf);
    CHECK(
        strcmp(buf,
               "type joycon_pair, unknown, light none, triggers button/none, trigger rumble yes") ==
            0,
        "Joy-Con pair text \"%s\"", buf);
    ico_pad_caps_text(NULL, buf, sizeof buf);
    CHECK(strcmp(buf, "type unknown, unknown, light none, triggers none/none, trigger rumble no") ==
              0,
          "no record: \"%s\"", buf);
    /* a short buffer: cut, terminated, the full length returned */
    memset(buf, 'x', sizeof buf);
    n = ico_pad_caps_text(&ds, buf, 9);
    CHECK(strcmp(buf, "type ps5") == 0 && n == (int)strlen(kDs), "cut to 9: \"%s\" %d", buf, n);
    CHECK(ico_pad_caps_text(&ds, NULL, 0) == (int)strlen(kDs), "NULL buffer: the length");
    /* out-of-range values named "?" */
    {
        const IcoPadCaps bad = caps(77, 0, 9, -1, 3, 0);

        ico_pad_caps_text(&bad, buf, sizeof buf);
        CHECK(strcmp(buf, "type ?, ?, light none, triggers ?/?, trigger rumble no") == 0,
              "out of range: \"%s\"", buf);
    }
    CHECK(strcmp(ico_pad_caps_connection_name(ICO_PAD_CONN_WIRED), "wired") == 0 &&
              strcmp(ico_pad_caps_trigger_name(ICO_PAD_TRIGGER_BUTTON), "button") == 0,
          "the names");
}

static void test_fake(void)
{
    IcoPadCaps got;

    /* the environment's fake, read at the first call after a reset */
    set_env(ICO_PAD_CAPS_FAKE_ENV, "ps5+light+axis+wireless,xboxone+axis+rumble+wired");
    ico_pad_caps_reset();
    CHECK(ico_pad_caps_ps5_slots() == 1u, "the fake's DualSense in slot 0: 0x%x",
          ico_pad_caps_ps5_slots());
    CHECK(ico_pad_caps_any_rgb_light() && ico_pad_caps_any_axis_trigger(), "light and axis");
    CHECK(ico_pad_caps_get(0, &got) && got.connection == ICO_PAD_CONN_WIRELESS &&
              got.trigger[ICO_PAD_CAPS_LEFT] == ICO_PAD_TRIGGER_AXIS && !got.triggerRumble,
          "slot 0 as named");
    CHECK(ico_pad_caps_get(1, &got) && got.type == ICO_SDLPAD_XBOXONE && got.triggerRumble &&
              got.connection == ICO_PAD_CONN_WIRED && !got.rgbLight,
          "slot 1 as named");
    CHECK(!ico_pad_caps_get(2, NULL), "slot 2 empty");
    /* a real open replaces the fake pad in its slot */
    {
        const IcoPadCaps pro = caps(ICO_SDLPAD_NINTENDO_SWITCH_PRO, 0, ICO_PAD_CONN_WIRED,
                                    ICO_PAD_TRIGGER_BUTTON, ICO_PAD_TRIGGER_BUTTON, 0);

        ico_pad_caps_set(0, &pro);
        CHECK(ico_pad_caps_ps5_slots() == 0 && !ico_pad_caps_any_rgb_light(),
              "the fake DualSense replaced by an opened pad");
    }

    /* the fake read before a set: the set's slot is not overwritten by it */
    set_env(ICO_PAD_CAPS_FAKE_ENV, "light");
    ico_pad_caps_reset();
    {
        const IcoPadCaps xb = caps(ICO_SDLPAD_XBOXONE, 0, ICO_PAD_CONN_WIRED, ICO_PAD_TRIGGER_AXIS,
                                   ICO_PAD_TRIGGER_AXIS, 0);

        ico_pad_caps_set(0, &xb);
        CHECK(ico_pad_caps_get(0, &got) && got.type == ICO_SDLPAD_XBOXONE && !got.rgbLight,
              "a set as the first call keeps its record");
    }

    /* each of the three later packages' cases alone */
    set_env(ICO_PAD_CAPS_FAKE_ENV, NULL);
    ico_pad_caps_reset();
    CHECK(none_open() && !ico_pad_caps_any_rgb_light(), "no fake: no pad");
    CHECK(ico_pad_caps_apply_fake("light") == 1 && ico_pad_caps_any_rgb_light() &&
              !ico_pad_caps_any_axis_trigger() && ico_pad_caps_ps5_slots() == 0,
          "a pad with a light alone");
    CHECK(ico_pad_caps_apply_fake("axis") == 1 && !ico_pad_caps_any_rgb_light() &&
              ico_pad_caps_any_axis_trigger(),
          "a pad with axis triggers alone (the light pad gone)");
    CHECK(ico_pad_caps_apply_fake("button") == 1 && !ico_pad_caps_any_axis_trigger(),
          "a pad with button triggers");
    CHECK(ico_pad_caps_apply_fake("ps5") == 1 && ico_pad_caps_ps5_slots() == 1u &&
              !ico_pad_caps_any_rgb_light(),
          "a PS5 pad, nothing else named");
    CHECK(ico_pad_caps_apply_fake(",ps5,,") == 1 && ico_pad_caps_ps5_slots() == 1u,
          "empty pads skipped");
    CHECK(ico_pad_caps_apply_fake("ps4+lamp++light,ps5") == 2 && ico_pad_caps_ps5_slots() == 2u &&
              ico_pad_caps_any_rgb_light(),
          "an unknown word ignored, its pad kept");
    CHECK(ico_pad_caps_apply_fake("ps5+real_xbox360,real_ps5+xboxone") == 2 &&
              ico_pad_caps_ps5_slots() == 2u && ico_pad_caps_get(0, &got) &&
              got.type == ICO_SDLPAD_PS5 && got.realType == ICO_SDLPAD_XBOX360,
          "real_: the real type; only slot 1 is a DualSense");
    CHECK(ico_pad_caps_apply_fake("ps4") == 1 && ico_pad_caps_get(0, &got) &&
              got.realType == ICO_SDLPAD_PS4,
          "without real_: the real type is the type");
    CHECK(ico_pad_caps_apply_fake("ps5,ps5,ps5,ps5,ps5,ps5,ps5,ps5,ps5,ps5") ==
                  ICO_PAD_CAPS_SLOTS &&
              ico_pad_caps_ps5_slots() == (1u << ICO_PAD_CAPS_SLOTS) - 1u,
          "at most a pad a slot");
    CHECK(ico_pad_caps_apply_fake(NULL) == 0 && none_open(), "NULL: every slot cleared");
    CHECK(ico_pad_caps_apply_fake("") == 0 && none_open(), "\"\": none");
    ico_pad_caps_reset();
}

/* the summary's controller field (window_host.c log_summary): four fake
   pads with long names, each record "<name> (<capabilities>)" as the
   summary builds it; joined whole or not at all, the ones left out counted,
   and the summary's fields after it never cut */
#define SUMMARY_MAX 2048 /* diag_host.h ICO_DIAG_SUMMARY_MAX_BYTES */
#define PADS_CAP 448     /* window_host.c log_summary's pads[] */

static void check_joined(const char *out, const char *const *rec, int count, int written, size_t n,
                         const char *what)
{
    char want[2048];
    size_t used = 0;

    want[0] = '\0';
    for (int i = 0; i < written; i++) {
        used += (size_t)snprintf(want + used, sizeof(want) - used, "%s%s", i ? ", " : "", rec[i]);
    }
    if (written < count) {
        if (written > 0) {
            snprintf(want + used, sizeof(want) - used,
                     " (and %d more: their input: gamepad slot lines)", count - written);
        } else {
            snprintf(want + used, sizeof(want) - used,
                     "%d controllers (their input: gamepad slot lines)", count - written);
        }
    }
    CHECK(strcmp(out, want) == 0,
          "%s: whole records, the rest counted:\n  got  \"%s\"\n  want \"%s\"", what, out, want);
    CHECK(strlen(out) < n, "%s: within %zu bytes (%zu)", what, n, strlen(out));
}

static void test_summary_join(void)
{
    static const char *const kNames[4] = {
        "Sony Interactive Entertainment DualSense Wireless Controller (Bluetooth, second unit)",
        "Microsoft Xbox Series X|S Wireless Controller via the Xbox Wireless Adapter for Windows",
        "Nintendo Switch Pro Controller connected through a third-party USB adapter, left port",
        "8BitDo Ultimate 2 Wireless Controller for Windows and Android in its 2.4G mode, unit 4"};
    char rec[4][320];
    const char *recs[4];
    char out[PADS_CAP];
    size_t total = 0;
    int written;

    CHECK(ico_pad_caps_apply_fake("ps5+light+axis+wireless,xboxone+axis+rumble,switch_pro+button,"
                                  "standard+axis+wired") == 4,
          "four fake pads");
    for (int i = 0; i < 4; i++) {
        IcoPadCaps c;
        char caps[128];

        CHECK(ico_pad_caps_get(i, &c) == 1, "slot %d", i);
        ico_pad_caps_text(&c, caps, sizeof caps);
        snprintf(rec[i], sizeof rec[i], "%s (%s)", kNames[i], caps);
        recs[i] = rec[i];
        total += strlen(rec[i]) + (i ? 2 : 0);
    }
    CHECK(total > PADS_CAP, "the four records (%zu bytes) are more than the field's %d", total,
          PADS_CAP);
    /* the field's own cap */
    written = ico_pad_caps_join(out, sizeof out, recs, 4);
    CHECK(written >= 1 && written < 4, "448 bytes: %d whole records", written);
    check_joined(out, recs, 4, written, sizeof out, "448 bytes");
    /* every room from the least up: never a record cut */
    for (size_t n = ICO_PAD_CAPS_JOIN_MIN; n <= sizeof out; n++) {
        written = ico_pad_caps_join(out, n, recs, 4);
        check_joined(out, recs, 4, written, n, "a room");
    }
    CHECK(ico_pad_caps_join(out, ICO_PAD_CAPS_JOIN_MIN, recs, 4) == 0 &&
              strcmp(out, "4 controllers (their input: gamepad slot lines)") == 0,
          "the least room: the count alone (%s)", out);
    CHECK(ico_pad_caps_join(out, ICO_PAD_CAPS_JOIN_MIN - 1, recs, 4) == 0 && out[0] == '\0',
          "below the least: nothing");
    CHECK(ico_pad_caps_join(out, sizeof out, recs, 1) == 1 && strcmp(out, rec[0]) == 0,
          "one pad: its record");
    CHECK(ico_pad_caps_join(out, sizeof out, recs, 0) == 0 && out[0] == '\0', "no pad: empty");

    /* in the summary: whatever the other fields take (up to the longest a
       device has logged, rhi_device_table_test's 1887 bytes, and past it),
       the fields after the controllers end the line whole, with the disc's
       name still to come (95 bytes for "not mounted yet") */
    for (size_t before = 0; before <= 1960; before += 7) {
        static char summary[SUMMARY_MAX];
        static char head[SUMMARY_MAX];
        const char *tail =
            "; disc not mounted yet; portable; audio clock 48000 Hz; drives C: data, "
            "saves";
        const size_t grow = 95 - strlen("not mounted yet");
        size_t rest, room;
        int k;

        memset(head, 'x', before);
        head[before] = '\0';
        rest = before + strlen("; controller ") + strlen(tail);
        room = ico_pad_caps_summary_room(SUMMARY_MAX, rest, grow, PADS_CAP);
        written = ico_pad_caps_join(out, room, recs, 4);
        k = snprintf(summary, sizeof summary, "%s; controller %s%s", head, out, tail);
        if (rest + ICO_PAD_CAPS_JOIN_MIN + grow < SUMMARY_MAX) {
            CHECK(k >= 0 && (size_t)k + grow < SUMMARY_MAX,
                  "%zu bytes before: the summary (%d) and the disc's growth (%zu) fit", before, k,
                  grow);
            CHECK(strstr(summary, tail) != NULL &&
                      strcmp(summary + strlen(summary) - strlen(tail), tail) == 0,
                  "%zu bytes before: the fields after the controllers whole", before);
        }
        check_joined(out, recs, 4, written, room, "in the summary");
    }
    ico_pad_caps_reset();
}

int main(void)
{
    set_env(ICO_PAD_CAPS_FAKE_ENV, NULL);
    test_set_clear_queries();
    test_real_type_refresh();
    test_text();
    test_fake();
    test_summary_join();
    if (s_fail) {
        fprintf(stderr, "pad_caps_test: %d failures\n", s_fail);
        return 1;
    }
    printf("pad_caps_test: ok\n");
    return 0;
}
