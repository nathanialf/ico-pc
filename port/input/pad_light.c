/*
 * port/input/pad_light.c
 *
 * The light bar's colour and its sender (pad_light.h).  No SDL.
 */
#include "pad_light.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static const IcoPadLightRgb kOff = {0, 0, 0};
static const int kFlicker[ICO_PAD_LIGHT_FLICKER_STEPS] = ICO_PAD_LIGHT_FLICKER_PCT;

static unsigned char channel(unsigned int rgb, int shift)
{
    return (unsigned char)((rgb >> shift) & 0xFFu);
}

static unsigned char round_byte(float v)
{
    if (v <= 0.0f) {
        return 0;
    }
    if (v >= 255.0f) {
        return 255;
    }
    return (unsigned char)(v + 0.5f);
}

/* rgb at level (0..1) */
static IcoPadLightRgb at_level(unsigned int rgb, float level)
{
    IcoPadLightRgb c;

    c.r = round_byte((float)channel(rgb, 16) * level);
    c.g = round_byte((float)channel(rgb, 8) * level);
    c.b = round_byte((float)channel(rgb, 0) * level);
    return c;
}

IcoPadLightRgb ico_pad_light_scale(unsigned int rgb, int pct)
{
    IcoPadLightRgb c;

    pct = pct < 0 ? 0 : pct > 100 ? 100 : pct;
    c.r = (unsigned char)((channel(rgb, 16) * (unsigned int)pct + 50u) / 100u);
    c.g = (unsigned char)((channel(rgb, 8) * (unsigned int)pct + 50u) / 100u);
    c.b = (unsigned char)((channel(rgb, 0) * (unsigned int)pct + 50u) / 100u);
    return c;
}

/* a to b by f (0..1) */
static IcoPadLightRgb mix(IcoPadLightRgb a, IcoPadLightRgb b, float f)
{
    IcoPadLightRgb c;

    f = f < 0.0f ? 0.0f : f > 1.0f ? 1.0f : f;
    c.r = round_byte((float)a.r + ((float)b.r - (float)a.r) * f);
    c.g = round_byte((float)a.g + ((float)b.g - (float)a.g) * f);
    c.b = round_byte((float)a.b + ((float)b.b - (float)a.b) * f);
    return c;
}

static int state_of(const IcoPadLightIn *in)
{
    if (in->yorda_captured) {
        return ICO_PAD_LIGHT_STATE_CAPTURED;
    }
    if (in->yorda_held) {
        return ICO_PAD_LIGHT_STATE_HELD;
    }
    if (in->yorda_present) {
        return ICO_PAD_LIGHT_STATE_PRESENT;
    }
    return ICO_PAD_LIGHT_STATE_AWAY;
}

/* the steady state's own colour at ms into it */
static IcoPadLightRgb state_colour(int state, int ms)
{
    switch (state) {
    case ICO_PAD_LIGHT_STATE_CAPTURED: {
        /* from the low point up to full and back, one period */
        const float lo = (float)ICO_PAD_LIGHT_PULSE_MIN_PCT / 100.0f;
        const float ph = (float)(ms % ICO_PAD_LIGHT_PULSE_MS) / (float)ICO_PAD_LIGHT_PULSE_MS;
        const float up = 0.5f - 0.5f * cosf(6.28318531f * ph);
        return at_level(ICO_PAD_LIGHT_RED, lo + (1.0f - lo) * up);
    }
    case ICO_PAD_LIGHT_STATE_HELD:
        return ico_pad_light_scale(ICO_PAD_LIGHT_WHITE, 100);
    case ICO_PAD_LIGHT_STATE_PRESENT:
        return ico_pad_light_scale(ICO_PAD_LIGHT_WHITE, ICO_PAD_LIGHT_PRESENT_PCT);
    default:
        return ico_pad_light_scale(ICO_PAD_LIGHT_AMBER, ICO_PAD_LIGHT_AWAY_PCT);
    }
}

