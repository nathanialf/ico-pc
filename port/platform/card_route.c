/*
 * port/platform/card_route.c: see card_route.h.  The C library only.
 */
#include "card_route.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gpu_reach.h"

#if defined(__GNUC__)
__attribute__((format(printf, 3, 4)))
#endif
static size_t put(char *out, size_t size, const char *fmt, ...)
{
    va_list ap;
    int n;
    if (size == 0) {
        return 0;
    }
    va_start(ap, fmt);
    n = vsnprintf(out, size, fmt, ap);
    va_end(ap);
    if (n < 0) {
        out[0] = '\0';
        return 0;
    }
    return (size_t)n >= size ? size - 1 : (size_t)n;
}

const char *card_route_api_pretty(const char *api)
{
    if (api != NULL && strcmp(api, "opengles") == 0) {
        return "OpenGL ES";
    }
    if (api != NULL && strcmp(api, "opengl") == 0) {
        return "OpenGL";
    }
    if (api != NULL && strcmp(api, "vulkan") == 0) {
        return "Vulkan";
    }
    return api != NULL && api[0] != '\0' ? api : "no API";
}

int card_route_plan(const CardRouteFacts *f, const char *apis[2], char *why, size_t size)
{
    int n = 0;
    apis[0] = apis[1] = NULL;
    if (size > 0) {
        why[0] = '\0';
    }
    switch (f->access) {
    case CARD_ROUTE_ACCESS_NOT_CROS:
        return 0;
    case CARD_ROUTE_ACCESS_NO_NODE:
        (void)put(why, size,
                  "ChromeOS gives Linux no graphics device, so there is no node to "
                  "go through");
        return 0;
    case CARD_ROUTE_ACCESS_OPENABLE:
        (void)put(why, size,
                  "the graphics device's render node opens for this user: the usual "
                  "way reaches it");
        return 0;
    default:
        break;
    }
    if (f->card[0] == '\0') {
        (void)put(why, size, "no primary node of the graphics device opens for this user (%s)",
                  f->cardWhy[0] != '\0' ? f->cardWhy : "none found");
        return 0;
    }
    if (f->videoAsked[0] != '\0' && strcmp(f->videoAsked, "wayland") != 0) {
        (void)put(why, size,
                  "the environment asks SDL for the %s video driver, and the route is a Wayland "
                  "connection",
                  f->videoAsked);
        return 0;
    }
    if (strcmp(f->chosen, "opengl") == 0 || strcmp(f->chosen, "opengles") == 0) {
        const int es = strcmp(f->chosen, "opengles") == 0;
        if (es ? f->haveGles : f->haveGl) {
            apis[n++] = es ? "opengles" : "opengl";
        }
    } else if (f->chosen[0] != '\0') {
        (void)put(why, size,
                  "the Graphics API chosen is %s, which has no way through the primary node "
                  "(OpenGL and OpenGL ES have)",
                  card_route_api_pretty(f->chosen));
        return 0;
    } else {
        if (f->haveGles) {
            apis[n++] = "opengles";
        }
        if (f->haveGl) {
            apis[n++] = "opengl";
        }
    }
    if (n == 0) {
        (void)put(why, size, "this build has no OpenGL or OpenGL ES renderer to go through it");
        return 0;
    }
    if (!f->program) {
        (void)put(why, size,
                  "no window bridge program (sommelier) is installed to name the "
                  "node %s to Mesa",
                  f->card);
        apis[0] = apis[1] = NULL;
        return 0;
    }
    if (!f->sessionAnswers) {
        (void)put(why, size,
                  "the session's Wayland socket gives no answer (the window "
                  "service's check follows)");
        apis[0] = apis[1] = NULL;
        return 0;
    }
    return n;
}

