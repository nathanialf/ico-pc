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
    return s->n > 0 ? s->next[s->n - 1].state : s->shown;
}

/* the change from b to c takes nothing back of the one from a to b: one move
   (a trigger passing its stages) */
static int same_move(unsigned a, unsigned b, unsigned c)
{
    return ((a ^ b) & (b ^ c)) == 0;
}

/* the state before the one waiting at i */
static unsigned prior(const IcoPadHoldSource *s, int i)
{
    return i > 0 ? s->next[i - 1].state : s->shown;
}

static void take_out(IcoPadHoldSource *s, int i)
{
    s->n--;
    memmove(&s->next[i], &s->next[i + 1], (size_t)(s->n - i) * sizeof(s->next[0]));
}

static void arrive(IcoPadHold *h, int src, unsigned st, unsigned long long at)
{
    IcoPadHoldSource *s = &h->src[src];

    if (s->covered) {
        s->covered = st != 0;
        return;
    }
    if (s->n == ICO_PAD_HOLD_QUEUE && st != latest(s) &&
        !same_move(prior(s, s->n - 1), latest(s), st)) {
        /* no room: the last press waiting and its release give way */
        s->n -= 2;
        h->leftOut++;
    }
    if (st == latest(s)) {
        return;
    }
    if (s->n > 0 && same_move(prior(s, s->n - 1), latest(s), st)) {
        s->next[s->n - 1].state = (unsigned char)st;
    } else {
        s->next[s->n].state = (unsigned char)st;
        s->next[s->n].behind = s->n > 0;
        s->next[s->n].at = at;
        s->n++;
    }
}

static void first_given(IcoPadHoldSource *s, unsigned long reads)
{
    s->shown = s->next[0].state;
    s->at = s->next[0].at;
    take_out(s, 0);
    s->unread = 1;
    s->counted = 0;
    s->age = 0;
    s->reads = reads;
}

/* the presses that waited too long (pad_hold.h); one that is down on the
   device, the last state, stays */
static void too_old(IcoPadHold *h, IcoPadHoldSource *s, unsigned long reads)
{
    const int idle = s->unread && s->age > 0 && ico_input_hold_over(s->age, 0);
    const int old = s->unread && ico_input_hold_over(s->age, h->now > s->at ? h->now - s->at : 0);

    if (s->n > 0 && (idle || old) && (s->shown & ~s->before) != 0) {
        h->dropped++;
        first_given(s, reads);
        s->unread = s->shown != s->before;
    }
    for (int i = 0; i < s->n - 1;) {
        const unsigned long long age = h->now > s->next[i].at ? h->now - s->next[i].at : 0;
        const int noRead = idle || (s->unread && ico_input_hold_over(s->age, age));

        if ((s->next[i].state & ~prior(s, i)) == 0 ||
            !(noRead || (s->next[i].behind && age > ICO_INPUT_HOLD_NS))) {
            i++;
            continue;
        }
        if (noRead) {
            h->dropped++;
        } else {
            h->leftOut++;
        }
        take_out(s, i);
        if (s->next[i].state == prior(s, i)) {
            take_out(s, i); /* its release says nothing now */
        }
    }
}

/* the state for this sample */
static unsigned give(IcoPadHold *h, int src, unsigned long reads)
{
    IcoPadHoldSource *s = &h->src[src];

    if (reads != s->reads) {
        s->unread = 0;
    }
    s->age += s->unread != 0;
    too_old(h, s, reads);
    if (s->n > 0 && (!s->unread || same_move(s->before, s->shown, s->next[0].state))) {
        /* the next one: a read has seen shown, or it only goes on from it */
        s->before = s->unread ? s->before : s->shown;
        first_given(s, reads);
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

        if (s->unread && (s->shown & ~s->before & ~latest(s)) != 0) {
            h->dropped++;
        }
        for (int k = 0; k < s->n - 1; k++) {
            h->dropped += (s->next[k].state & ~prior(s, k)) != 0;
        }
        s->shown = (unsigned char)latest(s);
        s->n = s->unread = 0;
    }
}

