/*
 * port/platform/gfx_trial.c
 *
 * Android's renderer switch by a restart: the marker's text and the
 * decisions (gfx_trial.h).  Pure C.
 */
#include "gfx_trial.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const k_phases[GFX_TRIAL_PHASES] = {"none",     "switching", "starting",
                                                       "on-trial", "reverting", "back"};

/* the text's first line */
#define HEAD "ico-pc renderer trial"

const char *gfx_trial_phase_name(int phase)
{
    return phase >= 0 && phase < GFX_TRIAL_PHASES ? k_phases[phase] : NULL;
}

int gfx_trial_format(const GfxTrial *t, char *out, size_t n)
{
    const int w =
        snprintf(out, n,
                 "%s %d\nphase %s\nfrom %s\nto %s\nvalue %s\nentry %s\norigin %s\n"
                 "state %d\nstarts %u\nasked %.0f\n",
                 HEAD, GFX_TRIAL_VERSION,
                 gfx_trial_phase_name(t->phase) ? gfx_trial_phase_name(t->phase) : "none", t->from,
                 t->to, t->value, t->entry, t->origin == GFX_TRIAL_TITLE ? "title" : "play",
                 t->haveState ? 1 : 0, t->starts, t->askedAt);
    return w < 0 || (size_t)w >= n ? -1 : 0;
}

/* a renderer's name or a row's value: [a-z0-9] alone (a value may be "") */
static int word_ok(const char *s, int emptyOk)
{
    if (s[0] == '\0') {
        return emptyOk;
    }
    for (; *s != '\0'; s++) {
        if (!((*s >= 'a' && *s <= 'z') || (*s >= '0' && *s <= '9'))) {
            return 0;
        }
    }
    return 1;
}

/* line's value after "key " into out (n bytes); 1 when line is key's */
static int take(const char *line, const char *key, char *out, size_t n)
{
    const size_t k = strlen(key);

    if (strncmp(line, key, k) != 0 || (line[k] != ' ' && line[k] != '\0')) {
        return 0;
    }
    snprintf(out, n, "%s", line[k] == ' ' ? line + k + 1 : "");
    return 1;
}

int gfx_trial_parse(const char *text, GfxTrial *t)
{
    char buf[GFX_TRIAL_TEXT], v[GFX_TRIAL_VALUE];
    int version = 0, have = 0;
    char *line, *next;

    memset(t, 0, sizeof(*t));
    if (text == NULL) {
        return -1;
    }
    snprintf(buf, sizeof(buf), "%s", text);
    for (line = buf; line != NULL && *line != '\0'; line = next) {
        next = strchr(line, '\n');
        if (next != NULL) {
            *next++ = '\0';
        }
        line[strcspn(line, "\r")] = '\0';
        if (strncmp(line, HEAD " ", sizeof(HEAD)) == 0) {
            version = atoi(line + sizeof(HEAD));
        } else if (take(line, "phase", v, sizeof(v))) {
            for (int p = GFX_TRIAL_SWITCHING; p < GFX_TRIAL_PHASES; p++) {
                if (strcmp(v, k_phases[p]) == 0) {
                    t->phase = p;
                }
            }
        } else if (take(line, "from", t->from, sizeof(t->from))) {
            have |= 1;
        } else if (take(line, "to", t->to, sizeof(t->to))) {
            have |= 2;
        } else if (take(line, "value", t->value, sizeof(t->value)) ||
                   take(line, "entry", t->entry, sizeof(t->entry))) {
        } else if (take(line, "origin", v, sizeof(v))) {
            t->origin = strcmp(v, "title") == 0 ? GFX_TRIAL_TITLE : GFX_TRIAL_PLAY;
        } else if (take(line, "state", v, sizeof(v))) {
            t->haveState = atoi(v) != 0;
        } else if (take(line, "starts", v, sizeof(v))) {
            t->starts = (unsigned)strtoul(v, NULL, 10);
        } else if (take(line, "asked", v, sizeof(v))) {
            t->askedAt = strtod(v, NULL);
        }
    }
    if (version != GFX_TRIAL_VERSION || t->phase == GFX_TRIAL_NONE || have != 3 ||
        !word_ok(t->from, 0) || !word_ok(t->to, 0) || !word_ok(t->value, 1) ||
        !word_ok(t->entry, 1)) {
        memset(t, 0, sizeof(*t));
        return -1;
    }
    return 0;
}

void gfx_trial_start(const GfxTrial *t, GfxTrialStart *out)
{
    memset(out, 0, sizeof(*out));
    if (t == NULL || t->phase == GFX_TRIAL_NONE) {
        return;
    }
    if (t->starts >= GFX_TRIAL_MAX_STARTS) {
        out->line = "a marker of more starts than a switch makes: dropped, this start is the "
                    "settings' own";
        return;
    }
    out->loadState = t->haveState && t->origin == GFX_TRIAL_PLAY;
    out->failed = t->to;
    out->kept = t->from;
    switch (t->phase) {
    case GFX_TRIAL_SWITCHING:
        out->backend = t->to;
        out->write = 1;
        out->next = *t;
        out->next.phase = GFX_TRIAL_STARTING;
        out->next.starts = t->starts + 1u;
        out->prompt = 1;
        out->failed = out->kept = NULL;
        out->line = "the switch's start on the renderer on trial";
        return;
    case GFX_TRIAL_STARTING:
        out->backend = t->from;
        out->box = 1;
        out->line = "the start on the renderer on trial ended before it was up: back on the "
                    "renderer before";
        return;
    case GFX_TRIAL_ON_TRIAL:
        out->backend = t->from;
        out->box = 1;
        out->line = "the run on the renderer on trial ended before Keep: back on the renderer "
                    "before";
        return;
    case GFX_TRIAL_REVERTING:
        out->backend = t->from;
        out->failed = out->kept = NULL;
        out->line = "Revert or the countdown's end: back on the renderer before";
        return;
    case GFX_TRIAL_BACK:
        out->backend = t->from;
        out->box = 1;
        out->line = "the renderer on trial did not start: back on the renderer before";
        return;
    default:
        out->failed = out->kept = NULL;
        return;
    }
}

int gfx_trial_up(GfxTrial *t)
{
    if (t->phase != GFX_TRIAL_STARTING) {
        return 0;
    }
    t->phase = GFX_TRIAL_ON_TRIAL;
    return 1;
}

int gfx_trial_failed(GfxTrial *t)
{
    if (t->phase != GFX_TRIAL_STARTING) {
        return 0;
    }
    t->phase = GFX_TRIAL_BACK;
    return 1;
}

int gfx_trial_revert(GfxTrial *t, int haveState)
{
    if (t->phase != GFX_TRIAL_ON_TRIAL) {
        return 0;
    }
    t->phase = GFX_TRIAL_REVERTING;
    t->haveState = haveState != 0;
    return 1;
}
