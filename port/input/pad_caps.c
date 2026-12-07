/*
 * port/input/pad_caps.c
 *
 * What each connected controller can do (pad_caps.h): the per-slot records
 * input_sdl.c fills when it opens a pad, the any-pad queries the Settings
 * rows and the light and trigger senders read, the log's text form, and the
 * ICO_PAD_FAKE test fake.  No SDL.  Everything runs on the window thread
 * (input_sdl.c's events and vsync step, the menus' tick between pumps), as
 * ico_input_sdl_touch_present's flag does.
 */
#include "pad_caps.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pad_kind.h"

static IcoPadCaps s_caps[ICO_PAD_CAPS_SLOTS];
static unsigned char s_open[ICO_PAD_CAPS_SLOTS];
static int s_fakeRead; /* ICO_PAD_FAKE read (at the first call after a start or a reset) */

/* the fake, read once: before the first record is set, so a pad opened
   after it replaces the fake one in its slot */
static void fake_once(void)
{
    const char *e;
    int n;

    if (s_fakeRead) {
        return;
    }
    s_fakeRead = 1;
    e = getenv(ICO_PAD_CAPS_FAKE_ENV);
    if (e == NULL || e[0] == '\0') {
        return;
    }
    n = ico_pad_caps_apply_fake(e);
    fprintf(stderr, "input: %s=%s: %d pad%s faked from slot 0\n", ICO_PAD_CAPS_FAKE_ENV, e, n,
            n == 1 ? "" : "s");
}

static int slot_ok(int slot)
{
    return slot >= 0 && slot < ICO_PAD_CAPS_SLOTS;
}

void ico_pad_caps_set(int slot, const IcoPadCaps *caps)
{
    fake_once();
    if (!slot_ok(slot) || caps == NULL) {
        return;
    }
    s_caps[slot] = *caps;
    s_open[slot] = 1;
}

void ico_pad_caps_clear(int slot)
{
    fake_once();
    if (!slot_ok(slot)) {
        return;
    }
    memset(&s_caps[slot], 0, sizeof(s_caps[slot]));
    s_open[slot] = 0;
}

int ico_pad_caps_get(int slot, IcoPadCaps *out)
{
    fake_once();
    if (!slot_ok(slot) || !s_open[slot]) {
        if (out != NULL) {
            memset(out, 0, sizeof(*out));
        }
        return 0;
    }
    if (out != NULL) {
        *out = s_caps[slot];
    }
    return 1;
}

int ico_pad_caps_any_rgb_light(void)
{
    fake_once();
    for (int i = 0; i < ICO_PAD_CAPS_SLOTS; i++) {
        if (s_open[i] && s_caps[i].rgbLight) {
            return 1;
        }
    }
    return 0;
}

int ico_pad_caps_any_axis_trigger(void)
{
    fake_once();
    for (int i = 0; i < ICO_PAD_CAPS_SLOTS; i++) {
        if (s_open[i] && (s_caps[i].trigger[ICO_PAD_CAPS_LEFT] == ICO_PAD_TRIGGER_AXIS ||
                          s_caps[i].trigger[ICO_PAD_CAPS_RIGHT] == ICO_PAD_TRIGGER_AXIS)) {
            return 1;
        }
    }
    return 0;
}

unsigned int ico_pad_caps_ps5_slots(void)
{
    unsigned int mask = 0;

    fake_once();
    for (int i = 0; i < ICO_PAD_CAPS_SLOTS; i++) {
        if (s_open[i] && s_caps[i].realType == ICO_SDLPAD_PS5) {
            mask |= 1u << i;
        }
    }
    return mask;
}

const char *ico_pad_caps_connection_name(int connection)
{
    static const char *const kName[ICO_PAD_CONN_COUNT] = {"unknown", "wired", "wireless"};
    return connection >= 0 && connection < ICO_PAD_CONN_COUNT ? kName[connection] : "?";
}

const char *ico_pad_caps_trigger_name(int trigger)
{
    static const char *const kName[ICO_PAD_TRIGGER_COUNT] = {"none", "button", "axis"};
    return trigger >= 0 && trigger < ICO_PAD_TRIGGER_COUNT ? kName[trigger] : "?";
}

int ico_pad_caps_text(const IcoPadCaps *caps, char *out, size_t n)
{
    IcoPadCaps none;
    char real[32] = "";

    if (caps == NULL) {
        memset(&none, 0, sizeof(none));
        caps = &none;
    }
    if (out == NULL) {
        n = 0;
    }
    if (caps->realType != caps->type) {
        snprintf(real, sizeof real, " (real %s)", ico_pad_sdl_type_name(caps->realType));
    }
    return snprintf(out, n, "type %s%s, %s, light %s, triggers %s/%s, trigger rumble %s",
                    ico_pad_sdl_type_name(caps->type), real,
                    ico_pad_caps_connection_name(caps->connection), caps->rgbLight ? "rgb" : "none",
                    ico_pad_caps_trigger_name(caps->trigger[ICO_PAD_CAPS_LEFT]),
                    ico_pad_caps_trigger_name(caps->trigger[ICO_PAD_CAPS_RIGHT]),
                    caps->triggerRumble ? "yes" : "no");
}

int ico_pad_caps_refresh(int slot, const IcoPadCaps *props)
{
    IcoPadCaps *c;

    fake_once();
    if (!slot_ok(slot) || props == NULL || !s_open[slot]) {
        return 0;
    }
    c = &s_caps[slot];
    if (c->rgbLight == props->rgbLight && c->triggerRumble == props->triggerRumble &&
        c->connection == props->connection) {
        return 0;
    }
    c->rgbLight = props->rgbLight;
    c->triggerRumble = props->triggerRumble;
    c->connection = props->connection;
    return 1;
}