void ico_pad_hold_cover(IcoPadHold *h)
{
    for (int i = 0; i < ICO_GP_AXIS_END; i++) {
        IcoPadHoldSource *s = &h->src[i];

        /* down now and not before the screen */
        if (s->n > 0 && s->shown == 0 && latest(s) != 0) {
            s->next[s->n - 1].state = 0;
            s->covered = 1;
        }
    }
    ico_pad_hold_clear(h);
    h->cover = 1;
}

void ico_pad_hold_cover_press(IcoPadHold *h, int src)
{
    if (src > 0 && src < ICO_GP_AXIS_END && latest(&h->src[src]) == 0) {
        h->src[src].covered = 1;
    }
}

void ico_pad_hold_button(IcoPadHold *h, int src, int down, unsigned long long at)
{
    if (src > 0 && src < ICO_GP_BUTTONS && src != ICO_GP_LTRIGGER && src != ICO_GP_RTRIGGER) {
        arrive(h, src, down ? DOWN : 0u, at);
    }
}

static unsigned past(const IcoPadHold *h, int src, float v)
{
    return ((latest(&h->src[src]) & DOWN) != 0 ? v > REARM : v >= ON) ? DOWN : 0u;
}

void ico_pad_hold_trigger(IcoPadHold *h, int k, float v, int axis, unsigned long long at)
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
    arrive(h, src, past(h, src, v) | (raw.stage[k] & STAGES), at);
}

void ico_pad_hold_stick(IcoPadHold *h, int a, float v, unsigned long long at)
{
    if (a < 0 || a > 3) {
        return;
    }
    arrive(h, ICO_GP_LX_NEG + 2 * a, past(h, ICO_GP_LX_NEG + 2 * a, -v), at);
    arrive(h, ICO_GP_LX_POS + 2 * a, past(h, ICO_GP_LX_POS + 2 * a, v), at);
}

static void polled(IcoPadHold *h, int src, unsigned st)
{
    IcoPadHoldSource *s = &h->src[src];

    if (h->cover && st != 0 && latest(s) == 0) {
        s->covered = 1; /* pressed under the screen, its event still to come */
    }
    arrive(h, src, st, h->now);
}

void ico_pad_hold_sample(IcoPadHold *h, IcoInputRaw *raw, const int axis[2], unsigned long reads,
                         unsigned long long now)
{
    ico_trigger_stages_sample(&h->stages, raw, axis);
    h->now = now;
    raw->dir = 0;
    raw->dir_set = 1;
    for (int i = 1; i < ICO_GP_AXIS_END; i++) {
        const int k = i == ICO_GP_LTRIGGER ? 0 : i == ICO_GP_RTRIGGER ? 1 : -1;

        /* the polled state is the last word: what no event told */
        if (i >= ICO_GP_BUTTONS) {
            const float v = raw->axis[(i - ICO_GP_LX_NEG) / 2];

            polled(h, i, ((i - ICO_GP_LX_NEG) & 1 ? v : -v) >= ON ? DOWN : 0u);
            raw->dir |= give(h, i, reads) != 0 ? 1u << (i - ICO_GP_LX_NEG) : 0u;
        } else if (k < 0) {
            polled(h, i, raw->gp[i] >= ON ? DOWN : 0u);
            raw->gp[i] = give(h, i, reads) != 0 ? 1.0f : 0.0f;
        } else {
            unsigned st;

            polled(h, i, (raw->gp[i] >= ON ? DOWN : 0u) | (raw->stage[k] & STAGES));
            st = give(h, i, reads);
            if (((st & DOWN) != 0) != (raw->gp[i] >= ON)) {
                raw->gp[i] = (st & DOWN) != 0 ? 1.0f : 0.0f;
            }
            raw->stage[k] = (unsigned char)((raw->stage[k] & ~STAGES) | (st & STAGES));
        }
    }
    h->cover = 0;
}