int card_route_choice_alone(const CardRouteFacts *f, const char *apis[2], int *n)
{
    CardRouteFacts a = *f;
    char why[8];
    *n = 0;
    if (f->chosen[0] == '\0' || card_route_plan(f, apis, why, sizeof why) > 0) {
        apis[0] = apis[1] = NULL;
        return 0;
    }
    a.chosen[0] = '\0';
    *n = card_route_plan(&a, apis, why, sizeof why);
    return *n > 0;
}

static const char *const k_steps[] = {"none",      "video",    "window",  "device",
                                      "presented", "renderer", "measured"};

CardRouteStep card_route_step_of(const char *name)
{
    for (int i = 1; name != NULL && i <= CARD_ROUTE_STEP_MEASURED; i++) {
        if (strcmp(name, k_steps[i]) == 0) {
            return (CardRouteStep)i;
        }
    }
    return CARD_ROUTE_STEP_NONE;
}

const char *card_route_step_name(CardRouteStep s)
{
    static const char *const words[] = {
        "nothing (it ended before SDL's video start)",
        "SDL's video start",
        "its window",
        "the graphics API's device",
        "pictures presented",
        "the game's renderer",
        "its end",
    };
    return s >= CARD_ROUTE_STEP_NONE && s <= CARD_ROUTE_STEP_MEASURED ? words[s] : words[0];
}

CardRouteVerdict card_route_judge_first(const CardRouteCheck *r, int fakeChip, char *why,
                                        size_t size)
{
    const int reach = ico_gpu_reach_of(r->renderer);
    if (size > 0) {
        why[0] = '\0';
    }
    if (!r->ran || r->step < CARD_ROUTE_STEP_MEASURED) {
        (void)put(why, size, "its check did not run to its end (it reached %s): %s",
                  card_route_step_name(r->ran ? r->step : CARD_ROUTE_STEP_NONE),
                  r->fail[0] != '\0' ? r->fail : "no reason given");
        return CARD_ROUTE_NO_END;
    }
    if (reach == ICO_GPU_REACH_UNKNOWN || reach == ICO_GPU_REACH_PROCESSOR) {
        (void)put(why, size,
                  "its renderer is not the virtual graphics device: %s (Mesa went to the "
                  "processor by itself)",
                  r->renderer[0] != '\0' ? r->renderer : "no name read");
        return CARD_ROUTE_NO_DEVICE;
    }
    if (reach == ICO_GPU_REACH_HOST_SOFT && !fakeChip) {
        (void)put(why, size,
                  "it reaches the virtual graphics device, but ChromeOS's side draws with the "
                  "processor (%s), so no graphics chip would be in use",
                  r->renderer);
        return CARD_ROUTE_NO_HOST;
    }
    if (r->of <= 0 || r->shown < r->of) {
        (void)put(why, size, "only %d of %d pictures were presented through it", r->shown, r->of);
        return CARD_ROUTE_NO_PICTURES;
    }
    if (!r->fillHave) {
        (void)put(why, size, "its fill test gave no time");
        return CARD_ROUTE_NO_FIGURE;
    }
    return CARD_ROUTE_USE;
}

CardRouteVerdict card_route_judge(const CardRouteCheck *r, const CardRouteCheck *base, int fakeChip,
                                  char *why, size_t size)
{
    const CardRouteVerdict first = card_route_judge_first(r, fakeChip, why, size);
    const int baseHas =
        base != NULL && base->ran && base->step >= CARD_ROUTE_STEP_MEASURED && base->fillHave;
    if (first != CARD_ROUTE_USE) {
        return first;
    }
    if (fakeChip) {
        (void)put(why, size,
                  "accepted under the test's fake (" CARD_ROUTE_FAKE_HOST_ENV
                  "): the host's renderer and the processor path's speed are not held against "
                  "it; renderer %s, the fill test %.2f ms%s",
                  r->renderer, r->fillMs, baseHas ? "" : ", the processor path gave no time");
        if (baseHas && size > 0) {
            const size_t at = strlen(why);
            (void)put(why + at, size - at, " (the processor path: %.2f ms)", base->fillMs);
        }
        return CARD_ROUTE_USE;
    }
    if (!baseHas) {
        (void)put(why, size,
                  "renderer %s; the fill test took %.2f ms; the processor path gave no time to "
                  "hold it to, so the renderer's name decides",
                  r->renderer, r->fillMs);
        return CARD_ROUTE_USE;
    }
    if (r->fillMs > base->fillMs) {
        (void)put(why, size,
                  "it is slower than the processor path: the fill test took %.2f ms through it "
                  "(%s), %.2f ms on the usual path (%s)",
                  r->fillMs, r->renderer, base->fillMs,
                  base->renderer[0] != '\0' ? base->renderer : "no name read");
        return CARD_ROUTE_NO_SLOWER;
    }
    (void)put(why, size,
              "renderer %s; the fill test took %.2f ms through it, %.2f ms on the usual path (%s)",
              r->renderer, r->fillMs, base->fillMs,
              base->renderer[0] != '\0' ? base->renderer : "no name read");
    return CARD_ROUTE_USE;
}