/* the steady state with its cross-fade */
static IcoPadLightRgb under(const IcoPadLight *l)
{
    const IcoPadLightRgb to = state_colour(l->state, l->state_ms);

    if (l->fade_ms >= ICO_PAD_LIGHT_CROSSFADE_MS) {
        return to;
    }
    return mix(l->fade_from, to, (float)l->fade_ms / (float)ICO_PAD_LIGHT_CROSSFADE_MS);
}

/* the steady state cross-fades from what the light shows now */
static void fade_from_out(IcoPadLight *l)
{
    l->fade_from = l->has ? l->out : kOff;
    l->fade_ms = 0;
}

void ico_pad_light_init(IcoPadLight *l)
{
    memset(l, 0, sizeof(*l));
    l->fade_ms = ICO_PAD_LIGHT_CROSSFADE_MS;
}

static int rose(unsigned int now, unsigned int *last)
{
    /* a counter that went back (a reset) is taken without an event */
    const int up = now > *last;

    *last = now;
    return up;
}

/* the game over's colour now: the fade from what was shown to off */
static IcoPadLightRgb over_colour(const IcoPadLight *l)
{
    return l->over_ms >= ICO_PAD_LIGHT_GAME_OVER_FADE_MS
               ? kOff
               : mix(l->over_from, kOff,
                     (float)l->over_ms / (float)ICO_PAD_LIGHT_GAME_OVER_FADE_MS);
}

/* one Main tick in ms */
static int tick_ms(const IcoPadLightIn *in)
{
    return in->tick_hz > 0 ? (1000 + in->tick_hz / 2) / in->tick_hz : (1000 + 30) / 60;
}

void ico_pad_light_rebase(IcoPadLight *l, const IcoPadLightIn *in)
{
    /* the counters as the load left them: none of them is an event */
    l->started = 1;
    l->game_overs = in->game_overs;
    l->hits = in->hits;
    l->idol_doors = in->idol_doors;
    l->saves = in->saves;
    l->hit_ms = 0;
    l->idol = 0;
    l->idol_ms = 0;
    l->idol_held = 0;
    l->save = 0;
    l->save_ms = 0;
    /* a state taken on the game-over screen: off at once, as the screen
       left it; any other: no game over */
    l->over = in->game_over_up != 0;
    l->over_ms = l->over ? ICO_PAD_LIGHT_GAME_OVER_FADE_MS : 0;
    l->over_from = kOff;
    /* the loaded state's own colour, by a cross-fade from what is shown */
    if (l->has) {
        fade_from_out(l);
        l->state = state_of(in);
        l->state_ms = 0;
    }
}

