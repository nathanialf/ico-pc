/*
 * port/input/trigger_stages.h
 *
 * Two inputs per analog trigger ([input] trigger_stages, IcoBindings
 * trigger_stages; Settings > Controls > Trigger stages): the half pull
 * (the plain names lefttrigger / righttrigger) and the full pull
 * (lefttrigger_full / righttrigger_full, ICO_GP_*_FULL). No SDL here: the
 * device layer (input_sdl.c) samples each pad's triggers through
 * ico_trigger_stages_sample into that pad's snapshot, the binding layer
 * (bindings.c) reads the bits, and the tests drive both without a pad.
 *
 * The thresholds, on the trigger's 0..1 value, each with its own
 * hysteresis: the half pull is on from ICO_TRIGGER_HALF_ON and stays on
 * until the value is at or below ICO_TRIGGER_HALF_OFF, so it stays on
 * through the full pull; the full pull is on from ICO_TRIGGER_FULL_ON and
 * stays on until the value is at or below ICO_TRIGGER_FULL_OFF. The full
 * pull is never on without the half pull.
 *
 * Only a trigger on an axis (pad_caps.h ICO_PAD_TRIGGER_AXIS) is staged: a
 * trigger that is a button on the pad (a Switch Pro Controller's ZL / ZR)
 * gives both names together, on at half (0..1 is 0 or 1 there anyway).
 *
 * The state is per pad (IcoTriggerStages, one per slot, reset when a pad
 * opens or closes in it), never from the merged snapshot's value: the
 * merged snapshot's bits are the OR of each pad's own
 * (ico_trigger_stages_merge), so one pad's half pull and another's resting
 * noise never add up to a full pull, and a pad that crossed a threshold
 * alone is the only one that turns a stage on.
 *
 * The play word and the menus' word (bindings.c gp_menu_word) both read
 * the triggers' names through the stages: the menus, photo mode, the
 * model viewer, the touch layout editor and the game's own readers of the
 * default button table (the camera's zoom on R2) take the menus' word, so
 * a half pull is L2 everywhere.
 *
 * With the option off nothing here is read: every trigger name, the _full
 * ones included, reads at half (bindings.c BUTTON_ON), exactly as before
 * the option existed.
 */
#ifndef ICO_PORT_INPUT_TRIGGER_STAGES_H
#define ICO_PORT_INPUT_TRIGGER_STAGES_H

#include <stddef.h>
#include "input.h"

/* the thresholds (docs/port/INPUT.md "Trigger stages") */
#define ICO_TRIGGER_HALF_ON 0.20f
#define ICO_TRIGGER_HALF_OFF 0.10f
#define ICO_TRIGGER_FULL_ON 0.90f
#define ICO_TRIGGER_FULL_OFF 0.80f

/* IcoInputRaw.stage[k] bits */
#define ICO_STAGE_SET 1u  /* the device layer sampled this trigger */
#define ICO_STAGE_AXIS 2u /* it is an axis on the pad (staged) */
#define ICO_STAGE_HALF 4u /* the half pull (the plain name) is on */
#define ICO_STAGE_FULL 8u /* the full pull (the _full name) is on */

/* the trigger index of IcoInputRaw.stage and of the functions below:
   pad_caps.h's ICO_PAD_CAPS_LEFT / RIGHT */
enum { ICO_STAGE_LEFT = 0, ICO_STAGE_RIGHT = 1 };

/* One pad's hysteresis: ICO_STAGE_HALF / FULL per trigger */
typedef struct IcoTriggerStages {
    unsigned char on[2];
} IcoTriggerStages;

/* Back to released (a pad opened or closed in the slot) */
void ico_trigger_stages_reset(IcoTriggerStages *s);

/* One pad's snapshot: raw->gp[ICO_GP_LTRIGGER / RTRIGGER] through s's
   hysteresis into raw->stage[0 / 1]. axis[k] nonzero: trigger k is an axis
   on this pad, staged (SET | AXIS and its bits); zero: a button or nothing
   on the pad, both stages on at half (SET, and HALF | FULL from 0.5); s
   then follows the value at half too, so a pad whose kind changed starts
   from what it shows. The thresholds are inclusive on the way up and the
   way down (on at >= ON, off at <= OFF; NaN is released). */
void ico_trigger_stages_sample(IcoTriggerStages *s, IcoInputRaw *raw, const int axis[2]);

/* The merged snapshot's bits: dst->stage[k] |= src->stage[k] (each pad's
   own, see above) */
void ico_trigger_stages_merge(IcoInputRaw *dst, const IcoInputRaw *src);

/* Whether a trigger name is on in this snapshot for the binding layer:
   src ICO_GP_LTRIGGER, RTRIGGER, LTRIGGER_FULL or RTRIGGER_FULL, stages
   the option. With it on and the trigger sampled (ICO_STAGE_SET), the
   bit; otherwise the plain trigger's value at half (0.5), the _full
   names as the plain one. -1 for any other source (the caller's own
   rule). */
int ico_trigger_stages_on(const IcoInputRaw *raw, int src, int stages);

/* 1 when a gamepad row of b (any target) holds trigger k's full-pull
   source and b->trigger_stages is on: the seam for the DualSense
   resistance step (input_sdl.c ico_input_sdl_full_stage_active adds the
   slot and the pad's trigger kind) */
int ico_trigger_stages_full_bound(const IcoBindings *b, int k);

/* The one log line's text, without "input: ": "trigger stages on: half
   pull on at 0.20, off at 0.10; full pull on at 0.90, off at 0.80
   (analog triggers only)"; the length snprintf gives */
int ico_trigger_stages_text(char *out, size_t n);

/* The remap screen's capture of a trigger with the option on (input_sdl.c
   note_pad_presses): a pull is captured when it is released, as the full
   pull's source if the full pull was on at any time during it on a staged
   trigger, else as the plain (half) source. One per pad. */
typedef struct IcoTriggerCapture {
    unsigned char held[2], full[2];
} IcoTriggerCapture;

/* One snapshot of one pad (raw->stage filled): the source to capture
   (ICO_GP_LTRIGGER, RTRIGGER, LTRIGGER_FULL, RTRIGGER_FULL) on the
   snapshot where trigger k's pull ends (its half pull goes off), else 0.
   A snapshot without ICO_STAGE_SET for k ends nothing and starts nothing. */
int ico_trigger_capture_step(IcoTriggerCapture *c, const IcoInputRaw *raw, int k);

#endif /* ICO_PORT_INPUT_TRIGGER_STAGES_H */
