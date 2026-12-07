/*
 * port/input/trigger_stages.c
 *
 * Two inputs per analog trigger (trigger_stages.h): each pad's hysteresis,
 * the merged snapshot's bits, the binding layer's read, the capture on
 * release and the resistance step's seam. No SDL.
 */
#include "trigger_stages.h"

#include <stdio.h>
#include <string.h>

/* the plain trigger's threshold without the option (bindings.c BUTTON_ON) */
#define STAGE_PLAIN_ON 0.5f

static const int kPlain[2] = {ICO_GP_LTRIGGER, ICO_GP_RTRIGGER};
static const int kFull[2] = {ICO_GP_LTRIGGER_FULL, ICO_GP_RTRIGGER_FULL};

void ico_trigger_stages_reset(IcoTriggerStages *s)
{
    if (s != NULL) {
        memset(s, 0, sizeof(*s));
    }
}

/* one threshold with its hysteresis: on at >= on, off at <= off */
static int hyst(int was, float v, float on, float off)
{
    return was ? v > off : v >= on;
}

void ico_trigger_stages_sample(IcoTriggerStages *s, IcoInputRaw *raw, const int axis[2])
{
    for (int k = 0; k < 2; k++) {
        const float v = raw->gp[kPlain[k]];
        unsigned int bits;

        if (axis != NULL && axis[k]) {
            const int half = hyst((s->on[k] & ICO_STAGE_HALF) != 0, v, ICO_TRIGGER_HALF_ON,
                                  ICO_TRIGGER_HALF_OFF);
            const int full = hyst((s->on[k] & ICO_STAGE_FULL) != 0, v, ICO_TRIGGER_FULL_ON,
                                  ICO_TRIGGER_FULL_OFF);

            /* the full pull is never on without the half pull (both
               thresholds pass it on the way up; on the way down the full
               pull's off is far above the half pull's) */
            bits = (half || full ? ICO_STAGE_HALF : 0u) | (full ? ICO_STAGE_FULL : 0u);
            s->on[k] = (unsigned char)bits;
            raw->stage[k] = (unsigned char)(ICO_STAGE_SET | ICO_STAGE_AXIS | bits);
        } else {
            /* a button on the pad: both names together, at half, as before */
            bits = v >= STAGE_PLAIN_ON ? ICO_STAGE_HALF | ICO_STAGE_FULL : 0u;
            s->on[k] = (unsigned char)bits;
            raw->stage[k] = (unsigned char)(ICO_STAGE_SET | bits);
        }
    }
}

void ico_trigger_stages_merge(IcoInputRaw *dst, const IcoInputRaw *src)
{
    dst->stage[0] |= src->stage[0];
    dst->stage[1] |= src->stage[1];
}

int ico_trigger_stages_on(const IcoInputRaw *raw, int src, int stages)
{
    int k, full;

    if (src == ICO_GP_LTRIGGER || src == ICO_GP_RTRIGGER) {
        k = src == ICO_GP_RTRIGGER;
        full = 0;
    } else if (src == ICO_GP_LTRIGGER_FULL || src == ICO_GP_RTRIGGER_FULL) {
        k = src == ICO_GP_RTRIGGER_FULL;
        full = 1;
    } else {
        return -1;
    }
    if (stages && (raw->stage[k] & ICO_STAGE_SET) != 0) {
        return (raw->stage[k] & (full ? ICO_STAGE_FULL : ICO_STAGE_HALF)) != 0;
    }
    return raw->gp[kPlain[k]] >= STAGE_PLAIN_ON;
}

int ico_trigger_stages_full_bound(const IcoBindings *b, int k)
{
    if (b == NULL || !b->trigger_stages || k < 0 || k > 1) {
        return 0;
    }
    for (int t = 0; t < ICO_T_COUNT; t++) {
        for (int i = 0; i < ICO_BIND_MAX; i++) {
            if (b->gp[t][i] == kFull[k]) {
                return 1;
            }
        }
    }
    return 0;
}

int ico_trigger_stages_text(char *out, size_t n)
{
    char tmp[1];

    if (out == NULL || n == 0) {
        out = tmp;
        n = 0;
    }
    return snprintf(out, n,
                    "trigger stages on: half pull on at %.2f, off at %.2f; full pull on at %.2f, "
                    "off at %.2f (analog triggers only)",
                    (double)ICO_TRIGGER_HALF_ON, (double)ICO_TRIGGER_HALF_OFF,
                    (double)ICO_TRIGGER_FULL_ON, (double)ICO_TRIGGER_FULL_OFF);
}

int ico_trigger_capture_step(IcoTriggerCapture *c, const IcoInputRaw *raw, int k)
{
    const unsigned int st = k == 0 || k == 1 ? raw->stage[k] : 0u;
    const int down = (st & ICO_STAGE_HALF) != 0;

    if (k < 0 || k > 1 || (st & ICO_STAGE_SET) == 0) {
        return 0;
    }
    if (down) {
        c->held[k] = 1;
        c->full[k] |= (st & (ICO_STAGE_FULL | ICO_STAGE_AXIS)) == (ICO_STAGE_FULL | ICO_STAGE_AXIS);
        return 0;
    }
    if (!c->held[k]) {
        return 0;
    }
    {
        const int src = c->full[k] ? kFull[k] : kPlain[k];

        c->held[k] = c->full[k] = 0;
        return src;
    }
}