int ico_pad_light_step(IcoPadLight *l, const IcoPadLightIn *in, IcoPadLightRgb *out)
{
    int over, hit, idol, save, dt, now;
    IcoPadLightRgb c;

    if (!l->started) {
        l->started = 1;
        l->game_overs = in->game_overs;
        l->hits = in->hits;
        l->idol_doors = in->idol_doors;
        l->saves = in->saves;
    }
    over = rose(in->game_overs, &l->game_overs);
    hit = rose(in->hits, &l->hits);
    idol = rose(in->idol_doors, &l->idol_doors);
    save = rose(in->saves, &l->saves);

    /* a stage entered ends the game over (a Continue, a load) and the idol
       doors' scene */
    if (in->stage_entered) {
        if (l->over || l->idol) {
            fade_from_out(l);
            l->state = state_of(in);
            l->state_ms = 0;
        }
        l->over = 0;
        l->idol = 0;
    }
    if (over) {
        l->over = 1;
        l->over_ms = 0;
        l->over_from = l->has ? l->out : kOff;
        l->hit_ms = 0;
        l->idol = 0;
        l->save = 0;
    }
    if (hit && !l->over) {
        l->hit_ms = ICO_PAD_LIGHT_HIT_MS;
        l->began_hits++;
    }
    /* the doors open for Yorda: the checkpoint the game makes at a scripted
       spot without her is another scene */
    if (idol && !l->over && in->yorda_present) {
        l->idol = 1;
        l->idol_ms = 0;
        l->idol_held = 0;
        l->began_idols++;
    }
    if (save && !l->over) {
        l->save = 1;
        l->save_ms = 0;
        l->began_saves++;
    }
    if (!in->active) {
        /* the game-over screen counts as the game's pause (its layout's
           first call sets systemStatus[5]): the fade to off goes on there,
           tick by tick, and only it; every other pause holds the colour */
        if (l->over) {
            c = over_colour(l);
            l->out = c;
            l->has = 1;
            if (l->over_ms < ICO_PAD_LIGHT_GAME_OVER_FADE_MS) {
                l->over_ms += tick_ms(in);
            }
            if (out != NULL) {
                *out = c;
            }
            return 1;
        }
        if (l->has && out != NULL) {
            *out = l->out;
        }
        return l->has;
    }

    now = state_of(in);
    if (!l->has) {
        /* the first colour: the state as it is, no fade */
        l->state = now;
        l->state_ms = 0;
        l->fade_ms = ICO_PAD_LIGHT_CROSSFADE_MS;
    } else if (now != l->state) {
        l->fade_from = under(l);
        l->fade_ms = 0;
        l->state = now;
        l->state_ms = 0;
    }
    if (l->idol) {
        if (in->boy_held) {
            l->idol_held = 1;
        } else if (l->idol_held) {
            l->idol = 0; /* the scene let the boy go */
            fade_from_out(l);
        }
        if (l->idol && l->idol_ms >= ICO_PAD_LIGHT_IDOL_MAX_MS) {
            l->idol = 0;
            fade_from_out(l);
        }
    }
    if (l->save && l->save_ms >= ICO_PAD_LIGHT_SAVE_MS) {
        l->save = 0;
    }

    /* first match wins */
    if (l->over) {
        c = over_colour(l);
    } else if (l->hit_ms > 0) {
        c = ico_pad_light_scale(ICO_PAD_LIGHT_RED, 100);
    } else if (l->idol) {
        const int step = (l->idol_ms / ICO_PAD_LIGHT_FLICKER_STEP_MS) % ICO_PAD_LIGHT_FLICKER_STEPS;
        c = ico_pad_light_scale(ICO_PAD_LIGHT_BLUE_WHITE, kFlicker[step]);
    } else if (l->save) {
        /* up to full white and back to the state under it */
        const float f = sinf(3.14159265f * (float)l->save_ms / (float)ICO_PAD_LIGHT_SAVE_MS);
        c = mix(under(l), ico_pad_light_scale(ICO_PAD_LIGHT_WHITE, 100), f);
    } else {
        c = under(l);
    }
    l->out = c;
    l->has = 1;

    /* the tick's time passes */
    dt = tick_ms(in);
    l->state_ms = (l->state_ms + dt) % ICO_PAD_LIGHT_PULSE_MS; /* the pulse's phase */
    if (l->fade_ms < ICO_PAD_LIGHT_CROSSFADE_MS) {
        l->fade_ms += dt;
    }
    if (l->over && l->over_ms < ICO_PAD_LIGHT_GAME_OVER_FADE_MS) {
        l->over_ms += dt;
    }
    if (l->hit_ms > 0) {
        l->hit_ms = l->hit_ms > dt ? l->hit_ms - dt : 0;
    }
    if (l->idol) {
        l->idol_ms += dt;
    }
    if (l->save) {
        l->save_ms += dt;
    }
    if (out != NULL) {
        *out = c;
    }
    return 1;
}

/* --- the program's copy ---------------------------------------------------- */

static IcoPadLight s_host;
static int s_host_ready;

void ico_pad_light_host_step(const IcoPadLightIn *in)
{
    if (!s_host_ready) {
        ico_pad_light_init(&s_host);
        s_host_ready = 1;
    }
    (void)ico_pad_light_step(&s_host, in, NULL);
}

int ico_pad_light_now(IcoPadLightRgb *out)
{
    if (!s_host_ready || !s_host.has) {
        return 0;
    }
    if (out != NULL) {
        *out = s_host.out;
    }
    return 1;
}

void ico_pad_light_host_rebase(const IcoPadLightIn *in)
{
    if (!s_host_ready) {
        ico_pad_light_init(&s_host);
        s_host_ready = 1;
    }
    ico_pad_light_rebase(&s_host, in);
}