CardRouteVerdict card_route_judge_x11(const CardRouteCheck *x, const CardRouteCheck *wayland,
                                      const CardRouteCheck *base, int fakeChip, char *why,
                                      size_t size)
{
    const CardRouteVerdict v = card_route_judge(x, base, fakeChip, why, size);
    if (v != CARD_ROUTE_USE) {
        return v;
    }
    if (x->pictureMs > 25.0 && x->pictureMs > 1.5 * wayland->pictureMs) {
        (void)put(why, size,
                  "a picture takes %.1f ms to show in an X11 window, %.1f ms in a Wayland one",
                  x->pictureMs, wayland->pictureMs);
        return CARD_ROUTE_NO_SLOWER;
    }
    (void)put(why, size,
              "renderer %s; a picture shown in %.1f ms (%.1f ms in a Wayland window), the fill "
              "test %.2f ms (%.2f ms)",
              x->renderer, x->pictureMs, wayland->pictureMs, x->fillMs, wayland->fillMs);
    return CARD_ROUTE_USE;
}

size_t card_route_name(const char *api, const char *card, char *out, size_t size)
{
    return put(out, size, "%s through the game's own window bridge on %s",
               card_route_api_pretty(api), card != NULL && card[0] != '\0' ? card : "no node");
}

size_t card_route_line_not_tried(const char *why, char *out, size_t size)
{
    return put(out, size,
               "the way to the graphics chip through the device's primary node is "
               "not tried: %s",
               why != NULL && why[0] != '\0' ? why : "no reason given");
}

size_t card_route_line_check(const CardRouteCheck *c, const char *card, char *out, size_t size)
{
    size_t at;
    if (card != NULL && card[0] != '\0') {
        at = put(out, size, "check of ");
        at += card_route_name(c->api, card, out + at, size - at);
        if (c->x11) {
            at += put(out + at, size - at, ", in an X11 window");
        }
    } else {
        at = put(out, size, "check of %s on the usual path (the processor's)%s",
                 card_route_api_pretty(c->api),
                 c->fillOnly ? ", the fill test alone with no window on screen" : "");
    }
    if (!c->ran) {
        at += put(out + at, size - at, ": not started: %s",
                  c->fail[0] != '\0' ? c->fail : "no reason given");
        return at;
    }
    at += put(out + at, size - at, ": reached %s; renderer %s", card_route_step_name(c->step),
              c->renderer[0] != '\0' ? c->renderer : "not read");
    if (c->step >= CARD_ROUTE_STEP_WINDOW && c->fillHave) {
        at += put(out + at, size - at, "; the fill test %.2f ms by the clock", c->fillMs);
        if (c->sharesHave) {
            at += put(out + at, size - at,
                      " (its layers alone %.2f ms, its texture uploads alone %.2f ms)", c->layersMs,
                      c->uploadsMs);
        }
    } else if (c->step >= CARD_ROUTE_STEP_DEVICE) {
        at += put(out + at, size - at, "; the fill test gave no time");
    }
    if (c->step >= CARD_ROUTE_STEP_PRESENTED && !c->fillOnly) {
        at += put(out + at, size - at, "; %d of %d pictures presented, %.1f ms a picture", c->shown,
                  c->of, c->pictureMs);
    }
    if (c->step >= CARD_ROUTE_STEP_RENDERER && c->rendererMs > 0.0) {
        at += put(out + at, size - at, "; the renderer's start %.1f s", c->rendererMs / 1000.0);
    }
    if (c->step >= CARD_ROUTE_STEP_MEASURED && c->rendererMs > 0.0) {
        if (c->texaNs > 0.0) {
            at += put(out + at, size - at,
                      "; by the device's own timer a textured pixel %.2f ns, a shaded pixel "
                      "%.2f ns",
                      c->texaNs, c->shadeNs);
        } else {
            at += put(out + at, size - at, "; the device's own timer gave no pixel figures");
        }
    }
    at += put(out + at, size - at, "; %.1f s in all", c->secs);
    if (c->fail[0] != '\0') {
        at += put(out + at, size - at, "; failed: %s", c->fail);
    }
    if (c->bridgeEnd[0] != '\0') {
        at += put(out + at, size - at, "; its bridge program ended %s once its client had left",
                  c->bridgeEnd);
    }
    return at;
}

