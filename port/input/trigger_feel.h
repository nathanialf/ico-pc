/*
 * port/input/trigger_feel.h
 *
 * The resistance step on a DualSense's staged trigger: with [input]
 * trigger_stages on and a full pull (lefttrigger_full / righttrigger_full)
 * bound, that trigger of a Sony DualSense pushes back from about 22 % of
 * its travel and gives way at about 89 %, the "Weapon" trigger effect sent
 * with SDL_SendGamepadEffect.  No row and no key: it follows Trigger
 * stages.  Nothing here calls SDL: input_sdl.c hands each slot's state to
 * ico_trigger_feel_step with a sender, so the tests drive it with a fake.
 *
 * The packet is the pad's 47-byte effects block (SDL 3.4.18
 * src/joystick/hidapi/SDL_hidapi_ps5.c DS5EffectsState_t; the same 47 bytes
 * as Linux hid-playstation.c dualsense_output_report_common): SDL copies
 * the bytes as they are behind the report id (USB) or the Bluetooth header
 * and adds the CRC itself.  Only the trigger enable bits are set (byte 0:
 * 0x04 right, 0x08 left), so the light bar, the player lights, the audio
 * and the microphone light are left alone.
 *
 * Sent only when the wanted effect of a trigger changes, never again
 * while it stays: SDL's driver treats byte 0's low bits as the rumble mode
 * and the Linux driver as an update flag, so a trigger packet may stop a
 * running rumble.  After each packet the slot owes the rumble a re-send
 * (ico_trigger_feel_rumble_take, called by input_sdl.c's send_rumble).
 * Cleared (mode 0x05) when the option goes off, the full pull is unbound,
 * the pad closes and at exit: SDL resets nothing on a pad by itself, and
 * a crash leaves the step on until the pad is turned off.
 */
#ifndef ICO_PORT_INPUT_TRIGGER_FEEL_H
#define ICO_PORT_INPUT_TRIGGER_FEEL_H

#include <stddef.h>
#include <stdint.h>

#include "pad_caps.h"

/* the effects block SDL_SendGamepadEffect takes for a DualSense */
#define ICO_DS_EFFECTS_SIZE 47
/* byte 0's trigger enable bits */
#define ICO_DS_ENABLE_RIGHT_TRIGGER 0x04u
#define ICO_DS_ENABLE_LEFT_TRIGGER 0x08u
/* a trigger block's mode byte: no effect, and section resistance that gives
   way past its end ("Weapon") */
#define ICO_DS_TRIGGER_OFF 0x05u
#define ICO_DS_TRIGGER_WEAPON 0x25u
/* the Weapon effect's travel in the pad's ten zones (0..9; start 2..7,
   end start + 1 .. 8): zone 2 is about 22 % of the pull, zone 8 about
   89 %, the nearest zones to Trigger stages' 0.20 and 0.90 */
#define ICO_TRIGGER_FEEL_START_ZONE 2
#define ICO_TRIGGER_FEEL_END_ZONE 8
/* the resistance, 1 (lightest) .. 8 (strongest); sent as strength - 1 */
#define ICO_TRIGGER_FEEL_STRENGTH 4
#define ICO_TRIGGER_FEEL_STRENGTH_MAX 8
/* Sony's USB vendor id: a pad on SDL's PS5 driver that is not Sony's may
   read the trigger bytes otherwise, so it gets none */
#define ICO_TRIGGER_FEEL_SONY_VENDOR 0x054Cu

/* The 47 bytes, in the pad's order (names after SDL's DS5EffectsState_t,
   Linux's names in brackets where they differ).  Byte 9 is SDL's audio
   mute bits [power save control], byte 38 its third enable byte [valid
   flag 2]. */
typedef struct IcoDsEffects {
    uint8_t enable1;          /* 0: valid flags 0 (the trigger bits) */
    uint8_t enable2;          /* 1: valid flags 1 (lights, mute) */
    uint8_t rumbleRight;      /* 2 */
    uint8_t rumbleLeft;       /* 3 */
    uint8_t headphoneVolume;  /* 4 */
    uint8_t speakerVolume;    /* 5 */
    uint8_t micVolume;        /* 6 */
    uint8_t audioEnable;      /* 7 */
    uint8_t micLight;         /* 8 */
    uint8_t audioMute;        /* 9 */
    uint8_t rightTrigger[11]; /* 10..20: mode + 10 parameters */
    uint8_t leftTrigger[11];  /* 21..31 */
    uint8_t unknown1[6];      /* 32..37 */
    uint8_t enable3;          /* 38 */
    uint8_t unknown2[2];      /* 39..40 */
    uint8_t ledAnim;          /* 41 */
    uint8_t ledBrightness;    /* 42 */
    uint8_t padLights;        /* 43 */
    uint8_t ledRed;           /* 44 */
    uint8_t ledGreen;         /* 45 */
    uint8_t ledBlue;          /* 46 */
} IcoDsEffects;

