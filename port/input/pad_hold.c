/*
 * port/input/pad_hold.c
 *
 * A controller's press that came and went between two reads (pad_hold.h).
 */
#include "pad_hold.h"

#include <string.h>

/* a source's state: down (a trigger: at half), and a trigger's ICO_STAGE_HALF
   and ICO_STAGE_FULL */
#define DOWN 1u
#define STAGES (ICO_STAGE_HALF | ICO_STAGE_FULL)
/* half as the binding layer reads it (bindings.c BUTTON_ON); between two
   samples an axis is let go only under a quarter, so one resting near half
   does not make presses (the samples themselves go by half alone) */
#define ON 0.5f
#define REARM 0.25f

static unsigned latest(const IcoPadHoldSource *s)
{
    return s->n > 0 ? s->next[s->n - 1] : s->shown;
}

/* the change from b to c takes nothing back of the one from a to b: one move
   (a trigger passing its stages) */
static int same_move(unsigned a, unsigned b, unsigned c)
{
    return ((a ^ b) & (b ^ c)) == 0;
}

static void arrive(IcoPadHold *h, int src, unsigned st)
{
    IcoPadHoldSource *s = &h->src[src];

    if (s->n == ICO_PAD_HOLD_QUEUE && st != latest(s) &&
        !same_move(s->next[s->n - 2], latest(s), st)) {
        /* no room: the last press waiting and its release give way */
        s->n -= 2;
        h->folded++;
    }
    if (st == latest(s)) {
        return;
    }
    if (s->n > 0 && same_move(s->n > 1 ? s->next[s->n - 2] : s->shown, latest(s), st)) {
        s->next[s->n - 1] = (unsigned char)st;
    } else {
        s->next[s->n++] = (unsigned char)st;
    }
}

/* the state for this sample */
static unsigned give(IcoPadHold *h, int src, unsigned long reads)
{
    IcoPadHoldSource *s = &h->src[src];

    if (reads != s->reads) {
        s->unread = 0;
    }
    if (s->n > 0 && (!s->unread || same_move(s->before, s->shown, s->next[0]))) {
        /* the next one: a read has seen shown, or it only goes on from it */
        s->before = s->unread ? s->before : s->shown;
        s->shown = s->next[0];
        s->n--;
        memmove(s->next, s->next + 1, s->n);
        s->unread = 1;
        s->counted = 0;
        s->age = 0;
        s->reads = reads;
    } else if (s->n > 0 && ++s->age > ICO_INPUT_TAP_MAX_CALLS) {
        s->shown = (unsigned char)latest(s);
        s->n = s->unread = s->age = 0;
        h->dropped++;
    }
    if (s->unread && !s->counted && (s->shown & ~latest(s)) != 0) {
        s->counted = 1;
        h->kept++;
    }
    return s->shown;
}

void ico_pad_hold_reset(IcoPadHold *h)
{
    memset(h->src, 0, sizeof(h->src));
    ico_trigger_stages_reset(&h->stages);
}

void ico_pad_hold_clear(IcoPadHold *h)
{
    for (int i = 0; i < ICO_GP_AXIS_END; i++) {
        IcoPadHoldSource *s = &h->src[i];

        s->shown = (unsigned char)latest(s);
        s->n = s->unread = s->age = 0;
    }
}

void ico_pad_hold_button(IcoPadHold *h, int src, int down)
{
    if (src > 0 && src < ICO_GP_BUTTONS && src != ICO_GP_LTRIGGER && src != ICO_GP_RTRIGGER) {
        arrive(h, src, down ? DOWN : 0u);
    }
}

static unsigned past(const IcoPadHold *h, int src, float v)
{
    return ((latest(&h->src[src]) & DOWN) != 0 ? v > REARM : v >= ON) ? DOWN : 0u;
}

void ico_pad_hold_trigger(IcoPadHold *h, int k, float v, int axis)
{
    const int src = k == 0 ? ICO_GP_LTRIGGER : ICO_GP_RTRIGGER;
    IcoTriggerStages other = h->stages; /* the other trigger's stay */
    IcoInputRaw raw;
    const int ax[2] = {axis, axis};

    if (k != 0 && k != 1) {
        return;
    }
    memset(&raw, 0, sizeof(raw));
    raw.gp[src] = v;
    ico_trigger_stages_sample(&h->stages, &raw, ax);
    h->stages.on[!k] = other.on[!k];
    arrive(h, src, past(h, src, v) | (raw.stage[k] & STAGES));
}

void ico_pad_hold_stick(IcoPadHold *h, int a, float v)
{
    if (a < 0 || a > 3) {
        return;
    }
    arrive(h, ICO_GP_LX_NEG + 2 * a, past(h, ICO_GP_LX_NEG + 2 * a, -v));
    arrive(h, ICO_GP_LX_POS + 2 * a, past(h, ICO_GP_LX_POS + 2 * a, v));
}

void ico_pad_hold_sample(IcoPadHold *h, IcoInputRaw *raw, const int axis[2], unsigned long reads)
{
    ico_trigger_stages_sample(&h->stages, raw, axis);
    raw->dir = 0;
    raw->dir_set = 1;
    for (int i = 1; i < ICO_GP_AXIS_END; i++) {
        const int k = i == ICO_GP_LTRIGGER ? 0 : i == ICO_GP_RTRIGGER ? 1 : -1;

        /* the polled state is the last word: what no event told */
        if (i >= ICO_GP_BUTTONS) {
            const float v = raw->axis[(i - ICO_GP_LX_NEG) / 2];

            arrive(h, i, ((i - ICO_GP_LX_NEG) & 1 ? v : -v) >= ON ? DOWN : 0u);
            raw->dir |= give(h, i, reads) != 0 ? 1u << (i - ICO_GP_LX_NEG) : 0u;
        } else if (k < 0) {
            arrive(h, i, raw->gp[i] >= ON ? DOWN : 0u);
            raw->gp[i] = give(h, i, reads) != 0 ? 1.0f : 0.0f;
        } else {
            unsigned st;

            arrive(h, i, (raw->gp[i] >= ON ? DOWN : 0u) | (raw->stage[k] & STAGES));
            st = give(h, i, reads);
            if (((st & DOWN) != 0) != (raw->gp[i] >= ON)) {
                raw->gp[i] = (st & DOWN) != 0 ? 1.0f : 0.0f;
            }
            raw->stage[k] = (unsigned char)((raw->stage[k] & ~STAGES) | (st & STAGES));
        }
    }
}