void ico_pad_caps_reset(void)
{
    memset(s_caps, 0, sizeof(s_caps));
    memset(s_open, 0, sizeof(s_open));
    s_fakeRead = 0;
}

/* one word of a fake pad onto c; 0 for a word it does not know */
static int fake_word(IcoPadCaps *c, const char *w, size_t len, int *realNamed)
{
    char word[32];

    if (len == 0 || len >= sizeof(word)) {
        return len == 0;
    }
    memcpy(word, w, len);
    word[len] = '\0';
    if (strcmp(word, "light") == 0) {
        c->rgbLight = 1;
    } else if (strcmp(word, "axis") == 0 || strcmp(word, "button") == 0) {
        const int t = word[0] == 'a' ? ICO_PAD_TRIGGER_AXIS : ICO_PAD_TRIGGER_BUTTON;

        c->trigger[ICO_PAD_CAPS_LEFT] = c->trigger[ICO_PAD_CAPS_RIGHT] = t;
    } else if (strcmp(word, "wired") == 0) {
        c->connection = ICO_PAD_CONN_WIRED;
    } else if (strcmp(word, "wireless") == 0) {
        c->connection = ICO_PAD_CONN_WIRELESS;
    } else if (strcmp(word, "rumble") == 0) {
        c->triggerRumble = 1;
    } else {
        /* "real_<type>": the real type, where it differs (a Steam virtual
           pad); else the type both are */
        const int real = strncmp(word, "real_", 5) == 0;
        const char *name = real ? word + 5 : word;

        for (int t = 0; t < ICO_SDLPAD_COUNT; t++) {
            if (strcmp(name, ico_pad_sdl_type_name(t)) == 0) {
                if (real) {
                    c->realType = t;
                    *realNamed = 1;
                } else {
                    c->type = t;
                }
                return 1;
            }
        }
        return 0;
    }
    return 1;
}

int ico_pad_caps_apply_fake(const char *spec)
{
    int n = 0;

    s_fakeRead = 1; /* the environment's is not read over this one */
    memset(s_caps, 0, sizeof(s_caps));
    memset(s_open, 0, sizeof(s_open));
    if (spec == NULL) {
        return 0;
    }
    for (const char *p = spec; *p != '\0' && n < ICO_PAD_CAPS_SLOTS;) {
        const size_t padLen = strcspn(p, ",");
        IcoPadCaps c;
        int realNamed = 0;

        memset(&c, 0, sizeof(c));
        for (size_t at = 0; at < padLen;) {
            const size_t wl = strcspn(p + at, "+,");

            if (!fake_word(&c, p + at, wl, &realNamed)) {
                fprintf(stderr,
                        "input: %s: \"%.*s\" is not a known word (light, axis, button, "
                        "wired, wireless, rumble, a type name, real_ and a type name); ignored\n",
                        ICO_PAD_CAPS_FAKE_ENV, (int)wl, p + at);
            }
            at += wl + (p[at + wl] == '+');
        }
        if (!realNamed) {
            c.realType = c.type;
        }
        if (padLen > 0) {
            s_caps[n] = c;
            s_open[n] = 1;
            n++;
        }
        p += padLen + (p[padLen] == ',');
    }
    return n;
}

/* the left-out note: after `written` records, `left` more */
static size_t join_note(char *out, size_t n, int written, int left)
{
    const int k = written > 0
                      ? snprintf(out, n, " (and %d more: their input: gamepad slot lines)", left)
                      : snprintf(out, n, "%d controllers (their input: gamepad slot lines)", left);

    return k > 0 ? (size_t)k : 0;
}

int ico_pad_caps_join(char *out, size_t n, const char *const *rec, int count)
{
    char note[ICO_PAD_CAPS_JOIN_MIN];
    size_t used = 0;
    int i;

    if (out == NULL || n == 0) {
        return 0;
    }
    out[0] = '\0';
    if (n < ICO_PAD_CAPS_JOIN_MIN || rec == NULL || count <= 0) {
        return 0;
    }
    for (i = 0; i < count; i++) {
        const char *r = rec[i] != NULL ? rec[i] : "";
        const size_t sep = i > 0 ? 2 : 0;
        const size_t len = strlen(r);
        /* this record whole, and the note for any after it */
        const size_t after =
            i + 1 < count ? join_note(note, sizeof(note), i + 1, count - i - 1) : 0;

        if (used + sep + len + after + 1 > n) {
            break;
        }
        memcpy(out + used, ", ", sep);
        memcpy(out + used + sep, r, len);
        used += sep + len;
        out[used] = '\0';
    }
    if (i < count) {
        const size_t k = join_note(note, sizeof(note), i, count - i);

        if (used + k + 1 <= n) {
            memcpy(out + used, note, k + 1);
        }
    }
    return i;
}

size_t ico_pad_caps_summary_room(size_t summary_max, size_t rest, size_t grow, size_t cap)
{
    size_t room = summary_max > rest + grow + 1 ? summary_max - rest - grow - 1 : 0;

    /* the field's NUL is the summary's own: room + 1 bytes of buffer */
    room += 1;
    if (room > cap) {
        room = cap;
    }
    return room < ICO_PAD_CAPS_JOIN_MIN ? ICO_PAD_CAPS_JOIN_MIN : room;
}