void ico_pad_light_host_reset(void)
{
    s_host_ready = 0;
}

void ico_pad_light_host_began(unsigned int *hits, unsigned int *idols, unsigned int *saves)
{
    *hits = s_host_ready ? s_host.began_hits : 0;
    *idols = s_host_ready ? s_host.began_idols : 0;
    *saves = s_host_ready ? s_host.began_saves : 0;
}

/* --- the sender ------------------------------------------------------------ */

void ico_pad_light_sender_init(IcoPadLightSender *s)
{
    memset(s, 0, sizeof(*s));
}

void ico_pad_light_sender_open(IcoPadLightSender *s, int slot, unsigned long long now_ms)
{
    if (slot < 0 || slot >= ICO_PAD_CAPS_SLOTS) {
        return;
    }
    memset(&s->slot[slot], 0, sizeof(s->slot[slot]));
    s->slot[slot].open = 1;
    s->slot[slot].check_ms = now_ms + ICO_PAD_LIGHT_CAPS_EVERY_MS;
}

void ico_pad_light_sender_close(IcoPadLightSender *s, int slot)
{
    if (slot < 0 || slot >= ICO_PAD_CAPS_SLOTS) {
        return;
    }
    memset(&s->slot[slot], 0, sizeof(s->slot[slot]));
}

static int same(IcoPadLightRgb a, IcoPadLightRgb b)
{
    return a.r == b.r && a.g == b.g && a.b == b.b;
}

static int driven(const IcoPadLightSender *s, int i, unsigned int lights)
{
    return s->slot[i].open && !s->slot[i].failed && (lights & (1u << i)) != 0;
}

static void failed(IcoPadLightSender *s, int i, const char *why)
{
    s->slot[i].failed = 1;
    s->slot[i].sum_fails++;
    s->fails++;
    if (s->fails <= 8 || s->fails % 100 == 0) {
        fprintf(stderr,
                "input: light bar: gamepad slot %d did not take a colour (%s); none is sent to "
                "it until it reconnects (%u failed so far)\n",
                i, why[0] != '\0' ? why : "no reason given", s->fails);
    }
}

/* one send through fn: 1 sent; 0 failed (the slot stops, the line logged) */
static int send_one(IcoPadLightSender *s, int i, IcoPadLightRgb c, int first, IcoPadLightSendFn fn,
                    void *ctx)
{
    char why[160];

    why[0] = '\0';
    if (fn(ctx, i, c, first, why, sizeof(why))) {
        return 1;
    }
    why[sizeof(why) - 1] = '\0';
    failed(s, i, why);
    return 0;
}

int ico_pad_light_release(IcoPadLightSender *s, unsigned int lights, IcoPadLightSendFn fn,
                          void *ctx)
{
    const long release = ICO_PAD_LIGHT_RELEASE;
    int i, n = 0;

    if (release < 0 || fn == NULL) {
        return 0; /* leave as is: the pad keeps the last colour */
    }
    for (i = 0; i < ICO_PAD_CAPS_SLOTS; i++) {
        if (driven(s, i, lights) && s->slot[i].ever) {
            const IcoPadLightRgb c = ico_pad_light_scale((unsigned int)release, 100);

            n += send_one(s, i, c, 0, fn, ctx);
        }
    }
    return n;
}

int ico_pad_light_send(IcoPadLightSender *s, unsigned long long now_ms, int on, int has,
                       IcoPadLightRgb c, unsigned int lights, IcoPadLightSendFn fn, void *ctx)
{
    int i, n = 0;

    if (!on) {
        if (s->was_on) {
            n = ico_pad_light_release(s, lights, fn, ctx);
            for (i = 0; i < ICO_PAD_CAPS_SLOTS; i++) {
                s->slot[i].sent = 0;
            }
        }
        s->was_on = 0;
        return n;
    }
    s->was_on = 1;
    if (!has || fn == NULL) {
        return 0;
    }
    for (i = 0; i < ICO_PAD_CAPS_SLOTS; i++) {
        IcoPadLightSlot *p = &s->slot[i];

        if (!driven(s, i, lights)) {
            continue;
        }
        if (p->sent && same(p->last, c)) {
            continue;
        }
        if (p->ever && now_ms - p->last_ms < ICO_PAD_LIGHT_SEND_MIN_MS) {
            continue; /* the cap: the change goes at a later pump */
        }
        if (!send_one(s, i, c, !p->ever, fn, ctx)) {
            continue;
        }
        p->sent = 1;
        p->ever = 1;
        p->last = c;
        p->last_ms = now_ms;
        p->sum_sends++;
        n++;
    }
    return n;
}