/* a trigger's effect: what the port last sent it (UNSENT: nothing yet, so
   nothing to clear) or what it wants now */
enum {
    ICO_TRIGGER_FEEL_UNSENT = 0,
    ICO_TRIGGER_FEEL_CLEAR, /* mode 0x05 */
    ICO_TRIGGER_FEEL_STEP,  /* the Weapon step */
    ICO_TRIGGER_FEEL_KEEP   /* the packet leaves this trigger as it is */
};

/* The packet: each trigger KEEP (its enable bit clear, block zero),
   CLEAR or STEP (its enable bit set); every other byte zero.  0 and *out
   zeroed when both are KEEP or a value is out of range, else 1. */
int ico_trigger_feel_packet(int left, int right, IcoDsEffects *out);

/* A pad on SDL's PS5 driver that is a Sony DualSense: its real type
   (pad_caps.h realType, from the device's GUID, so not a Steam Input
   stand-in that reports PS5) is PS5 and its vendor id Sony's */
int ico_trigger_feel_is_dualsense(int realType, unsigned int vendor);

/* one slot as input_sdl.c sees it this pump */
typedef struct IcoTriggerFeelPad {
    int open;        /* a pad is in the slot */
    int type;        /* IcoSdlPadType, SDL_GetGamepadType (for the log) */
    int realType;    /* IcoSdlPadType, SDL_GetRealGamepadType */
    unsigned vendor; /* SDL_GetGamepadVendor */
    int connection;  /* IcoPadConnection */
    int full[2];     /* the trigger's full pull is live (input_sdl.h
                        ico_input_sdl_full_stage_active), left / right */
} IcoTriggerFeelPad;

typedef struct IcoTriggerFeelSlot {
    unsigned char sent[2];            /* ICO_TRIGGER_FEEL_UNSENT / CLEAR / STEP */
    unsigned char said;               /* the slot's one line written */
    unsigned char refused;            /* SDL refused a packet: none again until the
                              pad reconnects */
    unsigned char owed;               /* a packet went out: the rumble owes a re-send */
    unsigned short lastHigh, lastLow; /* the values the last re-send handed SDL */
} IcoTriggerFeelSlot;

typedef struct IcoTriggerFeel {
    IcoTriggerFeelSlot slot[ICO_PAD_CAPS_SLOTS];
} IcoTriggerFeel;

/* The sender: SDL_SendGamepadEffect on the slot's pad.  1 sent; 0 refused,
   with the reason in why (n bytes). */
typedef int (*IcoTriggerFeelSend)(void *ctx, int slot, const IcoDsEffects *e, char *why, size_t n);

/* One slot's pump: the effect each trigger wants (STEP while the pad is a
   DualSense and that trigger's full pull is live, else CLEAR) against what
   it was sent; one packet for the triggers that changed, none when nothing
   did, and never a CLEAR to a trigger that was never sent a step.  The
   slot's line on its first packet (or the first time a full pull is live
   on a pad that only looks like a DualSense).  1 when a packet went out. */
int ico_trigger_feel_step(IcoTriggerFeel *f, int slot, const IcoTriggerFeelPad *pad,
                          IcoTriggerFeelSend send, void *ctx);

/* The slot's pad is closing (or the game quitting): a CLEAR for each
   trigger that holds a step, then the slot forgotten (a pad opened there
   later starts from nothing).  1 when a packet went out. */
int ico_trigger_feel_release(IcoTriggerFeel *f, int slot, IcoTriggerFeelSend send, void *ctx);

/* send_rumble's half of a packet: when the slot owes a re-send and a
   rumble is running (*high or *low non-zero), 1 and the values to hand
   SDL with the lowest bit of one changed.  SDL_RumbleJoystick skips a call
   whose values equal its last ones ("just update the expiration"), and the
   DualSense driver sends only the top 8 bits, so the changed value makes
   SDL send the same strength again at once.  0 and the values untouched
   otherwise; either way the debt is paid. */
int ico_trigger_feel_rumble_take(IcoTriggerFeel *f, int slot, unsigned short *high,
                                 unsigned short *low);

/* The slot's line, at most n bytes with its NUL: "gamepad slot 0
   (DualSense, wired): sent (right trigger: resistance from about 22 % of
   the pull, giving way at about 89 %, strength 4 of 8)" or "...: refused
   (why): no resistance step on this pad until it reconnects"; the length
   snprintf gives */
int ico_trigger_feel_text(char *out, size_t n, int slot, int connection, int left, int right,
                          int sent, const char *why);

#endif /* ICO_PORT_INPUT_TRIGGER_FEEL_H */
