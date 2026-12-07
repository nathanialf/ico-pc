/*
 * port/input/trigger_feel.c
 *
 * The resistance step on a DualSense's staged trigger (trigger_feel.h): the
 * 47-byte packet, the change-only sending per slot, the clear at close and
 * the rumble's re-send after a packet. No SDL.
 */
#include "trigger_feel.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "pad_kind.h"

/* the layout SDL 3.4.18 and Linux both have (DS5EffectsState_t,
   dualsense_output_report_common): 47 bytes, the right trigger's block at
   10, the left's at 21 */
_Static_assert(sizeof(IcoDsEffects) == ICO_DS_EFFECTS_SIZE, "the DualSense effects block");
_Static_assert(offsetof(IcoDsEffects, enable1) == 0, "valid flags 0");
_Static_assert(offsetof(IcoDsEffects, enable2) == 1, "valid flags 1");
_Static_assert(offsetof(IcoDsEffects, rumbleRight) == 2, "rumble right");
_Static_assert(offsetof(IcoDsEffects, audioMute) == 9, "audio mute");
_Static_assert(offsetof(IcoDsEffects, rightTrigger) == 10, "right trigger block");
_Static_assert(offsetof(IcoDsEffects, leftTrigger) == 21, "left trigger block");
_Static_assert(offsetof(IcoDsEffects, unknown1) == 32, "bytes 32..37");
_Static_assert(offsetof(IcoDsEffects, enable3) == 38, "valid flags 2");
_Static_assert(offsetof(IcoDsEffects, ledAnim) == 41, "light animation");
_Static_assert(offsetof(IcoDsEffects, padLights) == 43, "player lights");
_Static_assert(offsetof(IcoDsEffects, ledRed) == 44, "light bar red");
_Static_assert(offsetof(IcoDsEffects, ledBlue) == 46, "light bar blue");
_Static_assert(ICO_TRIGGER_FEEL_START_ZONE >= 2 && ICO_TRIGGER_FEEL_START_ZONE <= 7,
               "the Weapon effect starts in zone 2..7");
_Static_assert(ICO_TRIGGER_FEEL_END_ZONE > ICO_TRIGGER_FEEL_START_ZONE &&
                   ICO_TRIGGER_FEEL_END_ZONE <= 8,
               "the Weapon effect ends after its start, in zone 8 at most");
_Static_assert(ICO_TRIGGER_FEEL_STRENGTH >= 1 &&
                   ICO_TRIGGER_FEEL_STRENGTH <= ICO_TRIGGER_FEEL_STRENGTH_MAX,
               "strength 1..8 (0 would be no effect)");

/* one trigger's 11 bytes */
static void block(uint8_t *b, int effect)
{
    const unsigned zones = (1u << ICO_TRIGGER_FEEL_START_ZONE) | (1u << ICO_TRIGGER_FEEL_END_ZONE);

    memset(b, 0, 11);
    if (effect == ICO_TRIGGER_FEEL_STEP) {
        b[0] = ICO_DS_TRIGGER_WEAPON;
        b[1] = (uint8_t)(zones & 0xFFu); /* the zone mask, little endian */
        b[2] = (uint8_t)(zones >> 8);
        b[3] = (uint8_t)(ICO_TRIGGER_FEEL_STRENGTH - 1);
    } else {
        b[0] = ICO_DS_TRIGGER_OFF;
    }
}

static int valid(int e)
{
    return e == ICO_TRIGGER_FEEL_CLEAR || e == ICO_TRIGGER_FEEL_STEP || e == ICO_TRIGGER_FEEL_KEEP;
}