int ico_pad_light_caps_check(IcoPadLightSender *s, int slot, unsigned long long now_ms,
                             int has_light, int on)
{
    IcoPadLightSlot *p;

    if (slot < 0 || slot >= ICO_PAD_CAPS_SLOTS) {
        return 0;
    }
    p = &s->slot[slot];
    if (!on) {
        /* Light bar Off: no re-read; the next one a full interval after it
           turns On, the count kept */
        p->check_ms = now_ms + ICO_PAD_LIGHT_CAPS_EVERY_MS;
        return 0;
    }
    if (!p->open || has_light || p->checks > ICO_PAD_LIGHT_CAPS_CHECKS || now_ms < p->check_ms) {
        return 0;
    }
    p->checks++;
    if (p->checks > ICO_PAD_LIGHT_CAPS_CHECKS) {
        return -1; /* every check spent: given up */
    }
    p->check_ms = now_ms + ICO_PAD_LIGHT_CAPS_EVERY_MS;
    return 1;
}

void ico_pad_light_sender_note_call(IcoPadLightSender *s, int slot, unsigned long long ns)
{
    if (slot < 0 || slot >= ICO_PAD_CAPS_SLOTS) {
        return;
    }
    if (ns > s->slot[slot].sum_longest_ns) {
        s->slot[slot].sum_longest_ns = ns;
    }
}

int ico_pad_light_summary(IcoPadLightSender *s, unsigned long long now_ms, unsigned int hits,
                          unsigned int idols, unsigned int saves, char *buf, size_t n)
{
    size_t len;
    int i, any = 0;

    if (n == 0) {
        return 0;
    }
    buf[0] = '\0';
    if (!s->sum_started) {
        s->sum_started = 1;
        s->sum_ms = now_ms;
        s->sum_hits = hits;
        s->sum_idols = idols;
        s->sum_saves = saves;
        return 0;
    }
    if (now_ms - s->sum_ms < ICO_PAD_LIGHT_SUMMARY_MS) {
        return 0;
    }
    for (i = 0; i < ICO_PAD_CAPS_SLOTS; i++) {
        any |= s->slot[i].sum_sends != 0 || s->slot[i].sum_fails != 0;
    }
    if (any) {
        len = (size_t)snprintf(buf, n, "input: light bar: in the last %llu s",
                               (now_ms - s->sum_ms + 500) / 1000);
        for (i = 0; i < ICO_PAD_CAPS_SLOTS && len < n; i++) {
            const IcoPadLightSlot *p = &s->slot[i];

            if (p->sum_sends == 0 && p->sum_fails == 0) {
                continue;
            }
            len += (size_t)snprintf(buf + len, n - len,
                                    "%s gamepad slot %d took %u colours (the longest call %.2f "
                                    "ms, %u refused)",
                                    any > 1 ? ";" : "", i, p->sum_sends,
                                    (double)p->sum_longest_ns / 1e6, p->sum_fails);
            any = 2;
        }
        if (len < n) {
            (void)snprintf(buf + len, n - len,
                           "; events begun: %u hit flashes, %u idol-door flickers, %u couch "
                           "swells",
                           hits - s->sum_hits, idols - s->sum_idols, saves - s->sum_saves);
        }
    }
    for (i = 0; i < ICO_PAD_CAPS_SLOTS; i++) {
        s->slot[i].sum_sends = 0;
        s->slot[i].sum_fails = 0;
        s->slot[i].sum_longest_ns = 0;
    }
    s->sum_ms = now_ms;
    s->sum_hits = hits;
    s->sum_idols = idols;
    s->sum_saves = saves;
    return any != 0;
}