size_t card_route_line_verdict(const char *api, const char *card, CardRouteVerdict v,
                               const char *why, char *out, size_t size)
{
    size_t at = card_route_name(api, card, out, size);
    if (v == CARD_ROUTE_USE) {
        at += put(out + at, size - at, " is in use for this start: %s", why != NULL ? why : "");
    } else {
        at += put(out + at, size - at, " is not used: %s; the start goes on as without it",
                  why != NULL && why[0] != '\0' ? why : "no reason given");
    }
    return at;
}

/* --- the kept verdict ------------------------------------------------------ */

static void one_line(char *s)
{
    for (; *s != '\0'; s++) {
        if (*s == '\n' || *s == '\r') {
            *s = ' ';
        }
    }
}

size_t card_route_key(const char *bootId, const char *version, const char *program,
                      long long programSize, long long programTime, const char *card, int fakeChip,
                      char *out, size_t size)
{
    const size_t n =
        put(out, size, "boot %s; version %s; bridge %s %lld %lld; node %s%s",
            bootId != NULL && bootId[0] != '\0' ? bootId : "unknown",
            version != NULL ? version : "", program != NULL ? program : "", programSize,
            programTime, card != NULL ? card : "", fakeChip ? "; the test's fake host" : "");
    if (size > 0) {
        one_line(out);
    }
    return n;
}

static const char *const k_marks[] = {"checked", "starting", "up"};

static const char *const k_kept[] = {"opengles", "opengl"};
static const char *const k_verdicts[] = {"unknown", "use", "not"};

size_t card_route_kept_format(const CardRouteKept *k, char *out, size_t size)
{
    CardRouteKept c = *k;
    one_line(c.key);
    size_t n = put(out, size, "ico card route 2\nkey %s\n", c.key);
    for (int i = 0; i < 2; i++) {
        CardRouteKeptApi *a = &c.api[i];
        const char *name = k_kept[i];
        one_line(a->renderer);
        one_line(a->why);
        n += put(out + n, size - n,
                 "%s verdict %s\n%s mark %s\n%s starts %d\n%s window %s\n%s made %d\n%s best %d\n"
                 "%s lost %d\n%s renderer %s\n%s why %s\n",
                 name, k_verdicts[a->verdict <= CARD_ROUTE_API_NOT ? a->verdict : 0], name,
                 k_marks[a->mark <= CARD_ROUTE_MARK_UP ? a->mark : 0], name, a->starts, name,
                 a->x11 ? "x11" : "wayland", name, a->made, name, a->best, name, a->lost, name,
                 a->renderer, name, a->why);
    }
    one_line(c.missedWhy);
    n += put(out + n, size - n, "missed %d\nmissed-why %s\n", c.missed, c.missedWhy);
    return n;
}