int ico_trigger_feel_packet(int left, int right, IcoDsEffects *out)
{
    if (out == NULL) {
        return 0;
    }
    memset(out, 0, sizeof(*out));
    if (!valid(left) || !valid(right) ||
        (left == ICO_TRIGGER_FEEL_KEEP && right == ICO_TRIGGER_FEEL_KEEP)) {
        return 0;
    }
    if (right != ICO_TRIGGER_FEEL_KEEP) {
        out->enable1 |= ICO_DS_ENABLE_RIGHT_TRIGGER;
        block(out->rightTrigger, right);
    }
    if (left != ICO_TRIGGER_FEEL_KEEP) {
        out->enable1 |= ICO_DS_ENABLE_LEFT_TRIGGER;
        block(out->leftTrigger, left);
    }
    return 1;
}

int ico_trigger_feel_is_dualsense(int realType, unsigned int vendor)
{
    return realType == ICO_SDLPAD_PS5 && vendor == ICO_TRIGGER_FEEL_SONY_VENDOR;
}

static const char *effect_name(int e)
{
    return e == ICO_TRIGGER_FEEL_STEP ? "resistance from about 22 % of the pull, giving way at "
                                        "about 89 %"
                                      : "no resistance";
}

int ico_trigger_feel_text(char *out, size_t n, int slot, int connection, int left, int right,
                          int sent, const char *why)
{
    char tmp[1];
    char what[256];

    if (out == NULL || n == 0) {
        out = tmp;
        n = 0;
    }
    if (left != ICO_TRIGGER_FEEL_KEEP && right != ICO_TRIGGER_FEEL_KEEP && left == right) {
        snprintf(what, sizeof(what), "both triggers: %s", effect_name(left));
    } else if (left != ICO_TRIGGER_FEEL_KEEP && right != ICO_TRIGGER_FEEL_KEEP) {
        snprintf(what, sizeof(what), "left trigger: %s; right trigger: %s", effect_name(left),
                 effect_name(right));
    } else {
        const int k = left != ICO_TRIGGER_FEEL_KEEP ? left : right;

        snprintf(what, sizeof(what), "%s trigger: %s",
                 left != ICO_TRIGGER_FEEL_KEEP ? "left" : "right", effect_name(k));
    }
    if (sent) {
        return snprintf(out, n, "gamepad slot %d (DualSense, %s): sent (%s, strength %d of %d)",
                        slot, ico_pad_caps_connection_name(connection), what,
                        ICO_TRIGGER_FEEL_STRENGTH, ICO_TRIGGER_FEEL_STRENGTH_MAX);
    }
    return snprintf(out, n,
                    "gamepad slot %d (DualSense, %s): refused (%s): no resistance step on this "
                    "pad until it reconnects",
                    slot, ico_pad_caps_connection_name(connection),
                    why != NULL && why[0] != '\0' ? why : "no reason given");
}

static IcoTriggerFeelSlot *slot_of(IcoTriggerFeel *f, int slot)
{
    return f != NULL && slot >= 0 && slot < ICO_PAD_CAPS_SLOTS ? &f->slot[slot] : NULL;
}

int ico_trigger_feel_step(IcoTriggerFeel *f, int slot, const IcoTriggerFeelPad *pad,
                          IcoTriggerFeelSend send, void *ctx)
{
    IcoTriggerFeelSlot *s = slot_of(f, slot);
    IcoDsEffects e;
    int change[2], want[2], ds, ok;
    char why[160], text[384];

    if (s == NULL || pad == NULL || send == NULL) {
        return 0;
    }
    if (!pad->open) {
        memset(s, 0, sizeof(*s)); /* its close released it */
        return 0;
    }
    ds = ico_trigger_feel_is_dualsense(pad->realType, pad->vendor);
    if (!ds && !s->said && (pad->full[0] || pad->full[1]) &&
        (pad->type == ICO_SDLPAD_PS5 || pad->realType == ICO_SDLPAD_PS5)) {
        /* reports PS5 but is not one the step can be sent to: say why once */
        s->said = 1;
        fprintf(stderr,
                "input: trigger resistance: gamepad slot %d (type %s, real type %s, vendor "
                "%04X): not a Sony DualSense (a Steam Input stand-in or another maker's pad), "
                "no resistance step; the full pull still works\n",
                slot, ico_pad_sdl_type_name(pad->type), ico_pad_sdl_type_name(pad->realType),
                pad->vendor);
    }
    if (s->refused) {
        return 0;
    }
    for (int k = 0; k < 2; k++) {
        want[k] = ds && pad->full[k] ? ICO_TRIGGER_FEEL_STEP : ICO_TRIGGER_FEEL_CLEAR;
        change[k] = want[k] == s->sent[k] || (want[k] == ICO_TRIGGER_FEEL_CLEAR &&
                                              s->sent[k] == ICO_TRIGGER_FEEL_UNSENT)
                        ? ICO_TRIGGER_FEEL_KEEP
                        : want[k];
    }
    if (!ico_trigger_feel_packet(change[0], change[1], &e)) {
        return 0; /* nothing changed */
    }
    why[0] = '\0';
    ok = send(ctx, slot, &e, why, sizeof(why));
    if (!s->said || !ok) {
        s->said = 1;
        ico_trigger_feel_text(text, sizeof(text), slot, pad->connection, change[0], change[1], ok,
                              why);
        fprintf(stderr, "input: trigger resistance: %s\n", text);
    }
    if (!ok) {
        s->refused = 1;
        return 0;
    }
    for (int k = 0; k < 2; k++) {
        if (change[k] != ICO_TRIGGER_FEEL_KEEP) {
            s->sent[k] = (unsigned char)change[k];
        }
    }
    s->owed = 1;
    return 1;
}

int ico_trigger_feel_release(IcoTriggerFeel *f, int slot, IcoTriggerFeelSend send, void *ctx)
{
    IcoTriggerFeelSlot *s = slot_of(f, slot);
    IcoDsEffects e;
    int left, right, ok = 0;

    if (s == NULL) {
        return 0;
    }
    left = s->sent[0] == ICO_TRIGGER_FEEL_STEP ? ICO_TRIGGER_FEEL_CLEAR : ICO_TRIGGER_FEEL_KEEP;
    right = s->sent[1] == ICO_TRIGGER_FEEL_STEP ? ICO_TRIGGER_FEEL_CLEAR : ICO_TRIGGER_FEEL_KEEP;
    if (send != NULL && ico_trigger_feel_packet(left, right, &e)) {
        char why[160] = "";

        ok = send(ctx, slot, &e, why, sizeof(why));
        if (!ok) {
            fprintf(stderr,
                    "input: trigger resistance: gamepad slot %d: the step could not be cleared "
                    "(%s); a pad still on keeps it until it is turned off\n",
                    slot, why[0] != '\0' ? why : "no reason given");
        }
    }
    memset(s, 0, sizeof(*s));
    return ok;
}

/* v with one low bit changed, never 0, never the value handed last time;
   the top 8 bits (what the DualSense driver sends) unchanged */
static unsigned short nudge(unsigned short v, unsigned short last)
{
    for (unsigned b = 1; b < 0x100u; b <<= 1) {
        const unsigned short x = (unsigned short)(v ^ b);

        if (x != 0 && x != last) {
            return x;
        }
    }
    return v;
}

int ico_trigger_feel_rumble_take(IcoTriggerFeel *f, int slot, unsigned short *high,
                                 unsigned short *low)
{
    IcoTriggerFeelSlot *s = slot_of(f, slot);
    int owed;

    if (s == NULL || high == NULL || low == NULL) {
        return 0;
    }
    owed = s->owed;
    s->owed = 0;
    if (!owed || (*high == 0 && *low == 0)) {
        return 0;
    }
    if (*low != 0) {
        *low = nudge(*low, s->lastLow);
        s->lastLow = *low;
    } else {
        *high = nudge(*high, s->lastHigh);
        s->lastHigh = *high;
    }
    return 1;
}