/* the value of "<name> " at a line's start into out; 1 when found */
static int field(const char *text, const char *name, char *out, size_t size)
{
    const size_t n = strlen(name);
    for (const char *p = text; p != NULL && *p != '\0';) {
        const char *e = strchr(p, '\n');
        const size_t len = e != NULL ? (size_t)(e - p) : strlen(p);
        if (len >= n && strncmp(p, name, n) == 0 && (len == n || p[n] == ' ')) {
            const size_t vlen = len > n ? len - n - 1 : 0;
            (void)put(out, size, "%.*s", (int)vlen, len > n ? p + n + 1 : "");
            return 1;
        }
        p = e != NULL ? e + 1 : NULL;
    }
    return 0;
}

static int word_of(const char *v, const char *const *words, int n)
{
    for (int i = 0; i < n; i++) {
        if (strcmp(v, words[i]) == 0) {
            return i;
        }
    }
    return -1;
}

int card_route_kept_parse(const char *text, CardRouteKept *k)
{
    memset(k, 0, sizeof *k);
    if (text == NULL || strncmp(text, "ico card route 2\n", 17) != 0 ||
        !field(text, "key", k->key, sizeof k->key) || k->key[0] == '\0') {
        memset(k, 0, sizeof *k);
        return -1;
    }
    for (int i = 0; i < 2; i++) {
        CardRouteKeptApi *a = &k->api[i];
        char name[32], v[16];
        int verdict = -1, mark = -1;
        snprintf(name, sizeof name, "%s verdict", k_kept[i]);
        if (field(text, name, v, sizeof v)) {
            verdict = word_of(v, k_verdicts, 3);
        }
        snprintf(name, sizeof name, "%s mark", k_kept[i]);
        if (field(text, name, v, sizeof v)) {
            mark = word_of(v, k_marks, 3);
        }
        if (verdict < 0 || mark < 0) {
            memset(k, 0, sizeof *k);
            return -1;
        }
        a->verdict = (CardRouteVerdictKept)verdict;
        a->mark = (CardRouteMark)mark;
        snprintf(name, sizeof name, "%s starts", k_kept[i]);
        if (field(text, name, v, sizeof v)) {
            a->starts = atoi(v);
        }
        snprintf(name, sizeof name, "%s window", k_kept[i]);
        a->x11 = field(text, name, v, sizeof v) && strcmp(v, "x11") == 0;
        int *const counts[3] = {&a->made, &a->best, &a->lost}; /* 0 in an older version's */
        static const char *const count_names[3] = {"made", "best", "lost"};
        for (int c = 0; c < 3; c++) {
            snprintf(name, sizeof name, "%s %s", k_kept[i], count_names[c]);
            if (field(text, name, v, sizeof v)) {
                *counts[c] = atoi(v);
            }
        }
        snprintf(name, sizeof name, "%s renderer", k_kept[i]);
        (void)field(text, name, a->renderer, sizeof a->renderer);
        snprintf(name, sizeof name, "%s why", k_kept[i]);
        (void)field(text, name, a->why, sizeof a->why);
    }
    char v[16];
    if (field(text, "missed", v, sizeof v)) {
        k->missed = atoi(v);
    }
    (void)field(text, "missed-why", k->missedWhy, sizeof k->missedWhy);
    return 0;
}

CardRouteKeptApi *card_route_kept_api(CardRouteKept *k, const char *api)
{
    const int i = word_of(api, k_kept, 2);
    return i < 0 ? NULL : &k->api[i];
}

static int stuck(const CardRouteKeptApi *a)
{
    return a->verdict == CARD_ROUTE_API_USE && a->mark == CARD_ROUTE_MARK_STARTING &&
           a->starts >= CARD_ROUTE_STARTS_MAX && card_route_kept_counts(a);
}

int card_route_kept_counts(const CardRouteKeptApi *a)
{
    return a->mark == CARD_ROUTE_MARK_STARTING && (a->lost || a->made <= a->best);
}

void card_route_kept_x11_ended(CardRouteKeptApi *a)
{
    a->x11 = 0;
    if (a->mark == CARD_ROUTE_MARK_STARTING) {
        a->mark = CARD_ROUTE_MARK_CHECKED;
        a->starts = a->made = a->best = a->lost = 0;
    }
}

int card_route_kept_begin(CardRouteKeptApi *a)
{
    if (a->mark != CARD_ROUTE_MARK_STARTING) {
        a->best = 0;
        a->starts = 1;
    } else {
        a->starts = card_route_kept_counts(a) ? a->starts + 1 : 1;
        a->best = a->made > a->best ? a->made : a->best;
    }
    a->made = a->lost = 0;
    a->mark = CARD_ROUTE_MARK_STARTING;
    return a->starts;
}

void card_route_kept_up(CardRouteKeptApi *a)
{
    a->mark = CARD_ROUTE_MARK_UP;
    a->starts = a->made = a->best = a->lost = 0;
}

int card_route_kept_closed(const CardRouteKept *k, const char *api)
{
    const int i = word_of(api, k_kept, 2);
    return i >= 0 && (k->api[i].verdict == CARD_ROUTE_API_NOT || stuck(&k->api[i]));
}

CardRouteKeptUse card_route_kept_use(const CardRouteKept *k, const char *key,
                                     const char *const *apis, int n, const char **api, char *why,
                                     size_t size)
{
    size_t at = 0;
    if (size > 0) {
        why[0] = '\0';
    }
    *api = NULL;
    if (k == NULL || key == NULL || strcmp(k->key, key) != 0 || n <= 0) {
        return CARD_ROUTE_KEPT_CHECK;
    }
    for (int i = 0; i < n; i++) {
        const int at2 = word_of(apis[i], k_kept, 2);
        const CardRouteKeptApi *a = at2 < 0 ? NULL : &k->api[at2];
        if (a == NULL || a->verdict != CARD_ROUTE_API_USE || stuck(a)) {
            continue;
        }
        *api = apis[i];
        if (a->mark == CARD_ROUTE_MARK_STARTING) {
            (void)put(why, size,
                      "checked earlier in this Linux; the last start on it ended before its "
                      "renderer was up (start %d of the %d in a row it is given): %s",
                      a->starts + 1, CARD_ROUTE_STARTS_MAX, a->why);
        } else {
            (void)put(why, size,
                      "checked earlier in this Linux (not again until Linux starts anew, or the "
                      "game or the bridge program changes): %s",
                      a->why);
        }
        return CARD_ROUTE_KEPT_USE;
    }
    for (int i = 0; i < n; i++) {
        if (!card_route_kept_closed(k, apis[i])) {
            return CARD_ROUTE_KEPT_CHECK;
        }
    }
    at = put(why, size,
             "checked earlier in this Linux and declined (not again until Linux starts anew, "
             "or the game or the bridge program changes): ");
    for (int i = 0; i < n; i++) {
        const CardRouteKeptApi *a = &k->api[word_of(apis[i], k_kept, 2)];
        /* each API's words within its share, so the second's are in too */
        const int room = size > at + 60 ? (int)((size - at) / (size_t)(n - i)) - 60 : 0;
        const char *sep = i > 0 ? "; " : "";
        if (stuck(a)) {
            at += put(why + at, size - at,
                      "%s%s: the last %d starts on it lost the graphics device or got no "
                      "further than the one before; the check had accepted it: "
                      "%.*s",
                      sep, card_route_api_pretty(apis[i]), a->starts, room > 60 ? room - 60 : 0,
                      a->why);
        } else {
            at += put(why + at, size - at, "%s%s: %.*s", sep, card_route_api_pretty(apis[i]),
                      room > 0 ? room : 0, a->why);
        }
    }
    return CARD_ROUTE_KEPT_NOT;
}
